// Engine catalogue (names, algorithms, parameters) and the interface every DSP engine implements.
#pragma once
#include "Primitives.h"
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace smfx {

constexpr int kEngines = 16;
constexpr int kMaxParams = 12;

enum EngineId { Delay, Reverb, Distortion, Filter, Modulation, Stutter, Bitcrusher, Tape,
                Pitch, Freeze, RingMod, Compressor, Granular, Spectral, Dynamics, Experimental };

enum class Curve { Linear, Log, Choice };

struct ParamDesc {
    const char* name; const char* unit;
    double min, max, def;
    Curve curve = Curve::Linear;
    const char* choices = ""; // '|' separated, for Curve::Choice
    double toReal(double norm) const;
    double toNorm(double real) const;
    std::string text(double norm) const;
};

struct EngineDesc {
    const char* name; const char* tag; uint32_t colour;
    std::vector<const char*> algorithms;
    bool hasTail;      // keeps ringing after its step ends
    bool generates;    // produces sound without input, so it is gated when its step ends
};

const EngineDesc& engineDesc(int engine);
std::span<const ParamDesc> paramDescs(int engine, int algorithm);
int paramIndex(int engine, int algorithm, std::string_view name); // -1 when missing

// Rhythmic divisions shared by every synced parameter. Index 0 is "Off".
constexpr int kDivisions = 22;
double divisionBeats(int index);

struct StartInfo { const History* history = nullptr; int64_t base = 0; double bpm = 120; uint64_t seed = 1; };
struct Ctx { const double* p; double bpm; const double* sideL; const double* sideR; };

class Effect {
public:
    virtual ~Effect() = default;
    virtual void prepare(double sampleRate) = 0;                       // may allocate
    void start(int algorithm, const StartInfo& s) { algo = algorithm; info = s; rng.seed(s.seed); onStart(); }
    virtual void process(double* l, double* r, int n, const Ctx& c) = 0; // in place, output is 100 % wet
protected:
    virtual void onStart() = 0;                                        // must not allocate
    double sr = 48000;
    int algo = 0;
    StartInfo info;
    Rng rng;
};

std::unique_ptr<Effect> createEffect(int engine);
int effectLatency(int engine, int algorithm, double sampleRate);

} // namespace smfx
