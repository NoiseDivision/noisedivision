#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace dui
{
struct Pal                                                         // paper and wine
{
    // glass: the page (paper); panel: cards on it; rose: the wine red of the logo
    juce::Colour glass { 0xfff4efe6 }, panel { 0xfffbf8f2 }, line { 0xffe6ddd0 }, edge { 0xffd3c6b5 }, dim { 0xffb3a197 },
                 text { 0xff2a1418 }, muted { 0xff76595f }, rose { 0xff8b1026 }, gold { 0xffb07d1f }, ok { 0xff2f8a5c };
    juce::Colour stem[dc::kStems] { juce::Colour (0xffa8243c), juce::Colour (0xff9a5a2a), juce::Colour (0xff6e4a8a), juce::Colour (0xff3f6b4f) };   // vocals: bottle green
};
struct Fonts
{
    Fonts();
    juce::Font mono (float h) const { return juce::Font (juce::FontOptions (monoT).withHeight (h)); }
    juce::Font monoBold (float h) const { return juce::Font (juce::FontOptions (monoB).withHeight (h)); }
    juce::Font head (float h) const { return juce::Font (juce::FontOptions (headT).withHeight (h)); }
    juce::Typeface::Ptr monoT, monoB, headT;
};

// the whole window, drawn at 900 x 560 and scaled
class UI : public juce::Component, private juce::Timer
{
public:
    static constexpr int kW = 900, kH = 560;
    explicit UI (DecantProcessor&);
    ~UI() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent& e) override;
    bool keyPressed (const juce::KeyPress&) override;             // the standalone app: space plays and stops
    void pullNow() { timerCallback(); }
    void selectSection (int i) { pickSection (i); }                // (-1: the whole song)
    int shownSection() const { return selSec; }                     // which section the stem rows show (-1: the whole song)
    enum class Page { main, room, exporter, eq };
    void showPage (Page p, int roomStem = 3) { page = p; roomFor = roomStem; eqFor = roomStem; repaint(); }
    void setView (const dc::View& v) { view = v; adaptLive(); fixedView = true; repaint(); }   // for the pictures

private:
    void timerCallback() override;
    using R = juce::Rectangle<float>;
    // layout
    R rStemRow (int k) const, rStemBar (int k) const, rSolo (int k) const, rMute (int k) const, rKnob (int k) const;
    R rSongBtn() const, rA() const, rB() const, rDelta() const, rRoomBtn() const, rExportBtn() const;
    R rRef() const, rStyle() const, rMan() const, rRefName() const, rRoomToggle() const, rRoomLimit() const, rEqToggle() const, rSectionToggle() const;
    R rCapture() const, rLoad() const, rModel() const, rStop() const;
    R rRoomTab (int k) const, rBack() const;
    R rPick (int k) const, rLookAgain() const, rOpenModels() const;
    R rEqBtn (int k) const, rEqPlot() const, rEqTile (int b) const, rEqOn() const, rEqReset() const;
    R rModeAcc() const, rModeLive() const, rLiveModel() const, rLiveChange() const, rResync() const;
    R rLivePlot() const, rFocus (int k) const, rFader() const, rFocusBtn (int b) const, rPlay() const, rLufs() const, rGuard() const, rSecTag() const;
    R rWave() const, rAddLine() const, rAutoLines() const;
    // BY SECTION by hand: the lines (song frames after 0) as shown, where x falls, which line is near, which section holds x
    std::vector<long> secStarts() const; float secX (long frame) const; long secFrame (float x) const; int secLineAt (juce::Point<float>) const; int secAt (float x) const;
    void secCommit (const std::vector<long>& starts, const std::vector<dc::Settings::Copy>& copies);
    void secAdd (long frame); void secRemove (int line);
    // a section picked by a click: the stem rows show it, and a bar dragged trims that section only
    int selSec = -1; std::array<double, dc::kStems> selTrim {}; bool selTrimLive = false;
    // BY SECTION follows the song: when the playhead crosses a line, the window goes to that section's settings (a click
    // shows another one until the next line; WHOLE SONG stays until it is let go)
    int playSec = -1; bool wholeSong = false; double selKnob[2] {}; bool selKnobLive[2] {};
    int sectionPlaying() const; bool sectionKnobs() const; void followSections(); void pickSection (int i);
    void selKnobCommit (int k, double v);                          // the shown section's own AMOUNT (0) or RANGE (1); below 0: the song's
    float knobNorm (int k) const; float knobValue (int k) const;
    bool sectionShown (dc::Plan& pl, dc::Balance& now) const;
    void selTrimCommit();
    int secDrag = -1, copyFrom = -1, copyTo = -1; long secDragFrame = 0; std::vector<long> secPending; double secPendingAt = 0;   // LIVE: the spectrum, the focus rows, the gain fader, solo / mute / EQ
    R rExVersion (int v) const, rExRow (int k) const, rExGo() const, rExClose() const;

    void drawHeader (juce::Graphics&);
    void drawMain (juce::Graphics&);
    void drawFirstRun (juce::Graphics&);
    void drawRoom (juce::Graphics&);
    void drawExport (juce::Graphics&);
    void drawEq (juce::Graphics&);
    static void powerToPoints (const float* power, int bins, double binHz, std::array<float, 480>& out);
    juce::Point<float> eqNode (int b) const;                       // where band b's point sits on the plot
    int eqHit (juce::Point<float>) const;
    float eqX (double hz) const; double eqHz (float x) const; float eqY (double db) const; double eqDb (float y) const;
    void button (juce::Graphics&, R, const juce::String&, bool on, bool strong = false);
    void knob (juce::Graphics&, int k);
    void songMenu();
    void styleMenu();
    void chooseFile (const juce::String& title, const juce::String& pattern, std::function<void (const juce::File&)> then, bool folder = false);
    float barX (double rel, const R& bar) const;
    bool player() const { return proc.session.hasPlayer(); }       // the standalone app plays the song by itself
    void playStop() { proc.session.play (! proc.session.playing()); }
    bool hasSong() const { return view.hasSong; }
    bool liveMode() const { return proc.param ("live") > 0.5f; }
    void adaptLive();                                              // LIVE: its numbers shown in the main page's places
    void drawLiveOverview (juce::Graphics&, R);
    void drawLive (juce::Graphics&);                              // LIVE: the spectrum, the focus and its gain
    void updateLiveSpectrum();
    int focus() const { return juce::jlimit (0, dc::kStems - 1, (int) std::lround (proc.param ("focus"))); }
    void chooseLiveModel();

    DecantProcessor& proc; Pal pal; Fonts fonts; juce::Image paper; std::unique_ptr<juce::Drawable> logo;   // the logo as vector shapes: sharp at any size
    void makePaper();                                              // the paper texture and the wine splashes, drawn once
    dc::View view; bool fixedView = false;
    Page page = Page::main; int roomFor = 3, eqFor = 3, eqDrag = -1, eqHover = -1; juce::Point<float> eqGrab;
    // the EQ page's spectrum: the stem as it plays, or (stopped) its average over the song
    static constexpr int kSpecPts = 480;   // (powerToPoints above uses the same number)
    void updateSpectrum();
    std::array<float, kSpecPts> specLive {}, specSong {}; bool specLiveOn = false, specSongOk = false;
    std::array<float, kSpecPts> specIn {}, specFocus {}; bool specInOn = false; long long specLiveW = -1; int specFocusFor = -1;   // LIVE: the song as it comes in, the focus
    std::vector<float> avgIn, avgFocus, avgEq;                    // power per bin, averaged over time (about 0.3 s)
    static void average (std::vector<float>& avg, const std::vector<float>& fresh, bool start);
    int modelTick = 0, modelFiles = -1;
    mutable double sepStarted = 0; mutable float sepLastP = 0;   // decanting: when it began, for the time left
    long long specLastW = -1; double specLastNew = 0; int specSongFor = -1; double specSongLen = -1;
    std::array<bool, dc::kStems + 1> exWhich { true, true, true, true, false }; bool exRebalanced = true;
    juce::Point<float> hover { -1, -1 };
    juce::String dragId; float dragStart = 0; int dragStem = -1; juce::Point<float> down;
    std::unique_ptr<juce::FileChooser> chooser;
    float playhead = 0; bool synced = false;
};
}

class DecantEditor : public juce::AudioProcessorEditor
{
public:
    explicit DecantEditor (DecantProcessor&);
    void resized() override;
    dui::UI& ui() { return view; }
private:
    dui::UI view;
};
