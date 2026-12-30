// The complete musical state. Every struct is trivially copyable, so the message thread can hand a
// consistent snapshot to the audio thread with one lock-free buffer swap.
#pragma once
#include "dsp/Effect.h"
#include <type_traits>

namespace smfx {

constexpr int kSteps = 16, kSlots = 4, kPatterns = 16, kModRows = 16, kMacros = 8;

enum class StepState : uint8_t { Empty, Active, Skip };
enum class RoutingMode : uint8_t { Serial, Parallel, Hybrid };
enum class Direction : uint8_t { Forward, Reverse, PingPong, Random };
enum class SkipPolicy : uint8_t {
    Jump,   // the step is removed from the sequence, the next one plays in its place
    Hold,   // the previous step keeps running through this one, without a retrigger
    Repeat  // the previous step is triggered again
};

struct Slot {
    int engine = -1, algorithm = 0;     // -1: nothing assigned
    float params[kMaxParams] {};        // normalised 0..1, meaning defined by paramDescs()
    float gain = 1, pan = 0;            // linear 0..2, -1..1
    bool mute = false, locked = false;
    uint16_t paramLocks = 0;            // bit per parameter
};

struct Step {
    StepState state = StepState::Empty;
    bool enabled = true, mute = false, solo = false, locked = false, accent = false;
    float probability = 1, intensity = 1;
    int ratchet = 1;                    // 1..8
    RoutingMode routing = RoutingMode::Serial;
    // conn[source][destination]; source 0 = step input, 1..4 = slots A-D; destination 0..3 = A-D, 4 = output.
    // Entries whose source is the same or a later slot are feedback paths. Used in Hybrid mode.
    float conn[kSlots + 1][kSlots + 1] = { { 1, 0, 1, 0, 0 }, { 0, 1, 0, 0, 0 }, { 0, 0, 0, 0, 0.5f }, { 0, 0, 0, 1, 0 }, { 0, 0, 0, 0, 0.5f } };
    Slot slots[kSlots];
    int activeSlots() const { int n = 0; for (auto& s : slots) n += s.engine >= 0; return n; }
};

struct Pattern {
    char name[32] = "Init";
    Step steps[kSteps];
    int length = kSteps;
    Direction direction = Direction::Forward;
    SkipPolicy skipPolicy = SkipPolicy::Jump;
    float gate = 1;                     // fraction of each (sub)step during which effects run
};

enum class ModSource : uint8_t { None, Lfo1, Lfo2, Envelope, StepIntensity, Random, MidiCC, Velocity, Macro1, Macro8 = Macro1 + kMacros - 1 };
struct ModRow {
    ModSource source = ModSource::None;
    int engine = 0, param = 0;          // destination: this parameter of this engine...
    int step = -1;                      // ...on one step, or on all (-1)
    float depth = 0;                    // -1..1 of the full parameter range
    bool bipolar = true;
    float smoothMs = 5;
    int cc = 1;
};
struct LfoSettings { int sync = 7; float hz = 1; float shape = 0; }; // sync indexes the divisions, 0 = free (hz)

struct Project {
    Pattern patterns[kPatterns];
    int current = 0;
    int chain[kPatterns] {}; int chainLength = 0; // 0: loop `current`
    int rate = 13;                      // step length, index into the divisions (13 = 1/16)
    float swing = 0;                    // 0..1, 1 delays every second step by half a step
    uint64_t seed = 1;                  // drives probability, random direction and per-step randomness
    LfoSettings lfo[2];
    ModRow mod[kModRows];
};
static_assert(std::is_trivially_copyable_v<Project>);

// Editing helpers (message thread)
Slot makeSlot(int engine, int algorithm);                      // default parameters
bool assignEffect(Step&, int slot, int engine, int algorithm); // false if the engine is already used in this step
void clearSlot(Step&, int slot);
void setName(Pattern&, std::string_view);
void sanitise(Project&);                                       // clamps everything into its legal range
void sanitise(Step&);

// Resolved signal graph of one step, shared by the audio engine, the latency calculation and the GUI.
struct Graph {
    float conn[kSlots + 1][kSlots + 1] {};
    int arrive[kSlots] {}, latency[kSlots + 1] {}; // input latency per slot, accumulated latency per source
    int outLatency = 0;
};
Graph resolveGraph(const Step&, double sampleRate);
int projectLatency(const Project&, double sampleRate);
} // namespace smfx
