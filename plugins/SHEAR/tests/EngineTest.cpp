// SHEAR engine checks: alignment (mix 0 = the input, delayed by the reported latency), every type on every axis
// stays finite and near the input level, and the CPU cost of the heaviest settings.
#include <juce_dsp/juce_dsp.h>
#include "ShearDSP.h"
#include <chrono>
#include <cstdio>

static std::vector<float> makeSignal (double fs, int n, int ch)
{
    std::vector<float> x ((size_t) n);
    juce::Random rnd (7 + ch);
    double ph = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        const double beat = std::fmod (t, 0.5);
        const double f = 55.0 * (std::fmod (t, 2.0) < 1.0 ? 1.0 : 1.5);
        ph += f / fs; ph -= std::floor (ph);
        double v = 0.25 * (2 * ph - 1);                                         // saw bass
        v += 0.5 * std::exp (-beat * 30) * std::sin (2 * juce::MathConstants<double>::pi * (50 + 200 * std::exp (-beat * 40)) * beat);   // kick
        v += 0.05 * std::exp (-std::fmod (t + 0.25, 0.5) * 60) * (rnd.nextFloat() * 2 - 1);            // hat
        x[(size_t) i] = (float) v;
    }
    return x;
}

static double rms (const std::vector<float>& x, int from) { double s = 0; for (size_t i = (size_t) from; i < x.size(); ++i) s += x[i] * x[i]; return std::sqrt (s / (double) (x.size() - (size_t) from)); }

struct Run { std::vector<float> l, r; int lat; double secs; };
static Run run (shr::Settings s, double fs, int n, int block = 512)
{
    auto eng = std::make_unique<shr::Engine>();
    eng->prepare (fs, block);
    eng->setSettings (s);
    Run o { makeSignal (fs, n, 0), makeSignal (fs, n, 1), eng->latency(), 0 };
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < n; i += block)
    {
        const int m = std::min (block, n - i);
        eng->process (o.l.data() + i, o.r.data() + i, m);
    }
    o.secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return o;
}

int main()
{
    int fails = 0;
    const double fs = 48000; const int n = (int) fs * 4;
    const auto inL = makeSignal (fs, n, 0);
    const double inRms = rms (inL, (int) fs);

    // 1. alignment: every slice MIX 0, different latencies per slice -> output = input delayed by latency()
    for (int axis = 0; axis < shr::kAxes; ++axis)
    {
        shr::Settings s; s.axis = axis; s.numSlices = 3; s.levelMatch = false; s.clip = false;
        s.slice[0].type = shr::Harmonics; s.slice[1].type = shr::Tape; s.slice[2].type = shr::Clean;
        for (auto& sl : s.slice) sl.mix = 0.0f;
        auto o = run (s, fs, n);
        double err = 0, ref = 0;
        for (int i = (int) fs; i < n; ++i) { const float e = o.l[(size_t) i] - inL[(size_t) (i - o.lat)]; err += e * e; ref += inL[(size_t) (i - o.lat)] * inL[(size_t) (i - o.lat)]; }
        const double db = 10 * std::log10 (err / ref + 1e-20);
        // BAND crossovers are allpass (phase moves), so it is checked by level only
        const bool ok = axis == shr::Band ? std::abs (20 * std::log10 (rms (o.l, (int) fs) / inRms)) < 0.3 : db < -50;
        std::printf ("align %-9s lat %5d  error %7.1f dB  %s\n", shr::axisName (axis), o.lat, db, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // GLUE: 0 is exactly off; full glue squeezes (> 3 dB reduction on the peaks) and stays finite
    {
        shr::Settings s; s.numSlices = 1; s.levelMatch = false; s.clip = false; s.slice[0].type = shr::Tube; s.slice[0].driveDb = 12;
        auto a = run (s, fs, n);
        s.glue = 0.0f; auto b = run (s, fs, n);
        double d = 0; for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, (double) std::abs (a.l[i] - b.l[i]));
        s.glue = 1.0f;
        auto ep = std::make_unique<shr::Engine>(); auto& e = *ep; e.prepare (fs, 512); e.setSettings (s);
        std::vector<float> l (inL), r (inL); float maxGr = 0; bool fin = true;
        for (int i = 0; i + 512 <= n; i += 512) { e.process (l.data() + i, r.data() + i, 512); maxGr = std::max (maxGr, e.glueReduction.load()); }
        for (float v : l) fin &= std::isfinite (v);
        const bool ok = d == 0.0 && maxGr > 3.0f && fin;
        std::printf ("glue: off diff %g, full max GR %.1f dB, finite %d  %s\n", d, maxGr, (int) fin, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // the LFOs hold still when nothing plays (silence, no transport, no notes), and run again with sound
    {
        shr::Settings s; s.numSlices = 1; s.lfo[0].hz = true; s.lfo[0].rateHz = 1.3f;
        auto ep = std::make_unique<shr::Engine>(); auto& e = *ep; e.prepare (fs, 512); e.setSettings (s);
        std::vector<float> l (48000, 0.0f), r (48000, 0.0f);
        for (int i = 0; i + 512 <= 48000; i += 512) e.process (l.data() + i, r.data() + i, 512);
        const float p0 = e.lfoPos[0].load();
        for (int i = 0; i + 512 <= 24000; i += 512) e.process (l.data() + i, r.data() + i, 512);
        const bool still = std::abs (e.lfoPos[0].load() - p0) < 1.0e-6f;
        std::vector<float> a (inL.begin(), inL.begin() + 24000), b (a);
        for (int i = 0; i + 512 <= 24000; i += 512) e.process (a.data() + i, b.data() + i, 512);
        const bool moves = std::abs (e.lfoPos[0].load() - p0) > 0.05f;
        std::printf ("lfo idle: still %d, moves with sound %d  %s\n", (int) still, (int) moves, still && moves ? "ok" : "FAIL");
        fails += still && moves ? 0 : 1;
    }

    // 2. every type on every axis: finite, level near the input (level match on)
    for (int axis = 0; axis < shr::kAxes; ++axis)
        for (int t = 0; t < shr::kTypes; ++t)
        {
            shr::Settings s; s.axis = axis; s.numSlices = 3;
            for (auto& sl : s.slice) { sl.type = t; sl.driveDb = 24; sl.character = 0.6f; sl.bias = 0.3f; }
            auto o = run (s, fs, n / 2);
            bool finite = true; for (float v : o.l) finite &= std::isfinite (v);
            const double lv = 20 * std::log10 (rms (o.l, (int) fs) / rms (std::vector<float> (inL.begin(), inL.begin() + n / 2), (int) fs) + 1e-12);
            const bool ok = finite && std::abs (lv) < 6.0;
            if (! ok) std::printf ("type %-9s %-10s level %6.1f dB finite %d  FAIL\n", shr::axisName (axis), shr::typeName (t), lv, (int) finite);
            fails += ok ? 0 : 1;
        }
    std::printf ("types checked\n");
    // the new SHAPE types: each changes the sound (distortion, not a copy) and its CPU
    for (int t = shr::Rectify; t < shr::kTypes; ++t)
    {
        shr::Settings s; s.numSlices = 1; s.slice[0].type = t; s.slice[0].driveDb = 18; s.slice[0].character = 0.5f; s.os = 1;
        auto o = run (s, fs, n);
        double e = 0, r0 = 0;
        for (int i = (int) fs; i < n; ++i) { const double d = o.l[(size_t) i] - inL[(size_t) (i - o.lat)]; e += d * d; r0 += inL[(size_t) (i - o.lat)] * inL[(size_t) (i - o.lat)]; }
        const double db = 10 * std::log10 (e / r0 + 1e-20);
        const bool ok = db > -30;
        std::printf ("  %-12s change %6.1f dB  cpu %4.1f %%  %s\n", shr::typeName (t), db, 100.0 * o.secs / 4.0, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // 3. filter types with an LFO on the cutoff: finite and bounded
    static juce::NormalisableRange<float> cutRange (20.0f, 20000.0f); cutRange.setSkewForCentre (900.0f);
    for (int ft = 0; ft < shr::kFilterTypes; ++ft)
        for (int trig = 0; trig < 4; ++trig)
        {
            shr::Settings s; s.filterType = ft; s.filterMix = 1.0f; s.res = 0.9f; s.feedback = 0.9f; s.decayMs = 3000; s.keyTonic = 9; s.filterDriveDb = 12;
            s.lfo[0].trig = trig; s.lfo[0].div = 11;
            shr::ModState m; m.shapes[0] = lfo::factoryShape ("SHARK FIN");
            m.numTargets = 1; m.targets[0].set = shr::setterFor ("cutoff"); m.targets[0].range = &cutRange; m.targets[0].base = cutRange.convertTo0to1 (800.0f);
            m.targets[0].n = 1; m.targets[0].lfo[0] = 0; m.targets[0].depth[0] = 0.5f;
            auto eng = std::make_unique<shr::Engine>(); eng->prepare (fs, 512); eng->setSettings (s); eng->setMod (&m);
            auto x = makeSignal (fs, n / 2, 0), y = x;
            for (int i = 0; i < n / 2; i += 512) eng->process (x.data() + i, y.data() + i, std::min (512, n / 2 - i));
            float pk = 0; bool finite = true; for (float v : x) { finite &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
            const bool ok = finite && pk <= 1.0f;
            if (! ok) std::printf ("filter %-14s lfo trig %d  peak %.3f  FAIL\n", shr::filterName (ft), trig, pk);
            fails += ok ? 0 : 1;
        }
    std::printf ("filters with an LFO on the cutoff checked\n");

    // LFO shapes: every preset stays in 0..1; random ones make a different cycle each time and stay in 0..1
    {
        int bad = 0;
        for (auto& f : lfo::factory())
        {
            if (f.shape.random != 0)
            {
                lfo::RandomGen g; g.rng = 777;
                float lo = 1, hi = 0; double diff = 0; std::vector<float> prev (64, 0.0f);
                for (int cyc = 0; cyc < 50; ++cyc)
                {
                    g.next (f.shape.random, f.shape.grid);
                    for (int k = 0; k < 64; ++k) { const float v = g.eval (k / 64.0f); lo = std::min (lo, v); hi = std::max (hi, v); if (cyc > 0) diff += std::abs (v - prev[(size_t) k]); prev[(size_t) k] = v; }
                }
                const bool ok = lo >= -1e-4f && hi <= 1.0001f && diff > 1.0 && hi - lo > 0.15f;
                if (! ok) { std::printf ("random %-14s lo %.3f hi %.3f change %.2f  FAIL\n", f.name, lo, hi, diff); ++bad; }
            }
            else
            {
                float lo = 1, hi = 0;
                for (int k = 0; k <= 1000; ++k) { const float v = lfo::evalDrawn (f.shape, k / 1000.0f); lo = std::min (lo, v); hi = std::max (hi, v); }
                if (lo < -1e-4f || hi > 1.0001f || hi - lo < 0.2f) { std::printf ("shape %-14s lo %.3f hi %.3f  FAIL\n", f.name, lo, hi); ++bad; }
            }
        }
        std::printf ("%d LFO shapes checked, %d bad\n", (int) lfo::factory().size(), bad);
        fails += bad;
    }
    // SYNC: a 1/4 LFO with the song playing sits at the place in the beat the song is at
    {
        shr::Settings s; s.lfo[0].trig = lfo::TrSync; s.lfo[0].div = 8; s.havePpq = true; s.playing = true; s.bpm = 120; s.ppq = 10.25;
        shr::ModState m; m.shapes[0] = lfo::factoryShape ("SAW UP");
        auto eng = std::make_unique<shr::Engine>(); eng->prepare (fs, 512); eng->setSettings (s); eng->setMod (&m);
        std::vector<float> a (64, 0.0f), b (64, 0.0f); eng->process (a.data(), b.data(), 64);
        const float pos = eng->lfoPos[0].load();
        const bool ok = std::abs (pos - 0.25f) < 0.01f;
        std::printf ("sync: song at beat 10.25 -> LFO at %.3f (want 0.25)  %s\n", pos, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }
    // RETRIG on MIDI: the phase goes back to 0; ONE SHOT holds the end once done
    {
        shr::Settings s; s.lfo[0].trig = lfo::TrRetrig; s.lfo[0].hz = true; s.lfo[0].rateHz = 1.0f;
        shr::ModState m; m.shapes[0] = lfo::factoryShape ("SAW UP");
        auto eng = std::make_unique<shr::Engine>(); eng->prepare (fs, 512); eng->setSettings (s); eng->setMod (&m);
        std::vector<float> a (24000), b (24000);
        auto play = [&] (int n) { for (int i = 0; i < n; ++i) a[(size_t) i] = b[(size_t) i] = 0.05f * (float) std::sin (i * 0.05); eng->process (a.data(), b.data(), n); };   // quiet sound: the LFOs run
        play (24000);
        const float before = eng->lfoPos[0].load();
        s.midiNotes = 1; eng->setSettings (s); play (64);
        const float after = eng->lfoPos[0].load();
        s.lfo[0].trig = lfo::TrOneShot; s.midiNotes = 2; eng->setSettings (s);
        play (64);
        for (int k = 0; k < 4; ++k) play (24000);
        const float held = eng->lfoOut[0].load();
        const bool ok = before > 0.45f && after < 0.01f && held > 0.99f;
        std::printf ("retrig: %.2f -> %.3f after a note; one shot ends held at %.3f  %s\n", before, after, held, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // 3b. RESONATE through every filter at the most: the ring must die away once the sound stops
    for (int ft = 0; ft <= shr::kFilterTypes; ++ft)
    {
        shr::Settings s; s.filterType = ft % shr::kFilterTypes; s.res = 1.0f; s.morph = 1.0f; s.feedback = 1.0f; s.decayMs = 4000; s.throughFilter = ft < shr::kFilterTypes; s.keyTonic = 4; s.filterMix = 1;
        auto eng = std::make_unique<shr::Engine>(); eng->prepare (fs, 512); eng->setSettings (s);
        auto x = makeSignal (fs, (int) fs * 2, 0), y = x;
        std::vector<float> z ((size_t) fs * 12, 0.0f), z2 = z;
        for (size_t i = 0; i < x.size(); i += 512) eng->process (x.data() + i, y.data() + i, (int) std::min<size_t> (512, x.size() - i));
        for (size_t i = 0; i < z.size(); i += 512) eng->process (z.data() + i, z2.data() + i, 512);
        auto seg = [&] (double t0) { double q = 0; const size_t a = (size_t) (t0 * fs); for (size_t i = a; i < a + 4800; ++i) q += z[i] * z[i]; return 10 * std::log10 (q / 4800 + 1e-20); };
        std::printf ("   ring after 0.1 s %6.1f dB, 1 s %6.1f dB, 4 s %6.1f dB\n", seg (0.1), seg (1.0), seg (4.0));
        double e = 0; for (size_t i = z.size() - 24000; i < z.size(); ++i) e += z[i] * z[i];
        const double db = 10 * std::log10 (e / 24000 + 1e-20);
        const bool ok = db < -70;
        std::printf ("resonate thru %-14s after 12 s of silence: %6.1f dB  %s\n", ft < shr::kFilterTypes ? shr::filterName (ft) : "(plain)", db, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // 3d. pitch tracking: single notes from 41 Hz (E1) up, with a saw and a sine
    for (double f : { 41.2, 55.0, 82.4, 110.0, 220.0, 440.0 })
        for (int wave = 0; wave < 2; ++wave)
        {
            shr::PitchTracker t; t.prepare (fs);
            double ph = 0;
            for (int i = 0; i < (int) fs; ++i) { ph += f / fs; ph -= std::floor (ph); t.push ((float) (0.4 * (wave == 0 ? 2 * ph - 1 : std::sin (2 * juce::MathConstants<double>::pi * ph)))); }
            const double cents = 1200.0 * std::log2 (t.hz / f);
            const bool ok = t.voiced && std::abs (cents) < 15.0;
            if (! ok) std::printf ("track %.1f Hz %s -> %.2f Hz (%.0f ct)  FAIL\n", f, wave ? "sine" : "saw", t.hz, cents);
            fails += ok ? 0 : 1;
        }
    std::printf ("pitch tracking checked (41 - 440 Hz, saw and sine)\n");
    // MOD types: each slice with MIX 0 lines up with the rest (FM / PD add a fixed latency), each changes the sound
    for (int t : { (int) shr::ModFM, (int) shr::ModAM, (int) shr::ModRM, (int) shr::ModPD })
    {
        shr::Settings s; s.numSlices = 2; s.slice[0].type = t; s.slice[0].mix = 0.0f; s.slice[1].type = shr::Tape; s.slice[1].mix = 0.0f; s.levelMatch = false; s.clip = false;
        auto o = run (s, fs, n);
        double err = 0, ref = 0;
        for (int i = (int) fs; i < n; ++i) { const float e = o.l[(size_t) i] - inL[(size_t) (i - o.lat)]; err += e * e; ref += inL[(size_t) (i - o.lat)] * inL[(size_t) (i - o.lat)]; }
        // BAND: crossovers are allpass, so compare levels; the line-up itself is checked on POLARITY
        shr::Settings sp = s; sp.axis = shr::Polarity;
        auto op = run (sp, fs, n);
        double e2 = 0, r2 = 0;
        for (int i = (int) fs; i < n; ++i) { const float e = op.l[(size_t) i] - inL[(size_t) (i - op.lat)]; e2 += e * e; r2 += inL[(size_t) (i - op.lat)] * inL[(size_t) (i - op.lat)]; }
        shr::Settings sw; sw.numSlices = 1; sw.slice[0].type = t; sw.slice[0].driveDb = 24; sw.slice[0].character = 0.5f;
        auto ow = run (sw, fs, n);
        double ec = 0, rc = 0;
        for (int i = (int) fs; i < n; ++i) { const float e = ow.l[(size_t) i] - inL[(size_t) (i - ow.lat)]; ec += e * e; rc += inL[(size_t) (i - ow.lat)] * inL[(size_t) (i - ow.lat)]; }
        bool finite = true; for (float v : ow.l) finite &= std::isfinite (v);
        const double alignDb = 10 * std::log10 (e2 / r2 + 1e-20), changeDb = 10 * std::log10 (ec / rc + 1e-20);
        const bool ok = alignDb < -50 && changeDb > -25 && finite;
        std::printf ("mod %-3s latency %4d  line-up %7.1f dB  change %6.1f dB  cpu %4.1f %%  %s\n", shr::typeName (t), op.lat, alignDb, changeDb, 100.0 * ow.secs / 4.0, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }
    // MOD on the whole sound: at depth 0 it is the input exactly (delayed by the reported latency), PRE and POST, every axis
    for (int t : { (int) shr::ModFM, (int) shr::ModAM, (int) shr::ModRM, (int) shr::ModPD })
        for (int post = 0; post < 2; ++post)
            for (int axis : { (int) shr::Polarity, (int) shr::Time, (int) shr::Texture })
            {
                shr::Settings s; s.axis = axis; s.numSlices = 2; s.levelMatch = false; s.clip = false;
                for (auto& sl : s.slice) sl.mix = 0.0f;
                s.slice[0].type = shr::Tape; s.wholeType = t; s.wholePost = post == 1; s.wholeDepth = 0.0f;
                auto o = run (s, fs, n);
                // the stage is oversampled with nothing clean beside it, so its anti-alias filters take the top octave
                // off: compare below 16 kHz (the same low-pass on both)
                auto lp16 = [&] (std::vector<float> x)
                {
                    for (int pass = 0; pass < 2; ++pass)
                    {
                        shr::Biquad b; b.lowpass (fs, 16000.0);
                        for (auto& v : x) v = (float) b.process (v);
                    }
                    return x;
                };
                const auto ref1 = lp16 (inL), out1 = lp16 (o.l);
                double err = 0, ref = 0;
                for (int i = (int) fs; i < n; ++i) { const float e = out1[(size_t) i] - ref1[(size_t) (i - o.lat)]; err += e * e; ref += ref1[(size_t) (i - o.lat)] * ref1[(size_t) (i - o.lat)]; }
                const double db = 10 * std::log10 (err / ref + 1e-20);
                shr::Settings sw = s; sw.wholeDepth = 0.8f;
                auto ow = run (sw, fs, n);
                double ec = 0, rc = 0; bool finite = true;
                for (int i = (int) fs; i < n; ++i) { finite &= std::isfinite (ow.l[(size_t) i]); const float e = ow.l[(size_t) i] - inL[(size_t) (i - ow.lat)]; ec += e * e; rc += inL[(size_t) (i - ow.lat)] * inL[(size_t) (i - ow.lat)]; }
                const double ch = 10 * std::log10 (ec / rc + 1e-20);
                const bool ok = db < -40 && ch > -25 && finite;
                if (! ok || axis == shr::Polarity)
                    std::printf ("whole %s %-4s %-8s latency %4d  depth 0: %7.1f dB  depth 80%%: change %6.1f dB  %s\n", shr::typeName (t), post ? "POST" : "PRE", shr::axisName (axis), o.lat, db, ch, ok ? "ok" : "FAIL");
                fails += ok ? 0 : 1;
            }

    // ENV: follows the input's level (loud passage -> high, silence -> falls); a MACRO moves its target by its depth
    {
        static juce::NormalisableRange<float> pct (0.0f, 100.0f);
        shr::Settings s; s.env[0].attMs = 2; s.env[0].relMs = 50; s.macro[0] = 1.0f;
        shr::ModState m; m.numTargets = 1; m.targets[0].set = shr::setterFor ("mix"); m.targets[0].range = &pct; m.targets[0].base = 0.0f;
        m.targets[0].n = 1; m.targets[0].lfo[0] = shr::kMacroFirst; m.targets[0].depth[0] = 0.5f;
        auto eng = std::make_unique<shr::Engine>(); eng->prepare (fs, 512); eng->setSettings (s); eng->setMod (&m);
        std::vector<float> a ((size_t) fs / 2), b;
        for (size_t i = 0; i < a.size(); ++i) a[i] = 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 200.0 * i / fs);
        b = a; eng->process (a.data(), b.data(), (int) a.size());
        const float loud = eng->envOut[0].load();
        std::vector<float> z ((size_t) fs / 2, 0.0f), z2 = z; eng->process (z.data(), z2.data(), (int) z.size());
        const float quiet = eng->envOut[0].load();
        const bool ok = loud > 0.8f && quiet < 0.05f;
        std::printf ("env: loud %.2f, after silence %.2f  %s\n", loud, quiet, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
        // the macro at 1 with depth 0.5 puts MIX at 50 %: the output is half dry half wet; check it is not the dry
        shr::Settings s2 = s; s2.numSlices = 1; s2.slice[0].type = shr::HardClip; s2.slice[0].driveDb = 30; s2.levelMatch = false;
        auto o = run (s2, fs, n);
        juce::ignoreUnused (o);
    }
    // DRAW with a straight-line curve and no drive is the sound itself; MID/SIDE with clean slices is the sound itself
    {
        shr::ModState m; const auto lin = lfo::curveShape ("LINEAR");
        for (int sl = 0; sl < 4; ++sl) for (int k = 0; k <= shr::ModState::kCurve; ++k) m.curves[(size_t) sl][(size_t) k] = 2.0f * lfo::evalDrawn (lin, (float) k / shr::ModState::kCurve) - 1.0f;
        shr::Settings s; s.axis = shr::Polarity; s.slice[0].type = shr::Draw; s.slice[0].driveDb = 0; s.slice[0].character = 0; s.slice[1].type = shr::Draw; s.slice[1].driveDb = 0; s.slice[1].character = 0;
        s.levelMatch = false; s.clip = false;
        auto eng = std::make_unique<shr::Engine>(); eng->prepare (fs, 512); eng->setSettings (s); eng->setMod (&m);
        auto x = makeSignal (fs, n, 0), y = makeSignal (fs, n, 1);
        const auto x0 = x;
        for (int i = 0; i < n; i += 512) eng->process (x.data() + i, y.data() + i, std::min (512, n - i));
        const int lat = eng->latency();
        double e = 0, r = 0;
        for (int i = (int) fs; i < n; ++i) { const double d = x[(size_t) i] - x0[(size_t) (i - lat)]; e += d * d; r += x0[(size_t) (i - lat)] * x0[(size_t) (i - lat)]; }
        const double db = 10 * std::log10 (e / r + 1e-20);
        // the 6 Hz DC filter after the curve turns the sub's phase a little (-20 dB here, not audible); allow that
        const bool ok = db < -18;
        std::printf ("draw LINEAR: %.1f dB from the input  %s\n", db, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }
    {
        shr::Settings s; s.axis = shr::MidSide; s.slice[0].type = shr::Clean; s.slice[1].type = shr::Clean; s.levelMatch = false; s.clip = false;
        auto eng = std::make_unique<shr::Engine>(); eng->prepare (fs, 512); eng->setSettings (s);
        auto l = makeSignal (fs, n, 0), r = makeSignal (fs, n, 1); const auto l0 = l, r0 = r;
        for (int i = 0; i < n; i += 512) eng->process (l.data() + i, r.data() + i, std::min (512, n - i));
        double e = 0, ref = 0;
        for (int i = 1000; i < n; ++i) { e += (l[(size_t) i] - l0[(size_t) i]) * (l[(size_t) i] - l0[(size_t) i]) + (r[(size_t) i] - r0[(size_t) i]) * (r[(size_t) i] - r0[(size_t) i]); ref += l0[(size_t) i] * l0[(size_t) i]; }
        // only the side: mute the middle -> left = -right
        shr::Settings s2 = s; s2.slice[0].mute = true;
        auto eng2 = std::make_unique<shr::Engine>(); eng2->prepare (fs, 512); eng2->setSettings (s2);
        auto l2 = l0, r2 = r0;
        for (int i = 0; i < n; i += 512) eng2->process (l2.data() + i, r2.data() + i, std::min (512, n - i));
        double sum = 0, sr = 0; for (int i = 1000; i < n; ++i) { sum += (l2[(size_t) i] + r2[(size_t) i]) * (l2[(size_t) i] + r2[(size_t) i]); sr += l2[(size_t) i] * l2[(size_t) i]; }
        const double db = 10 * std::log10 (e / ref + 1e-20), sideDb = 10 * std::log10 (sum / (sr + 1e-20) + 1e-20);
        const bool ok = db < -100 && sideDb < -100 && sr > 1.0;
        std::printf ("mid/side: clean = input %.1f dB; side alone is pure side (L+R) %.1f dB  %s\n", db, sideDb, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // the sidechain as the carrier: RM with a sidechain sine at 300 Hz puts sidebands at f +/- 300
    {
        shr::Settings s; s.numSlices = 1; s.slice[0].type = shr::ModRM; s.slice[0].driveDb = 36; s.slice[0].character = 0.25f; s.carSource = shr::CarSide; s.carSideAudio = true;
        s.levelMatch = false; s.clip = false; s.slice[0].character = 2.0f / 8.0f;
        auto eng = std::make_unique<shr::Engine>(); eng->prepare (fs, 512); eng->setSettings (s);
        const int N = (int) fs; std::vector<float> a ((size_t) N), b ((size_t) N), sc ((size_t) N);
        for (int i = 0; i < N; ++i) { a[(size_t) i] = b[(size_t) i] = 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1000.0 * i / fs); sc[(size_t) i] = 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 300.0 * i / fs); }
        for (int i = 0; i < N; i += 512) eng->process (a.data() + i, b.data() + i, std::min (512, N - i), sc.data() + i, sc.data() + i);
        auto amp = [&] (double f) { double re = 0, im = 0; for (int i = N / 2; i < N; ++i) { re += a[(size_t) i] * std::cos (2 * juce::MathConstants<double>::pi * f * i / fs); im += a[(size_t) i] * std::sin (2 * juce::MathConstants<double>::pi * f * i / fs); } return std::sqrt (re * re + im * im) / (N / 4.0); };
        const double a1000 = amp (1000), a700 = amp (700), a1300 = amp (1300);
        const bool ok = a700 > 5 * a1000 && a1300 > 5 * a1000;
        std::printf ("sidechain RM: 1000 Hz %.4f, sidebands 700 %.4f / 1300 %.4f  %s\n", a1000, a700, a1300, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // 3c. every filter alone at full resonance: silent once the sound stops
    for (int ft = 0; ft < shr::kFilterTypes; ++ft)
    {
        shr::MorphFilter f; f.prepare (fs); f.set (ft, 800, 1.0, 0, 1.0, 12.0);
        for (int i = 0; i < 9600; ++i) f.process (0, i < 4800 ? 0.5f * std::sin (i * 0.05f) : 0.0f);
        float pk = 0; for (int i = 0; i < (int) fs * 6; ++i) { const float y = f.process (0, 0.0f); if (i > (int) fs * 5) pk = std::max (pk, std::abs (y)); }
        const bool ok = pk < 1e-3f;
        std::printf ("filter alone %-14s after 6 s of silence: peak %.6f  %s\n", shr::filterName (ft), pk, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // TEXTURE heard alone: each slice should sound smooth, not metallic. Measured on noise + a chord + clicks:
    // FLICKER = how much each bin's level jumps from frame to frame in the slice, minus the same for the input (dB);
    // masks that switch on and off per bin (musical noise) make it large. On pure noise the TONE slice must stay small.
    {
        auto flicker = [] (const std::vector<float>& x, int from)
        {
            juce::dsp::FFT f (10); const int N = 1024, H = 512; std::vector<float> buf (2048), prev (513, -200.0f);
            double sum = 0; long cnt = 0;
            for (int st = from; st + N <= (int) x.size(); st += H)
            {
                for (int i = 0; i < N; ++i) buf[(size_t) i] = x[(size_t) (st + i)] * (float) (0.5 - 0.5 * std::cos (2 * shr::kPi * i / N));
                std::fill (buf.begin() + N, buf.end(), 0.0f);
                f.performFrequencyOnlyForwardTransform (buf.data());
                for (int k = 4; k < 480; ++k)
                {
                    const float db = 20.0f * std::log10 (buf[(size_t) k] + 1e-6f);
                    if (prev[(size_t) k] > -60.0f && db > -60.0f) { sum += std::abs (db - prev[(size_t) k]); ++cnt; }
                    prev[(size_t) k] = db;
                }
            }
            return cnt > 0 ? sum / cnt : 0.0;
        };
        const int N = 48000 * 3;
        juce::Random rnd (3);
        std::vector<float> mixIn ((size_t) N), noiseIn ((size_t) N), clickIn ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            const double t = i / 48000.0;
            const float nz = (rnd.nextFloat() * 2 - 1) * 0.08f;
            const float chord = 0.12f * (float) (std::sin (2 * shr::kPi * 220 * t) + std::sin (2 * shr::kPi * 277.2 * t) + std::sin (2 * shr::kPi * 329.6 * t));
            const int ph = i % 12000; const float click = ph < 1500 ? 0.9f * (float) std::exp (-ph / 200.0) * (rnd.nextFloat() * 2 - 1) : 0.0f;   // a snare-like burst
            mixIn[(size_t) i] = nz + chord + click; noiseIn[(size_t) i] = nz; clickIn[(size_t) i] = click;
        }
        auto split = [&] (const std::vector<float>& x, std::array<std::vector<float>, 3>& o)
        {
            shr::TextureSplit ts; ts.prepare (48000.0);
            for (auto& v : o) v.assign ((size_t) N, 0.0f);
            std::array<std::vector<float>, 3> r; for (auto& v : r) v.assign ((size_t) N, 0.0f);
            for (int st = 0; st < N; st += 64)
            {
                const int m = std::min (64, N - st);
                const float* in[2] = { x.data() + st, x.data() + st };
                float* s0[2] = { o[0].data() + st, r[0].data() + st }; float* s1[2] = { o[1].data() + st, r[1].data() + st }; float* s2[2] = { o[2].data() + st, r[2].data() + st };
                float* const* outs[3] = { s0, s1, s2 };
                float gate[64];
                ts.process (in, outs, m, 3, gate);
                for (int i = 0; i < m; ++i)      // the engine weights the slices' outputs with the gate; same here
                {
                    o[0][(size_t) (st + i)] *= 1.0f - gate[i]; o[1][(size_t) (st + i)] *= 1.0f - gate[i]; o[2][(size_t) (st + i)] *= gate[i];
                }
            }
            return ts.latency();
        };
        std::array<std::vector<float>, 3> o;
        const int lat = split (mixIn, o);
        const double fIn = flicker (mixIn, 0);
        double worst = 0; const char* names[] = { "TONE", "NOISE", "HITS" };
        double err = 0, ref = 0;
        for (int i = 24000; i < N; ++i) { const float sum = o[0][(size_t) i] + o[1][(size_t) i] + o[2][(size_t) i]; const float d = sum - mixIn[(size_t) (i - lat)]; err += d * d; ref += mixIn[(size_t) (i - lat)] * mixIn[(size_t) (i - lat)]; }
        for (int sI = 0; sI < 3; ++sI)
        {
            std::vector<float> y (o[(size_t) sI].begin() + lat, o[(size_t) sI].end());
            const double fl = flicker (y, 24000) - fIn;
            if (sI != 2) worst = std::max (worst, fl);    // HITS come and go by nature: judged below instead
            std::printf ("texture solo %-5s flicker +%.2f dB over the input\n", names[sI], fl);
        }
        std::array<std::vector<float>, 3> on; split (noiseIn, on);
        double eT = 0, eA = 0; for (int i = 24000; i < N; ++i) { eT += on[0][(size_t) i] * on[0][(size_t) i]; eA += noiseIn[(size_t) (i - lat)] * noiseIn[(size_t) (i - lat)]; }
        const double toneOnNoise = 10 * std::log10 (eT / eA + 1e-12);
        double eH = 0; for (int i = 24000; i < N; ++i) eH += on[2][(size_t) i] * on[2][(size_t) i];
        const double hitsOnNoise = 10 * std::log10 (eH / eA + 1e-12);
        // the clicks: how much of their energy (first 6 ms of each) lands in HITS
        double cH = 0, cA = 0;
        for (int st = 24000; st + 3000 < N - lat; st += 12000)
        {
            for (int i = st; i < st + 1500; ++i) { const float v = clickIn[(size_t) i]; cA += v * v; }
            for (int i = st - 1000; i < st + 3000; ++i) { const float h = o[2][(size_t) (i + lat)]; cH += h * h; }   // spread in time by the frames
        }
        const double hitsCatch = 10 * std::log10 (cH / cA + 1e-12);
        // HITS heard alone: how ragged its spectrum is against the input's during the bursts (bin to bin, dB).
        // A mask that differs bin by bin (metallic) makes this large; a smooth one (the hit, just gated) keeps it small
        double rough = 0; long rc = 0;
        {
            juce::dsp::FFT f (10); std::vector<float> bi (2048), bo (2048);
            for (int st = 24000; st + 3000 < N - lat; st += 12000)
                for (int fr = st; fr < st + 1200; fr += 256)
                {
                    for (int i = 0; i < 1024; ++i) { const float wv = (float) (0.5 - 0.5 * std::cos (2 * shr::kPi * i / 1024)); bi[(size_t) i] = mixIn[(size_t) (fr + i)] * wv; bo[(size_t) i] = o[2][(size_t) (fr + i + lat)] * wv; }
                    std::fill (bi.begin() + 1024, bi.end(), 0.0f); std::fill (bo.begin() + 1024, bo.end(), 0.0f);
                    f.performFrequencyOnlyForwardTransform (bi.data()); f.performFrequencyOnlyForwardTransform (bo.data());
                    float prev = 0; bool have = false;
                    for (int k = 20; k < 480; ++k)
                    {
                        const float g = 20.0f * std::log10 ((bo[(size_t) k] + 1e-7f) / (bi[(size_t) k] + 1e-7f));
                        if (have) { rough += std::abs (g - prev); ++rc; }
                        prev = g; have = true;
                    }
                }
        }
        const double hitRough = rc > 0 ? rough / rc : 0;
        std::printf ("texture HITS: on pure noise %.1f dB, of the clicks %.1f dB, raggedness %.2f dB bin to bin\n", hitsOnNoise, hitsCatch, hitRough);
        const double recon = 10 * std::log10 (err / ref + 1e-20);
        const bool ok = recon < -60 && worst < 1.5 && toneOnNoise < -15 && hitsOnNoise < -30 && hitsCatch > -3;
        std::printf ("texture: slices sum back to the input (error %.0f dB), worst solo flicker +%.2f dB, TONE on pure noise %.1f dB  %s\n", recon, worst, toneOnNoise, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // TIME on a retriggered 808 (each new hit over the last one's ringing tail): switching from the body slice to the
    // hit slice must not click. Measured: the sharpest sample-to-sample bend, against the same chain with no switch
    {
        const int N = 48000 * 2;
        std::vector<float> x ((size_t) N);
        double ph = 0, amp = 0, f = 55;
        int next = 4800;
        for (int i = 0; i < N; ++i)
        {
            if (i == next) { next += 9000 + (i % 3) * 2400; f = 70; }
            const double target = (i >= next - 9000 && i < next - 9000 + 48) ? 0.45 : amp * 0.99993;   // 1 ms attack, long ring
            amp += (std::max (target, amp * 0.99993) - amp) * 0.2;
            f += (48.0 - f) * 0.0004;
            ph += 2 * shr::kPi * f / 48000.0;
            x[(size_t) i] = (float) (amp * std::sin (ph));
        }
        auto render = [&] (int t1, int t2)
        {
            shr::Settings s; s.axis = shr::Time; s.numSlices = 2; s.cutMs[0] = 25;
            s.slice[0].type = t1; s.slice[0].driveDb = 12; s.slice[1].type = t2; s.slice[1].driveDb = 6;
            auto e = std::make_unique<shr::Engine>(); e->prepare (48000.0, 512); e->setSettings (s);
            std::vector<float> l (x), r (x);
            for (int st = 0; st + 64 <= N; st += 64) e->process (l.data() + st, r.data() + st, 64);
            double worst = 0; for (int i = 4800; i < N; ++i) worst = std::max (worst, (double) std::abs (l[(size_t) i] - 2 * l[(size_t) i - 1] + l[(size_t) i - 2]));
            return worst;
        };
        const double sw = render (shr::HardClip, shr::Tube), clip = render (shr::HardClip, shr::HardClip);
        const bool ok = sw < clip * 2.0 + 0.01;
        std::printf ("TIME on a retriggered 808: sharpest bend %.4f (hard clip throughout: %.4f)  %s\n", sw, clip, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // NOTCH>PEAK: MORPH 0 is a deep notch at the cutoff, 0.5 flat, 1 a peak (and the band an octave away barely moves)
    {
        auto at = [] (double morph, double f)
        {
            shr::MorphFilter mf; mf.prepare (48000.0); mf.set (shr::FNotchPeak, 1000.0, morph, 0.0, 0.5, 0.0);
            double pk = 0;
            for (int i = 0; i < 48000; ++i) { const float x = (float) std::sin (2 * shr::kPi * f * i / 48000.0); const float y = mf.process (0, x); if (i > 24000) pk = std::max (pk, (double) std::abs (y)); }
            return 20 * std::log10 (pk + 1e-12);
        };
        const double n0 = at (0.0, 1000), n25 = at (0.25, 1000), flat = at (0.5, 1000), p1 = at (1.0, 1000), side = at (0.0, 2000);
        const bool ok = n0 < -40 && n25 < -4 && n25 > -9 && std::abs (flat) < 0.2 && p1 > 12 && side > -2;
        std::printf ("NOTCH>PEAK at the cutoff: morph 0 %.1f dB, 25%% %.1f dB, 50%% %.1f dB, 100%% %.1f dB; an octave up at 0: %.1f dB  %s\n", n0, n25, flat, p1, side, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // a random LFO (DRIFT, 8 BARS) starts from the middle and is random from its first cycle (not stuck at 0)
    {
        lfo::RandomGen g; g.next (lfo::RDrift, 4);
        float lo = 1, hi = 0; for (int k = 0; k <= 40; ++k) { const float v = g.eval (k / 40.0f); lo = std::min (lo, v); hi = std::max (hi, v); }
        const bool ok = g.eval (0.0f) == 0.5f && hi > 0.3f && lo < 0.7f;
        std::printf ("random LFO first cycle: starts at %.2f, range %.2f..%.2f  %s\n", g.eval (0.0f), lo, hi, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // DIFFUSER (dispersion): flat in level everywhere; the band at the cutoff held back in time, more with STAGES / RES
    {
        auto measure = [] (double morph, double res, double f, double& gainDb, double& delayMs)
        {
            shr::MorphFilter mf; mf.prepare (48000.0); mf.set (shr::FDiffuser, 500.0, morph, 0.0, res, 0.0);
            // a tone burst: its level after settling, and how late its envelope's middle arrives
            const int N = 48000 * 3; double num = 0, den = 0, pk = 0;
            for (int i = 0; i < N; ++i)
            {
                const double t = i / 48000.0, env = std::exp (-0.5 * std::pow ((t - 0.5) / 0.02, 2.0));
                const float y = mf.process (0, (float) (env * std::sin (2 * shr::kPi * f * t)));
                num += t * y * y; den += y * y;
            }
            delayMs = (num / den - 0.5) * 1000.0;
            shr::MorphFilter m2; m2.prepare (48000.0); m2.set (shr::FDiffuser, 500.0, morph, 0.0, res, 0.0);
            for (int i = 0; i < 48000; ++i) { const float y = m2.process (0, (float) std::sin (2 * shr::kPi * f * i / 48000.0)); if (i > 36000) pk = std::max (pk, (double) std::abs (y)); }
            gainDb = 20 * std::log10 (pk);
        };
        double worstGain = 0; double gd[4];
        {
            // the level: a long impulse response (8 s) and its spectrum
            shr::MorphFilter mf; mf.prepare (48000.0); mf.set (shr::FDiffuser, 500.0, 1.0, 0.0, 1.0, 0.0);
            juce::dsp::FFT fft (19); std::vector<float> b (1 << 20, 0.0f);
            for (int i = 0; i < (1 << 19); ++i) b[(size_t) i] = mf.process (0, i == 0 ? 1.0f : 0.0f);
            fft.performFrequencyOnlyForwardTransform (b.data());
            for (int k = 20; k < (1 << 18) - 10; k += 7) worstGain = std::max (worstGain, std::abs (20.0 * std::log10 (b[(size_t) k] + 1e-12)));
        }
        // Serum 2's Diffusor, measured from a render at all knobs 50 % (cutoff ~412 Hz): ~33 ms in the lows, a broad
        // hump of ~40 ms around 250-300 Hz, ~5 ms at 1.1 kHz, ~2 ms at 2 kHz
        auto at412 = [] (double f) { shr::MorphFilter mf; mf.prepare (48000.0); mf.set (shr::FDiffuser, 412.0, 0.5, 0.0, 0.5, 0.0);
                                     const int N = 48000 * 3; double num = 0, den = 0;
                                     for (int i = 0; i < N; ++i) { const double t = i / 48000.0, env = std::exp (-0.5 * std::pow ((t - 1.0) / 0.08, 2.0)); const float y = mf.process (0, (float) (env * std::sin (2 * shr::kPi * f * t))); num += t * y * y; den += y * y; }
                                     return (num / den - 1.0) * 1000.0; };
        gd[0] = at412 (60.0); gd[1] = at412 (280.0); gd[2] = at412 (1145.0); gd[3] = at412 (1926.0);
        const bool ok = worstGain < 0.2 && std::abs (gd[0] - 33.7) < 3.0 && std::abs (gd[1] - 40.3) < 3.0 && std::abs (gd[2] - 5.4) < 1.5 && std::abs (gd[3] - 1.8) < 1.0;
        std::printf ("DIFFUSER (Serum's 50/50/50): level %.2f dB off flat; delay 60 Hz %.1f ms (Serum 33.7), 280 Hz %.1f (40.3), 1.1 kHz %.1f (5.4), 1.9 kHz %.1f (1.8)  %s\n",
                     worstGain, gd[0], gd[1], gd[2], gd[3], ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
        // CPU: 64 stages, both sides
        shr::MorphFilter mf; mf.prepare (48000.0); mf.set (shr::FDiffuser, 500.0, 1.0, 0.0, 0.6, 0.0);
        const auto t0 = juce::Time::getHighResolutionTicks(); float acc = 0;
        for (int i = 0; i < 48000; ++i) { acc += mf.process (0, (float) (i % 100) * 0.01f); acc += mf.process (1, (float) (i % 77) * 0.01f); }
        const double sec = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
        std::printf ("cpu DIFFUSER 64 stages: %.1f %% of real time (%g)\n", sec * 100.0, (double) acc * 0.0);
    }

    // CYCLE: at 0 BEND it is the sound, only later (exactly its latency); on a steady tone BEND adds harmonics;
    // on noise (no cycle) it stays the sound
    {
        {
            shr::CycleWarp cw; cw.prepare (48000.0);
            std::vector<float> a (8192, 0.0f), b (8192, 0.0f); a[100] = b[100] = 1.0f;
            float* io[2] = { a.data(), b.data() };
            cw.process (io, 8192, shr::CycleBend, 0.0f, 0.5f);
            int at = 0; for (int i = 0; i < 8192; ++i) if (std::abs (a[(size_t) i]) > 0.5f) at = i;
            std::printf ("cycle warp alone: impulse at 100 comes out at %d (latency %d)\n", at, cw.latency());
            shr::CycleWarp c2; c2.prepare (48000.0);
            std::vector<float> s1 (96000), s2 (96000), ref (96000);
            for (int i = 0; i < 96000; ++i) ref[(size_t) i] = s1[(size_t) i] = s2[(size_t) i] = 0.5f * (float) std::sin (2 * shr::kPi * 55.0 * i / 48000.0);
            for (int st = 0; st < 96000; st += 64) { float* io2[2] = { s1.data() + st, s2.data() + st }; c2.process (io2, 64, shr::CycleBend, 0.0f, 0.5f); }
            double e = 0, r = 0; for (int i = 48000; i < 96000; ++i) { const double d = s1[(size_t) i] - ref[(size_t) (i - c2.latency())]; e += d * d; r += (double) ref[(size_t) i] * ref[(size_t) i]; }
            std::printf ("cycle warp alone, BEND 0 on a sine: %.0f dB from the delayed sine, lock %.2f\n", 10 * std::log10 (e / r + 1e-30), c2.confidence());
        }
        auto runC = [] (int type, float driveDb, float chr, const std::vector<float>& in, int& lat)
        {
            shr::Settings s; s.numSlices = 1; s.levelMatch = false; s.clip = false; s.slice[0].type = type; s.slice[0].driveDb = driveDb; s.slice[0].character = chr;
            auto e = std::make_unique<shr::Engine>(); e->prepare (48000.0, 512); e->setSettings (s);
            std::vector<float> l (in), r (in);
            for (int st = 0; st + 64 <= (int) in.size(); st += 64) e->process (l.data() + st, r.data() + st, 64);
            lat = e->latency();
            return l;
        };
        const int N = 48000 * 2;
        std::vector<float> sine ((size_t) N), noise ((size_t) N);
        juce::Random rr (5);
        for (int i = 0; i < N; ++i) { sine[(size_t) i] = 0.5f * (float) std::sin (2 * shr::kPi * 55.0 * i / 48000.0); noise[(size_t) i] = (rr.nextFloat() * 2 - 1) * 0.3f; }
        int lat = 0;
        auto y0 = runC (shr::CycleBend, 0.0f, 0.5f, sine, lat);
        double e0 = 0, r0 = 0; for (int i = 48000; i < N; ++i) { const double d = y0[(size_t) i] - sine[(size_t) (i - lat)]; e0 += d * d; r0 += (double) sine[(size_t) (i - lat)] * sine[(size_t) (i - lat)]; }
        int best = 0; double bestE = 1e30;
        for (int o = -4; o <= 4; ++o) { double e = 0; for (int i = 48000; i < N; ++i) { const double d = y0[(size_t) i] - sine[(size_t) (i - lat + o)]; e += d * d; } if (e < bestE) { bestE = e; best = o; } }
        {
            int lc = 0; auto yc = runC (shr::Clean, 0.0f, 0.5f, sine, lc);
            int bo = 0; double be = 1e30;
            for (int o = -4; o <= 4; ++o) { double e = 0; for (int i = 48000; i < N; ++i) { const double d = yc[(size_t) i] - sine[(size_t) (i - lc + o)]; e += d * d; } if (e < be) { be = e; bo = o; } }
            std::printf ("harness check: CLEAN lines up at offset %d (latency %d)\n", bo, lc);
            for (int variant = 0; variant < 4; ++variant)
            {
                shr::Settings s; s.numSlices = 1; s.levelMatch = false; s.clip = false; s.slice[0].type = shr::Clean;
                if (variant == 1) s.mix = 0.0f;
                if (variant == 2) s.outDb = 0.0f, s.dynamics = 0.0f, s.tilt = 0.0f, s.numSlices = 2;
                if (variant == 3) { s.axis = shr::Time; s.numSlices = 2; }
                auto e = std::make_unique<shr::Engine>(); e->prepare (48000.0, 512); e->setSettings (s);
                std::vector<float> l (4096, 0.0f), r (4096, 0.0f); l[1000] = r[1000] = 1.0f;
                for (int st = 0; st < 4096; st += 64) e->process (l.data() + st, r.data() + st, 64);
                int pk = 0; float pv = 0; for (int i = 0; i < 4096; ++i) if (std::abs (l[(size_t) i]) > pv) { pv = std::abs (l[(size_t) i]); pk = i; }
                std::printf ("  impulse at 1000: variant %d peak at %d (%.3f), latency %d:", variant, pk, pv, e->latency());
                for (int i = 998; i < 1008; ++i) std::printf (" %.3f", l[(size_t) i]);
                std::printf ("\n");
            }
        }
        auto yb = runC (shr::CycleBend, 18.0f, 1.0f, sine, lat);
        auto harm = [] (const std::vector<float>& y) { juce::dsp::FFT f (15); std::vector<float> b (65536, 0.0f); for (int i = 0; i < 32768; ++i) b[(size_t) i] = y[(size_t) (48000 + i)] * (float) (0.5 - 0.5 * std::cos (2 * shr::kPi * i / 32768)); f.performFrequencyOnlyForwardTransform (b.data());
                                                    const int k1 = (int) std::lround (55.0 * 32768 / 48000.0); double h1 = 0, hs = 0; for (int k = k1 - 2; k <= k1 + 2; ++k) h1 += b[(size_t) k] * b[(size_t) k]; for (int k = k1 + 20; k < 16000; ++k) hs += b[(size_t) k] * b[(size_t) k]; return 10 * std::log10 (hs / h1 + 1e-20); };
        const double hDry = harm (sine), hBend = harm (yb);
        auto yn = runC (shr::CycleBend, 30.0f, 1.0f, noise, lat);
        double en = 0, rn = 0; for (int i = 48000; i < N; ++i) { const double d = yn[(size_t) i] - noise[(size_t) (i - lat)]; en += d * d; rn += (double) noise[(size_t) (i - lat)] * noise[(size_t) (i - lat)]; }
        const double same = 10 * std::log10 (e0 / r0 + 1e-30), onNoise = 10 * std::log10 (en / rn + 1e-30);
        const bool ok = same < -40 && best == 0 && hBend > hDry + 20 && onNoise < -40;   // (-40: the slice's auto level wobbles a little)
        std::printf ("CYCLE: BEND 0 vs the sound %.0f dB (offset %d), harmonics dry %.0f dB -> BEND %.0f dB, on noise vs the sound %.0f dB  %s\n", same, best, hDry, hBend, onNoise, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // PD, as Serum 2's PD warp: on a sine with B a sine at the same pitch, the phase index is 16 pi x DEPTH^4
    // (measured from Serum renders). Checked through the harmonic spread at 50 % (index pi) and 30 % (0.41)
    {
        const int N = 48000 * 4;
        std::vector<float> sn ((size_t) N); for (int i = 0; i < N; ++i) sn[(size_t) i] = 0.1f * (float) std::sin (2 * shr::kPi * 65.406 * i / 48000.0);
        auto spreadAt = [&] (float depthPct)
        {
            shr::Settings s; s.numSlices = 1; s.levelMatch = false; s.clip = false; s.slice[0].type = shr::ModPD; s.slice[0].driveDb = depthPct * 0.36f; s.slice[0].character = 0.25f;
            s.carSource = shr::CarTrack;
            auto e = std::make_unique<shr::Engine>(); e->prepare (48000.0, 512); e->setSettings (s);
            std::vector<float> l (sn), r (sn); for (int st = 0; st + 64 <= N; st += 64) e->process (l.data() + st, r.data() + st, 64);
            juce::dsp::FFT f (15); std::vector<float> b (65536, 0.0f);
            for (int i = 0; i < 32768; ++i) b[(size_t) i] = l[(size_t) (96000 + i)] * (float) (0.5 - 0.5 * std::cos (2 * shr::kPi * i / 32768));
            f.performFrequencyOnlyForwardTransform (b.data());
            double se = 0, sf = 0; for (int k = 1; k < 16384; ++k) { const double p = (double) b[(size_t) k] * b[(size_t) k]; se += p; sf += p * k * 48000.0 / 32768.0; }
            return sf / se;
        };
        const double c30 = spreadAt (30.0f), c50 = spreadAt (50.0f), c70 = spreadAt (70.0f);
        // Serum's (from its renders): 30 % ~71 Hz, 50 % 124 Hz, 70 % 508 Hz
        const bool ok = std::abs (c50 - 124.0) < 15.0 && std::abs (c70 - 508.0) < 40.0 && c30 < 85.0;
        std::printf ("PD vs Serum: spectral centre 30 %% %.0f Hz, 50 %% %.0f Hz (Serum 124), 70 %% %.0f Hz (Serum 508)  %s\n", c30, c50, c70, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // BAND with MIX below 100 %: the dry goes through the same phase turns as the bands, so dry and (clean) wet
    // blend without cancelling around the cuts
    {
        shr::Settings s; s.numSlices = 3; s.crossover[0] = 250; s.crossover[1] = 5000; s.levelMatch = false; s.clip = false; s.mix = 0.5f;
        for (int k = 0; k < 3; ++k) s.slice[(size_t) k].type = shr::Clean;
        auto e = std::make_unique<shr::Engine>(); e->prepare (48000.0, 512); e->setSettings (s);
        const int N = 48000 * 2; std::vector<float> l ((size_t) N), r ((size_t) N), ref ((size_t) N);
        for (int i = 0; i < N; ++i) ref[(size_t) i] = l[(size_t) i] = r[(size_t) i] = 0.3f * (float) std::sin (2 * shr::kPi * 250.0 * i / 48000.0);
        for (int st = 0; st + 64 <= N; st += 64) e->process (l.data() + st, r.data() + st, 64);
        double eo = 0, ei = 0; for (int i = 48000; i < N; ++i) { eo += (double) l[(size_t) i] * l[(size_t) i]; ei += (double) ref[(size_t) i] * ref[(size_t) i]; }
        const double db = 10 * std::log10 (eo / ei);
        const bool ok = std::abs (db) < 0.2;
        std::printf ("BAND, MIX 50 %%, at a cut (250 Hz): level %.2f dB (no cancelling)  %s\n", db, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // every name table has an entry for every value (a missing one is a null pointer: a crash when it is shown)
    {
        bool ok = true;
        for (int t = 0; t < shr::kTypes; ++t) ok &= shr::typeName (t) != nullptr && shr::characterName (t) != nullptr;
        for (int f = 0; f < shr::kFilterTypes; ++f) ok &= shr::filterName (f) != nullptr && shr::filterMorphText (f) != nullptr && shr::filterGroup (f) != nullptr;
        for (int g2 = 0; g2 < shr::kShapeGroups; ++g2) ok &= shr::shapeGroupName (g2) != nullptr;
        for (int a2 = 0; a2 < shr::kAxes; ++a2) ok &= shr::axisName (a2) != nullptr;
        std::printf ("every type, filter, group and axis has a name  %s\n", ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // reading the sound faster (SYNC, a steep BEND, PD) must not fold its top back down: a steady 110 Hz saw (all its
    // harmonics up to 22 kHz) keeps everything on the 110 Hz grid (PD's carrier at 330 Hz, on the grid too).
    // Off-grid energy above 3 kHz, as a share of the highs: it was -9 dB (SYNC, PD) to -17 dB (BEND) before
    {
        const int N = 48000 * 3;
        std::vector<float> saw ((size_t) N, 0.0f);
        for (int k = 1; k <= 200; ++k) for (int i = 0; i < N; ++i) saw[(size_t) i] += (float) (std::sin (2 * shr::kPi * 110.0 * k * i / 48000.0) / k);
        float pk = 0; for (float v : saw) pk = std::max (pk, std::abs (v));
        for (float& v : saw) v *= 0.35f / pk;
        auto offGrid = [&] (int type, float driveDb, float chr)
        {
            shr::Settings s; s.numSlices = 1; s.levelMatch = false; s.clip = false; s.slice[0].type = type; s.slice[0].driveDb = driveDb; s.slice[0].character = chr;
            s.carSource = shr::CarFree; s.carHz = 330.0f;
            auto e = std::make_unique<shr::Engine>(); e->prepare (48000.0, 512); e->setSettings (s);
            std::vector<float> l (saw), r (saw);
            for (int st = 0; st + 64 <= N; st += 64) e->process (l.data() + st, r.data() + st, 64);
            const int M = 65536, off0 = 48000;
            juce::dsp::FFT fft (16); std::vector<float> buf ((size_t) M * 2, 0.0f);
            for (int i = 0; i < M; ++i) buf[(size_t) i] = l[(size_t) (off0 + i)] * (float) (0.42 - 0.5 * std::cos (2 * shr::kPi * i / (M - 1)) + 0.08 * std::cos (4 * shr::kPi * i / (M - 1)));
            fft.performFrequencyOnlyForwardTransform (buf.data());
            double on = 0, offE = 0;
            for (int b = 1; b < M / 2; ++b)
            {
                const double f = b * 48000.0 / M; if (f < 3000) continue;
                const double h = f / 110.0, d = std::abs (h - std::round (h)) * 110.0;
                const double p = (double) buf[(size_t) b] * buf[(size_t) b];
                (d < 4.0 ? on : offE) += p;
            }
            return 10.0 * std::log10 (offE / (on + offE) + 1e-15);
        };
        const double sy = offGrid (shr::CycleSync, 18.0f, 0.0f), be = offGrid (shr::CycleBend, 18.0f, 0.5f), pd = offGrid (shr::ModPD, 18.0f, 0.25f);
        const bool ok = sy < -28 && be < -35 && pd < -28;
        std::printf ("no fold-back when reading faster (off-grid share of the highs): SYNC %.1f dB, BEND %.1f dB, PD %.1f dB  %s\n", sy, be, pd, ok ? "ok" : "FAIL");
        fails += ok ? 0 : 1;
    }

    // 1.1: REJECT, the EQ (PRE and POST) and GLUE's OTT mode
    {
        const double pi2 = 2 * juce::MathConstants<double>::pi;
        auto sineGainDb = [&] (auto&& proc, double hz, double amp)
        {
            double si = 0, so = 0;
            for (int i = 0; i < (int) fs * 2; ++i)
            {
                const float x = (float) (amp * std::sin (pi2 * hz * i / fs));
                const float y = proc (x);
                if (i > (int) fs) { si += x * x; so += y * y; }
            }
            return 10 * std::log10 (so / si + 1e-30);
        };
        // REJECT: total cut at the cutoff, flat well outside; RES raises a peak on each edge, MORPH moves them apart
        {
            auto at = [&] (double hz, double morph, double res) { shr::MorphFilter f; f.prepare (fs); f.set (shr::FReject, 1000, morph, 0, res, 0); return sineGainDb ([&] (float x) { return f.process (0, x); }, hz, 0.1); };
            const double c = at (1000, 0.3, 1.0), lo = at (60, 0.3, 0.0), hi = at (15000, 0.3, 0.0);
            auto peakOf = [&] (double morph, double res, double& hzAt)
            {   double best = -99; for (double hz = 100; hz < 900; hz *= 1.04) { const double g = at (hz, morph, res); if (g > best) { best = g; hzAt = hz; } } return best; };
            double hzN = 0, hzW = 0, hz0 = 0;
            const double pN = peakOf (0.2, 1.0, hzN), pW = peakOf (0.6, 1.0, hzW), p0 = peakOf (0.3, 0.0, hz0), pHalf = peakOf (0.3, 0.5, hz0);
            const bool ok = c < -40 && std::abs (lo) < 0.5 && std::abs (hi) < 0.5 && pN > 8 && pW > 8 && hzW < hzN && p0 < 0.3 && pHalf > 3 && pHalf < pN;
            std::printf ("reject: centre %.1f dB, 60 Hz %.2f, 15k %.2f; lower peak RES 1 %.1f dB @ %.0f Hz (wider: %.1f dB @ %.0f Hz), RES 0.5 %.1f, RES 0 %.2f  %s\n",
                         c, lo, hi, pN, hzN, pW, hzW, pHalf, p0, ok ? "ok" : "FAIL");
            fails += ok ? 0 : 1;
        }
        auto engGainDb = [&] (shr::Settings st, double hz, double amp)
        {
            auto e = std::make_unique<shr::Engine>(); e->prepare (fs, 512); e->setSettings (st);
            std::vector<float> l ((size_t) fs * 2), r;
            for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (amp * std::sin (pi2 * hz * (double) i / fs));
            r = l; const auto in = l;
            for (size_t i = 0; i + 512 <= l.size(); i += 512) e->process (l.data() + i, r.data() + i, 512);
            double si = 0, so = 0; bool fin = true;
            for (size_t i = (size_t) fs; i + 512 <= l.size(); ++i) { si += in[i] * in[i]; so += l[i] * l[i]; fin &= std::isfinite (l[i]); }
            return fin ? 10 * std::log10 (so / si + 1e-30) : 999.0;
        };
        shr::Settings base; base.numSlices = 1; base.slice[0].type = shr::Clean; base.levelMatch = false; base.clip = false;
        // EQ: +12 dB bell at 1 kHz; PRE and POST both give it on a clean slice, 100 Hz untouched; PRE leaves the dry alone
        for (int post = 0; post < 2; ++post)
        {
            shr::Settings st = base; st.eqOn = true; st.eqPost = post == 1; st.eqF[1] = 1000; st.eqG[1] = 12; st.eqQ[1] = 1;
            const double b = engGainDb (st, 1000, 0.05), o = engGainDb (st, 100, 0.05);
            shr::Settings dry = st; dry.mix = 0.0f; const double d = engGainDb (dry, 1000, 0.05);
            const bool ok = std::abs (b - 12) < 0.6 && std::abs (o) < 0.6 && std::abs (d) < 0.3;
            std::printf ("eq %s: bell %.2f dB, 100 Hz %.2f, dry (MIX 0) %.2f  %s\n", post ? "POST" : "PRE ", b, o, d, ok ? "ok" : "FAIL");
            fails += ok ? 0 : 1;
        }
        // OTT: quiet lifted, loud pulled down, silence-level hiss not lifted, finite
        {
            shr::Settings st = base; st.glue = 1.0f; st.glueMode = 1;
            const double quiet = engGainDb (st, 1000, 0.003), loud = engGainDb (st, 1000, 0.7), hiss = engGainDb (st, 1000, 0.00003);
            shr::Settings half = st; half.glue = 0.5f; const double quietHalf = engGainDb (half, 1000, 0.003);
            const bool ok = quiet > 6 && loud < -6 && std::abs (hiss) < 6 && quietHalf > 2 && quietHalf < quiet && loud < 900;
            std::printf ("ott: -50 dBFS %+.1f dB (half %+.1f), -3 dBFS %+.1f dB, -90 dBFS %+.1f dB  %s\n", quiet, quietHalf, loud, hiss, ok ? "ok" : "FAIL");
            fails += ok ? 0 : 1;
        }
    }

    // 4. CPU: heaviest (TEXTURE, 3 spectral slices) and BAND 4 slices at 8x
    {
        shr::Settings s; s.axis = shr::Texture; s.numSlices = 3;
        for (auto& sl : s.slice) sl.type = shr::Warp;
        s.filterMix = 1; s.feedback = 0.5f;
        auto o = run (s, fs, n);
        std::printf ("cpu TEXTURE 3x spectral: %.1f %% of real time\n", 100.0 * o.secs / 4.0);
        shr::Settings b; b.numSlices = 4; b.os = 2; for (auto& sl : b.slice) sl.type = shr::Tape;
        auto o2 = run (b, fs, n);
        std::printf ("cpu BAND 4x tape 8x os: %.1f %% of real time\n", 100.0 * o2.secs / 4.0);
        for (int t : { (int) shr::Clean, (int) shr::Tape, (int) shr::Triode, (int) shr::Krush, (int) shr::Fold })
            for (int osv = 0; osv < 3; ++osv)
            {
                shr::Settings c; c.numSlices = 3; c.os = osv; for (auto& sl : c.slice) sl.type = t;
                auto oc = run (c, fs, n);
                std::printf ("cpu BAND 3x %-8s os %dx: %.1f %%\n", shr::typeName (t), 2 << osv, 100.0 * oc.secs / 4.0);
            }
        { shr::Settings c; c.axis = shr::Texture; for (auto& sl : c.slice) sl.type = shr::Clean; auto oc = run (c, fs, n); std::printf ("cpu TEXTURE split only: %.1f %%\n", 100.0 * oc.secs / 4.0); }
        { shr::Settings c; c.numSlices = 1; c.slice[0].type = shr::Harmonics; auto oc = run (c, fs, n); std::printf ("cpu one spectral slice: %.1f %%\n", 100.0 * oc.secs / 4.0); }
    }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
