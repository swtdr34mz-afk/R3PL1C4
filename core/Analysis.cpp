#include "Analysis.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace r3
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;

        double db (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-12)); }

        int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

        double median (std::vector<double> v)
        {
            if (v.empty()) return 0.0;
            const auto mid = v.begin() + (long) v.size() / 2;
            std::nth_element (v.begin(), mid, v.end());
            return *mid;
        }

        // Magnitude spectrum of x[start .. start+len) with a Hann window, zero-padded to fftN.
        std::vector<double> spectrum (const std::vector<float>& x, int start, int len, int fftN)
        {
            std::vector<double> re ((size_t) fftN, 0.0), im ((size_t) fftN, 0.0);
            for (int i = 0; i < len; ++i)
            {
                const int j = start + i;
                if (j < 0 || j >= (int) x.size()) continue;
                const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / len);
                re[(size_t) i] = x[(size_t) j] * w;
            }
            fft (re, im);
            std::vector<double> mag ((size_t) fftN / 2);
            for (size_t k = 0; k < mag.size(); ++k) mag[k] = std::sqrt (re[k] * re[k] + im[k] * im[k]);
            return mag;
        }

        // Energy of the harmonic band k*f0 +- width.
        double bandEnergy (const std::vector<double>& mag, double binHz, double centre, double width)
        {
            const int lo = std::max (1, (int) std::floor ((centre - width) / binHz));
            const int hi = std::min ((int) mag.size() - 1, (int) std::ceil ((centre + width) / binHz));
            double e = 0.0;
            for (int b = lo; b <= hi; ++b) e += mag[(size_t) b] * mag[(size_t) b];
            return e;
        }

        double centroidHz (const std::vector<double>& mag, double binHz)
        {
            double num = 0.0, den = 0.0;
            const int lo = std::max (1, (int) (30.0 / binHz));
            const int hi = std::min ((int) mag.size() - 1, (int) (12000.0 / binHz));
            // power-weighted: a quiet hiss under the note hardly moves it
            for (int b = lo; b <= hi; ++b) { const double p = mag[(size_t) b] * mag[(size_t) b]; num += b * binHz * p; den += p; }
            return den > 0.0 ? num / den : 0.0;
        }

        // Pitch near a known period (fast YIN for the vibrato track). Returns Hz or 0.
        double pitchNear (const float* x, int w, double sr, double f0)
        {
            const double t0 = sr / f0;
            const int lo = std::max (2, (int) std::floor (t0 * 0.84));
            const int hi = (int) std::ceil (t0 * 1.19);
            std::vector<double> d ((size_t) (hi + 2), 0.0);
            for (int tau = lo; tau <= hi + 1; ++tau)
            {
                double s = 0.0;
                for (int i = 0; i < w; ++i) { const double v = x[i] - x[i + tau]; s += v * v; }
                d[(size_t) tau] = s;
            }
            int best = lo + 1;
            for (int tau = lo + 1; tau <= hi; ++tau) if (d[(size_t) tau] < d[(size_t) best]) best = tau;
            if (best <= lo || best >= hi + 1) return 0.0;
            const double a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
            const double den = a - 2.0 * b + c;
            const double shift = std::abs (den) > 1.0e-12 ? 0.5 * (a - c) / den : 0.0;
            return sr / ((double) best + std::clamp (shift, -0.5, 0.5));
        }
    }

    void fft (std::vector<double>& re, std::vector<double>& im)
    {
        const size_t n = re.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double ang = -2.0 * pi / (double) len;
            const double wr = std::cos (ang), wi = std::sin (ang);
            for (size_t i = 0; i < n; i += len)
            {
                double cr = 1.0, ci = 0.0;
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const size_t a = i + k, b = i + k + len / 2;
                    const double tr = re[b] * cr - im[b] * ci;
                    const double ti = re[b] * ci + im[b] * cr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr;        im[a] += ti;
                    const double nr = cr * wr - ci * wi;
                    ci = cr * wi + ci * wr;
                    cr = nr;
                }
            }
        }
    }

    double detectPitch (const float* x, int n, double sr, double minHz, double maxHz)
    {
        const int tauMin = std::max (2, (int) (sr / maxHz));
        const int tauMax = std::min (n / 2, (int) (sr / minHz));
        const int w = n - tauMax - 1;
        if (w < 256 || tauMax <= tauMin + 2) return 0.0;

        std::vector<double> d ((size_t) tauMax + 1, 0.0);
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double s = 0.0;
            for (int i = 0; i < w; ++i) { const double v = x[i] - x[i + tau]; s += v * v; }
            d[(size_t) tau] = s;
        }
        // cumulative mean normalised difference
        std::vector<double> c ((size_t) tauMax + 1, 1.0);
        double run = 0.0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            run += d[(size_t) tau];
            c[(size_t) tau] = run > 0.0 ? d[(size_t) tau] * tau / run : 1.0;
        }
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (c[(size_t) tau] < 0.12)
            {
                while (tau + 1 < tauMax && c[(size_t) tau + 1] < c[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            best = tauMin;
            for (int tau = tauMin; tau < tauMax; ++tau) if (c[(size_t) tau] < c[(size_t) best]) best = tau;
            if (c[(size_t) best] > 0.45) return 0.0;
        }
        double shift = 0.0;
        if (best > 1 && best < tauMax)
        {
            const double a = c[(size_t) best - 1], b = c[(size_t) best], cc = c[(size_t) best + 1];
            const double den = a - 2.0 * b + cc;
            if (std::abs (den) > 1.0e-12) shift = std::clamp (0.5 * (a - cc) / den, -0.5, 0.5);
        }
        return sr / ((double) best + shift);
    }

    Features analyse (const std::vector<float>& input, double sr, const AnalysisOptions& optIn)
    {
        // A note that starts right at the first sample gets 50 ms of silence in front, so it is measured exactly
        // like one that was recorded with a little lead-in.
        AnalysisOptions opt = optIn;
        std::vector<float> padded;
        const std::vector<float>* src = &input;
        {
            float pk = 0.0f;
            for (auto v : input) pk = std::max (pk, std::abs (v));
            const int lead = std::min ((int) input.size(), (int) (0.03 * sr));
            bool early = false;
            for (int i = 0; i < lead && ! early; ++i) early = std::abs (input[(size_t) i]) > pk * 0.03f;
            if (early && pk > 0.0f)
            {
                const int pad = (int) (0.05 * sr);
                padded.assign ((size_t) pad, 0.0f);
                padded.insert (padded.end(), input.begin(), input.end());
                src = &padded;
                if (opt.noteOffSample >= 0) opt.noteOffSample += pad;
            }
        }
        const std::vector<float>& x = *src;

        Features f;
        f.sampleRate = sr;
        const int n = (int) x.size();
        if (n < (int) (0.1 * sr)) return f;

        // ---- envelope, 5 ms frames
        const int hop = std::max (16, (int) std::lround (sr * 0.005));
        const int frames = n / hop;
        const double hopSec = (double) hop / sr;
        std::vector<double> env ((size_t) frames, 0.0);
        double peakSample = 0.0;
        for (int fr = 0; fr < frames; ++fr)
        {
            double s = 0.0;
            const int a = std::max (0, fr * hop - hop * 3 / 2), b = std::min (n, fr * hop + hop * 5 / 2);   // 20 ms: steady even for low bass notes
            for (int i = a; i < b; ++i) { s += (double) x[(size_t) i] * x[(size_t) i]; peakSample = std::max (peakSample, (double) std::abs (x[(size_t) i])); }
            env[(size_t) fr] = std::sqrt (s / std::max (1, b - a));
        }
        const auto peakIt = std::max_element (env.begin(), env.end());
        const double peak = *peakIt;
        f.peakDb = db (peakSample);
        f.clipped = peakSample >= 0.999;
        if (peak < 3.0e-4) return f;     // about -70 dBFS: nothing there
        for (auto& e : env) e /= peak;

        auto firstAbove = [&] (int from, double level)
        {
            for (int fr = std::max (0, from); fr < frames; ++fr) if (env[(size_t) fr] >= level) return fr;
            return frames - 1;
        };
        const int onsetFr = firstAbove (0, 0.03);
        f.onset = onsetFr * hop;
        int endFr = frames - 1;
        while (endFr > onsetFr && env[(size_t) endFr] < 0.003) --endFr;
        f.length = (endFr - onsetFr) * hopSec;

        // The attack's peak: the first local maximum of the smoothed envelope that reaches half the loudest
        // point (detuned oscillators beat, so the loudest point can come much later than the attack).
        std::vector<double> sm ((size_t) frames, 0.0);
        {
            const int r = std::max (1, (int) (0.02 / hopSec));
            double acc = 0.0;
            int cnt = 0;
            for (int fr = 0; fr < frames + r; ++fr)
            {
                if (fr < frames) { acc += env[(size_t) fr]; ++cnt; }
                if (fr - 2 * r - 1 >= 0) { acc -= env[(size_t) (fr - 2 * r - 1)]; --cnt; }
                const int c = fr - r;
                if (c >= 0 && c < frames) sm[(size_t) c] = acc / std::max (1, cnt);
            }
        }
        int peakFr = (int) (peakIt - env.begin());
        {
            const int f50s = [&] { for (int fr = onsetFr; fr < frames; ++fr) if (sm[(size_t) fr] >= 0.5) return fr; return frames - 1; }();
            const int w = std::max (2, (int) (0.025 / hopSec));
            for (int fr = f50s; fr < frames - w; ++fr)
            {
                bool isMax = sm[(size_t) fr] >= 0.5;
                for (int k = 1; k <= w && isMax; ++k)
                    if (sm[(size_t) (fr - std::min (k, fr))] > sm[(size_t) fr] || sm[(size_t) (fr + k)] > sm[(size_t) fr]) isMax = false;
                if (isMax) { peakFr = fr; break; }
            }
        }
        const double peakRef = std::max (1.0e-6, std::max (sm[(size_t) peakFr], env[(size_t) peakFr] * 0.9));
        auto envRel = [&] (int fr) { return env[(size_t) fr] / peakRef; };

        auto firstAboveRel = [&] (int from, double level)
        {
            for (int fr = std::max (0, from); fr < frames; ++fr) if (envRel (fr) >= level) return fr;
            return frames - 1;
        };
        const int f10 = firstAboveRel (onsetFr, 0.1);
        const int f50 = firstAboveRel (onsetFr, 0.5);
        // the end of the attack: where the rise slows down to under 20 dB/s (also works when detuned
        // oscillators start in a trough and the level keeps creeping up afterwards)
        int riseEnd = std::max (f10, std::min (firstAboveRel (onsetFr, 0.9), peakFr));
        {
            const int span = std::max (2, (int) (0.04 / hopSec));
            for (int fr = f10; fr + span < frames && fr < riseEnd; ++fr)
            {
                const double a = std::max (sm[(size_t) fr], 1.0e-9), b = std::max (sm[(size_t) (fr + span)], 1.0e-9);
                if (20.0 * std::log10 (b / a) / (span * hopSec) < 20.0 && env[(size_t) fr] / peakRef > 0.3) { riseEnd = fr; break; }
            }
        }
        const int f90 = riseEnd;
        const double topLevel = std::max (1.0e-6, envRel (riseEnd));
        auto crossingAt = [&] (int fr, double level)
        {
            if (fr <= 0) return 0.0;
            const double a = envRel (fr - 1) / topLevel, b = envRel (fr) / topLevel;
            const double t = b > a ? std::clamp ((level - a) / (b - a), 0.0, 1.0) : 1.0;
            return (fr - 1 + t) * hopSec;
        };
        auto firstAboveTop = [&] (double level)
        {
            for (int fr = onsetFr; fr <= riseEnd; ++fr) if (envRel (fr) / topLevel >= level) return fr;
            return riseEnd;
        };
        f.attack = std::max (0.001, crossingAt (firstAboveTop (0.9), 0.9) - crossingAt (firstAboveTop (0.1), 0.1));

        // ---- key up
        const double holdKnown = opt.expectedHold;
        int offFr;
        if (opt.noteOffSample >= 0)
            offFr = opt.noteOffSample / hop;
        else
        {
            // Look for the bend where the level starts to fall clearly faster than before (the release),
            // then take the last frame that is still at the level before it.
            std::vector<double> e ((size_t) frames);
            for (int fr = 0; fr < frames; ++fr) e[(size_t) fr] = std::max (-80.0, db (env[(size_t) fr]));
            const int back = (int) (0.3 / hopSec), ahead = (int) (0.15 / hopSec), stay = (int) (0.4 / hopSec);
            const int from = onsetFr + (int) ((holdKnown > 0.0 ? 0.45 * holdKnown : 0.15) / hopSec);
            const int to = holdKnown > 0.0 ? std::min (endFr - ahead, onsetFr + (int) (1.9 * holdKnown / hopSec)) : endFr - ahead;
            const int expected = holdKnown > 0.0 ? onsetFr + (int) (holdKnown / hopSec) : -1;
            int best = -1;
            double bestScore = -1.0e9;
            for (int fr = std::max (from, back); fr < to; ++fr)
            {
                if (e[(size_t) fr] < -42.0) continue;
                const double before = (e[(size_t) fr] - e[(size_t) (fr - back)]) / 0.3;
                const double after = (e[(size_t) (fr + ahead)] - e[(size_t) fr]) / 0.15;
                const double drop = before - after;
                if (after > -14.0 || drop < 14.0) continue;
                // it must stay down (not a dip of beating oscillators)
                if (fr + stay < frames && e[(size_t) (fr + stay)] > e[(size_t) fr] - 5.0) continue;
                double score = std::min (drop, 400.0);
                if (expected >= 0) score -= 150.0 * std::abs (fr - expected) * hopSec;
                if (score > bestScore) { bestScore = score; best = fr; }
            }
            if (best >= 0)
            {
                std::vector<double> v;
                for (int fr = std::max (onsetFr, best - (int) (0.35 / hopSec)); fr <= std::max (onsetFr, best - (int) (0.12 / hopSec)); ++fr) v.push_back (e[(size_t) fr]);
                const double ref = median (v);
                // fit the fall (a straight line in dB for any exponential release) and meet it with the level before
                const int limit = std::min (frames - 4, best + ahead + 2);
                int f3 = std::max (onsetFr, best - (int) (0.25 / hopSec));
                while (f3 < limit && ! (e[(size_t) f3] < ref - 3.0 && e[(size_t) f3 + 3] < ref - 3.5)) ++f3;
                int f15 = f3;
                const int far = std::min (frames - 1, f3 + (int) (0.6 / hopSec));
                while (f15 < far && e[(size_t) f15] > ref - 15.0) ++f15;
                const double slope = f15 > f3 ? (e[(size_t) f15] - e[(size_t) f3]) / (f15 - f3) : 0.0;   // dB per frame
                double start = (double) f3;
                if (slope < -0.05) start = f3 - (e[(size_t) f3] - ref) / slope;
                offFr = std::max (onsetFr + 1, (int) std::lround (std::clamp (start, (double) (f3 - (int) (0.3 / hopSec)), (double) f3)));
            }
            else
                offFr = holdKnown > 0.0 ? expected : (onsetFr + endFr) / 2;
        }
        offFr = std::clamp (offFr, onsetFr + 1, frames - 1);
        f.noteOff = offFr * hop;

        // ---- sustain, decay, release
        {
            const int a = std::max (f90, offFr - (int) (0.5 / hopSec));
            const int b = std::max (a + 1, offFr - (int) (0.05 / hopSec));
            std::vector<double> v;
            for (int fr = a; fr < b && fr < frames; ++fr) v.push_back (envRel (fr));
            double level = v.empty() ? envRel (offFr) : median (v);
            level = std::max (level, 0.001);
            f.sustainDb = std::clamp (db (level), -60.0, 6.0);
            f.hasRelease = f.sustainDb > -30.0;

            if (f.sustainDb < -1.5)
            {
                const double target = level + (1.0 - level) * 0.1;
                int fr = peakFr;
                while (fr < offFr && sm[(size_t) fr] / peakRef > target) ++fr;
                f.decay = fr < offFr ? (fr - peakFr) * hopSec : (offFr - peakFr) * hopSec * 1.5;
            }
            f.decay = std::max (f.decay, 0.005);

            if (f.hasRelease)
            {
                const double absLevel = level * peakRef;
                int fr = std::max (onsetFr, offFr - 2);
                while (fr < frames - 1 && env[(size_t) fr] > absLevel * 0.1) ++fr;
                f.release = std::max (0.005, (fr - offFr) * hopSec);
            }
        }

        // ---- a steady stretch for the tone
        int segA, segB;
        const int steadyFrom = std::max (f90, peakFr) + (int) (0.04 / hopSec);
        const double heldFor = (offFr - steadyFrom) * hopSec;
        if (f.hasRelease && heldFor > 0.35)
        {
            segB = offFr - (int) (0.06 / hopSec);
            segA = std::max (steadyFrom, segB - (int) (0.9 / hopSec));
        }
        else
        {
            segA = f90;
            segB = std::min (endFr, f90 + (int) (0.15 / hopSec));
        }
        segB = std::max (segB, segA + (int) (0.04 / hopSec));
        segB = std::min (segB, frames - 1);
        const int s0 = segA * hop, s1 = std::min (n, segB * hop + hop);
        const int segLen = std::max (256, s1 - s0);
        f.hasSteady = (segLen / sr) >= 0.33;

        // ---- pitch
        {
            const int len = std::min (segLen, 6144);
            const int start = s0 + (segLen - len) / 2;
            if (start >= 0 && start + len <= n) f.f0 = detectPitch (&x[(size_t) start], len, sr);
            if (f.f0 > 0.0) f.midi = 69.0 + 12.0 * std::log2 (f.f0 / 440.0);
        }

        // ---- harmonics, brightness, noise
        const int specLen = std::min (segLen, 16384);
        const int specStart = s0 + (segLen - specLen) / 2;
        const int fftN = std::min (65536, nextPow2 (std::max (specLen * 2, 8192)));
        const auto mag = spectrum (x, specStart, specLen, fftN);
        const double binHz = sr / fftN;
        for (auto& h : f.harmonicsDb) h = -90.0;
        if (f.f0 > 0.0)
        {
            const double width = 0.25 * f.f0;
            const int count = std::min (32, (int) (std::min (16000.0, 0.45 * sr) / f.f0));
            f.harmonicCount = count;
            double amps[32] {}, total = 0.0, harmonic = 0.0, maxA = 0.0;
            for (int k = 1; k <= count; ++k)
            {
                const double e = bandEnergy (mag, binHz, k * f.f0, width);
                amps[k - 1] = std::sqrt (e);
                harmonic += e;
                maxA = std::max (maxA, amps[k - 1]);
            }
            for (int k = count + 1; k * f.f0 < std::min (16000.0, 0.45 * sr); ++k) harmonic += bandEnergy (mag, binHz, k * f.f0, width);
            const int lo = std::max (1, (int) (40.0 / binHz));
            const int hi = std::min ((int) mag.size() - 1, (int) (std::min (16000.0, 0.45 * sr) / binHz));
            for (int b = lo; b <= hi; ++b) total += mag[(size_t) b] * mag[(size_t) b];
            const double between = std::max (0.0, total - harmonic);
            f.noiseDb = std::clamp (10.0 * std::log10 ((between + 1.0e-12) / (total + 1.0e-12)), -60.0, 0.0);

            double num = 0.0, den = 0.0;
            for (int k = 1; k <= count; ++k)
            {
                f.harmonicsDb[k - 1] = std::max (-90.0, db (amps[k - 1] / std::max (maxA, 1.0e-12)));
                num += k * amps[k - 1];
                den += amps[k - 1];
            }
            f.brightness = den > 0.0 ? num / den : 1.0;

            double even = 1.0e-9 * maxA * maxA, odd = 1.0e-9 * maxA * maxA;
            for (int k = 2; k <= std::min (12, count); k += 2) even += amps[k - 1] * amps[k - 1];
            for (int k = 3; k <= std::min (13, count); k += 2) odd += amps[k - 1] * amps[k - 1];
            f.evenOdd = std::clamp (10.0 * std::log10 (even / odd), -40.0, 10.0);
            f.tilt = count >= 3 ? std::clamp (f.harmonicsDb[2] - f.harmonicsDb[0], -60.0, 15.0) : -60.0;

            // resonance: the biggest bump of a harmonic above the line between its neighbours (same parity for
            // hollow waves). Missing harmonics (the holes of a pulse wave) are no neighbours.
            const int step = f.evenOdd < -15.0 ? 2 : 1;
            auto d = [&] (int k) { return f.harmonicsDb[k - 1]; };
            auto hole = [&] (int k)
            {
                const double l = k > 1 ? d (k - 1) : d (k + 1), r = k < count ? d (k + 1) : d (k - 1);
                return d (k) < std::min (l, r) - 15.0 || d (k) < -70.0;
            };
            double bump = 0.0;
            for (int k = 1 + step; k <= count; k += step)
            {
                if (d (k) < -40.0 || hole (k)) continue;
                for (int span : { step, 2 * step })
                {
                    const int lo = k - span, hi = k + span;
                    if (lo < 1 || hi > count || hole (lo) || hole (hi)) continue;
                    const double x = (std::log2 ((double) k) - std::log2 ((double) lo)) / (std::log2 ((double) hi) - std::log2 ((double) lo));
                    bump = std::max (bump, d (k) - (d (lo) + (d (hi) - d (lo)) * x));
                }
            }
            f.resonance = std::min (bump, 30.0);
        }
        else
        {
            f.brightness = std::max (1.0, centroidHz (mag, binHz) / 100.0);
        }

        // ---- brightness over time (filter envelope) and the display curves
        const double ref = f.f0 > 0.0 ? f.f0 : 100.0;
        {
            int win = sr > 60000.0 ? 2048 : 1024;
            if (f.f0 > 0.0 && f.f0 < 110.0) win *= 2;    // low notes need a longer look
            const int step = 4;     // every 20 ms, every 5 ms around the attack
            const int fineUntil = onsetFr + (int) (0.5 / hopSec);
            f.env.assign ((size_t) frames, 0.0f);
            f.bright.assign ((size_t) frames, 0.0f);
            for (int fr = 0; fr < frames; ++fr) f.env[(size_t) fr] = (float) std::min (1.5, envRel (fr));
            float last = 0.0f;
            for (int fr = 0; fr < frames; ++fr)
            {
                if (fr % step == 0 || (fr >= onsetFr && fr < fineUntil))
                {
                    last = 0.0f;
                    if (env[(size_t) fr] >= 0.05)
                    {
                        const auto m = spectrum (x, fr * hop + hop / 2 - win / 2, win, win);
                        last = (float) (centroidHz (m, sr / win) / ref);
                    }
                }
                f.bright[(size_t) fr] = last;
            }
            f.frameSeconds = hopSec;

            auto medianBright = [&] (int a, int b)
            {
                std::vector<double> v;
                for (int fr = std::max (0, a); fr <= b && fr < frames; ++fr)
                    if (f.bright[(size_t) fr] > 0.0f) v.push_back (f.bright[(size_t) fr]);
                return median (v);
            };
            // the brightest moment around the attack (3 frames smoothed)
            double early = 0.0;
            int earlyFr = f50;
            for (int fr = std::max (onsetFr, f10); fr <= f90 + (int) (0.05 / hopSec) && fr + 2 < frames; ++fr)
            {
                double v3[3] = { f.bright[(size_t) fr], f.bright[(size_t) fr + 1], f.bright[(size_t) fr + 2] };
                std::sort (v3, v3 + 3);
                if (env[(size_t) fr + 1] / peakRef >= 0.2 && v3[1] > early) { early = v3[1]; earlyFr = fr + 1; }
            }
            int lateA = segA, lateB = segB;
            if (! f.hasRelease)
            {
                // a sound that dies away: the last audible part
                int last5 = f90;
                for (int fr = f90; fr < frames; ++fr) if (env[(size_t) fr] >= 0.08) last5 = fr;
                lateB = last5;
                lateA = std::max (f90 + (int) (0.05 / hopSec), lateB - (int) (0.15 / hopSec));
            }
            const double late = medianBright (lateA, lateB);
            if (early > 0.0 && late > 0.0)
            {
                f.filterEnv = std::clamp (std::log2 (early / late), -1.0, 6.0);
                if (f.filterEnv > 0.2)
                {
                    const double half = late * std::pow (2.0, f.filterEnv * 0.5);
                    int fr = earlyFr;
                    while (fr < frames && (f.bright[(size_t) fr] <= 0.0f || f.bright[(size_t) fr] > half)) ++fr;
                    f.filterDecay = std::max (0.01, (fr - onsetFr) * hopSec);
                }
            }
        }

        // ---- vibrato and detune (need a steady stretch)
        if (f.hasSteady && f.f0 > 0.0)
        {
            const int w = (int) std::min (2048.0, std::max (512.0, 3.0 * sr / f.f0));
            const int stepS = (int) (0.01 * sr);
            std::vector<double> cents;
            for (int p = s0; p + w + (int) (1.25 * sr / f.f0) + 2 < s1; p += stepS)
            {
                const double hz = pitchNear (&x[(size_t) p], w, sr, f.f0);
                if (hz > 0.0) cents.push_back (1200.0 * std::log2 (hz / f.f0));
            }
            if (cents.size() >= 12)
            {
                // remove a slow drift, then measure the wobble
                const double m = (double) cents.size();
                double sx = 0, sy = 0, sxx = 0, sxy = 0;
                for (size_t i = 0; i < cents.size(); ++i) { sx += i; sy += cents[i]; sxx += (double) i * i; sxy += i * cents[i]; }
                const double slope = (m * sxy - sx * sy) / std::max (1.0e-9, m * sxx - sx * sx);
                const double icpt = (sy - slope * sx) / m;
                std::vector<double> res (cents.size());
                double var = 0.0;
                for (size_t i = 0; i < cents.size(); ++i) { res[i] = cents[i] - (icpt + slope * i); var += res[i] * res[i]; }
                f.vibDepth = std::sqrt (2.0 * var / m);
                // rate: the strongest repeat of the wobble between 2 and 12 Hz (frames are 10 ms apart)
                f.vibRate = 0.0;
                if (f.vibDepth >= 4.0)
                {
                    auto acAt = [&] (int lag)
                    {
                        double c = 0.0, n1 = 0.0, n2 = 0.0;
                        for (size_t i = 0; i + (size_t) lag < res.size(); ++i) { c += res[i] * res[i + (size_t) lag]; n1 += res[i] * res[i]; n2 += res[i + (size_t) lag] * res[i + (size_t) lag]; }
                        return c / std::sqrt (std::max (1.0e-12, n1 * n2));
                    };
                    // the first clear repeat (not a multiple of it)
                    double bestC = 0.0;
                    int bestLag = 0;
                    for (int lag = 8; lag <= 50 && lag + 1 < (int) res.size() - 4; ++lag)
                    {
                        const double c = acAt (lag);
                        if (c > 0.25 && c >= acAt (lag - 1) && c >= acAt (lag + 1)) { bestC = c; bestLag = lag; break; }
                    }
                    if (bestLag > 0 && bestC > 0.2)
                    {
                        // parabolic refinement
                        auto ac = [&] (int lag)
                        {
                            double c = 0.0, n1 = 0.0, n2 = 0.0;
                            for (size_t i = 0; i + (size_t) lag < res.size(); ++i) { c += res[i] * res[i + (size_t) lag]; n1 += res[i] * res[i]; n2 += res[i + (size_t) lag] * res[i + (size_t) lag]; }
                            return c / std::sqrt (std::max (1.0e-12, n1 * n2));
                        };
                        const double a0 = ac (bestLag - 1), a1 = bestC, a2 = ac (bestLag + 1);
                        const double den = a0 - 2.0 * a1 + a2;
                        const double sh = std::abs (den) > 1.0e-9 ? std::clamp (0.5 * (a0 - a2) / den, -0.5, 0.5) : 0.0;
                        f.vibRate = 100.0 / ((double) bestLag + sh);
                    }
                }
            }

            // beating of harmonics 2..8 across 40 ms frames
            const int win = nextPow2 ((int) (0.08 * sr));
            std::vector<std::vector<double>> perK (8);
            for (int p = s0; p + win <= s1; p += (int) (0.02 * sr))
            {
                const auto m = spectrum (x, p, win, win);
                const double bHz = sr / win;
                for (int k = 2; k <= 8; ++k)
                    if (k * f.f0 < 0.45 * sr)
                        perK[(size_t) k - 1].push_back (10.0 * std::log10 (bandEnergy (m, bHz, k * f.f0, 0.3 * f.f0) + 1.0e-14));
            }
            double sum = 0.0;
            int used = 0;
            for (int k = 2; k <= 8; ++k)
            {
                const auto& v = perK[(size_t) k - 1];
                if (v.size() < 6 || f.harmonicsDb[k - 1] < -40.0) continue;
                const double mean = std::accumulate (v.begin(), v.end(), 0.0) / (double) v.size();
                double var = 0.0;
                for (auto d : v) var += (d - mean) * (d - mean);
                sum += std::sqrt (var / (double) v.size());
                ++used;
            }
            f.motion = used > 0 ? sum / used : 0.0;
        }

        // the display curves: a little calmer than the raw frames (the numbers above are already measured)
        {
            std::vector<float> e2 = f.env, b2 = f.bright;
            for (size_t i = 1; i + 1 < e2.size(); ++i) f.env[i] = (e2[i - 1] + e2[i] + e2[i + 1]) / 3.0f;
            for (size_t i = 2; i + 2 < b2.size(); ++i)
            {
                float v[5] = { b2[i - 2], b2[i - 1], b2[i], b2[i + 1], b2[i + 2] };
                if (v[2] <= 0.0f) continue;
                std::sort (v, v + 5);
                int k = 0;
                while (k < 5 && v[k] <= 0.0f) ++k;
                f.bright[i] = v[k + (5 - k) / 2];
            }
        }

        f.ok = true;
        return f;
    }
}
