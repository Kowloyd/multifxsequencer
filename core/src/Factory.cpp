// Factory sounds. Each engine has a set of "characters" written in real units; every algorithm gets
// all of them, with its own corrections in tune(). Pattern presets are written in a compact notation.
#include "smfx/Presets.h"
#include <sstream>

namespace smfx {
namespace {
struct Flavour { const char* name; const char* category; std::vector<double> v; };

const std::vector<Flavour> kFlavours[kEngines] = {
    { // Delay: Time Sync Fb Mix Width Damp Mod Sat Filter PP
      { "Slapback", "Subtle", { 95, 0, 12, 28, 90, 20, 5, 15, 90, 0 } }, { "Dotted Dub", "Rhythmic", { 350, 9, 62, 38, 120, 45, 12, 30, 140, 40 } },
      { "Eighth Echo", "Rhythmic", { 250, 10, 40, 35, 110, 20, 5, 8, 80, 20 } }, { "Long Haze", "Ambient", { 900, 4, 68, 42, 150, 55, 35, 12, 160, 50 } },
      { "Sixteenth Pulse", "Rhythmic", { 125, 13, 55, 40, 140, 15, 0, 5, 200, 70 } }, { "Near Runaway", "Extreme", { 180, 11, 92, 50, 130, 40, 25, 70, 120, 30 } } },
    { // Reverb: Size Decay Pre Diff Damp Mod Width Mix Freeze
      { "Tight Space", "Subtle", { 22, 0.6, 4, 65, 45, 10, 100, 22, 0 } }, { "Natural", "Subtle", { 50, 1.8, 15, 75, 40, 18, 110, 28, 0 } }, { "Piano Halo", "Ambient", { 70, 4.5, 28, 85, 50, 25, 130, 38, 0 } },
      { "Dark Cathedral", "Cinematic", { 95, 9, 45, 90, 75, 20, 140, 48, 0 } }, { "Bright Cloud", "Ambient", { 80, 6, 20, 95, 12, 45, 150, 45, 0 } }, { "Frozen Room", "Extreme", { 75, 12, 0, 80, 35, 20, 140, 60, 1 } } },
    { // Distortion: Drive Tone Bias Sym Fold Dyn Mix Out
      { "Warm Edge", "Subtle", { 8, 9000, 5, 10, 0, 0, 70, -4 } }, { "Crunch", "Rhythmic", { 20, 7500, 0, 0, 0, 20, 100, -8 } }, { "Parallel Grit", "Subtle", { 28, 6000, 10, 0, 10, 0, 40, -7 } },
      { "Folded", "Extreme", { 22, 9500, 15, 0, 65, 0, 90, -9 } }, { "Broken Speaker", "Extreme", { 36, 2600, 45, 40, 15, -30, 100, -12 } }, { "Touch Drive", "Cinematic", { 24, 8000, 0, 15, 0, 80, 85, -7 } } },
    { // Filter: Cutoff Res Drive Slope Mod Env Mix
      { "Dark Veil", "Subtle", { 650, 15, 0, 1, 0, 0, 100 } }, { "Beat Sweep", "Rhythmic", { 900, 45, 4, 1, 65, 0, 100 } }, { "Touch Wah", "Rhythmic", { 350, 60, 6, 0, 0, 65, 100 } },
      { "Screamer", "Extreme", { 1600, 88, 14, 1, 40, 25, 100 } }, { "Telephone", "Cinematic", { 1500, 40, 8, 2, 0, 0, 100 } }, { "Air Motion", "Ambient", { 3500, 30, 0, 0, 30, 15, 75 } } },
    { // Modulation: Rate Depth Fb Phase Width Shape Mix
      { "Slow Drift", "Subtle", { 0.18, 40, 10, 90, 120, 0, 45 } }, { "Classic", "Subtle", { 0.8, 50, 20, 90, 110, 0, 50 } }, { "Wide Shimmer", "Ambient", { 0.4, 70, 35, 180, 170, 20, 55 } },
      { "Jet", "Extreme", { 0.12, 90, 82, 60, 130, 0, 60 } }, { "Nervous", "Rhythmic", { 6.5, 55, 15, 120, 120, 40, 65 } }, { "Seasick", "Experimental", { 1.6, 95, 45, 45, 140, 10, 80 } } },
    { // Stutter: Rate Buf Count Gate Pitch Rev Decay Fb Filter Rnd Frz Mix
      { "Straight 16", "Rhythmic", { 12, 100, 16, 92, 0, 0, 8, 0, 20000, 0, 0, 100 } }, { "Fast 32 Roll", "Glitch", { 15, 100, 16, 85, 0, 0, 25, 0, 20000, 0, 0, 100 } }, { "Machine Gun", "Glitch", { 18, 100, 64, 80, 0, 0, 0, 0, 14000, 0, 1, 100 } },
      { "Triplet Fall", "Rhythmic", { 13, 80, 12, 90, -5, 0, 35, 15, 6000, 0, 0, 100 } }, { "Backwards Bits", "Glitch", { 12, 100, 8, 95, 0, 60, 15, 20, 12000, 15, 0, 100 } }, { "Chaos Engine", "Extreme", { 12, 60, 6, 85, 0, 35, 10, 25, 16000, 80, 0, 100 } } },
    { // Bitcrusher: Bits SR Jit Noise Quant Mix
      { "12-bit Sampler", "Subtle", { 12, 26000, 0, 5, 0, 100 } }, { "Game Console", "Glitch", { 4, 11000, 0, 0, 0, 100 } }, { "Lo-Fi Radio", "Cinematic", { 8, 8000, 10, 25, 2, 90 } },
      { "Jitter Dust", "Glitch", { 9, 6500, 80, 10, 0, 85 } }, { "Destroyer", "Extreme", { 2, 2400, 25, 0, 1, 80 } } },
    { // Tape: Sat Wow Flut Noise Speed Bias Comp Mix
      { "Clean Machine", "Subtle", { 20, 6, 5, 3, 15, 0, 15, 100 } }, { "Warm Glue", "Subtle", { 45, 10, 8, 5, 7.5, 15, 50, 100 } }, { "Old Memory", "Ambient", { 40, 55, 30, 30, 3.75, -20, 35, 100 } },
      { "Hot Print", "Extreme", { 90, 8, 10, 8, 15, 10, 70, 100 } }, { "Dying Motor", "Experimental", { 55, 95, 75, 35, 2.2, -45, 40, 100 } } },
    { // Pitch: Pitch Fine Harm Formant Track Mix
      { "Fifth Up", "Harmonic", { 7, 0, 12, 0, 50, 55 } }, { "Octave Down", "Cinematic", { -12, 0, 12, 0, 35, 60 } }, { "Octave Air", "Ambient", { 12, 6, 7, 0, 60, 35 } },
      { "Voice Morph", "Experimental", { 4, 0, 7, -6, 65, 90 } }, { "Detuned Pair", "Subtle", { 0, 12, 0, 0, 55, 50 } }, { "Fourth Stack", "Harmonic", { 5, 0, 10, 0, 50, 60 } } },
    { // Freeze: Cap Hold Rel Tex Diff Pitch Mix
      { "Hold Chord", "Ambient", { 400, 30, 2, 25, 40, 0, 85 } }, { "Glass Pad", "Ambient", { 600, 30, 4, 70, 75, 12, 75 } }, { "Sub Freeze", "Cinematic", { 500, 30, 3, 40, 55, -12, 90 } },
      { "Short Smear", "Rhythmic", { 80, 0.12, 0.25, 50, 30, 0, 95 } }, { "Tiny Loop", "Glitch", { 28, 30, 0.3, 5, 0, 0, 100 } } },
    { // Ring: Freq Wave Depth Track Mix
      { "Low Tremor", "Subtle", { 9, 0, 70, 0, 80 } }, { "Bell Metal", "Harmonic", { 440, 0, 100, 60, 55 } }, { "Robot", "Experimental", { 62, 2, 100, 0, 90 } },
      { "Tracked Fifth", "Harmonic", { 330, 0, 100, 100, 50 } }, { "Alien Glass", "Extreme", { 2300, 1, 100, 20, 45 } } },
    { // Compressor: Thr Ratio Att Rel Knee Make SC Mix
      { "Gentle Glue", "Subtle", { -18, 2, 20, 180, 10, 2, 0, 100 } }, { "Punch", "Rhythmic", { -22, 4, 18, 90, 4, 5, 0, 100 } }, { "Smash Parallel", "Extreme", { -40, 16, 1, 60, 3, 14, 0, 50 } },
      { "Bass Safe", "Subtle", { -24, 3.5, 10, 140, 8, 4, 1, 100 } }, { "Limiter Feel", "Extreme", { -12, 20, 0.1, 70, 1, 5, 0, 100 } } },
    { // Granular: Size Dens Pos Spray Pitch Fb Rnd Mix
      { "Soft Cloud", "Ambient", { 140, 7, 80, 250, 0, 25, 15, 65 } }, { "Dust", "Glitch", { 14, 2, 60, 500, 0, 10, 60, 85 } }, { "Octave Swarm", "Cinematic", { 90, 8, 120, 300, 12, 35, 25, 60 } },
      { "Deep Drone", "Cinematic", { 380, 6, 300, 700, -12, 45, 10, 75 } }, { "Broken Piano", "Experimental", { 60, 3, 200, 900, 0, 30, 85, 80 } } },
    { // Spectral: Amount Time Fb Freq Spread Mix
      { "Gentle Halo", "Ambient", { 45, 180, 30, 40, 35, 50 } }, { "Wide Wash", "Ambient", { 85, 600, 65, 90, 80, 75 } }, { "Metal Rain", "Experimental", { 75, 320, 70, 430, 95, 70 } },
      { "Low Fall", "Cinematic", { 100, 420, 60, -180, 40, 80 } }, { "Ghost", "Cinematic", { 100, 900, 85, 15, 60, 90 } } },
    { // Dynamics: Thr Att Rel Sens Sus Trans Mix
      { "Tight Clean", "Subtle", { -45, 1, 90, 40, 0, 10, 100 } }, { "Snap", "Rhythmic", { -40, 0.5, 80, 70, -30, 70, 100 } }, { "Long Sustain", "Ambient", { -50, 5, 500, 60, 80, -30, 100 } },
      { "Choke", "Glitch", { -26, 0.2, 35, 80, -90, 30, 100 } }, { "Bow Swell", "Cinematic", { -45, 90, 600, 70, 30, -90, 100 } } },
    {}
};
const std::vector<Flavour> kExpFlavours[6] = {
    { { "Barber Up", "Experimental", { 12, 85, 140, 20, 65 } }, { "Barber Down", "Experimental", { -15, 85, 180, 20, 65 } }, { "Wide Beat", "Subtle", { 1.5, 0, 5, 100, 50 } }, { "Clang", "Extreme", { 370, 50, 25, 60, 60 } }, { "Spiral Dub", "Rhythmic", { -40, 70, 380, 80, 50 } } },
    { { "Light Errors", "Glitch", { 25, 90, 25, 0, 0, 100 } }, { "Slice Hop", "Rhythmic", { 60, 120, 20, 12, 10, 100 } }, { "Data Storm", "Extreme", { 90, 22, 90, 24, 60, 100 } }, { "Octave Skips", "Glitch", { 55, 70, 50, 12, 25, 100 } }, { "Pointillism", "Experimental", { 75, 12, 60, 7, 15, 80 } } },
    { { "Half Speed", "Cinematic", { 50, 0, 0.5, 500, 100 } }, { "Tape Hand", "Experimental", { 95, 45, 0.9, 300, 100 } }, { "Double Time", "Glitch", { 200, 0, 0.5, 260, 100 } }, { "Melting", "Ambient", { 35, 60, 0.2, 1100, 85 } }, { "Scrub", "Extreme", { 100, 100, 3.5, 160, 100 } } },
    { { "Bad Line", "Cinematic", { 20, 24, 8, 15, 3400, 100 } }, { "Satellite", "Experimental", { 45, 60, 10, 20, 6000, 100 } }, { "Codec Grain", "Glitch", { 30, 5, 7, 60, 9000, 90 } }, { "Lost Packets", "Glitch", { 70, 35, 14, 0, 16000, 100 } }, { "Toy Modem", "Extreme", { 55, 9, 3, 90, 2500, 100 } } },
    { { "Slow Butterfly", "Ambient", { 40, 0.3, 45, 35, 20, 50 } }, { "Unstable Chorus", "Subtle", { 30, 0.9, 30, 20, 10, 45 } }, { "Fever", "Experimental", { 85, 5, 75, 70, 55, 70 } }, { "Swarm", "Extreme", { 100, 14, 90, 90, 65, 75 } }, { "Breathing", "Cinematic", { 55, 0.12, 85, 60, 30, 65 } } },
    { { "Third Harmonic", "Subtle", { 8, 3, 0, 0, 9000, 35 } }, { "Glass Fold", "Experimental", { 14, 5, 25, 10, 11000, 60 } }, { "Screech", "Extreme", { 26, 8, 70, 30, 7000, 60 } }, { "Asym Buzz", "Rhythmic", { 20, 2.5, 20, 70, 5000, 70 } }, { "Soft Octave", "Harmonic", { 12, 2, 0, 0, 6000, 50 } } },
};

void setReal(Slot& s, const char* name, double v) { const int i = paramIndex(s.engine, s.algorithm, name); if (i >= 0) s.params[i] = float(paramDescs(s.engine, s.algorithm)[size_t(i)].toNorm(v)); }
double getReal(const Slot& s, const char* name) { const int i = paramIndex(s.engine, s.algorithm, name); return i < 0 ? 0 : paramDescs(s.engine, s.algorithm)[size_t(i)].toReal(double(s.params[i])); }
void scale(Slot& s, const char* n, double k) { setReal(s, n, getReal(s, n) * k); }

void tune(Slot& s) { // algorithm-specific corrections so one character works musically everywhere
    const int a = s.algorithm;
    switch (s.engine) {
        case Delay: if (a == 3) setReal(s, "Ping-Pong", 100); if (a == 6 || a == 8) { if (getReal(s, "Sync") >= 11) setReal(s, "Sync", 10); setReal(s, "Mix", 50); } if (a == 7) scale(s, "Feedback", 0.85); break;
        case Reverb: if (a == 5) { scale(s, "Decay", 1.4); setReal(s, "Damping", 50); } if (a == 6 || a == 7) setReal(s, "Freeze", 0); if (a == 8) scale(s, "Modulation", 1.6); break;
        case Distortion: if (a == 3) scale(s, "Drive", 0.8); if (a == 7) scale(s, "Drive", 0.6); if (a == 6) setReal(s, "Tone", 14000); break;
        case Filter: if (a == 1) scale(s, "Cutoff", 0.6); if (a == 4) scale(s, "Cutoff", 0.3); if (a == 8) scale(s, "Cutoff", 0.5); if (a == 9 && getReal(s, "Modulation") < 10) setReal(s, "Modulation", 60); break;
        case Modulation: if (a == 4 || a == 5 || a == 7) { setReal(s, "Mix", 100); scale(s, "Rate", 3); } if (a == 6) { setReal(s, "Mix", 100); scale(s, "Rate", 2); } break;
        case Pitch: if (a == 3) { setReal(s, "Pitch", 0); setReal(s, "Mix", 50); } break;
        case RingMod: if (a == 2) scale(s, "Carrier Frequency", 0.7); break;
        default: break;
    }
}

struct PatternText { const char* name; const char* category; const char* steps; int length; Direction dir; SkipPolicy skip; float gate; float hybrid = 0; };
// Cells: "-" empty, "~" skip, engine.algorithm.character; "+" chains, "|" runs in parallel.
// Suffixes: *N ratchet, ?N probability %, @N intensity %, ! accent.
constexpr auto F = Direction::Forward; constexpr auto J = SkipPolicy::Jump; constexpr auto H = SkipPolicy::Hold;
const PatternText kPatternText[] = {
    { "First Steps", "Basic", "- - 5.0.0 - - 3.0.1 - - - - 0.3.2 - - - 5.4.0 -", 16, F, J, 1 },
    { "Glitch Piano", "Glitch", "- 5.0.1*2 - 12.1.4 - - 5.6.3 15.1.1 - 0.6.2 - 5.9.0! - 6.0.1@70 5.7.5?70 1.7.2", 16, F, J, 1 },
    { "Half-Time Dream", "Ambient", "1.1.2 ~ ~ ~ 12.0.0+1.4.4 ~ ~ ~ 9.0.1 ~ ~ ~ 15.2.0+1.2.2 ~ ~ ~", 16, F, H, 1 },
    { "Ratchet Factory", "Rhythmic", "5.9.0 - 2.2.1*4 - 5.1.1*2 - 3.6.3*3 - 5.0.0 - 6.3.1*4 - 5.1.2*2 - 2.7.3*6! -", 16, F, J, 0.8f },
    { "Dub Station", "Rhythmic", "- - 0.2.1 ~ - 3.6.1 - 0.1.1! - - 1.3.1 ~ - 7.2.2 0.2.5?60 ~", 16, F, H, 1 },
    { "Orchestral Freeze", "Cinematic", "- - - - 9.0.0 ~ ~ ~ - - - - 9.0.2+1.1.3 ~ ~ ~", 16, F, H, 1 },
    { "Broken Radio", "Experimental", "15.3.0 6.2.2 - 15.3.1 7.6.4 - 6.6.3*2 15.3.4 - 13.4.2 - 7.2.2 10.1.2 - 15.3.2 ~", 16, F, J, 1 },
    { "Spectral Garden", "Ambient", "13.0.1 - 13.2.0 - 13.1.4 - 13.4.3@60 - 13.5.1 - 12.3.0 - 13.0.2 - 8.3.4+1.5.2 -", 16, Direction::PingPong, J, 1 },
    { "Gated Trance", "Rhythmic", "14.0.0 3.0.1 14.0.0 3.6.1! 14.0.0 3.0.1 0.4.4 3.6.3 14.0.0 3.0.1 14.0.0 3.6.1! 5.1.1 3.0.1 0.3.4 3.9.1", 16, F, J, 0.55f },
    { "Tape Collapse", "Experimental", "7.0.1 7.0.1 7.5.2 7.6.4 5.2.0 5.2.1 - 7.6.4 7.0.1 - 15.2.1 7.2.2 5.2.3 5.2.0! - 9.1.3", 16, F, J, 1 },
    { "Shimmer Rises", "Cinematic", "- - 1.5.2 ~ 8.0.2+1.1.4 ~ - - 12.4.2 ~ 1.5.4 ~ 8.1.0+0.7.3 ~ ~ ~", 16, F, H, 1 },
    { "Random Walker", "Glitch", "5.7.5 - 12.1.1 0.4.4 - 5.3.4 15.1.3 - 3.5.2 5.5.1 - 6.5.3 - 5.8.2 2.6.1 -", 16, Direction::Random, J, 1 },
    { "Parallel Universe", "Experimental", "0.3.1|1.8.4 - 10.3.4|12.0.2 - 2.9.2|0.7.3 - 8.1.0|13.1.1 - 4.1.2|1.2.2 - 5.0.0|10.0.1 - 3.5.2|0.8.3 - 9.3.1|1.9.4 -", 16, F, J, 1 },
    { "Seven Eight Skitter", "Rhythmic", "5.0.0 - 3.0.4 5.1.1 - 6.0.1 - 5.6.3 0.9.4 - 5.4.4 - 2.3.1 5.9.0*2", 14, F, J, 1 },
    { "Live Pump", "Performance", "11.3.1 11.3.1 11.3.1 11.3.1+3.0.1 11.3.1 11.3.1 5.1.1 11.3.1 11.3.1 11.3.1 11.3.1 3.1.3 11.3.1 5.9.1 5.0.2 1.6.4!", 16, F, J, 1 },
    { "Sparse Chance", "Ambient", "0.6.3?50 - 12.0.0?40 - - 1.7.4?60 - 8.3.4 - 13.5.4?50 - - 9.2.0?35 - 0.8.3?50 -", 16, F, J, 1 },
    { "Metal Workshop", "Extreme", "10.0.1 2.3.1 - 10.3.4 3.4.3 - 15.0.3 10.2.2*3 - 2.7.3 3.8.3 - 15.5.2 - 10.1.4 5.6.2!", 16, F, J, 0.9f },
    { "Reverse Tide", "Cinematic", "1.7.3 ~ 0.6.1 ~ 5.4.4 - 8.4.1 ~ 1.7.4 ~ - 5.4.0 0.6.3 ~ 9.1.2 ~", 16, Direction::Reverse, H, 1 },
    { "Vinyl Hop", "Rhythmic", "7.0.1+6.0.0 7.0.1+6.0.0 5.0.0+6.0.0 7.0.1 7.0.1+6.0.0 3.0.0 7.0.1+6.0.0 5.2.0 7.0.1 7.0.1+6.0.0 7.0.1 0.2.0 7.0.1 5.1.1 3.0.0 5.2.3", 16, F, J, 1 },
    { "Total Meltdown", "Extreme", "15.1.2 5.7.5*2 2.7.3+6.6.4 15.2.4 5.9.2! 13.5.2 6.3.4*4 10.3.4 15.5.2 5.5.5 12.1.4 2.6.4 15.1.4 5.7.1*3 15.3.4 9.3.4!", 16, F, J, 0.95f },
};

PatternPreset build(const PatternText& t) {
    PatternPreset r; r.name = t.name; r.category = t.category; Pattern& p = r.pattern; setName(p, t.name);
    p.length = t.length; p.direction = t.dir; p.skipPolicy = t.skip; p.gate = t.gate;
    std::istringstream in(t.steps); std::string cell;
    for (int i = 0; i < kSteps && in >> cell; ++i) {
        Step& s = p.steps[i];
        if (cell == "-") continue;
        if (cell == "~") { s.state = StepState::Skip; continue; }
        size_t q = 0; int slot = 0; const auto num = [&] { int v = 0; while (q < cell.size() && std::isdigit(static_cast<unsigned char>(cell[q]))) v = v * 10 + cell[q++] - '0'; return v; };
        while (q < cell.size()) {
            const char c = cell[q];
            if (c == '*') { ++q; s.ratchet = num(); } else if (c == '?') { ++q; s.probability = float(num()) / 100; } else if (c == '@') { ++q; s.intensity = float(num()) / 100; } else if (c == '!') { ++q; s.accent = true; }
            else if (c == '+') ++q; else if (c == '|') { ++q; s.routing = RoutingMode::Parallel; }
            else { const int e = num(); ++q; const int a = num(); ++q; const int f = num(); const auto list = factoryEffects(e, a); assignEffect(s, slot, e, a); s.slots[slot++] = list[size_t(f) % list.size()]->slot; }
        }
    }
    return r;
}
} // namespace

const std::vector<EffectPreset>& factoryEffects() {
    static const std::vector<EffectPreset> all = [] {
        std::vector<EffectPreset> v;
        for (int e = 0; e < kEngines; ++e) for (int a = 0; a < int(engineDesc(e).algorithms.size()); ++a)
            for (const auto& f : e == Experimental ? kExpFlavours[a] : kFlavours[e]) {
                EffectPreset p; p.name = f.name; p.category = f.category; p.slot = makeSlot(e, a);
                const auto d = paramDescs(e, a);
                for (size_t i = 0; i < d.size() && i < f.v.size(); ++i) p.slot.params[i] = float(d[i].toNorm(f.v[i]));
                tune(p.slot); v.push_back(p);
            }
        return v;
    }();
    return all;
}
std::vector<const EffectPreset*> factoryEffects(int e, int a) {
    std::vector<const EffectPreset*> r; for (auto& p : factoryEffects()) if (p.slot.engine == e && p.slot.algorithm == a) r.push_back(&p);
    return r;
}
const std::vector<PatternPreset>& factoryPatterns() {
    static const std::vector<PatternPreset> all = [] { std::vector<PatternPreset> v; for (auto& t : kPatternText) v.push_back(build(t)); return v; }();
    return all;
}
} // namespace smfx
