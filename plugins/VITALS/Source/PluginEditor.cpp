#include "PluginEditor.h"
#include "AppBar.h"
#include "Render.h"

using namespace vtc;
using namespace vt;

namespace
{
    juce::String U (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}

//============================================================================== the layouts
const juce::StringArray& layoutNames()
{
    static juce::StringArray n { "MASTERING", "MIXING", "SPECTRAL", U ("DJ \xc2\xb7 KEY"), "QUAD", "LOW END", "STEREO CHECK", "STREAMING", "CLUB", "LAB", "SESSION", "MIX DOCTOR", "MELODY", "REFERENCE", "TRACK VS TRACK", "EMPTY", "PEAKMAP" };   // (PEAKMAP after EMPTY: saved choices keep their numbers)
    return n;
}

std::vector<LayoutSlot> layoutOf (int p)
{
   #if VITALS_TESTHOOKS
    // test layouts (the test host only): 90 = every module small (compact), 91-94 = every module at 3 x 2
    if (p == 90) { std::vector<LayoutSlot> v; for (int t = 0, k = 0; t < mCount; ++t) if (t != mEmpty) { v.push_back ({ t, k % 12, k / 12, 1, 1 }); ++k; } return v; }
    if (p >= 91 && p <= 94) { std::vector<LayoutSlot> v; int k = 0; for (int t = 0; t < mCount; ++t) if (t != mEmpty) { if (k / 12 == p - 91) v.push_back ({ t, (k % 12) % 4 * 3, (k % 12) / 4 * 2, 3, 2 }); ++k; } return v; }
   #endif
    switch (p)
    {
        case 1:  return { { mWaveform, 0, 0, 8, 2 }, { mLoudness, 8, 0, 4, 2 }, { mSpectrum, 0, 2, 6, 4 }, { mStereo, 6, 2, 3, 2 }, { mScope, 9, 2, 3, 2 }, { mVU, 6, 4, 3, 2 }, { mTruePeak, 9, 4, 3, 2 } };
        case 2:  return { { mSpectrogram, 0, 0, 8, 4 }, { mSpectrum, 8, 0, 4, 2 }, { mKey, 8, 2, 4, 2 }, { mWaveform, 0, 4, 8, 2 }, { mLoudness, 8, 4, 4, 2 } };
        case 3:  return { { mKey, 0, 0, 4, 3 }, { mPulse, 4, 0, 4, 3 }, { mSpectrogram, 8, 0, 4, 6 }, { mWaveform, 0, 3, 8, 3 } };
        case 4:  return { { mWaveform, 0, 0, 6, 3 }, { mSpectrogram, 6, 0, 6, 3 }, { mStereo, 0, 3, 6, 3 }, { mLoudness, 6, 3, 6, 3 } };
        case 5:  return { { mBassTuner, 0, 0, 4, 3 }, { mClash, 4, 0, 4, 3 }, { mSpectrum, 8, 0, 4, 3 }, { mWaveform, 0, 3, 6, 3 }, { mStereoBands, 6, 3, 6, 3 } };
        case 6:  return { { mStereo, 0, 0, 4, 3 }, { mPhosphor, 4, 0, 4, 3 }, { mMonoPhase, 8, 0, 4, 3 }, { mStereoBands, 0, 3, 7, 3 }, { mScope, 7, 3, 5, 3 } };
        case 7:  return { { mLoudness, 0, 0, 5, 3 }, { mTruePeak, 5, 0, 3, 3 }, { mDynamics, 8, 0, 4, 3 }, { mTranslate, 0, 3, 5, 3 }, { mTonal, 5, 3, 4, 3 }, { mBits, 9, 3, 3, 3 } };
        case 8:  return { { mPulse, 0, 0, 4, 2 }, { mEnergy, 4, 0, 8, 2 }, { mClash, 0, 2, 4, 2 }, { mBassTuner, 4, 2, 4, 2 }, { mGroove, 8, 2, 4, 2 }, { mWaveform, 0, 4, 8, 2 }, { mLoudness, 8, 4, 4, 2 } };
        case 9:  return { { mTerrain, 0, 0, 8, 4 }, { mGalaxy, 8, 0, 4, 3 }, { mPhosphor, 8, 3, 4, 3 }, { mAura, 0, 4, 4, 2 }, { mDna, 4, 4, 4, 2 } };
        case 11: return { { mBeatGrid, 0, 0, 6, 3 }, { mPump, 6, 0, 3, 3 }, { mCone, 9, 0, 3, 3 }, { mStereoSpectro, 0, 3, 6, 3 }, { mMud, 6, 3, 3, 3 }, { mTails, 9, 3, 3, 3 } };
        case 12: return { { mPitch, 0, 0, 8, 3 }, { mKey, 8, 0, 4, 3 }, { mChords, 0, 3, 8, 3 }, { mSpectrogram, 8, 3, 4, 3 } };
        case kEmptyLayout: return {};
        case 13: return { { mTonal, 0, 0, 6, 3 }, { mSpectrum, 6, 0, 6, 3 }, { mLoudness, 0, 3, 3, 3 }, { mDynamics, 3, 3, 3, 3 }, { mStereoWidth, 6, 3, 4, 3 }, { mMud, 10, 3, 2, 3 } };
        case 14: return { { mMasking, 0, 0, 8, 6 }, { mSpectrum, 8, 0, 4, 3 }, { mBeatGrid, 8, 3, 4, 3 } };
        // PEAKMAP: what consumes the headroom. The terrain with the peaks and what the mix hides, the events, the chosen
        // event's energy, what the loudest have in common, and the true peak / loudness beside them
        case 16: return { { mPeakTerrain, 0, 0, 7, 4 }, { mPeakEvents, 7, 0, 5, 4 }, { mPeakBands, 0, 4, 4, 2 }, { mHeadroom, 4, 4, 5, 2 }, { mTruePeak, 9, 4, 3, 2 } };
        case 10: return { { mRecord, 0, 0, 8, 2 }, { mKey, 8, 0, 4, 3 }, { mEnergy, 0, 2, 8, 2 }, { mDynamics, 8, 3, 4, 3 }, { mDna, 0, 4, 8, 2 } };
        default: return { { mLoudness, 0, 0, 4, 2 }, { mSpectrum, 4, 0, 5, 2 }, { mTruePeak, 9, 0, 3, 2 }, { mStereo, 0, 2, 3, 2 }, { mSpectrogram, 3, 2, 5, 2 },
                          { mPulse, 8, 2, 4, 2 }, { mKey, 0, 4, 3, 2 }, { mWaveform, 3, 4, 6, 2 }, { mVU, 9, 4, 3, 2 } };
    }
}

// ---- your layouts and favourites: one file for every project
juce::File UserLayouts::file()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("VITALS_LAYOUTS_FILE", {});
    if (env.isNotEmpty()) return juce::File (env);
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Noise Division").getChildFile ("VITALS").getChildFile ("Layouts.xml");
}
UserLayouts& UserLayouts::get() { static UserLayouts u; return u; }
UserLayouts::UserLayouts()
{
    if (auto xml = juce::XmlDocument::parse (file())) { auto t = juce::ValueTree::fromXml (*xml); if (t.hasType ("VITALS_LAYOUTS")) tree = t; }
    if (! tree.getChildWithName ("FAVOURITES").isValid() && tree.getNumChildren() == 0)   // first run: three favourites to start with
        for (auto id : { "f0", "f7", "f9" }) setFavourite (id, true);
}
void UserLayouts::save()
{
    file().getParentDirectory().createDirectory();
    if (auto xml = tree.createXml()) xml->writeTo (file());
}
juce::StringArray UserLayouts::names() const { juce::StringArray n; for (auto c : tree) if (c.hasType ("LAYOUT")) n.add (c["name"].toString()); return n; }
bool UserLayouts::has (const juce::String& name) const { return names().contains (name); }
std::vector<LayoutSlot> UserLayouts::slots (const juce::String& name) const
{
    std::vector<LayoutSlot> s;
    for (auto c : tree) if (c.hasType ("LAYOUT") && c["name"].toString() == name)
        for (auto m : c) s.push_back ({ juce::jlimit (0, (int) mCount - 1, (int) m["t"]), (int) m["x"], (int) m["y"], (int) m["w"], (int) m["h"] });
    return s;
}
void UserLayouts::put (const juce::String& name, const std::vector<LayoutSlot>& s)
{
    remove (name);
    juce::ValueTree l ("LAYOUT"); l.setProperty ("name", name, nullptr);
    for (auto& x : s) { juce::ValueTree m ("M"); m.setProperty ("t", x.type, nullptr); m.setProperty ("x", x.x, nullptr); m.setProperty ("y", x.y, nullptr); m.setProperty ("w", x.w, nullptr); m.setProperty ("h", x.h, nullptr); l.appendChild (m, nullptr); }
    tree.appendChild (l, nullptr); save();
}
void UserLayouts::remove (const juce::String& name)
{
    for (int i = tree.getNumChildren(); --i >= 0;) if (tree.getChild (i).hasType ("LAYOUT") && tree.getChild (i)["name"].toString() == name) tree.removeChild (i, nullptr);
    setFavourite ("u:" + name, false); save();
}
void UserLayouts::rename (const juce::String& from, const juce::String& to)
{
    const bool fav = isFavourite ("u:" + from); const auto s = slots (from);
    remove (from); put (to, s); if (fav) setFavourite ("u:" + to, true);
}
bool UserLayouts::isFavourite (const juce::String& id) const { return favourites().contains (id); }
juce::StringArray UserLayouts::favourites() const { return juce::StringArray::fromTokens (tree.getChildWithName ("FAVOURITES")["ids"].toString(), "|", ""); }
void UserLayouts::setFavourite (const juce::String& id, bool on)
{
    auto f = favourites(); f.removeString (id); if (on) f.add (id); f.removeEmptyStrings();
    auto c = tree.getOrCreateChildWithName ("FAVOURITES", nullptr); c.setProperty ("ids", f.joinIntoString ("|"), nullptr); save();
}
juce::String toGeo (const std::vector<LayoutSlot>& s)
{
    juce::StringArray a; for (auto& x : s) a.add (juce::String (x.type) + "," + juce::String (x.x) + "," + juce::String (x.y) + "," + juce::String (x.w) + "," + juce::String (x.h));
    return a.joinIntoString (";");
}
std::vector<LayoutSlot> fromGeo (const juce::String& g)
{
    std::vector<LayoutSlot> s;
    for (auto& t : juce::StringArray::fromTokens (g, ";", ""))
    {
        auto v = juce::StringArray::fromTokens (t, ",", ""); if (v.size() != 5) continue;
        s.push_back ({ juce::jlimit (0, (int) mCount - 1, v[0].getIntValue()), v[1].getIntValue(), v[2].getIntValue(), std::max (1, v[3].getIntValue()), std::max (1, v[4].getIntValue()) });
    }
    return s;
}
const std::vector<std::pair<juce::String, std::vector<LayoutSlot>>>& emptyShapes()
{
    static const std::vector<std::pair<juce::String, std::vector<LayoutSlot>>> s = {
        { "2 x 2",        { { mEmpty, 0, 0, 6, 3 }, { mEmpty, 6, 0, 6, 3 }, { mEmpty, 0, 3, 6, 3 }, { mEmpty, 6, 3, 6, 3 } } },
        { "3 x 2",        { { mEmpty, 0, 0, 4, 3 }, { mEmpty, 4, 0, 4, 3 }, { mEmpty, 8, 0, 4, 3 }, { mEmpty, 0, 3, 4, 3 }, { mEmpty, 4, 3, 4, 3 }, { mEmpty, 8, 3, 4, 3 } } },
        { "BIG + 3",      { { mEmpty, 0, 0, 8, 6 }, { mEmpty, 8, 0, 4, 2 }, { mEmpty, 8, 2, 4, 2 }, { mEmpty, 8, 4, 4, 2 } } },
        { "WIDE + 3",     { { mEmpty, 0, 0, 12, 3 }, { mEmpty, 0, 3, 4, 3 }, { mEmpty, 4, 3, 4, 3 }, { mEmpty, 8, 3, 4, 3 } } },
        { "SIDEBAR",      { { mEmpty, 0, 0, 3, 6 }, { mEmpty, 3, 0, 9, 3 }, { mEmpty, 3, 3, 9, 3 } } },
        { "4 x 3",        { { mEmpty, 0, 0, 3, 2 }, { mEmpty, 3, 0, 3, 2 }, { mEmpty, 6, 0, 3, 2 }, { mEmpty, 9, 0, 3, 2 }, { mEmpty, 0, 2, 3, 2 }, { mEmpty, 3, 2, 3, 2 },
                            { mEmpty, 6, 2, 3, 2 }, { mEmpty, 9, 2, 3, 2 }, { mEmpty, 0, 4, 3, 2 }, { mEmpty, 3, 4, 3, 2 }, { mEmpty, 6, 4, 3, 2 }, { mEmpty, 9, 4, 3, 2 } } },
        { "TOP + 2 + BOTTOM", { { mEmpty, 0, 0, 12, 2 }, { mEmpty, 0, 2, 6, 2 }, { mEmpty, 6, 2, 6, 2 }, { mEmpty, 0, 4, 12, 2 } } },
        { "ONE",          { { mEmpty, 0, 0, 12, 6 } } },
    };
    return s;
}
juce::String presetTitle (const juce::String& id) { return id.startsWith ("u:") ? id.substring (2) : layoutNames()[juce::jlimit (0, layoutNames().size() - 1, id.substring (1).getIntValue())]; }

//============================================================================== MONITOR
MonitorGrid::MonitorGrid (VitalsProcessor& p)
    : proc (p), ctx { p.engine, p.state.getOrCreateChildWithName ("SET", nullptr), {}, {} }
{
    ctx.swap = [this] (int slot, int type)
    {
        if (preset.startsWith ("u:"))   // your own layout: the change is saved into it
        {
            auto s = UserLayouts::get().slots (preset.substring (2));
            if (slot >= 0 && slot < (int) s.size()) { s[(size_t) slot].type = type; UserLayouts::get().put (preset.substring (2), s); }
        }
        else
        {
            auto over = proc.state.getOrCreateChildWithName ("LAYOUT" + preset.substring (1), nullptr);
            if (over.hasProperty ("geo")) { auto s = fromGeo (over["geo"].toString()); if (slot >= 0 && slot < (int) s.size()) { s[(size_t) slot].type = type; over.setProperty ("geo", toGeo (s), nullptr); } }
            else over.setProperty ("s" + juce::String (slot), type, nullptr);
        }
        juce::Component::SafePointer<MonitorGrid> safe (this);   // made here, then copied (MSVC rejects the init-capture in a nested lambda)
        juce::MessageManager::callAsync ([safe] { if (safe) safe->rebuild(); });
    };
    auto id = p.state.getProperty ("presetId").toString();
    if (id.isEmpty()) id = "f" + juce::String ((int) p.state.getProperty ("preset", 0));
    setPreset (id);
}

void MonitorGrid::setPreset (const juce::String& id)
{
    preset = id;
    if (preset.startsWith ("u:") && ! UserLayouts::get().has (preset.substring (2))) preset = "f0";
    if (! preset.startsWith ("u:")) preset = "f" + juce::String (juce::jlimit (0, layoutNames().size() - 1, preset.substring (1).getIntValue()));
    proc.state.setProperty ("presetId", preset, nullptr);
    if (preset.startsWith ("f")) proc.state.setProperty ("preset", preset.substring (1).getIntValue(), nullptr);
    rebuild();
}

std::vector<LayoutSlot> MonitorGrid::currentSlots() const
{
    auto s = slots;
    for (size_t i = 0; i < s.size() && i < views.size(); ++i) s[i].type = views[i]->type();
    return s;
}

void MonitorGrid::setSuspended (bool s) { if (s == suspended) return; suspended = s; if (s) views.clear(); else rebuild(); setVisible (! s); }
void MonitorGrid::rebuild()
{
    views.clear();
    if (suspended) return;
    const bool user = preset.startsWith ("u:");
    slots = user ? UserLayouts::get().slots (preset.substring (2)) : layoutOf (preset.substring (1).getIntValue());
    auto over = user ? juce::ValueTree() : proc.state.getChildWithName ("LAYOUT" + preset.substring (1));
    const bool geo = over.isValid() && over.hasProperty ("geo");
    if (geo) slots = fromGeo (over["geo"].toString());
    for (size_t i = 0; i < slots.size(); ++i)
    {
        const int t = over.isValid() && ! geo ? (int) over.getProperty ("s" + juce::String ((int) i), slots[i].type) : slots[i].type;
        views.push_back (createModule (juce::jlimit (0, (int) mCount - 1, t), ctx, (int) i));
        views.back()->setTooltip ("Right-click: settings, or change this module.");
        addAndMakeVisible (*views.back());
    }
    resized(); repaint();
}

juce::Rectangle<float> MonitorGrid::cellRect (const LayoutSlot& s) const
{
    const float gap = 10, cw = (getWidth() - gap * 11) / 12.0f, rh = (getHeight() - gap * 5) / 6.0f;
    return { s.x * (cw + gap), s.y * (rh + gap), s.w * cw + (s.w - 1) * gap, s.h * rh + (s.h - 1) * gap };
}
juce::Point<float> MonitorGrid::cellAt (juce::Point<float> p) const
{
    const float gap = 10, cw = (getWidth() - gap * 11) / 12.0f, rh = (getHeight() - gap * 5) / 6.0f;
    return { (p.x + gap * 0.5f) / (cw + gap), (p.y + gap * 0.5f) / (rh + gap) };
}
void MonitorGrid::resized()
{
    for (size_t i = 0; i < views.size() && i < slots.size(); ++i) views[i]->setBounds (cellRect (slots[i]).toNearestInt());
}
void MonitorGrid::setSlots (const std::vector<LayoutSlot>& s)
{
    if (preset.startsWith ("u:")) UserLayouts::get().put (preset.substring (2), s);
    else { auto over = proc.state.getOrCreateChildWithName ("LAYOUT" + preset.substring (1), nullptr); over.removeAllProperties (nullptr); over.setProperty ("geo", toGeo (s), nullptr); }
    rebuild();
}
void MonitorGrid::resetLayout()
{
    if (preset.startsWith ("u:")) return;   // yours is what you saved
    proc.state.removeChild (proc.state.getChildWithName ("LAYOUT" + preset.substring (1)), nullptr);
    rebuild();
}
// EMPTY: the shapes, as small pictures to click
std::vector<juce::Rectangle<float>> MonitorGrid::pickRects() const
{
    std::vector<juce::Rectangle<float>> r; const int n = (int) emptyShapes().size(), perRow = 4;
    auto area = getLocalBounds().toFloat().reduced (40, 0).withTrimmedTop (110);
    const float w = std::min (260.0f, (area.getWidth() - (perRow - 1) * 20) / perRow), h = w * 0.62f;
    const float x0 = area.getCentreX() - (perRow * w + (perRow - 1) * 20) / 2;
    for (int i = 0; i < n; ++i) r.push_back ({ x0 + (i % perRow) * (w + 20), area.getY() + (i / perRow) * (h + 44), w, h });
    return r;
}
void MonitorGrid::paint (juce::Graphics& g)
{
    if (! slots.empty() || preset != "f" + juce::String (kEmptyLayout)) return;
    g.setColour (text); g.setFont (Fonts::get().logo (20.0f));
    g.drawText ("START FROM A SHAPE", getLocalBounds().withHeight (60).translated (0, 24), juce::Justification::centred);
    g.setColour (dim); g.setFont (Fonts::get().body (13.0f));
    g.drawText ("Then click each place to choose its module. EDIT swaps and resizes them; save it as your own with the star.", getLocalBounds().withHeight (20).translated (0, 70), juce::Justification::centred);
    const auto rs = pickRects(); const auto m = getMouseXYRelative().toFloat();
    for (size_t i = 0; i < rs.size(); ++i)
    {
        const auto r = rs[i]; const bool over = r.contains (m);
        g.setColour (over ? panel.brighter (0.08f) : panel); g.fillRoundedRectangle (r, 8);
        g.setColour (over ? pulse : grid); g.drawRoundedRectangle (r, 8, over ? 1.6f : 1.0f);
        const auto in = r.reduced (10); const float cw = in.getWidth() / 12, rh = in.getHeight() / 6;
        for (auto& s : emptyShapes()[i].second)
        {
            g.setColour ((over ? pulse : dim).withAlpha (0.35f));
            g.fillRoundedRectangle (juce::Rectangle<float> (in.getX() + s.x * cw, in.getY() + s.y * rh, s.w * cw, s.h * rh).reduced (2), 3);
        }
        g.setColour (over ? text : dim); g.setFont (Fonts::get().title (11.0f));
        g.drawText (emptyShapes()[i].first, r.withY (r.getBottom() + 6).withHeight (16), juce::Justification::centred);
    }
}
void MonitorGrid::mouseDown (const juce::MouseEvent& e)
{
    if (! slots.empty() || preset != "f" + juce::String (kEmptyLayout)) return;
    const auto rs = pickRects();
    for (size_t i = 0; i < rs.size(); ++i) if (rs[i].contains (e.position)) { setSlots (emptyShapes()[i].second); return; }
}

//============================================================================== SHOT (9 x 16 units; the top one is the title)
const juce::StringArray& shotScenes() { static juce::StringArray n { "SHOT: MASTER", "SHOT: LAB", "SHOT: BEAT", "SHOT: LOW END", "SHOT: SUB" }; return n; }
namespace
{
    std::vector<LayoutSlot> sceneOf (int s)
    {
        switch (s)
        {
            case 1:  return { { mTerrain, 0, 1, 9, 6 }, { mGalaxy, 0, 7, 5, 5 }, { mPhosphor, 5, 7, 4, 5 }, { mPulse, 0, 12, 9, 4 } };
            case 2:  return { { mAura, 0, 1, 9, 9 }, { mPulse, 0, 10, 9, 3 }, { mKey, 0, 13, 4, 3 }, { mGroove, 4, 13, 5, 3 } };
            case 4:  return { { mCone, 0, 1, 9, 7 }, { mBassTuner, 0, 8, 9, 4 }, { mPulse, 0, 12, 9, 4 } };
            case 3:  return { { mBassTuner, 0, 1, 9, 5 }, { mClash, 0, 6, 9, 4 }, { mSpectrum, 0, 10, 9, 3 }, { mWaveform, 0, 13, 9, 3 } };
            default: return { { mSpectrogram, 0, 1, 9, 5 }, { mWaveform, 0, 6, 9, 3 }, { mLoudness, 0, 9, 9, 3 }, { mKey, 0, 12, 5, 4 }, { mPulse, 5, 12, 4, 4 } };
        }
    }
}

ShotView::ShotView (VitalsProcessor& p) : proc (p), ctx { p.engine, p.state.getOrCreateChildWithName ("SET", nullptr), {}, {} }
{
    ctx.swap = [this] (int slot, int type)
    {
        auto over = proc.state.getOrCreateChildWithName ("SHOT" + juce::String (sceneNo), nullptr);
        if (over.hasProperty ("geo")) { auto s = fromGeo (over["geo"].toString()); if (slot >= 0 && slot < (int) s.size()) { s[(size_t) slot].type = type; over.setProperty ("geo", toGeo (s), nullptr); } }
        else over.setProperty ("s" + juce::String (slot), type, nullptr);
        juce::Component::SafePointer<ShotView> safe (this);   // made here, then copied (MSVC rejects the init-capture in a nested lambda)
        juce::MessageManager::callAsync ([safe] { if (safe) safe->rebuild(); });
    };
    sceneNo = juce::jlimit (0, shotScenes().size() - 1, (int) p.state.getProperty ("shotScene", 0));
}

void ShotView::setScene (int s) { sceneNo = juce::jlimit (0, shotScenes().size() - 1, s); proc.state.setProperty ("shotScene", sceneNo, nullptr); rebuild(); }

void ShotView::setSuspended (bool s) { if (s == suspended) return; suspended = s; if (s) views.clear(); else rebuild(); }
void ShotView::rebuild()
{
    views.clear();
    if (suspended) return;
    slots = sceneOf (sceneNo);
    auto over = proc.state.getChildWithName ("SHOT" + juce::String (sceneNo));
    const bool geo = over.isValid() && over.hasProperty ("geo");
    if (geo) slots = fromGeo (over["geo"].toString());
    for (size_t i = 0; i < slots.size(); ++i)
    {
        const int t = over.isValid() && ! geo ? (int) over.getProperty ("s" + juce::String ((int) i), slots[i].type) : slots[i].type;
        views.push_back (createModule (juce::jlimit (0, (int) mCount - 1, t), ctx, (int) i));
        views.back()->setTooltip ("Right-click: settings, or change this module.");
        addAndMakeVisible (*views.back());
    }
    resized();
}

juce::Rectangle<int> ShotView::canvas() const
{
    auto b = getLocalBounds();
    const int h = std::min (b.getHeight(), b.getWidth() * 16 / 9), w = h * 9 / 16;
    return b.withSizeKeepingCentre (w, h);
}

juce::Rectangle<float> ShotView::cellRect (const LayoutSlot& s) const
{
    const auto c = canvas().toFloat(); const float u = c.getWidth() / 9.0f, gap = u * 0.1f;
    return juce::Rectangle<float> (c.getX() + s.x * u + gap * 0.5f, c.getY() + s.y * u + gap * 0.5f, s.w * u - gap, s.h * u - gap).reduced (gap * 0.5f, 0);
}
juce::Point<float> ShotView::cellAt (juce::Point<float> p) const
{
    const auto c = canvas().toFloat(); const float u = c.getWidth() / 9.0f;
    return { (p.x - c.getX()) / u, (p.y - c.getY()) / u };
}
void ShotView::resized()
{
    if (views.empty() && getWidth() > 0 && ! suspended) { rebuild(); return; }
    for (size_t i = 0; i < views.size() && i < slots.size(); ++i) views[i]->setBounds (cellRect (slots[i]).toNearestInt());
}
void ShotView::setSlots (const std::vector<LayoutSlot>& s)
{
    auto over = proc.state.getOrCreateChildWithName ("SHOT" + juce::String (sceneNo), nullptr); over.removeAllProperties (nullptr); over.setProperty ("geo", toGeo (s), nullptr);
    rebuild();
}
void ShotView::resetLayout() { proc.state.removeChild (proc.state.getChildWithName ("SHOT" + juce::String (sceneNo)), nullptr); rebuild(); }

void ShotView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff020304));
    const auto c = canvas().toFloat(); const float u = c.getWidth() / 9.0f;
    g.setColour (voidc); g.fillRect (c);
    g.setColour (grid2); g.drawRect (c, 1.0f);
    // the title: the V-beat and the name, the key and the tempo
    auto head = juce::Rectangle<float> (c.getX(), c.getY(), c.getWidth(), u).reduced (u * 0.3f, u * 0.2f);
    auto mark = vBeat (head.removeFromLeft (u * 0.95f).withSizeKeepingCentre (u * 0.95f, u * 0.62f));
    g.setColour (pulse.withAlpha (0.25f)); g.strokePath (mark, juce::PathStrokeType (u * 0.12f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (pulse); g.strokePath (mark, juce::PathStrokeType (u * 0.055f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setFont (Fonts::get().logo (u * 0.42f)); g.setColour (text); g.drawText ("VITALS", head.withTrimmedLeft (u * 0.2f), juce::Justification::centredLeft);
    auto& e = proc.engine; const float bpm = e.bpm();
    const juce::String right = (e.keyNow.tonic >= 0 ? juce::String (keyName (e.keyNow)) + "  " + juce::String (camelot (e.keyNow)) : juce::String()) + (bpm > 0 ? "   " + juce::String (juce::roundToInt (bpm)) + " BPM" : juce::String());
    g.setFont (Fonts::get().num (u * 0.3f)); g.setColour (dim); g.drawText (right, head, juce::Justification::centredRight);
}

namespace
{
    class ShotWindow : public juce::DocumentWindow
    {
    public:
        ShotWindow (VitalsProcessor& p) : juce::DocumentWindow ("VITALS SHOT", voidc, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton), proc (p)
        {
            setUsingNativeTitleBar (true);
            auto* v = new ShotView (p); v->setSize (540, 960); v->setScene (v->scene());
            setContentOwned (v, true);
            setResizable (true, false); setResizeLimits (270, 480, 2160, 3840);
            centreWithSize (getWidth(), getHeight());
        }
        void visibilityChanged() override { if (isOnDesktop()) vt::applyRenderer (*this, vt::prefs::gpu()); }
        void closeButtonPressed() override { juce::MessageManager::callAsync ([&pr = proc] { pr.setShotOpen (false); }); }
        VitalsProcessor& proc;
    };
}

void VitalsProcessor::setShotOpen (bool open)
{
    if (open == (shotWindow != nullptr)) return;
    if (! open) { shotWindow.reset(); if (onStripChanged) onStripChanged (false); return; }
    setStripOpen (false);   // one analysis view at a time
    auto w = std::make_unique<ShotWindow> (*this);
    w->setVisible (true);
    shotWindow = std::move (w);
    if (onStripChanged) onStripChanged (true);
}

//============================================================================== STRIP
using vt::strip::Slot;

StripWindow::StripWindow (VitalsProcessor& p) : proc (p), rend (p.engine)
{
    setOpaque ((double) proc.state.getProperty ("stripAlpha", 1.0) >= 0.999);
    setRepaintsOnMouseActivity (false);
    proc.engine.addView (this);
    rebuild();
}
StripWindow::~StripWindow()
{
    proc.engine.removeView (this);
    if (auto* peer = getPeer()) vt::appbar::detach (peer->getNativeHandle());
}
bool StripWindow::toolbar() const { return vt::appbar::supported() && (int) proc.state.getProperty ("stripMode", 1) == 1; }

juce::StringArray StripWindow::presetIds()
{
    juce::StringArray ids;
    for (size_t i = 0; i < vt::strip::factory().size(); ++i) ids.add ("f" + juce::String ((int) i));
    for (auto& n : vt::strip::Presets::get().names()) ids.add ("u:" + n);
    return ids;
}
vt::strip::Preset StripWindow::presetFor (const juce::String& id) const
{
    vt::strip::Preset p;
    if (id.startsWith ("u:") && vt::strip::Presets::get().find (id.substring (2), p)) return p;
    const auto& f = vt::strip::factory();
    return f[(size_t) juce::jlimit (0, (int) f.size() - 1, id.startsWith ("f") ? id.substring (1).getIntValue() : 0)];
}
juce::String StripWindow::presetId() const
{
    auto id = proc.state.getProperty ("stripPreset", "f0").toString();
    if (id.startsWith ("u:") && ! vt::strip::Presets::get().names().contains (id.substring (2))) id = "f0";
    return id;
}
juce::String StripWindow::presetName() const { return presetFor (presetId()).name; }
std::vector<Slot> StripWindow::current() const
{
    const auto s = proc.state.getProperty ("stripSlots").toString();
    if (s.isNotEmpty()) { auto v = vt::strip::fromString (s); if (! v.empty()) return v; }
    return presetFor (presetId()).slots;
}
int StripWindow::currentPalette() const
{
    const int p = (int) proc.state.getProperty ("stripPalette", -1);
    return p >= 0 ? p : presetFor (presetId()).palette;
}
bool StripWindow::modified() const { return proc.state.getProperty ("stripSlots").toString().isNotEmpty() || (int) proc.state.getProperty ("stripPalette", -1) >= 0; }
void StripWindow::store (const std::vector<Slot>& s)
{
    if (vt::strip::toString (s) == vt::strip::toString (presetFor (presetId()).slots)) proc.state.removeProperty ("stripSlots", nullptr);
    else proc.state.setProperty ("stripSlots", vt::strip::toString (s), nullptr);
    rebuild();
}
void StripWindow::setPalette (int p)
{
    if (p == presetFor (presetId()).palette) proc.state.removeProperty ("stripPalette", nullptr); else proc.state.setProperty ("stripPalette", p, nullptr);
    rebuild();
}
void StripWindow::choose (const juce::String& id)
{
    proc.state.setProperty ("stripPreset", id, nullptr);
    proc.state.removeProperty ("stripSlots", nullptr); proc.state.removeProperty ("stripPalette", nullptr);
    proc.state.setProperty ("stripHeight", presetFor (id).height, nullptr);
    rebuild();
    if (isOnDesktop()) dock();
}
void StripWindow::step (int dir)
{
    const auto ids = presetIds(); const int i = ids.indexOf (presetId());
    choose (ids[(i + dir + ids.size()) % ids.size()]);
}
bool StripWindow::saveAs (const juce::String& name)
{
    const auto n = name.trim().substring (0, 40); if (n.isEmpty()) return false;
    vt::strip::Preset p { n, currentPalette(), (int) proc.state.getProperty ("stripHeight", 96), current() };
    vt::strip::Presets::get().put (p);
    choose ("u:" + n);
    return true;
}
void StripWindow::setEditing (bool on) { editing = on; rend.setEditing (on); dragSlot = resizeLeft = -1; dragging = false; repaint(); }

void StripWindow::closeSoon()
{
    // a moment later, so nothing of this click is left to land on a window beneath the strip
    setVisible (false);
    auto* pp = &proc; std::weak_ptr<bool> ok = proc.alive;
    juce::Timer::callAfterDelay (200, [pp, ok] { if (auto a = ok.lock(); a != nullptr && *a) pp->setStripOpen (false); });
}

void StripWindow::shutdown()
{
    proc.engine.removeView (this);
    if (auto* peer = getPeer()) vt::appbar::detach (peer->getNativeHandle());
    setVisible (false);
    if (isOnDesktop()) removeFromDesktop();
}

void StripWindow::attach()
{
    // solid: an ordinary opaque window. See-through: a layered one, which Windows redraws far more slowly.
    const bool solid = (double) proc.state.getProperty ("stripAlpha", 1.0) >= 0.999;
    if (isOnDesktop()) { if (auto* peer = getPeer()) vt::appbar::detach (peer->getNativeHandle()); removeFromDesktop(); }
    setOpaque (solid);
    addToDesktop (juce::ComponentPeer::windowIsTemporary | (solid ? 0 : juce::ComponentPeer::windowIsSemiTransparent));
    vt::applyRenderer (*this, vt::prefs::gpu());
    dock();
    setVisible (true);
}

void StripWindow::rebuild()
{
    rend.set (current(), currentPalette());
    resized(); repaint();
}

void StripWindow::resized() { rend.layout (getLocalBounds().toFloat()); }

void StripWindow::paint (juce::Graphics& g)
{
    const auto& P = vt::strip::palette (currentPalette());
    const float alpha = (float) (double) proc.state.getProperty ("stripAlpha", 1.0);
    g.setColour (P.bg.withAlpha (alpha)); g.fillRect (getLocalBounds());
    rend.paint (g, alpha);
    // dragging in edit mode: the dragged visual follows the mouse, the target shows what will happen
    if (editing && dragging && dragSlot >= 0)
    {
        int j = -1; const auto d = dropAt (dragPt, j);
        const auto src = rend.partBounds (dragSlot, dragPart);
        g.setColour (P.bg.withAlpha (0.6f)); g.fillRect (src);
        auto label = [&] (const juce::String& t, juce::Rectangle<float> r)
        {
            g.setFont (vtc::Fonts::get().title (juce::jlimit (10.0f, 14.0f, r.getHeight() * 0.22f))); g.setColour (P.tagBg);
            g.drawFittedText (t, r.reduced (4).toNearestInt(), juce::Justification::centred, 1, 0.8f);
        };
        if (j >= 0)
        {
            const auto b = rend.slotBounds (j);
            auto badge = [&] (const juce::String& t, juce::Rectangle<float> r)   // what will happen, on the target's top edge
            {
                auto f = vtc::Fonts::get().title (11.0f); const float w = juce::GlyphArrangement::getStringWidth (f, t) + 16;
                auto pill = juce::Rectangle<float> (w, 18).withCentre ({ r.getCentreX(), r.getY() + 13 });
                g.setColour (P.tagBg); g.fillRoundedRectangle (pill, 3); g.setColour (P.tagText); g.setFont (f); g.drawText (t, pill, juce::Justification::centred);
            };
            if (d == dropSwap) { g.setColour (P.tagBg.withAlpha (0.2f)); g.fillRect (b); g.setColour (P.tagBg); g.drawRect (b.reduced (1), 2.0f); badge ("SWAP", b); }
            if (d == dropStack) { auto lo = b.withTrimmedTop (b.getHeight() * 0.5f); g.setColour (P.tagBg.withAlpha (0.25f)); g.fillRect (lo); g.setColour (P.tagBg); g.drawRect (lo.reduced (1), 2.0f); badge ("STACK BELOW", lo.withY (lo.getY() - 2)); }
            if (d == dropBefore || d == dropAfter) { g.setColour (P.tagBg); g.fillRect (d == dropBefore ? b.getX() - 3 : b.getRight() - 1, b.getY(), 4.0f, b.getHeight()); }
        }
        // the ghost: the dragged visual, under the mouse exactly where it was grabbed
        const auto ghost = juce::Rectangle<float> (std::min (170.0f, src.getWidth() * 0.6f), std::max (20.0f, src.getHeight() * 0.36f)).withCentre (dragPt.translated (0, src.getHeight() * 0.12f));
        g.setColour (P.bg.brighter (0.25f).withAlpha (0.9f)); g.fillRect (ghost);
        g.setColour (P.tagBg); g.drawRect (ghost, 1.5f);
        const auto& sl = rend.slots();
        label (vt::strip::kindName (dragPart == 1 ? sl[(size_t) dragSlot].under : sl[(size_t) dragSlot].kind), ghost);
    }
    // the controls: only while the mouse is over the strip
    if (controlsShown())
    {
        const float h = juce::jlimit (18.0f, 24.0f, getHeight() * 0.22f), y = std::round ((getHeight() - h) * (getHeight() < 70 ? 0.5f : 0.08f));
        auto fn = vtc::Fonts::get().title (h * 0.52f);
        const juce::String name = editing ? juce::String ("EDITING") : presetName().toUpperCase() + (modified() ? " *" : "");
        const float nw = juce::GlyphArrangement::getStringWidth (fn, name) + 18;
        float x = getWidth() - 6.0f;
        ctlClose = { x -= h + 2, y, h + 2, h }; ctlMenu = { x -= h + 2, y, h + 2, h };
        if (editing) { ctlNext = {}; ctlPrev = {}; ctlName = { x -= nw + 40, y, nw + 40, h }; }
        else { ctlNext = { x -= h, y, h, h }; ctlName = { x -= nw, y, nw, h }; ctlPrev = { x -= h, y, h, h }; }
        ctlAll = ctlPrev.isEmpty() ? ctlName.getUnion (ctlClose) : ctlPrev.getUnion (ctlClose);
        g.setColour (P.bg.withAlpha (0.88f)); g.fillRoundedRectangle (ctlAll.expanded (3, 2), 4);
        g.setColour (P.tagBg.withAlpha (0.25f)); g.drawRoundedRectangle (ctlAll.expanded (3, 2), 4, 1);
        g.setColour (P.tagBg); g.setFont (fn);
        if (editing) g.drawText (name + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  DONE")), ctlName, juce::Justification::centred);
        else
        {
            g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xb9")), ctlPrev, juce::Justification::centred);
            g.drawText (name, ctlName, juce::Justification::centred);
            g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xba")), ctlNext, juce::Justification::centred);
        }
        g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x8b\xaf")), ctlMenu, juce::Justification::centred);
        g.drawText (juce::String (juce::CharPointer_UTF8 ("\xc3\x97")), ctlClose, juce::Justification::centred);
    }
}

void StripWindow::mouseMove (const juce::MouseEvent& e)
{
    hoverOn = true; hoverPt = e.position; rend.setHover (e.position, true);
    int l = -1; setMouseCursor (editing && rend.boundaryNear (e.position.x, l) < 5 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}
void StripWindow::mouseExit (const juce::MouseEvent&) { hoverOn = false; rend.setHover ({}, false); repaint(); }

void StripWindow::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position;
    if (controlsShown() && ctlAll.expanded (3, 2).contains (p))
    {
        // the controls act when the button is RELEASED over them, as buttons do: acting on the press would close the strip
        // under a mouse still held down, and the release would land on whatever is beneath it (a maximised window's own x)
        ctlPressed = ctlClose.contains (p) ? 1 : ctlMenu.contains (p) ? 2 : editing ? 3 : ctlPrev.contains (p) ? 4 : ctlNext.contains (p) ? 5 : 2;
        return;
    }
    ctlPressed = 0;
    if (e.mods.isPopupMenu())
    {
        int part = 0; const int i = rend.slotAt (p, &part);
        if (editing && i >= 0) slotMenu (i, part); else menu();
        return;
    }
    if (editing)
    {
        int l = -1;
        if (rend.boundaryNear (p.x, l) < 5)
        {
            resizeLeft = l; dragX0 = p.x; slots0 = rend.slots();
            wa0 = rend.slotBounds (l).getWidth(); wb0 = rend.slotBounds (l + 1).getWidth();   // the widths when the drag began
            return;
        }
        dragSlot = rend.slotAt (p, &dragPart); dragPt = dragDown = p; dragging = false;
        return;
    }
    if (! toolbar()) dragger.startDraggingComponent (this, e);
}
void StripWindow::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (editing)
    {
        if (resizeLeft >= 0)
        {
            // the line between two: the flexible ones on either side share their width differently
            auto s = slots0; auto& a = s[(size_t) resizeLeft]; auto& b = s[(size_t) resizeLeft + 1];
            // from the widths when the drag began (not the ones it has already changed): the line follows the mouse 1:1
            const bool fa = vt::strip::kindAspect (a.kind) == 0 || (a.under >= 0 && vt::strip::kindAspect (a.under) == 0);
            const bool fb = vt::strip::kindAspect (b.kind) == 0 || (b.under >= 0 && vt::strip::kindAspect (b.under) == 0);
            if (! fa || ! fb) return;
            const float tot = wa0 + wb0, nwa = juce::jlimit (40.0f, tot - 40.0f, wa0 + (e.position.x - dragX0));
            const float fsum = slots0[(size_t) resizeLeft].flex + slots0[(size_t) resizeLeft + 1].flex;
            a.flex = fsum * nwa / tot; b.flex = fsum - a.flex;
            rend.set (s, currentPalette()); resized(); repaint();
            return;
        }
        if (dragSlot >= 0) { dragPt = e.position; dragging = dragging || e.getDistanceFromDragStart() > 6; repaint(); }
        return;
    }
    if (! toolbar()) dragger.dragComponent (this, e, nullptr);
}
StripWindow::Drop StripWindow::dropAt (juce::Point<float> p, int& j) const
{
    int part = 0; j = rend.slotAt (p, &part);
    if (j < 0 || dragSlot < 0 || (j == dragSlot)) { j = -1; return dropNone; }
    const auto b = rend.slotBounds (j); const auto& s = rend.slots();
    const float edge = juce::jlimit (12.0f, 40.0f, b.getWidth() * 0.16f);
    if (p.x < b.getX() + edge) return dropBefore;
    if (p.x > b.getRight() - edge) return dropAfter;
    const bool movingOne = dragPart == 1 || s[(size_t) dragSlot].under < 0;
    if (p.y > b.getY() + b.getHeight() * 0.72f && s[(size_t) j].under < 0 && movingOne) return dropStack;
    return dropSwap;
}
void StripWindow::mouseUp (const juce::MouseEvent& e)
{
    if (ctlPressed != 0)
    {
        const int c = ctlPressed; ctlPressed = 0;
        const auto p = e.position;
        const bool still = c == 1 ? ctlClose.contains (p) : c == 4 ? ctlPrev.contains (p) : c == 5 ? ctlNext.contains (p) : ctlAll.expanded (3, 2).contains (p);
        if (! still) return;
        if (c == 1) { closeSoon(); return; }
        if (c == 2) { menu(); return; }
        if (c == 3) { setEditing (false); return; }
        if (c == 4) { step (-1); return; }
        if (c == 5) { step (1); return; }
        return;
    }
    if (! editing) return;
    if (resizeLeft >= 0) { resizeLeft = -1; store (rend.slots()); return; }
    if (dragSlot < 0 || ! dragging) { dragSlot = -1; dragging = false; repaint(); return; }
    int j = -1; const auto d = dropAt (e.position, j);
    auto s = rend.slots(); const int from = dragSlot, fromPart = dragPart; dragSlot = -1; dragging = false;
    if (d == dropNone) { repaint(); return; }
    if (d == dropSwap)
    {
        // the two change places; each place keeps its width
        auto& a = s[(size_t) from]; auto& b = s[(size_t) j];
        if (fromPart == 1) std::swap (a.under, b.kind);
        else { std::swap (a.kind, b.kind); std::swap (a.under, b.under); }
        store (s); return;
    }
    Slot moved = s[(size_t) from];
    if (fromPart == 1) { moved = { s[(size_t) from].under, -1, 1.0f }; s[(size_t) from].under = -1; }
    if (d == dropStack)
    {
        s[(size_t) j].under = moved.kind;
        if (fromPart == 0) s.erase (s.begin() + from);
    }
    else
    {
        int at = d == dropBefore ? j : j + 1;
        if (fromPart == 0) { s.erase (s.begin() + from); if (from < at) --at; }
        s.insert (s.begin() + juce::jlimit (0, (int) s.size(), at), moved);
    }
    store (s);
}
void StripWindow::mouseDoubleClick (const juce::MouseEvent&) { if (! editing) dock(); }

void StripWindow::dock()
{
    const int hh = (int) proc.state.getProperty ("stripHeight", 96); const bool atTop = (int) proc.state.getProperty ("stripEdge", 1) == 1;
    if (auto* peer = getPeer())
    {
        // TOOLBAR: Windows reserves the edge for it, as for the taskbar (it places the window itself)
        if (toolbar() && vt::appbar::attach (peer->getNativeHandle(), atTop, hh)) return;
        vt::appbar::detach (peer->getNativeHandle());   // OVERLAY: give the edge back
    }
    auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
    if (d == nullptr) d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (d == nullptr) return;
    const auto area = d->userArea;
    setBounds (area.getX(), atTop ? area.getY() : area.getBottom() - hh, area.getWidth(), hh);
}

void StripWindow::slotMenu (int slot, int part)
{
    namespace st = vt::strip;
    auto s = rend.slots(); if (slot < 0 || slot >= (int) s.size()) return;
    juce::PopupMenu m, change, below, after;
    const int k = part == 1 ? s[(size_t) slot].under : s[(size_t) slot].kind;
    m.addSectionHeader (st::kindName (k));
    for (int i = 0; i < st::kKinds; ++i) { change.addItem (100 + i, st::kindName (i), true, i == k); after.addItem (300 + i, st::kindName (i)); below.addItem (200 + i, st::kindName (i)); }
    m.addSubMenu ("Change to", change);
    if (s[(size_t) slot].under < 0) m.addSubMenu ("Stack another below it", below);
    else m.addItem (3, part == 1 ? "Unstack: give it its own place" : "Unstack");
    m.addSubMenu ("Add one after it", after);
    m.addSeparator();
    m.addItem (2, "Remove", s.size() > 1 || s[(size_t) slot].under >= 0);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<StripWindow> (this), slot, part] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto v = safe->rend.slots(); if (slot >= (int) v.size()) return;
        auto& x = v[(size_t) slot];
        if (r >= 100 && r < 100 + st::kKinds) { if (part == 1) x.under = r - 100; else x.kind = r - 100; }
        if (r >= 200 && r < 200 + st::kKinds) x.under = r - 200;
        if (r >= 300 && r < 300 + st::kKinds && v.size() < 12) v.insert (v.begin() + slot + 1, Slot { r - 300, -1, 1.0f });
        if (r == 3) { const int u = x.under; x.under = -1; v.insert (v.begin() + slot + 1, Slot { u, -1, 1.0f }); }
        if (r == 2)
        {
            if (x.under >= 0) { if (part == 1) x.under = -1; else { x.kind = x.under; x.under = -1; } }
            else v.erase (v.begin() + slot);
        }
        safe->store (v);
    });
}

void StripWindow::menu()
{
    namespace st = vt::strip;
    juce::PopupMenu m, mine, add, pal, edge, h, see, mode;
    const auto id = presetId(); const bool own = id.startsWith ("u:");
    m.addSectionHeader ("STRIP PRESETS");
    for (size_t i = 0; i < st::factory().size(); ++i) m.addItem (1000 + (int) i, st::factory()[i].name, true, id == "f" + juce::String ((int) i));
    const auto names = st::Presets::get().names();
    if (! names.isEmpty()) { m.addSectionHeader ("YOURS"); for (int i = 0; i < names.size(); ++i) m.addItem (2000 + i, names[i], true, id == "u:" + names[i]); }
    m.addSeparator();
    m.addItem (201, "Save the changes to " + presetName(), own && modified());
    m.addItem (200, "Save as a new strip...");
    m.addItem (204, "Undo my changes", modified());
    if (own) { m.addItem (202, "Rename..."); m.addItem (203, "Delete " + presetName()); }
    m.addSeparator();
    m.addItem (205, editing ? "Done editing" : "Edit: drop one on another to swap them, on an edge to move, low to stack; drag the lines to resize", true, editing);
    for (int i = 0; i < st::kKinds; ++i) add.addItem (300 + i, juce::String (st::kindName (i)) + "  -  " + st::kindAbout (i), rend.slots().size() < 12);
    m.addSubMenu ("Add a visual", add);
    for (int i = 0; i < st::kPalettes; ++i) pal.addItem (400 + i, st::palette (i).name, true, currentPalette() == i);
    m.addSubMenu ("Colours", pal);
    const int hs[] = { 48, 64, 80, 96, 128, 160, 200 };
    for (int i = 0; i < 7; ++i) h.addItem (500 + i, juce::String (hs[i]) + " px", true, (int) proc.state.getProperty ("stripHeight", 96) == hs[i]);
    m.addSubMenu ("Height", h);
    m.addSeparator();
    mode.addItem (40, "Overlay (floats over your windows)", true, ! toolbar());
    mode.addItem (41, vt::appbar::supported() ? juce::String ("Toolbar (reserves the edge: windows end where it starts)") : juce::String ("Toolbar (Windows only: macOS doesn't allow it)"), vt::appbar::supported(), toolbar());
    m.addSubMenu ("Mode", mode);
    edge.addItem (10, "Bottom of the screen", true, (int) proc.state.getProperty ("stripEdge", 1) == 0);
    edge.addItem (11, "Top of the screen", true, (int) proc.state.getProperty ("stripEdge", 1) == 1);
    m.addSubMenu ("Dock to", edge);
    const double as[] = { 0.6, 0.92, 1.0 }; const char* an[] = { "Very see-through", "A little see-through", "Solid" };
    for (int i = 0; i < 3; ++i) see.addItem (30 + i, an[i], true, std::abs ((double) proc.state.getProperty ("stripAlpha", 1.0) - as[i]) < 0.01);
    m.addSubMenu ("Background", see);
    m.addSeparator(); m.addItem (2, "Close the strip");
    m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<StripWindow> (this), names] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& state = safe->proc.state;
        if (r >= 1000 && r < 1100) safe->choose ("f" + juce::String (r - 1000));
        if (r >= 2000 && r < 2000 + names.size()) safe->choose ("u:" + names[r - 2000]);
        if (r == 201) safe->saveAs (safe->presetName());
        if (r == 204) safe->choose (safe->presetId());
        if (r == 203) { st::Presets::get().remove (safe->presetName()); safe->choose ("f0"); }
        if (r == 200 || r == 202)
        {
            auto* w = new juce::AlertWindow (r == 200 ? "SAVE THIS STRIP" : "RENAME", r == 200 ? "A name for your strip:" : "A new name:", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", r == 200 ? juce::String ("My strip") : safe->presetName());
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->setAlwaysOnTop (true);
            const auto old = safe->presetName();
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, r, old] (int res)
            {
                const auto name = w->getTextEditorContents ("name").trim();
                if (safe == nullptr || res != 1 || name.isEmpty()) return;
                if (r == 202) st::Presets::get().remove (old);
                safe->saveAs (name);
            }), true);
        }
        if (r == 205) safe->setEditing (! safe->editing);
        if (r >= 300 && r < 300 + st::kKinds) { auto v = safe->rend.slots(); v.push_back ({ r - 300, -1, 1.0f }); safe->store (v); }
        if (r >= 400 && r < 400 + st::kPalettes) safe->setPalette (r - 400);
        if (r >= 500 && r < 507) { const int hs2[] = { 48, 64, 80, 96, 128, 160, 200 }; state.setProperty ("stripHeight", hs2[r - 500], nullptr); safe->dock(); }
        if (r == 10 || r == 11) { state.setProperty ("stripEdge", r - 10, nullptr); safe->dock(); }
        if (r == 40 || r == 41) { state.setProperty ("stripMode", r - 40, nullptr); safe->dock(); safe->repaint(); }
        if (r >= 30 && r < 33) { const double as2[] = { 0.6, 0.92, 1.0 }; state.setProperty ("stripAlpha", as2[r - 30], nullptr); safe->attach(); safe->repaint(); }
        if (r == 2) safe->closeSoon();
    });
}

void VitalsProcessor::setStripOpen (bool open)
{
    state.setProperty ("stripOpen", open, nullptr);
    if (open == (strip != nullptr)) return;
    if (! open)
    {
        // in order: the screen edge given back and the window gone while the strip is still whole, then deleted
        if (auto* sw = dynamic_cast<StripWindow*> (strip.get())) sw->shutdown();
        strip.reset();
        if (onStripChanged) onStripChanged (false);
        return;
    }
    setShotOpen (false);    // one analysis view at a time
    auto s = std::make_unique<StripWindow> (*this);
    s->setAlwaysOnTop (true);
    s->attach();
    strip = std::move (s);
    if (onStripChanged) onStripChanged (true);
}

//============================================================================== the editor
VitalsEditor::VitalsEditor (VitalsProcessor& p) : AudioProcessorEditor (p), proc (p), monitor (p), shotView (p)
{
    // the saved size, read before anything resizes the editor (resized() stores the size)
    const int savedW = (int) p.state.getProperty ("uiW", 1280), savedH = (int) p.state.getProperty ("uiH", 800);
    setLookAndFeel (&lnf);
    addAndMakeVisible (monitor);
    addChildComponent (shotView);
    presetBox.onChange = [this]
    {
        const int i = presetBox.getSelectedId() - 1;
        if (i >= 0 && i < presetIds.size() && presetIds[i] != monitor.presetId()) choosePreset (presetIds[i]);
        stepPos = i; presetBox.setSelectedId (i + 1, juce::dontSendNotification);
    };
    presetBox.setTooltip ("Layouts: your favourites (starred), the factory ones and your own. Right-click any module to change it; each layout remembers your changes.");
    addAndMakeVisible (presetBox);
    prevBtn.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xb9"))); nextBtn.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xba")));
    prevBtn.setTooltip ("The previous layout"); nextBtn.setTooltip ("The next layout");
    prevBtn.onClick = [this] { stepPreset (-1); }; nextBtn.onClick = [this] { stepPreset (1); };
    addAndMakeVisible (prevBtn); addAndMakeVisible (nextBtn);
    refreshPresets();
    sceneBox.addItemList (shotScenes(), 1);
    sceneBox.setSelectedItemIndex (shotView.scene(), juce::dontSendNotification);
    sceneBox.onChange = [this] { shotView.setScene (sceneBox.getSelectedItemIndex()); };
    sceneBox.setTooltip ("SHOT scenes: 9:16 pictures for TikTok, Reels and Shorts. Screen-record this, or pop it out into its own window.");
    addChildComponent (sceneBox);
    starBtn.setTooltip ("Star this layout: favourites come first in the list.");
    starBtn.onClick = [this] { auto& u = UserLayouts::get(); u.setFavourite (monitor.presetId(), ! u.isFavourite (monitor.presetId())); refreshPresets(); };
    moreBtn.setTooltip ("Save this layout as your own, rename or delete yours.");
    moreBtn.onClick = [this] { presetMenu(); };
    addAndMakeVisible (starBtn); addAndMakeVisible (moreBtn);
    arrangeBtn.setTooltip ("EDIT: swap the modules (drop one on another) and resize them (drag the line between them). Right-click a module to change it.");
    arrangeBtn.onClick = [this] { setArranging (! arranging); };
    addAndMakeVisible (arrangeBtn); addChildComponent (arranger);
    for (auto* b : { &monitorBtn, &shotBtn, &stripBtn, &resetBtn }) addAndMakeVisible (*b);
    addChildComponent (popBtn);
    monitorBtn.onClick = [this] { setShotMode (false); };
    shotBtn.onClick = [this] { setShotMode (true); };
    monitorBtn.setTooltip ("MONITOR: the full metering layout.");
    shotBtn.setTooltip ("SHOT: a 9:16 picture made for TikTok, Reels and Shorts.");
    popBtn.setTooltip ("Open SHOT in its own window: size it to your screen recorder, it stays open when you close the plugin.");
    popBtn.onClick = [this] { proc.setShotOpen (! proc.shotOpen()); stripChanged(); };
    stripBtn.setClickingTogglesState (false);
    stripBtn.setTooltip ("STRIP: a bar of meters docked on the edge of your screen, always on top. It stays when you close this window. Right-click it for its modules, edge, height and background.");
    stripBtn.onClick = [this] { proc.setStripOpen (! proc.stripOpen()); stripBtn.setToggleState (proc.stripOpen(), juce::dontSendNotification); };
    stripBtn.setToggleState (p.stripOpen(), juce::dontSendNotification);
    resetBtn.setTooltip ("Start every reading again: loudness, peaks, key, dynamics, the session's sections and its DNA.");
    resetBtn.onClick = [this] { proc.engine.resetSession(); };
    if ((bool) p.state.getProperty ("stripOpen", false) && ! p.stripOpen()) p.setStripOpen (true);
    addChildComponent (stripBackBtn);
    stripBackBtn.getProperties().set ("accent", (juce::int64) juce::Colour (vtc::pulse).getARGB());
    stripBackBtn.onClick = [this] { if (proc.shotOpen()) proc.setShotOpen (false); else proc.setStripOpen (false); stripChanged(); };
    stripChanged();
    refBtn.setTooltip ("REFERENCE: load a finished track you like (WAV, AIFF, FLAC, MP3) and its curves appear in the meters that compare well: tonal balance, spectrum, loudness, dynamics, stereo, mud, pump. Or drop the file on this window.");
    refBtn.onClick = [this] { if (proc.engine.refProfile == nullptr && ! proc.refAnalyser.busy()) chooseReference(); else refMenu(); };
    refBtn.getProperties().set ("accent", (juce::int64) juce::Colour (0xffd5dee8).getARGB());
    addAndMakeVisible (refBtn);
    addChildComponent (refPrompt);
    refPrompt.open.onClick = [this] { refPrompt.setVisible (false); choosePreset ("f13"); };
    refPrompt.later.onClick = [this] { refPrompt.setVisible (false); };
    refPrompt.never.onClick = [this] { refPrompt.setVisible (false); proc.state.setProperty ("refPrompt", "never", nullptr); };
    p.onReferenceReady = [safe = juce::Component::SafePointer<VitalsEditor> (this)] { if (safe != nullptr) safe->askAboutReferenceLayout(); };
    drawBtn.setTooltip ("DRAW: how smoothly VITALS draws (LOW, MEDIUM, HIGH) and whether the GPU draws it. For this computer, every project.");
    drawBtn.onClick = [this] { showDrawPanel(); };
    helpBtn.setTooltip ("Help: explanations pop up when you hover a button or a control. Click again to turn them off.");
    helpBtn.setClickingTogglesState (false);
    helpBtn.onClick = [this] { setHelp (! vt::prefs::help()); };
    addAndMakeVisible (drawBtn); addAndMakeVisible (helpBtn);
    setHelp (vt::prefs::help());
    gpuWas = vt::prefs::gpu();
    setResizable (true, true);
    setResizeLimits (960, 600, 2880, 1800);
    setSize (juce::jlimit (960, 2880, savedW), juce::jlimit (600, 1800, savedH));
    setShotMode ((bool) p.state.getProperty ("shotMode", false));
    startTimerHz (4);
}

VitalsEditor::~VitalsEditor() { proc.onReferenceReady = nullptr; setLookAndFeel (nullptr); }

static bool isAudioFile (const juce::String& f)
{
    return juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a;caf;wave");
}
bool VitalsEditor::isInterestedInFileDrag (const juce::StringArray& files) { for (auto& f : files) if (isAudioFile (f)) return true; return false; }
void VitalsEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false; repaint();
    for (auto& f : files) if (isAudioFile (f)) { proc.loadReference (juce::File (f)); return; }
}
void VitalsEditor::chooseReference()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a reference track", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<VitalsEditor> (this)] (const juce::FileChooser& c)
    {
        if (safe != nullptr && c.getResult().existsAsFile()) safe->proc.loadReference (c.getResult());
    });
}
void VitalsEditor::refMenu()
{
    juce::PopupMenu m; const bool has = proc.engine.refProfile != nullptr;
    m.addItem (1, "Show the reference curves", has, proc.engine.refShown);
    m.addItem (2, "Open the REFERENCE layout", has);
    m.addSeparator();
    m.addItem (3, "Load another reference...");
    m.addItem (4, proc.refAnalyser.busy() ? "Stop analysing" : "Remove the reference");
    m.addSeparator();
    m.addItem (5, "Ask about the layout when I load one", true, ! proc.state.getProperty ("refPrompt", "ask").toString().equalsIgnoreCase ("never"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&refBtn), [safe = juce::Component::SafePointer<VitalsEditor> (this)] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& p = safe->proc;
        if (r == 1) { p.engine.refShown = ! p.engine.refShown; p.state.setProperty ("refShown", p.engine.refShown, nullptr); safe->monitor.repaint(); }
        if (r == 2) safe->choosePreset ("f13");
        if (r == 3) safe->chooseReference();
        if (r == 4) { p.clearReference(); safe->monitor.repaint(); }
        if (r == 5) p.state.setProperty ("refPrompt", p.state.getProperty ("refPrompt", "ask").toString().equalsIgnoreCase ("never") ? "ask" : "never", nullptr);
    });
}
void VitalsEditor::askAboutReferenceLayout()
{
    if (monitor.presetId() == "f13" || proc.state.getProperty ("refPrompt", "ask").toString().equalsIgnoreCase ("never")) return;
    auto r = proc.engine.refProfile; if (r == nullptr) return;
    refPrompt.name = r->name;
    refPrompt.setVisible (true); refPrompt.toFront (false); resized();
}

VitalsEditor::RefPrompt::RefPrompt()
{
    for (auto* b : { &open, &later, &never }) addAndMakeVisible (*b);
    open.getProperties().set ("accent", (juce::int64) juce::Colour (0xffd5dee8).getARGB()); open.setToggleState (true, juce::dontSendNotification);
}
void VitalsEditor::RefPrompt::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1);
    g.setColour (juce::Colour (0xf00b0f15)); g.fillRoundedRectangle (r, 10);
    g.setColour (juce::Colour (0xffd5dee8).withAlpha (0.6f)); g.drawRoundedRectangle (r, 10, 1.2f);
    auto t = getLocalBounds().reduced (22, 18);
    g.setColour (juce::Colour (0xffd5dee8)); g.setFont (Fonts::get().logo (15.0f));
    g.drawText ("REFERENCE READY", t.removeFromTop (24), juce::Justification::centredLeft);
    g.setFont (Fonts::get().body (13.0f)); g.setColour (text);
    g.drawFittedText (name.toUpperCase() + " is analysed. Its curves are now in every meter that compares well.", t.removeFromTop (40), juce::Justification::topLeft, 2);
    g.setColour (dim);
    g.drawFittedText ("Open the REFERENCE layout? Tonal balance, spectrum, loudness, dynamics, stereo width and mud, with the reference beside yours.", t.removeFromTop (40), juce::Justification::topLeft, 2);
}
void VitalsEditor::RefPrompt::resized()
{
    auto b = getLocalBounds().reduced (22, 18).removeFromBottom (34);
    open.setBounds (b.removeFromLeft (110)); b.removeFromLeft (8); later.setBounds (b.removeFromLeft (100)); never.setBounds (b.removeFromRight (150));
}

void VitalsEditor::refreshPresets()
{
    auto& u = UserLayouts::get();
    presetBox.clear (juce::dontSendNotification); presetIds.clear();
    const auto star = U ("\xe2\x98\x85  ");
    auto add = [&] (const juce::String& id, const juce::String& text) { presetIds.add (id); presetBox.addItem (text, presetIds.size()); };
    const auto favs = u.favourites();
    if (! favs.isEmpty())
    {
        presetBox.addSectionHeading ("FAVOURITES");
        for (auto& f : favs) if (f.startsWith ("f") || u.has (f.substring (2))) add (f, star + presetTitle (f));
    }
    presetBox.addSectionHeading ("FACTORY");
    for (int i = 0; i < layoutNames().size(); ++i) if (i != kEmptyLayout) add ("f" + juce::String (i), layoutNames()[i]);
    add ("f" + juce::String (kEmptyLayout), layoutNames()[kEmptyLayout]);   // EMPTY stays last in the list
    const auto mine = u.names();
    if (! mine.isEmpty()) { presetBox.addSectionHeading ("YOURS"); for (auto& n : mine) add ("u:" + n, n); }
    const int at = presetIds.indexOf (monitor.presetId());
    if (at >= 0) presetBox.setSelectedId (at + 1, juce::dontSendNotification);
    const bool fav = u.isFavourite (monitor.presetId());
    starBtn.setButtonText (fav ? U ("\xe2\x98\x85") : U ("\xe2\x98\x86")); starBtn.setToggleState (fav, juce::dontSendNotification);
    starBtn.getProperties().set ("accent", (juce::int64) resp.getARGB());
}

void VitalsEditor::choosePreset (const juce::String& id)
{
    setShotMode (false); setArranging (false);
    monitor.setPreset (id);
    refreshPresets();
}

bool VitalsEditor::saveLayoutAs (const juce::String& name)
{
    const auto n = name.trim().substring (0, 40);
    if (n.isEmpty()) return false;
    UserLayouts::get().put (n, monitor.currentSlots());
    choosePreset ("u:" + n);
    return true;
}

void VitalsEditor::presetMenu()
{
    juce::PopupMenu m; const auto id = monitor.presetId(); const bool mine = id.startsWith ("u:");
    m.addItem (1, "Save as a new layout...");
    m.addItem (2, "Rename...", mine);
    m.addItem (3, "Delete", mine);
    m.addSeparator();
    m.addItem (4, "Undo my changes to this factory layout", ! mine && proc.state.getChildWithName ("LAYOUT" + id.substring (1)).isValid());
    m.addItem (5, "Show the layouts file", UserLayouts::file().existsAsFile());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreBtn), [safe = juce::Component::SafePointer<VitalsEditor> (this), id] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 1 || r == 2)
        {
            auto* w = new juce::AlertWindow (r == 1 ? "SAVE THIS LAYOUT" : "RENAME", r == 1 ? "A name for your layout:" : "A new name:", juce::MessageBoxIconType::NoIcon, safe.getComponent());
            w->addTextEditor ("name", r == 1 ? juce::String ("My layout") : presetTitle (id));
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, r, id] (int res)
            {
                const auto name = w->getTextEditorContents ("name").trim();
                if (safe == nullptr || res != 1 || name.isEmpty()) return;
                if (r == 1) safe->saveLayoutAs (name);
                else { UserLayouts::get().rename (id.substring (2), name); safe->choosePreset ("u:" + name); }
            }), true);
        }
        if (r == 3) { UserLayouts::get().remove (id.substring (2)); safe->choosePreset ("f0"); }
        if (r == 4) { auto c = safe->proc.state.getChildWithName ("LAYOUT" + id.substring (1)); safe->proc.state.removeChild (c, nullptr); safe->monitor.rebuild(); }
        if (r == 5) UserLayouts::file().revealToUser();
    });
}

void VitalsEditor::setShotMode (bool on)
{
    shotMode = on; proc.state.setProperty ("shotMode", on, nullptr);
    if (arranging) setArranging (false);
    const bool resting = proc.stripOpen() || proc.shotOpen();
    monitor.setVisible (! on && ! resting); shotView.setVisible (on && ! resting);
    presetBox.setVisible (! on); starBtn.setVisible (! on); moreBtn.setVisible (! on);
    sceneBox.setVisible (on); popBtn.setVisible (on);
    monitorBtn.setToggleState (! on, juce::dontSendNotification); shotBtn.setToggleState (on, juce::dontSendNotification);
    resized(); repaint();
}

void VitalsEditor::stepPreset (int dir)
{
    if (shotMode)
    {
        const int n = sceneBox.getNumItems(); if (n == 0) return;
        const int i = sceneBox.getSelectedItemIndex();
        sceneBox.setSelectedItemIndex (((i < 0 ? 0 : i) + dir + n) % n, juce::sendNotification);
        return;
    }
    if (presetIds.isEmpty()) return;
    // by its place in the list (favourites, then the factory ones, then yours), not by its name: a favourite is in the list twice
    const int i = stepPos >= 0 && stepPos < presetIds.size() && presetIds[stepPos] == monitor.presetId() ? stepPos : std::max (0, presetIds.indexOf (monitor.presetId()));
    const int n = (i + dir + presetIds.size()) % presetIds.size();
    choosePreset (presetIds[n]);
    stepPos = n; presetBox.setSelectedId (n + 1, juce::dontSendNotification);
}

void VitalsEditor::stripChanged()
{
    const bool strip = proc.stripOpen(), pop = proc.shotOpen(), on = strip || pop;
    const bool popClosed = popWas && ! pop, stripClosed = stripWas && ! strip;
    stripWas = strip; popWas = pop;
    // one analysis view at a time: while the strip or the SHOT pop-out runs, the monitor and SHOT here hold no modules
    monitor.setSuspended (on); shotView.setSuspended (on);
    stripBackBtn.setButtonText (pop ? "CLOSE THE POP-OUT" : "CLOSE THE STRIP");
    stripBackBtn.setVisible (on);
    if (on) setArranging (false);
    bool shot = shotMode;
    if (! on && popClosed) shot = true;            // the pop-out closed: SHOT back here
    else if (! on && stripClosed) shot = false;    // the strip closed: the monitor
    setShotMode (shot);
    repaint();
}

void VitalsEditor::applyRenderers()
{
    const bool gpu = vt::prefs::gpu(); gpuWas = gpu;
    vt::applyRenderer (*this, gpu);
    if (proc.strip != nullptr) vt::applyRenderer (*proc.strip, gpu);
    if (proc.shotWindow != nullptr) vt::applyRenderer (*proc.shotWindow, gpu);
}

void VitalsEditor::setHelp (bool on)
{
    vt::prefs::set ("help", on);
    helpBtn.setToggleState (on, juce::dontSendNotification);
    if (on && tips == nullptr) tips = std::make_unique<juce::TooltipWindow> (this, 600);
    if (! on) tips.reset();
}

namespace
{
// the DRAW drawer: three qualities and the GPU
class DrawPanel : public juce::Component
{
public:
    std::function<void (int)> onQuality; std::function<void (bool)> onGpu;
    DrawPanel()
    {
        const char* qn[] = { "LOW", "MEDIUM", "HIGH" };
        for (int i = 0; i < 3; ++i)
        {
            q[i].setButtonText (qn[i]); q[i].setClickingTogglesState (false);
            q[i].onClick = [this, i] { vt::prefs::set ("quality", i); if (onQuality) onQuality (i); sync(); };
            addAndMakeVisible (q[i]);
        }
        gpu.setClickingTogglesState (false);
        gpu.onClick = [this] { const bool on = ! vt::prefs::gpu(); vt::prefs::set ("gpu", on); if (onGpu) onGpu (on); sync(); };
       #if ! JUCE_WINDOWS
        gpu.setEnabled (false);
       #endif
        addAndMakeVisible (gpu);
        sync();
        setSize (360, 236);
    }
    void sync()
    {
        for (int i = 0; i < 3; ++i) q[i].setToggleState (vt::prefs::quality() == i, juce::dontSendNotification);
        gpu.setToggleState (vt::prefs::gpu(), juce::dontSendNotification);
        gpu.setButtonText (vt::prefs::gpu() ? "DRAW WITH THE GPU: ON" : "DRAW WITH THE GPU: OFF");
        repaint();
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 14);
        r.removeFromTop (22);
        auto row = r.removeFromTop (34); const int w = (row.getWidth() - 12) / 3;
        for (int i = 0; i < 3; ++i) { q[i].setBounds (row.removeFromLeft (w)); row.removeFromLeft (6); }
        r.removeFromTop (44);
        r.removeFromTop (22);
        gpu.setBounds (r.removeFromTop (34));
    }
    void paint (juce::Graphics& g) override
    {
        using namespace vtc;
        auto r = getLocalBounds().reduced (16, 14);
        g.setFont (Fonts::get().title (11.5f, 0.2f)); g.setColour (dim);
        g.drawText ("QUALITY", r.removeFromTop (22), juce::Justification::topLeft);
        r.removeFromTop (34);
        const int qq = vt::prefs::quality();
        const juce::String fps = juce::String (vt::prefs::moduleFps (qq)) + " fps on the monitor and SHOT, " + juce::String (vt::prefs::stripFps (qq)) + " on the strip. "
                               + (qq == 2 ? "The smoothest, for a fast computer." : qq == 1 ? "Smooth and light: the default." : "The lightest, for a busy session or an older computer.");
        g.setFont (Fonts::get().body (11.5f)); g.setColour (text.withAlpha (0.8f));
        g.drawFittedText (fps, r.removeFromTop (44).withTrimmedTop (6), juce::Justification::topLeft, 3, 1.0f);
        g.setFont (Fonts::get().title (11.5f, 0.2f)); g.setColour (dim);
        g.drawText ("GPU", r.removeFromTop (22), juce::Justification::topLeft);
        r.removeFromTop (34);
       #if JUCE_WINDOWS
        const juce::String note = "Direct2D: smoother, lighter on the CPU. If drawing stutters or a window goes black, turn it off.";
       #else
        const juce::String note = "Windows only. Here VITALS always draws with the system's own renderer.";
       #endif
        g.setFont (Fonts::get().body (11.5f)); g.setColour (text.withAlpha (0.8f));
        g.drawFittedText (note, r.withTrimmedTop (6), juce::Justification::topLeft, 3, 1.0f);
    }
private:
    juce::TextButton q[3], gpu;
};
}

void VitalsEditor::showDrawPanel()
{
    auto panel = std::make_unique<DrawPanel>();
    juce::Component::SafePointer<VitalsEditor> safe (this);
    panel->onQuality = [safe] (int qq) { if (safe != nullptr) safe->proc.engine.setQuality (qq); };
    panel->onGpu = [safe] (bool) { if (safe != nullptr) safe->applyRenderers(); };
    juce::CallOutBox::launchAsynchronously (std::move (panel), drawBtn.getBounds(), this);
}

void VitalsEditor::timerCallback()
{
    if (getPeer() != nullptr && (! rendererSet || vt::prefs::gpu() != gpuWas)) { rendererSet = true; applyRenderers(); }   // (also when another VITALS changed it)
    if (proc.engine.drawQuality() != vt::prefs::quality()) proc.engine.setQuality (vt::prefs::quality());
    if (proc.stripOpen() != stripWas || proc.shotOpen() != popWas) stripChanged();
    stripBtn.setToggleState (proc.stripOpen(), juce::dontSendNotification);
    refBtn.setToggleState (proc.engine.refProfile != nullptr && proc.engine.refShown, juce::dontSendNotification);
    { static int lastBusy = -1; const int b = proc.refAnalyser.busy() ? 1 : 0; if (b != lastBusy) { lastBusy = b; monitor.repaint(); } }
    popBtn.setToggleState (proc.shotOpen(), juce::dontSendNotification);
    repaint (getLocalBounds().removeFromTop (56));
    if (shotMode) shotView.repaint (shotView.canvas().removeFromTop (shotView.canvas().getWidth() / 9));
}

void VitalsEditor::paint (juce::Graphics& g)
{
    g.fillAll (voidc);
    paintResting (g);
    auto head = getLocalBounds().removeFromTop (56).reduced (16, 0);
    // the logo: the V-beat and the name
    auto logo = head.removeFromLeft (190).toFloat();
    auto mark = vBeat (logo.removeFromLeft (44).withSizeKeepingCentre (44, 28.6f));
    g.setColour (pulse.withAlpha (0.25f)); g.strokePath (mark, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (pulse); g.strokePath (mark, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (getWidth() >= 1080) { g.setFont (Fonts::get().logo (21.0f)); g.setColour (text); g.drawText ("VITALS", logo.withTrimmedLeft (12), juce::Justification::centredLeft); }
    // status, in the space left
    auto& h = proc.host;
    juce::String st = juce::String (proc.engine.sampleRate() / 1000.0, proc.engine.sampleRate() == 44100.0 ? 1 : 0) + " kHz";
    if (h.playing.load() && h.bpm.load() > 0) st << "     DAW " << juce::String (h.bpm.load(), 1) << " BPM";
    if (proc.refAnalyser.busy()) st = "REF: " + proc.refAnalyser.fileName() + "  ANALYSING " + juce::String (juce::roundToInt (proc.refAnalyser.progress() * 100)) + "%";
    else if (proc.refProblem.isNotEmpty()) st = "REF: " + proc.refProblem;
    else if (auto rp = proc.engine.refProfile)
        st = "REF: " + rp->name + "  " + juce::String (rp->integrated, 1) + " LUFS  " + juce::String (vt::keyName (rp->key)) + (rp->bpm > 0 ? "  " + juce::String (juce::roundToInt (rp->bpm)) + " BPM" : juce::String());
   #ifdef JucePlugin_VersionString
    else st << "     v" << JucePlugin_VersionString;
   #else
    else st << "     v1.3.0";
   #endif
    const int left = (shotMode ? popBtn : refBtn).getRight() + 16;
    g.setFont (Fonts::get().body (11.5f)); g.setColour (dim);
    g.drawFittedText (st, juce::Rectangle<int> (left, 0, drawBtn.getX() - 12 - left, 56), juce::Justification::centredRight, 1, 0.9f);
}

void VitalsEditor::paintResting (juce::Graphics& g)
{
    if (! proc.stripOpen() && ! proc.shotOpen()) return;   // the monitor rests while the strip or the SHOT pop-out runs
    const bool pop = proc.shotOpen();
    auto r = monitor.getBounds().toFloat();
    g.setColour (juce::Colour (0xff0b0f14)); g.fillRoundedRectangle (r, 10);
    g.setColour (juce::Colour (0xff1f2b36)); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
    g.setColour (text); g.setFont (Fonts::get().logo (20.0f));
    g.drawText (pop ? "SHOT IS IN ITS OWN WINDOW" : "THE STRIP IS ON", r.withSizeKeepingCentre (r.getWidth(), 30).translated (0, -40), juce::Justification::centred);
    g.setColour (dim); g.setFont (Fonts::get().body (13.0f));
    g.drawText (pop ? "The monitor rests while SHOT runs in its window. Close it to bring SHOT back here." : "The monitor rests while the strip runs. Close the strip to bring it back.", r.withSizeKeepingCentre (r.getWidth(), 20).translated (0, -8), juce::Justification::centred);
}

void VitalsEditor::paintOverChildren (juce::Graphics& g)
{
    if (! dragOver) return;
    auto r = getLocalBounds().reduced (24).toFloat();
    g.setColour (voidc.withAlpha (0.78f)); g.fillRoundedRectangle (r, 10);
    g.setColour (juce::Colour (0xffd5dee8)); 
    juce::Path p; p.addRoundedRectangle (r, 10); juce::Path d; const float dl[] = { 8, 6 }; juce::PathStrokeType (1.5f).createDashedStroke (d, p, dl, 2); g.fillPath (d);
    g.setFont (Fonts::get().logo (22.0f)); g.drawText ("DROP TO USE AS THE REFERENCE", r, juce::Justification::centred);
}

void VitalsEditor::resized()
{
    proc.state.setProperty ("uiW", getWidth(), nullptr); proc.state.setProperty ("uiH", getHeight(), nullptr);
    auto r = getLocalBounds();
    auto head = r.removeFromTop (56).reduced (16, 0);
    helpBtn.setBounds (head.removeFromRight (34).withSizeKeepingCentre (32, 32)); head.removeFromRight (6);
    drawBtn.setBounds (head.removeFromRight (66).withSizeKeepingCentre (62, 32)); head.removeFromRight (10);
    head.removeFromLeft (getWidth() < 1080 ? 52 : 184);   // a narrow window: the mark without the name
    prevBtn.setBounds (head.removeFromLeft (28).withSizeKeepingCentre (26, 34)); head.removeFromLeft (2);
    auto box = head.removeFromLeft (170).withSizeKeepingCentre (170, 34);
    presetBox.setBounds (box); sceneBox.setBounds (box);
    head.removeFromLeft (2); nextBtn.setBounds (head.removeFromLeft (28).withSizeKeepingCentre (26, 34));
    head.removeFromLeft (4);
    if (! shotMode) { starBtn.setBounds (head.removeFromLeft (34).withSizeKeepingCentre (32, 32)); head.removeFromLeft (4); moreBtn.setBounds (head.removeFromLeft (34).withSizeKeepingCentre (32, 32)); head.removeFromLeft (4); }
    arrangeBtn.setBounds (head.removeFromLeft (58).withSizeKeepingCentre (56, 32));
    head.removeFromLeft (10);
    monitorBtn.setBounds (head.removeFromLeft (86).withSizeKeepingCentre (82, 32));
    shotBtn.setBounds (head.removeFromLeft (64).withSizeKeepingCentre (60, 32));
    stripBtn.setBounds (head.removeFromLeft (74).withSizeKeepingCentre (70, 32));
    head.removeFromLeft (10);
    resetBtn.setBounds (head.removeFromLeft (70).withSizeKeepingCentre (66, 32));
    refBtn.setVisible (! shotMode);
    if (! shotMode) { head.removeFromLeft (6); refBtn.setBounds (head.removeFromLeft (56).withSizeKeepingCentre (52, 32)); }
    if (shotMode) { head.removeFromLeft (8); popBtn.setBounds (head.removeFromLeft (94).withSizeKeepingCentre (90, 32)); }
    monitor.setBounds (r.reduced (16, 0).withTrimmedBottom (16));
    stripBackBtn.setBounds (monitor.getBounds().withSizeKeepingCentre (240, 40).translated (0, 40));
    refPrompt.setBounds (getWidth() - 16 - 460, 64, 460, 190);
    shotView.setBounds (r.reduced (16, 0).withTrimmedBottom (16));
    arranger.setBounds (shotMode ? shotView.getBounds() : monitor.getBounds());
}

void VitalsEditor::setArranging (bool on)
{
    arranging = on && ! proc.stripOpen() && ! proc.shotOpen() && (shotMode || monitor.isVisible());
    arrangeBtn.setToggleState (arranging, juce::dontSendNotification);
    if (arranging)
    {
        if (shotMode)
        {
            arranger.cols = 9; arranger.rows = 16; arranger.row0 = 1;
            arranger.getSlots = [this] { return shotView.currentSlots(); };
            arranger.rectOf = [this] (const LayoutSlot& s) { return shotView.cellRect (s); };
            arranger.cellAt = [this] (juce::Point<float> p) { return shotView.cellAt (p); };
            arranger.preview = [this] (const std::vector<LayoutSlot>& s) { shotView.previewSlots (s); };
            arranger.commit = [this] (const std::vector<LayoutSlot>& s) { shotView.setSlots (s); };
            arranger.onReset = [this] { shotView.resetLayout(); };
        }
        else
        {
            arranger.cols = 12; arranger.rows = 6; arranger.row0 = 0;
            arranger.getSlots = [this] { return monitor.currentSlots(); };
            arranger.rectOf = [this] (const LayoutSlot& s) { return monitor.cellRect (s); };
            arranger.cellAt = [this] (juce::Point<float> p) { return monitor.cellAt (p); };
            arranger.preview = [this] (const std::vector<LayoutSlot>& s) { monitor.previewSlots (s); };
            arranger.commit = [this] (const std::vector<LayoutSlot>& s) { monitor.setSlots (s); };
            arranger.onReset = [this] { monitor.resetLayout(); };
        }
        arranger.onDone = [this] { setArranging (false); };
        arranger.setBounds (shotMode ? shotView.getBounds() : monitor.getBounds());
    }
    arranger.setVisible (arranging);
    if (arranging) arranger.toFront (false);
}

//============================================================================== ARRANGE
int Arranger::slotAt (juce::Point<float> p) const
{
    for (size_t i = 0; i < now.size(); ++i) if (rectOf (now[i]).expanded (5).contains (p)) return (int) i;
    return -1;
}
bool Arranger::valid (const std::vector<LayoutSlot>& s) const
{
    for (size_t i = 0; i < s.size(); ++i)
    {
        const auto& a = s[i];
        if (a.w < 1 || a.h < 1 || a.x < 0 || a.y < row0 || a.x + a.w > cols || a.y + a.h > rows) return false;
        for (size_t j = i + 1; j < s.size(); ++j)
        {
            const auto& b = s[j];
            if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h) return false;
        }
    }
    return true;
}
// the line nearest the mouse (within a few pixels), and every module along it that moves with it
bool Arranger::edgeAt (juce::Point<float> p, Edge& out) const
{
    const auto c = cellAt (p);
    float best = 9.0f; bool found = false;
    for (size_t i = 0; i < now.size(); ++i)
    {
        const auto& s = now[i]; const auto r = rectOf (s);
        const bool inY = p.y >= r.getY() && p.y <= r.getBottom(), inX = p.x >= r.getX() && p.x <= r.getRight();
        auto consider = [&] (bool vertical, int k, float d)
        {
            if (d < best) { best = d; out = {}; out.vertical = vertical; out.k = k; found = true; }
        };
        if (inY) { consider (true, s.x, std::abs (p.x - (r.getX() - 5))); consider (true, s.x + s.w, std::abs (p.x - (r.getRight() + 5))); }
        if (inX) { consider (false, s.y, std::abs (p.y - (r.getY() - 5))); consider (false, s.y + s.h, std::abs (p.y - (r.getBottom() + 5))); }
    }
    if (! found) return false;
    // the modules on the line, joined along it from where the mouse is
    const float at0 = out.vertical ? c.y : c.x;
    float lo = at0, hi = at0; std::vector<bool> in (now.size(), false);
    for (bool grew = true; grew;)
    {
        grew = false;
        for (size_t i = 0; i < now.size(); ++i)
        {
            if (in[i]) continue;
            const auto& s = now[i];
            const bool touches = out.vertical ? (s.x + s.w == out.k || s.x == out.k) : (s.y + s.h == out.k || s.y == out.k);
            if (! touches) continue;
            const float a = (float) (out.vertical ? s.y : s.x), b = (float) (out.vertical ? s.y + s.h : s.x + s.w);
            if (a <= hi && b >= lo) { in[i] = true; lo = std::min (lo, a); hi = std::max (hi, b); grew = true; }
        }
    }
    for (size_t i = 0; i < now.size(); ++i)
    {
        if (! in[i]) continue;
        const auto& s = now[i];
        if ((out.vertical ? s.x + s.w : s.y + s.h) == out.k) out.before.push_back ((int) i); else out.after.push_back ((int) i);
    }
    return ! out.before.empty() || ! out.after.empty();
}
void Arranger::paint (juce::Graphics& g)
{
    if (! resizing && ! dragging) now = getSlots();
    g.setColour (juce::Colour (0x8805070a)); g.fillRect (getLocalBounds());
    for (size_t i = 0; i < now.size(); ++i)
    {
        const auto r = rectOf (now[i]); const bool src = dragging && (int) i == from, tgt = dragging && (int) i == hover && hover != from;
        g.setColour (tgt ? pulse.withAlpha (0.22f) : panel.withAlpha (src ? 0.3f : 0.75f)); g.fillRoundedRectangle (r, 10);
        g.setColour (tgt ? pulse : (int) i == hover && ! dragging ? text.withAlpha (0.7f) : grid.brighter (0.4f)); g.drawRoundedRectangle (r.reduced (0.5f), 10, tgt ? 2.0f : 1.0f);
        g.setColour (modColour (now[i].type)); g.setFont (Fonts::get().title (12.0f));
        g.drawFittedText (juce::String (juce::CharPointer_UTF8 (modName (now[i].type))), r.reduced (8).toNearestInt(), juce::Justification::centred, 2);
        if (tgt) { g.setColour (pulse); g.setFont (Fonts::get().title (10.5f)); g.drawText ("SWAP", r.withHeight (26), juce::Justification::centred); }
    }
    // the lines that can move
    Edge e; const auto m = getMouseXYRelative().toFloat();
    if ((resizing || (! dragging && edgeAt (m, e))))
    {
        const auto& ed = resizing ? edge : e;
        for (int i : ed.before) { const auto r = rectOf (now[(size_t) i]); g.setColour (pulse); if (ed.vertical) g.fillRoundedRectangle (r.getRight() + 2, r.getY() + 6, 3.0f, r.getHeight() - 12, 1.5f); else g.fillRoundedRectangle (r.getX() + 6, r.getBottom() + 2, r.getWidth() - 12, 3.0f, 1.5f); }
        for (int i : ed.after) { const auto r = rectOf (now[(size_t) i]); g.setColour (pulse); if (ed.vertical) g.fillRoundedRectangle (r.getX() - 5, r.getY() + 6, 3.0f, r.getHeight() - 12, 1.5f); else g.fillRoundedRectangle (r.getX() + 6, r.getY() - 5, r.getWidth() - 12, 3.0f, 1.5f); }
    }
    if (dragging && from >= 0)
    {
        const auto r = juce::Rectangle<float> (150, 34).withCentre (at);
        g.setColour (panel.brighter (0.1f)); g.fillRoundedRectangle (r, 8); g.setColour (pulse); g.drawRoundedRectangle (r, 8, 1.5f);
        g.setColour (text); g.setFont (Fonts::get().title (11.0f)); g.drawFittedText (juce::String (juce::CharPointer_UTF8 (modName (now[(size_t) from].type))), r.reduced (6).toNearestInt(), juce::Justification::centred, 1);
    }
    // the bar: what to do, and DONE
    auto bar = juce::Rectangle<float> (std::min ((float) getWidth() - 20, 640.0f), 36).withCentre ({ getWidth() * 0.5f, 26.0f });
    g.setColour (juce::Colour (0xf00b0f14)); g.fillRoundedRectangle (bar, 18); g.setColour (pulse.withAlpha (0.6f)); g.drawRoundedRectangle (bar, 18, 1.2f);
    doneR = bar.removeFromRight (90).reduced (5); resetR = bar.removeFromRight (90).reduced (5);
    g.setColour (pulse); g.fillRoundedRectangle (doneR, 13); g.setColour (voidc); g.setFont (Fonts::get().title (11.0f)); g.drawText ("DONE", doneR, juce::Justification::centred);
    g.setColour (grid.brighter (0.5f)); g.drawRoundedRectangle (resetR, 13, 1); g.setColour (text); g.drawText ("RESET", resetR, juce::Justification::centred);
    g.setColour (text); g.setFont (Fonts::get().body (11.5f));
    g.drawFittedText ("Drop a module on another to swap them. Drag the line between modules to resize.", bar.reduced (16, 0).toNearestInt(), juce::Justification::centredLeft, 2);
}
void Arranger::mouseMove (const juce::MouseEvent& e)
{
    now = getSlots(); Edge ed;
    const bool onEdge = edgeAt (e.position, ed);
    setMouseCursor (onEdge ? (ed.vertical ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor) : slotAt (e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    hover = onEdge ? -1 : slotAt (e.position); repaint();
}
void Arranger::mouseDown (const juce::MouseEvent& e)
{
    if (doneR.contains (e.position)) { if (onDone) onDone(); return; }
    if (resetR.contains (e.position)) { if (onReset) onReset(); repaint(); return; }
    now = start = getSlots(); down = at = e.position; resizing = dragging = false; from = -1;
    if (edgeAt (e.position, edge)) { resizing = true; return; }
    from = slotAt (e.position);
}
void Arranger::mouseDrag (const juce::MouseEvent& e)
{
    at = e.position;
    if (resizing)
    {
        const auto c = cellAt (e.position);
        const int k = juce::roundToInt (edge.vertical ? c.x : c.y);
        auto s = start;
        for (int i : edge.before) { auto& x = s[(size_t) i]; if (edge.vertical) x.w = k - x.x; else x.h = k - x.y; }
        for (int i : edge.after) { auto& x = s[(size_t) i]; if (edge.vertical) { x.w = x.x + x.w - k; x.x = k; } else { x.h = x.y + x.h - k; x.y = k; } }
        if (valid (s)) { now = s; if (preview) preview (now); }
        repaint(); return;
    }
    if (from >= 0 && e.getDistanceFromDragStart() > 6) { dragging = true; const int h = slotAt (e.position); hover = h; repaint(); }
}
void Arranger::mouseUp (const juce::MouseEvent& e)
{
    if (resizing) { resizing = false; if (commit) commit (now); repaint(); return; }
    if (dragging)
    {
        dragging = false; const int to = slotAt (e.position);
        if (to >= 0 && to != from && from >= 0) { auto s = start; std::swap (s[(size_t) from].type, s[(size_t) to].type); if (commit) commit (s); }
    }
    from = -1; repaint();
}
