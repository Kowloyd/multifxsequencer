#include "smfx/Sequencer.h"

namespace smfx {
namespace {
int64_t floorMod(int64_t a, int64_t b) { const int64_t r = a % b; return r < 0 ? r + b : r; }

struct Playable { int idx[kSteps]; int n = 0; };
Playable playable(const Pattern& p) {
    Playable r;
    for (int i = 0; i < p.length; ++i) if (p.skipPolicy != SkipPolicy::Jump || p.steps[i].state != StepState::Skip) r.idx[r.n++] = i;
    if (r.n == 0) { r.idx[0] = 0; r.n = 1; } // everything skipped: rest on the first step, which stays dry
    return r;
}
int cycle(const Pattern& p, int n) { return p.direction == Direction::PingPong ? std::max(1, 2 * n - 2) : n; }
} // namespace

double Sequencer::stepStart(const Project& p, int64_t k) { return (double(k) + ((k & 1) ? 0.5 * double(p.swing) : 0.0)) * divisionBeats(p.rate); }

bool Sequencer::probabilityPasses(const Project& p, int64_t k, float prob) {
    return prob >= 1.0f || hashUnit(p.seed * 0x9E37u ^ uint64_t(k) * 0x100000001B3ull ^ 0xC0FFEEull) < double(prob);
}

Sequencer::Loc Sequencer::locate(const Project& p, int64_t k, int override_) {
    const bool chained = override_ < 0 && p.chainLength > 0;
    const int count = chained ? p.chainLength : 1;
    const auto patternAt = [&](int i) { return override_ >= 0 ? override_ : chained ? p.chain[i] : p.current; };
    int64_t total = 0;
    for (int i = 0; i < count; ++i) { const auto& t = p.patterns[patternAt(i)]; total += cycle(t, playable(t).n); }
    int64_t m = floorMod(k, total);
    for (int i = 0; i < count; ++i) {
        const int pi = patternAt(i); const auto& t = p.patterns[pi]; const Playable pl = playable(t); const int c = cycle(t, pl.n);
        if (m >= c) { m -= c; continue; }
        int j = int(m);
        switch (t.direction) {
            case Direction::Reverse: j = pl.n - 1 - j; break;
            case Direction::PingPong: if (j >= pl.n) j = 2 * pl.n - 2 - j; break;
            case Direction::Random: j = int(hash64(p.seed ^ uint64_t(k) * 0x9E3779B1ull) % uint64_t(pl.n)); break;
            default: break;
        }
        return { pi, pl.idx[j] };
    }
    return { patternAt(0), 0 };
}

SeqPoint Sequencer::evaluate(const Project& p, double ppq, int override_) {
    const double L = divisionBeats(p.rate);
    int64_t k = int64_t(std::floor(ppq / L));
    if (ppq < stepStart(p, k)) --k; // before a swung step
    const double start = stepStart(p, k), end = stepStart(p, k + 1);
    const Loc at = locate(p, k, override_);
    const Pattern& pat = p.patterns[at.pattern];
    SeqPoint r; r.pattern = at.pattern; r.displayStep = at.step; r.nextChange = end;

    int64_t src = k; Loc loc = at; bool held = false;
    if (pat.steps[at.step].state == StepState::Skip) {
        if (pat.skipPolicy == SkipPolicy::Jump) { r.key = k * 16; return r; }
        for (int back = 0; back < 2 * kSteps && p.patterns[loc.pattern].steps[loc.step].state == StepState::Skip; ++back) loc = locate(p, --src, override_);
        if (p.patterns[loc.pattern].steps[loc.step].state == StepState::Skip) { r.key = k * 16; return r; }
        held = pat.skipPolicy == SkipPolicy::Hold;
        if (!held) src = k;
    }
    const Pattern& sp = p.patterns[loc.pattern]; const Step& st = sp.steps[loc.step];
    r.pattern = loc.pattern;
    if (st.state == StepState::Active && st.enabled && probabilityPasses(p, src, st.probability)) {
        bool anySolo = false; for (int i = 0; i < sp.length; ++i) anySolo |= sp.steps[i].solo;
        if (!anySolo || st.solo) r.step = loc.step;
    }
    const int ratchets = std::clamp(st.ratchet, 1, 8);
    if (held) { r.key = src * 16 + ratchets - 1; r.gateOpen = r.step >= 0; return r; }

    const double sub = (end - start) / ratchets;
    const int j = std::clamp(int((ppq - start) / sub), 0, ratchets - 1);
    r.key = k * 16 + j;
    const double s0 = start + j * sub, s1 = j == ratchets - 1 ? end : s0 + sub;
    bool nextHolds = false; // a held step must not be cut by this step's own gate
    if (j == ratchets - 1) { const Loc nx = locate(p, k + 1, override_); const auto& np = p.patterns[nx.pattern]; nextHolds = np.skipPolicy == SkipPolicy::Hold && np.steps[nx.step].state == StepState::Skip; }
    const double gateEnd = sp.gate >= 0.999f || nextHolds ? s1 : s0 + sub * double(sp.gate);
    r.gateOpen = r.step >= 0 && ppq < gateEnd;
    r.nextChange = ppq < gateEnd ? gateEnd : s1;
    return r;
}
} // namespace smfx
