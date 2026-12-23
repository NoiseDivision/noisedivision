// VERDICT's window: the case file. One painted surface of 1120 x 760, scaled as a whole.
#pragma once
#include "PluginProcessor.h"
#include <set>

class VerdictEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit VerdictEditor (VerdictProcessor&);
    ~VerdictEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override { dropHover = false; if (files.size() > 0) p.analyseFile (juce::File (files[0])); repaint(); }
    void showSpectrum (bool on) { showView (on ? 1 : 0); }
    void showView (int v);      // 0 song map, 1 spectrum, 2 balance (remembered with the instance)
    void showHelp (bool on, juce::Point<float> at) { help = on; hover = at; hovering = true; repaint(); }      // (pictures)
    void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override;      // (tests and pictures)
    void showDrawer (bool on) { drawer = on; repaint(); }      // the track type drawer
    void select (int i) { selected = i; selSet = { i }; repaint(); }
    void selectAlso (int i, bool toneList = false) { (toneList ? toneSet : selSet).insert (i); repaint(); }      // (tests and pictures)
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int kW = 1120, kH = 760;

private:
    struct Pal { juce::Colour ground, card, line, edge, ink, muted, map, grid, acc, onAcc, likely; };
    Pal pal() const;
    void timerCallback() override;
    juce::Font sans (float h, int weight = 0) const; juce::Font mono (float h, int weight = 0) const;      // weight: 0 medium, 1 semibold, 2 bold
    void drawHeader (juce::Graphics&, const Pal&); void drawDrawer (juce::Graphics&, const Pal&); void drawTip (juce::Graphics&, const Pal&); juce::String tipAt (juce::Point<float>) const; void drawMap (juce::Graphics&, const Pal&, juce::Rectangle<float>); void drawSpectrum (juce::Graphics&, const Pal&, juce::Rectangle<float>);
    void drawCards (juce::Graphics&, const Pal&); void drawBalance (juce::Graphics&, const Pal&, juce::Rectangle<float>); void drawToneCards (juce::Graphics&, const Pal&); void drawBalanceControls (juce::Graphics&, const Pal&);
    void slider (juce::Graphics&, const Pal&, juce::Rectangle<float>, const juce::String& name, const juce::String& value, float t, bool fromCentre = false) const; std::vector<int> toneOrder() const; juce::Rectangle<float> lineRect() const; void drawBottom (juce::Graphics&, const Pal&); void button (juce::Graphics&, const Pal&, juce::Rectangle<float>, const juce::String&, bool on, bool accent = false) const;
    void updateSpectrum(); std::vector<int> order() const;      // the exhibits as shown: the ones that are cut first, most sure first
    juce::Point<float> local (const juce::MouseEvent& e) const { const float s = (float) getWidth() / (float) kW; return { e.position.x / s, e.position.y / s }; }

    VerdictProcessor& p; std::vector<Item> items; std::vector<ToneItem> tone; int toneSel = 0; std::set<int> selSet { 0 }, toneSet { 0 }; int anchor = 0, toneAnchor = 0;
    void clickSelect (int index, const juce::ModifierKeys&, bool toneList); bool isSel (int i) const { return selSet.count (i) > 0; } bool isToneSel (int i) const { return toneSet.count (i) > 0; }
    const char* dragId = nullptr; juce::Rectangle<float> dragRect; int selected = 0, view = 0, seenVerdict = -1; juce::Point<float> hover; bool hovering = false; bool ready = false, drawer = false, help = false, dropHover = false, dragLine = false; float scroll = 0;
    juce::Typeface::Ptr tfSans[3], tfMono[2]; juce::Path logo; std::unique_ptr<juce::FileChooser> chooser;
    std::vector<std::pair<juce::Rectangle<float>, int>> mapHits, cardHits, depthHits;
    int depthDrag = -1; float depthStart = 0, depthY = 0; int depthAt (juce::Point<float>) const;
    verdict::FFT fft; std::vector<std::complex<float>> fbuf; std::vector<float> specIn, specOut; juce::Rectangle<float> plot;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VerdictEditor)
};
