// R3PL1C4 core tests: the reference synth, the analysis and the tips, without JUCE.
#include <cmath>
#include <cstdio>
#include <string>

#include "Analysis.h"
#include "Challenges.h"
#include "Score.h"
#include "Synth.h"

using namespace r3;
static int fails = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static Features targetOf (const Patch& p, double sr = 48000.0)
{
    int off = 0;
    auto a = render (p, sr, &off);
    AnalysisOptions o;
    o.noteOffSample = off;
    return analyse (a, sr, o);
}

// An attempt as it comes in from a synth: some silence first, a little hum and hiss, the key-up unknown.
static Features attemptOf (const Patch& p, double sr = 48000.0, float gain = 0.6f, uint32_t seed = 7)
{
    auto a = render (p, sr, nullptr, seed);
    std::vector<float> x ((size_t) (0.137 * sr), 0.0f);
    x.insert (x.end(), a.begin(), a.end());
    x.resize (x.size() + (size_t) (0.4 * sr), 0.0f);
    uint32_t r = seed;
    for (size_t i = 0; i < x.size(); ++i)
    {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        x[i] = x[i] * gain + 0.0003f * ((float) (r & 0xffff) / 32768.0f - 1.0f) + 0.0002f * (float) std::sin (2.0 * 3.14159265 * 50.0 * i / sr);
    }
    AnalysisOptions o;
    o.expectedHold = p.hold;
    return analyse (x, sr, o);
}

static bool topTipIs (const Result& r, Dim d, int dir)
{
    if (r.tips.empty()) return false;
    for (size_t i = 0; i < r.tips.size() && i < 2; ++i)
        if (r.tips[i].dim == d && (dir == 0 || r.tips[i].direction == dir)) return true;
    return false;
}

static void dump (const char* what, const Result& r)
{
    std::printf ("  %-28s match %5.1f  ", what, r.match);
    for (size_t i = 0; i < r.tips.size() && i < 3; ++i) std::printf ("| %s ", r.tips[i].text.c_str());
    std::printf ("\n");
}

int main()
{
    const auto& all = challenges();
    CHECK (all.size() == 32);

    // 1. every target against itself, as an attempt with lead-in, noise and unknown key-up
    for (const auto& c : all)
    {
        const auto t = targetOf (c.patch);
        CHECK (t.ok);
        CHECK (std::abs (t.midi - c.patch.note) < 0.3);
        const auto r = compare (t, attemptOf (c.patch), c.level);
        const double need = c.level >= 4 ? 82.0 : 94.0;
        if (r.match < need)
        {
            std::printf ("  self %s: %.1f\n", c.name.c_str(), r.match);
            for (auto& d : r.dims) if (d.scored && d.score < 90) std::printf ("      %s %.0f  %s | %s\n", dimName (d.dim), d.score, d.target.c_str(), d.yours.c_str());
        }
        // the same sound, just played in another octave: only pitch suffers, and the tip says so
        if (c.level == 1)
        {
            auto up = c.patch; up.note += 12;
            const auto ro = compare (t, attemptOf (up), 1);
            CHECK (ro.tips.size() > 0 && ro.tips[0].dim == Dim::pitch);
        }
        CHECK (r.match >= need);
    }

    auto base = [] { Patch p; p.wave = Wave::saw; p.cutoff = 6.0f; p.attack = 0.004f; p.sustain = 1.0f; p.release = 0.15f; return p; };

    // 2. pitch: one octave down
    {
        auto t = base(); auto a = t; a.note -= 12;
        const auto r = compare (targetOf (t), attemptOf (a), 1);
        dump ("octave low", r);
        CHECK (topTipIs (r, Dim::pitch, 1));
        CHECK (r.tips[0].text.find ("octave too low") != std::string::npos);
    }
    // 3./4. cutoff
    {
        auto t = base(); auto a = t; a.cutoff = t.cutoff * 2.8f;
        auto r = compare (targetOf (t), attemptOf (a), 1);
        dump ("filter too open", r);
        CHECK (topTipIs (r, Dim::brightness, -1));
        CHECK (r.match < 80.0);
        a.cutoff = t.cutoff / 2.8f;
        r = compare (targetOf (t), attemptOf (a), 1);
        dump ("filter too closed", r);
        CHECK (topTipIs (r, Dim::brightness, 1));
    }
    // 5. wave
    {
        auto t = base(); t.cutoff = 20.0f; auto a = t; a.wave = Wave::square;
        auto r = compare (targetOf (t), attemptOf (a), 1);
        dump ("square for a saw", r);
        CHECK (topTipIs (r, Dim::wave, 0));
        t.wave = Wave::square; a.wave = Wave::saw;
        r = compare (targetOf (t), attemptOf (a), 1);
        dump ("saw for a square", r);
        CHECK (topTipIs (r, Dim::wave, 0));
        t.wave = Wave::sine; a.wave = Wave::saw; a.cutoff = 20.0f;
        r = compare (targetOf (t), attemptOf (a), 1);
        dump ("saw for a sine", r);
        CHECK (r.match < 60.0);
    }
    // 6. attack
    {
        auto t = base(); t.attack = 0.35f; auto a = base();
        auto r = compare (targetOf (t), attemptOf (a), 2);
        dump ("attack too short", r);
        CHECK (topTipIs (r, Dim::attack, 1));
        r = compare (targetOf (a), attemptOf (t), 2);
        dump ("attack too long", r);
        CHECK (topTipIs (r, Dim::attack, -1));
        // level 1 ignores the envelope
        r = compare (targetOf (t), attemptOf (a), 1);
        CHECK (r.match > 90.0);
    }
    // 7. sustain
    {
        auto t = base(); t.sustain = 0.0f; t.decay = 0.4f; auto a = base();
        auto r = compare (targetOf (t), attemptOf (a), 2);
        dump ("sustain too high", r);
        CHECK (topTipIs (r, Dim::body, -1));
    }
    // 8. release
    {
        auto t = base(); t.release = 0.08f; auto a = t; a.release = 0.9f;
        auto r = compare (targetOf (t), attemptOf (a), 2);
        dump ("release too long", r);
        CHECK (topTipIs (r, Dim::release, -1));
        r = compare (targetOf (a), attemptOf (t), 2);
        dump ("release too short", r);
        CHECK (topTipIs (r, Dim::release, 1));
    }
    // 9. resonance
    {
        auto t = base(); t.cutoff = 5.0f; t.resonance = 0.88f; auto a = t; a.resonance = 0.0f;
        auto r = compare (targetOf (t), attemptOf (a), 2);
        dump ("more resonance", r);
        bool found = false;
        for (auto& tp : r.tips) if (tp.dim == Dim::resonance && tp.direction == 1) found = true;
        CHECK (found);
    }
    // 10. filter envelope
    {
        auto t = base(); t.cutoff = 2.0f; t.envAmount = 3.0f; t.fDecay = 0.25f; auto a = base(); a.cutoff = 2.0f;
        auto r = compare (targetOf (t), attemptOf (a), 3);
        dump ("add filter env", r);
        bool found = false;
        for (auto& tp : r.tips) if (tp.dim == Dim::filterEnv && tp.direction == 1) found = true;
        CHECK (found);
    }
    // 11. vibrato
    {
        auto t = base(); t.vibDepth = 20.0f; t.vibRate = 5.5f; auto a = base();
        auto r = compare (targetOf (t), attemptOf (a), 3);
        dump ("add vibrato", r);
        CHECK (topTipIs (r, Dim::vibrato, 1));
        CHECK (targetOf (t).vibRate > 4.8 && targetOf (t).vibRate < 6.2);
        CHECK (std::abs (targetOf (t).vibDepth - 20.0) < 5.0);
    }
    // 12. noise
    {
        auto t = base(); t.noise = 0.6f; auto a = base();
        auto r = compare (targetOf (t), attemptOf (a), 3);
        dump ("add noise", r);
        bool found = false;
        for (auto& tp : r.tips) if (tp.dim == Dim::noise && tp.direction == 1) found = true;
        CHECK (found);
    }
    // 13. detune
    {
        auto t = base(); t.cutoff = 12.0f; t.osc2Mix = 1.0f; t.detune = 12.0f; auto a = t; a.osc2Mix = 0.0f;
        auto r = compare (targetOf (t), attemptOf (a), 4);
        dump ("add detune", r);
        bool found = false;
        for (auto& tp : r.tips) if (tp.dim == Dim::detune && tp.direction == 1) found = true;
        CHECK (found);
    }
    // 14. endless targets
    for (int level = 1; level <= 4; ++level)
        for (uint32_t seed = 1; seed <= 6; ++seed)
        {
            const auto c = randomChallenge (level, seed);
            const auto t = targetOf (c.patch);
            CHECK (t.ok);
            const auto r = compare (t, attemptOf (c.patch, 48000.0, 0.5f, seed + 3), level);
            if (r.match < 80.0) std::printf ("  endless L%d #%u %s: %.1f (%s)\n", level, seed, c.name.c_str(), r.match, c.hint.c_str());
            CHECK (r.match >= 80.0);
        }
    // 15. silence
    {
        std::vector<float> quiet (48000, 0.0f);
        const auto r = compare (targetOf (base()), analyse (quiet, 48000.0), 1);
        CHECK (! r.ok && ! r.problem.empty());
    }
    // 16. other sample rates
    {
        const auto& c = all[9];
        const auto r1 = compare (targetOf (c.patch, 44100.0), attemptOf (c.patch, 44100.0), 2);
        const auto r2 = compare (targetOf (c.patch, 96000.0), attemptOf (c.patch, 96000.0), 2);
        CHECK (r1.match > 92.0 && r2.match > 92.0);
    }
    // 17. levels
    CHECK (dimInLevel (Dim::brightness, 1) && ! dimInLevel (Dim::attack, 1) && dimInLevel (Dim::attack, 2) && ! dimInLevel (Dim::detune, 3));
    CHECK (starsFor (95) == 3 && starsFor (86) == 2 && starsFor (76) == 1 && starsFor (60) == 0);
    CHECK (noteName (48) == "C3" && noteName (61) == "C#4");

    std::printf (fails == 0 ? "Core tests passed.\n" : "Core tests FAILED (%d).\n", fails);
    return fails == 0 ? 0 : 1;
}
