// shared by the test tools: a host transport, so TARNISH knows the song position (its randomness follows it)
#pragma once
#include "PluginProcessor.h"
struct Transport : juce::AudioPlayHead
{
    juce::int64 pos = 0; double bpm = 120; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (pos); p.setBpm (bpm); p.setIsPlaying (playing); return p; }
};
// runs a buffer through the plugin from song position `from`, in blocks of `block`
inline void runThrough (TarnishProcessor& p, juce::AudioBuffer<float>& buf, double sr, int block = 512, juce::int64 from = 0, bool prepare = true)
{
    Transport tp; tp.pos = from; p.setPlayHead (&tp); juce::MidiBuffer m; if (prepare) p.prepareToPlay (sr, block);
    for (int s = 0; s < buf.getNumSamples(); s += block)
    {
        const int n = juce::jmin (block, buf.getNumSamples() - s); juce::AudioBuffer<float> blk (buf.getArrayOfWritePointers(), buf.getNumChannels(), s, n);
        p.processBlock (blk, m); tp.pos += n;
    }
    p.setPlayHead (nullptr);
}
