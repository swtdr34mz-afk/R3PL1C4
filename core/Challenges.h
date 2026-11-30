#pragma once
// R3PL1C4 · the training: four levels of eight sounds each, from "pick the right wave" to full patches,
// plus an endless mode that makes new targets for any level.

#include <cstdint>
#include <string>
#include <vector>

#include "Synth.h"

namespace r3
{
    struct Challenge
    {
        std::string id;        // stable, for the saved stars ("L2-03")
        std::string name;      // "Rubber Bass"
        std::string blurb;     // what it sounds like, without giving it away
        std::string hint;      // the recipe in synth words (costs a star)
        int level = 1;
        Patch patch;
    };

    struct LevelInfo
    {
        const char* name;      // "BASICS"
        const char* scored;    // "Pitch · Waveform · Brightness"
        const char* intro;
    };

    constexpr int numLevels = 4;
    const LevelInfo& levelInfo (int level);           // 1..4
    const std::vector<Challenge>& challenges();       // all, level by level

    // A new target for the endless mode: only what the level scores is varied.
    Challenge randomChallenge (int level, uint32_t seed);

    // The recipe of any patch in synth words (for endless targets and the hint).
    std::string describe (const Patch&, int level);
}
