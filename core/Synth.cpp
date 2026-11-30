#include "Synth.h"

#include <algorithm>
#include <cmath>

namespace r3
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;

        double polyBlep (double t, double dt)
        {
            if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
            if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
            return 0.0;
        }

        struct Osc
        {
            double phase = 0.0;

            double next (Wave w, double dt)
            {
                double v = 0.0;
                const double t = phase;
                switch (w)
                {
                    case Wave::sine:     v = std::sin (2.0 * pi * t); break;
                    case Wave::triangle: v = t < 0.5 ? 4.0 * t - 1.0 : 3.0 - 4.0 * t; break;
                    case Wave::saw:      v = 2.0 * t - 1.0 - polyBlep (t, dt); break;
                    case Wave::square:
                    case Wave::pulse:
                    {
                        const double width = w == Wave::square ? 0.5 : 0.25;
                        v = t < width ? 1.0 : -1.0;
                        v += polyBlep (t, dt);
                        v -= polyBlep (std::fmod (t + 1.0 - width, 1.0), dt);
                        if (w == Wave::pulse) v += 0.5;   // no DC from the narrow pulse
                        break;
                    }
                }
                phase += dt;
                if (phase >= 1.0) phase -= 1.0;
                return v;
            }
        };

        // Topology-preserving state-variable filter, low-pass output.
        struct Svf
        {
            double ic1 = 0.0, ic2 = 0.0;
            double process (double x, double g, double k)
            {
                const double a1 = 1.0 / (1.0 + g * (g + k));
                const double a2 = g * a1;
                const double a3 = g * a2;
                const double v3 = x - ic2;
                const double v1 = a1 * ic1 + a2 * v3;
                const double v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2.0 * v1 - ic1;
                ic2 = 2.0 * v2 - ic2;
                return v2;
            }
        };
    }

    const char* waveName (Wave w)
    {
        switch (w)
        {
            case Wave::sine:     return "sine";
            case Wave::triangle: return "triangle";
            case Wave::saw:      return "saw";
            case Wave::square:   return "square";
            case Wave::pulse:    return "pulse";
        }
        return "";
    }

    double noteHz (double midiNote) { return 440.0 * std::pow (2.0, (midiNote - 69.0) / 12.0); }

    double renderLength (const Patch& p) { return (double) p.hold + (double) p.release * 1.15 + 0.3; }

    std::vector<float> render (const Patch& p, double sr, int* noteOffSample, uint32_t seed)
    {
        const int total = (int) std::ceil (renderLength (p) * sr);
        const int off = (int) std::lround (p.hold * sr);
        if (noteOffSample != nullptr) *noteOffSample = off;

        std::vector<float> out ((size_t) total, 0.0f);
        const double f0 = noteHz (p.note);
        Osc o1, o2, subOsc;
        uint32_t rng = seed * 2654435761u + 12345u;
        o2.phase = (double) ((rng >> 8) & 0xffff) / 65536.0;
        Svf s1, s2;

        const double ampAttack = std::max (0.0005, (double) p.attack);
        const double tauDecay = std::max (0.001, (double) p.decay) / 4.6;
        const double tauRelease = std::max (0.001, (double) p.release) / 4.6;
        const double tauFilter = std::max (0.001, (double) p.fDecay) / 4.6;
        const double k1 = 1.414;
        const double k2 = 2.0 * (1.0 - 0.965 * std::clamp ((double) p.resonance, 0.0, 1.0));
        const double nyq = 0.45 * sr;

        double amp = 0.0, relFrom = 0.0;
        double peak = 0.0;
        for (int i = 0; i < total; ++i)
        {
            const double t = (double) i / sr;

            // amp envelope
            if (i < off)
            {
                if (t < ampAttack) amp = t / ampAttack;
                else amp = p.sustain + (1.0 - p.sustain) * std::exp (-(t - ampAttack) / tauDecay);
                relFrom = amp;
            }
            else
            {
                amp = relFrom * std::exp (-((double) (i - off) / sr) / tauRelease);
            }

            // pitch (vibrato fades in over 0.25 s)
            double cents = 0.0;
            if (p.vibDepth > 0.0f)
                cents = p.vibDepth * std::min (1.0, t / 0.25) * std::sin (2.0 * pi * p.vibRate * t);
            const double f = f0 * std::pow (2.0, cents / 1200.0);
            const double dt1 = f / sr;
            const double dt2 = f * std::pow (2.0, p.detune / 1200.0) / sr;

            double x = o1.next (p.wave, dt1);
            if (p.osc2Mix > 0.0f) x += p.osc2Mix * o2.next (p.wave, dt2);
            if (p.sub > 0.0f) x += p.sub * subOsc.next (Wave::square, dt1 * 0.5);
            if (p.noise > 0.0f)
            {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                x += p.noise * 1.2 * ((double) (rng & 0xffffff) / 8388608.0 - 1.0);
            }

            // filter: key-follow cutoff, opened by the envelope
            const double fenv = std::exp (-t / tauFilter);
            double fc = f0 * p.cutoff * std::pow (2.0, p.envAmount * fenv);
            fc = std::clamp (fc, 20.0, nyq);
            const double g = std::tan (pi * fc / sr);
            const double y = s2.process (s1.process (x, g, k1), g, k2);

            const double v = y * amp;
            out[(size_t) i] = (float) v;
            peak = std::max (peak, std::abs (v));
        }

        if (peak > 1.0e-9)
        {
            const float gain = (float) (0.5 / peak);
            for (auto& s : out) s *= gain;
        }
        return out;
    }
}
