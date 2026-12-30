// Look and feel plus small controls shared by all panels.
#pragma once
#include "PluginProcessor.h"

namespace ui {
using juce::Colour; using juce::String;
const Colour bg { 0xff14161b }, panel { 0xff1d2027 }, raised { 0xff272b34 }, line { 0xff343946 }, text { 0xffe3e6ec }, dim { 0xff949cab }, accent { 0xff5fd0c5 };
inline juce::Font font(float h, bool bold = false) { return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain)); }
inline Colour engineColour(int e) { return e < 0 ? dim : Colour(smfx::engineDesc(e).colour); }

struct Theme final : juce::LookAndFeel_V4 {
    Theme() {
        setColour(juce::ResizableWindow::backgroundColourId, bg);
        setColour(juce::ComboBox::backgroundColourId, raised); setColour(juce::ComboBox::outlineColourId, line); setColour(juce::ComboBox::textColourId, text); setColour(juce::ComboBox::arrowColourId, dim);
        setColour(juce::TextButton::buttonColourId, raised); setColour(juce::TextButton::buttonOnColourId, accent); setColour(juce::TextButton::textColourOffId, text); setColour(juce::TextButton::textColourOnId, bg);
        setColour(juce::PopupMenu::backgroundColourId, panel); setColour(juce::PopupMenu::textColourId, text); setColour(juce::PopupMenu::highlightedBackgroundColourId, accent); setColour(juce::PopupMenu::highlightedTextColourId, bg); setColour(juce::PopupMenu::headerTextColourId, dim);
        setColour(juce::TextEditor::backgroundColourId, raised); setColour(juce::TextEditor::outlineColourId, line); setColour(juce::TextEditor::textColourId, text); setColour(juce::TextEditor::focusedOutlineColourId, accent);
        setColour(juce::Label::textColourId, text); setColour(juce::ListBox::backgroundColourId, raised); setColour(juce::ListBox::textColourId, text);
        setColour(juce::Slider::textBoxTextColourId, text); setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack); setColour(juce::Slider::trackColourId, accent); setColour(juce::Slider::backgroundColourId, line); setColour(juce::Slider::thumbColourId, text); setColour(juce::Slider::rotarySliderFillColourId, accent);
        setColour(juce::ScrollBar::thumbColourId, line.brighter(0.3f)); setColour(juce::TooltipWindow::backgroundColourId, panel); setColour(juce::TooltipWindow::textColourId, text); setColour(juce::TooltipWindow::outlineColourId, line);
        setColour(juce::AlertWindow::backgroundColourId, panel); setColour(juce::AlertWindow::textColourId, text); setColour(juce::AlertWindow::outlineColourId, line);
    }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return font(12.5f); }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return font(12.5f); }
    juce::Font getPopupMenuFont() override { return font(14); }
    void positionComboBoxText(juce::ComboBox& b, juce::Label& l) override { l.setBounds(4, 1, b.getWidth() - 20, b.getHeight() - 2); l.setFont(font(12.5f)); }
    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) override {
        const auto r = juce::Rectangle<int>(w, h).toFloat().reduced(0.5f); g.setColour(raised); g.fillRoundedRectangle(r, 4); g.setColour(b.hasKeyboardFocus(true) ? accent : line); g.drawRoundedRectangle(r, 4, 1);
        juce::Path p; const float x = float(w) - 13, y = float(h) * 0.5f; p.addTriangle(x, y - 2, x + 7, y - 2, x + 3.5f, y + 3); g.setColour(dim); g.fillPath(p);
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override {
        const auto r = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(4); const float d = std::min(r.getWidth(), r.getHeight()), rad = d / 2, a = a0 + pos * (a1 - a0); const auto c = r.getCentre();
        juce::Path back, arc; const float zero = s.getProperties()["bipolar"] ? 0.5f * (a0 + a1) : a0;
        back.addCentredArc(c.x, c.y, rad - 2, rad - 2, 0, a0, a1, true); g.setColour(line); g.strokePath(back, { 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        arc.addCentredArc(c.x, c.y, rad - 2, rad - 2, 0, std::min(zero, a), std::max(zero, a), true); g.setColour(s.isEnabled() ? s.findColour(juce::Slider::rotarySliderFillColourId) : dim); g.strokePath(arc, { 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        g.setColour(raised.brighter(s.isMouseOverOrDragging() ? 0.15f : 0.05f)); const float inset = d < 44 ? 8.0f : 12.0f; g.fillEllipse(juce::Rectangle<float>(d - inset, d - inset).withCentre(c));
        g.setColour(text); const auto tip = c.getPointOnCircumference(rad - inset * 0.66f, a), in = c.getPointOnCircumference(rad * 0.3f, a); g.drawLine({ in, tip }, 2);
    }
};

// Knob with a caption and value text. Edits go through callbacks so the document stays the only truth.
class Knob : public juce::Component, public juce::SettableTooltipClient {
public:
    Knob() { slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag); slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0); slider.setRange(0, 1); addAndMakeVisible(slider);
        slider.onDragStart = [this] { if (onStart) onStart(); dragging_ = true; }; slider.onDragEnd = [this] { dragging_ = false; };
        slider.onValueChange = [this] { if (!dragging_ && onStart) onStart(); if (onChange) onChange(slider.getValue()); repaint(); }; slider.addMouseListener(this, false); }
    void set(double v) { if (!dragging_) slider.setValue(v, juce::dontSendNotification); repaint(); }
    void colour(Colour c) { slider.setColour(juce::Slider::rotarySliderFillColourId, c); }
    void resized() override { auto r = getLocalBounds(); r.removeFromTop(14); r.removeFromBottom(14); slider.setBounds(r); }
    void paint(juce::Graphics& g) override {
        g.setFont(font(11.5f)); g.setColour(locked ? accent : dim); g.drawFittedText((locked ? String(juce::CharPointer_UTF8("\xe2\x97\x86 ")) : String()) + name, getLocalBounds().removeFromTop(14), juce::Justification::centred, 1, 0.75f);
        g.setColour(text); g.setFont(font(11.5f)); g.drawFittedText(format ? format(slider.getValue()) : slider.getTextFromValue(slider.getValue()), getLocalBounds().removeFromBottom(14), juce::Justification::centred, 1, 0.75f);
    }
    void mouseDown(const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onMenu) onMenu(); }
    juce::Slider slider; String name; bool locked = false;
    std::function<void()> onStart, onMenu; std::function<void(double)> onChange; std::function<String(double)> format;
private: bool dragging_ = false;
};

// Knob bound to a host parameter, with MIDI learn on right click.
class HostKnob final : public Knob, private juce::Timer {
public:
    HostKnob(SmfxProcessor& p, const String& id, const String& caption) : proc_(p), id_(id), param_(*p.params.getParameter(id)) {
        name = caption; format = [this](double v) { return param_.getText(float(v), 8) + (param_.getLabel().isEmpty() ? "" : " " + param_.getLabel()); };
        slider.setDoubleClickReturnValue(true, double(param_.getDefaultValue()));
        slider.onDragStart = [this] { held_ = true; param_.beginChangeGesture(); }; slider.onDragEnd = [this] { held_ = false; param_.endChangeGesture(); };
        slider.onValueChange = [this] { if (!held_) param_.beginChangeGesture(); param_.setValueNotifyingHost(float(slider.getValue())); if (!held_) param_.endChangeGesture(); repaint(); };
        onMenu = [this] { juce::PopupMenu m; const int cc = proc_.learnedCC(id_); m.addItem("MIDI learn (move a controller)", [this] { proc_.learn(id_); }); if (cc >= 0) m.addItem("Forget CC " + String(cc), [this] { proc_.unlearn(id_); }); m.showMenuAsync({}); };
        set(double(param_.getValue())); startTimerHz(20);
    }
private:
    void timerCallback() override { if (!held_ && std::abs(slider.getValue() - double(param_.getValue())) > 1e-5) set(double(param_.getValue())); const bool l = proc_.learning() == id_ || proc_.learnedCC(id_) >= 0; if (l != locked) { locked = l; repaint(); } }
    SmfxProcessor& proc_; String id_; juce::RangedAudioParameter& param_; bool held_ = false;
};

struct Toggle final : juce::TextButton { Toggle(const String& t, const String& tip = {}) : juce::TextButton(t) { setClickingTogglesState(true); setTooltip(tip); } };
struct Push final : juce::TextButton { Push(const String& t, const String& tip = {}) : juce::TextButton(t) { setTooltip(tip); } };

inline void drawPanel(juce::Graphics& g, juce::Rectangle<int> r, const String& title = {}) {
    g.setColour(panel); g.fillRoundedRectangle(r.toFloat(), 6);
    if (title.isNotEmpty()) { g.setColour(dim); g.setFont(font(12, true)); g.drawText(title, r.reduced(10, 6).removeFromTop(16), juce::Justification::centredLeft); }
}
inline juce::StringArray divisionNames(bool off) { juce::StringArray a; const auto& d = smfx::paramDescs(smfx::Delay, 0)[1]; for (int i = off ? 0 : 1; i < smfx::kDivisions; ++i) a.add(smfx::ParamDesc(d).text(d.toNorm(i))); return a; }

// What the user is editing; shared by all panels.
struct Selection { int step = 0; uint32_t steps = 1; int slot = 0; };

struct Page : juce::Component { // common base: refresh() pulls everything from the document
    Page(SmfxProcessor& p, Selection& s) : proc(p), sel(s) {}
    virtual void refresh() = 0;
    const smfx::Step& step() const { return proc.pattern().steps[sel.step]; }
    void editStep(const std::function<void(smfx::Step&)>& f, bool undo = true) { proc.edit([&](smfx::Document& d) { f(proc.pattern(d).steps[sel.step]); }, undo); }
    SmfxProcessor& proc; Selection& sel;
};
} // namespace ui
