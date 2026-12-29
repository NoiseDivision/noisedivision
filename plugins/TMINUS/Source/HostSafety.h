#pragma once
// Three small things every Noise Division plugin does for the host. The same file sits in each plugin's Source folder.
//   cleanInput        a NaN or an infinity from a plugin upstream becomes silence, so it can't get stuck in filters for good
//   HostBypass        bypassed by the host, the plugin passes the untouched sound delayed by the latency it reports
//   LatencyReporter   a latency change is told to the host from the message thread, not from the audio thread
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cstring>
#include <vector>

namespace nd
{
// Samples that are not finite become 0. True if there were any. (Tested on the bits, so fast-math can't optimise it away.)
inline bool cleanInput (juce::AudioBuffer<float>& buffer)
{
    bool any = false;
    const int n = buffer.getNumSamples();
    for (int c = 0; c < buffer.getNumChannels(); ++c)
    {
        const float* r = buffer.getReadPointer (c);
        juce::uint32 seen = 0;
        for (int i = 0; i < n; ++i) { juce::uint32 u; std::memcpy (&u, r + i, sizeof (u)); seen |= (u & 0x7f800000u) == 0x7f800000u ? 1u : 0u; }
        if (seen == 0) continue;
        float* w = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i) { juce::uint32 u; std::memcpy (&u, w + i, sizeof (u)); if ((u & 0x7f800000u) == 0x7f800000u) w[i] = 0.0f; }
        any = true;
    }
    return any;
}

// Keeps the last stretch of the track's input. push() on every normal block; bypass() when the host has bypassed the plugin.
class HostBypass
{
public:
    // maxSeconds: at least the longest latency the plugin can report
    void prepare (double sampleRate, int channels, double maxSeconds = 0.25)
    {
        int want = 16384; const int need = (int) (sampleRate * maxSeconds) + 8192;
        while (want < need) want <<= 1;
        nch = juce::jmax (1, channels); cap = want; pos = 0;
        ring.assign ((size_t) nch * (size_t) cap, 0.0f);
    }
    // the input of this block, before the plugin changes it
    void push (const juce::AudioBuffer<float>& buffer, int mainChannels)
    {
        const int n = buffer.getNumSamples(), ch = juce::jmin (mainChannels, nch, buffer.getNumChannels());
        if (cap == 0) return;
        for (int c = 0; c < ch; ++c)
        {
            const float* in = buffer.getReadPointer (c); float* d = ring.data() + (size_t) c * (size_t) cap; int p = pos;
            for (int i = 0; i < n; ++i) { d[p] = in[i]; p = (p + 1) & (cap - 1); }
        }
        pos = (pos + n) & (cap - 1);
    }
    // the block becomes its own input, `latency` samples late; output channels beyond the input are cleared
    void bypass (juce::AudioBuffer<float>& buffer, int mainChannels, int totalOutputs, int latency)
    {
        const int n = buffer.getNumSamples(), ch = juce::jmin (mainChannels, nch, buffer.getNumChannels());
        if (cap > 0)
        {
            const int lat = juce::jlimit (0, cap - 1, latency);
            for (int c = 0; c < ch; ++c)
            {
                float* io = buffer.getWritePointer (c); float* d = ring.data() + (size_t) c * (size_t) cap; int p = pos;
                for (int i = 0; i < n; ++i) { const float x = io[i]; d[p] = x; io[i] = d[(p - lat) & (cap - 1)]; p = (p + 1) & (cap - 1); }
            }
            pos = (pos + n) & (cap - 1);
        }
        for (int c = juce::jmax (0, mainChannels); c < juce::jmin (totalOutputs, buffer.getNumChannels()); ++c) buffer.clear (c, 0, n);
    }

private:
    std::vector<float> ring; int nch = 0, cap = 0, pos = 0;
};

// The audio thread says what the latency is now; the host hears it from the message thread a moment later.
// In a bounce (not real time) it is told at once, so the render stays aligned.
class LatencyReporter : private juce::Timer
{
public:
    explicit LatencyReporter (juce::AudioProcessor& p) : proc (p) { startTimerHz (20); }
    ~LatencyReporter() override { stopTimer(); }
    // from prepareToPlay (or any message-thread code): now
    void now (int samples) { want.store (samples); proc.setLatencySamples (samples); }
    // from the audio thread
    void set (int samples)
    {
        want.store (samples);
        if (proc.isNonRealtime() && samples != proc.getLatencySamples()) proc.setLatencySamples (samples);
    }

private:
    void timerCallback() override { const int w = want.load(); if (w >= 0 && w != proc.getLatencySamples()) proc.setLatencySamples (w); }
    juce::AudioProcessor& proc; std::atomic<int> want { -1 };
};
} // namespace nd
