#include "smfx/Presets.h"
#include <cctype>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
namespace smfx {
namespace {
constexpr const char* kExt[3] = { ".smfxeffect", ".smfxpattern", ".smfxproject" };
std::string lower(std::string s) { for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }
bool readFile(const fs::path& p, std::string& out) {
    std::error_code ec; const auto size = fs::file_size(p, ec); if (ec || size > (4u << 20)) return false;
    std::ifstream f(p, std::ios::binary); if (!f) return false;
    std::ostringstream s; s << f.rdbuf(); out = s.str(); return true;
}
fs::path utf8Path(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string toUtf8(const fs::path& p) { const auto u = p.u8string(); return { u.begin(), u.end() }; }
} // namespace

PresetLibrary::PresetLibrary(fs::path folder) : folder_(std::move(folder)) {
    std::error_code ec; fs::create_directories(folder_, ec);
    std::ifstream f(folder_ / "favourites.txt"); std::string line; while (std::getline(f, line)) if (!line.empty()) favourites_.insert(line);
    rescan();
}
std::string PresetLibrary::key(const Entry& e) { return std::string(e.factory ? "F" : "U") + char('0' + int(e.kind)) + ":" + std::to_string(e.engine) + "." + std::to_string(e.algorithm) + ":" + e.name; }

void PresetLibrary::rescan() {
    entries_.clear(); int n = 0;
    for (auto& p : factoryEffects()) entries_.push_back({ Kind::Effect, p.name, p.category, true, false, p.slot.engine, p.slot.algorithm, n++, {} });
    n = 0; for (auto& p : factoryPatterns()) entries_.push_back({ Kind::Pattern, p.name, p.category, true, false, -1, 0, n++, {} });
    std::error_code ec;
    for (fs::directory_iterator it(folder_, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& f = it->path(); const std::string ext = toUtf8(f.extension()); std::string text;
        Entry e { Kind::Effect, toUtf8(f.stem()), "User", false, false, -1, 0, -1, f };
        if (ext == kExt[0]) { EffectPreset p; if (!readFile(f, text) || !loadEffect(text, p)) continue; e.category = p.category; e.engine = p.slot.engine; e.algorithm = p.slot.algorithm; }
        else if (ext == kExt[1]) { PatternPreset p; if (!readFile(f, text) || !loadPattern(text, p)) continue; e.kind = Kind::Pattern; e.category = p.category; }
        else if (ext == kExt[2]) e.kind = Kind::Project;
        else continue;
        entries_.push_back(e);
    }
    for (auto& e : entries_) e.favourite = favourites_.count(key(e)) > 0;
}
std::vector<PresetLibrary::Entry> PresetLibrary::search(Kind k, const std::string& text, const std::string& cat, bool fav, int engine, int algo) const {
    std::vector<Entry> r; const std::string q = lower(text);
    for (auto& e : entries_) {
        if (e.kind != k || (fav && !e.favourite) || (!cat.empty() && e.category != cat) || (engine >= 0 && e.engine != engine) || (algo >= 0 && e.algorithm != algo)) continue;
        std::string hay = e.name + " " + e.category; if (e.engine >= 0) hay += std::string(" ") + engineDesc(e.engine).name + " " + engineDesc(e.engine).algorithms[size_t(e.algorithm)];
        if (q.empty() || lower(hay).find(q) != std::string::npos) r.push_back(e);
    }
    return r;
}
std::vector<std::string> PresetLibrary::categories(Kind k) const { std::set<std::string> s; for (auto& e : entries_) if (e.kind == k) s.insert(e.category); return { s.begin(), s.end() }; }

fs::path PresetLibrary::pathFor(Kind k, const std::string& name) const {
    std::string s; for (char c : name) s += (static_cast<unsigned char>(c) < 32 || std::string("<>:\"/\\|?*").find(c) != std::string::npos) ? '_' : c;
    while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back(); // not allowed at the end of a Windows file name
    if (s.empty()) s = "Untitled";
    return folder_ / utf8Path(s + kExt[int(k)]);
}
bool PresetLibrary::write(const fs::path& p, const std::string& text, bool overwrite) {
    std::error_code ec; if (!overwrite && fs::exists(p, ec)) return false;
    fs::path tmp = p; tmp += ".tmp"; // write first, then swap, so a crash never leaves half a preset
    { std::ofstream f(tmp, std::ios::binary); f << text; if (!f) return false; }
    fs::rename(tmp, p, ec); if (ec) { fs::remove(tmp, ec); return false; }
    rescan(); return true;
}
bool PresetLibrary::save(const EffectPreset& p, bool o) { return write(pathFor(Kind::Effect, p.name), saveEffect(p), o); }
bool PresetLibrary::save(const PatternPreset& p, bool o) { return write(pathFor(Kind::Pattern, p.name), savePattern(p), o); }
bool PresetLibrary::save(const std::string& n, const Document& d, bool o) { Document c = d; c.presetName = n; return write(pathFor(Kind::Project, n), saveDocument(c), o); }

bool PresetLibrary::load(const Entry& e, EffectPreset& p) const { if (e.kind != Kind::Effect) return false; if (e.factory) { p = factoryEffects()[size_t(e.factoryIndex)]; return true; } std::string t; return readFile(e.file, t) && loadEffect(t, p); }
bool PresetLibrary::load(const Entry& e, PatternPreset& p) const { if (e.kind != Kind::Pattern) return false; if (e.factory) { p = factoryPatterns()[size_t(e.factoryIndex)]; return true; } std::string t; return readFile(e.file, t) && loadPattern(t, p); }
bool PresetLibrary::load(const Entry& e, Document& d) const { std::string t; return e.kind == Kind::Project && readFile(e.file, t) && loadDocument(t, d); }

bool PresetLibrary::rename(const Entry& e, const std::string& name) {
    if (e.factory || name.empty()) return false;
    const fs::path to = pathFor(e.kind, name); std::error_code ec; if (fs::exists(to, ec)) return false;
    bool ok = false;
    if (e.kind == Kind::Effect) { EffectPreset p; if (load(e, p)) { p.name = name; ok = save(p, false); } }
    else if (e.kind == Kind::Pattern) { PatternPreset p; if (load(e, p)) { p.name = name; setName(p.pattern, name); ok = save(p, false); } }
    else { auto d = std::make_unique<Document>(); if (load(e, *d)) ok = save(name, *d, false); }
    if (ok) { fs::remove(e.file, ec); rescan(); }
    return ok;
}
bool PresetLibrary::remove(const Entry& e) { if (e.factory) return false; std::error_code ec; const bool ok = fs::remove(e.file, ec); rescan(); return ok; }
bool PresetLibrary::importFile(const fs::path& f) {
    std::string t; if (!readFile(f, t)) return false;
    EffectPreset e; if (loadEffect(t, e)) return save(e, false);
    PatternPreset p; if (loadPattern(t, p)) return save(p, false);
    auto d = std::make_unique<Document>(); return loadDocument(t, *d) && save(toUtf8(f.stem()), *d, false);
}
bool PresetLibrary::exportFile(const Entry& e, const fs::path& to) const {
    std::string t;
    if (e.kind == Kind::Effect) { EffectPreset p; if (!load(e, p)) return false; t = saveEffect(p); }
    else if (e.kind == Kind::Pattern) { PatternPreset p; if (!load(e, p)) return false; t = savePattern(p); }
    else if (!readFile(e.file, t)) return false;
    std::ofstream o(to, std::ios::binary); o << t; return bool(o);
}
void PresetLibrary::setFavourite(const Entry& e, bool on) {
    if (on) favourites_.insert(key(e)); else favourites_.erase(key(e));
    std::ofstream f(folder_ / "favourites.txt", std::ios::binary); for (auto& k : favourites_) f << k << '\n';
    for (auto& x : entries_) if (key(x) == key(e)) x.favourite = on;
}
} // namespace smfx
