#pragma once
#include "PluginProcessor.h"
#include "Look.h"
#include "ScalableEditor.h"
#include <juce_dsp/juce_dsp.h>

// a parameter-bound control base: the attachment and the parameter's text
struct ParamControl : public juce::Component, public juce::SettableTooltipClient
{
    ParamControl (BassyncerProcessor& p, const juce::String& id)
        : param (*p.apvts.getParameter (id)), att (param, [this] (float) { repaint(); }, nullptr) { att.sendInitialUpdate(); }
    float norm() const { return param.getValue(); }
    float real() const { return param.convertFrom0to1 (param.getValue()); }
    juce::String valueText() const { return param.getText (param.getValue(), 32); }
    juce::RangedAudioParameter& param; juce::ParameterAttachment att;
};

// a knob with its name and value under it
struct Knob : public ParamControl
{
    Knob (BassyncerProcessor& p, const juce::String& id, const juce::String& name, juce::Colour c) : ParamControl (p, id), title (name), accent (c) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { att.endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override;
    juce::String title; juce::Colour accent; float startNorm = 0; bool bipolar = false;
};

// a lit key bound to a bool parameter (or to one choice of a choice parameter)
struct Key : public ParamControl
{
    Key (BassyncerProcessor& p, const juce::String& id, const juce::String& t, int choice = -1, juce::Colour c = look::col::ion, bool seg = false)
        : ParamControl (p, id), textOn (t), choiceIndex (choice), accent (c), inSeg (seg) {}
    bool isOn() const { return choiceIndex < 0 ? real() > 0.5f : juce::roundToInt (real()) == choiceIndex; }
    void paint (juce::Graphics& g) override { look::key (g, getLocalBounds().toFloat().reduced (inSeg ? 0.0f : 0.5f), textOn, isOn(), isMouseOver(), accent, inSeg); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition())) return;
        if (choiceIndex < 0) att.setValueAsCompleteGesture (isOn() ? 0.0f : 1.0f); else att.setValueAsCompleteGesture ((float) choiceIndex);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    juce::String textOn; int choiceIndex; juce::Colour accent; bool inSeg;
};

// a number you drag up and down (the layer strips' LEVEL and FOLLOW)
struct ValueField : public ParamControl
{
    ValueField (BassyncerProcessor& p, const juce::String& id, juce::Colour c) : ParamControl (p, id), colour (c) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    void paint (juce::Graphics& g) override
    {
        if (isMouseOverOrDragging()) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 3); }
        look::text (g, valueText(), getLocalBounds().toFloat().withTrimmedRight (2), look::mono (11.5f), colour, juce::Justification::centredRight);
    }
    void mouseDown (const juce::MouseEvent&) override { startNorm = norm(); att.beginGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float sens = e.mods.isShiftDown() || e.mods.isAltDown() ? 1200.0f : 250.0f;
        att.setValueAsPartOfGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, startNorm - e.getDistanceFromDragStartY() / sens)));
    }
    void mouseUp (const juce::MouseEvent&) override { att.endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    juce::Colour colour; float startNorm = 0;
};

// spectra for the displays (the editor's thread)
struct Spectrum
{
    explicit Spectrum (int order) : fft (order), n (1 << order), buf ((size_t) (2 << order), 0.0f), win ((size_t) (1 << order)), raw ((size_t) (1 << order))
    {
        for (int i = 0; i < n; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (n - 1));
    }
    // fills `db` with the level (dBFS, a sine at 0 dBFS reads 0) at each of `cols` log-spaced frequencies f0..f1
    template <class Ring> void analyse (const Ring& r, double fs, double f0, double f1, int cols, std::vector<float>& db, float smooth)
    {
        r.latest (raw.data(), n);
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < n; ++i) buf[(size_t) i] = raw[(size_t) i] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data());
        if ((int) db.size() != cols) db.assign ((size_t) cols, -120.0f);
        const double norm = 4.0 / n;
        for (int c = 0; c < cols; ++c)
        {
            const double fa = f0 * std::pow (f1 / f0, (double) c / cols), fb = f0 * std::pow (f1 / f0, (double) (c + 1) / cols);
            const int ba = std::max (1, (int) std::floor (fa * n / fs)), bb = std::max (ba, (int) std::ceil (fb * n / fs));
            float m = 0; for (int b = ba; b <= std::min (bb, n / 2 - 1); ++b) m = std::max (m, buf[(size_t) b]);
            // between bins (low end, where a column is narrower than a bin): interpolate
            if ((fb - fa) * n / fs < 2.0) { const double bf = 0.5 * (fa + fb) * n / fs; const int b0 = (int) bf; const double t = bf - b0; m = (float) ((1 - t) * buf[(size_t) b0] + t * buf[(size_t) std::min (b0 + 1, n / 2 - 1)]); }
            const float v = (float) juce::Decibels::gainToDecibels (m * norm, -120.0);
            db[(size_t) c] = smooth > 0 ? db[(size_t) c] + (1.0f - smooth) * (v - db[(size_t) c]) : v;
        }
    }
    juce::dsp::FFT fft; int n; std::vector<float> buf, win, raw;
};

class BassyncerUI;

// MIX: the layers' spectra, the harmonics, the handovers (drag them), the mono zone
struct HandoverDisplay : public juce::Component, public juce::SettableTooltipClient
{
    explicit HandoverDisplay (BassyncerProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    float xOf (double f) const { return (float) (std::log10 (f / 20.0) / 2.0 * getWidth()); }
    double fOf (float x) const { return 20.0 * std::pow (10.0, 2.0 * x / getWidth()); }
    int handoverAt (float x) const;
    BassyncerProcessor& proc; Spectrum spec { 14 }; std::array<std::vector<float>, bs::kLayers> db; std::array<std::vector<float>, bs::kLinkSlots> dbSlot; int dragging = -1;
};

// MIX: the notes and the first handover following them
struct NotesView : public juce::Component, public juce::SettableTooltipClient
{
    explicit NotesView (BassyncerProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    BassyncerProcessor& proc;
};

// MIX: the two layers' waves at one handover, their sum, and the sum before the alignment
struct WavesView : public juce::Component, public juce::SettableTooltipClient
{
    explicit WavesView (BassyncerProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    BassyncerProcessor& proc; float sumDb = 0, beforeDb = 0;
};

// LINK, TUNE: one layer's tracks as spectra (each its colour), the note's harmonics marked on each. The selected track
// (click its spectrum or chip) shows its EQ line: a node on each harmonic (drag: gain up/down, width left/right or the
// wheel; it follows every note) and free bands at fixed frequencies (double-click empty space to add; drag: frequency
// and gain; wheel: Q; right-click: remove). At the side each track's BALANCE in the role, mute, EQ reset
struct TuneView : public juce::Component, public juce::SettableTooltipClient
{
    explicit TuneView (BassyncerProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { drag = {}; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent& e) override { hover = e.position; }
    std::vector<int> members() const;
    static juce::Colour memberColour (int layer, int j);
    BassyncerProcessor& proc; int layer = 1, sel = -1;
    // the drawing's geometry (for the mouse)
    juce::Rectangle<float> plot; double fLo = 20, fHi = 2000; float eqHalf = 100;
    float xOf (double f) const { return plot.getX() + (float) (std::log (f / fLo) / std::log (fHi / fLo)) * plot.getWidth(); }
    double fOf (float x) const { return fLo * std::pow (fHi / fLo, (x - plot.getX()) / plot.getWidth()); }
    float yEq (float db) const { return plot.getCentreY() - db / 12.0f * eqHalf; }
    struct Node { juce::Point<float> p; int kind, idx; };                       // kind 0 a harmonic, 1 a free band
    std::vector<Node> nodes; std::vector<std::pair<juce::Rectangle<float>, int>> chips;
    struct Hit { juce::Rectangle<float> r; int slot, kind; };                  // the faders: kind 1 balance, 2 mute, 3 EQ reset
    std::vector<Hit> hits;
    struct Drag { int kind = -1, idx = -1, slot = -1; float g0 = 0, w0 = 1, f0 = 100; } drag;
    juce::Point<float> hover; Spectrum spec { 14 }; std::array<std::vector<float>, bs::kLinkSlots> db;
};

// FOCUS: the low end before and after, the harmonics, the mud removed
struct LowEndDisplay : public juce::Component, public juce::SettableTooltipClient
{
    explicit LowEndDisplay (BassyncerProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    float xOf (double f) const { return (float) (std::log10 (f / 20.0) / std::log10 (25.0) * getWidth()); }
    int handleAt (juce::Point<float>) const;
    void mouseMove (const juce::MouseEvent&) override; void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverHandle = -1; repaint(); }
    BassyncerProcessor& proc; Spectrum spec { 14 }; std::vector<float> dbIn, dbOut; int dragging = -1, hoverHandle = -1;
    void drawGainCurve (juce::Graphics&, juce::Rectangle<float> plot);
    std::vector<double> hHi, hLo; float keyHi = -1, keyLo = -1, keyEdge = -1, keyFsL = -1;
};

struct EvenNotesView : public juce::Component, public juce::SettableTooltipClient { explicit EvenNotesView (BassyncerProcessor& p) : proc (p) {} void paint (juce::Graphics&) override; BassyncerProcessor& proc; };
struct PunchView : public juce::Component, public juce::SettableTooltipClient { explicit PunchView (BassyncerProcessor& p) : proc (p) {} void paint (juce::Graphics&) override; BassyncerProcessor& proc; };

// the whole UI, at its design size (1280 x 800); ScalableEditor draws it scaled
class BassyncerUI : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    explicit BassyncerUI (BassyncerProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::String getTooltip() override;                // (help: the painted parts of the header)
    juce::SharedResourcePointer<look::Fonts> lookRes;   // (first: everything below draws with its fonts; freed with the last editor)
    BassyncerProcessor& proc;
    void openTune (int layer, int selSlot = -1) { tuneLayer = layer; tune.sel = selSlot; layout(); }   // (the test tool)

private:
    void timerCallback() override;
    void layout();
    void presetMenu();
    void paintHeader (juce::Graphics&);
    void paintMix (juce::Graphics&);
    void paintFocus (juce::Graphics&);
    void paintGlue (juce::Graphics&, juce::Rectangle<float>);
    void paintStripSc (juce::Graphics&, int input);
    int scLayerOf (int input) const;
    std::array<juce::Rectangle<float>, bs::kLayers> rRoleSc;
    bool isMix() const { return proc.param ("mode") < 0.5f; }
    int lastLinkState = -1;

    juce::Image logo, logoPx; float logoPxScale = 0;   // the logo, made for the screen's exact pixel size (sharp)
    void drawLogo (juce::Graphics&);
    // header
    std::unique_ptr<Key> modeMix, modeFocus, live, hq, srcSc, srcLink;
    juce::Rectangle<float> rHeader, rModeSeg, rSrcSeg, rPitch, rQualSeg, rPrev, rName, rNext, rAB, rRole, rGroup;
    std::array<std::unique_ptr<Knob>, bs::kLayers> levelKnobs; std::unique_ptr<ValueField> lMatch, lBest;
    bool linkMode() const { return isMix() && proc.isLink(); }
    int ownLayer() const { return bs::roleLayer ((int) proc.param ("role")); }
    bool stackOwner() const { return ! linkMode() || (ownLayer() == bs::kTop && proc.tele.linkIsLeader.load()) || ! proc.tele.linkHasMain.load(); }
    void choiceMenu (const char* id, juce::Rectangle<float> at);
    // MIX
    HandoverDisplay handover; NotesView notes; WavesView waves; TuneView tune; int tuneLayer = -1; juce::Rectangle<float> rBack; std::array<juce::Rectangle<float>, bs::kLayers> rTuneBtn;
    std::vector<std::unique_ptr<Knob>> mixKnobs, focusKnobs;
    std::unique_ptr<Key> phaseAuto, evenOn, gainMatch, delta, punchy, smooth, regAuto, regManual, regSolo, edgeSharp, edgeSoft;
    std::array<std::unique_ptr<Key>, 3> glueKeys, glueFKeys; juce::Rectangle<float> rGlue, rGlueF;
    std::array<std::unique_ptr<Key>, bs::kLayers> solo, mute, flip;
    std::array<std::unique_ptr<ValueField>, bs::kLayers> level, follow;
    juce::Rectangle<float> rDisplay, rNotes, rWaves, rRight, rWaveTabs; std::array<juce::Rectangle<float>, bs::kLayers> rStrip;
    // FOCUS
    LowEndDisplay lowEnd; EvenNotesView evenView; PunchView punch;
    juce::Rectangle<float> rLow, rEven, rPunch; std::array<juce::Rectangle<float>, 6> rStat;
    int lastMode = -1;
    // HELP: the ? key in the header; pop-up explanations when it's on (remembered for every project)
    struct TipLook : public juce::LookAndFeel_V4
    {
        juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
        void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
        juce::TextLayout layoutOf (const juce::String&, float width) const;
    } tipLook;
    juce::Rectangle<float> rHelp; bool helpOn = false; std::unique_ptr<juce::TooltipWindow> tips;
    std::unique_ptr<juce::PropertiesFile> settings;
    void setHelp (bool on);
    void applyTips();
};

using BassyncerEditor = ScalableEditor<BassyncerUI>;
