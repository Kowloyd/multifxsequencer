#include "smfx/Voice.h"

namespace smfx {

constexpr int kFeedbackDelay = 2 * kChunk; // fixed, so feedback routing sounds the same at any host buffer size

void Voice::prepare(double sr) {
    sr_ = sr; fade_ = int(0.005 * sr);
    for (int e = 0; e < kEngines; ++e) { if (!fx_[e]) fx_[e] = createEffect(e); fx_[e]->prepare(sr); }
    for (auto& s : src_) for (auto& d : s) d.prepare(17000);
    for (auto& s : dry_) for (auto& d : s) d.prepare(4200);
    active_ = false;
}

void Voice::targets(int i, const ModFrame& m, double* t) const {
    const Slot& s = step_.slots[i];
    for (int p = 0; p < kMaxParams; ++p) t[p] = s.params[p];
    if (m.project) for (int r = 0; r < kModRows; ++r) {
        const ModRow& row = m.project->mod[r];
        if (row.source != ModSource::None && row.engine == s.engine && (row.step < 0 || row.step == stepIndex_)) t[row.param] += m.value[r] * double(row.depth);
    }
    for (int p = 0; p < kMaxParams; ++p) t[p] = clamp01(t[p]);
}

void Voice::start(const Step* step, int index, const StartInfo& info, int latency, double level, bool fadeIn, const ModFrame& mod) {
    step_ = step ? *step : Step(); if (!step) for (auto& s : step_.slots) s.engine = -1;
    info_ = info; stepIndex_ = step ? index : -1; latency_ = latency; level_ = levelT_ = level; fadeIn_ = fadeIn; age_ = 0; releaseAge_ = -1; active_ = true; tail_ = false;
    graph_ = resolveGraph(step_, sr_); outGain_ = step_.mute ? 0 : 1;
    for (auto& s : src_) for (auto& d : s) d.reset();
    for (int i = 0; i < kSlots; ++i) {
        const Slot& s = step_.slots[i];
        for (auto& d : dry_[i]) d.reset();
        if (s.engine < 0) continue;
        tail_ |= engineDesc(s.engine).hasTail;
        StartInfo si = info; si.seed = hash64(info.seed + uint64_t(i) * 77);
        fx_[s.engine]->start(s.algorithm, si);
        targets(i, mod, norm_[i]);
        const double a = (double(s.pan) + 1) * kPi / 4, g = s.mute ? 0 : double(s.gain);
        gain_[i][0] = g * std::cos(a) * 1.41421356; gain_[i][1] = g * std::sin(a) * 1.41421356; wet_[i] = -1;
    }
    for (int a = 0; a <= kSlots; ++a) for (int b = 0; b <= kSlots; ++b) conn_[a][b] = double(graph_.conn[a][b]);
}

bool Voice::update(const Step* step, double level) {
    if (!step) return stepIndex_ < 0;
    levelT_ = level;
    if (step->routing != step_.routing || step->mute != step_.mute) return false;
    for (int i = 0; i < kSlots; ++i)
        if (step->slots[i].engine != step_.slots[i].engine || step->slots[i].algorithm != step_.slots[i].algorithm || (step->slots[i].mute != step_.slots[i].mute && step_.routing == RoutingMode::Serial)) return false;
    const Graph g = resolveGraph(*step, sr_);
    if (g.outLatency != graph_.outLatency) return false;
    for (int i = 0; i < kSlots; ++i) if (g.arrive[i] != graph_.arrive[i]) return false;
    graph_ = g; step_ = *step;
    return true;
}

void Voice::process(const double* inL, const double* inR, int n, double* outL, double* outR, const ModFrame& mod, double bpm, const double* sideL, const double* sideR, double tailSec) {
    if (!active_) return;
    const double inv = 1.0 / n, k = 1 - std::exp(-n / (0.008 * sr_));
    for (int i = 0; i < n; ++i) {
        const double f = releaseAge_ < 0 ? 1.0 : std::max(0.0, 1.0 - double(releaseAge_ + i) / fade_);
        src_[0][0].push(inL[i] * f); src_[0][1].push(inR[i] * f);
    }
    double connT[kSlots + 1][kSlots + 1];
    for (int a = 0; a <= kSlots; ++a) for (int b = 0; b <= kSlots; ++b) connT[a][b] = conn_[a][b] + k * (double(graph_.conn[a][b]) - conn_[a][b]);
    const double levelNext = level_ + k * (levelT_ - level_);

    for (int s = 0; s < kSlots; ++s) {
        const Slot& slot = step_.slots[s];
        double x[2][kChunk] {};
        for (int a = 0; a <= kSlots; ++a) {
            const double c0 = conn_[a][s], c1 = connT[a][s];
            if (c0 <= 1e-9 && c1 <= 1e-9) continue;
            const bool feedback = a > s; // includes a slot feeding itself
            const int d = feedback ? kFeedbackDelay : graph_.arrive[s] - graph_.latency[a];
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) {
                const double c = c0 + (c1 - c0) * (i + 1) * inv;
                x[ch][i] += feedback ? c * sat(src_[a][ch].tap(d - i)) : c * src_[a][ch].tap(n - i + d);
            }
        }
        if (slot.engine >= 0) {
            const auto desc = paramDescs(slot.engine, slot.algorithm);
            double t[kMaxParams], real[kMaxParams] {};
            targets(s, mod, t);
            for (size_t p = 0; p < desc.size(); ++p) { double& v = norm_[s][p]; v = desc[p].curve == Curve::Choice ? t[p] : v + k * (t[p] - v); real[p] = desc[p].toReal(v); }
            double y[2][kChunk];
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) { dry_[s][ch].push(x[ch][i]); y[ch][i] = x[ch][i]; }
            Effect& fx = *fx_[slot.engine];
            fx.process(y[0], y[1], n, { real, bpm, sideL, sideR });
            double sum = 0; for (int i = 0; i < n; ++i) sum += std::abs(y[0][i]) + std::abs(y[1][i]);
            if (!std::isfinite(sum)) { fx.start(slot.algorithm, info_); for (auto& c : y) std::fill(c, c + n, 0.0); }

            const int mixIdx = paramIndex(slot.engine, slot.algorithm, "Mix");
            const double wetT = (mixIdx >= 0 ? real[mixIdx] * 0.01 : 1.0) * double(step_.intensity) * level_;
            if (wet_[s] < 0) wet_[s] = wetT;
            const double an = (double(slot.pan) + 1) * kPi / 4, g = slot.mute ? 0 : double(slot.gain), gt[2] = { g * std::cos(an) * 1.41421356, g * std::sin(an) * 1.41421356 };
            const double boost = step_.accent ? 1.26 : 1.0; // accent: +2 dB on the processed signal
            const int lat = effectLatency(slot.engine, slot.algorithm, sr_); const bool gen = engineDesc(slot.engine).generates;
            for (int ch = 0; ch < 2; ++ch) {
                const double g1 = gain_[s][ch] + k * (gt[ch] - gain_[s][ch]);
                for (int i = 0; i < n; ++i) {
                    const double u = (i + 1) * inv, w = wet_[s] + (wetT - wet_[s]) * u;
                    double wetG = boost;
                    if (gen && releaseAge_ >= 0) wetG *= std::clamp(1.0 - double(releaseAge_ + i - graph_.arrive[s]) / fade_, 0.0, 1.0);
                    const double v = dry_[s][ch].tap(n - i + lat) * (1 - w) + std::clamp(y[ch][i], -8.0, 8.0) * w * wetG;
                    x[ch][i] = v * (gain_[s][ch] + (g1 - gain_[s][ch]) * u);
                }
                gain_[s][ch] = g1;
            }
            wet_[s] = wetT;
        } // an empty slot in a hybrid graph is a plain wire
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) src_[s + 1][ch].push(x[ch][i]);
    }

    double o[2][kChunk] {};
    for (int a = 0; a <= kSlots; ++a) {
        const double c0 = conn_[a][kSlots], c1 = connT[a][kSlots];
        if (c0 <= 1e-9 && c1 <= 1e-9) continue;
        const int d = latency_ - graph_.latency[a];
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) o[ch][i] += (c0 + (c1 - c0) * (i + 1) * inv) * src_[a][ch].tap(n - i + d);
    }
    std::copy(&connT[0][0], &connT[0][0] + (kSlots + 1) * (kSlots + 1), &conn_[0][0]);
    level_ = levelNext;

    const double tailLen = tail_ ? std::max(double(fade_), tailSec * sr_) : 0.06 * sr_, tau = tailLen / 6.9;
    for (int i = 0; i < n; ++i) {
        double g = outGain_;
        if (fadeIn_) g *= std::clamp(double(age_ + i - latency_) / fade_, 0.0, 1.0);
        if (releaseAge_ >= 0) { const double t = double(releaseAge_ + i - latency_ - fade_); if (t > 0) g *= std::exp(-t / tau); }
        outL[i] += o[0][i] * g; outR[i] += o[1][i] * g;
    }
    age_ += n;
    if (releaseAge_ >= 0 && (releaseAge_ += n) > latency_ + fade_ + int64_t(tailLen)) active_ = false;
}
} // namespace smfx
