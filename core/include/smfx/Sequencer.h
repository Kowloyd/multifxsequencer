// Stateless sequencer: musical position in, step/ratchet/gate out. Because nothing is accumulated,
// loops, relocations, tempo changes and offline renders always land on the same result.
#pragma once
#include "Project.h"

namespace smfx {

struct SeqPoint {
    int pattern = 0, step = -1;   // step whose effects should sound, -1 = dry
    int displayStep = -1;         // step under the play head
    int64_t key = 0;              // changes whenever a new trigger is due
    bool gateOpen = false;
    double nextChange = 0;        // position (quarter notes) of the next trigger or gate edge
};

class Sequencer {
public:
    // patternOverride: -1 follows the project's chain / current pattern.
    static SeqPoint evaluate(const Project&, double ppq, int patternOverride = -1);
    static double stepStart(const Project&, int64_t k);
    static bool probabilityPasses(const Project&, int64_t k, float probability);
    struct Loc { int pattern, step; };
    static Loc locate(const Project&, int64_t k, int patternOverride);
};
} // namespace smfx
