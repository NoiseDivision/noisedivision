// Shared by PluginTest and Shot: a host's playhead, and driving ALLIGATER through it.
#pragma once
#include "PluginEditor.h"

struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120; bool playing = true, give = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        if (! give) return {};
        PositionInfo p; p.setPpqPosition (ppq); p.setBpm (bpm); p.setIsPlaying (playing);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 }); p.setTimeInSeconds (ppq * 60.0 / bpm); return p;
    }
};
inline void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// stereo in, stereo out (plus an optional sidechain), in blocks; the song moves on with the samples
inline void run (AlligaterProcessor& p, FakeHead& h, std::vector<float>& L, std::vector<float>& R, int block = 512, double sr = 48000,
                 const std::vector<float>* sc = nullptr, juce::MidiBuffer* notesAt0 = nullptr)
{
    for (size_t i = 0; i < L.size(); i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, L.size() - i);
        juce::AudioBuffer<float> b (4, n);
        b.copyFrom (0, 0, L.data() + i, n); b.copyFrom (1, 0, R.data() + i, n);
        for (int c = 2; c < 4; ++c) { if (sc) b.copyFrom (c, 0, sc->data() + i, n); else b.clear (c, 0, n); }
        juce::MidiBuffer m; if (notesAt0 && i == 0) m = *notesAt0;
        p.processBlock (b, m);
        std::copy (b.getReadPointer (0), b.getReadPointer (0) + n, L.data() + i); std::copy (b.getReadPointer (1), b.getReadPointer (1) + n, R.data() + i);
        if (h.playing) h.ppq += n / sr * h.bpm / 60.0;
    }
}
inline std::vector<float> sine (double hz, int n, float amp, double sr = 48000) { std::vector<float> x ((size_t) n); for (int i = 0; i < n; ++i) x[(size_t) i] = amp * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / sr); return x; }
inline std::vector<float> noise (int n, float amp, int seed) { juce::Random r (seed); std::vector<float> x ((size_t) n); for (auto& v : x) v = amp * (r.nextFloat() * 2 - 1); return x; }
inline double rms (const std::vector<float>& x, size_t a, size_t b) { double s = 0; b = std::min (b, x.size()); for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, b - a)); }
inline double db (double v) { return 20 * std::log10 (std::max (1e-12, v)); }
inline std::vector<float> saws (int n, int seed, double sr = 48000)
{
    juce::Random r (seed); std::vector<float> x ((size_t) n, 0.0f);
    for (double f0 : { 220.0, 261.63, 329.63 }) for (int v = 0; v < 5; ++v) { const double f = f0 * std::pow (2.0, (v - 2) * 10 / 1200.0); double ph = r.nextDouble(); for (auto& s : x) { s += 0.03f * (float) (2 * ph - 1); ph += f / sr; ph -= std::floor (ph); } }
    return x;
}
