#pragma once
#include "PluginProcessor.h"
#include <map>

namespace recall_ui
{
struct Look : juce::LookAndFeel_V4
{
    Look();
    juce::Typeface::Ptr bold, semi, mono, monoBold;
    juce::Font barlow (float h, bool heavy = true) const;
    juce::Font plex (float h, bool heavy = false) const;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getLabelFont (juce::Label&) override { return plex (13.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return barlow (15.0f, false); }
    juce::Font getPopupMenuFont() override { return barlow (14.5f, false); }
    // inside its group's submenu a factory preset is listed without the group in front ("VOCAL: SLAP" reads SLAP)
    static juce::String shortPresetName (const juce::String& text);
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                            const juce::String& text, const juce::String& shortcut, const juce::Drawable* icon, const juce::Colour* textColour) override;
    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& idealWidth, int& idealHeight) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool, int, int, int, int, juce::ComboBox&) override;
};

// The photo strip: the sound now, and each repeat as a copy that has aged the way the style ages it.
class Strip : public juce::Component
{
public:
    Strip (RecallProcessor& p, Look& l) : proc (p), look (l) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void refresh();                                   // takes a new snapshot of the input when there is one
    static constexpr int kPoints = 64, kRepeats = 6;
private:
    juce::Rectangle<float> photoBounds (int n) const;  // n = 0: now, 1..: the repeats
    void drawPhoto (juce::Graphics&, int n, float level, int style) const;
    RecallProcessor& proc; Look& look;
    float shot[kPoints] = {}; bool haveShot = false, moved = false; int dragging = -1, seenSnip = -1; float startTime = 0, startFb = 0, startGain = 0, startPan = 0; int startDiv = 0;
    bool full() const { return proc.apvts.getRawParameterValue ("eco")->load() < 0.5f; }
    bool inspecting() const { return proc.inspect.load() && full(); }
    float rep (int n, const char* what) const { return proc.apvts.getRawParameterValue ("r" + juce::String (n) + what)->load(); }
};

class UI : public juce::Component, private juce::Timer
{
public:
    explicit UI (RecallProcessor&);
    ~UI() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshNow() { timerCallback(); }             // for the tests: what the timer does
    void setDrawer (bool open);                        // the detail controls, under the main panel
    bool drawerOpen() const { return drawer; }
    std::function<void()> onDrawer;
    static constexpr int kW = 1000, kH = 462, kDrawer = 120;
    void tap();
    void setHelp (bool on, juce::Component* over = nullptr);   // HELP: an explanation of whatever the mouse is over
    juce::Component& tapButton() { return tapBtn; }
    juce::String learnText() const { return learnBtn.getButtonText(); }
    void stepPresetForTest (int by) { stepPreset (by); }
    juce::PopupMenu* presetMenu() { return presetBox.getRootMenu(); }   // for the tests
    juce::String presetText() const { return presetBox.getText(); }
    void setInspect (bool on);                         // (also for the tests)
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;       // a right-click on LEARN forgets the map
    void mouseExit (const juce::MouseEvent&) override { }
    void paintOverChildren (juce::Graphics&) override;                                        // TAP: the time between your taps becomes the delay time
private:
    void timerCallback() override;
    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; };
    void addKnob (Knob&, const char* id, const char* name, bool big);
    RecallProcessor& proc; Look look; Strip strip;
    juce::TextButton styleBtn[recall::kStyles], throwBtn[3], syncBtn { "SYNC" }, pingBtn { "PING-PONG" }, freezeBtn { "FREEZE" }, holdBtn { "THROW" }, learnBtn { "LEARN" }, cutBtn { "CUT" }, killBtn { "KILL" }, moreBtn { "MORE" }, tapBtn { "TAP" }, revBtn { "REVERSE" }, sendBtn { "SEND" },
                     prevBtn { "<" }, nextBtn { ">" }, saveBtn { "SAVE" }, abBtn { "A" }, copyBtn { "A > B" }, undoBtn { "UNDO" }, redoBtn { "REDO" }, deltaBtn { "DELTA" }, helpBtn { "?" }, ecoBtn { "ECO" }, inspectBtn { "INSPECT" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAtt, pingAtt, freezeAtt, revAtt, sendAtt, ecoAtt, cutAtt;
    juce::String shownLearn; bool learnRight = false;
    juce::Array<int> presetOrder;                           // every preset in the order of the menu, for the arrows
    void stepPreset (int by);
    Knob time, division, repeats, wet, clear, age, swing, feel, accent, width, lowcut, highcut, mod, drive, dry, right, under, ring, gap, level;
    double taps[5] = {}; int tapCount = 0;
    juce::ComboBox presetBox;
    void fillPresets(); void savePreset(); void tip (juce::Component&, const char* text);
    std::map<juce::Component*, juce::String> tips; juce::String helpText; bool help = false;
    int undoTick = 0;
    int shownStyle = -1, shownThrow = -1, shownAB = -1, userCount = -1; juce::String shownName; bool shownSync = true, drawer = false;
};
}

// The window: the UI keeps its design size and is drawn scaled (50 to 200 %); the drawer makes it taller.
// Drag the corner to resize. The size and the drawer are saved with the project.
class RecallEditor : public juce::AudioProcessorEditor
{
public:
    explicit RecallEditor (RecallProcessor&);
    void resized() override;
    recall_ui::UI& content() { return ui; }
private:
    void fit (double scale);
    RecallProcessor& proc; recall_ui::UI ui; bool ready = false;
    static constexpr double kMin = 0.5, kMax = 2.0;
};
