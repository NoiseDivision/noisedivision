#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

namespace flui
{
    const juce::Colour bg (0xff0f1314), panel (0xff151a1c), screen (0xff060908), line (0xff252e30);
    const juce::Colour green (0xff46f08f), greenHot (0xffd4ffe6), mint (0xff9dffc6), amber (0xffffb340), red (0xffff4d5a);
    const juce::Colour text (0xffe8eeee), dim (0xff7a8689), faint (0xff3c4749);
}

class FlatLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FlatLookAndFeel();
    juce::Typeface::Ptr oswald, mont;
    juce::Font title (float size, float tracking = 0.0f) const;
    juce::Font body (float size, float tracking = 0.0f) const;
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
};

// A horizontal slider that drags relative to where you grab it (no jump), with ALT (or SHIFT) for fine moves
class FineSlider : public juce::Slider
{
public:
    FineSlider() { setSliderStyle (LinearHorizontal); setTextBoxStyle (NoTextBox, true, 0, 0); setSliderSnapsToMousePosition (false); setVelocityModeParameters (1.0, 1, 0.0, false); }   // (ALT must not switch JUCE's own drag mode)
    void mouseDown (const juce::MouseEvent& e) override { lastX = e.position.x; juce::Slider::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! isEnabled() || e.mods.isPopupMenu()) return;
        const double dx = e.position.x - lastX; lastX = e.position.x;
        const double w = juce::jmax (20.0, (double) getWidth() - 12.0);
        const double fine = (e.mods.isAltDown() || e.mods.isShiftDown()) ? 0.05 : 1.0;   // ALT: 20x finer
        setValue (getValue() + dx / w * (getMaximum() - getMinimum()) * fine, juce::sendNotificationSync);
    }
private:
    float lastX = 0.0f;
};

// The clipper's drawer: slides out of the CLIPPER panel over the panels to its left. A fine DRIVE slider and
// PEAKSLAYER's curve controls (SHAPE, SPLIT; SLAY's SHRED / TILT / EDGE / STEREO; MASK's HIDE / TILT)
class ClipDrawer : public juce::Component
{
public:
    ClipDrawer (FlatlineProcessor&, FlatLookAndFeel&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();   // which knobs show (they follow the clip mode)
private:
    struct K { juce::Slider s; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; juce::String id, label; };
    FlatlineProcessor& proc; FlatLookAndFeel& lnf;
    FineSlider drive; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> driveAtt;
    std::array<K, 8> k;
    std::vector<K*> shown;
    int modeNow = -1;
    juce::TextButton lowsBtn { "LONG LOWS" }; std::unique_ptr<juce::ButtonParameterAttachment> lowsAtt;   // the clipper's LONG LOWS
};

// GAIN: a round tank that fills from the bottom; the surface is a flat glowing line (the logo's cut)
class GainTank : public juce::Component, public juce::SettableTooltipClient
{
public:
    GainTank (juce::RangedAudioParameter&, FlatLookAndFeel&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent& e) override { hover = zone (e); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = 0; repaint(); }
private:
    int zone (const juce::MouseEvent&) const;   // 1 up arrow, -1 down arrow, 0 body
    void nudge (float db);
    juce::RangedAudioParameter& prm;
    FlatLookAndFeel& lnf;
    juce::ParameterAttachment att;
    float value = 0.0f, dragStart = 0.0f; int hover = 0; bool dragging = false;
};

// the monitor: WAVE (output, gain reduction from the top, clip marks, lift from the bottom) or SPECTRUM
class Monitor : public juce::Component, public juce::SettableTooltipClient
{
public:
    Monitor (FlatlineProcessor&, FlatLookAndFeel&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    void showClipView (bool on);   // the clipper's drawer opens / closes the CLIP view
    int alarm = 0;   // 0 fine, 1 working hard, 2 over-limited (colours the loudness readouts)
private:
    void paintWave (juce::Graphics&);
    void paintSpectrum (juce::Graphics&);
    void paintSnap (juce::Graphics&);
    void paintClip (juce::Graphics&);
    bool spectrum() const;
    int view() const;                       // 0 WAVE, 1 SPECTRUM, 2 SNAP (the test wave; SNAP style only)
    void setView (int v, bool byUser);
    // SNAP: a saw or a sine with a +8 dB burst, run through a copy of the limiter at the current settings
    void runSnapDemo();
    std::unique_ptr<fl::Engine> demo;
    std::vector<float> demoY, demoG, demoPre; float demoCeil = 0.9f; double demoKey = -1.0;
    int prevView = 0; juce::uint32 autoBack = 0; double lastKnobs = -1.0;   // turning a SNAP knob opens the view; it goes back after a pause
    juce::TextButton snapBtn { "SNAP" }, sawBtn, sineBtn, mixBtn;
    FlatlineProcessor& proc; FlatLookAndFeel& lnf;
    juce::TextButton waveBtn { "WAVE" }, specBtn { "SPECTRUM" }, clipBtn { "CLIP" };
    int beforeClip = 0; float clipScale = 1.2f, clipMid = 0, clipAmp = 1, lineTopY = 0, lineBotY = 0;   // the CLIP view's scale and lines
    int dragLine = 0; float dragStartDrive = 0; float lastDragY = 0;
    std::vector<fl::Engine::Column> cols;
    juce::dsp::FFT fft { 12 };
    std::vector<float> fftBuf, win, specPre, specPost;
    bool dragCeil = false; float dragStartDb = 0;
    float ceilY = 70.0f;
};

class FlatContent : public juce::Component, private juce::Timer
{
public:
    static constexpr int kW = 1390, kH = 720;
    FlatContent (FlatlineProcessor&, FlatLookAndFeel&);
    ~FlatContent() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    juce::String loadTip (juce::Point<int>) const;   // the hover readout over the LOAD page (public: the screenshot tool prints it)
private:
    int secLastState = 0; juce::uint32 secDoneUntil = 0;   // (SECTIONS' readout: DONE for a moment)
    void timerCallback() override;
    void setHelp (bool on);
    void renderBackground (float scale);
    void startLearn();
    void refreshPresetBox();

    struct Knob { juce::Slider s; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; juce::String id, label; juce::Point<int> c; int r = 28; };
    FlatlineProcessor& proc; FlatLookAndFeel& lnf;
    Monitor monitor;
    GainTank tank;
    Knob ceiling, release, link, transient, upAmount, upBelow, clipDrive, snapTime, snapAmt, snapBite, glue, focus;
    std::unique_ptr<ClipDrawer> drawer; void setDrawer (bool open);
    FineSlider pushSlider; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pushAtt;   // LOW FOCUS PUSH
    FineSlider sectionsSlider; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sectionsAtt;   // SECTIONS (GAIN panel)
    Knob* knobs[12] { &ceiling, &release, &link, &transient, &upAmount, &upBelow, &clipDrive, &snapTime, &snapAmt, &snapBite, &glue, &focus };
    void paintLoad (juce::Graphics&);
    struct LoadHover : juce::Component, juce::TooltipClient
    {
        std::function<juce::String (juce::Point<int>)> tip; std::function<void()> click;
        juce::String getTooltip() override { return tip ? tip (getMouseXYRelative() + getPosition()) : juce::String(); }
        void mouseDown (const juce::MouseEvent&) override { if (click) click(); }
    } loadHover;
    void showStyleKnobs();   // SNAP: TIME, SNAP, BITE take RELEASE, LINK and TRANSIENTS' places
    juce::TextButton styleBtn[5], autoBtn { "AUTO" }, upLed, clipLed, softBtn { "SOFT" }, hardBtn { "HARD" }, maskBtn { "MASK" },
                     cleanBtn { "CLEAN" }, slayBtn { "SLAY" }, drumsBtn { "DRUMS" }, drawerBtn, glueBtn[4],
                     smartBtn { "SMART" }, highBtn { "HIGH LAT" }, limLowsBtn { "LONG LOWS" }, meterBtn { "METERS" }, loadBtn { "LOAD" },
                     bypassBtn { juce::String::fromUTF8 ("BYPASS \xc2\xb7 LEVEL MATCHED") }, deltaBtn { "DELTA" }, advBtn { "ADVANCED" },
                     learnBtn { "LEARN" }, tMinus { "-" }, tPlus { "+" }, prevBtn { "<" }, nextBtn { ">" }, helpBtn { "?" };
    juce::TextButton partsBtn { "PARTS" }; std::unique_ptr<nd::PartsPanel> partsPanel; void openParts();
    juce::ComboBox presetBox;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> atts;
    std::unique_ptr<juce::ButtonParameterAttachment> autoAtt, upAtt, clipAtt, bypassAtt, deltaAtt, limLowsAtt;
    std::unique_ptr<juce::TooltipWindow> tooltips;
    std::unique_ptr<juce::PropertiesFile> settings;
    juce::Image bg; float bgScale = 0;

    // shown values (smoothed for the eye)
    // LOAD view (the meter column's second page): what fills the limiter
    bool loadView = false; void setLoadView (bool on);
    std::array<float, 6> ldLim {}, ldLoud {}, ldSave {}, ldLufs {}, ldPeak {}, ldCrest {}, ldFreq {}, ldBHeld {}, ldBSide {}; float ldHeld = 0, ldSide = -100, ldLimited = 0;
    float lufsS = -120, lufsI = -120, tp = -120, gr = 0, grMax = 0, clip = 0, lift = 0, clean = 100, plr = 0;
    // LEARN
    bool learning = false; int learnTicks = 0, learnGood = 0;
    // the last 10 s of short-term loudness at the current GAIN (cleared when GAIN moves), so LEARN can act at once
    std::vector<float> hist; int settle = 0; float lastGain = -1.0e9f, calib = 0;   // lastGain: a signature of the settings
    juce::String learnMsg;
};

class FlatlineEditor : public juce::AudioProcessorEditor
{
public:
    explicit FlatlineEditor (FlatlineProcessor&);
    ~FlatlineEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff0b0e0f)); }
private:
    FlatLookAndFeel lnf;
    FlatContent content;
    bool ready = false;   // don't remember the size until the window has its real one
};
