// VITALS: the MIXING and MUSIC modules, and the sub cone
#include "ModHelpers.h"
#include "Link.h"

namespace vt
{
using namespace ui;

namespace
{
juce::String U (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
juce::String dotSep() { return U ("  \xc2\xb7  "); }
bool inKey (const Key& k, int pc)
{
    if (k.tonic < 0) return true;
    static const int mi[] = { 0, 2, 3, 5, 7, 8, 10 }, ma[] = { 0, 2, 4, 5, 7, 9, 11 };
    const int d = ((pc - k.tonic) % 12 + 12) % 12;
    for (int i = 0; i < 7; ++i) if ((k.minor ? mi : ma)[i] == d) return true;
    return false;
}
juce::Colour lutColour (const std::array<juce::PixelARGB, 256>& lut, float t) { const auto p = lut[(size_t) juce::jlimit (0, 255, (int) (t * 255.0f))]; return juce::Colour (p.getRed(), p.getGreen(), p.getBlue()); }
void freqLabels (juce::Graphics& g, juce::Rectangle<float> r, std::function<float (double)> yOf)
{
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        const float y = yOf (f); if (y < r.getY() + 6 || y > r.getBottom() - 4) continue;
        label (g, f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), { r.getX(), y - 6, r.getWidth() - 4, 12 }, faint, 9.0f, juce::Justification::centredRight);
    }
}
// colour options shared by the picture modules: the five VITALS colours
void tintMenu (juce::PopupMenu& m, int current, std::function<void (juce::PopupMenu&, int, const char*, bool)> add)
{
    juce::PopupMenu cm; for (int i = 0; i < 5; ++i) add (cm, 70 + i, tintName (i), current == i);
    m.addSubMenu ("Colours", cm);
}

//============================================================================== BEAT GRID
class BeatGridView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return (eng().foldFromDaw ? juce::String ("DAW GRID") : juce::String ("DETECTED GRID")) + dotSep() + "THE SPECTRUM PER 1/16"; }
    void options (juce::PopupMenu& m) override
    {
        add (m, 1, "Each band against itself (shows where it hits)", get ("rel", 1) == 1);
        add (m, 2, "Absolute levels", get ("rel", 1) == 0);
        tintMenu (m, get ("tint", 0), [this] (juce::PopupMenu& p, int id, const char* t, bool on) { add (p, id, t, on); });
    }
    void option (int id) override { if (id == 1) set ("rel", 1); if (id == 2) set ("rel", 0); if (id >= 70 && id < 75) set ("tint", id - 70); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); const auto& lut = tintLut (tintChoice (get ("tint", 0)));
        int seen = 0; for (int s : e.foldSeen) seen += s > 0;
        if (! compact()) well (g, a);
        auto gr = compact() ? a : a.reduced (6, 4).withTrimmedLeft (30).withTrimmedBottom (14);
        if (seen < 16) { label (g, "WAITING FOR A TEMPO (PLAY YOUR TRACK)", gr, dim); return; }
        const int B = Engine::kFoldBands; const bool rel = get ("rel", 1) == 1;
        // levels per band and step
        std::array<std::array<float, Engine::kFoldBands>, 16> d {};
        for (int s = 0; s < 16; ++s)
            for (int b = 0; b < B; ++b)
            {
                double p = 0; int nn = 0; for (int k = std::max (0, b - 2); k <= std::min (B - 1, b + 2); ++k) { p += e.fold[(size_t) s][(size_t) k]; ++nn; }
                d[(size_t) s][(size_t) b] = 10.0f * (float) std::log10 (p / nn + 1e-14) + 3.0f * (float) std::log2 (Engine::foldHz (b + 0.5) / 1000.0);
            }
        const float colGap = 2, beatGap = 6, cw = (gr.getWidth() - 12 * colGap - 3 * beatGap) / 16, bh = gr.getHeight() / B;
        auto colX = [&] (int s) { return gr.getX() + s * cw + (s - s / 4) * colGap + (s / 4) * beatGap; };
        for (int b = 0; b < B; ++b)
        {
            float lo = 1e9f, hi = -1e9f; for (int s = 0; s < 16; ++s) { lo = std::min (lo, d[(size_t) s][(size_t) b]); hi = std::max (hi, d[(size_t) s][(size_t) b]); }
            lo = hi - 12.0f;   // each band over its loudest 12 dB
            for (int s = 0; s < 16; ++s)
            {
                const float v = d[(size_t) s][(size_t) b];
                const float t = rel ? std::pow ((v - lo) / (hi - lo), 1.4f) * juce::jlimit (0.0f, 1.0f, (hi + 84.0f) / 50.0f)
                                    : std::pow (juce::jlimit (0.0f, 1.0f, (v + 84.0f) / 72.0f), 1.3f);
                g.setColour (lutColour (lut, t));
                g.fillRect (juce::Rectangle<float> (colX (s), gr.getBottom() - (b + 1) * bh, cw, bh + 0.5f));
            }
        }
        // where the music is now
        double s16 = 0, dur16 = 0; int perBar = 16; bool daw = false;
        if (e.gridPos (e.now() / e.sampleRate(), s16, dur16, perBar, daw))
        {
            const int s = (int) ((((juce::int64) std::floor (s16)) % 16 + 16) % 16);
            g.setColour (text.withAlpha (0.8f)); g.drawRect (juce::Rectangle<float> (colX (s) - 1, gr.getY() - 1, cw + 2, gr.getHeight() + 2), 1.5f);
        }
        if (compact()) return;
        for (int s = 0; s < 16; ++s)
            label (g, juce::String (s / 4 + 1) + (s % 4 ? "." + juce::String (s % 4 + 1) : juce::String()), { colX (s), gr.getBottom() + 1, cw, 12 }, s % 4 ? faint : dim, 8.5f, juce::Justification::centred);
        freqLabels (g, juce::Rectangle<float> (a.getX() + 4, gr.getY(), 28, gr.getHeight()), [&] (double f) { return gr.getBottom() - (float) (std::log (f / 30.0) / std::log (16000.0 / 30.0)) * gr.getHeight(); });
    }
};

//============================================================================== PUMP
class PumpView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE LEVEL OVER ONE BEAT, AVERAGED"; }
    struct Stats { float depth = 0; float recoverMs = 0, recoverFrac = 0; };
    static Stats stats (const std::array<float, 64>& c, double beatMs)
    {
        Stats s; float mx = -200, mn = 200; int imn = 0;
        for (int i = 0; i < 64; ++i) { mx = std::max (mx, c[(size_t) i]); if (c[(size_t) i] < mn) { mn = c[(size_t) i]; imn = i; } }
        s.depth = mx - mn;
        int k = 0; while (k < 64 && c[(size_t) ((imn + k) % 64)] < mx - 1.0f) ++k;
        s.recoverFrac = k / 64.0f; s.recoverMs = (float) (k / 64.0 * beatMs);
        return s;
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const float bpm = eng().bpm(); const double beatMs = bpm > 0 ? 60000.0 / bpm : 500.0;
        const bool has = x.pumpBeats >= 4;
        const auto sl = stats (x.pumpLow, beatMs), sf = stats (x.pumpFull, beatMs);
        auto verdict = [] (float d) { return d < 1.5f ? juce::String ("NO PUMP") : d < 4 ? juce::String ("GENTLE") : d < 8 ? juce::String ("PUMPING") : juce::String ("HEAVY PUMP"); };
        if (compact())
        {
            bigNum (g, has ? num (sl.depth) + " dB" : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.62f), pulse, std::min (24.0f, a.getHeight() * 0.48f));
            label (g, has ? "LOWS " + verdict (sl.depth) : juce::String ("PUMP"), a.removeFromTop (14));
            return;
        }
        auto row = a.removeFromTop (50); const float cw = row.getWidth() / 3;
        auto cell = [&] (const juce::String& n, const juce::String& v, juce::Colour c) { auto r = row.removeFromLeft (cw); label (g, n, r.removeFromTop (14)); bigNum (g, v, r, c, 20); };
        cell ("DEPTH, LOWS", has ? num (sl.depth) + " dB" : "--", pulse);
        cell ("DEPTH, MIX", has ? num (sf.depth) + " dB" : "--", text);
        cell ("BACK UP IN", has ? juce::String (juce::roundToInt (sl.recoverMs)) + " ms" : "--", has && sl.recoverFrac > 0.85f ? alert : text);
        auto line = a.removeFromBottom (16);
        label (g, ! has ? "WAITING FOR A TEMPO (PLAY YOUR TRACK)"
                        : verdict (sl.depth) + " IN THE LOWS" + (sl.recoverFrac > 0.85f ? U (" \xc2\xb7 IT NEVER FULLY RECOVERS: A FASTER RELEASE WOULD BREATHE") : sl.depth >= 1.5f ? U (" \xc2\xb7 BACK UP AT ") + juce::String (juce::roundToInt (sl.recoverFrac * 100)) + "% OF THE BEAT" : juce::String()),
               line, has ? (sl.recoverFrac > 0.85f ? alert : dim) : dim);
        a.removeFromBottom (4);
        well (g, a); auto gr = a.reduced (8, 6);
        auto Y = [&] (float rel) { return gr.getY() + gr.getHeight() * juce::jlimit (0.0f, 1.0f, -rel / 15.0f); };
        for (int q = 1; q < 4; ++q) { g.setColour (grid2); g.fillRect (gr.getX() + gr.getWidth() * q / 4, gr.getY(), 1.0f, gr.getHeight()); }
        for (float d : { -3.0f, -6.0f, -12.0f }) { g.setColour (grid2); g.fillRect (gr.getX(), Y (d), gr.getWidth(), 1.0f); label (g, juce::String ((int) d) + " dB", { gr.getRight() - 40, Y (d) - 12, 40, 12 }, faint, 9, juce::Justification::centredRight); }
        label (g, "BEAT", { gr.getX() + 2, gr.getBottom() - 12, 40, 12 }, faint, 9);
        if (! has) return;
        auto curve = [&] (const std::array<float, 64>& c, bool fill, juce::Colour col)
        {
            float mx = -200; for (float v : c) mx = std::max (mx, v);
            juce::Path p;
            for (int i = 0; i <= 64; ++i) { const float px = gr.getX() + gr.getWidth() * i / 64.0f, py = Y (c[(size_t) (i % 64)] - mx); if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py); }
            if (fill) { juce::Path f (p); f.lineTo (gr.getRight(), gr.getBottom()); f.lineTo (gr.getX(), gr.getBottom()); f.closeSubPath(); g.setGradientFill (juce::ColourGradient (col.withAlpha (0.35f), 0, gr.getY(), col.withAlpha (0.02f), 0, gr.getBottom(), false)); g.fillPath (f); }
            g.setColour (col); g.strokePath (p, juce::PathStrokeType (fill ? 2.0f : 1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        curve (x.pumpLow, true, pulse);
        curve (x.pumpFull, false, text.withAlpha (0.8f));
        if (const auto* rf = eng().ref(); rf != nullptr && rf->pumpValid)
        {
            float mx = -200; for (float v : rf->pumpLow) mx = std::max (mx, v);
            juce::Path p; for (int i = 0; i <= 64; ++i) { const float px = gr.getX() + gr.getWidth() * i / 64.0f, py = Y (rf->pumpLow[(size_t) (i % 64)] - mx); if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py); }
            dashed (g, p, refColour(), 1.4f);
            const auto rs = stats (rf->pumpLow, beatMs);
            label (g, "REF LOWS " + num (rs.depth) + " dB", { gr.getRight() - 150, gr.getBottom() - 12, 146, 12 }, refColour(), 9, juce::Justification::centredRight);
        }
        label (g, "LOWS (PINK) AND THE WHOLE MIX", { gr.getX() + 44, gr.getBottom() - 12, 260, 12 }, faint, 9);
    }
};

//============================================================================== STEREO SPECTROGRAM
class StereoSpectroView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "WHERE EACH SOUND SITS, LEFT TO RIGHT"; }
    static juce::Colour leftC() { return spo2; }
    static juce::Colour rightC() { return pulse; }
    static juce::Colour centreC() { return juce::Colour (0xfff3e9dc); }
    static juce::Colour wideC() { return press; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng();
        const float sc = scale (g);
        const int pw = std::max (8, (int) std::lround (a.getWidth() * sc)), ph = std::max (8, (int) std::lround (a.getHeight() * sc));
        if (img.getWidth() != pw || img.getHeight() != ph)
        {
            img = juce::Image (juce::Image::ARGB, pw, ph, true, juce::SoftwareImageType()); drawn = std::max<juce::int64> (0, e.sgWritten - pw);
            rowOf.resize ((size_t) ph); tilt.resize ((size_t) ph);
            for (int y = 0; y < ph; ++y) { const double f = 20.0 * std::pow (1000.0, 1.0 - (y + 0.5) / ph); rowOf[(size_t) y] = juce::jlimit (0, Engine::kRows - 1, (int) std::lround (Engine::hzRow (f))); tilt[(size_t) y] = 3.0f * (float) std::log2 (f / 1000.0); }
        }
        for (juce::int64 c = std::max (drawn, e.sgWritten - pw); c < e.sgWritten; ++c) column (c, pw, ph);
        drawn = e.sgWritten;
        const double frac = juce::jlimit (0.0, 1.0, (double) (e.now() - e.lastColAt) / (e.sampleRate() / e.colsPerSec));
        const int ix = (int) ((e.sgWritten - 1) % pw);
        {
            juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (a.toNearestInt());
            g.setColour (voidc); g.fillRect (a);
            const float x0 = a.getX() - (float) ((ix + 1 + frac) / sc);
            g.drawImageTransformed (img, juce::AffineTransform::scale (1.0f / sc).translated (x0, a.getY()));
            g.drawImageTransformed (img, juce::AffineTransform::scale (1.0f / sc).translated (x0 + pw / sc, a.getY()));
        }
        if (compact()) return;
        freqLabels (g, juce::Rectangle<float> (a.getX(), a.getY(), 34, a.getHeight()), [&] (double f) { return a.getBottom() - (float) (std::log (f / 20.0) / std::log (1000.0)) * a.getHeight(); });
        // the legend
        const char* n[] = { "LEFT", "CENTRE", "RIGHT", "WIDE" }; const juce::Colour c[] = { leftC(), centreC(), rightC(), wideC() };
        auto box = juce::Rectangle<float> (a.getRight() - 236, a.getY() + 6, 228, 22);
        g.setColour (voidc.withAlpha (0.8f)); g.fillRoundedRectangle (box, 6); g.setColour (grid); g.drawRoundedRectangle (box, 6, 1);
        float x = box.getX() + 9;
        for (int i = 0; i < 4; ++i) { g.setColour (c[i]); g.fillRoundedRectangle (juce::Rectangle<float> (x, box.getCentreY() - 1.5f, 9, 3), 1.5f); x += 13; label (g, n[i], { x, box.getY(), 50, box.getHeight() }, text, 10); x += (i == 1 ? 50.0f : 38.0f); }
    }
private:
    void column (juce::int64 c, int pw, int ph)
    {
        auto& e = eng(); if (c < e.sgWritten - Engine::kCols) return;
        const size_t at = e.psAt (c);
        juce::Image::BitmapData bd (img, (int) (c % pw), 0, 1, ph, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < ph; ++y)
        {
            const auto r = (size_t) rowOf[(size_t) y];
            const float db = e.psLev[at + r] / 2.0f - 127.5f + tilt[(size_t) y];
            const float t = std::pow (juce::jlimit (0.0f, 1.0f, (db + 84.0f) / 72.0f), 1.3f);
            float pan = 0, wid = 0; int nn = 0;
            for (int k = std::max (0, (int) r - 3); k <= std::min (Engine::kRows - 1, (int) r + 3); ++k) { pan += e.psPan[at + (size_t) k]; wid += e.psWid[at + (size_t) k]; ++nn; }
            pan /= 127.0f * nn; wid /= 255.0f * nn;
            auto col = centreC().interpolatedWith (pan < 0 ? leftC() : rightC(), std::pow (std::abs (pan), 0.7f));
            col = col.interpolatedWith (wideC(), juce::jlimit (0.0f, 1.0f, (wid - 0.35f) / 0.4f));
            const float b = std::min (1.0f, t * 1.15f);
            *reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (0, y)) = juce::PixelARGB (255, (juce::uint8) (col.getRed() * b), (juce::uint8) (col.getGreen() * b), (juce::uint8) (col.getBlue() * b));
        }
    }
    juce::Image img; juce::int64 drawn = 0; std::vector<int> rowOf; std::vector<float> tilt;
};

//============================================================================== KICK SHAPE
class KickShapeView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE LAST " + juce::String ((int) eng().lab.kickEnvs.size()) + " KICKS, LINED UP"; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const int K = Lab::kKickEnv;
        const bool has = x.kickEnvs.size() >= 2;
        // the average, against its own peak
        std::array<float, Lab::kKickEnv> avg {}; float pk = -200; int ipk = 10;
        if (has)
        {
            for (int b = 0; b < K; ++b) { double s = 0; for (auto& ev : x.kickEnvs) s += std::pow (10.0, ev[(size_t) b] / 20.0); avg[(size_t) b] = (float) (20.0 * std::log10 (s / x.kickEnvs.size() + 1e-9)); }
            for (int b = 0; b < 60; ++b) if (avg[(size_t) b] > pk) { pk = avg[(size_t) b]; ipk = b; }
        }
        int body = ipk; while (body < K - 1 && avg[(size_t) body] > pk - 12) ++body;
        int tail = body; while (tail < K - 1 && avg[(size_t) tail] > pk - 30) ++tail;
        const float attack = (float) std::max (0, ipk - 10), bodyMs = (float) (body - ipk), tailMs = (float) (tail - ipk);
        if (compact())
        {
            bigNum (g, has ? juce::String ((int) bodyMs) + " ms" : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.62f), pulse, std::min (24.0f, a.getHeight() * 0.48f));
            label (g, "KICK BODY", a.removeFromTop (14));
            return;
        }
        auto row = a.removeFromTop (50); const float cw = row.getWidth() / 4;
        auto cell = [&] (const juce::String& n, const juce::String& v) { auto r = row.removeFromLeft (cw); label (g, n, r.removeFromTop (14)); bigNum (g, v, r, text, 18); };
        juce::String pitch = "--";
        if (x.kickPitch.size() >= 3) pitch = juce::String (juce::roundToInt (x.kickPitch.front().second)) + U (" \xe2\x86\x92 ") + juce::String (juce::roundToInt (x.kickPitch.back().second));
        cell ("ATTACK", has ? juce::String ((int) attack) + " ms" : "--"); cell ("BODY (-12 dB)", has ? juce::String ((int) bodyMs) + " ms" : "--");
        cell ("TAIL (-30 dB)", has ? juce::String ((int) tailMs) + " ms" : "--"); cell ("PITCH, Hz", pitch);
        a.removeFromTop (4);
        auto right = a.removeFromRight (a.getWidth() * 0.38f); a.removeFromRight (8);
        // the envelopes
        well (g, a); auto gr = a.reduced (6, 4).withTrimmedBottom (12);
        auto X = [&] (int b) { return gr.getX() + gr.getWidth() * b / (float) (K - 1); };
        auto Y = [&] (float rel) { return gr.getY() + gr.getHeight() * juce::jlimit (0.0f, 1.0f, -rel / 48.0f); };
        for (int ms : { 0, 50, 100, 150, 200, 250 }) { g.setColour (grid2); g.fillRect (X (ms + 10), gr.getY(), 1.0f, gr.getHeight()); label (g, juce::String (ms), { X (ms + 10) - 14, gr.getBottom() + 1, 28, 11 }, faint, 9, juce::Justification::centred); }
        for (float d : { -12.0f, -30.0f }) { g.setColour (grid2); g.fillRect (gr.getX(), Y (d), gr.getWidth(), 1.0f); label (g, juce::String ((int) d), { gr.getRight() - 30, Y (d) - 12, 30, 12 }, faint, 9, juce::Justification::centredRight); }
        if (! has) { label (g, "WAITING FOR KICKS", gr, dim); }
        else if (body >= K - 1) label (g, "THE BASS HOLDS THE LOWS UP UNDER THE KICK: ITS TAIL CAN'T BE TOLD APART", gr.withTrimmedTop (gr.getHeight() * 0.7f).reduced (8, 0), resp, 10);
        else
        {
            for (auto& ev : x.kickEnvs)
            {
                float p = -200; for (int b = 0; b < 60; ++b) p = std::max (p, ev[(size_t) b]);
                juce::Path pth; for (int b = 0; b < K; ++b) { if (b == 0) pth.startNewSubPath (X (b), Y (ev[(size_t) b] - p)); else pth.lineTo (X (b), Y (ev[(size_t) b] - p)); }
                g.setColour (pulse.withAlpha (0.16f)); g.strokePath (pth, juce::PathStrokeType (1.0f));
            }
            juce::Path pth; for (int b = 0; b < K; ++b) { if (b == 0) pth.startNewSubPath (X (b), Y (avg[(size_t) b] - pk)); else pth.lineTo (X (b), Y (avg[(size_t) b] - pk)); }
            juce::Path f (pth); f.lineTo (X (K - 1), gr.getBottom()); f.lineTo (X (0), gr.getBottom()); f.closeSubPath();
            g.setGradientFill (juce::ColourGradient (pulse.withAlpha (0.35f), 0, gr.getY(), pulse.withAlpha (0.03f), 0, gr.getBottom(), false)); g.fillPath (f);
            g.setColour (pulse); g.strokePath (pth, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            for (int m : { body, tail }) { g.setColour (text.withAlpha (0.5f)); g.fillRect (X (m), gr.getY(), 1.0f, gr.getHeight()); }
        }
        label (g, "ms", { gr.getRight() - 20, gr.getBottom() + 1, 20, 11 }, faint, 9);
        // the last kick: waveform, and its pitch
        auto wr = right.removeFromTop (right.getHeight() * 0.5f - 3); right.removeFromTop (6);
        well (g, wr); well (g, right);
        label (g, "THE LAST KICK", wr.reduced (6, 2).removeFromTop (12), faint, 9);
        if (! x.kickWave.empty())
        {
            float m = 1e-6f; for (float v : x.kickWave) m = std::max (m, std::abs (v));
            auto w = wr.reduced (6, 14); juce::Path p; const int n = (int) x.kickWave.size();
            for (int i = 0; i < n; ++i) { const float px = w.getX() + w.getWidth() * i / (float) (n - 1), py = w.getCentreY() - x.kickWave[(size_t) i] / m * w.getHeight() * 0.48f; if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py); }
            g.setColour (text.withAlpha (0.85f)); g.strokePath (p, juce::PathStrokeType (1.2f));
        }
        label (g, "ITS PITCH", right.reduced (6, 2).removeFromTop (12), faint, 9);
        if (x.kickPitch.size() >= 2)
        {
            auto w = right.reduced (6, 14);
            float lo = 1e9f, hi = 0; for (auto& [t, f] : x.kickPitch) { lo = std::min (lo, f); hi = std::max (hi, f); }
            lo = std::max (25.0f, lo * 0.85f); hi = std::max (hi * 1.15f, lo * 1.5f);
            auto PY = [&] (float f) { return w.getBottom() - w.getHeight() * (float) (std::log (f / lo) / std::log (hi / lo)); };
            juce::Path p; bool first = true;
            for (auto& [t, f] : x.kickPitch) { const float px = w.getX() + w.getWidth() * juce::jlimit (0.0f, 1.0f, t / 300.0f); if (first) { p.startNewSubPath (px, PY (f)); first = false; } else p.lineTo (px, PY (f)); }
            g.setColour (resp); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            label (g, noteText (x.kickPitch.front().second) + U (" \xe2\x86\x92 ") + noteText (x.kickPitch.back().second), w.removeFromBottom (12), resp, 10, juce::Justification::centredRight);
        }
    }
};

//============================================================================== MUD · HARSH
class MudView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return getWidth() < 360 ? juce::String() : juce::String ("AGAINST THE MIDDLE OF THE EDM RANGE"); }
    static juce::String word (float v, bool mud) { return v > 4 ? (mud ? "MUDDY" : "HARSH") : v > 2 ? (mud ? "A LITTLE MUDDY" : "A LITTLE HARSH") : v < -3 ? (mud ? "THIN" : "DULL") : "BALANCED"; }
    static juce::Colour col (float v) { return v > 4 ? alert : v > 2 ? resp : v < -3 ? spo2 : ecg; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab;
        if (compact())
        {
            auto t = a.removeFromTop (a.getHeight() * 0.62f);
            bigNum (g, x.mudValid ? juce::String ("M ") + (x.mud > 0 ? "+" : "") + num (x.mud) : juce::String ("--"), t.removeFromLeft (t.getWidth() / 2), col (x.mud), std::min (18.0f, a.getHeight() * 0.4f));
            bigNum (g, x.mudValid ? juce::String ("H ") + (x.harsh > 0 ? "+" : "") + num (x.harsh) : juce::String ("--"), t, col (x.harsh), std::min (18.0f, a.getHeight() * 0.4f));
            label (g, U ("MUD  \xc2\xb7  HARSH, dB"), a.removeFromTop (14));
            return;
        }
        auto gauges = a.removeFromTop (std::min (110.0f, a.getHeight() * 0.55f));
        auto gauge = [&] (juce::Rectangle<float> r, const juce::String& name, const juce::String& range, float v)
        {
            auto top = r.removeFromTop (16); label (g, name, top, dim, 10.5f); if (r.getWidth() > 150) label (g, range, top, faint, 9.5f, juce::Justification::centredRight);
            bigNum (g, x.mudValid ? (v > 0 ? "+" : "") + num (v) + (r.getWidth() > 120 ? " dB" : "") : juce::String ("--"), r.removeFromTop (34), x.mudValid ? col (v) : dim, std::min (26.0f, r.getWidth() * 0.3f));
            auto bar = r.removeFromTop (12).reduced (0, 2);
            g.setColour (vtc::well); g.fillRoundedRectangle (bar, 4);
            g.setColour (ecg.withAlpha (0.12f)); g.fillRect (bar.withX (bar.getX() + bar.getWidth() * (3.0f / 12.0f)).withWidth (bar.getWidth() * (5.0f / 12.0f)));
            g.setColour (grid); g.fillRect (bar.getCentreX(), bar.getY() - 2, 1.0f, bar.getHeight() + 4);
            if (const auto* rf = eng().ref())
            {
                const float rv = name == "MUD" ? rf->mud : rf->harsh, rx = bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, (rv + 6) / 12.0f);
                g.setColour (refColour()); g.drawRoundedRectangle (juce::Rectangle<float> (rx - 3, bar.getY() - 3, 6, bar.getHeight() + 6), 3, 1.5f);
                label (g, "REF " + juce::String (rv > 0 ? "+" : "") + num (rv), r.withHeight (16).translated (0, 16), refColour(), 9.5f);
            }
            if (x.mudValid) { const float px = bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, (v + 6) / 12.0f); g.setColour (col (v)); g.fillRoundedRectangle (juce::Rectangle<float> (px - 3, bar.getY() - 3, 6, bar.getHeight() + 6), 3); }
            label (g, x.mudValid ? word (v, name == "MUD") : juce::String ("PLAY YOUR TRACK"), r.removeFromTop (16), x.mudValid ? col (v) : dim, 10.5f);
        };
        gauge (gauges.removeFromLeft (gauges.getWidth() / 2 - 8), "MUD", "250 - 500 Hz", x.mud);
        gauges.removeFromLeft (16);
        gauge (gauges, "HARSH", "2 - 5 kHz", x.harsh);
        a.removeFromTop (6);
        well (g, a); auto gr = a.reduced (6, 4);
        auto Y = [&] (float v) { return gr.getCentreY() - gr.getHeight() * 0.5f * juce::jlimit (-1.0f, 1.0f, v / 8.0f); };
        g.setColour (grid); g.fillRect (gr.getX(), Y (0), gr.getWidth(), 1.0f);
        for (float d : { 2.0f, 4.0f }) { g.setColour (grid2); g.fillRect (gr.getX(), Y (d), gr.getWidth(), 1.0f); }
        auto plot = [&] (const std::deque<float>& h, juce::Colour c)
        {
            if (h.size() < 2) return;
            juce::Path p; const size_t n = h.size();
            for (size_t i = 0; i < n; ++i) { const float px = gr.getRight() - gr.getWidth() * (float) (n - 1 - i) / 599.0f, py = Y (h[i]); if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py); }
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.6f));
        };
        plot (x.mudHist, resp); plot (x.harshHist, spo2);
        label (g, "LAST 60 S: MUD (AMBER), HARSH (CYAN)", gr.removeFromBottom (12), faint, 9.5f);
    }
};

//============================================================================== TAILS
class TailsView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "HOW FULL THE GAPS BETWEEN THE HITS ARE (ABOVE 300 Hz)"; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const bool has = x.tails.size() >= 4;
        float gap = 0; for (auto& t : x.tails) gap += t.gapDb;
        if (! x.tails.empty()) gap /= (float) x.tails.size();
        const float rt = x.tails.empty() ? 0.0f : x.tails.back().rt60;
        const juce::Colour c = gap > -8 ? alert : gap > -16 ? resp : ecg;
        const juce::String verdict = gap > -8 ? "THE GAPS ARE FULL: TAILS MAY BLUR THE GROOVE" : gap > -16 ? "SOME SPACE BETWEEN THE HITS" : "DRY AND TIGHT";
        if (compact())
        {
            bigNum (g, has ? num (gap) + " dB" : juce::String ("--"), a.removeFromTop (a.getHeight() * 0.62f), has ? c : dim, std::min (24.0f, a.getHeight() * 0.48f));
            label (g, "FLOOR UNDER THE HITS", a.removeFromTop (14));
            return;
        }
        auto row = a.removeFromTop (50); const float cw = row.getWidth() / 2;
        { auto r = row.removeFromLeft (cw); label (g, "THE FLOOR, UNDER THE HITS", r.removeFromTop (14)); bigNum (g, has ? num (gap) + " dB" : "--", r, has ? c : dim, 22); }
        { auto r = row; label (g, "DECAY (RT60, ESTIMATE)", r.removeFromTop (14)); bigNum (g, has && rt > 0 ? (rt >= 9.9f ? juce::String ("LONG") : juce::String (rt, 2) + " s") : "--", r, text, 22); }
        auto line = a.removeFromBottom (16);
        label (g, has ? verdict : juce::String ("PLAY YOUR TRACK"), line, has ? c : dim);
        a.removeFromBottom (4);
        well (g, a); auto gr = a.reduced (8, 6).withTrimmedBottom (12);
        auto Y = [&] (float rel) { return gr.getY() + gr.getHeight() * juce::jlimit (0.0f, 1.0f, -rel / 40.0f); };
        for (float d : { -8.0f, -16.0f, -30.0f }) { g.setColour (grid2); g.fillRect (gr.getX(), Y (d), gr.getWidth(), 1.0f); label (g, juce::String ((int) d) + " dB", { gr.getRight() - 40, Y (d) - 12, 40, 12 }, faint, 9, juce::Justification::centredRight); }
        g.setColour (alert.withAlpha (0.05f)); g.fillRect (gr.withBottom (Y (-8)));
        for (int ms : { 0, 50, 100, 150, 200, 250 }) label (g, juce::String (ms) + (ms == 250 ? " ms" : ""), { gr.getX() + gr.getWidth() * ms / 250.0f - 20, gr.getBottom() + 1, 40, 11 }, faint, 9, juce::Justification::centred);
        label (g, "AFTER A HIT", { gr.getX() + 6, gr.getY() + 2, 120, 12 }, faint, 9);
        if (! x.tailShapeSet) return;
        juce::Path p;
        for (int i = 0; i < 48; ++i) { const float px = gr.getX() + gr.getWidth() * (i + 0.5f) / 48.0f, py = Y (x.tailShape[(size_t) i]); if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py); }
        juce::Path f (p); f.lineTo (gr.getRight(), gr.getBottom()); f.lineTo (gr.getX(), gr.getBottom()); f.closeSubPath();
        g.setGradientFill (juce::ColourGradient (spo2.withAlpha (0.3f), 0, gr.getY(), spo2.withAlpha (0.02f), 0, gr.getBottom(), false)); g.fillPath (f);
        g.setColour (spo2); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};

//============================================================================== PITCH LINE
class PitchView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { const auto k = eng().keyNow; return "THE STRONGEST MELODY (ESTIMATE)" + (k.tonic >= 0 ? dotSep() + juce::String (keyName (k)) : juce::String()); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); const auto k = e.keyNow; const double tNow = e.now() / e.sampleRate(), span = 8.0;
        // the note range: around the recent melody
        std::vector<float> ms; for (auto& p : e.pitchTrack) if (p.t > tNow - span) ms.push_back (69.0f + 12.0f * (float) std::log2 (p.hz / 440.0));
        if (! ms.empty()) { auto m2 = ms; std::nth_element (m2.begin(), m2.begin() + (long) m2.size() / 2, m2.end()); centre += 0.08f * (m2[m2.size() / 2] - centre); }
        const float lo = std::round (centre) - 10, hi = std::round (centre) + 10;
        if (! compact()) well (g, a);
        auto gr = compact() ? a : a.reduced (4, 4).withTrimmedLeft (30);
        auto Y = [&] (float midi) { return gr.getBottom() - gr.getHeight() * (midi - lo) / (hi - lo); };
        const float lh = gr.getHeight() / (hi - lo);
        for (int n = (int) lo; n <= (int) hi; ++n)
        {
            const int pc = ((n % 12) + 12) % 12;
            if (inKey (k, pc) && k.tonic >= 0) { g.setColour (press.withAlpha (pc == k.tonic ? 0.12f : 0.05f)); g.fillRect (gr.getX(), Y (n + 0.5f), gr.getWidth(), lh); }
            if (! compact() && pc == 0) { g.setColour (grid); g.fillRect (gr.getX(), Y (n - 0.5f), gr.getWidth(), 1.0f); label (g, "C" + juce::String (n / 12 - 1), { a.getX() + 4, Y (n) - 6, 26, 12 }, dim, 9); }
            else if (! compact() && inKey (k, pc) && k.tonic >= 0 && lh > 9) label (g, noteName (pc), { a.getX() + 4, Y (n) - 6, 26, 12 }, faint, 8.5f);
        }
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (gr.toNearestInt());
        const Engine::PitchPt* prev = nullptr;
        for (auto& p : e.pitchTrack)
        {
            if (p.t < tNow - span) continue;
            const float m = 69.0f + 12.0f * (float) std::log2 (p.hz / 440.0), px = gr.getRight() - gr.getWidth() * (float) ((tNow - p.t) / span);
            const int pc = (((int) std::lround (m) % 12) + 12) % 12; const bool ok = inKey (k, pc);
            const auto c = (ok ? press : alert).withAlpha (juce::jlimit (0.25f, 1.0f, p.conf / 2.0f));
            if (prev != nullptr && p.t - prev->t < 0.06)
            {
                const float pm = 69.0f + 12.0f * (float) std::log2 (prev->hz / 440.0);
                if (std::abs (pm - m) < 1.0f) { g.setColour (c); g.drawLine (gr.getRight() - gr.getWidth() * (float) ((tNow - prev->t) / span), Y (pm), px, Y (m), 2.2f); }
            }
            g.setColour (c); g.fillEllipse (px - 1.6f, Y (m) - 1.6f, 3.2f, 3.2f);
            prev = &p;
        }
        if (compact()) return;
        // now
        if (! e.pitchTrack.empty() && tNow - e.pitchTrack.back().t < 0.3)
        {
            int cents = 0; const auto nt = noteText (e.pitchTrack.back().hz, &cents);
            const int pc = (((int) std::lround (69.0 + 12.0 * std::log2 (e.pitchTrack.back().hz / 440.0)) % 12) + 12) % 12;
            auto box = juce::Rectangle<float> (gr.getX() + 6, gr.getY() + 6, 170, 22);
            g.setColour (voidc.withAlpha (0.85f)); g.fillRoundedRectangle (box, 6); g.setColour (grid); g.drawRoundedRectangle (box, 6, 1);
            label (g, nt + " " + (cents >= 0 ? "+" : "") + juce::String (cents) + U ("\xc2\xa2") + dotSep() + (inKey (k, pc) ? "IN KEY" : "OUT OF KEY"), box.reduced (8, 0), inKey (k, pc) ? text : alert, 11);
        }
    }
    float centre = 64;
};

//============================================================================== CHORDS
class ChordsView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE CHORDS, LAST 32 S"; }
    static juce::String numeral (const Key& k, int root, bool minor, int& fn)
    {
        fn = 4; if (k.tonic < 0) return {};
        static const int mi[] = { 0, 2, 3, 5, 7, 8, 10 }, ma[] = { 0, 2, 4, 5, 7, 9, 11 };
        static const char* rn[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
        const int d = ((root - k.tonic) % 12 + 12) % 12;
        for (int i = 0; i < 7; ++i)
            if ((k.minor ? mi : ma)[i] == d)
            {
                fn = i == 0 ? 0 : (i == 3 || i == 1) ? 1 : (i == 4 || i == 6) ? 2 : 3;   // tonic, subdominant, dominant, other
                const juce::String s (rn[i]); return minor ? s.toLowerCase() : s;
            }
        return "?";
    }
    static juce::Colour fnColour (int fn) { const juce::Colour c[] = { ecg, spo2, pulse, press, alert }; return c[juce::jlimit (0, 4, fn)]; }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); const auto k = e.keyNow; const double tNow = e.now() / e.sampleRate(), span = 32.0;
        const auto& ch = e.chords;
        juce::String nowName = "--", nowNum; int nowFn = 4;
        if (! ch.empty() && tNow - ch.back().t1 < 2.0) { nowName = juce::String (noteName (ch.back().root)) + (ch.back().minor ? "m" : ""); nowNum = numeral (k, ch.back().root, ch.back().minor, nowFn); }
        if (compact())
        {
            bigNum (g, nowName, a.removeFromTop (a.getHeight() * 0.62f), fnColour (nowFn), std::min (24.0f, a.getHeight() * 0.48f));
            label (g, nowNum.isNotEmpty() ? nowNum + dotSep() + juce::String (keyName (k)) : juce::String ("CHORD"), a.removeFromTop (14));
            return;
        }
        auto left = a.removeFromLeft (std::min (170.0f, a.getWidth() * 0.28f)); a.removeFromLeft (10);
        label (g, "KEY", left.removeFromTop (14)); bigNum (g, juce::String (keyName (k)), left.removeFromTop (28), press, 20);
        label (g, juce::String (camelot (k)), left.removeFromTop (16), dim, 11);
        left.removeFromTop (8);
        label (g, "NOW", left.removeFromTop (14)); bigNum (g, nowName, left.removeFromTop (40), fnColour (nowFn), 34);
        label (g, nowNum, left.removeFromTop (18), fnColour (nowFn), 13);
        // the progression, as numerals
        juce::StringArray prog;
        for (auto it = ch.rbegin(); it != ch.rend() && prog.size() < 8; ++it) { int fn = 0; const auto n = numeral (k, it->root, it->minor, fn); if (n.isNotEmpty() && (prog.isEmpty() || prog[0] != n)) prog.insert (0, n); }
        auto progLine = a.removeFromBottom (18);
        label (g, prog.isEmpty() ? juce::String ("PLAY YOUR TRACK") : prog.joinIntoString (U ("  \xe2\x80\x93  ")), progLine, text, 12);
        a.removeFromBottom (4);
        well (g, a); auto gr = a.reduced (6, 6);
        for (int s = 0; s <= 32; s += 4) { const float px = gr.getRight() - gr.getWidth() * s / (float) span; g.setColour (grid2); g.fillRect (px, gr.getY() + 14, 1.0f, gr.getHeight() - 30); if (s > 0) label (g, "-" + juce::String (s) + " s", { px + 2, gr.getY(), 40, 12 }, faint, 9); }
        for (auto& c : ch)
        {
            if (c.t1 < tNow - span) continue;
            const float x0 = gr.getRight() - gr.getWidth() * (float) ((tNow - c.t0) / span), x1 = gr.getRight() - gr.getWidth() * (float) ((tNow - c.t1) / span);
            auto r = juce::Rectangle<float> (std::max (gr.getX(), x0), gr.getY() + 16, std::max (2.0f, x1 - std::max (gr.getX(), x0) - 2), gr.getHeight() - 34);
            int fn = 4; const auto num = numeral (k, c.root, c.minor, fn);
            g.setColour (fnColour (fn).withAlpha (0.22f)); g.fillRoundedRectangle (r, 5);
            g.setColour (fnColour (fn).withAlpha (0.7f)); g.drawRoundedRectangle (r, 5, 1.2f);
            if (r.getWidth() > 30)
            {
                label (g, juce::String (noteName (c.root)) + (c.minor ? "m" : ""), r.reduced (6, 4).removeFromTop (18), text, 13);
                label (g, num, r.reduced (6, 4).removeFromBottom (14), fnColour (fn), 10.5f);
            }
        }
        // the legend
        const char* n[] = { "TONIC", "SUBDOMINANT", "DOMINANT", "OTHER", "OUTSIDE THE KEY" };
        float x = gr.getX() + 6;
        for (int i = 0; i < 5; ++i) { g.setColour (fnColour (i)); g.fillRoundedRectangle (juce::Rectangle<float> (x, gr.getBottom() - 8, 8, 3), 1); x += 11; const float w = juce::GlyphArrangement::getStringWidth (F().body (9.0f), n[i]); label (g, n[i], { x, gr.getBottom() - 13, w + 4, 12 }, faint, 9); x += w + 14; }
    }
};

//============================================================================== MASKING MAP
class MaskingView : public ModuleView
{
public:
    MaskingView (int t, ModCtx& c, int slot) : ModuleView (t, c, slot) { Link::get().watch (true); }
    ~MaskingView() override { Link::get().watch (false); }
    juce::String info() const override { return otherName.isNotEmpty() ? "THIS TRACK AGAINST " + otherName.toUpperCase() : juce::String ("A SECOND TRACK NEEDED"); }
    void options (juce::PopupMenu& m) override
    {
        juce::PopupMenu w; others = Link::get().others (eng().linkId);
        const auto with = ctx.settings.getProperty ("masking_with").toString();
        w.addItem (197, "Automatic: the sidechain when something plays into it, else another VITALS", true, with.isEmpty());
        w.addItem (198, eng().sideLive() ? juce::String ("The sidechain input") : juce::String ("The sidechain input (nothing routed into it yet)"), true, with == "@sidechain");
        w.addSeparator();
        for (size_t i = 0; i < others.size(); ++i) w.addItem (200 + (int) i, others[i].second, true, others[i].second == otherName);
        if (others.empty()) w.addItem (199, "No other VITALS in this DAW (yet)", false);
        m.addSubMenu ("Compare with", w);
        tintMenu (m, get ("tint", 0), [this] (juce::PopupMenu& p, int id, const char* t, bool on) { add (p, id, t, on); });
    }
    void option (int id) override
    {
        if (id >= 200 && id < 200 + (int) others.size()) { ctx.settings.setProperty ("masking_with", others[(size_t) (id - 200)].second, nullptr); hist.clear(); avg.fill (0); }
        if (id == 197) { ctx.settings.removeProperty ("masking_with", nullptr); hist.clear(); avg.fill (0); }
        if (id == 198) { ctx.settings.setProperty ("masking_with", "@sidechain", nullptr); hist.clear(); avg.fill (0); }
        if (id >= 70 && id < 75) set ("tint", id - 70);
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& e = eng(); auto& link = Link::get(); const int B = Link::kBands;
        const auto with = ctx.settings.getProperty ("masking_with").toString();
        const double now = juce::Time::getMillisecondCounterHiRes();
        Link::Member other; bool found = false, live = false;
        std::array<float, Link::kBands> mine = e.liveBands;
        // the SIDECHAIN: chosen, or automatic and something plays into it. Both signals measured here, the same way.
        usingSide = with == "@sidechain" || (with.isEmpty() && e.sideLive());
        if (usingSide)
        {
            std::array<float, Link::kBands> a {}, b {};
            e.bands96 (false, a); e.bands96 (true, b);
            for (int i = 0; i < B; ++i) { sideMine[(size_t) i] += 0.3f * (a[(size_t) i] - sideMine[(size_t) i]); sideOther[(size_t) i] += 0.3f * (b[(size_t) i] - sideOther[(size_t) i]); }
            mine = sideMine; other.bands = sideOther; other.name = "the sidechain"; other.at = now;
            found = e.side != nullptr && e.sideOn.load(); live = e.sideLive();
        }
        else
        {
            // another instance: the one chosen, else the first there is
            int oid = link.idOf (with, e.linkId);
            if (oid < 0) { auto o = link.others (e.linkId); if (! o.empty()) oid = o.front().first; }
            found = oid >= 0 && link.read (oid, other);
            live = found && now - other.at < 1500.0;
        }
        otherName = found ? other.name : juce::String();
        // how much they fight, per band: both strong there (against each track's own loudest band). Whichever is louder
        // covers the other: the quieter one loses its detail there, the louder one gets muddier.
        std::array<float, Link::kBands> sc {};
        if (live)
        {
            float ma = -200, mb = -200; for (int b = 0; b < B; ++b) { ma = std::max (ma, mine[(size_t) b]); mb = std::max (mb, other.bands[(size_t) b]); }
            for (int b = 0; b < B; ++b)
            {
                const float la = juce::jlimit (0.0f, 1.0f, (mine[(size_t) b] - ma + 24.0f) / 18.0f), lb = juce::jlimit (0.0f, 1.0f, (other.bands[(size_t) b] - mb + 24.0f) / 18.0f);
                sc[(size_t) b] = (ma > -90 && mb > -90 && mine[(size_t) b] > -80 && other.bands[(size_t) b] > -80) ? std::min (la, lb) : 0.0f;
                lev[(size_t) b] = mine[(size_t) b] - other.bands[(size_t) b];
            }
        }
        const double dt = lastT > 0 ? juce::jlimit (0.0, 0.25, (now - lastT) / 1000.0) : 0.0; lastT = now;
        const float k = (float) (1.0 - std::exp (-dt / 6.0));
        for (int b = 0; b < B; ++b) { avg[(size_t) b] += k * (sc[(size_t) b] - avg[(size_t) b]); if (sc[(size_t) b] > 0.1f) levAvg[(size_t) b] += k * (lev[(size_t) b] - levAvg[(size_t) b]); }
        sinceCol += dt;
        if (sinceCol >= 0.05) { sinceCol = 0; hist.push_back (sc); while (hist.size() > 600) hist.pop_front(); }
        if (! found)
        {
            label (g, "ROUTE THE OTHER TRACK INTO VITALS' SIDECHAIN (THE KICK INTO THE BASS'S VITALS, SAY), OR PUT VITALS ON IT TOO.", a.reduced (8, 0).withTrimmedBottom (a.getHeight() * 0.5f), dim, 10.5f);
            label (g, "(THE SIDECHAIN WORKS IN EVERY DAW. TWO VITALS MUST RUN IN THE SAME PROCESS TO SEE EACH OTHER.)", a.reduced (8, 0).withTrimmedTop (a.getHeight() * 0.5f).withHeight (16), faint, 9.5f);
            return;
        }
        // the worst place, in words
        int wb = 0; for (int b = 0; b < B; ++b) if (avg[(size_t) b] > avg[(size_t) wb]) wb = b;
        int b0 = wb, b1 = wb; while (b0 > 0 && avg[(size_t) b0 - 1] > avg[(size_t) wb] * 0.6f) --b0; while (b1 < B - 1 && avg[(size_t) b1 + 1] > avg[(size_t) wb] * 0.6f) ++b1;
        const auto& lut = tintLut (tintChoice (get ("tint", 0)));
        if (compact())
        {
            bigNum (g, avg[(size_t) wb] > 0.12f ? hzText (Engine::foldHz (wb + 0.5)) : juce::String ("CLEAR"), a.removeFromTop (a.getHeight() * 0.62f), avg[(size_t) wb] > 0.35f ? alert : avg[(size_t) wb] > 0.12f ? resp : ecg, std::min (20.0f, a.getHeight() * 0.45f));
            label (g, "FIGHTS WITH " + otherName.toUpperCase(), a.removeFromTop (14));
            return;
        }
        auto line = a.removeFromTop (18);
        label (g, ! live ? otherName.toUpperCase() + " ISN'T PLAYING" : avg[(size_t) wb] < 0.12f ? juce::String ("THEY SHARE THE SPECTRUM WELL") :
                  "BOTH STRONG AT " + hzText (Engine::foldHz (b0)) + " - " + hzText (Engine::foldHz (b1 + 1)) + ": " + (std::abs (levAvg[(size_t) wb]) < 3 ? juce::String ("EVENLY MATCHED") : (levAvg[(size_t) wb] > 0 ? juce::String ("THIS TRACK COVERS ") + otherName.toUpperCase() : otherName.toUpperCase() + " COVERS THIS TRACK"))
                  + ". CARVE ONE OF THEM THERE, OR SIDECHAIN IT",
               line, ! live ? dim : avg[(size_t) wb] > 0.35f ? alert : avg[(size_t) wb] > 0.12f ? resp : ecg, 10.5f);
        a.removeFromTop (4);
        auto bars = a.removeFromRight (std::min (150.0f, a.getWidth() * 0.24f)); a.removeFromRight (8);
        well (g, a); well (g, bars);
        auto gr = a.reduced (4, 4).withTrimmedLeft (28);
        // the history: time across, frequency up
        if (img.getWidth() != 600) img = juce::Image (juce::Image::ARGB, 600, B, true, juce::SoftwareImageType());
        {
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            const int n = (int) hist.size();
            for (int x = 0; x < 600; ++x)
                for (int b = 0; b < B; ++b)
                {
                    const int i = n - 600 + x; const float v = i >= 0 ? hist[(size_t) i][(size_t) b] : 0.0f;
                    *reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, B - 1 - b)) = lut[(size_t) juce::jlimit (0, 255, (int) (v * 255.0f))];
                }
        }
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (img, gr, juce::RectanglePlacement::stretchToFit);
        auto yOf = [&] (double f) { return gr.getBottom() - (float) (std::log (f / 30.0) / std::log (16000.0 / 30.0)) * gr.getHeight(); };
        freqLabels (g, juce::Rectangle<float> (a.getX() + 2, gr.getY(), 26, gr.getHeight()), yOf);
        label (g, "LAST 30 S", { gr.getX() + 4, gr.getBottom() - 13, 80, 12 }, faint, 9);
        // the last seconds, per band
        auto br = bars.reduced (6, 4);
        label (g, "WHERE, LATELY", br.removeFromTop (12), faint, 9);
        const float bh = br.getHeight() / B;
        for (int b = 0; b < B; ++b)
        {
            const float v = avg[(size_t) b]; if (v < 0.02f) continue;
            g.setColour (v > 0.35f ? alert : v > 0.12f ? resp : lutColour (lut, 0.5f));
            g.fillRect (juce::Rectangle<float> (br.getX(), br.getBottom() - (b + 1) * bh, br.getWidth() * juce::jmin (1.0f, v * 2.0f), std::max (1.0f, bh)));
        }
    }
private:
    std::vector<std::pair<int, juce::String>> others; juce::String otherName; bool usingSide = false;
    std::array<float, Link::kBands> sideMine {}, sideOther {};
    std::deque<std::array<float, Link::kBands>> hist; std::array<float, Link::kBands> avg {}, lev {}, levAvg {};
    juce::Image img; double lastT = 0, sinceCol = 0;
};

//============================================================================== EMPTY: a place to fill
class EmptyView : public ModuleView
{
public:
    EmptyView (int t, ModCtx& c, int slot) : ModuleView (t, c, slot) { framed = false; setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1);
        const bool over = isMouseOver();
        g.setColour (over ? panel.brighter (0.06f) : panel.withAlpha (0.6f)); g.fillRoundedRectangle (r, 12);
        juce::Path p; p.addRoundedRectangle (r, 12); juce::Path d; const float dl[] = { 6, 5 };
        juce::PathStrokeType (1.2f).createDashedStroke (d, p, dl, 2); g.setColour (over ? text.withAlpha (0.6f) : grid.brighter (0.3f)); g.fillPath (d);
        const auto c = r.getCentre(); const float s = std::min (28.0f, std::min (r.getWidth(), r.getHeight()) * 0.2f);
        g.setColour (over ? pulse : dim); g.fillRect (c.x - s * 0.5f, c.y - 12 - 1.2f, s, 2.4f); g.fillRect (c.x - 1.2f, c.y - 12 - s * 0.5f, 2.4f, s);
        label (g, "CHOOSE A MODULE", juce::Rectangle<float> (r.getX(), c.y + s * 0.5f - 4, r.getWidth(), 16), over ? text : dim, 10.5f, juce::Justification::centred);
    }
    void draw (juce::Graphics&, juce::Rectangle<float>) override {}
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu m; m.addSectionHeader ("PUT HERE");
        addModuleMenu (m, 900, [] (int) { return false; });
        juce::Component::SafePointer<EmptyView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe == nullptr || r < 900 || r >= 900 + mCount || ! safe->ctx.swap) return;
            auto f = safe->ctx.swap; const int s = safe->slot; f (s, r - 900);
        });
    }
};

//============================================================================== SUB CONE
class ConeView : public ModuleView
{
public:
    using ModuleView::ModuleView;
    juce::String info() const override { return "THE SUB, AS A SPEAKER"; }
    void options (juce::PopupMenu& m) override { tintMenu (m, get ("tint", 0), [this] (juce::PopupMenu& p, int id, const char* t, bool on) { add (p, id, t, on); }); }
    void option (int id) override { if (id >= 70 && id < 75) set ("tint", id - 70); }
    void draw (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        auto& x = eng().lab; const auto col = tintChoice (get ("tint", 0));
        const float target = x.subPush; push += (target > push ? 0.6f : 0.18f) * (target - push);
        auto r = compact() ? a : a.withTrimmedBottom (18);
        const float side = std::min (r.getWidth(), r.getHeight()) * 0.92f; const auto c = r.getCentre();
        // the frame and the surround
        g.setColour (juce::Colour (0xff0d1117)); g.fillEllipse (juce::Rectangle<float> (side, side).withCentre (c));
        g.setColour (grid); g.drawEllipse (juce::Rectangle<float> (side, side).withCentre (c), 2.0f);
        for (int i = 0; i < 8; ++i) { const float ang = i * juce::MathConstants<float>::twoPi / 8; const float rr = side * 0.47f; g.setColour (grid); g.fillEllipse (c.x + std::cos (ang) * rr - 3, c.y + std::sin (ang) * rr - 3, 6, 6); }
        const float sur = side * 0.84f * (1.0f + 0.03f * push);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b222b), c.x, c.y - sur * 0.3f, juce::Colour (0xff07090c), c.x, c.y + sur * 0.5f, false));
        g.fillEllipse (juce::Rectangle<float> (sur, sur).withCentre (c));
        // the cone: it comes forward with the sub
        const float cone = side * 0.70f * (1.0f + 0.10f * push);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a313b).interpolatedWith (col, 0.18f * push), c.x - cone * 0.2f, c.y - cone * 0.3f, juce::Colour (0xff090b0f), c.x + cone * 0.3f, c.y + cone * 0.45f, true));
        g.fillEllipse (juce::Rectangle<float> (cone, cone).withCentre (c));
        for (int i = 1; i <= 5; ++i) { const float rr = cone * (0.25f + 0.13f * i); g.setColour (juce::Colours::white.withAlpha (0.035f + 0.04f * push)); g.drawEllipse (juce::Rectangle<float> (rr, rr).withCentre (c), 1.0f); }
        // the glow ring and the dust cap
        g.setColour (col.withAlpha (0.15f + 0.6f * push)); g.drawEllipse (juce::Rectangle<float> (cone, cone).withCentre (c), 2.0f + 6.0f * push);
        const float cap = side * 0.24f * (1.0f + 0.22f * push);
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.35f + 0.55f * push).brighter (0.3f), c.x - cap * 0.25f, c.y - cap * 0.3f, col.withAlpha (0.12f), c.x + cap * 0.4f, c.y + cap * 0.5f, true));
        g.fillEllipse (juce::Rectangle<float> (cap, cap).withCentre (c));
        if (compact()) return;
        const float hz = x.bassHz;
        label (g, hz > 0 ? "SUB  " + noteText (hz) + dotSep() + juce::String (hz, 1) + " Hz" : juce::String ("SUB"), a.removeFromBottom (16), dim, 10.5f, juce::Justification::centred);
    }
    float push = 0;
};
}

std::unique_ptr<ModuleView> createModule3 (int t, ModCtx& c, int slot)
{
    switch (t)
    {
        case mBeatGrid:      return std::make_unique<BeatGridView> (t, c, slot);
        case mPump:          return std::make_unique<PumpView> (t, c, slot);
        case mStereoSpectro: return std::make_unique<StereoSpectroView> (t, c, slot);
        case mKickShape:     return std::make_unique<PumpView> (mPump, c, slot);   // KICK SHAPE is retired: older layouts get PUMP
        case mMud:           return std::make_unique<MudView> (t, c, slot);
        case mTails:         return std::make_unique<TailsView> (t, c, slot);
        case mPitch:         return std::make_unique<PitchView> (t, c, slot);
        case mChords:        return std::make_unique<ChordsView> (t, c, slot);
        case mMasking:       return std::make_unique<MaskingView> (t, c, slot);
        case mEmpty:         return std::make_unique<EmptyView> (t, c, slot);
        default:             return std::make_unique<ConeView> (mCone, c, slot);
    }
}
}
