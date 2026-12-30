#include "smfx/Project.h"
#include <cstring>

namespace smfx {

Slot makeSlot(int e, int a) {
    Slot s; s.engine = std::clamp(e, 0, kEngines - 1);
    s.algorithm = std::clamp(a, 0, int(engineDesc(s.engine).algorithms.size()) - 1);
    const auto d = paramDescs(s.engine, s.algorithm);
    for (size_t i = 0; i < d.size(); ++i) s.params[i] = float(d[i].toNorm(d[i].def));
    return s;
}
bool assignEffect(Step& st, int slot, int e, int a) {
    for (int i = 0; i < kSlots; ++i) if (i != slot && st.slots[i].engine == e) return false;
    st.slots[slot] = makeSlot(e, a); st.state = StepState::Active;
    return true;
}
void clearSlot(Step& st, int slot) {
    st.slots[slot] = Slot();
    if (st.activeSlots() == 0 && st.state == StepState::Active) st.state = StepState::Empty;
}
void setName(Pattern& p, std::string_view n) {
    std::memset(p.name, 0, sizeof p.name);
    size_t len = std::min(n.size(), sizeof p.name - 1);
    while (len > 0 && len < n.size() && (static_cast<unsigned char>(n[len]) & 0xC0) == 0x80) --len; // do not cut a UTF-8 character
    std::memcpy(p.name, n.data(), len);
}

namespace { float fin(float v, float lo, float hi, float def) { return std::isfinite(v) ? std::clamp(v, lo, hi) : def; } }

void sanitise(Step& s) {
    s.probability = fin(s.probability, 0, 1, 1); s.intensity = fin(s.intensity, 0, 1, 1); s.ratchet = std::clamp(s.ratchet, 1, 8);
    s.state = StepState(std::min<int>(int(s.state), 2)); s.routing = RoutingMode(std::min<int>(int(s.routing), 2));
    uint32_t used = 0;
    for (auto& f : s.slots) {
        if (f.engine < 0 || f.engine >= kEngines || (used >> f.engine & 1)) { f.engine = -1; f.algorithm = 0; }
        else { used |= 1u << f.engine; f.algorithm = std::clamp(f.algorithm, 0, int(engineDesc(f.engine).algorithms.size()) - 1); }
        for (auto& v : f.params) v = fin(v, 0, 1, 0.5f);
        f.gain = fin(f.gain, 0, 2, 1); f.pan = fin(f.pan, -1, 1, 0);
    }
    for (int a = 0; a <= kSlots; ++a) for (int b = 0; b <= kSlots; ++b) s.conn[a][b] = fin(s.conn[a][b], 0, a > b ? 0.9f : 1.0f, 0); // feedback entries capped
    if (s.state == StepState::Active && s.activeSlots() == 0) s.state = StepState::Empty;
    if (s.state == StepState::Empty && s.activeSlots() > 0) s.state = StepState::Active;
}
void sanitise(Project& p) {
    for (auto& t : p.patterns) {
        t.name[sizeof t.name - 1] = 0; t.length = std::clamp(t.length, 1, kSteps); t.gate = fin(t.gate, 0.05f, 1, 1);
        t.direction = Direction(std::min<int>(int(t.direction), 3)); t.skipPolicy = SkipPolicy(std::min<int>(int(t.skipPolicy), 2));
        for (auto& s : t.steps) sanitise(s);
    }
    p.current = std::clamp(p.current, 0, kPatterns - 1); p.chainLength = std::clamp(p.chainLength, 0, kPatterns);
    for (auto& c : p.chain) c = std::clamp(c, 0, kPatterns - 1);
    p.rate = std::clamp(p.rate, 1, kDivisions - 1); p.swing = fin(p.swing, 0, 1, 0);
    for (auto& l : p.lfo) { l.sync = std::clamp(l.sync, 0, kDivisions - 1); l.hz = fin(l.hz, 0.01f, 40, 1); l.shape = fin(l.shape, 0, 1, 0); }
    for (auto& m : p.mod) {
        m.source = ModSource(std::min<int>(int(m.source), int(ModSource::Macro8))); m.engine = std::clamp(m.engine, 0, kEngines - 1); m.param = std::clamp(m.param, 0, kMaxParams - 1);
        m.step = std::clamp(m.step, -1, kSteps - 1); m.depth = fin(m.depth, -1, 1, 0); m.smoothMs = fin(m.smoothMs, 0, 2000, 5); m.cc = std::clamp(m.cc, 0, 127);
    }
}

Graph resolveGraph(const Step& s, double sr) {
    Graph g; int active = 0;
    for (auto& f : s.slots) active += f.engine >= 0;
    if (active == 0) { g.conn[0][kSlots] = 1; return g; }
    if (s.routing == RoutingMode::Serial) {
        int prev = 0;
        for (int i = 0; i < kSlots; ++i) if (s.slots[i].engine >= 0 && !s.slots[i].mute) { g.conn[prev][i] = 1; prev = i + 1; } // muted = bypassed in a chain
        g.conn[prev][kSlots] = 1;
    } else if (s.routing == RoutingMode::Parallel) {
        for (int i = 0; i < kSlots; ++i) if (s.slots[i].engine >= 0) { g.conn[0][i] = 1; g.conn[i + 1][kSlots] = 1.0f / float(active); }
    } else
        for (int a = 0; a <= kSlots; ++a) for (int b = 0; b <= kSlots; ++b) g.conn[a][b] = s.conn[a][b];

    for (int b = 0; b <= kSlots; ++b) {
        int arrive = 0;
        for (int a = 0; a <= b; ++a) if (g.conn[a][b] > 0) arrive = std::max(arrive, g.latency[a]); // forward paths only
        if (b == kSlots) g.outLatency = arrive;
        else { g.arrive[b] = arrive; const Slot& f = s.slots[b]; g.latency[b + 1] = arrive + (f.engine >= 0 ? effectLatency(f.engine, f.algorithm, sr) : 0); }
    }
    return g;
}
int projectLatency(const Project& p, double sr) {
    int l = kSlots * Oversampler4::kLatency; // constant base, so adding a distortion never changes the reported value
    for (auto& t : p.patterns) for (auto& s : t.steps) if (s.state == StepState::Active) l = std::max(l, resolveGraph(s, sr).outLatency);
    return l;
}
} // namespace smfx
