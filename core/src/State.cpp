#include "smfx/State.h"
#include <iomanip>
#include <sstream>

namespace smfx {
namespace {
std::ostringstream out() { std::ostringstream o; o.imbue(std::locale::classic()); o << std::setprecision(9); return o; }

void writeSlot(std::ostream& o, const Slot& s) {
    o << s.engine << ' ' << s.algorithm << ' ' << s.gain << ' ' << s.pan << ' ' << s.mute << ' ' << s.locked << ' ' << s.paramLocks;
    for (float v : s.params) o << ' ' << v;
}
void writePattern(std::ostream& o, int index, const Pattern& p) {
    const Step blank;
    o << "pattern " << index << ' ' << std::quoted(std::string(p.name)) << ' ' << p.length << ' ' << int(p.direction) << ' ' << int(p.skipPolicy) << ' ' << p.gate << '\n';
    for (int i = 0; i < kSteps; ++i) {
        const Step& s = p.steps[i];
        o << "step " << i << ' ' << int(s.state) << ' ' << s.enabled << ' ' << s.mute << ' ' << s.solo << ' ' << s.locked << ' ' << s.accent << ' ' << s.probability << ' ' << s.intensity << ' ' << s.ratchet << ' ' << int(s.routing) << '\n';
        if (!std::equal(&s.conn[0][0], &s.conn[0][0] + 25, &blank.conn[0][0])) { o << "conn"; for (auto& r : s.conn) for (float c : r) o << ' ' << c; o << '\n'; }
        for (int k = 0; k < kSlots; ++k) if (s.slots[k].engine >= 0) { o << "slot " << k << ' '; writeSlot(o, s.slots[k]); o << '\n'; }
    }
}
// Reads a value if present, otherwise leaves the default.
template <class T> void get(std::istream& i, T& v) { T t {}; if (i >> t) v = t; }
template <class E> void getEnum(std::istream& i, E& v) { int t = int(v); if (i >> t) v = E(t < 0 ? 0 : t); }

void readSlot(std::istream& i, Slot& s) {
    s = Slot(); get(i, s.engine); get(i, s.algorithm); get(i, s.gain); get(i, s.pan); get(i, s.mute); get(i, s.locked); get(i, s.paramLocks);
    for (float& v : s.params) get(i, v);
}
struct PatternReader { // consumes pattern / step / conn / slot lines
    Pattern* pat = nullptr; Step* step = nullptr;
    void begin(std::istream& i, Pattern& p) {
        p = Pattern(); pat = &p; step = nullptr; std::string n; i >> std::quoted(n); setName(p, n);
        get(i, p.length); getEnum(i, p.direction); getEnum(i, p.skipPolicy); get(i, p.gate);
    }
    void line(const std::string& key, std::istream& i) {
        int n = -1;
        if (key == "step" && pat && i >> n && n >= 0 && n < kSteps) { step = &pat->steps[n]; Step& s = *step; getEnum(i, s.state); get(i, s.enabled); get(i, s.mute); get(i, s.solo); get(i, s.locked); get(i, s.accent); get(i, s.probability); get(i, s.intensity); get(i, s.ratchet); getEnum(i, s.routing); }
        else if (key == "conn" && step) { for (auto& r : step->conn) for (float& c : r) get(i, c); }
        else if (key == "slot" && step && i >> n && n >= 0 && n < kSlots) readSlot(i, step->slots[n]);
    }
};
template <class F> bool parse(const std::string& text, const char* magic, int& version, F&& f) {
    std::istringstream all(text); std::string line;
    if (!std::getline(all, line)) return false;
    std::istringstream head(line); std::string m; version = 0;
    if (!(head >> m >> version) || m != magic || version < 1) return false;
    while (std::getline(all, line)) { std::istringstream l(line); l.imbue(std::locale::classic()); std::string key; if (l >> key) f(key, l); }
    return true;
}
// Upgrade hook: when the format changes, bump kStateVersion and convert older documents here.
void migrate(Document&, int /*fromVersion*/) {}
} // namespace

std::string saveDocument(const Document& d) {
    auto o = out(); const Project& p = d.project;
    o << "SMFX-PROJECT " << kStateVersion << "\npreset " << std::quoted(d.presetName) << "\nglobal " << p.current << ' ' << p.rate << ' ' << p.swing << ' ' << p.seed << "\nchain " << p.chainLength;
    for (int c : p.chain) o << ' ' << c;
    o << '\n';
    for (int i = 0; i < 2; ++i) o << "lfo " << i << ' ' << p.lfo[i].sync << ' ' << p.lfo[i].hz << ' ' << p.lfo[i].shape << '\n';
    for (int i = 0; i < kModRows; ++i) if (const auto& m = p.mod[i]; m.source != ModSource::None) o << "mod " << i << ' ' << int(m.source) << ' ' << m.engine << ' ' << m.param << ' ' << m.step << ' ' << m.depth << ' ' << m.bipolar << ' ' << m.smoothMs << ' ' << m.cc << '\n';
    o << "random " << d.random.amount << ' ' << d.random.seed << ' ' << d.random.targets << ' ' << d.random.engines << '\n';
    for (int e = 0; e < kEngines; ++e) { o << "limits " << e; for (int k = 0; k < kMaxParams; ++k) o << ' ' << d.random.minimum[e][k] << ' ' << d.random.maximum[e][k]; o << '\n'; }
    for (int i = 0; i < kPatterns; ++i) writePattern(o, i, p.patterns[i]);
    return o.str();
}
std::string saveEffect(const EffectPreset& e) { auto o = out(); o << "SMFX-EFFECT " << kStateVersion << "\nmeta " << std::quoted(e.name) << ' ' << std::quoted(e.category) << "\neffect "; writeSlot(o, e.slot); o << '\n'; return o.str(); }
std::string savePattern(const PatternPreset& p) { auto o = out(); o << "SMFX-PATTERN " << kStateVersion << "\nmeta " << std::quoted(p.name) << ' ' << std::quoted(p.category) << '\n'; writePattern(o, 0, p.pattern); return o.str(); }

bool loadDocument(const std::string& text, Document& target) {
    auto d = std::make_unique<Document>(); PatternReader r; int version = 0; Project& p = d->project;
    const bool ok = parse(text, "SMFX-PROJECT", version, [&](const std::string& key, std::istream& i) {
        int n = -1;
        if (key == "preset") i >> std::quoted(d->presetName);
        else if (key == "global") { get(i, p.current); get(i, p.rate); get(i, p.swing); get(i, p.seed); }
        else if (key == "chain") { get(i, p.chainLength); for (int& c : p.chain) get(i, c); }
        else if (key == "lfo" && i >> n && n >= 0 && n < 2) { get(i, p.lfo[n].sync); get(i, p.lfo[n].hz); get(i, p.lfo[n].shape); }
        else if (key == "mod" && i >> n && n >= 0 && n < kModRows) { auto& m = p.mod[n]; getEnum(i, m.source); get(i, m.engine); get(i, m.param); get(i, m.step); get(i, m.depth); get(i, m.bipolar); get(i, m.smoothMs); get(i, m.cc); }
        else if (key == "random") { get(i, d->random.amount); get(i, d->random.seed); get(i, d->random.targets); get(i, d->random.engines); }
        else if (key == "limits" && i >> n && n >= 0 && n < kEngines) for (int k = 0; k < kMaxParams; ++k) { get(i, d->random.minimum[n][k]); get(i, d->random.maximum[n][k]); }
        else if (key == "pattern" && i >> n && n >= 0 && n < kPatterns) r.begin(i, p.patterns[n]);
        else r.line(key, i);
    });
    if (!ok) return false;
    migrate(*d, version); sanitise(d->project);
    for (auto* a : { &d->random.minimum, &d->random.maximum }) for (auto& row : *a) for (float& v : row) v = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.5f;
    d->random.amount = std::isfinite(d->random.amount) ? std::clamp(d->random.amount, 0.0f, 1.0f) : 0.5f;
    target = *d; return true;
}
bool loadEffect(const std::string& text, EffectPreset& target) {
    EffectPreset e; int v = 0; bool body = false;
    if (!parse(text, "SMFX-EFFECT", v, [&](const std::string& key, std::istream& i) { if (key == "meta") i >> std::quoted(e.name) >> std::quoted(e.category); else if (key == "effect") { readSlot(i, e.slot); body = true; } }) || !body) return false;
    Step s; s.slots[0] = e.slot; sanitise(s); if (s.slots[0].engine < 0) return false;
    e.slot = s.slots[0]; target = e; return true;
}
bool loadPattern(const std::string& text, PatternPreset& target) {
    auto tmp = std::make_unique<Project>(); PatternPreset p; PatternReader r; int v = 0; bool body = false;
    if (!parse(text, "SMFX-PATTERN", v, [&](const std::string& key, std::istream& i) { int n; if (key == "meta") i >> std::quoted(p.name) >> std::quoted(p.category); else if (key == "pattern" && i >> n) { r.begin(i, p.pattern); body = true; } else r.line(key, i); }) || !body) return false;
    tmp->patterns[0] = p.pattern; sanitise(*tmp); p.pattern = tmp->patterns[0]; target = p; return true;
}
} // namespace smfx
