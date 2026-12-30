#include "smfx/Randomizer.h"

namespace smfx {

RandomSettings::RandomSettings() {
    for (int e = 0; e < kEngines; ++e) for (int p = 0; p < kMaxParams; ++p) { minimum[e][p] = 0; maximum[e][p] = 1; }
    const auto limit = [&](int e, const char* name, double lo, double hi) { const int p = paramIndex(e, 0, name); if (p < 0) return; const auto& d = paramDescs(e, 0)[size_t(p)]; minimum[e][p] = float(d.toNorm(lo)); maximum[e][p] = float(d.toNorm(hi)); };
    for (int e = 0; e < kEngines; ++e) { limit(e, "Feedback", e == Modulation ? -70 : 0, 72); limit(e, "Mix", 25, 100); }
    limit(Delay, "Filter", 20, 500); limit(Delay, "Damping", 0, 75);
    limit(Reverb, "Decay", 0.4, 9); limit(Reverb, "Freeze", 0, 0); limit(Reverb, "Mix", 15, 60);
    limit(Distortion, "Drive", 3, 34); limit(Distortion, "Output", -14, -3); limit(Distortion, "Tone", 2000, 20000);
    limit(Filter, "Cutoff", 180, 9000); limit(Filter, "Resonance", 0, 80); limit(Filter, "Drive", 0, 14);
    limit(Stutter, "Repeat Rate", 7, 18); limit(Stutter, "Buffer Size", 35, 100); limit(Stutter, "Decay", 0, 55); limit(Stutter, "Filter", 1200, 20000); limit(Stutter, "Pitch", -12, 12); limit(Stutter, "Gate", 40, 100);
    limit(Bitcrusher, "Bit Depth", 3, 14); limit(Bitcrusher, "Sample Rate", 1500, 30000); limit(Bitcrusher, "Noise", 0, 40);
    limit(Tape, "Noise", 0, 40); limit(Pitch, "Pitch", -12, 12); limit(Pitch, "Harmony", -12, 12); limit(Freeze, "Pitch", -12, 12);
    limit(Compressor, "Makeup", 0, 9); limit(Compressor, "Sidechain", 0, 1); limit(Compressor, "Threshold", -40, -8);
    limit(Granular, "Pitch", -12, 12); limit(Dynamics, "Threshold", -55, -18);
}

namespace {
float rndParam(const RandomSettings& s, int e, int p, Rng& r) {
    const float a = std::min(s.minimum[e][p], s.maximum[e][p]), b = std::max(s.minimum[e][p], s.maximum[e][p]);
    return a + (b - a) * float(r.uni());
}
} // namespace

void randomizePattern(Pattern& pat, const RandomSettings& s, uint32_t targets, uint32_t mask) {
    const double amount = clamp01(double(s.amount));
    std::vector<int> engines; for (int e = 0; e < kEngines; ++e) if (s.engines >> e & 1) engines.push_back(e);
    // Every step and purpose draws from its own stream, so locking one step never changes the others.
    const auto stream = [&](int step, int purpose) { Rng r; r.seed(hash64(s.seed) ^ hash64(uint64_t(step) * 1315423911u + uint64_t(purpose))); return r; };
    const auto open = [&](int i) { return (mask >> i & 1) && !pat.steps[i].locked; };

    for (int i = 0; i < kSteps; ++i) {
        if (!open(i)) continue;
        Step& st = pat.steps[i];
        bool slotLocked = false; for (auto& f : st.slots) slotLocked |= f.locked;
        if (targets & RndStates) { Rng r = stream(i, 1); if (!slotLocked && r.uni() < amount) { const double u = r.uni(); if (u < 0.30) { for (auto& f : st.slots) f = Slot(); st.state = StepState::Empty; } else if (u < 0.36) st.state = StepState::Skip; else if (st.state == StepState::Skip) st.state = st.activeSlots() ? StepState::Active : StepState::Empty; if (u >= 0.36 && st.activeSlots() == 0 && !engines.empty()) assignEffect(st, 0, engines[size_t(r.below(int(engines.size())))], 0); } }
        if ((targets & RndEffects) && !engines.empty() && st.state != StepState::Skip && (st.state == StepState::Active || !(targets & RndStates))) {
            Rng r = stream(i, 2);
            const int wanted = 1 + (r.uni() < 0.45 * amount) + (r.uni() < 0.2 * amount);
            for (int k = 0; k < kSlots; ++k) {
                Slot& f = st.slots[k]; const double roll = r.uni(); const int e = engines[size_t(r.below(int(engines.size())))], a = r.below(int(engineDesc(e).algorithms.size()));
                if (f.locked || roll >= amount) continue;
                if (k >= wanted) f = Slot(); else assignEffect(st, k, e, a); // refuses duplicates by itself
            }
            st.state = st.activeSlots() ? StepState::Active : StepState::Empty;
        }
        if ((targets & RndRepeater) && !st.slots[0].locked && st.state == StepState::Active) {
            Rng r = stream(i, 3);
            bool has = false; for (auto& f : st.slots) has |= f.engine == Stutter;
            if (!has && r.uni() < 0.3 * amount) { assignEffect(st, 0, Stutter, r.below(10)); has = true; }
            for (auto& f : st.slots) if (f.engine == Stutter && !f.locked) for (int p : { 0, 2, 3, 4, 5 }) if (!(f.paramLocks >> p & 1) && r.uni() < amount) f.params[p] = rndParam(s, Stutter, p, r);
            if (r.uni() < 0.4 * amount) st.ratchet = 1 << r.below(3);
        }
        for (int k = 0; k < kSlots; ++k) {
            Slot& f = st.slots[k]; if (f.engine < 0 || f.locked) continue;
            if (targets & RndAlgorithms) { Rng r = stream(i, 10 + k); if (r.uni() < amount) { const int a = r.below(int(engineDesc(f.engine).algorithms.size())); if (f.engine == Experimental && a != f.algorithm) { const Slot keep = f; f = makeSlot(f.engine, a); f.gain = keep.gain; f.pan = keep.pan; } else f.algorithm = a; } }
            if (targets & RndParameters) { Rng r = stream(i, 20 + k); const size_t n = paramDescs(f.engine, f.algorithm).size();
                for (size_t p = 0; p < n; ++p) { const double roll = r.uni(); const float v = rndParam(s, f.engine, int(p), r); if (!(f.paramLocks >> p & 1) && roll < 0.35 + 0.65 * amount) f.params[p] = float(lerp(double(f.params[p]), double(v), amount)); } }
        }
        if (targets & RndRouting) { Rng r = stream(i, 4);
            if (r.uni() < amount) st.routing = RoutingMode(r.below(3));
            if (st.routing == RoutingMode::Hybrid && r.uni() < amount) { // random feed-forward graph; no feedback paths, and every slot reaches the output
                for (auto& row : st.conn) for (float& c : row) c = 0;
                for (int d = 0; d < kSlots; ++d) st.conn[r.below(d + 1)][d] = 1;
                int ends = 0; bool used[kSlots + 1] {}; for (int a = 1; a <= kSlots; ++a) for (int d = 0; d < kSlots; ++d) used[a] |= st.conn[a][d] > 0;
                for (int a = 1; a <= kSlots; ++a) ends += !used[a];
                for (int a = 1; a <= kSlots; ++a) if (!used[a]) st.conn[a][kSlots] = 1.0f / float(ends);
            }
            for (auto& f : st.slots) if (f.engine >= 0 && !f.locked && r.uni() < 0.4 * amount) f.pan = float(r.bi() * 0.6);
        }
        if (targets & RndProbability) { Rng r = stream(i, 5); if (r.uni() < amount) st.probability = r.uni() < 0.5 ? 1.0f : float(lerp(1.0, 0.3 + 0.7 * r.uni(), amount)); }
        if (targets & RndIntensity) { Rng r = stream(i, 6); if (r.uni() < amount) { st.intensity = float(lerp(1.0, 0.35 + 0.65 * r.uni(), amount)); st.accent = r.uni() < 0.2; } }
        sanitise(st);
    }
    if (targets & RndStepOrder) { // Fisher-Yates over the unlocked steps
        std::vector<int> idx; for (int i = 0; i < pat.length; ++i) if (open(i)) idx.push_back(i);
        Rng r = stream(99, 7);
        for (int i = int(idx.size()) - 1; i > 0; --i) { const int j = r.below(i + 1); if (r.uni() < amount) std::swap(pat.steps[idx[size_t(i)]], pat.steps[idx[size_t(j)]]); }
    }
}
} // namespace smfx
