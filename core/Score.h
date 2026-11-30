#pragma once
// R3PL1C4 · compares your attempt with the target: a score per aspect, one overall match and the tips
// that would bring you closer, the most useful first.

#include <string>
#include <vector>

#include "Analysis.h"

namespace r3
{
    enum class Dim { pitch, wave, brightness, resonance, attack, body, release, filterEnv, vibrato, noise, detune, count };

    const char* dimName (Dim);              // "FILTER"
    const char* dimShort (Dim);             // for narrow places

    struct DimResult
    {
        Dim dim = Dim::pitch;
        bool scored = false;                // part of this level
        double score = 0.0;                 // 0..100
        std::string target, yours;          // "120 ms" / "8 ms"
    };

    struct Tip
    {
        Dim dim = Dim::pitch;
        std::string text;                   // "Filter too open: turn the cutoff down (about an octave)."
        int direction = 0;                  // +1 more / up, -1 less / down, 0 other
        double impact = 0.0;                // how many points it is worth
    };

    struct Result
    {
        bool ok = false;
        std::string problem;                // when not ok: why ("Too quiet ...")
        double match = 0.0;                 // 0..100
        int stars = 0;                      // 0..3
        std::vector<DimResult> dims;        // all Dim::count, in order
        std::vector<Tip> tips;              // sorted, most useful first
        std::string note;                   // extra line (clipping, octave)
    };

    // level: 1..4. Which aspects count grows with the level.
    bool dimInLevel (Dim, int level);
    double dimWeight (Dim);

    Result compare (const Features& target, const Features& attempt, int level);

    int starsFor (double match);            // 75 / 85 / 93
    std::string noteName (double midi);     // "C3"
}
