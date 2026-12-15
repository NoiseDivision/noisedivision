#include "ModHelpers.h"

namespace vt
{
using namespace vtc;

const char* modName (int t)
{
    static const char* n[] = { "LOUDNESS", "TRUE PEAK", "SPECTRUM", "SPECTROGRAM", "WAVEFORM", "STEREO", "OSCILLOSCOPE", "VU", "KEY", "PULSE",
                               "DYNAMICS", "STEREO BANDS", "MONO \xc2\xb7 PHASE", "BITS \xc2\xb7 DC \xc2\xb7 CLIPS", "TONAL BALANCE",
                               "TRANSLATE", "BASS TUNER", "CLASH", "ENERGY MAP", "RECORD \xc2\xb7 CLIP",
                               "TERRAIN", "GALAXY", "AURA", "PHOSPHOR", "GROOVE", "DNA",
                               "BEAT GRID", "PUMP", "STEREO SPECTROGRAM", "KICK SHAPE", "MUD \xc2\xb7 HARSH", "TAILS",
                               "PITCH LINE", "CHORDS", "SUB CONE", "MASKING MAP", "EMPTY", "PEAK TERRAIN", "PEAK EVENTS", "ENERGY SHARE", "HEADROOM", "STEREO WIDTH" };
    static_assert (sizeof (n) / sizeof (n[0]) == mCount, "a name for every module");
    return n[juce::jlimit (0, (int) mCount - 1, t)];
}
const char* modKey (int t)
{
    static const char* n[] = { "loudness", "truepeak", "spectrum", "spectrogram", "waveform", "stereo", "oscilloscope", "vu", "key", "pulse",
                               "dynamics", "stereobands", "monophase", "bits", "tonal", "translate", "basstuner", "clash", "energy", "record",
                               "terrain", "galaxy", "aura", "phosphor", "groove", "dna",
                               "beatgrid", "pump", "stereospectro", "kickshape", "mud", "tails", "pitch", "chords", "cone", "masking", "empty", "peakterrain", "peakevents", "peakbands", "headroom", "stereowidth" };
    static_assert (sizeof (n) / sizeof (n[0]) == mCount, "a key for every module");
    return n[juce::jlimit (0, (int) mCount - 1, t)];
}
juce::Colour modColour (int t)
{
    switch (t)
    {
        case mLoudness: case mTruePeak: case mWaveform: case mScope: case mVU: case mRecord: case mPhosphor: case mPulse: return ecg;
        case mSpectrum: case mSpectrogram: case mTonal: case mEnergy: case mTerrain: case mDna: return resp;
        case mStereo: case mStereoBands: case mMonoPhase: case mTranslate: case mGalaxy: case mStereoWidth: return spo2;
        case mKey: case mDynamics: case mBassTuner: case mGroove: return press;
        case mBits: case mClash: return alert;
        case mBeatGrid: case mMud: return resp;
        case mMasking: return alert;
        case mEmpty: return dim;
        case mPeakTerrain: case mPeakEvents: case mPeakBands: case mHeadroom: return alert;
        case mStereoSpectro: case mTails: return spo2;
        case mPitch: case mChords: return press;
        default: return pulse;
    }
}
int modGroup (int t) { return t == mStereoWidth ? 1 : t > mEmpty ? 6 : t == mMasking ? 4 : t < mDynamics ? 0 : t < mTranslate ? 1 : t < mTerrain ? 2 : t <= mDna ? 3 : t <= mTails ? 4 : t <= mChords ? 5 : 3; }
const char* groupName (int g) { const char* n[] = { "METERS", "MASTERING PRO", "VITALS ORIGINALS", "LAB (EXPERIMENTAL)", "MIXING", "MUSIC", "PEAKMAP (HEADROOM)" }; return n[juce::jlimit (0, 6, g)]; }
void addModuleMenu (juce::PopupMenu& m, int firstId, std::function<bool (int)> ticked)
{
    for (int g : { 0, 1, 6, 4, 5, 2, 3 })
    {
        juce::PopupMenu sub;
        for (int t = 0; t < mCount; ++t) if (modGroup (t) == g && t != mKickShape && t != mEmpty) sub.addItem (firstId + t, juce::String (juce::CharPointer_UTF8 (modName (t))), true, ticked (t));
        m.addSubMenu (groupName (g), sub);
    }
}

using namespace ui;

//============================================================================== base
ModuleView::ModuleView (int t, ModCtx& c, int s) : ctx (c), kind (t), slot (s) { ctx.engine.addView (this, 2); setRepaintsOnMouseActivity (false); }
ModuleView::~ModuleView() { ctx.engine.removeView (this); }

void ModuleView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (framed)
    {
        g.setColour (panel); g.fillRoundedRectangle (r.reduced (0.5f), 12);
        g.setColour (grid); g.drawRoundedRectangle (r.reduced (0.5f), 12, 1);
        r = r.reduced (14, 10);
        auto top = r.removeFromTop (18);
        g.setFont (F().title (12.5f, 0.16f)); g.setColour (modColour (kind));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f ")) + juce::String (juce::CharPointer_UTF8 (modName (kind))), top, juce::Justification::centredLeft);
        label (g, info(), top, dim, 10.5f, juce::Justification::centredRight);
        r.removeFromTop (8);
    }
    else
    {
        r = r.reduced (10, 6);
        auto top = r.removeFromTop (13);
        g.setFont (F().title (10.0f, 0.16f)); g.setColour (modColour (kind)); g.drawText (juce::String (juce::CharPointer_UTF8 (modName (kind))), top, juce::Justification::centredLeft);
        r.removeFromTop (3);
    }
    draw (g, r);
}

void ModuleView::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return;
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (juce::CharPointer_UTF8 (modName (kind))));
    options (m);
    m.addSeparator();
    juce::PopupMenu sw;
    addModuleMenu (sw, 900, [this] (int t) { return t == kind; });
    if (ctx.swap) m.addSubMenu ("Change to", sw);
    if (ctx.removeFromStrip) m.addItem (990, "Remove from the strip");
    juce::Component::SafePointer<ModuleView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r >= 900 && r < 900 + mCount) { if (safe->ctx.swap) { auto f = safe->ctx.swap; const int s = safe->slot; f (s, r - 900); } return; }
        if (r == 990) { if (safe->ctx.removeFromStrip) { auto f = safe->ctx.removeFromStrip; f(); } return; }
        safe->option (r);
    });
}

//============================================================================== LOUDNESS
namespace
{
struct Target { const char* name; float lufs, tp; };
const Target kTargets[] = { { "SPOTIFY", -14, -1 }, { "APPLE MUSIC", -16, -1 }, { "YOUTUBE", -14, -1 }, { "TIKTOK", -14, -1 }, { "SOUNDCLOUD", -14, -1 }, { "CLUB", -8, -0.3f }, { "BROADCAST", -23, -1 } };

class LoudnessView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { const auto& t = kTargets[get ("target", 0)]; return juce::String ("TARGET ") + t.name + " " + num (t.lufs, 0); }
    void options (juce::PopupMenu& m) override
    {
        juce::PopupMenu t; for (int i = 0; i < 7; ++i) add (t, 10 + i, juce::String (kTargets[i].name) + "  " + num (kTargets[i].lufs, 0) + " LUFS", get ("target", 0) == i);
        m.addSubMenu ("Target", t);
        add (m, 1, "Reset the readings", false);
    }
    void option (int id) override
    {
        if (id >= 10 && id < 17) set ("target", id - 10);
        if (id == 1) { eng().meter().resetRequest = true; eng().stHist.clear(); }
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& m = eng().meter();
        const auto& t = kTargets[get ("target", 0)];
        if (compact())
        {
            bigNum (g, num (m.shortTerm.load()), a.removeFromTop (a.getHeight() * 0.62f), ecg, std::min (34.0f, a.getHeight() * 0.55f));
            label (g, juce::String (juce::CharPointer_UTF8 ("S  ·  I ")) + num (m.integrated.load()) + (eng().lab.plr > 0.05f ? juce::String (juce::CharPointer_UTF8 ("  ·  PLR ")) + num (eng().lab.plr) : juce::String()), a.removeFromTop (14));
            return;
        }
        const auto* rf = eng().ref();
        auto row = a.removeFromTop (64);
        auto big = row.removeFromLeft (150);
        label (g, "INTEGRATED", big.removeFromTop (14));
        if (rf != nullptr) label (g, "REF " + num (rf->integrated), big.withTrimmedTop (big.getHeight() - 12).translated (0, 6), refColour(), 10);
        bigNum (g, num (m.integrated.load()), big, ecg, 50);
        const juce::String names[] = { "MOMENTARY", "SHORT-TERM", rf != nullptr ? "LRA (REF " + num (rf->lra) + ")" : juce::String ("RANGE LRA"), "MAX M" };
        const juce::String vals[] = { num (m.momentary.load()), num (m.shortTerm.load()), num (m.lra.load()), num (m.maxMomentary.load()) };
        if (row.getWidth() / 4 >= 74)
        {
            const float cw = row.getWidth() / 4;
            for (int i = 0; i < 4; ++i) { auto c = row.removeFromLeft (cw).withTrimmedTop (16); label (g, names[i], c.removeFromTop (14)); bigNum (g, vals[i], c.withHeight (30), text, 20); }
        }
        else   // narrow: two rows of two
            for (int i = 0; i < 4; ++i)
            {
                auto c = juce::Rectangle<float> (row.getX() + (i % 2) * row.getWidth() / 2, row.getY() + (i / 2) * 32.0f, row.getWidth() / 2, 32.0f);
                label (g, names[i], c.removeFromTop (12), dim, 9.5f); bigNum (g, vals[i], c, text, 15);
            }
        a.removeFromTop (6);
        // punch, as FLATLINE shows it: PLR (true peak max over integrated) and PSR (the peaks of the last 3 s over short-term)
        {
            auto& x = eng().lab;
            auto row2 = a.removeFromTop (34);
            auto meter = [&] (juce::Rectangle<float> r, const juce::String& name, float v, float lo, float hi, float full, const char* unit = " dB", float refV = -1)
            {
                const bool has = v > 0.05f;
                const juce::Colour col = ! has ? dim : v < lo ? alert : v < hi ? resp : ecg;
                auto top = r.removeFromTop (16);
                label (g, name, top, dim, 10.0f);
                g.setFont (F().num (13.0f)); g.setColour (col); g.drawText (has ? num (v, *unit == '%' ? 0 : 1) + unit : juce::String ("--"), top, juce::Justification::centredRight, false);
                auto bar = r.removeFromTop (8).withTrimmedTop (2);
                g.setColour (vtc::well); g.fillRoundedRectangle (bar, 3);
                for (float z : { lo, hi }) { g.setColour (grid); g.fillRect (bar.getX() + bar.getWidth() * z / full, bar.getY() - 1, 1.0f, bar.getHeight() + 2); }
                if (has) { g.setColour (col); g.fillRoundedRectangle (bar.withWidth (std::max (3.0f, bar.getWidth() * juce::jmin (1.0f, v / full))), 3); }
                if (refV > 0) { const float rx = bar.getX() + bar.getWidth() * juce::jmin (1.0f, refV / full); g.setColour (refColour()); g.fillRect (rx - 1, bar.getY() - 3, 2.0f, bar.getHeight() + 6); }   // the reference
            };
            const float third = (row2.getWidth() - 32) / 3;
            meter (row2.removeFromLeft (third), rf != nullptr ? (third > 190 ? "PLR (REF " + num (rf->plr) + ")" : juce::String ("PLR")) : juce::String (third > 150 ? "PUNCH LEFT (PLR)" : "PLR"), x.plr, 8.0f, 11.0f, 20.0f, " dB", rf != nullptr ? rf->plr : -1.0f);
            row2.removeFromLeft (16);
            meter (row2.removeFromLeft (third), rf != nullptr ? (third > 190 ? "PSR (REF " + num (rf->psr) + ")" : juce::String ("PSR")) : juce::String (third > 150 ? "PUNCH NOW (PSR)" : "PSR"), x.psr, 6.0f, 8.0f, 16.0f, " dB", rf != nullptr ? rf->psr : -1.0f);
            row2.removeFromLeft (16);
            meter (row2, "CLEAN (EST.)", x.clean, 60.0f, 85.0f, 100.0f, "%");
            a.removeFromTop (6);
        }
        // what the platform will do
        auto line = a.removeFromBottom (16);
        const float integ = m.integrated.load();
        if (integ > -100)
        {
            const float d = t.lufs - integ;
            label (g, juce::String (t.name) + (d < -0.05f ? " TURNS IT DOWN " + num (d) + " dB" : d > 0.05f ? " LEAVES IT (" + num (d) + " dB UNDER)" : " LEAVES IT AS IT IS"), line, d < -0.05f ? resp : dim);
        }
        else label (g, "PLAY YOUR TRACK TO MEASURE", line);
        a.removeFromBottom (4);
        // short-term history with the target
        well (g, a);
        const auto& h = eng().stHist;
        auto gr = a.reduced (6, 4);
        auto Y = [&] (float v) { return gr.getY() + gr.getHeight() * juce::jlimit (0.0f, 1.0f, (-4.0f - v) / 32.0f); };
        g.setColour (ecg.withAlpha (0.55f)); { const float y = Y (t.lufs); for (float x = gr.getX(); x < gr.getRight(); x += 8) g.drawLine (x, y, std::min (x + 4, gr.getRight()), y, 1.0f); }
        label (g, juce::String (t.name) + " " + num (t.lufs, 0), gr.withHeight (14).withY (Y (t.lufs) - 15), ecg.withAlpha (0.8f), 10, juce::Justification::centredRight);
        if (rf != nullptr && rf->integrated > -70)
        {
            juce::Path rl; rl.startNewSubPath (gr.getX(), Y (rf->integrated)); rl.lineTo (gr.getRight(), Y (rf->integrated)); dashed (g, rl, refColour().withAlpha (0.8f), 1.2f);
            label (g, "REF " + num (rf->integrated), gr.withHeight (14).withY (Y (rf->integrated) + 1).withTrimmedRight (90), refColour(), 10, juce::Justification::centredRight);
        }
        if (h.size() > 2)
        {
            // green at or under the target, amber over it, red where the true peak went over 0 dBTP
            const auto& tpH = eng().tpHist; const float ceil = 0.0f;   // red: real overs (true peak over 0 dBTP clips on playback and in encoding)
            const size_t n = std::min (h.size(), (size_t) 1800);   // the last 3 minutes
            auto stateAt = [&] (size_t i)
            {
                const size_t k = h.size() - n + i;
                const bool over = k < tpH.size() && (tpH[k] > ceil || (k > 0 && tpH[k - 1] > ceil) || (k + 1 < tpH.size() && tpH[k + 1] > ceil));   // red shows at least 3 points
                return over ? 2 : h[k] > t.lufs ? 1 : 0;
            };
            const juce::Colour cols[3] = { ecg, resp, alert };
            juce::Path p[3]; bool started[3] = { false, false, false };
            float px = 0, py = 0; int ps = -1;
            for (size_t i = 0; i < n; ++i)
            {
                const float v = h[h.size() - n + i];
                if (v < -70) { for (auto& s : started) s = false; ps = -1; continue; }
                const float x = gr.getX() + gr.getWidth() * (float) i / (float) (std::max<size_t> (n, 600) - 1), y = Y (v);
                const int s = stateAt (i);
                if (! started[s]) { p[s].startNewSubPath (ps >= 0 ? px : x, ps >= 0 ? py : y); started[s] = true; }   // joined to the previous point
                p[s].lineTo (x, y);
                for (int o = 0; o < 3; ++o) if (o != s) started[o] = false;
                px = x; py = y; ps = s;
            }
            for (int s = 0; s < 3; ++s) { g.setColour (cols[s]); g.strokePath (p[s], juce::PathStrokeType (s == 2 ? 2.2f : 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
        }
        {
            auto leg = gr.removeFromBottom (12);
            if (leg.getWidth() > 420) label (g, "SHORT-TERM, LAST 3 MIN", leg, faint, 9.5f);
            const juce::String items[3] = { "UNDER " + juce::String (t.name), "OVER IT", "TRUE PEAK > 0" };
            const juce::Colour cols[3] = { ecg, resp, alert };
            float x = leg.getRight();
            for (int i = 2; i >= 0; --i)
            {
                const float w = juce::GlyphArrangement::getStringWidth (F().body (9.5f), items[i]) + 18;
                x -= w; g.setColour (cols[i]); g.fillRoundedRectangle (juce::Rectangle<float> (x, leg.getCentreY() - 1, 8, 2.5f), 1);
                label (g, items[i], juce::Rectangle<float> (x + 11, leg.getY(), w - 11, leg.getHeight()), faint, 9.5f);
            }
        }
    }
};

//============================================================================== TRUE PEAK
class TruePeakView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return juce::String (juce::CharPointer_UTF8 ("4x OVERSAMPLED · CEILING ")) + num (eng().meter().ceiling.load()); }
    void options (juce::PopupMenu& m) override
    {
        juce::PopupMenu c; const float cs[] = { -0.1f, -0.3f, -0.5f, -1.0f, -2.0f };
        for (int i = 0; i < 5; ++i) add (c, 10 + i, num (cs[i]) + " dBTP", std::abs (eng().meter().ceiling.load() - cs[i]) < 0.01f);
        m.addSubMenu ("Ceiling", c); add (m, 1, "Reset the peaks", false);
    }
    void option (int id) override
    {
        const float cs[] = { -0.1f, -0.3f, -0.5f, -1.0f, -2.0f };
        if (id >= 10 && id < 15) eng().meter().ceiling = cs[id - 10];
        if (id == 1) eng().meter().resetRequest = true;
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& m = eng().meter();
        const float ceil = m.ceiling.load(), tp = m.truePeak.load();
        if (compact())
        {
            bigNum (g, num (tp), a.removeFromTop (a.getHeight() * 0.62f), tp > ceil ? alert : text, std::min (28.0f, a.getHeight() * 0.5f));
            label (g, juce::String (juce::CharPointer_UTF8 ("dBTP  ·  ")) + juce::String (m.overs.load()) + " OVERS", a.removeFromTop (14), m.overs.load() > 0 ? alert : dim);
            return;
        }
        auto bars = a.removeFromLeft (60);
        auto Y = [&] (float db) { return bars.getBottom() - bars.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 40.0f) / 43.0f); };
        const float v[2] = { m.tpNowL.load(), m.tpNowR.load() }, mx[2] = { m.truePeakL.load(), m.truePeakR.load() };
        for (int c = 0; c < 2; ++c)
        {
            auto b = juce::Rectangle<float> (bars.getX() + c * 28, bars.getY(), 22, bars.getHeight());
            well (g, b);
            const float y = Y (v[c]);
            juce::ColourGradient gr (ecg, 0, b.getBottom(), alert, 0, Y (3), false); gr.addColour (0.78, ecg); gr.addColour (0.9, resp);
            g.setGradientFill (gr); g.fillRoundedRectangle (b.withTop (y).reduced (2, 2), 3);
            g.setColour (text); g.fillRect (b.getX() + 2, Y (mx[c]) - 1, b.getWidth() - 4, 2.0f);
        }
        g.setColour (alert.withAlpha (0.8f)); g.fillRect (bars.getX(), Y (ceil), 50.0f, 1.0f);
        a.removeFromLeft (14);
        auto cell = [&] (const juce::String& n, const juce::String& val, juce::Colour c, float h) { auto r = a.removeFromTop (h + 18); label (g, n, r.removeFromTop (14)); bigNum (g, val, r, c, h); };
        cell ("MAX  L / R", num (mx[0]) + " / " + num (mx[1]), tp > ceil ? alert : text, 22);
        cell ("SAMPLE PEAK", num (m.samplePeak.load()) + " dBFS", text, 16);
        cell ("OVERS  >" + num (ceil), juce::String (m.overs.load()), m.overs.load() > 0 ? alert : ecg, 18);
        cell ("CLIPPED SAMPLES", juce::String (m.clips.load()), m.clips.load() > 0 ? alert : ecg, 18);
        if (const auto* rf = eng().ref()) label (g, "REF  " + num (rf->truePeak) + " dBTP", a.removeFromTop (16), refColour(), 10.5f);
    }
};

//============================================================================== SPECTRUM
class SpectrumView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override
    {
        static const char* res[] = { "1/48", "1/12", "1/6", "1/3" };
        static const char* sh[] = { "MID + SIDE", "MID", "MID + SIDE", "L + R", "M S L R" };
        return juce::String (sh[get ("show", 0)]) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + res[get ("res", 1)] + " OCT" + (get ("tilt", 1) ? juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 4.5 dB/OCT")) : juce::String());
    }
    void options (juce::PopupMenu& m) override
    {
        juce::PopupMenu w; const char* ws[] = { "Mid and side (left and right too, when they differ)", "Mid only", "Mid and side", "Left and right", "All four" };
        for (int i = 0; i < 5; ++i) add (w, 30 + i, ws[i], get ("show", 0) == i);
        m.addSubMenu ("Show", w);
        juce::PopupMenu r; const char* rs[] = { "Full detail (1/48 octave)", "1/12 octave", "1/6 octave", "1/3 octave" };
        for (int i = 0; i < 4; ++i) add (r, 10 + i, rs[i], get ("res", 1) == i);
        m.addSubMenu ("Resolution", r);
        juce::PopupMenu s; const char* ss[] = { "Fast (0.1 s)", "Medium (0.3 s)", "Slow (1 s)", "Very slow (3 s)" };
        for (int i = 0; i < 4; ++i) add (s, 20 + i, ss[i], get ("speed", 1) == i);
        m.addSubMenu ("Averaging", s);
        juce::PopupMenu h; const char* hs[] = { "Off", "Mid", "Side", "Mid and side" };
        for (int i = 0; i < 4; ++i) add (h, 40 + i, hs[i], get ("heat", 1) == i);
        h.addSeparator();

        const char* hl[] = { "Short memory (0.5 s)", "Medium memory (1.5 s)", "Long memory (4 s)" };
        for (int i = 0; i < 3; ++i) add (h, 50 + i, hl[i], get ("heatlen", 1) == i);
        m.addSubMenu ("Heat (where the spectrum spends its time)", h);
        juce::PopupMenu cm;
        for (int i = 0; i < 5; ++i) add (cm, 70 + i, tintName (i), get ("colours", 0) == 0 && get ("tint", 0) == i);
        cm.addSeparator();
        add (cm, 61, "Classic (amber and cyan, heat colours)", get ("colours", 0) == 1); add (cm, 62, "By frequency (warm lows, cool highs)", get ("colours", 0) == 2);
        m.addSubMenu ("Colours", cm);
        add (m, 1, "Tilt 4.5 dB per octave (a balanced mix looks flat)", get ("tilt", 1) == 1);
        add (m, 2, "Peak hold", get ("hold", 1) == 1);
    }
    void option (int id) override
    {
        if (id >= 10 && id < 14) set ("res", id - 10);
        if (id >= 20 && id < 24) set ("speed", id - 20);
        if (id >= 30 && id < 35) set ("show", id - 30);
        if (id >= 40 && id < 44) set ("heat", id - 40);
        if (id >= 50 && id < 53) set ("heatlen", id - 50);
        if (id >= 61 && id < 63) set ("colours", id - 60);
        if (id >= 70 && id < 75) { set ("colours", 0); set ("tint", id - 70); }
        if (id == 1) set ("tilt", 1 - get ("tilt", 1));
        if (id == 2) set ("hold", 1 - get ("hold", 1));
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng();
        const float sp[] = { 0.1f, 0.3f, 1.0f, 3.0f }; e.specSmooth = sp[get ("speed", 1)];
        const bool tilt = get ("tilt", 1) == 1;
        const int rw[] = { 0, 4, 8, 17 }; const int half = rw[get ("res", 1)];
        const int show = get ("show", 0);
        const bool differ = e.lrDiffer > 1.5f;   // left and right differ by more than 1.5 dB on average (per 1/3 octave)
        const bool showMid = show != 3, showSide = show == 0 || show == 2 || show == 4, showLR = show == 3 || show == 4 || (show == 0 && differ);
        if (! compact()) well (g, a);
        auto gr = compact() ? a : a.reduced (4, 4).withTrimmedBottom (12).withTrimmedRight (26);
        const double f0 = 20, f1 = 20000;
        auto X = [&] (double f) { return gr.getX() + gr.getWidth() * (float) (std::log (f / f0) / std::log (f1 / f0)); };
        const float top = tilt ? 0.0f : -10.0f, range = 84.0f;
        yTop = top; yRange = range;
        auto Y = [&] (float db) { return gr.getY() + gr.getHeight() * juce::jlimit (0.0f, 1.0f, (top - db) / range); };
        if (! compact())
        {
            // the bands, faintly, and the grid
            const double bands[] = { 20, 60, 250, 500, 2000, 6000, 20000 }; const char* bn[] = { "SUB", "BASS", "LOW MID", "MID", "PRESENCE", "AIR" };
            for (int b = 0; b < 6; ++b)
            {
                if (b % 2 == 1) { g.setColour (juce::Colours::white.withAlpha (0.012f)); g.fillRect (juce::Rectangle<float> (X (bands[b]), gr.getY(), X (bands[b + 1]) - X (bands[b]), gr.getHeight())); }
                label (g, bn[b], juce::Rectangle<float> (X (bands[b]), gr.getBottom() - 14, X (bands[b + 1]) - X (bands[b]), 12), juce::Colour (0xff2c3944), 8.5f, juce::Justification::centred);
            }
            for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            {
                g.setColour (grid2); g.fillRect (X (f), gr.getY(), 1.0f, gr.getHeight());
                label (g, f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), { X (f) - 14, gr.getBottom() + 1, 28, 11 }, faint, 9.5f, juce::Justification::centred);
            }
            for (float d = top - 12; d > top - range; d -= 12)
            {
                g.setColour (grid2); g.fillRect (gr.getX(), Y (d), gr.getWidth(), 1.0f);
                label (g, juce::String ((int) d), { gr.getRight() + 2, Y (d) - 6, 24, 12 }, faint, 9.0f, juce::Justification::centredLeft);
            }
        }
        auto value = [&] (const std::array<float, Engine::kRows>& v, int r)
        {
            double acc = 0; int n = 0;
            for (int k = std::max (0, r - half); k <= std::min (Engine::kRows - 1, r + half); ++k) { acc += std::pow (10.0, v[(size_t) k] / 10.0); ++n; }
            const double f = Engine::rowHz (r);
            return (float) (10.0 * std::log10 (acc / n + 1e-14) + (tilt ? 4.5 * std::log2 (f / 1000.0) : 0.0));
        };
        const int r0 = (int) Engine::hzRow (f0), r1 = (int) Engine::hzRow (f1);
        const int step = std::max (1, (int) ((r1 - r0) / (gr.getWidth() * 1.5f)));
        auto curve = [&] (const std::array<float, Engine::kRows>& v, juce::Path* fill)
        {
            juce::Path p;
            for (int r = r0; r <= r1; r += step)
            {
                const float x = X (Engine::rowHz (r)), y = Y (value (v, r));
                if (r == r0) { p.startNewSubPath (x, y); if (fill) { fill->startNewSubPath (x, gr.getBottom()); fill->lineTo (x, y); } }
                else { p.lineTo (x, y); if (fill) fill->lineTo (x, y); }
            }
            if (fill) { fill->lineTo (gr.getRight(), gr.getBottom()); fill->closeSubPath(); }
            return p;
        };
        const int cmode = get ("colours", 0);
        juce::Colour cMid = resp, cSide = spo2, cL = press, cR = pulse;
        if (cmode == 0)   // one VITALS colour: the mid in it, the side in its cooler shade, left and right in light neutrals
        {
            const auto base = tintChoice (get ("tint", 0)); const auto& tl = tintLut (base);
            juce::ignoreUnused (tl); cMid = base; cSide = coolShade (base, 75.0f);
            cL = juce::Colour (0xffc9d2ff); cR = juce::Colour (0xffffe3b0);
        }
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (gr.toNearestInt());
        auto stroke = [&] (const juce::Path& p, juce::Colour c, float w, bool glow)
        {
            if (glow) { g.setColour (c.withAlpha (0.18f)); g.strokePath (p, juce::PathStrokeType (w * 3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        // side under the mid: a soft cyan floor
        if (showSide)
        {
            juce::Path f; const auto p = curve (e.spec4[1], &f);
            g.setGradientFill (juce::ColourGradient (cSide.withAlpha (0.20f), 0, gr.getY(), cSide.withAlpha (0.02f), 0, gr.getBottom(), false)); g.fillPath (f);
            stroke (p, cSide.withAlpha (0.9f), compact() ? 1.0f : 1.3f, false);
        }
        {
            const int hm = get ("heat", 1);
            juce::Path under; curve (e.spec4[hm == 2 ? 1 : 0], &under);
            juce::Graphics::ScopedSaveState hs (g); g.reduceClipRegion (under);   // the heat stays under its line
            drawHeat (g, gr, X, Y, value, f0, f1);
        }
        if (showMid)
        {
            juce::Path f; const auto p = curve (e.spec4[0], &f);
            const bool heatOn = get ("heat", 1) == 1 || get ("heat", 1) == 3;
            g.setGradientFill (juce::ColourGradient (cMid.withAlpha (heatOn ? 0.08f : 0.30f), 0, gr.getY(), cMid.withAlpha (0.0f), 0, gr.getBottom(), false)); g.fillPath (f);
            if (get ("hold", 1) && ! compact())
            {
                const auto h = curve (e.spec4Peak, nullptr);
                g.setColour (text.withAlpha (0.30f)); g.strokePath (h, juce::PathStrokeType (1.0f));
            }
            stroke (p, cMid, compact() ? 1.4f : 1.8f, ! compact());
        }
        if (showLR)
        {
            stroke (curve (e.spec4[2], nullptr), cL.withAlpha (0.9f), compact() ? 1.0f : 1.2f, false);
            stroke (curve (e.spec4[3], nullptr), cR.withAlpha (0.9f), compact() ? 1.0f : 1.2f, false);
        }
        const auto* rf = e.ref();
        float refShift = 0;
        if (rf != nullptr)
        {
            // matched in loudness: the shape is what's compared
            const float mine = e.meter().integrated.load() > -70 ? e.meter().integrated.load() : e.meter().shortTerm.load();
            refShift = (mine > -70 && rf->integrated > -70) ? mine - rf->integrated : 0.0f;
            std::array<float, Engine::kRows> rm {}, rs {};
            for (int r = 0; r < Engine::kRows; ++r) { rm[(size_t) r] = rf->specMid[(size_t) r] + refShift; rs[(size_t) r] = rf->specSide[(size_t) r] + refShift; }
            dashed (g, curve (rm, nullptr), refColour(), compact() ? 1.1f : 1.5f);
            if (showSide && ! compact()) dashed (g, curve (rs, nullptr), refColour().withAlpha (0.45f), 1.0f);
        }
        if (compact()) return;
        // the legend: what is drawn, and how the channels relate
        {
            juce::StringArray names; juce::Array<juce::Colour> cols;
            if (showMid) { names.add ("MID"); cols.add (cMid); }
            if (showSide) { names.add ("SIDE"); cols.add (cSide); }
            if (showLR) { names.add ("L"); cols.add (cL); names.add ("R"); cols.add (cR); }
            if (rf != nullptr) { names.add ("REF"); cols.add (refColour()); }
            const juce::String note = juce::String (juce::CharPointer_UTF8 ("SIDE ")) + num (e.sideUnderMid) + " dB" + (show == 0 && differ ? juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  L/R DIFFER ")) + num (e.lrDiffer) + " dB" : juce::String());
            float x = gr.getRight() - 8;
            auto box = juce::Rectangle<float> (0, gr.getY() + 6, 0, 22);
            const juce::Font f = F().body (10.5f);
            float w = juce::GlyphArrangement::getStringWidth (f, note) + 18;
            for (auto& n : names) w += juce::GlyphArrangement::getStringWidth (f, n) + 22;
            box = box.withX (x - w).withWidth (w);
            if (box.getX() < gr.getX() + 226) box = box.withX (std::max (gr.getX() + 8, x - w)).withY (box.getY() + 28);   // under the peak box
            g.setColour (voidc.withAlpha (0.8f)); g.fillRoundedRectangle (box, 6); g.setColour (grid); g.drawRoundedRectangle (box, 6, 1);
            float cx = box.getX() + 9;
            for (int i = 0; i < names.size(); ++i)
            {
                g.setColour (cols[i]); g.fillRoundedRectangle (juce::Rectangle<float> (cx, box.getCentreY() - 1.5f, 9, 3), 1.5f);
                cx += 13; g.setFont (f); g.setColour (text); g.drawText (names[i], juce::Rectangle<float> (cx, box.getY(), 60, box.getHeight()), juce::Justification::centredLeft); cx += juce::GlyphArrangement::getStringWidth (f, names[i]) + 9;
            }
            g.setColour (dim); g.drawText (note, juce::Rectangle<float> (cx + 2, box.getY(), box.getRight() - cx, box.getHeight()), juce::Justification::centredLeft);
        }
        // the loudest peak of the mid, as a note
        const auto p = e.peak;
        if (p.hz > 0)
        {
            int cents = 0; const auto nt = noteText (p.hz, &cents);
            auto box = juce::Rectangle<float> (gr.getX() + 8, gr.getY() + 6, 210, 22);
            g.setColour (voidc.withAlpha (0.8f)); g.fillRoundedRectangle (box, 6); g.setColour (grid); g.drawRoundedRectangle (box, 6, 1);
            g.setFont (F().body (11.5f)); g.setColour (resp); g.drawText ("PEAK", box.withTrimmedLeft (8), juce::Justification::centredLeft);
            g.setColour (text); g.drawText (hzText (p.hz) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + nt + " " + (cents >= 0 ? "+" : "") + juce::String (cents) + juce::String (juce::CharPointer_UTF8 ("\xc2\xa2")), box.withTrimmedLeft (46), juce::Justification::centredLeft);
            const float px = X (p.hz), py = Y (value (e.spec4[0], (int) Engine::hzRow (p.hz)));
            g.setColour (text); g.fillEllipse (px - 3, py - 3, 6, 6);
        }
        // the mouse: frequency, note and each channel's level
        if (gr.contains (mouse))
        {
            const double f = f0 * std::pow (f1 / f0, (mouse.x - gr.getX()) / gr.getWidth());
            const int r = (int) Engine::hzRow (f);
            g.setColour (text.withAlpha (0.4f)); g.fillRect (mouse.x, gr.getY(), 1.0f, gr.getHeight());
            int cents = 0; const auto nt = noteText (f, &cents);
            juce::String t = hzText (f) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + nt + " " + (cents >= 0 ? "+" : "") + juce::String (cents) + juce::String (juce::CharPointer_UTF8 ("\xc2\xa2"));
            if (showMid) t << "  M " << num (value (e.spec4[0], r));
            if (showSide) t << "  S " << num (value (e.spec4[1], r));
            if (showLR) t << "  L " << num (value (e.spec4[2], r)) << "  R " << num (value (e.spec4[3], r));
            const float w = juce::GlyphArrangement::getStringWidth (F().body (11.0f), t) + 18;
            auto box = juce::Rectangle<float> (juce::jlimit (gr.getX(), gr.getRight() - w, mouse.x + 8), gr.getY() + 34, w, 22);
            g.setColour (voidc.withAlpha (0.85f)); g.fillRoundedRectangle (box, 6);
            label (g, t, box.reduced (8, 0), text, 11);
        }
    }

    // HEAT: a fading 2D histogram of where the (un-averaged) curve has been, in the spectrogram's colours
    template <typename XF, typename YF, typename VF>
    void drawHeat (juce::Graphics& g, juce::Rectangle<float> gr, XF&&, YF&&, VF&& value, double f0, double f1)
    {
        const int mode = get ("heat", 1);
        if (mode == 0) { hgrid.clear(); return; }
        const int cw = std::max (8, (int) (gr.getWidth() / 2)), ch = std::max (8, (int) (gr.getHeight() / 2));
        if (cw != hw || ch != hh)
        {
            hw = cw; hh = ch; hgrid.assign ((size_t) (hw * hh), 0.0f); img = juce::Image (juce::Image::ARGB, hw, hh, true, juce::SoftwareImageType()); lastT = 0;
            colCol.resize ((size_t) hw); for (int i = 0; i < hw; ++i) colCol[(size_t) i] = freqColour (f0 * std::pow (f1 / f0, (i + 0.5) / hw));
        }
        if (hgrid.empty()) hgrid.assign ((size_t) (hw * hh), 0.0f);
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0, dt = lastT > 0 ? juce::jlimit (0.0, 0.25, now - lastT) : 1.0 / 60.0; lastT = now;
        const double lens[] = { 0.5, 1.5, 4.0 }; const float k = (float) std::exp (-dt / lens[get ("heatlen", 1)]);
        const float hgain = (float) (0.45 / lens[get ("heatlen", 1)]);   // the same brightness whatever the memory
        for (auto& v : hgrid) v *= k;
        auto& e = eng();
        const float w = (float) (dt * 60.0);
        // the newest column, once per new column (not per paint)
        if (e.sgWritten != lastCol)
        {
            lastCol = e.sgWritten;
            for (int s = 0; s < 2; ++s)
            {
                if (! ((s == 0 && (mode == 1 || mode == 3)) || (s == 1 && (mode == 2 || mode == 3)))) continue;
                for (int i = 0; i < hw; ++i)
                {
                    const double f = f0 * std::pow (f1 / f0, (i + 0.5) / hw);
                    const float y = juce::jlimit (0.0f, 1.0f, (yTop - value (e.spec4Now[(size_t) s], (int) Engine::hzRow (f))) / yRange) * (hh - 1);
                    const int j = (int) y; const float fr = y - j;
                    hgrid[(size_t) (j * hw + i)] += (1.0f - fr) * w; if (j + 1 < hh) hgrid[(size_t) ((j + 1) * hw + i)] += fr * w;
                    // under the curve, fading with depth: the area glows where the curve keeps returning
                    const float depth = hh * 0.22f;
                    for (int jj = j + 1; jj < hh; ++jj) hgrid[(size_t) (jj * hw + i)] += w * 0.05f * std::exp (-(jj - y) / depth);
                }
            }
        }
        // to colours: soft saturation, the chosen VITALS colour, premultiplied
        const int cmode = get ("colours", 0);
        const auto& tl = cmode == 1 ? ui::heat() : tintLut (tintChoice (get ("tint", 0)));
        {
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            for (int j = 0; j < hh; ++j)
                for (int i = 0; i < hw; ++i)
                {
                    const float v = 1.0f - std::exp (-hgrid[(size_t) (j * hw + i)] * hgain);
                    auto* p = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (i, j));
                    if (v < 0.004f) { *p = juce::PixelARGB (0, 0, 0, 0); continue; }
                    const float lv = 0.30f + 0.70f * v;
                    const auto c = cmode == 2 ? levelInColour (colCol[(size_t) i], lv) : tl[(size_t) juce::jlimit (0, 255, (int) (lv * 255.0f))];   // cooler where the curve rarely is
                    const int al = (int) (std::min (1.0f, v * 1.6f) * 235);
                    *p = juce::PixelARGB ((juce::uint8) al, (juce::uint8) (c.getRed() * al / 255), (juce::uint8) (c.getGreen() * al / 255), (juce::uint8) (c.getBlue() * al / 255));
                }
        }
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (img, gr, juce::RectanglePlacement::stretchToFit);
    }
    std::vector<float> hgrid; std::vector<juce::Colour> colCol; juce::Image img; int hw = 0, hh = 0; double lastT = 0; juce::int64 lastCol = -1; float yTop = 0, yRange = 84;
};

//============================================================================== SPECTROGRAM
class SpectrogramView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override
    {
        static const char* sc[] = { "LOG", "MEL", "LINEAR" }; static const char* ch[] = { "MID", "SIDE", "LEFT", "RIGHT" };
        return juce::String (sc[get ("scale", 0)]) + " · " + juce::String (1 << (12 + get ("fft", 2))) + " · " + ch[get ("chan", 0)];
    }
    void options (juce::PopupMenu& m) override
    {
        juce::PopupMenu s; const char* sc[] = { "Logarithmic", "Mel", "Linear" }; for (int i = 0; i < 3; ++i) add (s, 10 + i, sc[i], get ("scale", 0) == i);
        m.addSubMenu ("Scale", s);
        juce::PopupMenu f; for (int i = 0; i < 4; ++i) add (f, 20 + i, juce::String (1 << (12 + i)) + (i == 2 ? " (default)" : ""), get ("fft", 2) == i);
        m.addSubMenu ("FFT size (low end detail)", f);
        juce::PopupMenu sp; const char* ss[] = { "Slow", "Normal", "Fast" }; for (int i = 0; i < 3; ++i) add (sp, 30 + i, ss[i], get ("speed", 1) == i);
        m.addSubMenu ("Speed", sp);
        juce::PopupMenu fl; const char* fs[] = { "-102 dB (quiet detail)", "-84 dB (default)", "-66 dB (only the loud)" }; for (int i = 0; i < 3; ++i) add (fl, 40 + i, fs[i], get ("floor", 1) == i);
        m.addSubMenu ("Floor", fl);
        juce::PopupMenu c; const char* cs[] = { "Mid", "Side", "Left", "Right" }; for (int i = 0; i < 4; ++i) add (c, 50 + i, cs[i], get ("chan", 0) == i);
        m.addSubMenu ("Channel", c);
        juce::PopupMenu cm;
        for (int i = 0; i < 5; ++i) add (cm, 70 + i, tintName (i), get ("colours", 0) == 0 && get ("tint", 0) == i);
        cm.addSeparator();
        add (cm, 61, "Classic heat", get ("colours", 0) == 1); add (cm, 62, "By frequency (warm lows, cool highs)", get ("colours", 0) == 2);
        m.addSubMenu ("Colours", cm);
        add (m, 4, "Sharp lines", get ("sharp", 1) == 1);
        add (m, 5, "Bass focus (the bass notes lifted and drawn sharper)", get ("bassfocus", 1) == 1);
        add (m, 1, "Tilt 3 dB per octave (highs as bright as lows)", get ("tilt", 1) == 1);
        add (m, 2, "Piano overlay", get ("piano", 0) == 1);
        add (m, 3, "Frequency lines", get ("lines", 1) == 1);
    }
    void option (int id) override
    {
        if (id >= 10 && id < 13) set ("scale", id - 10);
        if (id >= 20 && id < 24) set ("fft", id - 20);
        if (id >= 30 && id < 33) set ("speed", id - 30);
        if (id >= 40 && id < 43) set ("floor", id - 40);
        if (id >= 50 && id < 54) set ("chan", id - 50);
        if (id == 1) set ("tilt", 1 - get ("tilt", 1));
        if (id == 2) set ("piano", 1 - get ("piano", 0));
        if (id == 3) set ("lines", 1 - get ("lines", 1));
        if (id == 4) set ("sharp", 1 - get ("sharp", 1));
        if (id == 5) { set ("bassfocus", 1 - get ("bassfocus", 1)); dirty = true; }
        if (id >= 61 && id < 63) set ("colours", id - 60);
        if (id >= 70 && id < 75) { set ("colours", 0); set ("tint", id - 70); }
        dirty = true;
    }
    // pixel row -> frequency, for the chosen scale (t: 0 bottom .. 1 top)
    double freqAt (double t) const
    {
        const int sc = get ("scale", 0);
        if (sc == 1) { auto mel = [] (double f) { return 2595.0 * std::log10 (1.0 + f / 700.0); }; const double m = mel (20) + t * (mel (20000) - mel (20)); return 700.0 * (std::pow (10.0, m / 2595.0) - 1.0); }
        if (sc == 2) return 20.0 + t * (20000.0 - 20.0);
        return 20.0 * std::pow (1000.0, t);
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng();
        const double cps[] = { 50.0, 100.0, 170.0 };
        e.setSpectro (12 + get ("fft", 2), cps[get ("speed", 1)]);
        if (e.sgChannel != get ("chan", 0)) { e.sgChannel = get ("chan", 0); }
        const float sc = scale (g);
        const int pw = std::max (8, (int) std::lround (a.getWidth() * sc)), ph = std::max (8, (int) std::lround (a.getHeight() * sc));
        const int floorSel = get ("floor", 1), tilt = get ("tilt", 1), scaleSel = get ("scale", 0), colours = (get ("colours", 0) == 0 ? 10 + get ("tint", 0) : get ("colours", 0)) + (get ("sharp", 1) ? 0 : 100);
        sharp = get ("sharp", 1) == 1;
        if (img.getWidth() != pw || img.getHeight() != ph || dirty || floorSel != lastFloor || tilt != lastTilt || scaleSel != lastScale || colours != lastColours)
        {
            img = juce::Image (juce::Image::ARGB, pw, ph, true, juce::SoftwareImageType()); drawn = std::max<juce::int64> (0, e.sgWritten - pw);
            rowLo.resize ((size_t) ph); rowHi.resize ((size_t) ph); tiltDb.resize ((size_t) ph); bassW.resize ((size_t) ph); rowColour.resize ((size_t) ph); radPx.resize ((size_t) ph); lastColours = colours;
            for (int y = 0; y < ph; ++y)
            {
                const double t0 = 1.0 - (y + 1.0) / ph, t1 = 1.0 - (double) y / ph, fc = freqAt (0.5 * (t0 + t1));
                rowLo[(size_t) y] = (float) Engine::hzRow (freqAt (t0)); rowHi[(size_t) y] = (float) Engine::hzRow (freqAt (t1));
                tiltDb[(size_t) y] = tilt ? (float) (3.0 * std::log2 (fc / 1000.0)) : 0.0f;
                bassW[(size_t) y] = (float) juce::jlimit (0.0, 1.0, (400.0 - fc) / 200.0);   // 1 under 200 Hz, 0 over 400 Hz
                rowColour[(size_t) y] = freqColour (fc);
                // how wide a pure tone is drawn here (the window's main lobe, the long FFT below 400 Hz, the short one above 1.6 kHz), in pixels
                const double fsr = std::max (1.0, e.sampleRate()), nBig = (double) (1 << (e.fftOrder + (fsr > 70000.0 ? 1 : 0)));
                const double x = juce::jlimit (0.0, 1.0, std::log2 (fc / 400.0) / 2.0), lobeHz = 4.0 * fsr / nBig * (1.0 - x) + 16.0 * fsr / nBig * x;
                const double lobeRows = std::log2 (1.0 + lobeHz / std::max (10.0, fc)) * (Engine::kRows - 1) / std::log2 (1100.0);
                const double rowsPerPx = std::max (1e-3, (double) (rowHi[(size_t) y] - rowLo[(size_t) y]));
                radPx[(size_t) y] = juce::jlimit (2, 60, (int) std::lround (0.6 * lobeRows / rowsPerPx));
            }
            dirty = false; lastFloor = floorSel; lastTilt = tilt; lastScale = scaleSel;
            // draw what's kept
            for (juce::int64 c = drawn; c < e.sgWritten; ++c) writeColumn (c, pw, ph);
            drawn = e.sgWritten;
        }
        for (juce::int64 c = std::max (drawn, e.sgWritten - pw); c < e.sgWritten; ++c) writeColumn (c, pw, ph);
        drawn = e.sgWritten;
        // newest column at the right edge, moved on by how far the next column has come (smooth scrolling)
        const double frac = juce::jlimit (0.0, 1.0, (double) (e.now() - e.lastColAt) / (e.sampleRate() / e.colsPerSec));
        const int ix = (int) ((e.sgWritten - 1) % pw);
        {
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (a.toNearestInt());
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            const float x0 = a.getX() - (float) ((ix + 1 + frac) / sc);
            g.drawImageTransformed (img, juce::AffineTransform::scale (1.0f / sc).translated (x0, a.getY()));
            g.drawImageTransformed (img, juce::AffineTransform::scale (1.0f / sc).translated (x0 + pw / sc, a.getY()));
        }
        if (compact()) return;
        // frequency lines and labels, the piano's Cs
        auto yOf = [&] (double f)
        {
            double lo = 0, hi = 1; for (int i = 0; i < 40; ++i) { const double m = 0.5 * (lo + hi); (freqAt (m) < f ? lo : hi) = m; }
            return a.getBottom() - (float) (0.5 * (lo + hi)) * a.getHeight();
        };
        if (get ("lines", 1))
            for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            {
                const float y = yOf (f); g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRect (a.getX(), y, a.getWidth(), 1.0f);
                label (g, f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), { a.getX() + 4, y - 12, 40, 11 }, juce::Colours::white.withAlpha (0.55f), 9.5f);
            }
        if (get ("piano", 0))
        {
            auto keys = a.withWidth (16);
            for (int m = 24; m <= 108; ++m)
            {
                const double f = 440.0 * std::pow (2.0, (m - 69) / 12.0), fl = f * std::pow (2.0, -1.0 / 24), fh = f * std::pow (2.0, 1.0 / 24);
                const int pc = m % 12; const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
                const float y0 = yOf (fh), y1 = yOf (fl);
                g.setColour (black ? juce::Colour (0xcc10151b) : juce::Colour (0xccd8dee4)); g.fillRect (keys.getX(), y0, black ? 10.0f : 16.0f, std::max (1.0f, y1 - y0 - 0.5f));
                if (pc == 0) { label (g, "C" + juce::String (m / 12 - 1), { keys.getRight() + 2, (y0 + y1) / 2 - 6, 30, 12 }, juce::Colours::white.withAlpha (0.7f), 9.0f); g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (keys.getRight(), (y0 + y1) / 2, a.getWidth() - 16, 1.0f); }
            }
        }
        // the mouse: frequency, note and level there
        if (a.contains (mouse))
        {
            const double t = (a.getBottom() - mouse.y) / a.getHeight(), f = freqAt (t);
            const juce::int64 col = e.sgWritten - 1 - (juce::int64) ((a.getRight() - mouse.x) * sc);
            float db = -120;
            if (col >= 0 && col > e.sgWritten - Engine::kCols) db = e.sgCol (col)[(int) juce::jlimit (0.0, Engine::kRows - 1.0, Engine::hzRow (f))] / 2.0f - 127.5f;
            int cents = 0; const auto nt = noteText (f, &cents);
            g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillRect (a.getX(), mouse.y, a.getWidth(), 1.0f);
            auto box = juce::Rectangle<float> (juce::jlimit (a.getX(), a.getRight() - 200, mouse.x + 10), juce::jlimit (a.getY(), a.getBottom() - 22, mouse.y - 28), 200, 22);
            g.setColour (voidc.withAlpha (0.88f)); g.fillRoundedRectangle (box, 6);
            label (g, hzText (f) + " · " + nt + " " + (cents >= 0 ? "+" : "") + juce::String (cents) + juce::String (juce::CharPointer_UTF8 ("\xc2\xa2")) + " · " + num (db) + " dB", box.reduced (8, 0), text, 11);
        }
    }
private:
    void writeColumn (juce::int64 c, int pw, int ph)
    {
        if (c < eng().sgWritten - Engine::kCols) return;
        const auto* col = eng().sgCol (c);
        const float floorDb = floorSel(), top = -12.0f;
        const int cm = lastColours % 100;
        const auto& lut = cm >= 10 ? tintLut (tintChoice (cm - 10)) : heat();
        juce::Image::BitmapData bd (img, (int) (c % pw), 0, 1, ph, juce::Image::BitmapData::writeOnly);
        colDb.resize ((size_t) ph);
        for (int y = 0; y < ph; ++y)
        {
            const float lo = rowLo[(size_t) y], hi = rowHi[(size_t) y];
            float b;
            const int a0 = (int) std::ceil (lo), b0 = (int) std::floor (hi);
            if (b0 >= a0) { b = 0; for (int k = std::max (0, a0); k <= std::min (Engine::kRows - 1, b0); ++k) b = std::max (b, (float) col[k]); }
            else { const float cc = juce::jlimit (0.0f, (float) Engine::kRows - 1.001f, 0.5f * (lo + hi)); const int k = (int) cc; const float fr = cc - k; b = col[k] * (1 - fr) + col[k + 1] * fr; }
            colDb[(size_t) y] = b / 2.0f - 127.5f + tiltDb[(size_t) y];
        }
        // BASS FOCUS: the lows lifted so their loudest note reaches near the top (smoothed, so it doesn't pump), and their
        // slopes sunk deeper below: the bass notes read as clear lines rather than a glow
        const bool focus = get ("bassfocus", 1) == 1;
        if (focus)
        {
            float bm = -200; for (int y = 0; y < ph; ++y) if (bassW[(size_t) y] >= 1.0f) bm = std::max (bm, colDb[(size_t) y]);
            if (bm > floorDb + 6) bassLift += 0.08f * (juce::jlimit (0.0f, 20.0f, (top - 3.0f) - bm) - bassLift);
            for (int y = 0; y < ph; ++y) colDb[(size_t) y] += bassLift * bassW[(size_t) y];
        }
        // sharp lines: the spectrum is drawn darker, and each peak (the loudest point of its window lobe) as a thin bright line on it
        if (sharp)
        {
            outDb.assign ((size_t) ph, -200.0f);
            for (int y = 0; y < ph; ++y) outDb[(size_t) y] = colDb[(size_t) y] - 24.0f - (focus ? 12.0f * bassW[(size_t) y] : 0.0f);
            for (int y = 1; y < ph - 1; ++y)
            {
                const float v = colDb[(size_t) y];
                if (v < colDb[(size_t) y - 1] || v <= colDb[(size_t) y + 1]) continue;
                const int rad = std::max (2, radPx[(size_t) y] / 2); bool top = true;
                for (int k = std::max (0, y - rad); k <= std::min (ph - 1, y + rad) && top; ++k) if (colDb[(size_t) k] > v) top = false;
                if (! top) continue;
                outDb[(size_t) y] = v;
                outDb[(size_t) y - 1] = std::max (outDb[(size_t) y - 1], v - 6.0f); outDb[(size_t) y + 1] = std::max (outDb[(size_t) y + 1], v - 6.0f);
            }
        }
        for (int y = 0; y < ph; ++y)
        {
            const float db = sharp ? outDb[(size_t) y] : colDb[(size_t) y];
            const float t = std::pow (juce::jlimit (0.0f, 1.0f, (db - floorDb) / (top - floorDb)), cm >= 10 ? 1.25f : 1.6f);   // contrast: the noise stays dark
            *reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (0, y)) = cm == 2 ? levelInColour (rowColour[(size_t) y], t) : lut[(size_t) (t * 255.0f)];
        }
    }
    float floorSel() const { const float f[] = { -102.0f, -84.0f, -66.0f }; return f[get ("floor", 1)]; }
    juce::Image img; juce::int64 drawn = 0; bool dirty = true; int lastFloor = -1, lastTilt = -1, lastScale = -1, lastColours = -1;
    std::vector<float> rowLo, rowHi, tiltDb, bassW, colDb, outDb; std::vector<int> radPx; std::vector<juce::Colour> rowColour; bool sharp = true; float bassLift = 0;
};

//============================================================================== WAVEFORM
class WaveformView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override
    {
        const int s = get ("span", 2); static const char* ch[] = { "MID", "LEFT / RIGHT", "SIDE" };
        const bool bars = get ("bars", 1) && barsOk();
        return (bars ? juce::String (1 << s) + (s == 0 ? " BAR" : " BARS") : juce::String (1 << s) + " S") + " · " + ch[get ("chan", 0)] + (get ("colour", 0) == 0 ? " · MULTI-BAND" : "");
    }
    void options (juce::PopupMenu& m) override
    {
        juce::PopupMenu s; for (int i = 0; i < 5; ++i) add (s, 10 + i, juce::String (1 << i) + " seconds / " + juce::String (1 << i) + (i == 0 ? " bar" : " bars"), get ("span", 2) == i);
        m.addSubMenu ("Length", s);
        juce::PopupMenu c; const char* cs[] = { "Mid", "Left / right", "Side" }; for (int i = 0; i < 3; ++i) add (c, 20 + i, cs[i], get ("chan", 0) == i);
        m.addSubMenu ("Channel", c);
        add (m, 1, "Colour by band (low magenta, mid green, high cyan)", get ("colour", 0) == 0);
        add (m, 2, "Follow the DAW's bars (when it plays)", get ("bars", 1) == 1);
        add (m, 3, "RMS core", get ("rms", 1) == 1);
    }
    void option (int id) override
    {
        if (id >= 10 && id < 15) set ("span", id - 10);
        if (id >= 20 && id < 23) set ("chan", id - 20);
        if (id == 1) set ("colour", 1 - get ("colour", 0));
        if (id == 2) set ("bars", 1 - get ("bars", 1));
        if (id == 3) set ("rms", 1 - get ("rms", 1));
    }
    bool barsOk() const { auto& h = eng().hostInfo(); return h.playing.load() && h.hasPpq.load() && h.bpm.load() > 0; }
    std::vector<float> xs, his, los, rmss; std::vector<juce::Colour> cols; std::vector<std::array<float, 3>> bandsE;
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); auto& h = e.hostInfo();
        if (! compact()) well (g, a);
        auto gr = compact() ? a : a.reduced (2, 3);
        const float sc = scale (g);
        const int pw = std::max (8, (int) std::lround (gr.getWidth() * sc));
        const int span = get ("span", 2), chan = get ("chan", 0); const bool multi = get ("colour", 0) == 0, rms = get ("rms", 1) == 1;
        const bool bars = get ("bars", 1) && barsOk();
        const double barSec = bars ? h.num.load() * 4.0 / std::max (1, h.den.load()) * 60.0 / h.bpm.load() : 1.0;
        const double spanSec = (1 << span) * barSec;
        const double colsPerPx = spanSec * e.sampleRate() / e.colLen / pw;
        const double P = (double) e.waveWritten / colsPerPx; const juce::int64 pNew = (juce::int64) std::floor (P); const double frac = 0.0;   // whole pixels: sub-pixel steps shimmer
        const juce::int64 oldest = e.waveWritten - Engine::kWave + 1;
        const int lanes = chan == 1 ? 2 : 1;
        // the bar and beat lines first
        double ppqNow;
        if (bars && ppqAt (e, e.now(), ppqNow))
        {
            const double beat = 4.0 / std::max (1, h.den.load()), barLen = h.num.load() * beat, spanPpq = spanSec * h.bpm.load() / 60.0;
            for (double q = std::floor (ppqNow / beat) * beat; q > ppqNow - spanPpq; q -= beat)
            {
                const float x = gr.getRight() - (float) ((ppqNow - q) / spanPpq) * gr.getWidth();
                const bool isBar = std::fmod (q + 1e-6, barLen) < 1e-3;
                g.setColour (isBar ? grid : grid2); g.fillRect (x, gr.getY(), 1.0f, gr.getHeight());
                if (isBar && ! compact()) label (g, juce::String ((int) std::floor (q / barLen) + 1), { x + 3, gr.getY() + 1, 30, 11 }, faint, 9.0f);
            }
        }
        const juce::Colour cLow = pulse, cMid = ecg, cHigh = spo2;
        for (int lane = 0; lane < lanes; ++lane)
        {
            const float lh = gr.getHeight() / lanes, cy = gr.getY() + lh * (lane + 0.5f), half = lh * 0.48f;
            const int ch = chan == 1 ? lane : chan == 0 ? 2 : 3;
            g.setColour (grid2); g.fillRect (gr.getX(), cy, gr.getWidth(), 1.0f);
            // per pixel (newest on the right): the extremes, the RMS and the colour of its bands
            xs.clear(); his.clear(); los.clear(); rmss.clear(); cols.clear(); bandsE.clear();
            for (int k = 0; k < pw; ++k)
            {
                const juce::int64 A = pNew - k;
                juce::int64 c0 = (juce::int64) std::floor ((double) A * colsPerPx), c1 = (juce::int64) std::floor ((double) (A + 1) * colsPerPx);
                if (c1 <= c0) c1 = c0 + 1;
                c1 = std::min (c1, e.waveWritten);
                if (c0 < oldest) break;
                if (c0 >= c1) continue;
                float lo = 1, hi = -1, r = 0, el = 0, em = 0, eh = 0;
                for (juce::int64 c = c0; c < c1; ++c)
                {
                    const auto& w = e.waveAt (c);
                    lo = std::min (lo, w.lo[ch]); hi = std::max (hi, w.hi[ch]); r = std::max (r, w.rms); el += w.eLow; em += w.eMid; eh += w.eHigh;
                }
                // the band energies, for the colour (smoothed across the neighbours below)
                bandsE.push_back ({ el, em * 3.0f, eh * 14.0f });
                juce::Colour col = cMid;
                xs.push_back (gr.getX() + (float) ((pw - 1 - k - frac + 0.5) / sc));
                his.push_back (cy - juce::jlimit (-1.0f, 1.0f, hi) * half); los.push_back (cy - juce::jlimit (-1.0f, 1.0f, lo) * half);
                rmss.push_back (std::min (1.0f, r * 1.41f) * half); cols.push_back (col);
            }
            const int n = (int) xs.size(); if (n < 2) continue;
            if (multi)   // colours over ~7 px, so neighbouring pixels don't flicker between colours as it scrolls
                for (int i = 0; i < n; ++i)
                {
                    float wl = 0, wm = 0, wh = 0, wsum = 0;
                    for (int d = -3; d <= 3; ++d)
                    {
                        const int q = i + d; if (q < 0 || q >= n) continue;
                        const float w = 1.0f - std::abs (d) * 0.22f; const auto& b3 = bandsE[(size_t) q];
                        wl += w * b3[0]; wm += w * b3[1]; wh += w * b3[2]; wsum += w;
                    }
                    const float s = wl + wm + wh + 1e-12f;
                    auto col = juce::Colour::fromFloatRGBA ((cLow.getFloatRed() * wl + cMid.getFloatRed() * wm + cHigh.getFloatRed() * wh) / s,
                                                            (cLow.getFloatGreen() * wl + cMid.getFloatGreen() * wm + cHigh.getFloatGreen() * wh) / s,
                                                            (cLow.getFloatBlue() * wl + cMid.getFloatBlue() * wm + cHigh.getFloatBlue() * wh) / s, 1.0f);
                    cols[(size_t) i] = col.withBrightness (std::max (col.getBrightness(), 0.9f));
                }
            // the outline as one shape (smooth edges), filled pixel by pixel in its colours: darker outside, the RMS core bright
            auto shape = [&] (bool core)
            {
                juce::Path p;
                for (int i = 0; i < n; ++i) { const float y = core ? cy - rmss[(size_t) i] : his[(size_t) i]; if (i == 0) p.startNewSubPath (xs[0], y); else p.lineTo (xs[(size_t) i], y); }
                for (int i = n - 1; i >= 0; --i) p.lineTo (xs[(size_t) i], core ? cy + rmss[(size_t) i] : los[(size_t) i]);
                p.closeSubPath(); return p;
            };
            for (int layer = 0; layer < (rms && ch == 2 ? 2 : 1); ++layer)
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (shape (layer == 1), {});
                const float w = 1.0f / sc + 0.05f;
                for (int i = 0; i < n; ++i) { g.setColour (layer == 0 ? cols[(size_t) i].withMultipliedBrightness (0.62f) : cols[(size_t) i]); g.fillRect (xs[(size_t) i] - 0.5f / sc, gr.getY(), w, gr.getHeight()); }
            }
        }
        if (! compact() && bars && ppqAt (e, e.now(), ppqNow))
        {
            const double beat = 4.0 / std::max (1, h.den.load()), barLen = h.num.load() * beat;
            label (g, juce::String ((int) std::floor (ppqNow / barLen) + 1) + "." + juce::String ((int) std::floor (std::fmod (ppqNow, barLen) / beat) + 1), gr.withHeight (14).reduced (6, 0), text, 10.5f, juce::Justification::centredRight);
        }
    }
};

//============================================================================== STEREO
class StereoView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "WIDTH " + juce::String (juce::roundToInt (eng().width)) + "%"; }
    void options (juce::PopupMenu& m) override
    {
        const char* ms[] = { "Scaled (quiet parts visible)", "Linear", "Lissajous (L against R)" };
        for (int i = 0; i < 3; ++i) add (m, 10 + i, ms[i], get ("mode", 0) == i);
        add (m, 1, "Colour by band", get ("bands", 1) == 1);
    }
    void option (int id) override { if (id >= 10 && id < 13) set ("mode", id - 10); if (id == 1) set ("bands", 1 - get ("bands", 1)); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng();
        const float side = std::min (a.getHeight(), compact() ? a.getHeight() : a.getWidth() * 0.55f);
        auto sq = a.removeFromLeft (side).withSizeKeepingCentre (side, side);
        const float sc = scale (g); const int px = std::max (8, (int) (sq.getWidth() * sc));
        if (img.getWidth() != px) { img = juce::Image (juce::Image::ARGB, px, px, true, juce::SoftwareImageType()); last = e.scWritten - 4096; }
        {   // persistence: fade, then the new samples
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < px; ++y) for (int x = 0; x < px; ++x) { auto* p = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, y)); if (p->getAlpha()) p->multiplyAlpha (0.80f); }
            const juce::int64 from = std::max (last, e.scWritten - 4096); const int mode = get ("mode", 0);
            const float R = px * 0.5f; const int addA = juce::jlimit (30, 255, (int) (90.0f * (px / 300.0f) * (px / 300.0f)));
            for (juce::int64 i = from; i < e.scWritten; ++i)
            {
                const float L = e.scL[(size_t) (i & (Engine::kScope - 1))], Rr = e.scR[(size_t) (i & (Engine::kScope - 1))];
                float x, y;
                if (mode == 2) { x = L; y = Rr; }
                else
                {
                    x = (L - Rr) * 0.7071f; y = (L + Rr) * 0.7071f;
                    if (mode == 0) { const float r = std::sqrt (x * x + y * y); if (r > 1e-6f) { const float s = std::sqrt (std::min (1.0f, r)) / r; x *= s; y *= s; } }
                }
                const int ix = (int) (R + x * R * 0.96f), iy = (int) (R - y * R * 0.96f);
                if (ix < 0 || iy < 0 || ix >= px || iy >= px) continue;
                auto* p = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (ix, iy));
                const int al = std::min (255, p->getAlpha() + addA);
                *p = juce::PixelARGB ((juce::uint8) al, (juce::uint8) (51 * al / 255), (juce::uint8) (214 * al / 255), (juce::uint8) al);   // premultiplied
            }
            last = e.scWritten;
        }
        g.setColour (vtc::well); g.fillEllipse (sq); g.setColour (grid); g.drawEllipse (sq, 1);
        g.setColour (grid2); g.drawLine (sq.getCentreX(), sq.getY(), sq.getCentreX(), sq.getBottom()); g.drawLine (sq.getX(), sq.getCentreY(), sq.getRight(), sq.getCentreY());
        g.drawImage (img, sq);
        if (compact()) { label (g, num (e.corr, 2), a.withTrimmedLeft (6), e.corr < 0 ? alert : text, 13); return; }
        a.removeFromLeft (14);
        const float vals[] = { e.corr, e.corrLow, e.corrMid, e.corrHigh }; const char* names[] = { "CORRELATION", "LOW < 250", "MID", "HIGH > 4k" };
        for (int i = 0; i < 4; ++i)
        {
            auto r = a.removeFromTop (std::min (34.0f, a.getHeight() / (4 - i)));
            label (g, names[i], r.removeFromTop (13)); label (g, num (vals[i], 2), r.withHeight (13).translated (0, -13), vals[i] < 0 ? alert : text, 11, juce::Justification::centredRight);
            auto bar = r.removeFromTop (6).withTrimmedTop (1);
            g.setColour (vtc::well); g.fillRoundedRectangle (bar, 3);
            const float cx = bar.getCentreX(), x = cx + vals[i] * bar.getWidth() * 0.5f;
            g.setColour (vals[i] < 0 ? alert : spo2); g.fillRoundedRectangle (juce::Rectangle<float> (std::min (cx, x), bar.getY(), std::abs (x - cx), bar.getHeight()), 3);
            g.setColour (grid); g.fillRect (cx, bar.getY() - 2, 1.0f, bar.getHeight() + 4);
        }
    }
    juce::Image img; juce::int64 last = 0;
};

//============================================================================== OSCILLOSCOPE
class ScopeView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return get ("follow", 1) ? "FOLLOWS PITCH" : "FREE"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Follow pitch (steady picture)", get ("follow", 1) == 1); add (m, 2, "Two cycles (else one)", get ("cycles", 1) == 1); }
    void option (int id) override { if (id == 1) set ("follow", 1 - get ("follow", 1)); if (id == 2) set ("cycles", 1 - get ("cycles", 1)); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); if (! compact()) well (g, a);
        const int M = Engine::kScope - 1; const juce::int64 end = e.scWritten;
        auto s = [&] (juce::int64 i) { return 0.5f * (e.scL[(size_t) (i & M)] + e.scR[(size_t) (i & M)]); };
        int len = 1024; juce::int64 start = end - len;
        if (get ("follow", 1))
        {
            // rising zero crossings of the low-passed signal: their spacing is the period
            std::vector<juce::int64> zc; float y = 0, py = 0;
            for (juce::int64 i = end - 8192; i < end; ++i) { y += 0.08f * (s (i) - y); if (py < 0 && y >= 0) zc.push_back (i); py = y; }
            if (zc.size() >= 3)
            {
                const double per = (double) (zc.back() - zc.front()) / (zc.size() - 1);
                const int cyc = get ("cycles", 1) ? 2 : 1;
                len = juce::jlimit (64, 8000, (int) (per * cyc));
                for (int k = (int) zc.size() - 1; k >= 0; --k) if (zc[(size_t) k] + len <= end) { start = zc[(size_t) k]; break; }
            }
        }
        juce::Path p; const float cy = a.getCentreY(), hh = a.getHeight() * 0.45f;
        for (int i = 0; i < len; ++i) { const float x = a.getX() + a.getWidth() * i / (len - 1), yy = cy - juce::jlimit (-1.0f, 1.0f, s (start + i)) * hh; if (i == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy); }
        g.setColour (ecg.withAlpha (0.25f)); g.strokePath (p, juce::PathStrokeType (5.0f));
        g.setColour (ecg); g.strokePath (p, juce::PathStrokeType (1.6f));
    }
};

//============================================================================== VU
class VUView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "0 VU = " + num (-cal(), 0) + " dBFS"; }
    float cal() const { const float c[] = { 18, 14, 12, 20 }; return c[get ("cal", 0)]; }
    void options (juce::PopupMenu& m) override { const char* cs[] = { "-18 dBFS (default)", "-14 dBFS", "-12 dBFS", "-20 dBFS" }; for (int i = 0; i < 4; ++i) add (m, 10 + i, "0 VU at " + juce::String (cs[i]), get ("cal", 0) == i); }
    void option (int id) override { if (id >= 10 && id < 14) set ("cal", id - 10); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        const float v[2] = { eng().vuL + cal(), eng().vuR + cal() };
        // the needle's own inertia, by time (so it moves the same at any frame rate)
        const double nowMs = juce::Time::getMillisecondCounterHiRes(), dt = lastMs > 0 ? std::min (0.2, (nowMs - lastMs) / 1000.0) : 1.0; lastMs = nowMs;
        for (int c = 0; c < 2; ++c) needle[c] += (float) (1.0 - std::exp (-dt / 0.06)) * (v[c] - needle[c]);
        const bool wide = a.getWidth() > a.getHeight() * 1.6f;
        // VU scale: -20 .. +3, positions by voltage (as on a real meter); the arc spans -48 to +48 degrees
        auto pos = [] (float vu) { return juce::jlimit (0.0f, 1.0f, (std::pow (10.0f, vu / 20.0f) - 0.1f) / (1.4125f - 0.1f)); };
        for (int c = 0; c < 2; ++c)
        {
            auto r = wide ? (c == 0 ? a.withWidth (a.getWidth() / 2 - 4) : a.withTrimmedLeft (a.getWidth() / 2 + 4)) : (c == 0 ? a.withHeight (a.getHeight() / 2 - 4) : a.withTrimmedTop (a.getHeight() / 2 + 4));
            if (! compact()) well (g, r);
            const float rad = std::min (r.getWidth() * 0.5f, (r.getHeight() - 24) / 1.06f), cx = r.getCentreX(), cy = r.getBottom() - 8;
            auto pt = [&] (float t, float rr) { const float th = juce::degreesToRadians (-48.0f + 96.0f * t); return juce::Point<float> (cx + std::sin (th) * rr, cy - std::cos (th) * rr); };
            juce::Path arc; for (int i = 0; i <= 40; ++i) { const auto p = pt (i / 40.0f, rad * 0.86f); if (i == 0) arc.startNewSubPath (p); else arc.lineTo (p); }
            g.setColour (dim.withAlpha (0.6f)); g.strokePath (arc, juce::PathStrokeType (1.2f));
            juce::Path red; for (int i = 0; i <= 10; ++i) { const auto p = pt (pos (0) + (1 - pos (0)) * i / 10.0f, rad * 0.86f); if (i == 0) red.startNewSubPath (p); else red.lineTo (p); }
            g.setColour (alert); g.strokePath (red, juce::PathStrokeType (3.0f));
            g.setFont (F().body (std::max (8.5f, rad / 11)));
            for (float m : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -1.0f, 0.0f, 1.0f, 3.0f })
            {
                const float t = pos (m); g.setColour (m > 0 ? alert : dim);
                g.drawLine (juce::Line<float> (pt (t, rad * 0.86f), pt (t, rad * 0.94f)), 1.4f);
                const auto lp = pt (t, rad * 1.02f);
                g.drawText (m > 0 ? "+" + juce::String ((int) m) : juce::String ((int) m), juce::Rectangle<float> (lp.x - 14, lp.y - 7, 28, 12), juce::Justification::centred);
            }
            const auto tip = pt (pos (needle[c]), rad * 0.97f), base = pt (pos (needle[c]), rad * 0.18f);
            g.setColour (needle[c] > 0 ? alert : text); g.drawLine (juce::Line<float> (base, tip), 2.0f);
            label (g, juce::String (c == 0 ? "L  " : "R  ") + num (needle[c]) + " VU", r.reduced (8, 4), dim, 10, juce::Justification::bottomLeft);
        }
    }
    double lastMs = 0;
    float needle[2] { -20, -20 };
};

//============================================================================== KEY
class KeyView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return get ("window", 0) ? "WHOLE SESSION" : "LAST 30 S"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Last 30 seconds", get ("window", 0) == 0); add (m, 2, "The whole session", get ("window", 0) == 1); add (m, 3, "Start again", false); }
    void option (int id) override { if (id == 1) set ("window", 0); if (id == 2) set ("window", 1); if (id == 3) eng().keys.clear(); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); const auto k = get ("window", 0) ? e.keyAll : e.keyNow;
        const bool has = k.tonic >= 0 && e.keys.heardSeconds() >= 4;
        if (compact())
        {
            bigNum (g, has ? juce::String (keyName (k)) : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.6f), press, std::min (24.0f, a.getHeight() * 0.5f));
            label (g, has ? juce::String (camelot (k)) + "  ·  " + juce::String (e.chordNow) : "listening", a.removeFromTop (14), text);
            return;
        }
        // the Camelot wheel
        const float side = std::min (a.getHeight(), a.getWidth() * 0.48f);
        auto w = a.removeFromLeft (side).withSizeKeepingCentre (side, side);
        const int num_ = has ? camelotNumber (k) : 0; const bool minor = k.minor;
        const float cx = w.getCentreX(), cy = w.getCentreY(), R = side / 2;
        for (int n = 1; n <= 12; ++n)
            for (int ring = 0; ring < 2; ++ring)
            {
                const float r0 = ring ? R * 0.70f : R * 0.40f, r1 = ring ? R * 0.99f : R * 0.69f;
                const float a0 = juce::degreesToRadians (n * 30.0f - 15.0f), a1 = juce::degreesToRadians (n * 30.0f + 15.0f);
                juce::Path p; p.addPieSegment (cx - r1, cy - r1, 2 * r1, 2 * r1, a0, a1, r0 / r1);
                const bool on = has && n == num_ && (ring == 0) == minor;
                const bool near = has && ((ring == 0) == minor ? (n == num_ % 12 + 1 || n == (num_ + 10) % 12 + 1) : n == num_);
                g.setColour (on ? press : near ? press.withAlpha (0.25f) : vtc::well); g.fillPath (p);
                g.setColour (grid); g.strokePath (p, juce::PathStrokeType (1.0f));
                const float am = juce::degreesToRadians (n * 30.0f) - juce::MathConstants<float>::halfPi, rm = (r0 + r1) / 2;
                const float fh = juce::jlimit (8.0f, 15.0f, side / 20); g.setFont (F().body (fh)); g.setColour (on ? voidc : near ? text : dim);
                g.drawText (juce::String (n) + (ring ? "B" : "A"), juce::Rectangle<float> (cx + std::cos (am) * rm - fh * 1.6f, cy + std::sin (am) * rm - fh * 0.6f, fh * 3.2f, fh * 1.2f), juce::Justification::centred);
            }
        a.removeFromLeft (14);
        label (g, "KEY", a.removeFromTop (14));
        bigNum (g, has ? juce::String (keyName (k)) : juce::String ("--"), a.removeFromTop (34), press, 30);
        bigNum (g, has ? juce::String (camelot (k)) : juce::String(), a.removeFromTop (24), text, 18);
        label (g, has ? (k.confidence >= 0.5f ? "detected: clear" : "close call: check it") : "listening...", a.removeFromTop (16), has && k.confidence < 0.5f ? resp : dim, 11);
        a.removeFromTop (8);
        if (const auto* rf = eng().ref(); rf != nullptr && rf->key.tonic >= 0 && has)
        {
            const int n1 = camelotNumber (k), n2 = camelotNumber (rf->key); const bool sameL = k.minor == rf->key.minor;
            const int d = std::min ((n1 - n2 + 12) % 12, (n2 - n1 + 12) % 12);
            const juce::String fit = (n1 == n2 && sameL) ? "SAME KEY" : (n1 == n2 || (sameL && d == 1)) ? "MIXES WELL" : (sameL && d == 2) ? "ENERGY SHIFT" : "CLASHES";
            label (g, "REF " + juce::String (keyName (rf->key)) + " " + juce::String (camelot (rf->key)) + "  " + fit, a.removeFromTop (16), fit == "CLASHES" ? alert : refColour(), 10.5f);
        }
        label (g, "CHORD NOW", a.removeFromTop (14));
        bigNum (g, juce::String (e.chordNow), a.removeFromTop (26), text, 20);
    }
};

//============================================================================== PULSE
class PulseView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { auto& h = eng().hostInfo(); return h.playing.load() && h.bpm.load() > 0 ? "FROM YOUR DAW" : "DETECTED FROM THE KICK"; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); auto& h = e.hostInfo();
        const float bpm = e.bpm();
        juce::String bb;
        double ppq;
        if (h.playing.load() && ppqAt (e, e.now(), ppq)) { const double beat = 4.0 / std::max (1, h.den.load()), barLen = h.num.load() * beat; bb = juce::String ((int) std::floor (ppq / barLen) + 1) + "." + juce::String ((int) std::floor (std::fmod (ppq, barLen) / beat) + 1); }
        if (compact())
        {
            auto left = a.removeFromLeft (std::min (70.0f, a.getWidth() * 0.35f));
            bigNum (g, bpm > 0 ? juce::String (juce::roundToInt (bpm)) : juce::String ("--"), left.removeFromTop (left.getHeight() * 0.62f), ecg, std::min (26.0f, a.getHeight() * 0.5f));
            label (g, bb.isNotEmpty() ? bb : juce::String ("BPM"), left.removeFromTop (14));
            trace (g, a, 3.0);
            return;
        }
        auto top = a.removeFromTop (58);
        bigNum (g, bpm > 0 ? juce::String (bpm, std::abs (bpm - std::round (bpm)) < 0.05f ? 0 : 1) : juce::String ("--"), top.removeFromLeft (130), ecg, 52);
        label (g, "BPM" + (bb.isNotEmpty() ? juce::String (juce::CharPointer_UTF8 ("  ·  BAR ")) + bb : juce::String())
                  + (eng().ref() != nullptr && eng().ref()->bpm > 0 ? juce::String (juce::CharPointer_UTF8 ("  ·  REF ")) + juce::String (eng().ref()->bpm, 1) : juce::String()), top.withTrimmedTop (28), text, 13);
        a.removeFromTop (6);
        well (g, a);
        {   // the monitor grid
            juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (a.toNearestInt());
            g.setColour (juce::Colour (0xff101820));
            for (float x = a.getX(); x < a.getRight(); x += 16) g.fillRect (x, a.getY(), 1.0f, a.getHeight());
            for (float y = a.getY(); y < a.getBottom(); y += 16) g.fillRect (a.getX(), y, a.getWidth(), 1.0f);
        }
        trace (g, a.reduced (2), 4.0);
    }
private:
    // the kicks of the last few seconds, drawn as heartbeats
    void trace (juce::Graphics& g, juce::Rectangle<float> a, double seconds)
    {
        auto& e = eng(); const double tNow = e.now() / e.sampleRate();
        auto beat = [] (double dt)   // one heartbeat, dt in seconds from the kick (R peak at 0)
        {
            auto gs = [] (double x, double mu, double s, double amp) { return amp * std::exp (-0.5 * ((x - mu) / s) * ((x - mu) / s)); };
            return gs (dt, -0.09, 0.022, 0.12) + gs (dt, -0.018, 0.007, -0.16) + gs (dt, 0.0, 0.0075, 1.0) + gs (dt, 0.02, 0.009, -0.30) + gs (dt, 0.13, 0.035, 0.22);
        };
        const int n = std::max (32, (int) a.getWidth() * 2);
        juce::Path p;
        for (int i = 0; i < n; ++i)
        {
            const double t = tNow - seconds + seconds * i / (n - 1);
            double v = 0; for (auto& [tk, s] : e.kicks) if (std::abs (t - tk) < 0.3) v += beat (t - tk) * (0.55 + 0.45 * s);
            const float x = a.getX() + a.getWidth() * i / (n - 1), y = a.getY() + a.getHeight() * (0.68f - (float) v * 0.6f);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (ecg.withAlpha (0.22f)); g.strokePath (p, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (ecg); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colours::white); g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre (p.getCurrentPosition()));
    }
};
}

std::unique_ptr<ModuleView> createModule (int t, ModCtx& c, int slot)
{
    switch (t)
    {
        case mLoudness:    return std::make_unique<LoudnessView> (t, c, slot);
        case mTruePeak:    return std::make_unique<TruePeakView> (t, c, slot);
        case mSpectrum:    return std::make_unique<SpectrumView> (t, c, slot);
        case mSpectrogram: return std::make_unique<SpectrogramView> (t, c, slot);
        case mWaveform:    return std::make_unique<WaveformView> (t, c, slot);
        case mStereo:      return std::make_unique<StereoView> (t, c, slot);
        case mScope:       return std::make_unique<ScopeView> (t, c, slot);
        case mVU:          return std::make_unique<VUView> (t, c, slot);
        case mKey:         return std::make_unique<KeyView> (t, c, slot);
        case mPulse:       return std::make_unique<PulseView> (t, c, slot);
        case mPeakTerrain: case mPeakEvents: case mPeakBands: case mHeadroom: return createModule4 (t, c, slot);
        default:           return createModule2 (t, c, slot);
    }
}
}
