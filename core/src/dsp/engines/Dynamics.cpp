#include "../Engines.h"

namespace smfx {
namespace {
class DynamicsFx final : public Effect {
    enum { Gate, Expander, Shaper, Multiband, EnvProc };
    Follower fast[4], slow[4]; double g[4] {}, hold = 0; bool open = false; OnePole lo[2], hi[2];
public:
    void prepare(double s) override { sr = s; }
    void onStart() override { for (auto& f : fast) f.reset(); for (auto& f : slow) f.reset(); for (double& v : g) v = 0; g[0] = 1; hold = 0; open = false; for (int k = 0; k < 2; ++k) { lo[k].reset(); hi[k].reset(); } }
    // Attack and sustain gains from the distance between a fast and a slow envelope.
    double shaper(int b, double key, double trans, double sus, double sens) {
        const double f = fast[b].tick(key, timeCoef(0.4, sr), timeCoef(35, sr)), s = slow[b].tick(key, timeCoef(28, sr), timeCoef(320, sr));
        const double d = std::clamp(gainToDb(f + 1e-5) - gainToDb(s + 1e-5), -24.0, 24.0) * (0.4 + 1.2 * sens);
        const double db = (d > 0 ? d * trans * 0.6 : -d * sus * 0.9);
        g[b] += timeCoef(1.2, sr) * (std::clamp(db, -30.0, 15.0) - g[b]);
        return dbToGain(g[b]);
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const double at = timeCoef(p[1], sr), rt = timeCoef(p[2], sr), sens = p[3] * 0.01, sus = p[4] * 0.01, tr = p[5] * 0.01, th = p[0];
        for (int k = 0; k < 2; ++k) { lo[k].set(200, sr); hi[k].set(3000, sr); }
        for (int i = 0; i < n; ++i) {
            const double key = std::max(std::abs(l[i]), std::abs(r[i]));
            switch (algo) {
                case Gate: { // hysteresis set by Sensitivity, Sustain opens the floor
                    const double e = gainToDb(fast[0].tick(key, timeCoef(0.2, sr), timeCoef(20, sr)));
                    if (e > th) { open = true; hold = 0.012 * sr; } else if (e < th - 2 - 10 * sens && --hold <= 0) open = false;
                    const double floor = 0.5 * std::max(0.0, sus), t = open ? 1.0 : floor;
                    g[0] += (t > g[0] ? at : rt) * (t - g[0]);
                    const double boost = shaper(1, key, tr, 0, sens);
                    l[i] *= g[0] * boost; r[i] *= g[0] * boost; break;
                }
                case Expander: {
                    const double e = gainToDb(fast[0].tick(key, at, rt)), t = std::max(-60.0, std::min(0.0, (e - th) * (0.5 + 4 * sens)));
                    g[0] += timeCoef(1.5, sr) * (t - g[0]);
                    const double boost = shaper(1, key, tr, sus, sens), a = dbToGain(g[0]) * boost; l[i] *= a; r[i] *= a; break;
                }
                case Shaper: { const double a = gainToDb(key) > th - 40 ? shaper(0, key, tr * 1.3, sus * 1.3, sens) : dbToGain(g[0] *= 0.999); l[i] = loopLimit(l[i] * a); r[i] = loopLimit(r[i] * a); break; }
                case Multiband: { // three bands: down- and upward compression around the threshold, then per-band shaping
                    double b[2][3], *io[2] = { l, r };
                    for (int k = 0; k < 2; ++k) { const double x = io[k][i]; b[k][0] = lo[k].lp(x); const double rest = x - b[k][0]; b[k][1] = hi[k].lp(rest); b[k][2] = rest - b[k][1]; }
                    double o[2] {};
                    for (int j = 0; j < 3; ++j) {
                        const double kb = std::max(std::abs(b[0][j]), std::abs(b[1][j])), e = gainToDb(slow[j].tick(kb, at, rt));
                        const double over = e - (th + (j == 2 ? -6 : 0)), db = e < -75 ? 0 : -over * (over > 0 ? 0.65 : 0.4) * (0.3 + 0.7 * sens) + (over > 0 ? 6 * tr : 6 * sus);
                        g[j] += timeCoef(4, sr) * (std::clamp(db, -30.0, 18.0) - g[j]);
                        const double a = dbToGain(g[j]); o[0] += b[0][j] * a; o[1] += b[1][j] * a;
                    }
                    l[i] = loopLimit(o[0]); r[i] = loopLimit(o[1]); break;
                }
                default: { // Envelope processor: each detected onset restarts an attack/release contour over the audio
                    const double f = fast[0].tick(key, timeCoef(0.3, sr), timeCoef(15, sr)), s = slow[0].tick(key, timeCoef(25, sr), timeCoef(90, sr));
                    if (--hold <= 0 && gainToDb(f) > th && f > s * (1.05 + 1.5 * (1 - sens))) { open = true; hold = 0.04 * sr; }
                    const double floor = clamp01(0.5 + 0.5 * sus) * 0.6;
                    if (open) { g[0] += at * (1.1 - g[0]); if (g[0] >= 1) open = false; } else g[0] += rt * (floor - g[0]);
                    const double a = std::max(0.0, g[0]) * (1 + std::max(0.0, tr)); l[i] *= a; r[i] *= a;
                }
            }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeDynamics() { return std::make_unique<DynamicsFx>(); }
} // namespace smfx
