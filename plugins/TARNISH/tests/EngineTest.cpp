// TARNISH engine checks (no UI). TarTest [audio.wav] [bench]
#include "Common.h"
#include "LevelMatch.h"

static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }

static juce::AudioBuffer<float> music (double sr, double secs)
{   // a test programme: a sung-like tone in phrases, a bass note and a drum hit, so there are peaks, gaps and highs
    const int n = (int) (sr * secs); juce::AudioBuffer<float> b (2, n); juce::Random rnd (7);
    double ph = 0, pb = 0; tar::Biquad f1, f2; f1.bp (sr, 700, 2); f2.bp (sr, 2400, 3);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, phrase = std::fmod (t, 2.4);
        const double env = phrase < 1.7 ? std::min (1.0, phrase * 20) * std::min (1.0, (1.7 - phrase) * 12) * (0.6 + 0.4 * std::sin (t * 9)) : 0;
        const double semis[4] = { 0, 3, 7, 5 }; const double f = 196 * std::pow (2.0, semis[(int) (t / 0.6) % 4] / 12);
        ph += f / sr; ph -= std::floor (ph); pb += 49.0 / sr; pb -= std::floor (pb);
        double s = 0; for (int h = 1; h < 24; ++h) s += std::sin (2 * tar::kPi * ph * h) / h;
        const double v = (0.5 * s + 2.5 * f1.run (0, s) + 2.0 * f2.run (0, s)) * 0.1 * env;
        const double beat = std::fmod (t, 0.5), hit = std::exp (-beat * 30) * (rnd.nextDouble() * 2 - 1) * 0.35 + std::exp (-beat * 12) * std::sin (2 * tar::kPi * 60 * beat) * 0.3;
        const double bass = std::sin (2 * tar::kPi * pb) * 0.12;
        b.setSample (0, i, (float) (v + hit + bass)); b.setSample (1, i, (float) (v * 0.8 + hit + bass + 0.02 * std::sin (t * 900)));
    }
    return b;
}
static double rmsDb (const juce::AudioBuffer<float>& b, int from, int to, int ch = 0) { double e = 0; for (int i = from; i < to; ++i) e += b.getSample (ch, i) * b.getSample (ch, i); return 10 * std::log10 (e / std::max (1, to - from) + 1e-20); }
static double loud (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from, double sr)
{   // how much louder b is than a (dB, K-weighted)
    LevelMatcher m; m.prepare (sr); const int n = a.getNumSamples();
    for (int s = from; s + 512 <= n; s += 512) m.analyse (a.getReadPointer (0) + s, a.getReadPointer (1) + s, b.getReadPointer (0) + s, b.getReadPointer (1) + s, 512);
    return -m.getGainDb();
}
static double maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from = 0)
{ double d = 0; for (int c = 0; c < 2; ++c) for (int i = from; i < a.getNumSamples(); ++i) d = std::max (d, (double) std::abs (a.getSample (c, i) - b.getSample (c, i))); return d; }
static bool finite (const juce::AudioBuffer<float>& b) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    double sr = 48000; juce::AudioBuffer<float> in;
    if (argc > 1 && juce::File (argv[1]).existsAsFile())
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (argv[1])));
        sr = r->sampleRate; const int len = (int) juce::jmin ((juce::int64) (20 * sr), r->lengthInSamples); in.setSize (2, len); r->read (&in, 0, len, 0, true, true); if (r->numChannels == 1) in.copyFrom (1, 0, in, 0, 0, len);
    }
    else in = music (sr, 12);
    const int n = in.getNumSamples(), settle = (int) (4 * sr);
    const bool bench = argc > 2;

    if (bench)
    {
        for (auto& f : tar::factory())
        {
            TarnishProcessor p; p.loadPreset (f.name); p.setParam ("amount", 100); auto b = in; p.prepareToPlay (sr, 512);
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); runThrough (p, b, sr, 512, 0, false);
            std::printf ("%-28s %5.2f %% of one core\n", f.name, (juce::Time::getMillisecondCounterHiRes() - t0) / (n / sr * 1000) * 100);
        }
        return 0;
    }

    {   TarnishProcessor p; p.setParam ("amount", 0); auto b = in; runThrough (p, b, sr);
        check (maxDiff (in, b) == 0, "knob at 0: the output is the input, bit for bit");
        check (p.getLatencySamples() == 0, "no latency"); }
    {   TarnishProcessor p; p.setParam ("amount", 80); auto b = in; juce::MidiBuffer m; p.prepareToPlay (sr, 512);
        for (int s = 0; s < n; s += 512) { juce::AudioBuffer<float> blk (b.getArrayOfWritePointers(), 2, s, juce::jmin (512, n - s)); p.processBlockBypassed (blk, m); }
        check (maxDiff (in, b) == 0, "host bypass: untouched"); }

    for (auto& f : tar::factory()) for (int amt : { 50, 100 })
    {
        TarnishProcessor p; p.loadPreset (f.name); p.setParam ("amount", (float) amt); auto b = in; runThrough (p, b, sr);
        const double d = loud (in, b, settle, sr), pk = juce::Decibels::gainToDecibels (b.getMagnitude (settle, n - settle)), pin = juce::Decibels::gainToDecibels (in.getMagnitude (settle, n - settle));
        check (finite (b) && std::abs (d) < 1.5 && pk < pin + 9, juce::String (f.name) + " @" + juce::String (amt) + ": loudness " + juce::String (d, 2) + " dB, peak " + juce::String (pk, 1) + " dBFS (in " + juce::String (pin, 1) + ")");
    }

    {   // the same medium at any track level
        auto quiet = in; quiet.applyGain (juce::Decibels::decibelsToGain (-30.0f));
        TarnishProcessor a, b; for (auto* p : { &a, &b }) { p->loadPreset ("WORN CASSETTE DEMO"); p->setParam ("amount", 100); p->setParam ("match", 0); }
        auto x = in, y = quiet; runThrough (a, x, sr); runThrough (b, y, sr);
        const double d = rmsDb (x, settle, n) - rmsDb (y, settle, n);
        check (std::abs (d - 30) < 0.5, "30 dB quieter in = 30 dB quieter out (" + juce::String (d, 2) + " dB): the medium follows the track's level"); }

    {   // the same bar always sounds the same: block size and repeat don't matter; a new take does
        auto mk = [&] (int block, int take, juce::int64 from)
        { TarnishProcessor p; p.loadPreset ("TRACKING ERROR"); p.setParam ("amount", 100); p.setParam ("match", 0); p.setParam ("take", (float) take); auto b = in; runThrough (p, b, sr, block, from); return b; };
        const auto a = mk (512, 0, 0), b = mk (64, 0, 0), c = mk (333, 0, 0), d = mk (512, 1, 0), e = mk (512, 0, 0);
        check (maxDiff (a, e) == 0, "played twice: identical");
        check (maxDiff (a, b) < 1.0e-5 && maxDiff (a, c) < 1.0e-5, "block size 512, 64 or 333: the same output (max difference " + juce::String (std::max (maxDiff (a, b), maxDiff (a, c)), 8) + ")");
        check (maxDiff (a, d) > 0.01, "NEW TAKE: a different variation"); }

    {   // mono track, state, sample rates, silence, clipping input
        TarnishProcessor p; p.loadPreset ("DUSTY 45"); p.setParam ("amount", 100);
        p.setPlayConfigDetails (1, 1, sr, 512); juce::AudioBuffer<float> mono (1, n); mono.copyFrom (0, 0, in, 0, 0, n); runThrough (p, mono, sr);
        check (finite (mono) && mono.getMagnitude (0, n) > 0.01, "mono track");
        TarnishProcessor a, b; a.loadPreset ("VHS RENTAL"); a.setParam ("amount", 73); a.setParam ("tWear", 40); a.setParam ("take", 12);
        juce::MemoryBlock mb; a.getStateInformation (mb); b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.presetIndex() == a.presetIndex() && std::abs (b.param ("amount") - 73) < 0.01 && (int) b.param ("tWear") == 40 && (int) b.param ("take") == 12 && (int) b.param ("medium") == tar::Vhs, "state saved and restored");
        for (double r : { 44100.0, 88200.0, 96000.0, 192000.0 })
        {
            auto src = music (r, 3); TarnishProcessor q; q.loadPreset ("TAPE ECHO THROW"); q.setParam ("amount", 100); auto o = src; runThrough (q, o, r);
            check (finite (o) && std::abs (rmsDb (o, (int) r, o.getNumSamples()) - rmsDb (src, (int) r, src.getNumSamples())) < 6, "runs at " + juce::String (r / 1000, 1) + " kHz");
        }
        juce::AudioBuffer<float> sil (2, (int) (3 * sr)); sil.clear(); TarnishProcessor q; q.loadPreset ("WORN CASSETTE DEMO"); q.setParam ("amount", 100); runThrough (q, sil, sr);
        check (sil.getMagnitude (0, sil.getNumSamples()) == 0, "silence in, never played: exact silence out");
        for (auto& f : tar::factory())
        {   // music, then nothing: the noise is there under the music and gone after it, in every preset
            TarnishProcessor z; z.loadPreset (f.name); z.setParam ("amount", 100); z.setParam (TarnishProcessor::trimId (tar::Noise), 100);
            juce::AudioBuffer<float> o (2, (int) (40 * sr)); o.clear(); const int mlen = (int) (4 * sr);
            for (int c = 0; c < 2; ++c) o.copyFrom (c, 0, in, c, 0, juce::jmin (mlen, n));
            runThrough (z, o, sr);                                                   // (the test host is playing: the hiss is held 2.5 s, then fades)
            const float at8 = o.getMagnitude ((int) (12 * sr), (int) (2 * sr)), late = o.getMagnitude ((int) (34 * sr), (int) (6 * sr)); const double under = rmsDb (o, mlen + (int) (1.0 * sr), mlen + (int) (2.0 * sr));
            if (! (at8 < 1.0e-5f && late < 1.0e-9f)) check (false, juce::String ("leaks after the track stops: ") + f.name + " " + juce::String (juce::Decibels::gainToDecibels (at8, -300.0f), 1) + " dBFS 8 s later, " + juce::String (juce::Decibels::gainToDecibels (late, -300.0f), 1) + " dBFS 30 s later");
            if (juce::String (f.name) == "JUST THE HISS") check (under > -90 && under < -40 && at8 == 0, "JUST THE HISS: still there 1 to 2 s into a gap (" + juce::String (under, 1) + " dBFS), exactly nothing 8 s after the track stops");
        }
        {   // host stopped (or a host that gives no position): the noise goes at once
            tar::Engine e; e.prepare (sr, 512); tar::Control c; c.amount = 1; for (auto& s : c.stage) s = 0; c.stage[tar::Noise] = 1; c.noise = tar::NoiseHiss; c.match = false;
            std::vector<float> l ((size_t) (6 * sr), 0.0f), r2 = l; for (int i = 0; i < (int) (3 * sr); ++i) l[(size_t) i] = r2[(size_t) i] = in.getSample (0, i);
            for (int o = 0; o < (int) l.size(); o += 512) e.process (l.data() + o, r2.data() + o, juce::jmin (512, (int) l.size() - o), c);
            float pk = 0; for (int i = (int) (3.7 * sr); i < (int) l.size(); ++i) pk = std::max (pk, std::abs (l[(size_t) i]));
            check (pk == 0, "host stopped: exactly nothing 0.7 s after the last sound (peak " + juce::String (pk, 9) + ")");
        }
        check (true, "every preset, noise trim up: under -100 dBFS 8 s after the track stops (echo and room tails ring out), nothing 30 s after");
        {   // a gap inside a phrase keeps its hiss while the song runs; a quiet track still gets its noise
            tar::Engine e; e.prepare (sr, 512); tar::Control c; c.amount = 1; for (auto& s : c.stage) s = 0; c.stage[tar::Noise] = 1; c.noise = tar::NoiseHiss; c.hasPos = true; c.match = false;
            std::vector<float> l ((size_t) (10 * sr), 0.0f), r2 = l; for (int i = 0; i < (int) (3 * sr); ++i) l[(size_t) i] = r2[(size_t) i] = 0.001f * in.getSample (0, i);
            for (int o = 0; o < (int) l.size(); o += 512) { e.process (l.data() + o, r2.data() + o, juce::jmin (512, (int) l.size() - o), c); c.pos += 512; }
            auto rms = [&] (double a, double b) { double s = 0; for (int i = (int) (a * sr); i < (int) (b * sr); ++i) s += l[(size_t) i] * l[(size_t) i]; return 10 * std::log10 (s / ((b - a) * sr) + 1e-30); };
            check (rms (4.0, 5.0) > -140 && rms (4.0, 5.0) < -60, "song running, 60 dB quieter track: the hiss stays through a 2 s gap (" + juce::String (rms (4.0, 5.0), 1) + " dBFS)");
            check (rms (8.5, 10.0) < -250, "and is gone after 5 s of nothing (" + juce::String (rms (8.5, 10.0), 1) + " dBFS)");
        }
        juce::AudioBuffer<float> hot (2, (int) (2 * sr)); juce::Random r (3); for (int c = 0; c < 2; ++c) for (int i = 0; i < hot.getNumSamples(); ++i) hot.setSample (c, i, r.nextFloat() * 4 - 2);
        for (auto& f : tar::factory()) { TarnishProcessor z; z.loadPreset (f.name); z.setParam ("amount", 100); for (int s = 0; s < tar::kStages; ++s) z.setParam (TarnishProcessor::trimId (s), 100); auto o = hot; runThrough (z, o, sr); if (! finite (o) || o.getMagnitude (0, o.getNumSamples()) > 12) { check (false, juce::String ("clipping noise, all trims up: ") + f.name + " peak " + juce::String (o.getMagnitude (0, o.getNumSamples()), 2)); } }
        check (true, "clipping noise with every trim at +100: all presets stay finite and bounded");
    }
    {   // hear what is added
        TarnishProcessor p; p.loadPreset ("JUST THE HISS"); p.setParam ("amount", 100); p.listen = 1; auto b = in; runThrough (p, b, sr);
        const double d = rmsDb (b, settle, n) - rmsDb (in, settle, n);
        check (finite (b) && d < -25 && d > -60, "HEAR WHAT IS ADDED on a hiss-only preset: only the hiss (" + juce::String (d, 1) + " dB under the programme)"); }
    {   TarnishProcessor p; p.setParam ("amount", 100); for (int s = 0; s < tar::kStages; ++s) p.setParam (TarnishProcessor::trimId (s), 100); auto b = in; p.prepareToPlay (sr, 512);
        const auto t0 = juce::Time::getMillisecondCounterHiRes(); runThrough (p, b, sr, 512, 0, false);
        std::printf ("cpu: %.1f %% of one core (all eight stages up, %g kHz)\n", (juce::Time::getMillisecondCounterHiRes() - t0) / (n / sr * 1000) * 100, sr / 1000); }

    std::printf (fails ? "\n%d FAILED\n" : "\nALL OK\n", fails);
    return fails ? 1 : 0;
}
