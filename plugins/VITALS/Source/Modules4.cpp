// PEAKMAP: PEAK TERRAIN, PEAK EVENTS, ENERGY SHARE, HEADROOM (what consumes the headroom)
#include "ModHelpers.h"
#include <algorithm>
#include <numeric>

namespace vt
{
using namespace ui;
namespace
{
inline juce::String clock (double t)
{
    const int ms = (int) std::lround (t * 1000.0), m = ms / 60000, s = (ms / 1000) % 60, f = ms % 1000;
    return juce::String (m).paddedLeft ('0', 2) + ":" + juce::String (s).paddedLeft ('0', 2) + "." + juce::String (f).paddedLeft ('0', 3);
}
inline juce::Colour bandColour (int b) { return freqColour (std::sqrt (PeakMap::bandLo (b) * PeakMap::bandLo (b + 1))); }
// a peak's colour: amber a few dB under the ceiling, red at the top
inline juce::Colour peakColour (float tp) { return resp.interpolatedWith (alert, juce::jlimit (0.0f, 1.0f, (tp + 6.0f) / 6.0f)); }
inline bool transientClass (int c) { return c == 0 || c == 1; }

//============================================================================== PEAK TERRAIN
// The spectrogram as a landscape (as TERRAIN), with two things lit: the moments of the peak events (amber to red by
// how close to 0 dBTP, brightest where the event's energy sits), and HIDDEN BY THE MIX: where the music's own louder
// neighbours mask a frequency (an estimate, the same idea as MASK clipping), so distortion or limiting there is hard
// to hear. Green: exposed.
class PeakTerrainView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "PEAKS " + juce::String::fromUTF8 ("\xc2\xb7") + " WHAT THE MIX HIDES"; }
    void options (juce::PopupMenu& m) override
    {
        const char* sp[] = { "Slow (6 lines a second)", "Medium (12)", "Fast (20)" }; for (int i = 0; i < 3; ++i) add (m, 10 + i, sp[i], get ("speed", 1) == i);
        add (m, 1, "Show what the mix hides (blue)", get ("hidden", 1) == 1);
        add (m, 2, "Show the peak events (amber to red)", get ("peaks", 1) == 1);
    }
    void option (int id) override { if (id >= 10 && id < 13) set ("speed", id - 10); if (id == 1) set ("hidden", 1 - get ("hidden", 1)); if (id == 2) set ("peaks", 1 - get ("peaks", 1)); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); auto& pm = e.peaks;
        if (! compact()) { g.setColour (juce::Colour (0xff030406)); g.fillRoundedRectangle (a, 6); }
        auto legend = compact() ? juce::Rectangle<float>() : a.removeFromBottom (16.0f);
        if (e.sgWritten < 4) { label (g, "PLAY SOMETHING THROUGH VITALS", a, faint, 11.0f, juce::Justification::centred); return; }
        const double lps[] = { 6, 12, 20 }; const int step = std::max (1, (int) std::lround (e.colsPerSec / lps[get ("speed", 1)]));
        const int L = compact() ? 18 : 46, P = compact() ? 70 : 120;
        const juce::int64 newest = e.sgWritten - 1, cN = newest - (newest % step);
        const bool showHidden = get ("hidden", 1) == 1, showPeaks = get ("peaks", 1) == 1;
        const double spc = e.sampleRate() / std::max (1.0, e.colsPerSec);
        const auto* sel = pm.focus();
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (a.toNearestInt());
        std::vector<int> rows ((size_t) P + 1);
        for (int i = 0; i <= P; ++i) rows[(size_t) i] = juce::jlimit (0, Engine::kRows - 1, (int) Engine::hzRow (30.0 * std::pow (16000.0 / 30.0, i / (double) P)));
        const double octPer = std::log2 (16000.0 / 30.0) / P;       // octaves between points
        std::vector<float> v ((size_t) P), up ((size_t) P), dn ((size_t) P);
        // which line each event's peak falls on
        std::vector<const PeakEvent*> onLine ((size_t) L, nullptr);
        // only the strongest ten in view (and the chosen one) are lit: on a loud master nearly every hit is an event
        float litFrom = -200.0f;
        if (showPeaks)
        {
            const double span = (double) L * step * spc;
            std::vector<float> tps; for (auto& ev : pm.events) if ((double) (e.lastColAt - ev.peakAt) < span) tps.push_back (ev.truePk);
            std::sort (tps.begin(), tps.end(), std::greater<float>());
            if (tps.size() > 10) litFrom = tps[9];
        }
        if (showPeaks)
            for (auto& ev : pm.events)
            {
                if (ev.truePk < litFrom && (sel == nullptr || sel->id != ev.id)) continue;
                const double col = (double) newest - (double) (e.lastColAt - ev.peakAt) / spc;
                const int li = (int) std::lround ((double) (cN - col) / step);
                if (li >= 0 && li < L && (onLine[(size_t) li] == nullptr || ev.truePk > onLine[(size_t) li]->truePk)) onLine[(size_t) li] = &ev;
            }
        juce::Rectangle<float> selMark;
        for (int li = L - 1; li >= 0; --li)
        {
            const juce::int64 col = cN - (juce::int64) li * step;
            if (col < std::max<juce::int64> (0, e.sgWritten - Engine::kCols + 1)) continue;
            const float d = li / (float) (L - 1), sx = 1.0f - 0.5f * d, fade = 1.0f - 0.8f * d;
            const float baseY = a.getBottom() - a.getHeight() * 0.06f - d * a.getHeight() * 0.56f, amp = a.getHeight() * 0.42f * (1.0f - 0.45f * d);
            const auto* c = e.sgCol (col);
            for (int i = 0; i < P; ++i)
            {
                int q = 0; for (int r = rows[(size_t) i]; r <= std::max (rows[(size_t) i], rows[(size_t) i + 1] - 1); ++r) q = std::max (q, (int) c[r]);
                v[(size_t) i] = q * 0.5f - 127.5f;
            }
            // HIDDEN BY THE MIX: distortion from a clipper or limiter lands across the spectrum some 20-30 dB under the
            // loudest part. The music masks it where its own masking (each frequency spread 12 dB an octave upwards and
            // 30 downwards, on the pink-tilted levels) reaches within 15 dB of the line's loudest: there it is hidden. In
            // gaps, and above or below where the music is, it is exposed.
            float lineTop = -200.0f;
            for (int i = 0; i < P; ++i)
            {
                const double f = 30.0 * std::pow (16000.0 / 30.0, (i + 0.5) / P);
                v[(size_t) i] += 3.0f * (float) std::log2 (f / 1000.0);     // pink-tilted, as drawn
                lineTop = std::max (lineTop, v[(size_t) i]);
            }
            if (showHidden)
            {
                float u = -200.0f; for (int i = 0; i < P; ++i) { u = std::max (u, v[(size_t) i]); up[(size_t) i] = u; u -= (float) (12.0 * octPer); }
                float w = -200.0f; for (int i = P - 1; i >= 0; --i) { w = std::max (w, v[(size_t) i]); dn[(size_t) i] = w; w -= (float) (30.0 * octPer); }
            }
            const PeakEvent* ev = onLine[(size_t) li];
            juce::Path pn, ph, pp, fill; float lastX = 0, lastY = 0; int lastKind = -1;
            for (int i = 0; i < P; ++i)
            {
                const double f = 30.0 * std::pow (16000.0 / 30.0, (i + 0.5) / P);
                const float dbv = v[(size_t) i];
                const float t = std::pow (juce::jlimit (0.0f, 1.0f, (dbv + 90.0f) / 78.0f), 1.5f);
                const float px = a.getCentreX() + (i / (float) (P - 1) - 0.5f) * a.getWidth() * 0.94f * sx, py = baseY - t * amp;
                if (i == 0) fill.startNewSubPath (px, py); else fill.lineTo (px, py);
                int kind = 0;   // 0 exposed, 1 hidden, 2 the peak event's energy
                if (showHidden && lineTop > -70.0f && std::max (up[(size_t) i], dn[(size_t) i]) >= lineTop - 15.0f) kind = 1;
                if (ev != nullptr)
                {
                    int b = 0; while (b < PeakMap::kBands - 1 && f >= PeakMap::bandLo (b + 1)) ++b;
                    if (ev->share[(size_t) b] >= 12.0f) kind = 2;
                }
                auto& path = kind == 2 ? pp : kind == 1 ? ph : pn;
                if (i > 0) { if (kind != lastKind || path.isEmpty()) path.startNewSubPath (lastX, lastY); path.lineTo (px, py); }
                lastX = px; lastY = py; lastKind = kind;
            }
            fill.lineTo (a.getCentreX() + 0.47f * a.getWidth() * sx, baseY + 2); fill.lineTo (a.getCentreX() - 0.47f * a.getWidth() * sx, baseY + 2); fill.closeSubPath();
            g.setColour (juce::Colour (0xff030406)); g.fillPath (fill);
            const float lw = li == 0 ? 1.8f : 1.0f;
            g.setColour (ecg.withAlpha (0.55f * fade)); g.strokePath (pn, juce::PathStrokeType (lw));
            g.setColour (spo2.withAlpha (0.75f * fade)); g.strokePath (ph, juce::PathStrokeType (lw));
            if (ev != nullptr)
            {
                const auto pc = peakColour (ev->truePk);
                const bool isSel = sel != nullptr && sel->id == ev->id;
                g.setColour (pc.withAlpha (0.35f * fade)); g.strokePath (pp, juce::PathStrokeType (lw + 4.0f));
                g.setColour ((isSel ? juce::Colours::white : pc).withAlpha (fade)); g.strokePath (pp, juce::PathStrokeType (lw + 0.8f));
                // the tag of the strongest few: its true peak at the line's left
                if (isSel || ev->truePk > pm.maxTrue - 1.0f)
                {
                    const float x0 = a.getCentreX() - 0.47f * a.getWidth() * sx, y0 = baseY - amp * 0.15f;
                    label (g, num (ev->truePk, 1) + " dBTP", { x0 + 4, y0 - 13, 80, 12 }, (isSel ? juce::Colours::white : pc).withAlpha (fade), 9.5f);
                    if (isSel) selMark = { x0, y0 - 14, 80, 14 };
                }
            }
        }
        if (! legend.isEmpty())
        {
            float x = legend.getX() + 4;
            auto item = [&] (juce::Colour c, const juce::String& t) { g.setColour (c); g.fillRoundedRectangle (juce::Rectangle<float> (x, legend.getCentreY() - 1.5f, 10, 3), 1); x += 14; const float w = juce::GlyphArrangement::getStringWidth (F().body (9.5f), t); label (g, t, { x, legend.getY(), w + 4, legend.getHeight() }, dim, 9.5f); x += w + 16; };
            item (alert, "PEAK EVENTS (WHERE THEIR ENERGY IS)");
            if (showHidden) item (spo2, "HIDDEN BY THE MIX (ESTIMATE)");
            item (ecg.withAlpha (0.7f), "EXPOSED");
        }
    }
};

//============================================================================== PEAK EVENTS
class PeakEventsView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override
    {
        auto& pm = eng().peaks;
        return juce::String (pm.total) + " EVENTS " + juce::String::fromUTF8 ("\xc2\xb7") + " HIGHEST " + num (pm.maxTrue, 1) + " dBTP";
    }
    void options (juce::PopupMenu& m) override
    {
        const char* so[] = { "Sort: highest true peak", "Sort: highest sample peak", "Sort: longest", "Sort: strongest transient", "Sort: newest" };
        for (int i = 0; i < 5; ++i) add (m, 10 + i, so[i], get ("sort", 0) == i);
        m.addSeparator();
        const char* se[] = { "Sensitivity: only the very top (1.5 dB under the loudest)", "Sensitivity: normal (3 dB)", "Sensitivity: more events (6 dB)" };
        for (int i = 0; i < 3; ++i) add (m, 20 + i, se[i], get ("sens", 1) == i);
        m.addSeparator();
        add (m, 30, "Only the last 60 seconds", get ("recent", 0) == 1);
        add (m, 31, "Forget these events", false);
    }
    void option (int id) override
    {
        if (id >= 10 && id < 15) set ("sort", id - 10);
        if (id >= 20 && id < 23) set ("sens", id - 20);
        if (id == 30) set ("recent", 1 - get ("recent", 0));
        if (id == 31) eng().peaks.reset();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { ModuleView::mouseDown (e); return; }
        for (auto& r : rowsDrawn) if (r.first.contains (e.position)) { auto& pm = eng().peaks; pm.selected = pm.selected == r.second ? -1 : r.second; repaint(); return; }
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& pm = eng().peaks;
        const float sens[] = { 1.5f, 3.0f, 6.0f }; pm.sensitivityDb = sens[get ("sens", 1)];
        well (g, a); a = a.reduced (6, 4);
        rowsDrawn.clear();
        std::vector<const PeakEvent*> list;
        const double now = (double) pm.seen / std::max (1.0, pm.rate());
        for (auto& ev : pm.events) if (get ("recent", 0) == 0 || now - ev.t < 60.0) list.push_back (&ev);
        if (list.empty()) { label (g, "NO PEAK EVENTS YET: PLAY SOMETHING LOUD", a, faint, 11.0f, juce::Justification::centred); return; }
        const int so = get ("sort", 0);
        std::sort (list.begin(), list.end(), [so] (const PeakEvent* x, const PeakEvent* y)
        {
            switch (so) { case 1: return x->samplePk > y->samplePk; case 2: return x->durMs > y->durMs; case 3: return x->punchDb > y->punchDb; case 4: return x->id > y->id; default: return x->truePk > y->truePk; }
        });
        // the columns that fit: TIME, TRUE PK, SAMPLE, LENGTH, ENERGY IN, CHARACTER, CREST, SIDE
        struct Col { const char* name; float w; };
        const Col cols[] = { { "TIME", 74 }, { "TRUE PK", 58 }, { "SAMPLE", 54 }, { "LENGTH", 52 }, { "ENERGY IN", 64 }, { "CHARACTER", 128 }, { "CREST", 44 }, { "SIDE", 40 } };
        const int order[] = { 0, 1, 5, 4, 3, 2, 6, 7 };   // dropped from the end when narrow
        std::vector<int> shown; float used = 0;
        for (int k : order) if (used + cols[k].w <= a.getWidth()) { shown.push_back (k); used += cols[k].w; }
        std::sort (shown.begin(), shown.end());
        const float extra = shown.empty() ? 0 : (a.getWidth() - used) / (float) shown.size();
        auto head = a.removeFromTop (16.0f); float x = head.getX();
        for (int k : shown) { label (g, cols[k].name, { x, head.getY(), cols[k].w + extra, 16 }, faint, 9.0f); x += cols[k].w + extra; }
        g.setColour (grid); g.fillRect (a.getX(), a.getY(), a.getWidth(), 1.0f); a.removeFromTop (2);
        const float rh = compact() ? 15.0f : 18.0f;
        const int n = std::min ((int) list.size(), (int) (a.getHeight() / rh));
        for (int i = 0; i < n; ++i)
        {
            const auto& ev = *list[(size_t) i];
            auto row = a.removeFromTop (rh);
            const bool isSel = pm.selected == ev.id;
            if (isSel) { g.setColour (peakColour (ev.truePk).withAlpha (0.16f)); g.fillRoundedRectangle (row, 3); g.setColour (peakColour (ev.truePk).withAlpha (0.6f)); g.drawRoundedRectangle (row, 3, 1); }
            else if (row.contains (mouse)) { g.setColour (juce::Colours::white.withAlpha (0.04f)); g.fillRoundedRectangle (row, 3); }
            rowsDrawn.push_back ({ row, ev.id });
            x = row.getX();
            for (int k : shown)
            {
                const auto cell = juce::Rectangle<float> (x, row.getY(), cols[k].w + extra, rh); x += cols[k].w + extra;
                const float fh = compact() ? 10.0f : 11.0f;
                switch (k)
                {
                    case 0: label (g, clock (ev.t), cell, dim, fh); break;
                    case 1: bigNum (g, num (ev.truePk, 2), cell, peakColour (ev.truePk), fh + 1.0f); break;
                    case 2: label (g, num (ev.samplePk, 2), cell, text, fh); break;
                    case 3: label (g, ev.durMs < 1 ? juce::String ("<1 ms") : juce::String (juce::roundToInt (ev.durMs)) + " ms", cell, text, fh); break;
                    case 4: g.setColour (bandColour (ev.dominant)); g.fillRoundedRectangle (cell.withWidth (3).withHeight (rh * 0.5f).withY (cell.getCentreY() - rh * 0.25f), 1);
                            label (g, PeakMap::bandName (ev.dominant), cell.withTrimmedLeft (6), text, fh); break;
                    case 5: label (g, juce::String (PeakMap::className (ev.cls)) + "  " + juce::String (juce::roundToInt (ev.conf * 100)) + "%", cell, transientClass (ev.cls) ? resp : text, fh); break;
                    case 6: label (g, num (ev.crestDb, 1), cell, text, fh); break;
                    case 7: label (g, juce::String (juce::roundToInt (ev.sideShare)) + "%", cell, ev.sideShare > 30 ? spo2 : text, fh); break;
                    default: break;
                }
            }
        }
        if ((int) list.size() > n) label (g, "+ " + juce::String ((int) list.size() - n) + " MORE", a.removeFromTop (14), faint, 9.0f);
    }
    std::vector<std::pair<juce::Rectangle<float>, int>> rowsDrawn;
};

//============================================================================== ENERGY SHARE
class PeakBandsView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override
    {
        auto* ev = eng().peaks.focus();
        if (ev == nullptr) return "NO EVENT YET";
        return (eng().peaks.find (eng().peaks.selected) != nullptr ? juce::String ("EVENT ") : juce::String ("STRONGEST NOW ")) + clock (ev->t);
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto* ev = eng().peaks.focus();
        well (g, a); a = a.reduced (8, 6);
        if (ev == nullptr) { label (g, "PICK AN EVENT IN PEAK EVENTS, OR PLAY SOMETHING LOUD", a, faint, 11.0f, juce::Justification::centred); return; }
        // the event in one line
        auto top = a.removeFromTop (18.0f);
        bigNum (g, num (ev->truePk, 2) + " dBTP", top.removeFromLeft (100), peakColour (ev->truePk), 14.0f);
        label (g, num (ev->samplePk, 2) + " dBFS  " + juce::String::fromUTF8 ("\xc2\xb7") + "  " + (ev->durMs < 1 ? juce::String ("<1") : juce::String (juce::roundToInt (ev->durMs))) + " ms  " + juce::String::fromUTF8 ("\xc2\xb7") + "  "
                  + PeakMap::className (ev->cls) + " " + juce::String (juce::roundToInt (ev->conf * 100)) + "%", top, text, 10.5f);
        auto foot = a.removeFromBottom (compact() ? 0.0f : 28.0f);
        a.removeFromTop (6);
        // the bars: each band's share of the event's energy; the darker part of each is in the side
        const float bw = a.getWidth() / PeakMap::kBands;
        for (int b = 0; b < PeakMap::kBands; ++b)
        {
            auto col = juce::Rectangle<float> (a.getX() + b * bw, a.getY(), bw, a.getHeight()).reduced (bw * 0.14f, 0);
            auto lab = col.removeFromBottom (14.0f); auto val = col.removeFromTop (14.0f);
            const float sh = ev->share[(size_t) b], h = col.getHeight() * juce::jlimit (0.0f, 1.0f, sh / 100.0f);
            g.setColour (grid2); g.fillRoundedRectangle (col, 2);
            const auto c = bandColour (b);
            auto bar = col.removeFromBottom (h);
            g.setColour (c.withAlpha (b == ev->dominant ? 0.95f : 0.65f)); g.fillRoundedRectangle (bar, 2);
            const float sideH = bar.getHeight() * ev->sideOf[(size_t) b] / 100.0f;
            g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRect (bar.removeFromTop (sideH));
            label (g, juce::String (juce::roundToInt (sh)) + "%", val, b == ev->dominant ? text : dim, 10.0f, juce::Justification::centred);
            label (g, PeakMap::bandName (b), lab, faint, 8.5f, juce::Justification::centred);
        }
        if (! foot.isEmpty())
        {
            label (g, "MID " + juce::String (juce::roundToInt (100 - ev->sideShare)) + "%  SIDE " + juce::String (juce::roundToInt (ev->sideShare)) + "%  " + juce::String::fromUTF8 ("\xc2\xb7")
                      + "  PEAKS L " + num (ev->lPk, 1) + "  R " + num (ev->rPk, 1) + "  M " + num (ev->mPk, 1) + "  S " + num (ev->sPk, 1) + " dBFS", foot.removeFromTop (14), dim, 9.5f);
            label (g, "Where the event's energy sits (darker: side). Not each band's part in the peak: phase decides that.", foot, faint, 8.5f);
        }
    }
};

//============================================================================== HEADROOM
class HeadroomView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "WHAT THE LOUDEST EVENTS HAVE IN COMMON"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Look at the last 60 seconds (else the whole session)", get ("recent", 1) == 1); }
    void option (int id) override { if (id == 1) set ("recent", 1 - get ("recent", 1)); }
    struct Finding { juce::String title, seen, why, look; float conf; juce::Colour c; };
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& pm = eng().peaks;
        well (g, a); a = a.reduced (8, 6);
        const double now = (double) pm.seen / std::max (1.0, pm.rate());
        std::vector<const PeakEvent*> ev;
        for (auto& e : pm.events) if (get ("recent", 1) == 0 || now - e.t < 60.0) ev.push_back (&e);
        if (ev.size() < 3) { label (g, "A FEW PEAK EVENTS NEEDED: PLAY THE LOUD PART", a, faint, 11.0f, juce::Justification::centred); return; }
        std::sort (ev.begin(), ev.end(), [] (auto* x, auto* y) { return x->truePk > y->truePk; });
        const size_t topN = std::min<size_t> (20, ev.size());
        auto mean = [&] (auto f) { double s = 0; for (size_t i = 0; i < topN; ++i) s += f (*ev[i]); return s / (double) topN; };
        auto median = [&] (auto f) { std::vector<double> v; for (size_t i = 0; i < topN; ++i) v.push_back (f (*ev[i])); std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); return v[v.size() / 2]; };
        const double low = mean ([] (const PeakEvent& e) { return e.share[0] + e.share[1]; });
        const double high = mean ([] (const PeakEvent& e) { return e.share[5] + e.share[6]; });
        const double side = median ([] (const PeakEvent& e) { return (double) e.sideShare; });
        const double punch = median ([] (const PeakEvent& e) { return (double) e.punchDb; });
        const double crest = median ([] (const PeakEvent& e) { return (double) e.crestDb; });
        int trans = 0, sus = 0, isp = 0;
        for (size_t i = 0; i < topN; ++i) { trans += transientClass (ev[i]->cls) ? 1 : 0; sus += ev[i]->cls == 2 ? 1 : 0; isp += ev[i]->truePk - ev[i]->samplePk > 0.5f ? 1 : 0; }
        // the numbers
        auto stats = a.removeFromTop (34.0f);
        auto stat = [&] (const juce::String& name, const juce::String& v, juce::Colour c, float w)
        {
            auto r = stats.removeFromLeft (w);
            label (g, name, r.removeFromTop (12), faint, 8.5f); bigNum (g, v, r, c, 15.0f);
        };
        const float sw = stats.getWidth() / 5.0f;
        stat ("HIGHEST TRUE PK", num (pm.maxTrue, 2), peakColour (pm.maxTrue), sw);
        stat ("WITHIN 1 dB OF IT / MIN", juce::String (pm.nearTopPerMin (1.0f), 1), text, sw);
        stat ("LOW END (TOP 20)", juce::String (juce::roundToInt (low)) + "%", bandColour (0), sw);
        stat ("CREST (MEDIAN)", num (crest, 1) + " dB", text, sw);
        stat ("SIDE (MEDIAN)", juce::String (juce::roundToInt (side)) + "%", side > 30 ? spo2 : text, sw);
        a.removeFromTop (6);
        // what they have in common: observation, why it matters, what to look at, how sure
        std::vector<Finding> f;
        auto conf = [] (double x, double a0, double a1) { return (float) juce::jlimit (0.5, 0.97, 0.5 + 0.47 * (x - a0) / (a1 - a0)); };
        // a flat top: the loudest events all stop at the same sample level. A limiter or clipper has been here already
        int flat = 0; for (size_t i = 0; i < topN; ++i) flat += std::abs (ev[i]->samplePk - pm.maxSample) < 0.05f ? 1 : 0;
        if (flat * 4 >= (int) topN * 3 && topN >= 8)
            f.push_back ({ "ALREADY LIMITED", juce::String (flat) + " of the top " + juce::String ((int) topN) + " stop at " + num (pm.maxSample, 2) + " dBFS.",
                           "The peaks' shape is gone: they read as long and sustained.", "For what drives the peaks, put VITALS before the limiter or clipper.", conf ((double) flat / topN, 0.75, 1.0), dim });
        if (low > 55) f.push_back ({ "LOW END DRIVES THE PEAKS", juce::String (juce::roundToInt (low)) + "% of the loudest events' energy is under 250 Hz.", "Kick and sub peaks set the limiter's work.",
                                     "Look at the kick / sub envelopes and their overlap (LOW FOCUS in SNAPLINE, the sidechain).", conf (low, 55, 85), bandColour (0) });
        if (trans * 2 >= (int) topN && punch > 6) f.push_back ({ "TRANSIENTS DRIVE THE PEAKS", juce::String (trans) + " of the top " + juce::String ((int) topN) + " are transients, " + num (punch, 1) + " dB over what comes before.",
                                     "Short hits use headroom without adding loudness.", "Consider transient shaping or controlled clipping (PEAKSLAYER) before the limiter.", conf (punch, 6, 14), resp });
        if (sus * 2 >= (int) topN && low > 45) f.push_back ({ "SUSTAINED LOW END", "Most top events are sustained and low-heavy.", "A limiter pumps on long bass peaks.",
                                     "Look at the bass envelope and sub level rather than faster limiting.", conf ((double) sus / topN, 0.5, 0.9), bandColour (1) });
        if (side > 30) f.push_back ({ "THE SIDE CARRIES THE PEAKS", juce::String (juce::roundToInt (side)) + "% of the top events' energy is in the side.", "Wide transients raise the peaks in each channel.",
                                     "Look at stereo width and side transients (only where the width isn't the point).", conf (side, 30, 55), spo2 });
        if (high > 30) f.push_back ({ "HIGH-FREQUENCY PEAKS", juce::String (juce::roundToInt (high)) + "% of the top events' energy is over 5 kHz.", "Bright percussion can set the peaks.",
                                     "Look at hats, cymbals and bright transients.", conf (high, 30, 60), bandColour (6) });
        if (isp * 4 >= (int) topN) f.push_back ({ "INTER-SAMPLE PEAKS", juce::String (isp) + " of the top " + juce::String ((int) topN) + " read over 0.5 dB higher as true peak.", "Converters and encoders can clip them.",
                                     "Use true-peak limiting, or a lower ceiling.", conf ((double) isp / topN, 0.25, 0.75), alert });
        if (f.empty()) { label (g, "NOTHING STANDS OUT: THE LOUDEST EVENTS ARE A MIX OF EVERYTHING", a, dim, 10.5f, juce::Justification::centredTop); return; }
        std::sort (f.begin(), f.end(), [] (auto& x, auto& y) { return x.conf > y.conf; });
        const float fh = compact() ? 30.0f : 44.0f;
        for (auto& x : f)
        {
            if (a.getHeight() < fh) break;
            auto r = a.removeFromTop (fh); a.removeFromTop (3);
            g.setColour (x.c.withAlpha (0.08f)); g.fillRoundedRectangle (r, 4); g.setColour (x.c); g.fillRect (r.getX(), r.getY() + 3, 2.0f, r.getHeight() - 6);
            r = r.reduced (8, 2);
            auto l1 = r.removeFromTop (14);
            label (g, x.title, l1, x.c, 10.5f);
            label (g, juce::String (juce::roundToInt (x.conf * 100)) + "% SURE", l1, dim, 9.0f, juce::Justification::centredRight);
            label (g, x.seen + " " + x.why, r.removeFromTop (13), text, 9.5f);
            if (! compact()) label (g, juce::String::fromUTF8 ("\xe2\x86\x92 ") + x.look, r.removeFromTop (13), dim, 9.5f);
        }
    }
};
}

std::unique_ptr<ModuleView> createModule4 (int t, ModCtx& c, int slot)
{
    switch (t)
    {
        case mPeakTerrain: return std::make_unique<PeakTerrainView> (t, c, slot);
        case mPeakEvents:  return std::make_unique<PeakEventsView> (t, c, slot);
        case mPeakBands:   return std::make_unique<PeakBandsView> (t, c, slot);
        default:           return std::make_unique<HeadroomView> (t, c, slot);
    }
}
}
