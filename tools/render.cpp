// Offline renderer: smfx_render in.wav out.wav [--pattern N | --file preset.smfxpattern | --random SEED] [--bpm 120] [--list]
#include "smfx/Engine.h"
#include "smfx/Presets.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace smfx;

struct Wav { double sr = 48000; std::vector<double> l, r; };
static bool readWav(const char* path, Wav& w) {
    std::ifstream f(path, std::ios::binary); std::string d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() < 44 || d.compare(0, 4, "RIFF") || d.compare(8, 4, "WAVE")) return false;
    const auto u32 = [&](size_t p) { uint32_t v; std::memcpy(&v, d.data() + p, 4); return v; }; const auto u16 = [&](size_t p) { uint16_t v; std::memcpy(&v, d.data() + p, 2); return v; };
    int fmt = 0, ch = 0, bits = 0;
    for (size_t p = 12; p + 8 <= d.size();) {
        const size_t size = u32(p + 4), body = p + 8;
        if (!d.compare(p, 4, "fmt ") && size >= 16 && body + size <= d.size()) { fmt = u16(body); ch = u16(body + 2); w.sr = u32(body + 4); bits = u16(body + 14); if (fmt == 0xFFFE && size >= 26) fmt = u16(body + 24); }
        if (!d.compare(p, 4, "data") && ch > 0 && bits >= 16) {
            const size_t bytes = size_t(bits / 8), frames = std::min(size, d.size() - body) / (bytes * size_t(ch));
            const auto get = [&](size_t q) -> double { if (bits == 16) return int16_t(u16(q)) / 32768.0; if (bits == 24) return (int32_t(uint32_t(uint8_t(d[q])) << 8 | uint32_t(uint8_t(d[q + 1])) << 16 | uint32_t(uint8_t(d[q + 2])) << 24) >> 8) / 8388608.0; if (fmt == 3) { float v; std::memcpy(&v, d.data() + q, 4); return v; } return int32_t(u32(q)) / 2147483648.0; };
            for (size_t i = 0; i < frames; ++i) { const size_t q = body + i * bytes * size_t(ch); w.l.push_back(get(q)); w.r.push_back(ch > 1 ? get(q + bytes) : w.l.back()); }
            return bits <= 32;
        }
        p = body + size + (size & 1);
    }
    return false;
}
static bool writeWav(const char* path, const Wav& w) {
    std::ofstream f(path, std::ios::binary); const auto p32 = [&](uint32_t v) { f.write(reinterpret_cast<char*>(&v), 4); }; const auto p16 = [&](uint16_t v) { f.write(reinterpret_cast<char*>(&v), 2); };
    const uint32_t n = uint32_t(w.l.size() * 6); f << "RIFF"; p32(36 + n); f << "WAVEfmt "; p32(16); p16(1); p16(2); p32(uint32_t(w.sr)); p32(uint32_t(w.sr) * 6); p16(6); p16(24); f << "data"; p32(n);
    for (size_t i = 0; i < w.l.size(); ++i) for (double x : { w.l[i], w.r[i] }) { const int32_t v = int32_t(std::lround(std::clamp(x, -1.0, 1.0) * 8388607)); const char b[3] = { char(v & 255), char(v >> 8 & 255), char(v >> 16 & 255) }; f.write(b, 3); }
    return bool(f);
}

int main(int argc, char** argv) {
    int pattern = 0; double bpm = 120; const char* file = nullptr; bool random = false; uint64_t seed = 1; std::vector<const char*> io;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i]; const bool more = i + 1 < argc;
        if (a == "--list") { int n = 0; for (auto& p : factoryPatterns()) std::printf("%2d  %-22s %s\n", n++, p.name.c_str(), p.category.c_str()); return 0; }
        if (a == "--pattern" && more) pattern = std::atoi(argv[++i]); else if (a == "--bpm" && more) bpm = std::atof(argv[++i]); else if (a == "--file" && more) file = argv[++i];
        else if (a == "--random" && more) { random = true; seed = std::strtoull(argv[++i], nullptr, 10); } else io.push_back(argv[i]);
    }
    Wav in; if (io.size() != 2 || !readWav(io[0], in)) { std::fprintf(stderr, "usage: smfx_render in.wav out.wav [--pattern N] [--file preset.smfxpattern] [--random SEED] [--bpm BPM] | --list\n"); return 1; }
    auto project = std::make_unique<Project>(); Pattern& p = project->patterns[0];
    if (file) { std::ifstream f(file); std::stringstream s; s << f.rdbuf(); PatternPreset q; if (!loadPattern(s.str(), q)) { std::fprintf(stderr, "cannot read preset\n"); return 1; } p = q.pattern; }
    else if (random) { RandomSettings s; s.seed = seed; randomizePattern(p, s, RndAll); }
    else p = factoryPatterns()[size_t(std::clamp(pattern, 0, int(factoryPatterns().size()) - 1))].pattern;

    auto e = std::make_unique<Engine>(); e->publish(*project); e->prepare(in.sr); e->publish(*project);
    GlobalParams g; HostInfo h { true, true, bpm, 0 }; const size_t lat = size_t(e->latency()), len = in.l.size(), total = len + lat + size_t(2 * in.sr);
    in.l.resize(total); in.r.resize(total); Wav out; out.sr = in.sr; out.l.resize(total); out.r.resize(total);
    for (size_t i = 0; i < total; i += 512) { const int n = int(std::min<size_t>(512, total - i)); h.playing = i < len; e->process(&in.l[i], &in.r[i], nullptr, nullptr, &out.l[i], &out.r[i], n, g, h, nullptr, 0); h.ppq += n * bpm / 60 / in.sr; }
    out.l.erase(out.l.begin(), out.l.begin() + long(lat)); out.r.erase(out.r.begin(), out.r.begin() + long(lat)); // compensate latency like a host would
    return writeWav(io[1], out) ? 0 : 1;
}
