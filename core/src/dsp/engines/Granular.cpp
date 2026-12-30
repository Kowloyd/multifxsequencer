#include "../Engines.h"

namespace smfx {
namespace {
class GranularFx final : public Effect {
    enum { Cloud, Scatter, GrainDelay, Texture, Pitch };
    StereoLine line; GrainCloud a, b; OnePole fbLp[2]; DcBlock dc[2]; Allpass ap[2][2]; double fb[2] {};
public:
    void prepare(double s) override { sr = s; line.prepare(5.2, sr); for (int k = 0; k < 2; ++k) for (int j = 0; j < 2; ++j) { ap[k][j].len = int((j ? 0.0193 : 0.0117) * (1 + 0.06 * k) * sr); ap[k][j].prepare(ap[k][j].len + 4); } }
    void onStart() override { line.prime(info); a.reset(info.seed); b.reset(info.seed ^ 0x5a5a); for (int k = 0; k < 2; ++k) { fbLp[k].reset(); dc[k].reset(); fb[k] = 0; for (auto& x : ap[k]) x.reset(); } }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p; const double ms = 0.001 * sr, rnd = p[6] * 0.01;
        GrainCloud::Spec s { p[2] * ms, p[3] * ms, semis(p[4]), rnd * 7, p[0] * ms, p[1], 0.25 * rnd, 0.3 + 0.7 * rnd };
        switch (algo) {
            case Scatter: s.spray = s.spray * 2 + 60 * ms; s.reverseProb = 0.2 + 0.5 * rnd; s.density *= 0.5; s.panSpread = 1; s.ratioRand = rnd * 12; break;
            case GrainDelay: s.delay = std::max(s.delay, 30 * ms); s.spray *= 0.1; s.density = std::max(2.0, s.density * 0.6); s.ratioRand *= 0.15; s.reverseProb = 0; break;
            case Texture: s.size *= 2; s.density = std::min(16.0, s.density * 1.8); s.ratioRand = 0.15 + rnd; break;
            case Pitch: s.delay = 0; s.spray = std::min(s.spray, 12 * ms) * 0.5; s.density = std::max(4.0, s.density); s.ratioRand *= 0.05; s.reverseProb = 0; s.panSpread *= 0.3; break;
            default: break;
        }
        s.size = std::min(s.size, 1.0 * sr); const double fbk = p[5] * 0.01;
        for (auto& f : fbLp) f.set(7500, sr);
        for (int i = 0; i < n; ++i) {
            line.push(l[i] + fb[0], r[i] + fb[1]);
            double x[2]; a.tick(line.d[0], line.d[1], s, x[0], x[1]);
            if (algo == Texture) { // second layer one octave down, both diffused
                auto s2 = s; s2.ratio *= 0.5; s2.delay += 40 * ms; double y[2]; b.tick(line.d[0], line.d[1], s2, y[0], y[1]);
                for (int k = 0; k < 2; ++k) { x[k] = 0.75 * x[k] + 0.5 * y[k]; for (auto& q : ap[k]) x[k] = q.tick(x[k], 0.6); }
            }
            for (int k = 0; k < 2; ++k) fb[k] = loopLimit(dc[k].tick(sat(fbLp[k].lp(x[k]))) * fbk * 0.8);
            l[i] = x[0]; r[i] = x[1];
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeGranular() { return std::make_unique<GranularFx>(); }
} // namespace smfx
