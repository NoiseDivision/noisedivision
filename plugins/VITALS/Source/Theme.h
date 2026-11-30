#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

// VITALS: the patient monitor look. One colour per kind of reading, on black.
namespace vtc
{
const juce::Colour voidc  { 0xff05070a };   // background
const juce::Colour panel  { 0xff0b0f14 };   // module panels
const juce::Colour well   { 0xff070a0e };   // inside a graph
const juce::Colour grid   { 0xff1f2b36 };   // lines, borders
const juce::Colour grid2  { 0xff141c24 };
const juce::Colour text   { 0xffe8eef3 };
const juce::Colour dim    { 0xff8a98a5 };
const juce::Colour faint  { 0xff4f5d69 };
const juce::Colour pulse  { 0xffff3d8b };   // the brand: tempo, the heartbeat
const juce::Colour ecg    { 0xff3cff9e };   // loudness
const juce::Colour spo2   { 0xff33d6ff };   // stereo
const juce::Colour resp   { 0xffffc845 };   // spectrum, spectrogram
const juce::Colour press  { 0xffa67bff };   // dynamics, key
const juce::Colour alert  { 0xffff4a3d };   // overs, clipping

struct Fonts
{
    juce::Typeface::Ptr bold, semi, mono, monoBold, mark;
    Fonts()
    {
        bold = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchBold_ttf, BinaryData::ChakraPetchBold_ttfSize);
        semi = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize);
        mono = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);
        monoBold = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoBold_ttf, BinaryData::JetBrainsMonoBold_ttfSize);
        mark = juce::Typeface::createSystemTypefaceFor (BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
    }
    juce::Font title (float h, float kern = 0.14f) const { return juce::Font (juce::FontOptions (semi).withHeight (h)).withExtraKerningFactor (kern); }
    // the wordmark: Michroma, wide and engineered (SIL Open Font License, Assets/Michroma-OFL.txt)
    juce::Font logo (float h) const { return juce::Font (juce::FontOptions (mark).withHeight (h)).withExtraKerningFactor (0.10f); }
    juce::Font num (float h) const { return juce::Font (juce::FontOptions (monoBold).withHeight (h)); }
    juce::Font body (float h) const { return juce::Font (juce::FontOptions (mono).withHeight (h)); }
    static const Fonts& get() { static Fonts f; return f; }
};

// the V-beat: the heartbeat's deepest dip and tallest spike form a V (logo E)
inline juce::Path vBeat (juce::Rectangle<float> r, bool full = true)
{
    // drawn in a 200 x 130 box
    const float pts[][2] = { { 4, 62 }, { 48, 62 }, { 56, 50 }, { 64, 62 }, { 72, 62 }, { 92, 118 }, { 126, 8 }, { 136, 62 }, { 196, 62 } };
    juce::Path p;
    const int a = full ? 0 : 4, b = full ? 9 : 8;
    const float x0 = full ? 0.0f : 64.0f, w = full ? 200.0f : 80.0f;
    for (int i = a; i < b; ++i)
    {
        const float x = r.getX() + (pts[i][0] - x0) / w * r.getWidth(), y = r.getY() + pts[i][1] / 130.0f * r.getHeight();
        if (i == a) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    return p;
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, pulse.withAlpha (0.22f));
        setColour (juce::PopupMenu::highlightedTextColourId, text);
        setColour (juce::PopupMenu::headerTextColourId, dim);
        setColour (juce::ComboBox::backgroundColourId, panel);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::outlineColourId, grid);
        setColour (juce::ComboBox::arrowColourId, dim);
        setColour (juce::TooltipWindow::backgroundColourId, panel);
        setColour (juce::TooltipWindow::textColourId, text);
    }
    void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& path, juce::Image&) override
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillPath (path, juce::AffineTransform::translation (0, 3));
        g.setColour (panel); g.fillPath (path);
        g.setColour (grid); g.strokePath (path, juce::PathStrokeType (1.0f));
    }
    int getCallOutBoxBorderSize (const juce::CallOutBox&) override { return 14; }
    juce::Font getPopupMenuFont() override { return Fonts::get().body (13.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Fonts::get().title (13.0f, 0.1f); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (panel); g.setColour (grid); g.drawRect (0, 0, w, h, 1);
    }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        const auto acc = b.getProperties().contains ("accent") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["accent"]) : pulse;
        g.setColour (on ? acc.withAlpha (0.18f) : (over ? juce::Colour (0xff111821) : panel)); g.fillRoundedRectangle (r, 7);
        g.setColour (on ? acc.withAlpha (0.6f) : grid); g.drawRoundedRectangle (r, 7, 1);
        if (down) { g.setColour (juce::Colours::white.withAlpha (0.05f)); g.fillRoundedRectangle (r, 7); }
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const auto acc = b.getProperties().contains ("accent") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["accent"]) : pulse;
        g.setFont (Fonts::get().title (12.5f, 0.14f));
        g.setColour (b.getToggleState() ? acc.brighter (0.3f) : (b.isEnabled() ? text : faint));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (panel); g.fillRoundedRectangle (r, 7); g.setColour (grid); g.drawRoundedRectangle (r, 7, 1);
        juce::Path a; a.addTriangle ((float) w - 18, h * 0.42f, (float) w - 10, h * 0.42f, (float) w - 14, h * 0.6f);
        g.setColour (dim); g.fillPath (a);
    }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override { l.setBounds (8, 0, b.getWidth() - 26, b.getHeight()); l.setFont (getComboBoxFont (b)); }
};
}
