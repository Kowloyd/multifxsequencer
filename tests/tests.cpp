// Self-contained test runner: ./smfx_tests [filter]
#include "smfx/Engine.h"
#include "smfx/Presets.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <thread>

using namespace smfx;

// ---- Allocation guard: counts heap use while the audio thread section is armed ----
static thread_local bool gArmed = false; static std::atomic<int> gAllocs { 0 };
void* operator new(size_t n) { if (gArmed) ++gAllocs; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { if (gArmed && p) ++gAllocs; std::free(p); }
void operator delete(void* p, size_t) noexcept { if (gArmed && p) ++gAllocs; std::free(p); }

static int gFail = 0, gChecks = 0;
#define CHECK(c, ...) do { ++gChecks; if (!(c)) { ++gFail; std::printf("  FAIL %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Rig {
    Engine e; GlobalParams g; HostInfo h; double sr = 48000; std::vector<double> L, R; std::vector<MidiEvent> midi;
    Rig(const Project& p, double rate = 48000) : sr(rate) { h.valid = h.playing = true; g.limiter = false; e.publish(p); e.prepare(sr); e.publish(p); }
    // Renders input through the engine with the given block size (0 = varying sizes).
    void run(const std::function<double(int64_t)>& in, int total, int block = 256) {
        std::vector<double> a, b; Rng r; L.reserve(L.size() + size_t(total)); R.reserve(R.size() + size_t(total));
        a.resize(4096); b.resize(4096); std::vector<double> oa(4096), ob(4096);
        for (int done = 0; done < total;) {
            const int n = std::min(total - done, block ? block : 1 + r.below(700));
            for (int i = 0; i < n; ++i) a[size_t(i)] = b[size_t(i)] = in(t + i);
            gArmed = true; e.process(a.data(), b.data(), nullptr, nullptr, oa.data(), ob.data(), n, g, h, midi.data(), int(midi.size())); gArmed = false;
            midi.clear();
            L.insert(L.end(), oa.begin(), oa.begin() + n); R.insert(R.end(), ob.begin(), ob.begin() + n);
            if (h.playing) h.ppq += n * h.bpm / 60 / sr; t += n; done += n;
        }
    }
    int64_t t = 0;
};
static double tone(int64_t i, double sr = 48000) { return 0.35 * std::sin(2 * kPi * 220 * double(i) / sr) + 0.15 * std::sin(2 * kPi * 1370 * double(i) / sr); }
static double music(int64_t i) { const double t = std::fmod(double(i) / 48000, 0.25); return tone(i) * std::exp(-t * 9) * 1.4; }
static double rms(const std::vector<double>& v, size_t a = 0, size_t b = SIZE_MAX) { double s = 0; b = std::min(b, v.size()); for (size_t i = a; i < b; ++i) s += v[i] * v[i]; return b > a ? std::sqrt(s / double(b - a)) : 0; }
static double peak(const std::vector<double>& v) { double m = 0; for (double x : v) { if (!std::isfinite(x)) return INFINITY; m = std::max(m, std::abs(x)); } return m; }
static void fillAll(Project& p, const Slot& s) { for (auto& st : p.patterns[0].steps) { st.slots[0] = s; st.state = StepState::Active; } }
static std::unique_ptr<Project> blank() { return std::make_unique<Project>(); }

// Makes each trigger audible as a silent hole: a tremolo at full depth is replaced by a muted step.
static void muteStep(Step& s) { assignEffect(s, 0, Filter, 0); s.mute = true; }

static void dryTransparency() {
    auto p = blank(); Rig r(*p); r.run([](int64_t i) { return tone(i); }, 48000, 0);
    double err = 0; const int lat = r.e.latency(); for (size_t i = 1000; i < r.L.size(); ++i) err = std::max(err, std::abs(r.L[i] - tone(int64_t(i) - lat)));
    CHECK(err < 1e-4, "err %g", err); CHECK(lat == 96, "lat %d", lat);
}
static void everyAlgorithm() { // every algorithm: finite, bounded, audible, different from dry, no allocation
    for (int e = 0; e < kEngines; ++e) for (int a = 0; a < int(engineDesc(e).algorithms.size()); ++a) {
        auto p = blank(); fillAll(*p, makeSlot(e, a)); p->rate = 6; // one step = one quarter
        const int mix = paramIndex(e, a, "Mix"); CHECK(mix >= 0, "%s has no Mix", engineDesc(e).name);
        for (auto& s : p->patterns[0].steps) s.slots[0].params[mix] = 1;
        Rig r(*p); r.run(music, 96000, 0);
        const double pk = peak(r.L), v = rms(r.L, 24000); double diff = 0; const int lat = r.e.latency();
        for (size_t i = 24000; i < r.L.size(); ++i) diff += std::pow(r.L[i] - music(int64_t(i) - lat), 2); diff = std::sqrt(diff / double(r.L.size() - 24000));
        CHECK(pk < 4 && pk > 0.02, "%s / %s peak %g", engineDesc(e).name, engineDesc(e).algorithms[size_t(a)], pk);
        CHECK(v > 0.004, "%s / %s silent %g", engineDesc(e).name, engineDesc(e).algorithms[size_t(a)], v);
        CHECK(diff > 0.004, "%s / %s does nothing %g", engineDesc(e).name, engineDesc(e).algorithms[size_t(a)], diff);
    }
    CHECK(gAllocs == 0, "%d heap operations in the audio callback", gAllocs.load());
}
static void algorithmsDiffer() { // no two algorithms of an engine may produce the same signal
    for (int e = 0; e < kEngines; ++e) {
        std::vector<std::vector<double>> outs;
        for (int a = 0; a < int(engineDesc(e).algorithms.size()); ++a) { auto p = blank(); fillAll(*p, makeSlot(e, a)); p->rate = 6; Rig r(*p); r.run(music, 48000); r.L.insert(r.L.end(), r.R.begin(), r.R.end()); outs.push_back(r.L); }
        for (size_t i = 0; i < outs.size(); ++i) for (size_t j = i + 1; j < outs.size(); ++j) { double d = 0; for (size_t k = 0; k < outs[i].size(); ++k) d += std::pow(outs[i][k] - outs[j][k], 2); d = std::sqrt(d / 48000); CHECK(d > 5e-4, "%s: %s == %s (%g)", engineDesc(e).name, engineDesc(e).algorithms[i], engineDesc(e).algorithms[j], d); }
    }
}
static void extremeStability() { // random extreme settings, hot and broken input, then silence: must stay bounded and decay
    Rng r; r.seed(7);
    for (int e = 0; e < kEngines; ++e) for (int a = 0; a < int(engineDesc(e).algorithms.size()); ++a) for (int v = 0; v < 3; ++v) {
        Slot s = makeSlot(e, a); for (float& x : s.params) x = v == 0 ? 0.0f : v == 1 ? 1.0f : float(r.uni());
        auto p = blank(); fillAll(*p, s); p->rate = 9; const double sr = v == 0 ? 44100 : v == 1 ? 96000 : 48000;
        Rig rig(*p, sr); rig.g.tailSeconds = 0.2;
        rig.run([&](int64_t i) { return i % 5000 == 777 ? NAN : i % 7001 == 5 ? INFINITY : 1.5 * r.bi(); }, 24000, 0);
        rig.h.playing = false; rig.run([](int64_t) { return 0.0; }, int(sr * 1.0));
        CHECK(peak(rig.L) <= 8.01, "%s / %s v%d peak %g", engineDesc(e).name, engineDesc(e).algorithms[size_t(a)], v, peak(rig.L));
        CHECK(rms(rig.L, rig.L.size() - 4000) < 1e-3, "%s / %s v%d still sounding %g", engineDesc(e).name, engineDesc(e).algorithms[size_t(a)], v, rms(rig.L, rig.L.size() - 4000));
    }
    CHECK(gAllocs == 0, "allocations %d", gAllocs.load());
}
static void timing() { // muted steps create measurable edges: check they fall on the exact sample at several block sizes
    for (double bpm : { 120.0, 97.3 }) for (int block : { 1, 64, 333, 2048, 0 }) {
        auto p = blank(); for (int i = 1; i < kSteps; i += 2) muteStep(p->patterns[0].steps[i]);
        Rig r(*p); r.h.bpm = bpm; r.run([](int64_t) { return 0.5; }, 60000, block); const int lat = r.e.latency();
        const double stepLen = 0.25 * 60 / bpm * 48000;
        for (int s = 1; s < 8; s += 2) {
            int64_t edge = -1; for (int64_t i = int64_t(s * stepLen) - 200 + lat; i < int64_t(r.L.size()); ++i) if (r.L[size_t(i)] < 0.4999) { edge = i; break; }
            CHECK(std::abs(double(edge - lat) - s * stepLen) <= 2.0, "bpm %g block %d step %d edge %g expected %g", bpm, block, s, double(edge - lat), s * stepLen);
        }
    }
}
static void blockSizeInvariance() {
    auto p = blank(); p->patterns[0] = factoryPatterns()[1].pattern; std::vector<double> ref;
    for (int block : { 512, 32, 0 }) { Rig r(*p); r.run(music, 96000, block); if (ref.empty()) { ref = r.L; continue; } double d = 0; for (size_t i = 0; i < ref.size(); ++i) d += std::pow(ref[i] - r.L[i], 2); d = std::sqrt(d / 96000); CHECK(d < 0.02, "block %d differs by %g rms", block, d); }
}
static void sequencerLogic() {
    auto p = blank(); Pattern& t = p->patterns[0]; for (auto& s : t.steps) assignEffect(s, 0, Filter, 0);
    const double L = 0.25; const auto at = [&](double k) { return Sequencer::evaluate(*p, k * L + 1e-6); };
    for (int k = 0; k < 40; ++k) CHECK(at(k).step == k % 16, "k %d", k);
    CHECK(at(-1).step == 15, "pre-roll");
    t.length = 5; CHECK(at(7).step == 2, "length"); t.direction = Direction::Reverse; CHECK(at(0).step == 4 && at(6).step == 3, "reverse");
    t.direction = Direction::PingPong; { const int want[] = { 0, 1, 2, 3, 4, 3, 2, 1, 0, 1 }; for (int k = 0; k < 10; ++k) CHECK(at(k).step == want[k], "pingpong %d", k); }
    t.direction = Direction::Random; { std::set<int> seen; for (int k = 0; k < 100; ++k) { CHECK(at(k).step == at(k).step && at(k).step < 5, "rnd"); seen.insert(at(k).step); } CHECK(seen.size() == 5, "random covers %zu", seen.size()); }
    t.direction = Direction::Forward; t.length = 16;
    p->swing = 0.5f; CHECK(at(1.1).step == 0 && at(1.3).step == 1 && at(2).step == 2, "swing"); p->swing = 0;
    t.gate = 0.5f; CHECK(at(0.4).gateOpen && !at(0.6).gateOpen, "gate"); t.gate = 1;
    t.steps[3].ratchet = 4; { std::set<int64_t> keys; for (int x = 0; x < 100; ++x) keys.insert(at(3 + x * 0.01).key); CHECK(keys.size() == 4, "ratchet keys %zu", keys.size()); }
    p->chainLength = 2; p->chain[0] = 0; p->chain[1] = 3; p->patterns[3].length = 2; CHECK(at(16).pattern == 3 && at(18).pattern == 0 && at(18).displayStep == 0, "chain"); p->chainLength = 0;
    CHECK(Sequencer::evaluate(*p, 0, 3).pattern == 3, "override");
    t.steps[5].solo = true; CHECK(at(5).step == 5 && at(6).step == -1, "solo"); t.steps[5].solo = false; t.steps[6].enabled = false; CHECK(at(6).step == -1, "disabled");
}
static void emptyAndSkip() {
    auto p = blank(); Pattern& t = p->patterns[0]; t.length = 4;
    for (int i : { 0, 1, 3 }) assignEffect(t.steps[i], 0, Filter, 0);
    const auto at = [&](double k) { return Sequencer::evaluate(*p, k * 0.25 + 1e-6); };
    CHECK(at(2).step == -1 && at(2).displayStep == 2, "empty is dry but takes its time");
    t.steps[2].state = StepState::Skip; t.skipPolicy = SkipPolicy::Jump; CHECK(at(2).step == 3 && at(3).step == 0, "jump removes the step");
    t.skipPolicy = SkipPolicy::Hold; CHECK(at(2).step == 1 && at(2).key == at(1).key && at(3).step == 3, "hold continues without retrigger");
    t.skipPolicy = SkipPolicy::Repeat; CHECK(at(2).step == 1 && at(2).key != at(1).key, "repeat retriggers");
    for (auto& s : t.steps) s.state = StepState::Skip; for (auto pol : { SkipPolicy::Jump, SkipPolicy::Hold, SkipPolicy::Repeat }) { t.skipPolicy = pol; CHECK(at(1).step == -1, "all skipped is dry"); }
}
static void probability() {
    auto p = blank(); int hits = 0; for (int64_t k = 0; k < 20000; ++k) hits += Sequencer::probabilityPasses(*p, k, 0.3f);
    CHECK(std::abs(hits / 20000.0 - 0.3) < 0.015, "hit rate %g", hits / 20000.0);
    int never = 0, always = 0; for (int64_t k = 0; k < 500; ++k) { never += Sequencer::probabilityPasses(*p, k, 0); always += Sequencer::probabilityPasses(*p, k, 1); } CHECK(never == 0 && always == 500, "limits");
}
static void transport() {
    auto p = blank(); p->patterns[0] = factoryPatterns()[3].pattern; Rig r(*p); // loop, relocation, tempo change, stop
    r.run(music, 24000); r.h.ppq = 0; r.run(music, 24000, 0); r.h.ppq = 101.37; r.h.bpm = 173; r.run(music, 24000); r.h.playing = false; r.run(music, 48000 * 3); r.h.playing = true; r.h.ppq = -1; r.run(music, 24000);
    CHECK(peak(r.L) < 4, "peak %g", peak(r.L));
    r.h.playing = false; const size_t s = r.L.size(); r.run([](int64_t i) { return tone(i); }, 48000 * 4); const int lat = r.e.latency(); double err = 0; const int64_t t0 = r.t - int64_t(r.L.size());
    for (size_t i = s + 48000 * 3; i < r.L.size(); ++i) err = std::max(err, std::abs(r.L[i] - tone(int64_t(i) + t0 - lat))); CHECK(err < 1e-3, "stopped transport is dry, err %g", err);
    for (int run = 0; run < 2; ++run) { static std::vector<double> first; Rig q(*p); q.run(music, 48000); if (!run) first = q.L; else CHECK(first == q.L, "renders are repeatable"); }
}
static void midi() {
    auto p = blank(); muteStep(p->patterns[0].steps[4]); Rig r(*p); r.h.playing = false; r.g.noteTrigger = true; const auto dc = [](int64_t) { return 0.5; };
    r.run(dc, 4800); r.midi = { { 100, 0x90, Engine::kFirstNote + 4, 100 } }; const size_t s = r.L.size(); r.run(dc, 4800, 4096); r.midi = { { 0, 0x80, Engine::kFirstNote + 4, 0 } }; r.run(dc, 9600);
    size_t e = s; while (e < r.L.size() && r.L[e] > 0.4999) ++e; CHECK(std::abs(int(e - s) - 100 - r.e.latency()) <= 2, "note offset %zu", e - s); CHECK(std::abs(r.L.back() - 0.5) < 1e-3, "note off returns to dry");
    Rig c(*p); c.g.sync = SyncSource::MidiClock; c.h.valid = false; const double tick = 60.0 / 140 / 24 * 48000; double next = 0; int64_t now = 0; bool started = false; // MIDI clock at 140 bpm
    for (int b = 0; b < 1200; ++b) { if (!started) { c.midi.push_back({ 0, 0xFA, 0, 0 }); started = true; } while (next < double(now + 128)) { c.midi.push_back({ int(next - double(now)), 0xF8, 0, 0 }); next += tick; } c.run(dc, 128, 128); now += 128; }
    CHECK(std::abs(double(c.e.uiBpm.load()) - 140) < 1.5, "clock tempo %g", double(c.e.uiBpm.load())); CHECK(c.e.uiPlaying.load(), "running");
    c.midi.push_back({ 0, 0xFC, 0, 0 }); c.run(dc, 128); CHECK(!c.e.uiPlaying.load(), "stopped");
}
static void routing() {
    auto p = blank(); Step& s = p->patterns[0].steps[0]; p->patterns[0].length = 1;
    assignEffect(s, 0, Distortion, 0); assignEffect(s, 1, Spectral, 1); assignEffect(s, 2, Bitcrusher, 0);
    CHECK(resolveGraph(s, 48000).outLatency == 1048, "serial latency"); s.routing = RoutingMode::Parallel; CHECK(resolveGraph(s, 48000).outLatency == 1024, "parallel latency");
    // With every mix at 0 %, all modes must return the dry signal, time-aligned (parallel branches do not comb).
    for (auto& f : s.slots) if (f.engine >= 0) f.params[paramIndex(f.engine, f.algorithm, "Mix")] = 0;
    for (auto m : { RoutingMode::Serial, RoutingMode::Parallel, RoutingMode::Hybrid }) {
        s.routing = m; Rig r(*p); r.run([](int64_t i) { return tone(i); }, 48000); const int lat = r.e.latency(); double err = 0; for (size_t i = 9000; i < r.L.size(); ++i) err = std::max(err, std::abs(r.L[i] - tone(int64_t(i) - lat))); CHECK(err < 1e-3, "mode %d err %g lat %d", int(m), err, lat);
    }
    s.routing = RoutingMode::Hybrid; for (auto& row : s.conn) for (float& c : row) c = 1; // every path open, feedback included
    for (auto& f : s.slots) if (f.engine >= 0) f.params[paramIndex(f.engine, f.algorithm, "Mix")] = 0.7f;
    Rig r(*p); r.run(music, 96000, 0); CHECK(peak(r.L) < 8.01, "full matrix peak %g", peak(r.L)); CHECK(gAllocs == 0, "allocations");
    s.slots[0].pan = -1; s.slots[1] = s.slots[2] = Slot(); s.routing = RoutingMode::Serial; Rig q(*p); q.run(music, 24000); CHECK(rms(q.R, 4000) < 1e-3 && rms(q.L, 4000) > 0.01, "pan %g %g", rms(q.L, 4000), rms(q.R, 4000));
}
static void smoothing() { // step changes and live edits must not click
    auto p = blank(); for (int i = 0; i < kSteps; i += 2) { assignEffect(p->patterns[0].steps[i], 0, Filter, 0); }
    Rig r(*p); const auto sine = [](int64_t i) { return 0.5 * std::sin(2 * kPi * 110 * double(i) / 48000); };
    for (int j = 0; j < 40; ++j) { for (auto& s : p->patterns[0].steps) s.slots[0].params[0] = j & 1 ? 0.9f : 0.35f; r.e.publish(*p); r.run(sine, 1700); }
    double jump = 0; for (size_t i = 5000; i < r.L.size(); ++i) jump = std::max(jump, std::abs(r.L[i] - r.L[i - 1])); CHECK(jump < 0.03, "largest sample step %g (sine itself 0.0072)", jump);
}
static void sampleRatesAndMono() {
    for (double sr : { 44100.0, 88200.0, 96000.0, 192000.0 }) { auto p = blank(); p->patterns[0] = factoryPatterns()[7].pattern; Rig r(*p, sr); r.run([&](int64_t i) { return tone(i, sr); }, int(sr)); CHECK(peak(r.L) < 4 && rms(r.L, 8000) > 0.01, "sr %g", sr); r.e.prepare(48000); r.run(music, 20000); CHECK(std::isfinite(peak(r.L)), "rate change"); }
}
static void randomization() {
    RandomSettings s; s.amount = 0.8f; s.seed = 42; Pattern a, b; setName(a, "x"); b = a; randomizePattern(a, s, RndAll); randomizePattern(b, s, RndAll);
    PatternPreset pa { "a", "c", a }, pb { "a", "c", b }; CHECK(savePattern(pa) == savePattern(pb), "same seed, same pattern"); s.seed = 43; randomizePattern(b, s, RndAll); pb.pattern = b; CHECK(savePattern(pa) != savePattern(pb), "other seed differs");
    Pattern c = a; int active = -1; for (int i = 0; i < kSteps; ++i) if (c.steps[i].activeSlots()) active = i; CHECK(active >= 0, "has effects");
    c.steps[active].locked = true; const Pattern before = c; randomizePattern(c, s, RndAll); CHECK(std::equal(c.steps[active].slots[0].params, c.steps[active].slots[0].params + kMaxParams, before.steps[active].slots[0].params) && c.steps[active].slots[0].engine == before.steps[active].slots[0].engine, "locked step untouched");
    Pattern d; assignEffect(d.steps[0], 0, Delay, 2); d.steps[0].slots[0].locked = true; d.steps[0].slots[0].paramLocks = 0; for (uint64_t i = 0; i < 50; ++i) { s.seed = i; randomizePattern(d, s, RndAll & ~uint32_t(RndStepOrder)); CHECK(d.steps[0].slots[0].engine == Delay && d.steps[0].slots[0].algorithm == 2, "locked effect"); }
    Pattern f; assignEffect(f.steps[0], 0, Delay, 0); f.steps[0].slots[0].paramLocks = 1 << 2; const float keep = f.steps[0].slots[0].params[2]; s.minimum[Delay][0] = 0.4f; s.maximum[Delay][0] = 0.5f; s.amount = 1;
    randomizePattern(f, s, RndParameters); CHECK(f.steps[0].slots[0].params[2] == keep, "locked parameter"); CHECK(f.steps[0].slots[0].params[0] >= 0.4f && f.steps[0].slots[0].params[0] <= 0.5f, "limits");
    UndoHistory<Pattern> u; u.push(before); Pattern now = c; CHECK(u.undo(now) && now.steps[active].slots[0].engine == before.steps[active].slots[0].engine && u.redo(now), "undo/redo");
    for (uint64_t seed = 0; seed < 25; ++seed) { s = RandomSettings(); s.amount = 1; s.seed = seed; auto p = blank(); randomizePattern(p->patterns[0], s, RndAll); Rig r(*p); r.run(music, 72000, 0); CHECK(peak(r.L) < 6, "seed %d peak %g", int(seed), peak(r.L)); }
    CHECK(gAllocs == 0, "allocations %d", gAllocs.load());
}
static void presetsAndState() {
    int algos = 0; for (int e = 0; e < kEngines; ++e) for (int a = 0; a < int(engineDesc(e).algorithms.size()); ++a) { ++algos; CHECK(factoryEffects(e, a).size() >= 5, "%s/%d", engineDesc(e).name, a); }
    std::printf("  %d algorithms, %zu effect presets, %zu pattern presets\n", algos, factoryEffects().size(), factoryPatterns().size());
    for (auto& f : factoryPatterns()) { auto p = blank(); p->patterns[0] = f.pattern; Rig r(*p); r.run(music, 120000); const double pk = peak(r.L), v = rms(r.L); CHECK(pk < 3 && v > 0.02, "%s peak %g rms %g", f.name.c_str(), pk, v); }
    auto d = std::make_unique<Document>(), q = std::make_unique<Document>(); d->presetName = "Moj \"klavir\" \xC5\xA1"; for (int i = 0; i < kPatterns; ++i) { RandomSettings s; s.seed = uint64_t(i); s.amount = 1; randomizePattern(d->project.patterns[i], s, RndAll); }
    d->project.swing = 0.123f; d->project.seed = 0xFFFFFFFFFFFFFFF1ull; d->project.chainLength = 3; d->project.chain[2] = 9; d->project.mod[5] = { ModSource::MidiCC, 3, 0, 7, -0.6f, false, 20, 74 }; d->random.seed = 99; d->random.maximum[3][0] = 0.7f; d->project.patterns[2].steps[1].slots[0].paramLocks = 0x155;
    const std::string text = saveDocument(*d); CHECK(loadDocument(text, *q), "load"); CHECK(saveDocument(*q) == text, "project round trip"); CHECK(q->presetName == d->presetName && q->project.seed == d->project.seed, "fields");
    CHECK(loadDocument(text + "future 1 2 3\nmod 99 1 1\nstep 77 1\nslot 9 9 9\n", *q) && saveDocument(*q) == text, "unknown data is ignored");
    CHECK(!loadDocument("garbage", *q) && !loadDocument("", *q) && saveDocument(*q) == text, "bad data leaves the state alone");
    Rng r; for (int i = 0; i < 300; ++i) { std::string t = text; for (int k = 0; k < 40; ++k) t[size_t(r.below(int(t.size())))] = char(32 + r.below(90)); loadDocument(t, *q); }
    const auto dir = std::filesystem::temp_directory_path() / "smfx_test_lib"; std::filesystem::remove_all(dir); PresetLibrary lib(dir); using K = PresetLibrary::Kind;
    EffectPreset e = factoryEffects()[3]; e.name = "Test: A/B"; CHECK(lib.save(e, false) && !lib.save(e, false) && lib.save(e, true), "save / save as"); auto hit = lib.search(K::Effect, "test"); CHECK(hit.size() == 1, "search %zu", hit.size());
    CHECK(lib.rename(hit[0], "Renamed") && lib.search(K::Effect, "renamed").size() == 1 && lib.search(K::Effect, "test:").empty(), "rename"); hit = lib.search(K::Effect, "renamed"); lib.setFavourite(hit[0], true); CHECK(PresetLibrary(dir).search(K::Effect, "", "", true).size() == 1, "favourite persists");
    CHECK(lib.exportFile(hit[0], dir / "x.txt") && lib.remove(hit[0]) && lib.importFile(dir / "x.txt") && lib.search(K::Effect, "renamed").size() == 1, "export, delete, import"); CHECK(!lib.remove(lib.search(K::Pattern)[0]), "factory presets are read-only");
    CHECK(lib.save("Whole", *d, false) && lib.load(lib.search(K::Project)[0], *q) && q->project.seed == d->project.seed, "project preset"); CHECK(lib.categories(K::Pattern).size() > 4, "categories"); std::filesystem::remove_all(dir);
}
static void modulation() {
    auto p = blank(); p->patterns[0].length = 1; assignEffect(p->patterns[0].steps[0], 0, Filter, 0); p->patterns[0].steps[0].slots[0].params[0] = 0.1f; p->mod[0] = { ModSource::Macro1, Filter, 0, -1, 1.0f, false, 5, 0 };
    Rig a(*p), b(*p); b.g.macros[0] = 1; const auto hi = [](int64_t i) { return 0.4 * std::sin(2 * kPi * 3000 * double(i) / 48000); }; a.run(hi, 24000); b.run(hi, 24000); CHECK(rms(b.L, 12000) > 20 * rms(a.L, 12000), "macro opens the filter %g %g", rms(a.L, 12000), rms(b.L, 12000));
    p->mod[0].step = 3; Rig c(*p); c.g.macros[0] = 1; c.run(hi, 24000); CHECK(rms(c.L, 12000) < 2 * rms(a.L, 12000), "step filter");
    p->mod[0] = { ModSource::MidiCC, Filter, 0, -1, 1.0f, false, 5, 74 }; Rig m(*p); m.midi = { { 0, 0xB0, 74, 127 } }; m.run(hi, 24000); CHECK(rms(m.L, 12000) > 20 * rms(a.L, 12000), "cc");
    for (int s = 1; s <= int(ModSource::Macro8); ++s) { for (int r = 0; r < kModRows; ++r) p->mod[r] = { ModSource(s), Filter, r % 7, -1, r & 1 ? 1.0f : -1.0f, true, 0, r }; Rig x(*p); x.run(music, 24000); CHECK(peak(x.L) < 6, "source %d", s); }
}
static void delayTime() { // synced echo must land on the exact sample
    auto p = blank(); p->patterns[0].length = 1; p->rate = 1; Step& s = p->patterns[0].steps[0]; assignEffect(s, 0, Delay, 0); auto& f = s.slots[0]; const auto set = [&](const char* n, double v) { const int i = paramIndex(Delay, 0, n); f.params[i] = float(paramDescs(Delay, 0)[size_t(i)].toNorm(v)); }; set("Mix", 100); set("Modulation", 0); set("Saturation", 0);
    Rig r(*p); r.run([](int64_t i) { return i == 1000 ? 1.0 : 0.0; }, 40000); size_t m = 0; for (size_t i = 0; i < r.L.size(); ++i) if (std::abs(r.L[i]) > std::abs(r.L[m])) m = i;
    CHECK(std::abs(double(m) - r.e.latency() - 1000 - 12000) <= 1, "echo at %zu", m);
}
static void pitchAccuracy() { // +12 st of 220 Hz: energy at 440 dominates
    auto p = blank(); fillAll(*p, makeSlot(Pitch, 0)); p->patterns[0].length = 1; p->rate = 1; auto& f = p->patterns[0].steps[0].slots[0]; f.params[0] = float(paramDescs(Pitch, 0)[0].toNorm(12)); f.params[5] = 1;
    Rig r(*p); r.run([](int64_t i) { return 0.5 * std::sin(2 * kPi * 220 * double(i) / 48000); }, 60000); const auto g = [&](double hz) { double a = 0, b = 0; for (size_t i = 12000; i < 60000; ++i) { a += r.L[i] * std::cos(2 * kPi * hz * double(i) / 48000); b += r.L[i] * std::sin(2 * kPi * hz * double(i) / 48000); } return std::hypot(a, b); };
    double up = 0; for (double q = 425; q <= 455; q += 1) up = std::max(up, g(q)); CHECK(up > 10 * g(220), "up %g base %g", up, g(220));
}
static void liveEdits() { // whole-pattern edits while audio runs
    auto p = blank(); Rig r(*p); std::atomic<bool> stop { false };
    int n = 0; for (int i = 0; i < 200; ++i) { RandomSettings s; s.seed = uint64_t(i); randomizePattern(p->patterns[0], s, RndAll); r.e.publish(*p); r.run(music, 300, 0); ++n; }
    CHECK(peak(r.L) < 8.01 && n == 200, "peak %g", peak(r.L));
}
static void concurrentPublish() { // GUI thread publishing as fast as it can while audio renders (run under TSan as well)
    auto p = blank(); Rig r(*p); std::atomic<bool> stop { false }; std::atomic<int> count { 0 };
    std::thread gui([&] { auto q = blank(); for (uint64_t i = 0; !stop; ++i) { RandomSettings s; s.seed = i; randomizePattern(q->patterns[0], s, RndAll); r.e.publish(*q); ++count; } });
    r.run(music, 96000, 128); stop = true; gui.join(); CHECK(peak(r.L) < 8.01 && count > 10, "peak %g, %d publishes", peak(r.L), count.load());
}
static void performance() {
    double worst = 0; const char* name = ""; double sum = 0; int n = 0;
    for (auto& f : factoryPatterns()) { auto p = blank(); p->patterns[0] = f.pattern; Rig r(*p); const auto t0 = std::chrono::steady_clock::now(); r.run(music, 48000 * 4); const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 4 * 100; sum += cpu; ++n; if (cpu > worst) { worst = cpu; name = f.name.c_str(); } }
    std::printf("  CPU of one core at 48 kHz: average %.1f %%, worst %.1f %% (%s)\n", sum / n, worst, name); CHECK(worst < 100, "real time");
}

int main(int argc, char** argv) {
    const std::pair<const char*, void (*)()> tests[] = { { "dry", dryTransparency }, { "algorithms", everyAlgorithm }, { "distinct", algorithmsDiffer }, { "stability", extremeStability }, { "timing", timing }, { "blocksize", blockSizeInvariance }, { "sequencer", sequencerLogic }, { "skip", emptyAndSkip }, { "probability", probability }, { "transport", transport }, { "midi", midi }, { "routing", routing }, { "smoothing", smoothing }, { "samplerate", sampleRatesAndMono }, { "random", randomization }, { "presets", presetsAndState }, { "modulation", modulation }, { "delaytime", delayTime }, { "pitch", pitchAccuracy }, { "edits", liveEdits }, { "concurrent", concurrentPublish }, { "performance", performance } };
    for (auto& [n, f] : tests) { if (argc > 1 && std::string(n).find(argv[1]) == std::string::npos) continue; const int before = gFail; std::printf("%s\n", n); std::fflush(stdout); f(); std::printf("  %s\n", gFail == before ? "ok" : "FAILED"); }
    std::printf("%d checks, %d failed\n", gChecks, gFail); return gFail ? 1 : 0;
}
