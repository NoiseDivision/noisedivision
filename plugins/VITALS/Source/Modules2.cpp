// VITALS: the MASTERING PRO, VITALS ORIGINALS and LAB modules
#include "ModHelpers.h"
#include "TonalCurve.h"
#include "TreeWidth.h"

namespace vt
{
using namespace ui;

namespace
{
juce::String U (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
juce::String dotSep() { return U ("  \xc2\xb7  "); }
juce::String minus() { return U ("\xe2\x88\x92"); }
juce::String signedNum (double v, int dec = 1) { return (v > 0.05 ? "+" : "") + num (v, dec); }

bool inScale (const Key& k, int pc)
{
    if (k.tonic < 0) return true;
    static const int mi[] = { 0, 2, 3, 5, 7, 8, 10 }, ma[] = { 0, 2, 4, 5, 7, 9, 11 };
    const int d = ((pc - k.tonic) % 12 + 12) % 12;
    for (int i = 0; i < 7; ++i) if ((k.minor ? mi : ma)[i] == d) return true;
    return false;
}
juce::Colour statusColour (int s) { return s == 0 ? ecg : s == 1 ? resp : alert; }
void statusDot (juce::Graphics& g, juce::Rectangle<float> r, int s) { g.setColour (statusColour (s)); g.fillEllipse (r.withSizeKeepingCentre (7, 7)); }
float bandX (juce::Rectangle<float> r, float b) { return r.getX() + r.getWidth() * (b + 0.5f) / kBands; }
void bandAxis (juce::Graphics& g, juce::Rectangle<float> r)
{
    const int idx[] = { 4, 7, 11, 14, 17, 21, 24, 27 }; const char* nm[] = { "50", "100", "250", "500", "1k", "2.5k", "5k", "10k" };
    for (int i = 0; i < 8; ++i) label (g, nm[i], juce::Rectangle<float> (bandX (r, (float) idx[i]) - 16, r.getY(), 32, r.getHeight()), faint, 9.5f, juce::Justification::centred);
}
// the colour of a band mix (the waveform's colours: lows pink, mids green, highs blue)
juce::Colour bandMix (float lo, float mi, float hi, float kMid = 3.0f, float kHigh = 14.0f)
{
    const float wl = lo, wm = mi * kMid, wh = hi * kHigh, s = wl + wm + wh + 1e-20f;
    auto c = juce::Colour::fromFloatRGBA ((pulse.getFloatRed() * wl + ecg.getFloatRed() * wm + spo2.getFloatRed() * wh) / s,
                                          (pulse.getFloatGreen() * wl + ecg.getFloatGreen() * wm + spo2.getFloatGreen() * wh) / s,
                                          (pulse.getFloatBlue() * wl + ecg.getFloatBlue() * wm + spo2.getFloatBlue() * wh) / s, 1.0f);
    return c.withBrightness (std::max (c.getBrightness(), 0.9f));
}
double pdb (double p) { return 10.0 * std::log10 (p + 1e-20); }
// a band's power from its level per FFT bin (the bins get wider with frequency)
double bandPower (float dbPerBin, int b) { return std::pow (10.0, dbPerBin / 10.0) * kBandHz[b]; }
juce::String regionName (int b) { const float f = kBandHz[b]; return f < 60 ? "SUB" : f < 250 ? "BASS" : f < 500 ? "LOW MIDS" : f < 2000 ? "MIDS" : f < 6000 ? "PRESENCE" : "AIR"; }

// ---- sections of a loudness history (10 per second): intro, build, drop, break, outro
struct Section { int a, b; juce::String name; bool high; };
std::vector<Section> findSections (const std::deque<float>& h)
{
    const int n = (int) h.size();
    std::vector<Section> out; if (n < 300) return out;
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        double s = 0; int c = 0;
        for (int j = std::max (0, i - 20); j < std::min (n, i + 21); ++j) if (h[(size_t) j] > -60) { s += h[(size_t) j]; ++c; }
        v[(size_t) i] = c ? (float) (s / c) : -70.0f;
    }
    std::vector<float> sorted; for (float x : v) if (x > -60) sorted.push_back (x);
    if (sorted.size() < 200) return out;
    std::sort (sorted.begin(), sorted.end());
    const float p20 = sorted[sorted.size() / 5], p90 = sorted[sorted.size() * 9 / 10];
    if (p90 - p20 < 3.0f) { out.push_back ({ 0, n, "STEADY", true }); return out; }
    const float thr = 0.5f * (p20 + p90);
    std::vector<char> hi ((size_t) n); for (int i = 0; i < n; ++i) hi[(size_t) i] = v[(size_t) i] > thr;
    auto runs = [&]
    {
        std::vector<std::pair<int, int>> r; int a = 0;
        for (int i = 1; i <= n; ++i) if (i == n || hi[(size_t) i] != hi[(size_t) a]) { r.push_back ({ a, i }); a = i; }
        return r;
    };
    for (int guard = 0; guard < 200; ++guard)   // runs shorter than 8 s join their neighbours
    {
        auto r = runs(); int shortest = -1;
        for (int i = 0; i < (int) r.size(); ++i) if (r[(size_t) i].second - r[(size_t) i].first < 80 && r.size() > 1 && (shortest < 0 || r[(size_t) i].second - r[(size_t) i].first < r[(size_t) shortest].second - r[(size_t) shortest].first)) shortest = i;
        if (shortest < 0) break;
        for (int i = r[(size_t) shortest].first; i < r[(size_t) shortest].second; ++i) hi[(size_t) i] = ! hi[(size_t) i];
    }
    auto r = runs(); int drops = 0;
    for (int i = 0; i < (int) r.size(); ++i)
    {
        const auto [a, b] = r[(size_t) i];
        if (hi[(size_t) a]) { out.push_back ({ a, b, "DROP " + juce::String (++drops), true }); continue; }
        const juce::String nm = i == 0 ? "INTRO" : i == (int) r.size() - 1 ? "OUTRO" : "BREAK";
        // a rise at the end of a quiet part, into a drop: the build
        if (i + 1 < (int) r.size())
        {
            int m = a; for (int j = a; j < b; ++j) if (v[(size_t) j] < v[(size_t) m]) m = j;
            if (v[(size_t) b - 1] - v[(size_t) m] > 3.0f && b - m >= 40)
            {
                if (m - a >= 60) out.push_back ({ a, m, nm, false });
                out.push_back ({ m - a >= 60 ? m : a, b, "BUILD", false });
                continue;
            }
        }
        out.push_back ({ a, b, nm, false });
    }
    return out;
}

//============================================================================== DYNAMICS
juce::Colour psrColour (float p) { return p < 6 ? alert : p < 8 ? resp : ecg; }
class DynamicsView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return U ("PSR \xc2\xb7 PLR \xc2\xb7 CREST \xc2\xb7 DR"); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const bool has = x.psrHist.size() > 30 && x.psr > 0;
        if (compact())
        {
            bigNum (g, has ? num (x.psr) : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.62f), has ? psrColour (x.psr) : dim, std::min (30.0f, a.getHeight() * 0.5f));
            label (g, "PSR" + dotSep() + "PLR " + num (x.plr) + dotSep() + "DR " + juce::String (juce::roundToInt (x.dr)), a.removeFromTop (14));
            return;
        }
        auto row = a.removeFromTop (60);
        const float cw = row.getWidth() / 4;
        const auto* rf = eng().ref();
        auto cell = [&] (const juce::String& n, const juce::String& v, juce::Colour c, float h, float refV, int refDec)
        {
            auto r = row.removeFromLeft (cw); label (g, n, r.removeFromTop (14));
            if (rf != nullptr) label (g, "REF " + num (refV, refDec), r.removeFromBottom (12), refColour(), 9.5f);
            bigNum (g, v, r, c, std::min (h, cw * 0.42f));
        };
        cell ("PSR", has ? num (x.psr) : "--", has ? psrColour (x.psr) : dim, 36, rf ? rf->psr : 0, 1);
        cell ("PLR", has ? num (x.plr) : "--", text, 22, rf ? rf->plr : 0, 1);
        cell ("CREST", has ? num (x.crest) : "--", text, 22, rf ? rf->crest : 0, 1);
        cell ("DR", has && x.dr > 0 ? juce::String (juce::roundToInt (x.dr)) : "--", press, 22, rf ? rf->dr : 0, 0);
        a.removeFromTop (4);
        auto line = a.removeFromBottom (16);
        const juce::String verdict = ! has ? "PLAY YOUR TRACK TO MEASURE"
            : x.psr < 6 ? "PSR UNDER 6: HEAVILY LIMITED, LITTLE PUNCH LEFT"
            : x.psr < 8 ? "PSR 6-8: LOUD AND DENSE, A TYPICAL CLUB MASTER"
            : x.psr < 11 ? "PSR 8-11: PUNCHY AND BALANCED" : "PSR OVER 11: OPEN AND DYNAMIC";
        label (g, verdict, line, has ? psrColour (x.psr) : dim);
        a.removeFromBottom (4);
        well (g, a);
        auto gr = a.reduced (6, 4);
        auto Y = [&] (float v) { return gr.getBottom() - gr.getHeight() * juce::jlimit (0.0f, 1.0f, v / 18.0f); };
        g.setColour (alert.withAlpha (0.07f)); g.fillRect (gr.withTop (Y (6)));
        g.setColour (resp.withAlpha (0.05f)); g.fillRect (juce::Rectangle<float> (gr.getX(), Y (8), gr.getWidth(), Y (6) - Y (8)));
        for (float v : { 6.0f, 8.0f, 12.0f }) { g.setColour (grid); g.fillRect (gr.getX(), Y (v), gr.getWidth(), 1.0f); label (g, juce::String ((int) v), juce::Rectangle<float> (gr.getRight() - 20, Y (v) - 12, 20, 12), faint, 9, juce::Justification::centredRight); }
        auto plot = [&] (const std::deque<float>& h, juce::Colour c, float w)
        {
            if (h.size() < 3) return;
            const size_t n = std::min (h.size(), (size_t) 1800); juce::Path p;
            for (size_t i = 0; i < n; ++i)
            {
                const float xx = gr.getX() + gr.getWidth() * (float) i / (float) (std::max<size_t> (n, 600) - 1), yy = Y (h[h.size() - n + i]);
                if (i == 0) p.startNewSubPath (xx, yy); else p.lineTo (xx, yy);
            }
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (w));
        };
        plot (x.crestHist, faint, 1.0f);
        plot (x.psrHist, press, 1.6f);
        label (g, "PSR (VIOLET) AND CREST, LAST 3 MIN", gr.removeFromBottom (12), faint, 9.5f);
    }
};

//============================================================================== STEREO BANDS
class StereoBandsView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return getWidth() < 400 ? juce::String() : get ("view", 0) ? "CORRELATION PER 1/3 OCTAVE" : "WIDTH PER 1/3 OCTAVE"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Width (how much is in the sides)", get ("view", 0) == 0); add (m, 2, "Correlation (+1 mono, 0 wide, -1 out of phase)", get ("view", 0) == 1); }
    void option (int id) override { if (id == 1) set ("view", 0); if (id == 2) set ("view", 1); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const bool corrView = get ("view", 0) == 1;
        float lowW = 0; for (int b = 0; b <= 7; ++b) if (x.midDb[(size_t) b] - x.monoLoss[(size_t) b] > -80) lowW = std::max (lowW, x.width[(size_t) b]);
        const int st = lowW < 5 ? 0 : lowW < 15 ? 1 : 2;
        if (! compact())
        {
            auto top = a.removeFromTop (18);
            statusDot (g, top.removeFromLeft (12), st);
            label (g, st == 0 ? "MONO LOWS: UNDER 110 Hz IS CENTRED" : "LOWS UNDER 110 Hz ARE " + juce::String (juce::roundToInt (lowW)) + "% SIDE: " + (st == 1 ? "CHECK IN MONO" : "MAKE THEM MONO"), top, statusColour (st), 10.5f);
            a.removeFromTop (4);
            auto ax = a.removeFromBottom (12); bandAxis (g, ax);
            well (g, a);
        }
        auto gr = a.reduced (compact() ? 0.0f : 6.0f, compact() ? 0.0f : 6.0f);
        {   // the mono zone
            const float x1 = bandX (gr, 7.5f);
            g.setColour (pulse.withAlpha (0.06f)); g.fillRect (juce::Rectangle<float> (gr.getX(), gr.getY(), x1 - gr.getX(), gr.getHeight()));
            if (! compact()) label (g, "MONO ZONE", juce::Rectangle<float> (gr.getX() + 4, gr.getY() + 2, 80, 12), pulse.withAlpha (0.7f), 9);
        }
        const float bw = gr.getWidth() / kBands * 0.72f, cy = gr.getCentreY();
        if (corrView) { g.setColour (grid); g.fillRect (gr.getX(), cy, gr.getWidth(), 1.0f); }
        for (int b = 0; b < kBands; ++b)
        {
            const auto B = (size_t) b; if (x.midDb[B] - x.monoLoss[B] < -90) continue;
            const float cx = bandX (gr, (float) b);
            if (! corrView)
            {
                const float h = gr.getHeight() * juce::jlimit (0.0f, 1.0f, x.width[B] / 60.0f);
                g.setColour ((b <= 7 && x.width[B] > 15) ? alert : spo2.withAlpha (0.85f));
                g.fillRoundedRectangle (juce::Rectangle<float> (cx - bw / 2, gr.getBottom() - h, bw, std::max (1.5f, h)), 2);
            }
            else
            {
                const float c = x.corr[B], h = gr.getHeight() * 0.5f * std::abs (c);
                g.setColour (c < 0 ? alert : spo2.withAlpha (0.85f));
                g.fillRoundedRectangle (juce::Rectangle<float> (cx - bw / 2, c >= 0 ? cy - h : cy, bw, std::max (1.5f, h)), 2);
            }
        }
        if (const auto* rf = eng().ref(); rf != nullptr)
            for (int b = 0; b < kBands; ++b)
            {
                const float cx = bandX (gr, (float) b), v = corrView ? rf->corr[(size_t) b] : rf->width[(size_t) b];
                const float y = corrView ? cy - gr.getHeight() * 0.5f * v : gr.getBottom() - gr.getHeight() * juce::jlimit (0.0f, 1.0f, v / 60.0f);
                g.setColour (refColour()); g.fillRect (cx - bw * 0.7f, y - 1, bw * 1.4f, 2.0f);
            }
        if (! compact() && ! corrView) for (float v : { 20.0f, 40.0f }) { const float y = gr.getBottom() - gr.getHeight() * v / 60.0f; g.setColour (grid2); g.fillRect (gr.getX(), y, gr.getWidth(), 1.0f); label (g, juce::String ((int) v) + "%", juce::Rectangle<float> (gr.getRight() - 30, y - 12, 30, 12), faint, 9, juce::Justification::centredRight); }
    }
};

//============================================================================== MONO · PHASE
class MonoPhaseView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "WHAT MONO COSTS, PER 1/3 OCTAVE"; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab;
        double pm = 0, plr = 0; int worst = -1;
        for (int b = 2; b < kBands - 1; ++b)
        {
            const auto B = (size_t) b; const float lr = x.midDb[B] - x.monoLoss[B]; if (lr < -85) continue;
            pm += bandPower (x.midDb[B], b); plr += bandPower (lr, b);
            if (lr > -70 && (worst < 0 || x.monoLoss[B] < x.monoLoss[(size_t) worst])) worst = b;
        }
        const float overall = plr > 0 ? (float) pdb (pm / plr) : 0.0f;
        auto col = [] (float l) { return l > -1.5f ? ecg : l > -3.5f ? spo2 : l > -6.0f ? resp : alert; };
        if (compact())
        {
            bigNum (g, num (overall), a.removeFromTop (a.getHeight() * 0.62f), col (overall), std::min (28.0f, a.getHeight() * 0.5f));
            label (g, worst >= 0 ? "dB IN MONO" + dotSep() + hzText (kBandHz[worst]) + " " + num (x.monoLoss[(size_t) worst]) : juce::String ("dB IN MONO"), a.removeFromTop (14));
            return;
        }
        auto row = a.removeFromTop (46);
        auto c1 = row.removeFromLeft (row.getWidth() * 0.5f);
        label (g, "IN MONO, OVERALL", c1.removeFromTop (14)); bigNum (g, num (overall) + " dB", c1, col (overall), 24);
        label (g, "MOST LOST AT", row.removeFromTop (14));
        bigNum (g, worst >= 0 ? hzText (kBandHz[worst]) + "  " + num (x.monoLoss[(size_t) worst]) : juce::String ("--"), row, worst >= 0 ? col (x.monoLoss[(size_t) worst]) : dim, 18);
        a.removeFromTop (4);
        auto events = a.removeFromBottom (std::min (52.0f, a.getHeight() * 0.3f));
        auto ax = a.removeFromBottom (12); bandAxis (g, ax);
        well (g, a); auto gr = a.reduced (6, 6);
        const float bw = gr.getWidth() / kBands * 0.72f;
        for (float v : { -3.0f, -6.0f }) { const float y = gr.getY() + gr.getHeight() * -v / 12.0f; g.setColour (grid2); g.fillRect (gr.getX(), y, gr.getWidth(), 1.0f); label (g, num (v, 0) + " dB", juce::Rectangle<float> (gr.getRight() - 40, y + 1, 40, 12), faint, 9, juce::Justification::centredRight); }
        for (int b = 0; b < kBands; ++b)
        {
            const auto B = (size_t) b; if (x.midDb[B] - x.monoLoss[B] < -85) continue;
            const float l = x.monoLoss[B], h = gr.getHeight() * juce::jlimit (0.0f, 1.0f, -l / 12.0f);
            g.setColour (col (l)); g.fillRoundedRectangle (juce::Rectangle<float> (bandX (gr, (float) b) - bw / 2, gr.getY(), bw, std::max (1.5f, h)), 2);
        }
        // out-of-phase moments, last 60 s
        events.removeFromTop (6); label (g, "OUT OF PHASE, LAST 60 S", events.removeFromTop (12), faint, 9.5f);
        well (g, events);
        const double tNow = eng().now() / eng().sampleRate();
        int recent = 0;
        for (const auto& ev : x.phaseEvents)
        {
            if (ev.t < tNow - 60) continue; ++recent;
            const float ex = events.getX() + events.getWidth() * (float) ((ev.t - (tNow - 60)) / 60.0), ey = events.getBottom() - 3 - (events.getHeight() - 6) * ev.band / (float) (kBands - 1);
            g.setColour (alert); g.fillEllipse (ex - 2.5f, ey - 2.5f, 5, 5);
        }
        if (recent == 0) label (g, "NONE: PHASE IS FINE", events.reduced (8, 0), ecg.withAlpha (0.8f), 10);
    }
};

//============================================================================== BITS · DC · CLIPS
class BitsView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE TECHNICAL CHECKS"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Start the checks again", false); }
    void option (int id) override { if (id == 1) eng().lab.reset(); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; auto& m = eng().meter();
        struct Row { juce::String name, value; int status; };
        std::vector<Row> rows;
        const double dc = std::max (std::abs (x.dcL), std::abs (x.dcR)), dcDb = 20.0 * std::log10 (dc + 1e-12);
        rows.push_back ({ "BIT DEPTH", ! x.sawSignal ? juce::String ("--") : x.floatData ? juce::String ("32-BIT FLOAT") : juce::String (x.bits) + " BITS USED", x.sawSignal && ! x.floatData && x.bits < 16 ? 1 : 0 });
        rows.push_back ({ "DC OFFSET", x.sawSignal ? "L " + num (20.0 * std::log10 (std::abs (x.dcL) + 1e-12)) + dotSep() + "R " + num (20.0 * std::log10 (std::abs (x.dcR) + 1e-12)) + " dB" : juce::String ("--"), dcDb < -60 ? 0 : dcDb < -40 ? 1 : 2 });
        rows.push_back ({ "CLIPPED (3+ SAMPLES AT 0 dB)", juce::String (x.clipRuns), x.clipRuns > 0 ? 2 : 0 });
        rows.push_back ({ "TRUE-PEAK OVERS > " + num (m.ceiling.load()), juce::String (m.overs.load()), m.overs.load() > 0 ? 1 : 0 });
        rows.push_back ({ "SILENCE AT THE START", x.sawSignal ? juce::String (x.leadSilence, 2) + " s" : juce::String ("--"), 0 });
        rows.push_back ({ "SILENT FOR", juce::String (x.tailSilence, 1) + " s", x.sawSignal && x.tailSilence > 2 ? 1 : 0 });
        int issues = 0; for (auto& r : rows) issues += r.status > 0;
        if (compact())
        {
            bigNum (g, issues == 0 ? juce::String ("CLEAN") : juce::String (issues) + (issues == 1 ? " ISSUE" : " ISSUES"), a.removeFromTop (a.getHeight() * 0.62f), issues ? alert : ecg, std::min (22.0f, a.getHeight() * 0.45f));
            label (g, x.floatData ? "32-BIT FLOAT" : x.bits > 0 ? juce::String (x.bits) + " BITS" : juce::String ("BITS --"), a.removeFromTop (14));
            return;
        }
        const float rh = std::min (34.0f, a.getHeight() / (float) rows.size());
        for (auto& r : rows)
        {
            auto line = a.removeFromTop (rh);
            g.setColour (grid2); g.fillRect (line.getX(), line.getBottom() - 1, line.getWidth(), 1.0f);
            statusDot (g, line.removeFromLeft (16), r.status);
            label (g, r.name, line.removeFromLeft (line.getWidth() * 0.55f), dim, 10.5f);
            bigNum (g, r.value, line, r.status ? statusColour (r.status) : text, 14, juce::Justification::centredRight);
        }
    }
};

//============================================================================== STEREO WIDTH
// How much of each 1/3 octave is in the sides (side / (mid + side)), as a line across the spectrum, with the
// reference's beside yours: the STEREO WIDTH graph of TRANSPLANT's METERS, in its colours.
class StereoWidthView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return getWidth() < 300 ? juce::String() : get ("now", 0) ? "NOW, % IN THE SIDES" : "THE SESSION, % IN THE SIDES"; }
    void options (juce::PopupMenu& m) override
    {
        add (m, 1, "The whole session (long-term)", get ("now", 0) == 0); add (m, 2, "Now (the last moments)", get ("now", 0) == 1);
        m.addSeparator(); add (m, 3, "Show the TREE shape (at your width in the mids)", get ("tree", 1) == 1);
    }
    void option (int id) override { if (id == 1) set ("now", 0); if (id == 2) set ("now", 1); if (id == 3) set ("tree", get ("tree", 1) == 1 ? 0 : 1); }
    static juce::Colour cy() { return juce::Colour (0xff2ee6d6); }
    static juce::Colour co() { return juce::Colour (0xffff5a4e); }
    static juce::Colour treeCol() { return juce::Colour (0xffe8c46a); }
    // TREE: the width each band would have with TARE's TREE shape applied to your track, taking the mids (500 Hz - 2 kHz,
    // where TREE leaves the width at 100 %) as they are: the side of each band turned by TREE's gain there (TARE's own EQ)
    static std::array<float, kBands> treeOf (const std::array<float, kBands>& w)
    {
        std::array<float, kBands> out {};
        double r = 0; int n = 0;
        for (int b = 14; b <= 20; ++b) { const double p = juce::jlimit (0.0, 99.0, (double) w[(size_t) b]) / 100.0; r += p / (1.0 - p); ++n; }
        r /= std::max (1, n);                                          // side against middle (energy) in the mids
        tw::Engine e; e.prepare (48000.0); tw::Settings s; s.on = true; tw::treeShape (s); s.floorOn = false; e.set (s); e.process (0.0, 0.0);
        for (int b = 0; b < kBands; ++b) { const double k = e.gainAt (kBandHz[b]), q = k * k * r; out[(size_t) b] = (float) (100.0 * q / (1.0 + q)); }
        return out;
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const bool now = get ("now", 0) == 1, showTree = get ("tree", 1) == 1;
        const auto& w = now ? x.width : x.ltWidth;
        const bool has = x.hasBands;
        const auto* rf = eng().ref();
        // the low end's share in the sides (under 120 Hz): yours, and the reference's
        auto lowShare = [&] (const std::array<float, kBands>& v) { float s = 0; int n = 0; for (int b = 3; b <= 8; ++b) { s += v[(size_t) b]; ++n; } return n ? s / n : 0.0f; };
        if (compact())
        {
            bigNum (g, has ? juce::String (juce::roundToInt (lowShare (w))) + "%" : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.62f), has ? text : dim, std::min (26.0f, a.getHeight() * 0.5f));
            label (g, "LOWS IN THE SIDES", a.removeFromTop (14));
            return;
        }
        {   // the legend, right-aligned as in TRANSPLANT
            auto top = a.removeFromTop (18);
            std::vector<std::pair<juce::Colour, juce::String>> items;
            if (rf != nullptr) items.push_back ({ co(), "REF" });
            if (showTree && has) items.push_back ({ treeCol(), "TREE" });
            items.push_back ({ text, "YOURS" });
            float lx = top.getRight(); auto f = Fonts::get().body (11.0f);
            for (auto& [col, t] : items)
            {
                const float tw = juce::GlyphArrangement::getStringWidth (f, t);
                lx -= tw; g.setFont (f); g.setColour (dim); g.drawText (t, juce::Rectangle<float> (lx, top.getY(), tw + 2, top.getHeight()), juce::Justification::centredLeft);
                lx -= 18; g.setColour (col); g.fillRect (lx, top.getCentreY() - 1, 13.0f, 2.5f); lx -= 14;
            }
        }
        a.removeFromTop (4);
        auto line = a.removeFromBottom (16);
        {   // the verdict: the whole width, yours against the reference's
            auto avg = [&] (const std::array<float, kBands>& v) { float s = 0; int n = 0; for (int b = 9; b <= 28; ++b) { s += v[(size_t) b]; ++n; } return s / n; };
            juce::String t; juce::Colour col = dim;
            if (! has) t = "PLAY YOUR TRACK TO MEASURE";
            else if (rf == nullptr) { t = "ABOVE 120 Hz: " + juce::String (juce::roundToInt (avg (w))) + "% IN THE SIDES  " + U ("\xc2\xb7") + "  LOWS: " + juce::String (juce::roundToInt (lowShare (w))) + "%"; col = text; }
            else
            {
                const float d = avg (w) - avg (rf->width);
                t = std::abs (d) < 3.0f ? juce::String ("AS WIDE AS THE REFERENCE") : (d > 0 ? "WIDER" : "NARROWER") + juce::String (" THAN THE REFERENCE: ") + juce::String (juce::roundToInt (avg (w))) + "% AGAINST " + juce::String (juce::roundToInt (avg (rf->width))) + "% IN THE SIDES";
                col = std::abs (d) < 3.0f ? ecg : resp;
            }
            label (g, t, line, col);
        }
        a.removeFromBottom (2);
        auto r = a.withTrimmedBottom (17);
        // the scale: up to 60% (as in TRANSPLANT), or 30% when both tracks stay narrower, so the lines don't lie flat
        float most = 0; for (int b = 3; b <= 29; ++b) { if (has) most = std::max (most, w[(size_t) b]); if (rf != nullptr) most = std::max (most, rf->width[(size_t) b]); }
        const double f0 = 30, f1 = 20000, top = most < 24.0f ? 30.0 : 60.0;
        auto X = [&] (double f) { return r.getX() + r.getWidth() * (float) (std::log (f / f0) / std::log (f1 / f0)); };
        auto Y = [&] (double pc) { return r.getBottom() - r.getHeight() * (float) (juce::jlimit (0.0, top, pc) / top); };
        g.setColour (juce::Colour (0xff0c1316)); g.fillRoundedRectangle (r.expanded (2), 4);
        // under 120 Hz: where the low end usually stays mono
        g.setColour (cy().withAlpha (0.05f)); g.fillRect (juce::Rectangle<float> (r.getX(), r.getY(), X (120) - r.getX(), r.getHeight()));
        g.setFont (Fonts::get().title (9.5f)); g.setColour (faint); g.drawText ("MONO LOWS", juce::Rectangle<float> (r.getX(), r.getY() + 4, X (120) - r.getX(), 14), juce::Justification::centred);
        g.setFont (Fonts::get().body (10.5f));
        for (double pc : { top / 3.0, top * 2.0 / 3.0 })
        {
            g.setColour (juce::Colour (0xff1c2a30)); g.fillRect (r.getX(), Y (pc), r.getWidth(), 1.0f);
            g.setColour (faint); g.drawText (juce::String ((int) pc) + "%", juce::Rectangle<float> (r.getRight() - 34, Y (pc) - 14, 32, 13), juce::Justification::centredRight);
        }
        g.setColour (dim);
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            if (X (f) < r.getRight() - 12) g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), juce::Rectangle<float> (X (f) - 16, r.getBottom() + 4, 32, 13), juce::Justification::centred);
        // a smooth line through the 1/3 octaves (the bands with sound in them)
        auto curve = [&] (const std::array<float, kBands>& v, const std::array<float, kBands>* level, juce::Colour col, float wd)
        {
            juce::Path p; bool started = false;
            for (int b = 0; b < kBands; ++b)
            {
                const double f = kBandHz[b]; if (f < f0 || f > f1) continue;
                if (level != nullptr && (*level)[(size_t) b] < -100.0f) continue;
                const juce::Point<float> pt (X (f), Y (v[(size_t) b]));
                if (! started) { p.startNewSubPath (pt); started = true; } else p.lineTo (pt);
            }
            if (! started) return;
            g.setColour (col); g.strokePath (p.createPathWithRoundedCorners (12.0f), juce::PathStrokeType (wd, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        if (rf != nullptr) curve (rf->width, &rf->ltMid, co(), 1.6f);
        if (showTree && has)
        {   // TREE, dashed: the shape TARE's TREE would give your track, at your own width in the mids
            const auto tr = treeOf (w);
            juce::Path p; bool started = false;
            for (int b = 0; b < kBands; ++b)
            {   const double f = kBandHz[b]; if (f < f0 || f > f1) continue;
                const juce::Point<float> pt (X (f), Y (tr[(size_t) b])); if (! started) { p.startNewSubPath (pt); started = true; } else p.lineTo (pt); }
            juce::Path d; const float dash[2] = { 5.0f, 4.0f };
            juce::PathStrokeType (1.5f).createDashedStroke (d, p.createPathWithRoundedCorners (12.0f), dash, 2);
            g.setColour (treeCol().withAlpha (0.85f)); g.fillPath (d);
        }
        if (! has) { g.setColour (faint); g.setFont (Fonts::get().body (11.0f)); g.drawText ("play your track to measure", r, juce::Justification::centred); return; }
        curve (w, now ? &x.midDb : &x.ltMid, text, 2.0f);
    }
};

//============================================================================== TONAL BALANCE
class TonalView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return get ("now", 0) ? "NOW, 1/3 OCTAVE" : "THE SESSION, 1/3 OCTAVE"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "The whole session (long-term)", get ("now", 0) == 0); add (m, 2, "Now (the last moments)", get ("now", 0) == 1); }
    void option (int id) override { if (id == 1) set ("now", 0); if (id == 2) set ("now", 1); }
    // TRANSPLANT's colours for this graph
    static juce::Colour cy() { return juce::Colour (0xff2ee6d6); }
    static juce::Colour co() { return juce::Colour (0xffff5a4e); }
    static juce::Colour you() { return juce::Colour (0xff9aa3a8); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); const bool now = get ("now", 0) == 1;
        constexpr int N = 240;
        const bool has = now ? e.lab.hasBands : e.ltN > 30;
        std::vector<float> v; if (has) TonalCurve::make ([&] (int r) { return now ? e.spec4[0][(size_t) r] : e.ltDb (r); }, N, v);
        // the verdict, per 1/3 octave (40 Hz - 16 kHz)
        int inRange = 0, total = 0, worst = -1; float worstD = 0;
        if (has)
            for (int b = 3; b <= 29; ++b)
            {
                const double f = kBandHz[b]; const int i = juce::jlimit (0, N - 1, (int) std::lround (std::log (f / TonalCurve::f0) / std::log (TonalCurve::f1 / TonalCurve::f0) * (N - 1)));
                const float y = v[(size_t) i], l = TonalCurve::lo (f), h = TonalCurve::hi (f); ++total;
                const float d = y > h ? y - h : y < l ? y - l : 0.0f;
                if (d == 0) ++inRange; else if (std::abs (d) > std::abs (worstD)) { worstD = d; worst = b; }
            }
        if (compact())
        {
            bigNum (g, has ? juce::String (inRange) + "/" + juce::String (total) : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.62f), ! has ? dim : inRange == total ? ecg : resp, std::min (26.0f, a.getHeight() * 0.5f));
            label (g, has && worst >= 0 ? regionName (worst) + " " + signedNum (worstD) + " dB" : juce::String ("IN THE EDM RANGE"), a.removeFromTop (14));
            return;
        }
        const auto* rf = e.ref();
        // the legend, right-aligned as in TRANSPLANT
        {
            auto top = a.removeFromTop (18);
            std::vector<std::pair<juce::Colour, juce::String>> items;
            if (rf != nullptr) items.push_back ({ co(), "REF" });
            items.push_back ({ text, "YOURS" }); items.push_back ({ cy().withAlpha (0.5f), "EDM RANGE" });
            float lx = top.getRight();
            auto f = Fonts::get().body (11.0f);
            for (auto& [col, t] : items)
            {
                const float tw = juce::GlyphArrangement::getStringWidth (f, t);
                lx -= tw; g.setFont (f); g.setColour (dim); g.drawText (t, juce::Rectangle<float> (lx, top.getY(), tw + 2, top.getHeight()), juce::Justification::centredLeft);
                lx -= 18; g.setColour (col); g.fillRect (lx, top.getCentreY() - 1, 13.0f, 2.5f); lx -= 14;
            }
        }
        a.removeFromTop (4);
        auto line = a.removeFromBottom (16);
        label (g, ! has ? "PLAY YOUR TRACK TO MEASURE" : worst < 0 ? "EVERY BAND IS INSIDE THE RANGE (A GUIDE, NOT A RULE)"
                    : regionName (worst) + " (" + hzText (kBandHz[worst]) + ") IS " + num (std::abs (worstD)) + " dB " + (worstD > 0 ? "OVER" : "UNDER") + U (" THE RANGE \xc2\xb7 ") + juce::String (inRange) + "/" + juce::String (total) + " BANDS IN",
               line, ! has ? dim : worst < 0 ? ecg : resp);
        a.removeFromBottom (2);
        auto r = a.withTrimmedBottom (17);
        const double f0 = TonalCurve::f0, f1 = TonalCurve::f1, yTop = 40, yBot = -30;
        auto X = [&] (double f) { return r.getX() + r.getWidth() * (float) (std::log (f / f0) / std::log (f1 / f0)); };
        auto Y = [&] (double d) { return r.getY() + r.getHeight() * (float) ((yTop - juce::jlimit (yBot, yTop, d)) / (yTop - yBot)); };
        g.setColour (juce::Colour (0xff0c1316)); g.fillRoundedRectangle (r.expanded (2), 4);
        // regions
        const double edges[5] = { f0, 250, 2000, 6000, f1 };
        const char* names[4] = { "LOW", "LOW-MID", "HIGH-MID", "HIGH" };
        for (int k = 0; k < 4; ++k)
        {
            if (k > 0) { g.setColour (juce::Colour (0xff22323a)); g.fillRect (X (edges[k]), r.getY(), 1.0f, r.getHeight()); }
            g.setFont (Fonts::get().title (11.0f)); g.setColour (dim);
            g.drawText (names[k], juce::Rectangle<float> (X (edges[k]), r.getY() + 4, X (edges[k + 1]) - X (edges[k]), 14), juce::Justification::centred);
        }
        g.setFont (Fonts::get().body (10.5f)); g.setColour (dim);
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), juce::Rectangle<float> (X (f) - 16, r.getBottom() + 4, 32, 13), juce::Justification::centred);
        // the range: layers that narrow towards its middle, so it glows where a track usually sits
        constexpr int M = 120;
        std::array<float, M + 1> bl {}, bh {}, bx {};
        for (int i = 0; i <= M; ++i) { const double f = f0 * std::pow (f1 / f0, i / (double) M); bx[(size_t) i] = X (f); bl[(size_t) i] = TonalCurve::lo (f); bh[(size_t) i] = TonalCurve::hi (f); }
        for (int layer = 0; layer < 6; ++layer)
        {
            const float s = 1.0f - layer * 0.17f;
            juce::Path band;
            for (int i = 0; i <= M; ++i) { const float m = 0.5f * (bl[(size_t) i] + bh[(size_t) i]), h = 0.5f * (bh[(size_t) i] - bl[(size_t) i]) * s; const juce::Point<float> pt (bx[(size_t) i], Y (m + h)); if (i == 0) band.startNewSubPath (pt); else band.lineTo (pt); }
            for (int i = M; i >= 0; --i) { const float m = 0.5f * (bl[(size_t) i] + bh[(size_t) i]), h = 0.5f * (bh[(size_t) i] - bl[(size_t) i]) * s; band.lineTo (bx[(size_t) i], Y (m - h)); }
            band.closeSubPath();
            g.setColour (cy().withAlpha (layer == 0 ? 0.07f : 0.055f)); g.fillPath (band);
            if (layer == 0) { g.setColour (cy().withAlpha (0.28f)); g.strokePath (band, juce::PathStrokeType (1.0f)); }
        }
        auto curve = [&] (const std::vector<float>& c, juce::Colour col, float w)
        {
            juce::Path p;
            for (int i = 0; i < (int) c.size(); ++i) { const juce::Point<float> pt (X (TonalCurve::freqAt (i, (int) c.size())), Y (c[(size_t) i])); if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt); }
            g.setColour (col); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        if (rf != nullptr) { std::vector<float> rv; if (TonalCurve::make ([&] (int k) { return rf->specMid[(size_t) k]; }, N, rv)) curve (rv, co(), 1.6f); }
        if (! has) { g.setColour (faint); g.setFont (Fonts::get().body (11.0f)); g.drawText ("play your track to measure", r, juce::Justification::centred); return; }
        curve (v, text, 2.0f);
    }
};

//============================================================================== TRANSLATE
class TranslateView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "HOW IT PLAYS ON OTHER SYSTEMS (SIMULATED)"; }
    struct Res { const char* name; float level, low; int verdict; };   // 0 full, 1 lighter, 2 via harmonics, 3 gone
    std::vector<Res> results() const
    {
        auto& x = eng().lab; std::vector<Res> out; int n = 0; const Speaker* sp = speakers (n);
        double before = 0, lowB = 0, harm = 0, low2 = 0;
        for (int b = 0; b < kBands; ++b)
        {
            const double p = bandPower (x.ltStereo[(size_t) b], b); before += p;
            if (b >= 2 && b <= 7) lowB += p;
            if (b >= 9 && b <= 15) harm += p;
            if (b >= 3 && b <= 7) low2 += p;
        }
        const float harmToLow = (float) pdb (harm / (low2 + 1e-20));
        for (int s = 0; s < n; ++s)
        {
            double after = 0, lowA = 0;
            for (int b = 0; b < kBands; ++b)
            {
                const double p = bandPower (sp[s].mono ? x.ltMid[(size_t) b] : x.ltStereo[(size_t) b], b) * std::pow (10.0, sp[s].gain (kBandHz[b]) / 10.0);
                after += p; if (b >= 2 && b <= 7) lowA += p;
            }
            const float lv = (float) pdb (after / (before + 1e-20)), lo = (float) pdb (lowA / (lowB + 1e-20));
            out.push_back ({ sp[s].name, lv, lo, lo > -6 ? 0 : lo > -15 ? 1 : harmToLow > -12 ? 2 : 3 });
        }
        return out;
    }
    static const char* verdictText (int v) { const char* t[] = { "FULL LOW END", "LIGHTER LOWS", "BASS HEARD AS HARMONICS", "BASS DISAPPEARS" }; return t[v]; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab;
        if (! x.hasBands) { label (g, "PLAY YOUR TRACK TO MEASURE", a, dim); return; }
        const auto rs = results();
        auto vc = [] (int v) { return v == 0 ? ecg : v == 1 ? spo2 : v == 2 ? resp : alert; };
        if (compact())
        {
            bigNum (g, "PHONE", a.removeFromTop (a.getHeight() * 0.55f), text, std::min (18.0f, a.getHeight() * 0.4f));
            label (g, verdictText (rs[0].verdict), a.removeFromTop (14), vc (rs[0].verdict));
            return;
        }
        auto head = a.removeFromTop (14);
        label (g, "SYSTEM", head.removeFromLeft (80), faint, 9.5f); label (g, "LOWS UNDER 100 Hz", head.removeFromLeft (head.getWidth() * 0.5f), faint, 9.5f); label (g, "LEVEL", head.removeFromLeft (60), faint, 9.5f);
        const float rh = std::min (40.0f, a.getHeight() / (float) rs.size());
        for (auto& r : rs)
        {
            auto line = a.removeFromTop (rh).reduced (0, 3);
            label (g, r.name, line.removeFromLeft (80), text, 11);
            auto bar = line.removeFromLeft (line.getWidth() * 0.5f).reduced (0, rh * 0.25f).withTrimmedRight (10);
            g.setColour (vtc::well); g.fillRoundedRectangle (bar, 3);
            const float f = juce::jlimit (0.0f, 1.0f, (r.low + 40.0f) / 46.0f);
            g.setColour (vc (r.verdict).withAlpha (0.85f)); g.fillRoundedRectangle (bar.withWidth (std::max (3.0f, bar.getWidth() * f)), 3);
            label (g, signedNum (r.low) + " dB", bar.reduced (6, 0), voidc.withAlpha (f > 0.3f ? 0.9f : 0.0f), 9.5f);
            if (f <= 0.3f) label (g, signedNum (r.low) + " dB", bar.withTrimmedLeft (bar.getWidth() * f + 6), dim, 9.5f);
            label (g, signedNum (r.level) + " dB", line.removeFromLeft (60), dim, 10.5f);
            label (g, verdictText (r.verdict), line, vc (r.verdict), 10);
        }
    }
};

//============================================================================== BASS TUNER
class BassTunerView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { const auto k = eng().keyNow; return k.tonic >= 0 ? "AGAINST " + juce::String (keyName (k)) : juce::String ("THE LOW NOTES, IN TUNE?"); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const auto k = eng().keyNow;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (x.bassHz > 0) { shownHz = x.bassHz; heldAt = now; }
        const bool has = shownHz > 0 && now - heldAt < 1500;
        int cents = 0; const juce::String note = has ? noteText (shownHz, &cents) : juce::String ("--");
        const int pc = has ? (((int) std::lround (12.0 * std::log2 (shownHz / 440.0)) + 9) % 12 + 12) % 12 : -1;
        const bool ok = has && inScale (k, pc);
        auto cc = [] (int c) { return std::abs (c) < 10 ? ecg : std::abs (c) < 25 ? resp : alert; };
        if (compact())
        {
            bigNum (g, note, a.removeFromTop (a.getHeight() * 0.62f), has ? (ok ? press : alert) : dim, std::min (28.0f, a.getHeight() * 0.5f));
            label (g, has ? (cents >= 0 ? "+" : "") + juce::String (cents) + U (" ct \xc2\xb7 ") + (ok ? "IN KEY" : "OFF KEY") : juce::String ("BASS"), a.removeFromTop (14), has ? cc (cents) : dim);
            return;
        }
        auto top = a.removeFromTop (std::min (110.0f, a.getHeight() * 0.5f));
        auto left = top.removeFromLeft (top.getWidth() * 0.42f);
        label (g, "BASS NOTE", left.removeFromTop (14));
        bigNum (g, note, left.removeFromTop (48), has ? press : dim, 44);
        label (g, has ? juce::String (shownHz, 1) + " Hz" + dotSep() + (k.tonic < 0 ? juce::String ("KEY: LISTENING") : ok ? "IN THE KEY" : "NOT IN " + juce::String (keyName (k))) : juce::String ("NO STEADY BASS NOTE"), left.removeFromTop (16), has ? (ok ? ecg : alert) : dim, 10.5f);
        // the tuning needle: -50 .. +50 cents
        top.removeFromLeft (10);
        auto meter = top.withTrimmedTop (14).withHeight (std::min (60.0f, top.getHeight() - 14));
        label (g, "TUNING", top.removeFromTop (14));
        well (g, meter);
        const float cx = meter.getCentreX();
        for (int c = -50; c <= 50; c += 10) { const float px = cx + meter.getWidth() * 0.45f * c / 50.0f; g.setColour (c == 0 ? text : grid); g.fillRect (px, meter.getY() + (c == 0 ? 4.0f : 10.0f), 1.0f, meter.getHeight() - (c == 0 ? 8.0f : 20.0f)); }
        g.setColour (ecg.withAlpha (0.12f)); g.fillRect (juce::Rectangle<float> (cx - meter.getWidth() * 0.45f * 0.2f, meter.getY() + 2, meter.getWidth() * 0.45f * 0.4f, meter.getHeight() - 4));
        if (has)
        {
            const float px = cx + meter.getWidth() * 0.45f * juce::jlimit (-50, 50, cents) / 50.0f;
            g.setColour (cc (cents)); g.fillRoundedRectangle (juce::Rectangle<float> (px - 2.5f, meter.getY() + 4, 5, meter.getHeight() - 8), 2);
            label (g, (cents >= 0 ? "+" : "") + juce::String (cents) + " ct", meter.reduced (6, 2), cc (cents), 10.5f, juce::Justification::bottomRight);
        }
        a.removeFromTop (8);
        // the kick's pitch
        auto kr = a.removeFromBottom (20);
        if (x.kickHz > 0)
        {
            int kc = 0; const auto kn = noteText (x.kickHz, &kc); const int kpc = (((int) std::lround (12.0 * std::log2 (x.kickHz / 440.0)) + 9) % 12 + 12) % 12;
            label (g, "KICK  " + kn + "  " + juce::String (x.kickHz, 1) + " Hz  " + (kc >= 0 ? "+" : "") + juce::String (kc) + " ct" + dotSep() + (inScale (k, kpc) ? "IN KEY" : "OFF KEY"), kr, inScale (k, kpc) ? text : resp, 11);
        }
        else label (g, "KICK  --", kr, dim, 11);
        a.removeFromBottom (4);
        // the bass notes of the last ~10 s, by pitch class
        well (g, a); auto gr = a.reduced (6, 4); auto names = gr.removeFromBottom (12);
        float mx = 1e-9f; for (float v : x.bassPc) mx = std::max (mx, v);
        const float cw = gr.getWidth() / 12;
        for (int i = 0; i < 12; ++i)
        {
            const bool sc = inScale (k, i); const float h = gr.getHeight() * x.bassPc[(size_t) i] / mx;
            g.setColour (k.tonic < 0 || sc ? press.withAlpha (i == pc ? 1.0f : 0.6f) : alert.withAlpha (0.8f));
            g.fillRoundedRectangle (juce::Rectangle<float> (gr.getX() + i * cw + cw * 0.18f, gr.getBottom() - h, cw * 0.64f, std::max (1.0f, h)), 2);
            label (g, noteName (i), juce::Rectangle<float> (gr.getX() + i * cw, names.getY(), cw, 12), k.tonic >= 0 && i == k.tonic ? text : sc ? dim : faint, 9, juce::Justification::centred);
        }
    }
    double shownHz = 0, heldAt = 0;
};

//============================================================================== CLASH
class ClashView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE KICK OVER THE BASS, HIT BY HIT"; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab;
        const size_t n = std::min<size_t> (16, x.punches.size());
        float avg = 0; for (size_t i = x.punches.size() - n; i < x.punches.size(); ++i) avg += x.punches[i].db; if (n) avg /= (float) n;
        auto col = [] (float d) { return d >= 6 ? ecg : d >= 3 ? resp : alert; };
        const bool has = n >= 2;
        if (compact())
        {
            bigNum (g, has ? num (avg) : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.62f), has ? col (avg) : dim, std::min (28.0f, a.getHeight() * 0.5f));
            label (g, "dB KICK OVER BASS", a.removeFromTop (14));
            return;
        }
        auto top = a.removeFromTop (56);
        auto l = top.removeFromLeft (top.getWidth() * 0.45f);
        label (g, "KICK OVER THE BASS", l.removeFromTop (14)); bigNum (g, has ? num (avg) + " dB" : juce::String ("--"), l, has ? col (avg) : dim, 30);
        label (g, has ? (avg >= 6 ? "THE KICK CUTS THROUGH" : avg >= 3 ? "SOME MASKING: DUCK THE BASS MORE" : "THEY MASK EACH OTHER: SIDECHAIN, OR CARVE ROOM") : juce::String ("WAITING FOR KICKS"), top.removeFromTop (28), has ? col (avg) : dim, 11);
        juce::String pitch = "--";
        if (x.kickHz > 0 && x.bassHz > 0)
        {
            double d = std::fmod (12.0 * std::log2 (x.bassHz / x.kickHz), 12.0); if (d < -6) d += 12; if (d >= 6) d -= 12;
            pitch = std::abs (d) < 0.35 ? juce::String ("KICK AND BASS ON THE SAME NOTE") : std::abs (d) < 1.5 ? "KICK AND BASS " + juce::String (std::abs (d), 1) + " SEMITONES APART: THEY BEAT"
                  : "KICK " + noteText (x.kickHz) + dotSep() + "BASS " + noteText (x.bassHz);
        }
        label (g, pitch, top, dim, 10.5f);
        a.removeFromTop (6);
        well (g, a); auto gr = a.reduced (6, 6);
        auto Y = [&] (float d) { return gr.getBottom() - gr.getHeight() * juce::jlimit (0.0f, 1.0f, d / 20.0f); };
        for (float v : { 3.0f, 6.0f, 12.0f }) { g.setColour (grid2); g.fillRect (gr.getX(), Y (v), gr.getWidth(), 1.0f); label (g, juce::String ((int) v) + " dB", juce::Rectangle<float> (gr.getRight() - 40, Y (v) - 12, 40, 12), faint, 9, juce::Justification::centredRight); }
        const size_t m = std::min<size_t> (32, x.punches.size()); const float bw = gr.getWidth() / 32.0f;
        for (size_t i = 0; i < m; ++i)
        {
            const float d = x.punches[x.punches.size() - m + i].db, px = gr.getRight() - (m - i) * bw;
            g.setColour (col (d)); g.fillRoundedRectangle (juce::Rectangle<float> (px + bw * 0.15f, Y (d), bw * 0.7f, gr.getBottom() - Y (d)), 2);
        }
    }
};

//============================================================================== ENERGY MAP
class EnergyView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { const int s = (int) (eng().stHist.size() / 10); return "THE SESSION" + dotSep() + juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); const auto& h = e.stHist; const int n = (int) h.size();
        if (++every % 15 == 0 || secs.empty() || n < seenN) secs = findSections (h);   // (the history shrank: RESET)
        seenN = n;
        if (compact())
        {
            bigNum (g, secs.empty() ? juce::String ("--") : secs.back().name, a.removeFromTop (a.getHeight() * 0.62f), resp, std::min (22.0f, a.getHeight() * 0.45f));
            label (g, "SHORT-TERM " + num (e.meter().shortTerm.load()), a.removeFromTop (14));
            return;
        }
        well (g, a); auto gr = a.reduced (6, 4);
        if (n < 20) { label (g, "PLAY YOUR TRACK: THE SECTIONS APPEAR AS IT PLAYS", gr, dim); return; }
        float lo = 0, hi = -70; for (float v : h) if (v > -60) { lo = std::min (lo, v); hi = std::max (hi, v); }
        lo = std::max (lo - 2.0f, hi - 30.0f); hi += 1.5f;
        const int refLen = e.ref() != nullptr ? (int) e.ref()->stHist.size() : 0;
        auto X = [&] (int i) { return gr.getX() + gr.getWidth() * (float) i / (float) std::max ({ n - 1, 600, refLen - 1 }); };
        auto Y = [&] (float v) { return gr.getBottom() - 14 - (gr.getHeight() - 30) * juce::jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)); };
        // sections
        for (size_t i = 0; i < secs.size(); ++i)
        {
            const auto& s = secs[i]; auto r = juce::Rectangle<float> (X (s.a), gr.getY(), X (s.b) - X (s.a), gr.getHeight());
            g.setColour (s.high ? pulse.withAlpha (0.10f) : s.name == "BUILD" ? resp.withAlpha (0.07f) : juce::Colours::transparentBlack); g.fillRect (r);
            g.setColour (grid); g.fillRect (r.getX(), r.getY(), 1.0f, r.getHeight());
            label (g, s.name, r.withHeight (14).reduced (4, 0), s.high ? pulse : s.name == "BUILD" ? resp : dim, 9.5f);
        }
        // the low end's share, as a floor
        auto& ls = e.lab.lowShare; const int m = std::min ((int) ls.size(), n);
        if (m > 2)
        {
            juce::Path f; f.startNewSubPath (X (n - m), gr.getBottom());
            for (int i = 0; i < m; ++i) f.lineTo (X (n - m + i), gr.getBottom() - 12 * juce::jlimit (0.0f, 1.0f, ls[ls.size() - m + (size_t) i] * 1.5f));
            f.lineTo (X (n - 1), gr.getBottom()); f.closeSubPath();
            g.setColour (pulse.withAlpha (0.35f)); g.fillPath (f);
        }
        if (const auto* rf = e.ref(); rf != nullptr && rf->stHist.size() > 10)
        {
            const int rn = (int) rf->stHist.size(); const float span = (float) std::max ({ n - 1, 600, rn - 1 });
            juce::Path rp; bool st = false;
            for (int i = 0; i < rn; i += 2) { const float v = rf->stHist[(size_t) i]; if (v < -60) { st = false; continue; } const float px = gr.getX() + gr.getWidth() * i / span; if (! st) { rp.startNewSubPath (px, Y (v)); st = true; } else rp.lineTo (px, Y (v)); }
            dashed (g, rp, refColour().withAlpha (0.8f), 1.2f);
            label (g, "REF", juce::Rectangle<float> (gr.getRight() - 40, gr.getY() + 2, 36, 12), refColour(), 9, juce::Justification::centredRight);
        }
        juce::Path p; bool started = false;
        for (int i = 0; i < n; ++i) { const float v = h[(size_t) i]; if (v < -60) { started = false; continue; } if (! started) { p.startNewSubPath (X (i), Y (v)); started = true; } else p.lineTo (X (i), Y (v)); }
        juce::Path fill (p); fill.lineTo (X (n - 1), gr.getBottom() - 14); fill.lineTo (X (0), gr.getBottom() - 14); fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (resp.withAlpha (0.25f), 0, gr.getY(), resp.withAlpha (0.0f), 0, gr.getBottom(), false)); g.fillPath (fill);
        g.setColour (resp); g.strokePath (p, juce::PathStrokeType (1.6f));
        if (h.back() > -60) { g.setColour (juce::Colours::white); g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre ({ X (n - 1), Y (h.back()) })); }
    }
    std::vector<Section> secs; int every = 0, seenN = 0;
};

//============================================================================== RECORD · CLIP
class RecordView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE LAST 60 S, ALWAYS"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Show the clips folder", false); }
    void option (int id) override { if (id == 1) folder().startAsProcess(); }
    static juce::File folder() { auto f = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("VITALS Clips"); f.createDirectory(); return f; }
    void update()
    {
        auto& x = eng().lab; const double fs = eng().sampleRate(); if (fs <= 0) return;
        const juce::int64 chunk = std::max<juce::int64> (1, (juce::int64) (fs / 100)), size = (juce::int64) x.recL.size();
        if (size == 0) return;
        if (envMax.empty()) { envMax.assign (6000, 0.0f); envMin.assign (6000, 0.0f); }
        if (x.recW - envAt > size) envAt = x.recW - size;
        while (envAt + chunk <= x.recW)
        {
            float lo = 0, hi = 0;
            for (juce::int64 i = envAt; i < envAt + chunk; ++i) { const auto k = (size_t) (i % size); const float m = 0.5f * (x.recL[k] + x.recR[k]); lo = std::min (lo, m); hi = std::max (hi, m); }
            const auto c = (size_t) ((envAt / chunk) % 6000); envMin[c] = lo; envMax[c] = hi; envAt += chunk;
        }
    }
    void save (double s)
    {
        const auto f = folder().getNonexistentChildFile ("VITALS " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S") + " (" + juce::String ((int) s) + " s)", ".wav");
        msg = eng().lab.writeClip (f, s) ? "SAVED: " + f.getFileName() : juce::String ("COULDN'T SAVE THE CLIP"); msgAt = juce::Time::getMillisecondCounterHiRes();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { ModuleView::mouseDown (e); return; }
        for (int i = 0; i < 3; ++i) if (pills[i].contains (e.position)) { const double s[] = { 10, 30, 60 }; save (s[i]); return; }
        dragOk = waveArea.contains (e.position);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragOk || e.getDistanceFromDragStart() < 6) return;
        dragOk = false;
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("VITALS clip " + juce::Time::getCurrentTime().formatted ("%H%M%S") + ".wav");
        if (eng().lab.writeClip (f, 30)) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        update();
        if (! compact())
        {
            auto top = a.removeFromTop (26);
            const char* names[] = { "SAVE 10 S", "SAVE 30 S", "SAVE 60 S" };
            for (int i = 2; i >= 0; --i)
            {
                pills[i] = top.removeFromRight (82).reduced (3, 2);
                g.setColour (pills[i].contains (mouse) ? ecg.withAlpha (0.22f) : vtc::well); g.fillRoundedRectangle (pills[i], 6);
                g.setColour (ecg.withAlpha (0.6f)); g.drawRoundedRectangle (pills[i], 6, 1);
                label (g, names[i], pills[i], ecg, 10, juce::Justification::centred);
            }
            g.setColour (alert); g.fillEllipse (top.removeFromLeft (14).withSizeKeepingCentre (8, 8));
            const bool fresh = msg.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() - msgAt < 6000;
            label (g, fresh ? msg : juce::String ("DRAG THE WAVE INTO YOUR DAW (THE LAST 30 S)"), top, fresh ? ecg : dim, 10.5f);
            a.removeFromTop (6);
            well (g, a);
        }
        waveArea = a;
        auto gr = a.reduced (compact() ? 0.0f : 6.0f, compact() ? 0.0f : 4.0f);
        const double fs = eng().sampleRate(); if (fs <= 0 || envMax.empty()) return;
        const juce::int64 chunk = std::max<juce::int64> (1, (juce::int64) (fs / 100)), newest = envAt / chunk;
        const int w = std::max (1, (int) gr.getWidth()); const float cy = gr.getCentreY(), hh = gr.getHeight() * 0.48f;
        juce::Path p;
        for (int px = 0; px < w; ++px)
        {
            const juce::int64 c0 = newest - 6000 + (juce::int64) px * 6000 / w, c1 = newest - 6000 + (juce::int64) (px + 1) * 6000 / w;
            float lo = 0, hi = 0; for (juce::int64 c = std::max (c0, (juce::int64) 0); c < c1; ++c) { lo = std::min (lo, envMin[(size_t) (c % 6000)]); hi = std::max (hi, envMax[(size_t) (c % 6000)]); }
            g.setColour ((px >= w - w / 2) ? ecg.withAlpha (0.85f) : ecg.withAlpha (0.4f));
            g.fillRect (gr.getX() + (float) px, cy - hi * hh, 1.0f, std::max (1.0f, (hi - lo) * hh));
        }
        if (! compact())
            for (int s : { 10, 30 }) { const float px = gr.getRight() - gr.getWidth() * s / 60.0f; g.setColour (text.withAlpha (0.3f)); g.fillRect (px, gr.getY(), 1.0f, gr.getHeight()); label (g, minus() + juce::String (s) + " s", juce::Rectangle<float> (px + 3, gr.getY(), 40, 12), dim, 9); }
    }
    std::vector<float> envMin, envMax; juce::int64 envAt = 0;
    juce::Rectangle<float> pills[3], waveArea; bool dragOk = false; juce::String msg; double msgAt = 0;
};

//============================================================================== LAB: TERRAIN
class TerrainView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE SPECTROGRAM AS A LANDSCAPE"; }
    void options (juce::PopupMenu& m) override
    {
        const char* sp[] = { "Slow (6 lines a second)", "Medium (12)", "Fast (20)" }; for (int i = 0; i < 3; ++i) add (m, 10 + i, sp[i], get ("speed", 1) == i);
        add (m, 1, "Solid (else see-through lines)", get ("solid", 1) == 1);
    }
    void option (int id) override { if (id >= 10 && id < 13) set ("speed", id - 10); if (id == 1) set ("solid", 1 - get ("solid", 1)); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng();
        if (! compact()) { g.setColour (juce::Colour (0xff030406)); g.fillRoundedRectangle (a, 6); }
        g.setGradientFill (juce::ColourGradient (resp.withAlpha (0.10f), a.getCentreX(), a.getY() + a.getHeight() * 0.3f, juce::Colours::transparentBlack, a.getCentreX(), a.getBottom(), true));
        g.fillRect (a);
        if (e.sgWritten < 4) return;
        const double lps[] = { 6, 12, 20 }; const int step = std::max (1, (int) std::lround (e.colsPerSec / lps[get ("speed", 1)]));
        const int L = compact() ? 18 : 46, P = compact() ? 70 : 120;
        const juce::int64 newest = e.sgWritten - 1, cN = newest - (newest % step);
        const auto& lut = heat(); const bool solid = get ("solid", 1) == 1;
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (a.toNearestInt());
        // the rows each point covers (log frequency, 30 Hz - 16 kHz)
        std::vector<int> rows ((size_t) P + 1);
        for (int i = 0; i <= P; ++i) rows[(size_t) i] = juce::jlimit (0, Engine::kRows - 1, (int) Engine::hzRow (30.0 * std::pow (16000.0 / 30.0, i / (double) P)));
        for (int li = L - 1; li >= 0; --li)
        {
            const juce::int64 col = cN - (juce::int64) li * step;
            if (col < std::max<juce::int64> (0, e.sgWritten - Engine::kCols + 1)) continue;
            const float d = li / (float) (L - 1), sx = 1.0f - 0.5f * d;
            const float baseY = a.getBottom() - a.getHeight() * 0.06f - d * a.getHeight() * 0.56f, amp = a.getHeight() * 0.42f * (1.0f - 0.45f * d);
            const auto* c = e.sgCol (col);
            juce::Path p; float meanT = 0;
            for (int i = 0; i < P; ++i)
            {
                int v = 0; for (int r = rows[(size_t) i]; r <= std::max (rows[(size_t) i], rows[(size_t) i + 1] - 1); ++r) v = std::max (v, (int) c[r]);
                const double f = 30.0 * std::pow (16000.0 / 30.0, (i + 0.5) / P);
                const float dbv = v * 0.5f - 127.5f + 3.0f * (float) std::log2 (f / 1000.0);
                const float t = std::pow (juce::jlimit (0.0f, 1.0f, (dbv + 90.0f) / 78.0f), 1.5f); meanT += t;
                const float px = a.getCentreX() + (i / (float) (P - 1) - 0.5f) * a.getWidth() * 0.94f * sx, py = baseY - t * amp;
                if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
            }
            meanT /= P;
            if (solid)
            {
                juce::Path f (p); f.lineTo (a.getCentreX() + 0.47f * a.getWidth() * sx, baseY + 2); f.lineTo (a.getCentreX() - 0.47f * a.getWidth() * sx, baseY + 2); f.closeSubPath();
                g.setColour (juce::Colour (0xff030406)); g.fillPath (f);
            }
            auto lc = [&] (float v) { const auto q = lut[(size_t) juce::jlimit (0, 255, (int) (255 * v))]; return juce::Colour (q.getRed(), q.getGreen(), q.getBlue()).withAlpha (1.0f - 0.8f * d); };
            juce::ColourGradient lg (lc (0.95f), 0, baseY - amp * 0.8f, lc (0.45f), 0, baseY, false); lg.addColour (0.5, lc (0.72f));
            juce::ignoreUnused (meanT); g.setGradientFill (lg);
            g.strokePath (p, juce::PathStrokeType (li == 0 ? 1.8f : 1.0f));
        }
    }
};

//============================================================================== LAB: GALAXY
class GalaxyView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "STEREO AS A PARTICLE FIELD, BY BAND"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Slow spin", get ("spin", 1) == 1); }
    void option (int id) override { if (id == 1) set ("spin", 1 - get ("spin", 1)); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab;
        const float side = std::min (a.getWidth(), a.getHeight());
        auto sq = a.withSizeKeepingCentre (side, side);
        const int px = std::max (8, (int) (side * std::min (2.0f, scale (g))));
        if (img.getWidth() != px) { img = juce::Image (juce::Image::ARGB, px, px, true, juce::SoftwareImageType()); last = x.gW - 2048; stars.clear(); juce::Random r (7); for (int i = 0; i < 90; ++i) stars.push_back ({ r.nextFloat(), r.nextFloat(), r.nextFloat() }); }
        const double tsec = juce::Time::getMillisecondCounterHiRes() / 1000.0, th = get ("spin", 1) ? tsec * 0.12 : 0.0;
        const float cs = (float) std::cos (th), sn = (float) std::sin (th);
        {
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < px; ++y) for (int xx = 0; xx < px; ++xx)
            {
                auto* p = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (xx, y));
                if (p->getAlpha()) { const float k = 0.84f; *p = juce::PixelARGB ((juce::uint8) (p->getAlpha() * k), (juce::uint8) (p->getRed() * k), (juce::uint8) (p->getGreen() * k), (juce::uint8) (p->getBlue() * k)); }
            }
            const juce::Colour cols[3] = { pulse, ecg, spo2 }; const float gain[3] = { 1.2f, 2.5f, 6.0f };
            const float R = px * 0.5f; const int add = juce::jlimit (60, 200, (int) (60.0f * (px / 300.0f) * (px / 300.0f))), dot = px > 500 ? 2 : 1;
            for (juce::int64 i = std::max (last, x.gW - 2048); i < x.gW; ++i)
            {
                const auto k = (size_t) (i & (Lab::kG - 1));
                for (int b = 0; b < 3; ++b)
                {
                    const float L = x.gL[(size_t) b][k] * gain[b], Rr = x.gR[(size_t) b][k] * gain[b];
                    float sx = (L - Rr) * 0.7071f, sy = (L + Rr) * 0.7071f; const float r = std::sqrt (sx * sx + sy * sy);
                    if (r < 1e-5f) continue;
                    const float s = 0.68f * std::sqrt (r) / r; sx *= s; sy *= s;   // soft: loud peaks still fit
                    const float rx = sx * cs - sy * sn, ry = sx * sn + sy * cs;
                    const int ix = (int) (R + rx * R * 0.92f), iy = (int) (R - ry * R * 0.92f);
                    auto addc = [] (int v, int d) { return (juce::uint8) std::min (255, v + d); };
                    const auto& c = cols[b];
                    for (int dy = 0; dy < dot; ++dy) for (int dx = 0; dx < dot; ++dx)
                    {
                        if (ix + dx < 0 || iy + dy < 0 || ix + dx >= px || iy + dy >= px) continue;
                        auto* p = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (ix + dx, iy + dy));
                        *p = juce::PixelARGB (addc (p->getAlpha(), add), addc (p->getRed(), c.getRed() * add / 255), addc (p->getGreen(), c.getGreen() * add / 255), addc (p->getBlue(), c.getBlue() * add / 255));
                    }
                }
            }
            last = x.gW;
        }
        g.setColour (juce::Colour (0xff030406)); g.fillRoundedRectangle (a, compact() ? 0.0f : 6.0f);
        for (auto& s : stars) { g.setColour (text.withAlpha (0.08f + 0.25f * s[2])); g.fillEllipse (a.getX() + s[0] * a.getWidth(), a.getY() + s[1] * a.getHeight(), 1.5f, 1.5f); }
        g.setOpacity (0.45f); g.drawImage (img, sq.expanded (side * 0.02f), juce::RectanglePlacement::stretchToFit);   // a soft halo
        g.setOpacity (1.0f); g.drawImage (img, sq, juce::RectanglePlacement::stretchToFit);
        if (! compact()) label (g, U ("LOWS \xc2\xb7 MIDS \xc2\xb7 HIGHS"), a.removeFromBottom (14).reduced (6, 0), faint, 9.5f);
    }
    juce::Image img; juce::int64 last = 0; std::vector<std::array<float, 3>> stars;
};

//============================================================================== LAB: AURA
class AuraView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "A COLOUR FIELD FOR VIDEO BACKGROUNDS"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Show BPM and key", get ("text", 1) == 1); }
    void option (int id) override { if (id == 1) set ("text", 1 - get ("text", 1)); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); auto& x = e.lab;
        const double t = juce::Time::getMillisecondCounterHiRes() / 1000.0, tNow = e.now() / e.sampleRate();
        auto lvl = [] (float p, float floorDb) { return juce::jlimit (0.0f, 1.0f, (10.0f * std::log10 (p + 1e-12f) - floorDb) / 30.0f); };
        const float lb = lvl (x.eLow, -42), mb = lvl (x.eMid, -45), hb = lvl (x.eHigh, -55);
        float flash = 0; if (! e.kicks.empty()) flash = (float) std::exp (-std::max (0.0, tNow - e.kicks.back().first) / 0.14);
        sm[0] += 0.25f * (lb - sm[0]); sm[1] += 0.2f * (mb - sm[1]); sm[2] += 0.2f * (hb - sm[2]);
        juce::Graphics::ScopedSaveState ss (g);
        if (! compact()) { juce::Path clip; clip.addRoundedRectangle (a, 6); g.reduceClipRegion (clip); }
        g.setColour (voidc); g.fillRect (a);
        const float bright = juce::jlimit (0.0f, 1.0f, (x.centroid - 800.0f) / 4000.0f);
        const juce::Colour cols[3] = { pulse, ecg.interpolatedWith (spo2, bright), spo2.interpolatedWith (press, 0.4f) };
        const float W = a.getWidth(), H = a.getHeight(), M = std::max (W, H);
        for (int b = 0; b < 3; ++b)
        {
            const float ph = b * 2.1f;
            const float cx = a.getX() + W * (0.5f + 0.30f * (float) std::sin (t * (0.13 + 0.05 * b) + ph)), cy = a.getY() + H * (0.5f + 0.30f * (float) std::cos (t * (0.11 + 0.04 * b) + ph * 1.3));
            const float rad = M * (0.22f + 0.30f * sm[b] + (b == 0 ? 0.12f * flash : 0.0f));
            juce::ColourGradient gr (cols[b].withAlpha (0.10f + 0.45f * sm[b] * sm[b] + (b == 0 ? 0.3f * flash : 0.0f)), cx, cy, cols[b].withAlpha (0.0f), cx + rad, cy, true);
            gr.addColour (0.45, cols[b].withAlpha (0.05f + 0.18f * sm[b] * sm[b]));
            g.setGradientFill (gr); g.fillRect (a);
        }
        // the kick: a ring from the centre
        if (flash > 0.02f)
        {
            const float r = M * (0.15f + 0.5f * (1.0f - flash));
            g.setColour (pulse.withAlpha (0.5f * flash)); g.drawEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (a.getCentre()), 2.0f + 6.0f * flash);
        }
        if (get ("text", 1) && ! compact())
        {
            const float bpm = e.bpm();
            bigNum (g, bpm > 0 ? juce::String (juce::roundToInt (bpm)) : juce::String ("--"), a.reduced (16, 12).removeFromBottom (40), text.withAlpha (0.9f), 34);
            label (g, juce::String (keyName (e.keyNow)) + dotSep() + juce::String (camelot (e.keyNow)), a.reduced (16, 12).removeFromBottom (40), text.withAlpha (0.8f), 13, juce::Justification::bottomRight);
        }
    }
    float sm[3] {};
};

//============================================================================== LAB: PHOSPHOR
class PhosphorView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "XY SCOPE WITH CRT GLOW"; }
    void options (juce::PopupMenu& m) override { add (m, 1, "Mid/side (else L against R)", get ("ms", 1) == 1); const char* p[] = { "Short afterglow", "Long afterglow" }; for (int i = 0; i < 2; ++i) add (m, 10 + i, p[i], get ("glow", 1) == i); }
    void option (int id) override { if (id == 1) set ("ms", 1 - get ("ms", 1)); if (id >= 10 && id < 12) set ("glow", id - 10); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng();
        const float side = std::min (a.getWidth(), a.getHeight()); auto sq = a.withSizeKeepingCentre (side, side);
        const int px = std::max (8, (int) (side * std::min (2.0f, scale (g))));
        if (img.getWidth() != px) { img = juce::Image (juce::Image::ARGB, px, px, true, juce::SoftwareImageType()); last = e.scWritten - 2048; }
        {
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
            const float k = get ("glow", 1) ? 0.84f : 0.70f;
            for (int y = 0; y < px; ++y) for (int xx = 0; xx < px; ++xx) { auto* p = reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (xx, y)); if (p->getAlpha()) *p = juce::PixelARGB ((juce::uint8) (p->getAlpha() * k), (juce::uint8) (p->getRed() * k), (juce::uint8) (p->getGreen() * k), (juce::uint8) (p->getBlue() * k)); }
        }
        {
            juce::Graphics ig (img); juce::Path p; const float R = px * 0.5f; const bool ms = get ("ms", 1) == 1;
            const juce::int64 from = std::max (last, e.scWritten - 2048);
            for (juce::int64 i = from; i < e.scWritten; ++i)
            {
                const float L = e.scL[(size_t) (i & (Engine::kScope - 1))], Rr = e.scR[(size_t) (i & (Engine::kScope - 1))];
                const float xx = ms ? (L - Rr) * 0.7071f : L, yy = ms ? (L + Rr) * 0.7071f : Rr;
                const float X = R + juce::jlimit (-1.2f, 1.2f, xx) * R * 0.75f, Y = R - juce::jlimit (-1.2f, 1.2f, yy) * R * 0.75f;
                if (i == from) p.startNewSubPath (X, Y); else p.lineTo (X, Y);
            }
            ig.setColour (juce::Colour (0xff7dffb6).withAlpha (0.28f)); ig.strokePath (p, juce::PathStrokeType (1.1f * px / side));
            last = e.scWritten;
        }
        g.setColour (juce::Colour (0xff020805)); g.fillRoundedRectangle (a, compact() ? 0.0f : 6.0f);
        {   // the graticule
            g.setColour (ecg.withAlpha (0.10f));
            for (int i = 1; i < 8; ++i) { g.fillRect (sq.getX() + sq.getWidth() * i / 8, sq.getY(), 1.0f, sq.getHeight()); g.fillRect (sq.getX(), sq.getY() + sq.getHeight() * i / 8, sq.getWidth(), 1.0f); }
        }
        // glow: a small copy, stretched smooth, under the sharp trace
        glow = img.rescaled (std::max (4, px / 6), std::max (4, px / 6), juce::Graphics::mediumResamplingQuality);
        g.setOpacity (0.9f); g.drawImage (glow, sq.expanded (side * 0.03f), juce::RectanglePlacement::stretchToFit);
        g.setOpacity (1.0f); g.drawImage (img, sq, juce::RectanglePlacement::stretchToFit);
        {   // scanlines
            juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (a.toNearestInt());
            g.setColour (juce::Colours::black.withAlpha (0.18f)); for (float y = a.getY(); y < a.getBottom(); y += 3) g.fillRect (a.getX(), y, a.getWidth(), 1.0f);
        }
    }
    juce::Image img, glow; juce::int64 last = 0;
};

//============================================================================== LAB: GROOVE
class GrooveView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return eng().lab.gridFromDaw ? "AGAINST YOUR DAW'S 1/16 GRID" : "AGAINST THE DETECTED 1/16 GRID"; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const bool has = x.hits.size() >= 8;
        const juce::String push = has ? signedNum (x.pushMs) + " ms" : juce::String ("--");
        const juce::String pushWord = ! has ? juce::String() : std::abs (x.pushMs) < 1.5f ? " (ON THE GRID)" : x.pushMs < 0 ? " (AHEAD)" : " (BEHIND)";
        if (compact())
        {
            bigNum (g, has ? num (x.swing, 0) + "%" : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.62f), press, std::min (26.0f, a.getHeight() * 0.5f));
            label (g, "SWING" + dotSep() + push, a.removeFromTop (14));
            return;
        }
        auto row = a.removeFromTop (52); const float cw = row.getWidth() / 3;
        auto cell = [&] (const juce::String& n, const juce::String& v, juce::Colour c, float h) { auto r = row.removeFromLeft (cw); label (g, n, r.removeFromTop (14)); bigNum (g, v, r, c, h); };
        cell ("SWING", has ? num (x.swing, 0) + "%" : "--", press, 28);
        cell ("PUSH" + pushWord, push, text, 18);
        cell ("SPREAD", has ? num (x.spreadMs) + " ms" : "--", x.spreadMs < 4 ? ecg : x.spreadMs < 10 ? resp : alert, 18);
        a.removeFromTop (4);
        auto names = a.removeFromBottom (12);
        well (g, a); auto gr = a.reduced (6, 6);
        auto Y = [&] (float ms) { return gr.getCentreY() - gr.getHeight() * 0.5f * juce::jlimit (-1.0f, 1.0f, ms / 40.0f); };
        const float sw = gr.getWidth() / 16;
        for (int s = 0; s < 16; ++s)
        {
            if (s % 4 == 0) { g.setColour (press.withAlpha (0.06f)); g.fillRect (gr.getX() + s * sw, gr.getY(), sw, gr.getHeight()); }
            g.setColour (grid2); g.fillRect (gr.getX() + s * sw, gr.getY(), 1.0f, gr.getHeight());
            label (g, juce::String (s / 4 + 1) + (s % 4 ? "." + juce::String (s % 4 + 1) : juce::String()), juce::Rectangle<float> (gr.getX() + s * sw, names.getY(), sw, 12), s % 4 ? faint : dim, 8.5f, juce::Justification::centred);
        }
        g.setColour (text.withAlpha (0.35f)); g.fillRect (gr.getX(), gr.getCentreY(), gr.getWidth(), 1.0f);
        for (float ms : { -20.0f, 20.0f }) { g.setColour (grid2); g.fillRect (gr.getX(), Y (ms), gr.getWidth(), 1.0f); label (g, (ms > 0 ? "+" : minus()) + juce::String ((int) std::abs (ms)) + " ms " + (ms > 0 ? "LATE" : "EARLY"), juce::Rectangle<float> (gr.getRight() - 90, Y (ms) - 12, 90, 12), faint, 9, juce::Justification::centredRight); }
        const int n = (int) x.hits.size();
        for (int i = 0; i < n; ++i)
        {
            const auto& h = x.hits[(size_t) i]; const float age = (n - 1 - i) / (float) std::max (1, n - 1);
            const float cx = gr.getX() + ((h.step % 16) + (h.low ? 0.38f : 0.62f)) * sw, cy = Y (h.offMs), r = h.low ? 4.5f : 3.0f;
            g.setColour ((h.low ? pulse : spo2).withAlpha (1.0f - 0.8f * age)); g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
        }
    }
};

//============================================================================== LAB: DNA
class DnaView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE WHOLE SESSION AS ONE IMAGE"; }
    void options (juce::PopupMenu& m) override
    {
        const char* r[] = { "Rows of 30 seconds", "Rows of 60 seconds" }; for (int i = 0; i < 2; ++i) add (m, 10 + i, r[i], get ("row", 0) == i);
        add (m, 1, "Save as a PNG (square, 2160 px)", false);
    }
    void option (int id) override
    {
        if (id >= 10 && id < 12) set ("row", id - 10);
        if (id == 1)
        {
            juce::Image im (juce::Image::ARGB, 2160, 2160, true);
            { juce::Graphics g (im); g.fillAll (voidc); paintDna (g, juce::Rectangle<float> (120, 200, 1920, 1760), eng().lab.dna, 120);
              auto mark = vBeat (juce::Rectangle<float> (120, 90, 120, 78)); g.setColour (pulse); g.strokePath (mark, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
              g.setFont (Fonts::get().logo (64)); g.setColour (text); g.drawText ("VITALS  DNA", juce::Rectangle<float> (270, 90, 1200, 78), juce::Justification::centredLeft);
              g.setFont (Fonts::get().body (30)); g.setColour (dim); g.drawText (juce::String (keyName (eng().keyAll)) + "   " + juce::String (juce::roundToInt (eng().bpm())) + " BPM   " + num (eng().meter().integrated.load()) + " LUFS", juce::Rectangle<float> (120, 2000, 1920, 60), juce::Justification::centredLeft); }
            auto dir = juce::File::getSpecialLocation (juce::File::userPicturesDirectory).getChildFile ("VITALS"); dir.createDirectory();
            const auto f = dir.getNonexistentChildFile ("VITALS DNA " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S"), ".png");
            juce::FileOutputStream os (f); if (os.openedOk()) { juce::PNGImageFormat().writeImageToStream (im, os); savedTo = f.getFileName(); savedAt = juce::Time::getMillisecondCounterHiRes(); }
        }
    }
    static void paintDna (juce::Graphics& g, juce::Rectangle<float> a, const std::vector<Lab::Dna>& d, int perRow)
    {
        const int n = (int) d.size(); if (n == 0) return;
        const int rows = std::max (1, (n + perRow - 1) / perRow);
        const float cw = a.getWidth() / perRow, rh = std::min (a.getHeight() / rows, a.getWidth() / perRow * 10.0f);
        for (int i = 0; i < n; ++i)
        {
            const int r = i / perRow, c = i % perRow;
            const float cx = a.getX() + (c + 0.5f) * cw, cy = a.getY() + (r + 0.5f) * rh;
            const float lv = juce::jlimit (0.0f, 1.0f, (10.0f * std::log10 (d[(size_t) i].loud + 1e-12f) + 50.0f) / 44.0f);
            const float h = std::max (1.0f, rh * 0.92f * lv);
            g.setColour (bandMix (d[(size_t) i].lo, d[(size_t) i].mi, d[(size_t) i].hi, 1.2f, 4.0f).withAlpha (0.35f + 0.65f * lv));
            g.fillRoundedRectangle (juce::Rectangle<float> (cx - cw * 0.36f, cy - h / 2, cw * 0.72f, h), std::min (cw * 0.36f, 2.0f));
        }
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& d = eng().lab.dna;
        if (compact())
        {
            const int n = std::min ((int) d.size(), 160);
            std::vector<Lab::Dna> tail (d.end() - n, d.end());
            paintDna (g, a, tail, 160); return;
        }
        auto line = a.removeFromBottom (14);
        const bool fresh = savedTo.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() - savedAt < 6000;
        label (g, fresh ? "SAVED TO PICTURES/VITALS: " + savedTo : juce::String ("EACH LINE 0.25 S: HEIGHT LOUDNESS, COLOUR LOWS / MIDS / HIGHS. RIGHT-CLICK TO SAVE"), line, fresh ? ecg : faint, 9.5f);
        a.removeFromBottom (4);
        paintDna (g, a, d, get ("row", 0) ? 240 : 120);
    }
    juce::String savedTo; double savedAt = 0;
};
}

std::unique_ptr<ModuleView> createModule2 (int t, ModCtx& c, int slot)
{
    switch (t)
    {
        case mDynamics:    return std::make_unique<DynamicsView> (t, c, slot);
        case mStereoBands: return std::make_unique<StereoBandsView> (t, c, slot);
        case mStereoWidth: return std::make_unique<StereoWidthView> (t, c, slot);
        case mMonoPhase:   return std::make_unique<MonoPhaseView> (t, c, slot);
        case mBits:        return std::make_unique<BitsView> (t, c, slot);
        case mTonal:       return std::make_unique<TonalView> (t, c, slot);
        case mTranslate:   return std::make_unique<TranslateView> (t, c, slot);
        case mBassTuner:   return std::make_unique<BassTunerView> (t, c, slot);
        case mClash:       return std::make_unique<ClashView> (t, c, slot);
        case mEnergy:      return std::make_unique<EnergyView> (t, c, slot);
        case mRecord:      return std::make_unique<RecordView> (t, c, slot);
        case mTerrain:     return std::make_unique<TerrainView> (t, c, slot);
        case mGalaxy:      return std::make_unique<GalaxyView> (t, c, slot);
        case mAura:        return std::make_unique<AuraView> (t, c, slot);
        case mPhosphor:    return std::make_unique<PhosphorView> (t, c, slot);
        case mGroove:      return std::make_unique<GrooveView> (t, c, slot);
        case mDna:         return std::make_unique<DnaView> (t, c, slot);
        default:           return createModule3 (t, c, slot);
    }
}
}
