#pragma once
// BASSYNCER: the look (the mockup's): dark woven plates with chamfered corners and screws, glass wells, glowing lines,
// machined knobs with glowing arcs, lit keys
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "BinaryData.h"

namespace look
{
namespace col
{
    const juce::Colour bg0 (0xff040507), bg1 (0xff141d27), text (0xffe6eef4), label (0xffa9b7c2), dim (0xff6f7c89), faint (0xff3a4652);
    const juce::Colour edge (0xff2a323b), wellEdge (0xff2b3843), grid (0xff1f2a35);
    const juce::Colour ion (0xff1e8fff), ionLight (0xff7cc4ff), ember (0xffff6a2a), emberLight (0xffffb48a);
    const juce::Colour ok (0xff3cffb0), bad (0xffff3d6e), white (0xffffffff);
    // the layers, bottom to top: darker and warmer low, lighter and cooler high
    inline juce::Colour layer (int i) { static const juce::uint32 c[] = { 0xffb8321a, 0xffff6a2a, 0xffffb14a, 0xff1e8fff, 0xff9fdcff }; return juce::Colour (c[i]); }
    // a layer's line: the SUB's red is lifted a little so it reads on the dark glass
    inline juce::Colour layerLine (int i) { return i == 0 ? juce::Colour (0xffe0482a) : layer (i); }
}

// The look's resources (fonts, the woven texture), owned by the open editors (a SharedResourcePointer in the UI):
// made with the first editor, freed with the last - while JUCE still runs. (Kept in statics they'd be freed when the
// host unloads the plugin, after JUCE's font and Direct2D image systems are gone: a crash on close in FL Studio.)
struct Fonts
{
    juce::Typeface::Ptr semi, bold, mono, monoBold;
    juce::Image weaveImg;
    static Fonts*& current() { static Fonts* p = nullptr; return p; }   // (a plain pointer: nothing to free at unload)
    static Fonts& get() { jassert (current() != nullptr); return *current(); }
    ~Fonts() { if (current() == this) current() = nullptr; }
    Fonts()
    {
        current() = this;
        semi = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowSemiCondensedSemiBold_ttf, BinaryData::BarlowSemiCondensedSemiBold_ttfSize);
        bold = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowSemiCondensedBold_ttf, BinaryData::BarlowSemiCondensedBold_ttfSize);
        mono = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);
        monoBold = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoBold_ttf, BinaryData::JetBrainsMonoBold_ttfSize);
        // the woven texture of the plates (a software image: no GPU resource to outlive)
        weaveImg = juce::Image (juce::Image::ARGB, 96, 96, true, juce::SoftwareImageType());
        juce::Graphics g (weaveImg);
        for (int d = -96; d < 192; d += 3)
        {
            g.setColour (juce::Colours::white.withAlpha (0.022f)); g.drawLine ((float) d, 0.0f, (float) d + 96.0f, 96.0f, 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawLine ((float) d + 96.0f, 0.0f, (float) d, 96.0f, 1.0f);
        }
    }
};
inline juce::Font label (float h = 12.0f) { return juce::Font (juce::FontOptions (Fonts::get().semi).withHeight (h)).withExtraKerningFactor (0.14f); }
inline juce::Font title (float h = 13.0f) { return juce::Font (juce::FontOptions (Fonts::get().bold).withHeight (h)).withExtraKerningFactor (0.12f); }
inline juce::Font mono (float h = 11.0f) { return juce::Font (juce::FontOptions (Fonts::get().mono).withHeight (h)); }
inline juce::Font monoBold (float h = 11.0f) { return juce::Font (juce::FontOptions (Fonts::get().monoBold).withHeight (h)); }

inline void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Font f, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (f); g.setColour (c); g.drawText (s, r, j, false);
}
// text with a soft glow of its own colour
inline void glowText (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Font f, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (f);
    g.setColour (c.withAlpha (0.18f));
    for (auto [dx, dy] : { std::pair { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f }, { 0.0f, 1.0f } }) g.drawText (s, r.translated (dx, dy), j, false);
    g.setColour (c); g.drawText (s, r, j, false);
}

inline const juce::Image& weave() { return Fonts::get().weaveImg; }

inline juce::Path chamfer (juce::Rectangle<float> r, float c = 12.0f)
{
    juce::Path p;
    p.startNewSubPath (r.getX() + c, r.getY()); p.lineTo (r.getRight() - c, r.getY()); p.lineTo (r.getRight(), r.getY() + c);
    p.lineTo (r.getRight(), r.getBottom() - c); p.lineTo (r.getRight() - c, r.getBottom()); p.lineTo (r.getX() + c, r.getBottom());
    p.lineTo (r.getX(), r.getBottom() - c); p.lineTo (r.getX(), r.getY() + c); p.closeSubPath();
    return p;
}

inline void screw (juce::Graphics& g, float cx, float cy)
{
    juce::ColourGradient gr (juce::Colour (0xff8a96a0), cx - 1.2f, cy - 1.2f, juce::Colour (0xff1d2328), cx + 3.5f, cy + 3.5f, true);
    g.setColour (juce::Colour (0xff0b0e12)); g.fillEllipse (cx - 4.5f, cy - 4.5f, 9.0f, 9.0f);
    g.setGradientFill (gr); g.fillEllipse (cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawLine (cx - 2.2f, cy + 2.2f, cx + 2.2f, cy - 2.2f, 1.0f);
}

// a plate: dark charcoal, woven, chamfered, a light top edge, screws in the corners
inline void plate (juce::Graphics& g, juce::Rectangle<float> r, bool screws = true)
{
    const auto p = chamfer (r);
    { juce::Graphics::ScopedSaveState s (g); g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillPath (chamfer (r.translated (0, 3))); }
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1f25), 0, r.getY(), juce::Colour (0xff0c0f12), 0, r.getBottom(), false));
    g.fillPath (p);
    {
        juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (p);
        g.setTiledImageFill (weave(), 0, 0, 1.0f); g.fillRect (r);
        g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawHorizontalLine ((int) r.getY() + 1, r.getX(), r.getRight());
    }
    g.setColour (col::edge); g.strokePath (p, juce::PathStrokeType (1.0f));
    if (screws)
    {
        const float m = 9.5f;
        screw (g, r.getX() + m, r.getY() + m); screw (g, r.getRight() - m, r.getY() + m);
        screw (g, r.getX() + m, r.getBottom() - m); screw (g, r.getRight() - m, r.getBottom() - m);
    }
}

// a glass well (displays and readouts)
inline void well (juce::Graphics& g, juce::Rectangle<float> r, float radius = 4.0f)
{
    juce::ColourGradient gr (juce::Colour (0xff0f1a23), r.getCentreX(), r.getY() + r.getHeight() * 0.3f, juce::Colour (0xff05080b), r.getRight(), r.getBottom(), true);
    g.setGradientFill (gr); g.fillRoundedRectangle (r, radius);
    { juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (r.toNearestInt()); g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (r.translated (0, 1.5f).expanded (1), radius, 3.0f); }
    g.setColour (col::wellEdge); g.drawRoundedRectangle (r, radius, 1.0f);
}

// a line with a glow of its own colour
inline void glowStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w, float glow = 1.0f)
{
    g.setColour (c.withAlpha (0.10f * glow)); g.strokePath (p, juce::PathStrokeType (w + 7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.withAlpha (0.20f * glow)); g.strokePath (p, juce::PathStrokeType (w + 3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
inline void led (juce::Graphics& g, float cx, float cy, float r, juce::Colour c)
{
    g.setColour (c.withAlpha (0.18f)); g.fillEllipse (cx - r * 2.2f, cy - r * 2.2f, r * 4.4f, r * 4.4f);
    g.setColour (c.withAlpha (0.35f)); g.fillEllipse (cx - r * 1.5f, cy - r * 1.5f, r * 3.0f, r * 3.0f);
    g.setColour (c); g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
}

// the machined knob: a tick scale, the track and its glowing value arc, a knurled skirt, a brushed cap that catches the
// light, a cut-in pointer lit in the colour
inline void knob (juce::Graphics& g, juce::Point<float> c, float v, juce::Colour accent, bool bipolar = false)
{
    const float a0 = juce::MathConstants<float>::pi * 0.75f, span = juce::MathConstants<float>::pi * 1.5f;
    auto ang = [&] (float t) { return a0 + span * t; };
    auto pt = [&] (float rad, float a) { return juce::Point<float> (c.x + rad * std::cos (a), c.y + rad * std::sin (a)); };
    for (int i = 0; i <= 10; ++i)
    {
        const float a = ang (i / 10.0f), r1 = i % 5 == 0 ? 33.0f : 34.0f;
        g.setColour (juce::Colour (0xff5d6a76)); g.drawLine (juce::Line<float> (pt (r1, a), pt (36.5f, a)), i % 5 == 0 ? 1.4f : 1.0f);
    }
    juce::Path track; track.addCentredArc (c.x, c.y, 29, 29, 0, a0 + juce::MathConstants<float>::halfPi, a0 + span + juce::MathConstants<float>::halfPi, true);
    g.setColour (juce::Colour (0xff0b0f13)); g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float from = bipolar ? 0.5f : 0.0f, lo = std::min (from, v), hi = std::max (from, v);
    if (hi - lo > 0.002f)
    {
        juce::Path arc; arc.addCentredArc (c.x, c.y, 29, 29, 0, ang (lo) + juce::MathConstants<float>::halfPi, ang (hi) + juce::MathConstants<float>::halfPi, true);
        g.setColour (accent.withAlpha (0.25f)); g.strokePath (arc, juce::PathStrokeType (8.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent); g.strokePath (arc, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillEllipse (c.x - 21, c.y - 17, 44, 42);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9aa5ae), c.x, c.y - 22, juce::Colour (0xff232a31), c.x, c.y + 14, false));
    g.fillEllipse (c.x - 22, c.y - 22, 44, 44);
    // the knurling
    for (int i = 0; i < 64; ++i)
    {
        const float a = i * juce::MathConstants<float>::twoPi / 64.0f;
        g.setColour (juce::Colour (0xff06080a).withAlpha (0.7f)); g.drawLine (juce::Line<float> (pt (19.8f, a), pt (22.0f, a)), 0.9f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawEllipse (c.x - 22, c.y - 22, 44, 44, 1.0f);
    // the cap: brushed rings and a highlight from the upper left
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a646d), c.x, c.y, juce::Colour (0xff262d33), c.x + 16, c.y, true));
    g.fillEllipse (c.x - 16, c.y - 16, 32, 32);
    for (float rr : { 3.0f, 5.5f, 8.0f, 10.5f, 12.5f, 14.3f }) { g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.6f); }
    {
        juce::ColourGradient sh (juce::Colours::white.withAlpha (0.38f), c.x - 14, c.y - 14, juce::Colours::white.withAlpha (0.0f), c.x + 2, c.y + 2, false);
        sh.addColour (0.8, juce::Colours::white.withAlpha (0.0f));
        g.setGradientFill (sh); g.fillEllipse (c.x - 16, c.y - 16, 32, 32);
        juce::ColourGradient sh2 (juce::Colours::white.withAlpha (0.0f), c.x - 2, c.y - 2, juce::Colours::white.withAlpha (0.10f), c.x + 12, c.y + 12, false);
        g.setGradientFill (sh2); g.fillEllipse (c.x - 16, c.y - 16, 32, 32);
    }
    g.setColour (juce::Colour (0xff11161b)); g.drawEllipse (c.x - 16, c.y - 16, 32, 32, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.25f)); g.drawEllipse (c.x - 15.5f, c.y - 15.5f, 31, 31, 0.8f);
    // the pointer, cut in and lit
    const float pa = ang (v);
    const auto p1 = pt (14.5f, pa), p2 = pt (6.0f, pa);
    g.setColour (juce::Colour (0xff0a0d10)); g.drawLine (juce::Line<float> (p1, p2), 2.8f);
    g.setColour (accent); g.drawLine (juce::Line<float> (p1, p2), 1.6f);
}

// a lit key (switches): blue for most, ember for FOCUS's style
inline void key (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& s, bool on, bool hover, juce::Colour accent = col::ion, bool inSeg = false)
{
    if (on)
    {
        const auto light = accent == col::ember ? col::emberLight : col::ionLight;
        g.setColour (accent.withAlpha (0.28f)); g.fillRoundedRectangle (r.expanded (3), 6);
        g.setGradientFill (juce::ColourGradient (light, 0, r.getY(), accent, 0, r.getBottom(), false)); g.fillRoundedRectangle (r, 4);
        text (g, s, r, label (12), accent == col::ember ? juce::Colour (0xff2a0d02) : juce::Colour (0xff04121f), juce::Justification::centred);
    }
    else
    {
        if (! inSeg)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff252c34), 0, r.getY(), juce::Colour (0xff13171c), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, 4);
            g.setColour (juce::Colour (0xff333c46)); g.drawRoundedRectangle (r, 4, 1);
        }
        else if (hover) { g.setColour (juce::Colours::white.withAlpha (0.05f)); g.fillRoundedRectangle (r, 4); }
        text (g, s, r, label (12), hover ? col::text : col::label, juce::Justification::centred);
    }
}
inline void segBack (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colour (0xff0a0e12)); g.fillRoundedRectangle (r, 5);
    g.setColour (juce::Colour (0xff2c3640)); g.drawRoundedRectangle (r, 5, 1);
}
}
