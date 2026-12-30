// Captures the material heard just before the step and sustains it. All four algorithms start
// immediately because they read the input history; none adds latency.
#include "../Engines.h"
#include "smfx/dsp/Stft.h"

namespace smfx {
namespace {
class FreezeFx final : public Effect {
    enum { SpectralF, BufferF, Infinite, GranularF };
    CaptureBuffer line[2]; Fft fft; int N = 1024, hop = 256, bins = 513, pos = 0;
    std::vector<double> win, mag[2], phase[2], ola[2]; std::vector<cplx> tmp;
    Allpass ap[2][4]; DelayLine fdn[4]; GrainCloud cloud; Lfo lfo;
    double t = 0, playPh = 0; int64_t cap = 0; bool first = true;
public:
    void prepare(double s) override {
        sr = s; for (auto& b : line) b.prepare(int(1.6 * sr)); N = Stft::sizeFor(sr) * 2; hop = N / 4; bins = N / 2 + 1; fft.prepare(N);
        win.resize(size_t(N)); for (int i = 0; i < N; ++i) win[size_t(i)] = 0.5 - 0.5 * std::cos(2 * kPi * i / N);
        tmp.assign(size_t(N), cplx());
        for (int k = 0; k < 2; ++k) { mag[k].assign(size_t(bins), 0); phase[k].assign(size_t(bins), 0); ola[k].assign(size_t(N), 0); }
        static constexpr double ms[4] = { 6.1, 10.7, 16.3, 23.9 }, fl[4] = { 53.9, 67.3, 79.1, 97.7 };
        for (int k = 0; k < 2; ++k) for (int i = 0; i < 4; ++i) { ap[k][i].len = int(ms[i] * (1 + 0.07 * k) * 0.001 * sr); ap[k][i].prepare(ap[k][i].len + 4); }
        for (int i = 0; i < 4; ++i) fdn[i].prepare(int(fl[i] * 0.001 * sr) + 8);
    }
    void onStart() override {
        for (int k = 0; k < 2; ++k) line[k].start(info.history, k, info.base);
        cap = line[0].pos(); t = 0; playPh = 0; first = true; pos = 0; lfo.ph = 0; cloud.reset(info.seed);
        for (auto& v : ap) for (auto& a : v) a.reset();
        for (auto& f : fdn) f.reset();
        for (auto& o : ola) std::fill(o.begin(), o.end(), 0.0);
    }
    void capture(double capLen) { // average magnitude over the captured region
        const int frames = std::clamp(int(capLen / hop), 1, 4);
        for (int k = 0; k < 2; ++k) std::fill(mag[k].begin(), mag[k].end(), 0.0);
        for (int f = 0; f < frames; ++f) {
            const int64_t s = cap - N - int64_t(double(f) * std::max(0.0, capLen - N) / std::max(1, frames - 1));
            for (int i = 0; i < N; ++i) tmp[size_t(i)] = cplx(line[0].at(s + i), line[1].at(s + i)) * win[size_t(i)];
            fft.run(tmp.data(), false);
            for (int b = 0; b < bins; ++b) {
                const cplx x = tmp[size_t(b)], y = std::conj(tmp[size_t((N - b) & (N - 1))]);
                mag[0][size_t(b)] += std::abs(0.5 * (x + y)) / frames; mag[1][size_t(b)] += std::abs(0.5 * (x - y)) / frames;
            }
        }
        for (int b = 0; b < bins; ++b) { const double ph = 2 * kPi * rng.uni(); phase[0][size_t(b)] = ph; phase[1][size_t(b)] = ph + 0.8 * rng.bi(); }
    }
    void synth(double texture, double ratio) {
        std::fill(tmp.begin(), tmp.end(), cplx());
        const cplx j(0, 1);
        for (int b = 1; b < bins - 1; ++b) {
            const double src = b / ratio; const int s0 = int(src); // resampling the magnitude spectrum transposes the freeze
            if (s0 + 1 >= bins) break;
            const double adv = 2 * kPi * b * hop / N, jit = texture * kPi;
            const double shared = jit * rng.bi();
            phase[0][size_t(b)] += adv + shared; phase[1][size_t(b)] += adv + shared + 0.3 * jit * rng.bi();
            const cplx L = std::polar(lerp(mag[0][size_t(s0)], mag[0][size_t(s0 + 1)], src - s0), phase[0][size_t(b)]);
            const cplx R = std::polar(lerp(mag[1][size_t(s0)], mag[1][size_t(s0 + 1)], src - s0), phase[1][size_t(b)]);
            tmp[size_t(b)] = L + j * R; tmp[size_t(N - b)] = std::conj(L) + j * std::conj(R);
        }
        fft.run(tmp.data(), true);
        for (int i = 0; i < N; ++i) { const auto k = size_t((pos + i) & (N - 1)); ola[0][k] += tmp[size_t(i)].real() * win[size_t(i)] / 1.2; ola[1][k] += tmp[size_t(i)].imag() * win[size_t(i)] / 1.2; }
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const double capLen = p[0] * 0.001 * sr, tex = p[3] * 0.01, diff = p[4] * 0.0065, ratio = semis(p[5]);
        const double relK = std::pow(10.0, -3.0 / (std::max(0.02, p[2]) * sr)), holdS = p[1] * sr;
        if (first) {
            first = false;
            if (algo == SpectralF) { capture(std::max(capLen, double(N))); for (int f = 3; f > 0; --f) { pos = (N - f * hop) & (N - 1); synth(tex, ratio); } // pre-roll so output starts at full level
                pos = 0; }
            env = 1;
        }
        for (int i = 0; i < n; ++i) {
            line[0].advance(); line[1].advance();
            double o[2] {};
            if (algo == SpectralF) {
                if (pos % hop == 0) synth(tex, ratio);
                for (int k = 0; k < 2; ++k) { o[k] = ola[k][size_t(pos)]; ola[k][size_t(pos)] = 0; }
                pos = (pos + 1) & (N - 1);
            } else if (algo == BufferF) { // equal-power crossfaded loop
                const double len = std::max(64.0, capLen), xl = len * lerp(0.08, 0.45, tex), body = len - xl;
                playPh += ratio; if (playPh >= body) playPh -= body * std::floor(playPh / body);
                const double a = std::min(1.0, playPh / xl);
                for (int k = 0; k < 2; ++k) { const double s = double(cap) - len + playPh; o[k] = line[k].atFrac(s) * std::sqrt(a) + (a < 1 ? line[k].atFrac(s + body) * std::sqrt(1 - a) : 0); }
            } else if (algo == Infinite) { // the capture excites a lossless network that keeps ringing
                lfo.advance(0.3, sr);
                double in[2] {};
                if (t < capLen) { const double w = std::sin(kPi * t / capLen); for (int k = 0; k < 2; ++k) in[k] = line[k].atFrac(double(cap) - capLen + t) * w; }
                static constexpr double fl[4] = { 53.9, 67.3, 79.1, 97.7 };
                double v[4]; for (int q = 0; q < 4; ++q) v[q] = fdn[q].read(fl[q] * 0.001 * sr - 4 + 3 * tex * std::sin(2 * kPi * (lfo.ph + q * 0.25)));
                const double s = 0.5 * (v[0] + v[1] + v[2] + v[3]);
                for (int q = 0; q < 4; ++q) fdn[q].push(loopLimit((v[q] - s) * 0.99995 + 0.6 * in[q & 1]));
                o[0] = 0.8 * (v[0] + v[2]) + 0.6 * in[0]; o[1] = 0.8 * (v[1] + v[3]) + 0.6 * in[1];
            } else {
                cloud.tick(line[0], line[1], { capLen * 0.2, capLen * 0.8, ratio, tex * 2, std::min(capLen * 0.6, (0.03 + 0.12 * (1 - tex)) * sr), 6, 0.3 * tex, 0.8 }, o[0], o[1]);
            }
            if (diff > 0) for (int k = 0; k < 2; ++k) for (auto& a : ap[k]) o[k] = a.tick(o[k], diff);
            if (++t > holdS) env *= relK;
            l[i] = o[0] * env; r[i] = o[1] * env;
        }
    }
private:
    double env = 1;
};
} // namespace
std::unique_ptr<Effect> makeFreeze() { return std::make_unique<FreezeFx>(); }
} // namespace smfx
