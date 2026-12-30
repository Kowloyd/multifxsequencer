#include "../Engines.h"

namespace smfx {
namespace {
class DistortionFx final : public Effect {
    enum { Overdrive, Soft, Hard, Fuzz, Tube, TapeSat, Bit, Folder, Rect, Multiband };
    struct Ch { Oversampler4 os; OnePole tone, tone2, pre, x1, x2; DcBlock dc; Follower env; double hyst = 0, bias = 0; } ch[2];
public:
    void prepare(double s) override { sr = s; }
    void onStart() override { for (auto& c : ch) { c.os.reset(); c.tone.reset(); c.tone2.reset(); c.pre.reset(); c.x1.reset(); c.x2.reset(); c.dc.reset(); c.env.reset(); c.hyst = c.bias = 0; } }

    double shape(Ch& c, double x, double fold) const {
        double y;
        switch (algo) {
            case Overdrive: { const double hp = c.pre.hp(x); y = lerp(x, sat(hp * 1.6 + 0.3 * x), 0.85); y = sat(y); break; } // bass-cut clipping like a pedal
            case Soft: y = std::abs(x) < 1 ? 1.5 * (x - x * x * x / 3) : std::copysign(1.0, x); break;
            case Hard: y = std::clamp(x, -1.0, 1.0); break;
            case Fuzz: { const double b = x + 0.25 * c.bias; c.bias += 0.0004 * (std::abs(x) - c.bias); y = b > 0 ? 1 - std::exp(-3 * b) : std::max(-0.6, 4 * b); break; }
            case Tube: { const double b = x + 0.35; y = (b > 0 ? sat(b) : sat(b * 0.55) / 0.75) - 0.336; break; }
            case TapeSat: { c.hyst += 0.35 * (sat(x + 0.35 * c.hyst) - c.hyst); y = 0.75 * sat(x) + 0.35 * c.hyst; break; }
            case Bit: { const double q = 6; y = std::round(std::clamp(x, -1.0, 1.0) * q) / q; break; }
            case Folder: y = std::sin(1.4 * x); break;
            case Rect: y = std::abs(sat(x)) * 1.2 - 0.25 * sat(x); break;
            default: { const double lo = c.x1.lp(x), rest = x - lo, mid = c.x2.lp(rest), hi = rest - mid; y = 0.7 * sat(lo * 0.8) + 0.75 * sat(mid * 1.8) + 0.5 * std::clamp(hi * 2.2, -1.0, 1.0); }
        }
        return fold > 0 ? lerp(y, foldTri(x * (1 + 2 * fold)), fold) : y;
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const double drive = dbToGain(p[0]), out = dbToGain(p[7]) * std::pow(drive, -0.12), bias = p[2] * 0.004, sym = p[3] * 0.01, fold = p[4] * 0.01, dyn = p[5] * 0.01;
        double* io[2] = { l, r };
        for (int k = 0; k < 2; ++k) {
            Ch& s = ch[k];
            s.tone.set(p[1], sr); s.tone2.set(std::min(20000.0, p[1] * 1.6), sr);
            s.pre.set(720, sr * 4); s.x1.set(220, sr * 4); s.x2.set(2800, sr * 4);
            for (int i = 0; i < n; ++i) {
                const double e = std::min(1.0, s.env.tick(io[k][i], timeCoef(3, sr), timeCoef(90, sr)) * 3);
                const double d = drive * (dyn >= 0 ? lerp(1.0, e, dyn) : lerp(1.0, 1.0 / (0.25 + e), -dyn * 0.5)); // + follows playing, - evens it out
                double y = s.os.process(io[k][i], [&](double x) {
                    x = x * d + bias * (1 + d * 0.1);
                    x *= x > 0 ? 1 + 0.8 * std::max(0.0, sym) : 1 + 0.8 * std::max(0.0, -sym);
                    return shape(s, x, fold);
                });
                y = s.dc.tick(y);
                y = s.tone2.lp(s.tone.lp(y));
                io[k][i] = y * out;
            }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeDistortion() { return std::make_unique<DistortionFx>(); }
} // namespace smfx
