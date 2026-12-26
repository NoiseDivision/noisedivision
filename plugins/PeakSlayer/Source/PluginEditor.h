#pragma once
#include "PluginProcessor.h"
#include "ScalableEditor.h"
#include "SlayerLookAndFeel.h"

// The display: the sound after INPUT scrolling past, with the clip lines on it. The lines are the controls:
//   drag a line            both lines move (they are linked): down = clip deeper (the output stays at the ceiling)
//   Alt-drag a line        only that line moves (the top and bottom clip apart: asymmetric)
//   drag a SHRED line       (SLAY) how deep the moving threshold reaches under the clip line
//   double-click a line    back to its start (CLIP 5, lines linked, SHRED 2 dB)
//   double-click a tag     type a value
//   mouse wheel            the view's length (1, 2 or 4 bars while the DAW plays, else seconds)
class ClipDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    ClipDisplay (PeakSlayerProcessor&, SlayerLookAndFeel&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool anyClip = false;    // something was clipped in the view (the SLAYING light)

    // (public for the tests)
    float yOfLevel (float lin) const;       // linear level (+ up, - down) -> y
    float dbOfY (float y, bool top) const;  // y -> dB for a line on that side
    void settleZoom();                      // the zoom straight to where it's going

    // the analysis behind the display, run on the window's timer (never on the audio):
    //   the peak map: the peaks of the last ~10 s (one per 512 samples), what share the lines cut, the deepest cut;
    //   the audibility lane: for each 1024-sample frame, how far the clipping's error sticks out over what the music
    //   around it masks (third-octave bands, the same spreading as MASK), in dB (<= 0 = hidden)
    void analyse();
    float cutShare() const { return cutPct; }
    float deepestCut() const { return maxCutDb; }
    void setTopPercent (float pct);          // put the lines where they cut this share of the peaks
    bool frozen = false;
    void setFrozen (bool on);               // freezing puts a downbeat (or, without the DAW's bars, the loudest hit) in the middle
    juce::Rectangle<float> freezeRect() const { return { (float) getWidth() - kMapW - 178.0f, 5.0f, 62.0f, 17.0f }; }
    juce::Rectangle<float> lengthRect (int i) const { return { freezeRect().getX() - 8.0f - 3.0f * 22.0f + (float) i * 22.0f, 5.0f, 21.0f, 17.0f }; }
    int viewLength() const;                 // 0, 1, 2: 1, 2 or 4 bars / seconds
    void setViewLength (int i);
    float hiddenDb() const { return hiddenShown; }   // how far under the masking the clipping sits now (dB; < 0 = audible)
    bool anythingCut() const { return cutRecently; }
    // (the tests) where the loudest hit of the frozen view is, as a share of its width (0.5 = the middle)
    float frozenLoudestAt() const;
    long long frozenCentreSample() const { return frozenStart + frozenSpan / 2; }
    long long frozenSpanSamples() const { return frozenSpan; }
    bool barsShown() const { return barsNow; }

private:
    enum Target { None, Top, Bottom, ShredTop, ShredBottom };
    float lineDb (bool top) const;          // where each clip line is (dB under 0 dBFS, after INPUT)
    float shredDb (bool top) const;          // SLAY: the SHRED line under it
    Target hit (juce::Point<float>) const;
    juce::Rectangle<float> tagRect (Target) const;
    void setLines (float topDb, float bottomDb, bool gesture);
    void typeValue (Target);

    float param (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void setParam (const char* id, float v);

    PeakSlayerProcessor& proc;
    SlayerLookAndFeel& lnf;
    Target hover = None, dragging = None;
    bool dragAlone = false;
    float dragOtherDb = 0.0f;
    // the view's zoom: the shallower clip line sits at 75 % of the way to the edge; what's over it is squeezed into
    // the last part (so a deep clip doesn't fill the view with red). It glides after a change, and holds while dragging
    float zoomRef = 0.5f;
    void updateZoom();
    std::unique_ptr<juce::TextEditor> editor;
    juce::Random speckle;

    // ---- the analysis
    static constexpr float kMapW = 58.0f, kLaneH = 9.0f;
    static constexpr int kHop = 512, kFrame = 1024, kPeakRing = 1024, kAudRing = 1 << 14;
    // the wave's history: one bucket per 32 samples (the extremes in and out, the RMS out, the energy in three bands
    // for the colour), ~87 s at 48 kHz, ~22 s at 192 kHz
    static constexpr int kB = 32, kBuckets = 1 << 17;
    struct Bucket { float ihi = 0, ilo = 0, ohi = 0, olo = 0, rms = 0, eL = 0, eM = 0, eH = 0; };
    std::vector<Bucket> buckets = std::vector<Bucket> ((size_t) kBuckets);
    long long nextBucket = 0;
    float lp1 = 0.0f, lp2 = 0.0f;                    // the band split for the colour (one-pole, 250 Hz and 3 kHz)
    // the DAW's bars, in this window's sample count
    struct Sync { bool ok = false; long long abs = 0; double ppq = 0, bpm = 0, barLen = 4, barStart = 0, fs = 48000; };
    Sync sync, frozenSync;
    bool barsNow = false;
    double ppqAt (const Sync&, long long absSample) const;
    long long spanSamples (const Sync&) const;
    long long frozenStart = 0, frozenSpan = 0, frozenPeakEnd = -1, frozenBucketEnd = 0;
    void computeCutStats();
    void centreFrozen();
    // the live "hidden under the music" readout
    float hiddenShown = 0.0f; bool cutRecently = false;
    juce::dsp::FFT fft { 10 };
    std::vector<float> fftIn = std::vector<float> (2048, 0.0f), fftOut = std::vector<float> (2048, 0.0f), window = std::vector<float> (1024, 0.0f);
    std::vector<std::pair<int, int>> bands;          // third-octave bins
    std::vector<float> spread;                      // band x band
    double bandRate = 0.0;
    long long absPos = 0, nextFrame = 0, nextPeak = 0;   // samples written in all, by this window's count
    int lastWrite = -1;
    std::array<float, kPeakRing> peakPos {}, peakNeg {};
    std::array<float, kAudRing> aud {};
    float cutPct = 0.0f, maxCutDb = 0.0f;

    float waveH() const { return (float) getHeight() - kLaneH - 8.0f; }
    float audAt (long long absSample) const;        // the audibility around a sample (dB over masking)
    void prepareBands (double fs);
    juce::Rectangle<float> mapRect() const { return { (float) getWidth() - kMapW - 2.0f, 24.0f, kMapW - 4.0f, (float) getHeight() - 24.0f - kLaneH - 8.0f }; }
    float waveW() const { return (float) getWidth() - kMapW - 2.0f; }
    float dragStartY = 0.0f, dragStartDb = 0.0f;
};

// The UI at its design size. PeakSlayerEditor (below) wraps it to make it resizable.
class PeakSlayerUI : public juce::Component, private juce::Timer
{
public:
    explicit PeakSlayerUI (PeakSlayerProcessor&);
    ~PeakSlayerUI() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void updateHeat();
    void updateFilterLabels();
    void updateMode();

    void drawMeters (juce::Graphics&, juce::Colour edge, float heat);

    // presets
    void refreshPresetList();
    void stepPreset (int delta);
    void showSaveDialog();
    void showDeleteDialog();

    PeakSlayerProcessor& processor;
    SlayerLookAndFeel lnf;                      // declared before the widgets so it outlives them
    std::unique_ptr<juce::AlertWindow> dialog;  // save / delete prompt
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;   // the hover descriptions, while HELP is on
    std::unique_ptr<juce::PropertiesFile> settings;        // remembers HELP on / off
    juce::TextButton helpButton { "?" };
    void setHelp (bool on);

    juce::Image logo;
    juce::Rectangle<float> logoArea, meterArea, knobArea, filterArea, modeArea;

    ClipDisplay display;

    // MODE: four buttons (CLEAN, DRUMS, MASK, SLAY), one lit
    std::array<juce::TextButton, PeakSlayerProcessor::kModes> modeButtons;
    std::unique_ptr<juce::ParameterAttachment> modeAttach, clipAttach;
    juce::Label modeInfo;
    int shownMode = -1;

    // the knob row
    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach; };
    Knob inKnob, shapeKnob, depthKnob, tiltKnob, edgeKnob, stereoKnob, hideKnob, mtiltKnob, clipKnob, mixKnob, outKnob;
    // the transient shapers: TRAN and SUST before the clipper (by INPUT) and after it (by OUTPUT), as faders
    Knob inTran, inSust, outTran, outSust;
    void setupFader (Knob&, const char* id, const juce::String& name, const juce::String& tip);
    void setupKnob (Knob&, const char* id, const juce::String& name, const juce::String& tip, bool bipolar = false, double reset = 0.0);
    juce::Label modeHint;   // in place of the mode knobs, for CLEAN / DRUMS

    juce::Slider filterSlider;   // two handles: HPF (left) and LPF (right)
    juce::Label hpLabel, lpLabel, bandLabel;
    // SECTIONS (in the clip band bar): a slider that drags from where you grab it, ALT (or SHIFT) for fine moves
    struct FineSlider : juce::Slider
    {
        FineSlider() { setSliderStyle (LinearHorizontal); setTextBoxStyle (NoTextBox, true, 0, 0); setSliderSnapsToMousePosition (false); setVelocityModeParameters (1.0, 1, 0.0, false); }
        void mouseDown (const juce::MouseEvent& e) override { lastX = e.position.x; juce::Slider::mouseDown (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! isEnabled() || e.mods.isPopupMenu()) return;
            const double dx = e.position.x - lastX; lastX = e.position.x;
            const double fine = (e.mods.isAltDown() || e.mods.isShiftDown()) ? 0.05 : 1.0;   // ALT: 20x finer
            setValue (getValue() + dx / juce::jmax (20.0, (double) getWidth() - 12.0) * (getMaximum() - getMinimum()) * fine, juce::sendNotificationSync);
        }
        float lastX = 0.0f;
    };
    struct ClickLabel : juce::Label { std::function<void()> onClick; void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); } };
    FineSlider secSlider; juce::Label secLabel; ClickLabel secReadout;
    juce::TextButton partsButton { "PARTS" }; std::unique_ptr<nd::PartsPanel> partsPanel; void openParts(); int secLastState = 0; juce::uint32 secDoneUntil = 0;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> secAttach;
    void updateSections();
    juce::ToggleButton hqButton { "HQ" }, safeButton { "SAFE" }, deltaButton { "DELTA" };
    juce::ComboBox osBox, ditherBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ditherAttach;
    juce::TextButton lowsButton;        // the clip band bar's left: LONG LOWS / SPLIT (the clip band's way)
    std::unique_ptr<juce::ParameterAttachment> lowsAttach;
    juce::TextButton ceilButton;        // on the display's top left: CEILING HARD / SMOOTH
    std::unique_ptr<juce::ParameterAttachment> ceilAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> osAttach;

    juce::ComboBox presetBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, saveButton { "SAVE" }, deleteButton { "DELETE" };

    using ButtonAttach = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<juce::ParameterAttachment> hpfAttach, lpfAttach;
    std::unique_ptr<ButtonAttach> hqAttach, safeAttach, deltaAttach;

    // meter display state (updated on the timer)
    struct PeakDisplay
    {
        float db = -100.0f, holdDb = -100.0f;
        int holdFrames = 0;
        void update (float newDb) noexcept;   // fast attack, 30 dB/s release, 1.5 s hold
    };
    PeakDisplay inPeak, outPeak;
    float rmsDb = -100.0f, lufs = -100.0f;
    int idleFrames = 0, frameCount = 0;
    std::uint32_t lastBlocks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PeakSlayerUI)
};

//==============================================================================
// The plugin window: the UI above, scaled to whatever size the window is dragged to.
class PeakSlayerEditor : public ScalableEditor<PeakSlayerUI>
{
public:
    explicit PeakSlayerEditor (PeakSlayerProcessor& p) : ScalableEditor (p) {}
};
