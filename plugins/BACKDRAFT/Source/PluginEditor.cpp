#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
using R = juce::Rectangle<float>;
const juce::Colour kNight (0xff0d1820), kPanel (0xff14242f), kLine (0xff233a48), kText (0xfff3ece0), kMuted (0xff8ba3ae), kDim (0xff57707d), kCoral (0xffff6b45), kSun (0xffffc65c), kDeep (0xff2f6f8f);
const R kDisplay (18, 104, 904, 220), kPreview (18, 594, 104, 32), kDrag (130, 594, 150, 32), kExport (288, 594, 112, 32), kAnother (806, 12, 116, 34), kBack (736, 12, 62, 34), kName (124, 12, 318, 34), kOut (450, 12, 124, 34), kTempo (582, 12, 144, 34),
        kSample (18, 334, 188, 140), kSpace (216, 334, 242, 140), kEcho (468, 334, 212, 140), kFxCard (690, 334, 232, 140), kDropC (18, 484, 904, 98), kWave (28, 360, 168, 46), kEchoOn (636, 340, 36, 18), kFxOn (878, 340, 36, 18), kGate (560, 601, 32, 18), kLowCut (284, 437, 90, 4), kNoiseLvl (386, 448, 66, 20), kKey (28, 446, 108, 20), kInKey (588, 491, 42, 15);
const char* kLaneName[] = { "VOLUME", "FILTER", "PITCH", "WIDTH", "GRIT" };
const juce::String kDot = juce::String::fromUTF8 (" \xc2\xb7 ");
}

BackdraftUI::BackdraftUI (BackdraftProcessor& p) : proc (p)
{
    monoT = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize); monoB = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
    headT = juce::Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskBold_ttf, BinaryData::SpaceGroteskBold_ttfSize); headM = juce::Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskMedium_ttf, BinaryData::SpaceGroteskMedium_ttfSize);
    if (auto xml = juce::parseXML (juce::String::fromUTF8 (BinaryData::logo_svg, BinaryData::logo_svgSize))) logo = juce::Drawable::createFromSVG (*xml);
    auto k = [] (const char* id, float x, float y, const char* n, const char* t, float w = 58) { return Knob { id, R (x, y, w, 60), n, t }; };
    knobs = { k ("wash", 219, 366, "REVERB", "REVERB: how much of the space there is. 0: only the echoes, the hit and the noise, dry. 100: as it always was. The reverb on what hits at the drop is its own, below.", 47),
              k ("tune", 144, 410, "TUNE", "TUNE: the sample's pitch, in semitones. The sample at the drop is tuned alike."),
              k ("rise", 266, 366, "RISE", "RISE: how far it climbs from the start to the drop. The reverb sets its own length to match.", 47), k ("tone", 313, 366, "TONE", "TONE: dark, the highs come in late; bright, they are there from the start.", 47),
              k ("grain", 360, 366, "GRAIN", "GRAIN: from a smooth cloud to single pieces of the sample flying past.", 47), k ("shimmer", 407, 366, "SHIMMER", "SHIMMER: the same cloud an octave up.", 47),
              k ("eLevel", 622, 368, "LEVEL", "How loud the echoes are."),
              k ("fx?rate", 692, 398, "RATE", "How long one sweep takes. Every sweep is counted from the drop, so it always lands the same.", 46), k ("fx?depth", 737, 398, "DEPTH", "How far it sweeps.", 46), k ("fx?feed", 782, 398, "FEED", "Feedback: a sharper, more ringing sound.", 46),
              k ("fx?mix", 827, 398, "MIX", "How much of the effect.", 46), k ("fx?build", 872, 398, "BUILD", "BUILD: at 0 the effect is even all the way. Up: it grows from nothing to full at the drop.", 46),
              k ("hit", 262, 516, "HIT", "HIT: 0 takes the sample's own hit off the end of the riser, so only the climb is left. Up: it comes back, reversed.", 50),
              k ("dropLvl", 320, 516, "LEVEL", "How loud the sample at the drop is.", 50),
              k ("iLvl", 380, 516, "LEVEL", "How loud the impact is.", 50), k ("iPitch", 430, 516, "PITCH", "The note the impact lands on.", 50), k ("iPunch", 480, 516, "PUNCH", "How far the pitch drops at first, and how much click.", 50), k ("iLen", 530, 516, "LENGTH", "How long the impact rings.", 50), k ("iNoise", 580, 516, "NOISE", "The crash on top of the low hit.", 50),
              k ("dlAmt", 642, 516, "AMOUNT", "DELAY: echoes of what hits at the drop, left and right in turn.", 50), k ("dlTime", 692, 516, "TIME", "How far apart the echoes are, on the song's grid.", 50), k ("dlFeed", 742, 516, "FEED", "Feedback: how many echoes there are.", 50),
              k ("rvAmt", 806, 516, "AMOUNT", "REVERB on what hits at the drop. The echoes ring in it too.", 52), k ("rvLen", 860, 516, "LENGTH", "How long the reverb is.", 52) };
    segs = { { "type", R (18, 66, 270, 28), { "RISER", "DOWNLIFTER", "DRONE" }, "What is made from the sample." }, { "len", R (300, 66, 236, 28), { "1/2", "1", "2", "4", "8", "16" }, "How long it is, in bars. Start the note this long before the drop." },
             { "eTime", R (476, 368, 146, 22), { "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" }, "How far apart the echoes are." }, { "eSpeed", R (476, 415, 146, 22), { "EVEN", "x2", "x4" }, "The echoes come twice or four times as fast towards the drop." },
             { "eFwd", R (476, 443, 146, 22), { "REVERSED", "FORWARDS" }, "The echoed sample plays backwards, or the way it was recorded." }, { "nType", R (268, 448, 112, 20), { "OFF", "WHITE", "PINK" }, "NOISE under the riser. It climbs with RISE and goes through the lines and the effects." }, { "drop", R (28, 522, 226, 26), { "NOTHING", "SAMPLE", "IMPACT", "BOTH" }, "What plays at the drop: nothing, the sample as it is tuned, an impact on its own, or both." } };
    setSize (kW, kH); startTimerHz (30); pullNow();
}

void BackdraftUI::text (juce::Graphics& g, const juce::Font& f, const juce::String& s, R r, juce::Colour c, juce::Justification j) { g.setFont (f); g.setColour (c); g.drawText (s, r, j, true); }
juce::Colour BackdraftUI::sky (float u) const { u = juce::jlimit (0.0f, 1.0f, u); return u < 0.6f ? kDeep.interpolatedWith (kCoral, u / 0.6f) : kCoral.interpolatedWith (kSun, (u - 0.6f) / 0.4f); }

void BackdraftUI::timerCallback()
{
    if (const auto s = proc.sample(); s != shownSample)
    {   shownSample = s; small.assign (91, 0.0f);
        if (s != nullptr) { const size_t n = s->audio[0].size(); for (size_t i = 0; i < 91; ++i) for (size_t j = n * i / 91; j < n * (i + 1) / 91; ++j) small[i] = juce::jmax (small[i], std::abs (s->audio[0][j]), std::abs (s->audio[1][j])); const float m = *std::max_element (small.begin(), small.end()); if (m > 0) for (auto& v : small) v /= m; } }
    if (proc.renderCount() != seen || shown != proc.latest()) { seen = proc.renderCount(); shown = proc.latest(); makePeaks(); }
    repaint();
}
void BackdraftUI::makePeaks()
{
    peaks.clear(); if (shown == nullptr || shown->audio[0].empty()) return; const size_t n = shown->audio[0].size(), w = 440; peaks.assign (w, 0.0f);
    for (size_t i = 0; i < w; ++i) for (size_t j = n * i / w; j < n * (i + 1) / w; ++j) peaks[i] = juce::jmax (peaks[i], std::abs (shown->audio[0][j]), std::abs (shown->audio[1][j]));
}

// ---------------------------------------------------------------- where things are
static float share (const std::shared_ptr<const bd::Result>& r) { return r == nullptr || r->audio[0].empty() ? 1.0f : (float) r->length / (float) r->audio[0].size(); }   // how much of the picture the riser itself takes
float BackdraftUI::dropX() const { const bool dn = juce::roundToInt (proc.param ("type")) == bd::Downlifter; return dn ? kDisplay.getX() + 12 : kDisplay.getX() + 12 + (kDisplay.getWidth() - 24) * share (shown); }
float BackdraftUI::laneX (float u) const { const float x0 = kDisplay.getX() + 12, w = (kDisplay.getWidth() - 24) * share (shown); return juce::roundToInt (proc.param ("type")) == bd::Downlifter ? x0 + w * (1 - u) : x0 + w * u; }
float BackdraftUI::laneY (float v) const { return kDisplay.getBottom() - 26 - v * (kDisplay.getHeight() - 60); }
bool BackdraftUI::hasAfter() const { return shown != nullptr && shown->tail > 64 && juce::roundToInt (proc.param ("type")) != bd::Downlifter && juce::roundToInt (proc.param ("drop")) != bd::Nothing; }
static double beatsOf (const bd::Result& r, double bpm, double samples) { return samples * bpm / (60.0 * r.rate); }
float BackdraftUI::span (bool after) const { return after && shown != nullptr ? (float) juce::jmax (0.01, beatsOf (*shown, proc.tempo(), (double) shown->tail)) : 1.0f; }
float BackdraftUI::lineX (bool after, float u) const
{
    if (! after) return laneX (u); if (shown == nullptr) return dropX();
    return dropX() + (float) (u / juce::jmax (0.01, beatsOf (*shown, proc.tempo(), (double) shown->audio[0].size()))) * (kDisplay.getWidth() - 24);
}
float BackdraftUI::laneU (bool after, float x) const { const float a = lineX (after, 0), b = lineX (after, span (after)); return std::abs (b - a) < 1 ? 0.0f : juce::jlimit (0.0f, 1.0f, (x - a) / (b - a)) * span (after); }
juce::String BackdraftUI::endId (int which) const { const int w = which % kAfter; return BackdraftProcessor::laneId (lane, (which >= kAfter ? "def" : "abc")[w == 100 ? 2 : w]); }
bd::Lane BackdraftUI::laneNow (bool after) const
{
    const int o = after ? kAfter : 0; bd::Lane l; l.from = proc.param (endId (o)); l.to = proc.param (endId (o + 1)); l.bend = proc.param (endId (o + 100));
    for (auto& d : proc.dots (slot (after))) if (l.dots < bd::kMaxDots) l.dot[(size_t) l.dots++] = d; return l;
}
BackdraftUI::Stretch BackdraftUI::stretch (const bd::Lane& l, int s, float end) const
{
    const auto* p = s > 0 ? &l.dot[(size_t) (s - 1)] : nullptr; const auto* q = s < l.dots ? &l.dot[(size_t) s] : nullptr;
    return { p != nullptr ? p->x : 0.0f, p != nullptr ? p->v : l.from, q != nullptr ? q->x : end, q != nullptr ? q->v : l.to, p != nullptr ? p->bend : l.bend };
}
std::vector<int> BackdraftUI::handles() const                       // bends first: the points are drawn over them
{
    std::vector<int> h;
    for (int pass = 0; pass < 2; ++pass) for (bool af : { false, true })
    {   if (af && ! hasAfter()) continue; const auto l = laneNow (af); const float end = span (af); const int o = af ? kAfter : 0; int in = 0; while (in < l.dots && l.dot[(size_t) in].x < end) ++in;   // (a dot past the end of a sound that got shorter waits out of sight)
        if (pass == 0) { for (int s = 0; s <= in; ++s) { const auto t = stretch (l, s, end); if (t.x1 <= end + 1e-4f && std::abs (lineX (af, t.x1) - lineX (af, t.x0)) > 44) h.push_back (o + 100 + s); } continue; }   // (no room for a bend in a short stretch)
        h.push_back (o); if (in == l.dots) h.push_back (o + 1); for (int i = 0; i < in; ++i) h.push_back (o + 10 + i); }
    return h;
}
juce::Point<float> BackdraftUI::handle (int which) const
{
    const bool af = which >= kAfter; const auto l = laneNow (af); const float end = span (af); which %= kAfter;
    if (which == 0) return { lineX (af, 0) + (af ? juce::jmin (15.0f, 0.5f * (lineX (true, end) - dropX())) : 0.0f), laneY (l.from) }; if (which == 1) return { lineX (af, end), laneY (l.to) };   // (beside the point at the drop, not on it)
    if (which >= 100) { const auto t = stretch (l, juce::jlimit (0, l.dots, which - 100), end); const float u = 0.5f * (t.x0 + t.x1); return { lineX (af, u), laneY (bd::laneAt (l, u, end)) }; }
    const auto& d = l.dot[(size_t) juce::jlimit (0, bd::kMaxDots - 1, which - 10)]; return { lineX (af, d.x), laneY (d.v) };
}
int BackdraftUI::handleAt (juce::Point<float> p) const { int best = -1; float near = 14; for (int i : handles()) { const float d = handle (i).getDistanceFrom (p) + (i % kAfter >= 100 ? 3.0f : 0.0f); if (d < near) { near = d; best = i; } } return best; }
static float bendThrough (double half)                              // the bend whose middle lies at `half` (0..1)
{
    half = juce::jlimit (0.004, 0.996, half); const double k = std::log (half <= 0.5 ? half : 1 - half) / std::log (0.5); const double b = juce::jlimit (0.0, 1.0, std::log2 (k) / 3); return (float) (half <= 0.5 ? b : -b);
}
void BackdraftUI::addDot (juce::Point<float> p)
{
    const bool af = hasAfter() && p.x > dropX(); const auto l = laneNow (af); if (l.dots >= bd::kMaxDots) return; const float end = span (af), u = juce::jlimit (0.01f * end, 0.99f * end, laneU (af, p.x)); int s = 0; while (s < l.dots && l.dot[(size_t) s].x <= u) ++s; const auto t = stretch (l, s, end);
    float v = juce::jlimit (0.0f, 1.0f, (laneY (0) - p.y) / (laneY (0) - laneY (1))); const float on = bd::laneAt (l, u, end); if (std::abs (laneY (on) - p.y) < 9) v = on;   // (a click on the line keeps it as it is)
    // both halves keep the shape the line had
    auto bendOf = [&] (float x0, float x1) { const float a = bd::laneAt (l, x0, end), b = bd::laneAt (l, x1 - 1e-6 * end, end), m = bd::laneAt (l, 0.5 * (x0 + x1), end); return std::abs (b - a) < 1e-4f ? 0.0f : bendThrough ((m - a) / (b - a)); };
    const bool straight = std::abs (t.bend) < 1e-4f; const float b0 = straight ? 0.0f : bendOf (t.x0, u), b1 = straight ? 0.0f : bendOf (u, t.x1);
    auto d = proc.dots (slot (af)); d.insert (d.begin() + s, bd::Dot { u, v, b1 }); if (s > 0) d[(size_t) (s - 1)].bend = b0; proc.setDots (slot (af), d); if (s == 0) proc.setParam (endId ((af ? kAfter : 0) + 100), b0);
}
void BackdraftUI::removeDot (int which) { const int k = slot (which >= kAfter), i = which % kAfter - 10; auto d = proc.dots (k); if (i >= 0 && i < (int) d.size()) { d.erase (d.begin() + i); proc.setDots (k, d); } }
const BackdraftUI::Knob* BackdraftUI::knobAt (juce::Point<float> p) const { for (auto& k : knobs) if (k.r.contains (p)) return &k; return nullptr; }
const BackdraftUI::Seg* BackdraftUI::segAt (juce::Point<float> p) const { for (auto& s : segs) if (s.r.contains (p)) return &s; return nullptr; }
juce::String BackdraftUI::laneText (float v) const
{
    switch (lane) { case bd::Volume: return v <= 0.002f ? juce::String ("silent") : juce::String (bd::volumeDb (v), 1) + " dB"; case bd::Filter: { const double h = bd::filterHz (v); return h > 19500 ? juce::String ("open") : h >= 1000 ? juce::String (h / 1000, 1) + " kHz" : juce::String (juce::roundToInt (h)) + " Hz"; }
                    case bd::Pitch: { const double s = bd::pitchSt (v); return (s > 0.05 ? "+" : "") + juce::String (s, 1) + " st"; } case bd::Width: return juce::String (juce::roundToInt (200 * v)) + " %"; default: return juce::String (juce::roundToInt (100 * v)) + " %"; }
}
static R laneTab (int k) { return { 594 + k * 65.6f, 66, 65.6f, 28 }; }

// ---------------------------------------------------------------- pieces
void BackdraftUI::button (juce::Graphics& g, R r, const juce::String& t, bool strong, bool on)
{
    const bool hot = on && r.contains (hover); g.setColour (strong ? (hot ? kSun : kCoral).withAlpha (on ? 1.0f : 0.3f) : hot ? kLine : kPanel); g.fillRoundedRectangle (r, 5);
    if (! strong) { g.setColour (kLine); g.drawRoundedRectangle (r.reduced (0.5f), 5, 1); }
    text (g, bold (12), t, r, strong ? kNight : on ? kText : kDim, juce::Justification::centred);
}
void BackdraftUI::drawKnob (juce::Graphics& g, const Knob& k)
{
    const auto id = fxSwap (k.id); auto* p = proc.apvts.getParameter (id); const int dr = juce::roundToInt (proc.param ("drop"));
    const bool off = (k.id == "eLevel" && proc.param ("echo") < 0.5f) || (k.id == "dropLvl" && dr != bd::TheSample && dr != bd::Both) || (k.id.startsWith ("i") && dr < bd::Impact) || ((k.id.startsWith ("dl") || k.id.startsWith ("rv")) && dr == bd::Nothing) || (k.id.startsWith ("fx?") && proc.param (BackdraftProcessor::fxId (fx, "on")) < 0.5f);
    const juce::Point<float> c (k.r.getCentreX(), k.r.getY() + 24); const float rad = 15, a0 = -2.36f, a1 = 2.36f, v = p->getValue(), av = a0 + (a1 - a0) * v; const bool both = k.id == "tune";
    juce::Path t; t.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true); g.setColour (kLine); g.strokePath (t, juce::PathStrokeType (4, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path q; const float from = both ? 0.0f : a0; q.addCentredArc (c.x, c.y, rad, rad, 0, juce::jmin (from, av), juce::jmax (from + 0.01f, av), true); g.setColour (off ? kDim : both ? kSun : sky (0.35f + 0.65f * v)); g.strokePath (q, juce::PathStrokeType (4, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const bool live = dragId == id || k.r.contains (hover); const bool keyed = k.id == "iPitch" && proc.param ("iKey") > 0.5f && proc.keyNow().root >= 0; const float hz = keyed ? proc.impactHz() : 0;
    text (g, mono (10.5f), keyed && (live || ! off) ? juce::String (juce::roundToInt (hz)) + "Hz " + juce::MidiMessage::getMidiNoteName (juce::roundToInt (69 + 12 * std::log2 (hz / 440)), true, true, 4) : live ? p->getCurrentValueAsText() : juce::String (k.name), R (k.r.getX() - 6, k.r.getY() + 45, k.r.getWidth() + 12, 14), live ? kText : off ? kDim : kMuted, juce::Justification::centred);
}
void BackdraftUI::drawSeg (juce::Graphics& g, const Seg& s)
{
    const int n = s.names.size(), on = juce::roundToInt (proc.param (s.id)); const float w = s.r.getWidth() / n; const bool off = s.id.startsWith ("e") && proc.param ("echo") < 0.5f;
    g.setColour (s.r.getY() < 100 ? kPanel : kNight); g.fillRoundedRectangle (s.r, 5);
    for (int i = 0; i < n; ++i) { const R r (s.r.getX() + i * w, s.r.getY(), w, s.r.getHeight()); if (i == on) { g.setColour (off ? kLine : s.r.getY() < 100 ? kText : kSun); g.fillRoundedRectangle (r.reduced (2), 4); }
        text (g, i == on ? bold (n > 5 && w < 24 ? 9.0f : 11.0f) : mono (n > 5 && w < 24 ? 8.5f : 11.0f), s.names[i], r, i == on ? (off ? kMuted : kNight) : off ? kDim : kMuted, juce::Justification::centred); }
}

// ---------------------------------------------------------------- paint
void BackdraftUI::paint (juce::Graphics& g)
{
    g.fillAll (kNight);
    if (logo != nullptr) logo->drawWithin (g, R (18, 8, 92, 42), juce::RectanglePlacement (juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid), 1.0f);
    { const bool hot = kName.contains (hover); g.setColour (hot ? kLine : kPanel); g.fillRoundedRectangle (kName, 5); g.setColour (kLine); g.drawRoundedRectangle (kName.reduced (0.5f), 5, 1);
      text (g, mono (12), shownSample != nullptr ? shownSample->name : juce::String ("No sample yet"), kName.reduced (12, 0).withTrimmedRight (60), shownSample != nullptr ? kText : kMuted); text (g, bold (11), "LOAD", kName.reduced (12, 0), kCoral, juce::Justification::centredRight); }
    { const bool host = proc.hostTempoKnown(); g.setColour (kPanel); g.fillRoundedRectangle (kTempo, 5); text (g, bold (12), juce::String (proc.tempo(), std::abs (proc.tempo() - std::round (proc.tempo())) < 0.005 ? 0 : 1) + " BPM", kTempo.reduced (12, 0), kText); text (g, mono (10.5f), host ? "FROM DAW" : "DRAG", kTempo.reduced (12, 0), kMuted, juce::Justification::centredRight); }
    { g.setColour (kPanel); g.fillRoundedRectangle (kOut, 5); text (g, mono (10.5f), "OUT", kOut.reduced (12, 0), kMuted); text (g, bold (12), proc.apvts.getParameter ("out")->getCurrentValueAsText(), kOut.reduced (12, 0), kText, juce::Justification::centredRight); }
    button (g, kBack, "BACK", false, proc.canGoBack()); button (g, kAnother, "ANOTHER", true, shownSample != nullptr);
    for (auto& s : segs) if (s.r.getY() < 100) drawSeg (g, s);
    text (g, mono (11), "BARS", R (543, 66, 44, 28), kMuted);
    g.setColour (kPanel); g.fillRoundedRectangle (R (594, 66, 328, 28), 5);
    for (int k = 0; k < bd::kLanes; ++k) { const R r = laneTab (k); if (k == lane) { g.setColour (kCoral); g.fillRoundedRectangle (r.reduced (2), 4); } text (g, k == lane ? bold (11) : mono (11), kLaneName[k], r, k == lane ? kNight : kMuted, juce::Justification::centred); }

    // the display
    {   juce::Graphics::ScopedSaveState ss (g); juce::Path clip; clip.addRoundedRectangle (kDisplay, 8); g.reduceClipRegion (clip);
        const float dx = dropX(); const bool dn = juce::roundToInt (proc.param ("type")) == bd::Downlifter; g.setColour (juce::Colour (0xff101e28)); g.fillRect (kDisplay);
        if (shown != nullptr && ! peaks.empty())                      // the glow of the drop
        {   juce::ColourGradient glow (kCoral.withAlpha (0.34f), dx, kDisplay.getBottom() - 26, juce::Colours::transparentBlack, dx + (dn ? 430.0f : -430.0f), kDisplay.getBottom() - 26, true); g.setGradientFill (glow); g.fillRect (kDisplay); }
        const double bars = BackdraftProcessor::kBars[juce::jlimit (0, 5, juce::roundToInt (proc.param ("len")))]; const int beats = (int) std::round (bars * 4);
        for (int b = 0; b <= beats; ++b) { if (beats > 32 && b % 4) continue; const float x = laneX ((float) b / beats); const bool bar = (beats - b) % 4 == 0; g.setColour (kLine.withAlpha (bar ? 0.9f : 0.45f)); g.fillRect (R (x - 0.5f, kDisplay.getY() + 24, 1, kDisplay.getHeight() - 24)); 
            if (bar && b < beats && ! (dn && b == 0)) text (g, mono (10), (dn ? "+" : "-") + juce::String ((beats - b) / 4), R (x + 4, kDisplay.getY() + 26, 30, 12), kDim); }
        const bool after = hasAfter(); if (after)                     // the grid goes on after the drop
        {   const float beatW = lineX (true, 1) - dx, right = kDisplay.getRight() - 12; const int step = beatW * 4 < 7 ? 16 : beatW < 7 ? 4 : 1;
            for (int b = step; dx + b * beatW < right; b += step) { const float x = dx + b * beatW; const bool bar = b % 4 == 0; g.setColour (kLine.withAlpha (bar ? 0.9f : 0.45f)); g.fillRect (R (x - 0.5f, kDisplay.getY() + 24, 1, kDisplay.getHeight() - 24)); if (bar && beatW * 4 > 26 && x + 24 < right) text (g, mono (10), "+" + juce::String (b / 4), R (x + 4, kDisplay.getY() + 26, 30, 12), kDim); } }
        if (! peaks.empty())
        {   const float x0 = kDisplay.getX() + 12, w = (kDisplay.getWidth() - 24) / (float) peaks.size(), mid = laneY (0.5f), hh = (kDisplay.getHeight() - 60) / 2; const float pp = proc.playing() >= 0 ? proc.playing() / (float) shown->audio[0].size() : -1;
            for (size_t i = 0; i < peaks.size(); ++i)
            {   const float u = (float) i / peaks.size(), sh = share (shown), h = juce::jmax (0.8f, peaks[i] * hh); const float near = dn ? 1 - u / sh : u / sh; g.setColour (sky (near).withAlpha (pp < 0 || u <= pp ? 0.95f : 0.45f)); g.fillRect (R (x0 + i * w, mid - h, w * 0.72f, 2 * h)); }
            if (shown != nullptr) for (double e : shown->echoAt) { g.setColour (kSun.withAlpha (0.9f)); const float x = dn ? laneX (1 - (float) e) : laneX ((float) e); g.fillEllipse (x - 1.8f, kDisplay.getBottom() - 15, 3.6f, 3.6f); }
            if (pp >= 0) { g.setColour (kText); g.fillRect (R (x0 + pp * (kDisplay.getWidth() - 24) - 0.75f, kDisplay.getY() + 24, 1.5f, kDisplay.getHeight() - 24)); } }
        g.setColour (kSun); g.fillRect (R (dx - 1, kDisplay.getY() + 24, 2, kDisplay.getHeight() - 24));        // the lane
        // the line after the drop, as long as nobody has touched it: faint and without its dots, until the mouse is over it
        const float rest = lane == bd::Volume || lane == bd::Filter ? 1.0f : lane == bd::Grit ? 0.0f : 0.5f; const bool idle = after && dragHandle < kAfter && ! (kDisplay.contains (hover) && hover.x > dx) && bd::plain (laneNow (true), rest);
        for (bool af : { false, true })
        {   if (af && ! after) continue; const auto q = laneNow (af); const float end = span (af); juce::Path line; std::vector<float> us; for (int i = 0; i <= 160; ++i) us.push_back (end * i / 160.0f); for (int i = 0; i < q.dots; ++i) if (q.dot[(size_t) i].x < end) us.push_back (q.dot[(size_t) i].x); std::sort (us.begin(), us.end());
            for (size_t i = 0; i < us.size(); ++i) { const juce::Point<float> at (lineX (af, us[i]), laneY (bd::laneAt (q, us[i], end))); if (i == 0) line.startNewSubPath (at); else line.lineTo (at); }
            if (af) line.lineTo (kDisplay.getRight() - 12, line.getCurrentPosition().y);
            g.setColour (kNight.withAlpha (0.7f)); g.strokePath (line, juce::PathStrokeType (5)); g.setColour (kText.withAlpha (af && idle ? 0.35f : 1.0f)); g.strokePath (line, juce::PathStrokeType (2)); }
        const int hot = dragHandle >= 0 ? dragHandle : handleAt (hover);
        for (int i : handles()) { if (idle && i >= kAfter) continue; const auto q = handle (i); const float r = i % kAfter >= 100 ? 3.6f : 6.5f; g.setColour (kNight); g.fillEllipse (q.x - r - 1.5f, q.y - r - 1.5f, 2 * r + 3, 2 * r + 3); g.setColour (hot == i ? kSun : kText); g.fillEllipse (q.x - r, q.y - r, 2 * r, 2 * r); }
        const bool af = after && (hot >= 0 ? hot >= kAfter : kDisplay.contains (hover) && hover.x > dx); const auto l = laneNow (af); const int dot = hot >= 0 ? hot % kAfter - 10 : -1; const R line (kDisplay.getX() + (dn ? 62.0f : 14.0f), kDisplay.getY() + 7, 370, 16);
        const bool onDot = dot >= 0 && dot < l.dots; juce::String top = juce::String (kLaneName[lane]);
        if (onDot) { const auto& d = l.dot[(size_t) dot]; const double away = af ? d.x / 4 : (1 - d.x) * bars; top << ": " << laneText (d.v) << ", " << juce::String (away, 2) << (dn || af ? " bars after the drop" : " bars before the drop"); }
        else top << (af ? " AFTER THE DROP: " : ": ") << laneText (dn ? l.to : l.from) << juce::String::fromUTF8 (" \xe2\x86\x92 ") << laneText (dn ? l.from : l.to);   // (as it is heard: a downlifter begins at the drop)
        text (g, mono (11), top, line, onDot ? kSun : kText);
        const float topEnd = line.getX() + juce::GlyphArrangement::getStringWidth (mono (11), top) + 14; const bool left = dn || dx - 46 < topEnd;   // DROP beside its line, clear of the text
        text (g, bold (10.5f), "DROP", R (dn ? kDisplay.getX() + 14 : left ? juce::jmax (dx + 6, topEnd) : dx - 46, kDisplay.getY() + 8, 40, 14), kSun, left ? juce::Justification::centredLeft : juce::Justification::centredRight);
        if (proc.rendering() && shownSample != nullptr) text (g, mono (10.5f), "MAKING IT", after ? R (kDisplay.getRight() - 134, kDisplay.getY() + 7, 120, 16) : R (kDisplay.getCentreX() - 60, kDisplay.getY() + 7, 120, 16), kSun, after ? juce::Justification::centredRight : juce::Justification::centred);
        if (shownSample == nullptr || fileOver)
        {   g.setColour (kNight.withAlpha (0.82f)); g.fillRect (kDisplay); g.setColour (fileOver ? kSun : kCoral); const float dl[] = { 6, 5 }; juce::Path b, d; b.addRoundedRectangle (kDisplay.reduced (14), 8); juce::PathStrokeType (1.5f).createDashedStroke (d, b, dl, 2); g.fillPath (d);
            text (g, head (24), "Drop a short sample here", kDisplay.withTrimmedBottom (26), kText, juce::Justification::centred); text (g, mono (12), "A vocal cut, a stab, a hit: up to 6 seconds. Or click to pick one.", kDisplay.withTrimmedTop (36), kMuted, juce::Justification::centred); } }

    // the cards
    for (auto& c : { kSample, kSpace, kEcho, kFxCard, kDropC }) { g.setColour (kPanel); g.fillRoundedRectangle (c, 8); }
    text (g, bold (11), "SAMPLE", R (28, 340, 100, 18), kText); text (g, bold (11), "SPACE", R (226, 340, 100, 18), kText); text (g, bold (11), "ECHO", R (478, 340, 100, 18), kText); text (g, bold (11), "EFFECTS", R (700, 340, 100, 18), kText); text (g, bold (11), "AT THE DROP", R (28, 492, 120, 18), kText);
    {   // the three effects: a lit dot for each that is on; the card shows the picked one
        const char* n[] = { "PHASER", "CHORUS", "FLANGER" }; const R all (698, 366, 216, 24); g.setColour (kNight); g.fillRoundedRectangle (all, 5);
        for (int i = 0; i < bd::kFx; ++i) { const R q (all.getX() + i * 72.0f, all.getY(), 72, 24); const bool on = proc.param (BackdraftProcessor::fxId (i, "on")) > 0.5f; if (i == fx) { g.setColour (kText); g.fillRoundedRectangle (q.reduced (2), 4); }
            g.setColour (on ? (i == fx ? kCoral : kSun) : i == fx ? kMuted : kLine); g.fillEllipse (q.getX() + 7, q.getCentreY() - 3, 6, 6); text (g, i == fx ? bold (10.5f) : mono (10.5f), n[i], q.withTrimmedLeft (17), i == fx ? kNight : on ? kText : kMuted); }
        const bool on = proc.param (BackdraftProcessor::fxId (fx, "on")) > 0.5f; g.setColour (on ? kSun : kLine); g.fillRoundedRectangle (kFxOn, 9); g.setColour (kNight); g.fillEllipse (on ? kFxOn.getRight() - 16 : kFxOn.getX() + 2, kFxOn.getY() + 2, 14, 14); }
    {   // what the knobs at the drop belong to
        const int dr = juce::roundToInt (proc.param ("drop")); auto group = [&] (float x0, float x1, const char* n, bool on) { text (g, mono (10.5f), n, R (x0, 494, x1 - x0, 14), on ? kText : kDim, juce::Justification::centred); g.setColour (on ? kCoral.withAlpha (0.8f) : kLine); g.fillRect (R (x0 + 3, 510, x1 - x0 - 6, 1.5f)); };
group (262, 312, "RISER", true); group (320, 370, "SAMPLE", dr == bd::TheSample || dr == bd::Both); group (380, 630, "IMPACT", dr >= bd::Impact); group (642, 792, "DELAY", dr != bd::Nothing); group (806, 912, "REVERB", dr != bd::Nothing); }
    {   const float a = proc.param ("trimA") / 100, b = proc.param ("trimB") / 100; g.setColour (kNight); g.fillRoundedRectangle (kWave, 4);
        for (size_t i = 0; i < small.size(); ++i) { const float u = (i + 0.5f) / small.size(), h = juce::jmax (1.0f, small[i] * 40); g.setColour (u >= a && u <= b ? kSun : kLine); g.fillRect (R (kWave.getX() + u * kWave.getWidth() - 0.7f, kWave.getCentreY() - h / 2, 1.4f, h)); }
        for (float u : { a, b }) { g.setColour (kText); g.fillRect (R (kWave.getX() + u * kWave.getWidth() - 1, kWave.getY(), 2, kWave.getHeight())); }
        const double secs = shownSample != nullptr ? (b - a) * shownSample->audio[0].size() / shownSample->rate : 0; text (g, mono (10.5f), "Drag the ends", R (28, 411, 110, 14), kMuted); text (g, mono (10.5f), juce::String (secs, 2) + " s used", R (28, 427, 110, 14), kText);
        const auto key = proc.keyNow(); const bool hot = shownSample != nullptr && kKey.contains (hover); g.setColour (hot ? kLine : kNight); g.fillRoundedRectangle (kKey, 4); text (g, mono (10.5f), "KEY", kKey.reduced (8, 0), kMuted); text (g, bold (11.5f), shownSample == nullptr ? juce::String ("-") : BackdraftProcessor::keyText (key.root, key.mode), kKey.reduced (8, 0), key.root >= 0 ? kSun : kDim, juce::Justification::centredRight); }
    {   const bool on = proc.param ("iKey") > 0.5f, lit = juce::roundToInt (proc.param ("drop")) >= bd::Impact; g.setColour (! on ? (kInKey.contains (hover) ? kLine : kNight) : lit ? kSun : kLine); g.fillRoundedRectangle (kInKey, 4); text (g, bold (9.5f), "IN KEY", kInKey, on ? (lit ? kNight : kMuted) : kDim, juce::Justification::centred); }
    { const bool on = proc.param ("echo") > 0.5f; g.setColour (on ? kSun : kLine); g.fillRoundedRectangle (kEchoOn, 9); g.setColour (kNight); g.fillEllipse (on ? kEchoOn.getRight() - 16 : kEchoOn.getX() + 2, kEchoOn.getY() + 2, 14, 14); text (g, mono (10.5f), "TOWARDS THE DROP", R (478, 396, 140, 14), on ? kMuted : kDim); }
    for (auto& s : segs) if (s.r.getY() > 100) drawSeg (g, s);
    for (auto& k : knobs) drawKnob (g, k);
    { const bool on = proc.param ("nType") > 0.5f, live = kNoiseLvl.contains (hover) || dragId == "nLevel"; text (g, mono (10.5f), "NOISE", R (226, 450, 42, 16), on ? kText : kMuted); if (live) { g.setColour (kLine); g.fillRoundedRectangle (kNoiseLvl, 4); }
      text (g, bold (10.5f), proc.apvts.getParameter ("nLevel")->getCurrentValueAsText(), kNoiseLvl.reduced (4, 0), on ? kSun : kDim, juce::Justification::centredRight);
      const R bar (kNoiseLvl.getX() + 4, kNoiseLvl.getBottom() - 2, kNoiseLvl.getWidth() - 8, 2); g.setColour (kLine); g.fillRect (bar); g.setColour (on ? kSun : kDim); g.fillRect (bar.withWidth (bar.getWidth() * proc.apvts.getParameter ("nLevel")->getValue())); }
    { const float x = proc.param ("lowcut"), v = proc.apvts.getParameter ("lowcut")->getValue(); const R sl = kLowCut; text (g, mono (10.5f), "LOW CUT", R (226, 431, 56, 16), kMuted); g.setColour (kLine); g.fillRoundedRectangle (sl, 2); g.setColour (kDeep.brighter (0.4f)); g.fillRoundedRectangle (sl.withWidth (sl.getWidth() * v), 2);
      g.setColour (kText); g.fillEllipse (sl.getX() + sl.getWidth() * v - 5, sl.getCentreY() - 5, 10, 10); text (g, mono (10.5f), x < 21 ? juce::String ("off") : juce::String (juce::roundToInt (x)) + " Hz", R (384, 431, 64, 16), kText, juce::Justification::centredRight); }

    // the footer
    const bool have = shown != nullptr; button (g, kPreview, proc.playing() >= 0 ? "STOP" : "PLAY", false, have); button (g, kDrag, "DRAG TO DAW", true, have); button (g, kExport, "SAVE WAV", false, have);
    { const bool on = proc.param ("gate") > 0.5f; text (g, mono (10.5f), "STOP WITH THE NOTE", R (420, 602, 136, 16), kMuted); g.setColour (on ? kSun : kLine); g.fillRoundedRectangle (kGate, 9); g.setColour (kNight); g.fillEllipse (on ? kGate.getRight() - 16 : kGate.getX() + 2, kGate.getY() + 2, 14, 14); }
    { const double bars = BackdraftProcessor::kBars[juce::jlimit (0, 5, juce::roundToInt (proc.param ("len")))]; const bool dn = juce::roundToInt (proc.param ("type")) == bd::Downlifter; const juce::String len = bars < 1 ? juce::String ("half a bar") : juce::String ((int) bars) + (bars > 1 ? " bars" : " bar");
      text (g, mono (11), dn ? juce::String ("Any MIDI note plays it. Put the note on the drop.") : "Any MIDI note plays it. Put the note " + len + " before the drop.", R (606, 594, 316, 32), kMuted, juce::Justification::centredRight); }
}

// ---------------------------------------------------------------- mouse
juce::String BackdraftUI::tipAt (juce::Point<float> p) const
{
    if (auto* k = knobAt (p)) return k->tip; if (auto* s = segAt (p)) return s->tip;
    if (kAnother.contains (p)) return "ANOTHER: a new variation of the sound from the same sample. The length, the type, HIT and the drop stay."; if (kBack.contains (p)) return "BACK: the variation before.";
    if (kOut.contains (p)) return "The output level. Drag up or down; double-click for 0 dB."; if (kFxCard.withHeight (60).contains (p)) return "PHASER, CHORUS, FLANGER: click one to see its controls, click its dot to switch it on. They work on the riser; what hits at the drop stays clean.";
    if (kDrag.contains (p)) return "Drag this into the DAW: it lands as a WAV."; if (kTempo.contains (p)) return "The song's tempo. The sound is made again when it changes. Without a DAW, drag up or down to set it.";
    if (R (222, 436, 230, 24).contains (p)) return "LOW CUT: keeps the riser out of the bass."; if (kEchoOn.expanded (4).contains (p)) return "The echoes on or off."; if (kGate.expanded (140, 4).contains (p) && p.x > 416) return "On: it fades out when the MIDI note ends. Off: it always plays to its end.";
    if (kKey.contains (p)) { const auto k = proc.keyNow(); return juce::String (k.root < 0 ? "KEY: no clear note in it. " : k.from == BackdraftProcessor::KeyNow::Named ? "KEY: from the file's name. " : k.from == BackdraftProcessor::KeyNow::Picked ? "KEY: picked by you. " : "KEY: heard in the sample. ") + "TUNE moves it. Click to pick another."; }
    if (kInKey.contains (p)) return "IN KEY: the impact lands on the key's note. PITCH picks the octave.";
    if (kNoiseLvl.contains (p)) return "How loud the noise is. Drag up or down.";
    for (int k = 0; k < bd::kLanes; ++k) if (laneTab (k).contains (p)) return juce::StringArray { "VOLUME over the length, on top of RISE.", "FILTER: a low pass that opens (or closes).", "PITCH: a climb or a dive. The middle is the sample's own pitch.", "WIDTH: mono at the bottom, extra wide at the top.", "GRIT: distortion growing towards the drop." }[k];
    if (kDisplay.contains (p)) return "Double-click to add a dot, double-click a dot to delete it. Drag the small dots to bend the line."; return {};
}
void BackdraftUI::mouseMove (const juce::MouseEvent& e) { hover = e.position; setTooltip (tipAt (hover)); repaint(); }
void BackdraftUI::load() { chooser = std::make_unique<juce::FileChooser> ("Pick a short sample", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg"); chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) proc.loadSample (c.getResult()); }); }
void BackdraftUI::exportFile() { chooser = std::make_unique<juce::FileChooser> ("Save the sound", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (proc.outName() + ".wav"), "*.wav"); chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) proc.exportWav (c.getResult().withFileExtension ("wav")); }); }
void BackdraftUI::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position; down = p; dragId = {}; dragHandle = dragTrim = -1; dragOut = false; auto flip = [this] (const char* id) { proc.setParam (id, proc.param (id) > 0.5f ? 0.0f : 1.0f); };
    auto grab = [this] (const juce::String& id) { dragId = id; auto* q = proc.apvts.getParameter (id); q->beginChangeGesture(); dragStart = q->getValue(); };
    if (kName.contains (p)) { load(); return; }
    if (kDisplay.contains (p))
    {   if (shownSample == nullptr) { load(); return; } dragHandle = handleAt (p); if (dragHandle < 0) return;
        const int w = dragHandle % kAfter; if (w < 2 || w == 100) grab (endId (dragHandle)); else { dragDots = proc.dots (slot (dragHandle >= kAfter)); dragStart = w > 100 ? dragDots[(size_t) (w - 101)].bend : 0.0f; } return; }
    if (kOut.contains (p)) { grab ("out"); return; }
    if (kFxOn.expanded (4).contains (p)) { const auto id = BackdraftProcessor::fxId (fx, "on"); proc.setParam (id, proc.param (id) > 0.5f ? 0.0f : 1.0f); return; }
    if (R (698, 366, 216, 24).contains (p))                       // pick an effect; its dot (or a second click) switches it
    {   const int i = juce::jlimit (0, bd::kFx - 1, (int) ((p.x - 698) / 72)); const bool dot = p.x - 698 - i * 72 < 16; if (dot || i == fx) { const auto id = BackdraftProcessor::fxId (i, "on"); proc.setParam (id, proc.param (id) > 0.5f ? 0.0f : 1.0f); } fx = i; repaint(); return; }
    if (kTempo.contains (p)) { if (! proc.hostTempoKnown()) grab ("tempo"); return; }
    if (kBack.contains (p)) { proc.back(); return; } if (kAnother.contains (p)) { if (shownSample != nullptr) proc.another(); return; }
    if (kPreview.contains (p)) { if (proc.playing() >= 0) proc.stop(); else proc.preview(); return; } if (kExport.contains (p)) { if (shown != nullptr) exportFile(); return; }
    if (kDrag.contains (p)) { dragOut = shown != nullptr; return; }
    if (kEchoOn.expanded (4).contains (p)) { flip ("echo"); return; } if (kGate.expanded (4).contains (p) || R (420, 598, 136, 24).contains (p)) { flip ("gate"); return; }
    for (int k = 0; k < bd::kLanes; ++k) if (laneTab (k).contains (p)) { lane = k; repaint(); return; }
    if (auto* s = segAt (p)) { proc.setParam (s->id, (float) juce::jlimit (0, s->names.size() - 1, (int) ((p.x - s->r.getX()) / s->r.getWidth() * s->names.size()))); return; }
    if (kWave.expanded (6, 4).contains (p)) { const float u = (p.x - kWave.getX()) / kWave.getWidth() * 100; dragTrim = std::abs (u - proc.param ("trimA")) <= std::abs (u - proc.param ("trimB")) ? 0 : 1; grab (dragTrim == 0 ? "trimA" : "trimB"); mouseDrag (e); return; }
    if (kNoiseLvl.contains (p)) { grab ("nLevel"); return; }
    if (kInKey.expanded (2).contains (p)) { flip ("iKey"); return; }
    if (kKey.contains (p))
    {   if (shownSample == nullptr) return; const auto now = proc.keyNow(); juce::PopupMenu m, mi, ma; m.addItem (1, "Automatic", true, now.from != BackdraftProcessor::KeyNow::Picked);
        for (int i = 0; i < 12; ++i) { mi.addItem (100 + i, BackdraftProcessor::keyText (i, 1), true, now.root == i && now.mode == 1); ma.addItem (200 + i, BackdraftProcessor::keyText (i, 0), true, now.root == i && now.mode == 0); } m.addSubMenu ("Minor", mi); m.addSubMenu ("Major", ma);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (kKey.toNearestInt())), [safe = juce::Component::SafePointer<BackdraftUI> (this)] (int r) { if (safe == nullptr || r == 0) return; if (r == 1) safe->proc.pickKey (-1, -1); else safe->proc.pickKey (r % 100, r < 200 ? 1 : 0); }); return; }
    if (kLowCut.expanded (8, 9).contains (p)) { grab ("lowcut"); mouseDrag (e); return; }
    if (auto* k = knobAt (p)) grab (fxSwap (k->id));
}
void BackdraftUI::mouseDrag (const juce::MouseEvent& e)
{
    hover = e.position;
    if (dragOut) { if (e.getDistanceFromDragStart() < 6) return; dragOut = false; const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (proc.outName() + ".wav"); if (proc.exportWav (f)) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this); return; }
    const bool af = dragHandle >= kAfter; const int w = dragHandle < 0 ? -1 : dragHandle % kAfter; const float end = span (af);
    if (w >= 10 && w != 100)                                         // a dot of the user's own, or the bend after one
    {   const float f = e.mods.isShiftDown() ? 0.2f : 1.0f, up = (down.y - e.position.y) * f, gap = 0.008f * end; auto d = dragDots; const size_t i = (size_t) (w > 100 ? w - 101 : w - 10); if (i >= d.size()) return;
        if (w > 100) { const auto t = stretch (laneNow (af), w - 100, end); d[i].bend = juce::jlimit (-1.0f, 1.0f, dragStart + (t.b >= t.a ? -1.0f : 1.0f) * up / 90); }
        else { const float lo = i > 0 ? d[i - 1].x + gap : gap, hi = juce::jmin (end - gap, i + 1 < d.size() ? d[i + 1].x - gap : end); const float along = (laneU (af, e.position.x) - laneU (af, down.x)) * f; d[i].x = juce::jlimit (lo, juce::jmax (lo, hi), dragDots[i].x + along);
               float v = juce::jlimit (0.0f, 1.0f, dragDots[i].v + up / (kDisplay.getHeight() - 60)); if (lane == bd::Pitch && f > 0.5f) v = std::round (v * 48) / 48; d[i].v = v; }
        proc.setDots (slot (af), d); repaint(); return; }
    if (dragId.isEmpty()) return; auto* q = proc.apvts.getParameter (dragId); const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f, dy = (down.y - e.position.y) * fine;
    if (w == 0 || w == 1) { float v = juce::jlimit (0.0f, 1.0f, dragStart + dy / (kDisplay.getHeight() - 60)); if (lane == bd::Pitch && fine > 0.5f) v = std::round (v * 48) / 48; q->setValueNotifyingHost (v); return; }   // (PITCH in whole semitones; Shift: between)
    if (w == 100) { const auto t = stretch (laneNow (af), 0, end); const bool up = t.b >= t.a; q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart + (up ? -1.0f : 1.0f) * dy / 180)); return; }
    if (dragTrim >= 0) { const float u = juce::jlimit (0.0f, 100.0f, (e.position.x - kWave.getX()) / kWave.getWidth() * 100); proc.setParam (dragId, dragTrim == 0 ? juce::jmin (u, proc.param ("trimB") - 2) : juce::jmax (u, proc.param ("trimA") + 2)); return; }
    if (dragId == "lowcut") { q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (e.position.x - kLowCut.getX()) / kLowCut.getWidth())); return; }
    q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart + dy / 150));
}
void BackdraftUI::mouseUp (const juce::MouseEvent&) { if (dragId.isNotEmpty()) proc.apvts.getParameter (dragId)->endChangeGesture(); dragId = {}; dragHandle = dragTrim = -1; dragOut = false; repaint(); }
void BackdraftUI::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (kDisplay.contains (e.position) && shownSample != nullptr)
    {   mouseUp (e); if (e.getNumberOfClicks() % 2) return; const int h = handleAt (e.position);             // a dot: gone; the start or the end: back to how it was; anywhere else: a new dot
        const int w = h < 0 ? -1 : h % kAfter; if (w >= 10 && w < 100) removeDot (h);
        else if (w == 0 || w == 1) { auto* q = proc.apvts.getParameter (endId (h)); q->setValueNotifyingHost (q->getDefaultValue()); } else addDot (w >= 100 ? handle (h) : e.position);
        repaint(); return; }
    juce::String id; if (auto* k = knobAt (e.position)) id = fxSwap (k->id); else if (kOut.contains (e.position)) id = "out"; else if (kNoiseLvl.contains (e.position)) id = "nLevel"; else if (kLowCut.expanded (8, 9).contains (e.position)) id = "lowcut";
    if (id.isNotEmpty()) { auto* q = proc.apvts.getParameter (id); q->setValueNotifyingHost (q->getDefaultValue()); }
}
void BackdraftUI::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { if (auto* k = knobAt (e.position)) { auto* q = proc.apvts.getParameter (fxSwap (k->id)); const float s = q->getNumSteps() < 20 ? 1.0f / (float) (q->getNumSteps() - 1) : 0.02f; q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, q->getValue() + (w.deltaY > 0 ? s : -s))); } }
bool BackdraftUI::isInterestedInFileDrag (const juce::StringArray& f) { for (auto& s : f) if (juce::File (s).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg")) return true; return false; }
void BackdraftUI::filesDropped (const juce::StringArray& f, int, int) { fileOver = false; for (auto& s : f) if (proc.loadSample (juce::File (s))) break; repaint(); }

BackdraftEditor::BackdraftEditor (BackdraftProcessor& p) : AudioProcessorEditor (p), view (p)
{
    addAndMakeVisible (view); setResizable (true, true); setResizeLimits (BackdraftUI::kW * 3 / 5, BackdraftUI::kH * 3 / 5, BackdraftUI::kW * 2, BackdraftUI::kH * 2); const double size = juce::jlimit (0.6, 2.0, (double) p.apvts.state.getProperty ("size", 1.0));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) BackdraftUI::kW / BackdraftUI::kH); setSize (juce::roundToInt (BackdraftUI::kW * size), juce::roundToInt (BackdraftUI::kH * size)); ready = true;
}
void BackdraftEditor::resized() { view.setTransform (juce::AffineTransform::scale ((float) getWidth() / BackdraftUI::kW)); view.setBounds (0, 0, BackdraftUI::kW, BackdraftUI::kH); if (ready) view.keepSize ((double) getWidth() / BackdraftUI::kW); }
