#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>

// SECTIONS - MANUAL (shared, identical in PEAKSLAYER and SNAPLINE): the song's parts as you type them.
// Each part has a start (in bars - quarter notes from the song start, follows the tempo - or in seconds), a GAIN
// (dB, -24..+24, added to the plugin's own push into the clipper/limiter; the plugin keeps the total at 0 dB or more -
// a part never takes the signal under its input level),
// a FADE (ms: how it crossfades in; 0 = on its exact first sample) and up to three settings that replace the plugin's
// own knobs while the part plays (a setting left empty: the knob; PartsKnobs in PartsUI.h moves the knobs to them). The part that's playing is found from the host's
// song position each block; a part change inside a block lands on its exact sample. With no song position (or the song stopped without one) it keeps the part
// it's in. No allocation, no locks: the editor writes the atomics, the audio thread reads them.
namespace nd
{
struct PartsRuntime
{
    static constexpr int kMax = 32, kVals = 3;
    struct Slot
    {
        std::atomic<double> ppq { -1.0 }, sec { -1.0 };              // the start (either may be unset: -1)
        std::atomic<float> push { 0.0f };                            // (the part's GAIN, dB, -24..+24)
        std::atomic<float> fadeMs { 0.0f };
        std::array<std::atomic<float>, kVals> val {};
        std::array<std::atomic<bool>, kVals> has {};
    };
    std::array<Slot, kMax> slots;
    std::atomic<int> count { 0 };
    std::atomic<bool> manual { false };                             // (on whenever there are parts)

    // what the host says (for SET, ADD and the editor's NOW readout) and which part plays
    std::atomic<double> posPpq { -1.0 }, posSec { -1.0 }, posBarLen { 4.0 }, posBeatLen { 1.0 }, posBpm { 120.0 };
    std::atomic<bool> havePos { false }, playing { false };
    std::atomic<int> current { -1 };
    std::atomic<float> gainBase { std::nanf ("") };                 // (SNAPLINE: the GAIN knob's own value; a part's GAIN is relative to it here)

    void prepare (double sampleRate)
    {
        fs = sampleRate; cur = -1; rampLeft = 0; pushNow = 0.0; nextAt = -1; nextIdx = -1; idxInBlock = 0;
        for (auto& v : valNow) v = std::nan ("");
    }

    // once per block, before the samples. knob[]: the plugin's own values of the three settings (raw parameter units)
    void beginBlock (bool hasPos, bool isPlaying, double ppq, double sec, double bpm, double barLen, double beatLen, int n, const float* knob)
    {
        havePos.store (hasPos); playing.store (isPlaying);
        if (hasPos) { posPpq.store (ppq); posSec.store (sec); posBpm.store (bpm > 1.0 ? bpm : 120.0); posBarLen.store (barLen); posBeatLen.store (beatLen); }
        for (int k = 0; k < kVals; ++k) knobNow[(size_t) k] = knob != nullptr ? knob[k] : 0.0f;
        const int cnt = std::clamp (count.load(), 0, kMax);
        const double b = bpm > 1.0 ? bpm : 120.0;
        int idx = cur; nextAt = -1; nextIdx = -1; idxInBlock = 0;
        if (hasPos)
        {
            idx = find (cnt, ppq, sec, b, 0.0);
            // a part that starts inside this block: switch on its sample
            double best = 1e30;
            for (int i = 0; i < cnt; ++i)
            {
                const double s = untilStart (i, ppq, sec, b);
                if (s > 0.0 && s < n / fs && s < best) { best = s; nextIdx = i; }
            }
            if (nextIdx >= 0) nextAt = std::clamp ((int) std::lround (best * fs), 1, n - 1);
        }
        if (! manual.load()) { cur = idx; current.store (cur); setTargets (cur); pushNow = pushT; for (int k = 0; k < kVals; ++k) valNow[(size_t) k] = valT[(size_t) k]; rampLeft = 0; return; }
        if (idx != cur || std::isnan (valNow[0])) switchTo (idx, std::isnan (valNow[0]) ? 0 : fadeSamples (idx));
        else
        {   // the same part: follow live edits (and the knobs) with a short glide
            const float pT = pushT; std::array<float, kVals> vT = valT;
            setTargets (cur);
            bool moved = std::abs (pT - pushT) > 1e-4f;
            for (int k = 0; k < kVals; ++k) moved = moved || std::abs (vT[(size_t) k] - valT[(size_t) k]) > 1e-6f;
            if (moved) startRamp ((int) (0.02 * fs));
        }
    }
    // per sample (in order): the push offset now (dB)
    double tick()
    {
        if (idxInBlock++ == nextAt && nextIdx >= 0 && manual.load()) switchTo (nextIdx, fadeSamples (nextIdx));
        if (rampLeft > 0)
        {
            pushNow += pushStep; for (int k = 0; k < kVals; ++k) valNow[(size_t) k] += valStep[(size_t) k];
            if (--rampLeft == 0) { pushNow = pushT; valNow = valT; }
        }
        return pushNow;
    }
    // the block's samples at once (block-rate users): the values at the block's end
    double advance (int n) { double p = pushNow; for (int i = 0; i < n; ++i) p = tick(); return p; }
    float value (int k) const { return valNow[(size_t) std::clamp (k, 0, kVals - 1)]; }

private:
    double untilStart (int i, double ppq, double sec, double bpm) const      // seconds from now to part i's start (<0: started)
    {
        const auto& s = slots[(size_t) i];
        const double sp = s.ppq.load(), ss = s.sec.load();
        if (sp >= 0.0 && ppq > -1e9) return (sp - ppq) * 60.0 / bpm;
        if (ss >= 0.0) return ss - sec;
        return 1e30;
    }
    int find (int cnt, double ppq, double sec, double bpm, double) const       // the part that started most recently
    {
        int best = -1; double bestE = 1e30;
        for (int i = 0; i < cnt; ++i)
        {
            const double e = -untilStart (i, ppq, sec, bpm);
            if (e >= -1e-9 && e < bestE) { bestE = e; best = i; }
        }
        return best;
    }
    int fadeSamples (int idx) const       // (the fade into part idx; 1 sample = an exact switch on that sample)
    {
        const float ms = idx >= 0 && idx < kMax ? slots[(size_t) idx].fadeMs.load() : 0.0f;
        return std::max (1, (int) std::lround (std::clamp (ms, 0.0f, 10000.0f) * 0.001 * fs));
    }
    void setTargets (int idx)
    {
        if (idx < 0) { pushT = 0.0f; for (int k = 0; k < kVals; ++k) valT[(size_t) k] = knobNow[(size_t) k]; return; }
        const auto& s = slots[(size_t) idx];
        pushT = std::clamp (s.push.load(), -24.0f, 24.0f);
        for (int k = 0; k < kVals; ++k) valT[(size_t) k] = s.has[(size_t) k].load() ? s.val[(size_t) k].load() : knobNow[(size_t) k];
    }
    void switchTo (int idx, int samples)
    {
        cur = idx; current.store (idx); setTargets (idx);
        if (std::isnan (valNow[0])) { pushNow = pushT; valNow = valT; rampLeft = 0; return; }
        startRamp (samples);
    }
    void startRamp (int samples)
    {
        rampLeft = std::max (1, samples);
        pushStep = (pushT - pushNow) / rampLeft;
        for (int k = 0; k < kVals; ++k) valStep[(size_t) k] = (valT[(size_t) k] - valNow[(size_t) k]) / (float) rampLeft;
    }

    double fs = 48000.0, pushNow = 0.0, pushStep = 0.0;
    float pushT = 0.0f;
    std::array<float, kVals> valNow {}, valT {}, valStep {}, knobNow {};
    int cur = -1, rampLeft = 0, nextAt = -1, nextIdx = -1, idxInBlock = 0;
};
} // namespace nd
