#include "Score.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace r3
{
    namespace
    {
        double bell (double d, double tol) { return 100.0 * std::pow (0.5, (d / tol) * (d / tol)); }

        std::string fmt (const char* f, double v)
        {
            char b[64];
            std::snprintf (b, sizeof (b), f, v);
            return b;
        }

        std::string ms (double s)
        {
            if (s >= 1.0) return fmt ("%.2f s", s);
            return fmt ("%.0f ms", s * 1000.0);
        }

        std::string hz (double v)
        {
            if (v >= 1000.0) return fmt ("%.1f kHz", v / 1000.0);
            return fmt ("%.0f Hz", v);
        }

        std::string dbs (double v) { return fmt ("%+.0f dB", v); }

        // "a little", "about an octave" ... for filter moves
        std::string howFar (double octaves)
        {
            const double a = std::abs (octaves);
            if (a < 0.35) return "a little";
            if (a < 0.75) return "about half an octave";
            if (a < 1.4) return "about an octave";
            if (a < 2.4) return "about two octaves";
            return "a lot";
        }

        std::string timeAmount (double log2ratio)
        {
            const double r = std::pow (2.0, std::abs (log2ratio));
            if (r < 1.8) return "a bit";
            if (r < 3.5) return "about " + fmt ("%.0f", r) + " times";
            return "much";
        }

        enum class Family { sine, soft, hollow, full };

        Family family (const Features& f)
        {
            if (f.tilt < -35.0) return Family::sine;
            if (f.evenOdd < -12.0) return f.tilt < -14.0 ? Family::soft : Family::hollow;
            return Family::full;
        }

        const char* familyName (Family fam)
        {
            switch (fam)
            {
                case Family::sine:   return "pure (sine)";
                case Family::soft:   return "soft (triangle)";
                case Family::hollow: return "hollow (square)";
                case Family::full:   return "full (saw)";
            }
            return "";
        }
    }

    const char* dimName (Dim d)
    {
        static const char* names[] = { "PITCH", "WAVEFORM", "BRIGHTNESS", "RESONANCE", "ATTACK", "DECAY / SUSTAIN",
                                       "RELEASE", "FILTER ENVELOPE", "VIBRATO", "NOISE", "DETUNE" };
        return names[(int) d];
    }

    const char* dimShort (Dim d)
    {
        static const char* names[] = { "PITCH", "WAVE", "BRIGHT", "RESO", "ATTACK", "BODY", "RELEASE", "F-ENV", "VIBRATO", "NOISE", "DETUNE" };
        return names[(int) d];
    }

    bool dimInLevel (Dim d, int level)
    {
        switch (d)
        {
            case Dim::pitch: case Dim::wave: case Dim::brightness: return true;
            case Dim::resonance: case Dim::attack: case Dim::body: case Dim::release: return level >= 2;
            case Dim::filterEnv: case Dim::vibrato: case Dim::noise: return level >= 3;
            case Dim::detune: return level >= 4;
            case Dim::count: break;
        }
        return false;
    }

    double dimWeight (Dim d)
    {
        static const double w[] = { 0.6, 1.0, 1.3, 0.7, 1.0, 1.0, 0.8, 1.0, 0.7, 0.6, 0.6 };
        return w[(int) d];
    }

    int starsFor (double match) { return match >= 93.0 ? 3 : match >= 85.0 ? 2 : match >= 75.0 ? 1 : 0; }

    std::string noteName (double midi)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int m = (int) std::lround (midi);
        const int pc = ((m % 12) + 12) % 12;
        return std::string (names[pc]) + std::to_string (m / 12 - 1);
    }

    Result compare (const Features& t, const Features& a, int level)
    {
        Result r;
        r.dims.resize ((size_t) Dim::count);
        for (int i = 0; i < (int) Dim::count; ++i) r.dims[(size_t) i].dim = (Dim) i;
        if (! t.ok) { r.problem = "The target has no sound."; return r; }
        if (! a.ok)
        {
            r.problem = "Nothing heard. Is your synth plugged into this track's input, and is the track armed / monitoring?";
            return r;
        }

        std::vector<bool> applies ((size_t) Dim::count, true);
        // Detuned oscillators beat: level and tone wobble from note to note with the oscillators' phases. Then
        // the envelope and tone readings get more room.
        const double loose = 1.0 + std::clamp ((std::max (t.motion, a.motion) - 1.0) / 3.0, 0.0, 0.6);
        auto set = [&] (Dim d, double score, std::string tv, std::string yv)
        {
            auto& x = r.dims[(size_t) d];
            x.score = std::clamp (score, 0.0, 100.0);
            x.target = std::move (tv);
            x.yours = std::move (yv);
        };
        auto tip = [&] (Dim d, int dir, std::string text) { r.tips.push_back ({ d, std::move (text), dir, 0.0 }); };

        // ---- pitch
        if (t.f0 > 0.0 && a.f0 > 0.0)
        {
            const double diff = a.midi - t.midi;
            const int oct = (int) std::lround (diff / 12.0);
            const double rest = diff - 12.0 * oct;
            double s;
            if (oct != 0)
            {
                s = 0.5 * bell (rest * 100.0, 40.0);
                const auto n = std::to_string (std::abs (oct)) + (std::abs (oct) == 1 ? " octave" : " octaves");
                tip (Dim::pitch, oct < 0 ? 1 : -1, n + (oct < 0 ? " too low: raise the oscillator's octave (or play " : " too high: lower the oscillator's octave (or play ")
                                               + noteName (t.midi) + ").");
            }
            else
            {
                s = bell (diff * 100.0, 35.0);
                if (std::abs (diff) > 0.6)
                    tip (Dim::pitch, diff < 0 ? 1 : -1, "Different note: the target is " + noteName (t.midi) + ", you play " + noteName (a.midi) + ".");
                else if (std::abs (diff) > 0.12)
                    tip (Dim::pitch, diff < 0 ? 1 : -1, fmt ("Slightly out of tune (%+.0f cents): check the fine tune.", diff * 100.0));
            }
            set (Dim::pitch, s, noteName (t.midi), noteName (a.midi) + (std::abs (rest) > 0.1 ? fmt (" %+.0f c", rest * 100.0) : std::string()));
        }
        else if (t.f0 > 0.0)
        {
            set (Dim::pitch, 30.0, noteName (t.midi), "unclear");
            tip (Dim::pitch, 0, "No clear pitch in your sound: less noise, or a single oscillator first.");
        }
        else applies[(size_t) Dim::pitch] = false;

        // ---- waveform
        {
            const auto ft = family (t), fa = family (a);
            double s;
            if (ft == Family::sine && fa == Family::sine) s = 100.0;
            else
            {
                const double dEO = std::clamp (a.evenOdd - t.evenOdd, -30.0, 30.0);
                const double dT = std::clamp (a.tilt - t.tilt, -40.0, 40.0);
                const bool ignoreEO = ft == Family::sine || fa == Family::sine;
                s = 100.0 * std::pow (0.5, (ignoreEO ? 0.0 : (dEO / (10.0 * loose)) * (dEO / (10.0 * loose))) + (dT / (11.0 * loose)) * (dT / (11.0 * loose)));
            }
            if (ft != fa)
            {
                std::string text;
                if (ft == Family::full && fa == Family::hollow)       text = "Your sound is hollow (odd harmonics only). The target has all harmonics: try a saw.";
                else if (ft == Family::hollow && fa == Family::full)  text = "The target is hollow (odd harmonics, like a clarinet). Try a square wave.";
                else if (ft == Family::sine)                          text = "The target is almost a pure sine: try a sine or triangle, or close the filter right down.";
                else if (ft == Family::soft)                          text = "The target is soft and round: try a triangle (or a square with the filter low).";
                else if (fa == Family::sine || fa == Family::soft)    text = std::string ("Your sound is too pure. The target is ") + familyName (ft) + ": choose that wave.";
                else                                                  text = std::string ("Wrong wave: the target sounds ") + familyName (ft) + ".";
                tip (Dim::wave, 0, text);
            }
            set (Dim::wave, s, familyName (ft), familyName (fa));
        }

        // ---- brightness
        {
            const double d = std::log2 (std::max (a.brightness, 0.5) / std::max (t.brightness, 0.5));
            if (d > 0.18) tip (Dim::brightness, -1, "Filter too open: turn the cutoff down " + howFar (d) + ".");
            else if (d < -0.18) tip (Dim::brightness, 1, "Filter too closed: open the cutoff " + howFar (d) + ".");
            const double rt = t.f0 > 0.0 ? t.f0 : 100.0, ra = a.f0 > 0.0 ? a.f0 : 100.0;
            set (Dim::brightness, bell (d, 0.45 * loose), hz (t.brightness * rt), hz (a.brightness * ra));
        }

        // ---- resonance
        if (std::max (t.resonance, a.resonance) >= 7.0)
        {
            const double d = a.resonance - t.resonance;
            if (d < -3.0) tip (Dim::resonance, 1, "More resonance: the target has a sharp peak at the cutoff.");
            else if (d > 3.0) tip (Dim::resonance, -1, "Less resonance: your filter peak is stronger than the target's.");
            set (Dim::resonance, bell (d, 5.5), t.resonance < 7.0 ? "none" : dbs (t.resonance), a.resonance < 7.0 ? "none" : dbs (a.resonance));
        }
        else { set (Dim::resonance, 100.0, "none", "none"); }

        // ---- attack
        {
            const double d = std::log2 (std::max (a.attack, 0.012) / std::max (t.attack, 0.012));
            if (d > 0.6) tip (Dim::attack, -1, "Attack too long: make it faster, " + timeAmount (d) + " (target " + ms (t.attack) + ").");
            else if (d < -0.6) tip (Dim::attack, 1, "Attack too short: fade in slower, " + timeAmount (d) + " (target " + ms (t.attack) + ").");
            set (Dim::attack, bell (d, 1.0 * loose), ms (t.attack), ms (a.attack));
        }

        // ---- decay / sustain
        {
            const double dS = std::clamp (std::max (a.sustainDb, -30.0) - std::max (t.sustainDb, -30.0), -40.0, 40.0);   // below -30 dB is gone
            // the decay time only matters as much as the level really falls (nothing at -3 dB, all of it from -12 dB)
            const double decayWeight = std::clamp ((-std::max (t.sustainDb, a.sustainDb) - 3.0) / 9.0, 0.0, 1.0);
            const bool decays = decayWeight > 0.0;
            const double dD = decays ? std::log2 (std::max (a.decay, 0.01) / std::max (t.decay, 0.01)) : 0.0;
            const double s = 100.0 * std::pow (0.5, (dS / (7.0 * loose)) * (dS / (7.0 * loose)) + (dD / (1.1 * loose)) * (dD / (1.1 * loose)) * decayWeight);
            if (dS > 5.0) tip (Dim::body, -1, "Sustain too high: the target fades while the key is held. Lower the sustain level.");
            else if (dS < -5.0) tip (Dim::body, 1, "Sustain too low: the target stays louder while held. Raise the sustain level.");
            else if (decays && dD > 0.7) tip (Dim::body, -1, "Decay too long: the target settles faster (" + ms (t.decay) + ").");
            else if (decays && dD < -0.7) tip (Dim::body, 1, "Decay too short: the target takes longer to settle (" + ms (t.decay) + ").");
            auto txt = [] (const Features& f) { return f.sustainDb > -1.5 ? std::string ("full") : dbs (std::max (f.sustainDb, -30.0)) + " / " + ms (f.decay); };
            set (Dim::body, s, txt (t), txt (a));
        }

        // ---- release
        if (t.hasRelease && a.hasRelease)
        {
            const double d = std::log2 (std::max (a.release, 0.01) / std::max (t.release, 0.01));
            if (d > 0.6) tip (Dim::release, -1, "Release too long: the target stops sooner after you let go (" + ms (t.release) + ").");
            else if (d < -0.6) tip (Dim::release, 1, "Release too short: let it ring out longer after the key is up (" + ms (t.release) + ").");
            set (Dim::release, bell (d, 1.0 * loose), ms (t.release), ms (a.release));
        }
        else if (t.hasRelease)
        {
            set (Dim::release, 40.0, ms (t.release), "gone before key up");
        }
        else { applies[(size_t) Dim::release] = false; set (Dim::release, 100.0, "gone before key up", a.hasRelease ? ms (a.release) : "-"); }

        // ---- filter envelope
        {
            const double d = a.filterEnv - t.filterEnv;
            double s = bell (d, 0.6 * loose);
            if (t.filterEnv > 0.4 && a.filterEnv > 0.4)
            {
                const double dd = std::log2 (std::max (a.filterDecay, 0.01) / std::max (t.filterDecay, 0.01));
                s *= bell (dd, 1.5) / 100.0;
                if (std::abs (d) <= 0.4 && dd > 0.8) tip (Dim::filterEnv, -1, "Filter envelope decay too long: the target closes faster (" + ms (t.filterDecay) + ").");
                else if (std::abs (d) <= 0.4 && dd < -0.8) tip (Dim::filterEnv, 1, "Filter envelope decay too short: the target closes slower (" + ms (t.filterDecay) + ").");
            }
            if (d < -0.4 && t.filterEnv > 0.3) tip (Dim::filterEnv, 1, "Add filter envelope: the target starts brighter and closes down (env amount up, decay about " + ms (std::max (0.05, t.filterDecay)) + ").");
            else if (d > 0.4 && a.filterEnv > 0.3) tip (Dim::filterEnv, -1, "Less filter envelope: the target's brightness stays steadier.");
            auto txt = [] (const Features& f) { return f.filterEnv < 0.25 ? std::string ("steady") : fmt ("%.1f oct", f.filterEnv) + " / " + ms (f.filterDecay); };
            set (Dim::filterEnv, s, txt (t), txt (a));
        }

        // ---- vibrato
        if (t.hasSteady && a.hasSteady)
        {
            const double d = a.vibDepth - t.vibDepth;
            double s = bell (d, 9.0);
            if (t.vibDepth > 6.0 && a.vibDepth > 6.0 && t.vibRate > 0.0 && a.vibRate > 0.0)
            {
                const double dr = std::log2 (a.vibRate / t.vibRate);
                s *= bell (dr, 0.6) / 100.0;
                if (std::abs (d) <= 6.0 && dr > 0.4) tip (Dim::vibrato, -1, fmt ("Vibrato too fast: slow the LFO down (target about %.1f Hz).", t.vibRate));
                else if (std::abs (d) <= 6.0 && dr < -0.4) tip (Dim::vibrato, 1, fmt ("Vibrato too slow: speed the LFO up (target about %.1f Hz).", t.vibRate));
            }
            if (d < -6.0) tip (Dim::vibrato, 1, t.vibRate > 0.0 ? fmt ("Add vibrato: LFO to pitch, about %.1f Hz, gentle depth.", t.vibRate)
                                                                : std::string ("Add vibrato: LFO to pitch, gentle depth."));
            else if (d > 6.0) tip (Dim::vibrato, -1, "Less vibrato: lower the LFO to pitch amount.");
            auto txt = [] (const Features& f) { return f.vibDepth < 4.0 ? std::string ("none") : fmt ("%.0f c", f.vibDepth) + fmt (" / %.1f Hz", f.vibRate); };
            set (Dim::vibrato, s, txt (t), txt (a));
        }
        else { applies[(size_t) Dim::vibrato] = false; set (Dim::vibrato, 100.0, "-", "-"); }

        // ---- noise
        if (std::max (t.noiseDb, a.noiseDb) > -26.0)
        {
            const double d = a.noiseDb - t.noiseDb;
            if (d < -4.0) tip (Dim::noise, 1, "Add noise: the target has a breathy / hissy part.");
            else if (d > 4.0) tip (Dim::noise, -1, "Less noise: your sound is hissier than the target.");
            set (Dim::noise, bell (d, 6.0), dbs (t.noiseDb), dbs (a.noiseDb));
        }
        else set (Dim::noise, 100.0, "clean", "clean");

        // ---- detune
        if (t.hasSteady && a.hasSteady)
        {
            if (std::max (t.motion, a.motion) > 0.9)
            {
                const double d = a.motion - t.motion;
                if (d < -0.8) tip (Dim::detune, 1, "Detune: add a second oscillator a few cents apart (or a chorus). The target beats and shimmers.");
                else if (d > 0.8) tip (Dim::detune, -1, "Less detune: the target is steadier (oscillators closer together, less chorus).");
                auto words = [] (double m) { return std::string (m < 0.9 ? "steady" : m < 2.5 ? "slight" : m < 4.5 ? "detuned" : "wide"); };
                set (Dim::detune, bell (d, 1.3), words (t.motion), words (a.motion));
            }
            else set (Dim::detune, 100.0, "steady", "steady");
        }
        else { applies[(size_t) Dim::detune] = false; set (Dim::detune, 100.0, "-", "-"); }

        // ---- overall
        double sum = 0.0, wsum = 0.0;
        for (auto& d : r.dims)
        {
            d.scored = dimInLevel (d.dim, level) && applies[(size_t) d.dim];
            if (! d.scored) continue;
            sum += dimWeight (d.dim) * d.score;
            wsum += dimWeight (d.dim);
        }
        r.match = wsum > 0.0 ? sum / wsum : 0.0;
        r.stars = starsFor (r.match);

        // tips: only for what counts in this level, worth at least half a point
        std::vector<Tip> kept;
        for (auto& tp : r.tips)
        {
            const auto& d = r.dims[(size_t) tp.dim];
            if (! d.scored) continue;
            tp.impact = wsum > 0.0 ? dimWeight (tp.dim) * (100.0 - d.score) / wsum : 0.0;
            if (tp.impact >= 0.5 || tp.dim == Dim::pitch) kept.push_back (tp);
        }
        std::stable_sort (kept.begin(), kept.end(), [] (const Tip& x, const Tip& y) { return x.impact > y.impact; });
        r.tips = kept;

        if (a.clipped) r.note = "Your input clips: turn the synth or the input down a little.";
        else if (a.peakDb < -45.0) r.note = fmt ("Your input is very quiet (%.0f dBFS): turn it up for a cleaner reading.", a.peakDb);

        r.ok = true;
        return r;
    }
}
