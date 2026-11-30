#include "Challenges.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace r3
{
    namespace
    {
        struct P : Patch
        {
            P& w (Wave v) { wave = v; return *this; }
            P& n (int v) { note = v; return *this; }
            P& cut (float v, float res = 0.0f) { cutoff = v; resonance = res; return *this; }
            P& adsr (float a, float d, float s, float r) { attack = a; decay = d; sustain = s; release = r; return *this; }
            P& fenv (float amt, float dec) { envAmount = amt; fDecay = dec; return *this; }
            P& vib (float rate, float depth) { vibRate = rate; vibDepth = depth; return *this; }
            P& nz (float v) { noise = v; return *this; }
            P& dt (float mix, float cents) { osc2Mix = mix; detune = cents; return *this; }
            P& sb (float v) { sub = v; return *this; }
            P& hd (float v) { hold = v; return *this; }
        };

        P base() { P p; p.adsr (0.004f, 0.3f, 1.0f, 0.12f); p.cutoff = 16.0f; return p; }

        Challenge make (const char* id, const char* name, const char* blurb, int level, const P& p, const char* hint = nullptr)
        {
            Challenge c;
            c.id = id; c.name = name; c.blurb = blurb; c.level = level; c.patch = p;
            c.hint = hint != nullptr ? std::string (hint) : describe (p, level);
            return c;
        }

        std::string fmt (const char* f, double v)
        {
            char b[96];
            std::snprintf (b, sizeof (b), f, v);
            return b;
        }

        std::string secs (double s) { return s >= 1.0 ? fmt ("%.1f s", s) : fmt ("%.0f ms", s * 1000.0); }

        struct Rng
        {
            uint32_t s;
            float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s & 0xffffff) / 16777216.0f; }
            float range (float a, float b) { return a + (b - a) * next(); }
            float logRange (float a, float b) { return a * std::pow (b / a, next()); }
            bool chance (float p) { return next() < p; }
        };
    }

    const LevelInfo& levelInfo (int level)
    {
        static const LevelInfo infos[] = {
            { "BASICS", "Pitch · Waveform · Brightness",
              "Pick the right wave and set the filter. Envelopes don't count yet." },
            { "SHAPE",  "+ Attack · Decay / Sustain · Release · Resonance",
              "Now the amp envelope and the filter's resonance count too." },
            { "MOTION", "+ Filter envelope · Vibrato · Noise",
              "Sounds that move: filter envelopes, LFO vibrato, breath." },
            { "PRO",    "+ Detune · everything",
              "Full patches: two oscillators, every envelope, every detail." },
        };
        return infos[std::clamp (level, 1, numLevels) - 1];
    }

    std::string describe (const Patch& p, int level)
    {
        static const char* waves[] = { "Sine", "Triangle", "Saw", "Square", "Narrow pulse (25 %)" };
        std::string s = waves[(int) p.wave];
        s += " wave";
        if (p.osc2Mix > 0.05f && level >= 4) s += fmt (" + a second one detuned %.0f cents", p.detune);
        if (p.sub > 0.05f) s += ", sub oscillator";
        const double hz = noteHz (p.note) * p.cutoff;
        s += hz >= 1000.0 ? fmt (" · cutoff about %.1f kHz", hz / 1000.0) : fmt (" · cutoff about %.0f Hz", hz);
        if (p.cutoff >= 24.0f) s += " (wide open)";
        if (level >= 2)
        {
            if (p.resonance > 0.3f) s += p.resonance > 0.7f ? ", lots of resonance" : ", some resonance";
            s += " · attack " + secs (p.attack);
            if (p.sustain < 0.95f) s += ", decay " + secs (p.decay) + fmt (", sustain %.0f %%", p.sustain * 100.0);
            else s += ", full sustain";
            s += ", release " + secs (p.release);
        }
        if (level >= 3)
        {
            if (p.envAmount > 0.2f) s += fmt (" · filter envelope +%.1f octaves", p.envAmount) + ", decay " + secs (p.fDecay);
            if (p.vibDepth > 3.0f) s += fmt (" · vibrato %.1f Hz", p.vibRate) + fmt (", %.0f cents", p.vibDepth);
            if (p.noise > 0.05f) s += p.noise > 0.4f ? " · plenty of noise" : " · a little noise";
        }
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        s += std::string (" · note ") + names[p.note % 12] + std::to_string (p.note / 12 - 1);
        return s;
    }

    const std::vector<Challenge>& challenges()
    {
        static const std::vector<Challenge> all = []
        {
            std::vector<Challenge> v;
            // ---------------- LEVEL 1 · BASICS
            v.push_back (make ("L1-01", "First Light", "Buzzy and bright, nothing in the way. The classic starting point of every synth.", 1,
                               base().w (Wave::saw).cut (40.0f)));
            v.push_back (make ("L1-02", "Hollow Reed", "Woody and hollow, like a clarinet in a small room.", 1,
                               base().w (Wave::square).cut (10.0f)));
            v.push_back (make ("L1-03", "Round Bottom", "A pure, round bass you feel more than hear.", 1,
                               base().w (Wave::sine).n (36).cut (40.0f)));
            v.push_back (make ("L1-04", "Soft Glass", "Gentle and smooth, a little hollow, high up.", 1,
                               base().w (Wave::triangle).n (60).cut (24.0f)));
            v.push_back (make ("L1-05", "Under the Blanket", "Full of harmonics, but someone put a blanket over it.", 1,
                               base().w (Wave::saw).cut (3.0f)));
            v.push_back (make ("L1-06", "Nasal", "Thin and nasal, a bit like an old video game.", 1,
                               base().w (Wave::pulse).cut (24.0f)));
            v.push_back (make ("L1-07", "Dark Square", "Low, dark and hollow. A dub bass.", 1,
                               base().w (Wave::square).n (36).cut (3.0f)));
            v.push_back (make ("L1-08", "Bright Lead", "Up high, cutting and bright, ready for a solo.", 1,
                               base().w (Wave::saw).n (60).cut (14.0f)));

            // ---------------- LEVEL 2 · SHAPE
            v.push_back (make ("L2-01", "Slow Bloom", "Fades in like morning light, and lingers after you let go.", 2,
                               base().w (Wave::saw).cut (6.0f).adsr (0.6f, 0.3f, 1.0f, 0.7f)));
            v.push_back (make ("L2-02", "Pluck", "A short pluck that dies away by itself.", 2,
                               base().w (Wave::saw).cut (8.0f).adsr (0.002f, 0.35f, 0.0f, 0.2f)));
            v.push_back (make ("L2-03", "Organ Key", "On and off like a switch: instant start, instant stop.", 2,
                               base().w (Wave::square).cut (12.0f).adsr (0.002f, 0.1f, 1.0f, 0.02f)));
            v.push_back (make ("L2-04", "Rubber Bass", "Bouncy and round, it settles a little after the hit.", 2,
                               base().w (Wave::square).n (36).cut (3.5f, 0.6f).adsr (0.003f, 0.45f, 0.45f, 0.08f)));
            v.push_back (make ("L2-05", "Squelch", "A singing peak right at the edge of the filter.", 2,
                               base().w (Wave::saw).cut (5.0f, 0.85f)));
            v.push_back (make ("L2-06", "Pad Swell", "Soft, slow and wide. It takes its time both ways.", 2,
                               base().w (Wave::triangle).cut (16.0f).adsr (1.0f, 0.4f, 1.0f, 1.2f).hd (2.2f)));
            v.push_back (make ("L2-07", "Blip", "A tiny percussive blip, gone in a moment.", 2,
                               base().w (Wave::pulse).n (60).cut (10.0f).adsr (0.002f, 0.14f, 0.0f, 0.1f)));
            v.push_back (make ("L2-08", "Wah Peak", "A vowel-like peak with a soft start and a long tail.", 2,
                               base().w (Wave::saw).cut (4.0f, 0.9f).adsr (0.06f, 0.3f, 1.0f, 0.45f)));

            // ---------------- LEVEL 3 · MOTION
            v.push_back (make ("L3-01", "Classic Pluck", "It starts bright and closes fast, like a plucked string.", 3,
                               base().w (Wave::saw).cut (2.0f).fenv (3.0f, 0.25f).adsr (0.002f, 0.7f, 0.25f, 0.25f)));
            v.push_back (make ("L3-02", "Brass Stab", "A brassy blat: a bright bite that relaxes.", 3,
                               base().w (Wave::saw).cut (3.0f).fenv (2.0f, 0.4f).adsr (0.04f, 0.4f, 0.8f, 0.2f)));
            v.push_back (make ("L3-03", "Flute", "Airy and soft, with a breath and a singer's wobble.", 3,
                               base().w (Wave::triangle).n (60).cut (6.0f).nz (0.25f).adsr (0.08f, 0.3f, 1.0f, 0.15f).vib (5.0f, 12.0f)));
            v.push_back (make ("L3-04", "Bowed", "A bowed string: slow bow, warm vibrato.", 3,
                               base().w (Wave::saw).cut (8.0f).adsr (0.15f, 0.3f, 1.0f, 0.3f).vib (5.5f, 18.0f)));
            v.push_back (make ("L3-05", "Breath Pad", "Dark and hollow, with a lot of air in it.", 3,
                               base().w (Wave::square).cut (4.0f).nz (0.55f).adsr (0.5f, 0.3f, 1.0f, 0.8f).hd (2.0f)));
            v.push_back (make ("L3-06", "Acid Drop", "A squelchy bass that snaps open and quacks.", 3,
                               base().w (Wave::saw).n (36).cut (2.0f, 0.85f).fenv (3.0f, 0.18f).adsr (0.002f, 0.3f, 0.6f, 0.08f)));
            v.push_back (make ("L3-07", "Siren Lead", "A wailing lead with a fast, wide wobble.", 3,
                               base().w (Wave::square).n (60).cut (14.0f).vib (7.0f, 30.0f).adsr (0.01f, 0.3f, 1.0f, 0.2f)));
            v.push_back (make ("L3-08", "Bowed Glass", "Glassy and soft, slowly fading in, a hint of air.", 3,
                               base().w (Wave::triangle).cut (10.0f).nz (0.12f).adsr (0.4f, 0.3f, 1.0f, 0.5f).vib (4.0f, 8.0f)));

            // ---------------- LEVEL 4 · PRO
            v.push_back (make ("L4-01", "Wide Saw", "Two saws that shimmer against each other. Big and open.", 4,
                               base().w (Wave::saw).n (60).dt (0.5f, 12.0f).cut (12.0f).adsr (0.01f, 0.3f, 1.0f, 0.4f).hd (1.8f)));
            v.push_back (make ("L4-02", "Analog Strings", "A slow, warm string machine with a gentle chorus.", 4,
                               base().w (Wave::saw).n (60).dt (0.5f, 9.0f).cut (5.0f).adsr (0.35f, 0.3f, 1.0f, 0.7f).vib (5.0f, 6.0f).hd (2.0f)));
            v.push_back (make ("L4-03", "Fat Bass", "Heavy, thick and punchy, with a little snap at the start.", 4,
                               base().w (Wave::saw).n (36).dt (0.5f, 6.0f).cut (3.0f).fenv (1.5f, 0.2f).adsr (0.002f, 0.4f, 0.6f, 0.08f)));
            v.push_back (make ("L4-04", "Poly Brass", "An 80s brass section: thick, bright on the attack.", 4,
                               base().w (Wave::saw).n (55).dt (0.5f, 10.0f).cut (2.5f).fenv (2.2f, 0.35f).adsr (0.06f, 0.4f, 0.85f, 0.25f)));
            v.push_back (make ("L4-05", "Rave Pulse", "Two nasal pulses fighting each other. Loud and wide.", 4,
                               base().w (Wave::pulse).dt (0.5f, 18.0f).cut (12.0f).adsr (0.005f, 0.3f, 1.0f, 0.3f)));
            v.push_back (make ("L4-06", "Chorus Pad", "Dark, hollow and wide. It breathes in and out slowly.", 4,
                               base().w (Wave::square).n (55).dt (0.5f, 11.0f).cut (5.0f).adsr (0.8f, 0.4f, 1.0f, 1.0f).hd (2.2f)));
            v.push_back (make ("L4-07", "Sweep Pluck", "A resonant sweep that rings down after the hit.", 4,
                               base().w (Wave::saw).dt (0.5f, 10.0f).cut (2.2f, 0.7f).fenv (3.0f, 0.45f).adsr (0.002f, 0.6f, 0.4f, 0.3f)));
            v.push_back (make ("L4-08", "Final Boss", "Everything at once. Take it apart piece by piece.", 4,
                               base().w (Wave::square).n (52).dt (0.5f, 12.0f).nz (0.15f).cut (3.0f, 0.5f).fenv (2.5f, 0.3f)
                                     .adsr (0.02f, 0.5f, 0.5f, 0.5f).vib (5.0f, 8.0f)));
            return v;
        }();
        return all;
    }

    Challenge randomChallenge (int level, uint32_t seed)
    {
        Rng r { seed * 747796405u + 2891336453u };
        for (int i = 0; i < 4; ++i) r.next();
        P p = base();
        const Wave waves[] = { Wave::sine, Wave::triangle, Wave::saw, Wave::square, Wave::pulse };
        p.wave = waves[(int) (r.next() * 4.999f)];
        const int notes[] = { 36, 43, 48, 55, 60 };
        p.note = notes[(int) (r.next() * 4.999f)];
        p.cutoff = r.logRange (1.8f, 30.0f);
        if (level >= 2)
        {
            p.resonance = r.chance (0.4f) ? r.range (0.4f, 0.9f) : 0.0f;
            p.attack = r.chance (0.5f) ? r.logRange (0.002f, 0.02f) : r.logRange (0.05f, 1.0f);
            p.sustain = r.chance (0.35f) ? 1.0f : r.range (0.0f, 0.7f);
            p.decay = r.logRange (0.12f, 0.9f);
            p.release = r.logRange (0.03f, 1.0f);
            p.hold = p.attack > 0.5f ? 2.0f : 1.6f;
        }
        if (level >= 3)
        {
            if (r.chance (0.5f)) { p.envAmount = r.range (1.0f, 3.5f); p.fDecay = r.logRange (0.12f, 0.7f); p.cutoff = std::min (p.cutoff, 6.0f); }
            if (r.chance (0.4f)) { p.vibRate = r.range (4.0f, 7.0f); p.vibDepth = r.range (8.0f, 30.0f); }
            if (r.chance (0.35f)) p.noise = r.range (0.1f, 0.6f);
        }
        if (level >= 4)
        {
            if (p.wave == Wave::sine) p.wave = Wave::saw;
            if (r.chance (0.75f))
            {
                // a second oscillator at about half the level: clearly audible, and the level stays steady enough to measure
                p.osc2Mix = r.range (0.4f, 0.6f);
                p.detune = r.range (7.0f, 18.0f);
                p.hold = std::max (p.hold, 1.8f);
            }
        }
        if (p.wave == Wave::sine) p.cutoff = std::max (p.cutoff, 8.0f);

        static const char* adj[] = { "Velvet", "Rusty", "Neon", "Frozen", "Hollow", "Golden", "Broken", "Lunar", "Cobalt", "Dusty", "Molten", "Paper" };
        static const char* noun[] = { "Signal", "Engine", "Choir", "Wire", "Ghost", "Bell", "Motor", "Tide", "Comet", "Lantern", "Pulse", "Echo" };
        Challenge c;
        c.level = level;
        c.id = "ENDLESS";
        c.name = std::string (adj[seed % 12]) + " " + noun[(seed / 12) % 12];
        c.blurb = "A new target, made just now. Listen closely and rebuild it.";
        c.patch = p;
        c.hint = describe (p, level);
        return c;
    }
}
