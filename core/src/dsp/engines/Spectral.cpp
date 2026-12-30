// STFT processors. Latency is one FFT frame (1024 samples up to 50 kHz, scaled with the rate).
#include "../Engines.h"
#include "smfx/dsp/Stft.h"

namespace smfx {
namespace {
class SpectralFx final : public Effect {
    enum { SDelay, Smear, Blur, SFreeze, Shift, Diffuse };
    static constexpr int kFrames = 200; // one second at hop 256 / 48 kHz
    Stft st; std::vector<std::complex<float>> ring[2]; std::vector<double> mag[2], ph[2], tmp; std::vector<float> spread; std::vector<cplx> out;
    int w = 0; int64_t frames = 0; double holdFrames = 0;
public:
    void prepare(double s) override {
        sr = s; st.prepare(sr); const auto b = size_t(st.bins);
        for (int k = 0; k < 2; ++k) { ring[k].assign(b * kFrames, {}); mag[k].assign(b, 0); ph[k].assign(b, 0); }
        tmp.assign(b + 1, 0); out.assign(b, cplx()); spread.resize(b);
        for (size_t i = 0; i < b; ++i) spread[i] = float(hashUnit(i * 7919 + 13)); // fixed per-bin offsets
    }
    void onStart() override { st.reset(info.history, info.base); frames = 0; w = 0; holdFrames = 0; for (int k = 0; k < 2; ++k) std::fill(mag[k].begin(), mag[k].end(), 0.0); }
    void frame(const double* p) {
        const int bins = st.bins; const double amt = p[0] * 0.01, tF = p[1] * 0.001 * sr / st.hop, fb = p[2] * 0.01, spr = p[4] * 0.01;
        for (int k = 0; k < 2; ++k) {
            auto& X = st.spec[k];
            switch (algo) {
                case SDelay: // every bin has its own delay: rising with frequency, plus a scattered part
                    for (int b = 0; b < bins; ++b) {
                        const double pos = double(b) / bins, d = tF * lerp(1.0, 0.25 + 1.2 * std::sqrt(pos) + 0.6 * (double(spread[size_t(b)]) - 0.5), spr);
                        const int di = std::clamp(int(d), 1, kFrames - 1);
                        const cplx old = di <= frames ? cplx(ring[k][size_t((w - di + kFrames) % kFrames) * size_t(bins) + size_t(b)]) : cplx();
                        ring[k][size_t(w) * size_t(bins) + size_t(b)] = std::complex<float>(X[size_t(b)] + old * fb);
                        X[size_t(b)] = (1 - amt) * X[size_t(b)] + old * std::min(1.0, 0.3 + amt);
                    }
                    break;
                case Smear: { // magnitudes decay slowly while phases keep running
                    const double dec = std::pow(0.001, 1.0 / (1 + tF * (1 + 3 * fb)));
                    for (int b = 0; b < bins; ++b) {
                        const double m = std::abs(X[size_t(b)]); double& M = mag[k][size_t(b)]; M = std::max(m, M * dec);
                        ph[k][size_t(b)] = m >= M * 0.999 ? std::arg(X[size_t(b)]) : ph[k][size_t(b)] + 2 * kPi * b * st.hop / st.n + spr * 1.5 * rng.bi();
                        X[size_t(b)] = (1 - amt) * X[size_t(b)] + amt * std::polar(M, ph[k][size_t(b)]);
                    }
                    break;
                }
                case Blur: { // running mean across neighbouring bins (width grows with Spread) and across time
                    tmp[0] = 0; for (int b = 0; b < bins; ++b) tmp[size_t(b + 1)] = tmp[size_t(b)] + std::abs(X[size_t(b)]);
                    const double a = 1 / (1 + tF * 0.4 + fb * 4);
                    for (int b = 0; b < bins; ++b) {
                        const int wd = 1 + int(spr * (2 + b * 0.12)), lo = std::max(0, b - wd), hi = std::min(bins, b + wd + 1);
                        const double m = (tmp[size_t(hi)] - tmp[size_t(lo)]) / (hi - lo); double& M = mag[k][size_t(b)]; M += a * (m - M);
                        X[size_t(b)] = (1 - amt) * X[size_t(b)] + amt * 1.6 * std::polar(M, std::arg(X[size_t(b)]) + spr * kPi * rng.bi());
                    }
                    break;
                }
                case SFreeze: { // re-captures every Time ms, crossfading by Feedback
                    const bool grab = frames < 4 || holdFrames >= std::max(4.0, tF);
                    for (int b = 0; b < bins; ++b) {
                        double& M = mag[k][size_t(b)]; const double m = std::abs(X[size_t(b)]);
                        if (frames < 4) M = std::max(M, m); else if (grab) M = lerp(m, std::max(M, m), fb);
                        ph[k][size_t(b)] += 2 * kPi * b * st.hop / st.n + spr * kPi * rng.bi();
                        X[size_t(b)] = (1 - amt) * X[size_t(b)] + amt * std::polar(M, ph[k][size_t(b)]);
                    }
                    if (k == 1) holdFrames = grab ? 0 : holdFrames + 1;
                    break;
                }
                case Shift: { // moves whole bins, with the phase advance corrected so partials stay continuous
                    const int s = int(std::lround(p[3] * (k ? 1 - 0.3 * spr : 1.0) * st.n / sr));
                    const double rot = 2 * kPi * double(s) * st.hop / st.n * double(frames & 0xffff);
                    const cplx r = std::polar(1.0, std::fmod(rot, 2 * kPi));
                    for (int b = 0; b < bins; ++b) { const int q = b - s; out[size_t(b)] = q >= 0 && q < bins ? X[size_t(q)] * r : cplx(); }
                    for (int b = 0; b < bins; ++b) {
                        const int di = std::clamp(int(tF), 1, kFrames - 1);
                        const cplx old = di <= frames ? cplx(ring[k][size_t((w - di + kFrames) % kFrames) * size_t(bins) + size_t(b)]) : cplx();
                        const cplx y = out[size_t(b)] + old * fb * 0.9;
                        ring[k][size_t(w) * size_t(bins) + size_t(b)] = std::complex<float>(y);
                        X[size_t(b)] += (y - X[size_t(b)]) * amt;
                    }
                    break;
                }
                default: // Diffusion: random phase walk plus exchange with a scattered neighbour
                    for (int b = 0; b < bins; ++b) {
                        const int nb = std::clamp(b + int((double(spread[size_t(b)]) - 0.5) * spr * 40), 0, bins - 1);
                        double& M = mag[k][size_t(b)]; const double m = lerp(std::abs(X[size_t(b)]), std::abs(X[size_t(nb)]), 0.5 * spr); M = std::max(m, M * std::min(0.97, fb + 0.02 * std::min(1.0, tF * 0.1)));
                        ph[k][size_t(b)] = lerp(ph[k][size_t(b)], kPi * rng.bi(), 0.15 + 0.85 * amt);
                        out[size_t(b)] = std::polar(M, std::arg(X[size_t(b)]) + amt * ph[k][size_t(b)]);
                    }
                    std::copy(out.begin(), out.end(), X.begin());
            }
        }
        w = (w + 1) % kFrames; ++frames;
    }
    void process(double* l, double* r, int n, const Ctx& c) override { st.process(l, r, n, [&] { frame(c.p); }); }
};
} // namespace
std::unique_ptr<Effect> makeSpectral() { return std::make_unique<SpectralFx>(); }
} // namespace smfx
