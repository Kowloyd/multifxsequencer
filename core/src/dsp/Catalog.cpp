#include "smfx/dsp/Effect.h"
#include "smfx/dsp/Stft.h"
#include <cstdio>

namespace smfx {
namespace {
constexpr auto Log = Curve::Log; constexpr auto Cho = Curve::Choice;
#define SMFX_DIVS "1/1|1/1T|1/2D|1/2|1/2T|1/4D|1/4|1/4T|1/8D|1/8|1/8T|1/16D|1/16|1/16T|1/32D|1/32|1/32T|1/64D|1/64|1/64T|1/1D"

const std::vector<EngineDesc> kDescs = {
    { "Delay", "DLY", 0xff4fa3ff, { "Digital Delay", "Analog BBD Delay", "Tape Echo", "Ping-Pong Delay", "Dual Delay", "Multi-Tap Delay", "Reverse Delay", "Diffusion Delay", "Granular Delay", "Rhythmic Delay" }, true, false },
    { "Reverb", "REV", 0xff7b8cff, { "Room", "Hall", "Plate", "Spring", "Chamber", "Shimmer", "Gated Reverb", "Reverse Reverb", "Modulated Reverb", "Experimental Reverb" }, true, false },
    { "Distortion", "DST", 0xffff5d4a, { "Overdrive", "Soft Clip", "Hard Clip", "Fuzz", "Tube Saturation", "Tape Saturation", "Bit Distortion", "Wavefolder", "Rectifier", "Multiband Distortion" }, false, false },
    { "Filter", "FLT", 0xffffb02e, { "Low Pass", "High Pass", "Band Pass", "Notch", "Comb", "Formant", "Ladder", "State Variable", "Resonant", "Morphing Filter" }, false, false },
    { "Modulation", "MOD", 0xff2fd6b5, { "Chorus", "Ensemble", "Flanger", "Phaser", "Tremolo", "Vibrato", "Rotary", "Auto Pan", "Frequency Shifter" }, false, false },
    { "Stutter", "STT", 0xffff4fa0, { "Classic Repeater", "Beat Repeat", "Tape Stutter", "Buffer Repeat", "Reverse Stutter", "Granular Repeat", "Pitch Repeat", "Random Glitch", "Freeze Repeat", "Multi-Ratchet" }, false, true },
    { "Bitcrusher", "BIT", 0xffd9e021, { "Classic Bitcrusher", "Sample Rate Reducer", "Digital Decimator", "Aliasing", "Downsampler", "Sample Hold", "Digital Glitch" }, false, false },
    { "Tape", "TPE", 0xffc98a4b, { "Vintage Tape", "Reel-to-Reel", "Cassette", "Tape Delay", "Tape Saturation", "Wow & Flutter", "Degraded Tape" }, true, false },
    { "Pitch Shifter", "PIT", 0xffa06bff, { "Pitch Shift", "Harmonizer", "Octaver", "Micro Pitch", "Reverse Pitch" }, false, false },
    { "Freeze", "FRZ", 0xff7fe3ff, { "Spectral Freeze", "Buffer Freeze", "Infinite Sustain", "Granular Freeze" }, false, true },
    { "Ring Modulator", "RNG", 0xffff8a3d, { "Analog Ring Mod", "Digital Ring Mod", "Frequency Modulation", "Complex Carrier" }, false, false },
    { "Compressor", "CMP", 0xff8fd14f, { "VCA", "FET", "Opto", "Pumping Compressor", "Transient Compressor" }, false, false },
    { "Granular", "GRN", 0xffe07bff, { "Granular Cloud", "Scatter", "Grain Delay", "Texture Generator", "Granular Pitch" }, false, true },
    { "Spectral FX", "SPC", 0xff39c0ed, { "Spectral Delay", "Spectral Smear", "Spectral Blur", "Spectral Freeze", "Spectral Shift", "Spectral Diffusion" }, true, false },
    { "Dynamics", "DYN", 0xff55c46b, { "Gate", "Expander", "Transient Shaper", "Multiband Dynamics", "Envelope Processor" }, false, false },
    { "Experimental", "EXP", 0xffff6be6, { "Frequency Shifter", "Glitch Processor", "Time Warp", "Digital Degradation", "Experimental Modulation", "Nonlinear Processing" }, true, false },
};

const std::vector<ParamDesc> kParams[kEngines] = {
    { { "Time", "ms", 1, 2500, 350, Log }, { "Sync", "", 0, 21, 10, Cho, "Off|" SMFX_DIVS }, { "Feedback", "%", 0, 98, 45 }, { "Mix", "%", 0, 100, 40 }, { "Stereo Width", "%", 0, 200, 100 }, { "Damping", "%", 0, 100, 25 }, { "Modulation", "%", 0, 100, 8 }, { "Saturation", "%", 0, 100, 10 }, { "Filter", "Hz", 20, 2000, 60, Log }, { "Ping-Pong", "%", 0, 100, 0 } },
    { { "Size", "%", 5, 100, 55 }, { "Decay", "s", 0.1, 30, 2.2, Log }, { "Pre-delay", "ms", 0, 250, 12 }, { "Diffusion", "%", 0, 100, 70 }, { "Damping", "%", 0, 100, 40 }, { "Modulation", "%", 0, 100, 20 }, { "Width", "%", 0, 200, 110 }, { "Mix", "%", 0, 100, 35 }, { "Freeze", "", 0, 1, 0, Cho, "Off|On" } },
    { { "Drive", "dB", 0, 48, 18 }, { "Tone", "Hz", 500, 20000, 9000, Log }, { "Bias", "%", -100, 100, 0 }, { "Symmetry", "%", -100, 100, 0 }, { "Fold", "%", 0, 100, 0 }, { "Dynamics", "%", -100, 100, 0 }, { "Mix", "%", 0, 100, 100 }, { "Output", "dB", -24, 12, -6 } },
    { { "Cutoff", "Hz", 30, 18000, 1200, Log }, { "Resonance", "%", 0, 100, 35 }, { "Drive", "dB", 0, 30, 3 }, { "Slope", "", 0, 2, 1, Cho, "12 dB|24 dB|48 dB" }, { "Modulation", "%", 0, 100, 0 }, { "Envelope", "%", -100, 100, 0 }, { "Mix", "%", 0, 100, 100 } },
    { { "Rate", "Hz", 0.02, 20, 0.8, Log }, { "Depth", "%", 0, 100, 50 }, { "Feedback", "%", -95, 95, 20 }, { "Phase", "deg", 0, 180, 90 }, { "Stereo Width", "%", 0, 200, 100 }, { "Shape", "%", 0, 100, 0 }, { "Mix", "%", 0, 100, 50 } },
    { { "Repeat Rate", "", 0, 20, 12, Cho, SMFX_DIVS }, { "Buffer Size", "%", 5, 100, 100 }, { "Repeat Count", "x", 1, 64, 8 }, { "Gate", "%", 5, 100, 95 }, { "Pitch", "st", -24, 24, 0 }, { "Reverse", "%", 0, 100, 0 }, { "Decay", "%", 0, 100, 10 }, { "Feedback", "%", 0, 90, 0 }, { "Filter", "Hz", 100, 20000, 20000, Log }, { "Random Amount", "%", 0, 100, 0 }, { "Freeze", "", 0, 1, 0, Cho, "Off|On" }, { "Mix", "%", 0, 100, 100 } },
    { { "Bit Depth", "bit", 1, 16, 8 }, { "Sample Rate", "Hz", 200, 48000, 12000, Log }, { "Jitter", "%", 0, 100, 0 }, { "Noise", "%", 0, 100, 0 }, { "Quantization", "", 0, 2, 0, Cho, "Mid-tread|Mid-rise|Mu-law" }, { "Mix", "%", 0, 100, 100 } },
    { { "Saturation", "%", 0, 100, 35 }, { "Wow", "%", 0, 100, 20 }, { "Flutter", "%", 0, 100, 15 }, { "Noise", "%", 0, 100, 8 }, { "Speed", "ips", 1.875, 30, 7.5, Log }, { "Bias", "%", -100, 100, 0 }, { "Compression", "%", 0, 100, 30 }, { "Mix", "%", 0, 100, 100 } },
    { { "Pitch", "st", -24, 24, 7 }, { "Fine Tune", "ct", -100, 100, 0 }, { "Harmony", "st", -24, 24, 12 }, { "Formant", "st", -12, 12, 0 }, { "Tracking", "%", 0, 100, 50 }, { "Mix", "%", 0, 100, 60 } },
    { { "Capture", "ms", 20, 1500, 250, Log }, { "Hold", "s", 0.05, 30, 30, Log }, { "Release", "s", 0.02, 10, 1.5, Log }, { "Texture", "%", 0, 100, 40 }, { "Diffusion", "%", 0, 100, 40 }, { "Pitch", "st", -24, 24, 0 }, { "Mix", "%", 0, 100, 85 } },
    { { "Carrier Frequency", "Hz", 1, 8000, 220, Log }, { "Waveform", "", 0, 3, 0, Cho, "Sine|Triangle|Square|Saw" }, { "Modulation Depth", "%", 0, 100, 100 }, { "Frequency Tracking", "%", 0, 100, 0 }, { "Mix", "%", 0, 100, 60 } },
    { { "Threshold", "dB", -60, 0, -22 }, { "Ratio", ":1", 1, 20, 4, Log }, { "Attack", "ms", 0.05, 200, 8, Log }, { "Release", "ms", 5, 2000, 120, Log }, { "Knee", "dB", 0, 24, 6 }, { "Makeup", "dB", 0, 30, 6 }, { "Sidechain", "", 0, 2, 0, Cho, "Internal|Internal HPF|External" }, { "Mix", "%", 0, 100, 100 } },
    { { "Grain Size", "ms", 5, 500, 80, Log }, { "Density", "x", 0.5, 16, 5, Log }, { "Position", "ms", 0, 2000, 120 }, { "Spray", "ms", 0, 1500, 150 }, { "Pitch", "st", -24, 24, 0 }, { "Feedback", "%", 0, 90, 20 }, { "Random", "%", 0, 100, 20 }, { "Mix", "%", 0, 100, 70 } },
    { { "Amount", "%", 0, 100, 60 }, { "Time", "ms", 0, 1000, 250 }, { "Feedback", "%", 0, 95, 40 }, { "Frequency", "Hz", -2000, 2000, 120 }, { "Spread", "%", 0, 100, 50 }, { "Mix", "%", 0, 100, 70 } },
    { { "Threshold", "dB", -70, 0, -35 }, { "Attack", "ms", 0.05, 100, 2, Log }, { "Release", "ms", 5, 2000, 120, Log }, { "Sensitivity", "%", 0, 100, 50 }, { "Sustain", "%", -100, 100, 0 }, { "Transient", "%", -100, 100, 30 }, { "Mix", "%", 0, 100, 100 } },
    {}
};

const std::vector<ParamDesc> kExp[6] = {
    { { "Shift", "Hz", -1000, 1000, 40 }, { "Feedback", "%", 0, 95, 55 }, { "Delay", "ms", 1, 800, 90, Log }, { "Stereo Spread", "%", 0, 100, 50 }, { "Mix", "%", 0, 100, 60 } },
    { { "Density", "%", 0, 100, 55 }, { "Slice", "ms", 5, 400, 60, Log }, { "Chaos", "%", 0, 100, 50 }, { "Pitch Jump", "st", 0, 24, 12 }, { "Crush", "%", 0, 100, 20 }, { "Mix", "%", 0, 100, 100 } },
    { { "Speed", "%", 10, 200, 60 }, { "Warp Depth", "%", 0, 100, 40 }, { "Warp Rate", "Hz", 0.05, 10, 0.5, Log }, { "Window", "ms", 50, 1500, 400, Log }, { "Mix", "%", 0, 100, 100 } },
    { { "Dropout", "%", 0, 100, 25 }, { "Packet", "ms", 2, 120, 20, Log }, { "Bits", "bit", 2, 16, 9 }, { "Jitter", "%", 0, 100, 30 }, { "Bandwidth", "Hz", 1000, 20000, 8000, Log }, { "Mix", "%", 0, 100, 100 } },
    { { "Chaos", "%", 0, 100, 50 }, { "Rate", "Hz", 0.05, 20, 1.5, Log }, { "Depth", "%", 0, 100, 50 }, { "Colour", "%", 0, 100, 50 }, { "Feedback", "%", 0, 90, 30 }, { "Mix", "%", 0, 100, 60 } },
    { { "Drive", "dB", 0, 48, 15 }, { "Order", "", 2, 9, 3 }, { "Feedback", "%", 0, 90, 20 }, { "Symmetry", "%", -100, 100, 0 }, { "Tone", "Hz", 500, 20000, 8000, Log }, { "Mix", "%", 0, 100, 70 } },
};
#undef SMFX_DIVS
} // namespace

double ParamDesc::toReal(double t) const {
    t = clamp01(t);
    if (curve == Curve::Log) return min * std::pow(max / min, t);
    const double v = min + (max - min) * t;
    return curve == Curve::Choice ? std::round(v) : v;
}
double ParamDesc::toNorm(double v) const {
    v = std::clamp(v, min, max);
    return curve == Curve::Log ? std::log(v / min) / std::log(max / min) : (v - min) / (max - min);
}
std::string ParamDesc::text(double t) const {
    const double v = toReal(t);
    if (curve == Curve::Choice) {
        std::string_view s(choices);
        for (int i = int(v - min); i > 0; --i) s.remove_prefix(std::min(s.size(), s.find('|') + 1));
        return std::string(s.substr(0, s.find('|')));
    }
    char b[48];
    std::snprintf(b, sizeof b, std::abs(v) >= 100 ? "%.0f %s" : std::abs(v) >= 10 ? "%.1f %s" : "%.2f %s", v, unit);
    return b;
}

const EngineDesc& engineDesc(int e) { return kDescs[size_t(std::clamp(e, 0, kEngines - 1))]; }
std::span<const ParamDesc> paramDescs(int e, int a) {
    if (e == Experimental) return kExp[std::clamp(a, 0, 5)];
    return kParams[std::clamp(e, 0, kEngines - 1)];
}
int paramIndex(int e, int a, std::string_view name) {
    const auto d = paramDescs(e, a);
    for (size_t i = 0; i < d.size(); ++i) if (name == d[i].name) return int(i);
    return -1;
}

double divisionBeats(int i) {
    static constexpr double b[kDivisions] = { 0, 4, 8.0 / 3, 3, 2, 4.0 / 3, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.375, 0.25, 1.0 / 6, 0.1875, 0.125, 1.0 / 12, 0.09375, 0.0625, 1.0 / 24, 6 };
    return b[std::clamp(i, 0, kDivisions - 1)];
}

int effectLatency(int e, int a, double sr) {
    if (e == Distortion || (e == Experimental && a == 5)) return Oversampler4::kLatency;
    return e == Spectral ? Stft::sizeFor(sr) : 0;
}
} // namespace smfx
