#pragma once
#include "Theme.h"
#include "Engine.h"

namespace vt
{
enum ModType { mLoudness = 0, mTruePeak, mSpectrum, mSpectrogram, mWaveform, mStereo, mScope, mVU, mKey, mPulse,
               // PRO
               mDynamics, mStereoBands, mMonoPhase, mBits, mTonal,
               // ORIGINALS
               mTranslate, mBassTuner, mClash, mEnergy, mRecord,
               // LAB
               mTerrain, mGalaxy, mAura, mPhosphor, mGroove, mDna,
               // MIXING
               mBeatGrid, mPump, mStereoSpectro, mKickShape, mMud, mTails,
               // MUSIC
               mPitch, mChords,
               // LAB, again
               mCone,
               // MIXING, again
               mMasking,
               // a place still to fill (the EMPTY layouts)
               mEmpty,
               // PEAKMAP (after EMPTY: the saved layouts keep their numbers)
               mPeakTerrain, mPeakEvents, mPeakBands, mHeadroom,
               mStereoWidth,                                   // (new modules after the last: saved layouts keep their numbers)
               mCount };
const char* modName (int t);
const char* modKey (int t);                                 // the settings prefix (plain ASCII)
juce::Colour modColour (int t);
int modGroup (int t);                                       // 0 meters, 1 pro, 2 originals, 3 lab, 4 mixing, 5 music
const char* groupName (int g);
void addModuleMenu (juce::PopupMenu& m, int firstId, std::function<bool (int)> ticked);   // every module, by group

// everything a module needs: the engine and its settings (shared by every module of the same kind)
struct ModCtx
{
    Engine& engine;
    juce::ValueTree settings;                               // child "SET" of the plugin state
    std::function<void (int slot, int type)> swap;          // change the module in a slot (the layout owner)
    std::function<void()> removeFromStrip;                  // only in the strip
};

class ModuleView : public juce::Component, public juce::SettableTooltipClient
{
public:
    ModuleView (int type, ModCtx& c, int slot);
    ~ModuleView() override;
    int type() const { return kind; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { mouse = e.position; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { mouse = { -1, -1 }; repaint(); }
    bool compact() const { return getHeight() < 150; }
    bool framed = true;                                     // the panel and its title (the strip draws its own)

protected:
    virtual void draw (juce::Graphics&, juce::Rectangle<float> area) = 0;
    virtual void options (juce::PopupMenu&) {}              // module settings (ids 1..899)
    virtual void option (int) {}
    virtual juce::String info() const { return {}; }        // the right side of the title
    int get (const char* key, int def) const { return (int) ctx.settings.getProperty (juce::Identifier (juce::String (modKey (kind)) + "_" + key), def); }
    void set (const char* key, int v) { ctx.settings.setProperty (juce::Identifier (juce::String (modKey (kind)) + "_" + key), v, nullptr); repaint(); }
    static void add (juce::PopupMenu& m, int id, const juce::String& t, bool on) { m.addItem (id, t, true, on); }
    float scale (juce::Graphics& g) const { return g.getInternalContext().getPhysicalPixelScaleFactor(); }
    Engine& eng() const { return ctx.engine; }
    ModCtx& ctx; int kind, slot; juce::Point<float> mouse { -1, -1 };
};

std::unique_ptr<ModuleView> createModule (int type, ModCtx&, int slot);
std::unique_ptr<ModuleView> createModule2 (int type, ModCtx&, int slot);   // PRO, ORIGINALS, LAB (Modules2.cpp)
std::unique_ptr<ModuleView> createModule3 (int type, ModCtx&, int slot);
std::unique_ptr<ModuleView> createModule4 (int type, ModCtx&, int slot);   // PEAKMAP (Modules4.cpp)   // MIXING, MUSIC, the sub cone (Modules3.cpp)
}
