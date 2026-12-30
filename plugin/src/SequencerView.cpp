#include "Panels.h"

using namespace smfx;
namespace ui {

SequencerView::SequencerView(SmfxProcessor& p, Selection& s, std::function<void()> c) : Page(p, s), changed_(std::move(c)) {}

juce::Rectangle<int> SequencerView::cell(int i) const { const int w = getWidth(); const int x0 = i * w / kSteps, x1 = (i + 1) * w / kSteps; return { x0 + 2, 0, x1 - x0 - 4, getHeight() - 42 }; }
juce::Rectangle<int> SequencerView::tile(int i) const { return cell(i).withY(getHeight() - 34).withHeight(34); }
int SequencerView::stepAt(juce::Point<int> p) const { for (int i = 0; i < kSteps; ++i) if (cell(i).contains(p)) return i; return -1; }
int SequencerView::tileAt(juce::Point<int> p) const { for (int i = 0; i < kEngines; ++i) if (tile(i).contains(p)) return i; return -1; }

void SequencerView::paint(juce::Graphics& g) {
    const Pattern& pat = proc.pattern(); bool solo = false; for (int i = 0; i < pat.length; ++i) solo |= pat.steps[i].solo;
    for (int i = 0; i < kSteps; ++i) {
        const Step& s = pat.steps[i]; auto r = cell(i); const bool inside = i < pat.length, audible = inside && s.enabled && !s.mute && (!solo || s.solo);
        const float alpha = audible ? 1.0f : 0.38f;
        g.setColour(i == play_ ? raised.brighter(0.22f) : (i / 4) % 2 ? panel.brighter(0.03f) : panel); g.fillRoundedRectangle(r.toFloat(), 5);
        if (hover_ == i) { g.setColour(accent.withAlpha(0.25f)); g.fillRoundedRectangle(r.toFloat(), 5); }
        auto top = r.reduced(6, 5).removeFromTop(16);
        g.setColour(i == play_ ? accent : text.withAlpha(alpha)); g.setFont(font(14, true)); g.drawText(String(i + 1), top, juce::Justification::centredLeft);
        String flags; if (s.accent) flags << "!"; if (s.solo) flags << "S"; if (s.mute) flags << "M"; if (s.locked) flags << "L";
        g.setFont(font(11, true)); g.setColour(accent); g.drawText(flags, top, juce::Justification::centredRight);
        auto body = r.reduced(5, 0).withTrimmedTop(26).withTrimmedBottom(26);
        if (s.state == StepState::Active) {
            const int n = std::max(1, s.activeSlots()), h = std::min(n == 1 ? 58 : 42, body.getHeight() / n);
            for (int k = 0; k < kSlots; ++k) if (const Slot& f = s.slots[k]; f.engine >= 0) {
                auto b = body.removeFromTop(h).withTrimmedBottom(3); const Colour c = engineColour(f.engine).withMultipliedAlpha(f.mute ? 0.3f : alpha * (0.45f + 0.55f * s.intensity));
                g.setColour(c); g.fillRoundedRectangle(b.toFloat(), 3); g.setColour(bg.withAlpha(0.95f)); g.setFont(font(13, true));
                const auto& d = engineDesc(f.engine);
                if (b.getHeight() >= 34) { g.drawText(d.tag, b.removeFromTop(17).withTrimmedLeft(4), juce::Justification::centredLeft); g.setFont(font(10.5f)); g.drawFittedText(d.algorithms[size_t(f.algorithm)], b.reduced(4, 0), juce::Justification::topLeft, 2, 0.8f); }
                else g.drawText(d.tag, b.withTrimmedLeft(4), juce::Justification::centredLeft);
            }
        } else if (s.state == StepState::Skip) { g.setColour(dim.withAlpha(alpha)); g.setFont(font(12)); const auto m = body.toFloat().getCentre(); g.drawArrow({ m.translated(-14, 0), m.translated(14, 0) }, 1.5f, 8, 8); g.drawText("skip", body.withTrimmedTop(body.getHeight() / 2 + 6).removeFromTop(16), juce::Justification::centred); }
        auto foot = r.reduced(6, 6).removeFromBottom(16);
        if (s.state == StepState::Active) {
            if (s.ratchet > 1) { g.setColour(text.withAlpha(alpha)); g.setFont(font(11, true)); g.drawText(String(juce::CharPointer_UTF8("\xc3\x97")) + String(s.ratchet), foot, juce::Justification::topRight); }
            if (s.probability < 0.999f) { g.setColour(text.withAlpha(alpha)); g.setFont(font(11)); g.drawText(String(juce::roundToInt(s.probability * 100)) + "%", foot, juce::Justification::topLeft); }
            const auto bar = foot.removeFromBottom(3).toFloat(); g.setColour(line); g.fillRect(bar); g.setColour(accent.withAlpha(alpha)); g.fillRect(bar.withWidth(bar.getWidth() * s.probability)); // probability bar
        }
        if (sel.steps >> i & 1) { g.setColour(i == sel.step ? text : text.withAlpha(0.5f)); g.drawRoundedRectangle(r.toFloat().reduced(0.75f), 5, i == sel.step ? 2.0f : 1.2f); }
        // engine palette
        auto t = tile(i); g.setColour(raised); g.fillRoundedRectangle(t.toFloat(), 4); g.setColour(engineColour(i)); g.fillRoundedRectangle(t.removeFromTop(4).toFloat(), 2); g.setColour(text); g.setFont(font(11)); g.drawFittedText(engineDesc(i).name, t.reduced(2, 0), juce::Justification::centred, 2, 0.8f);
    }
}
juce::String SequencerView::getTooltip() {
    const auto p = getMouseXYRelative(); if (const int t = tileAt(p); t >= 0) return String(engineDesc(t).name) + ": click to put it on the selected step, Shift-click to add it, or drag it onto any step";
    if (const int s = stepAt(p); s >= 0) { const Step& st = proc.pattern().steps[s]; String x = "Step " + String(s + 1); for (auto& f : st.slots) if (f.engine >= 0) x << "\n" << engineDesc(f.engine).name << ": " << engineDesc(f.engine).algorithms[size_t(f.algorithm)]; return x + "\nDrag to swap, Alt-drag to copy, right-click for more"; }
    return {};
}
void SequencerView::assign(int s, int e, bool add) {
    int slot = -1;
    proc.edit([&](Document& d) {
        Step& st = proc.pattern(d).steps[s];
        for (int i = 0; i < kSlots; ++i) if (st.slots[i].engine == e) { slot = i; if (st.state == StepState::Skip) st.state = StepState::Active; return; } // one instance of each engine per step
        if (add) { for (int i = 0; i < kSlots && slot < 0; ++i) if (st.slots[i].engine < 0) slot = i; if (slot < 0) slot = kSlots - 1; } else slot = s == sel.step ? sel.slot : 0;
        assignEffect(st, slot, e, 0);
    });
    sel.step = s; sel.steps = 1u << s; sel.slot = std::max(0, slot); changed_();
}
void SequencerView::mouseDown(const juce::MouseEvent& e) {
    if (const int s = stepAt(e.getPosition()); s >= 0) {
        if (e.mods.isPopupMenu()) { if (!(sel.steps >> s & 1)) { sel.step = s; sel.steps = 1u << s; changed_(); } menu(s); return; }
        if (e.mods.isShiftDown()) { sel.steps = 0; for (int i = std::min(s, sel.step); i <= std::max(s, sel.step); ++i) sel.steps |= 1u << i; }
        else if (e.mods.isCommandDown()) { sel.steps ^= 1u << s; if (!sel.steps) sel.steps = 1u << s; if (sel.steps >> s & 1) sel.step = s; }
        else { sel.step = s; sel.steps = 1u << s; const auto& st = proc.pattern().steps[s]; if (st.slots[sel.slot].engine < 0) { sel.slot = 0; for (int i = kSlots - 1; i >= 0; --i) if (st.slots[i].engine >= 0) sel.slot = i; } }
        changed_();
    }
}
void SequencerView::mouseDrag(const juce::MouseEvent& e) {
    if (e.getDistanceFromDragStart() < 6 || e.mods.isPopupMenu()) return;
    auto* dnd = juce::DragAndDropContainer::findParentDragContainerFor(this); if (!dnd || dnd->isDragAndDropActive()) return;
    if (const int t = tileAt(e.getMouseDownPosition()); t >= 0) dnd->startDragging("engine:" + String(t), this);
    else if (const int s = stepAt(e.getMouseDownPosition()); s >= 0) dnd->startDragging("step:" + String(s), this);
}
void SequencerView::mouseUp(const juce::MouseEvent& e) { if (e.mouseWasDraggedSinceMouseDown()) return; if (const int t = tileAt(e.getPosition()); t >= 0) assign(sel.step, t, e.mods.isShiftDown()); }
void SequencerView::mouseDoubleClick(const juce::MouseEvent& e) { if (const int s = stepAt(e.getPosition()); s >= 0) proc.edit([&](Document& d) { auto& st = proc.pattern(d).steps[s]; st.enabled = !st.enabled; }); }
void SequencerView::itemDropped(const SourceDetails& d) {
    hover_ = -1; const int to = stepAt(d.localPosition); const String what = d.description.toString(); const int n = what.fromFirstOccurrenceOf(":", false, false).getIntValue(); repaint(); if (to < 0) return;
    if (what.startsWith("engine:")) { assign(to, n, true); return; }
    if (n == to) return;
    const bool copyIt = juce::ModifierKeys::getCurrentModifiers().isAltDown();
    proc.edit([&](Document& doc) { auto& p = proc.pattern(doc); if (copyIt) p.steps[to] = p.steps[n]; else std::swap(p.steps[to], p.steps[n]); });
    sel.step = to; sel.steps = 1u << to; changed_();
}
void SequencerView::copy() { clip_ = std::make_unique<Step>(step()); }
void SequencerView::paste() { if (clip_) proc.edit([&](Document& d) { for (int i = 0; i < kSteps; ++i) if (sel.steps >> i & 1) proc.pattern(d).steps[i] = *clip_; }); }
void SequencerView::clear() { proc.edit([&](Document& d) { for (int i = 0; i < kSteps; ++i) if (sel.steps >> i & 1) proc.pattern(d).steps[i] = Step(); }); }
void SequencerView::duplicate() { const int to = (sel.step + 1) % kSteps; proc.edit([&](Document& d) { auto& p = proc.pattern(d); p.steps[to] = p.steps[sel.step]; }); sel.step = to; sel.steps = 1u << to; changed_(); }
void SequencerView::menu(int s) {
    const Step& st = proc.pattern().steps[s]; juce::PopupMenu m, add;
    const auto all = [this](std::function<void(Step&)> f) { return [this, f] { proc.edit([&](Document& d) { for (int i = 0; i < kSteps; ++i) if (sel.steps >> i & 1) f(proc.pattern(d).steps[i]); }); }; };
    for (int e = 0; e < kEngines; ++e) add.addItem(engineDesc(e).name, [this, s, e] { assign(s, e, true); });
    m.addSubMenu("Add effect", add); m.addSeparator();
    m.addItem("Copy", [this] { copy(); }); m.addItem("Paste", clip_ != nullptr, false, [this] { paste(); }); m.addItem("Duplicate to next", [this] { duplicate(); }); m.addItem("Clear", [this] { clear(); }); m.addSeparator();
    m.addItem("Skip", true, st.state == StepState::Skip, all([on = st.state != StepState::Skip](Step& x) { x.state = on ? StepState::Skip : x.activeSlots() ? StepState::Active : StepState::Empty; }));
    m.addItem("Enabled", true, st.enabled, all([on = !st.enabled](Step& x) { x.enabled = on; })); m.addItem("Mute", true, st.mute, all([on = !st.mute](Step& x) { x.mute = on; })); m.addItem("Solo", true, st.solo, all([on = !st.solo](Step& x) { x.solo = on; }));
    m.addItem("Accent", true, st.accent, all([on = !st.accent](Step& x) { x.accent = on; })); m.addItem("Lock", true, st.locked, all([on = !st.locked](Step& x) { x.locked = on; }));
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition());
}
} // namespace ui
