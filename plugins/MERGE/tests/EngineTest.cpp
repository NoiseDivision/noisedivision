// MgTest: measured checks of MERGE's engine and plugin. Prints one line per check, "ok" or "FAIL", and returns the
// number that failed. No audio files needed: the samples are made up (Common.h).
#include "Common.h"
using namespace mg;
static int fails = 0, total = 0;
static void check (bool ok, const juce::String& what) { ++total; if (! ok) ++fails; std::printf ("%-5s %s\n", ok ? "ok" : "FAIL", what.toRawUTF8()); }
static Layer lay (sig::Kind k, double sr = 48000) { Layer l; l.rate = sr; l.audio = sig::make (k, sr); return l; }
static Layer tone (double hz, double decay, double sr = 48000, double click = 0.0)
{
    Layer l; l.rate = sr; const int n = (int) (0.6 * sr), pre = (int) (0.02 * sr); l.audio.setSize (2, n + pre); l.audio.clear(); std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1, 1);
    for (int i = 0; i < n; ++i) { const double t = i / sr; const float v = (float) (0.7 * std::exp (-t * decay) * std::sin (2 * 3.14159265 * hz * t) + click * std::exp (-t * 900) * u (rng)); l.audio.setSample (0, i + pre, v); l.audio.setSample (1, i + pre, v); }
    return l;
}
static int at (const Result& r, double msAfterAttack) { return (int) std::lround ((r.onsetMs + msAfterAttack) * 0.001 * r.rate); }
static double peakDb (const juce::AudioBuffer<float>& a, int from, int to)
{ double p = 0; for (int i = juce::jmax (0, from); i < juce::jmin (a.getNumSamples(), to); ++i) p = std::max (p, (double) std::abs (a.getSample (0, i))); return 20 * std::log10 (p + 1e-12); }
static double preDb (const Result& r) { return peakDb (r.audio, 0, at (r, -0.5)) - peakDb (r.audio, 0, r.audio.getNumSamples()); }
// the level of one frequency over a stretch (Goertzel-like: a projection on sine and cosine)
static double toneDb (const juce::AudioBuffer<float>& a, double hz, double sr, int from, int to)
{
    double c = 0, s = 0; from = juce::jmax (0, from); to = juce::jmin (a.getNumSamples(), to); if (to <= from) return -200;
    for (int i = from; i < to; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265 * (i - from) / (to - from - 1)); c += w * a.getSample (0, i) * std::cos (2 * 3.14159265 * hz * i / sr); s += w * a.getSample (0, i) * std::sin (2 * 3.14159265 * hz * i / sr); }
    return 20 * std::log10 (2 * std::sqrt (c * c + s * s) / (0.5 * (to - from)) + 1e-12);
}
static double maxDiffDb (const Result& a, const Result& b)
{
    const int n = juce::jmin (a.audio.getNumSamples(), b.audio.getNumSamples()); double d = 0, p = 0;
    for (int i = 0; i < n; ++i) { d = std::max (d, (double) std::abs (a.audio.getSample (0, i) - b.audio.getSample (0, i))); p = std::max (p, (double) std::abs (a.audio.getSample (0, i))); }
    return 20 * std::log10 (d / p + 1e-12);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000; Layer k = lay (sig::Kick), s = lay (sig::Snare), h = lay (sig::Top);
    std::printf ("-- nothing sounds before the hit\n");
    {
        struct C { const char* name; Settings st; std::vector<const Layer*> ls; double limit; };
        Settings a; a.focus = 0; a.catalyst = 1.0f;
        Settings b; b.catalyst = 0; b.focus = 1.0f; b.owner = { 2u, 1u, 1u, 1u };
        Settings c; c.focus = 1.0f; c.owner = { 1u, 2u, 2u, 4u }; c.attack = { -6, 6, 6, 0 }; c.sustain = { -9, 0, 0, 0 };
        Settings d;
        for (auto& x : { C { "CATALYST 100 %", a, { &k, &s }, -45 }, C { "FOCUS 100 %, the snare owning BODY (the worst case)", b, { &k, &s }, -35 },
                         C { "everything on, three layers", c, { &k, &s, &h }, -40 }, C { "defaults, three layers", d, { &k, &s, &h }, -45 } })
        { const auto r = render (x.ls, x.st, sr); const double v = preDb (r); check (v < x.limit, juce::String (x.name) + ": before the attack " + juce::String (v, 1) + " dB of the peak (limit " + juce::String (x.limit, 0) + ")"); }
        Settings off; off.react = false; const auto r0 = render ({ &k, &s, &h }, off, sr);
        bool fin = true; for (int i = 0; i < r0.audio.getNumSamples(); ++i) fin = fin && std::isfinite (r0.audio.getSample (0, i));
        check (fin && r0.audio.getNumSamples() > 1000, "REACT off still stacks the layers (" + juce::String (r0.audio.getNumSamples()) + " samples)");
    }
    std::printf ("-- TUNE TO LEAD\n");
    {
        Layer a = tone (50.0, 5, sr, 0.2), b = tone (52.5, 5), far = tone (62.0, 5);      // 52.5 is 0.84 st above 50; 62 is 3.7 st above
        Settings off; off.catalyst = 0; off.focus = 0; Settings on = off; on.match = true;
        const auto r0 = render ({ &a, &b }, off, sr), r1 = render ({ &a, &b }, on, sr);
        check (std::abs (r1.layers[1].matchedSemis + 0.84f) < 0.08f, "a layer 0.84 st above the lead is moved onto it: " + juce::String (r1.layers[1].matchedSemis, 2) + " st");
        check (std::abs (r0.layers[1].matchedSemis) < 1e-6f, "off: nothing is moved");
        // 50 and 52.5 Hz beat every 400 ms: 200 ms in they cancel
        const double t0 = sig::rmsDb (r0.audio, at (r0, 150), at (r0, 250)), t1 = sig::rmsDb (r1.audio, at (r1, 150), at (r1, 250));
        check (t1 > t0 + 6.0, "the low end no longer cancels where the two notes used to beat (150 to 250 ms): " + juce::String (t0, 1) + " -> " + juce::String (t1, 1) + " dB");
        const auto r2 = render ({ &a, &far }, on, sr);
        check (std::abs (r2.layers[1].matchedSemis) < 1e-6f, "a layer 3.7 st away is left alone");
        Layer oct = tone (105.0, 8); const auto r3 = render ({ &a, &oct }, on, sr);       // an octave and 0.84 st up
        check (std::abs (r3.layers[1].matchedSemis + 0.84f) < 0.1f, "an octave apart counts: 105 Hz is moved " + juce::String (r3.layers[1].matchedSemis, 2) + " st to 100 Hz, not down an octave");
        const auto r4 = render ({ &k, &s, &h }, on, sr), r5 = render ({ &k, &s, &h }, off, sr);
        bool none = true; for (auto& l : r4.layers) none = none && std::abs (l.matchedSemis) < 1e-6f;
        check (none == (maxDiffDb (r4, r5) < -120), "layers it does not move come out unchanged");
    }
    std::printf ("-- FRONT and BODY\n");
    {
        Settings st; st.catalyst = 0; st.focus = 0;
        Layer f = k, b = k; f.part = partFront; b.part = partBody;
        const auto whole = render ({ &k }, st, sr);
        const auto fr = render ({ &f }, st, sr), bo = render ({ &b }, st, sr);
        { double d = 0, pk = 0; for (int i = 0; i < whole.audio.getNumSamples(); ++i) { d = std::max (d, (double) std::abs (fr.audio.getSample (0, i) + bo.audio.getSample (0, i) - whole.audio.getSample (0, i))); pk = std::max (pk, (double) std::abs (whole.audio.getSample (0, i))); }
          check (d / pk < 1e-5, "a FRONT and a BODY cut from one sample add back to that sample: difference " + juce::String (20 * std::log10 (d / pk + 1e-12), 0) + " dB"); }
        check (peakDb (fr.audio, at (fr, 31), fr.audio.getNumSamples()) < -110, "a FRONT is silent once the handover (20 ms) is over");
        check (peakDb (bo.audio, 0, at (bo, 9)) < -110, "a BODY is silent until the handover starts");
        check (std::abs (peakDb (fr.audio, 0, at (fr, 9)) - peakDb (whole.audio, 0, at (whole, 9))) < 0.01, "a FRONT's first 10 ms are untouched");
        Settings lg = st; lg.handMs = 60; const auto fr2 = render ({ &f }, lg, sr);
        check (peakDb (fr2.audio, at (fr2, 40), at (fr2, 80)) > -40 && peakDb (fr2.audio, at (fr2, 91), fr2.audio.getNumSamples()) < -110, "HANDOVER 60 ms: the FRONT lasts until 90 ms");
        // the use: the snare's front on the kick's body
        Layer sf = s, kb = k; sf.part = partFront; kb.part = partBody; Settings d;
        const auto mix = render ({ &kb, &sf }, d, sr);
        check (std::abs (mix.layers[1].offsetMs) < 3.0f && preDb (mix) < -40, "a BODY lead with a FRONT on top aligns and stays clean before the hit (" + juce::String (mix.layers[1].offsetMs, 2) + " ms, " + juce::String (preDb (mix), 0) + " dB)");
        Settings off = st; off.react = false; check (maxDiffDb (render ({ &f }, off, sr), render ({ &k }, off, sr)) < -120, "REACT off plays the whole layer");
    }
    std::printf ("-- SUB\n");
    {
        Settings st; st.catalyst = 0; st.focus = 0;
        Layer body = tone (55.0, 10, sr, 0.25), sub; sub.generated = true; sub.gainDb = 0;
        const auto dry = render ({ &body }, st, sr), wet = render ({ &body, &sub }, st, sr);
        const double f0 = dry.pitchHz;
        check (std::abs (f0 - 55.0) < 1.0, "the lead's note is found: " + juce::String (f0, 1) + " Hz");
        const double a0 = toneDb (dry.audio, 55, sr, at (dry, 20), at (dry, 220)), a1 = toneDb (wet.audio, 55, sr, at (wet, 20), at (wet, 220));
        check (a1 - a0 > 4.5 && a1 - a0 < 7.5, "a SUB at 0 dB adds to the lead's note in phase: 55 Hz " + juce::String (a1 - a0, 1) + " dB up (6 would be a perfect double)");
        check (preDb (wet) < -60 && std::abs (wet.onsetMs - dry.onsetMs) < 0.05, "it starts on the attack, not before it (" + juce::String (preDb (wet), 0) + " dB before)");
        const double tail = sig::rmsDb (wet.audio, at (wet, 400), at (wet, 500)) - sig::rmsDb (dry.audio, at (dry, 400), at (dry, 500)), head = sig::rmsDb (wet.audio, at (wet, 30), at (wet, 130)) - sig::rmsDb (dry.audio, at (dry, 30), at (dry, 130));
        check (std::abs (tail - head) < 2.5, "it dies away with the lead: " + juce::String (head, 1) + " dB more early on, " + juce::String (tail, 1) + " dB more in the tail");
        Layer hi = tone (190.0, 12, sr, 0.2); const auto w2 = render ({ &hi, &sub }, st, sr), d2 = render ({ &hi }, st, sr);
        check (toneDb (w2.audio, 47.5, sr, at (w2, 20), at (w2, 220)) > toneDb (d2.audio, 47.5, sr, at (d2, 20), at (d2, 220)) + 20, "under a 190 Hz hit it sits two octaves down, at 47.5 Hz");
        Layer low = sub; low.tune = -12; const auto w3 = render ({ &body, &low }, st, sr);
        check (toneDb (w3.audio, 27.5, sr, at (w3, 20), at (w3, 220)) > toneDb (dry.audio, 27.5, sr, at (dry, 20), at (dry, 220)) + 20, "TUNE -12 puts it an octave lower");
        // (the body of a kick that sweeps down, 60 to 300 ms after the attack: its level is its low end's)
        const auto w4 = render ({ &k, &s, &sub }, Settings(), sr), d4 = render ({ &k, &s }, Settings(), sr);
        const double lowUp = sig::rmsDb (w4.audio, at (w4, 60), at (w4, 300)) - sig::rmsDb (d4.audio, at (d4, 60), at (d4, 300));
        check (lowUp > 2.5 && lowUp < 7.0 && preDb (w4) < -40, "under a kick that sweeps down and a snare, defaults: the body is " + juce::String (lowUp, 1) + " dB up (the sub at " + juce::String (w4.layers[2].pitchHz, 1) + " Hz), clean before the hit");
        { Settings own; own.focus = 1.0f; own.owner = { 1u, 1u, 2u, 2u }; const auto w5 = render ({ &k, &s, &sub }, own, sr), d5 = render ({ &k, &s }, own, sr);
          const double up = sig::rmsDb (w5.audio, at (w5, 60), at (w5, 300)) - sig::rmsDb (d5.audio, at (d5, 60), at (d5, 300));
          check (up > 2.5, "FOCUS 100 % with the kick owning BODY does not push the SUB out: the body is " + juce::String (up, 1) + " dB up"); }
        const auto alone = render ({ &sub }, st, sr); bool fin = alone.audio.getNumSamples() > 100; for (int i = 0; i < alone.audio.getNumSamples(); ++i) fin = fin && std::isfinite (alone.audio.getSample (0, i));
        check (fin && peakDb (alone.audio, 0, alone.audio.getNumSamples()) > -12, "a SUB with no sample beside it still gives a tone");
        Layer m = sub; m.mute = true; check (maxDiffDb (render ({ &body, &m }, st, sr), dry) < -120, "muted, it changes nothing");
    }
    std::printf ("-- EDIT: a layer's own shaping\n");
    {
        Settings st; st.catalyst = 0; st.focus = 0;
        Layer t1k = tone (1000.0, 3), body = tone (55.0, 6, sr, 0.25);
        const auto plain = render ({ &t1k }, st, sr);
        auto with = [&] (const Layer& base, std::function<void (Edit&)> f) { Layer x = base; f (x.edit); return render ({ &x }, st, sr); };
        check (maxDiffDb (plain, with (t1k, [] (Edit& e) { e.filt = { { 0, 0.2f }, { 100, 0.9f } }; e.drive = { { 0, 0.3f } }; e.cutoff = 300; e.driveDb = 30; e.speed = 80; })) < -200,
               "with nothing switched on, a layer comes out bit for bit as loaded (lines for a filter and a drive that are off do nothing)");
        // LEVEL
        const auto cut = with (t1k, [] (Edit& e) { e.gain = { { 0, 1.0f }, { 100, 1.0f }, { 150, 0.0f } }; });
        check (std::abs (sig::rmsDb (cut.audio, at (cut, 20), at (cut, 90)) - sig::rmsDb (plain.audio, at (plain, 20), at (plain, 90))) < 0.01 && peakDb (cut.audio, at (cut, 151), cut.audio.getNumSamples()) < -120,
               "LEVEL: untouched while the line is at the top, silent from where it reaches the bottom (150 ms)");
        const auto half = with (t1k, [] (Edit& e) { e.gain = { { 0, 0.5f } }; });
        check (std::abs (sig::rmsDb (half.audio, at (half, 20), at (half, 200)) - sig::rmsDb (plain.audio, at (plain, 20), at (plain, 200)) + 12.04) < 0.05, "LEVEL: a line half-way down is -12 dB");
        // PITCH
        const auto up = with (t1k, [] (Edit& e) { e.pitch = { { 0, 0.75f } }; });          // +12 st throughout
        check (toneDb (up.audio, 2000, sr, at (up, 10), at (up, 110)) > toneDb (up.audio, 1000, sr, at (up, 10), at (up, 110)) + 40 && std::abs (up.onsetMs - plain.onsetMs) < 0.05,
               "PITCH: a line at +12 st turns 1 kHz into 2 kHz, and the attack stays where it was");
        const auto fall = with (body, [] (Edit& e) { e.pitch = { { 0, 0.75f }, { 30, 0.5f } }; });
        const auto bodyPlain = render ({ &body }, st, sr);
        check (std::abs (toneDb (fall.audio, 55, sr, at (fall, 120), at (fall, 320)) - toneDb (bodyPlain.audio, 55, sr, at (bodyPlain, 120), at (bodyPlain, 320))) < 3.0
               && toneDb (fall.audio, 100, sr, at (fall, 1), at (fall, 21)) > toneDb (bodyPlain.audio, 100, sr, at (bodyPlain, 1), at (bodyPlain, 21)) + 3.0,
               "PITCH: a fall over the first 30 ms gives the start a higher knock and leaves the 55 Hz body at 55 Hz");
        // FILTER
        Layer two = tone (100.0, 3); { const auto h = tone (5000.0, 3); for (int c = 0; c < 2; ++c) two.audio.addFrom (c, 0, h.audio, c, 0, h.audio.getNumSamples()); }
        const auto twoPlain = render ({ &two }, st, sr);
        auto lvl = [&] (const Result& r, double hz) { return toneDb (r.audio, hz, sr, at (r, 20), at (r, 220)) ; };
        const auto lpf = with (two, [] (Edit& e) { e.filtType = filtLow; e.cutoff = 700; }), hpf = with (two, [] (Edit& e) { e.filtType = filtHigh; e.cutoff = 700; });
        check (std::abs (lvl (lpf, 100) - lvl (twoPlain, 100)) < 0.3 && lvl (lpf, 5000) < lvl (twoPlain, 5000) - 30, "FILTER, low pass at 700 Hz: 100 Hz stays, 5 kHz is " + juce::String (lvl (lpf, 5000) - lvl (twoPlain, 5000), 0) + " dB");
        check (std::abs (lvl (hpf, 5000) - lvl (twoPlain, 5000)) < 0.3 && lvl (hpf, 100) < lvl (twoPlain, 100) - 30, "FILTER, high pass at 700 Hz: 5 kHz stays, 100 Hz is " + juce::String (lvl (hpf, 100) - lvl (twoPlain, 100), 0) + " dB");
        const auto bpf = with (t1k, [] (Edit& e) { e.filtType = filtBand; e.cutoff = 1000; }), ntc = with (t1k, [] (Edit& e) { e.filtType = filtNotch; e.cutoff = 1000; });
        check (std::abs (lvl (bpf, 1000) - lvl (plain, 1000)) < 0.3 && lvl (ntc, 1000) < lvl (plain, 1000) - 25, "band pass keeps its centre; notch removes it (" + juce::String (lvl (ntc, 1000) - lvl (plain, 1000), 0) + " dB)");
        const auto res = with (t1k, [] (Edit& e) { e.filtType = filtLow; e.cutoff = 1000; e.reso = 100; });
        check (lvl (res, 1000) - lvl (plain, 1000) > 15 && lvl (res, 1000) - lvl (plain, 1000) < 21, "RESO 100 %: a peak of " + juce::String (lvl (res, 1000) - lvl (plain, 1000), 1) + " dB at the cutoff (Q 10 is 20 dB)");
        const auto swp = with (two, [] (Edit& e) { e.filtType = filtLow; e.cutoff = 700; e.filt = { { 0, 1.0f }, { 150, 0.5f } }; });       // open (+4 oct) at the start, at 700 Hz from 150 ms
        check (toneDb (swp.audio, 5000, sr, at (swp, 0), at (swp, 30)) > toneDb (twoPlain.audio, 5000, sr, at (twoPlain, 0), at (twoPlain, 30)) - 3 && toneDb (swp.audio, 5000, sr, at (swp, 200), at (swp, 400)) < toneDb (twoPlain.audio, 5000, sr, at (twoPlain, 200), at (twoPlain, 400)) - 30,
               "the FILTER line: open on the attack, closed from 150 ms");
        // EQ
        const auto eq = with (two, [] (Edit& e) { e.eqLow = 6; e.eqHigh = -6; });
        check (std::abs (lvl (eq, 100) - lvl (twoPlain, 100) - 3.5) < 1.0 && std::abs (lvl (eq, 5000) - lvl (twoPlain, 5000) + 2.5) < 1.2, "EQ: LOW +6 lifts 100 Hz by " + juce::String (lvl (eq, 100) - lvl (twoPlain, 100), 1) + " dB, HIGH -6 lowers 5 kHz by " + juce::String (lvl (twoPlain, 5000) - lvl (eq, 5000), 1));
        const auto mid = with (t1k, [] (Edit& e) { e.eqMid = 6; });
        check (std::abs (lvl (mid, 1000) - lvl (plain, 1000) - 6.0) < 0.2, "EQ: MID +6 is +6 dB at 1 kHz");
        // DRIVE
        // (1234 Hz: its harmonics above half the rate fold back between the others; the 39th lands on 126 Hz)
        Layer odd = tone (1234.0, 3); const auto oddPlain = render ({ &odd }, st, sr);
        for (int type : { distSoft, distHard, distFold, distCrush })
        {
            const auto dr = with (odd, [type] (Edit& e) { e.distType = type; e.driveDb = 24; });
            auto rel = [&] (double hz) { return toneDb (dr.audio, hz, sr, at (dr, 5), at (dr, 105)) - toneDb (dr.audio, 1234, sr, at (dr, 5), at (dr, 105)); };
            const double h3 = rel (3702), alias = rel (126), pk = peakDb (dr.audio, 0, dr.audio.getNumSamples()) - peakDb (oddPlain.audio, 0, oddPlain.audio.getNumSamples());
            bool fin = true; for (int i = 0; i < dr.audio.getNumSamples(); ++i) fin = fin && std::isfinite (dr.audio.getSample (0, i));
            const char* nm[] = { "", "SOFT", "HARD", "FOLD", "CRUSH" };
            check (fin && (type == distCrush ? alias > -60 : (h3 > -45 && alias < -60)) && std::abs (pk) < 1.0,      // (CRUSH is meant to add grit between the harmonics)
                   juce::String ("DRIVE ") + nm[type] + " at 24 dB: third harmonic " + juce::String (h3, 0) + " dB, a folded-back tone " + juce::String (alias, 0) + " dB, peak " + juce::String (pk, 1) + " dB from the plain layer");
        }
        const auto dl = with (t1k, [] (Edit& e) { e.distType = distHard; e.driveDb = 24; e.drive = { { 0, 1.0f }, { 50, 0.0f } }; });
        const double hEarly = toneDb (dl.audio, 3000, sr, at (dl, 2), at (dl, 22)) - toneDb (dl.audio, 1000, sr, at (dl, 2), at (dl, 22)), hLate = toneDb (dl.audio, 3000, sr, at (dl, 100), at (dl, 300)) - toneDb (dl.audio, 1000, sr, at (dl, 100), at (dl, 300));
        check (hEarly > -25 && hLate < -60, "the DRIVE line: dirty on the attack (" + juce::String (hEarly, 0) + " dB), clean from 50 ms (" + juce::String (hLate, 0) + " dB)");
        // PAN
        auto side = [&] (const Result& r, int c) { double e = 0; for (int i = 0; i < r.audio.getNumSamples(); ++i) e += (double) r.audio.getSample (c, i) * r.audio.getSample (c, i); return 10 * std::log10 (e + 1e-30); };
        const auto pl = with (t1k, [] (Edit& e) { e.pan = -1.0f; }), pr = with (t1k, [] (Edit& e) { e.pan = 0.5f; });
        check (side (pl, 1) < -200 && std::abs (side (pl, 0) - side (plain, 0)) < 0.01 && std::abs (side (pr, 0) - side (plain, 0) + 6.02) < 0.05 && std::abs (side (pr, 1) - side (plain, 1)) < 0.01, "PAN: hard left leaves the left as it was and empties the right; R50 lowers the left by 6 dB");
        // the layer's transient shaper is the master's, on that layer alone
        Layer sh = k; sh.edit.atk = 6; sh.edit.sus = -6; Settings ms = st; ms.mAttack = 6; ms.mSustain = -6;
        { const auto a = render ({ &sh }, st, sr), b = render ({ &k }, ms, sr), c = render ({ &k }, st, sr);
          const double f1 = peakDb (a.audio, 0, at (a, 8)) - peakDb (c.audio, 0, at (c, 8)), f2 = peakDb (b.audio, 0, at (b, 8)) - peakDb (c.audio, 0, at (c, 8));
          const double t1 = sig::rmsDb (a.audio, at (a, 200), at (a, 500)) - sig::rmsDb (c.audio, at (c, 200), at (c, 500)), t2 = sig::rmsDb (b.audio, at (b, 200), at (b, 500)) - sig::rmsDb (c.audio, at (c, 200), at (c, 500));
          check (std::abs (f1 - f2) < 0.3 && std::abs (t1 - t2) < 0.3 && f1 > 2.0 && t1 < -3.0, "its transient shaper does to one layer what the master shaper does to the whole sound: front " + juce::String (f1, 1) + " / " + juce::String (f2, 1) + " dB, tail " + juce::String (t1, 1) + " / " + juce::String (t2, 1) + " dB"); }
        const auto mixA = render ({ &k, &s }, st, sr); Layer s2 = s; s2.edit.atk = 9;
        const auto mixB = render ({ &k, &s2 }, st, sr);
        check (peakDb (mixB.audio, at (mixB, 0), at (mixB, 5)) > peakDb (mixA.audio, at (mixA, 0), at (mixA, 5)) + 1.0 && std::abs (sig::rmsDb (mixB.audio, at (mixB, 200), at (mixB, 400)) - sig::rmsDb (mixA.audio, at (mixA, 200), at (mixA, 400))) < 0.5,
               "ATTACK +9 on the snare alone: more front in the mix, the kick's tail as it was");
        // with the rest of MERGE
        Layer e1 = s; e1.edit.gain = { { 0, 1.0f }, { 60, 0.8f }, { 220, 0.0f } }; e1.edit.pitch = { { 0, 0.75f }, { 25, 0.5f } }; e1.edit.filtType = filtHigh; e1.edit.cutoff = 140; e1.edit.distType = distSoft; e1.edit.atk = 4;
        const auto all = render ({ &k, &e1, &h }, Settings(), sr);
        check (preDb (all) < -40 && std::abs (all.layers[1].offsetMs) < 3.0f, "a heavily edited layer still aligns and stays clean before the hit (" + juce::String (all.layers[1].offsetMs, 2) + " ms, " + juce::String (preDb (all), 0) + " dB)");
        check (all.layers[1].shape.size() == (size_t) kShapePoints && all.layers[1].shape[2] > 0.3f && all.layers[1].shape[(size_t) kShapePoints - 1] < 0.01f && all.layers[1].shapeMs > 400, "the editor's picture of the layer starts at its attack and shows the shortened tail");
        Layer subE; subE.generated = true; subE.gainDb = 0; subE.edit.gain = { { 0, 1.0f }, { 100, 0.0f } };
        const auto se = render ({ &body, &subE }, st, sr), sp = render ({ &body }, st, sr);
        check (maxDiffDb (se, sp) > -20 && std::abs (sig::rmsDb (se.audio, at (se, 150), at (se, 400)) - sig::rmsDb (sp.audio, at (sp, 150), at (sp, 400))) < 0.1, "a SUB can be edited too: cut at 100 ms, it adds weight only to the front");
    }
    std::printf ("-- the plugin\n");
    {
        MergeProcessor p; p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
        p.addLayer (sig::wav (sig::Kick, "t kick")); p.addLayer (sig::wav (sig::Snare, "t snare"));
        const int slot = p.addSub();
        check (slot == 2 && p.hasSub() && p.addSub() == -1, "one SUB can be added, not two");
        p.setLayer (1, MergeProcessor::Part, 1.0f); p.setLayer (slot, MergeProcessor::Gain, -3.0f);
        { mg::Edit e; e.gain = { { 0, 1.0f }, { 60.5f, 0.8f }, { 220, 0.0f } }; e.pitch = { { 0, 0.75f }, { 25, 0.5f } }; e.filt = { { 0, 0.9f }, { 80, 0.5f } }; e.drive = { { 0, 1.0f }, { 40, 0.2f } };
          e.filtType = mg::filtHigh; e.cutoff = 140; e.reso = 30; e.distType = mg::distFold; e.driveDb = 14; e.eqLow = -2; e.eqMid = 1.5f; e.eqHigh = 3; e.atk = 4; e.pump = -1; e.sus = -5; e.speed = 70; e.pan = 0.15f; p.setLayerEdit (1, e); }
        p.apvts.getParameter ("match")->setValueNotifyingHost (1.0f); p.apvts.getParameter ("hand")->setValueNotifyingHost (p.apvts.getParameter ("hand")->convertTo0to1 (35.0f));
        p.renderNow(); const auto before = p.latest();
        juce::MemoryBlock mb; p.getStateInformation (mb);
        MergeProcessor q; q.setRateAndBufferSizeDetails (48000, 512); q.prepareToPlay (48000, 512); q.setStateInformation (mb.getData(), (int) mb.getSize()); q.renderNow();
        const auto v1 = q.layer (1), v2 = q.layer (2);
        { const auto e = q.layerEdit (1);
          check (e.gain.size() == 3 && std::abs (e.gain[1].ms - 60.5f) < 0.01f && std::abs (e.gain[1].v - 0.8f) < 1e-3f && e.pitch.size() == 2 && e.filt.size() == 2 && e.drive.size() == 2 && e.filtType == mg::filtHigh && std::abs (e.cutoff - 140) < 0.01f && std::abs (e.reso - 30) < 0.01f
                 && e.distType == mg::distFold && std::abs (e.driveDb - 14) < 0.01f && std::abs (e.eqLow + 2) < 0.01f && std::abs (e.eqMid - 1.5f) < 0.01f && std::abs (e.eqHigh - 3) < 0.01f && std::abs (e.atk - 4) < 0.01f && std::abs (e.pump + 1) < 0.01f
                 && std::abs (e.sus + 5) < 0.01f && std::abs (e.speed - 70) < 0.01f && std::abs (e.pan - 0.15f) < 1e-4f && q.layerEdited (1) && ! q.layerEdited (0), "a project brings back a layer's whole EDIT: four lines, filter, drive, EQ, shaper, pan"); }
        check (v1.part == 1 && v2.generated && ! v2.missing && std::abs (v2.gainDb + 3.0f) < 1e-4f, "a project brings back the FRONT layer and the SUB");
        check (q.apvts.getRawParameterValue ("match")->load() > 0.5f && std::abs (q.apvts.getRawParameterValue ("hand")->load() - 35.0f) < 0.2f, "and TUNE TO LEAD and HANDOVER");
        const auto after = q.latest();
        check (before != nullptr && after != nullptr && maxDiffDb (*before, *after) < -120, "and sounds the same");
        // an old project: no part, no sub, none of the new settings
        MergeProcessor o; o.setRateAndBufferSizeDetails (48000, 512); o.prepareToPlay (48000, 512);
        o.addLayer (sig::wav (sig::Kick, "t kick")); o.addLayer (sig::wav (sig::Snare, "t snare"));
        check (o.apvts.getRawParameterValue ("match")->load() < 0.5f && o.apvts.getRawParameterValue ("vel")->load() > 99.9f && o.layer (0).part == 0, "the new settings start off: an older project is not changed by them");
        // velocity
        auto hit = [&] (float velPct, float vel)
        {
            o.apvts.getParameter ("vel")->setValueNotifyingHost (velPct * 0.01f); o.renderNow();
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer mid; mid.addEvent (juce::MidiMessage::noteOn (1, 60, vel), 0);
            float pk = 0; for (int b = 0; b < 40; ++b) { buf.clear(); o.processBlock (buf, mid); mid.clear(); pk = std::max (pk, buf.getMagnitude (0, 512)); }
            juce::MidiBuffer offm; offm.addEvent (juce::MidiMessage::allNotesOff (1), 0); for (int b = 0; b < 200; ++b) { buf.clear(); o.processBlock (buf, offm); offm.clear(); }
            return 20 * std::log10 (pk + 1e-12f);
        };
        const float full = hit (100, 1.0f), soft100 = hit (100, 0.25f), soft0 = hit (0, 0.25f), soft50 = hit (50, 0.25f);
        check (std::abs ((soft100 - full) + 18.06f) < 0.3f, "VELOCITY 100 %: a note at a quarter velocity is " + juce::String (soft100 - full, 1) + " dB (as before)");
        check (std::abs (soft0 - full) < 0.1f && std::abs ((soft50 - full) + 9.03f) < 0.3f, "0 %: it plays at full level; 50 %: " + juce::String (soft50 - full, 1) + " dB");
    }
    std::printf ("\n%d checks, %d failed\n", total, fails);
    return fails;
}
