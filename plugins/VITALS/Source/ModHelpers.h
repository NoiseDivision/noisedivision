#pragma once
// drawing helpers shared by every module
#include "Modules.h"
#include "Reference.h"
#include <map>

namespace vt
{
namespace ui
{
using namespace vtc;
    inline const Fonts& F() { return Fonts::get(); }
    inline juce::String num (double v, int dec = 1)
    {
        if (v <= -119) return "--";
        const double q = dec == 0 ? std::round (v) : std::round (v * std::pow (10.0, dec)) / std::pow (10.0, dec);
        return (q < 0 ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) : juce::String()) + juce::String (std::abs (q), dec);
    }
    inline juce::String noteText (double hz, int* centsOut = nullptr)
    {
        if (hz <= 0) return "--";
        const double m = 69.0 + 12.0 * std::log2 (hz / 440.0); const int n = (int) std::lround (m); const int cents = (int) std::lround ((m - n) * 100.0);
        if (centsOut) *centsOut = cents;
        return juce::String (noteName (((n % 12) + 12) % 12)) + juce::String (n / 12 - 1);
    }
    inline juce::String hzText (double f) { return f >= 1000 ? juce::String (f / 1000.0, f >= 10000 ? 1 : 2) + " kHz" : (f < 100 ? juce::String (f, 1) : juce::String (juce::roundToInt (f))) + " Hz"; }
    inline void well (juce::Graphics& g, juce::Rectangle<float> r) { g.setColour (vtc::well); g.fillRoundedRectangle (r, 6); g.setColour (grid2); g.drawRoundedRectangle (r, 6, 1); }
    inline void label (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Colour c = dim, float h = 10.5f, juce::Justification j = juce::Justification::centredLeft)
    { g.setFont (F().body (h)); g.setColour (c); g.drawText (t, r, j, false); }
    inline void bigNum (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Colour c, float h, juce::Justification j = juce::Justification::centredLeft)
    { g.setFont (F().num (h)); g.setColour (c); g.drawText (t, r, j, false); }
    // the heat map of the spectrogram: black, violet, magenta, amber, near white
    inline const std::array<juce::PixelARGB, 256>& heat()
    {
        static std::array<juce::PixelARGB, 256> lut = []
        {
            std::array<juce::PixelARGB, 256> t {};
            const float st[][4] = { { 0.0f, 5, 7, 10 }, { 0.22f, 34, 14, 78 }, { 0.45f, 140, 20, 100 }, { 0.65f, 255, 61, 139 }, { 0.84f, 255, 200, 69 }, { 1.0f, 255, 247, 222 } };
            for (int i = 0; i < 256; ++i)
            {
                const float x = i / 255.0f; int k = 0; while (k < 4 && x > st[k + 1][0]) ++k;
                const float f = (x - st[k][0]) / (st[k + 1][0] - st[k][0]);
                auto mix = [&] (int c) { return (juce::uint8) juce::jlimit (0, 255, (int) std::lround (st[k][c] + (st[k + 1][c] - st[k][c]) * f)); };
                t[(size_t) i] = juce::PixelARGB (255, mix (1), mix (2), mix (3));
            }
            return t;
        }();
        return lut;
    }
    // where the playhead's bar lines fall: ppq at a sample position
    inline bool ppqAt (Engine& e, juce::int64 sample, double& ppq)
    {
        auto& h = e.hostInfo();
        if (! h.hasPpq.load() || h.bpm.load() <= 0) return false;
        ppq = h.ppq.load() + (e.toRing (sample) - h.atSample.load()) / e.sampleRate() * h.bpm.load() / 60.0;
        return true;
    }

    // warm lows, cool highs: red (20 Hz) - orange - amber - green - cyan - blue-violet (16 kHz)
    inline juce::Colour freqColour (double f)
    {
        static const float stops[][4] = { { 20, 255, 52, 72 }, { 90, 255, 110, 44 }, { 300, 255, 196, 64 }, { 1200, 140, 240, 110 }, { 4000, 52, 214, 255 }, { 16000, 120, 118, 255 } };
        const double lf = std::log2 (juce::jlimit (20.0, 16000.0, f));
        for (int i = 0; i < 5; ++i)
        {
            const double a = std::log2 ((double) stops[i][0]), b = std::log2 ((double) stops[i + 1][0]);
            if (lf <= b || i == 4)
            {
                const float t = (float) juce::jlimit (0.0, 1.0, (lf - a) / (b - a));
                return juce::Colour::fromRGB ((juce::uint8) (stops[i][1] + t * (stops[i + 1][1] - stops[i][1])), (juce::uint8) (stops[i][2] + t * (stops[i + 1][2] - stops[i][2])), (juce::uint8) (stops[i][3] + t * (stops[i + 1][3] - stops[i][3])));
            }
        }
        return spo2;
    }
    // a level (0..1) in that colour: dark at the floor, the colour in the middle, towards white at the top
    inline juce::PixelARGB levelInColour (juce::Colour c, float t)
    {
        const float b = std::min (1.0f, t * 1.3f), w = juce::jlimit (0.0f, 1.0f, (t - 0.72f) / 0.28f) * 0.65f;
        auto ch = [&] (juce::uint8 v) { return (juce::uint8) juce::jlimit (0.0f, 255.0f, v * b * (1.0f - w) + 255.0f * w); };
        return juce::PixelARGB (255, ch (c.getRed()), ch (c.getGreen()), ch (c.getBlue()));
    }

    // one VITALS colour for a level (0..1): black at the floor, cooler and darker below (the hue turns towards blue),
    // the colour itself in the upper middle, a little warmer and lighter at the very top
    inline const std::array<juce::PixelARGB, 256>& tintLut (juce::Colour base)
    {
        static std::map<juce::uint32, std::array<juce::PixelARGB, 256>> cache;
        auto it = cache.find (base.getARGB());
        if (it != cache.end()) return it->second;
        std::array<juce::PixelARGB, 256> lut {};
        const float h0 = base.getHue() * 360.0f, s0 = base.getSaturation();
        float toBlue = 240.0f - h0; if (toBlue > 180) toBlue -= 360; if (toBlue < -180) toBlue += 360;   // the short way round
        for (int i = 0; i < 256; ++i)
        {
            const float t = i / 255.0f;
            const float cool = 1.0f - juce::jlimit (0.0f, 1.0f, t / 0.55f);                              // 1 at the floor, 0 at the colour
            const float warm = juce::jlimit (0.0f, 1.0f, (t - 0.55f) / 0.45f);                           // the loudest: away from blue
            float h = h0 + toBlue * 0.75f * cool - toBlue * 0.8f * warm * warm;
            h = std::fmod (h + 720.0f, 360.0f);
            const float s = juce::jlimit (0.0f, 1.0f, std::max (0.75f, s0) * (1.0f - 0.25f * juce::jlimit (0.0f, 1.0f, (t - 0.9f) / 0.1f)));
            const float v = juce::jlimit (0.0f, 1.0f, std::pow (t, 0.75f) * 1.1f);
            const auto c = juce::Colour::fromHSV (h / 360.0f, s, v, 1.0f).interpolatedWith (juce::Colours::white, 0.2f * juce::jlimit (0.0f, 1.0f, (t - 0.9f) / 0.1f));
            lut[(size_t) i] = juce::PixelARGB (255, c.getRed(), c.getGreen(), c.getBlue());
        }
        return cache.emplace (base.getARGB(), lut).first->second;
    }
    // the colour turned towards blue by some degrees (the short way round): its cooler partner
    inline juce::Colour coolShade (juce::Colour base, float degrees)
    {
        const float h0 = base.getHue() * 360.0f; float toBlue = 240.0f - h0; if (toBlue > 180) toBlue -= 360; if (toBlue < -180) toBlue += 360;
        const float h = std::fmod (h0 + (toBlue > 0 ? 1.0f : -1.0f) * std::min (std::abs (toBlue), degrees) + 720.0f, 360.0f);
        return juce::Colour::fromHSV (h / 360.0f, 0.55f, 1.0f, 1.0f);
    }
    // the reference track's colour, and its dashed line
    inline juce::Colour refColour() { return juce::Colour (0xffd5dee8); }
    inline void dashed (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w = 1.4f)
    {
        juce::Path d; const float dl[] = { 5.0f, 4.0f };
        juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createDashedStroke (d, p, dl, 2);
        g.setColour (c); g.fillPath (d);
    }
    inline juce::Colour tintChoice (int i) { const juce::Colour c[] = { pulse, resp, ecg, spo2, press }; return c[juce::jlimit (0, 4, i)]; }
    inline const char* tintName (int i) { const char* n[] = { "Pulse (pink)", "Amber", "Green", "Cyan", "Violet" }; return n[juce::jlimit (0, 4, i)]; }
}
}
