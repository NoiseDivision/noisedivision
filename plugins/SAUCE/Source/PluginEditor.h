#pragma once
#include "PluginProcessor.h"
#include "SauceLookAndFeel.h"
#include "FineSlider.h"
#include "ScalableEditor.h"

// INGREDIENTS: every SAUCE in this group, its role, what it asks for or how far it gives way; solo one, edit a hero's weight
class Ingredients : public juce::Component, public juce::SettableTooltipClient
{
public:
    Ingredients (SauceProcessor& p, SauceLookAndFeel& l);
    void update();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String soloName() const;
private:
    struct Row { sauce::LinkBoard::Ingredient ing; juce::Rectangle<float> r, solo; bool open = false; std::array<juce::Rectangle<float>, 3> sliders; };
    void layoutRows();
    float param (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    SauceProcessor& proc; SauceLookAndFeel& lnf;
    std::vector<Row> rows;
    juce::TextButton groupBtn, bodyBaseBtn { "BODY > BASE" }, sameRoleBtn { "SAME ROLE" };
    float scroll = 0, contentH = 0;
    int dragRow = -1, dragSlider = -1;
    std::unique_ptr<juce::AlertWindow> dialog;
};

// the display: this track, what it listens to, and the cut it makes; LOW and HIGH handles; M and S meters
class Screen : public juce::Component, public juce::SettableTooltipClient
{
public:
    Screen (SauceProcessor& p, SauceLookAndFeel& l, Ingredients& i) : proc (p), lnf (l), ingredients (i) {}
    void update();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    static constexpr float W = 800, H = 352;
    static float xOf (float f, float w = W) { return w * std::log (f / 20.0f) / std::log (1000.0f); }
    static float fOf (float x, float w = W) { return 20.0f * std::pow (1000.0f, x / w); }
private:
    int handleAt (float x) const;
    float param (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    float valueAt (const std::array<float, sauce::NB>& v, float f) const;
    SauceProcessor& proc; SauceLookAndFeel& lnf; Ingredients& ingredients;
    std::array<float, sauce::NB> m {}, s {}, ca {}, cb {};
    float nowA = 0, nowB = 0; float peakDb = 0; bool peakOk = false;
    int dragging = -1;
};

class PresetDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    PresetDisplay (SauceLookAndFeel& l) : lnf (l) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void set (const juce::String& n, int index) { if (n != name || index != idx) { name = n; idx = index; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override;
    std::function<void()> onClick; std::function<void (int)> onStep;
private:
    SauceLookAndFeel& lnf; juce::String name; int idx = 0;
};

class SauceUI : public juce::Component, private juce::Timer
{
public:
    explicit SauceUI (SauceProcessor&);
    void tick() { timerCallback(); }                    // one UI frame (for the test that renders the window)
    ~SauceUI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int kW = 1200, kH = 760;

private:
    void timerCallback() override;
    void showPresetMenu();
    void stepPreset (int d);
    void setHelp (bool on);
    void refresh();
    void setParam (const juce::String& id, float v) { proc.setParam (id, v); refresh(); }
    float param (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void renderPanel();

    SauceProcessor& proc;
    SauceLookAndFeel lnf;
    juce::Image letters, panel;
    std::unique_ptr<juce::TooltipWindow> tips;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::AlertWindow> dialog;

    Ingredients ingredients { proc, lnf };
    Screen screen { proc, lnf, ingredients };
    PresetDisplay display { lnf };
    juce::TextButton abBtn { "A / B" }, undoBtn { "UNDO" }, helpBtn { "?" }, inBtn { "IN" };

    struct Knob { FineSlider s; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; juce::String id, name, sub, lo, hi; juce::Point<float> c; float d; };
    juce::OwnedArray<Knob> knobs;
    void addKnob (const juce::String& id, const juce::String& name, const juce::String& sub, juce::Point<float> c, float d,
                  const juce::String& lo, const juce::String& hi, const juce::String& tip);

    struct Row { juce::String id; juce::OwnedArray<juce::TextButton> opts; };
    juce::OwnedArray<Row> rows;
    void addRow (const juce::String& id, const juce::StringArray& opts, const juce::StringArray& tips, juce::Array<juce::Colour> leds = {});

    struct Toggle { juce::TextButton b; juce::String id; };
    juce::Label alignInfo;                              // ALIGN's readout, next to its button
    juce::OwnedArray<Toggle> toggles;
    void addToggle (const juce::String& id, const juce::String& text, const juce::String& tip);

    int lastAb = -1, frame = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SauceUI)
};

class SauceEditor : public ScalableEditor<SauceUI>
{
public:
    explicit SauceEditor (SauceProcessor& p) : ScalableEditor (p) {}
};
