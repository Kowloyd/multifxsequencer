#pragma once
#include "Panels.h"

class SmfxEditor final : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::ChangeListener, private juce::Timer {
public:
    explicit SmfxEditor(SmfxProcessor&);
    ~SmfxEditor() override;
    void paint(juce::Graphics& g) override { g.fillAll(ui::bg); }
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    void selectStep(int s) { sel_.step = s; sel_.steps = 1u << s; sel_.slot = 0; refresh(); }
    void showPage(int); // 0 Step, 1 Routing, 2 Random, 3 Modulation, 4 Presets
private:
    static constexpr int W = 1120, H = 700; // logical size; the content is scaled to the window
    struct Root final : juce::Component { SmfxEditor& e; explicit Root(SmfxEditor& x) : e(x) {} void paint(juce::Graphics& g) override { e.paintRoot(g); } };
    void paintRoot(juce::Graphics&); void layout(); void refresh(); void patternMenu();
    void changeListenerCallback(juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;

    SmfxProcessor& proc_; ui::Theme theme_; ui::Selection sel_; Root root_ { *this };
    ui::SequencerView seq_; ui::EffectPanel fx_; ui::StepPage step_; ui::RoutingPage routing_; ui::RandomPage random_; ui::ModPage mod_; ui::PresetPage presets_;
    ui::Page* pages_[5]; juce::OwnedArray<juce::TextButton> tabs_; int page_ = 0;
    ui::Toggle play_ { "Play", "Internal transport, used in the standalone app or with Clock set to Internal" }, ab_ { "A", "Switch between two complete versions" }; ui::Push copyAB_ { "Copy A/B", "Copy the current version to the other one" }, undo_ { "Undo" }, redo_ { "Redo" }, zoom_ { "Zoom" }, patternBtn_ { "Pattern..." };
    juce::ComboBox sync_, pattern_, rate_, dir_, skip_; juce::Slider bpm_; ui::Knob swing_, gate_, length_; ui::HostKnob in_, out_, mix_, tail_; ui::Toggle limit_ { "Limiter", "Soft ceiling just below 0 dBFS" };
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment; using BA = juce::AudioProcessorValueTreeState::ButtonAttachment; using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<SA> bpmA_; std::unique_ptr<BA> playA_, limitA_; std::unique_ptr<CA> syncA_;
    std::unique_ptr<smfx::Pattern> clip_; juce::TooltipWindow tips_ { this, 600 }; float cpu_ = 0, peak_[2] {};
};
