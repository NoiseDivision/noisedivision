// shared by the test tools: made-up tracks to run through QUENCH (no audio files needed), and a block runner
#pragma once
#include "PluginProcessor.h"
#include <random>

namespace sig
{
// a drum loop of sorts: kicks, snares and hats at 120 bpm
inline juce::AudioBuffer<float> drums (double sr, double secs)
{
    juce::AudioBuffer<float> b (2, (int) (secs * sr)); b.clear(); std::mt19937 rng (7); std::uniform_real_distribution<float> u (-1, 1);
    const int step = (int) (sr * 0.125);
    for (int s = 0; s * step < b.getNumSamples(); ++s)
    {
        const int at = s * step, k = s % 8;
        auto add = [&] (int len, auto f) { for (int i = 0; i < len && at + i < b.getNumSamples(); ++i) { const float v = f ((double) i / sr); b.addSample (0, at + i, v); b.addSample (1, at + i, v); } };
        if (k == 0 || k == 5) add ((int) (0.25 * sr), [&] (double t) { return (float) (0.8 * std::exp (-t * 14) * std::sin (2 * 3.14159265 * (50 + 90 * std::exp (-t * 40)) * t)); });
        if (k == 4) add ((int) (0.2 * sr), [&] (double t) { return (float) (0.5 * std::exp (-t * 22) * (0.6 * u (rng) + 0.4 * std::sin (2 * 3.14159265 * 190 * t))); });
        add ((int) (0.05 * sr), [&] (double t) { return (float) ((k % 2 ? 0.07 : 0.12) * std::exp (-t * 90) * u (rng)); });
    }
    return b;
}
// a sung line of sorts: a tone with vibrato whose loudness wanders by some 18 dB, in phrases with gaps
inline juce::AudioBuffer<float> voice (double sr, double secs)
{
    juce::AudioBuffer<float> b (2, (int) (secs * sr)); double ph = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = (double) i / sr, phrase = std::fmod (t, 2.4);
        const double gate = phrase < 1.9 ? std::min (1.0, phrase / 0.04) * std::min (1.0, (1.9 - phrase) / 0.08) : 0.0;
        const double lvl = 0.06 + 0.4 * (0.5 + 0.5 * std::sin (t * 2.1)) * (0.5 + 0.5 * std::sin (t * 0.63 + 1));
        ph += 2 * 3.14159265 * (220 + 4 * std::sin (t * 34)) / sr;
        const float v = (float) (gate * lvl * (std::sin (ph) + 0.4 * std::sin (2 * ph) + 0.2 * std::sin (3 * ph)) / 1.3);
        b.setSample (0, i, v); b.setSample (1, i, v);
    }
    return b;
}
inline double rmsDb (const juce::AudioBuffer<float>& b, int from, int to)
{
    double s = 0; for (int c = 0; c < b.getNumChannels(); ++c) for (int i = from; i < to; ++i) s += (double) b.getSample (c, i) * b.getSample (c, i);
    return 10 * std::log10 (s / ((double) b.getNumChannels() * (to - from)) + 1e-30);
}
inline double peakDb (const juce::AudioBuffer<float>& b, int from, int to) { return 20 * std::log10 ((double) b.getMagnitude (from, to - from) + 1e-15); }
}
inline void runThrough (QuenchProcessor& p, juce::AudioBuffer<float>& buf, double sr, int block = 512, bool prepare = true)
{
    juce::MidiBuffer m; if (prepare) { p.setRateAndBufferSizeDetails (sr, block); p.prepareToPlay (sr, block); }
    for (int s = 0; s < buf.getNumSamples(); s += block)
    {
        const int n = juce::jmin (block, buf.getNumSamples() - s); juce::AudioBuffer<float> blk (buf.getArrayOfWritePointers(), buf.getNumChannels(), s, n);
        p.processBlock (blk, m);
    }
}
