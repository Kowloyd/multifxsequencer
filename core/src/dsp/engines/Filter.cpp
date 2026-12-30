#include "../Engines.h"

namespace smfx {
namespace {
class FilterFx final : public Effect {
    enum { LP, HP, BP, Notch, Comb, Formant, Ladder, StateVar, Resonant, Morph };
    struct Ch { Svf f[4]; Svf v[3]; double lad[4] {}; DelayLine comb; OnePole combLp; double fb = 0; } ch[2];
    Lfo lfo; Follower env;
public:
    void prepare(double s) override { sr = s; for (auto& c : ch) c.comb.prepare(int(sr / 25)); }
    void onStart() override {
        lfo.ph = 0; env.reset();
        for (auto& c : ch) { for (auto& f : c.f) f.reset(); for (auto& f : c.v) f.reset(); std::fill(std::begin(c.lad), std::end(c.lad), 0.0); c.comb.reset(); c.combLp.reset(); c.fb = 0; }
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const int stages = 1 << int(p[3]); // 1, 2, 4 biquad stages
        const double res = p[1] * 0.01, drive = dbToGain(p[2]), mod = p[4] * 0.01, envAmt = p[5] * 0.01;
        double* io[2] = { l, r };
        for (int i = 0; i < n; ++i) {
            const double lf = Lfo::shape(lfo.advance(c.bpm / 60.0, sr), 0.25); // one cycle per beat
            const double e = std::min(1.0, 2.5 * env.tick(0.5 * (std::abs(l[i]) + std::abs(r[i])), timeCoef(2, sr), timeCoef(140, sr)));
            const double fc = std::clamp(p[0] * std::exp2(3.0 * mod * lf + 5.0 * envAmt * e), 20.0, std::min(20000.0, sr * 0.45));
            for (int k = 0; k < 2; ++k) {
                Ch& s = ch[k];
                double x = drive > 1.001 ? sat(io[k][i] * drive) / std::pow(drive, 0.6) : io[k][i], y = 0;
                switch (algo) {
                    case LP: case HP: case BP: case Notch: {
                        y = x;
                        for (int j = 0; j < stages; ++j) { // resonance on the last stage only, so steep slopes do not stack peaks
                            const double q = j == stages - 1 ? 0.6 + 14 * res * res : 0.62;
                            Svf& f = s.f[j]; f.set(fc, algo == BP || algo == Notch ? 0.5 + 8 * res : q, sr); f.tick(y);
                            y = algo == LP ? f.lp : algo == HP ? f.hp : algo == BP ? f.bp * f.k : f.lp + f.hp;
                        }
                        break;
                    }
                    case Comb: {
                        const double d = sr / std::max(fc, 30.0);
                        s.combLp.set(9000, sr);
                        y = x + s.combLp.lp(s.comb.read(d)) * (0.5 + 0.47 * res);
                        s.comb.push(loopLimit(y)); y *= 0.5; break;
                    }
                    case Formant: { // cutoff sweeps A-E-I-O-U, resonance narrows the formants
                        static constexpr double F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 300, 2100, 3000 }, { 450, 800, 2830 }, { 325, 700, 2700 } };
                        static constexpr double A[3] = { 1.0, 0.55, 0.3 };
                        const double pos = clamp01(std::log(fc / 30) / std::log(600)) * 3.999; const int a = int(pos);
                        for (int j = 0; j < 3; ++j) { s.v[j].set(lerp(F[a][j], F[a + 1][j], pos - a), 5 + 14 * res, sr); s.v[j].tick(x); y += s.v[j].bp * s.v[j].k * A[j]; }
                        y *= 2.6; break;
                    }
                    case Ladder: { // four one-pole TPT stages with a saturated feedback path
                        const double g = std::tan(kPi * std::min(fc, sr * 0.4) / sr), G = g / (1 + g), kfb = 4.1 * res;
                        double S = 0, gg = 1; for (int j = 3; j >= 0; --j) { S += gg * s.lad[j] / (1 + g); gg *= G; }
                        double u = sat((x * (1 + 0.5 * kfb) - kfb * S) / (1 + kfb * gg));
                        for (double& z : s.lad) { const double v = (u - z) * G, o = v + z; z = o + v; u = o; }
                        y = u; break;
                    }
                    case StateVar: { // self-saturating SVF, low and band outputs blended
                        Svf& f = s.f[0]; f.set(fc, 0.6 + 20 * res * res, sr); f.tick(sat(x - 0.35 * res * sat(s.fb))); s.fb = f.bp;
                        y = f.lp + 0.6 * f.bp * f.k + 0.3 * sat(f.bp) * res;
                        if (stages > 1) { Svf& h = s.f[1]; h.set(fc * 1.02, 0.7, sr); h.tick(y); y = h.lp; }
                        break;
                    }
                    case Resonant: { // three tuned resonators: fundamental, fifth, octave
                        static constexpr double ratio[3] = { 1, 1.498, 2 }, g[3] = { 1, 0.6, 0.5 };
                        for (int j = 0; j < 3; ++j) { s.v[j].set(std::min(fc * ratio[j], sr * 0.44), 8 + 90 * res * res, sr); s.v[j].tick(x); y += s.v[j].bp * s.v[j].k * g[j]; }
                        y = sat(y * (2 + 4 * res)); break;
                    }
                    default: { // Morph: LP -> BP -> HP driven by the LFO and envelope
                        y = x; const double m = clamp01(0.5 + 0.5 * mod * lf + 0.5 * envAmt * (e * 2 - 1));
                        for (int j = 0; j < std::min(stages, 2); ++j) {
                            Svf& f = s.f[j]; f.set(p[0], 0.7 + 10 * res * res, sr); f.tick(y);
                            y = m < 0.5 ? lerp(f.lp, f.bp, m * 2) : lerp(f.bp, f.hp, m * 2 - 1);
                        }
                    }
                }
                io[k][i] = loopLimit(y);
            }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeFilter() { return std::make_unique<FilterFx>(); }
} // namespace smfx
