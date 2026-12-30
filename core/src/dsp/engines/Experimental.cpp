#include "../Engines.h"

namespace smfx {
namespace {
class ExperimentalFx final : public Effect {
    enum { Shifter, Glitch, Warp, Degrade, Chaos, Nonlinear };
    StereoLine line; FreqShift fs[2]; double fb[2] {}, held[2] {};
    double left = 0, rd = 0, inc = 1, slen = 1, spos = 0, hc = 0; bool jump = false, drop = false; Lfo lfo; double phase = 0, dropG = 1;
    double lx = 0.1, ly = 0, lz = 20; double ap[2][4] {};
    Oversampler4 os[2]; OnePole tone[2], tone2[2]; DcBlock dc[2]; Svf bw[2];
public:
    void prepare(double s) override { sr = s; line.prepare(4.2, sr); }
    void onStart() override {
        if (algo == Shifter) line.reset(); else line.prime(info);
        left = 0; spos = hc = phase = 0; jump = drop = false; dropG = 1; lfo.ph = 0; lx = 0.1 + rng.uni(); ly = 0; lz = 20;
        for (int k = 0; k < 2; ++k) { fs[k].reset(); fb[k] = held[k] = 0; os[k].reset(); tone[k].reset(); tone2[k].reset(); dc[k].reset(); bw[k].reset(); std::fill(std::begin(ap[k]), std::end(ap[k]), 0.0); }
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p; double* io[2] = { l, r }; const double ms = 0.001 * sr;
        for (int k = 0; k < 2; ++k) { if (algo == Nonlinear) { tone[k].set(p[4], sr); tone2[k].set(std::min(20000.0, p[4] * 1.6), sr); } if (algo == Degrade) bw[k].set(p[4], 0.7, sr); }
        for (int i = 0; i < n; ++i) switch (algo) {
            case Shifter: // shifter inside a delay loop: every echo climbs or falls further
                for (int k = 0; k < 2; ++k) {
                    const double y = fs[k].tick(io[k][i] + loopLimit(p[1] * 0.0098 * line.d[k].read(p[2] * ms)), p[0] * (k ? lerp(1.0, -1.0, p[3] * 0.01) : 1.0), sr);
                    line.d[k].push(loopLimit(y)); io[k][i] = y;
                }
                break;
            case Glitch: {
                line.push(l[i], r[i]);
                if (--left <= 0) {
                    slen = left = std::max(64.0, p[1] * ms * std::exp2(rng.bi() * 2 * p[2] * 0.01)); spos = 0;
                    jump = rng.uni() * 100 < p[0]; inc = semis(p[3] * double(rng.below(3) - 1)) * (rng.uni() < 0.3 * p[2] * 0.01 ? -1 : 1);
                    const double reach = slen * (1 + rng.below(4)) + std::max(0.0, inc - 1) * slen + 8;
                    rd = double(line.d[0].pos()) - std::min(reach, 2.0 * sr); if (inc < 0) rd = double(line.d[0].pos()) - 4;
                }
                const double e = std::clamp(std::min(spos, slen - spos) / (0.0015 * sr), 0.0, 1.0); ++spos;
                if (jump) { const double q = std::exp2(15 - 12 * p[4] * 0.01);
                    for (int k = 0; k < 2; ++k) io[k][i] = std::round(line.d[k].atFrac(rd) * q) / q * e;
                    rd += inc; }
                else { l[i] *= e; r[i] *= e; }
                break;
            }
            case Warp: { // the read head runs at its own speed; two heads crossfade when it wraps
                line.push(l[i], r[i]); const double win = p[3] * ms;
                const double speed = std::max(0.0, p[0] * 0.01 * (1 + p[1] * 0.01 * std::sin(2 * kPi * lfo.advance(p[2], sr))));
                phase += (1 - speed) / win; phase -= std::floor(phase);
                const double s = std::sin(kPi * phase), w = s * s, q = phase >= 0.5 ? phase - 0.5 : phase + 0.5;
                for (int k = 0; k < 2; ++k) io[k][i] = line.d[k].read(2 + phase * win) * w + line.d[k].read(2 + q * win) * (1 - w);
                break;
            }
            case Degrade: { // packet loss with concealment, clock jitter, bandwidth and bit loss
                line.push(l[i], r[i]);
                if (--left <= 0) { left = std::max(32.0, p[1] * ms); drop = rng.uni() * 100 < p[0]; jump = rng.uni() < 0.5; slen = left; }
                dropG += timeCoef(0.4, sr) * ((drop && !jump ? 0.0 : 1.0) - dropG);
                if (--hc <= 0) { hc = 1 + rng.below(1 + int(p[3] * 0.08 * sr / 48000)); const double q = std::exp2(p[2] - 1);
                    for (int k = 0; k < 2; ++k) held[k] = std::round((drop && jump ? line.d[k].tap(int64_t(slen) + 1) : io[k][i]) * q) / q; }
                for (int k = 0; k < 2; ++k) { bw[k].tick(held[k] * dropG); io[k][i] = bw[k].lp; }
                break;
            }
            case Chaos: { // Lorenz attractor drives delay time, allpass colour and amplitude
                const double dt = std::min(0.004, p[1] * 1.2 / sr), rho = 14 + 20 * p[0] * 0.01;
                const double dx = 10 * (ly - lx), dy = lx * (rho - lz) - ly, dz = lx * ly - 8.0 / 3 * lz; lx += dt * dx; ly += dt * dy; lz += dt * dz;
                const double m[2] = { std::clamp(lx / 18, -1.0, 1.0), std::clamp(ly / 22, -1.0, 1.0) }, dep = p[2] * 0.01, col = p[3] * 0.01;
                for (int k = 0; k < 2; ++k) {
                    line.d[k].push(loopLimit(io[k][i] + p[4] * 0.0098 * fb[k])); double x = line.d[k].read((9 + 8 * dep * m[k]) * ms);
                    const double a = std::clamp(-0.2 - 0.7 * col * m[1 - k], -0.95, 0.95); double y = x;
                    for (double& z : ap[k]) { const double o = a * y + z; z = y - a * o; y = o; }
                    x = lerp(x, y, col); fb[k] = x; io[k][i] = x * (1 - 0.5 * dep * (0.5 + 0.5 * m[1 - k]));
                }
                break;
            }
            default: // sine/Chebyshev-style waveshaper with its own output fed back
                for (int k = 0; k < 2; ++k) {
                    const double g = dbToGain(p[0]);
                    double y = os[k].process(io[k][i] + 0.5 * p[2] * 0.01 * fb[k], [&](double x) { x = sat(x * g * 0.5 + 0.3 * p[3] * 0.01); return std::sin(p[1] * std::asin(std::clamp(x, -1.0, 1.0))); });
                    y = tone2[k].lp(tone[k].lp(dc[k].tick(y))); fb[k] = y; io[k][i] = y * 0.38;
                }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeExperimental() { return std::make_unique<ExperimentalFx>(); }

std::unique_ptr<Effect> createEffect(int e) {
    switch (e) {
#define X(n) case n: return make##n();
        SMFX_ENGINES(X)
#undef X
        default: return nullptr;
    }
}
} // namespace smfx
