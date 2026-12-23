// PluginTest: VERDICT as a host sees it. Prints one line per check; exit code 0 only if all hold.
#include "Feed.h"
static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; std::fflush (stdout); }
static double rms (const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / std::max<size_t> (1, b - a)); }
static double peakOf (const std::vector<float>& x) { double m = 0; for (float v : x) m = std::max (m, (double) std::abs (v)); return m; }
static double bandDb (const std::vector<float>& x, double hz, double width = 0.02, double sr = 48000.0)      // level within +-width of hz, from an averaged spectrum (Hann, 16384)
{
    static verdict::FFT fft; const int N = 16384; if (fft.n != N) fft.init (N); std::vector<std::complex<float>> b ((size_t) N); double s = 0; int frames = 0;
    const int k0 = std::max (1, (int) std::floor (hz * (1 - width) * N / sr)), k1 = std::min (N / 2 - 1, (int) std::ceil (hz * (1 + width) * N / sr));
    for (size_t at = 0; at + (size_t) N <= x.size(); at += (size_t) N / 2, ++frames) { for (int i = 0; i < N; ++i) b[(size_t) i] = { x[at + (size_t) i] * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N)), 0.0f }; fft.run (b); for (int k = k0; k <= k1; ++k) s += std::norm (b[(size_t) k]); }
    return 10 * std::log10 (s / std::max (1, frames) + 1e-20);
}
static void writeWav (const juce::File& f, const std::vector<float>& x, double sr)
{
    f.deleteFile(); juce::WavAudioFormat wav; std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream()); std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 1, 24, {}, 0)); os.release();
    juce::AudioBuffer<float> b (1, (int) x.size()); std::memcpy (b.getWritePointer (0), x.data(), sizeof (float) * x.size()); w->writeFromAudioSampleBuffer (b, 0, (int) x.size());
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init; juce::MidiBuffer midi;
    int passing = 0; Case c = pickCase (2, 60.0, passing); check (passing >= 2, "a generated song with at least two resonances above the line (direct analysis: " + juce::String (passing) + ")");
    verdict::Analyzer direct; direct.prepare (48000.0, 62); direct.setPosition (0); direct.push (c.x.data(), (int) c.x.size()); const auto want = direct.verdict (verdict::Settings());

    {   // ---- before anything is heard
        VerdictProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512); check (p.getLatencySamples() == 0, "reports no latency"); check (p.getTailLengthSeconds() == 0.0, "reports no tail");
        auto y = play (p, h, c.x); bool same = true; for (size_t i = 0; i < y.size(); ++i) same = same && y[i] == c.x[i]; check (same, "nothing heard, nothing cut: the output is the input, bit for bit");
        check (p.numItems() == 0, "no exhibits without hearing the song");
    }
    VerdictProcessor p; FakeHead h; p.setPlayHead (&h); p.prepareToPlay (48000, 512); juce::MemoryBlock saved; std::vector<float> yCut;
    p.setParam ("balOn", 0);      // (the cuts on their own first; the balance stage has its own checks below)
    {   // ---- hearing the song through the host
        int v = p.verdictCount(); p.startHearing(); pump (50); auto y = play (p, h, c.x); bool same = true; for (size_t i = 0; i < y.size(); ++i) same = same && y[i] == c.x[i];
        check (same || p.verdictCount() > v, "while listening for the first time the sound passes untouched (until a first verdict)"); p.stopHearing(); check (waitVerdict (p, v), "a verdict arrives after the song has been heard"); pump (200);
        auto got = p.items(); int match = 0; for (auto& w : want) for (auto& g : got) if (std::abs (1200 * std::log2 (g.e.freq / w.freq)) < 30 && std::abs (g.e.confidence - w.confidence) < 0.12f) { ++match; break; }
        check (! got.empty() && match == (int) want.size(), "heard through the host in 512-sample blocks: the same exhibits as the direct analysis (" + juce::String (match) + " of " + juce::String ((int) want.size()) + ")");
        check (std::abs (p.songLength() - 60.0) < 0.5, "the song map covers the song (" + juce::String (p.songLength(), 1) + " s)");
        int cuts = 0; for (auto& g : got) cuts += p.isCut (g); check (cuts == passing, "the exhibits above the line are cut, the others left (" + juce::String (cuts) + " cut of " + juce::String ((int) got.size()) + ")");
        p.pushCutsNow(); yCut = play (p, h, c.x); double worst = 0, least = 99, worstHz = 0; juce::String txt;
        for (auto& g : got) { const double d = bandDb (yCut, g.e.freq) - bandDb (c.x, g.e.freq); if (p.isCut (g)) { least = std::min (least, -d); txt << juce::String (g.e.freq, 0) << " Hz " << juce::String (d, 1) << " dB  "; } else { if (std::abs (d) > worst) { worst = std::abs (d); worstHz = g.e.freq; } } }
        check (least > 0.5, "every cut exhibit's band is lower in the output: " + txt); check (worst < 0.6, "the bands of exhibits left alone move by at most " + juce::String (worst, 2) + " dB (at " + juce::String (worstHz, 0) + " Hz)");
        for (auto& g : got) std::printf ("        %8.1f Hz  %3.0f %%  q %.0f  cut %.1f dB  kind %d  %s\n", g.e.freq, g.e.confidence * 100, g.e.q, g.e.cutDb, g.e.kind, p.isCut (g) ? "CUT" : "");
        if (std::getenv ("VERDICT_DEBUG")) { for (double f = 1000; f < 12000; f *= 1.06) std::printf ("   %7.0f Hz %+6.2f dB\n", f, bandDb (yCut, f) - bandDb (c.x, f)); for (int i = 0; i < 3; ++i) std::printf ("  cut %d now %.1f Hz cost %.2f\n", i, p.cutter.meters.nowHz[i].load(), p.cutter.meters.costDb[i].load()); }
        const double low = bandDb (yCut, 60, 0.5) - bandDb (c.x, 60, 0.5); bool lowCut = false; for (auto& g : got) lowCut = lowCut || (p.isCut (g) && g.e.freq < 200); check (lowCut || std::abs (low) < 0.1, "no cut below 200 Hz: the low end (around 60 Hz) moves by " + juce::String (low, 3) + " dB");
        auto y2 = play (p, h, c.x); check (peakOf (y2) <= peakOf (c.x) * 1.0005, "second pass with the peak guard: output peak " + juce::String (20 * std::log10 (peakOf (y2) / peakOf (c.x)), 3) + " dB against the input's (first pass " + juce::String (20 * std::log10 (peakOf (yCut) / peakOf (c.x)), 3) + ")");
        yCut = play (p, h, c.x); p.getStateInformation (saved);
        // the line
        p.setParam ("line", 99); pump (200); int at99 = 0; for (auto& g : p.items()) at99 += p.isCut (g); p.setParam ("line", 30); pump (200); int at30 = 0; for (auto& g : p.items()) at30 += p.isCut (g);
        check (at99 <= cuts && at30 >= cuts && at30 > at99, "moving the line: " + juce::String (at99) + " cut at 99 %, " + juce::String (cuts) + " at 75 %, " + juce::String (at30) + " at 30 %");
        p.setParam ("line", 75); p.setChoice (0, 2); bool off = ! p.isCut (p.items()[0]); p.setChoice (0, 1); p.setParam ("line", 99); bool on = p.isCut (p.items()[0]); check (off && on, "the user's own choice for an exhibit overrules the line"); p.setChoice (0, 0); p.setParam ("line", 75); pump (200);
        {   // the depth of a cut set to ON is the user's to set
            int k = -1; auto all = p.items(); for (int i = 0; i < (int) all.size() && i < verdict::kMaxCuts; ++i) if (all[(size_t) i].e.freq > 300 && VerdictProcessor::maxDepth (all[(size_t) i]) >= 8) { k = i; break; }
            check (k >= 0, "an exhibit to set the depth on"); if (k >= 0)
            {
                const double hz = all[(size_t) k].e.freq; const float own = p.depthOf (all[(size_t) k]);
                p.setChoice (k, 1); p.setMode (k, 2);
                float most = 0; auto at = [&] (float db) { p.setDepth (k, db); p.pushCutsNow(); play (p, h, c.x); most = 0; std::vector<float> y; for (size_t s0 = 0; s0 < c.x.size(); s0 += 24000) { auto part = play (p, h, std::vector<float> (c.x.begin() + (long) s0, c.x.begin() + (long) std::min (c.x.size(), s0 + 24000)), 512, (juce::int64) s0); y.insert (y.end(), part.begin(), part.end()); most = std::min (most, p.cutter.meters.cutDb[k].load()); } return bandDb (y, hz) - bandDb (c.x, hz); };
                const double shallow = at (1.0f); const float m1 = most; const double deep = at (8.0f); const float m8 = most;
                check (m1 > -1.05f && m1 < -0.5f && m8 < -7.0f && m8 > -8.05f && deep < shallow * 3.0, "DEPTH: the cut at " + juce::String (hz, 0) + " Hz takes at most " + juce::String (-m1, 1) + " dB when set to 1 dB, " + juce::String (-m8, 1) + " dB when set to 8 (its band " + juce::String (shallow, 1) + " / " + juce::String (deep, 1) + " dB)");
                p.setDepth (k, 99.0f); check (std::abs (p.depthOf (p.items()[(size_t) k]) - VerdictProcessor::maxDepth (p.items()[(size_t) k])) < 1e-4f, "DEPTH: a typed depth past the limit stops at the limit for that frequency (" + juce::String (VerdictProcessor::maxDepth (p.items()[(size_t) k]), 1) + " dB)");
                p.setDepth (k, 4.5f); juce::MemoryBlock st; p.getStateInformation (st); VerdictProcessor w; FakeHead h3; w.setPlayHead (&h3); w.prepareToPlay (48000, 512); w.setStateInformation (st.getData(), (int) st.getSize()); pump (300);
                float got = -2; for (auto& x : w.items()) if (std::abs (1200 * std::log2 (x.e.freq / hz)) < 5) got = x.depth; check (std::abs (got - 4.5f) < 0.01f, "DEPTH: kept in the saved project (" + juce::String (got, 2) + " dB)");
                p.setParam ("line", 50); pump (200); bool kept = false; for (auto& x : p.items()) if (std::abs (1200 * std::log2 (x.e.freq / hz)) < 5) kept = std::abs (x.depth - 4.5f) < 0.01f; p.setParam ("line", 75); pump (200);
                check (kept, "DEPTH: kept when the line moves");
                p.setChoice (k, 0); const bool autoOwn = std::abs (p.depthOf (p.items()[(size_t) k]) - own) < 1e-4f; p.setChoice (k, 1); const bool back = std::abs (p.depthOf (p.items()[(size_t) k]) - 4.5f) < 1e-4f;
                check (autoOwn && back, "DEPTH: with CUT: AUTO the verdict's own depth is used; back to ON, the user's depth returns");
                {   // a host block far bigger than announced (prepared for 512) is still cut, the same as in small blocks
                    p.setDepth (k, 8.0f); p.pushCutsNow(); const size_t big = 48000; std::vector<float> seg (c.x.begin() + 480000, c.x.begin() + 480000 + (long) big);
                    play (p, h, seg, 512, 480000); auto small = play (p, h, seg, 512, 480000); play (p, h, seg, (int) big, 480000); auto large = play (p, h, seg, (int) big, 480000);
                    double diff = 0, moved = 0; for (size_t i = 0; i < big; ++i) { diff = std::max (diff, (double) std::abs (small[i] - large[i])); moved = std::max (moved, (double) std::abs (large[i] - seg[i])); }
                    check (moved > 1e-4 && diff < 0.02, "a 48,000-sample block (prepared for 512) is processed in pieces: the cuts still work (largest change " + juce::String (20 * std::log10 (std::max (1e-9, moved)), 1) + " dBFS), close to small blocks (largest difference " + juce::String (20 * std::log10 (std::max (1e-9, diff)), 1) + " dBFS)");
                }
                p.setDepth (k, -1.0f); check (std::abs (p.depthOf (p.items()[(size_t) k]) - own) < 1e-4f, "DEPTH: Ctrl / Cmd-click gives back the verdict's own depth (" + juce::String (own, 1) + " dB)");
                p.setChoice (k, 0); p.setMode (k, -1); pump (200);
            }
        }
        // hear what is removed + level-matched bypass
        p.pushCutsNow(); auto a = play (p, h, c.x); p.cutter.hear.store (1); play (p, h, std::vector<float> (c.x.begin(), c.x.begin() + 48000)); auto d = play (p, h, c.x); p.cutter.hear.store (0); play (p, h, std::vector<float> (c.x.begin(), c.x.begin() + 48000));
        check (rms (d, 96000, d.size()) < rms (a, 96000, a.size()) * 0.5 && rms (d, 96000, d.size()) > 0, "HEAR WHAT IS REMOVED plays only the difference (" + juce::String (20 * std::log10 (rms (d, 96000, d.size()) / rms (a, 96000, a.size())), 1) + " dB under the result)");
        p.setParam ("compare", 1); play (p, h, c.x); auto b = play (p, h, c.x); p.setParam ("compare", 0); check (std::abs (20 * std::log10 (rms (b, 96000, b.size()) / rms (a, 96000, a.size()))) < 0.1, "BYPASS, LEVEL-MATCHED is within " + juce::String (std::abs (20 * std::log10 (rms (b, 96000, b.size()) / rms (a, 96000, a.size()))), 3) + " dB of the result's loudness");
    }
    {   // ---- the project is saved and opened again
        VerdictProcessor q; FakeHead h2; q.setPlayHead (&h2); q.prepareToPlay (48000, 512); q.setStateInformation (saved.getData(), (int) saved.getSize()); pump (300); q.pushCutsNow();
        check (q.numItems() == p.numItems() && q.numItems() > 0, "saved and reopened: the exhibits are back without hearing the song again (" + juce::String (q.numItems()) + ")");
        auto y = play (q, h2, c.x); double dmax = 0; for (size_t i = 96000; i < y.size(); ++i) dmax = std::max (dmax, (double) std::abs (y[i] - yCut[i])); check (dmax < 1e-5, "and the reopened project sounds the same from two seconds in (largest difference " + juce::String (20 * std::log10 (dmax + 1e-12), 0) + " dBFS)");
        check (peakOf (y) <= peakOf (c.x) * 1.0005, "and its peak guard is already learned (peak " + juce::String (20 * std::log10 (peakOf (y) / peakOf (c.x)), 3) + " dB)");
        q.swapAB(); pump (200); q.swapAB(); pump (200); check (q.numItems() == p.numItems(), "A | B and back keeps the exhibits");
    }
    {   // ---- the balance stage
        VerdictProcessor q; FakeHead h2; q.setPlayHead (&h2); q.prepareToPlay (48000, 512); q.setParam ("line", 99); int v = q.verdictCount(); q.startHearing(); pump (50); play (q, h2, c.x); q.stopHearing(); waitVerdict (q, v); pump (300);
        for (int i = 0; i < q.numItems(); ++i) q.setChoice (i, 2);      // no cuts here: the balance stage alone
        verdict::PeakLog pk; pk.prepare (48000); for (size_t i = 0; i < c.x.size(); i += 4096) pk.process (c.x.data() + i, c.x.data() + i, (int) std::min<size_t> (4096, c.x.size() - i), (juce::int64) i); const auto rep = verdict::toneVerdict (direct, pk, true);
        auto tone = q.toneItems(); int same = 0; for (auto& a : rep.finds) for (auto& b : tone) if (a.title == b.f.title && std::abs (a.confidence - b.f.confidence) < 0.1f) { ++same; break; }
        check (! tone.empty() && same == (int) rep.finds.size(), "the verdicts on the tone, heard through the host: the same as the direct analysis (" + juce::String (same) + " of " + juce::String ((int) rep.finds.size()) + ")");
        int mv = -1; for (int i = 0; i < (int) tone.size(); ++i) if (tone[(size_t) i].f.gainDb != 0 && tone[(size_t) i].f.hz > 300 && tone[(size_t) i].f.whole) { mv = i; break; }
        for (int i = 0; i < (int) tone.size(); ++i) q.setToneChoice (i, 2); q.pushCutsNow(); auto y0 = play (q, h2, c.x); bool id = true; for (size_t i = 0; i < y0.size(); ++i) id = id && y0[i] == c.x[i]; check (id, "every move refused, the controls at rest: the output is the input, bit for bit");
        if (mv >= 0)
        {
            const auto& f = tone[(size_t) mv].f; q.setToneChoice (mv, 1); q.pushCutsNow(); play (q, h2, c.x); auto y = play (q, h2, c.x); const double at = bandDb (y, f.hz, 0.06) - bandDb (c.x, f.hz, 0.06), lowE = bandDb (y, 70, 0.5) - bandDb (c.x, 70, 0.5);
            check (at * f.gainDb > 0 && std::abs (at) > 0.4 * std::abs (f.gainDb) && std::abs (at) < 1.3 * std::abs (f.gainDb) + 0.3 && std::abs (lowE) < 0.12, "one move switched on (" + juce::String (f.title) + ", " + juce::String (f.gainDb, 1) + " dB): the band moves " + juce::String (at, 2) + " dB, the low end " + juce::String (lowE, 3) + " dB");
            check (peakOf (y) <= peakOf (c.x) * 1.0005, "and on the second pass the peak is not above the input's (" + juce::String (20 * std::log10 (peakOf (y) / peakOf (c.x)), 3) + " dB)");
            q.setParam ("balOn", 0); play (q, h2, std::vector<float> (c.x.begin(), c.x.begin() + 96000)); auto yo = play (q, h2, c.x); bool off = true; for (size_t i = 0; i < yo.size(); ++i) off = off && yo[i] == c.x[i]; check (off, "BALANCE switched off: the output is the input again, bit for bit"); q.setParam ("balOn", 1);
            juce::MemoryBlock st; q.getStateInformation (st); VerdictProcessor w; FakeHead h3; w.setPlayHead (&h3); w.prepareToPlay (48000, 512); w.setStateInformation (st.getData(), (int) st.getSize()); pump (300); w.pushCutsNow(); auto wt = w.toneItems();
            auto yw = play (w, h3, c.x); auto yq = play (q, h2, c.x); yq = play (q, h2, c.x); double dmax = 0; for (size_t i = 96000; i < yw.size(); ++i) dmax = std::max (dmax, (double) std::abs (yw[i] - yq[i]));
            check (wt.size() == tone.size() && wt[(size_t) mv].choice == 1 && dmax < 1e-5, "saved and reopened: the verdicts on the tone and the choice are back, and it sounds the same (largest difference " + juce::String (20 * std::log10 (dmax + 1e-12), 0) + " dBFS)");
        }
        else check (false, "a verdict with a move above 300 Hz was expected in the generated song");
        q.setParam ("balEase", 100); q.setParam ("balLift", 100); q.setParam ("balTilt", 60); auto ye = play (q, h2, c.x); const double lowE = bandDb (ye, 70, 0.5) - bandDb (c.x, 70, 0.5); double mid = 0; for (double f = 300; f < 12000; f *= 1.5) mid = std::max (mid, std::abs (bandDb (ye, f, 0.1) - bandDb (c.x, f, 0.1)));
        check (std::abs (lowE) < 0.12 && mid > 0.3 && mid < 5.0, "EASE and LIFT at 100 %, TILT at +60 %: bands above 300 Hz move up to " + juce::String (mid, 2) + " dB, the low end " + juce::String (lowE, 3) + " dB");
    }
    {   // ---- a bounce of the song
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("verdict_test_bounce.wav"); writeWav (f, c.x, 48000);
        VerdictProcessor q; q.prepareToPlay (44100, 256); int v = q.verdictCount(); q.analyseFile (f); check (waitVerdict (q, v, 60000), "a dropped bounce gives a verdict (plugin at 44.1 kHz, file at 48 kHz)");
        auto got = q.items(); int match = 0; for (auto& w : want) for (auto& g : got) if (std::abs (1200 * std::log2 (g.e.freq / w.freq)) < 30 && std::abs (g.e.confidence - w.confidence) < 0.05f) { ++match; break; }
        check (match == (int) want.size(), "from the bounce: the same exhibits as the direct analysis (" + juce::String (match) + " of " + juce::String ((int) want.size()) + ")");
        v = q.verdictCount(); q.analyseFile (juce::File ("/nonexistent/none.wav")); const auto junk = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("verdict_test_junk.wav"); junk.replaceWithText ("this is not a wav file at all"); q.analyseFile (junk); juce::Thread::sleep (400);
        check (q.numItems() == (int) got.size() && ! q.isReadingFile(), "a file that cannot be read changes nothing"); f.deleteFile(); junk.deleteFile();
    }
    {   // ---- the song heard in pieces, out of order, with the transport stopping
        VerdictProcessor q; FakeHead h2; q.setPlayHead (&h2); q.prepareToPlay (48000, 512); int v = q.verdictCount(); q.startHearing(); pump (50);
        const size_t half = c.x.size() / 2; play (q, h2, std::vector<float> (c.x.begin() + (long) half, c.x.end()), 512, (juce::int64) half); play (q, h2, std::vector<float> (c.x.begin(), c.x.begin() + (long) half), 512, 0);
        h2.playing = false; play (q, h2, std::vector<float> (48000, 0.0f)); for (int k = 0; k < 30 && q.isHearing(); ++k) pump (100);
        check (! q.isHearing() && (waitVerdict (q, v) || q.verdictCount() > v), "second half first, then the first half, then stop: listening ends by itself with a verdict");
        auto got = q.items(); int match = 0; for (auto& w : want) for (auto& g : got) if (std::abs (1200 * std::log2 (g.e.freq / w.freq)) < 30) { ++match; break; } check (match >= (int) want.size() - 1, "and the exhibits are found all the same (" + juce::String (match) + " of " + juce::String ((int) want.size()) + ")");
    }
    {   // ---- rough treatment
        VerdictProcessor q; FakeHead h2; q.setPlayHead (&h2); q.setStateInformation (saved.getData(), (int) saved.getSize()); juce::Random r (5); bool finite = true; int blocks = 0;
        for (double sr : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 }) for (int bs : { 1, 7, 64, 480, 4096 })
        {
            h2.sr = sr; q.prepareToPlay (sr, bs); pump (20); q.pushCutsNow(); if (r.nextBool()) q.startHearing(); else q.stopHearing();
            for (int b = 0; b < (bs < 16 ? 400 : 60); ++b, ++blocks)
            {
                const int n = r.nextInt (10) == 0 ? r.nextInt (bs) + 1 : bs; juce::AudioBuffer<float> buf (2, n); for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) buf.setSample (ch, i, r.nextFloat() * 2 - 1);
                const int evil = r.nextInt (40); if (evil == 0) buf.setSample (0, 0, std::numeric_limits<float>::quiet_NaN()); if (evil == 1) buf.setSample (1, n - 1, std::numeric_limits<float>::infinity()); if (evil == 2) buf.applyGain (1e6f); if (evil == 3) buf.clear(); if (evil == 4) buf.applyGain (1e-30f);
                if (r.nextInt (50) == 0) h2.at = r.nextInt (5000000); if (r.nextInt (80) == 0) h2.playing = ! h2.playing; if (r.nextInt (30) == 0) q.setParam ("line", 30.0f + r.nextFloat() * 69.0f); if (r.nextInt (60) == 0) q.setParam ("track", (float) r.nextInt (9));
                if (r.nextInt (70) == 0) q.cutter.hear.store (r.nextInt (18)); if (r.nextInt (90) == 0) q.setParam ("compare", (float) r.nextInt (2)); if (r.nextInt (90) == 0 && q.numItems() > 0) { q.setChoice (r.nextInt (q.numItems()), r.nextInt (3)); q.setMode (r.nextInt (q.numItems()), r.nextInt (4) - 1); q.setFollow (r.nextInt (q.numItems()), r.nextBool()); q.setDepth (r.nextInt (q.numItems()), r.nextFloat() * 30.0f - 5.0f); q.pushCutsNow(); }
                q.processBlock (buf, midi); h2.at += n; for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) finite = finite && std::isfinite (buf.getSample (ch, i));
            }
        }
        check (finite, juce::String (blocks) + " blocks at five rates and five block sizes, with NaN, infinity, silence, +120 dB, jumps and every control moving: every output sample finite");
        // states that are not ours
        juce::Random r2 (9); for (int k = 0; k < 300; ++k) { juce::MemoryBlock junk (saved); if (k % 3 == 0) junk.setSize ((size_t) r2.nextInt ((int) saved.getSize()), true); for (int j = 0; j < 1 + k % 20; ++j) if (junk.getSize() > 0) junk[(int) r2.nextInt ((int) junk.getSize())] = (char) r2.nextInt (256); q.setStateInformation (junk.getData(), (int) junk.getSize()); }
        q.setStateInformation (nullptr, 0); q.prepareToPlay (48000, 512); q.pushCutsNow(); h2.sr = 48000; auto y = play (q, h2, std::vector<float> (c.x.begin(), c.x.begin() + 96000)); bool ok = true; for (float s : y) ok = ok && std::isfinite (s); check (ok, "300 damaged or cut-off saved states: no crash, the sound stays finite");
    }
    {   // ---- mono
        VerdictProcessor q; FakeHead h2; q.setPlayHead (&h2); juce::AudioProcessor::BusesLayout mono; mono.inputBuses.add (juce::AudioChannelSet::mono()); mono.outputBuses.add (juce::AudioChannelSet::mono()); check (q.setBusesLayout (mono), "a mono track is accepted");
        q.setStateInformation (saved.getData(), (int) saved.getSize()); q.prepareToPlay (48000, 512); pump (200); q.pushCutsNow(); std::vector<float> y (c.x.size());
        for (int pass = 0; pass < 2; ++pass) for (size_t i = 0; i + 512 <= c.x.size(); i += 512) { h2.at = (juce::int64) i; juce::AudioBuffer<float> b (1, 512); std::memcpy (b.getWritePointer (0), c.x.data() + i, sizeof (float) * 512); q.processBlock (b, midi); std::memcpy (y.data() + i, b.getReadPointer (0), sizeof (float) * 512); }
        double dmax = 0; for (size_t i = 96000; i + 512 < y.size(); ++i) dmax = std::max (dmax, (double) std::abs (y[i] - yCut[i])); check (dmax < 1e-5, "mono gives the same result as stereo with equal sides (largest difference " + juce::String (20 * std::log10 (dmax + 1e-12), 0) + " dBFS)");
    }
    {   // ---- the window
        p.setParam ("line", 75); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* ve = dynamic_cast<VerdictEditor*> (ed.get()); check (ve != nullptr && ed->getWidth() == 1120 && ed->getHeight() == 760, "the window opens at 1120 x 760 (" + juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()) + ")"); pump (200);
        {   // several exhibits selected at once, the way a file list does it
            auto click = [&] (float x, float y, int mods) { pump (60); ed->createComponentSnapshot (ed->getLocalBounds()); const juce::Point<float> at (x, y);      // (painted first: the cards are where the picture put them)
                const auto t = juce::Time::getCurrentTime(); const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (mods), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, ed.get(), ed.get(), t, at, t, 1, false); ed->mouseDown (e); ed->mouseUp (e); pump (20); };
            auto chosen = [&] (int c) { int n = 0; for (auto& it : p.items()) n += it.choice == c; return n; }; const int L = juce::ModifierKeys::leftButtonModifier;
            for (int i = 0; i < p.numItems(); ++i) p.setChoice (i, 0); pump (100);
            click (900, 139, L); click (900, 333, L | juce::ModifierKeys::shiftModifier); click (866, 721, L); const int three = chosen (1);      // first card, Shift + third card, CUT
            click (900, 227, L | juce::ModifierKeys::ctrlModifier); click (866, 721, L); const int one = chosen (1), two = chosen (2);              // Ctrl + second card takes it out, CUT again
            check (three == 3 && one == 1 && two == 2, "click, Shift-click two cards further, CUT: three exhibits are set at once (" + juce::String (three) + "); Ctrl-click one out, CUT again: it keeps its setting, the other two change (" + juce::String (one) + " and " + juce::String (two) + ")");
            click (900, 139, L); for (int i = 0; i < p.numItems(); ++i) p.setChoice (i, 0); pump (100);
        }
        {   // the view that was open is the one it opens in again
            ve->showView (2); ed.reset(); ed.reset (p.createEditor()); ve = dynamic_cast<VerdictEditor*> (ed.get()); juce::MemoryBlock st; p.getStateInformation (st);
            VerdictProcessor w; w.setStateInformation (st.getData(), (int) st.getSize()); check ((int) p.apvts.state.getProperty ("view", 0) == 2 && (int) w.apvts.state.getProperty ("view", 0) == 2, "the view left open (BALANCE) is remembered when the window is closed and opened again, and in the saved project");
            ve->showView (0);
        }
        juce::Random r (2); const bool wasDark = p.darkLook();
        for (int k = 0; k < 1500; ++k)
        {
            const juce::Point<float> at (r.nextFloat() * (float) ed->getWidth(), r.nextFloat() * (float) ed->getHeight()); if (juce::Rectangle<float> (196, 470, 318, 40).expanded (4).contains (at * (1120.0f / (float) ed->getWidth()))) continue;      // (the file chooser)
            const auto t = juce::Time::getCurrentTime(); const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, ed.get(), ed.get(), t, at, t, 1, false);
            ed->mouseDown (e); if (k % 3 == 0) ed->mouseDrag (e); ed->mouseUp (e); if (k % 40 == 0) { ed->setSize (840 + r.nextInt (1400), 570); auto img = ed->createComponentSnapshot (ed->getLocalBounds()); pump (5); } if (k % 97 == 0) play (p, h, std::vector<float> (c.x.begin(), c.x.begin() + 4800), 480, 0, false);
        }
        p.stopHearing(); p.setDarkLook (wasDark); check (true, "1,500 clicks anywhere in the window at many sizes, with the sound running: no crash");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL OK\n", fails); return fails ? 1 : 0;
}
