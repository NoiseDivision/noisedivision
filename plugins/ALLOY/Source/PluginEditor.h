#pragma once
#include "PluginProcessor.h"
#include "AlloyLookAndFeel.h"
#include "FineSlider.h"
#include "ScalableEditor.h"

// the screen: the music's spectrum, the EQ curve, its four band points and the notches (drawn as a
// phosphor CRT). Drag a band point to move it; double-click to add a notch, drag it, wheel for its width.
class Analyzer : public juce::Component, public juce::SettableTooltipClient
{
public:
    Analyzer (AlloyProcessor&, AlloyLookAndFeel&);
    void update();                                   // the editor's timer: a new spectrum
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void setFinding (bool on) { proc.setFinding (on); finding = on; marks.clear(); seenVersion = -1; longDb.clear(); repaint(); }
    bool isFinding() const { return finding; }
    void resumeFinding() { finding = true; seenVersion = -1; }          // the window opened while FIND was listening
    const std::vector<verdict::Exhibit>& shownMarks() const { return marks; }   // (tests)

    juce::Rectangle<float> plot() const;
    float f2x (double f) const; double x2f (float x) const;
    float db2y (double db) const; double y2db (float y) const;

private:
    struct Hit { int kind = 0, index = -1; };       // kind 1: band, 2: notch, 3: a resonance the finder found
    Hit hitAt (juce::Point<float>) const;
    juce::Point<float> bandPoint (const al::Settings&, int b) const;
    void setParam (const juce::String& id, float v);
    void gesture (const juce::String& id, bool begin);
    AlloyProcessor& proc; AlloyLookAndFeel& lnf;
    juce::dsp::FFT fft { 13 };
    std::vector<float> fftData, window, spec;          // spec: smoothed dB at kPoints log-spaced points
    static constexpr int kPoints = 240;
    juce::Image scan, glass; float scanScale = 0;
    Hit drag, hover;
    juce::StringArray dragIds;
    // FIND: VERDICT's finds (from the processor), the surest few with their confidence; a long-term spectrum to place them on
    bool finding = false; int seenVersion = -1;
    std::vector<float> longDb;
    std::vector<verdict::Exhibit> marks;
    float ringNow[al::kNotches] {};                  // how deep each ring notch cuts right now (dB), for drawing
    juce::Point<float> resPoint (const verdict::Exhibit&) const;
    int notchNear (double hz) const;                 // the notch within 60 cents of hz, or -1
    void addNotchAt (const verdict::Exhibit&);
    void notchMenu (int k);
public:
    static std::vector<verdict::Exhibit> pickMarks (std::vector<verdict::Exhibit> all);   // the ones worth showing, surest first
    static constexpr float kShowFrom = 0.30f, kSolidLine = 0.75f; static constexpr int kMaxMarks = 6;
};

// the POWER lamp: click to switch ALLOY in and out (the sound passes through untouched, at the same latency)
class PowerLamp : public juce::Component, public juce::SettableTooltipClient
{
public:
    PowerLamp (AlloyProcessor& p) : proc (p)
    {
        on = img (BinaryData::lamp_on_png, BinaryData::lamp_on_pngSize); off = img (BinaryData::lamp_off_png, BinaryData::lamp_off_pngSize);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("POWER: click to switch ALLOY in and out. Off, the sound passes through untouched, at the same latency, so you can compare fairly.");
    }
    static juce::Image img (const char* d, int n) { return juce::ImageCache::getFromMemory (d, n); }
    bool isOn() const { return proc.apvts.getRawParameterValue ("power")->load() > 0.5f; }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        AlloyLookAndFeel::bevel (g, r.reduced (1), r.getWidth() * 0.5f - 1, false, false);
        g.setOpacity (1.0f); g.drawImage (isOn() ? on : off, r.reduced (6));
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasDraggedSinceMouseDown()) return;
        auto* p = proc.apvts.getParameter ("power");
        p->beginChangeGesture(); p->setValueNotifyingHost (isOn() ? 0.0f : 1.0f); p->endChangeGesture();
        repaint();
    }
private:
    AlloyProcessor& proc; juce::Image on, off;
};

// two VU meters in a leatherette bridge: real VU ballistics, 0 VU = -18 dBFS RMS
// PEAK: how much higher ALLOY leaves the peaks over the loudness (last 10 s), under the output VU
class PeakText : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PeakText (AlloyLookAndFeel& l) : lnf (l) {}
    void set (bool o, float d) { const juce::String s = ! o ? juce::String ("--.-") : (d >= 0.05f ? "+" : (d <= -0.05f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (d), 1);
                                 if (s != shown || (o && d > 0.5f) != hot) { shown = s; hot = o && d > 0.5f; repaint(); } }
    void paint (juce::Graphics& g) override
    {   g.setFont (lnf.label (11.0f).withExtraKerningFactor (0.12f)); g.setColour (hot ? juce::Colour (0xffe0533c) : juce::Colour (0xffd8ccb2));
        g.drawText ("PEAK " + shown, getLocalBounds(), juce::Justification::centredRight, false); }
private:
    AlloyLookAndFeel& lnf; juce::String shown { "--.-" }; bool hot = false;
};

class VuMeters : public juce::Component, public juce::SettableTooltipClient
{
public:
    VuMeters();
    void setLevels (float inRms, float outRms, float dt);
    void paint (juce::Graphics&) override;
private:
    juce::Image bridge, glassImg;
    float pos[2] { 0, 0 };
};

class PresetDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    PresetDisplay (AlloyLookAndFeel& l) : lnf (l) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void set (const juce::String& n, int index) { if (n != name || index != idx) { name = n; idx = index; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (onClick && ! e.mouseWasDraggedSinceMouseDown()) onClick(); }
    std::function<void()> onClick;
private:
    AlloyLookAndFeel& lnf; juce::String name; int idx = 0;
};

class AlloyUI : public juce::Component, private juce::Timer
{
public:
    explicit AlloyUI (AlloyProcessor&);
    ~AlloyUI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int kW = 1440, kH = 900;

private:
    void timerCallback() override;
    void showPresetMenu();
    void stepPreset (int d);
    void setHelp (bool on);
    void refreshToggles();

    AlloyProcessor& proc;
    AlloyLookAndFeel lnf;
    juce::Image plate, ear, screw, nameplate;
    std::unique_ptr<juce::TooltipWindow> tips;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::AlertWindow> dialog;

    Analyzer analyzer { proc, lnf };
    VuMeters vu; PeakText peakT { lnf };
    PresetDisplay display { lnf };
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, abBtn { "A / B" }, undoBtn { "UNDO" }, helpBtn { "?" }, findBtn { "FIND" };
    PowerLamp power { proc };

    struct Knob
    {
        FineSlider s; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a;
        juce::String id, name; int column = 0;
    };
    juce::OwnedArray<Knob> knobs;
    struct Toggle { juce::TextButton b; juce::String id; int kind = 0; };   // kind 0: on/off, 1: M/S (3 states), 2: PRE, 3: POST
    juce::OwnedArray<Toggle> toggles;
    void addKnob (const juce::String& id, const juce::String& name, int column, const juce::String& steps, const juce::String& tip);
    void addToggle (const juce::String& id, const juce::String& text, int column, int kind, const juce::String& tip);
    juce::Rectangle<int> column (int c) const;

    float lastIn = 0, lastOut = 0;
    juce::String lastPreset; int lastAb = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlloyUI)
};

class AlloyEditor : public ScalableEditor<AlloyUI>
{
public:
    explicit AlloyEditor (AlloyProcessor& p) : ScalableEditor (p) {}
};
