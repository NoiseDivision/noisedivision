#pragma once
// a knob you drag slowly (the whole range takes ~500 px; Shift for 10x finer), reset (double-click) or type
// into (double-click the value under it). From MERGE.
#include "AlloyLookAndFeel.h"

class FineSlider : public juce::Slider
{
public:
    FineSlider() { setVelocityBasedMode (false); setSliderSnapsToMousePosition (false); }
    void setDefault (double d) { def = d; setDoubleClickReturnValue (true, d, juce::ModifierKeys::altModifier); getProperties().set ("default", d); }
    void setFormat (std::function<juce::String (double)> f) { format = std::move (f); }
    juce::String getTextFromValue (double v) override { return format ? format (v) : juce::Slider::getTextFromValue (v); }
    double getValueFromText (const juce::String&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void startTyping (juce::Component* host = nullptr, juce::Rectangle<int> area = {});   // host: where the box goes (default: on the slider)
    float pixelsForRange = 600.0f;
    bool doubleClickResets = false;
private:
    void finishTyping (bool apply);
    std::function<juce::String (double)> format;
    std::unique_ptr<juce::TextEditor> typing;
    double def = 0, acc = 0; float lastY = 0; bool dragging = false;
};

inline double FineSlider::getValueFromText (const juce::String& text)
{
    const auto t = text.trim().replaceCharacter (',', '.').toLowerCase();
    if (t.contains ("full") || t.contains ("max")) return getMaximum();
    if (! t.containsAnyOf ("0123456789")) return getValue();
    return juce::jlimit (getMinimum(), getMaximum(), t.retainCharacters ("0123456789.-+").getDoubleValue());
}

inline void FineSlider::mouseDown (const juce::MouseEvent& e)
{
    if (typing != nullptr) return;
    juce::Slider::mouseDown (e);          // the host's gesture starts here; Alt-click resets
    dragging = ! e.mods.isAltDown() && ! e.mods.isPopupMenu();
    acc = getValue(); lastY = e.position.y;
}

inline void FineSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging || ! isEnabled()) return;
    const float dy = lastY - e.position.y; lastY = e.position.y;
    const double perPx = (getMaximum() - getMinimum()) / pixelsForRange * (e.mods.isShiftDown() ? 0.1 : 1.0);
    acc = juce::jlimit (getMinimum(), getMaximum(), acc + dy * perPx);
    setValue (acc, juce::sendNotificationSync);
}

inline void FineSlider::mouseUp (const juce::MouseEvent& e)
{
    dragging = false;
    juce::Slider::mouseUp (e);
}

inline void FineSlider::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! isEnabled() || typing != nullptr) return;
    const double step = juce::jmax (getInterval(), (getMaximum() - getMinimum()) * 0.01) * (e.mods.isShiftDown() ? 0.1 : 1.0);
    const float d = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX;
    if (d != 0) setValue (getValue() + (d > 0 ? step : -step) * (w.isReversed ? -1 : 1), juce::sendNotificationSync);
}

inline void FineSlider::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! doubleClickResets) { startTyping(); return; }
    acc = def; dragging = false;
    setValue (def, juce::sendNotificationSync);
}

inline void FineSlider::startTyping (juce::Component* host, juce::Rectangle<int> area)
{
    if (! isEnabled() || typing != nullptr) return;
    typing = std::make_unique<juce::TextEditor>();
    auto& t = *typing;
    if (auto* l = dynamic_cast<AlloyLookAndFeel*> (&getLookAndFeel())) t.setFont (l->display (22.0f));
    t.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff050505));
    t.setColour (juce::TextEditor::textColourId, alc::amber);
    t.setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff3a2a1c));
    t.setColour (juce::TextEditor::highlightedTextColourId, alc::amber);
    t.setColour (juce::CaretComponent::caretColourId, alc::amber);
    t.setColour (juce::TextEditor::outlineColourId, alc::amber);
    t.setColour (juce::TextEditor::focusedOutlineColourId, alc::amber);
    t.setJustification (juce::Justification::centred);
    t.setIndents (2, 0); t.setBorder ({});
    t.setText (getTextFromValue (getValue()).upToFirstOccurrenceOf (" ", false, false), false);
    if (host != nullptr) { t.setBounds (area); host->addAndMakeVisible (t); }
    else { t.setBounds (getLocalBounds()); addAndMakeVisible (t); }
    t.onReturnKey = [this] { finishTyping (true); };
    t.onEscapeKey = [this] { finishTyping (false); };
    t.onFocusLost = [this] { finishTyping (true); };
    t.grabKeyboardFocus(); t.selectAll();
}

inline void FineSlider::finishTyping (bool apply)
{
    if (typing == nullptr || ! typing->isVisible()) return;
    const auto text = typing->getText();
    typing->setVisible (false);
    if (apply) setValue (getValueFromText (text), juce::sendNotificationSync);
    juce::Component::SafePointer<FineSlider> safe (this);
    juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->typing.reset(); });
}

