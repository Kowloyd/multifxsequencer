#include "../Engines.h"

namespace smfx {
namespace {
class CompressorFx final : public Effect {
    enum { Vca, Fet, Opto, Pump, Transient };
    double gr = 0, slow = 0, beat = 0, rms = 0; OnePole hpf; Follower fast, slowEnv;
public:
    void prepare(double s) override { sr = s; }
    void onStart() override { gr = slow = beat = rms = 0; hpf.reset(); fast.reset(); slowEnv.reset(); }
    static double curve(double over, double ratio, double knee) { // gain reduction in dB
        const double s = 1 - 1 / ratio;
        if (knee > 0 && std::abs(over) < knee * 0.5) { const double t = over + knee * 0.5; return s * t * t / (2 * knee); }
        return over > 0 ? over * s : 0;
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p; const double makeup = dbToGain(p[5]);
        const double at = timeCoef(algo == Fet ? p[2] * 0.25 : p[2], sr), rt = timeCoef(p[3], sr), rs = timeCoef(p[3] * 8, sr);
        hpf.set(120, sr); const int side = int(p[6]);
        for (int i = 0; i < n; ++i) {
            double key = side == 2 && c.sideL ? std::max(std::abs(c.sideL[i]), std::abs(c.sideR[i])) : std::max(std::abs(l[i]), std::abs(r[i]));
            if (side == 1) key = std::abs(hpf.hp(0.5 * (l[i] + r[i])));
            double target;
            if (algo == Vca) { rms += timeCoef(8, sr) * (key * key - rms); target = curve(10 * std::log10(rms + 1e-10) + 3 - p[0], p[1], p[4]); }
            else if (algo == Pump) { // tempo-locked duck on every beat plus normal gain reduction
                beat += c.bpm / 60.0 / sr; beat -= std::floor(beat);
                target = std::max(curve(gainToDb(key) - p[0], p[1], p[4]), (1 - 1 / p[1]) * 26 * std::pow(1 - beat, 2.2));
            } else if (algo == Transient) { // compresses only what sticks out above the slow envelope
                const double f = fast.tick(key, timeCoef(0.2, sr), timeCoef(25, sr)), s = slowEnv.tick(key, timeCoef(35, sr), timeCoef(120, sr));
                target = gainToDb(f) > p[0] ? curve(gainToDb(f) - gainToDb(s + 1e-5), p[1], p[4]) : 0;
            } else target = curve(gainToDb(key) - p[0], algo == Fet ? p[1] * 1.3 : p[1], algo == Opto ? std::max(p[4], 10.0) : p[4]);
            if (algo == Opto) { // two-stage release: the photocell lets go fast, then slowly
                gr += (target > gr ? at * 0.7 : rt) * (target - gr); slow += (target > slow ? at * 0.05 : rs) * (target - slow);
                target = std::max(gr, slow * 0.6);
            } else { gr += (target > gr ? at : algo == Vca && gr > 6 ? rt * 1.4 : rt) * (target - gr); target = gr; }
            const double g = dbToGain(-target) * makeup;
            double a = l[i] * g, b = r[i] * g;
            if (algo == Fet) { a = sat(a * 1.1) / 1.1 + 0.03 * a * a; b = sat(b * 1.1) / 1.1 + 0.03 * b * b; }
            l[i] = a; r[i] = b;
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeCompressor() { return std::make_unique<CompressorFx>(); }
} // namespace smfx
