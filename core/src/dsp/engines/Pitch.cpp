#include "../Engines.h"

namespace smfx {
namespace {
// Channel-envelope formant shifter: measures the dry spectral envelope in ten bands and imposes it,
// moved by the formant ratio, on the shifted signal.
struct FormantBank {
    static constexpr int B = 10;
    Svf a[B], b[B]; double ea[B] {}, eb[B] {};
    void reset() { for (int i = 0; i < B; ++i) { a[i].reset(); b[i].reset(); ea[i] = eb[i] = 0; } }
    double tick(double dry, double wet, double ratio, double amount, double sr, bool update) {
        double y = 0; const double k = timeCoef(12, sr);
        for (int i = 0; i < B; ++i) {
            if (update) { const double f = 160 * std::pow(1.62, i); a[i].set(std::min(f, sr * 0.42), 2.1, sr); b[i].set(std::min(f * ratio, sr * 0.42), 2.1, sr); }
            a[i].tick(dry); b[i].tick(wet);
            const double da = a[i].bp * a[i].k, db = b[i].bp * b[i].k;
            ea[i] += k * (std::abs(da) - ea[i]); eb[i] += k * (std::abs(db) - eb[i]);
            y += db * std::min(3.0, ea[i] / (eb[i] + 1e-5));
        }
        return lerp(wet, y * 0.75, amount);
    }
};

class PitchFx final : public Effect {
    enum { Shift, Harmonizer, Octaver, Micro, Reverse };
    StereoLine line; PitchHeads h[2][2]; ReverseHeads rv[2]; FormantBank fm[2];
public:
    void prepare(double s) override { sr = s; line.prepare(2.0, sr); }
    void onStart() override { line.prime(info); for (int k = 0; k < 2; ++k) { h[k][0].reset(); h[k][1].reset(); h[k][1].ph = 0.23; rv[k].reset(); fm[k].reset(); } }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const double window = lerp(0.1, 0.022, p[4] * 0.01) * sr; // tracking: long = smooth, short = tight
        const double a = p[0] + p[1] * 0.01, b = p[2] + p[1] * 0.01;
        const double fAmt = std::min(1.0, std::abs(p[3])), fRatio = semis(p[3]);
        double* io[2] = { l, r };
        for (int i = 0; i < n; ++i) {
            const double dry[2] = { l[i], r[i] };
            line.push(l[i], r[i]);
            for (int k = 0; k < 2; ++k) {
                const auto& d = line.d[k]; double y;
                switch (algo) {
                    case Shift: y = h[k][0].tick(d, semis(a), window); break;
                    case Harmonizer: y = 0.7 * h[k][0].tick(d, semis(a), window) + 0.6 * h[k][1].tick(d, semis(b), window * 1.13); break;
                    case Octaver: y = 0.8 * h[k][0].tick(d, 0.5 * semis(p[1] * 0.01), window * 1.3) + 0.45 * h[k][1].tick(d, 2.0 * semis(p[1] * 0.01), window); break;
                    case Micro: { const double ct = 4 + std::abs(p[1]) * 0.3 + std::abs(p[0]) * 0.8; // detune in opposite directions with short unequal delays
                        y = h[k][0].tick(d, semis((k ? -ct : ct) * 0.01), window, (k ? 0.017 : 0.011) * sr); break; }
                    default: y = rv[k].tick(d, std::max(window * 5, 0.12 * sr), semis(a));
                }
                if (fAmt > 0) y = fm[k].tick(dry[k], y, fRatio, fAmt, sr, i == 0);
                io[k][i] = y;
            }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makePitch() { return std::make_unique<PitchFx>(); }
} // namespace smfx
