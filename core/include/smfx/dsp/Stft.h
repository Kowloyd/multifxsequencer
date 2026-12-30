// Radix-2 FFT and a stereo overlap-add STFT (Hann analysis + synthesis, 75 % overlap).
#pragma once
#include "Primitives.h"
#include <complex>

namespace smfx {
using cplx = std::complex<double>;

class Fft {
public:
    void prepare(int n) {
        n_ = n; tw_.resize(size_t(n / 2)); rev_.resize(size_t(n));
        for (int i = 0; i < n / 2; ++i) tw_[size_t(i)] = std::polar(1.0, -2 * kPi * i / n);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i >> b & 1) r |= 1 << (bits - 1 - b); rev_[size_t(i)] = r; }
    }
    void run(cplx* a, bool inverse) const {
        for (int i = 0; i < n_; ++i) if (i < rev_[size_t(i)]) std::swap(a[i], a[rev_[size_t(i)]]);
        for (int len = 2; len <= n_; len <<= 1) {
            const int half = len / 2, step = n_ / len;
            for (int i = 0; i < n_; i += len)
                for (int k = 0; k < half; ++k) {
                    const cplx w = tw_[size_t(k * step)];
                    const double wi = inverse ? -w.imag() : w.imag();
                    const cplx b = a[i + k + half];
                    const cplx v(b.real() * w.real() - b.imag() * wi, b.real() * wi + b.imag() * w.real());
                    const cplx u = a[i + k];
                    a[i + k] = u + v; a[i + k + half] = u - v;
                }
        }
        if (inverse) for (int i = 0; i < n_; ++i) a[i] /= double(n_);
    }
private:
    int n_ = 0;
    std::vector<cplx> tw_;
    std::vector<int> rev_;
};

class Stft {
public:
    static int sizeFor(double sr) { return sr <= 50000 ? 1024 : sr <= 100000 ? 2048 : 4096; }
    void prepare(double sr) {
        n = sizeFor(sr); hop = n / 4; bins = n / 2 + 1;
        fft_.prepare(n);
        win_.resize(size_t(n));
        for (int i = 0; i < n; ++i) win_[size_t(i)] = 0.5 - 0.5 * std::cos(2 * kPi * i / n);
        for (int c = 0; c < 2; ++c) { in_[c].assign(size_t(n), 0); out_[c].assign(size_t(n), 0); spec[c].assign(size_t(bins), cplx()); }
        tmp_.assign(size_t(n), cplx()); pos_ = 0;
    }
    void reset(const History* h, int64_t base) {
        for (int c = 0; c < 2; ++c) {
            std::fill(out_[c].begin(), out_[c].end(), 0.0);
            for (int i = 0; i < n; ++i) in_[c][size_t(i)] = h ? h->at(c, base - n + i) : 0.0;
        }
        pos_ = 0;
    }
    // frame() edits spec[0], spec[1] in place.
    template <class F> void process(double* l, double* r, int count, F&& frame) {
        for (int i = 0; i < count; ++i) {
            const auto p = size_t(pos_);
            in_[0][p] = l[i]; in_[1][p] = r[i];
            l[i] = out_[0][p]; r[i] = out_[1][p];
            out_[0][p] = out_[1][p] = 0;
            if (++pos_ == n) pos_ = 0;
            if (pos_ % hop == 0) { analyse(); frame(); synthesise(); }
        }
    }
    void analyse() {
        for (int i = 0; i < n; ++i) { const auto k = size_t((pos_ + i) & (n - 1)); tmp_[size_t(i)] = cplx(in_[0][k], in_[1][k]) * win_[size_t(i)]; }
        fft_.run(tmp_.data(), false);
        for (int b = 0; b < bins; ++b) { // separate the two real signals packed in one complex FFT
            const cplx x = tmp_[size_t(b)], y = std::conj(tmp_[size_t((n - b) & (n - 1))]);
            spec[0][size_t(b)] = 0.5 * (x + y);
            spec[1][size_t(b)] = cplx(0, -0.5) * (x - y);
        }
    }
    void synthesise() {
        for (int c = 0; c < 2; ++c) { spec[c][0] = spec[c][0].real(); spec[c][size_t(n / 2)] = spec[c][size_t(n / 2)].real(); }
        const cplx j(0, 1);
        for (int b = 0; b < bins; ++b) tmp_[size_t(b)] = spec[0][size_t(b)] + j * spec[1][size_t(b)];
        for (int b = 1; b < n / 2; ++b) tmp_[size_t(n - b)] = std::conj(spec[0][size_t(b)]) + j * std::conj(spec[1][size_t(b)]);
        fft_.run(tmp_.data(), true);
        for (int i = 0; i < n; ++i) {
            const auto k = size_t((pos_ + i) & (n - 1)); const double w = win_[size_t(i)] / 1.5;
            out_[0][k] += tmp_[size_t(i)].real() * w; out_[1][k] += tmp_[size_t(i)].imag() * w;
        }
    }
    int n = 0, hop = 0, bins = 0;
    std::vector<cplx> spec[2];
private:
    Fft fft_;
    std::vector<double> win_, in_[2], out_[2];
    std::vector<cplx> tmp_;
    int pos_ = 0;
};
} // namespace smfx
