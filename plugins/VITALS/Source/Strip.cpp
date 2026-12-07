#include "Strip.h"
#include "Reference.h"
#include "ModHelpers.h"
#include "TonalCurve.h"

namespace vt::strip
{
using juce::Colour;

//============================================================================== what there is
const char* kindName (int k)
{
    static const char* n[] = { "LEVELS", "SPECTRUM", "SPECTRUM HEAT", "BASS NOTES", "WATERFALL", "SPECTROGRAM", "WAVEFORM", "OVERVIEW",
                               "OSCILLOSCOPE", "GONIOMETER", "POLAR", "VU", "LOUDNESS", "PULSE",
                               "TONAL BALANCE", "PHOSPHOR", "SUB CONE", "STEREO BANDS", "BEAT GRID", "STEREO SPECTROGRAM" };
    return k >= 0 && k < kKinds ? n[k] : "";
}
const char* kindAbout (int k)
{
    static const char* n[] = { "Peak and RMS, left and right, with the short-term LUFS",
                               "The live spectrum (4.5 dB/oct tilt), the slow average behind it, and your reference",
                               "The spectrum as glowing bars",
                               "The lows as notes, 20 - 320 Hz, with the strongest bass note",
                               "Frequency across, the newest at the top, falling",
                               "Frequency across, the newest at the bottom, rising",
                               "The last 2 seconds, coloured by what sounds: lows warm, highs cool",
                               "The last 14 seconds, coloured the same way",
                               "The wave itself, held still on its rise",
                               "Left against right: a line is mono, a cloud is wide",
                               "Where the sound sits, left to right, as a half circle",
                               "An analog VU needle; 0 VU follows your loud parts, so it swings on any master",
                               "Momentary loudness over 20 s against Spotify's -14",
                               "The kick as a heartbeat, with the tempo and the key",
                               "Your session against the EDM range (and your reference), as in TRANSPLANT",
                               "An XY scope with a CRT afterglow",
                               "The sub as a speaker cone, pushing with the low end",
                               "How wide each 1/3 octave is; red where the lows go wide",
                               "The spectrum over each 1/16 of the bar: where each sound hits",
                               "Frequency across, falling: where each sound sits, left to right" };
    return k >= 0 && k < kKinds ? n[k] : "";
}
float kindAspect (int k)
{
    switch (k)
    {
        case Levels: return 1.25f;
        case Gonio:  return 1.0f;
        case Polar:  return 1.9f;
        case VU:     return 1.9f;
        case Phosphor: return 1.0f;
        case Cone:   return 1.0f;
        default:     return 0.0f;
    }
}

const Palette& palette (int i)
{
    static const Palette p[kPalettes] = {
        { "VITALS", Colour (0xff05070a), Colour (0xffff3d8b), Colour (0xff6d7a88), Colour (0xffff3d8b), Colour (0xff3cff9e), Colour (0xffe8eef3), Colour (0xff05070a), Colour (0xff33d6ff), Colour (0xff3cff9e), Colour (0xffff3d8b),
          { Colour (0xffff3d8b), Colour (0xffa67bff), Colour (0xff33d6ff) }, { Colour (0xff05070a), Colour (0xff2a0b24), Colour (0xff8f1d5b), Colour (0xffff3d8b), Colour (0xffffd3e6) } },
        { "SLATE", Colour (0xff2a2f37), Colour (0xffc9d4e3), Colour (0xff838fa0), Colour (0xffc9d4e3), Colour (0xffff8a3d), Colour (0xffc9d4e3), Colour (0xff1d2129), Colour (0xffe2e9f3), Colour (0xffc9d4e3), Colour (0xffff8a3d),
          { Colour (0xffaebbd0), Colour (0xffc9d4e3), Colour (0xffe8eef6) }, { Colour (0xff2a2f37), Colour (0xff3c4555), Colour (0xff65738b), Colour (0xffa5b3c9), Colour (0xfff0f4fa) } },
        { "MAGMA", Colour (0xff040306), Colour (0xffefe6f7), Colour (0xff6c6379), Colour (0xffd4365e), Colour (0xffff7a3d), Colour (0xffefe6f7), Colour (0xff120c18), Colour (0xffffc27a), Colour (0xffefe6f7), Colour (0xffff7a3d),
          { Colour (0xffff3434), Colour (0xffc25cff), Colour (0xff45b6ff) }, { Colour (0xff040306), Colour (0xff2d0b47), Colour (0xff8c1c6f), Colour (0xffeb4a37), Colour (0xffffd77d) } },
        { "EMBER", Colour (0xff10141d), Colour (0xffff9a62), Colour (0xff5b687d), Colour (0xffff8a52), Colour (0xff2fb5c8), Colour (0xff2fb5c8), Colour (0xff0b1016), Colour (0xffffb27a), Colour (0xff2fb5c8), Colour (0xffff9a62),
          { Colour (0xffff6e45), Colour (0xffff9a62), Colour (0xffffc196) }, { Colour (0xff10141d), Colour (0xff4a1f22), Colour (0xffc4463a), Colour (0xffff8a52), Colour (0xffffd6ae) } },
        { "TIDE", Colour (0xff06090d), Colour (0xffc6d4e4), Colour (0xff66778b), Colour (0xff1d8aa6), Colour (0xffff5a6e), Colour (0xffc6d4e4), Colour (0xff0a0f14), Colour (0xffe6eef6), Colour (0xffc6d4e4), Colour (0xffff5a6e),
          { Colour (0xffff4646), Colour (0xffff6a88), Colour (0xffffa3c3) }, { Colour (0xff06090d), Colour (0xff0d3442), Colour (0xff17809c), Colour (0xff4cc3da), Colour (0xffd2f4ff) } },
        // the falling code: phosphor green on black, white-hot where it's loudest
        { "MATRIX", Colour (0xff010603), Colour (0xff00ff41), Colour (0xff0f6b2c), Colour (0xff00d838), Colour (0xffb8ffc6), Colour (0xff00ff41), Colour (0xff010603), Colour (0xff7dff9e), Colour (0xff00ff41), Colour (0xffb8ffc6),
          { Colour (0xff008f2e), Colour (0xff00ff41), Colour (0xffc4ffd0) }, { Colour (0xff010603), Colour (0xff012a0e), Colour (0xff00803a), Colour (0xff00ff41), Colour (0xffe2ffe8) } },
        // electric cyan and magenta on black
        { "NEON", Colour (0xff030308), Colour (0xff22f2ff), Colour (0xff4b5578), Colour (0xffff2bd6), Colour (0xffff2bd6), Colour (0xff22f2ff), Colour (0xff030308), Colour (0xffff7af0), Colour (0xff22f2ff), Colour (0xffff2bd6),
          { Colour (0xffff2bd6), Colour (0xff9d5cff), Colour (0xff22f2ff) }, { Colour (0xff030308), Colour (0xff1a0a3a), Colour (0xff7a1fb0), Colour (0xffff2bd6), Colour (0xffb8fbff) } },
        // cold: blue to white
        { "ICE", Colour (0xff070b12), Colour (0xffd8ecff), Colour (0xff5f7590), Colour (0xff6fb4ff), Colour (0xff9fe0ff), Colour (0xffd8ecff), Colour (0xff070b12), Colour (0xffbfe4ff), Colour (0xff9fe0ff), Colour (0xff6fb4ff),
          { Colour (0xff3d7dff), Colour (0xff7fb8ff), Colour (0xffe6f4ff) }, { Colour (0xff070b12), Colour (0xff0d2347), Colour (0xff2b63b8), Colour (0xff7fb8ff), Colour (0xfff2f9ff) } },
        // dusk: violet through pink to orange
        { "SUNSET", Colour (0xff0d0714), Colour (0xffffb37a), Colour (0xff6e5a80), Colour (0xffff5f8f), Colour (0xffffc55a), Colour (0xffffb37a), Colour (0xff1a0d1f), Colour (0xffffd0a0), Colour (0xffffc55a), Colour (0xffff5f8f),
          { Colour (0xff7b3cff), Colour (0xffff4f8b), Colour (0xffffb347) }, { Colour (0xff0d0714), Colour (0xff3b1158), Colour (0xffb52a77), Colour (0xffff7a4f), Colour (0xffffe3a8) } },
        // gold on black, like brass meters
        { "GOLD", Colour (0xff0a0805), Colour (0xffffd36b), Colour (0xff6f6450), Colour (0xffe0a63a), Colour (0xfffff1c2), Colour (0xffffd36b), Colour (0xff0a0805), Colour (0xffffe39a), Colour (0xffffd36b), Colour (0xfffff1c2),
          { Colour (0xffb8742a), Colour (0xffe8b04a), Colour (0xffffe7a6) }, { Colour (0xff0a0805), Colour (0xff3a2709), Colour (0xff9a6a1c), Colour (0xffe6ae45), Colour (0xfffff4cf) } },
        // no colour at all: greys and white
        { "MONO", Colour (0xff0a0a0a), Colour (0xfff2f2f2), Colour (0xff6a6a6a), Colour (0xffbdbdbd), Colour (0xffffffff), Colour (0xfff2f2f2), Colour (0xff0a0a0a), Colour (0xffdedede), Colour (0xffe6e6e6), Colour (0xffffffff),
          { Colour (0xff8a8a8a), Colour (0xffc4c4c4), Colour (0xfff7f7f7) }, { Colour (0xff0a0a0a), Colour (0xff262626), Colour (0xff5c5c5c), Colour (0xffa8a8a8), Colour (0xffffffff) } },
        // ---- made for Shorts, Reels and TikTok: solid grounds (no gradients to band in the video compression), strong
        // light-dark contrast so it reads on a phone at arm's length, one or two saturated colours
        // pure black and pure white, nothing in between but the heat: the hardest contrast there is
        { "BLACKOUT", Colour (0xff000000), Colour (0xffffffff), Colour (0xff2e2e2e), Colour (0xffffffff), Colour (0xffffffff), Colour (0xffffffff), Colour (0xff000000), Colour (0xffffffff), Colour (0xffffffff), Colour (0xffffffff),
          { Colour (0xffe6e6e6), Colour (0xfff5f5f5), Colour (0xffffffff) }, { Colour (0xff000000), Colour (0xff000000), Colour (0xff1f1f1f), Colour (0xffe6e6e6), Colour (0xffffffff) } },
        // TIDE's cousins. LAGOON: turquoise water, a warm sun on it
        { "LAGOON", Colour (0xff031110), Colour (0xffd2f1ea), Colour (0xff5d7f7a), Colour (0xff13b5a0), Colour (0xffffb547), Colour (0xffd2f1ea), Colour (0xff031110), Colour (0xffeafff9), Colour (0xffd2f1ea), Colour (0xffffb547),
          { Colour (0xffff9f43), Colour (0xffffc56b), Colour (0xffffe2a6) }, { Colour (0xff031110), Colour (0xff0b3a37), Colour (0xff0f7f73), Colour (0xff3fd9c0), Colour (0xffe0fff8) } },
        // REEF: TIDE turned round: coral is the body, aqua the accent
        { "REEF", Colour (0xff070a14), Colour (0xffffd9cf), Colour (0xff6b6f86), Colour (0xffff6b5e), Colour (0xff3de0e8), Colour (0xffffd9cf), Colour (0xff070a14), Colour (0xfffff0ea), Colour (0xffffd9cf), Colour (0xff3de0e8),
          { Colour (0xff2bc8ff), Colour (0xff5de2e8), Colour (0xffb8f7f5) }, { Colour (0xff070a14), Colour (0xff3a1530), Colour (0xffa3304a), Colour (0xffff6b5e), Colour (0xffffe1d6) } },
        // ABYSS: deep-sea electric blue, a mint signal
        { "ABYSS", Colour (0xff02040c), Colour (0xffa9c3ff), Colour (0xff4b5a80), Colour (0xff2f5bff), Colour (0xff7dffcf), Colour (0xffa9c3ff), Colour (0xff02040c), Colour (0xffdfe8ff), Colour (0xffa9c3ff), Colour (0xff7dffcf),
          { Colour (0xff2f5bff), Colour (0xff6a8cff), Colour (0xffc9d6ff) }, { Colour (0xff02040c), Colour (0xff0a1a52), Colour (0xff1f47c9), Colour (0xff5f9bff), Colour (0xffe6f5ff) } },
        // ---- new. AURORA: northern lights, green rising into violet
        { "AURORA", Colour (0xff04060a), Colour (0xffe9fff4), Colour (0xff5f7a72), Colour (0xff2dfc9a), Colour (0xffb56cff), Colour (0xff2dfc9a), Colour (0xff04060a), Colour (0xffc9ffe6), Colour (0xff2dfc9a), Colour (0xffb56cff),
          { Colour (0xff2dfc9a), Colour (0xff35d0e6), Colour (0xffb56cff) }, { Colour (0xff04060a), Colour (0xff103a3a), Colour (0xff16a37c), Colour (0xff7cf5b8), Colour (0xffd9b8ff) } },
        // CANDY: hot pink, electric yellow and cyan on deep plum: loud on purpose, for the feed
        { "CANDY", Colour (0xff1a0626), Colour (0xffffffff), Colour (0xff8a5fa3), Colour (0xffff3fa4), Colour (0xffffe53b), Colour (0xffffe53b), Colour (0xff1a0626), Colour (0xff5ff3ff), Colour (0xff5ff3ff), Colour (0xffffe53b),
          { Colour (0xffff3fa4), Colour (0xffb04bff), Colour (0xff5ff3ff) }, { Colour (0xff1a0626), Colour (0xff4b0f5c), Colour (0xffc0238a), Colour (0xffff7ac0), Colour (0xfffff36b) } },
        // PAPER: the only light one: ink on paper with a signal orange; stands out in a feed full of dark videos
        { "PAPER", Colour (0xfff4f1ea), Colour (0xff121212), Colour (0xffa8a39a), Colour (0xffff4a1c), Colour (0xff121212), Colour (0xff121212), Colour (0xfff4f1ea), Colour (0xff121212), Colour (0xff121212), Colour (0xffff4a1c),
          { Colour (0xff121212), Colour (0xff6b6b6b), Colour (0xffff4a1c) }, { Colour (0xfff4f1ea), Colour (0xffe0d3bf), Colour (0xffd59b6a), Colour (0xffff4a1c), Colour (0xff121212) } },
        // TOXIC: radioactive lime on black, a poison-purple accent
        { "TOXIC", Colour (0xff050803), Colour (0xffa8ff00), Colour (0xff4f6a2a), Colour (0xff39ff14), Colour (0xffc04bff), Colour (0xffa8ff00), Colour (0xff050803), Colour (0xffe2ff8a), Colour (0xffa8ff00), Colour (0xffc04bff),
          { Colour (0xff1fbf0a), Colour (0xff39ff14), Colour (0xffd8ff70) }, { Colour (0xff050803), Colour (0xff122a06), Colour (0xff2f8f0c), Colour (0xff8cff2a), Colour (0xfff2ffd2) } },
        // HAZARD: warning-tape yellow on black, safety orange for the needle (HAZMAT's colours)
        { "HAZARD", Colour (0xff0c0c0b), Colour (0xfffff700), Colour (0xff5c5b4a), Colour (0xfffff700), Colour (0xffff7a1a), Colour (0xfffff700), Colour (0xff0c0c0b), Colour (0xffffffff), Colour (0xfffff700), Colour (0xffff7a1a),
          { Colour (0xffffc400), Colour (0xfffff700), Colour (0xfffffbd0) }, { Colour (0xff0c0c0b), Colour (0xff2c2a0a), Colour (0xff8c8000), Colour (0xfffff700), Colour (0xffffffff) } },
    };
    return p[juce::jlimit (0, kPalettes - 1, i)];
}

//============================================================================== presets
juce::String toString (const std::vector<Slot>& s)
{
    juce::StringArray a;
    for (auto& x : s) a.add (juce::String (x.kind) + (x.under >= 0 ? "/" + juce::String (x.under) : juce::String()) + ":" + juce::String (x.flex, 2));
    return a.joinIntoString (",");
}
std::vector<Slot> fromString (const juce::String& str)
{
    std::vector<Slot> v;
    for (auto& t : juce::StringArray::fromTokens (str, ",", ""))
    {
        if (t.trim().isEmpty()) continue;
        Slot s; auto k = t.upToFirstOccurrenceOf (":", false, false);
        s.kind = juce::jlimit (0, kKinds - 1, k.upToFirstOccurrenceOf ("/", false, false).getIntValue());
        s.under = k.contains ("/") ? juce::jlimit (0, kKinds - 1, k.fromFirstOccurrenceOf ("/", false, false).getIntValue()) : -1;
        s.flex = t.contains (":") ? juce::jlimit (0.2f, 10.0f, t.fromFirstOccurrenceOf (":", false, false).getFloatValue()) : 1.0f;
        v.push_back (s);
        if (v.size() >= 12) break;
    }
    return v;
}
const std::vector<Preset>& factory()
{
    static const std::vector<Preset> f = {
        { "VITALS",     0, 96,  { { Levels, -1, 1 }, { Waveform, -1, 2.4f }, { Spectrum, -1, 2.6f }, { Gonio, -1, 1 }, { Pulse, -1, 1.2f } } },
        { "MASTER",     1, 96,  { { Gonio, -1, 1 }, { Levels, -1, 1 }, { Spectrum, -1, 3.0f }, { VU, -1, 1 }, { Scope, -1, 1.3f } } },
        { "SPECTRAL",   2, 96,  { { Waterfall, -1, 2.6f }, { Waveform, -1, 1.3f }, { Overview, -1, 2.4f } } },
        { "MIX CHECK",  4, 96,  { { Waveform, -1, 1.8f }, { SpectrumHeat, -1, 2.2f }, { Tonal, -1, 1.8f }, { Gonio, -1, 1 }, { Levels, -1, 1 } } },
        { "LOW END",    3, 96,  { { Overview, -1, 2.0f }, { Levels, -1, 1 }, { Bass, -1, 1.4f }, { Cone, -1, 1 }, { SpectrumHeat, -1, 2.0f } } },
        { "SHOW",       2, 128, { { Waveform, Overview, 2.0f }, { Polar, -1, 1 }, { Phosphor, -1, 1 }, { Spectrum, -1, 2.2f } } },
        { "STREAMING",  0, 96,  { { Levels, -1, 1 }, { Loudness, -1, 2.6f }, { Spectrum, -1, 2.2f }, { VU, -1, 1 } } },
        { juce::String (juce::CharPointer_UTF8 ("DJ \xc2\xb7 SET")), 0, 96, { { Pulse, -1, 1.4f }, { Overview, -1, 3.0f }, { Spectrum, -1, 1.6f }, { Levels, -1, 1 } } },
        { "TIMELINE",   3, 96,  { { Spectrogram, -1, 3.0f }, { Overview, -1, 2.0f }, { Levels, -1, 1 } } },
        { "MINIMAL",    1, 56,  { { Levels, -1, 1 }, { Waveform, -1, 2.0f }, { Spectrum, -1, 2.0f }, { Gonio, -1, 1 } } },
        { "STEREO",     4, 96,  { { StereoSpectro, -1, 2.6f }, { StereoBands, -1, 1.6f }, { Gonio, -1, 1 }, { Phosphor, -1, 1 }, { Levels, -1, 1 } } },
        { "GROOVE",     3, 96,  { { BeatGrid, -1, 1.8f }, { Pulse, -1, 1.2f }, { Overview, -1, 2.4f }, { Levels, -1, 1 } } },
    };
    return f;
}

juce::File Presets::file()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("VITALS_LAYOUTS_FILE", {});
    if (env.isNotEmpty()) return juce::File (env).getSiblingFile ("Strips.xml");
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Noise Division").getChildFile ("VITALS").getChildFile ("Strips.xml");
}
Presets& Presets::get() { static Presets p; return p; }
Presets::Presets()
{
    if (auto xml = juce::XmlDocument::parse (file())) { auto t = juce::ValueTree::fromXml (*xml); if (t.hasType ("VITALS_STRIPS")) tree = t; }
}
void Presets::save()
{
    file().getParentDirectory().createDirectory();
    if (auto xml = tree.createXml()) xml->writeTo (file());
}
juce::StringArray Presets::names() const { juce::StringArray n; for (auto c : tree) n.add (c["name"].toString()); return n; }
bool Presets::find (const juce::String& name, Preset& out) const
{
    for (auto c : tree) if (c["name"].toString() == name)
    {
        out.name = name; out.palette = juce::jlimit (0, kPalettes - 1, (int) c["palette"]); out.height = juce::jlimit (40, 240, (int) c.getProperty ("height", 96));
        out.slots = fromString (c["slots"].toString()); return ! out.slots.empty();
    }
    return false;
}
void Presets::put (const Preset& p)
{
    remove (p.name);
    juce::ValueTree c ("STRIP"); c.setProperty ("name", p.name, nullptr); c.setProperty ("palette", p.palette, nullptr); c.setProperty ("height", p.height, nullptr); c.setProperty ("slots", toString (p.slots), nullptr);
    tree.appendChild (c, nullptr); save();
}
void Presets::remove (const juce::String& name)
{
    for (int i = tree.getNumChildren(); --i >= 0;) if (tree.getChild (i)["name"].toString() == name) tree.removeChild (i, nullptr);
    save();
}

//============================================================================== the renderer
const std::array<Colour, 256>& Renderer::heatLut() const
{
    static std::array<std::array<Colour, 256>, kPalettes> luts; static std::array<bool, kPalettes> made {};
    auto& l = luts[(size_t) pal];
    if (! made[(size_t) pal])
    {
        const auto& h = P().heat;
        for (int i = 0; i < 256; ++i) { const float t = i / 255.0f * 4.0f; const int k = std::min (3, (int) t); l[(size_t) i] = h[k].interpolatedWith (h[k + 1], t - k); }
        made[(size_t) pal] = true;
    }
    return l;
}

void Renderer::set (const std::vector<Slot>& s, int p)
{
    const bool same = p == pal && toString (s) == toString (slotList);
    slotList = s; pal = juce::jlimit (0, kPalettes - 1, p);
    if (! same) { states.clear(); states.resize (slotList.size() * 2); }
}

void Renderer::layout (juce::Rectangle<float> a)
{
    rects.assign (slotList.size(), {});
    if (slotList.empty()) return;
    const float H = a.getHeight(), gap = 2.0f;
    const float avail = a.getWidth() - gap * (float) (slotList.size() - 1);
    auto aspectOf = [&] (const Slot& s)
    {
        if (s.under < 0) return kindAspect (s.kind);
        const float a1 = kindAspect (s.kind), a2 = kindAspect (s.under);
        return a1 > 0 && a2 > 0 ? std::max (a1, a2) * 0.5f : 0.0f;
    };
    float fixed = 0, flex = 0;
    for (auto& s : slotList) { const float asp = aspectOf (s); if (asp > 0) fixed += asp * H; else flex += s.flex; }
    float fixScale = 1.0f;
    if (flex > 0 && fixed > avail * 0.8f) fixScale = avail * 0.8f / fixed;
    if (flex <= 0 && fixed > 0) fixScale = avail / fixed;
    const float rest = std::max (0.0f, avail - fixed * fixScale);
    float x = a.getX();
    for (size_t i = 0; i < slotList.size(); ++i)
    {
        const auto& s = slotList[i]; const float asp = aspectOf (s);
        const float w = asp > 0 ? asp * H * fixScale : rest * s.flex / std::max (0.001f, flex);
        auto& r = rects[i]; r.all = { x, a.getY(), w, H };
        if (s.under >= 0) { r.top = r.all.withHeight (std::floor (H * 0.5f) - 1); r.bottom = r.all.withTrimmedTop (std::floor (H * 0.5f) + 1); }
        else r.top = r.all;
        x += w + gap;
    }
    if (! rects.empty()) rects.back().all.setRight (a.getRight()), rects.back().top.setRight (a.getRight()), rects.back().bottom.setRight (a.getRight());
}

int Renderer::slotAt (juce::Point<float> p, int* part) const
{
    for (size_t i = 0; i < rects.size(); ++i)
        if (rects[i].all.expanded (1, 0).contains (p))
        {
            if (part) *part = slotList[i].under >= 0 && p.y >= rects[i].bottom.getY() ? 1 : 0;
            return (int) i;
        }
    return -1;
}
float Renderer::boundaryNear (float x, int& left) const
{
    float best = 1e9f; left = -1;
    for (size_t i = 0; i + 1 < rects.size(); ++i) { const float d = std::abs (x - (rects[i].all.getRight() + 1)); if (d < best) { best = d; left = (int) i; } }
    return best;
}

void Renderer::tag (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, int corner, float scale, int row)
{
    const float fh = fontFor (r.getHeight() * (r.getHeight() < 70 ? 1.3f : 1.0f)) * scale;
    auto f = vtc::Fonts::get().num (fh);
    const float w = juce::GlyphArrangement::getStringWidth (f, t) + fh * 0.7f, h = fh + 4.0f, m = 4.0f;
    const float x = (corner == 1 || corner == 3) ? r.getRight() - m - w : r.getX() + m;
    const float y = (corner >= 2) ? r.getBottom() - m - h - row * (h + 3) : r.getY() + m + row * (h + 3);
    g.setColour (P().tagBg.withAlpha (0.92f)); g.fillRoundedRectangle (x, y, w, h, 2.0f);
    g.setColour (P().tagText); g.setFont (f); g.drawText (t, juce::Rectangle<float> (x, y, w, h), juce::Justification::centred, false);
}

void Renderer::paint (juce::Graphics& g, float bgAlpha)
{
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    dt = lastT > 0 ? juce::jlimit (0.001, 0.1, now - lastT) : 1.0 / 60; lastT = now;
    if (states.size() != slotList.size() * 2) { states.clear(); states.resize (slotList.size() * 2); }
    juce::ignoreUnused (bgAlpha);
    for (size_t i = 0; i < slotList.size() && i < rects.size(); ++i)
    {
        const auto& s = slotList[i]; const auto& r = rects[i];
        if (r.all.getWidth() < 4) continue;
        { juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (r.top.toNearestInt()); draw (g, s.kind, r.top, states[i * 2]); }
        if (s.under >= 0)
        {
            { juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (r.bottom.toNearestInt()); draw (g, s.under, r.bottom, states[i * 2 + 1]); }
            g.setColour (P().bg.darker (0.6f)); g.fillRect (r.all.getX(), r.top.getBottom(), r.all.getWidth(), r.bottom.getY() - r.top.getBottom());
        }
        if (i + 1 < slotList.size()) { g.setColour (P().bg.darker (0.6f).withAlpha (0.9f)); g.fillRect (r.all.getRight(), r.all.getY(), 2.0f, r.all.getHeight()); }
    }
    // the name of what's under the mouse, only then
    if (hovering && ! editing)
    {
        int part = 0; const int i = slotAt (hoverPt, &part);
        if (i >= 0)
        {
            const int k = part == 1 ? slotList[(size_t) i].under : slotList[(size_t) i].kind;
            tag (g, kindName (k), part == 1 ? rects[(size_t) i].bottom : rects[(size_t) i].top, k == Levels || k == Pulse || k == Loudness || k == Bass ? 2 : 0, 0.85f);
        }
    }
    if (editing)
    {
        for (size_t i = 0; i < rects.size(); ++i)
        {
            const auto& s = slotList[i]; const auto& r = rects[i];
            g.setColour (P().bg.withAlpha (0.55f)); g.fillRect (r.all);
            g.setColour (P().tagBg.withAlpha (0.7f)); g.drawRect (r.all.reduced (1), 1.0f);
            auto name = [&] (int k, juce::Rectangle<float> rr)
            {
                g.setFont (vtc::Fonts::get().title (juce::jlimit (9.0f, 13.0f, rr.getHeight() * 0.22f))); g.setColour (P().tagBg);
                g.drawFittedText (kindName (k), rr.reduced (4).toNearestInt(), juce::Justification::centred, 2, 0.8f);
            };
            name (s.kind, r.top);
            if (s.under >= 0) { g.setColour (P().tagBg.withAlpha (0.4f)); g.fillRect (r.all.getX() + 6, r.top.getBottom(), r.all.getWidth() - 12, 1.0f); name (s.under, r.bottom); }
            if (i + 1 < rects.size())   // the grip between two: drag to resize
            {
                const float bx = r.all.getRight() + 1, cy = r.all.getCentreY();
                g.setColour (P().tagBg); g.fillRoundedRectangle (bx - 2, cy - 10, 4, 20, 2);
            }
        }
    }
}

void Renderer::draw (juce::Graphics& g, int kind, juce::Rectangle<float> r, State& s)
{
    switch (kind)
    {
        case Levels:       levels (g, r, s); break;
        case Spectrum:     spectrum (g, r, s, false); break;
        case SpectrumHeat: spectrum (g, r, s, true); break;
        case Bass:         bass (g, r, s); break;
        case Waterfall:    spectro (g, r, s, true); break;
        case Spectrogram:  spectro (g, r, s, false); break;
        case Waveform:     waveform (g, r, s, 2.0); break;
        case Overview:     waveform (g, r, s, 14.0); break;
        case Scope:        scope (g, r, s); break;
        case Gonio:        gonio (g, r, s, false); break;
        case Polar:        gonio (g, r, s, true); break;
        case VU:           vu (g, r, s); break;
        case Loudness:     loudness (g, r, s); break;
        case Pulse:        pulseTrace (g, r, s); break;
        case Tonal:        tonal (g, r, s); break;
        case Phosphor:     phosphor (g, r, s); break;
        case Cone:         cone (g, r, s); break;
        case StereoBands:  stereoBands (g, r, s); break;
        case BeatGrid:     beatGrid (g, r, s); break;
        case StereoSpectro: stereoSpectro (g, r, s); break;
        default: break;
    }
}

//============================================================================== LEVELS
void Renderer::levels (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& e = eng;
    const int N = juce::jlimit (256, Engine::kScope - 1, (int) (e.sampleRate() * 0.05));
    double pl = 0, pr = 0, ql = 0, qr = 0;
    for (int i = 0; i < N; ++i)
    {
        const auto k = (size_t) ((e.scWritten - 1 - i) & (Engine::kScope - 1));
        const double l = e.scL[k], rr = e.scR[k];
        pl = std::max (pl, std::abs (l)); pr = std::max (pr, std::abs (rr)); ql += l * l; qr += rr * rr;
    }
    const float dbPL = (float) (20 * std::log10 (pl + 1e-9)), dbPR = (float) (20 * std::log10 (pr + 1e-9));
    const float dbRL = (float) (10 * std::log10 (ql / N + 1e-12)), dbRR = (float) (10 * std::log10 (qr / N + 1e-12));
    const float k = (float) std::min (1.0, dt * 14.0);
    s.a += (dbRL - s.a) * k; s.b += (dbRR - s.b) * k;
    s.pkA = std::max (dbPL, s.pkA - (float) (30 * dt)); s.pkB = std::max (dbPR, s.pkB - (float) (30 * dt));
    auto hold = [&] (float v, float& h, float& t) { if (v >= h) { h = v; t = 0; } else { t += (float) dt; if (t > 1.2f) h -= (float) (20 * dt); } };
    hold (dbPL, s.holdA, s.holdTA); hold (dbPR, s.holdB, s.holdTB);

    const float H = r.getHeight(), fs = fontFor (H);
    const float y0 = r.getY() + std::max (4.0f, H * 0.06f), y1 = r.getBottom() - 2;
    auto Y = [&] (float db) { return y0 + (y1 - y0) * juce::jlimit (0.0f, 1.0f, -db / 60.0f); };
    float x = r.getX() + 4;
    if (H >= 60)
    {
        g.setFont (vtc::Fonts::get().body (fs * 0.85f)); g.setColour (P().ghost);
        for (int d : { 0, 6, 12, 24, 36, 50 }) g.drawText (juce::String (d), juce::Rectangle<float> (x, Y ((float) -d) - fs * 0.5f, fs * 1.5f, fs), juce::Justification::centredRight, false);
        x += fs * 1.5f + 4;
    }
    const float bw = juce::jlimit (5.0f, 16.0f, H * 0.11f);
    auto bar = [&] (float bx, float rms, float pk, float hd)
    {
        juce::Rectangle<float> tr (bx, y0, bw, y1 - y0);
        g.setColour (P().level.withAlpha (0.08f)); g.fillRect (tr);
        g.setColour (P().level.withAlpha (0.45f)); g.fillRect (tr.withTop (Y (pk)));
        g.setColour (P().level); g.fillRect (tr.withTop (Y (rms)));
        if (hd > -59) { g.setColour (hd > -0.1f ? juce::Colour (vtc::alert) : P().level.brighter (0.4f)); g.fillRect (bx, Y (hd) - 1, bw, 2.0f); }
        if (pk > -0.1f) { g.setColour (juce::Colour (vtc::alert)); g.fillRect (bx, y0, bw, 3.0f); }
    };
    bar (x, s.a, s.pkA, s.holdA); bar (x + bw + 3, s.b, s.pkB, s.holdB);
    x += bw * 2 + 6;
    const float st = e.meter().shortTerm.load();
    const juce::String unit = H < 70 ? juce::String() : juce::String (" LUFS");
    tag (g, (st > -70 ? ui::num (st, 1) : juce::String ("--")) + unit, juce::Rectangle<float> (x, r.getY(), r.getRight() - x, H), 0);
}

//============================================================================== SPECTRUM
void Renderer::spectrum (juce::Graphics& g, juce::Rectangle<float> r, State& s, bool heat)
{
    auto& e = eng; const int W = std::max (8, (int) r.getWidth()); const float H = r.getHeight();
    auto fx = [&] (double x) { return 20.0 * std::pow (1000.0, x / W); };
    if ((int) s.sm.size() != W)
    {
        s.sm.assign ((size_t) W, -120.0f); s.ghost.assign ((size_t) W, -120.0f); s.rowLo.resize ((size_t) W); s.rowHi.resize ((size_t) W);
        for (int x = 0; x < W; ++x) { s.rowLo[(size_t) x] = (float) Engine::hzRow (fx (x)); s.rowHi[(size_t) x] = (float) Engine::hzRow (fx (x + 1)); }
    }
    auto value = [&] (const std::array<float, Engine::kRows>& v, int x)
    {
        const float lo = s.rowLo[(size_t) x], hi = s.rowHi[(size_t) x];
        double acc = 0; int n = 0;
        if (hi - lo >= 1.0f) { for (int k = std::max (0, (int) lo); k <= std::min (Engine::kRows - 1, (int) hi); ++k) { acc += std::pow (10.0, v[(size_t) k] / 10.0); ++n; } }
        else { const float c = juce::jlimit (0.0f, Engine::kRows - 1.001f, 0.5f * (lo + hi)); const int k = (int) c; const float f = c - k; acc = std::pow (10.0, (v[(size_t) k] * (1 - f) + v[(size_t) k + 1] * f) / 10.0); n = 1; }
        return (float) (10.0 * std::log10 (acc / n + 1e-14) + 4.5 * std::log2 (fx (x + 0.5) / 1000.0));
    };
    const float up = (float) std::min (1.0, dt * 30.0), down = (float) std::min (1.0, dt * 7.0);
    for (int x = 0; x < W; ++x)
    {
        const float v = value (e.spec4Now[0], x); float& m = s.sm[(size_t) x];
        m += (v - m) * (v > m ? up : down);
        s.ghost[(size_t) x] = value (e.spec4[0], x);
    }
    // a little smoothing across, so the highs read as a shape rather than noise
    std::vector<float> sm (s.sm);
    for (int x = 1; x + 1 < W; ++x) sm[(size_t) x] = 0.25f * s.sm[(size_t) x - 1] + 0.5f * s.sm[(size_t) x] + 0.25f * s.sm[(size_t) x + 1];
    const float top = -4.0f, range = 80.0f;
    auto Y = [&] (float db) { return r.getY() + H * juce::jlimit (0.0f, 1.0f, (top - db) / range); };
    // the grid: decades and their steps, a few names
    for (double d = 10; d <= 10000; d *= 10)
        for (int m = 1; m < 10; ++m)
        {
            const double f = d * m; if (f < 20 || f > 20000) continue;
            const float x = r.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * W;
            g.setColour (P().ghost.withAlpha (m == 1 ? 0.22f : 0.08f)); g.fillRect (x, r.getY(), 1.0f, H);
            if (m == 1 && H >= 72 && f >= 100)
            {
                g.setFont (vtc::Fonts::get().body (fontFor (H) * 0.85f)); g.setColour (P().ghost.withAlpha (0.8f));
                g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "kHz" : juce::String ((int) f) + "Hz", juce::Rectangle<float> (x + 3, r.getY() + 2, 60, fontFor (H)), juce::Justification::centredLeft, false);
            }
        }
    juce::Path line, ghost;
    for (int x = 0; x < W; ++x)
    {
        const float px = r.getX() + x + 0.5f;
        if (x == 0) { line.startNewSubPath (px, Y (sm[0])); ghost.startNewSubPath (px, Y (s.ghost[0])); }
        else { line.lineTo (px, Y (sm[(size_t) x])); ghost.lineTo (px, Y (s.ghost[(size_t) x])); }
    }
    juce::Path fill (line); fill.lineTo (r.getRight(), r.getBottom() + 1); fill.lineTo (r.getX(), r.getBottom() + 1); fill.closeSubPath();
    if (heat)
    {
        // HEAT (as on the monitor): where the curve keeps returning glows, under the curve; it fades over ~1.5 s
        const int hw = std::max (8, W / 2), hh = std::max (8, (int) H / 2);
        if (s.img.getWidth() != hw || s.img.getHeight() != hh || (int) s.grid.size() != hw * hh) { s.img = juce::Image (juce::Image::ARGB, hw, hh, true, juce::SoftwareImageType()); s.grid.assign ((size_t) (hw * hh), 0.0f); }
        // in the audio's time (new spectrum columns), so it builds and fades with the music, not with the screen
        if (s.last < 0) s.last = e.sgWritten;
        const double secs = juce::jlimit (0.0, 0.5, (double) (e.sgWritten - s.last) / std::max (1.0, e.colsPerSec)); s.last = e.sgWritten;
        const float k = (float) std::exp (-secs / 1.5); for (auto& v : s.grid) v *= k;
        const float w = (float) (secs * 60.0);
        for (int i = 0; i < hw; ++i)
        {
            const float yv = juce::jlimit (0.0f, 1.0f, (top - sm[(size_t) std::min (W - 1, i * 2)]) / range) * (hh - 1);
            const int j = (int) yv; const float fr = yv - j;
            s.grid[(size_t) (j * hw + i)] += (1.0f - fr) * w; if (j + 1 < hh) s.grid[(size_t) ((j + 1) * hw + i)] += fr * w;
            const float depth = hh * 0.22f;
            for (int jj = j + 1; jj < hh; ++jj) s.grid[(size_t) (jj * hw + i)] += w * 0.12f * std::exp (-(jj - yv) / depth);
        }
        const auto& lut = heatLut();
        {
            juce::Image::BitmapData bd (s.img, juce::Image::BitmapData::writeOnly);
            for (int j = 0; j < hh; ++j)
                for (int i = 0; i < hw; ++i)
                {
                    const float v = 1.0f - std::exp (-s.grid[(size_t) (j * hw + i)] * 0.3f);
                    bd.setPixelColour (i, j, lut[(size_t) juce::jlimit (0, 255, (int) (v * 255.0f))].withAlpha (std::min (1.0f, v * 1.4f)));
                }
        }
        // under the line only
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (fill);
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.setOpacity (1.0f);   // (images draw at the current colour's opacity)
        g.drawImage (s.img, r, juce::RectanglePlacement::stretchToFit);
    }
    else
    {
        juce::ColourGradient cg (P().fill.withAlpha (0.5f), 0, r.getY() + H * 0.15f, P().fill.withAlpha (0.03f), 0, r.getBottom(), false);
        g.setGradientFill (cg); g.fillPath (fill);
    }
    g.setColour (P().ghost.withAlpha (0.85f)); g.strokePath (ghost, juce::PathStrokeType (1.0f));
    if (const auto* rf = e.ref())   // the reference, level-matched, dashed
    {
        const float off = e.meter().integrated.load() > -70 && rf->integrated > -70 ? e.meter().integrated.load() - rf->integrated : 0.0f;
        juce::Path rp; std::array<float, Engine::kRows> tmp; for (int k = 0; k < Engine::kRows; ++k) tmp[(size_t) k] = rf->specMid[(size_t) k] + off;
        for (int x = 0; x < W; x += 2) { const float px = r.getX() + x, py = Y (value (tmp, x)); if (x == 0) rp.startNewSubPath (px, py); else rp.lineTo (px, py); }
        juce::Path d; const float dl[] = { 5, 4 }; juce::PathStrokeType (1.2f).createDashedStroke (d, rp, dl, 2);
        g.setColour (P().line.withAlpha (0.8f)); g.fillPath (d);
    }
    const auto lc = heat ? P().accent : P().line;
    g.setColour (lc.withAlpha (0.2f)); g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (lc); g.strokePath (line, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // the reading under the mouse
    if (hovering && r.contains (hoverPt) && ! editing)
    {
        const int x = juce::jlimit (0, W - 1, (int) (hoverPt.x - r.getX())); const double f = fx (x + 0.5);
        const float db = sm[(size_t) x] - (float) (4.5 * std::log2 (f / 1000.0));
        int cents = 0; const auto note = ui::noteText (f, &cents);
        g.setColour (P().tagBg.withAlpha (0.5f)); g.fillRect (r.getX() + x, r.getY(), 1.0f, H);
        const juce::String t = ui::num (db, 1) + "dB | " + ui::hzText (f) + " | " + note + " " + (cents >= 0 ? "+" : "") + juce::String (cents) + " ct";
        const float tw = juce::GlyphArrangement::getStringWidth (vtc::Fonts::get().num (fontFor (H)), t) + 20;
        tag (g, t, juce::Rectangle<float> (x + tw > W ? r.getX() + x - tw : r.getX() + x, r.getY() + H * 0.3f, tw, H * 0.7f), 0);
    }
}

//============================================================================== BASS NOTES
void Renderer::bass (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& e = eng; const int n0 = 16, n1 = 63, N = n1 - n0 + 1;   // E0 .. D#4 (20.6 - 311 Hz)
    if ((int) s.sm.size() != N) s.sm.assign ((size_t) N, -120.0f);
    const float up = (float) std::min (1.0, dt * 25.0), down = (float) std::min (1.0, dt * 6.0);
    int best = 0;
    for (int i = 0; i < N; ++i)
    {
        const double f = 440.0 * std::pow (2.0, (n0 + i - 69) / 12.0);
        const int k0 = (int) Engine::hzRow (f * std::pow (2.0, -1.0 / 24)), k1 = std::max (k0, (int) Engine::hzRow (f * std::pow (2.0, 1.0 / 24)));
        float v = -120; for (int k = k0; k <= k1; ++k) v = std::max (v, e.spec4Now[0][(size_t) juce::jlimit (0, Engine::kRows - 1, k)]);
        float& m = s.sm[(size_t) i]; m += (v - m) * (v > m ? up : down);
        if (m > s.sm[(size_t) best]) best = i;
    }
    const float H = r.getHeight(), bw = r.getWidth() / N;
    const float topDb = s.sm[(size_t) best] + 3.0f;
    const auto& h = P().heat;
    for (int i = 0; i < N; ++i)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (s.sm[(size_t) i] - (topDb - 48.0f)) / 48.0f);
        const float bh = std::max (1.0f, t * (H - 6));
        const int pc = (n0 + i) % 12; const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        auto c = i == best && t > 0.3f ? P().accent : h[2].interpolatedWith (h[4], t);
        g.setColour (black ? c.withMultipliedBrightness (0.7f) : c);
        g.fillRect (r.getX() + i * bw + 0.5f, r.getBottom() - bh, std::max (1.0f, bw - 1.5f), bh);
        if (pc == 4 && H >= 60) { g.setColour (P().ghost.withAlpha (0.35f)); g.fillRect (r.getX() + i * bw, r.getY(), 1.0f, H); }   // the E's
    }
    if (e.lab.bassDb > -50 && e.lab.bassHz > 0)
    {
        int cents = 0; const auto note = ui::noteText (e.lab.bassHz, &cents);
        tag (g, note + " " + (cents >= 0 ? "+" : "") + juce::String (cents) + " ct", r, 1);
    }
}

//============================================================================== WATERFALL and SPECTROGRAM
void Renderer::spectro (juce::Graphics& g, juce::Rectangle<float> r, State& s, bool fall)
{
    // both run frequency across (lows left, highs right), as the reference does: harmonics read as lines.
    // WATERFALL: the newest at the top, falling. SPECTROGRAM: the newest at the bottom, rising.
    auto& e = eng; const int W = std::max (4, (int) r.getWidth()), H = std::max (4, (int) r.getHeight());
    const auto& lut = heatLut();
    if (s.img.getWidth() != W || s.img.getHeight() != H)
    {
        s.img = juce::Image (juce::Image::RGB, W, H, false, juce::SoftwareImageType()); s.img.clear (s.img.getBounds(), P().heat[0]);
        s.rowLo.resize ((size_t) W); s.rowHi.resize ((size_t) W); s.ghost.resize ((size_t) W); s.sm.assign ((size_t) W, 0.0f); s.ghost2.clear();
        for (int i = 0; i < W; ++i)
        {
            const double f0 = 20.0 * std::pow (1000.0, (double) i / W), f1 = 20.0 * std::pow (1000.0, (double) (i + 1) / W);
            s.rowLo[(size_t) i] = (float) Engine::hzRow (f0); s.rowHi[(size_t) i] = (float) Engine::hzRow (f1);
            s.ghost[(size_t) i] = (float) (3.0 * std::log2 (std::sqrt (f0 * f1) / 1000.0));   // the tilt, so the highs show
        }
        s.last = std::max<juce::int64> (0, e.sgWritten - H);
    }
    const juce::int64 fresh = e.sgWritten - s.last;
    if (fresh > 0)
    {
        const int k = (int) std::min<juce::int64> (fresh, H);
        if (fall) s.img.moveImageSection (0, k, 0, 0, W, H - k); else s.img.moveImageSection (0, 0, 0, k, W, H - k);
        juce::Image::BitmapData bd (s.img, juce::Image::BitmapData::writeOnly);
        auto& db = s.sm;
        const float bassEnd = (float) Engine::hzRow (200.0);
        static thread_local std::vector<float> bassWt; bassWt.resize ((size_t) W);
        for (int i = 0; i < W; ++i) bassWt[(size_t) i] = (float) juce::jlimit (0.0, 1.0, (400.0 - 20.0 * std::pow (1000.0, (i + 0.5) / W)) / 200.0);
        // how far one FFT peak spreads (its main lobe), in pixels at each frequency: the lows need a wider search
        const double lobeHz = 2.0 * e.sampleRate() / (double) (1 << e.fftOrder), pxPerOct = W / std::log2 (1000.0);
        if ((int) s.ghost2.size() != W) { s.ghost2.resize ((size_t) W); for (int i = 0; i < W; ++i) s.ghost2[(size_t) i] = (float) juce::jlimit (2.0, 48.0, lobeHz / (20.0 * std::pow (1000.0, (i + 0.5) / W) * std::log (2.0)) * pxPerOct * 0.6); }
        for (int j = 0; j < k; ++j)
        {
            const juce::int64 c = e.sgWritten - 1 - j;
            if (c < 0 || c < e.sgWritten - Engine::kCols) continue;
            const auto* col = e.sgCol (c);
            for (int i = 0; i < W; ++i)
            {
                const float lo = s.rowLo[(size_t) i], hi = s.rowHi[(size_t) i];
                float b = 0;
                if (hi - lo >= 1.0f) { for (int q = std::max (0, (int) lo); q <= std::min (Engine::kRows - 1, (int) hi); ++q) b = std::max (b, (float) col[q]); }
                else { const float cc = juce::jlimit (0.0f, Engine::kRows - 1.001f, 0.5f * (lo + hi)); const int q = (int) cc; b = col[q] + (col[q + 1] - col[q]) * (cc - q); }
                db[(size_t) i] = b * 0.5f - 127.5f + s.ghost[(size_t) i];
            }
            // bass focus: the lows lifted so their loudest note reaches near the top (smoothed), their slopes sunk deeper
            float bm = -200; for (int i = 0; i < W; ++i) if (s.rowHi[(size_t) i] <= bassEnd) bm = std::max (bm, db[(size_t) i]);
            if (bm > -86.0f) s.pos += 0.08f * (juce::jlimit (0.0f, 20.0f, -15.0f - bm) - s.pos);
            for (int i = 0; i < W; ++i) db[(size_t) i] += s.pos * bassWt[(size_t) i];
            const int y = fall ? j : H - 1 - j;
            for (int i = 0; i < W; ++i)
            {
                // sharp lines: a peak keeps its level, its slopes sink, so the partials stand out of the wash
                float v = db[(size_t) i]; bool peak = true; const int rad = (int) s.ghost2[(size_t) i];
                for (int d = -rad; d <= rad && peak; ++d) { const int q = i + d; if (d != 0 && q >= 0 && q < W && db[(size_t) q] > v) peak = false; }
                if (! peak) v -= 18.0f + 12.0f * bassWt[(size_t) i];
                const float t = std::pow (juce::jlimit (0.0f, 1.0f, (v + 92.0f) / 80.0f), 1.8f);
                bd.setPixelColour (i, y, lut[(size_t) (t * 255.0f)]);
            }
        }
        s.last = e.sgWritten;
    }
    g.setOpacity (1.0f); g.drawImageAt (s.img, (int) r.getX(), (int) r.getY());
}

//============================================================================== WAVEFORM
void Renderer::waveform (juce::Graphics& g, juce::Rectangle<float> r, State& s, double seconds)
{
    auto& e = eng; const int W = std::max (4, (int) r.getWidth()); const float H = r.getHeight(), cy = r.getCentreY();
    const double cps = e.sampleRate() / std::max (1, e.colLen), cpp = seconds * cps / W;
    const juce::int64 end = e.waveWritten, pNew = (juce::int64) std::floor ((double) end / cpp);
    const auto* w = P().wave;
    struct Px { float lo, hi, rms, tone; bool any; };
    static thread_local std::vector<Px> px; px.assign ((size_t) W, { 0, 0, 0, 0, false });
    float tMin = 1, tMax = 0;
    for (int x = 0; x < W; ++x)
    {
        // buckets fixed to absolute positions (not to the newest column), so a pixel's content doesn't change as it scrolls
        const juce::int64 A = pNew - (W - 1 - x);
        const juce::int64 c0 = (juce::int64) std::floor ((double) A * cpp), c1 = std::min (end, std::max (c0 + 1, (juce::int64) std::floor ((double) (A + 1) * cpp)));
        auto& q = px[(size_t) x]; double eL = 0, eM = 0, eH = 0, sq = 0; int n = 0;
        for (juce::int64 c = c0; c < c1; ++c)
        {
            if (c < 0 || c <= end - Engine::kWave) continue;
            const auto& col = e.waveAt (c); q.lo = std::min (q.lo, col.lo[2]); q.hi = std::max (q.hi, col.hi[2]);
            eL += col.eLow; eM += col.eMid; eH += col.eHigh; sq += (double) col.rms * col.rms; ++n; q.any = true;
        }
        if (! q.any) continue;
        q.rms = (float) std::sqrt (sq / n);
        // the tone: 0 = all lows .. 1 = all highs (energies on a curve, so the mids and highs get their share)
        const double a = std::sqrt (eL), b = std::sqrt (eM) * 1.6, cc = std::sqrt (eH) * 2.6, t = a + b + cc + 1e-12;
        q.tone = (float) ((0.5 * b + cc) / t);
        tMin = std::min (tMin, q.tone); tMax = std::max (tMax, q.tone);
    }
    {   // the tone over ~7 px, so neighbouring pixels don't flicker between colours as it scrolls
        static thread_local std::vector<float> t2; t2.resize ((size_t) W);
        for (int x = 0; x < W; ++x)
        {
            float acc = 0, ws = 0;
            for (int d = -3; d <= 3; ++d) { const int q = x + d; if (q < 0 || q >= W || ! px[(size_t) q].any) continue; const float w = 1.0f - std::abs (d) * 0.22f; acc += w * px[(size_t) q].tone; ws += w; }
            t2[(size_t) x] = ws > 0 ? acc / ws : px[(size_t) x].tone;
        }
        for (int x = 0; x < W; ++x) px[(size_t) x].tone = t2[(size_t) x];
    }
    // the colours stretched over what is on screen now, so the hits, the bass and the hats read apart
    if (s.b < 0) { s.a = tMin; s.b = tMax; }
    s.a += ((tMin) - s.a) * (float) std::min (1.0, dt * 2.0); s.b += ((tMax) - s.b) * (float) std::min (1.0, dt * 2.0);
    const float lo = std::min (s.a, s.b - 0.05f), span = std::max (0.08f, s.b - lo);
    auto shape = [] (float v) { return (v < 0 ? -1.0f : 1.0f) * std::pow (std::abs (v), 0.85f); };
    for (int x = 0; x < W; ++x)
    {
        const auto& q = px[(size_t) x]; if (! q.any) continue;
        const float t = juce::jlimit (0.0f, 1.0f, (q.tone - lo) / span) * 2.0f;
        const auto col = t < 1 ? w[0].interpolatedWith (w[1], t) : w[1].interpolatedWith (w[2], t - 1);
        const float yT = cy - shape (q.hi) * H * 0.48f, yB = cy - shape (q.lo) * H * 0.48f;
        g.setColour (col.withAlpha (0.78f)); g.fillRect (r.getX() + x, yT, 1.0f, std::max (1.0f, yB - yT));
        const float rh = shape (q.rms) * H * 0.48f;   // the body: brighter, inside
        g.setColour (col.brighter (0.45f)); g.fillRect (r.getX() + x, cy - rh, 1.0f, std::max (1.0f, rh * 2));
    }
}

//============================================================================== OSCILLOSCOPE
void Renderer::scope (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& e = eng; const int span = juce::jlimit (256, 4096, (int) (e.sampleRate() * 0.024));
    auto mid = [&] (juce::int64 i) { const auto k = (size_t) (i & (Engine::kScope - 1)); return 0.5f * (e.scL[k] + e.scR[k]); };
    const juce::int64 end = e.scWritten;
    juce::int64 start = end - span; float bestSlope = 0;
    for (juce::int64 i = end - span - 1; i > end - span - 3000 && i > 1; --i)
    {
        const float a = mid (i - 1), b = mid (i);
        if (a < 0 && b >= 0 && b - a > bestSlope) { bestSlope = b - a; start = i; }
    }
    float pk = 0.02f; for (int i = 0; i < span; ++i) pk = std::max (pk, std::abs (mid (start + i)));
    const float target = 0.44f * r.getHeight() / pk;
    s.gain += (target - s.gain) * (float) std::min (1.0, dt * (target < s.gain ? 8.0 : 2.0));
    const int W = std::max (4, (int) r.getWidth());
    juce::Path p;
    for (int x = 0; x < W; ++x)
    {
        const float v = mid (start + (juce::int64) ((double) x * span / W));
        const float px = r.getX() + x, py = r.getCentreY() - v * s.gain;
        if (x == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.setColour (P().ghost.withAlpha (0.18f)); g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
    g.setColour (P().line.withAlpha (0.18f)); g.strokePath (p, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (P().line); g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//============================================================================== GONIOMETER and POLAR
void Renderer::gonio (juce::Graphics& g, juce::Rectangle<float> r, State& s, bool polar)
{
    auto& e = eng; const int W = std::max (4, (int) r.getWidth()), H = std::max (4, (int) r.getHeight());
    if (s.img.getWidth() != W || s.img.getHeight() != H) { s.img = juce::Image (juce::Image::ARGB, W, H, true, juce::SoftwareImageType()); s.lastSc = e.scWritten; }
    // the trail fades with the audio's time (paused: it holds still, like the waveform)
    const juce::int64 end = e.scWritten; const double newSec = (double) (end - s.lastSc) / std::max (1.0, e.sampleRate());
    if (newSec > 0) s.img.multiplyAllAlphas ((float) std::exp (-std::min (0.5, newSec) / 0.25));
    const juce::int64 from = std::max (s.lastSc, end - 2048); s.lastSc = end;
    float pk = 0;
    for (juce::int64 i = from; i < end; ++i) { const auto k = (size_t) (i & (Engine::kScope - 1)); pk = std::max ({ pk, std::abs (e.scL[k]), std::abs (e.scR[k]) }); }
    s.pos = std::max (pk, s.pos * (float) std::exp (-dt / 1.5));
    const float side = polar ? std::min ((float) W * 0.5f, (float) H) * 0.95f : std::min (W, H) * 0.46f;
    const float scale = side / std::max (0.03f, s.pos * 1.25f);
    const float cx = W * 0.5f, cy = polar ? H - 2.0f : H * 0.5f;
    {
        juce::Graphics ig (s.img);
        const auto& lut = heatLut(); const float dsz = juce::jlimit (2.0f, 3.5f, H / 40.0f);
        const int stride = (int) std::max<juce::int64> (1, (end - from) / 900);
        for (juce::int64 i = from; i < end; i += stride)
        {
            const auto k = (size_t) (i & (Engine::kScope - 1)); const float l = e.scL[k], rr = e.scR[k];
            float m = (l + rr) * 0.7071f, sd = (rr - l) * 0.7071f;
            if (! polar) { ig.setColour (P().dot); ig.fillEllipse (cx + sd * scale - dsz * 0.5f, cy - m * scale - dsz * 0.5f, dsz, dsz); continue; }
            if (m < 0) { m = -m; sd = -sd; }
            const float rad = std::sqrt (m * m + sd * sd) * scale, th = std::atan2 (sd, m);
            const float t = juce::jlimit (0.0f, 1.0f, rad / side);
            ig.setColour (lut[(size_t) (140 + t * 115)]); ig.fillRect (cx + rad * std::sin (th) - 1, cy - rad * std::cos (th) - 1, 2.2f, 2.2f);
        }
    }
    const auto gc = P().ghost.withAlpha (0.3f); g.setColour (gc);
    const float ox = r.getX(), oy = r.getY();
    if (polar)
    {
        for (float f : { 0.33f, 0.66f, 1.0f }) { juce::Path a; a.addCentredArc (ox + cx, oy + cy, side * f, side * f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true); g.strokePath (a, juce::PathStrokeType (1.0f)); }
        for (float a : { -0.785f, 0.0f, 0.785f }) g.drawLine (ox + cx, oy + cy, ox + cx + side * std::sin (a), oy + cy - side * std::cos (a), 1.0f);
    }
    else
    {
        g.drawEllipse (ox + cx - side, oy + cy - side, side * 2, side * 2, 1.0f);
        const float d = side * 0.7071f;
        g.drawLine (ox + cx - d, oy + cy - d, ox + cx + d, oy + cy + d, 1.0f); g.drawLine (ox + cx - d, oy + cy + d, ox + cx + d, oy + cy - d, 1.0f);
        juce::Path dia; dia.startNewSubPath (ox + cx, oy + cy - side); dia.lineTo (ox + cx + side, oy + cy); dia.lineTo (ox + cx, oy + cy + side); dia.lineTo (ox + cx - side, oy + cy); dia.closeSubPath();
        g.setColour (P().ghost.withAlpha (0.16f)); g.strokePath (dia, juce::PathStrokeType (1.0f));
    }
    g.setOpacity (1.0f); g.drawImageAt (s.img, (int) r.getX(), (int) r.getY());
}

//============================================================================== VU
void Renderer::vu (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& e = eng; const float H = r.getHeight(), fs = fontFor (H);
    const float raw = 0.5f * (e.vuL + e.vuR);
    s.holdA = std::max (raw, s.holdA - (float) (0.4 * dt));          // the recent loud level (dBFS), falling slowly
    const float zero = std::max (-18.0f, s.holdA - 3.0f);           // 0 VU: 3 dB under it, never under -18 dBFS
    const float vuNow = raw - zero;
    const float ref = std::pow (10.0f, 3.0f / 20.0f);
    auto P0 = [&] (float v) { return juce::jlimit (0.0f, 1.06f, std::pow (10.0f, v / 20.0f) / ref); };
    const float target = P0 (vuNow);
    s.vel += (float) (((target - s.pos) * 170.0f - s.vel * 20.0f) * dt); s.pos += (float) (s.vel * dt);
    const juce::Point<float> pivot (r.getCentreX(), r.getBottom() + H * 0.62f);
    const float R = H * 1.32f, span = 0.66f;
    auto ang = [&] (float p) { return -span + 2 * span * p; };
    auto at = [&] (float p, float rad) { const float a = ang (p); return pivot + juce::Point<float> (rad * std::sin (a), -rad * std::cos (a)); };
    juce::Path arc; arc.addCentredArc (pivot.x, pivot.y, R, R, 0, ang (0), ang (P0 (0)), true);
    g.setColour (P().line); g.strokePath (arc, juce::PathStrokeType (1.5f));
    juce::Path red; red.addCentredArc (pivot.x, pivot.y, R + 1.5f, R + 1.5f, 0, ang (P0 (0)), ang (1.0f), true);
    g.setColour (juce::Colour (vtc::alert)); g.strokePath (red, juce::PathStrokeType (4.0f));
    g.setFont (vtc::Fonts::get().num (fs));
    for (int d : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
    {
        const float p = P0 ((float) d); const auto c = d > 0 ? juce::Colour (vtc::alert) : P().line;
        g.setColour (c); g.drawLine ({ at (p, R), at (p, R + H * 0.07f) }, 1.5f);
        if (H >= 56) { const auto t = at (p, R + H * 0.17f); g.drawText (juce::String (std::abs (d)), juce::Rectangle<float> (fs * 2, fs).withCentre (t), juce::Justification::centred, false); }
    }
    if (H >= 72)
    {
        g.setFont (vtc::Fonts::get().body (fs * 0.8f));
        for (int pc : { 0, 20, 40, 60, 80, 100 })
        {
            const float p = P0 (0) * pc / 100.0f;
            g.setColour (P().line); g.fillEllipse (juce::Rectangle<float> (3.5f, 3.5f).withCentre (at (p, R - H * 0.08f)));
            g.setColour (P().ghost); g.drawText (juce::String (pc), juce::Rectangle<float> (fs * 2.4f, fs).withCentre (at (p, R - H * 0.2f)), juce::Justification::centred, false);
        }
    }
    g.setColour (P().needle.withAlpha (0.25f)); g.drawLine ({ pivot, at (s.pos, R + H * 0.1f) }, 4.0f);
    g.setColour (P().needle); g.drawLine ({ pivot, at (s.pos, R + H * 0.1f) }, 1.8f);
}

//============================================================================== LOUDNESS
void Renderer::loudness (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& e = eng; const float H = r.getHeight();
    s.histClock += dt;
    while (s.histClock >= 1.0 / 30) { s.histClock -= 1.0 / 30; s.hist.push_back (e.meter().momentary.load()); }
    while (s.hist.size() > 600) s.hist.pop_front();
    const float top = -3.0f, bottom = -36.0f, target = -14.0f;
    auto Y = [&] (float v) { return r.getY() + H * juce::jlimit (0.0f, 1.0f, (top - v) / (top - bottom)); };
    juce::Path p; const int n = (int) s.hist.size();
    for (int i = 0; i < n; ++i) { const float x = r.getRight() - (n - 1 - i) * r.getWidth() / 599.0f, y = Y (s.hist[(size_t) i]); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
    const float ty = Y (target);
    juce::Path fill (p); if (n > 1) { fill.lineTo (r.getRight(), r.getBottom() + 1); fill.lineTo (r.getRight() - (n - 1) * r.getWidth() / 599.0f, r.getBottom() + 1); fill.closeSubPath(); }
    const Colour over (0xffffc845);
    for (int pass = 0; pass < 2; ++pass)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion ((pass == 0 ? r.withTop (ty) : r.withBottom (ty)).toNearestInt());
        const auto c = pass == 0 ? P().line : over;
        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.35f), 0, ty, c.withAlpha (0.02f), 0, r.getBottom(), false)); g.fillPath (fill);
        g.setColour (c.withAlpha (0.2f)); g.strokePath (p, juce::PathStrokeType (4.0f));
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.5f));
    }
    juce::Path tl; tl.startNewSubPath (r.getX(), ty); tl.lineTo (r.getRight(), ty);
    juce::Path d; const float dl[] = { 4, 4 }; juce::PathStrokeType (1.0f).createDashedStroke (d, tl, dl, 2);
    g.setColour (P().ghost.withAlpha (0.7f)); g.fillPath (d);
    const float in = e.meter().integrated.load();
    tag (g, in > -70 ? ui::num (in, 1) + " LUFS I" : juce::String ("-- LUFS I"), r, 1);
}

//============================================================================== PULSE
void Renderer::pulseTrace (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    juce::ignoreUnused (s);
    auto& e = eng; const double tNow = e.now() / std::max (1.0, e.sampleRate()), seconds = 3.0;
    auto beat = [] (double dt0)
    {
        auto gs = [] (double x, double mu, double sg, double amp) { return amp * std::exp (-0.5 * ((x - mu) / sg) * ((x - mu) / sg)); };
        return gs (dt0, -0.09, 0.022, 0.12) + gs (dt0, -0.018, 0.007, -0.16) + gs (dt0, 0.0, 0.0075, 1.0) + gs (dt0, 0.02, 0.009, -0.30) + gs (dt0, 0.13, 0.035, 0.22);
    };
    const int n = std::max (32, (int) r.getWidth() * 2);
    juce::Path p;
    for (int i = 0; i < n; ++i)
    {
        const double t = tNow - seconds + seconds * i / (n - 1);
        double v = 0; for (auto& [tk, st] : e.kicks) if (std::abs (t - tk) < 0.3) v += beat (t - tk) * (0.55 + 0.45 * st);
        const float x = r.getX() + r.getWidth() * i / (n - 1), y = r.getY() + r.getHeight() * (0.72f - (float) v * 0.6f);
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    const auto c = P().level;
    g.setColour (c.withAlpha (0.2f)); g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (P().line); g.fillEllipse (juce::Rectangle<float> (4.5f, 4.5f).withCentre (p.getCurrentPosition()));
    const float bpm = e.bpm();
    tag (g, bpm > 0 ? juce::String (juce::roundToInt (bpm)) + " BPM" : juce::String ("-- BPM"), r, 0);
    if (e.keyNow.tonic >= 0) tag (g, juce::String (keyName (e.keyNow)) + "  " + juce::String (camelot (e.keyNow)), r, 0, 0.85f, 1);
}

//============================================================================== TONAL BALANCE (as in TRANSPLANT, without the words)
void Renderer::tonal (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    juce::ignoreUnused (s);
    auto& e = eng; constexpr int N = 160;
    const bool session = e.ltN > 30;
    std::vector<float> v; const bool has = TonalCurve::make ([&] (int k) { return session ? e.ltDb (k) : e.spec4[0][(size_t) k]; }, N, v);
    const float H = r.getHeight(); auto gr = r.reduced (2, std::max (2.0f, H * 0.06f));
    const double f0 = TonalCurve::f0, f1 = TonalCurve::f1, yTop = 36, yBot = -28;
    auto X = [&] (double f) { return gr.getX() + gr.getWidth() * (float) (std::log (f / f0) / std::log (f1 / f0)); };
    auto Y = [&] (double d) { return gr.getY() + gr.getHeight() * (float) ((yTop - juce::jlimit (yBot, yTop, d)) / (yTop - yBot)); };
    for (double f : { 250.0, 2000.0, 6000.0 }) { g.setColour (P().ghost.withAlpha (0.2f)); g.fillRect (X (f), r.getY(), 1.0f, H); }
    constexpr int M = 80; std::array<float, M + 1> bl {}, bh {}, bx {};
    for (int i = 0; i <= M; ++i) { const double f = f0 * std::pow (f1 / f0, i / (double) M); bx[(size_t) i] = X (f); bl[(size_t) i] = TonalCurve::lo (f); bh[(size_t) i] = TonalCurve::hi (f); }
    const auto rc = P().heat[3];
    for (int layer = 0; layer < 5; ++layer)
    {
        const float sc = 1.0f - layer * 0.2f; juce::Path band;
        for (int i = 0; i <= M; ++i) { const float m = 0.5f * (bl[(size_t) i] + bh[(size_t) i]), h = 0.5f * (bh[(size_t) i] - bl[(size_t) i]) * sc; if (i == 0) band.startNewSubPath (bx[0], Y (m + h)); else band.lineTo (bx[(size_t) i], Y (m + h)); }
        for (int i = M; i >= 0; --i) { const float m = 0.5f * (bl[(size_t) i] + bh[(size_t) i]), h = 0.5f * (bh[(size_t) i] - bl[(size_t) i]) * sc; band.lineTo (bx[(size_t) i], Y (m - h)); }
        band.closeSubPath();
        g.setColour (rc.withAlpha (layer == 0 ? 0.10f : 0.07f)); g.fillPath (band);
        if (layer == 0) { g.setColour (rc.withAlpha (0.35f)); g.strokePath (band, juce::PathStrokeType (1.0f)); }
    }
    auto curve = [&] (const std::vector<float>& c, juce::Colour col, float w, bool glow)
    {
        juce::Path p;
        for (int i = 0; i < (int) c.size(); ++i) { const float px = X (TonalCurve::freqAt (i, (int) c.size())), py = Y (c[(size_t) i]); if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py); }
        if (glow) { g.setColour (col.withAlpha (0.2f)); g.strokePath (p, juce::PathStrokeType (w * 3, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
        g.setColour (col); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    if (const auto* rf = e.ref()) { std::vector<float> rv; if (TonalCurve::make ([&] (int k) { return rf->specMid[(size_t) k]; }, N, rv)) curve (rv, P().accent, 1.3f, false); }
    if (has) curve (v, P().line, 1.8f, true);
}

//============================================================================== PHOSPHOR
void Renderer::phosphor (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& e = eng; const float side = std::min (r.getWidth(), r.getHeight()); auto sq = r.withSizeKeepingCentre (side, side);
    const int px = std::max (8, (int) side);
    if (s.img.getWidth() != px) { s.img = juce::Image (juce::Image::ARGB, px, px, true, juce::SoftwareImageType()); s.lastSc = e.scWritten; }
    const juce::int64 end = e.scWritten; const double newSec = (double) (end - s.lastSc) / std::max (1.0, e.sampleRate());
    if (newSec > 0) s.img.multiplyAllAlphas ((float) std::exp (-std::min (0.5, newSec) / 0.12));
    {
        juce::Graphics ig (s.img); juce::Path p; const float R = px * 0.5f;
        float pk = 0.05f; const juce::int64 from = std::max (s.lastSc, end - 2048);
        for (juce::int64 i = from; i < end; ++i) { const auto k = (size_t) (i & (Engine::kScope - 1)); pk = std::max (pk, std::max (std::abs (e.scL[k]), std::abs (e.scR[k]))); }
        s.pos = std::max (pk, s.pos * (float) std::exp (-dt / 2.0)); const float gn = 0.8f / std::max (0.05f, s.pos * 1.2f);
        for (juce::int64 i = from; i < end; ++i)
        {
            const auto k = (size_t) (i & (Engine::kScope - 1)); const float L = e.scL[k], Rr = e.scR[k];
            const float X = R + juce::jlimit (-1.2f, 1.2f, (Rr - L) * 0.7071f * gn) * R * 0.8f, Y = R - juce::jlimit (-1.2f, 1.2f, (L + Rr) * 0.7071f * gn) * R * 0.8f;
            if (i == from) p.startNewSubPath (X, Y); else p.lineTo (X, Y);
        }
        ig.setColour (P().line.withAlpha (0.3f)); ig.strokePath (p, juce::PathStrokeType (1.1f));
        s.lastSc = end;
    }
    g.setColour (P().line.withAlpha (0.07f));
    for (int i = 1; i < 6; ++i) { g.fillRect (sq.getX() + sq.getWidth() * i / 6, sq.getY(), 1.0f, sq.getHeight()); g.fillRect (sq.getX(), sq.getY() + sq.getHeight() * i / 6, sq.getWidth(), 1.0f); }
    s.glow = s.img.rescaled (std::max (4, px / 6), std::max (4, px / 6), juce::Graphics::mediumResamplingQuality);
    g.setOpacity (0.9f); g.drawImage (s.glow, sq.expanded (side * 0.03f), juce::RectanglePlacement::stretchToFit);
    g.setOpacity (1.0f); g.drawImage (s.img, sq, juce::RectanglePlacement::stretchToFit);
    g.setColour (juce::Colours::black.withAlpha (0.16f)); for (float y = r.getY(); y < r.getBottom(); y += 3) g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
}

//============================================================================== SUB CONE
void Renderer::cone (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& x = eng.lab; const auto col = P().accent;
    const float target = x.subPush; s.pos += (float) std::min (1.0, dt * (target > s.pos ? 36.0 : 11.0)) * (target - s.pos);
    const float push = s.pos, side = std::min (r.getWidth(), r.getHeight()) * 0.92f; const auto c = r.getCentre();
    g.setColour (P().bg.brighter (0.12f)); g.fillEllipse (juce::Rectangle<float> (side, side).withCentre (c));
    g.setColour (P().ghost.withAlpha (0.5f)); g.drawEllipse (juce::Rectangle<float> (side, side).withCentre (c), 1.5f);
    const float sur = side * 0.84f * (1.0f + 0.03f * push);
    g.setGradientFill (juce::ColourGradient (P().bg.brighter (0.35f), c.x, c.y - sur * 0.3f, P().bg.darker (0.5f), c.x, c.y + sur * 0.5f, false));
    g.fillEllipse (juce::Rectangle<float> (sur, sur).withCentre (c));
    const float cn = side * 0.70f * (1.0f + 0.10f * push);
    g.setGradientFill (juce::ColourGradient (P().bg.brighter (0.5f).interpolatedWith (col, 0.2f * push), c.x - cn * 0.2f, c.y - cn * 0.3f, P().bg.darker (0.6f), c.x + cn * 0.3f, c.y + cn * 0.45f, true));
    g.fillEllipse (juce::Rectangle<float> (cn, cn).withCentre (c));
    for (int i = 1; i <= 4; ++i) { const float rr = cn * (0.25f + 0.16f * i); g.setColour (P().line.withAlpha (0.05f + 0.05f * push)); g.drawEllipse (juce::Rectangle<float> (rr, rr).withCentre (c), 1.0f); }
    g.setColour (col.withAlpha (0.15f + 0.6f * push)); g.drawEllipse (juce::Rectangle<float> (cn, cn).withCentre (c), 1.5f + 4.0f * push);
    const float cap = side * 0.24f * (1.0f + 0.22f * push);
    g.setGradientFill (juce::ColourGradient (col.withAlpha (0.35f + 0.55f * push).brighter (0.3f), c.x - cap * 0.25f, c.y - cap * 0.3f, col.withAlpha (0.12f), c.x + cap * 0.4f, c.y + cap * 0.5f, true));
    g.fillEllipse (juce::Rectangle<float> (cap, cap).withCentre (c));
}

//============================================================================== STEREO BANDS
void Renderer::stereoBands (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& x = eng.lab;
    if ((int) s.sm.size() != kBands) s.sm.assign ((size_t) kBands, 0.0f);
    const float bw = r.getWidth() / kBands, top = r.getY() + std::max (3.0f, r.getHeight() * 0.06f), H = r.getBottom() - top;
    g.setColour (juce::Colour (vtc::alert).withAlpha (0.06f)); g.fillRect (r.withWidth (bw * 8));   // under ~110 Hz: keep it mono
    for (float v : { 20.0f, 40.0f }) { g.setColour (P().ghost.withAlpha (0.15f)); g.fillRect (r.getX(), r.getBottom() - H * v / 60.0f, r.getWidth(), 1.0f); }
    const auto& lut = heatLut();
    for (int b = 0; b < kBands; ++b)
    {
        const auto B = (size_t) b; const bool on = x.midDb[B] - x.monoLoss[B] > -90;
        const float tgt = on ? x.width[B] : 0.0f; s.sm[B] += (tgt - s.sm[B]) * (float) std::min (1.0, dt * 8.0);
        const float t = juce::jlimit (0.0f, 1.0f, s.sm[B] / 60.0f), h = std::max (1.0f, H * t);
        const bool bad = b <= 7 && s.sm[B] > 15;
        g.setColour (bad ? juce::Colour (vtc::alert) : lut[(size_t) (110 + t * 145)]);
        g.fillRect (r.getX() + b * bw + 1, r.getBottom() - h, std::max (1.0f, bw - 2), h);
    }
    if (const auto* rf = eng.ref())
        for (int b = 0; b < kBands; ++b) { const float y = r.getBottom() - H * juce::jlimit (0.0f, 1.0f, rf->width[(size_t) b] / 60.0f); g.setColour (P().line); g.fillRect (r.getX() + b * bw, y - 1, bw, 2.0f); }
}

//============================================================================== BEAT GRID
void Renderer::beatGrid (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    juce::ignoreUnused (s);
    auto& e = eng; int seen = 0; for (int v : e.foldSeen) seen += v > 0;
    if (seen < 16) { g.setFont (vtc::Fonts::get().title (fontFor (r.getHeight()))); g.setColour (P().ghost); g.drawText ("WAITING FOR A TEMPO", r, juce::Justification::centred); return; }
    const int B = Engine::kFoldBands; const auto& lut = heatLut();
    const float gap = 1, beatGap = 3, cw = (r.getWidth() - 12 * gap - 3 * beatGap) / 16, bh = r.getHeight() / B;
    auto colX = [&] (int st) { return r.getX() + st * cw + (st - st / 4) * gap + (st / 4) * beatGap; };
    std::array<float, 16> d {};
    for (int b = 0; b < B; ++b)
    {
        float hi = -1e9f;
        for (int st = 0; st < 16; ++st)
        {
            double p = 0; int nn = 0; for (int k = std::max (0, b - 2); k <= std::min (B - 1, b + 2); ++k) { p += e.fold[(size_t) st][(size_t) k]; ++nn; }
            d[(size_t) st] = 10.0f * (float) std::log10 (p / nn + 1e-14) + 3.0f * (float) std::log2 (Engine::foldHz (b + 0.5) / 1000.0); hi = std::max (hi, d[(size_t) st]);
        }
        const float lo = hi - 12.0f;
        for (int st = 0; st < 16; ++st)
        {
            const float t = std::pow (juce::jlimit (0.0f, 1.0f, (d[(size_t) st] - lo) / 12.0f), 1.4f) * juce::jlimit (0.0f, 1.0f, (hi + 84.0f) / 50.0f);
            g.setColour (lut[(size_t) (t * 255.0f)]); g.fillRect (colX (st), r.getBottom() - (b + 1) * bh, cw, bh + 0.5f);
        }
    }
    double s16 = 0, dur16 = 0; int perBar = 16; bool daw = false;
    if (e.gridPos (e.now() / e.sampleRate(), s16, dur16, perBar, daw))
    {
        const int st = (int) ((((juce::int64) std::floor (s16)) % 16 + 16) % 16);
        g.setColour (P().line.withAlpha (0.85f)); g.drawRect (juce::Rectangle<float> (colX (st) - 1, r.getY(), cw + 2, r.getHeight()), 1.5f);
    }
}

//============================================================================== STEREO SPECTROGRAM: frequency across, the newest at the top
void Renderer::stereoSpectro (juce::Graphics& g, juce::Rectangle<float> r, State& s)
{
    auto& e = eng; const int W = std::max (4, (int) r.getWidth()), H = std::max (4, (int) r.getHeight());
    if (s.img.getWidth() != W || s.img.getHeight() != H)
    {
        s.img = juce::Image (juce::Image::RGB, W, H, false, juce::SoftwareImageType()); s.img.clear (s.img.getBounds(), P().bg);
        s.rowLo.resize ((size_t) W); s.ghost.resize ((size_t) W);
        for (int i = 0; i < W; ++i) { const double f = 20.0 * std::pow (1000.0, (i + 0.5) / W); s.rowLo[(size_t) i] = (float) juce::jlimit (0, Engine::kRows - 1, (int) std::lround (Engine::hzRow (f))); s.ghost[(size_t) i] = 3.0f * (float) std::log2 (f / 1000.0); }
        s.last = std::max<juce::int64> (0, e.sgWritten - H);
    }
    const juce::int64 fresh = e.sgWritten - s.last;
    if (fresh > 0)
    {
        const int k = (int) std::min<juce::int64> (fresh, H);
        s.img.moveImageSection (0, k, 0, 0, W, H - k);
        juce::Image::BitmapData bd (s.img, juce::Image::BitmapData::writeOnly);
        const auto L = P().wave[2], Rt = P().wave[0], C = P().line, Wd = P().accent;
        for (int j = 0; j < k; ++j)
        {
            const juce::int64 c = e.sgWritten - 1 - j; if (c < 0 || c < e.sgWritten - Engine::kCols) continue;
            const size_t at = e.psAt (c);
            static thread_local std::vector<float> lev; lev.resize ((size_t) W);
            for (int i = 0; i < W; ++i) lev[(size_t) i] = e.psLev[at + (size_t) s.rowLo[(size_t) i]] / 2.0f - 127.5f + s.ghost[(size_t) i];
            for (int i = 0; i < W; ++i)
            {
                const auto rr = (size_t) s.rowLo[(size_t) i];
                // sharp lines, as in the spectrograms: the peaks keep their level, their slopes sink
                float db = lev[(size_t) i]; const int rad = std::max (2, W / 300 + (int) (12 * juce::jlimit (0.0, 1.0, (400.0 - 20.0 * std::pow (1000.0, (i + 0.5) / W)) / 300.0)));
                for (int d = -rad; d <= rad; ++d) { const int q = i + d; if (d != 0 && q >= 0 && q < W && lev[(size_t) q] > lev[(size_t) i]) { db -= 14.0f; break; } }
                const float t = std::pow (juce::jlimit (0.0f, 1.0f, (db + 84.0f) / 72.0f), 1.7f);
                float pan = 0, wid = 0; int nn = 0;
                for (int q = std::max (0, (int) rr - 3); q <= std::min (Engine::kRows - 1, (int) rr + 3); ++q) { pan += e.psPan[at + (size_t) q]; wid += e.psWid[at + (size_t) q]; ++nn; }
                pan /= 127.0f * nn; wid /= 255.0f * nn;
                auto col = C.interpolatedWith (pan < 0 ? L : Rt, std::pow (std::abs (pan), 0.7f));
                col = col.interpolatedWith (Wd, juce::jlimit (0.0f, 1.0f, (wid - 0.35f) / 0.4f));
                bd.setPixelColour (i, j, P().bg.interpolatedWith (col, std::min (1.0f, t * 1.15f)));
            }
        }
        s.last = e.sgWritten;
    }
    g.setOpacity (1.0f); g.drawImageAt (s.img, (int) r.getX(), (int) r.getY());
}
}
