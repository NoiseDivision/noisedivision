#pragma once
// SAUCE ALIGN: lines this track's low end up with an anchor (a HERO, normally the kick), so the two add up instead of
// cancelling, before SAUCE makes room.
//
//  * What is compared: both tracks' low end (under 300 Hz), brought down to about 3 kHz. Per low band, the phase
//    between them is measured (a cross-spectrum, summed while both are sounding), together with how alike they are.
//  * Where the anchor comes from:
//      SIDECHAIN: the track's external sidechain input, when something is routed there. Sample-exact.
//      LINK:      no routing. Every HERO publishes its low end on the align board, stamped with the song position;
//                 this track reads the anchor's low end at the same positions. That relies on the host giving every
//                 instance the same position for the same moment, so it only runs while the host is playing.
//  * The correction: polarity (flip or not) and one first-order all-pass (a phase rotator, as on an alignment tool),
//    chosen as the pair that makes the low end of anchor + track largest over all the bands at once. It does not
//    change the level of any frequency and adds no latency. It learns over a few hits, locks, and stays.
#include "SauceDSP.h"

namespace sauce
{
struct AlignBoard
{
    static constexpr int kRing = 2048, kMask = kRing - 1;
    struct Low
    {
        std::array<std::atomic<float>, kRing> v;
        std::atomic<juce::int64> tick { -1 };                 // the newest tick written (tick = song position / step)
        std::atomic<juce::uint32> stamp { 0 };
        Low() { for (auto& x : v) x.store (0.0f); }
    };
    std::array<Low, LinkBoard::kSlots> low;
    static AlignBoard& get() { static AlignBoard b; return b; }
};

struct Aligner
{
    static constexpr int kOrder = 9, kN = 1 << kOrder, kHop = 128, kBands = 10, kCand = 40;
    enum State { stateOff = 0, noAnchor = 1, waiting = 2, learning = 3, locked = 4, lockedNoChange = 5 };
    // for the UI
    std::atomic<int> state { stateOff }, anchorSlot { -1 }, usingSidechain { 0 }, flipped { 0 }, progress { 0 };
    std::atomic<float> matchDb { 0 }, cornerHz { 0 }, degAt80 { 0 }, coherence { 0 };
    std::atomic<int> relearn { 0 };
    // what was learned, so the project can keep it (-3: nothing yet, -2: locked with no change, -1: a plain flip, 0..: an all-pass corner)
    std::atomic<int> lockedCand { -3 }, lockedFlip { 0 }, pendingCand { -3 }, pendingFlip { 0 };
    void restore (int cand, bool flip) { pendingFlip.store (flip ? 1 : 0); pendingCand.store (juce::jlimit (-3, kCand - 1, cand)); }

    void prepare (double sampleRate)
    {
        fs = sampleRate; step = std::max (1, (int) std::lround (fs / 3000.0)); fsd = fs / step;
        fft = std::make_unique<juce::dsp::FFT> (kOrder); win.resize ((size_t) kN);
        for (int i = 0; i < kN; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) kN);
        buf.assign ((size_t) (2 * kN), 0.0f); bufR.assign ((size_t) (2 * kN), 0.0f);
        // the low bands: 10 of them, 25 to 300 Hz, evenly spaced in pitch
        for (int k = 0; k <= kN / 2; ++k)
        {
            const double f = k * fsd / kN; binBand[(size_t) k] = -1;
            if (f >= 25.0 && f < 300.0) binBand[(size_t) k] = juce::jlimit (0, kBands - 1, (int) (std::log2 (f / 25.0) / std::log2 (300.0 / 25.0) * kBands));
        }
        for (int b = 0; b < kBands; ++b) bandHz[(size_t) b] = 25.0 * std::pow (300.0 / 25.0, (b + 0.5) / kBands);
        for (int c = 0; c < kCand; ++c) candHz[(size_t) c] = 12.0 * std::pow (6000.0 / 12.0, (double) c / (kCand - 1));
        setLow (lpSelf); setLow (lpSc);
        reset();
    }
    void reset()
    {
        for (auto* f : { &lpSelf, &lpSc }) for (auto& q : *f) q.reset();
        ringSelf.fill (0.0f); ringSc.fill (0.0f); tick = 0; frameCount = 0; sinceJump = 0; clock = 0; scQuiet = 1 << 30; scHeard = false;
        cur = Rot(); prev = Rot(); fade = 1; clearLearning(); wasOn = false;
        state.store (stateOff); matchDb.store (0); cornerHz.store (0); degAt80.store (0); flipped.store (0); progress.store (0);
    }

    // in place, before the rest of SAUCE. `songPos`: the song position of the first sample, or -1 when the host is not playing.
    void process (float* L, float* R, const float* scL, const float* scR, int n, const Settings& s, bool on, int slot, juce::int64 songPos)
    {
        const bool hero = s.role == hero_();
        const bool follower = on && s.power && (s.role == body || s.role == base);
        if (relearn.exchange (0)) { clearLearning(); setTarget (Rot()); }
        if (! follower && ! hero && ! wasOn && fade >= 1) { state.store (stateOff); return; }        // nothing to do: the audio is not touched
        if (! follower && wasOn) { setTarget (Rot()); clearLearning(); }
        if (follower && pendingCand.load() != -3)
        {   // a correction saved with the project: use it at once, so a bounce is the same from its first sample
            const int pc = pendingCand.exchange (-3); const bool pf = pendingFlip.load() != 0;
            clearLearning(); isLocked = true; bestCand = pc; bestFlip = pf; lockedCand.store (pc); lockedFlip.store (pf ? 1 : 0);
            cur = pc == -2 ? Rot() : make (pc, pf); prev = cur; fade = 1;
            state.store (pc == -2 ? lockedNoChange : locked); flipped.store (cur.on && cur.pol < 0 ? 1 : 0); degAt80.store (phaseAt (80.0));
        }
        wasOn = follower;
        if (! follower) state.store (stateOff);

        // the song clock: ticks are counted from the song position, so every instance's low end sits on the same grid
        const bool playing = songPos >= 0;
        if (playing && songPos != clock) { for (auto* f : { &lpSelf, &lpSc }) for (auto& q : *f) q.reset(); clock = songPos; sinceJump = 0; }   // the playhead jumped (or playback started)
        juce::int64 pos = clock;                                // (stopped, the clock just runs on: the sidechain can still be used)
        auto& mine = AlignBoard::get().low[(size_t) juce::jlimit (0, LinkBoard::kSlots - 1, slot)];
        const float fadeStep = 1.0f / (float) (0.04 * fs);
        float scPeak = 0;

        for (int i = 0; i < n; ++i, ++pos)
        {
            const float l = L[i], r = R ? R[i] : l, m = 0.5f * (l + r);
            const float sc = scL ? 0.5f * (scL[i] + (scR ? scR[i] : scL[i])) : 0.0f; scPeak = std::max (scPeak, std::abs (sc));
            const float lowS = lpSelf[1].process (lpSelf[0].process (m)), lowR = lpSc[1].process (lpSc[0].process (sc));
            if (pos % step == 0)
            {
                tick = pos / step; const int at = (int) (tick & AlignBoard::kMask);
                ringSelf[(size_t) at] = lowS; ringSc[(size_t) at] = lowR;
                if (hero && slot >= 0 && playing) { mine.v[(size_t) at].store (lowS, std::memory_order_relaxed); mine.tick.store (tick, std::memory_order_release); }
                sinceJump = std::min (sinceJump + 1, 1 << 28);
                if (follower && ++frameCount >= kHop) { frameCount = 0; if (sinceJump >= kN || ! playing) measure (s, slot, playing); }      // (after a jump or a loop: wait for a full window of the new place)
            }
            if (fade < 1 || cur.on)
            {   // the correction (and a short fade whenever it changes)
                float yl = cur.run (0, l), yr = R ? cur.run (1, r) : yl;
                if (fade < 1) { const float pl = prev.run (0, l), pr = R ? prev.run (1, r) : pl; yl = pl + fade * (yl - pl); yr = pr + fade * (yr - pr); fade = std::min (1.0f, fade + fadeStep); }
                L[i] = yl; if (R) R[i] = yr;
            }
        }
        clock = pos;
        if (hero && slot >= 0 && playing) mine.stamp.store (juce::Time::getMillisecondCounter());
        if (scPeak > 1e-5f) { scHeard = true; scQuiet = 0; } else if ((scQuiet = std::min (scQuiet, 1 << 28) + n) > (int) (0.5 * fs)) scHeard = false;
    }

    // what the correction does to a frequency (for the display and the tests): degrees
    float phaseAt (double f) const { return cur.on ? (float) juce::radiansToDegrees (wrap (cur.phase (f, fs))) : 0.0f; }

private:
    static int hero_() { return hero; }
    struct Rot
    {
        bool on = false; float a = 0, pol = 1; float x1[2] = {}, y1[2] = {};
        inline float run (int c, float x) { if (! on) return x; const float y = a * x + x1[c] - a * y1[c]; x1[c] = x; y1[c] = y; return y * pol; }
        double phase (double f, double fs) const
        {   // H = (a + z^-1) / (1 + a z^-1), times the polarity
            const std::complex<double> z1 = std::polar (1.0, -2 * juce::MathConstants<double>::pi * f / fs);
            return std::arg (((double) a + z1) / (1.0 + (double) a * z1) * (double) pol);
        }
    };
    static double wrap (double p) { while (p > juce::MathConstants<double>::pi) p -= 2 * juce::MathConstants<double>::pi; while (p < -juce::MathConstants<double>::pi) p += 2 * juce::MathConstants<double>::pi; return p; }
    Rot make (int cand, bool flip) const
    {
        Rot r; if (cand < 0) { r.on = flip; r.a = 0; r.pol = flip ? -1.0f : 1.0f; if (flip) { r.a = 1.0f; } return r; }     // (a = 1: y = x, a plain polarity flip)
        const double t = std::tan (juce::MathConstants<double>::pi * std::min (candHz[(size_t) cand], fs * 0.45) / fs);
        r.on = true; r.a = (float) ((t - 1) / (t + 1)); r.pol = flip ? -1.0f : 1.0f; return r;
    }
    void setTarget (const Rot& r)
    {
        if (r.on == cur.on && r.a == cur.a && r.pol == cur.pol) return;
        prev = cur; cur = r; if (! prev.on) { cur.x1[0] = cur.x1[1] = cur.y1[0] = cur.y1[1] = 0; }
        fade = 0;
    }
    void setLow (std::array<Biquad, 2>& f)
    {   // 4th-order low-pass at 400 Hz (two biquads), the same for both signals, so its own phase drops out of the comparison
        const double q[2] = { 0.5412, 1.3066 };
        for (int k = 0; k < 2; ++k)
        {
            const double w = 2 * juce::MathConstants<double>::pi * 400.0 / fs, cs = std::cos (w), al = std::sin (w) / (2 * q[k]), a0 = 1 + al;
            f[(size_t) k].b0 = (float) ((1 - cs) / 2 / a0); f[(size_t) k].b1 = (float) ((1 - cs) / a0); f[(size_t) k].b2 = f[(size_t) k].b0;
            f[(size_t) k].a1 = (float) (-2 * cs / a0); f[(size_t) k].a2 = (float) ((1 - al) / a0);
        }
    }
    void clearLearning()
    {
        for (auto& c : cross) c = 0; pRef.fill (0.0); pSelf.fill (0.0); evidence = 0; stable = 0; drift = 0; bestCand = -2; bestFlip = false; isLocked = false; lockedCand.store (-3);
        matchDb.store (0); progress.store (0);
    }

    void measure (const Settings& s, int slot, bool playing)
    {
        // ---- the anchor: the sidechain if something is there, else the strongest HERO of this group on the board
        const float* ref = nullptr; std::array<float, kN> refBuf; juce::int64 end = tick;
        if (scHeard) { usingSidechain.store (1); anchorSlot.store (-1); for (int i = 0; i < kN; ++i) refBuf[(size_t) i] = ringSc[(size_t) ((end - kN + 1 + i) & AlignBoard::kMask)]; ref = refBuf.data(); }
        else
        {
            usingSidechain.store (0);
            auto& board = LinkBoard::get(); const auto now = juce::Time::getMillisecondCounter(); int pick = -1; float best = -1;
            for (int i = 0; i < LinkBoard::kSlots; ++i)
            {
                if (i == slot) continue; const auto& sl = board.slots[(size_t) i];
                if (! board.fresh (sl, now) || sl.group.load() != s.group || sl.role.load() != hero) continue;
                const float rank = sl.weight.load() * 1000.0f + sl.level.load();
                if (rank > best) { best = rank; pick = i; }
            }
            anchorSlot.store (pick);
            if (pick < 0) { if (! isLocked) state.store (noAnchor); return; }
            if (! playing) { if (! isLocked) state.store (waiting); return; }
            auto& a = AlignBoard::get().low[(size_t) pick]; const juce::int64 at = a.tick.load (std::memory_order_acquire);
            end = std::min (at, tick);
            if (at < 0 || tick - end > AlignBoard::kRing - kN - 64 || at - end > AlignBoard::kRing - kN - 64) { if (! isLocked) state.store (waiting); return; }   // not on the same stretch of the song
            for (int i = 0; i < kN; ++i) refBuf[(size_t) i] = a.v[(size_t) ((end - kN + 1 + i) & AlignBoard::kMask)].load (std::memory_order_relaxed);
            ref = refBuf.data();
        }
        float* d = buf.data(); float* e = bufR.data();
        for (int i = 0; i < kN; ++i) { d[i] = ringSelf[(size_t) ((end - kN + 1 + i) & AlignBoard::kMask)] * win[(size_t) i]; e[i] = ref[i] * win[(size_t) i]; }
        std::fill (d + kN, d + 2 * kN, 0.0f); std::fill (e + kN, e + 2 * kN, 0.0f);
        fft->performRealOnlyForwardTransform (d, true); fft->performRealOnlyForwardTransform (e, true);
        std::array<std::complex<double>, kBands> c {}; std::array<double, kBands> pr {}, ps {}; double er = 0, es = 0;
        for (int k = 1; k < kN / 2; ++k)
        {
            const int b = binBand[(size_t) k]; if (b < 0) continue;
            const std::complex<double> xs (d[2 * k], d[2 * k + 1]), xr (e[2 * k], e[2 * k + 1]);
            c[(size_t) b] += xr * std::conj (xs); pr[(size_t) b] += std::norm (xr); ps[(size_t) b] += std::norm (xs); er += std::norm (xr); es += std::norm (xs);
        }
        // only frames where both are really sounding count (about -60 dBFS in the low end)
        const double floorP = 1e-6 * kN * kN * 0.375 * 0.25;
        bool counted = false;
        if (er > floorP && es > floorP)
        {
            const double keep = 0.985;
            for (int b = 0; b < kBands; ++b) { cross[(size_t) b] = cross[(size_t) b] * keep + c[(size_t) b]; pRef[(size_t) b] = pRef[(size_t) b] * keep + pr[(size_t) b]; pSelf[(size_t) b] = pSelf[(size_t) b] * keep + ps[(size_t) b]; }
            ++evidence; counted = true;
        }
        if (evidence == 0) { if (! isLocked) state.store (learning); return; }

        // ---- the best correction: polarity x all-pass corner, judged on all bands at once
        auto score = [this] (const Rot& r)
        {
            double sc = 0;
            for (int b = 0; b < kBands; ++b) { const double ph = r.on ? r.phase (bandHz[(size_t) b], fs) : 0.0; sc += (cross[(size_t) b] * std::polar (1.0, -ph)).real(); }
            return sc;
        };
        double tr = 0, ts = 0, plain = 0, mag = 0;
        for (int b = 0; b < kBands; ++b) { tr += pRef[(size_t) b]; ts += pSelf[(size_t) b]; plain += cross[(size_t) b].real(); mag += std::abs (cross[(size_t) b]); }
        coherence.store ((float) (mag / std::sqrt (tr * ts + 1e-30)));
        if (! isLocked)
        {
            int cand = -2; bool flip = false; double best = plain;
            for (int f = 0; f < 2; ++f) for (int k = -1; k < kCand; ++k)
            {
                if (k == -1 && f == 0) continue;
                const double v = score (make (k, f == 1)); if (v > best) { best = v; cand = k; flip = f == 1; }
            }
            // worth doing? The low end of anchor + track must gain at least 0.3 dB
            const double gain = 10 * std::log10 ((tr + ts + 2 * best + 1e-30) / (tr + ts + 2 * plain + 1e-30));
            if (gain < 0.3) { cand = -2; flip = false; }
            {   // stay with the answer already held unless the new one is clearly better (0.1 dB), so two near-equal answers cannot keep it learning for ever
                auto gainOf = [&] (int c, bool f) { const double v = c == -2 ? plain : score (make (c, f)); return 10 * std::log10 ((tr + ts + 2 * v + 1e-30) / (tr + ts + 2 * plain + 1e-30)); };
                const double held = gainOf (bestCand, bestFlip), now = cand == -2 ? 0.0 : gain;
                if ((bestCand != -2 && held >= 0.2 && now < held + 0.1) || (bestCand == -2 && now < 0.4)) { cand = bestCand; flip = bestFlip; }
            }
            if (cand == bestCand && flip == bestFlip) ++stable; else { stable = 0; bestCand = cand; bestFlip = flip; }
            progress.store (juce::jlimit (0, 100, (int) (100.0 * std::min (evidence / 24.0, stable / 12.0))));
            state.store (learning);
            if (evidence >= 24 && stable >= 12)
            {
                isLocked = true; lockedCand.store (cand); lockedFlip.store (flip ? 1 : 0);
                setTarget (cand == -2 ? Rot() : make (cand, flip));
                state.store (cand == -2 ? lockedNoChange : locked);
            }
        }
        else if (counted)
        {   // locked: does the lock still help? If another answer has been clearly better (1 dB) for a while (about 2 s of both sounding), the sounds
            // have changed: move to it. (The cross-spectrum forgets over about 3 s, so this follows the song as it is now.)
            int cand = -2; bool flip = false; double best = plain;
            for (int f = 0; f < 2; ++f) for (int k = -1; k < kCand; ++k)
            {
                if (k == -1 && f == 0) continue;
                const double v = score (make (k, f == 1)); if (v > best) { best = v; cand = k; flip = f == 1; }
            }
            const double held = score (cur), diff = 10 * std::log10 ((tr + ts + 2 * best + 1e-30) / (tr + ts + 2 * held + 1e-30));
            if (diff > 1.0) ++drift; else drift = std::max (0, drift - 2);
            if (drift >= 48)
            {
                drift = 0; bestCand = cand; bestFlip = flip; lockedCand.store (cand); lockedFlip.store (flip ? 1 : 0);
                setTarget (cand == -2 ? Rot() : make (cand, flip)); state.store (cand == -2 ? lockedNoChange : locked);
            }
        }
        const double now = score (cur);
        matchDb.store ((float) (10 * std::log10 ((tr + ts + 2 * now + 1e-30) / (tr + ts + 2 * plain + 1e-30))));
        flipped.store (cur.on && cur.pol < 0 ? 1 : 0);
        cornerHz.store (cur.on && cur.a != 1.0f ? (float) (std::atan ((1.0 + cur.a) / (1.0 - cur.a)) * fs / juce::MathConstants<double>::pi) : 0.0f);
        degAt80.store (phaseAt (80.0));
    }

    double fs = 48000, fsd = 3000; int step = 16;
    std::array<Biquad, 2> lpSelf, lpSc;
    std::array<float, AlignBoard::kRing> ringSelf {}, ringSc {};
    juce::int64 tick = 0, clock = 0; int frameCount = 0, scQuiet = 0, sinceJump = 0; bool scHeard = false, wasOn = false, isLocked = false;
    std::unique_ptr<juce::dsp::FFT> fft; std::vector<float> win, buf, bufR;
    std::array<int, kN / 2 + 1> binBand {}; std::array<double, kBands> bandHz {}; std::array<double, kCand> candHz {};
    std::array<std::complex<double>, kBands> cross {}; std::array<double, kBands> pRef {}, pSelf {};
    int evidence = 0, stable = 0, drift = 0, bestCand = -2; bool bestFlip = false;
    Rot cur, prev; float fade = 1;
};
} // namespace sauce
