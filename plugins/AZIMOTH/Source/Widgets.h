#pragma once
// The pieces the window is built from: a knob with its name and value, a pill bound to a choice, a menu bound to a choice.
#include "Theme.h"
#include "PluginProcessor.h"

// a knob: name above, value below (the parameter's own text), drag up/down, double-click for the default, its colour from the section
// each material's muted tint (the 3D view's surfaces, the echogram's reflections)
inline juce::Colour materialColour (int m)
{
    static const juce::uint32 c[] = { 0xffd9826a, 0xffc9cdd2, 0xffd5e6f0, 0xffbfeaf5, 0xffe8e4da, 0xffd9a86c, 0xffe8e4da, 0xffc7a3d6, 0xffd07a85, 0xff9fc2aa, 0xffcfc2a6 };
    return juce::Colour (c[juce::jlimit (0, az::kMaterials - 1, m)]);
}

// a knob's slider: a double-click on its centre can be taken over (a big knob shows its value there: type a value)
class KnobSlider : public juce::Slider
{
public:
    std::function<bool (juce::Point<float>)> onDoubleClickAt;
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (onDoubleClickAt && onDoubleClickAt (e.position)) return; juce::Slider::mouseDoubleClick (e); }
};

class Knob : public juce::Component, private juce::Timer
{
public:
    Knob (AzimothProcessor& p, const char* id, const juce::String& name, juce::Colour accent, int knobSize = 64, bool pointer = true)
        : proc (p), paramId (id), title (name), size (knobSize)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour (juce::Slider::thumbColourId, accent);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.setMouseDragSensitivity (220);
        slider.setVelocityBasedMode (false);
        slider.getProperties().set ("pointer", pointer);
        addAndMakeVisible (slider);
        attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
        if (auto* prm = p.apvts.getParameter (id)) slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        slider.setPopupMenuEnabled (false);
        slider.onDoubleClickAt = [this] (juce::Point<float> p)
        {   // a big knob: its value is in the middle, so a double-click there types a value (outside it: back to default)
            if (! big || p.getDistanceFrom (slider.getLocalBounds().toFloat().getCentre()) > size * 0.28f) return false;
            startTyping(); return true;
        };
        startTimerHz (15);
    }
    // double-click the value: type one (units are optional: -16, 2.4 s, 350 ms, 1.2k, 40 %). Enter sets it, Esc or a click away leaves it
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (! big && e.position.y > getHeight() - 17) startTyping(); }
    void startTyping()
    {
        auto* prm = proc.apvts.getParameter (paramId);
        if (prm == nullptr) return;
        typing = std::make_unique<juce::TextEditor>();
        auto& ed = *typing;
        ed.setJustification (juce::Justification::centred);
        ed.setFont (theme::label (big ? 17.0f : (size > 50 ? 13.0f : 11.0f)));
        ed.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff101216));
        ed.setColour (juce::TextEditor::textColourId, theme::ink);
        ed.setColour (juce::TextEditor::outlineColourId, slider.findColour (juce::Slider::thumbColourId));
        ed.setColour (juce::TextEditor::focusedOutlineColourId, slider.findColour (juce::Slider::thumbColourId));
        ed.setSelectAllWhenFocused (true);
        repaint();
        ed.setText (prm->getCurrentValueAsText(), false);
        const auto r = big ? slider.getBounds().withSizeKeepingCentre (juce::jmax (64, size - 18), 26)
                           : getLocalBounds().removeFromBottom (17).withSizeKeepingCentre (juce::jmin (getWidth(), 84), 17);
        ed.setBounds (r);
        addAndMakeVisible (ed);
        ed.onReturnKey = [this] { commit (typing->getText()); endTyping(); };
        ed.onEscapeKey = [this] { endTyping(); };
        ed.onFocusLost = [this] { endTyping(); };
        ed.grabKeyboardFocus();
    }
    // the typed text as a value: the number in it, "k" for thousands, s / ms read against the knob's own unit
    static bool parseTyped (const juce::String& raw, const juce::String& unit, float& out)
    {
        auto t = raw.trim().toLowerCase().replace (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")), "-").replace (",", ".");
        if (t == "off" || t == "auto") { out = -1.0e9f; return true; }   // (the knob's lowest: OFF, or DECAY's AUTO)
        const auto num = t.initialSectionContainingOnly ("+-.0123456789");
        if (num.isEmpty() || num == "-" || num == "+" || num == ".") return false;
        double v = num.getDoubleValue();
        const auto rest = t.substring (num.length()).trim();
        if (rest.startsWith ("k")) v *= 1000.0;
        const auto u = unit.toLowerCase();
        if (u == "ms" && rest.startsWith ("s")) v *= 1000.0;
        if (u == "s" && rest.startsWith ("ms")) v /= 1000.0;
        out = (float) v; return true;
    }
    void commit (const juce::String& text)
    {
        auto* prm = proc.apvts.getParameter (paramId);
        float v = 0;
        if (prm == nullptr || ! parseTyped (text, prm->getLabel(), v)) return;
        const auto& range = prm->getNormalisableRange();
        v = juce::jlimit (range.start, range.end, v);
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture();
    }
    void endTyping()
    {
        if (typing == nullptr) return;
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<Knob> (this)] { if (sp != nullptr) { sp->typing.reset(); sp->repaint(); } });
    }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        if (big)
        {   // the big one: its name above in the section's colour, its value inside
            theme::caps (g, title, r.withHeight (16), juce::Justification::centred, 12.5f, slider.findColour (juce::Slider::thumbColourId), true, 0.2f);
            return;
        }
        const bool narrow = getWidth() < 80;                       // (tighter letters when the knobs sit close)
        theme::caps (g, title, r.withHeight (14), juce::Justification::centred, size > 50 ? (narrow ? 10.5f : 11.0f) : 10.0f, theme::dim, false, narrow ? 0.06f : size > 50 ? 0.16f : 0.1f);
        g.setFont (theme::label (size > 50 ? 13.0f : 11.0f)); g.setColour (theme::ink);
        g.drawText (valueText(), r.withTrimmedTop (r.getHeight() - 15), juce::Justification::centred, false);
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (! big || typing != nullptr) return;
        g.setFont (theme::label (19.0f)); g.setColour (theme::ink);
        g.drawText (valueText(), slider.getBounds().toFloat().withSizeKeepingCentre ((float) size, 24), juce::Justification::centred, false);
    }
    bool big = false;   // (set before the first layout)
    void setTitle (const juce::String& t) { if (t != title) { title = t; repaint(); } }
    const juce::String& getTitle() const { return title; }
    void setAccent (juce::Colour c) { slider.setColour (juce::Slider::thumbColourId, c); repaint(); slider.repaint(); }
    void resized() override
    {
        slider.setBounds (juce::Rectangle<int> (size, size).withCentre ({ getWidth() / 2, (big ? 20 : 15) + size / 2 + 2 }));
        slider.getProperties().set ("pointer", ! big && (bool) slider.getProperties().getWithDefault ("pointer", true));
    }
    static int heightFor (int knob) { return 15 + knob + 4 + 16; }
    int knobSize() const { return size; }
    void setKnobSize (int s) { if (s != size) { size = s; resized(); repaint(); } }
    KnobSlider slider;

private:
    std::unique_ptr<juce::TextEditor> typing;
    AzimothProcessor& proc; const char* paramId; juce::String title; int size; juce::String shown;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    juce::String valueText() const
    {
        auto* prm = proc.apvts.getParameter (paramId);
        auto t = prm->getCurrentValueAsText();
        const auto lbl = prm->getLabel();
        if (lbl.isNotEmpty() && lbl != "x" && lbl != "Hz" && t != "AUTO") t << (lbl == "%" ? " %" : lbl == "deg" ? juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")) : " " + lbl);
        if ((juce::String (paramId) == "mono" || juce::String (paramId) == "gate") && prm->getValue() <= 0.0001f) t = "OFF";
        if (juce::String (paramId) == "size")
        {   // the room it makes: 24 x 36 m
            const int m = (int) proc.param ("mode");
            if (az::roomless (m)) t = juce::String (proc.param ("size"), 2) + " x";
            else { double W, L, H; proc.roomDims (W, L, H); auto f = [] (double v) { return v < 10 ? juce::String (v, 1) : juce::String (juce::roundToInt (v)); };
                   t = f (W) + juce::String (juce::CharPointer_UTF8 (" \xc3\x97 ")) + f (L) + " m"; }
        }
        return t;
    }
    void timerCallback() override { const auto t = valueText(); if (t != shown) { shown = t; repaint(); } }
};

// a menu bound to a choice parameter
class ChoiceBox : public juce::ComboBox
{
public:
    ChoiceBox (AzimothProcessor& p, const char* id, float textSize = 12.0f)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (id))) addItemList (c->choices, 1);
        getProperties().set ("size", textSize);
        attach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, id, *this);
    }
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attach;
};

// a row of pills that pick one value of a choice parameter (the room's MODE, VINTAGE's ERA)
class PillRow : public juce::Component, private juce::Timer
{
public:
    PillRow (AzimothProcessor& p, const char* id, juce::Colour on = theme::amber, float textSize = 12.0f) : proc (p), paramId (id)
    {
        auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (id));
        for (int i = 0; i < c->choices.size(); ++i)
        {
            auto* b = pills.add (new juce::TextButton (c->choices[i]));
            b->setColour (juce::TextButton::buttonOnColourId, on);
            b->setColour (juce::TextButton::textColourOffId, theme::dim);
            b->getProperties().set ("size", textSize);
            b->onClick = [this, i] { set (i); };
            addAndMakeVisible (b);
        }
        startTimerHz (15); timerCallback();
    }
    void resized() override
    {
        const int n = pills.size(), gap = n > 9 ? 3 : 5; const float w = (getWidth() - gap * (n - 1)) / (float) n;
        for (int k = 0; k < n; ++k)
        {
            const int i = k < (int) order.size() ? order[(size_t) k] : k;
            pills[i]->setBounds ((int) std::round (k * (w + gap)), 0, (int) std::round (w), getHeight());
        }
    }
    // the order the pills are shown in (the parameter's values stay as they are)
    void setOrder (std::vector<int> o) { order = std::move (o); resized(); }
    void setTextSize (float s) { for (auto* b : pills) { b->getProperties().set ("size", s); b->repaint(); } }
    std::function<void (int)> onChange;
    void setTooltip (const juce::String& t) { for (auto* b : pills) b->setTooltip (t); }
private:
    AzimothProcessor& proc; const char* paramId; juce::OwnedArray<juce::TextButton> pills; int cur = -1; std::vector<int> order;
    void set (int i)
    {
        auto* prm = proc.apvts.getParameter (paramId);
        prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i)); prm->endChangeGesture();
    }
    void timerCallback() override
    {
        const int v = (int) proc.param (paramId);
        if (v == cur) return;
        cur = v;
        for (int i = 0; i < pills.size(); ++i) pills[i]->setToggleState (i == v, juce::dontSendNotification);
        if (onChange) onChange (v);
    }
};

// a plain pill button (A / B, HELP, OPEN EQ VIEW, CLOSE)
inline void stylePill (juce::TextButton& b, float size = 12.0f, juce::Colour text = theme::dim)
{
    b.setColour (juce::TextButton::buttonOnColourId, theme::amber);
    b.setColour (juce::TextButton::textColourOffId, text);
    b.getProperties().set ("size", size);
}

// a knob for ANOTHER linked track (picked on the stage or in the track list): it shows that track's value as its copy of
// AZIMOTH publishes it, and a turn asks that copy to change (it applies the change on its own, so its host sees it as usual)
// a small value you drag up / down (double-click: its default), drawn as "LABEL 2.0 m": the mic spacing and height
class DragValue : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    DragValue (AzimothProcessor& p, const char* id, const char* label, float step = 0.05f, const char* unitText = " m", int decimals = 1, float offAtOrBelow = -1e9f)
        : proc (p), paramId (id), name (label), unit (unitText), stepV (step), dec (decimals), offAt (offAtOrBelow)
    { startTimerHz (15); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (juce::Colour (0xff11151f)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (isEnabled() ? theme::line2 : theme::line2.withAlpha (0.4f)); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1);
        const float v = proc.param (paramId); const bool off = v <= offAt;
        theme::caps (g, name + "  " + (off ? juce::String ("OFF") : (unit == " dB" && v > 0 ? "+" : "") + juce::String (v, dec) + unit), r.reduced (8, 0), juce::Justification::centred, 9.5f,
                     ! isEnabled() || off ? theme::dim2 : theme::ink, false, 0.08f);
    }
    void mouseDown (const juce::MouseEvent&) override { if (auto* p = proc.apvts.getParameter (paramId)) { p->beginChangeGesture(); start = proc.param (paramId); } }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (paramId)))
        {
            const auto rg = p->getNormalisableRange();
            const float v = juce::jlimit (rg.start, rg.end, std::round ((start - e.getDistanceFromDragStartY() * stepV * (e.mods.isShiftDown() ? 0.2f : 1.0f)) / stepV) * stepV);
            p->setValueNotifyingHost (p->convertTo0to1 (v)); repaint();
        }
    }
    void mouseUp (const juce::MouseEvent&) override { if (auto* p = proc.apvts.getParameter (paramId)) p->endChangeGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override
    { if (auto* p = proc.apvts.getParameter (paramId)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); repaint(); } }
private:
    void timerCallback() override { const float v = proc.param (paramId); if (v != shown) { shown = v; repaint(); } }
    AzimothProcessor& proc; juce::String paramId, name, unit; float stepV; int dec; float offAt, start = 0, shown = -1;
};

class RemoteKnob : public juce::Component, private juce::Timer
{
public:
    enum What { Az, El, Dist, Send };
    RemoteKnob (What w, const juce::String& name, juce::Colour accent, int knobSize = 64) : what (w), title (name), size (knobSize)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour (juce::Slider::thumbColourId, accent);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.setMouseDragSensitivity (220);
        switch (w)
        {
            case Az: slider.setRange (-180, 180); slider.setDoubleClickReturnValue (true, 0); break;
            case El: slider.setRange (-90, 90); slider.setDoubleClickReturnValue (true, 0); break;
            case Dist: slider.setNormalisableRange ({ 0.5, 30, [] (double a, double b, double t) { return a * std::pow (b / a, t); },
                                                     [] (double a, double b, double v) { return std::log (v / a) / std::log (b / a); } });
                       slider.setDoubleClickReturnValue (true, 2.5); break;
            case Send: slider.setRange (-60, 6); slider.setDoubleClickReturnValue (true, 0); break;
        }
        slider.onValueChange = [this] { if (slot >= 0 && ! syncing) request ((float) slider.getValue()); };
        addAndMakeVisible (slider);
        startTimerHz (20);
    }
    void setSlot (int s) { slot = s; timerCallback(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        theme::caps (g, title, r.withHeight (14), juce::Justification::centred, 11.0f, theme::dim, false, 0.16f);
        const float v = (float) slider.getValue();
        juce::String t = what == Az ? juce::String (juce::roundToInt (v)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"))
                       : what == El ? juce::String (juce::roundToInt (v)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"))
                       : what == Dist ? juce::String (v, 1) + " m" : (v > 0 ? "+" : "") + juce::String (v, 1) + " dB";
        g.setFont (theme::label (13.0f)); g.setColour (theme::ink);
        g.drawText (t, r.withTrimmedTop (r.getHeight() - 15), juce::Justification::centred, false);
    }
    void resized() override { slider.setBounds (juce::Rectangle<int> (size, size).withCentre ({ getWidth() / 2, 15 + size / 2 + 2 })); }
private:
    What what; juce::String title; int size, slot = -1; bool syncing = false; float shown = -1e9f;
    juce::Slider slider;
    void request (float v)
    {
        auto& s = az::Board::get().slots[(size_t) slot];
        (what == Az ? s.reqAz : what == El ? s.reqEl : what == Dist ? s.reqDist : s.reqSend) = v;
        repaint();
    }
    void timerCallback() override
    {
        if (slot < 0 || slider.isMouseButtonDown()) return;
        auto& s = az::Board::get().slots[(size_t) slot];
        const float v = (what == Az ? s.az : what == El ? s.el : what == Dist ? s.dist : s.send).load();
        if (v == shown) return;
        shown = v; syncing = true; slider.setValue (v, juce::dontSendNotification); syncing = false; repaint();
    }
};
