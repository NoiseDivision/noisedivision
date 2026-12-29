#pragma once
#include "PluginProcessor.h"
#include "ScalableEditor.h"
#include <functional>

namespace wui
{
using R = juce::Rectangle<float>;
const juce::Colour kGround (0xff0b1a16), kPanel (0xff0e211c), kPanel2 (0xff10241f), kWell (0xff132b25), kLine (0xff1e3d35), kEdge (0xff23443b), kEdge2 (0xff2e5a4e),
                   kText (0xffe8f1ec), kSoft (0xffc9ddd4), kMuted (0xff8fb3a5), kDim (0xff6e9486), kMint (0xff5ee6b0), kChip (0xff173a31), kWarn (0xffe4b363);

struct Fonts
{
    Fonts();
    juce::Font head (float h) const { return juce::Font (juce::FontOptions (bold).withHeight (h)); }
    juce::Font body (float h) const { return juce::Font (juce::FontOptions (regular).withHeight (h)); }
    juce::Font semi (float h) const { return juce::Font (juce::FontOptions (semibold).withHeight (h)); }
    juce::Font mono (float h) const { return juce::Font (juce::FontOptions (monoFace).withHeight (h)); }
    juce::Typeface::Ptr bold, regular, semibold, monoFace;
};

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    explicit LookAndFeel (const Fonts& f);
    juce::Font getPopupMenuFont() override { return fonts.body (15.0f); }
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
private:
    const Fonts& fonts;
};

// The whole window, drawn at its design size (1200 x 780, or 966 with the MORE drawer open); ScalableEditor scales it.
class WaverUI : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    explicit WaverUI (WaverProcessor&);
    ~WaverUI() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override;
    std::function<void()> onSizeChange;

    // (tests and pictures)
    void setDrawer (bool open);
    bool drawerOpen() const { return proc.pref ("drawer", false); }
    void applyPrefs();

    struct Ctl { juce::String id, label; R r; bool knob = false; std::function<juce::String()> text; std::function<void()> click; juce::String tip; float dimmed = 0; };
    const std::vector<Ctl>& controls() { layout(); return ctls; }

private:
    void timerCallback() override { updateSpectrum(); repaint(); }
    void layout();
    Ctl* at (juce::Point<float>);
    juce::String valueText (const juce::String& id) const;
    float norm (const juce::String& id) const;
    void typeIn (const Ctl&);
    void presetMenu();
    void drawKnob (juce::Graphics&, const Ctl&) const;
    void drawView (juce::Graphics&, R) const;
    void drawLfo (juce::Graphics&, R) const;
    // which slot the main area edits (1: the second, when it is on), and an effect control's id in that slot
    int slot() const { return proc.pref ("editB", false) && proc.param ("bOn") > 0.5f ? 1 : 0; }
    juce::String pid (const juce::String& id) const { return slot() == 1 && WaverProcessor::fxIds().contains (id) ? "b_" + id : id; }
    int type() const { return juce::roundToInt (proc.param (pid ("type"))); }
    juce::String rateId() const { return proc.param (pid ("sync")) > 0.5f ? pid ("div") : pid ("rateHz"); }
    void updateSpectrum();

    WaverProcessor& proc;
    Fonts fonts;
    LookAndFeel lnf { fonts };
    juce::TooltipWindow tips { this, 700 };
    std::unique_ptr<juce::Drawable> logo;
    std::vector<Ctl> ctls;
    std::vector<float> specL, specR;          // the output's spectrum, smoothed, in dB, one value per 2 pixels of the view
    juce::String dragId; float dragStart = 0; float dragY = 0;
    juce::Point<float> mouse() const { return getMouseXYRelative().toFloat(); }
};
} // namespace wui

class WaverEditor : public ScalableEditor<wui::WaverUI>
{
public:
    explicit WaverEditor (WaverProcessor& p) : ScalableEditor<wui::WaverUI> (p) {}
};
