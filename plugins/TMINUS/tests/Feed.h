// Shared by PluginTest and Shot: a host's playhead, and driving T-MINUS through it.
#pragma once
#include "PluginEditor.h"

struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0, bpm = 128; bool playing = false, give = true; int num = 4, den = 4;
    juce::Optional<PositionInfo> getPosition() const override
    {
        if (! give) return {};
        PositionInfo p; p.setPpqPosition (ppq); p.setBpm (bpm); p.setIsPlaying (playing);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { num, den });
        const double bar = num * 4.0 / den; p.setPpqPositionOfLastBarStart (std::floor (ppq / bar) * bar);
        p.setTimeInSeconds (ppq * 60.0 / bpm); return p;
    }
};
inline void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
// one block at the head's position (the processor reads the position there)
inline void block (TMinusProcessor& p, int n = 512)
{
    juce::AudioBuffer<float> b (2, n); b.clear(); juce::MidiBuffer m; p.processBlock (b, m);
}
inline double barPpq (int bar) { return (bar - 1) * 4.0; }      // (4/4)
