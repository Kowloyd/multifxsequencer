#include "PluginEditor.h"

using namespace smfx;
using juce::String;

SmfxEditor::SmfxEditor(SmfxProcessor& p)
    : AudioProcessorEditor(p), proc_(p), seq_(p, sel_, [this] { refresh(); }), fx_(p, sel_, [this] { refresh(); }), step_(p, sel_, seq_), routing_(p, sel_), random_(p, sel_), mod_(p, sel_), presets_(p, sel_),
      pages_ { &step_, &routing_, &random_, &mod_, &presets_ }, in_(p, "in", "Input"), out_(p, "out", "Output"), mix_(p, "mix", "Mix"), tail_(p, "tail", "Tail") {
    setLookAndFeel(&theme_); juce::LookAndFeel::setDefaultLookAndFeel(&theme_); addAndMakeVisible(root_); setWantsKeyboardFocus(true);
    for (auto* c : std::initializer_list<juce::Component*> { &seq_, &fx_, &play_, &ab_, &copyAB_, &undo_, &redo_, &zoom_, &patternBtn_, &sync_, &pattern_, &rate_, &dir_, &skip_, &bpm_, &swing_, &gate_, &length_, &in_, &out_, &mix_, &tail_, &limit_ }) root_.addAndMakeVisible(c);
    static const char* names[] = { "Step", "Routing", "Random", "Mod", "Presets" };
    for (int i = 0; i < 5; ++i) { root_.addChildComponent(pages_[i]); auto* b = tabs_.add(new juce::TextButton(names[i])); b->setClickingTogglesState(true); b->setRadioGroupId(88); b->onClick = [this, i] { showPage(i); }; root_.addAndMakeVisible(b); }

    sync_.addItemList({ "Host", "Internal", "MIDI Clock" }, 1); sync_.setTooltip("Clock source"); bpm_.setSliderStyle(juce::Slider::LinearBar); bpm_.setTooltip("Internal tempo"); bpm_.setTextValueSuffix(" BPM");
    bpmA_ = std::make_unique<SA>(p.params, "bpm", bpm_); bpm_.setNumDecimalPlacesToDisplay(1); playA_ = std::make_unique<BA>(p.params, "play", play_); limitA_ = std::make_unique<BA>(p.params, "limit", limit_); syncA_ = std::make_unique<CA>(p.params, "sync", sync_);
    rate_.addItemList(ui::divisionNames(false), 1); rate_.setTooltip("Step length"); dir_.addItemList({ "Forward", "Reverse", "Ping-Pong", "Random" }, 1); dir_.setTooltip("Playback direction"); skip_.addItemList({ "Skip: jump", "Skip: hold", "Skip: repeat" }, 1); skip_.setTooltip("Jump removes skipped steps, Hold extends the previous step, Repeat plays the previous step again");
    pattern_.onChange = [this] { proc_.edit([&](Document& d) { d.project.current = pattern_.getSelectedItemIndex(); }); }; rate_.onChange = [this] { proc_.edit([&](Document& d) { d.project.rate = rate_.getSelectedItemIndex() + 1; }); }; dir_.onChange = [this] { proc_.edit([&](Document& d) { proc_.pattern(d).direction = Direction(dir_.getSelectedItemIndex()); }); }; skip_.onChange = [this] { proc_.edit([&](Document& d) { proc_.pattern(d).skipPolicy = SkipPolicy(skip_.getSelectedItemIndex()); }); };
    const auto pc = [](double v) { return String(juce::roundToInt(v * 100)) + " %"; }; swing_.name = "Swing"; gate_.name = "Gate"; length_.name = "Length"; swing_.format = gate_.format = pc; gate_.slider.setRange(0.05, 1); length_.slider.setRange(1, kSteps, 1); length_.format = [](double v) { return String(int(v)); };
    for (auto* k : { &swing_, &gate_, &length_ }) k->onStart = [this] { proc_.snapshot(); };
    swing_.onChange = [this](double v) { proc_.edit([&](Document& d) { d.project.swing = float(v); }, false); }; gate_.onChange = [this](double v) { proc_.edit([&](Document& d) { proc_.pattern(d).gate = float(v); }, false); }; length_.onChange = [this](double v) { proc_.edit([&](Document& d) { proc_.pattern(d).length = int(v); }, false); };
    ab_.setClickingTogglesState(false); ab_.onClick = [this] { proc_.switchAB(); }; copyAB_.onClick = [this] { proc_.copyAB(); }; undo_.onClick = [this] { proc_.undo(); }; redo_.onClick = [this] { proc_.redo(); }; patternBtn_.onClick = [this] { patternMenu(); };
    zoom_.onClick = [this] { juce::PopupMenu m; for (int z : { 75, 100, 125, 150, 200 }) m.addItem(String(z) + " %", [this, z] { setSize(W * z / 100, H * z / 100); }); m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(zoom_)); };

    layout(); showPage(0); refresh(); proc_.addChangeListener(this); startTimerHz(30);
    setResizable(true, true); getConstrainer()->setFixedAspectRatio(double(W) / H); setResizeLimits(W * 3 / 5, H * 3 / 5, W * 5 / 2, H * 5 / 2); setSize(W, H);
}
SmfxEditor::~SmfxEditor() { proc_.removeChangeListener(this); juce::LookAndFeel::setDefaultLookAndFeel(nullptr); setLookAndFeel(nullptr); }

void SmfxEditor::resized() { root_.setBounds(0, 0, W, H); root_.setTransform(juce::AffineTransform::scale(float(getWidth()) / float(W))); }
void SmfxEditor::showPage(int i) { page_ = i; for (int k = 0; k < 5; ++k) { pages_[k]->setVisible(k == i); tabs_[k]->setToggleState(k == i, juce::dontSendNotification); } pages_[i]->refresh(); }

void SmfxEditor::layout() {
    auto r = juce::Rectangle<int>(W, H).reduced(10); auto a = r.removeFromTop(30); a.removeFromLeft(200);
    play_.setBounds(a.removeFromLeft(60).reduced(2, 1)); bpm_.setBounds(a.removeFromLeft(100).reduced(2, 1)); sync_.setBounds(a.removeFromLeft(100).reduced(2, 1)); zoom_.setBounds(a.removeFromRight(56).reduced(2, 1)); a.removeFromRight(76);
    redo_.setBounds(a.removeFromRight(54).reduced(2, 1)); undo_.setBounds(a.removeFromRight(54).reduced(2, 1)); copyAB_.setBounds(a.removeFromRight(76).reduced(2, 1)); ab_.setBounds(a.removeFromRight(36).reduced(2, 1));
    r.removeFromTop(6); auto b = r.removeFromTop(66).reduced(8, 0); const auto box = [](juce::Rectangle<int> x) { return x.withSizeKeepingCentre(x.getWidth() - 6, 26); };
    pattern_.setBounds(box(b.removeFromLeft(210))); patternBtn_.setBounds(box(b.removeFromLeft(92))); b.removeFromLeft(14); rate_.setBounds(box(b.removeFromLeft(80))); dir_.setBounds(box(b.removeFromLeft(110))); skip_.setBounds(box(b.removeFromLeft(118))); b.removeFromLeft(10);
    for (auto* k : { &length_, &gate_, &swing_ }) k->setBounds(b.removeFromLeft(74));
    r.removeFromTop(8); seq_.setBounds(r.removeFromTop(256)); r.removeFromTop(10);
    fx_.setBounds(r.removeFromLeft(596)); r.removeFromLeft(8); auto m = r.removeFromRight(92); r.removeFromRight(8); auto t = r.removeFromTop(28); const int w = t.getWidth() / 5; for (auto* x : tabs_) x->setBounds(t.removeFromLeft(w).reduced(1, 1)); for (auto* x : pages_) x->setBounds(r);
    m.reduce(6, 8); limit_.setBounds(m.removeFromBottom(24)); m.removeFromBottom(18); const int h = m.getHeight() / 4; for (auto* k : { &in_, &mix_, &tail_, &out_ }) k->setBounds(m.removeFromTop(h));
}
void SmfxEditor::paintRoot(juce::Graphics& g) {
    g.fillAll(ui::bg); g.setColour(ui::text); g.setFont(ui::font(17, true)); g.drawText("Sequenced Multi-FX", 12, 10, 200, 30, juce::Justification::centredLeft);
    ui::drawPanel(g, { 10, 46, W - 20, 66 }); ui::drawPanel(g, pages_[0]->getBounds()); const auto fx = fx_.getBounds(); ui::drawPanel(g, { W - 102, fx.getY(), 92, fx.getHeight() });
    g.setColour(ui::dim); g.setFont(ui::font(12)); g.drawText("CPU " + String(cpu_ * 100, 1) + " %", W - 142, 10, 74, 30, juce::Justification::centred);
    const auto& p = proc_.doc().project; String chain = "Chain: "; if (p.chainLength == 0) chain << "off"; for (int i = 0; i < p.chainLength; ++i) chain << (i ? " > " : "") << p.chain[i] + 1; g.drawFittedText(chain, { 884, 50, 218, 58 }, juce::Justification::centredLeft, 2);
    for (int c = 0; c < 2; ++c) { juce::Rectangle<float> r(float(W - 96), float(fx.getBottom() - 46 + c * 7), 80, 4); g.setColour(ui::line); g.fillRect(r); const float db = juce::Decibels::gainToDecibels(peak_[c], -60.0f), v = juce::jlimit(0.0f, 1.0f, (db + 60) / 60); g.setColour(db > -1 ? juce::Colour(0xffff6b5b) : ui::accent); g.fillRect(r.withWidth(80 * v)); }
}
void SmfxEditor::refresh() {
    const auto& p = proc_.doc().project; const Pattern& t = proc_.pattern(); const auto n = juce::dontSendNotification;
    pattern_.clear(n); for (int i = 0; i < kPatterns; ++i) pattern_.addItem(String(i + 1) + "  " + String::fromUTF8(p.patterns[i].name), i + 1); pattern_.setSelectedItemIndex(p.current, n);
    rate_.setSelectedItemIndex(p.rate - 1, n); dir_.setSelectedItemIndex(int(t.direction), n); skip_.setSelectedItemIndex(int(t.skipPolicy), n); swing_.set(double(p.swing)); gate_.set(double(t.gate)); length_.set(t.length);
    ab_.setButtonText(proc_.isB() ? "B" : "A"); ab_.setToggleState(proc_.isB(), n); undo_.setEnabled(proc_.canUndo()); redo_.setEnabled(proc_.canRedo());
    seq_.refresh(); fx_.refresh(); pages_[page_]->refresh(); root_.repaint();
}
void SmfxEditor::timerCallback() {
    const auto& e = proc_.engine; const bool here = e.uiPattern.load() == proc_.doc().project.current; seq_.setPlayhead(here ? e.uiStep.load() : -1);
    const float c = float(proc_.load.getLoadAsProportion()); cpu_ += 0.1f * (c - cpu_); peak_[0] = e.uiPeakL.load(); peak_[1] = e.uiPeakR.load(); root_.repaint(W - 142, 10, 74, 30); root_.repaint(W - 102, fx_.getBottom() - 50, 92, 20);
}
void SmfxEditor::patternMenu() {
    juce::PopupMenu m, add; const auto& p = proc_.doc().project;
    m.addItem("Copy pattern", [this] { clip_ = std::make_unique<Pattern>(proc_.pattern()); }); m.addItem("Paste pattern", clip_ != nullptr, false, [this] { proc_.edit([&](Document& d) { proc_.pattern(d) = *clip_; }); }); m.addItem("Clear pattern", [this] { proc_.edit([&](Document& d) { proc_.pattern(d) = Pattern(); }); }); m.addSeparator();
    for (int i = 0; i < kPatterns; ++i) add.addItem(String(i + 1) + "  " + String::fromUTF8(p.patterns[i].name), [this, i] { proc_.edit([&](Document& d) { auto& q = d.project; if (q.chainLength < kPatterns) q.chain[q.chainLength++] = i; }); });
    m.addSubMenu("Add to chain", add, p.chainLength < kPatterns); m.addItem("Remove last from chain", p.chainLength > 0, false, [this] { proc_.edit([](Document& d) { --d.project.chainLength; }); }); m.addItem("Clear chain", p.chainLength > 0, false, [this] { proc_.edit([](Document& d) { d.project.chainLength = 0; }); });
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(patternBtn_));
}
bool SmfxEditor::keyPressed(const juce::KeyPress& k) {
    const auto cmd = juce::ModifierKeys::commandModifier, sh = juce::ModifierKeys::shiftModifier;
    if (k == juce::KeyPress('z', cmd, 0)) { proc_.undo(); return true; } if (k == juce::KeyPress('z', cmd | sh, 0)) { proc_.redo(); return true; }
    if (k == juce::KeyPress('c', cmd, 0)) { seq_.copy(); return true; } if (k == juce::KeyPress('v', cmd, 0)) { seq_.paste(); return true; } if (k == juce::KeyPress('d', cmd, 0)) { seq_.duplicate(); return true; } if (k == juce::KeyPress(juce::KeyPress::deleteKey) || k == juce::KeyPress(juce::KeyPress::backspaceKey)) { seq_.clear(); return true; }
    return false; // everything else, the space bar included, goes on to the host
}
