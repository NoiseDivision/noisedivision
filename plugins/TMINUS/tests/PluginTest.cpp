// PluginTest: T-MINUS (the window's first version) as a host sees it. One line per check; exit code 0 only if all hold.
#include "Feed.h"
#include <functional>
static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; std::fflush (stdout); }
int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    {   // the sound passes through untouched
        TMinusProcessor p; FakeHead h; h.playing = true; p.setPlayHead (&h); p.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::Random r (3); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, r.nextFloat() - 0.5f);
        juce::AudioBuffer<float> x (b); juce::MidiBuffer m; p.processBlock (b, m); float worst = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) worst = std::max (worst, std::abs (b.getSample (c, i) - x.getSample (c, i)));
        check (worst < 1e-5f && p.getLatencySamples() == 0, "THRUST at 0: the sound passes through (within " + juce::String (worst, 8) + "), with no latency");
        p.playClick(); juce::AudioBuffer<float> z (2, 9600); z.clear(); for (int i = 0; i < 9600; i += 512) { juce::AudioBuffer<float> s (2, juce::jmin (512, 9600 - i)); s.clear(); p.processBlock (s, m); z.copyFrom (0, i, s, 0, 0, s.getNumSamples()); }
        const float pk = z.getMagnitude (0, 0, 9600);
        check (pk > 0.02f && pk < 0.2f && z.getMagnitude (0, 6000, 3600) < 1e-6f, "SET DROP's click: one short sound, about -20 dBFS at its peak (" + juce::String (juce::Decibels::gainToDecibels (pk), 1) + " dB), then silence");
        p.setPref ("clickSound", false); p.playClick(); juce::AudioBuffer<float> s (2, 512); s.clear(); p.processBlock (s, m);
        check (s.getMagnitude (0, 512) == 0.0f, "with the click switched off in the help menu, nothing is added");
    }
    {   // markers
        TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512);
        h.give = false; block (p);
        check (p.setDropAtCursor (true) == TMinusProcessor::SetResult::NoPosition, "no song position from the host: SET DROP says so and sets nothing");
        h.give = true;
        h.ppq = barPpq (33) + 1.7; block (p); double at = 0;
        check (p.setDropAtCursor (true, &at) == TMinusProcessor::SetResult::Added && std::abs (at - barPpq (33)) < 1e-9, "SET DROP snaps to the nearest bar (bar 33 from bar 33.4)");
        h.ppq = barPpq (33) + 2.3; block (p);
        check (p.setDropAtCursor (true) == TMinusProcessor::SetResult::Added && std::abs (p.markers()[1].ppq - barPpq (34)) < 1e-9, "past the middle of the bar it snaps to the next one");
        check (p.setDropAtCursor (false, &at) == TMinusProcessor::SetResult::Added && std::abs (at - (barPpq (33) + 2.3)) < 1e-9, "Alt: exactly at the cursor");
        check (p.setDropAtCursor (false) == TMinusProcessor::SetResult::Taken, "the same place twice: refused");
        for (int bar : { 50, 60, 70, 80, 90 }) { h.ppq = barPpq (bar); block (p); p.setDropAtCursor (true); }
        h.ppq = barPpq (95); block (p);
        check ((int) p.markers().size() == 8 && p.setDropAtCursor (false) == TMinusProcessor::SetResult::Full, "8 markers at most");
        auto ms = p.markers(); bool sorted = true; for (size_t i = 1; i < ms.size(); ++i) sorted = sorted && ms[i - 1].ppq < ms[i].ppq;
        check (sorted, "kept in song order");
        p.setMarkerField (0, "mode", tminus::Fall); p.setMarkerField (0, "zero", tminus::Wash);
        check (p.markers()[0].mode == tminus::Fall && p.markers()[0].zero == tminus::Wash, "each marker keeps its own mode and AT ZERO");
        p.undo.undo(); check (p.markers()[0].zero == tminus::Cut, "UNDO takes a change back");
        p.removeMarker (7); check ((int) p.markers().size() == 7, "a marker can be removed");
        juce::MemoryBlock mb; p.getStateInformation (mb);
        TMinusProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        auto a = p.markers(), b = q.markers(); bool same = a.size() == b.size(); for (size_t i = 0; same && i < a.size(); ++i) same = a[i].ppq == b[i].ppq && a[i].mode == b[i].mode && a[i].zero == b[i].zero && a[i].hold == b[i].hold;
        check (same, "markers come back with the project");
        // damaged state data
        auto xml = q.apvts.copyState().createXml(); auto* mk = xml->getChildByName ("MARKERS");
        for (int i = 0; i < 20; ++i) { auto* e = mk->createNewChildElement ("MARKER"); e->setAttribute ("ppq", i % 3 == 0 ? "nan" : juce::String (-5 + i)); }
        juce::MemoryBlock bad; juce::AudioProcessor::copyXmlToBinary (*xml, bad);
        TMinusProcessor r; r.setStateInformation (bad.getData(), (int) bad.getSize()); auto rm = r.markers(); bool fine = (int) rm.size() <= 8;
        for (auto& m : rm) fine = fine && std::isfinite (m.ppq) && m.ppq >= 0;
        check (fine, "damaged marker data: at most 8, none negative or not a number");
    }
    {   // the count and the scene
        tminus::Position pos; pos.has = true; pos.bpm = 120; pos.num = 4; pos.den = 4;
        check (tminus::countText (8 * 4.0, pos) == "T\xe2\x80\x93" "08.0" && tminus::countText (4 * 2 + 1.5, pos) == "T\xe2\x80\x93" "02.2" && tminus::countText (0, pos) == "00.0", "T-: bars and beats to the drop (08.0, 02.2, 00.0)");
        std::vector<tminus::Marker> ms { { 128, tminus::Build }, { 256, tminus::Exit } };
        pos.ppq = 100; check (tminus::nextMarker (ms, pos.ppq) == 0, "the count runs to the next marker");
        pos.ppq = 129; double z = 0; check (tminus::justPassed (ms, pos, z) == 0 && std::abs (z - 0.5) < 1e-9, "just past a marker: its zero animation plays (0.5 s in)");
        pos.ppq = 140; check (tminus::justPassed (ms, pos, z) == -1, "and stops after a few seconds");
        bool ok = true;
        for (int mode = 0; mode < 3; ++mode) for (double p : { 0.0, 0.3, 0.6, 1.0 }) for (double zz : { -1.0, 0.0, 1.0, 3.0 })
        { const auto s = tminus::scene (mode, p, zz); ok = ok && std::isfinite (s.rocketY) && std::isfinite (s.flameH) && s.scale >= 0 && ! s.status.empty(); }
        check (ok, "the scene is defined for every mode, THRUST and time");
    }
    {   // the DAW stops: a short fade, then silence, the tails dropped; playing again starts clean
        const double sr = 48000; TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
        p.setParam ("thrust", 100); p.setParam ("space", 100); p.setParam ("echo", 100); p.setParam ("rise", 100);
        juce::MidiBuffer m; juce::Random r (9); double ppq = 0; const double qps = 128.0 / 60.0 / sr;
        auto block = [&] (bool playing, bool input) { juce::AudioBuffer<float> b (2, 256); for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, input ? 0.3f * (r.nextFloat() - 0.5f) : 0.0f);
                                                      h.playing = playing; h.ppq = ppq; if (playing) ppq += 256 * qps; p.processBlock (b, m); float pk = 0; for (int c = 0; c < 2; ++c) pk = std::max (pk, b.getMagnitude (c, 0, 256)); return pk; };
        for (int k = 0; k < (int) (4 * sr / 256); ++k) block (true, true);              // a loud build with a big space and echoes
        float firstStopped = block (false, false), after = 0, withInput = 0; block (false, false);   // (the 10 ms fade spans two blocks of 256)
        for (int k = 0; k < (int) (2 * sr / 256); ++k) after = std::max (after, block (false, false));
        for (int k = 0; k < 20; ++k) withInput = std::max (withInput, block (false, true));   // even with sound still coming in
        std::printf ("     stop: first %g after %g input %g\n", firstStopped, after, withInput); check (firstStopped > 0.0f && after == 0.0f && withInput == 0.0f, "DAW stopped: a 10 ms fade (" + juce::String (firstStopped, 3) + "), then exact silence for 2 s, even with sound coming in");
        float back = 0; for (int k = 0; k < 4; ++k) back = std::max (back, block (true, false));
        // the same settings in a fresh T-MINUS, playing silence: what it adds by itself (the measure for "nothing old")
        TMinusProcessor f; FakeHead fh; f.setPlayHead (&fh); f.prepareToPlay (sr, 256);
        f.setParam ("thrust", 100); f.setParam ("space", 100); f.setParam ("echo", 100); f.setParam ("rise", 100);
        float fresh = 0; double fp = 0;
        for (int k = 0; k < (int) (4 * sr / 256) + 4; ++k)          // (settled first: its knobs glide in)
        {   juce::AudioBuffer<float> b (2, 256); b.clear(); fh.playing = true; fh.ppq = fp; fp += 256 * qps; f.processBlock (b, m);
            if (k >= (int) (4 * sr / 256)) for (int c = 0; c < 2; ++c) fresh = std::max (fresh, b.getMagnitude (c, 0, 256)); }
        std::printf ("     back: %g, fresh: %g\n", back, fresh);
        check (back <= fresh * 1.01f + 1e-9f, "playing again from silence: no old reverb, echo or riser comes back (no more than a fresh T-MINUS gives)");
        TMinusProcessor q; FakeHead g; g.give = false; q.setPlayHead (&g); q.prepareToPlay (sr, 256);
        juce::AudioBuffer<float> b (2, 256); for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, 0.2f); q.processBlock (b, m);
        check (b.getMagnitude (0, 0, 256) > 0.1f, "a host with no transport: never goes quiet by itself");
    }
    {   // the engine
        const double sr = 48000, qps = 128.0 / 60.0 / sr;
        auto sine = [&] (double hz, int n, float a) { std::vector<float> v ((size_t) n); for (int i = 0; i < n; ++i) v[(size_t) i] = a * (float) std::sin (6.283185307 * hz * i / sr); return v; };
        auto bandDb = [&] (const std::vector<float>& x, double hz, size_t from, size_t to)
        { double re = 0, im = 0; for (size_t i = from; i < to; ++i) { re += x[i] * std::cos (6.283185307 * hz * i / sr); im += x[i] * std::sin (6.283185307 * hz * i / sr); } return 20 * std::log10 (2 * std::sqrt (re * re + im * im) / (to - from) + 1e-12); };
        // play x through T-MINUS with the transport running from ppq0; thrust is a function of the sample
        auto run = [&] (TMinusProcessor& p, FakeHead& h, const std::vector<float>& x, double ppq0, std::function<double (int)> th)
        {
            std::vector<float> out (x.size()); juce::MidiBuffer m; h.playing = true;
            for (size_t i = 0; i < x.size(); i += 256)
            {
                const int n = (int) std::min<size_t> (256, x.size() - i); juce::AudioBuffer<float> b (2, n);
                for (int c = 0; c < 2; ++c) for (int k = 0; k < n; ++k) b.setSample (c, k, x[i + (size_t) k]);
                h.ppq = ppq0 + (double) i * qps; p.setParam ("thrust", (float) (100 * th ((int) i)));
                p.processBlock (b, m); for (int k = 0; k < n; ++k) out[i + (size_t) k] = b.getSample (0, k);
            }
            return out;
        };
        {
            TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
            auto x = sine (60, (int) sr * 3, 0.3f); for (auto& v : x) v = 0.0f; auto lo = sine (60, (int) sr * 3, 0.3f), hi = sine (2000, (int) sr * 3, 0.1f);
            for (size_t i = 0; i < x.size(); ++i) x[i] = lo[i] + hi[i];
            auto y = run (p, h, x, 0, [] (int) { return 1.0; });
            const double drop60 = bandDb (x, 60, 96000, 144000) - bandDb (y, 60, 96000, 144000);
            check (drop60 > 20, "THRUST at the top (BUILD): the high-pass takes the lows away (60 Hz down " + juce::String (drop60, 1) + " dB)");
            float pin = 0, pout = 0; for (size_t i = 48000; i < x.size(); ++i) { pin = std::max (pin, std::abs (x[i])); pout = std::max (pout, std::abs (y[i])); }
            check (pout <= pin * 1.12f, "PEAK GUARD: the build's peaks stay near the track's own (" + juce::String (juce::Decibels::gainToDecibels (pout / pin), 2) + " dB)");
            bool finite = true; for (auto v : y) finite = finite && std::isfinite (v); check (finite, "always finite");
        }
        {   // user presets: save, change, load back, delete (a throwaway name, removed again)
            TMinusProcessor p; p.applyPreset (9); p.setParam ("space", 12); p.setParam ("spaceCurve", 1.5f);
            const juce::String name ("ZZ TEST PRESET");
            const bool saved = p.saveUser (name);
            p.applyPreset (2); const bool changed = std::abs (p.param ("space") - 12) > 1;
            const bool loaded = p.loadUser (name) && std::abs (p.param ("space") - 12) < 0.05f && std::abs (p.param ("spaceCurve") - 1.5f) < 0.02f && p.userPresetName() == name;
            p.setParam ("space", 50); const bool back = std::abs (p.missionValue ("space") - 12) < 0.05f;
            const bool listed = p.userPresets().contains (name);
            const bool gone = p.deleteUser (name) && ! p.userPresets().contains (name);
            check (saved && changed && loaded && back && listed && gone, "user presets: saved, listed, loaded back (with the curves), double-click goes back to them, deleted (" + juce::String ((int) saved) + juce::String ((int) changed) + juce::String ((int) loaded) + juce::String ((int) back) + juce::String ((int) listed) + juce::String ((int) gone) + ")");
        }
        {   // PEAK GUARD takes from the space and the rise first: the track keeps its level
            TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
            p.setParam ("filter", 0); p.setParam ("space", 100); p.setParam ("rise", 100); p.setParam ("dryFade", 0); p.setParam ("grit", 0); p.setParam ("width", 0);
            juce::Random rnd (5); std::vector<float> x ((size_t) sr * 4); auto tone = sine (2000, (int) x.size(), 0.25f);
            for (size_t i = 0; i < x.size(); ++i) x[i] = tone[i] + ((i / 6000) % 4 == 0 && i % 6000 < 300 ? 0.5f * (rnd.nextFloat() * 2 - 1) : 0.0f);   // a tone and noise hits
            auto y = run (p, h, x, 0, [] (int) { return 0.7; });
            float pin = 0, pout = 0; for (size_t i = 48000; i < x.size(); ++i) { pin = std::max (pin, std::abs (x[i])); pout = std::max (pout, std::abs (y[i])); }
            const double all = p.guardDb();       // the guard lowers the track and the room together (so the room keeps its place)
            check (pout <= pin * 1.12f && all > -7.0, "PEAK GUARD with the space and the rise at full: peaks " + juce::String (juce::Decibels::gainToDecibels (pout / pin), 2) + " dB, everything together " + juce::String (all, 2) + " dB");
        }
        {   // the rise layer: sound where the track has none
            TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
            auto x = sine (110, (int) sr * 3, 0.3f); auto y = run (p, h, x, 0, [] (int) { return 1.0; });
            double all = 0; for (size_t i = 96000; i < y.size(); ++i) all += (double) y[i] * y[i];
            const double rms = 10 * std::log10 (all / (y.size() - 96000) + 1e-20), at110 = bandDb (y, 110, 96000, 144000);
            check (at110 < -60 && rms > -50, "RISE: with the 110 Hz track filtered away, the rising layer is still there (" + juce::String (rms, 1) + " dBFS RMS; 110 Hz at " + juce::String (at110, 1) + " dB)");
        }
        {   // HOLD, CUT and WASH at a marker
            TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
            h.ppq = barPpq (3); block (p); p.setDropAtCursor (true); const bool holdOff = p.markers().size() == 1 && p.markers()[0].hold == tminus::HoldOff; p.setMarkerField (0, "hold", tminus::HoldEighth);   // the marker at bar 3 (ppq 8): BUILD, HOLD 1/8 (new markers start with it off), CUT
            auto x = sine (1000, (int) sr * 6, 0.3f);
            auto y = run (p, h, x, 0, [] (int) { return 1.0; });            // the play starts at bar 1; the marker comes at 8 quarter notes
            const size_t mk = (size_t) (8.0 / qps), holdStart = (size_t) ((8.0 - 0.5) / qps);
            float inHold = 0; for (size_t i = holdStart + 600; i < mk - 50; ++i) inHold = std::max (inHold, std::abs (y[i]));
            check (holdOff && inHold < 1e-3f, "a new marker has HOLD off; HOLD 1/8 set: silence in the last eighth of the bar before the drop (" + juce::String (juce::Decibels::gainToDecibels (inHold + 1e-9f), 1) + " dB)");
            const double after = bandDb (y, 1000, mk + 4800, mk + 24000), dry = bandDb (x, 1000, mk + 4800, mk + 24000);
            check (std::abs (after - dry) < 1.0, "AT ZERO CUT: from the drop the track is itself again, though THRUST is still up (" + juce::String (after - dry, 2) + " dB)");
        }
        {
            TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
            h.ppq = barPpq (3); block (p); p.setDropAtCursor (true); p.setMarkerField (0, "zero", tminus::Wash); p.setMarkerField (0, "hold", tminus::HoldOff);
            auto x = sine (1000, (int) sr * 6, 0.3f); const size_t mk = (size_t) (8.0 / qps);
            p.setParam ("space", 0); p.setParam ("rise", 0);
            auto y0 = run (p, h, x, 0, [] (int) { return 1.0; });
            double e0 = 0; for (size_t i = mk + 2400; i < mk + 24000; ++i) e0 += (double) y0[i] * y0[i];
            TMinusProcessor q; FakeHead hq; q.setPlayHead (&hq); q.prepareToPlay (sr, 256); hq.ppq = barPpq (3); block (q); q.setDropAtCursor (true); q.setMarkerField (0, "zero", tminus::Wash); q.setMarkerField (0, "hold", tminus::HoldOff);
            q.setParam ("space", 100); q.setParam ("filter", 0);     // (no high-pass, so the 1 kHz tone reaches the space)
            auto y1 = run (q, hq, x, 0, [] (int) { return 1.0; });
            double e1 = 0; for (size_t i = mk + 2400; i < mk + 24000; ++i) e1 += (double) y1[i] * y1[i];
            const double db0 = 10 * std::log10 (e0 / 21600 + 1e-20), db1 = 10 * std::log10 (e1 / 21600 + 1e-20);
            check (db0 < -60 && db1 > -45, "AT ZERO WASH: the dry sound stops at the drop (with no space: " + juce::String (db0, 1) + " dBFS) and the space rings on (" + juce::String (db1, 1) + " dBFS)");
        }
        {   // THRUST back at 0 after a full build: 100 % dry at once, no tails
            TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
            for (auto id : { "filter", "space", "width", "grit", "rise" }) p.setParam (id, 100);
            juce::Random rnd (11); std::vector<float> x ((size_t) sr * 4); for (auto& v : x) v = 0.4f * (rnd.nextFloat() * 2 - 1);
            const size_t off = (size_t) sr * 2;
            auto y = run (p, h, x, 0, [&] (int i) { return (size_t) i < off ? 1.0 : 0.0; });
            double worst = 0; for (size_t k = off + 256; k < x.size(); ++k) worst = std::max (worst, (double) std::abs (y[k] - x[k]));
            check (worst == 0.0, "THRUST down to 0 after a full build: 100 % dry from the next block, no tails (largest difference " + juce::String (worst, 9) + ")");
        }
        {   // DIM: everything turned down with THRUST
            auto level = [&] (float dim, double th)
            {
                TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
                for (auto id : { "filter", "space", "width", "grit", "rise", "dryFade", "pitch" }) p.setParam (id, 0);
                p.setParam ("roll", 0); p.setParam ("dim", dim); p.setParam ("peakGuard", 0);
                auto x = sine (1000, (int) sr * 3, 0.3f); auto y = run (p, h, x, 0, [th] (int) { return th; });
                return bandDb (y, 1000, 96000, 140000);
            };
            const double top = level (100, 1.0) - level (0, 1.0), half = level (100, 0.5) - level (0, 0.5);
            check (std::abs (top + 24) < 0.5 && half < -0.5 && half > -12, "DIM at full depth: -24 dB at the top (" + juce::String (top, 1) + "), less half way (" + juce::String (half, 1) + ")");
        }
        {   // a depth moved while the sound runs glides over about 20 ms (no step from one block to the next)
            TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 512);
            for (auto id : { "filter", "space", "width", "grit", "rise", "dryFade", "pitch", "dim" }) p.setParam (id, 0);
            p.setParam ("roll", 0); p.setParam ("peakGuard", 0); p.setParam ("thrust", 100);
            juce::MidiBuffer m; h.playing = true; std::vector<float> out; const int blocks = (int) (sr * 1.0 / 512);
            for (int i = 0; i < blocks * 2; ++i)
            {
                if (i == blocks) p.setParam ("dim", 100);
                juce::AudioBuffer<float> b (2, 512); for (int k = 0; k < 512; ++k) { const float v = 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1000.0 * (i * 512 + k) / sr); b.setSample (0, k, v); b.setSample (1, k, v); }
                p.processBlock (b, m); h.ppq += 512 / sr * h.bpm / 60.0; for (int k = 0; k < 512; ++k) out.push_back (b.getSample (0, k));
            }
            auto pk = [&] (size_t a, size_t n) { double mx = 0; for (size_t k = a; k < a + n; ++k) mx = std::max (mx, (double) std::abs (out[k])); return 20 * std::log10 (std::max (1e-9, mx / 0.3)); };
            const size_t at = (size_t) blocks * 512; const double first = pk (at, 48), later = pk (at + (size_t) (sr * 0.3), 480);
            check (first > -1.5 && later < -22.0, "DIM moved from 0 to 100 % while playing: the first millisecond is still at " + juce::String (first, 1) + " dB, 0.3 s later " + juce::String (later, 1) + " dB (a glide, not a step)");
        }
        {   // back from bypass: what rang before (the echo and the room) does not come back
            auto tail = [&] (bool bypassed)
            {
                TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 512);
                for (auto id : { "filter", "grit", "rise", "noise", "tone", "dryFade", "pitch", "dim" }) p.setParam (id, 0);
                p.setParam ("roll", 0); p.setParam ("space", 100); p.setParam ("echo", 100); p.setParam ("echoTime", 2); p.setParam ("thrust", 100);
                juce::MidiBuffer m; h.playing = true; juce::Random rnd (5); double e = 0;
                for (int i = 0; i < 400; ++i)
                {
                    juce::AudioBuffer<float> b (2, 512); for (int k = 0; k < 512; ++k) { const float v = i < 100 ? 0.3f * (rnd.nextFloat() * 2 - 1) : 0.0f; b.setSample (0, k, v); b.setSample (1, k, v); }
                    if (bypassed && i >= 100 && i < 110) p.processBlockBypassed (b, m); else p.processBlock (b, m);
                    h.ppq += 512 / sr * h.bpm / 60.0; if (i >= 110 && i < 150) for (int k = 0; k < 512; ++k) e += (double) b.getSample (0, k) * b.getSample (0, k);
                }
                return 10 * std::log10 (std::max (1e-20, e / (40 * 512)));
            };
            const double on = tail (false), back = tail (true);
            check (on > -60 && back < -100, "back from bypass: no old echo or room (" + juce::String (back, 0) + " dB, against " + juce::String (on, 0) + " dB had it not been bypassed)");
        }
        {   // WIDTH below 0: towards mono at the top
            TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
            for (auto id : { "filter", "space", "grit", "rise", "dryFade", "dim" }) p.setParam (id, 0);
            p.setParam ("roll", 0); p.setParam ("width", -100);
            juce::MidiBuffer m; h.playing = true; juce::Random rnd (2); double side = 0, mid = 0;
            for (int i = 0; i < 400; ++i)
            {
                juce::AudioBuffer<float> b (2, 256);
                for (int k = 0; k < 256; ++k) { b.setSample (0, k, 0.3f * (rnd.nextFloat() - 0.5f)); b.setSample (1, k, 0.3f * (rnd.nextFloat() - 0.5f)); }
                h.ppq = i * 256 * qps; p.setParam ("thrust", 100); p.processBlock (b, m);
                if (i > 300) for (int k = 0; k < 256; ++k) { const double l = b.getSample (0, k), r = b.getSample (1, k); side += (l - r) * (l - r); mid += (l + r) * (l + r); }
            }
            check (10 * std::log10 (side / mid + 1e-20) < -40, "WIDTH at -100 %: the build is mono at the top (side " + juce::String (10 * std::log10 (side / mid + 1e-20), 1) + " dB under the mid)");
        }
        {   // the riser's tone: a saw as loud as the sine; DETUNE 0 holds steady (no beating), 100 beats
            auto riser = [&] (int wave, float detune, double& wobble)
            {
                TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
                for (auto id : { "filter", "space", "width", "grit", "dryFade", "dim", "pitch", "noise" }) p.setParam (id, 0);
                p.setParam ("roll", 0); p.setParam ("rise", 100); p.setParam ("tone", 100); p.setParam ("toneWave", (float) wave); p.setParam ("detune", detune); p.setParam ("peakGuard", 0);
                auto x = sine (55, (int) sr * 4, 0.3f); auto y = run (p, h, x, 0, [] (int) { return 0.6; });
                std::vector<double> lv; for (size_t i = (size_t) sr * 2; i + 2400 < y.size(); i += 2400) { double e = 0; for (size_t k = 0; k < 2400; ++k) e += (double) y[i + k] * y[i + k]; lv.push_back (10 * std::log10 (e / 2400 + 1e-20)); }
                double lo = 1e9, hi = -1e9, sum = 0; for (auto v : lv) { lo = std::min (lo, v); hi = std::max (hi, v); sum += v; }
                wobble = hi - lo; return sum / (double) lv.size();
            };
            double w0, w1, w2; const double sine0 = riser (0, 0, w0), saw0 = riser (1, 0, w1); riser (0, 100, w2);
            check (std::abs (saw0 - sine0) < 1.5 && w0 < 1.0 && w2 > w0, "the riser's tone: the saw within 1.5 dB of the sine (" + juce::String (saw0 - sine0, 2) + "), DETUNE 0 steady (" + juce::String (w0, 2) + " dB), 100 beats (" + juce::String (w2, 2) + " dB)");
        }
        {   // FILTER's slope: an octave under the cutoff the high-pass is down about 6 dB per 6 dB of slope, and flat above it
            juce::String got; bool ok = true;
            for (int db : { 6, 12, 18, 24, 36, 48 })
            {
                auto gainAt = [&] (double hz)
                {
                    tminus::Chain c; c.reset(); c.set (sr, 1000, db); double e = 0, ein = 0;
                    for (int i = 0; i < (int) sr; ++i) { const double x = std::sin (2 * 3.14159265358979 * hz * i / sr), y = c.run (0, x, true); if (i > sr / 2) { e += y * y; ein += x * x; } }
                    return 10 * std::log10 (e / ein);
                };
                const double below = gainAt (500), above = gainAt (4000);
                ok = ok && std::abs (below + db) < 1.5 && std::abs (above) < 0.5;
                got << db << ": " << juce::String (below, 1) << " / " << juce::String (above, 2) << "  ";
            }
            check (ok, "FILTER's slopes, an octave under / two octaves over a 1 kHz cutoff (dB): " + got);
        }
        {   // PHASER and FLANGER: they change the top of the track, and leave the lows alone with LOW GUARD
            for (auto id : { "phaser", "flanger" })
            {
                TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 256);
                for (auto z : { "filter", "space", "width", "grit", "rise", "dryFade", "dim", "pitch" }) p.setParam (z, 0);
                p.setParam ("roll", 0); p.setParam ("peakGuard", 0); p.setParam (id, 100);
                auto lo = sine (60, (int) sr * 4, 0.3f), hi = sine (3000, (int) sr * 4, 0.1f); std::vector<float> x (lo.size()); for (size_t i = 0; i < x.size(); ++i) x[i] = lo[i] + hi[i];
                auto y = run (p, h, x, 0, [] (int) { return 0.8; });
                const double low = bandDb (y, 60, 96000, 180000) - bandDb (x, 60, 96000, 180000);
                double diff = 0, ref = 0; for (size_t i = 96000; i < 180000; ++i) { diff += (double) (y[i] - x[i]) * (y[i] - x[i]); ref += (double) hi[i] * hi[i]; }
                const double changed = 10 * std::log10 (diff / ref + 1e-20);
                check (std::abs (low) < 0.5 && changed > -15, juce::String (id).toUpperCase() + ": the top changes (" + juce::String (changed, 1) + " dB of difference), 60 Hz stays (" + juce::String (low, 2) + " dB)");
            }
        }
        {   // CUT, strictly: every stage at full, odd block sizes, the marker mid-block: from the drop's first sample the output is the input
            bool exact = true; double worst = 0;
            for (int trial = 0; trial < 4; ++trial)
            {
                TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (sr, 1024);
                h.ppq = barPpq (3); block (p); p.setDropAtCursor (true);
                for (auto id : { "filter", "space", "width", "grit", "rise" }) p.setParam (id, 100);
                p.setParam ("pitch", 60); p.setParam ("roll", 4); p.setParam ("thrust", 100);
                juce::Random rnd (trial + 7); const int total = (int) sr * 6; const size_t mk = (size_t) std::ceil (8.0 / qps - 1e-6);
                std::vector<float> xl ((size_t) total), xr ((size_t) total), yl ((size_t) total), yr ((size_t) total);
                for (int k = 0; k < total; ++k) { xl[(size_t) k] = 0.4f * (rnd.nextFloat() * 2 - 1); xr[(size_t) k] = 0.4f * (rnd.nextFloat() * 2 - 1); }
                juce::MidiBuffer m; h.playing = true;
                for (int i = 0; i < total;)
                {
                    const int n = std::min (total - i, 17 + rnd.nextInt (1000)); juce::AudioBuffer<float> b (2, n);
                    for (int k = 0; k < n; ++k) { b.setSample (0, k, xl[(size_t) (i + k)]); b.setSample (1, k, xr[(size_t) (i + k)]); }
                    h.ppq = (double) i * qps; p.processBlock (b, m);
                    for (int k = 0; k < n; ++k) { yl[(size_t) (i + k)] = b.getSample (0, k); yr[(size_t) (i + k)] = b.getSample (1, k); }
                    i += n;
                }
                for (size_t k = mk; k < (size_t) total; ++k)
                {
                    const double d = std::max (std::abs (yl[k] - xl[k]), std::abs (yr[k] - xr[k]));
                    worst = std::max (worst, d); exact = exact && d == 0.0;
                }
            }
            check (exact, "AT ZERO CUT, every stage at full, odd blocks: from the drop's first sample nothing of T-MINUS is left (largest difference " + juce::String (worst, 9) + ")");
        }
        {   // fuzz: blocks, rates, everything up, markers, no transport
            bool fine = true;
            for (double rate : { 44100.0, 96000.0 }) for (int bs : { 1, 33, 2048 })
            {
                TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (rate, bs);
                for (int bar : { 2, 3, 5 }) { h.ppq = barPpq (bar); block (p); p.setDropAtCursor (true); }
                p.setMarkerField (1, "mode", tminus::Exit); p.setMarkerField (2, "mode", tminus::Fall); p.setMarkerField (2, "zero", tminus::Wash);
                for (auto id : { "filter", "space", "width", "grit", "rise" }) p.setParam (id, 100); p.setParam ("pitch", 60);
                juce::Random rr (bs); juce::MidiBuffer m; h.playing = true; h.ppq = 0;
                for (int k = 0; k < (int) (rate * 6 / bs); ++k)
                {
                    juce::AudioBuffer<float> b (2, bs); for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) b.setSample (c, i, (rr.nextFloat() - 0.5f) * 0.8f);
                    p.setParam ("thrust", (float) (k % 400) / 4.0f); if (k % 700 == 0) h.give = ! h.give;
                    p.processBlock (b, m); h.ppq += bs * 128.0 / 60.0 / rate;
                    for (int i = 0; i < bs; ++i) fine = fine && std::isfinite (b.getSample (0, i)) && std::abs (b.getSample (0, i)) < 4.0f;
                }
            }
            check (fine, "random blocks, rates, THRUST, markers and a host that drops its position: always finite and bounded");
        }
        {   // missions and A / B
            TMinusProcessor p; p.applyPreset (9); const bool set = std::abs (p.param ("pitch") - tminus::kPresets[9].pitch) < 0.05f;
            p.switchAB(); p.applyPreset (1); p.switchAB();
            check (set && std::abs (p.param ("pitch") - tminus::kPresets[9].pitch) < 0.05f && p.presetIndex() == 9, "missions set the stages; A / B keeps two sets");
            int sections = 0; for (auto* sct : tminus::kSections) { int n = 0; for (auto& pr : tminus::kPresets) n += juce::String (pr.section) == sct; sections += n >= 4; }
            check (sections == 4, "four sections of missions, by size, four or more each");
        }
    }
    {   // the window opens, ticks and closes, with and without a host position
        TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512); h.ppq = barPpq (9); block (p); p.setDropAtCursor (true);
        { std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); pump (300); h.give = false; block (p); pump (200); check (ed != nullptr, "the window opens and runs with and without a song position"); }
    }
    {   // typing values: double-click the NOISE readout, a lane and THRUST, type, Return
        TMinusProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512); p.setPref ("drawer", true);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); pump (200);
        std::function<juce::Component* (juce::Component*, std::function<bool (juce::Component*)>)> find = [&] (juce::Component* c, std::function<bool (juce::Component*)> want) -> juce::Component*
        { if (want (c)) return c; for (auto* k : c->getChildren()) if (auto* f = find (k, want)) return f; return nullptr; };
        auto typeInto = [&] (juce::Component* target, juce::Point<int> at, juce::ModifierKeys mods, const juce::String& text)
        {
            juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), mods, 1.0f, 0, 0, 0, 0, target, target, juce::Time::getCurrentTime(), at.toFloat(), juce::Time::getCurrentTime(), 2, false);
            target->mouseDoubleClick (e);
            auto* te = dynamic_cast<juce::TextEditor*> (find (target, [] (juce::Component* c) { return dynamic_cast<juce::TextEditor*> (c) != nullptr; }));
            if (te == nullptr) return false;
            te->setText (text); if (te->onReturnKey) te->onReturnKey(); pump (50); return true;
        };
        auto* noise = find (ed.get(), [] (juce::Component* c) { auto* r = dynamic_cast<tmui::Readout*> (c); return r != nullptr && r->getTooltip().startsWith ("NOISE"); });
        auto* lanes = find (ed.get(), [] (juce::Component* c) { return dynamic_cast<tmui::Lanes*> (c) != nullptr; });
        const bool a = noise != nullptr && typeInto (noise, { 20, 10 }, {}, "42 %") && std::abs (p.param ("noise") - 42) < 0.05f;
        const bool b = lanes != nullptr && typeInto (lanes, { 30, 40 }, {}, "64") && std::abs (p.param ("filter") - 64) < 0.05f;
        const bool c = lanes != nullptr && typeInto (lanes, { 30, 40 }, juce::ModifierKeys::shiftModifier, "-1.5") && std::abs (p.param ("filterCurve") + 1.5f) < 0.02f;
        {   // the row under the lanes: RISER START (up to 90 %), FOLLOWS FILTER, ECHO and ECHO TIME
            auto byTip = [&] (const char* t) { return find (ed.get(), [t] (juce::Component* c) { auto* r = dynamic_cast<tmui::Readout*> (c); return r != nullptr && r->getTooltip().startsWith (t) && r->isVisible(); }); };
            auto* st = byTip ("RISER START"); auto* fo = byTip ("FOLLOWS FILTER"); auto* ec = byTip ("ECHO:"); auto* et = byTip ("ECHO TIME");
            const bool s1 = st != nullptr && typeInto (st, { 20, 10 }, {}, "95") && std::abs (p.param ("riseStart") - 90) < 0.05f;
            const bool s2 = fo != nullptr && typeInto (fo, { 20, 10 }, {}, "35") && std::abs (p.param ("noiseFilter") - 35) < 0.05f;
            const bool s3 = ec != nullptr && typeInto (ec, { 20, 10 }, {}, "60") && std::abs (p.param ("echo") - 60) < 0.05f;
            check (s1 && s2 && s3 && et != nullptr, "the drawer's RISER and ECHO row: typed values arrive (RISER START stops at 90 %), and ECHO TIME is there");
        }
        auto* ui = find (ed.get(), [] (juce::Component* c) { return dynamic_cast<juce::Slider*> (c) != nullptr; });
        bool d = false;
        if (ui != nullptr) if (auto* parent = ui->getParentComponent())
        {
            juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 1.0f, 0, 0, 0, 0, ui, ui, juce::Time::getCurrentTime(), {}, juce::Time::getCurrentTime(), 2, false);
            parent->mouseDoubleClick (e);
            if (auto* te = dynamic_cast<juce::TextEditor*> (find (parent, [] (juce::Component* k) { return dynamic_cast<juce::TextEditor*> (k) != nullptr; })))
            { te->setText ("37.5"); te->onReturnKey(); pump (50); d = std::abs (p.param ("thrust") - 37.5f) < 0.05f; }
        }
        check (a && b && c && d, "typing values: NOISE, a stage's depth, its curve (Shift) and THRUST (" + juce::String ((int) a) + juce::String ((int) b) + juce::String ((int) c) + juce::String ((int) d) + ")");
    }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
