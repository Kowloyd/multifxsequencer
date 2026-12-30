// Stutter / repeater. The input is recorded continuously; each repeat is a read window over the
// captured slice. Capture and playback are sample accurate and never allocate.
#include "../Engines.h"

namespace smfx {
namespace {
class StutterFx final : public Effect {
    enum { Classic, Beat, TapeStop, Buffer, Reverse, Grain, PitchRep, Glitch, FreezeRep, MultiRatchet };
    StereoLine rec, echo;
    Svf filt[2];
    int64_t slice = 0;      // absolute start of the captured slice
    double len = 0, t = 0;  // repeat interval and position inside it
    int rep = 0;            // 0 = live capture pass, 1.. = repeats
    bool live = true;
    double rRatio = 1, rOffset = 0, rGain = 1, lastL = 0, lastR = 0, xf = 0;
    bool rRev = false; int rDiv = 1;
    double grainPh = 0, grainA = 0, grainB = 0;
public:
    void prepare(double s) override { sr = s; rec.prepare(5.2, sr); echo.prepare(5.2, sr); }
    void onStart() override {
        rec.prime(info); echo.reset(); for (auto& f : filt) f.reset();
        slice = rec.d[0].pos(); len = 0; t = 0; rep = 0; lastL = lastR = xf = 0; grainPh = 0;
    }
    double interval(const Ctx& c) const {
        double v = divisionBeats(int(c.p[0]) + 1) * 60.0 / c.bpm * sr;
        while (v > rec.d[0].capacity() * 0.45) v *= 0.5;
        return std::max(v, 32.0);
    }
    void beginRepeat(const Ctx& c) {
        const double* p = c.p;
        const double rnd = p[9] * 0.01;
        len = interval(c);
        if (algo == MultiRatchet) len = std::max(48.0, len / double(1 << std::min(3, rep / 2))); // 1,1,2,2,4,4,8..
        if (rnd > 0 && rng.uni() < rnd * 0.5) len = std::max(48.0, len * (rng.uni() < 0.5 ? 0.5 : 0.75));
        rRatio = semis(p[4] + (rnd > 0 ? std::round(rng.bi() * 12 * rnd) : 0.0));
        rRev = rng.uni() * 100 < p[5]; rOffset = 0; rDiv = 1;
        rGain = std::pow(1 - p[6] * 0.0075, std::max(0, rep - (live ? 1 : 0)));
        switch (algo) {
            case TapeStop: rRatio *= std::max(0.12, 1.0 - 0.13 * rep); break;
            case Buffer: rOffset = len * 0.125 * rep; break;
            case Reverse: rRev = true; break;
            case PitchRep: rRatio = semis(p[4] == 0 ? -double(rep) : p[4] * rep * 0.5); break;
            case Glitch: rDiv = 1 << rng.below(4); rRev = rng.uni() < 0.35; rRatio *= semis(12 * (rng.below(3) - 1)); rOffset = len * 0.25 * rng.below(4); break;
            default: break;
        }
        rRatio = std::clamp(rRatio, 0.06, 8.0);
    }
    void process(double* l, double* r, int n, const Ctx& c) override {
        const double* p = c.p;
        const double gate = p[3] * 0.01, fb = p[7] * 0.01;
        const bool hold = p[10] > 0.5 || algo == FreezeRep, bypassFilter = p[8] > 19500;
        for (auto& f : filt) f.set(p[8], 0.8, sr);
        if (len <= 0) {
            len = interval(c);
            live = algo != Beat && algo != Glitch; // these two replay what was just heard, the rest let the first slice pass while capturing it
            if (!live) { slice = rec.d[0].pos() - int64_t(len); rep = 1; beginRepeat(c); }
            else { rGain = 1; rep = 0; }
        }
        const double fade = 0.0025 * sr;
        for (int i = 0; i < n; ++i) {
            rec.push(l[i], r[i]);
            double o[2] = { l[i], r[i] };
            if (rep > 0) {
                const double bufLen = std::max(32.0, interval(c) * p[1] * 0.01) / rDiv;
                double q = t * rRatio;
                if (algo == TapeStop) q *= 1 - 0.35 * t / len; // each repeat also slows down while it plays
                const double loops = std::fmod(q, bufLen);
                double pos = double(slice) + rOffset + (rRev ? bufLen - 1 - loops : loops);
                const double maxPos = double(rec.d[0].pos()) - 3;
                if (pos > maxPos) pos = maxPos - std::fmod(pos - maxPos, bufLen);
                const double edge = std::min({ 1.0, t / fade, (len * gate - t) / fade, (bufLen - loops) / fade + (bufLen > len ? 1 : 0), loops / fade + (q < bufLen ? 1 : 0) });
                double g = rGain * std::clamp(edge, 0.0, 1.0);
                if (algo == Grain) { // two overlapping grains jump around inside the slice
                    const double gl = std::max(64.0, bufLen * 0.25);
                    if (grainPh >= 1) grainPh = 0;
                    if (grainPh == 0) grainA = rng.uni() * 0.75 * bufLen;
                    const double b0 = grainPh; grainPh += 1 / gl;
                    if (b0 < 0.5 && grainPh >= 0.5) grainB = rng.uni() * 0.75 * bufLen;
                    const double pb = b0 >= 0.5 ? b0 - 0.5 : b0 + 0.5, wa = std::sin(kPi * b0);
                    for (int k = 0; k < 2; ++k)
                        o[k] = std::min(1.0, rGain) * std::clamp(std::min(t, len * gate - t) / fade, 0.0, 1.0) *
                               (rec.d[k].atFrac(std::min(maxPos, double(slice) + grainA + b0 * gl * rRatio)) * wa * wa + rec.d[k].atFrac(std::min(maxPos, double(slice) + grainB + pb * gl * rRatio)) * (1 - wa * wa));
                } else if (algo == FreezeRep && bufLen > 4 * fade) { // seamless loop: tail crossfades into the head
                    const double xl = std::min(bufLen * 0.25, 0.02 * sr), ph = std::fmod(double(rep - 1) * len + t, bufLen - xl) * 1.0, a = std::min(1.0, ph / xl);
                    for (int k = 0; k < 2; ++k)
                        o[k] = rGain * (rec.d[k].atFrac(double(slice) + ph) * std::sqrt(a) + (a < 1 ? rec.d[k].atFrac(double(slice) + ph + bufLen - xl) * std::sqrt(1 - a) : 0.0));
                } else
                    for (int k = 0; k < 2; ++k) o[k] = rec.d[k].atFrac(pos) * g;
                if (!bypassFilter) for (int k = 0; k < 2; ++k) { filt[k].tick(o[k]); o[k] = filt[k].lp; }
                if (fb > 0) for (int k = 0; k < 2; ++k) o[k] = loopLimit(o[k] + fb * echo.d[k].tap(int64_t(len)));
            }
            echo.push(o[0], o[1]);
            if (xf > 0) { o[0] += lastL * xf; o[1] += lastR * xf; xf = std::max(0.0, xf - 1 / fade); } // declick the live -> repeat seam
            l[i] = o[0]; r[i] = o[1];
            if (++t >= len) {
                t = 0;
                if (rep == 0) { lastL = o[0]; lastR = o[1]; xf = 1; }
                if (!hold && rep >= int(p[2])) { // slice exhausted: capture a new one
                    if (live) { slice = rec.d[0].pos(); rep = 0; rGain = 1; len = interval(c); }
                    else { slice = rec.d[0].pos() - int64_t(interval(c)); rep = 1; beginRepeat(c); }
                } else { ++rep; beginRepeat(c); }
            }
        }
    }
};
} // namespace
std::unique_ptr<Effect> makeStutter() { return std::make_unique<StutterFx>(); }
} // namespace smfx
