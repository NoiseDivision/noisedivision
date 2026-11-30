#pragma once
// VITALS STRIP: a row of visuals drawn edge to edge, made to be watched rather than read. Each visual fills the strip's
// height; the only text is the essential number (LUFS, BPM, the bass note) in a small tag, and a visual's name on hover.
// One palette colours the whole strip. Presets: the factory ones, and your own (Strips.xml, beside your layouts).
#include "Engine.h"
#include "Theme.h"

namespace vt::strip
{
enum Kind { Levels, Spectrum, SpectrumHeat, Bass, Waterfall, Spectrogram, Waveform, Overview, Scope, Gonio, Polar, VU, Loudness, Pulse,
            Tonal, Phosphor, Cone, StereoBands, BeatGrid, StereoSpectro, kKinds };
const char* kindName (int k);
const char* kindAbout (int k);
float kindAspect (int k);                         // width per height for the visuals with a shape of their own; 0 = shares the rest

struct Palette
{
    const char* name;
    juce::Colour bg, line, ghost, fill, accent, tagBg, tagText, dot, level, needle;
    juce::Colour wave[3];                         // the waveform's colour for lows, mids, highs
    juce::Colour heat[5];                         // quiet to loud (spectrograms, bars)
};
constexpr int kPalettes = 11;
const Palette& palette (int i);

struct Slot { int kind = Spectrum, under = -1; float flex = 1.0f; };   // under: a second visual stacked below (-1: none)
struct Preset { juce::String name; int palette = 0, height = 96; std::vector<Slot> slots; };
juce::String toString (const std::vector<Slot>&);
std::vector<Slot> fromString (const juce::String&);
const std::vector<Preset>& factory();

// your own strips: one file for every project
class Presets
{
public:
    static Presets& get();
    static juce::File file();
    juce::StringArray names() const;
    bool find (const juce::String& name, Preset& out) const;
    void put (const Preset& p);
    void remove (const juce::String& name);
private:
    Presets(); void save();
    juce::ValueTree tree { "VITALS_STRIPS" };
};

// draws the visuals; keeps what each one remembers between frames (smoothing, the trails, the scrolling images)
class Renderer
{
public:
    explicit Renderer (Engine& e) : eng (e) {}
    void set (const std::vector<Slot>& s, int paletteIndex);
    const std::vector<Slot>& slots() const { return slotList; }
    int paletteIndex() const { return pal; }
    void layout (juce::Rectangle<float> area);
    void paint (juce::Graphics& g, float bgAlpha);
    // where each slot sits (after layout); for a stacked slot, the upper and lower halves
    juce::Rectangle<float> slotBounds (int i) const { return i >= 0 && i < (int) rects.size() ? rects[(size_t) i].all : juce::Rectangle<float>(); }
    juce::Rectangle<float> partBounds (int i, int part) const { if (i < 0 || i >= (int) rects.size()) return {}; return part == 1 && slotList[(size_t) i].under >= 0 ? rects[(size_t) i].bottom : (slotList[(size_t) i].under >= 0 ? rects[(size_t) i].top : rects[(size_t) i].all); }
    int slotAt (juce::Point<float> p, int* part = nullptr) const;   // part: 0 the upper (or only) visual, 1 the lower
    void setHover (juce::Point<float> p, bool on) { hoverPt = p; hovering = on; }
    void setEditing (bool on) { editing = on; }
    float boundaryNear (float x, int& leftSlot) const;              // distance to the nearest line between two slots
private:
    struct State
    {
        juce::Image img; juce::int64 last = -1; std::vector<float> sm, ghost, ghost2; std::vector<float> rowLo, rowHi;
        float a = -60, b = -60, pkA = -60, pkB = -60, holdA = -60, holdB = -60, holdTA = 0, holdTB = 0, gain = 0.3f, pos = 0, vel = 0;
        std::deque<float> hist; double histClock = 0; juce::int64 lastSc = 0;
        std::vector<float> grid; juce::Image glow;
    };
    struct Rects { juce::Rectangle<float> all, top, bottom; };
    void draw (juce::Graphics& g, int kind, juce::Rectangle<float> r, State& s);
    void levels (juce::Graphics&, juce::Rectangle<float>, State&);
    void spectrum (juce::Graphics&, juce::Rectangle<float>, State&, bool heat);
    void bass (juce::Graphics&, juce::Rectangle<float>, State&);
    void spectro (juce::Graphics&, juce::Rectangle<float>, State&, bool waterfall);
    void waveform (juce::Graphics&, juce::Rectangle<float>, State&, double seconds);
    void scope (juce::Graphics&, juce::Rectangle<float>, State&);
    void gonio (juce::Graphics&, juce::Rectangle<float>, State&, bool polar);
    void vu (juce::Graphics&, juce::Rectangle<float>, State&);
    void loudness (juce::Graphics&, juce::Rectangle<float>, State&);
    void pulseTrace (juce::Graphics&, juce::Rectangle<float>, State&);
    void tonal (juce::Graphics&, juce::Rectangle<float>, State&);
    void phosphor (juce::Graphics&, juce::Rectangle<float>, State&);
    void cone (juce::Graphics&, juce::Rectangle<float>, State&);
    void stereoBands (juce::Graphics&, juce::Rectangle<float>, State&);
    void beatGrid (juce::Graphics&, juce::Rectangle<float>, State&);
    void stereoSpectro (juce::Graphics&, juce::Rectangle<float>, State&);
    void tag (juce::Graphics&, const juce::String& t, juce::Rectangle<float> slot, int corner, float scale = 1.0f, int row = 0);
    const Palette& P() const { return palette (pal); }
    const std::array<juce::Colour, 256>& heatLut() const;
    float fontFor (float h) const { return juce::jlimit (9.0f, 14.0f, h * 0.115f); }

    Engine& eng; std::vector<Slot> slotList; int pal = 0; std::vector<Rects> rects; std::vector<State> states;
    juce::Point<float> hoverPt; bool hovering = false, editing = false; double lastT = 0, dt = 1.0 / 60;
};
}
