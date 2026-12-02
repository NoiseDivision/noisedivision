#pragma once
#include "PluginProcessor.h"
#include "SolidLookAndFeel.h"
#include "FineSlider.h"
#include "ScalableEditor.h"

// the glowing meter: the needle (gain reduction, VU ballistics) or the song map. Its backlight follows ANTI-PUMP:
// its own warm colour when clean, amber at the edge, red when it pumps.
class Meter : public juce::Component, public juce::SettableTooltipClient
{
public:
    Meter (SolidProcessor& p, SolidLookAndFeel& l) : proc (p), lnf (l) {}
    void update (float dt);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override;
    bool showMap = false;
private:
    void paintNeedle (juce::Graphics&, juce::Rectangle<float>, juce::Colour ink, juce::Colour needle);
    void paintMap (juce::Graphics&, juce::Rectangle<float>, juce::Colour ink, juce::Colour needle);
    SolidProcessor& proc; SolidLookAndFeel& lnf;
    float needleDb = 0, needleVel = 0, glow = 0;         // glow: 0 clean .. 1 edge .. 2 pumping (smoothed)
};

// the preset window: glowing text on a dark glass
class PresetDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    PresetDisplay (SolidLookAndFeel& l) : lnf (l) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void set (const juce::String& n, int index) { if (n != name || index != idx) { name = n; idx = index; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (onClick && ! e.mouseWasDraggedSinceMouseDown()) onClick(); }
    std::function<void()> onClick;
private:
    SolidLookAndFeel& lnf; juce::String name; int idx = 0;
};

// a readout: a small dark glass with a label, a glowing value and a lamp
class Readout : public juce::Component, public juce::SettableTooltipClient
{
public:
    Readout (SolidLookAndFeel& l, juce::String lab) : lnf (l), label (std::move (lab)) {}
    void set (const juce::String& v, juce::Colour lampColour, bool lit) { if (v != value || lampColour != lamp || lit != on) { value = v; lamp = lampColour; on = lit; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (onClick && ! e.mouseWasDraggedSinceMouseDown()) onClick(); }
    std::function<void()> onClick;
private:
    SolidLookAndFeel& lnf; juce::String label, value; juce::Colour lamp; bool on = false;
};

class SolidUI : public juce::Component, private juce::Timer
{
public:
    explicit SolidUI (SolidProcessor&);
    ~SolidUI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int kW = 1200, kH = 780;

private:
    void timerCallback() override;
    void showPresetMenu();
    void stepPreset (int d);
    void setHelp (bool on);
    void refresh();
    void setParam (const juce::String& id, float v);
    float param (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    SolidProcessor& proc;
    SolidLookAndFeel lnf;
    juce::Image plate;
    std::unique_ptr<juce::TooltipWindow> tips;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::AlertWindow> dialog;

    Meter meter { proc, lnf };
    PresetDisplay display { lnf };
    Readout punch { lnf, "PUNCH" }, pump { lnf, "ANTI-PUMP" };
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, abBtn { "A / B" }, undoBtn { "UNDO" }, deltaBtn { "DELTA" }, osBtn { "OS 2x" }, helpBtn { "?" };
    juce::TextButton needleBtn { "NEEDLE" }, mapBtn { "SONG MAP" };
    juce::TextButton flav[3] { juce::TextButton ("CLASSIC"), juce::TextButton ("SMOOTH"), juce::TextButton ("PUNCH") };
    juce::TextButton tempoBtn { "TEMPO" }, lessBtn { "<" }, moreBtn { ">" }, learnBtn { "LEARN" }, inBtn { "IN" };

    struct Knob
    {
        FineSlider s; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a;
        juce::String id, name;
    };
    juce::OwnedArray<Knob> knobs;
    struct Switch { juce::TextButton b; juce::String id, label; };
    juce::OwnedArray<Switch> switches;
    void addKnob (const juce::String& id, const juce::String& name, const juce::String& steps, const juce::String& ends, const juce::String& tip);
    void addSwitch (const juce::String& id, const juce::String& label, const juce::String& tip);

    juce::String lastPreset; int lastAb = -1;
    bool learnBlink = false; int frame = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SolidUI)
};

class SolidEditor : public ScalableEditor<SolidUI>
{
public:
    explicit SolidEditor (SolidProcessor& p) : ScalableEditor (p) {}
};
