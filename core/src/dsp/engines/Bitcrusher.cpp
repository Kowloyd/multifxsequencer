#include "../Engines.h"

namespace smfx {
namespace {
class CrushFx final : public Effect {
    enum { Classic, RateReducer, Decimator, Aliasing, Downsampler, SampleHold, Glitch };
    double ph = 1, held[2] {}, prev[2] {}, acc[2] {}, cnt = 0, period = 1; uint32_t mask = 0; double maskT = 0;
    Svf pre[2][2], post[2][2];
public:
    void prepare(double s) override { sr = s; }
    void onStart() override {
        ph = 1; cnt = 0; period = 1; mask = 0; maskT = 0;
        for (int k = 0; k < 2; ++k) { held[k] = prev[k] = acc[k] = 0; for (int j = 0; j < 2; ++j) { pre[k][j].reset(); post[k][j].reset(); } }
    }
    static double quant(double x, double bits, int mode) {
        const double q = std::exp2(bits - 1);
        x = std::clamp(x, -1.0, 1.0);
        if (std::abs(x) < 1e-7) return 0; // digital silence stays silent in every mode
        if (mode == 1) return (std::floor(x * q) + 0.5) / q;
        if (mode == 2) { constexpr double mu = 255; const double lm = std::log1p(mu); const double c = std::copysign(std::log1p(mu * std::abs(x)) / lm, x), d = std::round(c * q) / q; return std::copysign(std::expm1(std::abs(d) * lm) / mu, d); }
        return std::round(x * q) / q;
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const double rate = std::min(p[1], sr), jit = p[2] * 0.01, noise = p[3] * 0.01; const int mode = int(p[4]);
        const bool useBits = algo != RateReducer && algo != Downsampler;
        if (algo == Downsampler || algo == Decimator)
            for (int k = 0; k < 2; ++k) for (int j = 0; j < 2; ++j) { pre[k][j].set(rate * 0.45, j ? 1.3 : 0.54, sr); post[k][j].set(rate * 0.45, j ? 1.3 : 0.54, sr); }
        for (int i = 0; i < n; ++i) {
            double in[2] = { l[i], r[i] };
            if (algo == Downsampler) for (int k = 0; k < 2; ++k) for (auto& f : pre[k]) { f.tick(in[k]); in[k] = f.lp; }
            for (int k = 0; k < 2; ++k) acc[k] += in[k];
            ++cnt; ph += rate / sr / period;
            if (ph >= 1) {
                ph -= std::floor(ph);
                period = algo == SampleHold ? std::exp2(rng.bi() * 2.5) : std::max(0.2, 1 + jit * rng.bi() * 0.9); // S&H: hold time itself is random
                for (int k = 0; k < 2; ++k) {
                    double x = algo == Decimator ? acc[k] / cnt : in[k];
                    x += noise * noise * 0.15 * rng.bi();
                    if (algo == Aliasing) x = foldTri(x * 1.8) * 0.8;
                    if (useBits) x = quant(x, p[0], mode);
                    if (algo == Glitch && x != 0) {
                        if (k == 0 && --maskT <= 0) { maskT = 20 + rng.below(int(200 + rate * 0.05)); mask = rng.uni() < 0.25 + 0.5 * jit ? 1u << (6 + rng.below(9)) : 0; }
                        auto w = uint32_t(int32_t(std::clamp(x, -1.0, 1.0) * 32767) + 32768); w = (w ^ mask) & 0xffff;
                        x = (double(w) - 32768) / 32768;
                    }
                    prev[k] = held[k]; held[k] = x; acc[k] = 0;
                }
                cnt = 0;
            }
            for (int k = 0; k < 2; ++k) {
                double y = held[k];
                if (algo == RateReducer) y = lerp(prev[k], held[k], ph); // linear reconstruction, softer than a raw hold
                if (algo == Downsampler) for (auto& f : post[k]) { f.tick(y); y = f.lp; }
                (k ? r : l)[i] = y;
            }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeBitcrusher() { return std::make_unique<CrushFx>(); }
} // namespace smfx
