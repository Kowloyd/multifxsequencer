#include "Panels.h"

using namespace smfx;
namespace ui {
namespace {
String pct(double v) { return String(juce::roundToInt(v * 100)) + " %"; }
void fill(juce::ComboBox& b, const juce::StringArray& a) { b.clear(juce::dontSendNotification); b.addItemList(a, 1); }
}

// ---------------------------------------------------------------- Effect panel
EffectPanel::EffectPanel(SmfxProcessor& p, Selection& s, std::function<void()> c) : Page(p, s), changed_(std::move(c)) {
    for (int i = 0; i < kSlots; ++i) { auto* b = tabs_.add(new juce::TextButton()); b->setRadioGroupId(77); b->setClickingTogglesState(true); addAndMakeVisible(b); b->onClick = [this, i] { if (sel.slot != i) { sel.slot = i; changed_(); } }; }
    for (auto* x : std::initializer_list<juce::Component*> { &algo_, &preset_, &save_, &remove_, &lock_, &mute_, &gain_, &pan_ }) addAndMakeVisible(x);
    algo_.setTooltip("Algorithm"); preset_.setTooltip("Effect presets for this algorithm"); preset_.setTextWhenNothingSelected("Effect preset");
    algo_.onChange = [this] { const int a = algo_.getSelectedItemIndex(); if (a >= 0) editSlot([&](Slot& f) { if (f.engine == Experimental) { const Slot o = f; f = makeSlot(f.engine, a); f.gain = o.gain; f.pan = o.pan; } else f.algorithm = a; }); };
    preset_.onChange = [this] { const int i = preset_.getSelectedItemIndex(); EffectPreset e; if (i >= 0 && size_t(i) < entries_.size() && proc.library.load(entries_[size_t(i)], e)) editSlot([&](Slot& f) { std::copy(std::begin(e.slot.params), std::end(e.slot.params), f.params); }); };
    remove_.onClick = [this] { editStep([&](Step& st) { clearSlot(st, sel.slot); }); }; lock_.onClick = [this] { editSlot([&](Slot& f) { f.locked = lock_.getToggleState(); }); }; mute_.onClick = [this] { editSlot([&](Slot& f) { f.mute = mute_.getToggleState(); }); };
    save_.onClick = [this] {
        auto* w = new juce::AlertWindow("Save effect preset", "Name:", juce::MessageBoxIconType::NoIcon); w->addTextEditor("n", "My " + String(engineDesc(step().slots[sel.slot].engine).name)); w->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey)); w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        w->enterModalState(true, juce::ModalCallbackFunction::create([this, w, safe = juce::Component::SafePointer<EffectPanel>(this)](int r) { if (r && safe) { EffectPreset e; e.name = w->getTextEditorContents("n").toStdString(); e.slot = step().slots[sel.slot]; if (!proc.library.save(e, false)) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Not saved", "A preset with this name already exists. Choose another name."); shownCount_ = 0; refresh(); } }), true);
    };
    for (int i = 0; i < kMaxParams; ++i) { auto& k = knobs_[i]; addChildComponent(k); k.onStart = [this] { proc.snapshot(); }; k.onChange = [this, i](double v) { editSlot([&](Slot& f) { f.params[i] = float(v); }, false); }; k.onMenu = [this, i] { paramMenu(i); }; }
    gain_.name = "Level"; pan_.name = "Pan"; gain_.slider.setRange(0, 2); gain_.slider.setDoubleClickReturnValue(true, 1); pan_.slider.setRange(-1, 1); pan_.slider.setDoubleClickReturnValue(true, 0); pan_.slider.getProperties().set("bipolar", true);
    gain_.format = [](double v) { return v < 0.001 ? String("-inf") : String(gainToDb(v), 1) + " dB"; }; pan_.format = [](double v) { return std::abs(v) < 0.01 ? String("C") : (v < 0 ? "L " : "R ") + String(juce::roundToInt(std::abs(v) * 100)); };
    gain_.onStart = pan_.onStart = [this] { proc.snapshot(); }; gain_.onChange = [this](double v) { editSlot([&](Slot& f) { f.gain = float(v); }, false); }; pan_.onChange = [this](double v) { editSlot([&](Slot& f) { f.pan = float(v); }, false); };
}
void EffectPanel::editSlot(const std::function<void(Slot&)>& f, bool undo) { editStep([&](Step& s) { if (s.slots[sel.slot].engine >= 0) f(s.slots[sel.slot]); }, undo); }
void EffectPanel::paramMenu(int i) {
    const Slot f = step().slots[sel.slot]; if (f.engine < 0) return; const auto& d = paramDescs(f.engine, f.algorithm)[size_t(i)]; juce::PopupMenu m, mod, range; const int e = f.engine;
    m.addSectionHeader(d.name); m.addItem("Reset", [this, i, v = float(d.toNorm(d.def))] { editSlot([&](Slot& s) { s.params[i] = v; }); });
    m.addItem("Lock against randomisation", true, f.paramLocks >> i & 1, [this, i] { editSlot([&](Slot& s) { s.paramLocks = uint16_t(s.paramLocks ^ (1 << i)); }); });
    const auto& r = proc.doc().random; range.addItem("Use current value as minimum (" + String(d.text(double(r.minimum[e][i]))) + ")", [this, e, i, v = f.params[i]] { proc.edit([&](Document& x) { x.random.minimum[e][i] = v; }); });
    range.addItem("Use current value as maximum (" + String(d.text(double(r.maximum[e][i]))) + ")", [this, e, i, v = f.params[i]] { proc.edit([&](Document& x) { x.random.maximum[e][i] = v; }); }); range.addItem("Full range", [this, e, i] { proc.edit([&](Document& x) { x.random.minimum[e][i] = 0; x.random.maximum[e][i] = 1; }); }); m.addSubMenu("Random range", range);
    static const char* names[] = { "", "LFO 1", "LFO 2", "Envelope follower", "Step intensity", "Random per step", "MIDI CC 1", "Velocity", "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8" };
    for (int s = 1; s <= int(ModSource::Macro8); ++s) mod.addItem(names[s], [this, s, e, i] { proc.edit([&](Document& x) { for (auto& row : x.project.mod) if (row.source == ModSource::None) { row = ModRow(); row.source = ModSource(s); row.engine = e; row.param = i; row.depth = 0.3f; row.bipolar = s <= 2; break; } }); });
    m.addSubMenu("Modulate with", mod); m.showMenuAsync({});
}
void EffectPanel::refresh() {
    const Step& st = step(); const Slot& f = st.slots[sel.slot]; const bool has = f.engine >= 0;
    for (int i = 0; i < kSlots; ++i) { const int e = st.slots[i].engine; tabs_[i]->setButtonText(String::charToString(juce::juce_wchar('A' + i)) + "  " + (e < 0 ? "empty" : engineDesc(e).name)); tabs_[i]->setToggleState(i == sel.slot, juce::dontSendNotification); tabs_[i]->setColour(juce::TextButton::buttonOnColourId, e < 0 ? dim : engineColour(e)); }
    for (auto* x : std::initializer_list<juce::Component*> { &algo_, &preset_, &save_, &remove_, &lock_, &mute_, &gain_, &pan_ }) x->setVisible(has);
    const size_t lib = proc.library.search(PresetLibrary::Kind::Effect, {}, "User").size() + 1;
    if (has && (shownEngine_ != f.engine || shownAlgo_ != f.algorithm || shownCount_ != lib)) {
        juce::StringArray a; for (auto* n : engineDesc(f.engine).algorithms) a.add(n); fill(algo_, a);
        entries_ = proc.library.search(PresetLibrary::Kind::Effect, {}, {}, false, f.engine, f.algorithm); a.clear(); for (auto& e : entries_) a.add(String::fromUTF8(e.name.c_str())); fill(preset_, a); shownCount_ = lib;
    }
    shownEngine_ = f.engine; shownAlgo_ = f.algorithm;
    const auto d = has ? paramDescs(f.engine, f.algorithm) : std::span<const ParamDesc>();
    for (int i = 0; i < kMaxParams; ++i) { auto& k = knobs_[i]; const bool on = size_t(i) < d.size(); k.setVisible(on); if (!on) continue; const ParamDesc* pd = &d[size_t(i)];
        k.name = pd->name; k.format = [pd](double v) { return String(pd->text(v)); }; k.colour(engineColour(f.engine)); k.locked = f.paramLocks >> i & 1; k.slider.getProperties().set("bipolar", pd->min < 0 && std::abs(pd->min + pd->max) < 1e-6);
        k.slider.setRange(0, 1, pd->curve == Curve::Choice ? 1.0 / (pd->max - pd->min) : 0); k.slider.setDoubleClickReturnValue(true, pd->toNorm(pd->def)); k.set(double(f.params[i])); }
    if (has) { algo_.setSelectedItemIndex(f.algorithm, juce::dontSendNotification); preset_.setSelectedItemIndex(-1, juce::dontSendNotification); for (size_t i = 0; i < entries_.size(); ++i) { EffectPreset e; if (entries_[i].factory && proc.library.load(entries_[i], e) && std::equal(std::begin(f.params), std::end(f.params), e.slot.params)) preset_.setSelectedItemIndex(int(i), juce::dontSendNotification); }
        lock_.setToggleState(f.locked, juce::dontSendNotification); mute_.setToggleState(f.mute, juce::dontSendNotification); gain_.set(double(f.gain)); pan_.set(double(f.pan)); }
    repaint();
}
void EffectPanel::resized() {
    auto r = getLocalBounds().reduced(10, 8); auto t = r.removeFromTop(26); const int w = t.getWidth() / kSlots; for (auto* b : tabs_) b->setBounds(t.removeFromLeft(w).reduced(2, 0));
    r.removeFromTop(8); auto c = r.removeFromTop(26); algo_.setBounds(c.removeFromLeft(158).reduced(2, 0)); preset_.setBounds(c.removeFromLeft(158).reduced(2, 0)); for (auto* b : std::initializer_list<juce::Component*> { &save_, &lock_, &mute_, &remove_ }) b->setBounds(c.removeFromLeft(62).reduced(2, 0));
    r.removeFromTop(8); auto side = r.removeFromRight(76); gain_.setBounds(side.removeFromTop(side.getHeight() / 2).reduced(2, 6)); pan_.setBounds(side.reduced(2, 6)); r.removeFromRight(10);
    const int cols = 6, cw = r.getWidth() / cols, ch = r.getHeight() / 2; for (int i = 0; i < kMaxParams; ++i) knobs_[i].setBounds(r.getX() + (i % cols) * cw, r.getY() + (i / cols) * ch, cw, ch - 4);
}
void EffectPanel::paint(juce::Graphics& g) {
    drawPanel(g, getLocalBounds());
    if (step().slots[sel.slot].engine < 0) { g.setColour(dim); g.setFont(font(14)); g.drawFittedText(step().state == StepState::Skip ? "This step is skipped." : "Nothing assigned here. Click an engine above, or drag one onto a step.", getLocalBounds().withTrimmedTop(40), juce::Justification::centred, 2); }
}

// ---------------------------------------------------------------- Step page
StepPage::StepPage(SmfxProcessor& p, Selection& s, SequencerView& seq) : Page(p, s) {
    for (auto* x : std::initializer_list<juce::Component*> { &state_, &prob_, &inten_, &ratchet_, &on_, &mute_, &solo_, &accent_, &lock_, &copy_, &paste_, &dup_, &clear_ }) addAndMakeVisible(x);
    fill(state_, { "Empty", "Active", "Skip" }); state_.onChange = [this] { const auto want = StepState(state_.getSelectedItemIndex()); editStep([&](Step& x) { if (want == StepState::Empty) for (auto& f : x.slots) f = Slot(); if (want == StepState::Active && !x.activeSlots()) assignEffect(x, 0, Filter, 0); x.state = want; }); };
    prob_.name = "Probability"; inten_.name = "Intensity"; ratchet_.name = "Ratchet"; prob_.format = inten_.format = [](double v) { return pct(v); }; ratchet_.slider.setRange(1, 8, 1); ratchet_.format = [](double v) { return String(int(v)) + " x"; };
    for (auto* k : { &prob_, &inten_ }) k->slider.setDoubleClickReturnValue(true, 1); ratchet_.slider.setDoubleClickReturnValue(true, 1);
    for (auto* k : { &prob_, &inten_, &ratchet_ }) k->onStart = [this] { proc.snapshot(); };
    prob_.onChange = [this](double v) { editStep([&](Step& x) { x.probability = float(v); }, false); }; inten_.onChange = [this](double v) { editStep([&](Step& x) { x.intensity = float(v); }, false); }; ratchet_.onChange = [this](double v) { editStep([&](Step& x) { x.ratchet = int(v); }, false); };
    on_.onClick = [this] { editStep([&](Step& x) { x.enabled = on_.getToggleState(); }); }; mute_.onClick = [this] { editStep([&](Step& x) { x.mute = mute_.getToggleState(); }); }; solo_.onClick = [this] { editStep([&](Step& x) { x.solo = solo_.getToggleState(); }); }; accent_.onClick = [this] { editStep([&](Step& x) { x.accent = accent_.getToggleState(); }); }; lock_.onClick = [this] { editStep([&](Step& x) { x.locked = lock_.getToggleState(); }); };
    copy_.onClick = [&seq] { seq.copy(); }; paste_.onClick = [&seq] { seq.paste(); }; dup_.onClick = [&seq] { seq.duplicate(); }; clear_.onClick = [&seq] { seq.clear(); };
}
void StepPage::refresh() { const Step& s = step(); state_.setSelectedItemIndex(int(s.state), juce::dontSendNotification); prob_.set(double(s.probability)); inten_.set(double(s.intensity)); ratchet_.set(s.ratchet); on_.setToggleState(s.enabled, juce::dontSendNotification); mute_.setToggleState(s.mute, juce::dontSendNotification); solo_.setToggleState(s.solo, juce::dontSendNotification); accent_.setToggleState(s.accent, juce::dontSendNotification); lock_.setToggleState(s.locked, juce::dontSendNotification); }
void StepPage::resized() {
    auto r = getLocalBounds().reduced(10); auto a = r.removeFromTop(26); state_.setBounds(a.removeFromLeft(110)); a.removeFromLeft(6); on_.setBounds(a.reduced(2, 0).removeFromLeft(90)); r.removeFromTop(10);
    auto k = r.removeFromTop(92); for (auto* x : { &prob_, &inten_, &ratchet_ }) x->setBounds(k.removeFromLeft(k.getWidth() > 0 ? getWidth() / 3 - 8 : 0)); r.removeFromTop(12);
    const auto row = [&r](std::initializer_list<juce::Component*> l) { auto q = r.removeFromTop(26); const int w = q.getWidth() / int(l.size()); for (auto* x : l) x->setBounds(q.removeFromLeft(w).reduced(2, 0)); r.removeFromTop(8); }; row({ &mute_, &solo_, &accent_, &lock_ }); row({ &copy_, &paste_, &dup_, &clear_ });
}

// ---------------------------------------------------------------- Routing page
RoutingPage::RoutingPage(SmfxProcessor& p, Selection& s) : Page(p, s) { addAndMakeVisible(mode_); fill(mode_, { "Serial", "Parallel", "Hybrid" }); mode_.onChange = [this] { editStep([&](Step& x) { x.routing = RoutingMode(mode_.getSelectedItemIndex()); }); }; }
void RoutingPage::refresh() { mode_.setSelectedItemIndex(int(step().routing), juce::dontSendNotification); repaint(); }
void RoutingPage::resized() { mode_.setBounds(10, 10, 130, 26); }
juce::Rectangle<int> RoutingPage::cell(int a, int b) const { const int w = 46, h = 21; return { 62 + b * (w + 3), 142 + a * (h + 3), w, h }; }
bool RoutingPage::hit(juce::Point<int> p, int& a, int& b) const { for (a = 0; a <= kSlots; ++a) for (b = 0; b <= kSlots; ++b) if (cell(a, b).contains(p)) return true; a = b = -1; return false; }
void RoutingPage::paint(juce::Graphics& g) {
    const Step& s = step(); const Graph gr = resolveGraph(s, 48000); const String n[] = { "In", "A", "B", "C", "D", "Out" }; const Colour orange { 0xffffa04d };
    // signal flow: nodes on a line, forward paths above, feedback below
    const auto node = [&](int i) { return juce::Point<float>(26.0f + float(i) * float(getWidth() - 52) / 5.0f, 84.0f); };
    for (int a = 0; a <= kSlots; ++a) for (int b = 0; b <= kSlots; ++b) if (gr.conn[a][b] > 0) {
        const bool back = a > b; const auto p = node(a), q = node(b + 1); juce::Path path; path.startNewSubPath(p); const float dist = std::abs(q.x - p.x) / 70.0f, bend = back ? 14 + 8 * dist : dist < 1.2f ? 0.0f : -(9 + 9 * dist);
        if (a == b + 1) path.addEllipse(p.x - 12, p.y, 24, 24); else path.quadraticTo((p.x + q.x) / 2, p.y + 2 * bend, q.x, q.y); g.setColour((back ? orange : accent).withAlpha(0.3f + 0.7f * gr.conn[a][b])); g.strokePath(path, juce::PathStrokeType(1.0f + 1.8f * gr.conn[a][b])); }
    for (int i = 0; i < 6; ++i) { const int e = i >= 1 && i <= kSlots ? s.slots[i - 1].engine : -1; const auto r = juce::Rectangle<float>(38, 22).withCentre(node(i)); g.setColour(e >= 0 ? engineColour(e) : raised); g.fillRoundedRectangle(r, 4); g.setColour(e >= 0 ? bg : dim); g.setFont(font(12, true)); g.drawText(e >= 0 ? String(engineDesc(e).tag) : n[i], r, juce::Justification::centred); }
    g.setFont(font(11.5f)); const bool ed = s.routing == RoutingMode::Hybrid;
    for (int b = 0; b <= kSlots; ++b) { g.setColour(dim); g.drawText(n[b + 1], cell(0, b).translated(0, -17).withHeight(16), juce::Justification::centred); g.drawText(n[b] + " to", juce::Rectangle<int>(10, cell(b, 0).getY(), 46, 21), juce::Justification::centredRight); }
    for (int a = 0; a <= kSlots; ++a) for (int b = 0; b <= kSlots; ++b) { const auto r = cell(a, b).toFloat(); const float v = gr.conn[a][b]; const Colour c = a > b ? orange : accent; g.setColour(raised); g.fillRoundedRectangle(r, 3); g.setColour(c.withAlpha(ed ? 0.75f : 0.4f)); g.fillRoundedRectangle(r.withWidth(r.getWidth() * v), 3); g.setColour(a > b ? c.withAlpha(0.5f) : line); g.drawRoundedRectangle(r, 3, 1); if (v > 0) { g.setColour(text); g.drawText(String(juce::roundToInt(v * 100)), r, juce::Justification::centred); } }
    if (!ed) { g.setColour(dim); g.drawFittedText("Choose Hybrid to edit the matrix", { 150, 10, getWidth() - 160, 26 }, juce::Justification::centredLeft, 1); }
}
void RoutingPage::mouseDown(const juce::MouseEvent& e) { if (step().routing == RoutingMode::Hybrid && hit(e.getPosition(), a_, b_)) { start_ = step().conn[a_][b_]; proc.snapshot(); } else a_ = -1; }
void RoutingPage::mouseDrag(const juce::MouseEvent& e) { if (a_ >= 0 && e.mouseWasDraggedSinceMouseDown()) editStep([&](Step& s) { s.conn[a_][b_] = juce::jlimit(0.0f, 1.0f, start_ + float(e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 100.0f); }, false); }
void RoutingPage::mouseDoubleClick(const juce::MouseEvent& e) { int a, b; if (step().routing == RoutingMode::Hybrid && hit(e.getPosition(), a, b)) editStep([&](Step& s) { s.conn[a][b] = s.conn[a][b] > 0 ? 0.0f : a > b ? 0.4f : 1.0f; }); }

// ---------------------------------------------------------------- Random page
RandomPage::RandomPage(SmfxProcessor& p, Selection& s) : Page(p, s) {
    static const char* names[] = { "Effects", "Algorithms", "Parameters", "Routing", "Order", "Repeater", "Probability", "Intensity", "Empty / Skip" };
    for (int i = 0; i < 9; ++i) { auto* t = targets_.add(new Toggle(names[i])); addAndMakeVisible(t); t->onClick = [this, i, t] { proc.edit([&](Document& d) { d.random.targets = (d.random.targets & ~(1u << i)) | (t->getToggleState() ? 1u << i : 0); }); }; }
    for (auto* x : std::initializer_list<juce::Component*> { &amount_, &seed_, &newSeed_, &all_, &selected_, &params_, &effects_, &order_, &undo_ }) addAndMakeVisible(x);
    amount_.name = "Amount"; amount_.format = [](double v) { return pct(v); }; amount_.onStart = [this] { proc.snapshot(); }; amount_.onChange = [this](double v) { proc.edit([&](Document& d) { d.random.amount = float(v); }, false); };
    seed_.setInputRestrictions(9, "0123456789"); seed_.setTooltip("Seed: the same seed and settings always give the same result"); newSeed_.setToggleState(true, juce::dontSendNotification);
    const auto commit = [this] { const auto v = uint64_t(seed_.getText().getLargeIntValue()); if (v != proc.doc().random.seed) proc.edit([&](Document& d) { d.random.seed = v; }); }; seed_.onReturnKey = commit; seed_.onFocusLost = commit;
    all_.onClick = [this] { run(proc.doc().random.targets, 0xffff); }; selected_.onClick = [this] { run(proc.doc().random.targets & ~uint32_t(RndStepOrder), sel.steps); }; params_.onClick = [this] { run(RndParameters, 0xffff); }; effects_.onClick = [this] { run(RndEffects | RndAlgorithms | RndParameters, 0xffff); }; order_.onClick = [this] { run(RndStepOrder, 0xffff); }; undo_.onClick = [this] { proc.undo(); };
}
void RandomPage::run(uint32_t t, uint32_t steps) { proc.edit([&](Document& d) { if (newSeed_.getToggleState()) d.random.seed = uint64_t(juce::Random::getSystemRandom().nextInt(999999999)); randomizePattern(proc.pattern(d), d.random, t, steps); }); }
void RandomPage::refresh() { const auto& r = proc.doc().random; amount_.set(double(r.amount)); if (!seed_.hasKeyboardFocus(true)) seed_.setText(String(juce::int64(r.seed)), false); for (int i = 0; i < 9; ++i) targets_[i]->setToggleState(r.targets >> i & 1, juce::dontSendNotification); undo_.setEnabled(proc.canUndo()); }
void RandomPage::resized() {
    auto r = getLocalBounds().reduced(10); auto t = r.removeFromTop(84); amount_.setBounds(t.removeFromLeft(90)); t.removeFromLeft(10); seed_.setBounds(t.removeFromTop(26)); t.removeFromTop(8); newSeed_.setBounds(t.removeFromTop(26)); r.removeFromTop(8);
    for (int i = 0; i < 9; ++i) targets_[i]->setBounds(r.getX() + (i % 3) * r.getWidth() / 3 + 2, r.getY() + (i / 3) * 29, r.getWidth() / 3 - 4, 25); r.removeFromTop(95);
    const auto row = [&r](std::initializer_list<juce::Component*> l) { auto q = r.removeFromTop(28); const int w = q.getWidth() / int(l.size()); for (auto* x : l) x->setBounds(q.removeFromLeft(w).reduced(2, 0)); r.removeFromTop(6); }; row({ &all_, &selected_, &undo_ }); row({ &params_, &effects_, &order_ });
}

// ---------------------------------------------------------------- Modulation page
ModPage::ModPage(SmfxProcessor& p, Selection& s) : Page(p, s) {
    for (int i = 1; i <= kMacros; ++i) addAndMakeVisible(macros_.add(new HostKnob(p, "macro" + String(i), "M" + String(i))));
    for (int i = 0; i < 2; ++i) {
        addAndMakeVisible(lfoSync_[i]); addAndMakeVisible(lfoHz_[i]); addAndMakeVisible(lfoShape_[i]); fill(lfoSync_[i], divisionNames(true)); lfoSync_[i].setTooltip("LFO " + String(i + 1) + " rate; Off uses the Hz knob"); lfoHz_[i].name = "LFO" + String(i + 1) + " Hz"; lfoShape_[i].name = "Shape"; lfoHz_[i].slider.setRange(0.01, 40); lfoHz_[i].slider.setSkewFactorFromMidPoint(1); lfoHz_[i].format = [](double v) { return String(v, 2); }; lfoShape_[i].format = [](double v) { return v < 0.25 ? "sine" : v < 0.75 ? "tri" : "square"; };
        lfoSync_[i].onChange = [this, i] { proc.edit([&](Document& d) { d.project.lfo[i].sync = lfoSync_[i].getSelectedItemIndex(); }); }; lfoHz_[i].onStart = lfoShape_[i].onStart = [this] { proc.snapshot(); }; lfoHz_[i].onChange = [this, i](double v) { proc.edit([&](Document& d) { d.project.lfo[i].hz = float(v); }, false); }; lfoShape_[i].onChange = [this, i](double v) { proc.edit([&](Document& d) { d.project.lfo[i].shape = float(v); }, false); };
    }
    juce::StringArray src { "Off", "LFO 1", "LFO 2", "Envelope", "Intensity", "Random", "MIDI CC", "Velocity" }, st { "All" }; for (int i = 1; i <= kMacros; ++i) src.add("Macro " + String(i)); for (int i = 1; i <= kSteps; ++i) st.add(String(i));
    for (int r = 0; r < kModRows; ++r) {
        auto* w = rows_.add(new Row()); list_.addAndMakeVisible(w); for (auto* x : std::initializer_list<juce::Component*> { &w->source, &w->dest, &w->step, &w->depth, &w->uni }) w->addAndMakeVisible(x); fill(w->source, src); fill(w->step, st); w->step.setTooltip("Step this row acts on"); w->depth.setSliderStyle(juce::Slider::LinearBar); w->depth.setRange(-1, 1, 0.01); w->depth.setTooltip("Modulation depth");
        w->source.onChange = [this, r, w] { const int s1 = w->source.getSelectedItemIndex(); proc.edit([&](Document& d) { d.project.mod[r].source = ModSource(s1); if (d.project.mod[r].depth == 0) d.project.mod[r].depth = 0.3f; });
            if (s1 == int(ModSource::MidiCC)) { auto* a = new juce::AlertWindow("MIDI CC", "Controller number (0-127):", juce::MessageBoxIconType::NoIcon); a->addTextEditor("n", String(proc.doc().project.mod[r].cc)); a->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey)); a->enterModalState(true, juce::ModalCallbackFunction::create([this, r, a, safe = juce::Component::SafePointer<ModPage>(this)](int) { if (safe) proc.edit([&](Document& d) { d.project.mod[r].cc = a->getTextEditorContents("n").getIntValue(); }); }), true); } };
        w->step.onChange = [this, r, w] { proc.edit([&](Document& d) { d.project.mod[r].step = w->step.getSelectedItemIndex() - 1; }); }; w->depth.onDragStart = [this] { proc.snapshot(); }; w->depth.onValueChange = [this, r, w] { proc.edit([&](Document& d) { d.project.mod[r].depth = float(w->depth.getValue()); }, false); }; w->uni.onClick = [this, r, w] { proc.edit([&](Document& d) { d.project.mod[r].bipolar = w->uni.getToggleState(); }); };
        // destination: one entry per engine parameter, grouped by engine
        auto* root = w->dest.getRootMenu(); for (int e = 0; e < kEngines; ++e) { juce::PopupMenu sub; const auto ps = paramDescs(e, 0); for (size_t k = 0; k < ps.size(); ++k) sub.addItem(1 + e * 16 + int(k), e == Experimental ? "Parameter " + String(int(k) + 1) : String(engineDesc(e).tag) + " " + ps[k].name); root->addSubMenu(engineDesc(e).name, sub); }
        w->dest.onChange = [this, r, w] { const int id = w->dest.getSelectedId() - 1; if (id >= 0) proc.edit([&](Document& d) { d.project.mod[r].engine = id / 16; d.project.mod[r].param = id % 16; }); };
    }
    view_.setViewedComponent(&list_, false); view_.setScrollBarsShown(true, false); addAndMakeVisible(view_);
}
void ModPage::refresh() {
    const auto& p = proc.doc().project; for (int i = 0; i < 2; ++i) { lfoSync_[i].setSelectedItemIndex(p.lfo[i].sync, juce::dontSendNotification); lfoHz_[i].set(double(p.lfo[i].hz)); lfoShape_[i].set(double(p.lfo[i].shape)); lfoHz_[i].setEnabled(p.lfo[i].sync == 0); }
    for (int r = 0; r < kModRows; ++r) { const auto& m = p.mod[r]; auto& w = *rows_[r]; w.source.setSelectedItemIndex(int(m.source), juce::dontSendNotification); w.dest.setSelectedId(1 + m.engine * 16 + m.param, juce::dontSendNotification); w.step.setSelectedItemIndex(m.step + 1, juce::dontSendNotification); w.depth.setValue(double(m.depth), juce::dontSendNotification); w.uni.setToggleState(m.bipolar, juce::dontSendNotification); w.setAlpha(m.source == ModSource::None ? 0.5f : 1.0f); }
}
void ModPage::resized() {
    auto r = getLocalBounds().reduced(8); auto m = r.removeFromTop(66); const int w = m.getWidth() / kMacros; for (auto* k : macros_) k->setBounds(m.removeFromLeft(w)); r.removeFromTop(4);
    auto l = r.removeFromTop(66); for (int i = 0; i < 2; ++i) { auto h = l.removeFromLeft(i ? l.getWidth() : l.getWidth() / 2); lfoSync_[i].setBounds(h.removeFromLeft(70).withSizeKeepingCentre(66, 24)); lfoHz_[i].setBounds(h.removeFromLeft(h.getWidth() / 2)); lfoShape_[i].setBounds(h); }
    r.removeFromTop(4); view_.setBounds(r); list_.setSize(r.getWidth() - 10, kModRows * 27);
    for (int i = 0; i < kModRows; ++i) { auto& q = *rows_[i]; q.setBounds(0, i * 27, list_.getWidth(), 25); auto b = q.getLocalBounds(); q.source.setBounds(b.removeFromLeft(88).reduced(1, 0)); q.dest.setBounds(b.removeFromLeft(124).reduced(1, 0)); q.step.setBounds(b.removeFromLeft(52).reduced(1, 0)); q.uni.setBounds(b.removeFromRight(36).reduced(1, 0)); q.depth.setBounds(b.reduced(1, 0)); }
}

// ---------------------------------------------------------------- Preset page
PresetPage::PresetPage(SmfxProcessor& p, Selection& s) : Page(p, s) {
    for (auto* x : std::initializer_list<juce::Component*> { &kind_, &category_, &search_, &fav_, &list_, &load_, &save_, &saveAs_, &rename_, &delete_, &import_, &export_ }) addAndMakeVisible(x);
    fill(kind_, { "Patterns", "Effects", "Projects" }); kind_.setSelectedItemIndex(0, juce::dontSendNotification); kind_.onChange = [this] { category_.setSelectedItemIndex(0, juce::dontSendNotification); update(); }; category_.onChange = fav_.onClick = [this] { update(); }; search_.onTextChange = [this] { update(); }; search_.setTextToShowWhenEmpty("Search", dim); list_.setModel(this); list_.setRowHeight(22);
    load_.onClick = [this] { load(); }; save_.onClick = [this] { save(false); }; saveAs_.onClick = [this] { save(true); }; save_.setTooltip("Overwrite the last preset you loaded or saved");
    rename_.onClick = [this] { if (auto* e = current(); e && !e->factory) ask("Rename preset", e->name, [this, x = *e](String n) { if (!proc.library.rename(x, n.toStdString())) fail("That name is already in use."); update(); }); };
    delete_.onClick = [this] { if (auto* e = current(); e && !e->factory) juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon, "Delete preset", "Delete \"" + String::fromUTF8(e->name.c_str()) + "\"? This cannot be undone.", "Delete", "Cancel", this, juce::ModalCallbackFunction::create([this, x = *e, safe = juce::Component::SafePointer<PresetPage>(this)](int r) { if (r && safe) { proc.library.remove(x); update(); } })); };
    const auto path = [](const juce::File& f) { const std::string u = f.getFullPathName().toStdString(); return std::filesystem::path(std::u8string(u.begin(), u.end())); };
    import_.onClick = [this, path] { chooser_ = std::make_unique<juce::FileChooser>("Import preset", juce::File(), "*.smfxeffect;*.smfxpattern;*.smfxproject"); chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, path](const juce::FileChooser& c) { if (c.getResult() == juce::File()) return; if (!proc.library.importFile(path(c.getResult()))) fail("This is not a readable preset, or one with the same name already exists."); update(); }); };
    export_.onClick = [this, path] { auto* e = current(); if (!e) return; static const char* ext[] = { ".smfxeffect", ".smfxpattern", ".smfxproject" }; chooser_ = std::make_unique<juce::FileChooser>("Export preset", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(juce::File::createLegalFileName(String::fromUTF8(e->name.c_str())) + ext[int(e->kind)])); chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this, path, x = *e](const juce::FileChooser& c) { if (c.getResult() != juce::File() && !proc.library.exportFile(x, path(c.getResult()))) fail("The file could not be written."); }); };
}
const PresetLibrary::Entry* PresetPage::current() const { const int r = list_.getSelectedRow(); return r >= 0 && size_t(r) < items_.size() ? &items_[size_t(r)] : nullptr; }
void PresetPage::fail(const String& t) { juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Preset", t); }
void PresetPage::update() {
    const auto kind = std::array { PresetLibrary::Kind::Pattern, PresetLibrary::Kind::Effect, PresetLibrary::Kind::Project }[size_t(std::max(0, kind_.getSelectedItemIndex()))]; const String cat = category_.getSelectedItemIndex() > 0 ? category_.getText() : String();
    juce::StringArray c { "All categories" }; for (auto& x : proc.library.categories(kind)) c.add(String::fromUTF8(x.c_str())); fill(category_, c); category_.setSelectedItemIndex(std::max(0, c.indexOf(cat)), juce::dontSendNotification);
    const Slot& f = step().slots[sel.slot]; const int e = kind == PresetLibrary::Kind::Effect ? f.engine : -1; // effect presets follow the selected effect
    items_ = proc.library.search(kind, search_.getText().toStdString(), cat.toStdString(), fav_.getToggleState(), e); list_.updateContent(); list_.repaint();
}
void PresetPage::paintListBoxItem(int r, juce::Graphics& g, int w, int h, bool on) {
    if (size_t(r) >= items_.size()) return; const auto& e = items_[size_t(r)]; if (on) { g.setColour(accent.withAlpha(0.25f)); g.fillRect(0, 0, w, h); }
    g.setFont(font(15)); g.setColour(e.favourite ? Colour(0xffffc94d) : line.brighter(0.4f)); g.drawText(String(juce::CharPointer_UTF8("\xe2\x98\x85")), 4, 0, 18, h, juce::Justification::centred); g.setFont(font(13)); g.setColour(text); g.drawText(String::fromUTF8(e.name.c_str()), 26, 0, w - 170, h, juce::Justification::centredLeft);
    g.setColour(dim); g.setFont(font(11.5f)); g.drawText(e.kind == PresetLibrary::Kind::Effect ? String(engineDesc(e.engine).algorithms[size_t(e.algorithm)]) : String::fromUTF8(e.category.c_str()), w - 144, 0, 138, h, juce::Justification::centredRight);
}
void PresetPage::listBoxItemClicked(int r, const juce::MouseEvent& m) { if (m.x < 24 && size_t(r) < items_.size()) { proc.library.setFavourite(items_[size_t(r)], !items_[size_t(r)].favourite); update(); } }
void PresetPage::load() {
    const auto* e = current(); if (!e) return; if (!e->factory) lastName_ = String::fromUTF8(e->name.c_str());
    if (e->kind == PresetLibrary::Kind::Pattern) { PatternPreset p; if (proc.library.load(*e, p)) proc.edit([&](Document& d) { proc.pattern(d) = p.pattern; d.presetName = p.name; }); else fail("The preset could not be read."); }
    else if (e->kind == PresetLibrary::Kind::Effect) { EffectPreset p; if (proc.library.load(*e, p)) editStep([&](Step& s) { auto& f = s.slots[sel.slot]; if (f.engine == p.slot.engine || assignEffect(s, sel.slot, p.slot.engine, p.slot.algorithm)) { f.algorithm = p.slot.algorithm; std::copy(std::begin(p.slot.params), std::end(p.slot.params), f.params); } }); else fail("The preset could not be read."); }
    else { auto x = std::make_unique<Document>(); if (proc.library.load(*e, *x)) proc.edit([&](Document& d) { d = *x; }); else fail("The project could not be read."); }
}
void PresetPage::ask(const String& title, const String& initial, std::function<void(String)> done) {
    auto* w = new juce::AlertWindow(title, "Name:", juce::MessageBoxIconType::NoIcon); w->addTextEditor("n", initial); w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey)); w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(true, juce::ModalCallbackFunction::create([w, done = std::move(done), safe = juce::Component::SafePointer<PresetPage>(this)](int r) { const String n = w->getTextEditorContents("n").trim(); if (r && safe && n.isNotEmpty()) done(n); }), true);
}
void PresetPage::save(bool as) {
    const auto go = [this](String n, bool over) {
        const std::string name = n.toStdString(); bool ok = false; const int k = kind_.getSelectedItemIndex();
        if (k == 0) { PatternPreset p; p.name = name; p.pattern = proc.pattern(); smfx::setName(p.pattern, name); ok = proc.library.save(p, over); } else if (k == 1) { EffectPreset p; p.name = name; p.slot = step().slots[sel.slot]; ok = p.slot.engine >= 0 && proc.library.save(p, over); } else ok = proc.library.save(name, proc.doc(), over);
        if (ok) { lastName_ = n; proc.edit([&](Document& d) { if (kind_.getSelectedItemIndex() != 1) d.presetName = name; if (kind_.getSelectedItemIndex() == 0) smfx::setName(proc.pattern(d), name); }, false); } else fail("Not saved. A preset with this name exists, or no effect is selected."); update(); };
    if (as || lastName_.isEmpty()) ask("Save preset as", lastName_.isEmpty() ? String("My preset") : lastName_ + " 2", [go](String n) { go(n, false); }); else go(lastName_, true);
}
void PresetPage::resized() {
    auto r = getLocalBounds().reduced(10); auto a = r.removeFromTop(26); kind_.setBounds(a.removeFromLeft(100)); a.removeFromLeft(4); category_.setBounds(a.removeFromLeft(126)); a.removeFromLeft(4); fav_.setBounds(a); r.removeFromTop(6); search_.setBounds(r.removeFromTop(26)); r.removeFromTop(6);
    auto b2 = r.removeFromBottom(26); r.removeFromBottom(5); auto b1 = r.removeFromBottom(26); r.removeFromBottom(6); list_.setBounds(r);
    const auto row = [](juce::Rectangle<int> q, std::initializer_list<juce::Component*> l) { const int w = q.getWidth() / int(l.size()); for (auto* x : l) x->setBounds(q.removeFromLeft(w).reduced(2, 0)); }; row(b1, { &load_, &save_, &saveAs_, &rename_ }); row(b2, { &delete_, &import_, &export_ });
}
} // namespace ui
