#include "PluginEditor.h"
#include <climits>
#include <BinaryData.h>
#include <juce_dsp/juce_dsp.h>

namespace dui
{
using R = juce::Rectangle<float>;

Fonts::Fonts()
{
    monoT = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
    monoB = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoSemiBold_ttf, BinaryData::JetBrainsMonoSemiBold_ttfSize);
    headT = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
}

static void text (juce::Graphics& g, const juce::Font& f, const juce::String& s, R r, juce::Colour c, juce::Justification j = juce::Justification::centredLeft, float kern = 0.0f)
{
    g.setFont (kern != 0.0f ? f.withExtraKerningFactor (kern) : f); g.setColour (c); g.drawText (s, r, j, true);
}
static juce::String dB (double v, int dec = 1) { return (v > 0.0499 ? "+" : v < -0.0499 ? "-" : "") + juce::String (std::abs (v), dec) + " dB"; }
static juce::String clock (double s) { const int t = (int) std::floor (s); return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2); }
static const char* kLower[dc::kStems] = { "drums", "bass", "other", "vocals" };
static const char* kPlays[dc::kStems] = { "the drums play", "the bass plays", "the other parts play", "the vocals play" };
static const juce::String kDot = juce::String::fromUTF8 ("\xc2\xb7");

// ---------------------------------------------------------------- layout (900 x 560)
static const R kLeft (18, 60, 614, 490), kRight (650, 52, 250, 508);
R UI::rSongBtn() const   { return { 538, 12, 76, 28 }; }
R UI::rA() const         { return { 622, 12, 28, 28 }; }
R UI::rB() const         { return { 650, 12, 28, 28 }; }
R UI::rDelta() const     { return { 686, 12, 60, 28 }; }
R UI::rRoomBtn() const   { return { 754, 12, 56, 28 }; }
R UI::rExportBtn() const { return { 818, 12, 64, 28 }; }
R UI::rStemRow (int k) const { return { 18, 192 + k * 76.0f, 614, 64 }; }
R UI::rStemBar (int k) const { const R r = rStemRow (k); return { r.getX() + 112, r.getY() + 22, 336, 20 }; }
R UI::rSolo (int k) const { const R r = rStemRow (k); return { r.getX() + 12, r.getY() + 38, 18, 16 }; }
R UI::rMute (int k) const { const R r = rStemRow (k); return { r.getX() + 34, r.getY() + 38, 18, 16 }; }
R UI::rKnob (int k) const { return { 666 + k * 109.0f, 160, 109, 92 }; }
R UI::rRef() const       { return { 666, 84, 76, 30 }; }
R UI::rStyle() const     { return { 742, 84, 66, 30 }; }
R UI::rMan() const       { return { 808, 84, 76, 30 }; }
R UI::rRefName() const   { return { 666, 120, 218, 28 }; }
R UI::rRoomToggle() const { return { 840, 274, 36, 20 }; }
R UI::rRoomLimit() const { return { 676, 318, 198, 14 }; }
R UI::rEqToggle() const  { return { 840, 340, 36, 20 }; }
R UI::rSectionToggle() const { return { 840, 385, 36, 20 }; }
R UI::rGuard() const     { return { 666, 434, 218, 54 }; }
R UI::rSecTag() const    { return { 330, 168, 300, 20 }; }
R UI::rCapture() const   { return { 18, 84, 260, 84 }; }
R UI::rLoad() const      { return { 18, 180, 260, 84 }; }
R UI::rModel() const     { return { 18, 276, 260, 182 }; }
R UI::rPick (int k) const { return { 32.0f + k * 120.0f, 308, 112, 28 }; }
R UI::rLookAgain() const { return { 32, 416, 112, 28 }; }
R UI::rOpenModels() const { return { 152, 416, 112, 28 }; }
R UI::rStop() const      { return { 802, 108, 80, 28 }; }
R UI::rRoomTab (int k) const { return { 530 + k * 66.0f, 12, 66, 28 }; }
R UI::rBack() const      { return { 812, 12, 70, 28 }; }
R UI::rModeAcc() const   { return { 262, 12, 78, 28 }; }
R UI::rEqBtn (int k) const { const R r = rStemRow (k); return { r.getX() + 56, r.getY() + 38, 26, 16 }; }
R UI::rEqPlot() const    { return { 58, 100, 800, 230 }; }
R UI::rEqTile (int b) const { return { 18 + b * 175.0f, 370, 163, 70 }; }
R UI::rEqOn() const      { return { 18, 452, 207, 36 }; }
R UI::rEqReset() const   { return { 237, 452, 110, 36 }; }
R UI::rModeLive() const  { return { 340, 12, 52, 28 }; }
R UI::rLiveModel() const { return { 18, 66, 614, 96 }; }
R UI::rResync() const    { return { 270, 71, 72, 20 }; }
R UI::rPlay() const      { return liveMode() ? R (30, 335, 72, 18) : rResync(); }
R UI::rLiveChange() const { return { 676, 340, 198, 26 }; }
R UI::rLivePlot() const  { return { 30, 92, 590, 226 }; }
R UI::rWave() const      { return { 30, 96, 590, 56 }; }
R UI::rAddLine() const   { return { 350, 71, 56, 20 }; }
R UI::rAutoLines() const { return { 412, 71, 48, 20 }; }
static const int kFocusOrder[dc::kStems] = { 3, 1, 0, 2 };         // as listed: vocals, bass, drums, other
R UI::rFocus (int k) const { int i = 0; while (kFocusOrder[i] != k) ++i; return { 30, 398.0f + i * 36.0f, 220, 30 }; }
R UI::rFader() const     { return { 290, 404, 28, 110 }; }
R UI::rFocusBtn (int b) const { return { 384.0f + b * 122.0f, 398, 114, 28 }; }
R UI::rLufs() const     { return { 840, 76, 36, 20 }; }
R UI::rExVersion (int v) const { return { 210 + v * 240.0f, 148, 240, 32 }; }
R UI::rExRow (int k) const { return { 210, 194 + k * 38.0f, 480, 32 }; }
R UI::rExGo() const      { return { 540, 452, 150, 36 }; }
R UI::rExClose() const   { return { 662, 92, 28, 28 }; }

float UI::barX (double rel, const R& bar) const { return bar.getX() + bar.getWidth() * (float) juce::jlimit (0.0, 1.0, (rel + 36.0) / 36.0); }

UI::UI (DecantProcessor& p) : proc (p)
{
    if (auto xml = juce::parseXML (juce::String::fromUTF8 (BinaryData::logo_svg, BinaryData::logo_svgSize))) logo = juce::Drawable::createFromSVG (*xml);
    setSize (kW, kH); startTimerHz (30);
    if (player()) setWantsKeyboardFocus (true);
    view = proc.session.view();
    makePaper();
}

bool UI::keyPressed (const juce::KeyPress& k)
{
    if (! player() || ! hasSong() || k != juce::KeyPress::spaceKey) return false;
    playStop(); return true;
}

void UI::timerCallback()
{
    if (! fixedView) { view = proc.session.view(); adaptLive(); }
    playhead = proc.session.playheadSeconds(); synced = proc.session.inSync();
    followSections();
    proc.session.watchStem (page == Page::eq ? eqFor : liveMode() && page == Page::main ? focus() : -1);
    if (! fixedView && ++modelTick >= 60)                         // every 2 s: new files in the Models folder are picked up by themselves
    {   modelTick = 0;
        int n = dc::Session::modelsFolder().getNumberOfChildFiles (juce::File::findFiles, "*.bin;*.pth");
        if (! view.haveFour || ! view.haveFine || ! view.haveLiveFiles) for (const auto& v : dc::Session::vst3Folders())   // (and something new in the VST3 folder, as long as any are missing)
            n = (n * 31 + (int) (v.getLastModificationTime().toMilliseconds() / 1000)) & 0x3fffffff;
        if (n != modelFiles && modelFiles >= 0 && ! view.lookingForModels) proc.session.lookForModels();
        modelFiles = n; }
    if (page == Page::eq) updateSpectrum();
    else if (liveMode() && page == Page::main) updateLiveSpectrum();
    repaint();
}

// power per FFT bin -> dB at the plot's points (20 Hz .. 20 kHz, log), each an average over a twelfth of an octave around
// it (the bins between read off a straight line, so the low end, a few bins an octave, comes out smooth too), tilted
// 3 dB an octave around 1 kHz so a balanced mix reads about level
void UI::powerToPoints (const float* power, int bins, double binHz, std::array<float, kSpecPts>& out)
{
    auto at = [&] (double hz) { const double q = juce::jlimit (1.0, (double) (bins - 1), hz / binHz); const int a = juce::jmin (bins - 2, (int) q); const double f = q - a;
                                return (double) power[a] + f * ((double) power[a + 1] - power[a]); };
    for (int i = 0; i < kSpecPts; ++i)
    {   const double hz = 20.0 * std::pow (1000.0, i / (double) (kSpecPts - 1)), lo = hz * std::pow (2.0, -1.0 / 24), hi = hz * std::pow (2.0, 1.0 / 24);
        const int M = juce::jlimit (3, 64, (int) std::ceil (2 * (hi - lo) / binHz));
        double e = 0, wsum = 0;
        for (int j = 0; j < M; ++j) { const double t = (j + 0.5) / M, w = 1.0 - std::abs (2 * t - 1); e += w * at (lo * std::pow (hi / lo, t)); wsum += w; }
        out[(size_t) i] = (float) (10 * std::log10 (e / wsum + 1e-30) + 3.0 * std::log2 (hz / 1000.0)); }
}

// the power at each bin, averaged over time like a meter (about 0.3 s at 30 pictures a second)
void UI::average (std::vector<float>& avg, const std::vector<float>& fresh, bool start)
{
    if (start || avg.size() != fresh.size()) { avg = fresh; return; }
    for (size_t b = 0; b < avg.size(); ++b) avg[b] += 0.12f * (fresh[b] - avg[b]);
}

// one picture's spectrum: the last N samples of a ring, windowed, power per bin (a full-scale sine reads 0 dB)
static void spectrumOf (const std::vector<float>& x, std::vector<float>& power)
{
    const int N = (int) x.size(); int order = 0; while ((1 << order) < N) ++order;
    static thread_local std::vector<float> buf, win;
    if ((int) win.size() != N) { win.resize ((size_t) N); for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N); }
    buf.assign ((size_t) (2 * N), 0.0f); for (int i = 0; i < N; ++i) buf[(size_t) i] = x[(size_t) i] * win[(size_t) i];
    juce::dsp::FFT fft (order); fft.performFrequencyOnlyForwardTransform (buf.data(), true);
    const float norm = 4.0f / (float) N; power.resize ((size_t) (N / 2 + 1));
    for (int b = 0; b <= N / 2; ++b) power[(size_t) b] = (buf[(size_t) b] * norm) * (buf[(size_t) b] * norm);
}

void UI::updateSpectrum()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    constexpr int order = 14, N = 1 << order;
    static thread_local std::vector<float> x ((size_t) N), pw;
    const long long w = proc.session.readScope (x.data(), N);
    if (w != specLastW && w >= N)
    {   specLastW = w; specLastNew = now;
        spectrumOf (x, pw); average (avgEq, pw, ! specLiveOn);
        powerToPoints (avgEq.data(), (int) avgEq.size(), proc.session.sampleRate() / N, specLive);
        specLiveOn = true; }
    if (now - specLastNew > 0.4) specLiveOn = false;               // stopped: the song's own, if there is one
    if (! specLiveOn && (specSongFor != eqFor || specSongLen != view.songSeconds) && ! liveMode())
    {   specSongFor = eqFor; specSongLen = view.songSeconds;
        const auto p = proc.session.songSpectrum (eqFor, order); specSongOk = ! p.empty();
        if (specSongOk)
        {   std::vector<float> q (p); const float norm = 4.0f / (float) N; for (auto& v : q) v *= norm * norm;
            powerToPoints (q.data(), (int) q.size(), (view.songRate > 0 ? view.songRate : proc.session.sampleRate()) / N, specSong); } }
}

void UI::adaptLive()
{
    if (! view.live) return;
    view.now = view.liveNow;
    dc::Plan p; p.gainDb = view.liveGainDb; p.heardDb = view.liveGainDb;
    for (int k = 0; k < dc::kStems; ++k)
    {   p.target.rel[k] = view.liveNow.rel[k] + view.liveGainDb[(size_t) k];   // where it is headed: the target, as far as the range allows
        p.trimUsed[(size_t) k] = proc.param (DecantProcessor::stemId ("trim", k));
        if (view.liveGainDb[(size_t) k] > 0) p.boostTotal += view.liveGainDb[(size_t) k]; else p.cutTotal -= view.liveGainDb[(size_t) k]; }
    view.plan = p;
}

void UI::chooseLiveModel()
{
    chooseFile ("Choose one of the four live model files (drums, bass, other, vocals)", "*.pth", [this] (const juce::File& f) { proc.session.setLiveModel (f); });
}

// ---------------------------------------------------------------- pieces
void UI::button (juce::Graphics& g, R r, const juce::String& t, bool on, bool strong)
{
    g.setColour (on ? (strong ? pal.rose : pal.line) : pal.glass.withAlpha (0.0f)); g.fillRoundedRectangle (r, 6);
    g.setColour (on && strong ? pal.rose : pal.edge); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
    text (g, on ? fonts.monoBold (11.5f) : fonts.mono (11.5f), t, r, on ? (strong ? pal.glass : pal.text) : pal.text, juce::Justification::centred, 0.06f);
}

void UI::knob (juce::Graphics& g, int k)
{
    const R r = rKnob (k); const juce::String id = k == 0 ? "amount" : "range";
    const float v = knobNorm (k); const bool sec = sectionKnobs();
    const juce::Point<float> c (r.getCentreX(), r.getY() + 32); const float rad = 24;
    const float st = -juce::MathConstants<float>::pi * 0.75f, span = juce::MathConstants<float>::pi * 1.5f;
    juce::Path tr; tr.addCentredArc (c.x, c.y, rad, rad, 0, st, st + span, true);
    g.setColour (pal.line); g.strokePath (tr, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path vp; vp.addCentredArc (c.x, c.y, rad, rad, 0, st, st + span * juce::jmax (0.002f, v), true);
    g.setColour (sec ? pal.gold : pal.rose); g.strokePath (vp, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float pv = knobValue (k);
    text (g, fonts.mono (12.5f), k == 0 ? juce::String (juce::roundToInt (pv)) + "%" : juce::String::fromUTF8 ("\xc2\xb1") + juce::String (pv, pv == std::floor (pv) ? 0 : 1), R (c.x - 26, c.y - 9, 52, 18), pal.text, juce::Justification::centred);
    text (g, fonts.mono (sec ? 10.5f : 11.0f), sec ? (k == 0 ? "SECTION AMOUNT" : "SECTION RANGE") : k == 0 ? "AMOUNT" : "RANGE dB", R (r.getX(), r.getY() + 66, r.getWidth(), 16), sec ? pal.gold : pal.muted, juce::Justification::centred, sec ? 0.0f : 0.08f);
}

static void toggleSwitch (juce::Graphics& g, R r, bool on, const Pal& pal)
{
    g.setColour (on ? pal.rose : pal.line); g.fillRoundedRectangle (r, r.getHeight() / 2);
    const float d = r.getHeight() - 4; g.setColour (pal.glass);
    g.fillEllipse (on ? r.getRight() - d - 2 : r.getX() + 2, r.getY() + 2, d, d);
}

// one button of a joined row: round only at the row's own ends, so its colour stays inside the outline
static juce::Path tabShape (R r, bool first, bool last)
{
    juce::Path p; r = r.withTrimmedTop (0.5f).withTrimmedBottom (0.5f).withTrimmedLeft (first ? 0.5f : 0.0f).withTrimmedRight (last ? 0.5f : 0.0f);
    p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 6, 6, first, last, first, last); return p;
}

// ---------------------------------------------------------------- the paper
// Off-white paper with a fine grain and a few long fibres, and some wine splashed on it here and there (well away
// from the controls). Drawn once at twice the size, from a fixed seed, so it looks the same every time.
void UI::makePaper()
{
    const int S = 2, W = kW * S, H = kH * S;
    paper = juce::Image (juce::Image::ARGB, W, H, true);
    {   juce::Image::BitmapData bd (paper, juce::Image::BitmapData::writeOnly);
        juce::Random rnd (20261227);
        std::vector<float> low ((size_t) ((W / 8 + 2) * (H / 8 + 2)));
        for (auto& v : low) v = rnd.nextFloat();
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {   const float fx = x / 8.0f, fy = y / 8.0f; const int ix = (int) fx, iy = (int) fy; const float ax = fx - ix, ay = fy - iy; const int rw = W / 8 + 2;
                const float cloud = (low[(size_t) (iy * rw + ix)] * (1 - ax) + low[(size_t) (iy * rw + ix + 1)] * ax) * (1 - ay) + (low[(size_t) ((iy + 1) * rw + ix)] * (1 - ax) + low[(size_t) ((iy + 1) * rw + ix + 1)] * ax) * ay;
                const float grain = rnd.nextFloat() - 0.5f;
                const float d = 4.0f * (cloud - 0.5f) + 5.0f * grain;
                bd.setPixelColour (x, y, juce::Colour ((juce::uint8) juce::jlimit (0, 255, (int) (244 + d)), (juce::uint8) juce::jlimit (0, 255, (int) (239 + d)), (juce::uint8) juce::jlimit (0, 255, (int) (230 + d * 1.1f)), (juce::uint8) 255)); } }
    juce::Graphics g (paper); g.addTransform (juce::AffineTransform::scale ((float) S));
    juce::Random rnd (7041);
    for (int i = 0; i < 260; ++i)                                     // fibres
    {   const float x = rnd.nextFloat() * kW, y = rnd.nextFloat() * kH, a = rnd.nextFloat() * juce::MathConstants<float>::twoPi, len = 6 + rnd.nextFloat() * 22;
        juce::Path f; f.startNewSubPath (x, y); f.quadraticTo (x + std::cos (a) * len * 0.5f + rnd.nextFloat() * 3, y + std::sin (a) * len * 0.5f + rnd.nextFloat() * 3, x + std::cos (a) * len, y + std::sin (a) * len);
        g.setColour (juce::Colour (0xff8a7460).withAlpha (0.05f + 0.05f * rnd.nextFloat())); g.strokePath (f, juce::PathStrokeType (0.4f)); }
    // a splash: a ragged blot, a darker rim where the wine dried, droplets thrown off in one direction, a thin trail
    auto splash = [&] (float cx, float cy, float r, float dir, float alpha, int seed)
    {   juce::Random q (seed); const juce::Colour wine (0xff7a0f24);
        juce::Path blot; const int pts = 40;
        for (int i = 0; i <= pts; ++i)
        {   const float a = juce::MathConstants<float>::twoPi * i / pts, rr = r * (0.75f + 0.35f * q.nextFloat() + 0.15f * std::sin (a * 3 + seed));
            const juce::Point<float> p (cx + std::cos (a) * rr, cy + std::sin (a) * rr * 0.85f);
            if (i == 0) blot.startNewSubPath (p); else blot.lineTo (p); }
        blot.closeSubPath(); blot = blot.createPathWithRoundedCorners (r * 0.4f);
        g.setColour (wine.withAlpha (alpha)); g.fillPath (blot);
        g.setColour (wine.withAlpha (alpha * 0.9f)); g.strokePath (blot, juce::PathStrokeType (r * 0.06f));
        for (int i = 0; i < 22; ++i)
        {   const float a = dir + (q.nextFloat() - 0.5f) * 1.6f, dist = r * (1.1f + q.nextFloat() * 2.6f), dr = r * (0.04f + 0.16f * q.nextFloat()) * (1.6f - dist / (r * 4));
            g.setColour (wine.withAlpha (alpha * (0.8f + 0.4f * q.nextFloat()))); g.fillEllipse (cx + std::cos (a) * dist - dr, cy + std::sin (a) * dist - dr, 2 * dr, 2 * dr * (0.8f + 0.4f * q.nextFloat())); }
        juce::Path trail; trail.startNewSubPath (cx + std::cos (dir) * r * 0.8f, cy + std::sin (dir) * r * 0.8f);
        trail.lineTo (cx + std::cos (dir) * r * 2.4f, cy + std::sin (dir) * r * 2.4f);
        g.setColour (wine.withAlpha (alpha * 0.7f)); g.strokePath (trail, juce::PathStrokeType (r * 0.12f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); };
    splash (300, 6, 16, 2.4f, 0.09f, 3);                             // the header, between the tagline and the status
    splash (900, 560, 30, 3.9f, 0.10f, 11);                          // the lower right corner
    splash (8, 520, 16, -0.4f, 0.09f, 5);                            // the lower left edge
    splash (642, 300, 7, 1.2f, 0.10f, 17);                           // a drop on the divider
}

// ---------------------------------------------------------------- paint
void UI::paint (juce::Graphics& g)
{
    g.drawImage (paper, getLocalBounds().toFloat());
    drawHeader (g);
    if (page == Page::eq) drawEq (g);
    else if (liveMode()) drawLive (g);
    else if (page == Page::room && hasSong()) drawRoom (g);
    else if (hasSong() && view.stage != dc::Stage::separating && view.stage != dc::Stage::capturing) drawMain (g);
    else drawFirstRun (g);
    if (page == Page::exporter && hasSong() && ! liveMode()) drawExport (g);
}

void UI::drawHeader (juce::Graphics& g)
{
    const float lh = 26, lw = lh * 3614.0f / 1112.0f;                // the traced logo's proportions
    if (logo != nullptr) logo->drawWithin (g, R (18, 13, lw, lh), juce::RectanglePlacement::centred, 1.0f);
    text (g, fonts.mono (11), "STEM BALANCER", R (18 + lw + 14, 14, 140, 24), pal.muted, juce::Justification::centredLeft, 0.08f);
    g.setColour (pal.line); g.fillRect (R (0, 52, (float) kW, 1));
    // the mode: ACCURATE (the song separated first, the best model) or LIVE (separated as it plays)
    {   const bool lv = liveMode();
        g.setColour (pal.edge); g.drawRoundedRectangle (R (rModeAcc().getX(), 12, rModeAcc().getWidth() + rModeLive().getWidth(), 28).reduced (0.5f), 6, 1);
        g.setColour (pal.line); g.fillRoundedRectangle (lv ? rModeLive() : rModeAcc(), 6);
        text (g, fonts.mono (10.5f), "ACCURATE", rModeAcc(), lv ? pal.muted : pal.text, juce::Justification::centred, 0.04f);
        text (g, fonts.mono (10.5f), "LIVE", rModeLive(), lv ? pal.text : pal.muted, juce::Justification::centred, 0.04f); }
    if (page == Page::eq)
    {   text (g, fonts.mono (11), "STEM EQ", R (450, 12, 76, 28), pal.muted, juce::Justification::centredRight, 0.06f);
        for (int k = 0; k < dc::kStems; ++k)
        {   const R r = rRoomTab (k); const bool on = k == eqFor;
            g.setColour (on ? pal.stem[k] : pal.glass); g.fillPath (tabShape (r, k == 0, k == dc::kStems - 1));
            text (g, on ? fonts.monoBold (11) : fonts.mono (11), dc::kNames[k], r, on ? pal.glass : pal.muted, juce::Justification::centred, 0.04f); }
        g.setColour (pal.edge); g.drawRoundedRectangle (R (530, 12, 264, 28).reduced (0.5f), 6, 1);
        button (g, rBack(), "BACK", false);
        return; }
    if (page == Page::room && hasSong() && ! liveMode())
    {   text (g, fonts.mono (11), "ROOM FOR", R (450, 12, 76, 28), pal.muted, juce::Justification::centredRight, 0.06f);
        for (int k = 0; k < dc::kStems; ++k)
        {   const R r = rRoomTab (k); const bool on = k == roomFor;
            g.setColour (on ? pal.stem[k] : pal.glass); g.fillPath (tabShape (r, k == 0, k == dc::kStems - 1));
            text (g, on ? fonts.monoBold (11) : fonts.mono (11), dc::kNames[k], r, on ? pal.glass : pal.muted, juce::Justification::centred, 0.04f); }
        g.setColour (pal.edge); g.drawRoundedRectangle (R (530, 12, 264, 28).reduced (0.5f), 6, 1);
        button (g, rBack(), "BACK", false);
        return; }
    // status
    juce::String st; juce::Colour dot = pal.dim;
    if (view.stage == dc::Stage::separating) { st = "DECANTING " + juce::String ((int) (view.progress * 100)) + "%"; dot = pal.gold; }
    else if (proc.session.capturing()) { st = "CAPTURING " + clock (proc.session.capturedSeconds()); dot = pal.rose; }
    else if (hasSong()) { st = player() ? juce::String (proc.session.playing() ? "PLAYING" : "STOPPED") : synced ? juce::String ("IN SYNC") : juce::String ("PASSING THROUGH"); dot = (player() ? proc.session.playing() : synced) ? pal.ok : pal.dim; if (view.planning) st = "UPDATING"; }
    else st = "NO SONG YET";
    if (liveMode())
    {   if (view.liveLoading) { st = "LOADING THE MODEL"; dot = pal.gold; }
        else if (! view.haveLiveModel) { st = "NO LIVE MODEL"; dot = pal.rose; }
        else if (view.liveDelay <= 0) { st = "STARTING"; dot = pal.gold; }
        else if (view.stage == dc::Stage::separating) { st = "LIVE MODEL " + kDot + " DECANTING " + juce::String ((int) (view.progress * 100)) + "%"; dot = pal.gold; }
        else if (proc.session.capturing()) { st = "LIVE MODEL " + kDot + " CAPTURING " + clock (proc.session.capturedSeconds()); dot = pal.rose; }
        else if (proc.session.liveStems() == 1) { st = "DECANTED STEMS"; dot = pal.ok; }
        else { st = "LIVE MODEL " + kDot + " LOAD " + juce::String (juce::roundToInt (view.liveLoad * 100)) + "%"; dot = hasSong() ? pal.gold : pal.ok; } }
    const float right = rSongBtn().getX();
    const float tw = juce::GlyphArrangement::getStringWidth (fonts.mono (10.5f).withExtraKerningFactor (0.06f), st);
    text (g, fonts.mono (10.5f), st, R (right - 12 - tw, 14, tw, 24), pal.muted, juce::Justification::centredRight, 0.06f);
    g.setColour (dot); g.fillEllipse (right - 24 - tw, 22.5f, 7, 7);
    button (g, rSongBtn(), juce::String::fromUTF8 ("SONG \xe2\x96\xbe"), false);   // (in LIVE too: a decanted song gives LIVE its clean stems)
    const bool cmp = proc.param ("compare") > 0.5f;
    g.setColour (pal.edge); g.drawRoundedRectangle (R (rA().getX(), 12, 56, 28).reduced (0.5f), 6, 1);
    g.setColour (pal.rose); g.fillRoundedRectangle (cmp ? rB() : rA(), 6);
    text (g, fonts.monoBold (11.5f), "A", rA(), cmp ? pal.muted : pal.glass, juce::Justification::centred);
    text (g, fonts.monoBold (11.5f), "B", rB(), cmp ? pal.glass : pal.muted, juce::Justification::centred);
    button (g, rDelta(), "DELTA", proc.param ("delta") > 0.5f, true);
    button (g, rRoomBtn(), "ROOM", page == Page::room && ! liveMode(), false);
    button (g, rExportBtn(), "EXPORT", page == Page::exporter && ! liveMode(), false);
    if (liveMode())                                                // (a song's own: faded in LIVE)
    {   g.setColour (pal.glass.withAlpha (0.65f)); g.fillRect (rRoomBtn().expanded (1)); g.fillRect (rExportBtn().expanded (1)); }
}

void UI::drawLiveOverview (juce::Graphics& g, R ov)
{
    if (! view.haveLiveModel)
    {   g.setColour (pal.rose); g.drawRoundedRectangle (ov.reduced (0.5f), 8, 1);
        text (g, fonts.monoBold (12), view.liveLoading ? juce::String ("LOADING THE LIVE MODEL") : juce::String ("LIVE NEEDS ITS MODEL"), R (ov.getX() + 14, ov.getY() + 12, 400, 18), pal.text, juce::Justification::centredLeft, 0.1f);
        g.setFont (fonts.mono (10.5f)); g.setColour (view.liveModelDetail.isNotEmpty() ? pal.rose : pal.muted);
        g.drawFittedText (view.liveModelDetail.isNotEmpty() ? view.liveModelDetail
                          : juce::String ("It comes in the download. Put the whole unzipped DECANT folder in your VST3 folder (click here to open it): DECANT finds it there by itself. LIVE is lighter than ACCURATE: rougher stems, nothing to capture or load first."),
                          R (ov.getX() + 14, ov.getY() + 38, ov.getWidth() - 28, 50).toNearestInt(), juce::Justification::topLeft, 3, 1.0f);
        return; }
    text (g, fonts.mono (11), juce::String ("LIVE ") + kDot + " BALANCING WHAT PLAYS", R (ov.getX() + 12, ov.getY() + 8, 300, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    text (g, fonts.mono (11), "DELAY " + juce::String (view.liveDelay, 1) + " s " + kDot + " LOAD " + juce::String (juce::roundToInt (view.liveLoad * 100)) + "%",
          R (ov.getRight() - 312, ov.getY() + 8, 300, 16), pal.muted, juce::Justification::centredRight, 0.06f);
    g.setFont (fonts.mono (10.5f)); g.setColour (pal.text);
    g.drawFittedText (view.liveSettled ? juce::String ("The balance of the last 20 s of sound, moving slowly as the song moves.") + (player() ? "" : " The DAW lines the delay up.")
                                       : juce::String ("Listening: it moves after 4 s of sound.") + (player() ? "" : " The DAW lines the delay up."),
                      R (ov.getX() + 12, ov.getY() + 34, ov.getWidth() - 24, 30).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    if (view.liveMisses > 0)
        text (g, fonts.monoBold (10.5f), "FELL BEHIND " + juce::String (view.liveMisses) + (view.liveMisses == 1 ? " TIME" : " TIMES") + ": THE SONG PASSED THROUGH UNTOUCHED THERE",
              R (ov.getX() + 12, ov.getY() + 70, ov.getWidth() - 24, 16), pal.rose, juce::Justification::centredLeft, 0.02f);
}

// LIVE: the song as it comes in (grey) and the focus as it goes out (its colour, after its fader and EQ), the same moments
void UI::updateLiveSpectrum()
{
    constexpr int order = 14, N = 1 << order;
    static thread_local std::vector<float> a ((size_t) N), b ((size_t) N), pa, pb;
    if (specFocusFor != focus()) { specFocusFor = focus(); avgFocus.clear(); }   // a new focus: from its own sound only
    const long long w = proc.session.readScope (a.data(), N); proc.session.readScopeIn (b.data(), N);
    if (w == specLiveW || w < N) return;
    specLiveW = w;
    spectrumOf (a, pa); spectrumOf (b, pb);
    average (avgFocus, pa, avgFocus.empty()); average (avgIn, pb, avgIn.empty());
    powerToPoints (avgFocus.data(), (int) avgFocus.size(), proc.session.sampleRate() / N, specFocus);
    powerToPoints (avgIn.data(), (int) avgIn.size(), proc.session.sampleRate() / N, specIn);
    specInOn = true;
}

void UI::drawLive (juce::Graphics& g)
{
    const int fk = focus();
    // the spectrum
    const R card (18, 64, 614, 292), plot = rLivePlot();
    g.setColour (pal.panel); g.fillRoundedRectangle (card, 8);
    if (! view.haveLiveModel) drawLiveOverview (g, R (18, 66, 614, 96));
    else
    {   const bool clean = proc.session.liveStems() == 1;
        text (g, fonts.mono (11), clean ? juce::String ("STEMS: THE DECANTED SONG") : juce::String ("STEMS: THE LIVE MODEL"), R (30, 70, 300, 16), clean ? pal.ok : pal.muted, juce::Justification::centredLeft, 0.08f);
        g.setColour (pal.dim); g.fillRect (R (330, 77, 18, 2.5f));
        text (g, fonts.mono (10.5f), "AS IT COMES IN", R (352, 70, 110, 16), pal.muted, juce::Justification::centredLeft);
        g.setColour (pal.stem[fk]); g.fillRect (R (470, 77, 18, 2.5f));
        text (g, fonts.mono (10.5f), juce::String (dc::kNames[fk]), R (492, 70, 120, 16), pal.stem[fk], juce::Justification::centredLeft, 0.04f);
        if (view.liveMisses > 0)
            text (g, fonts.monoBold (10.5f), "FELL BEHIND " + juce::String (view.liveMisses) + "x: PASSED THROUGH THERE", R (300, 334, 320, 16), pal.rose, juce::Justification::centredRight, 0.02f); }
    auto xOf = [&] (double hz) { return plot.getX() + plot.getWidth() * (float) (std::log (hz / 20.0) / std::log (1000.0)); };
    auto yOf = [&] (float db) { return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 90.0f) / 78.0f); };   // -90 .. -12 dB
    if (view.haveLiveModel)
    {   for (int i = 1; i < 4; ++i) { g.setColour (pal.line.withAlpha (0.7f)); g.fillRect (R (plot.getX(), plot.getY() + plot.getHeight() * i / 4.0f, plot.getWidth(), 1)); }
        const double ticks[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 }; const char* tl[] = { "20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k" };
        for (int i = 0; i < 10; ++i)
        {   g.setColour (pal.line.withAlpha (0.7f)); g.fillRect (R (xOf (ticks[i]) - 0.5f, plot.getY(), 1, plot.getHeight()));
            text (g, fonts.mono (10), tl[i], R (juce::jlimit (plot.getX(), plot.getRight() - 40, xOf (ticks[i]) - 20), plot.getBottom() + 4, 40, 14), pal.muted,
                  i == 0 ? juce::Justification::centredLeft : i == 9 ? juce::Justification::centredRight : juce::Justification::centred); }
        auto curve = [&] (const std::array<float, kSpecPts>& sp, juce::Colour c, float fillA, float lineW)
        {   juce::Path body, edge; body.startNewSubPath (plot.getX(), plot.getBottom());
            for (int i = 0; i < kSpecPts; ++i)
            {   const juce::Point<float> q (plot.getX() + plot.getWidth() * (float) i / (kSpecPts - 1), yOf (sp[(size_t) i]));
                body.lineTo (q); if (i == 0) edge.startNewSubPath (q); else edge.lineTo (q); }
            body.lineTo (plot.getRight(), plot.getBottom()); body.closeSubPath();
            g.setColour (c.withAlpha (fillA)); g.fillPath (body);
            g.setColour (c); g.strokePath (edge, juce::PathStrokeType (lineW)); };
        if (specInOn)
        {   curve (specIn, pal.dim.withAlpha (0.9f), 0.16f, 1.2f);
            curve (specFocus, pal.stem[fk], 0.22f, 1.8f); }
        if (player() && hasSong()) button (g, rPlay(), proc.session.playing() ? "STOP" : "PLAY", proc.session.playing());
        if (! specInOn) text (g, fonts.mono (10.5f), player() ? (hasSong() ? "Press PLAY: the spectrum shows here." : "Load a song with SONG, or unmute the input in the audio settings.") : "Play something on this track: the spectrum shows here.", plot, pal.muted, juce::Justification::centred); }

    // the focus and its gain
    const R fc (18, 366, 614, 184);
    g.setColour (pal.panel); g.fillRoundedRectangle (fc, 8);
    text (g, fonts.mono (10.5f), "FOCUS", R (30, 376, 100, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    for (int k = 0; k < dc::kStems; ++k)
    {   const R r = rFocus (k); const bool on = k == fk; const float gv = proc.param (DecantProcessor::stemId ("gain", k));
        g.setColour (on ? pal.stem[k] : pal.glass); g.fillRoundedRectangle (r, 6);
        if (! on) { g.setColour (pal.edge); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1); g.setColour (pal.stem[k]); g.fillEllipse (r.getX() + 12, r.getCentreY() - 4, 8, 8); }
        text (g, on ? fonts.monoBold (11.5f) : fonts.mono (11.5f), dc::kNames[k], R (r.getX() + 28, r.getY(), 110, r.getHeight()), on ? pal.glass : pal.text, juce::Justification::centredLeft, 0.06f);
        text (g, fonts.mono (11.5f), dB (gv), R (r.getRight() - 92, r.getY(), 80, r.getHeight()), on ? pal.glass : std::abs (gv) < 0.05f ? pal.muted : pal.text, juce::Justification::centredRight); }
    {   const R f = rFader(); const float gv = proc.param (DecantProcessor::stemId ("gain", fk));
        text (g, fonts.mono (10.5f), "GAIN", R (f.getX() - 20, 376, 68, 16), pal.muted, juce::Justification::centred, 0.08f);
        const float cx = f.getCentreX(), top = f.getY(), bot = f.getBottom();
        auto yG = [&] (float db) { return bot - (bot - top) * (db + 12.0f) / 24.0f; };
        g.setColour (pal.line); g.fillRoundedRectangle (R (cx - 3, top, 6, bot - top), 3);
        const float y0 = yG (0), yv = yG (gv);
        g.setColour (pal.stem[fk]); g.fillRect (R (cx - 3, juce::jmin (y0, yv), 6, std::abs (yv - y0)));
        for (float db : { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f })
        {   g.setColour (db == 0 ? pal.muted : pal.edge); g.fillRect (R (cx + 9, yG (db) - 0.5f, db == 0 ? 8.0f : 5.0f, 1));
            text (g, fonts.mono (9.5f), (db > 0 ? "+" : "") + juce::String ((int) db), R (cx + 20, yG (db) - 6, 26, 12), pal.muted, juce::Justification::centredLeft); }
        const R th (cx - 14, yv - 7, 28, 14);
        g.setColour (pal.glass); g.fillRoundedRectangle (th, 4);
        g.setColour (dragId.startsWith ("gain") ? pal.text : pal.stem[fk]); g.drawRoundedRectangle (th.reduced (0.5f), 4, 1.5f);
        g.fillRect (R (cx - 7, yv - 0.75f, 14, 1.5f));
        text (g, fonts.monoBold (12), dB (gv), R (cx - 44, 520, 88, 18), std::abs (gv) < 0.05f ? pal.muted : pal.text, juce::Justification::centred); }
    {   // the focus: only what its fader changes (DELTA), and its own EQ
        const bool dOn = proc.param ("fdelta") > 0.5f, eqOn = ! proc.userEq()[(size_t) fk].flat();
        const juce::String names[2] = { "DELTA", "STEM EQ" }; const bool ons[2] = { dOn, eqOn };
        for (int b = 0; b < 2; ++b)
        {   const R r = rFocusBtn (b);
            g.setColour (ons[b] ? pal.stem[fk] : pal.glass); g.fillRoundedRectangle (r, 6);
            g.setColour (ons[b] ? juce::Colours::transparentBlack : pal.edge); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
            text (g, fonts.mono (10.5f), names[b], r, ons[b] ? pal.glass : pal.text, juce::Justification::centred, 0.06f); }
        g.setFont (fonts.mono (10)); g.setColour (pal.muted);
        g.drawFittedText (dOn ? "Hearing only what the " + juce::String (kLower[fk]) + " fader adds or takes away." : juce::String ("DELTA: hear only what this fader adds or takes away."),
                          juce::Rectangle<int> (384, 430, 236, 26), juce::Justification::topLeft, 2, 1.0f);
        // every fader at a glance
        text (g, fonts.mono (10.5f), "FADERS", R (384, 458, 120, 14), pal.muted, juce::Justification::centredLeft, 0.08f);
        for (int i = 0; i < dc::kStems; ++i)
        {   const int k = kFocusOrder[i]; const float y = 474 + i * 17.0f;
            const double tot = proc.param (DecantProcessor::stemId ("gain", k));
            text (g, fonts.mono (10.5f), dc::kNames[k], R (384, y, 70, 15), pal.stem[k], juce::Justification::centredLeft, 0.04f);
            const R bar (458, y + 5.5f, 92, 4); g.setColour (pal.line); g.fillRoundedRectangle (bar, 2);
            const float mid = bar.getCentreX(), x = mid + bar.getWidth() / 2 * (float) juce::jlimit (-1.0, 1.0, tot / 12.0);
            g.setColour (pal.stem[k]); g.fillRect (R (juce::jmin (mid, x), bar.getY(), std::abs (x - mid), bar.getHeight()));
            g.setColour (pal.muted); g.fillRect (R (mid - 0.5f, bar.getY() - 2, 1, bar.getHeight() + 4));
            text (g, fonts.mono (10.5f), dB (tot), R (554, y, 62, 15), std::abs (tot) < 0.05 ? pal.muted : pal.text, juce::Justification::centredRight); } }

    // the right panel: the peak guard, and LIVE itself
    g.setColour (pal.line); g.fillRect (R (650, 53, 1, (float) kH - 53));
    {   const R mc (666, 64, 218, 132); const bool on = proc.param ("guard") > 0.5f;
        g.setColour (pal.panel); g.fillRoundedRectangle (mc, 8);
        text (g, fonts.monoBold (12), "PEAK GUARD", R (676, 76, 140, 20), pal.text, juce::Justification::centredLeft, 0.08f);
        toggleSwitch (g, rLufs(), on, pal);
        g.setFont (fonts.mono (10.5f)); g.setColour (pal.muted);
        g.drawFittedText ("When a lift would push the peaks above the song's own (or into the red), it turns the output down. It never turns it up.",
                          juce::Rectangle<int> (676, 102, 198, 56), juce::Justification::topLeft, 4, 1.0f);
        text (g, fonts.mono (10.5f), "NOW", R (676, 168, 60, 16), pal.muted);
        text (g, fonts.mono (10.5f), ! on ? juce::String ("off") : proc.session.matchDb() < -0.05f ? dB (proc.session.matchDb()) : juce::String ("not needed"), R (736, 168, 138, 16), on ? pal.text : pal.muted, juce::Justification::centredRight); }
    const R lc (666, 208, 218, 168);
    g.setColour (pal.panel); g.fillRoundedRectangle (lc, 8);
    text (g, fonts.monoBold (12), "LIVE", R (676, 220, 140, 20), pal.text, juce::Justification::centredLeft, 0.08f);
    g.setFont (fonts.mono (10.5f)); g.setColour (pal.muted);
    g.drawFittedText (hasSong() ? juce::String ("While this song plays here, LIVE uses its decanted stems (much cleaner); anything else gets the live model.")
                                : juce::String ("For much cleaner stems, decant the song first (SONG menu): LIVE then uses them while it plays here."),
                      juce::Rectangle<int> (676, 244, 198, 70), juce::Justification::topLeft, 5, 1.0f);
    text (g, fonts.mono (10.5f), "MODEL", R (676, 314, 60, 16), pal.muted);
    text (g, fonts.mono (10.5f), view.haveLiveModel ? juce::String ("4 files ") + kDot + " ready" : view.liveLoading ? juce::String ("loading") : juce::String ("not chosen"),
          R (736, 314, 138, 16), view.haveLiveModel ? pal.text : pal.rose, juce::Justification::centredRight);
    button (g, rLiveChange(), view.haveLiveModel ? "CHANGE MODEL" : "CHOOSE MODEL", ! view.haveLiveModel, ! view.haveLiveModel);
    auto line = [&] (float y, const juce::String& a, const juce::String& b, juce::Colour c)
    { text (g, fonts.mono (10.5f), a, R (666, y, 110, 16), pal.muted); text (g, fonts.mono (10.5f), b, R (770, y, 114, 16), c, juce::Justification::centredRight); };
    line (490, "DELAY", view.liveDelay > 0 ? juce::String (view.liveDelay, 2) + " s" : juce::String ("-"), pal.text);
    line (510, "LOAD", juce::String (juce::roundToInt (view.liveLoad * 100)) + "% of real time", pal.text);
    line (530, "PASSED THROUGH", view.liveMisses == 0 ? juce::String ("never") : juce::String (view.liveMisses) + " blocks", view.liveMisses == 0 ? pal.ok : pal.rose);
}

void UI::drawMain (juce::Graphics& g)
{
    // the song overview
    const R ov (18, 66, 614, 96);
    g.setColour (pal.panel); g.fillRoundedRectangle (ov, 8);
    const bool live = liveMode();
    if (live) drawLiveOverview (g, ov);
    else
    {   // the song's length and its own tempo; when the DAW runs at another tempo, a clip it stretches no longer plays like the song
        auto bpmText = [] (double b) { return std::abs (b - std::round (b)) < 0.05 ? juce::String (juce::roundToInt (b)) : juce::String (b, 1); };
        juce::String head = juce::String ("SONG ") + kDot + juce::String (" ") + clock (view.songSeconds);
        if (view.songBpm > 0) head += juce::String (" ") + kDot + juce::String (" ") + bpmText (view.songBpm) + " BPM";
        text (g, fonts.mono (11), head, R (ov.getX() + 12, ov.getY() + 8, 240, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
        const bool off = ! synced && view.songBpm > 0 && view.hostBpm > 0 && std::abs (view.hostBpm / view.songBpm - 1.0) > 0.002;   // (in sync, the tempo does not matter)
        const bool lined = proc.session.lineUp() != LLONG_MIN, trouble = lined && ! synced && proc.session.syncTrouble() > 0;
        if (trouble && ! off)
            text (g, fonts.monoBold (11), proc.session.syncTrouble() == 2 ? juce::String ("THIS TRACK PLAYS IT DIFFERENTLY: STRETCHED, PROCESSED OR ANOTHER FILE?")
                                                                         : juce::String ("THE TRACK PLAYS IT OVER 12 dB LOUDER OR QUIETER"),
                  R (ov.getRight() - 452, ov.getY() + 8, 440, 16), pal.rose, juce::Justification::centredRight, 0.0f);
        else if (off) text (g, fonts.monoBold (11), "DAW AT " + bpmText (view.hostBpm) + " BPM: SET IT TO " + bpmText (view.songBpm) + " OR TURN CLIP STRETCH OFF",
                       R (ov.getRight() - 372, ov.getY() + 8, 360, 16), pal.rose, juce::Justification::centredRight, 0.02f);
        else text (g, fonts.mono (11), view.songName.toUpperCase(), R (ov.getRight() - 148, ov.getY() + 8, 136, 16), pal.muted, juce::Justification::centredRight, 0.04f);
        button (g, rAddLine(), "+ LINE", false);                     // a section line at the playhead
        if (proc.session.sectionsByHand()) button (g, rAutoLines(), "AUTO", false);
        if (player()) button (g, rPlay(), proc.session.playing() ? "STOP" : "PLAY", proc.session.playing());
        else button (g, rResync(), "RESYNC", false);               // where the song plays: found again
    }
    const R wave (ov.getX() + 12, ov.getY() + 30, ov.getWidth() - 24, 56);
    const float ph = view.songSeconds > 0 ? (float) (playhead / view.songSeconds) : 0;
    if (! view.overview.empty() && ! live)
    {   const int bars = 150; const float bw = wave.getWidth() / bars;
        for (int i = 0; i < bars; ++i)
        {   float v = 0; const size_t a = view.overview.size() * (size_t) i / bars, b = juce::jmax (a + 1, view.overview.size() * (size_t) (i + 1) / bars);
            for (size_t t = a; t < b; ++t) v = juce::jmax (v, view.overview[t]);
            const float h = juce::jmax (2.0f, v * wave.getHeight());
            g.setColour ((float) i / bars < ph ? pal.rose : pal.edge);
            g.fillRoundedRectangle (wave.getX() + i * bw + 0.5f, wave.getCentreY() - h / 2, juce::jmax (1.0f, bw - 1.5f), h, 1); } }
    if (! live && proc.param ("sections") > 0.5f && view.songSeconds > 0 && view.songRate > 0)     // where each section starts: drag, double-click, ctrl + drag
    {   const auto starts = secStarts();
        auto edge = [&] (int i) { return i == 0 ? wave.getX() : i > (int) starts.size() ? wave.getRight() : secX (starts[(size_t) i - 1]); };
        if (copyFrom >= 0)                                             // ctrl + drag: this section's balance onto another
        {   g.setColour (pal.rose.withAlpha (0.10f)); g.fillRect (R (edge (copyFrom), wave.getY() - 6, edge (copyFrom + 1) - edge (copyFrom), wave.getHeight() + 12));
            if (copyTo >= 0 && copyTo != copyFrom) { g.setColour (pal.gold.withAlpha (0.22f)); g.fillRect (R (edge (copyTo), wave.getY() - 6, edge (copyTo + 1) - edge (copyTo), wave.getHeight() + 12)); } }
        if (selSec >= 0 && selSec <= (int) starts.size())               // the picked section
        {   g.setColour (pal.gold.withAlpha (0.16f)); g.fillRect (R (edge (selSec), wave.getY() - 6, edge (selSec + 1) - edge (selSec), wave.getHeight() + 12));
            g.setColour (pal.gold); g.fillRect (R (edge (selSec), wave.getBottom() + 6, edge (selSec + 1) - edge (selSec), 2)); }
        for (size_t i = 0; i < view.plan.sections.size() && i <= starts.size(); ++i)    // a section given another's balance: a small mark
            if (view.plan.sections[i].copied) { g.setColour (pal.gold); g.fillRoundedRectangle (R (edge ((int) i) + 3, wave.getY() - 6, 10, 4), 1.5f); }
        for (size_t i = 0; i < starts.size(); ++i)
        {   const float x = secDrag == (int) i + 1 ? secX (secDragFrame) : secX (starts[i]);
            const bool hot = secDrag == (int) i + 1 || secLineAt (hover) == (int) i + 1;
            g.setColour (pal.gold.withAlpha (hot ? 1.0f : 0.8f)); g.fillRect (R (x - (hot ? 1.0f : 0.5f), wave.getY() - 6, hot ? 2.5f : 1.5f, wave.getHeight() + 12));
            juce::Path tri; tri.addTriangle (x - 4, wave.getY() - 8, x + 4, wave.getY() - 8, x, wave.getY() - 3); g.fillPath (tri); } }
    if (! live) { g.setColour (pal.text); g.fillRect (R (wave.getX() + ph * wave.getWidth() - 1, wave.getY() - 2, 2, wave.getHeight() + 4)); }

    // column heads
    text (g, fonts.mono (10.5f), "STEM", R (20, 170, 90, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    text (g, fonts.mono (10.5f), "NOW", R (144, 170, 40, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    g.setColour (pal.dim); g.drawRect (R (132, 174, 8, 8), 1);
    g.setColour (pal.text); g.fillRect (R (192, 174, 8, 8));
    text (g, fonts.mono (10.5f), "AFTER", R (204, 170, 50, 16), pal.text, juce::Justification::centredLeft, 0.08f);
    g.setColour (pal.text); g.fillRect (R (264, 172, 2, 12));
    text (g, fonts.mono (10.5f), "TARGET", R (270, 170, 60, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    if (proc.targetMode() == 2) { g.setColour (pal.rose.withAlpha (0.18f)); g.fillRect (R (336, 173, 14, 10)); text (g, fonts.mono (10.5f), "STYLE RANGE", R (354, 170, 110, 16), pal.muted, juce::Justification::centredLeft, 0.08f); }
    text (g, fonts.mono (10.5f), "CHANGE", R (480, 170, 150, 16), pal.muted, juce::Justification::centredRight, 0.08f);

    dc::Plan pl; dc::Balance nowShown; const bool secOn = sectionShown (pl, nowShown);
    bool anyRoom = false; for (double d : pl.roomDb) anyRoom |= d > 0;
    if (! secOn && wholeSong && proc.param ("sections") > 0.5f && view.plan.sections.size() > 1)
    {   const R tag = rSecTag(); g.setColour (pal.panel); g.fillRoundedRectangle (tag, 4); g.setColour (pal.gold); g.drawRoundedRectangle (tag.reduced (0.5f), 4, 1);
        text (g, fonts.mono (10.5f), "WHOLE SONG " + kDot + " CLICK TO FOLLOW THE SECTIONS", tag, pal.text, juce::Justification::centred); }
    if (secOn)                                                         // which section the rows are showing
    {   const auto st = secStarts(); const double r = view.songRate;
        const double a = selSec == 0 ? 0.0 : st[(size_t) selSec - 1] / r, b = selSec < (int) st.size() ? st[(size_t) selSec] / r : view.songSeconds;
        const R tag = rSecTag(); g.setColour (pal.gold); g.fillRoundedRectangle (tag, 4);
        text (g, fonts.monoBold (10.5f), "SECTION " + juce::String (selSec + 1) + " " + kDot + " " + clock (a) + juce::String::fromUTF8 ("\xe2\x80\x93") + clock (b)
                                       + (selSec == playSec && synced ? " " + kDot + " PLAYING" : juce::String()) + "   " + juce::String::fromUTF8 ("\xe2\x9c\x95"),
              tag, pal.glass, juce::Justification::centred, 0.06f); }
    for (int k = 0; k < dc::kStems; ++k)
    {
        const R row = rStemRow (k), bar = rStemBar (k);
        g.setColour (pal.panel); g.fillRoundedRectangle (row, 8);
        text (g, fonts.monoBold (12.5f), dc::kNames[k], R (row.getX() + 12, row.getY() + 12, 90, 18), pal.stem[k], juce::Justification::centredLeft, 0.1f);
        const bool so = proc.param (DecantProcessor::stemId ("solo", k)) > 0.5f, mu = proc.param (DecantProcessor::stemId ("mute", k)) > 0.5f;
        for (int b = 0; b < 2; ++b)
        {   const R r = b == 0 ? rSolo (k) : rMute (k); const bool on = b == 0 ? so : mu;
            g.setColour (on ? (b == 0 ? pal.gold : pal.rose) : pal.panel); g.fillRoundedRectangle (r, 3);
            g.setColour (on ? juce::Colours::transparentBlack : pal.edge); g.drawRoundedRectangle (r.reduced (0.5f), 3, 1);
            text (g, fonts.mono (10.5f), b == 0 ? "S" : "M", r, on ? pal.glass : pal.muted, juce::Justification::centred); }
        {   const R r = rEqBtn (k); const auto ue = proc.userEq()[(size_t) k]; const bool on = ! ue.flat();
            g.setColour (on ? pal.stem[k] : pal.panel); g.fillRoundedRectangle (r, 3);
            g.setColour (on ? juce::Colours::transparentBlack : pal.edge); g.drawRoundedRectangle (r.reduced (0.5f), 3, 1);
            text (g, fonts.mono (10.5f), "EQ", r, on ? pal.glass : pal.muted, juce::Justification::centred); }
        g.setColour (pal.glass); g.fillRoundedRectangle (bar, 4);
        if (proc.targetMode() == 2)
        {   const auto& sty = dc::kStyles[juce::jlimit (0, dc::kNumStyles - 1, (int) std::lround (proc.param ("style")))];
            if (! sty.free[k])
            {   const float x0 = barX (sty.lo[k], bar), x1 = barX (sty.hi[k], bar);
                g.setColour (pal.rose.withAlpha (0.10f)); g.fillRect (R (x0, bar.getY() - 3, x1 - x0, bar.getHeight() + 6));
                g.setColour (pal.rose.withAlpha (0.35f)); g.fillRect (R (x0, bar.getY() - 3, 1, bar.getHeight() + 6)); g.fillRect (R (x1 - 1, bar.getY() - 3, 1, bar.getHeight() + 6)); } }
        const double now = nowShown.rel[k], heard = pl.heardDb[(size_t) k], target = pl.target.rel[k];
        const bool dips = anyRoom && pl.roomDb[(size_t) k] <= 0;
        const float xNow = barX (now, bar), xAfter = barX (now + heard, bar), xRoom = barX (now + pl.roomGotDb[(size_t) k], bar);
        g.setColour (pal.dim); g.drawRoundedRectangle (R (bar.getX(), bar.getY(), xNow - bar.getX(), bar.getHeight()).reduced (0.5f), 4, 1);
        const float lift = (float) (pl.gainDb[(size_t) k]);
        const float fillEnd = lift > 0.05f && pl.roomGotDb[(size_t) k] > 0.05 ? xRoom : xAfter;
        g.setColour (pal.stem[k].withAlpha (dips ? 0.5f : 0.95f)); g.fillRoundedRectangle (R (bar.getX(), bar.getY() + 4, fillEnd - bar.getX(), bar.getHeight() - 8), 2);
        if (lift > 0.05f && pl.roomGotDb[(size_t) k] > 0.05) { g.setColour (pal.gold); g.fillRect (R (xRoom, bar.getY() + 4, juce::jmax (0.0f, xAfter - xRoom), bar.getHeight() - 8)); }
        // the target line follows the trim at once (the plan catches up behind it)
        const double trimNow = secOn ? (selTrimLive ? selTrim[(size_t) k] : pl.trimUsed[(size_t) k]) : proc.param (DecantProcessor::stemId ("trim", k));
        const float xT = barX (target - pl.trimUsed[(size_t) k] + trimNow, bar);
        g.setColour (pal.text); g.fillRect (R (xT - 1, bar.getY() - 4, 2, bar.getHeight() + 8));
        if (dragStem == k)
        {   const R tag (juce::jlimit (bar.getX(), bar.getRight() - 64, xT - 32), bar.getY() - 19, 64, 14);
            g.setColour (pal.text); g.fillRoundedRectangle (tag, 3);
            text (g, fonts.mono (10.5f), "trim " + dB (trimNow), tag, pal.glass, juce::Justification::centred); }
        // the change in words
        juce::String val = dB (heard), why;
        if (pl.roomGotDb[(size_t) k] > 0.05) why = juce::String (pl.roomGotDb[(size_t) k], 1) + (juce::String (" room ") + kDot + juce::String (" ")) + juce::String (juce::jmax (0.0, pl.gainDb[(size_t) k]), 1) + " boost";
        else if (pl.gainDb[(size_t) k] < -0.05) why = "turned down";
        else if (pl.gainDb[(size_t) k] > 0.05) why = "lifted";
        else if (dips) why = "making room";
        else why = proc.targetMode() == 2 ? "in range" : "as it is";
        if (live && ! view.liveSettled) why = "listening";
        const double trim = trimNow;
        if (std::abs (trim) > 0.05 && why.length() < 14) why << " " << kDot << " trim " << dB (trim);
        text (g, fonts.mono (15.5f), val, R (row.getRight() - 160, row.getY() + 10, 148, 22), std::abs (heard) < 0.05 ? pal.muted : pal.text, juce::Justification::centredRight);
        text (g, fonts.mono (10.5f), why, R (row.getRight() - 172, row.getY() + 34, 160, 16), pal.muted, juce::Justification::centredRight);
    }
    text (g, fonts.mono (10.5f), secOn ? juce::String ("Follows the section that plays. Bars and knobs set this section only. Gold tag: the whole song.")
                                       : view.status.isNotEmpty() && view.status != "Ready." ? view.status : juce::String ("Drag a bar to move that stem's target. Double-click to reset it."),
          R (20, 500, 610, 40), pal.muted, juce::Justification::centredLeft);

    // the right panel
    g.setColour (pal.line); g.fillRect (R (650, 53, 1, (float) kH - 53));
    text (g, fonts.mono (10.5f), "TARGET", R (666, 64, 120, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    const int mode = proc.targetMode(); const bool useRef = mode == 0;
    const int styleIx = juce::jlimit (0, dc::kNumStyles - 1, (int) std::lround (proc.param ("style")));
    g.setColour (pal.edge); g.drawRoundedRectangle (R (666, 84, 218, 30).reduced (0.5f), 6, 1);
    g.setColour (pal.line); g.fillRoundedRectangle (mode == 0 ? rRef() : mode == 2 ? rStyle() : rMan(), 6);
    text (g, fonts.mono (10.5f), "REFERENCE", rRef(), mode == 0 ? pal.text : pal.muted, juce::Justification::centred, 0.02f);
    text (g, fonts.mono (10.5f), "STYLE", rStyle(), mode == 2 ? pal.text : pal.muted, juce::Justification::centred, 0.02f);
    text (g, fonts.mono (10.5f), "MANUAL", rMan(), mode == 1 ? pal.text : pal.muted, juce::Justification::centred, 0.02f);
    g.setColour (pal.panel); g.fillRoundedRectangle (rRefName(), 6);
    juce::String rn; juce::Colour rc = pal.text;
    if (mode == 0) { rn = view.hasRef ? view.refName + " " + kDot + " matched" : juce::String ("LOAD A REFERENCE SONG"); if (! view.hasRef) rc = pal.rose; }
    else if (mode == 2) rn = juce::String (dc::kStyles[styleIx].name).toUpperCase() + juce::String::fromUTF8 (" \xe2\x96\xbe");
    else rn = "the song's own balance + trims";
    text (g, fonts.mono (10.5f), rn, rRefName().reduced (9, 0), rc);
    knob (g, 0); knob (g, 1);
    if (live)
    {   // what LIVE does and doesn't do, and its model
        const R card (666, 262, 218, 174);
        g.setColour (pal.panel); g.fillRoundedRectangle (card, 8);
        text (g, fonts.monoBold (12), "LIVE", R (676, 274, 140, 20), pal.text, juce::Justification::centredLeft, 0.08f);
        g.setFont (fonts.mono (10.5f)); g.setColour (pal.muted);
        g.drawFittedText ("Stem levels only, from the last 20 s. Make room, gentle EQ, sections and export: ACCURATE.", juce::Rectangle<int> (676, 298, 198, 56), juce::Justification::topLeft, 4, 1.0f);
        text (g, fonts.mono (10.5f), "MODEL", R (676, 362, 60, 16), pal.muted);
        text (g, fonts.mono (10.5f), view.haveLiveModel ? juce::String ("4 files ") + kDot + " ready" : view.liveLoading ? juce::String ("loading") : juce::String ("not chosen"),
              R (736, 362, 138, 16), view.haveLiveModel ? pal.text : pal.rose, juce::Justification::centredRight);
        button (g, rLiveChange(), view.haveLiveModel ? "CHANGE MODEL" : "CHOOSE MODEL", ! view.haveLiveModel, ! view.haveLiveModel);
    }
    else
    {
        const R card (666, 262, 218, 108);
        g.setColour (pal.panel); g.fillRoundedRectangle (card, 8);
        text (g, fonts.monoBold (12), "MAKE ROOM", R (676, 274, 140, 20), pal.text, juce::Justification::centredLeft, 0.08f);
        toggleSwitch (g, rRoomToggle(), proc.param ("room") > 0.5f, pal);
        text (g, fonts.mono (10.5f), "ROOM LIMIT", R (676, 298, 120, 16), pal.muted);
        text (g, fonts.mono (10.5f), "-" + juce::String (proc.param ("roomLimit"), 1) + " dB", R (774, 298, 100, 16), pal.text, juce::Justification::centredRight);
        const R sl = rRoomLimit(); const float lv = proc.apvts.getParameter ("roomLimit")->getValue();
        g.setColour (pal.line); g.fillRoundedRectangle (sl.withSizeKeepingCentre (sl.getWidth(), 4), 2);
        g.setColour (pal.rose); g.fillRoundedRectangle (sl.withSizeKeepingCentre (sl.getWidth(), 4).withWidth (sl.getWidth() * lv), 2);
        text (g, fonts.mono (10.5f), "GENTLE EQ", R (676, 342, 120, 16), pal.muted);
        text (g, fonts.mono (10.5f), view.hasRef && useRef ? juce::String::fromUTF8 ("\xc2\xb1") + "2 dB" : "with a reference", R (746, 342, 88, 16), pal.text, juce::Justification::centredRight);
        toggleSwitch (g, rEqToggle(), proc.param ("eq") > 0.5f, pal);
        {   // BY SECTION: each part of the song its own balance
            const R sc (666, 374, 218, 54);
            g.setColour (pal.panel); g.fillRoundedRectangle (sc, 8);
            text (g, fonts.monoBold (12), "BY SECTION", R (676, 385, 140, 20), pal.text, juce::Justification::centredLeft, 0.08f);
            toggleSwitch (g, rSectionToggle(), proc.param ("sections") > 0.5f, pal);
            const int ns = (int) view.plan.sections.size();
            text (g, fonts.mono (10.5f), proc.param ("sections") < 0.5f ? juce::String ("one balance for the whole song")
                                         : ns > 1 ? juce::String (ns) + " sections " + kDot + " follows the song"
                                         : juce::String ("one section found"), R (676, 407, 200, 14), pal.muted);
        }
        {   // PEAK GUARD, as in LIVE: the output turned down if the peaks would go above the song's own
            const R pg = rGuard(); const bool on = proc.param ("guard") > 0.5f; const float now = proc.session.matchDb();
            g.setColour (pal.panel); g.fillRoundedRectangle (pg, 8);
            text (g, fonts.monoBold (12), "PEAK GUARD", R (676, 445, 140, 20), pal.text, juce::Justification::centredLeft, 0.08f);
            toggleSwitch (g, R (840, 445, 36, 20), on, pal);
            text (g, fonts.mono (10.5f), ! on ? juce::String ("off: the peaks can go higher") : now < -0.05f ? "turned down " + juce::String (-now, 1) + " dB" : juce::String ("on ") + kDot + " not needed now",
                  R (676, 467, 200, 14), on && now < -0.05f ? pal.text : pal.muted); }
    }

    auto line = [&] (float y, const juce::String& a, const juce::String& b, juce::Colour c)
    { text (g, fonts.mono (10.5f), a, R (666, y, 110, 16), pal.muted); text (g, fonts.mono (10.5f), b, R (770, y, 114, 16), c, juce::Justification::centredRight); };
    if (live)
    {   line (470, "DELAY", view.liveDelay > 0 ? juce::String (view.liveDelay, 2) + " s" : juce::String ("-"), pal.text);
        line (490, "BOOST / CUT", juce::String (pl.boostTotal, 1) + " / " + juce::String (pl.cutTotal, 1) + " dB", pal.gold);
        line (510, "LOAD", juce::String (juce::roundToInt (view.liveLoad * 100)) + "% of real time", pal.text);
        line (530, "PASSED THROUGH", view.liveMisses == 0 ? juce::String ("never") : juce::String (view.liveMisses) + " blocks", view.liveMisses == 0 ? pal.ok : pal.rose);
        return; }
    line (498, "ROOM / BOOST", juce::String (pl.roomTotal, 1) + " / " + juce::String (pl.boostTotal, 1) + " dB", pal.gold);
    line (516, "CUT", juce::String (pl.cutTotal, 1) + " dB", pal.text);
    const float lv = proc.session.syncLevelDb();
    line (534, "SYNC", synced ? (std::abs (lv) >= 0.5f ? "in sync " + kDot + " " + dB (lv) : juce::String ("in sync"))
                     : proc.session.lineUp() == LLONG_MIN ? juce::String ("lining up") : juce::String ("passing through"), synced ? pal.ok : pal.muted);
}

void UI::drawFirstRun (juce::Graphics& g)
{
    text (g, fonts.mono (10.5f), (juce::String ("1 ") + kDot + juce::String (" GET THE SONG")), R (20, 62, 260, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    auto card = [&] (R r, const juce::String& title, const juce::String& body, bool lit)
    {   g.setColour (pal.panel); g.fillRoundedRectangle (r, 8);
        g.setColour (lit ? pal.rose : pal.edge); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
        text (g, fonts.monoBold (12), title, R (r.getX() + 14, r.getY() + 12, r.getWidth() - 28, 18), pal.text, juce::Justification::centredLeft, 0.1f);
        g.setFont (fonts.mono (10.5f)); g.setColour (pal.muted);
        g.drawFittedText (body, R (r.getX() + 14, r.getY() + 36, r.getWidth() - 28, r.getHeight() - 42).toNearestInt(), juce::Justification::topLeft, 3, 1.0f); };
    const bool cap = proc.session.capturing();
    card (rCapture(), cap ? "CAPTURING " + clock (proc.session.capturedSeconds()) : "CAPTURE", cap ? (player() ? "Recording the audio input. Press STOP to finish." : "Playing it through once. Stop the host (or press STOP) to finish.")
                       : player() ? "Record a song from the audio input. Choose it, and unmute it, in the audio settings." : "Play the song through once. DECANT records it at the host's position.", cap || (! player() && ! view.hasSong));
    card (rLoad(), "LOAD FILE", player() ? "Pick a song: WAV, AIFF, FLAC, MP3 or OGG. Then press PLAY." : "Pick the bounce. It lines itself up with the track when it plays.", player() && ! cap && ! view.hasSong);
    {   // the models: found by themselves; two buttons to pick the separation, LIVE takes the light one when it's on
        const R r = rModel(); const bool none = ! view.haveFour && ! view.haveFine;
        g.setColour (pal.panel); g.fillRoundedRectangle (r, 8);
        g.setColour (none && ! view.lookingForModels ? pal.rose : pal.edge); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
        text (g, fonts.monoBold (12), "MODEL", R (r.getX() + 14, r.getY() + 10, 120, 18), pal.text, juce::Justification::centredLeft, 0.1f);
        if (view.lookingForModels) text (g, fonts.mono (10.5f), "LOOKING" + juce::String::fromUTF8 ("\xe2\x80\xa6"), R (r.getRight() - 114, r.getY() + 10, 100, 18), pal.gold, juce::Justification::centredRight);
        const bool have[2] = { view.haveFour, view.haveFine }; const char* nm[2] = { "4-SOURCE", "FINE-TUNED" };
        for (int k = 0; k < 2; ++k)
        {   const R b = rPick (k); const bool on = have[k] && view.haveModel && view.modelPick == (k == 0 ? 0 : 2);
            g.setColour (on ? pal.text : pal.glass); g.fillRoundedRectangle (b, 6);
            g.setColour (on ? juce::Colours::transparentBlack : pal.edge); g.drawRoundedRectangle (b.reduced (0.5f), 6, 1);
            text (g, fonts.mono (10.5f), nm[k], b, on ? pal.glass : have[k] ? pal.text : pal.dim, juce::Justification::centred, 0.04f); }
        juce::String body;
        if (none) body = view.lookingForModels ? juce::String ("Looking in the VST3 folder, DECANT's Models folder, Downloads, Desktop, Documents and Music.")
                                               : juce::String ("Not found. Put the whole unzipped DECANT folder in the VST3 folder (OPEN FOLDER). DECANT finds them there.");
        else
        {   // how long decanting takes with each: for this song if there is one, else for a 4-minute song
            const double len = view.songSeconds > 20 ? view.songSeconds : 240.0;
            auto mins = [len] (int kind) { const double m = len * dc::Session::secondsPerSongSecond (kind) / 60.0;
                                           return m < 1.5 ? juce::String ("about 1 min") : "about " + juce::String (juce::roundToInt (m)) + " min"; };
            body = "4-SOURCE " + mins (0) + ", the usual\nFINE-TUNED " + mins (2) + ", the best\n"
                 + (view.songSeconds > 20 ? juce::String ("for this song") : juce::String ("for a 4-minute song"));
            if (! view.haveFine) body = "4-SOURCE " + mins (0) + (view.songSeconds > 20 ? " for this song" : " for a 4-min song") + "\nFINE-TUNED not found: put the whole unzipped DECANT folder in the VST3 folder"; }
        g.setFont (fonts.mono (10.5f)); g.setColour (none ? pal.rose : pal.muted);
        g.drawFittedText (body, juce::Rectangle<int> ((int) r.getX() + 14, 344, (int) r.getWidth() - 28, 42), juce::Justification::topLeft, 3, 1.0f);
        text (g, fonts.mono (10.5f), "LIVE", R (r.getX() + 14, 390, 60, 16), pal.muted);
        text (g, fonts.mono (10.5f), view.haveLiveModel ? juce::String ("light model ready") : view.liveLoading ? juce::String ("loading") : view.haveLiveFiles ? juce::String ("light model found") : juce::String ("light model not found"),
              R (r.getX() + 74, 390, r.getWidth() - 88, 16), view.haveLiveModel || view.haveLiveFiles ? pal.text : pal.dim, juce::Justification::centredRight);
        button (g, rLookAgain(), "LOOK AGAIN", false);
        button (g, rOpenModels(), "OPEN FOLDER", false); }
    g.setColour (pal.panel); g.fillRoundedRectangle (R (18, 470, 260, 72), 8);
    g.setFont (fonts.mono (10.5f)); g.setColour (pal.muted);
    g.drawFittedText ("Nothing leaves your computer. The stems are kept with the project, so this runs once per song.", juce::Rectangle<int> (30, 480, 236, 56), juce::Justification::topLeft, 4, 1.0f);

    const bool sep = view.stage == dc::Stage::separating;
    text (g, fonts.mono (10.5f), (juce::String ("2 ") + kDot + juce::String (" DECANTING INTO STEMS")), R (298, 62, 300, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    if (sep)
    {   text (g, fonts.mono (22), juce::String ((int) (view.progress * 100)) + "%", R (640, 56, 160, 28), pal.text, juce::Justification::centredRight);
        // time left: from how fast it has gone so far (after the first few percent), else from the estimate
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        if (sepStarted <= 0 || view.progress < sepLastP - 0.2f) sepStarted = now;
        sepLastP = view.progress;
        const double p = juce::jlimit (0.0, 1.0, (double) view.progress), el = now - sepStarted;
        const double left = p > 0.05 ? el * (1.0 - p) / p : juce::jmax (0.0, view.songSeconds * dc::Session::secondsPerSongSecond (view.modelPick) - el);
        if (view.songSeconds > 0 || p > 0.05)
            text (g, fonts.mono (11), left < 90 ? juce::String ("under 2 min left") : "about " + juce::String (juce::roundToInt (left / 60.0)) + " min left",
                  R (460, 62, 176, 16), pal.muted, juce::Justification::centredRight); }
    else sepStarted = 0;
    const R bar (298, 96, 584, 6);
    g.setColour (pal.line); g.fillRoundedRectangle (bar, 3);
    g.setColour (pal.rose); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (sep ? view.progress : 0.0f)), 3);
    text (g, fonts.mono (11), view.status.isNotEmpty() ? view.status : juce::String ("Capture or load a song to begin."), R (298, 112, 490, 18),
          view.stage == dc::Stage::failed ? pal.rose : pal.text);
    if (sep || cap) button (g, rStop(), "STOP", false);
    for (int k = 0; k < dc::kStems; ++k)
    {   const R lane (298, 156 + k * 98.0f, 584, 86);
        g.setColour (pal.panel); g.fillRoundedRectangle (lane, 8);
        text (g, fonts.monoBold (12), dc::kNames[k], R (lane.getX() + 12, lane.getY(), 80, lane.getHeight()), pal.stem[k], juce::Justification::centredLeft, 0.1f);
        const R w (lane.getX() + 100, lane.getY() + 12, 400, 40); const float done = sep ? view.progress : 0.0f;
        for (int i = 0; i < 70; ++i)
        {   const float x = w.getX() + i * (w.getWidth() / 70); const bool lit = (float) i / 70 < done;
            const float v = 0.2f + 0.8f * std::abs (std::sin (i * (0.4f + 0.7f * k)) * std::cos (i * 0.21f + k));
            const float h = lit ? v * w.getHeight() : 2;
            g.setColour (lit ? pal.stem[k] : pal.line); g.fillRect (R (x, w.getCentreY() - h / 2, 3, h)); }
        text (g, fonts.mono (10.5f), sep ? juce::String ((int) (done * 100)) + "%" : "-", R (lane.getRight() - 70, lane.getY(), 58, lane.getHeight()), pal.muted, juce::Justification::centredRight); }
}

void UI::drawRoom (juce::Graphics& g)
{
    const auto& pl = view.plan; const int k = roomFor;
    const R card (18, 66, 864, 262);
    g.setColour (pal.panel); g.fillRoundedRectangle (card, 8);
    text (g, fonts.mono (10.5f), "WHERE THE OTHERS STEP BACK", R (30, 74, 400, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    float lx = 870; for (int j = dc::kStems - 1; j >= 0; --j) { const juce::String s = juce::String::fromUTF8 ("\xe2\x80\x94 ") + dc::kNames[j]; const float w = juce::GlyphArrangement::getStringWidth (fonts.mono (10.5f), s) + 14;
        lx -= w; text (g, fonts.mono (10.5f), s, R (lx, 74, w, 16), pal.stem[j]); }
    const R plot (30, 104, 840, 190);
    auto fx = [&] (double hz) { return plot.getX() + plot.getWidth() * (float) (std::log (hz / 20.0) / std::log (1000.0)); };
    float top = -1e9f; for (int j = 0; j < dc::kStems; ++j) for (float v : view.bandDb[(size_t) j]) top = juce::jmax (top, v);
    auto fy = [&] (double db) { return plot.getY() + plot.getHeight() * (float) juce::jlimit (0.0, 1.0, (top + 3 - db) / 48.0); };
    const double home = dc::kHomeHz[view.home[(size_t) k]];
    const float hx0 = fx (home / 1.6), hx1 = fx (home * 1.6);
    g.setColour (pal.rose.withAlpha (0.12f)); g.fillRect (R (hx0, plot.getY(), hx1 - hx0, plot.getHeight()));
    text (g, fonts.mono (10.5f), "HOME OF THE " + juce::String (k == 2 ? "OTHER PARTS" : dc::kNames[k]) + (juce::String (" ") + kDot + juce::String (" ")) + (home >= 1000 ? juce::String (home / 1000.0, 1) + " kHz" : juce::String ((int) home) + " Hz"), R (hx0 - 60, plot.getY() + 4, hx1 - hx0 + 120, 16), pal.rose.brighter (0.3f), juce::Justification::centred);
    const double depth = pl.roomDb[(size_t) k];
    for (int j = 0; j < dc::kStems; ++j)
    {   juce::Path before, after;
        for (int i = 0; i <= 120; ++i)
        {   const double hz = 20.0 * std::pow (1000.0, i / 120.0); double v = 0, wsum = 0;
            for (int b = 0; b < dc::kHomeBands; ++b) { const double d = std::log2 (hz / dc::kHomeHz[b]); const double w = std::exp (-d * d * 1.2); v += w * view.bandDb[(size_t) j][(size_t) b]; wsum += w; }
            v /= juce::jmax (1e-9, wsum);
            const double d = std::log2 (hz / home); const double dip = (j != k && depth > 0) ? depth * std::exp (-d * d * 2.0) : 0.0;
            const juce::Point<float> p0 (fx (hz), fy (v)), p1 (fx (hz), fy (v - dip));
            if (i == 0) { before.startNewSubPath (p0); after.startNewSubPath (p1); } else { before.lineTo (p0); after.lineTo (p1); } }
        if (j != k && depth > 0) { juce::Path dash; const float dl[] = { 3, 4 }; juce::PathStrokeType (1).createDashedStroke (dash, before, dl, 2); g.setColour (pal.stem[j].withAlpha (0.6f)); g.fillPath (dash); }
        g.setColour (pal.stem[j]); g.strokePath (after, juce::PathStrokeType (j == k ? 2.5f : 2.0f)); }
    g.setColour (pal.edge); g.fillRect (R (plot.getX(), plot.getBottom(), plot.getWidth(), 1));
    const double ticks[] = { 20, 100, 500, 2000, 8000, 20000 }; const char* tl[] = { "20", "100", "500", "2k", "8k", "20k" };
    for (int i = 0; i < 6; ++i) text (g, fonts.mono (10.5f), tl[i], R (juce::jlimit (plot.getX(), plot.getRight() - 40, fx (ticks[i]) - (i == 5 ? 30.0f : 0.0f)), plot.getBottom() + 6, 40, 14), pal.muted);
    if (depth <= 0) text (g, fonts.mono (11), "No room made for " + juce::String (kLower[k]) + ": it isn't lifted, or MAKE ROOM is off.", R (plot.getX(), plot.getY() + 60, plot.getWidth(), 20), pal.muted, juce::Justification::centred);
    else text (g, fonts.mono (10.5f), "dashed = before", R (hx0 - 60, plot.getBottom() - 22, hx1 - hx0 + 120, 14), pal.muted, juce::Justification::centred);

    const R lanes (18, 340, 864, 100);
    g.setColour (pal.panel); g.fillRoundedRectangle (lanes, 8);
    text (g, fonts.mono (10.5f), "ONLY WHILE " + juce::String (kPlays[k]).toUpperCase(), R (30, 348, 400, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    text (g, fonts.mono (10.5f), (juce::String ("WHOLE SONG ") + kDot + juce::String (" ")) + clock (view.songSeconds), R (560, 348, 310, 16), pal.muted, juce::Justification::centredRight);
    const auto& act = view.act[(size_t) k];
    const R a1 (110, 372, 760, 18), a2 (110, 396, 760, 30);
    text (g, fonts.mono (10.5f), dc::kNames[k], R (30, 372, 76, 18), pal.stem[k]);
    text (g, fonts.mono (10.5f), "ROOM", R (30, 396, 76, 18), pal.muted);
    const int cols = 150;
    for (int i = 0; i < cols && ! act.empty(); ++i)
    {   float v = 0; const size_t a = act.size() * (size_t) i / cols, b = juce::jmax (a + 1, act.size() * (size_t) (i + 1) / cols);
        for (size_t t = a; t < b; ++t) v = juce::jmax (v, act[t]);
        const float x = a1.getX() + i * (a1.getWidth() / cols), w = a1.getWidth() / cols - 1;
        g.setColour (v > 0.5f ? pal.stem[k] : pal.line); g.fillRect (R (x, a1.getY(), w, a1.getHeight()));
        if (depth > 0) { g.setColour (pal.rose); g.fillRect (R (x, a2.getY(), w, a2.getHeight() * v * (float) juce::jmin (1.0, depth / 6.0) * 2.0f)); } }
    const float pxh = a1.getX() + a1.getWidth() * (view.songSeconds > 0 ? (float) (playhead / view.songSeconds) : 0);
    g.setColour (pal.text); g.fillRect (R (pxh - 1, a1.getY() - 2, 2, 58));

    auto tile = [&] (R r, const juce::String& a, const juce::String& b, juce::Colour c)
    {   g.setColour (pal.panel); g.fillRoundedRectangle (r, 8);
        text (g, fonts.mono (10.5f), a, r.reduced (12, 0), pal.muted); text (g, fonts.mono (10.5f), b, r.reduced (12, 0), c, juce::Justification::centredRight); };
    tile (R (18, 452, 207, 36), "DIP", depth > 0 ? "-" + juce::String (depth, 1) + " dB" : juce::String ("-"), pal.text);
    tile (R (237, 452, 207, 36), "ROOM GAVE", dB (pl.roomGotDb[(size_t) k]), pal.text);
    tile (R (456, 452, 207, 36), "LEFT AS BOOST", dB (juce::jmax (0.0, pl.gainDb[(size_t) k])), pal.gold);
    tile (R (675, 452, 207, 36), "HEARD", dB (pl.heardDb[(size_t) k]), pal.text);
    text (g, fonts.mono (10.5f), "The others dip only in this band and only while " + juce::String (kPlays[k]) + ". What the room can't give becomes a boost.", R (20, 500, 860, 30), pal.muted);
}

float UI::eqX (double hz) const { const R p = rEqPlot(); return p.getX() + p.getWidth() * (float) (std::log (hz / 20.0) / std::log (1000.0)); }
double UI::eqHz (float x) const { const R p = rEqPlot(); return 20.0 * std::pow (1000.0, juce::jlimit (0.0, 1.0, (double) ((x - p.getX()) / p.getWidth()))); }
float UI::eqY (double db) const { const R p = rEqPlot(); return p.getCentreY() - (float) (db / 15.0) * p.getHeight() / 2; }
double UI::eqDb (float y) const { const R p = rEqPlot(); return juce::jlimit (-12.0, 12.0, (double) ((p.getCentreY() - y) / (p.getHeight() / 2) * 15.0f)); }
juce::Point<float> UI::eqNode (int b) const
{
    const auto e = proc.userEq()[(size_t) eqFor].band[(size_t) b]; return { eqX (e.hz), eqY (e.db) };
}
int UI::eqHit (juce::Point<float> p) const
{
    int best = -1; float bd = 14;
    for (int b = 0; b < dc::kUserBands; ++b) { const float d = eqNode (b).getDistanceFrom (p); if (d < bd) { bd = d; best = b; } }
    return best;
}

void UI::drawEq (juce::Graphics& g)
{
    const int k = eqFor; const auto ue = proc.userEq()[(size_t) k];
    const R card (18, 66, 864, 292), plot = rEqPlot();
    g.setColour (pal.panel); g.fillRoundedRectangle (card, 8);
    text (g, fonts.mono (10.5f), "YOUR EQ ON THE " + juce::String (k == 2 ? "OTHER PARTS" : dc::kNames[k]), R (30, 74, 400, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    const bool autoOn = ! liveMode() && proc.param ("eq") > 0.5f;
    {   juce::Path dash; dash.startNewSubPath (640, 82); dash.lineTo (664, 82); juce::Path d2; const float dl[] = { 3, 3 }; juce::PathStrokeType (1.5f).createDashedStroke (d2, dash, dl, 2);
        g.setColour (pal.muted); g.fillPath (d2);
        text (g, fonts.mono (10.5f), autoOn ? "GENTLE EQ (AUTO)" : liveMode() ? "AUTO EQ: ACCURATE ONLY" : "AUTO EQ OFF", R (670, 74, 200, 16), pal.muted, juce::Justification::centredLeft);
        g.setColour (pal.stem[k]); g.fillRect (R (530, 81, 24, 2.5f));
        text (g, fonts.mono (10.5f), "YOURS", R (560, 74, 70, 16), pal.stem[k], juce::Justification::centredLeft); }
    // grid
    for (double db : { -12.0, -6.0, 0.0, 6.0, 12.0 })
    {   g.setColour (db == 0 ? pal.edge : pal.line); g.fillRect (R (plot.getX(), eqY (db) - 0.5f, plot.getWidth(), 1));
        text (g, fonts.mono (10), (db > 0 ? "+" : "") + juce::String ((int) db), R (plot.getX() - 34, eqY (db) - 7, 28, 14), pal.muted, juce::Justification::centredRight); }
    const double ticks[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 }; const char* tl[] = { "20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k" };
    for (int i = 0; i < 10; ++i)
    {   g.setColour (pal.line); g.fillRect (R (eqX (ticks[i]) - 0.5f, plot.getY(), 1, plot.getHeight()));
        text (g, fonts.mono (10), tl[i], R (eqX (ticks[i]) - 20, plot.getBottom() + 4, 40, 14), pal.muted, juce::Justification::centred); }
    // the stem's spectrum, faint in its colour: as it plays (after its gain and your EQ), or stopped, its average over the song
    if (specLiveOn || (specSongOk && ! liveMode()))
    {   const auto& sp = specLiveOn ? specLive : specSong;
        auto yOf = [&] (float db) { return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 84.0f) / 72.0f); };   // -84 .. -12 dB
        juce::Path body, edge; body.startNewSubPath (plot.getX(), plot.getBottom());
        for (int i = 0; i < kSpecPts; ++i)
        {   const juce::Point<float> q (plot.getX() + plot.getWidth() * (float) i / (kSpecPts - 1), yOf (sp[(size_t) i]));
            body.lineTo (q); if (i == 0) edge.startNewSubPath (q); else edge.lineTo (q); }
        body.lineTo (plot.getRight(), plot.getBottom()); body.closeSubPath();
        g.setColour (pal.stem[k].withAlpha (0.12f)); g.fillPath (body);
        g.setColour (pal.stem[k].withAlpha (0.28f)); g.strokePath (edge, juce::PathStrokeType (1.0f));
        text (g, fonts.mono (10), specLiveOn ? "PLAYING" : "WHOLE SONG", R (plot.getRight() - 106, plot.getY() + 4, 100, 14), pal.stem[k].withAlpha (0.7f), juce::Justification::centredRight, 0.06f); }
    // the gentle EQ toward the reference (auto), dashed
    if (autoOn)
    {   juce::Path a; for (int i = 0; i <= 200; ++i) { const double hz = 20.0 * std::pow (1000.0, i / 200.0); const juce::Point<float> q (eqX (hz), eqY (dc::autoResponseDb (view.plan.eqDb[(size_t) k], hz)));
            if (i == 0) a.startNewSubPath (q); else a.lineTo (q); }
        juce::Path d; const float dl[] = { 3, 3 }; juce::PathStrokeType (1.5f).createDashedStroke (d, a, dl, 2); g.setColour (pal.muted); g.fillPath (d); }
    // yours
    juce::Path u, fill; fill.startNewSubPath (plot.getX(), eqY (0));
    for (int i = 0; i <= 240; ++i)
    {   const double hz = 20.0 * std::pow (1000.0, i / 240.0); const juce::Point<float> q (eqX (hz), eqY (dc::userResponseDb (ue, hz)));
        if (i == 0) u.startNewSubPath (q); else u.lineTo (q); fill.lineTo (q); }
    fill.lineTo (plot.getRight(), eqY (0)); fill.closeSubPath();
    g.setColour (pal.stem[k].withAlpha (ue.on ? 0.14f : 0.05f)); g.fillPath (fill);
    g.setColour (pal.stem[k].withAlpha (ue.on ? 1.0f : 0.35f)); g.strokePath (u, juce::PathStrokeType (2.2f));
    for (int b = 0; b < dc::kUserBands; ++b)
    {   const auto p = eqNode (b); const bool hot = b == eqDrag || b == eqHover; const float r = hot ? 9.0f : 7.5f;
        g.setColour (pal.panel); g.fillEllipse (p.x - r, p.y - r, 2 * r, 2 * r);
        g.setColour (pal.stem[k].withAlpha (ue.on ? 1.0f : 0.4f)); g.drawEllipse (p.x - r, p.y - r, 2 * r, 2 * r, hot ? 2.2f : 1.6f);
        text (g, fonts.monoBold (10), juce::String (b + 1), R (p.x - r, p.y - r, 2 * r, 2 * r), pal.text, juce::Justification::centred); }
    // the bands in numbers
    static const char* kind[dc::kUserBands] = { "LOW SHELF", "BELL", "BELL", "BELL", "HIGH SHELF" };
    for (int b = 0; b < dc::kUserBands; ++b)
    {   const R t = rEqTile (b); const auto& e = ue.band[(size_t) b]; const bool hot = b == eqDrag || b == eqHover;
        g.setColour (pal.panel); g.fillRoundedRectangle (t, 8);
        if (hot) { g.setColour (pal.stem[k]); g.drawRoundedRectangle (t.reduced (0.5f), 8, 1); }
        text (g, fonts.mono (10.5f), juce::String (b + 1) + " " + kDot + " " + kind[b], R (t.getX() + 12, t.getY() + 8, t.getWidth() - 24, 16), pal.muted, juce::Justification::centredLeft, 0.06f);
        text (g, fonts.mono (15), dB (e.db), R (t.getX() + 12, t.getY() + 26, t.getWidth() - 24, 20), std::abs (e.db) < 0.05 ? pal.muted : pal.text, juce::Justification::centredLeft);
        const juce::String hz = e.hz >= 1000 ? juce::String (e.hz / 1000.0, e.hz >= 10000 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (e.hz)) + " Hz";
        text (g, fonts.mono (10.5f), hz + (b > 0 && b < dc::kUserBands - 1 ? juce::String (" ") + kDot + " Q " + juce::String (e.q, 1) : juce::String()), R (t.getX() + 12, t.getY() + 48, t.getWidth() - 24, 14), pal.muted, juce::Justification::centredLeft); }
    {   const R r = rEqOn(); g.setColour (pal.panel); g.fillRoundedRectangle (r, 8);
        text (g, fonts.mono (10.5f), "EQ ON", r.reduced (12, 0), pal.muted);
        toggleSwitch (g, R (r.getRight() - 48, r.getCentreY() - 10, 36, 20), ue.on, pal); }
    button (g, rEqReset(), "RESET", false);
    text (g, fonts.mono (10.5f), "Drag a point: frequency and gain. Scroll on it: width. Double-click: back to 0 dB. Shift: finer.",
          R (366, 452, 516, 36), pal.muted, juce::Justification::centredLeft);
    text (g, fonts.mono (10.5f), "Your EQ comes after DECANT's balance and its gentle EQ toward the target; DECANT doesn't measure it into the balance.",
          R (20, 500, 860, 30), pal.muted);
}

void UI::drawExport (juce::Graphics& g)
{
    g.setColour (pal.glass.withAlpha (0.75f)); g.fillRect (getLocalBounds().toFloat().withTrimmedTop (53));
    const R box (190, 80, 520, 430);
    g.setColour (pal.panel); g.fillRoundedRectangle (box, 12);
    g.setColour (pal.edge); g.drawRoundedRectangle (box.reduced (0.5f), 12, 1);
    text (g, fonts.head (18), "EXPORT STEMS", R (210, 94, 300, 26), pal.text, juce::Justification::centredLeft, 0.12f);
    juce::Path x; x.startNewSubPath (rExClose().getX() + 8, rExClose().getY() + 8); x.lineTo (rExClose().getRight() - 8, rExClose().getBottom() - 8);
    x.startNewSubPath (rExClose().getRight() - 8, rExClose().getY() + 8); x.lineTo (rExClose().getX() + 8, rExClose().getBottom() - 8);
    g.setColour (pal.muted); g.strokePath (x, juce::PathStrokeType (1.6f));
    text (g, fonts.mono (10.5f), "WHICH VERSION", R (210, 128, 200, 16), pal.muted, juce::Justification::centredLeft, 0.08f);
    for (int v = 0; v < 2; ++v)
    {   const bool on = (v == 0) == exRebalanced; const R r = rExVersion (v);
        g.setColour (on ? pal.rose : pal.panel); g.fillPath (tabShape (r, v == 0, v == 1));
        text (g, on ? fonts.monoBold (11) : fonts.mono (11), v == 0 ? "REBALANCED" : "AS SEPARATED", r, on ? pal.glass : pal.muted, juce::Justification::centred, 0.06f); }
    g.setColour (pal.edge); g.drawRoundedRectangle (R (210, 148, 480, 32).reduced (0.5f), 6, 1);
    const juce::String base = juce::File::createLegalFileName (view.songName.isEmpty() ? juce::String ("song") : view.songName);
    for (int k = 0; k <= dc::kStems; ++k)
    {   const R r = rExRow (k); g.setColour (pal.glass); g.fillRoundedRectangle (r, 6);
        const R cb (r.getX() + 10, r.getCentreY() - 8, 16, 16);
        g.setColour (exWhich[(size_t) k] ? pal.rose : pal.panel); g.fillRoundedRectangle (cb, 3);
        if (! exWhich[(size_t) k]) { g.setColour (pal.dim); g.drawRoundedRectangle (cb.reduced (0.5f), 3, 1.2f); }
        if (exWhich[(size_t) k]) { juce::Path t; t.startNewSubPath (cb.getX() + 3.5f, cb.getCentreY()); t.lineTo (cb.getX() + 6.5f, cb.getBottom() - 4); t.lineTo (cb.getRight() - 3, cb.getY() + 4);
            g.setColour (pal.glass); g.strokePath (t, juce::PathStrokeType (2)); }
        g.setColour (k < dc::kStems ? pal.stem[k] : pal.rose); g.fillRoundedRectangle (R (r.getX() + 36, r.getCentreY() - 5, 10, 10), 2);
        text (g, fonts.mono (11.5f), k < dc::kStems ? juce::String (dc::kNames[k]) : juce::String (exRebalanced ? "FULL MIX, REBALANCED" : "FULL MIX"), R (r.getX() + 56, r.getY(), 220, r.getHeight()), pal.text, juce::Justification::centredLeft, 0.06f);
        text (g, fonts.mono (10.5f), base + "_" + (k < dc::kStems ? juce::String (kLower[k]) : juce::String (exRebalanced ? "rebalanced" : "mix")) + ".wav", R (r.getRight() - 230, r.getY(), 220, r.getHeight()), pal.muted, juce::Justification::centredRight); }
    auto tile = [&] (float x, const juce::String& a, const juce::String& b)
    {   const R r (x, 392, 154, 44); g.setColour (pal.glass); g.fillRoundedRectangle (r, 6);
        text (g, fonts.mono (10.5f), a, R (r.getX() + 10, r.getY() + 6, 140, 14), pal.muted); text (g, fonts.mono (11), b, R (r.getX() + 10, r.getY() + 22, 140, 16), pal.text); };
    tile (210, "FORMAT", "WAV 24-bit"); tile (373, "RATE", juce::String ((int) std::lround (view.songRate)) + " Hz"); tile (536, "LENGTH", clock (view.songSeconds));
    int count = 0; for (bool b : exWhich) count += b ? 1 : 0;
    text (g, fonts.mono (10.5f), "You pick the folder next.", R (210, 452, 300, 36), pal.muted);
    button (g, rExGo(), "EXPORT " + juce::String (count) + (count == 1 ? " FILE" : " FILES"), count > 0, true);
}

// ---------------------------------------------------------------- mouse
void UI::chooseFile (const juce::String& title, const juce::String& pattern, std::function<void (const juce::File&)> then, bool folder)
{
    chooser = std::make_unique<juce::FileChooser> (title, juce::File::getSpecialLocation (juce::File::userMusicDirectory), pattern);
    const int flags = folder ? (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories)
                             : (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles);
    chooser->launchAsync (flags, [then] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (f != juce::File()) then (f); });
}

void UI::songMenu()
{
    juce::PopupMenu m;
    m.addItem (1, player() ? "Record a song from the audio input" : "Capture the song (play it through)");
    m.addItem (2, "Load the song from a file...");
    m.addSeparator();
    m.addItem (3, "Load a reference song...");
    m.addItem (4, "Forget the reference", view.hasRef);
    m.addSeparator();
    m.addItem (7, "Model: 4-SOURCE", view.haveFour, view.haveModel && view.modelPick == 0);
    m.addItem (8, "Model: FINE-TUNED (best, slower)", view.haveFine, view.haveModel && view.modelPick == 2);
    if (! player()) m.addItem (12, "Resync (find where the song plays again)", view.hasSong);
    m.addItem (9, "Look for the models again");
    m.addItem (5, "Choose a model file yourself...");
    m.addItem (6, "Stop", view.stage == dc::Stage::separating || proc.session.capturing());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (rSongBtn().toNearestInt())), [this] (int r)
    {   if (r == 1) proc.session.armCapture();
        if (r == 2) chooseFile ("Load the song", "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg", [this] (const juce::File& f) { proc.session.loadSong (f); });
        if (r == 3) chooseFile ("Load a reference song", "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg", [this] (const juce::File& f) { proc.session.loadReference (f); proc.setParam ("target", 0); });
        if (r == 4) proc.session.clearReference();
        if (r == 5) chooseFile ("Choose the separation model", "*.bin", [this] (const juce::File& f) { proc.session.setModel (f); });
        if (r == 6) { proc.session.stopCapture(); proc.session.cancelWork(); }
        if (r == 7) proc.session.pickModel (0);
        if (r == 8) proc.session.pickModel (2);
        if (r == 9) proc.session.lookForModels();
        if (r == 12) proc.session.resync(); });
}

void UI::styleMenu()
{
    juce::PopupMenu m; const int cur = (int) std::lround (proc.param ("style"));
    for (int i = 0; i < dc::kNumStyles; ++i)
    {   if (i == 1 || i == 5) m.addSeparator();
        m.addItem (i + 1, dc::kStyles[i].name, true, i == cur); }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (rRefName().toNearestInt())),
                     [this] (int r) { if (r > 0) proc.setParam ("style", (float) (r - 1)); });
}

// ---------------------------------------------------------------- BY SECTION by hand
std::vector<long> UI::secStarts() const
{
    if (! secPending.empty() && juce::Time::getMillisecondCounterHiRes() * 0.001 - secPendingAt < 2.0)   // just changed: as asked, until the plan catches up
    {   if (secPending.size() == 1 && secPending[0] == LONG_MAX) return {};
        return secPending; }
    std::vector<long> v; for (size_t i = 1; i < view.plan.sections.size(); ++i) v.push_back (view.plan.sections[i].start); return v;
}
float UI::secX (long frame) const { const double len = view.songSeconds * view.songRate; return rWave().getX() + rWave().getWidth() * (float) juce::jlimit (0.0, 1.0, len > 0 ? frame / len : 0.0); }
long UI::secFrame (float x) const { return (long) std::llround (juce::jlimit (0.0f, 1.0f, (x - rWave().getX()) / rWave().getWidth()) * view.songSeconds * view.songRate); }
int UI::secLineAt (juce::Point<float> p) const
{
    if (page != Page::main || liveMode() || ! hasSong() || proc.param ("sections") < 0.5f || ! rWave().expanded (4, 10).contains (p)) return -1;
    const auto st = secStarts(); int best = -1; float bd = 6;
    for (size_t i = 0; i < st.size(); ++i) { const float d = std::abs (secX (st[i]) - p.x); if (d < bd) { bd = d; best = (int) i + 1; } }
    return best;
}
int UI::secAt (float x) const { const long f = secFrame (x); const auto st = secStarts(); int i = 0; while (i < (int) st.size() && st[(size_t) i] <= f) ++i; return i; }
void UI::secCommit (const std::vector<long>& starts, const std::vector<dc::Settings::Copy>& copies)
{
    secPending = starts.empty() ? std::vector<long> { LONG_MAX } : starts; secPendingAt = juce::Time::getMillisecondCounterHiRes() * 0.001;
    proc.session.setSections (starts, copies);
    if (proc.param ("sections") < 0.5f) proc.setParam ("sections", 1);
    repaint();
}
void UI::secAdd (long frame)
{
    auto st = secStarts(); auto cp = proc.session.sectionCopies(); cp.resize (st.size() + 1);
    const long gap = (long) view.songRate;                             // not within a second of another line or the ends
    if (frame < gap || frame > (long) (view.songSeconds * view.songRate) - gap) return;
    for (long f : st) if (std::abs (f - frame) < gap) return;
    size_t at = 0; while (at < st.size() && st[at] < frame) ++at;
    st.insert (st.begin() + (long) at, frame); cp.insert (cp.begin() + (long) at + 1, cp[at]);   // (both halves keep what the section had)
    playSec = -2;                                                    // (numbered anew: the window goes to the one playing)
    secCommit (st, cp);
}
void UI::secRemove (int line)
{
    auto st = secStarts(); auto cp = proc.session.sectionCopies(); cp.resize (st.size() + 1);
    if (line < 1 || line > (int) st.size()) return;
    st.erase (st.begin() + line - 1); cp.erase (cp.begin() + line);    // the section after it joins the one before
    playSec = -2;
    secCommit (st, cp);
}

// which section the playhead is in (as the plan has them; -1: not by section)
int UI::sectionPlaying() const
{
    if (proc.param ("sections") < 0.5f || liveMode() || view.plan.sections.size() < 2) return -1;
    const long f = (long) std::llround (playhead * view.songRate); int i = 0;
    while (i + 1 < (int) view.plan.sections.size() && view.plan.sections[(size_t) i + 1].start <= f) ++i;
    return i;
}
void UI::pickSection (int i) { selSec = i; wholeSong = i < 0; selTrimLive = selKnobLive[0] = selKnobLive[1] = false; repaint(); }
void UI::followSections()
{
    if (proc.param ("sections") < 0.5f) { selSec = playSec = -1; wholeSong = false; return; }
    if (dragId.isNotEmpty() || secDrag > 0 || copyFrom >= 0) return;   // (not out of the hand: it follows when the mouse lets go)
    const int now = sectionPlaying();
    if (now == playSec) return;
    playSec = now;
    if (! wholeSong) { selSec = now; selTrimLive = selKnobLive[0] = selKnobLive[1] = false; }
}
bool UI::sectionKnobs() const { return selSec >= 0 && proc.param ("sections") > 0.5f && ! liveMode() && page == Page::main && view.plan.sections.size() > 1 && selSec < (int) view.plan.sections.size(); }
float UI::knobValue (int k) const
{
    if (! sectionKnobs()) return proc.param (k == 0 ? "amount" : "range");
    if (selKnobLive[k]) return (float) selKnob[k];
    const auto& s = view.plan.sections[(size_t) selSec]; return (float) (k == 0 ? 100.0 * s.amount : s.rangeDb);
}
float UI::knobNorm (int k) const { return proc.apvts.getParameter (k == 0 ? "amount" : "range")->convertTo0to1 (knobValue (k)); }
void UI::selKnobCommit (int k, double v)
{
    auto st = secStarts(); auto cp = proc.session.sectionCopies(); cp.resize (st.size() + 1);
    if (selSec < 0 || selSec >= (int) cp.size()) return;
    auto& c = cp[(size_t) selSec]; c.set = false;                      // (set by hand: its own balance again, not a copy)
    (k == 0 ? c.amount : c.rangeDb) = v < 0 ? -1.0 : k == 0 ? v / 100.0 : v;
    selKnob[k] = v < 0 ? (double) proc.param (k == 0 ? "amount" : "range") : v; selKnobLive[k] = true;
    secCommit (st, cp);
}

// the picked section in the stem rows: its own balance now, where it aims and what it gets (else the song's)
bool UI::sectionShown (dc::Plan& pl, dc::Balance& now) const
{
    pl = view.plan; now = view.now;
    if (selSec < 0 || liveMode() || proc.param ("sections") < 0.5f || selSec >= (int) view.plan.sections.size()) return false;
    const auto& s = view.plan.sections[(size_t) selSec];
    now = s.now; pl.target = s.target; pl.heardDb = s.heardDb; pl.gainDb = s.gainDb; pl.trimUsed = s.trimUsed;
    return true;
}
void UI::selTrimCommit()
{
    auto st = secStarts(); auto cp = proc.session.sectionCopies(); cp.resize (st.size() + 1);
    if (selSec < 0 || selSec >= (int) cp.size()) return;
    cp[(size_t) selSec].trimDb = selTrim; cp[(size_t) selSec].set = false;   // (trimmed by hand: its own balance again, not a copy)
    secCommit (st, cp);
}

void UI::mouseMove (const juce::MouseEvent& e)
{
    hover = e.position; if (page == Page::eq) eqHover = eqHit (e.position);
    setMouseCursor (secLineAt (e.position) > 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    if (rWave().expanded (4, 10).contains (e.position)) repaint();
}

void UI::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position; down = p; dragId = {}; dragStem = -1;
    if (page == Page::exporter && hasSong())
    {   if (rExClose().contains (p) || ! R (190, 80, 520, 430).contains (p)) { page = Page::main; return; }
        for (int v = 0; v < 2; ++v) if (rExVersion (v).contains (p)) exRebalanced = v == 0;
        for (int k = 0; k <= dc::kStems; ++k) if (rExRow (k).contains (p)) exWhich[(size_t) k] = ! exWhich[(size_t) k];
        if (rExGo().contains (p))
            chooseFile ("Export the stems to a folder", "", [this] (const juce::File& dir)
            {   std::array<bool, dc::kStems> w { exWhich[0], exWhich[1], exWhich[2], exWhich[3] };
                proc.session.exportStems (dir, exRebalanced, w, exWhich[4], proc.userEq()); page = Page::main; }, true);
        return; }
    if (page == Page::eq)
    {   for (int k = 0; k < dc::kStems; ++k) if (rRoomTab (k).contains (p)) { eqFor = k; return; }
        if (rBack().contains (p)) { page = Page::main; return; }
        if (rModeAcc().contains (p)) { proc.setParam ("live", 0); return; }
        if (rModeLive().contains (p)) { proc.setParam ("live", 1); return; }
        if (rEqOn().contains (p)) { const auto id = DecantProcessor::eqId (eqFor, "enabled"); proc.setParam (id, proc.param (id) > 0.5f ? 0.0f : 1.0f); return; }
        if (rEqReset().contains (p))
        {   for (int b = 0; b < dc::kUserBands; ++b) { proc.setParam (DecantProcessor::eqId (eqFor, "g", b), 0); proc.setParam (DecantProcessor::eqId (eqFor, "f", b), (float) dc::kUserHz[b]); proc.setParam (DecantProcessor::eqId (eqFor, "q", b), 0.9f); }
            return; }
        eqDrag = eqHit (p);
        if (eqDrag >= 0)
        {   for (const char* w : { "g", "f" }) if (auto* q = proc.apvts.getParameter (DecantProcessor::eqId (eqFor, w, eqDrag))) q->beginChangeGesture();
            const auto e = proc.userEq()[(size_t) eqFor].band[(size_t) eqDrag]; eqGrab = { (float) e.hz, (float) e.db }; }
        return; }
    if (page == Page::room && hasSong())
    {   for (int k = 0; k < dc::kStems; ++k) if (rRoomTab (k).contains (p)) roomFor = k;
        if (rBack().contains (p)) page = Page::main;
        return; }
    if (player() && page == Page::main && hasSong() && view.stage != dc::Stage::separating && rPlay().contains (p)) { playStop(); return; }
    if (rModeAcc().contains (p)) { proc.setParam ("live", 0); return; }
    if (rModeLive().contains (p)) { proc.setParam ("live", 1); page = Page::main; return; }
    if (liveMode())
    {   if (rLiveModel().contains (p) && ! view.haveLiveModel)
        {   if (view.haveLiveFiles) proc.session.setLiveModel (dc::Session::liveModelFile()); else dc::Session::installFolder().startAsProcess();
            return; }
        if (rLiveChange().contains (p)) { chooseLiveModel(); return; }
        if (rSongBtn().contains (p)) { songMenu(); return; }
        if (rRoomBtn().contains (p) || rExportBtn().contains (p)) return;
        if (page == Page::main)
        {   const int fk = focus();
            for (int k = 0; k < dc::kStems; ++k) if (rFocus (k).contains (p)) { proc.setParam ("focus", (float) k); return; }
            if (rFader().expanded (14, 10).contains (p))
            {   dragId = DecantProcessor::stemId ("gain", fk); dragStart = proc.param (dragId);
                if (auto* q = proc.apvts.getParameter (dragId)) q->beginChangeGesture(); return; }
            if (rFocusBtn (0).contains (p)) { proc.setParam ("fdelta", proc.param ("fdelta") > 0.5f ? 0.0f : 1.0f); return; }
            if (rFocusBtn (1).contains (p)) { page = Page::eq; eqFor = fk; return; }
            if (R (666, 64, 218, 132).contains (p)) { proc.setParam ("guard", proc.param ("guard") > 0.5f ? 0.0f : 1.0f); return; }
            if (p.y > 52) return; } }
    if (rSongBtn().contains (p)) { songMenu(); return; }
    if (page == Page::main && hasSong() && ! liveMode() && rResync().contains (p)) { proc.session.resync(); return; }
    if (page == Page::main && hasSong() && ! liveMode() && view.stage != dc::Stage::separating)
    {   if (rAddLine().contains (p)) { secAdd ((long) std::llround (playhead * view.songRate)); return; }
        if (rAutoLines().contains (p) && proc.session.sectionsByHand()) { secPending.clear(); playSec = -2; proc.session.autoSections(); return; }
        if (rWave().expanded (4, 10).contains (p))
        {   if ((e.mods.isCtrlDown() || e.mods.isCommandDown()) && proc.param ("sections") > 0.5f) { copyFrom = secAt (p.x); copyTo = copyFrom; repaint(); return; }
            const int ln = secLineAt (p);
            if (ln > 0) { secDrag = ln; secDragFrame = secStarts()[(size_t) ln - 1]; return; }
            if (player())                                           // jump there (and show that section)
            {   proc.session.seek (secFrame (p.x) / juce::jmax (1.0, view.songRate)); if (proc.param ("sections") > 0.5f) pickSection (secAt (p.x)); return; }
            if (proc.param ("sections") > 0.5f) { const int at = secAt (p.x); pickSection (selSec == at ? -1 : at); }   // pick a section (again: the whole song)
            return; }
        if (proc.param ("sections") > 0.5f && view.plan.sections.size() > 1 && rSecTag().contains (p)) { pickSection (wholeSong ? juce::jmax (0, playSec) : -1); return; } }
    if (rA().contains (p)) { proc.setParam ("compare", 0); return; }
    if (rB().contains (p)) { proc.setParam ("compare", 1); return; }
    if (rDelta().contains (p)) { proc.setParam ("delta", proc.param ("delta") > 0.5f ? 0.0f : 1.0f); return; }
    if (rRoomBtn().contains (p) && hasSong())
    {   int best = 3; double most = -1; for (int k = 0; k < dc::kStems; ++k) if (view.plan.roomDb[(size_t) k] > most) { most = view.plan.roomDb[(size_t) k]; best = k; }
        page = Page::room; roomFor = best; return; }
    if (rExportBtn().contains (p) && hasSong()) { page = Page::exporter; return; }
    const bool main = liveMode() || (hasSong() && view.stage != dc::Stage::separating && view.stage != dc::Stage::capturing);
    if (! main)
    {   if (rCapture().contains (p)) proc.session.armCapture();
        if (rLoad().contains (p)) chooseFile ("Load the song", "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg", [this] (const juce::File& f) { proc.session.loadSong (f); });
        for (int k = 0; k < 2; ++k) if (rPick (k).contains (p))
        {   if (k == 0 ? view.haveFour : view.haveFine) proc.session.pickModel (k == 0 ? 0 : 2); else dc::Session::installFolder().startAsProcess();   // missing: where to put it
            return; }
        if (rLookAgain().contains (p)) { proc.session.lookForModels(); return; }
        if (rOpenModels().contains (p)) { dc::Session::installFolder().startAsProcess(); return; }
        if (rStop().contains (p)) { proc.session.stopCapture(); proc.session.cancelWork(); }
        return; }
    for (int k = 0; k < dc::kStems; ++k)
    {   if (rSolo (k).contains (p)) { const auto id = DecantProcessor::stemId ("solo", k); proc.setParam (id, proc.param (id) > 0.5f ? 0.0f : 1.0f); return; }
        if (rMute (k).contains (p)) { const auto id = DecantProcessor::stemId ("mute", k); proc.setParam (id, proc.param (id) > 0.5f ? 0.0f : 1.0f); return; }
        if (rEqBtn (k).contains (p)) { page = Page::eq; eqFor = k; return; }
        if (rStemBar (k).expanded (0, 10).contains (p))
        {   dc::Plan pl; dc::Balance nw;
            if (sectionShown (pl, nw)) { dragStem = k; dragId = "sectrim"; selTrim = pl.trimUsed; selTrimLive = true; dragStart = (float) selTrim[(size_t) k]; return; }
            dragStem = k; dragId = DecantProcessor::stemId ("trim", k); dragStart = proc.param (dragId);
            if (auto* q = proc.apvts.getParameter (dragId)) q->beginChangeGesture(); return; } }
    if (rRef().contains (p)) { proc.setParam ("target", 0); if (! view.hasRef) chooseFile ("Load a reference song", "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg", [this] (const juce::File& f) { proc.session.loadReference (f); }); return; }
    if (rMan().contains (p)) { proc.setParam ("target", 1); return; }
    if (rStyle().contains (p) || (rRefName().contains (p) && proc.targetMode() == 2))
    {   proc.setParam ("target", 2);
        if (rRefName().contains (p)) styleMenu();
        return; }
    if (rRefName().contains (p) && proc.useReference()) { chooseFile ("Load a reference song", "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg", [this] (const juce::File& f) { proc.session.loadReference (f); }); return; }
    if (rGuard().contains (p)) { proc.setParam ("guard", proc.param ("guard") > 0.5f ? 0.0f : 1.0f); return; }
    if (rRoomToggle().expanded (40, 6).contains (p)) { proc.setParam ("room", proc.param ("room") > 0.5f ? 0.0f : 1.0f); return; }
    if (rEqToggle().expanded (40, 6).contains (p)) { proc.setParam ("eq", proc.param ("eq") > 0.5f ? 0.0f : 1.0f); return; }
    if (rSectionToggle().expanded (40, 6).contains (p)) { proc.setParam ("sections", proc.param ("sections") > 0.5f ? 0.0f : 1.0f); return; }
    if (sectionKnobs()) for (int k = 0; k < 2; ++k) if (rKnob (k).contains (p)) { dragId = "secknob" + juce::String (k); dragStart = knobNorm (k); return; }
    for (int k = 0; k < 2; ++k) if (rKnob (k).contains (p)) { dragId = k == 0 ? "amount" : "range"; dragStart = proc.apvts.getParameter (dragId)->getValue(); proc.apvts.getParameter (dragId)->beginChangeGesture(); return; }
    if (rRoomLimit().expanded (0, 8).contains (p)) { dragId = "roomLimit"; proc.apvts.getParameter (dragId)->beginChangeGesture(); mouseDrag (e); return; }
}

void UI::mouseDrag (const juce::MouseEvent& e)
{
    if (secDrag > 0)                                                  // a section line: between its neighbours (a second from each)
    {   const auto st = secStarts(); const long gap = (long) view.songRate;
        const long lo = secDrag >= 2 ? st[(size_t) secDrag - 2] + gap : gap, hi = secDrag < (int) st.size() ? st[(size_t) secDrag] - gap : (long) (view.songSeconds * view.songRate) - gap;
        secDragFrame = juce::jlimit (lo, juce::jmax (lo, hi), secFrame (e.position.x)); repaint(); return; }
    if (copyFrom >= 0) { copyTo = rWave().expanded (4, 20).contains (e.position) ? secAt (e.position.x) : -1; repaint(); return; }
    if (page == Page::eq && eqDrag >= 0)
    {   const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f; const auto d = e.position - down;
        const double hz = juce::jlimit (20.0, 20000.0, (double) eqGrab.x * std::pow (1000.0, (double) (d.x * fine / rEqPlot().getWidth())));
        const double db = juce::jlimit (-12.0, 12.0, (double) eqGrab.y - (double) (d.y * fine) / (rEqPlot().getHeight() / 2) * 15.0);
        proc.setParam (DecantProcessor::eqId (eqFor, "f", eqDrag), (float) hz);
        proc.setParam (DecantProcessor::eqId (eqFor, "g", eqDrag), (float) db);
        return; }
    if (dragId.isEmpty()) return;
    if (dragId == "sectrim" && dragStem >= 0)                       // the picked section's own trim
    {   const float lu = (e.position.x - down.x) / rStemBar (dragStem).getWidth() * 36.0f * (e.mods.isShiftDown() ? 0.2f : 1.0f);
        selTrim[(size_t) dragStem] = juce::jlimit (-6.0, 6.0, (double) (dragStart + lu)); selTrimCommit(); repaint(); return; }
    if (dragId.startsWith ("secknob"))                              // the shown section's own AMOUNT or RANGE
    {   const int k = dragId.getLastCharacter() - '0'; const float v = juce::jlimit (0.0f, 1.0f, dragStart + (down.y - e.position.y) / (e.mods.isShiftDown() ? 600.0f : 150.0f));
        selKnobCommit (k, proc.apvts.getParameter (k == 0 ? "amount" : "range")->convertFrom0to1 (v)); return; }
    auto* q = proc.apvts.getParameter (dragId); if (q == nullptr) return;
    if (dragStem >= 0)
    {   const float lu = (e.position.x - down.x) / rStemBar (dragStem).getWidth() * 36.0f * (e.mods.isShiftDown() ? 0.2f : 1.0f);
        proc.setParam (dragId, juce::jlimit (-6.0f, 6.0f, dragStart + lu)); return; }
    if (dragId.startsWith ("gain"))                                 // LIVE fader: 24 dB over its height
    {   const float d = (down.y - e.position.y) / rFader().getHeight() * 24.0f * (e.mods.isShiftDown() ? 0.2f : 1.0f);
        proc.setParam (dragId, juce::jlimit (-12.0f, 12.0f, dragStart + d)); return; }
    if (dragId == "roomLimit") { q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (e.position.x - rRoomLimit().getX()) / rRoomLimit().getWidth())); return; }
    const float dy = (down.y - e.position.y) / (e.mods.isShiftDown() ? 600.0f : 150.0f);
    q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart + dy));
}

void UI::mouseUp (const juce::MouseEvent&)
{
    if (secDrag > 0)
    {   auto st = secStarts(); auto cp = proc.session.sectionCopies(); cp.resize (st.size() + 1);
        if (secDrag <= (int) st.size() && st[(size_t) secDrag - 1] != secDragFrame) { st[(size_t) secDrag - 1] = secDragFrame; secCommit (st, cp); }
        secDrag = -1; return; }
    if (copyFrom >= 0)
    {   if (copyTo >= 0 && copyTo != copyFrom && copyFrom < (int) view.plan.sections.size())
        {   const auto st = secStarts(); auto cp = proc.session.sectionCopies(); cp.resize (st.size() + 1);
            if (copyTo < (int) cp.size())
            {   const auto& src = view.plan.sections[(size_t) copyFrom];
                dc::Settings::Copy c; c.set = true; c.gainDb = src.gainDb; c.levelDb = src.levelDb; cp[(size_t) copyTo] = c; secCommit (st, cp); } }
        copyFrom = copyTo = -1; repaint(); return; }
    if (dragId.isNotEmpty()) if (auto* q = proc.apvts.getParameter (dragId)) q->endChangeGesture();
    if (eqDrag >= 0) for (const char* w : { "g", "f" }) if (auto* q = proc.apvts.getParameter (DecantProcessor::eqId (eqFor, w, eqDrag))) q->endChangeGesture();
    dragId = {}; dragStem = -1; eqDrag = -1;
}

void UI::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto p = e.position;
    if (page == Page::eq) { const int b = eqHit (p); if (b >= 0) proc.setParam (DecantProcessor::eqId (eqFor, "g", b), 0); return; }
    if (page != Page::main) return;
    if (! liveMode() && hasSong() && rWave().expanded (4, 10).contains (p))   // a line: removed; anywhere else: a new one
    {   const int ln = secLineAt (p);
        if (ln > 0) secRemove (ln); else secAdd (secFrame (p.x));
        return; }
    if (liveMode())
    {   if (rFader().expanded (14, 10).contains (p)) { proc.setParam (DecantProcessor::stemId ("gain", focus()), 0); return; }
        for (int k = 0; k < dc::kStems; ++k) if (rFocus (k).contains (p)) { proc.setParam (DecantProcessor::stemId ("gain", k), 0); return; }
        return; }
    for (int k = 0; k < dc::kStems; ++k) if (rStemBar (k).expanded (0, 10).contains (p))
    {   dc::Plan pl; dc::Balance nw;
        if (sectionShown (pl, nw)) { selTrim = pl.trimUsed; selTrim[(size_t) k] = 0; selTrimLive = true; selTrimCommit(); return; }
        proc.setParam (DecantProcessor::stemId ("trim", k), 0); return; }
    if (sectionKnobs()) for (int k = 0; k < 2; ++k) if (rKnob (k).contains (p)) { selKnobCommit (k, -1); return; }   // back to the song's
    if (rKnob (0).contains (p)) proc.setParam ("amount", 70);
    if (rKnob (1).contains (p)) proc.setParam ("range", 3);
    if (rRoomLimit().expanded (0, 8).contains (p)) proc.setParam ("roomLimit", 3);
}

void UI::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto p = e.position; juce::String id;
    if (page == Page::eq)
    {   const int b = eqHit (p); if (b < 0) return;
        if (b == 0 || b == dc::kUserBands - 1)                       // the shelves have no width: the wheel moves their gain
        {   const auto gid = DecantProcessor::eqId (eqFor, "g", b); proc.setParam (gid, juce::jlimit (-12.0f, 12.0f, proc.param (gid) + (w.deltaY > 0 ? 0.5f : -0.5f))); return; }
        const auto qid = DecantProcessor::eqId (eqFor, "q", b); proc.setParam (qid, juce::jlimit (0.3f, 6.0f, proc.param (qid) * (w.deltaY > 0 ? 1.12f : 1 / 1.12f))); return; }
    if (liveMode() && page == Page::main)
    {   if (rFader().expanded (14, 10).contains (p))
        {   const auto gid = DecantProcessor::stemId ("gain", focus()); proc.setParam (gid, juce::jlimit (-12.0f, 12.0f, proc.param (gid) + (w.deltaY > 0 ? 0.5f : -0.5f))); }
        return; }
    if (sectionKnobs()) for (int k = 0; k < 2; ++k) if (rKnob (k).contains (p)) { selKnobCommit (k, juce::jlimit (k == 0 ? 0.0 : 1.0, k == 0 ? 100.0 : 12.0, knobValue (k) + (w.deltaY > 0 ? 1 : -1) * (k == 0 ? 1.0 : 0.5))); return; }
    for (int k = 0; k < 2; ++k) if (rKnob (k).contains (p)) id = k == 0 ? "amount" : "range";
    else for (int k = 0; k < dc::kStems; ++k) if (rStemBar (k).expanded (0, 10).contains (p)) id = DecantProcessor::stemId ("trim", k);
    if (rRoomLimit().expanded (0, 8).contains (p)) id = "roomLimit";
    if (id.isEmpty()) return;
    auto* q = proc.apvts.getParameter (id);
    q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, q->getValue() + (w.deltaY > 0 ? 1.0f : -1.0f) * 0.01f));
}
}

DecantEditor::DecantEditor (DecantProcessor& p) : AudioProcessorEditor (p), view (p)
{
    addAndMakeVisible (view);
    setResizable (true, true);
    setResizeLimits (dui::UI::kW / 2, dui::UI::kH / 2, dui::UI::kW * 2, dui::UI::kH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) dui::UI::kW / dui::UI::kH);
    setSize (dui::UI::kW, dui::UI::kH);
}

void DecantEditor::resized()
{
    const float s = (float) getWidth() / dui::UI::kW;
    view.setTransform (juce::AffineTransform::scale (s));
    view.setBounds (0, 0, dui::UI::kW, dui::UI::kH);
}
