#include "../Engines.h"

namespace smfx {
namespace {
class ModulationFx final : public Effect {
    enum { Chorus, Ensemble, Flanger, Phaser, Tremolo, Vibrato, Rotary, AutoPan, Shifter };
    StereoLine line; Lfo lfo, lfo2;
    double ap[2][8] {}, fb[2] {}; FreqShift fs[2]; OnePole xo[2], fbLp[2];
public:
    void prepare(double s) override { sr = s; line.prepare(0.08, sr); }
    void onStart() override {
        line.prime(info); lfo.ph = lfo2.ph = 0; fb[0] = fb[1] = 0;
        for (int k = 0; k < 2; ++k) { std::fill(std::begin(ap[k]), std::end(ap[k]), 0.0); fs[k].reset(); xo[k].reset(); fbLp[k].reset(); }
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const double depth = p[1] * 0.01, fbk = p[2] * 0.01, phase = p[3] / 360.0, sh = p[5] * 0.01, ms = 0.001 * sr;
        double* io[2] = { l, r };
        for (int k = 0; k < 2; ++k) { xo[k].set(800, sr); fbLp[k].set(9000, sr); }
        for (int i = 0; i < n; ++i) {
            const double ph = lfo.advance(p[0], sr), ph2 = lfo2.advance(p[0] * (algo == Rotary ? 0.83 : 7.3), sr);
            double in[2] = { l[i], r[i] }, w[2];
            for (int k = 0; k < 2; ++k) {
                const double m = Lfo::shape(ph + k * phase, sh), u = 0.5 + 0.5 * m;
                auto& d = line.d[k];
                switch (algo) {
                    case Chorus: d.push(loopLimit(in[k] + fbk * 0.6 * fb[k])); w[k] = d.read((8 + 7 * depth * m) * ms); fb[k] = w[k]; break;
                    case Ensemble: { // three voices, slow and fast LFO each 120 degrees apart
                        d.push(in[k]); w[k] = 0;
                        for (int j = 0; j < 3; ++j) w[k] += d.read((12 + depth * (4.5 * std::sin(2 * kPi * (ph + j / 3.0 + k * phase)) + 0.7 * std::sin(2 * kPi * (ph2 + j / 3.0)))) * ms);
                        w[k] *= 0.5; break;
                    }
                    case Flanger: d.push(loopLimit(in[k] + fbk * fbLp[k].lp(fb[k]))); w[k] = d.read((0.3 + 6.5 * depth * u * u) * ms); fb[k] = w[k]; break;
                    case Phaser: { // eight first-order allpass stages
                        const double fc = 180 * std::exp2(5.0 * lerp(0.4, u, depth)), t = std::tan(kPi * std::min(fc, sr * 0.45) / sr), a = (t - 1) / (t + 1);
                        double x = loopLimit(in[k] + fbk * 0.85 * fb[k]);
                        for (double& z : ap[k]) { const double y = a * x + z; z = x - a * y; x = y; }
                        fb[k] = w[k] = x; break;
                    }
                    case Tremolo: w[k] = in[k] * (1 - depth * (1 - u)); break;
                    case Vibrato: d.push(in[k]); w[k] = d.read((1 + 6 * depth * (1 + m) / std::sqrt(std::max(0.25, p[0]))) * ms); break;
                    case Rotary: { // horn and drum rotate separately: Doppler, AM and crossover
                        const double lo = xo[k].lp(in[k]), hi = in[k] - lo, hs = std::sin(2 * kPi * (ph + k * 0.25)), ds = std::sin(2 * kPi * (ph2 + k * 0.25));
                        d.push(hi);
                        w[k] = d.read((2.5 + 1.2 * depth * hs) * ms) * (1 - 0.45 * depth * (0.5 + 0.5 * hs)) + lo * (1 - 0.3 * depth * (0.5 + 0.5 * ds));
                        break;
                    }
                    case AutoPan: { const double a = Lfo::shape(ph, sh) * depth; w[k] = in[k] * std::sqrt(std::max(0.0, 1 + (k ? a : -a))); break; }
                    default: { // Rate and Depth set the shift; Phase > 90 sends the right channel downwards
                        const double hz = p[0] * lerp(0.1, 12.0, depth * depth) * (k && p[3] > 90 ? -1 : 1);
                        w[k] = fs[k].tick(loopLimit(in[k] + fbk * 0.8 * fb[k]), hz, sr); fb[k] = w[k];
                    }
                }
            }
            widthMS(w[0], w[1], p[4] * 0.01);
            io[0][i] = w[0]; io[1][i] = w[1];
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeModulation() { return std::make_unique<ModulationFx>(); }
} // namespace smfx
