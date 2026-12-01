#pragma once
#include "PluginProcessor.h"
#include "FeverLookAndFeel.h"
#include "ScalableEditor.h"

// The screen: the circuit's transfer curve at the current TEMPERATURE, the level going in as a dot,
// what the heat adds (harmonics 2 to 10: even cyan, odd pink), and along the bottom the EQ before and
// after the heat (LOW CUT, TILT, HIGH CUT) with the HEAT BAND.
class FeverScreen : public juce::Component, public juce::SettableTooltipClient
{
public:
    FeverScreen (FeverProcessor& p, FeverLookAndFeel& l) : proc (p), lnf (l) {}
    void update (float levelIn);        // the editor's timer
    void paint (juce::Graphics&) override;
    // the strip along the bottom: the tone filters (LOW CUT, TILT, HIGH CUT) and the HEAT BAND, on a 20 Hz - 20 kHz axis
    static juce::Rectangle<float> stripArea (juce::Rectangle<float> local);
    static juce::Rectangle<float> plotArea (juce::Rectangle<float> local);
private:
    FeverProcessor& proc; FeverLookAndFeel& lnf;
    float level = 0.0f;                 // smoothed input peak (linear)
    std::array<float, 10> harm {};
    juce::Image scan; float scanScale = 0;
};

class FeverUI : public juce::Component, private juce::Timer
{
public:
    explicit FeverUI (FeverProcessor&);
    ~FeverUI() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    static constexpr int kW = 1160, kH = 760;

private:
    void timerCallback() override;
    void refreshPresets();
    void stepPreset (int d);
    void showSaveMenu();
    void showOsMenu();
    void setHelp (bool on);

    FeverProcessor& proc;
    FeverLookAndFeel lnf;
    juce::Image logo;
    std::unique_ptr<juce::TooltipWindow> tips;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::AlertWindow> dialog;

    FeverScreen screen { proc, lnf };

    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, abBtn { "A / B" }, deltaBtn { "DELTA" }, osBtn { "4x" }, saveBtn { "SAVE" }, helpBtn { "?" };

    struct Knob { juce::Slider s; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; juce::String id, name; };
    Knob temp, lowcut, tilt, highcut, mix, output;
    struct BandSlider : juce::Slider    // double-click: the whole range again
    {
        std::function<void()> onDoubleClick;
        void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
    };
    BandSlider band;                    // the HEAT BAND's two edges, over the screen's strip
    std::unique_ptr<juce::ParameterAttachment> bandLoA, bandHiA;
    juce::TextButton bump { "BUMP" }, steep { "STEEP" }, autoBtn { "AUTO" }, styleBtns[fv::kStyles], chanBtns[3];
    std::unique_ptr<juce::ButtonParameterAttachment> bumpA, steepA, autoA, deltaA;
    std::unique_ptr<juce::ParameterAttachment> styleA, chanA, osA;

    float inDb = -100, outDb = -100, inHold = -100, outHold = -100; int holdIn = 0, holdOut = 0;
    float levelIn = 0;
    juce::String lastPreset; int lastAb = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FeverUI)
};

class FeverEditor : public ScalableEditor<FeverUI>
{
public:
    explicit FeverEditor (FeverProcessor& p) : ScalableEditor (p) {}
};
