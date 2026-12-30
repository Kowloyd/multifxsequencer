// Shared DSP building blocks. Header-only, no dependencies beyond the C++20 standard library.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace smfx {

constexpr double kPi = 3.14159265358979323846;
constexpr int kChunk = 32; // control-rate chunk: every engine is called with n <= kChunk

inline double dbToGain(double db) { return std::pow(10.0, db * 0.05); }
inline double gainToDb(double g) { return 20.0 * std::log10(std::max(g, 1e-9)); }
inline double semis(double st) { return std::exp2(st / 12.0); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double clamp01(double x) { return std::clamp(x, 0.0, 1.0); }

// Pade tanh approximation, exact +-1 beyond |3|.
inline double sat(double x) {
    x = std::clamp(x, -3.0, 3.0);
    return x * (27.0 + x * x) / (27.0 + 9.0 * x * x);
}
// Transparent below +-2, bounded at +-4. Used inside every feedback loop.
inline double loopLimit(double x) {
    if (!std::isfinite(x)) return 0.0;
    const double a = std::abs(x);
    return a <= 2.0 ? x : std::copysign(2.0 + 2.0 * sat((a - 2.0) * 0.5), x);
}
inline double foldTri(double x) { // triangle wavefolder, unity slope around 0
    double t = std::fmod(x + 1.0, 4.0);
    if (t < 0) t += 4.0;
    return t < 2.0 ? t - 1.0 : 3.0 - t;
}

inline uint64_t hash64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}
inline double hashUnit(uint64_t x) { return double(hash64(x) >> 11) * 0x1.0p-53; }

struct Rng { // splitmix64: identical sequence on every platform and compiler
    uint64_t s = 1;
    void seed(uint64_t v) { s = v; }
    uint64_t next() { const uint64_t r = hash64(s); s += 0x9E3779B97F4A7C15ull; return r; }
    double uni() { return double(next() >> 11) * 0x1.0p-53; }
    double bi() { return uni() * 2.0 - 1.0; }
    int below(int n) { return n <= 1 ? 0 : std::min(n - 1, int(uni() * n)); }
};

inline double onePoleCoef(double hz, double sr) { return 1.0 - std::exp(-2.0 * kPi * std::min(hz, sr * 0.49) / sr); }
inline double timeCoef(double ms, double sr) { return 1.0 - std::exp(-1.0 / std::max(1.0, ms * 0.001 * sr)); }

struct OnePole {
    double z = 0, a = 1;
    void set(double hz, double sr) { a = onePoleCoef(hz, sr); }
    double lp(double x) { return z += a * (x - z); }
    double hp(double x) { return x - lp(x); }
    void reset() { z = 0; }
};
struct DcBlock {
    double x1 = 0, y1 = 0;
    double tick(double x) { const double y = x - x1 + 0.9995 * y1; x1 = x; return y1 = y; }
    void reset() { x1 = y1 = 0; }
};
struct Svf { // Topology-preserving state variable filter
    double s1 = 0, s2 = 0, k = 1, a1 = 1, a2 = 0, a3 = 0, lp = 0, bp = 0, hp = 0;
    void set(double hz, double q, double sr) {
        const double g = std::tan(kPi * std::clamp(hz, 10.0, sr * 0.47) / sr);
        k = 1.0 / std::max(0.05, q);
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void tick(double x) {
        const double v3 = x - s2;
        bp = a1 * s1 + a2 * v3;
        lp = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * bp - s1; s2 = 2 * lp - s2;
        hp = x - k * bp - lp;
    }
    void reset() { s1 = s2 = lp = bp = hp = 0; }
};
struct Follower {
    double env = 0;
    double tick(double x, double att, double rel) { const double a = std::abs(x); return env += (a > env ? att : rel) * (a - env); }
    void reset() { env = 0; }
};

template <class S> double hermite(const S& s, double p) { // 4-point Hermite on anything with at(int64_t)
    const double f = std::floor(p); const int64_t i = int64_t(f); const double t = p - f;
    const double a = s.at(i - 1), b = s.at(i), c = s.at(i + 1), d = s.at(i + 2);
    const double c1 = 0.5 * (c - a), c2 = a - 2.5 * b + 2 * c - 0.5 * d, c3 = 0.5 * (d - a) + 1.5 * (b - c);
    return ((c3 * t + c2) * t + c1) * t + b;
}

// Stereo ring of the plugin's dry input. Lets a freshly triggered effect look into the past.
class History {
public:
    void prepare(int minLen) {
        size_ = 1; while (size_ < minLen) size_ <<= 1;
        for (auto& b : buf_) b.assign(size_t(size_), 0.0f);
        w_ = 0;
    }
    void push(double l, double r) { buf_[0][size_t(w_ & (size_ - 1))] = float(l); buf_[1][size_t(w_ & (size_ - 1))] = float(r); ++w_; }
    int64_t pos() const { return w_; }
    double at(int ch, int64_t i) const { return (i < 0 || i >= w_ || i < w_ - size_) ? 0.0 : double(buf_[ch][size_t(i & (size_ - 1))]); }
private:
    std::vector<float> buf_[2];
    int64_t size_ = 0, w_ = 0;
};

// Delay line with O(1) reset: samples older than the last reset read as silence, or as the
// dry input history when one is attached. No memset ever happens on the audio thread.
class DelayLine {
public:
    void prepare(int minLen) { size_ = 1; while (size_ < minLen + 4) size_ <<= 1; buf_.assign(size_t(size_), 0.0f); w_ = start_ = 0; }
    void reset(const History* h = nullptr, int ch = 0, int64_t base = 0) { start_ = w_; hist_ = h; ch_ = ch; base_ = base; }
    void push(double x) { buf_[size_t(w_ & (size_ - 1))] = float(x); ++w_; }
    int64_t pos() const { return w_; }
    int capacity() const { return int(size_) - 4; }
    double at(int64_t i) const {
        if (i < start_) return hist_ ? hist_->at(ch_, base_ + (i - start_)) : 0.0;
        if (i >= w_ || i < w_ - size_) return 0.0;
        return buf_[size_t(i & (size_ - 1))];
    }
    double tap(int64_t d) const { return at(w_ - d); }          // d = 1 is the newest sample
    double atFrac(double p) const { return hermite(*this, p); } // absolute position
    double read(double d) const { return atFrac(double(w_) - std::max(1.0, d)); }
private:
    std::vector<float> buf_;
    int64_t size_ = 0, w_ = 0, start_ = 0, base_ = 0;
    const History* hist_ = nullptr;
    int ch_ = 0;
};

struct Allpass { // Schroeder diffuser
    DelayLine d; int len = 100;
    void prepare(int maxLen) { d.prepare(maxLen); }
    void reset() { d.reset(); }
    double tick(double x, double g) { const double z = d.tap(len); const double v = x + g * z; d.push(v); return z - g * v; }
};

struct Lfo {
    double ph = 0;
    double advance(double hz, double sr) { ph += hz / sr; ph -= std::floor(ph); return ph; }
    static double shape(double p, double s) { // s: 0 sine .. 0.5 triangle .. 1 soft square
        p -= std::floor(p);
        const double si = std::sin(2 * kPi * p), tr = foldTri(4 * p);
        return s <= 0.5 ? lerp(si, tr, s * 2) : lerp(tr, sat(si * 6), s * 2 - 1);
    }
};

struct Hilbert { // Two allpass chains 90 degrees apart (Niemitalo coefficients)
    double x[2][4][2] {}, y[2][4][2] {}, d = 0;
    void reset() { *this = Hilbert(); }
    void tick(double in, double& re, double& im) {
        static constexpr double c[2][4] = { { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 },
                                            { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 } };
        double o[2];
        for (int b = 0; b < 2; ++b) {
            double v = in;
            for (int i = 0; i < 4; ++i) {
                const double a = c[b][i] * c[b][i], out = a * (v + y[b][i][1]) - x[b][i][1];
                x[b][i][1] = x[b][i][0]; x[b][i][0] = v; y[b][i][1] = y[b][i][0]; y[b][i][0] = out; v = out;
            }
            o[b] = v;
        }
        re = d; d = o[0]; im = o[1];
    }
};
struct FreqShift {
    Hilbert h; double ph = 0;
    void reset() { h.reset(); ph = 0; }
    double tick(double x, double hz, double sr) {
        double re, im; h.tick(x, re, im);
        ph += hz / sr; ph -= std::floor(ph);
        return re * std::cos(2 * kPi * ph) - im * std::sin(2 * kPi * ph);
    }
};

// Two-head time-domain pitch shifter reading from any DelayLine.
struct PitchHeads {
    double ph = 0;
    void reset() { ph = 0; }
    double tick(const DelayLine& d, double ratio, double window, double offset = 0) {
        ph += (1.0 - ratio) / window; ph -= std::floor(ph);
        const double p2 = ph >= 0.5 ? ph - 0.5 : ph + 0.5;
        const double s = std::sin(kPi * ph), w = s * s;
        return d.read(2 + offset + ph * window) * w + d.read(2 + offset + p2 * window) * (1 - w);
    }
};
// Two-head reversed reader: plays consecutive windows backwards.
struct ReverseHeads {
    double ph = 0;
    void reset() { ph = 0; }
    double tick(const DelayLine& d, double window, double ratio = 1.0) {
        ph += 1.0 / window; ph -= std::floor(ph);
        const double p2 = ph >= 0.5 ? ph - 0.5 : ph + 0.5;
        const double s = std::sin(kPi * ph), w = s * s, k = 1.0 + ratio;
        return d.read(2 + ph * window * k) * w + d.read(2 + p2 * window * k) * (1 - w);
    }
};

// Private copy of the last N dry samples before a step. The copy is spread over the first
// samples of playback; until a sample has been copied it is read from the shared history.
class CaptureBuffer {
public:
    void prepare(int maxLen) { buf_.assign(size_t(maxLen), 0.0f); done_ = maxLen; }
    void start(const History* h, int ch, int64_t base) { hist_ = h; ch_ = ch; origin_ = base - pos(); done_ = 0; }
    void advance() { for (int i = 0; i < 24 && done_ < pos(); ++i, ++done_) buf_[size_t(done_)] = float(hist_ ? hist_->at(ch_, origin_ + done_) : 0.0); }
    int64_t pos() const { return int64_t(buf_.size()); }
    int capacity() const { return int(buf_.size()); }
    double at(int64_t i) const { return (i < 0 || i >= pos()) ? 0.0 : i < done_ ? double(buf_[size_t(i)]) : hist_ ? hist_->at(ch_, origin_ + i) : 0.0; }
    double atFrac(double p) const { return hermite(*this, p); }
private:
    std::vector<float> buf_; const History* hist_ = nullptr; int ch_ = 0; int64_t origin_ = 0, done_ = 0;
};

// Fixed pool of grains reading from a stereo pair of delay lines.
class GrainCloud {
public:
    struct Spec { double delay, spray, ratio, ratioRand, size, density, reverseProb, panSpread; };
    void reset(uint64_t seed) { for (auto& g : g_) g.on = false; next_ = 0; rng_.seed(seed); }
    template <class Src> void tick(const Src& L, const Src& R, const Spec& s, double& ol, double& or_) {
        if (--next_ <= 0) {
            next_ = std::max(8.0, s.size / std::max(0.25, s.density) * (0.7 + 0.6 * rng_.uni()));
            spawn(L, s);
        }
        double l = 0, r = 0;
        for (auto& g : g_) {
            if (!g.on) continue;
            const double t = g.age / g.len, w = 4 * t * (1 - t);
            l += L.atFrac(g.pos) * w * g.gl; r += R.atFrac(g.pos) * w * g.gr;
            g.pos += g.inc;
            if (++g.age >= g.len) g.on = false;
        }
        const double norm = 1.0 / std::max(1.0, std::pow(s.density, 0.75));
        ol = l * norm * 1.4; or_ = r * norm * 1.4;
    }
private:
    struct Grain { bool on = false; double pos = 0, inc = 1, age = 0, len = 1, gl = 1, gr = 1; };
    template <class Src> void spawn(const Src& L, const Spec& s) {
        for (auto& g : g_) {
            if (g.on) continue;
            g.on = true; g.age = 0; g.len = std::max(16.0, s.size);
            const double ratio = s.ratio * semis(s.ratioRand * rng_.bi());
            const bool rev = rng_.uni() < s.reverseProb;
            g.inc = rev ? -ratio : ratio;
            // A forward grain faster than real time must start far enough back not to overtake the writer.
            const double guard = rev ? 4.0 : std::max(4.0, (ratio - 1.0) * g.len + 4.0);
            const double d = std::min(s.delay + s.spray * rng_.uni() + guard, double(L.capacity()) - g.len * (rev ? ratio + 1 : 1) - 8);
            g.pos = double(L.pos()) - std::max(guard, d);
            const double p = s.panSpread * rng_.bi();
            g.gl = std::sqrt(0.5 * (1 - p)) * 1.414; g.gr = std::sqrt(0.5 * (1 + p)) * 1.414;
            return;
        }
    }
    std::array<Grain, 24> g_;
    double next_ = 0;
    Rng rng_;
};

// 4x linear-phase oversampler for nonlinear engines. Round-trip latency is kLatency samples.
class Oversampler4 {
public:
    static constexpr int kTaps = 97, kLatency = 24;
    Oversampler4() {
        double sum = 0;
        const double fc = 0.47 / 4, beta = 7.0;
        auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 25; ++k) { t *= (x / 2) / k; s += t * t; } return s; };
        for (int i = 0; i < kTaps; ++i) {
            const double m = i - (kTaps - 1) / 2.0, r = 2.0 * i / (kTaps - 1) - 1;
            h_[size_t(i)] = (m == 0 ? 2 * fc : std::sin(2 * kPi * fc * m) / (kPi * m)) * i0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / i0(beta);
            sum += h_[size_t(i)];
        }
        for (auto& v : h_) v /= sum;
    }
    void reset() { up_.fill(0); dn_.fill(0); u_ = d_ = 0; }
    template <class F> double process(double x, F&& f) {
        u_ = (u_ + 31) & 31; up_[size_t(u_)] = x;
        for (int p = 0; p < 4; ++p) {
            double v = 0;
            for (int k = p, j = 0; k < kTaps; k += 4, ++j) v += h_[size_t(k)] * up_[size_t((u_ + j) & 31)];
            d_ = (d_ + 127) & 127; dn_[size_t(d_)] = f(v * 4.0);
        }
        // Decimate on the phase that makes the total delay an integer number of input samples.
        double y = 0;
        for (int k = 0; k < kTaps; ++k) y += h_[size_t(k)] * dn_[size_t((d_ + 3 + k) & 127)];
        return y;
    }
private:
    std::array<double, kTaps> h_ {};
    std::array<double, 32> up_ {};
    std::array<double, 128> dn_ {};
    int u_ = 0, d_ = 0;
};

inline void widthMS(double& l, double& r, double w) { const double m = 0.5 * (l + r), s = 0.5 * (l - r) * w; l = m + s; r = m - s; }

} // namespace smfx
