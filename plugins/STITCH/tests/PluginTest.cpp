// STITCH as a host sees it. Prints one line per check; "ALL OK" at the end.
#include "PluginEditor.h"
#include <cstdio>

static int fails = 0;
static void check (bool ok, const char* what, double a = 0, double b = 0) { std::printf ("%s %s  (%.4f, %.4f)\n", ok ? "ok  " : "FAIL", what, a, b); if (! ok) ++fails; }
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static std::vector<float> loud (double sr, int n, float drive, int seed)
{
    std::vector<float> x ((size_t) n); unsigned h = (unsigned) seed * 2654435761u; double ph[3] = { 0, 0.3, 0.6 };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, k = std::fmod (t, 0.5); double s = 0; const double f[3] = { 110, 164.8, 220 };
        for (int v = 0; v < 3; ++v) { ph[v] += f[v] / sr; ph[v] -= std::floor (ph[v]); s += 0.25 * (2 * ph[v] - 1); }
        const double kick = 0.9 * std::exp (-k * 15) * std::sin (2 * stc::kPi * (48 + 80 * std::exp (-k * 40)) * k);
        h = h * 1664525u + 1013904223u; const double hat = (std::fmod (t + 0.25, 0.5) < 0.04 ? 0.3 : 0.03) * ((h >> 8) / 8388608.0 - 1.0);
        x[(size_t) i] = (float) std::clamp ((s + kick + hat) * drive, -0.999, 0.999);
    }
    return x;
}
static void run (StitchProcessor& p, std::vector<float>& L, std::vector<float>& R, int block)
{
    juce::MidiBuffer m;
    for (size_t i = 0; i < L.size(); i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, L.size() - i);
        juce::AudioBuffer<float> b (2, n); b.copyFrom (0, 0, L.data() + i, n); b.copyFrom (1, 0, R.data() + i, n);
        p.processBlock (b, m);
        std::copy (b.getReadPointer (0), b.getReadPointer (0) + n, L.data() + i); std::copy (b.getReadPointer (1), b.getReadPointer (1) + n, R.data() + i);
    }
}
// the engine's own 8x true-peak reading
static double tpDb (const std::vector<float>& x, size_t from, size_t to)
{
    double best = 0; const auto& w = stc::interp().w;
    for (size_t m = from + stc::kHalf; m + stc::kHalf < to; ++m)
    {
        double pk = std::abs (x[m]);
        for (int p = 1; p < stc::kPhases; ++p) { double v = 0; for (int k = 0; k < stc::kTaps; ++k) v += w[p][k] * x[m - (size_t) (stc::kHalf - 1) + (size_t) k]; pk = std::max (pk, std::abs (v)); }
        best = std::max (best, pk);
    }
    return 20 * std::log10 (std::max (best, 1e-12));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 48000; const int n = (int) sr * 4;
    {   // quiet: untouched, exactly as late as reported
        StitchProcessor p; p.prepareToPlay (sr, 512); pump (60);
        const int lat = p.getLatencySamples();
        auto L = loud (sr, n, 0.4f, 1), R = loud (sr, n, 0.4f, 2); const auto L0 = L;
        run (p, L, R, 512);
        bool same = true; for (int i = 0; i + lat < n; ++i) same = same && L[(size_t) (i + lat)] == L0[(size_t) i];
        check (lat > 0 && same, "quiet: every sample untouched, as late as the reported latency", lat);
    }
    {   // loud: under the ceiling, in any block size
        for (int block : { 512, 333, 1 })
        {
            StitchProcessor p; p.prepareToPlay (sr, 512); pump (60);
            auto L = loud (sr, n, 1.6f, 3), R = loud (sr, n, 1.55f, 4); const double in = tpDb (L, (size_t) sr, (size_t) n - 2000);
            run (p, L, R, block);
            const double out = std::max (tpDb (L, (size_t) sr, (size_t) n - 2000), tpDb (R, (size_t) sr, (size_t) n - 2000));
            char what[120]; std::snprintf (what, sizeof what, "loud, blocks of %d: true peak in, out (CEILING -0.2)", block);
            check (in > 1.0 && out <= -0.29, what, in, out);
        }
    }
    {   // LENGTH: the latency follows, and the host is told
        StitchProcessor p; p.prepareToPlay (sr, 512); pump (60); const int l0 = p.getLatencySamples();
        p.setParam ("length", 2.0f); std::vector<float> L (4800, 0.0f), R = L; run (p, L, R, 480); pump (200);
        check (p.getLatencySamples() > l0 + 100, "LENGTH 2 ms: a longer latency, told to the host", l0, p.getLatencySamples());
    }
    {   // DELTA: what is taken away; with the normal output it adds back to the input
        StitchProcessor a, b; a.prepareToPlay (sr, 512); b.prepareToPlay (sr, 512); b.setParam ("delta", 1); pump (60);
        auto L = loud (sr, n, 1.8f, 5), R = loud (sr, n, 1.8f, 6); const auto L0 = L; auto L2 = L, R2 = R;
        run (a, L, R, 512); run (b, L2, R2, 512);
        const int lat = a.getLatencySamples(); double err = 0, dE = 0;
        for (int i = (int) sr; i + lat < n; ++i) { err = std::max (err, (double) std::abs (L[(size_t) (i + lat)] + L2[(size_t) (i + lat)] - L0[(size_t) i])); dE += (double) L2[(size_t) (i + lat)] * L2[(size_t) (i + lat)]; }
        check (err < 1e-6 && dE > 0, "DELTA: only what is taken away; output + delta = the input", err, dE);
    }
    {   // state
        StitchProcessor p; p.setParam ("ceiling", -1.0f); p.setParam ("length", 1.2f); p.setParam ("link", 0);
        juce::MemoryBlock mb; p.getStateInformation (mb);
        StitchProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (q.param ("ceiling") + 1.0f) < 0.01f && std::abs (q.param ("length") - 1.2f) < 0.01f && q.param ("link") < 0.5f, "state: saved and loaded", q.param ("ceiling"), q.param ("length"));
    }
    {   // host bypass: the dry, as late as the latency
        StitchProcessor p; p.prepareToPlay (sr, 512); pump (60); const int lat = p.getLatencySamples();
        auto L = loud (sr, 48000, 1.8f, 7), R = L; const auto L0 = L; juce::MidiBuffer m;
        for (size_t i = 0; i < L.size(); i += 512) { const int k = (int) std::min ((size_t) 512, L.size() - i); juce::AudioBuffer<float> b (2, k); b.copyFrom (0, 0, L.data() + i, k); b.copyFrom (1, 0, R.data() + i, k); p.processBlockBypassed (b, m); std::copy (b.getReadPointer (0), b.getReadPointer (0) + k, L.data() + i); }
        bool same = true; for (size_t i = 0; i + (size_t) lat < L.size(); ++i) same = same && L[i + (size_t) lat] == L0[i];
        check (same, "host bypass: the untouched sound, as late as the latency", lat);
    }
    {   // the window: clicks do what they say
        StitchProcessor p; p.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* se = dynamic_cast<StitchEditor*> (ed.get());
        auto& ui = se->ui();
        auto click = [&] (float x, float y) { const juce::Point<float> pt (x, y); auto e = juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pt, {}, 1.0f, 0, 0, 0, 0, &ui, &ui, juce::Time::getCurrentTime(), pt, juce::Time::getCurrentTime(), 1, false); ui.mouseDown (e); ui.mouseUp (e); };
        click (514 + 278 - 50, 298 + 58);  check (p.param ("link") < 0.5f, "LINK button turns linking off");
        click (514 + 278 - 52, 298 + 81);  check (p.param ("delta") > 0.5f, "DELTA button turns delta on");
        auto L = loud (sr, 48000, 2.0f, 8), R = L; p.setParam ("delta", 0); run (p, L, R, 512);
        check (p.engine.report.fixes.load() > 0, "fixes are counted", p.engine.report.fixes.load());
        click (28 + 16 + 2 * 113.5f + 50, 298 + 80); check (p.engine.report.fixes.load() == 0, "clicking FIXES counts again from 0");
        ui.pullNow(); juce::Image img (juce::Image::ARGB, 820, 470, true); { juce::Graphics g (img); ui.paintEntireComponent (g, true); }
        check (true, "window painted");
    }
    std::printf (fails ? "%d FAILED\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
