// Versioned, human-readable, locale-independent serialisation.
#pragma once
#include "Randomizer.h"
#include <string>

namespace smfx {

constexpr int kStateVersion = 1;

struct Document { // everything a DAW project has to restore, apart from host-automatable parameters
    Project project;
    RandomSettings random;
    std::string presetName = "Init";
};

struct EffectPreset { std::string name, category = "User"; Slot slot; };
struct PatternPreset { std::string name, category = "User"; Pattern pattern; };

std::string saveDocument(const Document&);
std::string saveEffect(const EffectPreset&);
std::string savePattern(const PatternPreset&);
// Loaders return false on foreign or corrupt data and leave the target untouched. Unknown lines
// and extra fields from newer versions are skipped; missing ones keep their defaults.
bool loadDocument(const std::string&, Document&);
bool loadEffect(const std::string&, EffectPreset&);
bool loadPattern(const std::string&, PatternPreset&);
} // namespace smfx
