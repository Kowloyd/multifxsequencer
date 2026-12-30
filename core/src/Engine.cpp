#include "smfx/Engine.h"
#if defined(__SSE2__) || defined(_M_X64)
 #include <immintrin.h>
#endif

namespace smfx {
namespace {
struct FlushDenormals {
#if defined(__SSE2__) || defined(_M_X64)
    unsigned old = _mm_getcsr();
    FlushDenormals() { _mm_setcsr(old | 0x8040); }
    ~FlushDenormals() { _mm_setcsr(old); }
#elif defined(__aarch64__) && !defined(_MSC_VER)
    uint64_t old;
    FlushDenormals() { asm volatile("mrs %0, fpcr" : "=r"(old)); asm volatile("msr fpcr, %0" : : "r"(old | (1ull << 24))); }
    ~FlushDenormals() { asm volatile("msr fpcr, %0" : : "r"(old)); }
#endif
};
double ceiling(double x) { const double a = std::abs(x); return a <= 0.89 ? x : std::copysign(0.89 + 0.108 * std::tanh((a - 0.89) / 0.108), x); }
} // namespace

Engine::Engine() : snaps_(3) {}

void Engine::prepare(double sr) {
    sr_ = sr;
    for (auto& v : voices_) v.prepare(sr);
    history_.prepare(int(5.5 * sr));
    cur_ = -1; key_ = INT64_MIN; curLatency_ = -1; now_ = 0; lastClock_ = -1; note_ = -1; env_ = 0; gate_ = false; curStep_ = -2;
    for (auto& s : snaps_) s.latency = projectLatency(s.project, sr);
    latency_ = snaps_[size_t(writeIdx_)].latency;
}

void Engine::publish(const Project& p) {
    auto& s = snaps_[size_t(writeIdx_)];
    s.project = p; sanitise(s.project); s.latency = projectLatency(s.project, sr_); latency_ = s.latency;
    writeIdx_ = middle_.exchange(writeIdx_ | 4, std::memory_order_acq_rel) & 3;
}

void Engine::trigger(const Step* step, int index, int64_t key, double level) {
    // Pick a free voice; otherwise steal the one that was released first.
    int pick = -1, oldest = -1;
    for (int i = 0; i < kVoices; ++i) {
        if (!voices_[i].active()) { if (pick < 0) pick = i; }
        else if (voices_[i].releasing()) { if (oldest < 0 || voices_[i].releaseAge() > voices_[oldest].releaseAge()) oldest = i; }
    }
    if (pick < 0) { pick = oldest >= 0 ? oldest : (cur_ + 1) % kVoices; voices_[pick].kill(); }
    const bool fade = cur_ >= 0;
    if (cur_ >= 0 && cur_ != pick) voices_[cur_].release();
    StartInfo si { &history_, history_.pos(), bpm_, hash64(project().seed ^ uint64_t(key) * 0x9E3779B97F4A7C15ull) };
    rand_ = hashUnit(si.seed ^ 0xABCD);
    voices_[pick].start(step, index, si, curLatency_, level, fade, mod_);
    cur_ = pick;
}

void Engine::handleMidi(const MidiEvent& e, const GlobalParams& g) {
    const int type = e.status & 0xF0;
    if (e.status == 0xF8) { // 24 clocks per quarter note
        if (lastClock_ >= 0) { const double b = 60.0 * sr_ / (24.0 * double(std::max<int64_t>(1, now_ - lastClock_))); if (b > 20 && b < 400) midiBpm_ += (std::abs(b - midiBpm_) > 8 ? 0.5 : 0.08) * (b - midiBpm_); }
        lastClock_ = now_;
        if (midiRunning_) { midiPos_ += 1.0 / 24; if (g.sync == SyncSource::MidiClock) pos_ += 0.25 * (midiPos_ - pos_); }
    } else if (e.status == 0xFA) { midiRunning_ = true; midiPos_ = -1.0 / 24; if (g.sync == SyncSource::MidiClock) { pos_ = 0; ++epoch_; } } // the first clock after Start is beat 0
    else if (e.status == 0xFB) midiRunning_ = true;
    else if (e.status == 0xFC) midiRunning_ = false;
    else if (type == 0xB0) cc_[e.d1 & 127] = (e.d2 & 127) / 127.0;
    else if (type == 0x90 && e.d2 > 0) { velocity_ = (e.d2 & 127) / 127.0; if (e.d1 >= kFirstNote && e.d1 < kFirstNote + kSteps) { note_ = e.d1 - kFirstNote; ++noteCount_; } }
    else if (type == 0x80 || type == 0x90) { if (note_ == e.d1 - kFirstNote) note_ = -1; }
}

void Engine::updateModulation(const GlobalParams& g, double ppq, bool playing, double bpm, int n, ModFrame& f) {
    const Project& p = project(); f.project = &p;
    double lfo[2];
    for (int i = 0; i < 2; ++i) {
        const auto& l = p.lfo[i];
        if (l.sync > 0 && playing) { lfoPh_[i] = ppq / divisionBeats(l.sync); lfoPh_[i] -= std::floor(lfoPh_[i]); } // locked to the song position
        else { lfoPh_[i] += (l.sync > 0 ? bpm / 60.0 / divisionBeats(l.sync) : double(l.hz)) * n / sr_; lfoPh_[i] -= std::floor(lfoPh_[i]); }
        lfo[i] = 0.5 + 0.5 * Lfo::shape(lfoPh_[i], double(l.shape));
    }
    const Step* st = curStep_ >= 0 ? &p.patterns[curPattern_].steps[curStep_] : nullptr;
    for (int r = 0; r < kModRows; ++r) {
        const ModRow& m = p.mod[r]; double u = 0;
        switch (m.source) {
            case ModSource::None: continue;
            case ModSource::Lfo1: u = lfo[0]; break;
            case ModSource::Lfo2: u = lfo[1]; break;
            case ModSource::Envelope: u = std::min(1.0, env_ * 2); break;
            case ModSource::StepIntensity: u = st ? double(st->intensity) * g.stepLevel[curStep_] : 0; break;
            case ModSource::Random: u = rand_; break;
            case ModSource::MidiCC: u = cc_[m.cc]; break;
            case ModSource::Velocity: u = velocity_; break;
            default: u = clamp01(g.macros[std::clamp(int(m.source) - int(ModSource::Macro1), 0, kMacros - 1)]);
        }
        const double t = m.bipolar ? 2 * u - 1 : u;
        rowSmooth_[r] += (1 - std::exp(-n / std::max(1.0, double(m.smoothMs) * 0.001 * sr_))) * (t - rowSmooth_[r]);
        f.value[r] = rowSmooth_[r];
    }
}

void Engine::process(const double* inL, const double* inR, const double* sideL, const double* sideR, double* outL, double* outR, int n,
                     const GlobalParams& g, const HostInfo& host, const MidiEvent* midi, int midiCount) {
    FlushDenormals ftz;
    bool edited = false;
    if (middle_.load(std::memory_order_relaxed) & 4) { readIdx_ = middle_.exchange(readIdx_, std::memory_order_acq_rel) & 3; edited = true; }
    const Project& p = project();
    const int lat = snaps_[size_t(readIdx_)].latency;
    if (lat != curLatency_) { for (auto& v : voices_) v.kill(); cur_ = -1; key_ = INT64_MIN; curLatency_ = lat; }

    const SyncSource sync = g.sync == SyncSource::Host && !host.valid ? SyncSource::Internal : g.sync;
    bpm_ = sync == SyncSource::Host ? host.bpm : sync == SyncSource::MidiClock ? midiBpm_ : g.internalBpm;
    bpm_ = std::isfinite(bpm_) ? std::clamp(bpm_, 20.0, 999.0) : 120.0;
    if (sync == SyncSource::Host && host.playing) {
        const double tol = 4 * bpm_ / 60.0 / sr_, diff = host.ppq - pos_;
        if (!playing_ || std::abs(diff) > tol) { if (!playing_ || diff < 0) ++epoch_; pos_ = host.ppq; } // start, loop or relocation
        else pos_ += 0.1 * diff; // ignore rounding jitter in the host position
    }

    int ev = 0; float peak[2] {};
    for (int i = 0; i < n;) {
        while (ev < midiCount && midi[ev].offset <= i) handleMidi(midi[ev++], g);
        const bool run = sync == SyncSource::Host ? host.playing : sync == SyncSource::MidiClock ? midiRunning_ : g.internalPlay;
        if (run && !playing_) { ++epoch_; if (sync == SyncSource::Internal) pos_ = 0; }
        playing_ = run;
        if (sync == SyncSource::MidiClock) bpm_ = std::clamp(midiBpm_, 20.0, 999.0);
        const double inc = bpm_ / 60.0 / sr_;

        int len = std::min(kChunk, n - i);
        if (ev < midiCount) len = std::min(len, std::max(1, midi[ev].offset - i));

        int step = -1, pattern = g.pattern >= 0 ? std::min(g.pattern, kPatterns - 1) : p.current, show = -1; bool gate = false; int64_t key = -1;
        if (g.noteTrigger && note_ >= 0) { step = show = note_; gate = p.patterns[pattern].steps[step].state == StepState::Active; key = (int64_t(1) << 60) + noteCount_; }
        else if (run) {
            const SeqPoint sp = Sequencer::evaluate(p, pos_ + 0.01 * inc, g.pattern >= 0 ? pattern : -1);
            const double until = std::ceil((sp.nextChange - pos_) / inc - 0.01); // sample-accurate: the chunk ends exactly at the next event
            len = std::clamp(int(std::min(until, double(len))), 1, len);
            step = sp.step; pattern = sp.pattern; show = sp.displayStep; gate = sp.gateOpen; key = sp.key * 4096 + (epoch_ & 4095);
        }
        if (step >= 0 && !g.stepOn[step]) gate = false;
        if (!gate) step = -1;
        const Step* st = step >= 0 ? &p.patterns[pattern].steps[step] : nullptr;
        const double level = step >= 0 ? clamp01(g.stepLevel[step]) : 1.0;

        for (int j = 0; j < len; ++j) { const double x = 0.5 * (std::abs(inL[i + j]) + std::abs(inR[i + j])); env_ += (x > env_ ? 0.01 : 0.0004) * (48000 / sr_) * (x - env_); }
        if (!std::isfinite(env_)) env_ = 0;
        const bool newStep = gate && (key != key_ || !gate_ || step != curStep_ || pattern != curPattern_);
        const bool toDry = !gate && (gate_ || cur_ < 0);
        if (step >= 0) { curStep_ = step; curPattern_ = pattern; }
        updateModulation(g, pos_, run, bpm_, len, mod_);
        if (newStep || toDry) trigger(st, step, key, level);
        else if (!voices_[cur_].update(st, level) && edited) trigger(st, step, key + 1, level);
        gate_ = gate; key_ = key;

        double x[2][kChunk], y[2][kChunk] {};
        for (int j = 0; j < len; ++j) {
            inG_ += 0.002 * (g.inputGain - inG_);
            const double a = inL[i + j] * inG_, b = inR[i + j] * inG_;
            x[0][j] = std::isfinite(a) ? std::clamp(a, -16.0, 16.0) : 0; x[1][j] = std::isfinite(b) ? std::clamp(b, -16.0, 16.0) : 0;
            history_.push(x[0][j], x[1][j]);
        }
        for (auto& v : voices_) v.process(x[0], x[1], len, y[0], y[1], mod_, bpm_, sideL ? sideL + i : nullptr, sideR ? sideR + i : nullptr, g.tailSeconds);

        const int64_t base = history_.pos() - len - curLatency_;
        for (int j = 0; j < len; ++j) {
            outG_ += 0.002 * (g.outputGain - outG_); mixG_ += 0.002 * (g.mix - mixG_);
            double o[2];
            for (int c = 0; c < 2; ++c) {
                o[c] = lerp(history_.at(c, base + j), y[c][j], mixG_) * outG_; // dry path is delayed by the reported latency
                if (!std::isfinite(o[c])) o[c] = 0;
                o[c] = g.limiter ? ceiling(o[c]) : std::clamp(o[c], -8.0, 8.0);
                peak[c] = std::max(peak[c], float(std::abs(o[c])));
            }
            outL[i + j] = o[0]; outR[i + j] = o[1];
        }
        if (run) pos_ += len * inc;
        now_ += len; i += len;
        uiStep.store(show, std::memory_order_relaxed); uiPattern.store(pattern, std::memory_order_relaxed);
    }
    uiPlaying.store(playing_, std::memory_order_relaxed); uiBpm.store(float(bpm_), std::memory_order_relaxed);
    uiPeakL.store(std::max(peak[0], uiPeakL.load() * 0.93f), std::memory_order_relaxed); uiPeakR.store(std::max(peak[1], uiPeakR.load() * 0.93f), std::memory_order_relaxed);
}
} // namespace smfx
