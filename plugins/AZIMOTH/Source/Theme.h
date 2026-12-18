#pragma once
// AZIMOTH's night: colours, the two typefaces (Chakra Petch for labels and values, Montserrat for text), and the look of
// knobs, pills and menus.
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

// How often the moving views (stage, tail strip, EQ display, track list) redraw. In a big session every window open at once
// shares the host's one GUI thread (FL Studio draws them all there), and full-rate drawing in each of them adds up to
// more than that thread has. So: the window in use (the last one hovered or clicked) at the full rate; the others about
// 3 times a second. With one or two AZIMOTH windows open, all of them at the full rate. A view in a closed panel: not at all.
namespace azui
{
inline std::atomic<int>& openEditors() { static std::atomic<int> n { 0 }; return n; }
inline std::atomic<juce::Component*>& activeEditor() { static std::atomic<juce::Component*> a { nullptr }; return a; }
inline bool shown (const juce::Component& c)          // visible, and every panel it sits in too (a view in a closed panel isn't drawn)
{
    for (auto* p = &c; p != nullptr; p = p->getParentComponent()) if (! p->isVisible()) return false;
    return true;
}
inline bool frameDue (juce::Component& c, int& tick)
{
    if (! shown (c)) return false;
    ++tick;
    if (openEditors().load() <= 2) return true;
    auto* ed = c.findParentComponentOfClass<juce::AudioProcessorEditor>();
    return ed == nullptr || ed == activeEditor().load() || tick % 10 == 0;     // (the others ~3 times a second: alive, nearly free)
}
}

namespace theme
{
// 0.6: darker and neutral (no navy): near-black ground, blue for the room and decay, the moth's amber for the rest
inline const juce::Colour bg0 { 0xff040509 }, bg1 { 0xff06080d }, glow { 0xff0a0e18 }, panel { 0xff080a10 }, edge { 0xff141824 }, line { 0xff1b2130 },
                          line2 { 0xff2a3550 }, knobFace { 0xff0b0e16 }, ink { 0xffe6eaf2 }, dim { 0xff8a93a5 }, dim2 { 0xff606a7d },
                          amber { 0xffffc56b }, moon { 0xff6f9cff }, blue { 0xff4d8dff }, violet { 0xff9a7cff }, black { 0xff040509 };

inline juce::Typeface::Ptr face (int which)
{
    static juce::Typeface::Ptr f[3] = {
        juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize),
        juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchBold_ttf, BinaryData::ChakraPetchBold_ttfSize),
        juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratMedium_ttf, BinaryData::MontserratMedium_ttfSize) };
    return f[which];
}
inline juce::Font label (float size) { return juce::Font (juce::FontOptions (face (0)).withHeight (size)); }   // Chakra Petch SemiBold
inline juce::Font title (float size) { return juce::Font (juce::FontOptions (face (1)).withHeight (size)); }   // Chakra Petch Bold
inline juce::Font text (float size) { return juce::Font (juce::FontOptions (face (2)).withHeight (size)); }    // Montserrat Medium

// spaced capitals, as in the mockup
inline void caps (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Justification j, float size = 11.0f,
                  juce::Colour c = dim, bool bold = false, float tracking = 0.16f)
{
    auto f = (bold ? title (size) : label (size)).withExtraKerningFactor (tracking);
    g.setFont (f); g.setColour (c);
    g.drawText (s.toUpperCase(), r, j, false);
}
inline void panelBox (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (panel); g.fillRoundedRectangle (r, 10);
    g.setColour (edge); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0a0d14));
        setColour (juce::PopupMenu::textColourId, ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, line2);
        setColour (juce::PopupMenu::highlightedTextColourId, ink);
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff0a0d14));
        setColour (juce::ComboBox::outlineColourId, line);
        setColour (juce::ComboBox::textColourId, ink);
        setColour (juce::ComboBox::arrowColourId, dim);
        setColour (juce::TooltipWindow::backgroundColourId, black);
        setColour (juce::TooltipWindow::textColourId, ink);
        setColour (juce::TooltipWindow::outlineColourId, line2);
    }
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override { return face (2); }

    // knobs: a dark face, a dim track and a coloured arc, a pointer (colour from the slider's thumb colour)
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2);
        const float d = juce::jmin (r.getWidth(), r.getHeight()), rad = d * 0.5f - 3;
        const auto c = r.getCentre();
        const auto accent = s.findColour (juce::Slider::thumbColourId);
        const bool pointer = s.getProperties().getWithDefault ("pointer", true);
        g.setColour (knobFace); g.fillEllipse (juce::Rectangle<float> (rad * 1.7f, rad * 1.7f).withCentre (c));
        g.setColour (line); g.drawEllipse (juce::Rectangle<float> (rad * 1.7f, rad * 1.7f).withCentre (c), 2);
        juce::Path track, arc;
        track.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true);
        const float ap = a0 + (a1 - a0) * pos;
        arc.addCentredArc (c.x, c.y, rad, rad, 0, a0, juce::jmax (a0 + 0.02f, ap), true);
        const float th = d > 80 ? 6.0f : d > 56 ? 4.0f : 3.4f;
        g.setColour (line); g.strokePath (track, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (s.isMouseOverOrDragging()) { g.setColour (accent.withAlpha (0.25f)); g.strokePath (arc, juce::PathStrokeType (th + 4, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
        g.setColour (accent); g.strokePath (arc, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (pointer)
        {
            const auto p = c.getPointOnCircumference (rad * 0.7f, ap);
            g.setColour (ink); g.drawLine ({ c, p }, 2.0f);
        }
    }
    // the elevation strip and small sliders
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle st, juce::Slider& s) override
    {
        const auto accent = s.findColour (juce::Slider::thumbColourId);
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        if (st == juce::Slider::LinearVertical)
        {
            g.setColour (line); g.fillRect (juce::Rectangle<float> (2, r.getHeight()).withCentre (r.getCentre()));
            const juce::Point<float> p (r.getCentreX(), pos);
            g.setColour (accent.withAlpha (0.3f)); g.fillEllipse (juce::Rectangle<float> (22, 22).withCentre (p));
            g.setColour (accent); g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre (p));
        }
        else
        {
            g.setColour (line); g.fillRoundedRectangle (juce::Rectangle<float> (r.getWidth(), 4).withCentre (r.getCentre()), 2);
            g.setColour (accent); g.fillRoundedRectangle (juce::Rectangle<float> (r.getX(), r.getCentreY() - 2, pos - r.getX(), 4), 2);
            g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ pos, r.getCentreY() }));
        }
    }
    // pills: dark with a thin edge, filled amber when on (or the button's own "onColour")
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        const auto onC = b.findColour (juce::TextButton::buttonOnColourId);
        g.setColour (on ? onC : juce::Colour (0xff0a0d14).brighter (over ? 0.12f : 0.0f).darker (down ? 0.2f : 0.0f));
        g.fillRoundedRectangle (r, 6);
        g.setColour (on ? onC : (over ? line2 : line)); g.drawRoundedRectangle (r, 6, 1);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const bool on = b.getToggleState();
        const float size = (float) b.getProperties().getWithDefault ("size", 12.0);
        g.setFont (label (size).withExtraKerningFactor (0.12f));
        g.setColour (on ? juce::Colour (0xff140c02) : b.findColour (juce::TextButton::textColourOffId));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
    }
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& cb) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (juce::Colour (0xff0a0d14)); g.fillRoundedRectangle (r, 6);
        g.setColour (cb.isMouseOver (true) ? line2 : line); g.drawRoundedRectangle (r, 6, 1);
        juce::Path p; const float cx = (float) w - 13, cy = h * 0.5f;
        p.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
        g.setColour (dim); g.fillPath (p);
    }
    juce::Font getComboBoxFont (juce::ComboBox& cb) override { return label ((float) cb.getProperties().getWithDefault ("size", 12.0)).withExtraKerningFactor (0.08f); }
    void positionComboBoxText (juce::ComboBox& cb, juce::Label& l) override
    {
        l.setBounds (8, 0, cb.getWidth() - 24, cb.getHeight());
        l.setFont (getComboBoxFont (cb));
        l.setJustificationType (juce::Justification::centredLeft);
    }
    juce::Font getPopupMenuFont() override { return label (14.0f); }
};
} // namespace theme
