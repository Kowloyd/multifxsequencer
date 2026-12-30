// Private factory functions, one per engine source file.
#pragma once
#include "smfx/dsp/Effect.h"

namespace smfx {
#define SMFX_ENGINES(X) X(Delay) X(Reverb) X(Distortion) X(Filter) X(Modulation) X(Stutter) X(Bitcrusher) X(Tape) \
                        X(Pitch) X(Freeze) X(RingMod) X(Compressor) X(Granular) X(Spectral) X(Dynamics) X(Experimental)
#define X(n) std::unique_ptr<Effect> make##n();
SMFX_ENGINES(X)
#undef X

// Stereo delay-line pair, the most common building block.
struct StereoLine {
    DelayLine d[2];
    void prepare(double seconds, double sr) { for (auto& x : d) x.prepare(int(seconds * sr) + 8); }
    void reset() { for (auto& x : d) x.reset(); }
    void prime(const StartInfo& s) { for (int c = 0; c < 2; ++c) d[c].reset(s.history, c, s.base); } // look into the past dry input
    void push(double l, double r) { d[0].push(l); d[1].push(r); }
};
} // namespace smfx
