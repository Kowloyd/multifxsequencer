// Audio engine: clock, sequencer, voices, modulation and master section.
// process() is real-time safe: no allocation, no locks, no I/O.
#pragma once
#include "Sequencer.h"
#include "Voice.h"
#include <atomic>

namespace smfx {

struct MidiEvent { int offset; uint8_t status, d1, d2; };
struct HostInfo { bool valid = false, playing = false; double bpm = 120, ppq = 0; };
enum class SyncSource { Host, Internal, MidiClock };

struct GlobalParams {
    double inputGain = 1, outputGain = 1, mix = 1, tailSeconds = 1.5, internalBpm = 120;
    double macros[kMacros] {};
    double stepLevel[kSteps]; bool stepOn[kSteps];
    bool limiter = true, internalPlay = false, noteTrigger = false;
    int pattern = -1;                    // -1: chain / current pattern of the project
    SyncSource sync = SyncSource::Host;
    GlobalParams() { for (int i = 0; i < kSteps; ++i) { stepLevel[i] = 1; stepOn[i] = true; } }
};

class Engine {
public:
    static constexpr int kVoices = 4, kFirstNote = 36;
    Engine();
    void prepare(double sampleRate);            // allocates; not concurrent with process()
    void publish(const Project&);               // message thread only; lock-free hand-over
    void process(const double* inL, const double* inR, const double* sideL, const double* sideR,
                 double* outL, double* outR, int n, const GlobalParams&, const HostInfo&, const MidiEvent*, int midiCount);
    int latency() const { return latency_.load(); }

    // Read-only feedback for a GUI
    std::atomic<int> uiStep { -1 }, uiPattern { 0 };
    std::atomic<bool> uiPlaying { false };
    std::atomic<float> uiPeakL { 0 }, uiPeakR { 0 }, uiBpm { 120 };
private:
    struct Snapshot { Project project; int latency = 0; };
    const Project& project() const { return snaps_[size_t(readIdx_)].project; }
    void trigger(const Step*, int index, int64_t key, double level);
    void updateModulation(const GlobalParams&, double ppq, bool playing, double bpm, int n, ModFrame&);
    void handleMidi(const MidiEvent&, const GlobalParams&);

    double sr_ = 48000;
    std::vector<Snapshot> snaps_; std::atomic<int> middle_ { 1 }; int writeIdx_ = 0, readIdx_ = 2; // triple buffer; bit 2 of middle_ = fresh
    std::atomic<int> latency_ { 0 };
    int curLatency_ = -1;
    Voice voices_[kVoices]; int cur_ = -1;
    History history_;
    int64_t key_ = INT64_MIN, epoch_ = 0; bool gate_ = false; int curStep_ = -2, curPattern_ = 0;
    double pos_ = 0; bool playing_ = false, midiRunning_ = false; double midiBpm_ = 120, midiPos_ = 0; int64_t lastClock_ = -1, now_ = 0;
    int note_ = -1; int64_t noteCount_ = 0;
    double cc_[128] {}, velocity_ = 0, lfoPh_[2] {}, env_ = 0, rand_ = 0, rowSmooth_[kModRows] {}, bpm_ = 120;
    double outG_ = 1, inG_ = 1, mixG_ = 1; ModFrame mod_;
};
} // namespace smfx
