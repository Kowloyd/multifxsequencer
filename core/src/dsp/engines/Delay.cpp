#include "../Engines.h"

namespace smfx {
namespace {
class DelayFx final : public Effect {
    enum { Digital, Bbd, TapeEcho, PingPong, Dual, MultiTap, Reverse, Diffusion, Grain, Rhythmic };
    StereoLine line;
    OnePole damp[2], cut[2], bbd[2], bbdIn[2];
    Allpass ap[2][4];
    ReverseHeads rev[2];
    GrainCloud cloud;
    Lfo lfo, flutter;
    double cur = 0;
public:
    void prepare(double s) override {
        sr = s; line.prepare(5.2, sr);
        static constexpr double ms[2][4] = { { 7.1, 11.3, 17.9, 29.3 }, { 7.9, 12.7, 19.1, 31.1 } };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) { ap[c][i].len = int(ms[c][i] * 0.001 * sr); ap[c][i].prepare(ap[c][i].len + 4); }
    }
    void onStart() override {
        line.reset(); cur = 0; lfo.ph = flutter.ph = 0;
        for (int c = 0; c < 2; ++c) { damp[c].reset(); cut[c].reset(); bbd[c].reset(); bbdIn[c].reset(); rev[c].reset(); rev[c].ph = c * 0.03; for (auto& a : ap[c]) a.reset(); }
        cloud.reset(info.seed);
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const double maxT = line.d[0].capacity() * 0.48;
        double T = p[1] > 0 ? divisionBeats(int(p[1])) * 60.0 / c.bpm * sr : p[0] * 0.001 * sr;
        while (T > maxT) T *= 0.5; // stays on the grid at very slow tempi
        T = std::max(T, 16.0);
        if (cur <= 0) cur = T;
        const double glide = timeCoef(algo == TapeEcho ? 180 : algo == Bbd ? 90 : 35, sr);
        const double fb = p[2] * 0.01, width = p[4] * 0.01, modAmt = p[6] * 0.01, drive = 1 + p[7] * 0.05;
        const double pp = algo == PingPong ? 1.0 : p[9] * 0.01;
        for (int k = 0; k < 2; ++k) {
            damp[k].set(18000 * std::pow(0.035, p[5] * 0.01), sr); cut[k].set(p[8], sr);
            const double clock = std::clamp(1200.0 * sr / cur, 1500.0, 9000.0) ; // longer BBD delay = slower clock = darker
            bbd[k].set(clock, sr); bbdIn[k].set(clock, sr);
        }
        for (int i = 0; i < n; ++i) {
            cur += glide * (T - cur);
            lfo.advance(algo == TapeEcho ? 0.7 : 0.45, sr); flutter.advance(6.3, sr);
            double wet[2] {}, back[2] {};
            for (int k = 0; k < 2; ++k) {
                auto& d = line.d[k];
                double m = modAmt * 0.003 * sr * (1 + std::sin(2 * kPi * (lfo.ph + k * 0.25)));
                if (algo == TapeEcho) m += (0.0006 + modAmt * 0.0008) * sr * (1 + std::sin(2 * kPi * flutter.ph));
                const double t = cur * (algo == Dual && k == 1 ? 0.75 : 1.0) + m;
                switch (algo) {
                    case MultiTap: {
                        static constexpr double g[4] = { 0.45, 0.6, 0.75, 1.0 };
                        for (int j = 0; j < 4; ++j) wet[k] += d.read(t * (j + 1) * 0.25) * g[j] * ((j + k) % 2 ? 0.45 : 0.9);
                        back[k] = d.read(t); break;
                    }
                    case Rhythmic: {
                        static constexpr double pos[5] = { 0.1875, 0.375, 0.625, 0.75, 1.0 }, g[5] = { 0.9, 0.5, 0.8, 0.4, 0.7 };
                        for (int j = 0; j < 5; ++j) wet[k] += d.read(t * pos[j]) * g[j] * ((j + k) % 2 ? 0.3 : 0.85);
                        back[k] = d.read(t); break;
                    }
                    case Reverse: wet[k] = back[k] = rev[k].tick(d, std::max(64.0, cur)); break;
                    case Grain: break;
                    default: wet[k] = back[k] = d.read(t);
                }
            }
            if (algo == Grain) {
                cloud.tick(line.d[0], line.d[1], { cur, cur * 0.25 * (0.1 + modAmt), 1.0, modAmt * 0.3, std::min(cur * 0.5, 0.12 * sr) + 64, 4.0, 0.15 + 0.3 * modAmt, 0.7 }, wet[0], wet[1]);
                back[0] = line.d[0].read(cur); back[1] = line.d[1].read(cur);
            }
            double f[2];
            for (int k = 0; k < 2; ++k) {
                double x = damp[k].lp(back[k]);
                x = cut[k].hp(x);
                if (algo == Diffusion) { for (auto& a : ap[k]) x = a.tick(x, 0.55); wet[k] = 0.35 * wet[k] + 0.8 * x; }
                if (algo == Bbd) x = bbd[k].lp(sat(x * 1.3) / 1.3);
                f[k] = loopLimit(sat(x * drive) / drive * lerp(1.0, 1.15, p[7] * 0.01) * fb);
            }
            const double mono = 0.5 * (l[i] + r[i]);
            double inL = lerp(l[i], mono, pp), inR = lerp(r[i], 0.0, pp);
            if (algo == Bbd) { inL = bbdIn[0].lp(inL); inR = bbdIn[1].lp(inR); }
            line.push(inL + lerp(f[0], f[1], pp), inR + lerp(f[1], f[0], pp));
            if (algo == TapeEcho || algo == Bbd) for (auto& w : wet) w = sat(w * drive) / drive;
            widthMS(wet[0], wet[1], width);
            l[i] = wet[0]; r[i] = wet[1];
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeDelay() { return std::make_unique<DelayFx>(); }
} // namespace smfx
