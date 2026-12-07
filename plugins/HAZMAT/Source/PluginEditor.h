#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "ScalableEditor.h"

// HAZARD look: black, warning yellow, tape stripes, bolts
namespace hz
{
const juce::Colour bg (0xff0c0c0b), panel (0xff151513), line (0xff2f2f2a), ink (0xfff5f5ef), dim (0xff86857c), acc (0xfffff700),
                   track (0xff28281f), knob (0xff1c1c19), knobEdge (0xff3a3a33), screen (0xff060605), wave (0xff7a7970), off (0xff181816), boltCol (0xff2a2a25);

// The fonts and the logo. Owned by the open editor (a SharedResourcePointer), never by a static: a typeface or image
// left for the DLL's own shutdown is destroyed after JUCE's graphics are gone, which crashes the host (FL Studio) when
// the plugin is closed or removed.
struct Fonts
{
    Fonts();
    ~Fonts();
    juce::Typeface::Ptr stencil, shoulders, bold, semi, mono;
    juce::Image logo;
    static Fonts& get();   // the one the open editor holds
    juce::Font label (float h, float kern = 0.2f) const { return juce::Font (juce::FontOptions (bold).withHeight (h)).withExtraKerningFactor (kern); }
    juce::Font semiF (float h, float kern = 0.12f) const { return juce::Font (juce::FontOptions (semi).withHeight (h)).withExtraKerningFactor (kern); }
    juce::Font monoF (float h) const { return juce::Font (juce::FontOptions (mono).withHeight (h)); }
    juce::Font stencilF (float h, float kern = 0.02f) const { return juce::Font (juce::FontOptions (stencil).withHeight (h)).withExtraKerningFactor (kern); }
};
void stripes (juce::Graphics&, juce::Rectangle<float>, float period, float alpha = 1.f);
juce::Path chamfer (juce::Rectangle<float>, float c);
void warning (juce::Graphics&, float x, float y, float s);
void bolt (juce::Graphics&, float x, float y, float rot);
void drawKnob (juce::Graphics&, float width, float size, float norm, bool bipolar, float modNorm, const juce::String& label, const juce::String& text, juce::Colour arcCol);
}

class ImpactUI;

// rotary: octagon body, thick accent arc, striped redline at the top of the range
class Knob : public juce::Slider
{
public:
    Knob (ImpactProcessor&, const juce::String& id, const juce::String& label, float size, bool bipolar);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void updateMod();
    std::function<void (const juce::String&, juce::Component&)> onMacroMenu;
    juce::String paramId;
    void placeAt (int cx, int cy) { setBounds (cx - 70, cy - (int) size / 2, 140, (int) size + (size >= 70 ? 44 : 36)); }
    juce::Colour arcColour = hz::acc;
    void setLabel (const juce::String& l) { label = l; repaint(); }
private:
    ImpactProcessor& proc;
    juce::String label; float size; bool bipolar; int target = -1; float shownMod = -1;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
};

class ValueKnob : public juce::Slider
{
public:
    ValueKnob (const juce::String& label, float size, std::function<juce::String (double)> format);
    void paint (juce::Graphics&) override;
    void placeAt (int cx, int cy) { setBounds (cx - 60, cy - (int) size / 2, 120, (int) size + 40); }
    juce::Colour arcColour = hz::acc;
private:
    juce::String label; float size; std::function<juce::String (double)> format;
};

// horizontal fader: label + value above a slanted track
class Fader : public juce::Slider
{
public:
    Fader (ImpactProcessor&, const juce::String& id, bool bipolar, float trackH);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void setLabel (const juce::String& l) { label = l; repaint(); }
    void updateMod();
    std::function<void (const juce::String&, juce::Component&)> onMacroMenu;
    juce::String paramId;
private:
    ImpactProcessor& proc;
    juce::String label; bool bipolar; float trackH; int target = -1; float shownMod = -1;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// a row of buttons for a choice parameter
class Seg : public juce::Component, public juce::SettableTooltipClient
{
public:
    Seg (ImpactProcessor&, const juce::String& id, juce::StringArray names, std::vector<int> widths, int h, float slant = 0, int gap = 3);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int getIndex() const { return index; }
    std::function<void (int)> onUserChange;
private:
    juce::StringArray names; std::vector<int> widths; int h; float slant; int gap; int index = 0;
    juce::ParameterAttachment att;
    juce::RangedAudioParameter* param;
};

// LED toggle bound to a bool parameter
class Toggle : public juce::Component
{
public:
    Toggle (ImpactProcessor&, const juce::String& id, const juce::String& text);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    juce::String text; bool on = false;
    juce::ParameterAttachment att;
};

// the centre screen: the drums going by (grey = in, yellow = what HAZMAT adds); its KIT MAP tab opens the kit page
class Display : public juce::Component
{
public:
    explicit Display (ImpactProcessor& p);
    void paint (juce::Graphics&) override;
    void refresh();
    void mouseDown (const juce::MouseEvent&) override;
    static juce::Colour drumColour (int drum);
private:
    void paintWave (juce::Graphics&);
    int currentMode() const { return juce::roundToInt (proc.apvts.getRawParameterValue ("mode")->load()); }
    ImpactProcessor& proc;
    int lastWrite = -1;
};

// KIT MAP, the whole plugin below the header: each drum's parts, scanned from the hits, each with its own level
class KitPage : public juce::Component
{
public:
    explicit KitPage (ImpactProcessor&);
    void paint (juce::Graphics&) override;
    void refresh();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void visibilityChanged() override;
    std::function<void (const juce::String&, juce::Component&)> onMacroMenu;
    void select (int part);
private:
    struct Lanes { float y, rowH, gap; };
    static Lanes lanes (int mode);
    struct Marker { juce::Point<float> pos; int part; };
    int currentMode() const;
    float partDb (int part) const;
    std::vector<float> spectrum (int mode, int drum) const;
    float fx (float f) const;
    float yOf (float d) const;
    juce::Rectangle<float> blockRect (int part) const;
    int blockAt (juce::Point<float>) const;
    int markerAt (juce::Point<float>) const;
    static juce::String levelId (int drum);
    static juce::String drumParam (int drum, int kind);     // kind 0 level, 1 attack, 2 sustain
    juce::Rectangle<float> cellRect (int row, int kind) const;

    ImpactProcessor& proc;
    std::unique_ptr<Knob> levelKnob;
    std::unique_ptr<ValueKnob> freq, width;
    juce::OwnedArray<Knob> snareKnobs, focusKnobs;
    std::vector<Marker> markers;
    int selected = -1, dragPart = -1, tick = 0, lastMode = -1;
    juce::String dragParam;
    float dragDb = 0, dragHz = 0, dragStartN = 0;
    bool syncing = false;
    static constexpr float X0 = 112, X1 = 884, Y0 = 46, Y1 = 340;
};

// one macro: name, value, fader, and the controls it moves
class MacroCard : public juce::Component, private juce::ValueTree::Listener
{
public:
    MacroCard (ImpactProcessor&, int index);
    ~MacroCard() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { syncName(); repaint(); }
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { repaint(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { repaint(); }
    void valueTreeRedirected (juce::ValueTree&) override { tree = proc.macroTree(); syncName(); repaint(); }
    void syncName();
    std::vector<juce::ValueTree> slots();
    juce::Rectangle<int> rowBounds (int r) const { return { 0, 118 + r * 20, getWidth(), 18 }; }

    ImpactProcessor& proc; int index;
    juce::ValueTree tree;
    juce::Label name;
    juce::Slider value;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
    juce::ValueTree dragSlot; float dragStart = 0;
};

class PresetBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PresetBar (ImpactProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void step (int delta);
private:
    void showMenu();
    void saveDialog();
    ImpactProcessor& proc;
    std::unique_ptr<juce::AlertWindow> dialog;
};

class HelpOverlay : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
};

class ImpactUI : public juce::Component, private juce::Timer
{
public:
    explicit ImpactUI (ImpactProcessor&);
    ~ImpactUI() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    void drawBackground (juce::Graphics&);
    void macroMenu (const juce::String& id, juce::Component& from);
    void updateModeView();

    juce::SharedResourcePointer<hz::Fonts> fonts;   // first: outlives every child that paints with it
    ImpactProcessor& proc;
    juce::TooltipWindow tips { this, 600 };
    juce::Image bgCache; float bgScale = 0;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Fader> faders;           // 0..2 balance, 3..5 focus, 6 blend
    std::unique_ptr<Seg> mode, order, dirt, dirtOs, clip;
    std::unique_ptr<Toggle> levelMatch, delta;
    Display display;
    KitPage kitPage;
    juce::OwnedArray<MacroCard> cards;
    PresetBar presetBar;
    HelpOverlay help;
    float meterVals[4] {}, meterHold[4] {};
    float grShown = 0;
    int lastMode = -1, slowTick = 0;
    bool clipLit = false;
    juce::String lastPreset;
};

class ImpactEditor : public ScalableEditor<ImpactUI>
{
public:
    explicit ImpactEditor (ImpactProcessor& p) : ScalableEditor<ImpactUI> (p) {}
};
