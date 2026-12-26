#include <array>
#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
    const float kStart = juce::degreesToRadians (225.0f);
    const float kEnd   = juce::degreesToRadians (495.0f);

    const float kMeterMinDb = -48.0f;

    juce::String dbText (float db)
    {
        return db <= -99.0f ? juce::String ("-inf") : juce::String (db, 1);
    }

    const char* modeTips[] = {
        "CLEAN: transparent. A tighter knee (less of the sound is bent), anti-aliased (it clips the wave between "
        "samples, so the corners fold back far less), and with HQ 8x linear-phase oversampling: no phase smear.",
        "DRUMS: the original PEAKSLAYER curve, matched to a classic drum clipper. Punchy, a little colour. "
        "Your old sessions and presets use this.",
        "MASK: the clipping distortion is reshaped, frame by frame, to stay under what the music itself masks, so "
        "you can push harder before you hear it. TILT moves where it goes (DARK: lower, warmer). Adds about 21 ms of "
        "latency (the DAW compensates).",
        "SLAY: an erosion clipper. Under the clip line a second threshold moves with shaped noise down to the SHRED "
        "line, so the clipping corners stop repeating in step with the notes: their aliasing tones turn into a "
        "grainy crunch, kept out of the lows and soft in the top (TILT moves it). Anti-aliased, and EDGE keeps the "
        "noise to where peaks go into and out of the clip."
    };
    const char* modeShort[] = {
        "Transparent: tight knee, anti-aliased, 8x linear phase with HQ",
        "The original PEAKSLAYER curve: punchy drum clipping",
        "The distortion hidden under the music",
        "Erosion: a grainy crunch instead of aliasing tones"
    };
}

//==============================================================================
// The display

ClipDisplay::ClipDisplay (PeakSlayerProcessor& p, SlayerLookAndFeel& l) : proc (p), lnf (l)
{
    setRepaintsOnMouseActivity (false);
    for (int i = 0; i < kFrame; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) kFrame);
    aud.fill (-60.0f);
    setTooltip ("Drag a line: both move (down = clip deeper). Alt-drag: one side. Shift-drag: fine. Wheel on a line: "
                "0.1 dB. Double-click: reset; on a tag: type a value. Wheel elsewhere, or 1 / 2 / 4: the view's length (bars "
                "while the DAW plays, else seconds). FREEZE holds it, a downbeat (or the loudest hit) in the middle.\n"
                "Ticks over the lines = how many dB each peak lost: red where you'll hear it, steel where the music "
                "hides it (the strip at the bottom, the same). The column on the right: the last 10 s of peaks; click "
                "it to put the lines there, right-click to cut a set share of the peaks. The text at the top: how far under "
                "the music's masking the clipping sits right now.");
}

// ---- the analysis (the window's timer)
void ClipDisplay::prepareBands (double fs)
{
    bandRate = fs; bands.clear();
    for (int k = 0; k < 40; ++k)
    {
        const double lo = 50.0 * std::pow (2.0, k / 3.0), hi = lo * std::pow (2.0, 1.0 / 3.0);
        if (lo >= std::min (20000.0, 0.5 * fs)) break;
        const int b0 = (int) std::ceil (lo * kFrame / fs), b1 = std::min (kFrame / 2, (int) std::ceil (hi * kFrame / fs));
        if (b1 > b0) bands.push_back ({ b0, b1 });
    }
    const int nb = (int) bands.size();
    spread.assign ((size_t) (nb * nb), 0.0f);
    for (int b = 0; b < nb; ++b)
        for (int j = 0; j < nb; ++j)
        {
            const int d = b - j;   // a masker covers -10 dB per third-octave above it, -25 dB below
            spread[(size_t) (b * nb + j)] = (float) std::pow (10.0, d >= 0 ? -1.0 * d : 2.5 * d);
        }
}

void ClipDisplay::analyse()
{
    const int mask = PeakSlayerProcessor::scopeSize - 1;
    const int w = proc.scopeWrite.load (std::memory_order_acquire);
    if (lastWrite < 0) { lastWrite = w; return; }
    absPos += (w - lastWrite) & mask;
    lastWrite = w;
    const double fs = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;

    // the DAW's bars: where the newest block began, in this window's count
    {
        PeakSlayerProcessor::HostSync h;
        if (proc.readSync (h) && h.playing)
        {
            const long long back = (long long) ((w - h.pos) & mask);
            sync = { true, absPos - back, h.ppq, h.bpm, h.barLen, h.barStart, fs };
        }
        else sync.ok = false;
    }
    if (! frozen) barsNow = sync.ok;

    auto at = [&] (std::atomic<float>* ring, long long i) { return ring[(size_t) ((w - absPos + i) & mask)].load (std::memory_order_relaxed); };
    // nothing older than the ring holds
    const long long oldest = absPos - (PeakSlayerProcessor::scopeSize - 2 * kFrame);
    if (frozen)
    {
        // FREEZE: the picture and its history stay as they are; only the readout follows the lines
        nextPeak = nextFrame = nextBucket = -1;   // (picked up again from now on, when the freeze ends)
        computeCutStats();
        return;
    }
    if (nextPeak < oldest) nextPeak = (oldest / kHop + 1) * kHop;
    if (nextFrame < oldest) nextFrame = (oldest / kHop + 1) * kHop;
    if (nextBucket < oldest) nextBucket = (oldest / kB + 1) * kB;

    // the wave's history, bucket by bucket: the extremes in and out, the RMS out, and the out's energy in three bands
    {
        const double aL = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 250.0 / fs);
        const double aH = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 3000.0 / fs);
        while (nextBucket + kB <= absPos)
        {
            Bucket b; b.ihi = b.ohi = -1.0e9f; b.ilo = b.olo = 1.0e9f; double sq = 0;
            for (long long i = nextBucket; i < nextBucket + kB; ++i)
            {
                const float vi = at (proc.scopeIn.data(), i), vo = at (proc.scopeOut.data(), i);
                b.ihi = juce::jmax (b.ihi, vi); b.ilo = juce::jmin (b.ilo, vi);
                b.ohi = juce::jmax (b.ohi, vo); b.olo = juce::jmin (b.olo, vo);
                sq += (double) vo * vo;
                lp1 += (float) (aL * (vo - lp1)); lp2 += (float) (aH * (vo - lp2));
                const float lo = lp1, hi = vo - lp2, mid = vo - lo - hi;
                b.eL += lo * lo; b.eM += mid * mid; b.eH += hi * hi;
            }
            b.rms = (float) std::sqrt (sq / kB);
            buckets[(size_t) ((nextBucket / kB) % kBuckets)] = b;
            nextBucket += kB;
        }
    }

    // the peak map: one positive and one negative peak per 512 samples
    while (nextPeak + kHop <= absPos)
    {
        float hi = 0.0f, lo = 0.0f;
        for (long long i = nextPeak; i < nextPeak + kHop; ++i) { const float v = at (proc.scopeIn.data(), i); hi = juce::jmax (hi, v); lo = juce::jmin (lo, v); }
        const size_t k = (size_t) ((nextPeak / kHop) % kPeakRing);
        peakPos[k] = hi; peakNeg[k] = -lo;
        nextPeak += kHop;
    }

    // the audibility lane: the clipping's error against what the music around it masks
    if (fs != bandRate) prepareBands (fs);
    const int nb = (int) bands.size();
    std::vector<float> M ((size_t) nb), E ((size_t) nb);
    while (nextFrame + kFrame <= absPos)
    {
        auto spectrum = [&] (bool error, std::vector<float>& out)
        {
            std::fill (fftIn.begin(), fftIn.end(), 0.0f);
            for (int i = 0; i < kFrame; ++i)
            {
                const float in = at (proc.scopeIn.data(), nextFrame + i);
                const float v = error ? at (proc.scopeOut.data(), nextFrame + i) - in : in;
                fftIn[(size_t) i] = v * window[(size_t) i];
            }
            fft.performFrequencyOnlyForwardTransform (fftIn.data());
            for (int b = 0; b < nb; ++b)
            {
                float e = 0.0f;
                for (int k = bands[(size_t) b].first; k < bands[(size_t) b].second; ++k) e += fftIn[(size_t) k] * fftIn[(size_t) k];
                out[(size_t) b] = e;
            }
        };
        spectrum (false, M); spectrum (true, E);
        float score = -60.0f, total = 0.0f, errTotal = 0.0f;
        for (float v : M) total += v;
        for (float v : E) errTotal += v;
        if (total > 1.0e-6f && errTotal > total * 1.0e-8f)   // (nothing clipped: no score)
            for (int b = 0; b < nb; ++b)
            {
                float t = 1.0e-7f;
                for (int j = 0; j < nb; ++j) t += spread[(size_t) (b * nb + j)] * M[(size_t) j];
                score = juce::jmax (score, 10.0f * std::log10 ((E[(size_t) b] + 1.0e-12f) / t));   // over the masking level itself: likely audible
            }
        aud[(size_t) ((nextFrame / kHop) % kAudRing)] = score;
        nextFrame += kHop;
    }

    // HIDDEN: how far under the music's masking the clipping sits, over the last second: the loudest tenth of the
    // frames that clipped (what you'd hear first), shown in dB under (or over) the masking level
    {
        std::vector<float> sc;
        const int frames = juce::jmax (1, (int) (fs / kHop));
        for (int q = 1; q <= frames && nextFrame - (long long) q * kHop >= 0; ++q)
        {
            const float v = aud[(size_t) (((nextFrame / kHop) - q + kAudRing) % kAudRing)];
            if (v > -59.0f) sc.push_back (v);
        }
        cutRecently = sc.size() >= 2;
        if (cutRecently)
        {
            std::sort (sc.begin(), sc.end());
            const float worst = sc[(size_t) juce::jlimit (0, (int) sc.size() - 1, (int) std::floor (0.9 * (double) sc.size()))];
            hiddenShown += 0.25f * (-worst - hiddenShown);
        }
    }

    computeCutStats();
}

void ClipDisplay::computeCutStats()
{
    if (nextPeak < 0 && ! frozen) return;
    const long long np = frozen ? frozenPeakEnd : nextPeak;
    if (np < 0) return;
    // what the lines cut over the last ~10 s
    const float tT = juce::Decibels::decibelsToGain (lineDb (true)), tB = juce::Decibels::decibelsToGain (lineDb (false));
    const long long n = juce::jmin ((long long) kPeakRing, np / kHop);
    int heard = 0, cut = 0; float deepest = 0.0f;
    for (long long q = 0; q < n; ++q)
    {
        const size_t k = (size_t) (((np / kHop) - 1 - q) % kPeakRing);
        const float hp = peakPos[k], lp = peakNeg[k];
        if (juce::jmax (hp, lp) < 1.0e-3f) continue;   // silence doesn't count
        ++heard;
        const float over = juce::jmax (hp / tT, lp / tB);
        if (over > 1.0f) { ++cut; deepest = juce::jmax (deepest, juce::Decibels::gainToDecibels (over)); }
    }
    cutPct = heard > 0 ? 100.0f * (float) cut / (float) heard : 0.0f;
    maxCutDb = deepest;
}

float ClipDisplay::audAt (long long i) const
{
    float best = -60.0f;
    const long long f1 = (i / kHop) * kHop, f0 = f1 - kHop;
    for (long long f : { f0, f1 })
        if (f >= 0 && f + kFrame <= nextFrame && f + kFrame > nextFrame - (long long) kAudRing * kHop)
            best = juce::jmax (best, aud[(size_t) ((f / kHop) % kAudRing)]);
    return best;
}

void ClipDisplay::setTopPercent (float pct)
{
    std::vector<float> v;
    const long long np = frozen ? frozenPeakEnd : nextPeak;
    const long long n = juce::jmin ((long long) kPeakRing, np / kHop);
    for (long long q = 0; q < n; ++q)
    {
        const size_t k = (size_t) (((np / kHop) - 1 - q) % kPeakRing);
        const float p = juce::jmax (peakPos[k], peakNeg[k]);
        if (p >= 1.0e-3f) v.push_back (p);
    }
    if (v.size() < 8) return;
    std::sort (v.begin(), v.end());
    const float level = v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) std::floor ((1.0f - pct * 0.01f) * (float) v.size()))];
    // the shallower line goes there; the split (if any) stays
    const float a = param ("asym");
    const float L = juce::Decibels::gainToDecibels (level);
    setParam ("clip", PeakSlayerProcessor::knobFromLineDb (L + juce::jmin (0.0f, 0.0f * a)));
    repaint();
}

float ClipDisplay::lineDb (bool top) const
{
    const float L = PeakSlayerProcessor::lineDbFromKnob (param ("clip"));
    const float a = param ("asym");
    return top ? L - juce::jmax (0.0f, -a) : L - juce::jmax (0.0f, a);
}

float ClipDisplay::shredDb (bool top) const { return lineDb (top) - param ("erode"); }

// Up to the zoom level: straight (75 % of the half height). Over it: squeezed into the last 22 %
// (6 dB over = about half of it, 24 dB over = nearly all)
namespace { constexpr float kLineAt = 0.75f, kOverRoom = 0.22f, kOverDb = 12.0f; }

float ClipDisplay::yOfLevel (float lin) const
{
    const float cy = waveH() * 0.5f, half = waveH() * 0.5f - 4.0f;
    const float u = std::abs (lin) / zoomRef;
    const float h = u <= 1.0f ? kLineAt * u : kLineAt + kOverRoom * std::tanh (juce::Decibels::gainToDecibels (u) / kOverDb);
    return cy - std::copysign (h, lin) * half;
}

float ClipDisplay::dbOfY (float y, bool top) const
{
    const float cy = waveH() * 0.5f, half = waveH() * 0.5f - 4.0f;
    float h = (cy - y) / half;
    if (! top) h = -h;
    h = juce::jmax (1.0e-4f, h);
    float u;
    if (h <= kLineAt) u = h / kLineAt;
    else u = juce::Decibels::decibelsToGain (kOverDb * std::atanh (juce::jmin (0.999f, (h - kLineAt) / kOverRoom)));
    return juce::Decibels::gainToDecibels (u * zoomRef);
}

void ClipDisplay::settleZoom()
{
    zoomRef = juce::Decibels::decibelsToGain (juce::jmax (lineDb (true), lineDb (false)));
}

void ClipDisplay::updateZoom()
{
    if (dragging != None) return;   // holds while a line is dragged (so the line follows the mouse)
    const float target = juce::Decibels::decibelsToGain (juce::jmax (lineDb (true), lineDb (false)));
    zoomRef += (target - zoomRef) * 0.18f;
    if (std::abs (target - zoomRef) < 1.0e-4f) zoomRef = target;
}

juce::Rectangle<float> ClipDisplay::tagRect (Target t) const
{
    const bool top = (t == Top || t == ShredTop);
    const bool shred = (t == ShredTop || t == ShredBottom);
    const float db = shred ? shredDb (top) : lineDb (top);
    const float y = yOfLevel ((top ? 1.0f : -1.0f) * juce::Decibels::decibelsToGain (db));
    const float w = shred ? 92.0f : (top ? 262.0f : 170.0f), h = 20.0f;
    const float x = waveW() - w - (shred ? (top ? 272.0f : 180.0f) : 8.0f);
    // the tag sits on the inside of its line (towards the middle)
    return { x, top ? y + 3.0f : y - h - 3.0f, w, h };
}

ClipDisplay::Target ClipDisplay::hit (juce::Point<float> p) const
{
    const bool erode = PeakSlayerProcessor::eroded ((int) param ("mode"));
    auto near = [&] (float db, bool top)
    {
        const float y = yOfLevel ((top ? 1.0f : -1.0f) * juce::Decibels::decibelsToGain (db));
        return std::abs (p.y - y) < 7.0f;
    };
    for (auto t : { Top, Bottom, ShredTop, ShredBottom })
        if ((erode || (t != ShredTop && t != ShredBottom)) && tagRect (t).expanded (2.0f).contains (p)) return t;
    if (near (lineDb (true), true))  return Top;
    if (near (lineDb (false), false)) return Bottom;
    if (erode && near (shredDb (true), true))  return ShredTop;
    if (erode && near (shredDb (false), false)) return ShredBottom;
    return None;
}

void ClipDisplay::setParam (const char* id, float v)
{
    if (auto* q = proc.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v));
}

// both lines at once: the shallower one is CLIP's line, the distance between them ASYM (+ = the bottom deeper)
void ClipDisplay::setLines (float topDb, float bottomDb, bool)
{
    topDb = juce::jlimit (-27.0f, 0.0f, topDb); bottomDb = juce::jlimit (-27.0f, 0.0f, bottomDb);
    const float L = juce::jlimit (-PeakSlayerProcessor::kDriveRange, 0.0f, juce::jmax (topDb, bottomDb));
    const float a = juce::jlimit (-12.0f, 12.0f, (L - bottomDb) - (L - topDb));
    setParam ("clip", PeakSlayerProcessor::knobFromLineDb (L));
    setParam ("asym", a);
}

void ClipDisplay::mouseMove (const juce::MouseEvent& e)
{
    const auto h = hit (e.position);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h == None ? juce::MouseCursor::NormalCursor : juce::MouseCursor::UpDownResizeCursor);
}

void ClipDisplay::mouseExit (const juce::MouseEvent&) { hover = None; repaint(); }

void ClipDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (freezeRect().contains (e.position)) { setFrozen (! frozen); repaint(); return; }
    for (int i = 0; i < 3; ++i)
        if (lengthRect (i).expanded (1.0f).contains (e.position)) { setViewLength (i); repaint(); return; }
    if (mapRect().expanded (2.0f).contains (e.position))
    {
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addSectionHeader ("Put the lines where they cut");
            const std::array<float, 6> pcts { 5.0f, 10.0f, 20.0f, 30.0f, 40.0f, 50.0f };
            for (int i = 0; i < 6; ++i) m.addItem (i + 1, "the loudest " + juce::String (juce::roundToInt (pcts[(size_t) i])) + " % of the peaks");
            juce::Component::SafePointer<ClipDisplay> sp (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                             [sp, pcts] (int r) { if (sp != nullptr && r > 0) sp->setTopPercent (pcts[(size_t) (r - 1)]); });
            return;
        }
        // a click in the column: the lines to that level (both, as a drag would)
        dragging = e.position.y < waveH() * 0.5f ? Top : Bottom;
        dragAlone = false;
        for (auto* id : { "clip", "asym", "erode" }) if (auto* q = proc.apvts.getParameter (id)) q->beginChangeGesture();
        dragStartY = e.position.y; dragStartDb = lineDb (dragging == Top);
        mouseDrag (e);
        return;
    }
    dragging = hit (e.position);
    if (dragging == None) return;
    dragAlone = e.mods.isAltDown();
    dragOtherDb = lineDb (dragging == Bottom);
    dragStartY = e.position.y;
    dragStartDb = (dragging == ShredTop || dragging == ShredBottom) ? shredDb (dragging == ShredTop) : lineDb (dragging == Top);
    for (auto* id : { "clip", "asym", "erode" }) if (auto* q = proc.apvts.getParameter (id)) q->beginChangeGesture();
}

void ClipDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == None) return;
    const bool top = (dragging == Top || dragging == ShredTop);
    // Shift: fine (a tenth of the mouse's movement)
    const float db = e.mods.isShiftDown() ? dragStartDb + 0.1f * (dbOfY (e.position.y, top) - dbOfY (dragStartY, top))
                                          : dbOfY (e.position.y, top);
    if (dragging == ShredTop || dragging == ShredBottom)
    {
        setParam ("erode", juce::jlimit (0.0f, 12.0f, lineDb (top) - db));
    }
    else if (dragAlone || e.mods.isAltDown())
    {
        // only this line: the other one stays where it was
        if (top) setLines (db, dragOtherDb, true); else setLines (dragOtherDb, db, true);
    }
    else
    {
        // both lines together, keeping their distance
        const float a = param ("asym");
        const float L = db + (top ? juce::jmax (0.0f, -a) : juce::jmax (0.0f, a));
        setParam ("clip", PeakSlayerProcessor::knobFromLineDb (L));
    }
    repaint();
}

void ClipDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragging != None)
        for (auto* id : { "clip", "asym", "erode" }) if (auto* q = proc.apvts.getParameter (id)) q->endChangeGesture();
    dragging = None;
}

void ClipDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto t = hit (e.position);
    if (t == None) return;
    if (tagRect (t).expanded (2.0f).contains (e.position)) { typeValue (t); return; }
    if (t == ShredTop || t == ShredBottom) setParam ("erode", 2.0f);
    else { setParam ("clip", PeakSlayerProcessor::kClipDefault); setParam ("asym", 0.0f); }
    repaint();
}

// type a value into a line's tag: a dB value for the line (CLIP for both, or this side alone if the lines are split)
void ClipDisplay::typeValue (Target t)
{
    const bool shred = (t == ShredTop || t == ShredBottom);
    const bool top = (t == Top || t == ShredTop);
    editor = std::make_unique<juce::TextEditor>();
    editor->setBounds (tagRect (t).toNearestInt());
    editor->setJustification (juce::Justification::centred);
    editor->setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
    editor->setText (juce::String (shred ? param ("erode") : lineDb (top), 1), false);
    editor->setSelectAllWhenFocused (true);
    addAndMakeVisible (*editor);
    editor->grabKeyboardFocus();
    // made out here and copied in: inside the lambda MSVC takes "this" to be the lambda itself
    juce::Component::SafePointer<ClipDisplay> sp (this);
    auto finish = [this, sp, t, shred, top] (bool apply)
    {
        if (editor == nullptr) return;
        const float v = editor->getText().retainCharacters ("-0123456789.").getFloatValue();
        if (apply)
        {
            if (shred) setParam ("erode", juce::jlimit (0.0f, 12.0f, std::abs (v)));
            else
            {
                const float db = -std::abs (v);
                if (std::abs (param ("asym")) < 0.05f) setParam ("clip", PeakSlayerProcessor::knobFromLineDb (db));
                else if (top) setLines (db, lineDb (false), false);
                else setLines (lineDb (true), db, false);
            }
        }
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) { sp->editor.reset(); sp->repaint(); } });
        juce::ignoreUnused (t);
    };
    editor->onReturnKey = [finish] { finish (true); };
    editor->onEscapeKey = [finish] { finish (false); };
    editor->onFocusLost = [finish] { finish (true); };
}

void ClipDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // over a line: nudge it 0.1 dB (both, unless split); elsewhere: zoom the time
    const auto t = hit (e.position);
    if (t != None && std::abs (w.deltaY) > 0.0f)
    {
        const float step = w.deltaY > 0 ? 0.1f : -0.1f;
        if (t == ShredTop || t == ShredBottom) setParam ("erode", juce::jlimit (0.0f, 12.0f, param ("erode") - step));
        else
        {
            const float L = PeakSlayerProcessor::lineDbFromKnob (param ("clip")) + step;
            setParam ("clip", PeakSlayerProcessor::knobFromLineDb (L));
        }
        repaint();
        return;
    }
    // elsewhere: the view's length (up = shorter)
    if (std::abs (w.deltaY) > 0.0f)
    {
        setViewLength (juce::jlimit (0, 2, viewLength() + (w.deltaY > 0 ? -1 : 1)));
        repaint();
    }
}

// ---- the view's length and FREEZE
int ClipDisplay::viewLength() const { return juce::jlimit (0, 2, (int) proc.apvts.state.getProperty ("viewLen", 1)); }

void ClipDisplay::setViewLength (int i)
{
    proc.apvts.state.setProperty ("viewLen", juce::jlimit (0, 2, i), nullptr);
    if (frozen) centreFrozen();
}

long long ClipDisplay::spanSamples (const Sync& sy) const
{
    const double fs = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    const double n = (double) (1 << viewLength());
    const double sec = sy.ok && sy.bpm > 0.0 ? n * sy.barLen * 60.0 / sy.bpm : n;
    return juce::jlimit ((long long) kB * 64, (long long) kB * (kBuckets - 64), (long long) std::llround (sec * fs));
}

double ClipDisplay::ppqAt (const Sync& sy, long long i) const
{
    return sy.ppq + (double) (i - sy.abs) * sy.bpm / (60.0 * sy.fs);
}

void ClipDisplay::setFrozen (bool on)
{
    if (on == frozen) return;
    frozen = on;
    if (on)
    {
        frozenSync = sync;
        frozenBucketEnd = nextBucket; frozenPeakEnd = nextPeak;
        centreFrozen();
    }
    else
    {
        // what played during the freeze isn't in the history: blank it, so the live view doesn't show stale buckets
        for (long long b = frozenBucketEnd / kB, n = 0; n < kBuckets && b * kB < absPos; ++b, ++n)
            buckets[(size_t) (b % kBuckets)] = {};
    }
}

// The frozen view: the same length as the live one, placed so that a downbeat (the DAW's bar line) is in the
// middle; without the DAW's bars, the loudest hit
void ClipDisplay::centreFrozen()
{
    const long long L = spanSamples (frozenSync), end = frozenBucketEnd;
    long long centre;
    if (frozenSync.ok && frozenSync.bpm > 0.0)
    {
        const double qEnd = ppqAt (frozenSync, end - L / 2);
        const double bl = frozenSync.barLen;
        const double qD = frozenSync.barStart + std::floor ((qEnd - frozenSync.barStart) / bl + 1.0e-9) * bl;
        centre = frozenSync.abs + (long long) std::llround ((qD - frozenSync.ppq) * 60.0 / frozenSync.bpm * frozenSync.fs);
    }
    else
    {
        centre = end - L / 2; float best = -1.0f;
        for (long long i = (end - L) / kB; i < (end - L / 2) / kB; ++i)
        {
            if (i < 0 || i * kB < end - (long long) kBuckets * kB) continue;
            const auto& b = buckets[(size_t) (i % kBuckets)];
            const float v = juce::jmax (b.ihi, -b.ilo);
            if (v > best) { best = v; centre = i * kB + kB / 2; }
        }
    }
    frozenSpan = L;
    frozenStart = juce::jmax (end - (long long) (kBuckets - 64) * kB, centre - L / 2);
}

float ClipDisplay::frozenLoudestAt() const
{
    if (! frozen || frozenSpan <= 0) return -1.0f;
    float best = -1.0f; long long at = frozenStart;
    for (long long i = frozenStart / kB; i < (frozenStart + frozenSpan) / kB && i * kB < frozenBucketEnd; ++i)
    {
        const auto& b = buckets[(size_t) (i % kBuckets)];
        const float v = juce::jmax (b.ihi, -b.ilo);
        if (v > best) { best = v; at = i * kB + kB / 2; }
    }
    return (float) (at - frozenStart) / (float) frozenSpan;
}

void ClipDisplay::paint (juce::Graphics& g)
{
    using namespace juce;
    const float heat = lnf.heat;
    const Colour acc = lnf.accent();
    updateZoom();
    const auto r = getLocalBounds().toFloat();
    const int mode = (int) param ("mode");
    const bool erode = PeakSlayerProcessor::eroded (mode);

    g.setColour (Palette::panel.interpolatedWith (Colour (0xff1a0507), heat * 0.8f));
    g.fillRoundedRectangle (r, 8.0f);

    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (getLocalBounds().reduced (1));

    // grid: every 6 dB (dBFS, the sound after INPUT) and the middle
    g.setFont (Font (FontOptions (9.5f)));
    float lastLabelY = -100.0f;
    for (int db = 0; db >= -48; db -= 6)
    {
        const float lin = Decibels::decibelsToGain ((float) db);
        const float y = yOfLevel (lin);
        if (y > r.getHeight() * 0.5f - 6.0f) break;
        g.setColour (Colours::white.withAlpha (db == 0 ? 0.08f : 0.04f));
        for (float s : { 1.0f, -1.0f }) g.drawHorizontalLine ((int) yOfLevel (s * lin), 0.0f, waveW());
        if (y - lastLabelY < 14.0f || y < 30.0f) continue;   // too close to the last one (they bunch up towards the middle), or under the CEILING button
        lastLabelY = y;
        g.setColour (Palette::text.withAlpha (0.55f));
        g.drawText (String (db), Rectangle<float> (4.0f, y - 12.0f, 30.0f, 11.0f), Justification::left, false);
    }
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawHorizontalLine ((int) yOfLevel (0.0f), 0.0f, waveW());

    const float yTop = yOfLevel (Decibels::decibelsToGain (lineDb (true)));
    const float yBot = yOfLevel (-Decibels::decibelsToGain (lineDb (false)));

    // the zone over each line (what gets clipped): tinted
    g.setColour (acc.withAlpha (0.06f + 0.06f * heat));
    g.fillRect (Rectangle<float> (0.0f, 0.0f, waveW(), yTop));
    g.fillRect (Rectangle<float> (0.0f, yBot, waveW(), r.getHeight() - yBot));

    // SLAY: the band between the clip line and the SHRED line, where the threshold moves: speckled with noise
    if (erode)
    {
        const float yBt = yOfLevel (Decibels::decibelsToGain (shredDb (true)));
        const float yBb = yOfLevel (-Decibels::decibelsToGain (shredDb (false)));
        const float act = jlimit (0.0f, 1.0f, proc.erodeNow.load() * 6.0f);
        g.setColour (acc.withAlpha (0.05f));
        g.fillRect (Rectangle<float> (0.0f, yTop, waveW(), yBt - yTop));
        g.fillRect (Rectangle<float> (0.0f, yBb, waveW(), yBot - yBb));
        const int dots = (int) (waveW() * (0.4f + 1.2f * act));
        for (int i = 0; i < dots; ++i)
        {
            const float x = speckle.nextFloat() * waveW();
            const float u = std::pow (speckle.nextFloat(), 1.6f);   // denser near the clip line
            g.setColour (Palette::white.withAlpha (0.10f + 0.25f * speckle.nextFloat()));
            g.fillRect (x, yTop + u * (yBt - yTop), 1.2f, 1.2f);
            g.fillRect (x, yBot - u * (yBot - yBb), 1.2f, 1.2f);
        }
        const float dashes[] = { 5.0f, 4.0f };
        g.setColour (acc.withAlpha (hover == ShredTop || dragging == ShredTop ? 0.9f : 0.55f));
        g.drawDashedLine ({ 0.0f, yBt, waveW(), yBt }, dashes, 2, 1.2f);
        g.setColour (acc.withAlpha (hover == ShredBottom || dragging == ShredBottom ? 0.9f : 0.55f));
        g.drawDashedLine ({ 0.0f, yBb, waveW(), yBb }, dashes, 2, 1.2f);
    }

    // ---- the wave: what comes out, coloured by its sound (lows deep crimson, mids red-orange, highs amber: hotter the
    // brighter it is), its outline dimmer and its RMS core bright. What the clip took from each peak is a tick over
    // the line, as long as the cut was deep (5 px per dB): red where it sticks out over what the music masks, steel
    // where it is hidden
    const Sync& sy = frozen ? frozenSync : sync;
    const long long span = frozen ? frozenSpan : spanSamples (sync);
    const long long dataEnd = frozen ? frozenBucketEnd : nextBucket;
    const long long dataStart = juce::jmax (0LL, dataEnd - (long long) (kBuckets - 64) * kB);
    const int width = jmax (1, (int) waveW());
    const double spp = (double) span / (double) width;
    // live: the columns move in whole pixels (sub-pixel steps shimmer); frozen: fixed
    const long long pNew = (long long) std::floor ((double) dataEnd / spp);
    auto colRange = [&] (int px, long long& i0, long long& i1)
    {
        if (frozen) { i0 = frozenStart + (long long) std::floor (px * spp); i1 = frozenStart + (long long) std::floor ((px + 1) * spp); }
        else { const long long A = pNew - (width - 1 - px); i0 = (long long) std::floor ((double) A * spp); i1 = (long long) std::floor ((double) (A + 1) * spp); }
        if (i1 <= i0) i1 = i0 + 1;
    };
    const float tT = Decibels::decibelsToGain (lineDb (true)), tB = Decibels::decibelsToGain (lineDb (false));

    // the beat and bar lines (from the DAW while it plays), or one a second
    {
        long long a0, a1, b0, b1; colRange (0, a0, a1); colRange (width - 1, b0, b1);
        g.setFont (Font (FontOptions (9.0f, Font::bold)));
        if (sy.ok && sy.bpm > 0.0)
        {
            const double q0 = ppqAt (sy, a0), q1 = ppqAt (sy, b1);
            for (double q = std::ceil (q0); q <= q1; q += 1.0)
            {
                const double rel = (q - sy.barStart) / sy.barLen;
                const bool isBar = std::abs (rel - std::round (rel)) < 1.0e-6;
                const float x = (float) ((q - q0) / (q1 - q0)) * (float) width;
                g.setColour (Colours::white.withAlpha (isBar ? 0.13f : 0.045f));
                g.fillRect (x, 0.0f, 1.0f, waveH());
                if (isBar)
                {
                    g.setColour (Palette::text.withAlpha (0.7f));
                    g.drawText (String ((long long) std::floor (q / sy.barLen + 1.0e-6) + 1), Rectangle<float> (x + 3.0f, waveH() - 13.0f, 30.0f, 11.0f), Justification::left, false);
                }
            }
        }
        else
        {
            const double fs = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
            const double sec = 0.5 * fs;
            for (double t = std::ceil ((double) a0 / sec) * sec; t <= (double) b1; t += sec)
            {
                const float x = (float) ((t - (double) a0) / (double) (b1 - a0)) * (float) width;
                g.setColour (Colours::white.withAlpha (0.04f));
                g.fillRect (x, 0.0f, 1.0f, waveH());
            }
        }
    }

    struct Col { float ihi, ilo, ohi, olo, rms, eL, eM, eH; long long mid; bool ok; };
    std::vector<Col> cols ((size_t) width);
    for (int px = 0; px < width; ++px)
    {
        long long i0, i1; colRange (px, i0, i1);
        Col c { -1e9f, 1e9f, -1e9f, 1e9f, 0, 0, 0, 0, (i0 + i1) / 2, false };
        for (long long b = i0 / kB; b <= (i1 - 1) / kB; ++b)
        {
            if (b * kB < dataStart || b * kB + kB > dataEnd || b < 0) continue;
            const auto& k = buckets[(size_t) (b % kBuckets)];
            c.ihi = jmax (c.ihi, k.ihi); c.ilo = jmin (c.ilo, k.ilo); c.ohi = jmax (c.ohi, k.ohi); c.olo = jmin (c.olo, k.olo);
            c.rms = jmax (c.rms, k.rms); c.eL += k.eL; c.eM += k.eM; c.eH += k.eH; c.ok = true;
        }
        if (c.ok && frozen) { c.ohi = jlimit (-tB, tT, c.ihi); c.olo = jlimit (-tB, tT, c.ilo); }   // frozen: what the lines as they are now would cut
        cols[(size_t) px] = c;
    }
    const Colour cLow (0xffb3123a), cMid (0xffff3b1f), cHigh (0xffffbe45);
    const float eps = 0.004f;
    bool clipped = false;
    const Colour steel = Palette::steel, hot = Palette::red;
    for (int px = 0; px < width; ++px)
    {
        const auto& c = cols[(size_t) px];
        const float x = (float) px + 0.5f;
        const float ly = waveH() + 3.0f;
        if (! c.ok) { g.setColour (Colour (0xff1a1a1f)); g.fillRect (x - 0.5f, ly, 1.0f, kLaneH); continue; }
        // the colour, from the band energies over 7 columns (so it doesn't flicker as it moves)
        float wl = 0, wm = 0, wh = 0;
        for (int d = -3; d <= 3; ++d)
        {
            const int q = px + d; if (q < 0 || q >= width || ! cols[(size_t) q].ok) continue;
            const float wt = 1.0f - (float) std::abs (d) * 0.22f;
            wl += wt * cols[(size_t) q].eL; wm += wt * cols[(size_t) q].eM * 3.0f; wh += wt * cols[(size_t) q].eH * 12.0f;
        }
        const float sum = wl + wm + wh + 1.0e-20f;
        Colour col = Colour::fromFloatRGBA ((cLow.getFloatRed() * wl + cMid.getFloatRed() * wm + cHigh.getFloatRed() * wh) / sum,
                                            (cLow.getFloatGreen() * wl + cMid.getFloatGreen() * wm + cHigh.getFloatGreen() * wh) / sum,
                                            (cLow.getFloatBlue() * wl + cMid.getFloatBlue() * wm + cHigh.getFloatBlue() * wh) / sum, 1.0f);
        col = col.withSaturation (jmax (col.getSaturation(), 0.88f)).withBrightness (jmax (col.getBrightness(), 0.95f));
        // hotter towards the line: the loudest columns' cores glow towards amber-white
        const float loud = jlimit (0.0f, 1.0f, jmax (c.ohi, -c.olo) / jmax (1.0e-4f, jmin (tT, tB)));
        const Colour core = col.interpolatedWith (Colour (0xffffd9a6), jmax (0.0f, loud - 0.9f) * 4.0f);
        g.setColour (col.withMultipliedBrightness (0.42f));
        g.fillRect (x - 0.5f, yOfLevel (c.ohi) - 0.6f, 1.0f, jmax (1.0f, yOfLevel (c.olo) - yOfLevel (c.ohi) + 1.2f));
        const float rr = jmin (c.rms, jmax (c.ohi, -c.olo));
        g.setColour (core);
        g.fillRect (x - 0.5f, yOfLevel (rr), 1.0f, jmax (1.0f, yOfLevel (-rr) - yOfLevel (rr)));
        const float a = frozen ? -60.0f : audAt (c.mid);
        const Colour tc = a > 0.0f ? hot.withAlpha (jlimit (0.55f, 1.0f, 0.55f + a / 12.0f)) : steel.withAlpha (0.45f);
        if (c.ihi > c.ohi + eps && c.ohi > 1.0e-4f)
        {
            const float yl = yOfLevel (c.ohi), len = jmin (yl - 3.0f, 5.0f * Decibels::gainToDecibels (c.ihi / c.ohi));
            g.setColour (tc); g.drawLine (x, yl - 2.0f, x, yl - 2.0f - len, 1.0f);
            clipped = true;
        }
        if (c.ilo < c.olo - eps && c.olo < -1.0e-4f)
        {
            const float yl = yOfLevel (c.olo), len = jmin (waveH() - yl - 3.0f, 5.0f * Decibels::gainToDecibels (c.ilo / c.olo));
            g.setColour (tc); g.drawLine (x, yl + 2.0f, x, yl + 2.0f + len, 1.0f);
            clipped = true;
        }
        // the audibility lane: hidden (dark steel) .. sticking out (red, brighter the further over)
        g.setColour (frozen ? Palette::unlit.withAlpha (0.4f)
                            : (a > 0.0f ? hot.withAlpha (jlimit (0.35f, 1.0f, 0.35f + a / 8.0f)) : Colour (0xff26262c)));
        g.fillRect (x - 0.5f, ly, 1.0f, kLaneH);
    }
    if (frozen)
    {
        // the middle: where the downbeat (or the loudest hit) was put
        g.setColour (hot.withAlpha (0.35f));
        const float dashes[] = { 3.0f, 3.0f };
        g.drawDashedLine ({ waveW() * 0.5f, 0.0f, waveW() * 0.5f, waveH() }, dashes, 2, 1.0f);
    }
    anyClip = clipped;

    // ---- the peak map: the last ~10 s of peaks by level (top half the positive ones, bottom the negative), the part
    // over a line red. Its tag: the share of peaks the lines cut and the deepest cut
    {
        const auto mr = mapRect();
        g.setColour (Colour (0xff0b0b0e));
        g.fillRoundedRectangle (mr.expanded (1.0f), 4.0f);
        constexpr int kBins = 40;
        std::array<int, kBins> hiN {}, loN {};
        auto binOf = [&] (float v) { return jlimit (0, kBins - 1, (int) ((Decibels::gainToDecibels (v) + 30.0f) / 1.0f)); };   // -30..+10 dBFS, 1 dB
        const long long np = frozen ? frozenPeakEnd : nextPeak;
        const long long n = jmax (0LL, jmin ((long long) kPeakRing, np / kHop));
        int mx = 1;
        for (long long q = 0; q < n; ++q)
        {
            const size_t k = (size_t) (((np / kHop) - 1 - q) % kPeakRing);
            if (peakPos[k] > 1.0e-3f) mx = jmax (mx, ++hiN[(size_t) binOf (peakPos[k])]);
            if (peakNeg[k] > 1.0e-3f) mx = jmax (mx, ++loN[(size_t) binOf (peakNeg[k])]);
        }
        for (int b = 0; b < kBins; ++b)
        {
            const float l0 = Decibels::decibelsToGain ((float) b - 30.0f), l1 = Decibels::decibelsToGain ((float) b - 29.0f);
            for (int side = 0; side < 2; ++side)
            {
                const int cnt = side == 0 ? hiN[(size_t) b] : loN[(size_t) b];
                if (cnt == 0) continue;
                const float s = side == 0 ? 1.0f : -1.0f;
                const float ya = yOfLevel (s * l0), yb = yOfLevel (s * l1);
                const float y0 = jmin (ya, yb), h = jmax (1.0f, std::abs (yb - ya) - 0.5f);
                const float wBar = (mr.getWidth() - 4.0f) * std::sqrt ((float) cnt / (float) mx);
                const bool over = (side == 0 ? l0 >= tT * 0.999f : l0 >= tB * 0.999f);
                g.setColour (over ? hot : steel.withAlpha (0.55f));
                g.fillRect (Rectangle<float> (mr.getX() + 2.0f, y0, wBar, h));
            }
        }
        g.setFont (Font (FontOptions (9.5f, Font::bold)));
        g.setColour (Palette::text);
        g.drawText ("PEAKS 10 S", Rectangle<float> (mr.getX() - 4.0f, 6.0f, mr.getWidth() + 8.0f, 12.0f), Justification::centred, false);
    }

    // ---- the clip lines (across the peak map too: there they show which peaks they cut)
    for (auto t : { Top, Bottom })
    {
        const float y = t == Top ? yTop : yBot;
        const bool hotL = hover == t || dragging == t;
        g.setColour (acc.withAlpha (hotL ? 0.35f : 0.18f));
        g.drawLine (0.0f, y, r.getWidth(), y, 6.0f);
        g.setColour (hotL ? Palette::white : acc);
        g.drawLine (0.0f, y, r.getWidth(), y, 1.6f);
    }

    // ---- the knee, true to scale: input across, output up; the line where the curve goes flat
    {
        const auto kr = Rectangle<float> (8.0f, waveH() - 44.0f, 52.0f, 36.0f);
        g.setColour (Colour (0xff0b0b0e).withAlpha (0.9f)); g.fillRoundedRectangle (kr, 3.0f);
        const float shape = param ("shape");
        const float knee = PeakSlayerProcessor::masked (mode) ? 0.0f : (mode == PeakSlayerProcessor::Clean ? PeakSlayerProcessor::kneeClean (shape) : PeakSlayerProcessor::kneeFromShape (shape));
        Path pth;
        for (int k = 0; k <= 40; ++k)
        {
            const float u = 1.6f * (float) k / 40.0f;    // input, as a share of the line
            const float lo = 1.0f - 0.5f * knee;
            float y = u <= lo ? u : (knee < 1.0e-4f || u >= 1.0f + 0.5f * knee ? 1.0f : u - (u - lo) * (u - lo) / (2.0f * knee));
            const float px = kr.getX() + 4.0f + (kr.getWidth() - 8.0f) * u / 1.6f, py = kr.getBottom() - 4.0f - (kr.getHeight() - 8.0f) * y / 1.15f;
            if (k == 0) pth.startNewSubPath (px, py); else pth.lineTo (px, py);
        }
        g.setColour (acc); g.strokePath (pth, PathStrokeType (1.4f));
        g.setFont (Font (FontOptions (8.5f, Font::bold))); g.setColour (Palette::text);
        g.drawText ("KNEE", kr.reduced (3.0f, 2.0f), Justification::topLeft, false);
    }

    // ---- the tags (the top one carries the readout)
    const bool linked = std::abs (param ("asym")) < 0.05f;
    auto tag = [&] (Target t, const String& text, bool dim)
    {
        const auto tr = tagRect (t);
        const bool hotT = hover == t || dragging == t;
        g.setColour (Colour (0xff0c0c0f).withAlpha (0.92f));
        g.fillRoundedRectangle (tr, 4.0f);
        g.setColour (hotT ? Palette::white : acc.withAlpha (dim ? 0.55f : 0.9f));
        g.drawRoundedRectangle (tr, 4.0f, 1.1f);
        g.setFont (Font (FontOptions (11.5f, Font::bold)));
        g.setColour (hotT ? Palette::white : (dim ? Palette::text : Palette::white));
        g.drawText (text, tr, Justification::centred, false);
    };
    const String name = PeakSlayerProcessor::modeName (mode);
    const String d = String::fromUTF8 (" \xc2\xb7 ");
    const String pct = cutPct < 10.0f ? String (std::round (cutPct * 10.0f) / 10.0f, 1) : String (roundToInt (cutPct));
    const String stats = d + "CUTS " + pct + " %" + d + "MAX " + String (maxCutDb, 1) + " dB";
    if (linked)
    {
        tag (Top, name + "  " + String (lineDb (true), 1) + " dB" + stats, false);
        tag (Bottom, name + "  " + String (param ("clip") * 11.0f, 1) + "  " + String (lineDb (false), 1) + " dB", false);
    }
    else
    {
        tag (Top, "TOP  " + String (lineDb (true), 1) + " dB" + stats, false);
        tag (Bottom, "BOTTOM  " + String (lineDb (false), 1) + " dB", false);
    }
    if (erode)
    {
        tag (ShredTop, "SHRED -" + String (param ("erode"), 1), true);
        tag (ShredBottom, "SHRED -" + String (param ("erode"), 1), true);
    }

    // ---- corner text (HIDDEN: how far under the music the clipping sits now), the view's length, FREEZE, SLAYING
    {
        const float x0 = 196.0f, x1 = lengthRect (0).getX() - 40.0f;
        g.setFont (Font (FontOptions (10.5f, Font::bold)));
        String t; Colour tcol = Palette::text;
        if (frozen) t = "FROZEN";
        else if (! cutRecently) t = "NOTHING CLIPPED";
        else if (hiddenShown >= 0.0f) { t = "HIDDEN " + String (hiddenShown, 1) + " dB UNDER THE MUSIC"; tcol = Palette::steel; }
        else { t = String (-hiddenShown, 1) + " dB OVER THE MUSIC"; tcol = hot; }
        g.setColour (tcol);
        g.drawFittedText (t, Rectangle<float> (x0, 5.0f, jmax (40.0f, x1 - x0), 17.0f).toNearestInt(), Justification::centredLeft, 1, 0.85f);

        g.setFont (Font (FontOptions (9.5f, Font::bold))); g.setColour (Palette::text);
        g.drawText (sy.ok ? "BARS" : "SEC", Rectangle<float> (lengthRect (0).getX() - 34.0f, 5.0f, 32.0f, 17.0f), Justification::centredRight, false);
        for (int k = 0; k < 3; ++k)
        {
            const auto lr = lengthRect (k);
            const bool on = viewLength() == k;
            g.setColour (on ? hot : Colour (0xff141418)); g.fillRoundedRectangle (lr, 3.0f);
            g.setColour (on ? hot : Palette::edge); g.drawRoundedRectangle (lr, 3.0f, 1.0f);
            g.setFont (Font (FontOptions (10.0f, Font::bold))); g.setColour (Palette::white);
            g.drawText (String (1 << k), lr, Justification::centred, false);
        }
    }

    {
        const auto fr = freezeRect();
        g.setColour (frozen ? hot : Colour (0xff141418)); g.fillRoundedRectangle (fr, 3.0f);
        g.setColour (frozen ? hot : Palette::edge); g.drawRoundedRectangle (fr, 3.0f, 1.0f);
        g.setFont (Font (FontOptions (10.0f, Font::bold))); g.setColour (Palette::white);
        g.drawText ("FREEZE", fr, Justification::centred, false);
    }
    const float ledX = waveW() - 100.0f, ledY = 8.0f;
    if (clipped) { g.setColour (hot.withAlpha (0.3f)); g.fillEllipse (ledX - 4.0f, ledY - 4.0f, 17.0f, 17.0f); }
    g.setColour (clipped ? hot : Palette::unlit);
    g.fillEllipse (ledX, ledY, 9.0f, 9.0f);
    g.setColour (clipped ? Palette::white : Palette::text);
    g.setFont (Font (FontOptions (11.0f, Font::bold)));
    g.drawText ("SLAYING", Rectangle<float> (ledX + 14.0f, ledY - 3.0f, 64.0f, 14.0f), Justification::centredLeft, false);
}

//==============================================================================

void PeakSlayerUI::setupKnob (Knob& k, const char* id, const juce::String& name, const juce::String& tip, bool bipolar, double reset)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setRotaryParameters (kStart, kEnd, true);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 92, 20);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId,    juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    k.slider.setColour (juce::Slider::textBoxTextColourId,       Palette::white);
    if (bipolar) k.slider.getProperties().set ("bipolar", true);
    k.slider.setTooltip (tip);
    addAndMakeVisible (k.slider);
    k.attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, k.slider);
    k.slider.setDoubleClickReturnValue (true, reset);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    k.label.setColour (juce::Label::textColourId, Palette::text);
    addAndMakeVisible (k.label);
}

PeakSlayerUI::PeakSlayerUI (PeakSlayerProcessor& p)
    : processor (p), display (p, lnf)
{
    setLookAndFeel (&lnf);

    logo = juce::ImageCache::getFromMemory (BinaryData::peakslayer_logo_png,
                                            BinaryData::peakslayer_logo_pngSize);

    addAndMakeVisible (display);

    // ---- MODE
    for (int i = 0; i < PeakSlayerProcessor::kModes; ++i)
    {
        auto& b = modeButtons[(size_t) i];
        b.setButtonText (PeakSlayerProcessor::modeName (i));
        b.setClickingTogglesState (false);
        b.setTooltip (modeTips[i]);
        b.onClick = [this, i] { if (modeAttach) modeAttach->setValueAsCompleteGesture ((float) i); };
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 4 ? juce::Button::ConnectedOnRight : 0));
        addAndMakeVisible (b);
    }
    modeAttach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("mode"), [this] (float) { updateMode(); });
    modeInfo.setFont (juce::Font (juce::FontOptions (12.5f)));
    modeInfo.setColour (juce::Label::textColourId, Palette::text);
    addAndMakeVisible (modeInfo);

    clipAttach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("clip"), [this] (float) { updateHeat(); });

    // ---- knobs
    setupKnob (inKnob, "in", "INPUT", "INPUT: gain into PEAKSLAYER. The display shows the sound after it.", true);
    inKnob.slider.setTextValueSuffix (" dB");
    setupKnob (shapeKnob, "shape", "SHAPE", "SHAPE: the curve's knee. SOFT bends the peaks well before the line, "
               "HARD cuts them flat at it. MATCHED is the original PEAKSLAYER curve.", true);
    shapeKnob.slider.getProperties().set ("ends", true);
    setupKnob (depthKnob, "erode", "SHRED", "SHRED (SLAY): how deep the moving threshold reaches under the clip line "
               "(the dashed line on the display; drag it there too). 1-3 dB: air. More: an audible rasp.", false, 2.0);
    setupKnob (tiltKnob, "tilt", "TILT", "TILT (SLAY): the colour of the crunch. DARK: softer and grainier, its top "
               "rolled off from ~3 kHz. BRIGHT: finer and airier, open to ~17 kHz. WHITE: from ~7 kHz.", true);
    setupKnob (edgeKnob, "edge", "EDGE", "EDGE (SLAY): keeps the erosion to where a peak goes into and comes out of "
               "the clip (the corners, where aliasing is made). The middle of a big clipped peak stays clean: less "
               "hiss for the same effect. 0 % erodes everywhere under the line.", false, 70.0);
    setupKnob (stereoKnob, "stereo", "STEREO", "STEREO (SLAY): 0 % = the same noise on both sides (the image stays "
               "where it is). 100 % = each side its own (clipped peaks don't turn the same on both sides; wider).", false, 50.0);
    setupKnob (hideKnob, "hide", "HIDE", "HIDE (MASK): how far under the music's masking level the clipping "
               "distortion is kept. More = cleaner but the peaks need more of the frame to fit. 10 dB is a good start.", false, 10.0);
    setupKnob (mtiltKnob, "mtilt", "TILT", "TILT (MASK): where the clipping's correction may go. DARK pushes it lower "
               "down (a warmer clip, less fizz in the highs when it gets bright), BRIGHT higher up. FLAT: as the masking "
               "decides.", true);
    setupKnob (clipKnob, "clip", "CLIP", "CLIP: how deep the clipping goes (the lines on the display follow it; "
               "automate this). 0 = the line at 0 dB, 11 = 15 dB down. The output stays loud.", false, PeakSlayerProcessor::kClipDefault);
    setupFader (inTran, "itran", "TRAN", "IN TRAN: the transient shaper before the clipper. Up: each hit's attack "
                "louder going in (it hits the clipper harder: more punch and more clipping). Down: softer attacks.");
    setupFader (inSust, "isust", "SUST", "IN SUST: what rings on after each hit, before the clipper. Down: tighter, "
                "less tail clipped. Up: fuller.");
    setupFader (outTran, "otran", "TRAN", "OUT TRAN: the transient shaper after the clipper, MIX and OUTPUT. Up: the "
                "hits' attacks louder again after the clip (punch back). They can go over the ceiling: SAFE holds them.");
    setupFader (outSust, "osust", "SUST", "OUT SUST: what rings on after each hit, after the clipper. Down: tighter "
                "and punchier. Up: fuller, more body.");
    setupKnob (mixKnob, "mix", "MIX", "MIX: the clipped sound against the untouched input. Below 100 % the output can "
               "go over the ceiling (turn on SAFE).", false, 100.0);
    mixKnob.slider.setTextValueSuffix (" %");
    setupKnob (outKnob, "out", "OUTPUT", "OUTPUT: gain after the clipper.", true);
    outKnob.slider.setTextValueSuffix (" dB");

    modeHint.setJustificationType (juce::Justification::centred);
    modeHint.setFont (juce::Font (juce::FontOptions (12.5f)));
    modeHint.setColour (juce::Label::textColourId, Palette::text);
    addAndMakeVisible (modeHint);

    hqButton.setTooltip ("HQ (high quality): the clipper runs oversampled (AUTO: 4x; CLEAN 8x linear phase; or pick up to 16x) to cut the "
                         "harsh, fizzy aliasing that clipping adds to the highs. Uses more CPU and adds a little "
                         "latency, which your DAW compensates for. Off: zero latency (MASK keeps its own).");
    addAndMakeVisible (hqButton);
    osBox.addItemList ({ "AUTO", "2x", "4x", "8x", "16x" }, 1);
    osBox.setTooltip ("OVERSAMPLING with HQ on. AUTO = 4x (CLEAN 8x), as in 1.0. More = less aliasing in the highs, "
                      "more CPU and a little more latency (the DAW compensates). 16x is for bouncing / mastering.");
    osBox.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (osBox);
    osAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "osf", osBox);

    // CEILING HARD / SMOOTH: on the display's top left
    ceilButton.setTooltip ("CEILING: how the -0.1 dB ceiling holds after oversampling. HARD (as 1.0): pinned flat; the "
                           "loudest, but the pin brings some aliasing back. SMOOTH: a 1 ms peak limiter turns the "
                           "overshoot down instead: cleaner highs, up to about 1 dB quieter on dense, hard-clipped "
                           "material, and 1 ms more latency. Only matters with HQ on.");
    ceilButton.onClick = [this] { if (ceilAttach) ceilAttach->setValueAsCompleteGesture (processor.apvts.getRawParameterValue ("ceil")->load() > 0.5f ? 0.0f : 1.0f); };
    ceilAttach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("ceil"), [this] (float v)
    {
        ceilButton.setButtonText (v > 0.5f ? "CEILING -0.1  SMOOTH" : "CEILING -0.1  HARD");
        ceilButton.setToggleState (v > 0.5f, juce::dontSendNotification);
    });
    ceilAttach->sendInitialUpdate();
    addAndMakeVisible (ceilButton);
    safeButton.setTooltip ("SAFE: holds the plugin's final output at the -0.1 dB ceiling, after MIX, the clip band and OUTPUT. "
                           "It follows the CEILING switch: HARD pins the peaks, SMOOTH turns them down with the clean 1 ms limiter. "
                           "Use it when part of the signal skips the clipper (clip band, or MIX below 100%) or OUTPUT is up.");
    addAndMakeVisible (safeButton);
    hqAttach   = std::make_unique<ButtonAttach> (p.apvts, "hq",   hqButton);
    safeAttach = std::make_unique<ButtonAttach> (p.apvts, "safe", safeButton);

    // DELTA and DITHER (in the clip band bar)
    deltaButton.setTooltip ("DELTA: hear only what the clipping takes away (at the level it leaves the plugin). "
                            "Handy to check that SLAY's crunch or MASK's distortion stays where you want it.");
    addAndMakeVisible (deltaButton);
    deltaAttach = std::make_unique<ButtonAttach> (p.apvts, "delta", deltaButton);
    ditherBox.addItemList ({ "DITHER OFF", "DITHER 24-BIT", "DITHER 16-BIT", "16-BIT SHAPED" }, 1);
    ditherBox.setTooltip ("DITHER: only when PEAKSLAYER is the last plugin before a fixed-point export. 24-BIT / 16-BIT: "
                          "plain (TPDF) dither at that depth. 16-BIT SHAPED: its noise pushed up into the highs, where it's "
                          "hardest to hear. Leave it OFF otherwise. Presets don't change it.");
    ditherBox.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (ditherBox);
    ditherAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "dither", ditherBox);

    // ---- filter bar: one slider with two handles, HPF on the left and LPF on the right
    filterSlider.setSliderStyle (juce::Slider::TwoValueHorizontal);
    filterSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    filterSlider.setRange ((double) PeakSlayerProcessor::kFilterMin, (double) PeakSlayerProcessor::kFilterMax, 1.0);
    filterSlider.setSkewFactorFromMidPoint (1000.0);
    filterSlider.setMinAndMaxValues ((double) PeakSlayerProcessor::kFilterMin, (double) PeakSlayerProcessor::kFilterMax,
                                     juce::dontSendNotification);
    filterSlider.setTooltip ("CLIP BAND. LONG LOWS: the left handle (HPF) says where the lows end. The lows aren't clipped "
                             "square: a smooth look-ahead gain turns the sound down by as much as they go over, and the clip takes "
                             "what the tops still put over. The right handle has no part here. SPLIT: only the frequencies "
                             "between the two handles are clipped; everything outside passes unclipped and can go over the "
                             "ceiling (lower OUTPUT or turn on SAFE).");
    addAndMakeVisible (filterSlider);

    hpfAttach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("hpf"), [this] (float v)
    {
        filterSlider.setMinValue ((double) v, juce::dontSendNotification);
        updateFilterLabels();
    });
    lpfAttach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("lpf"), [this] (float v)
    {
        filterSlider.setMaxValue ((double) v, juce::dontSendNotification);
        updateFilterLabels();
    });
    filterSlider.onDragStart = [this] { hpfAttach->beginGesture(); lpfAttach->beginGesture(); };
    filterSlider.onDragEnd   = [this] { hpfAttach->endGesture();   lpfAttach->endGesture(); };
    filterSlider.onValueChange = [this]
    {
        hpfAttach->setValueAsPartOfGesture ((float) filterSlider.getMinValue());
        lpfAttach->setValueAsPartOfGesture ((float) filterSlider.getMaxValue());
        updateFilterLabels();
    };
    for (auto* l : { &hpLabel, &lpLabel, &bandLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
        l->setColour (juce::Label::textColourId, Palette::text);
        addAndMakeVisible (*l);
    }
    bandLabel.setText ("CLIP BAND", juce::dontSendNotification);
    // the clip band's way: a click switches it
    lowsButton.setTooltip ("LONG LOWS (the default): short tops, long lows. Under the HPF nothing is split off: a smooth look-ahead gain "
                           "(2 ms ahead, 40 ms to let go) turns the sound down by as much as the lows alone would go over the ceiling, "
                           "so a bass wave is lowered, not squared; the clip then takes what the tops still put over. The clip lands "
                           "on the sound's real peaks, and nothing is filtered, so nothing turns the phase. 2 ms of latency. "
                           "SPLIT (before 1.3): only the band between HPF and LPF is clipped; the rest passes unclipped. Its filters "
                           "turn the band against the rest, so the peaks can come out higher than they went in.");
    lowsButton.onClick = [this] { if (lowsAttach) lowsAttach->setValueAsCompleteGesture (processor.apvts.getRawParameterValue ("lows")->load() > 0.5f ? 0.0f : 1.0f); };
    lowsAttach = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("lows"), [this] (float v)
    {
        lowsButton.setButtonText (v > 0.5f ? "LONG LOWS" : "SPLIT");
        lowsButton.setToggleState (v > 0.5f, juce::dontSendNotification);
        updateFilterLabels();
    });
    lowsAttach->sendInitialUpdate();
    lowsButton.setColour (juce::TextButton::buttonOnColourId, partsButton.findColour (juce::TextButton::buttonColourId));   // dark, as PARTS
    lowsButton.setColour (juce::TextButton::textColourOnId, juce::Colour (0xffff5a60));                                     // the way lit in red
    lowsButton.setColour (juce::TextButton::textColourOffId, Palette::text);
    addAndMakeVisible (lowsButton);
    bandLabel.setVisible (false);

    // ---- SECTIONS
    secLabel.setText ("SECTIONS", juce::dontSendNotification);
    secLabel.setJustificationType (juce::Justification::centredRight);
    secLabel.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    secLabel.setColour (juce::Label::textColourId, Palette::text);
    addAndMakeVisible (secLabel);
    const char* secTip = "SECTIONS: the song's parts, exactly where you set them. Click PARTS: each part has a start (bars or time, or SET at the DAW's cursor), "
                         "a GAIN added to the push (INPUT + CLIP; -24..+24 dB, never under the input level), a FADE in, and its own CLIP / clip band if you want.";
    secSlider.setTooltip (secTip); secLabel.setTooltip (secTip);
    secAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "sections", secSlider);
    secSlider.setDoubleClickReturnValue (true, 0.0);
    secSlider.onValueChange = [this] { updateSections(); };
    addAndMakeVisible (secSlider);
    secReadout.setJustificationType (juce::Justification::centredLeft);
    secReadout.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    secReadout.setTooltip ("SECTIONS: click to CALIBRATE, then play the loudest part until DONE. After that: how much it eases the push here (FULL in the loud parts). Click again to calibrate again.");
    secReadout.onClick = [this] { openParts(); };
    addAndMakeVisible (secReadout);
    // SECTIONS - MANUAL: the song's parts, typed or set at the DAW's cursor
    partsButton.setTooltip ("PARTS: set the song's parts yourself (MANUAL) - where each starts (bars or time, or SET at the DAW's cursor), its push and its CLIP / clip band. The most exact SECTIONS.");
    partsButton.onClick = [this] { openParts(); };
    addAndMakeVisible (partsButton);
    secSlider.setVisible (false);                       // (SECTIONS is the song's parts now: no amount)
    secReadout.setTooltip ("SECTIONS: the part that plays and its gain. Click (or PARTS) to set the parts.");
    if (processor.partsOpen) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PeakSlayerUI> (this)] { if (sp) sp->openParts(); });   // (it was open when the window closed)
   #if PS_TEST_HOOKS
    if (std::getenv ("PS_SHOW_PARTS")) openParts();
   #endif
    updateSections();
    lpfAttach->sendInitialUpdate();
    hpfAttach->sendInitialUpdate();

    // ---- preset bar
    presetBox.setTextWhenNothingSelected ("Default");
    presetBox.setJustificationType (juce::Justification::centredLeft);
    presetBox.onChange = [this]
    {
        const auto name = presetBox.getText();
        if (name.isNotEmpty() && name != processor.presets.getCurrentName())
            processor.presets.load (name);
        deleteButton.setEnabled (! PresetManager::isFactory (presetBox.getText()));
    };
    addAndMakeVisible (presetBox);

    prevButton.onClick   = [this] { stepPreset (-1); };
    nextButton.onClick   = [this] { stepPreset (+1); };
    saveButton.onClick   = [this] { showSaveDialog(); };
    deleteButton.onClick = [this] { showDeleteDialog(); };
    for (auto* b : { &prevButton, &nextButton, &saveButton, &deleteButton })
        addAndMakeVisible (*b);

    refreshPresetList();
    updateHeat();
    updateMode();

    // ---- HELP: the hover descriptions on or off (remembered)
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "PEAKSLAYER"; o.folderName = "PeakSlayer"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile> (o);
    }
    helpButton.setClickingTogglesState (true);
    helpButton.onClick = [this] { setHelp (helpButton.getToggleState()); };
    addAndMakeVisible (helpButton);
    setHelp (settings->getBoolValue ("showHelp", false));

    setSize (1000, 660);
    startTimerHz (60);
}

void PeakSlayerUI::setHelp (bool on)
{
    helpButton.setToggleState (on, juce::dontSendNotification);
    tooltipWindow = on ? std::make_unique<juce::TooltipWindow> (this, 500) : nullptr;
    if (tooltipWindow != nullptr) tooltipWindow->setLookAndFeel (&lnf);
    helpButton.setTooltip ("Help is on: hover over any control to see what it does. Click to turn the pop-ups off.");
    if (settings != nullptr) { settings->setValue ("showHelp", on); settings->saveIfNeeded(); }
}

void PeakSlayerUI::setupFader (Knob& k, const char* id, const juce::String& name, const juce::String& tip)
{
    k.slider.setSliderStyle (juce::Slider::LinearVertical);
    k.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k.slider.getProperties().set ("fader", true);
    k.slider.setTooltip (tip);
    k.slider.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (k.slider);
    k.attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, k.slider);
    k.slider.setDoubleClickReturnValue (true, 0.0);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
    k.label.setColour (juce::Label::textColourId, Palette::text);
    addAndMakeVisible (k.label);
}

PeakSlayerUI::~PeakSlayerUI()
{
    stopTimer();
    dialog.reset();
    setLookAndFeel (nullptr);
}

// The whole UI heats up from steel to red as the clip line goes down
void PeakSlayerUI::updateHeat()
{
    lnf.heat = std::pow (processor.apvts.getRawParameterValue ("clip")->load(), 1.6f);
    repaint();
}

// which knobs show: SHAPE always; SLAY its four, MASK HIDE; CLEAN / DRUMS a hint in their place
void PeakSlayerUI::updateMode()
{
    const int m = (int) processor.apvts.getRawParameterValue ("mode")->load();
    for (int i = 0; i < PeakSlayerProcessor::kModes; ++i) modeButtons[(size_t) i].setToggleState (i == m, juce::dontSendNotification);
    modeInfo.setText (modeShort[juce::jlimit (0, (int) PeakSlayerProcessor::kModes - 1, m)], juce::dontSendNotification);
    const bool erode = PeakSlayerProcessor::eroded (m), mask = PeakSlayerProcessor::masked (m);
    for (auto* k : { &depthKnob, &tiltKnob, &edgeKnob, &stereoKnob }) { k->slider.setVisible (erode); k->label.setVisible (erode); }
    for (auto* k : { &hideKnob, &mtiltKnob }) { k->slider.setVisible (mask); k->label.setVisible (mask); }
    clipKnob.slider.setVisible (! erode && ! mask); clipKnob.label.setVisible (! erode && ! mask);
    modeHint.setVisible (! erode && ! mask);
    // MASK has no curve of their own to shape (the masking does the work): SHAPE is dimmed there
    shapeKnob.slider.setEnabled (! mask); shapeKnob.slider.setAlpha (mask ? 0.35f : 1.0f); shapeKnob.label.setAlpha (mask ? 0.35f : 1.0f);
    modeHint.setText (m == PeakSlayerProcessor::Clean
                          ? "CLEAN: tight knee, anti-aliased. HQ: 8x linear phase.\nCLIP moves the lines (automate it). Alt-drag a line to split top and bottom."
                          : "DRUMS: the original PEAKSLAYER curve.\nCLIP moves the lines (automate it). Alt-drag a line to split them.",
                      juce::dontSendNotification);
    shownMode = m;
    resized();
    repaint();
}

// The filter labels show the cutoff, or just the filter's name when it is off.
void PeakSlayerUI::updateFilterLabels()
{
    auto hz = [] (double f)
    {
        return f < 1000.0 ? juce::String (juce::roundToInt (f)) + "Hz"
                          : juce::String (f / 1000.0, 1) + "kHz";
    };

    const double hp = filterSlider.getMinValue(), lp = filterSlider.getMaxValue();
    const bool hpOn = hp > (double) PeakSlayerProcessor::kFilterMin + 0.5;
    const bool lpOn = lp < (double) PeakSlayerProcessor::kFilterMax - 0.5;

    const bool longLows = processor.apvts.getRawParameterValue ("lows")->load() > 0.5f;
    hpLabel.setText (hpOn ? hz (hp) : juce::String ("HPF"), juce::dontSendNotification);
    lpLabel.setText (longLows ? juce::String ("ALL") : (lpOn ? hz (lp) : juce::String ("LPF")), juce::dontSendNotification);   // (LONG LOWS: the tops are all clipped)
    hpLabel.setColour (juce::Label::textColourId, hpOn ? Palette::white : Palette::text);
    lpLabel.setColour (juce::Label::textColourId, (lpOn && ! longLows) ? Palette::white : Palette::text);
}

//==============================================================================
// Presets

void PeakSlayerUI::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);

    int id = 1;
    for (const auto& n : PresetManager::getFactoryNames())
        presetBox.addItem (n, id++);

    const auto user = PresetManager::getUserNames();
    if (! user.isEmpty())
    {
        presetBox.addSeparator();
        for (const auto& n : user)
            presetBox.addItem (n, id++);
    }

    const auto current = processor.presets.getCurrentName();
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == current)
            presetBox.setSelectedItemIndex (i, juce::dontSendNotification);

    deleteButton.setEnabled (! PresetManager::isFactory (current));
}

void PeakSlayerUI::stepPreset (int delta)
{
    const int n = presetBox.getNumItems();
    if (n == 0)
        return;

    const int current = presetBox.getSelectedItemIndex();
    const int next = current < 0 ? 0 : (current + delta + n) % n;
    presetBox.setSelectedItemIndex (next, juce::sendNotificationSync);
}

void PeakSlayerUI::showSaveDialog()
{
    const auto current = processor.presets.getCurrentName();

    dialog = std::make_unique<juce::AlertWindow> ("Save preset", "Name for this preset:",
                                                  juce::MessageBoxIconType::NoIcon, this);
    dialog->setLookAndFeel (&lnf);
    dialog->addTextEditor ("name", PresetManager::isFactory (current) ? juce::String ("My Preset") : current);
    dialog->addButton ("Save",   1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result)
    {
        if (dialog == nullptr)
            return;

        const auto name = dialog->getTextEditorContents ("name");
        dialog->setVisible (false);

        if (result == 1 && processor.presets.save (name).isNotEmpty())
            refreshPresetList();
    }), false);

    // put the cursor in the name field, with the suggestion selected so typing replaces it
    if (auto* ed = dialog->getTextEditor ("name"))
    {
        ed->grabKeyboardFocus();
        ed->selectAll();
    }
}

void PeakSlayerUI::showDeleteDialog()
{
    const auto name = presetBox.getText();
    if (name.isEmpty() || PresetManager::isFactory (name))
        return;

    dialog = std::make_unique<juce::AlertWindow> ("Delete preset", "Delete \"" + name + "\"?",
                                                  juce::MessageBoxIconType::NoIcon, this);
    dialog->setLookAndFeel (&lnf);
    dialog->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, name] (int result)
    {
        if (dialog == nullptr)
            return;

        dialog->setVisible (false);

        if (result == 1 && processor.presets.remove (name))
            refreshPresetList();
    }), false);
}

//==============================================================================

void PeakSlayerUI::PeakDisplay::update (float newDb) noexcept
{
    db = juce::jmax (newDb, db - 0.5f, -100.0f);

    if (newDb >= holdDb)         { holdDb = newDb; holdFrames = 90; }
    else if (--holdFrames <= 0)  { holdDb = juce::jmax (newDb, holdDb - 0.5f, -100.0f); }
}

void PeakSlayerUI::openParts()
{
    nd::PartsLook lk { juce::Colour (0xff0c0c0f), Palette::panel, Palette::edge, Palette::white, Palette::text, Palette::red, Palette::white, juce::Colour (0xffffb020),
                       [] (float s) { return juce::Font (juce::FontOptions (s, juce::Font::bold)); }, [] (float s) { return juce::Font (juce::FontOptions (s)); } };
    std::array<nd::PartSetting, 3> sets { nd::PartSetting { "clip", "CLIP", 0.0f, 1.0f, 11.0f, 1, "" },
                                          nd::PartSetting { "hpf", "BAND LOW", PeakSlayerProcessor::kFilterMin, PeakSlayerProcessor::kFilterMax, 1.0f, 0, "Hz" },
                                          nd::PartSetting { "lpf", "BAND HIGH", PeakSlayerProcessor::kFilterMin, PeakSlayerProcessor::kFilterMax, 1.0f, 0, "Hz" } };
    if (partsPanel != nullptr) { partsPanel->toFront (true); return; }
    partsPanel = std::make_unique<nd::PartsPanel> (processor.partsModel, processor.parts, sets, lk);
    processor.partsOpen = true;
    partsPanel->onClose = [self = juce::Component::SafePointer<PeakSlayerUI> (this)] { if (self) self->processor.partsOpen = false; juce::MessageManager::callAsync ([sp = self] { if (sp) sp->partsPanel.reset(); }); };
    addAndMakeVisible (*partsPanel); partsPanel->setBounds (getLocalBounds()); partsPanel->toFront (true);
}

void PeakSlayerUI::updateSections()
{   // the part that plays, and its gain (as applied); click: the PARTS panel
    const auto& ps = processor.partsModel.parts; const int cur = processor.parts.current.load();
    juce::String t; juce::Colour c = Palette::text;
    if (ps.empty()) t = "OFF";
    else
    {
        const float pd = processor.partGainNowDb.load();
        const juce::String name = cur >= 0 && cur < (int) ps.size() ? (ps[(size_t) cur].name.isNotEmpty() ? ps[(size_t) cur].name : "PART " + juce::String (cur + 1)) : juce::String ("-");
        t = name.substring (0, 9) + " " + (std::abs (pd) > 0.05f ? (pd > 0 ? "+" : "") + juce::String (pd, 1) : juce::String ("0.0"));
        c = Palette::white;
    }
    secReadout.setText (t, juce::dontSendNotification);
    secReadout.setColour (juce::Label::textColourId, c);
}

void PeakSlayerUI::timerCallback()
{
    updateSections();
    auto& m = processor.meter;

    inPeak.update  (juce::Decibels::gainToDecibels (processor.inputPeak.exchange (0.0f), -100.0f));
    outPeak.update (juce::Decibels::gainToDecibels (m.peak.exchange (0.0f), -100.0f));

    // RMS and LUFS come from the audio thread; let RMS fall when audio stops
    const auto blocks = m.blocks.load (std::memory_order_relaxed);
    idleFrames = (blocks == lastBlocks) ? idleFrames + 1 : 0;
    lastBlocks = blocks;

    rmsDb = idleFrames > 20 ? juce::jmax (-100.0f, rmsDb - 1.0f) : m.rmsDb.load();
    lufs  = m.lufsShort.load();

    // keep the preset box and the mode in step with the plugin state (e.g. after the host restores a project)
    if (++frameCount % 20 == 0 && ! presetBox.isPopupActive())
    {
        const auto current = processor.presets.getCurrentName();
        if (presetBox.getText() != current)
            refreshPresetList();
    }
    if ((int) processor.apvts.getRawParameterValue ("mode")->load() != shownMode) updateMode();

    display.analyse();
    display.repaint();
    repaint (meterArea.expanded (4.0f).toNearestInt());
}

void PeakSlayerUI::resized()
{
    const int W = getWidth();

    // top bar: logo, presets, SAFE / HQ / OS, help
    logoArea = juce::Rectangle<float> (14.0f, 4.0f, 220.0f, 66.0f);
    const int by = 22, bh = 30;
    prevButton.setBounds   (244, by, 28,  bh);
    presetBox.setBounds    (276, by, 186, bh);
    nextButton.setBounds   (466, by, 28,  bh);
    saveButton.setBounds   (500, by, 56,  bh);
    deleteButton.setBounds (560, by, 68,  bh);
    safeButton.setBounds   (W - 314, by, 84, bh);
    hqButton.setBounds     (W - 222, by, 80, bh);
    osBox.setBounds        (W - 136, by, 78, bh);
    helpButton.setBounds   (W - 50,  by, 30, bh);

    // mode row
    modeArea = juce::Rectangle<float> (20.0f, 78.0f, (float) W - 40.0f, 34.0f);
    for (int i = 0; i < PeakSlayerProcessor::kModes; ++i) modeButtons[(size_t) i].setBounds (20 + i * 84, 80, 84, 30);
    modeInfo.setBounds (20 + PeakSlayerProcessor::kModes * 84 + 16, 80, W - 56 - PeakSlayerProcessor::kModes * 84, 30);

    // the display and the meters
    display.setBounds (20, 120, W - 166, 330);
    ceilButton.setBounds (28, 124, 172, 20);
    meterArea = juce::Rectangle<float> ((float) W - 138.0f, 120.0f, 118.0f, 330.0f);

    // the knob row: IN shaper | INPUT | SHAPE | the mode's own | MIX | OUTPUT | OUT shaper
    knobArea = juce::Rectangle<float> (20.0f, 460.0f, (float) W - 40.0f, 140.0f);
    const int ky = 484, kw = 96, kh = 108;
    auto place = [&] (Knob& k, int x) { k.label.setBounds (x, ky - 18, kw, 16); k.slider.setBounds (x, ky, kw, kh); };
    auto fader = [&] (Knob& k, int x) { k.label.setBounds (x - 4, ky - 18, 34, 16); k.slider.setBounds (x, ky, 26, kh - 12); };
    fader (inTran, 32); fader (inSust, 62);
    place (inKnob, 94);
    place (shapeKnob, 198); shapeKnob.slider.setBounds (192, ky, 116, kh);
    const int mx = 322, mw = W - 330 - mx;    // the middle area, between SHAPE and MIX
    {
        std::vector<Knob*> shown;
        for (auto* k : { &clipKnob, &hideKnob, &mtiltKnob, &depthKnob, &tiltKnob, &edgeKnob, &stereoKnob }) if (k->slider.isVisible()) shown.push_back (k);
        const int n = (int) shown.size();
        const bool hint = modeHint.isVisible();
        const int areaW = hint ? kw + 10 : mw;
        const int step = n > 0 ? areaW / n : areaW;
        for (int i = 0; i < n; ++i)
        {
            auto* k = shown[(size_t) i];
            const int w = juce::jmin (kw, step);
            const int x = mx + i * step + (step - w) / 2;
            k->label.setBounds (x, ky - 18, w, 16); k->slider.setBounds (x, ky, w, kh);
        }
        modeHint.setBounds (hint ? mx + areaW + 4 : mx, ky + 20, hint ? mw - areaW - 4 : mw, 60);
    }
    place (mixKnob, W - 318);
    place (outKnob, W - 214);
    fader (outTran, W - 106); fader (outSust, W - 76);

    // clip band bar
    filterArea = juce::Rectangle<float> (20.0f, 610.0f, (float) W - 40.0f, 38.0f);
    const int fy = (int) filterArea.getY();
    bandLabel.setBounds    (26, fy + 10, 80, 18);
    lowsButton.setBounds   (24, fy + 8, 82, 22);
    hpLabel.setBounds      (108, fy + 10, 60, 18);
    lpLabel.setBounds      (414, fy + 10, 40, 18);
    partsButton.setBounds  (452, fy + 8, 50, 22);
    secLabel.setBounds     (502, fy + 10, 64, 18);
    secSlider.setBounds    (568, fy + 9, 0, 0);
    secReadout.setBounds   (568, fy + 10, 168, 18);   // (the part's name and gain)
    filterSlider.setBounds (170, fy + 3, 242, 32);
    if (partsPanel != nullptr) partsPanel->setBounds (getLocalBounds());
    deltaButton.setBounds  (W - 262, fy + 6, 76, 26);
    ditherBox.setBounds    (W - 178, fy + 6, 152, 26);
}

void PeakSlayerUI::paint (juce::Graphics& g)
{
    using namespace juce;

    const float heat = lnf.heat;
    const Colour accent = lnf.accent();
    const Colour edge = Palette::edge.interpolatedWith (Colour (0xff9a1119), heat);

    // ---- background: black steel that turns blood red with heat
    g.setGradientFill (ColourGradient (Colour (0xff18181c).interpolatedWith (Colour (0xff43060b), heat), 0.0f, 0.0f,
                                       Palette::bg.interpolatedWith (Colour (0xff170203), heat), 0.0f, (float) getHeight(), false));
    g.fillAll();

    // glow behind the display
    {
        const auto dc = display.getBounds().toFloat().getCentre();
        g.setGradientFill (ColourGradient (Palette::red.withAlpha (0.35f * heat), dc.x, dc.y,
                                           Palette::red.withAlpha (0.0f), dc.x, dc.y + 420.0f, true));
        g.fillRect (getLocalBounds());
    }

    // ---- logo
    if (logo.isValid())
    {
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (logo, logoArea, RectanglePlacement::centred);
    }

    // ---- display frame (glows with heat)
    const auto da = display.getBounds().toFloat();
    g.setColour (accent.withAlpha (0.10f + 0.25f * heat));
    g.drawRoundedRectangle (da.expanded (1.5f), 9.5f, 3.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (da, 8.0f, 1.2f);

    // ---- knob panel and filter bar
    for (auto a : { knobArea, filterArea })
    {
        g.setColour (Colour (0xff0c0c0f).withAlpha (0.78f));
        g.fillRoundedRectangle (a, 10.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (a, 10.0f, 1.2f);
    }
    // a divider around the mode's own knobs
    g.setColour (edge.withAlpha (0.6f));
    for (int x : { 88, 314, getWidth() - 326, getWidth() - 112 })
        g.drawVerticalLine (x, knobArea.getY() + 14.0f, knobArea.getBottom() - 14.0f);
    // the transient shapers' tags, under their faders
    g.setFont (Font (FontOptions (9.0f, Font::bold))); g.setColour (Palette::text.withAlpha (0.8f));
    g.drawText ("IN SHAPE", Rectangle<float> (26.0f, knobArea.getBottom() - 18.0f, 60.0f, 12.0f), Justification::centred, false);
    g.drawText ("OUT SHAPE", Rectangle<float> ((float) getWidth() - 112.0f, knobArea.getBottom() - 18.0f, 64.0f, 12.0f), Justification::centred, false);
    drawMeters (g, edge, heat);
}

//==============================================================================
// Meters: IN and OUT (peak dBFS, with hold lines), then the output's RMS (300 ms)
// and LUFS (short-term, 3 s)

void PeakSlayerUI::drawMeters (juce::Graphics& g, juce::Colour edge, float heat)
{
    using namespace juce;

    g.setColour (Palette::panel.interpolatedWith (Colour (0xff1a0507), heat));
    g.fillRoundedRectangle (meterArea, 8.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (meterArea, 8.0f, 1.2f);

    const float top    = meterArea.getY() + 26.0f;
    const float bottom = meterArea.getBottom() - 26.0f;
    auto yOfDb = [&] (float db)
    {
        return jmap (jlimit (kMeterMinDb, 0.0f, db), kMeterMinDb, 0.0f, bottom, top);
    };

    // scale
    g.setFont (Font (FontOptions (9.5f)));
    for (int db : { 0, -6, -12, -24, -36, -48 })
    {
        const float y = yOfDb ((float) db);
        g.setColour (Palette::text);
        g.drawText (String (db), Rectangle<float> (meterArea.getX() + 2.0f, y - 6.0f, 22.0f, 12.0f),
                    Justification::centredRight, false);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) y, meterArea.getX() + 28.0f, meterArea.getRight() - 6.0f);
    }

    struct Bar { const char* name; float value; const PeakDisplay* peak; };
    const Bar bars[] = { { "IN",   inPeak.db,  &inPeak },
                         { "OUT",  outPeak.db, &outPeak },
                         { "RMS",  rmsDb,      nullptr },
                         { "LU",   lufs,       nullptr } };

    const float barW = 18.0f, gap = 3.0f;
    float x = meterArea.getX() + 27.0f;

    for (const auto& b : bars)
    {
        const Rectangle<float> track (x, top, barW, bottom - top);

        g.setFont (Font (FontOptions (8.5f, Font::bold)));
        g.setColour (Palette::text);
        g.drawText (b.name, Rectangle<float> (x - 4.0f, meterArea.getY() + 7.0f, barW + 8.0f, 12.0f),
                    Justification::centred, false);

        g.setColour (Colour (0xff09090b));
        g.fillRoundedRectangle (track, 3.0f);

        if (b.value > kMeterMinDb)
        {
            // steel below about -14, turning red towards 0
            g.setGradientFill (ColourGradient (Palette::red, 0.0f, yOfDb (-1.0f),
                                               Palette::steel, 0.0f, yOfDb (-14.0f), false));
            g.fillRoundedRectangle (track.withTop (yOfDb (b.value)), 3.0f);
        }

        if (b.peak != nullptr && b.peak->holdDb > kMeterMinDb)
        {
            g.setColour (b.peak->holdDb >= PeakSlayerProcessor::kCeilingDb - 0.05f ? Palette::red : Palette::white);
            g.fillRect (Rectangle<float> (x, yOfDb (b.peak->holdDb) - 1.0f, barW, 2.0f));
        }

        g.setFont (Font (FontOptions (8.5f, Font::bold)));
        g.setColour (Palette::white);
        g.drawText (dbText (b.peak != nullptr ? b.peak->holdDb : b.value),
                    Rectangle<float> (x - 5.0f, bottom + 6.0f, barW + 10.0f, 14.0f), Justification::centred, false);

        x += barW + gap + (b.peak == &outPeak ? 4.0f : 0.0f);
    }
}

