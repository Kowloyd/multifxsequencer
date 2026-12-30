// One sounding step: its own instance of all sixteen engines plus the routing graph. Several voices
// overlap so a new step can start while tails of earlier steps ring out.
#pragma once
#include "Project.h"

namespace smfx {

struct ModFrame { const Project* project = nullptr; double value[kModRows] {}; };

class Voice {
public:
    void prepare(double sampleRate);
    void start(const Step* step, int stepIndex, const StartInfo&, int totalLatency, double level, bool fadeIn, const ModFrame&);
    bool update(const Step* step, double level);  // live edit; false when the voice has to be restarted
    void release() { if (releaseAge_ < 0) releaseAge_ = 0; }
    void kill() { active_ = false; }
    void process(const double* inL, const double* inR, int n, double* outL, double* outR, const ModFrame&, double bpm,
                 const double* sideL, const double* sideR, double tailSeconds); // adds to out
    bool active() const { return active_; }
    bool releasing() const { return releaseAge_ >= 0; }
    int64_t releaseAge() const { return releaseAge_; }
private:
    void targets(int slot, const ModFrame&, double* out) const;
    double sr_ = 48000; int fade_ = 240;
    std::unique_ptr<Effect> fx_[kEngines];
    Step step_; Graph graph_; StartInfo info_;
    DelayLine src_[kSlots + 1][2], dry_[kSlots][2];
    double norm_[kSlots][kMaxParams] {}, conn_[kSlots + 1][kSlots + 1] {}, gain_[kSlots][2] {}, wet_[kSlots] {}, level_ = 1, levelT_ = 1, outGain_ = 1;
    int stepIndex_ = -1, latency_ = 0; int64_t age_ = 0, releaseAge_ = -1;
    bool active_ = false, fadeIn_ = true, tail_ = false;
};
} // namespace smfx
