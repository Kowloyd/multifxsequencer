#pragma once
#include "Widgets.h"

namespace ui {

// The sixteen steps plus the engine palette below them.
class SequencerView final : public Page, public juce::DragAndDropTarget, public juce::TooltipClient {
public:
    SequencerView(SmfxProcessor&, Selection&, std::function<void()> selectionChanged);
    void refresh() override { repaint(); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    bool isInterestedInDragSource(const SourceDetails&) override { return true; }
    void itemDragMove(const SourceDetails& d) override { hover_ = stepAt(d.localPosition); repaint(); }
    void itemDragExit(const SourceDetails&) override { hover_ = -1; repaint(); }
    void itemDropped(const SourceDetails&) override;
    void setPlayhead(int step) { if (step != play_) { play_ = step; repaint(); } }
    void copy(); void paste(); void clear(); void duplicate();
private:
    juce::Rectangle<int> cell(int) const; juce::Rectangle<int> tile(int) const;
    int stepAt(juce::Point<int>) const; int tileAt(juce::Point<int>) const;
    void menu(int step); void assign(int step, int engine, bool add);
    std::function<void()> changed_; int play_ = -1, hover_ = -1; std::unique_ptr<smfx::Step> clip_;
};

class EffectPanel final : public Page {
public:
    EffectPanel(SmfxProcessor&, Selection&, std::function<void()> selectionChanged);
    void refresh() override; void resized() override; void paint(juce::Graphics&) override;
private:
    void paramMenu(int); void editSlot(const std::function<void(smfx::Slot&)>&, bool undo = true);
    std::function<void()> changed_; juce::OwnedArray<juce::TextButton> tabs_; juce::ComboBox algo_, preset_; Push save_ { "Save" }, remove_ { "Remove" }; Toggle lock_ { "Lock", "Protect this effect from randomisation" }, mute_ { "Mute" };
    Knob knobs_[smfx::kMaxParams], gain_, pan_; std::vector<smfx::PresetLibrary::Entry> entries_; int shownEngine_ = -2, shownAlgo_ = -1; size_t shownCount_ = 0;
};

class StepPage final : public Page {
public:
    StepPage(SmfxProcessor&, Selection&, SequencerView&);
    void refresh() override; void resized() override;
private:
    juce::ComboBox state_; Knob prob_, inten_, ratchet_; Toggle on_ { "Enabled" }, mute_ { "Mute" }, solo_ { "Solo" }, accent_ { "Accent", "+2 dB on the processed signal" }, lock_ { "Lock", "Protect this step from randomisation" };
    Push copy_ { "Copy" }, paste_ { "Paste" }, dup_ { "Duplicate", "Copy to the next step" }, clear_ { "Clear" };
};

class RoutingPage final : public Page, public juce::TooltipClient {
public:
    RoutingPage(SmfxProcessor&, Selection&);
    void refresh() override; void resized() override; void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override; void mouseDrag(const juce::MouseEvent&) override;
    juce::String getTooltip() override { return "Hybrid mode: drag a cell to set the send level, double-click toggles it. Orange cells are feedback paths."; }
    void mouseDoubleClick(const juce::MouseEvent&) override;
private:
    juce::Rectangle<int> cell(int a, int b) const; bool hit(juce::Point<int>, int&, int&) const;
    juce::ComboBox mode_; int a_ = -1, b_ = -1; float start_ = 0;
};

class RandomPage final : public Page {
public:
    RandomPage(SmfxProcessor&, Selection&);
    void refresh() override; void resized() override;
private:
    void run(uint32_t targets, uint32_t steps);
    Knob amount_; juce::TextEditor seed_; Toggle newSeed_ { "New seed each time" }; juce::OwnedArray<Toggle> targets_; Push all_ { "Randomize All" }, selected_ { "Selected Steps" }, params_ { "Parameters" }, effects_ { "Effects" }, order_ { "Step Order" }, undo_ { "Undo" };
};

class ModPage final : public Page {
public:
    ModPage(SmfxProcessor&, Selection&);
    void refresh() override; void resized() override;
private:
    struct Row : juce::Component { juce::ComboBox source, dest, step; juce::Slider depth; Toggle uni { "+/-", "Bipolar modulation" }; };
    void destMenu(int row);
    juce::OwnedArray<HostKnob> macros_; juce::ComboBox lfoSync_[2]; Knob lfoHz_[2], lfoShape_[2]; juce::Viewport view_; juce::Component list_; juce::OwnedArray<Row> rows_;
};

class PresetPage final : public Page, private juce::ListBoxModel {
public:
    PresetPage(SmfxProcessor&, Selection&);
    void refresh() override {} void resized() override;
    void visibilityChanged() override { if (isVisible()) update(); }
private:
    void update(); int getNumRows() override { return int(items_.size()); } void paintListBoxItem(int, juce::Graphics&, int, int, bool) override; void listBoxItemDoubleClicked(int, const juce::MouseEvent&) override { load(); } void listBoxItemClicked(int, const juce::MouseEvent&) override;
    void load(); void save(bool as); void ask(const juce::String& title, const juce::String& initial, std::function<void(juce::String)>); const smfx::PresetLibrary::Entry* current() const; void fail(const juce::String&);
    juce::ComboBox kind_, category_; juce::TextEditor search_; Toggle fav_ { "Favourites" }; juce::ListBox list_; Push load_ { "Load" }, save_ { "Save" }, saveAs_ { "Save As" }, rename_ { "Rename" }, delete_ { "Delete" }, import_ { "Import" }, export_ { "Export" };
    std::vector<smfx::PresetLibrary::Entry> items_; std::unique_ptr<juce::FileChooser> chooser_; juce::String lastName_;
};
} // namespace ui
