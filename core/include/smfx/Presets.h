// Factory content and the user preset library (plain text files in one folder).
#pragma once
#include "State.h"
#include <filesystem>
#include <set>

namespace smfx {

const std::vector<EffectPreset>& factoryEffects();                        // all engines, all algorithms
std::vector<const EffectPreset*> factoryEffects(int engine, int algorithm);
const std::vector<PatternPreset>& factoryPatterns();

class PresetLibrary { // message thread only
public:
    enum class Kind { Effect, Pattern, Project };
    struct Entry { Kind kind; std::string name, category; bool factory, favourite; int engine = -1, algorithm = 0; int factoryIndex = -1; std::filesystem::path file; };

    explicit PresetLibrary(std::filesystem::path folder);
    void rescan();
    std::vector<Entry> search(Kind, const std::string& text = {}, const std::string& category = {}, bool favouritesOnly = false, int engine = -1, int algorithm = -1) const;
    std::vector<std::string> categories(Kind) const;

    bool save(const EffectPreset&, bool overwrite);     // Save (overwrite) / Save As (fails if the name exists)
    bool save(const PatternPreset&, bool overwrite);
    bool save(const std::string& name, const Document&, bool overwrite);
    bool load(const Entry&, EffectPreset&) const;
    bool load(const Entry&, PatternPreset&) const;
    bool load(const Entry&, Document&) const;
    bool rename(const Entry&, const std::string& newName);
    bool remove(const Entry&);
    bool importFile(const std::filesystem::path&);
    bool exportFile(const Entry&, const std::filesystem::path&) const;
    void setFavourite(const Entry&, bool);
private:
    static std::string key(const Entry&);
    std::filesystem::path pathFor(Kind, const std::string& name) const;
    bool write(const std::filesystem::path&, const std::string&, bool overwrite);
    std::filesystem::path folder_; std::vector<Entry> entries_; std::set<std::string> favourites_;
};
} // namespace smfx
