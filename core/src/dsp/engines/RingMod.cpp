#include "../Engines.h"

namespace smfx {
namespace {
class RingModFx final : public Effect {
    enum { Analog, Digital, Fm, Complex };
    double ph[2][4] {}, since = 0, lastX = 0, track = 220; OnePole trk, fmLp[2]; Follower env; DcBlock dc[2];
public:
    void prepare(double s) override { sr = s; }
    void onStart() override { for (auto& a : ph) for (double& v : a) v = 0; since = lastX = 0; track = 220; trk.reset(); env.reset(); for (int k = 0; k < 2; ++k) { fmLp[k].reset(); dc[k].reset(); } }
    static double blep(double t, double dt) { if (t < dt) { t /= dt; return t + t - t * t - 1; } if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; } return 0; }
    static double wave(double p, double dt, int w) { // band-limited square and saw
        p -= std::floor(p);
        if (w == 0) return std::sin(2 * kPi * p);
        if (w == 1) return foldTri(4 * p);
        if (w == 2) { double q = p + 0.5; q -= std::floor(q); return (p < 0.5 ? 1.0 : -1.0) + blep(p, dt) - blep(q, dt); }
        return 2 * p - 1 - blep(p, dt);
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p; const int w = int(p[1]); const double depth = p[2] * 0.01, tr = p[3] * 0.01;
        trk.set(900, sr); for (auto& f : fmLp) f.set(3000, sr);
        double* io[2] = { l, r };
        for (int i = 0; i < n; ++i) {
            // Zero-crossing pitch follower on the low-passed mono sum
            const double x = trk.lp(0.5 * (l[i] + r[i])), e = env.tick(x, timeCoef(1, sr), timeCoef(60, sr));
            ++since;
            if (lastX <= 0 && x > 0 && e > 0.003) { const double f = sr / since; if (f > 40 && f < 2000) track += 0.25 * (f - track); since = 0; }
            lastX = x;
            const double f0 = std::min(p[0] * std::pow(track / 220.0, tr), sr * 0.4); // at 100 % the carrier keeps a fixed interval to the input
            for (int k = 0; k < 2; ++k) {
                double& a = ph[k][0]; const double in = io[k][i]; double y;
                switch (algo) {
                    case Analog: { // diode-ring transfer: carrier leakage and soft diode knees
                        a += f0 / sr; const double car = wave(a, f0 / sr, w); const auto d = [](double v) { return v > 0 ? v * v / (0.18 + v) : 0.0; };
                        y = 1.25 * (d(car * 0.5 + in) + d(-car * 0.5 - in) - d(car * 0.5 - in) - d(-car * 0.5 + in)); break;
                    }
                    case Digital: a += f0 / sr; y = in * wave(a, f0 / sr, w); break;
                    case Fm: { const double m = fmLp[k].lp(in), f = std::clamp(f0 * (1 + 6 * depth * m), -sr * 0.4, sr * 0.4); a += f / sr; y = in * wave(a, std::abs(f) / sr + 1e-6, w); break; } // input bends the carrier
                    default: { // four inharmonic partials, slightly detuned per channel
                        static constexpr double ratio[4] = { 1, 1.4142, 2.2361, 3.3166 }, g[4] = { 0.5, 0.35, 0.25, 0.18 }; y = 0;
                        for (int j = 0; j < 4; ++j) { const double f = std::min(f0 * ratio[j] * (k ? 1.003 : 1), sr * 0.4); ph[k][j] += f / sr; ph[k][j] -= std::floor(ph[k][j]); y += in * wave(ph[k][j], f / sr, w) * g[j]; }
                    }
                }
                a -= std::floor(a);
                io[k][i] = dc[k].tick(algo == Fm ? y : lerp(in, y, depth));
            }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeRingMod() { return std::make_unique<RingModFx>(); }
} // namespace smfx
