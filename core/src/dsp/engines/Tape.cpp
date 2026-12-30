#include "../Engines.h"

namespace smfx {
namespace {
// hiss, wowScale, flutterScale, top-end factor, saturation scale
struct Machine { double hiss, wow, flutter, top, satur; };
constexpr Machine kM[7] = { { 1.0, 1.0, 1.0, 1.0, 1.0 }, { 0.35, 0.4, 0.5, 1.5, 0.8 }, { 1.8, 1.5, 1.8, 0.55, 1.2 }, { 0.6, 1.0, 1.0, 0.7, 1.0 }, { 0.2, 0.05, 0.05, 1.4, 2.2 }, { 0.2, 3.0, 2.5, 1.2, 0.4 }, { 2.5, 2.2, 2.4, 0.35, 1.6 } };

class TapeFx final : public Effect {
    enum { Vintage, Reel, Cassette, TapeDelay, Saturate, WowFlutter, Degraded };
    StereoLine line; Lfo wow, wow2, flut; Svf bump[2]; OnePole top[2], top2[2], hiss[2], drift; Follower env; DcBlock dc[2];
    double hyst[2] {}, drop = 1, dropTo = 1, dropT = 0;
public:
    void prepare(double s) override { sr = s; line.prepare(1.2, sr); }
    void onStart() override {
        if (algo == TapeDelay) line.reset(); else line.prime(info);
        wow.ph = rng.uni(); wow2.ph = rng.uni(); flut.ph = rng.uni(); drift.reset(); env.reset(); drop = dropTo = 1; dropT = 0;
        for (int k = 0; k < 2; ++k) { bump[k].reset(); top[k].reset(); top2[k].reset(); hiss[k].reset(); dc[k].reset(); hyst[k] = 0; }
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p; const Machine& m = kM[algo];
        const double ips = p[4], satAmt = p[0] * 0.01 * m.satur, drive = 1 + 5 * satAmt * satAmt + satAmt, bias = p[5] * 0.01;
        const double fTop = std::clamp(2600 * std::pow(ips / 1.875, 0.72) * m.top * (1 + 0.35 * bias), 900.0, 20000.0); // head loss depends on speed; over-bias dulls less here than under-bias
        const double noise = 0.006 * m.hiss * std::pow(p[3] * 0.01, 1.5), slow = std::sqrt(7.5 / ips);
        drift.set(0.4, sr);
        for (int k = 0; k < 2; ++k) { bump[k].set(38 * std::sqrt(ips / 3.75), 0.9, sr); top[k].set(fTop, sr); top2[k].set(std::min(20000.0, fTop * 1.7), sr); hiss[k].set(5200, sr); }
        double* io[2] = { l, r };
        for (int i = 0; i < n; ++i) {
            wow.advance(0.55 / slow, sr); wow2.advance(1.31 / slow, sr); flut.advance(8.7 / slow, sr);
            const double w = p[1] * 0.01 * m.wow * slow * 0.0022 * sr * (1 + 0.65 * std::sin(2 * kPi * wow.ph) + 0.35 * std::sin(2 * kPi * wow2.ph) + 12 * drift.lp(rng.bi()));
            const double f = p[2] * 0.01 * m.flutter * slow * 0.00018 * sr * (1 + std::sin(2 * kPi * flut.ph));
            const double d = 3 + std::max(0.0, w) + f;
            const double e = env.tick(std::max(std::abs(l[i]), std::abs(r[i])), timeCoef(4, sr), timeCoef(180, sr));
            const double comp = 1.0 / (1.0 + p[6] * 0.01 * 2.5 * std::max(0.0, e - 0.12));
            if (algo == Degraded && --dropT <= 0) { dropT = (0.02 + 0.25 * rng.uni()) * sr; dropTo = rng.uni() < 0.3 ? 0.15 + 0.4 * rng.uni() : 1.0; }
            drop += timeCoef(9, sr) * (dropTo - drop);
            for (int k = 0; k < 2; ++k) {
                double x = io[k][i] * comp * (1 + 0.6 * p[6] * 0.01);
                hyst[k] += 0.4 * (sat(x * drive + 0.3 * hyst[k] + 0.15 * bias) - hyst[k]); // simple memory element
                x = lerp(x, (0.7 * sat(x * drive + 0.1 * bias) + 0.35 * hyst[k]) / std::pow(drive, 0.7), std::min(1.0, 0.25 + satAmt));
                x = dc[k].tick(x);
                double y;
                if (algo == TapeDelay) { // 300 ms at 7.5 ips, head distance fixed, so Speed sets the time
                    y = line.d[k].read(std::min(1.1 * sr, 0.3 * sr * 7.5 / ips) + d);
                    line.d[k].push(loopLimit(x + 0.45 * top[k].lp(y)));
                } else { line.d[k].push(x); y = top[k].lp(line.d[k].read(d)); }
                y = top2[k].lp(y);
                bump[k].tick(y); y += 0.22 * bump[k].bp;
                const double h = rng.bi();
                y = y * (algo == Degraded ? drop : 1.0) + noise * (h - 0.8 * hiss[k].lp(h));
                io[k][i] = y;
            }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeTape() { return std::make_unique<TapeFx>(); }
} // namespace smfx
