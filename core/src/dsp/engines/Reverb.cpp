// Eight-line feedback delay network. Algorithms differ in line lengths, input stage, loop
// processing and output envelope rather than in name only.
#include "../Engines.h"

namespace smfx {
namespace {
struct Shape { double scale, diffusion, mod, earlyGain, bright; };
constexpr Shape kShape[10] = {
    { 0.35, 0.6, 0.6, 0.7, 1.0 },  // Room
    { 1.00, 0.9, 1.0, 0.25, 0.9 }, // Hall
    { 0.55, 1.0, 0.8, 0.0, 1.25 }, // Plate
    { 0.45, 0.4, 0.3, 0.0, 0.45 }, // Spring
    { 0.60, 0.85, 0.7, 0.45, 0.85 }, // Chamber
    { 1.10, 1.0, 1.4, 0.0, 1.0 },  // Shimmer
    { 0.50, 0.9, 0.5, 0.5, 1.1 },  // Gated
    { 0.80, 0.9, 0.8, 0.0, 1.0 },  // Reverse
    { 0.90, 0.9, 3.5, 0.2, 1.0 },  // Modulated
    { 1.30, 1.0, 2.0, 0.0, 1.0 },  // Experimental
};
constexpr double kLenMs[8] = { 41.3, 47.9, 56.7, 64.3, 73.1, 81.7, 92.3, 103.9 };

class ReverbFx final : public Effect {
    enum { Room, Hall, Plate, Spring, Chamber, Shimmer, Gated, Reverse, Modulated, Experiment };
    StereoLine pre;
    DelayLine fdn[8], shim;
    OnePole damp[8], low[2];
    DcBlock dc[8];
    Allpass ap[2][4];
    double disp[2][36] {};
    PitchHeads heads;
    ReverseHeads rev[2];
    FreqShift fs[2];
    Follower keyer;
    double phase = 0, hold = 0, gate = 0, shimOut = 0, size = 0;
public:
    void prepare(double s) override {
        sr = s; pre.prepare(2.6, sr); shim.prepare(int(0.2 * sr));
        for (auto& d : fdn) d.prepare(int(0.22 * sr));
        static constexpr double ms[2][4] = { { 4.77, 3.59, 12.73, 9.31 }, { 5.03, 3.83, 13.27, 9.71 } };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) { ap[c][i].len = int(ms[c][i] * 0.001 * sr); ap[c][i].prepare(ap[c][i].len + 4); }
    }
    void onStart() override {
        pre.reset(); if (algo == Reverse) pre.prime(info);
        shim.reset(); heads.reset(); keyer.reset(); phase = hold = gate = shimOut = size = 0;
        for (int i = 0; i < 8; ++i) { fdn[i].reset(); damp[i].reset(); dc[i].reset(); }
        for (int c = 0; c < 2; ++c) { low[c].reset(); rev[c].reset(); fs[c].reset(); for (auto& a : ap[c]) a.reset(); std::fill(std::begin(disp[c]), std::end(disp[c]), 0.0); }
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const Shape& sh = kShape[algo];
        const bool freeze = p[8] > 0.5;
        const double target = lerp(0.25, 1.5, p[0] * 0.01) * sh.scale;
        if (size <= 0) size = target;
        const double decay = algo == Gated ? std::max(p[1], 2.5) : p[1];
        const double diff = p[3] * 0.01 * sh.diffusion * 0.72, modDepth = p[5] * 0.01 * sh.mod * 0.0009 * sr;
        const double fc = std::min(sr * 0.45, 17000 * std::pow(0.06, p[4] * 0.01) * sh.bright);
        for (auto& d : damp) d.set(fc, sr);
        for (auto& d : low) d.set(algo == Spring ? 3800 : 14000, sr);
        double g[8], len[8], gAvg = 0;
        const double preD = 1 + p[2] * 0.001 * sr, slew = timeCoef(120, sr);
        for (int i = 0; i < n; ++i) {
            size += slew * (target - size);
            if ((i & 15) == 0) {
                gAvg = 0;
                for (int k = 0; k < 8; ++k) {
                    len[k] = std::min(kLenMs[k] * 0.001 * sr * size, 0.2 * sr);
                    g[k] = freeze ? 1.0 : std::pow(10.0, -3.0 * len[k] / (decay * sr));
                    gAvg += g[k] * 0.125;
                }
            }
            pre.push(l[i], r[i]);
            double x[2];
            for (int k = 0; k < 2; ++k)
                x[k] = algo == Reverse ? 1.3 * rev[k].tick(pre.d[k], (0.15 + p[0] * 0.0085) * sr) : pre.d[k].read(preD);
            const double el = x[0], er = x[1];
            for (int k = 0; k < 2; ++k) {
                if (algo == Spring) { // dispersive allpass chain: the characteristic "boing" chirp
                    for (int j = 0; j < 36; ++j) { const double a = 0.62, y = a * x[k] + disp[k][j]; disp[k][j] = x[k] - a * y; x[k] = y; }
                }
                x[k] = low[k].lp(x[k]);
                for (auto& a : ap[k]) x[k] = a.tick(x[k], diff);
            }
            if (freeze) x[0] = x[1] = 0;
            if (algo == Shimmer && !freeze) { x[0] += shimOut; x[1] += shimOut; }

            phase += 0.55 / sr; phase -= std::floor(phase);
            double v[8];
            for (int k = 0; k < 8; ++k) {
                const double m = freeze ? 0.0 : modDepth * (1 + std::sin(2 * kPi * (phase * (1 + k * 0.13) + k * 0.125)));
                v[k] = freeze ? fdn[k].tap(int64_t(len[k]) + 1) : damp[k].lp(fdn[k].read(len[k] + 2 + m)) * g[k];
            }
            const double outL = v[0] - v[2] + v[4] - v[6] + 0.5 * (v[1] - v[5]);
            const double outR = v[1] - v[3] + v[5] - v[7] + 0.5 * (v[2] - v[6]);
            for (int h = 4; h; h >>= 1) // orthogonal Hadamard mix
                for (int a = 0; a < 8; a += 2 * h)
                    for (int b = a; b < a + h; ++b) { const double s0 = v[b], s1 = v[b + h]; v[b] = s0 + s1; v[b + h] = s0 - s1; }
            for (int k = 0; k < 8; ++k) {
                double y = v[k] * 0.35355339059327;
                if (algo == Experiment && !freeze && k < 2) y = sat(fs[k].tick(y, k ? -7.0 : 11.0, sr) * 1.5) / 1.5;
                if (!freeze) y = dc[k].tick(y);
                fdn[k].push(loopLimit(y + 0.5 * x[k & 1]));
            }
            double wl = 0.62 * outL, wr = 0.62 * outR;
            if (algo == Shimmer) {
                shim.push(0.5 * (wl + wr));
                shimOut = loopLimit(heads.tick(shim, 2.0, 0.09 * sr)) * 0.55 * std::min(1.0, 2.2 * (1.0 - gAvg) + 0.05);
            }
            if (sh.earlyGain > 0) {
                static constexpr double t[4] = { 0.011, 0.019, 0.027, 0.041 };
                for (int j = 0; j < 4; ++j) {
                    const double d = preD + t[j] * sr * size * 1.4, e = sh.earlyGain * 0.45 * (1 - 0.18 * j);
                    wl += e * pre.d[j & 1].read(d); wr += e * pre.d[(j + 1) & 1].read(d * 1.07);
                }
            }
            if (algo == Gated) { // gate keyed by the dry level: hold set by Size, then a fast close
                const double e = keyer.tick(std::max(std::abs(el), std::abs(er)), timeCoef(0.5, sr), timeCoef(25, sr));
                if (e > 0.02) hold = (0.05 + 0.4 * p[0] * 0.01) * sr; else if (hold > 0) --hold;
                gate += ((hold > 0 ? 1.0 : 0.0) - gate) * timeCoef(hold > 0 ? 2 : 12, sr);
                wl *= gate * 1.4; wr *= gate * 1.4;
            }
            widthMS(wl, wr, p[6] * 0.01);
            l[i] = wl; r[i] = wr;
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeReverb() { return std::make_unique<ReverbFx>(); }
} // namespace smfx
