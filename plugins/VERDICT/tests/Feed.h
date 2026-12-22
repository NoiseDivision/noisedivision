// Shared by PluginTest and Shot: a host's playhead, a generated song with resonances planted in it, and playing it through the plugin.
#pragma once
#include "PluginEditor.h"
#include "Material.h"
using namespace material;

struct FakeHead : juce::AudioPlayHead
{
    double sr = 48000; juce::int64 at = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (at); p.setTimeInSeconds ((double) at / sr); p.setIsPlaying (playing); return p; }
};
inline void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// a generated song in which the analysis, used directly, finds at least one resonance above the line
inline Case pickCase (int type, double seconds, int& passing)
{
    for (unsigned seed = 11; seed < 60; ++seed)
    {
        Case c = make (seed, type, seconds, 3); verdict::Analyzer a; a.prepare (48000.0, seconds + 2); a.setPosition (0); a.push (c.x.data(), (int) c.x.size());
        verdict::Settings s; if (type == 3) s.expectHits = true; passing = 0; for (auto& e : a.verdict (s)) passing += e.confidence >= (float) verdict::lineFor (e.freq, 0.75);
        if (passing >= 2) return c;
    }
    passing = 0; return make (11, type, seconds, 3);
}
// plays x (mono, on both sides) through the plugin from song position `from`; returns the output's left side
inline std::vector<float> play (VerdictProcessor& p, FakeHead& h, const std::vector<float>& x, int block = 512, juce::int64 from = 0, bool throttle = true)
{
    std::vector<float> out (x.size()); juce::MidiBuffer m; h.at = from; juce::AudioBuffer<float> buf (2, block);
    for (size_t i = 0; i < x.size(); i += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, x.size() - i); buf.setSize (2, n, false, false, true);
        for (int k = 0; k < n; ++k) { buf.setSample (0, k, x[i + (size_t) k]); buf.setSample (1, k, x[i + (size_t) k]); }
        p.processBlock (buf, m); h.at += n; for (int k = 0; k < n; ++k) out[i + (size_t) k] = buf.getSample (0, k);
        if (throttle) while (p.backlog() > 60000) juce::Thread::sleep (1);
    }
    return out;
}
inline bool waitVerdict (VerdictProcessor& p, int before, int ms = 20000) { for (int t = 0; t < ms / 10; ++t) { if (p.verdictCount() > before) return true; juce::Thread::sleep (10); } return false; }
