// shared by the MERGE test tools: made-up drum samples (no audio files needed), written as WAVs for MERGE to load
#pragma once
#include "PluginProcessor.h"
#include <random>

namespace sig
{
enum Kind { Kick, Snare, Top, Sub, KickSharp, SnareRim, Clap };
inline juce::AudioBuffer<float> make (Kind kind, double sr, double lead = 0.02)
{
    const int n = (int) (0.6 * sr), pre = (int) (lead * sr); juce::AudioBuffer<float> a (2, n + pre); a.clear(); std::mt19937 rng (7 + (unsigned) kind); std::uniform_real_distribution<float> u (-1, 1);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr; float v = 0;
        if (kind == Kick)      v = (float) (0.8 * std::exp (-t * 14) * std::sin (2 * 3.14159265 * (50 + 90 * std::exp (-t * 40)) * t) + 0.25 * std::exp (-t * 900) * u (rng));
        if (kind == Snare)     v = (float) (0.5 * std::exp (-t * 22) * (0.6 * u (rng) + 0.4 * std::sin (2 * 3.14159265 * 190 * t)));
        if (kind == Top)       v = (float) (0.35 * std::exp (-t * 60) * u (rng));
        if (kind == Sub)       v = (float) (0.7 * std::exp (-t * 6) * std::sin (2 * 3.14159265 * 53.0 * t));                                  // a steady low note, a little off the kick's
        if (kind == KickSharp) v = (float) (0.8 * std::exp (-t * 10) * std::sin (2 * 3.14159265 * 55.0 * t) + 0.3 * std::exp (-t * 700) * u (rng)); // a kick with a steady 55 Hz body
        if (kind == SnareRim)  v = (float) (0.45 * std::exp (-t * 30) * (0.45 * u (rng) + 0.55 * std::sin (2 * 3.14159265 * 236 * t)) + 0.3 * std::exp (-t * 500) * u (rng));       // a tighter snare, a little higher
        if (kind == Clap)      { const double b = std::fmod (t, 0.011); v = (float) (0.4 * (t < 0.033 ? std::exp (-b * 400) : std::exp (-(t - 0.033) * 28)) * u (rng)); }                     // three bursts, then a tail
        a.setSample (0, i + pre, v); a.setSample (1, i + pre, v);
    }
    return a;
}
inline juce::File wav (Kind kind, const juce::String& name, double sr = 48000)
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("merge-tests"); dir.createDirectory();
    const auto f = dir.getChildFile (name + ".wav"); f.deleteFile(); const auto a = make (kind, sr);
    juce::WavAudioFormat fmt; std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
    if (auto* w = fmt.createWriterFor (os.get(), sr, 2, 24, {}, 0)) { os.release(); std::unique_ptr<juce::AudioFormatWriter> wr (w); wr->writeFromAudioSampleBuffer (a, 0, a.getNumSamples()); }
    return f;
}
inline double rmsDb (const juce::AudioBuffer<float>& b, int from, int to)
{
    double s = 0; from = juce::jlimit (0, b.getNumSamples(), from); to = juce::jlimit (from, b.getNumSamples(), to); if (to <= from) return -200.0;
    for (int i = from; i < to; ++i) s += (double) b.getSample (0, i) * b.getSample (0, i);
    return 10 * std::log10 (s / (to - from) + 1e-30);
}
}
