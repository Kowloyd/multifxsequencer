// Deterministic pattern generator and undo history. Message thread only.
#pragma once
#include "Project.h"
#include <deque>

namespace smfx {

enum RandomTarget : uint32_t {
    RndEffects = 1, RndAlgorithms = 2, RndParameters = 4, RndRouting = 8, RndStepOrder = 16, RndRepeater = 32,
    RndProbability = 64, RndIntensity = 128, RndStates = 256, RndAll = 511
};

struct RandomSettings {
    float amount = 0.6f;                                  // 0: nothing changes, 1: everything eligible changes
    uint64_t seed = 1;
    uint32_t targets = RndAll;
    uint32_t engines = 0xffff;                            // which engines may be picked
    float minimum[kEngines][kMaxParams], maximum[kEngines][kMaxParams]; // normalised limits
    RandomSettings();                                     // starts with musically safe limits
};

// stepMask selects the steps; locked steps, slots and parameters are never touched.
void randomizePattern(Pattern&, const RandomSettings&, uint32_t targets, uint32_t stepMask = 0xffff);

template <class T> class UndoHistory {
public:
    explicit UndoHistory(size_t depth = 40) : depth_(depth) {}
    void push(const T& before) { undo_.push_back(before); if (undo_.size() > depth_) undo_.pop_front(); redo_.clear(); }
    bool undo(T& now) { return move(undo_, redo_, now); }
    bool redo(T& now) { return move(redo_, undo_, now); }
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
private:
    static bool move(std::deque<T>& from, std::deque<T>& to, T& now) { if (from.empty()) return false; to.push_back(now); now = from.back(); from.pop_back(); return true; }
    size_t depth_; std::deque<T> undo_, redo_;
};
} // namespace smfx
