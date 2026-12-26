#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "HostSafety.h"
#include "LoudnessMeter.h"
#include "PresetManager.h"
#include "ClipModes.h"
#include "LongLows.h"
#include "Sections.h"
#include "PartsUI.h"
#include <array>
#include <atomic>
#include <cmath>

class PeakSlayerProcessor : public juce::AudioProcessor
{
public:
    PeakSlayerProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // bypassed by the host: the dry sound, at the reported latency
    nd::HostBypass hostBypass;
    nd::LatencyReporter latencyReport { *this };
    int preparedBlock = 512;                            // the block size the host announced: larger blocks are processed in pieces

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PEAKSLAYER"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }   // a nameless program fails the VST3 validator
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- constants measured from the reference clipper
    static constexpr float kCeilingDb   = -0.1f;        // fixed output ceiling
    static constexpr float kCeilingLin  = 0.98855309f;
    static constexpr float kKneeMatched = 0.413f;       // knee width / ceiling at SHAPE = centre
    static constexpr float kKneeSoftest = 1.5f;         // knee width / ceiling at SHAPE = full soft
    static constexpr float kDriveRange  = 15.0f;        // dB of drive across the CLIP knob

    static float driveDbFromKnob (float k) noexcept { return kCeilingDb + kDriveRange * k; }

    // SHAPE: -1 = softest, 0 = the measured curve, +1 = hard clip (no knee)
    static float kneeFromShape (float s) noexcept
    {
        return s <= 0.0f ? kKneeMatched + (kKneeSoftest - kKneeMatched) * (-s)
                         : kKneeMatched * (1.0f - s);
    }

    static constexpr float kClipDefault = 0.0f;          // CLIP starts at 0: the line at 0 dB, no extra gain

    // ---- modes. DRUMS is the original PEAKSLAYER curve (old sessions and presets load into it and sound the same)
    enum Mode { Clean = 0, Drums, Mask, Erode, kModes };   // Erode is shown as SLAY
    static const char* modeName (int m) { static const char* n[] = { "CLEAN", "DRUMS", "MASK", "SLAY" }; return n[juce::jlimit (0, 3, m)]; }
    static bool masked (int m) noexcept { return m == Mask; }
    static bool eroded (int m) noexcept { return m == Erode; }

    // oversampling with HQ on: OS = AUTO (4x; CLEAN 8x), 2x, 4x, 8x or 16x. As stages of 2x: 1..4 (0 = off)
    static int stagesFor (int mode, bool hq, int osChoice) noexcept
    {
        if (! hq) return 0;
        if (osChoice <= 0) return mode == Clean ? 3 : 2;
        return juce::jlimit (1, 4, osChoice);
    }

    // the line on the display, in dB under 0 dBFS of the signal after INPUT: where clipping starts. (CLIP 0..11 = 0..-15 dB)
    static float lineDbFromKnob (float k) noexcept { return -kDriveRange * k; }
    static float knobFromLineDb (float db) noexcept { return juce::jlimit (0.0f, 1.0f, -db / kDriveRange); }

    // CLEAN's curve: the same family, with half the knee (it starts bending later, so less of the sound is touched)
    static float kneeClean (float s) noexcept { return 0.5f * kneeFromShape (s); }

    // the top and bottom clip levels (linear, at the output) from ASYM: the deeper line clips lower
    static void asymLevels (float asymDb, float& cTop, float& cBottom) noexcept
    {
        const float g = juce::Decibels::decibelsToGain (-std::abs (asymDb));
        cTop = asymDb < 0.0f ? kCeilingLin * g : kCeilingLin;
        cBottom = asymDb > 0.0f ? kCeilingLin * g : kCeilingLin;
    }
    static constexpr float kFilterMin = 20.0f, kFilterMax = 20000.0f; // filter is off at these ends

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };
    LoudnessMeter meter;                                 // measures the plugin's output
    nd::SectionsRider sections;                          // SECTIONS: less push in the parts quieter than the calibrated drop
    nd::PartsModel partsModel; nd::PartsRuntime parts;   // SECTIONS: the song's parts
    nd::PartsKnobs partsKnobs { apvts, partsModel, parts, { "clip", "hpf", "lpf" } };   // (the knobs follow the playing part)
    std::atomic<float> partGainNowDb { 0.0f };           // (the playing part's gain as applied: after the 0 dB floor)
    bool partsOpen = false;                              // (the PARTS panel was open: the editor opens it again when it's recreated)
    std::atomic<float> partPushDb { 0.0f }; bool partsManual = false, learnPlaying = false, learnHasPos = false; double learnPos[3] { -1, -1, 120 };
    static bool pos_playing (bool playing, bool) { return playing; }
    long long testCalAt = -1, testPos = 0;               // (tests: CALIBRATE at a point of a render)
    std::atomic<float> inputPeak { 0.0f };               // linear peak of the incoming signal, max since last read

    // Scope ring buffers: written on the audio thread, read by the editor.
    static constexpr int scopeSize = 1 << 15;
    std::array<std::atomic<float>, scopeSize> scopeIn, scopeOut;
    std::atomic<int> scopeWrite { 0 };
    std::atomic<int> scopeCount { 0 };
    // the DAW's position at the start of the newest block, for the display's bars: where in the scope ring that block
    // starts, its position in quarter notes, the tempo, a bar's length in quarter notes and where the last bar began.
    // Written as a set: syncSeq is odd while it is being written (the reader tries again)
    struct HostSync { int pos = 0; double ppq = 0, bpm = 0, barLen = 4, barStart = 0; bool playing = false; };
    std::atomic<unsigned> syncSeq { 0 };
    std::atomic<int> syncPos { 0 };
    std::atomic<double> syncPpq { 0.0 }, syncBpm { 0.0 }, syncBarLen { 4.0 }, syncBarStart { 0.0 };
    std::atomic<bool> syncPlaying { false };
    bool readSync (HostSync& h) const noexcept
    {
        for (int tries = 0; tries < 4; ++tries)
        {
            const unsigned a = syncSeq.load (std::memory_order_acquire);
            if (a & 1u) continue;
            h.pos = syncPos.load(); h.ppq = syncPpq.load(); h.bpm = syncBpm.load(); h.barLen = syncBarLen.load();
            h.barStart = syncBarStart.load(); h.playing = syncPlaying.load();
            if (syncSeq.load (std::memory_order_acquire) == a) return true;
        }
        return false;
    }     // samples written in all (wraps far later than the ring), for the display's history
    // the erosion threshold's movement for the display (how deep it reaches now, 0..1 of the depth)
    std::atomic<float> erodeNow { 0.0f };
    // MASK: how much the masking left to the plain ceiling (for the display: 0 = all hidden)
    int currentLatency() const noexcept { return getLatencySamples(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static float clip (float x, float ceiling, float knee) noexcept;
    static float clipAsym (float x, float cTop, float cBottom, float knee) noexcept
    {
        return x >= 0.0f ? clip (x, cTop, knee) : clip (x, cBottom, knee);
    }

    void setProcessingRate (double rate) noexcept;
    int latencyFor (int mode, int stages) const noexcept;
    void processMask (juce::AudioBuffer<float>&, int stages);

    int lastMode = Drums, lastStages = 2;
    bool lastSmooth = false;
    int lastGuard = 0;   // where the peak limiter sits: 0 off, 1 after the clipper, 3 on the final output (SAFE)
    bool safeGuardNow = false;   // SAFE + SMOOTH: the 1 ms peak limiter runs on the final output instead
    bool deltaNow = false;       // DELTA: only what the clipping takes away
    int fadePos = 1 << 30, fadeLen = 1920;     // after a latency change: 20 ms silent, then 20 ms fading in


    // the oversamplers, one per factor ([s] = 2^s x, s = 1..4): IIR (DRUMS, ERODE), linear-phase FIR with an exact
    // latency (CLEAN), and a 4-channel IIR for MASK's last stage (the wet and the dry go through it together)
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 5> osIir, osFir, osQuad;
    juce::dsp::Oversampling<float>* osFor (int mode, int stages) const noexcept
    {
        if (stages <= 0) return nullptr;
        return (masked (mode) ? osQuad : (mode == Clean ? osFir : osIir))[(size_t) stages].get();
    }

    // MASK
    ps::MaskClipper maskClipper;
    std::array<ps::DelayLine, 2> maskBandDelay, maskRestDelay, maskDryDelay;
    juce::AudioBuffer<float> maskWet;

    // ERODE
    ps::ErodeNoise erodeNoise;
    float erodePeak = 0.0f;
    // ERODE's clip is anti-aliased (ADAA, first order): it clips the waveform's area between two samples, not the
    // sample, so the corners fold back far less; the rest and the dry are lined up with its half-sample delay
    // (SLAY: the erosion's own part of the change, shaped: a 2-pole high-pass and a 2-pole low-pass)
    struct Adaa { float x = 0.0f; ps::HalfDelay band, rest, dry, full; double hp1 = 0, hp2 = 0, hpx1 = 0, hpx2 = 0, lp = 0, lp2 = 0; };
    double eroHpA = 0.0, eroLpA = 1.0; float lastEroTilt = -9.0f;
    void setErodeFilters (double rate) noexcept;      // the erosion filters' coefficients at the clipper's rate
    std::array<Adaa, 2> adaa {};

    // DC: a lopsided clip (split lines) leaves an offset; taken out gently (5 Hz) only while the lines are split
    std::array<float, 2> dcState { 0.0f, 0.0f };
    juce::SmoothedValue<float> dcAmount;

    juce::SmoothedValue<float> driveSmoothed, kneeSmoothed, mixSmoothed, outSmoothed, asymSmoothed, erodeSmoothed;
    bool lastHq = true;

    // Clip band: the HPF / LPF pick out the band that gets clipped. Everything outside
    // it ("rest" = signal minus band) skips the clipper and is added straight back.
    // one set per rate: [s] runs at 2^s x the sample rate
    std::array<juce::dsp::StateVariableTPTFilter<float>, 5> hpFilter, lpFilter;
    juce::AudioBuffer<float> maskQuad;
    // CEILING after the downsampler: HARD = the 1.0 pin (loudest), SMOOTH = a 1 ms peak limiter (cleaner, a little
    // quieter, 1 ms of latency). Only with oversampling (without it nothing rings past the ceiling)
    ps::PeakGuard peakGuard;
    ps::TransientShaper inShaper, outShaper;
    // dither (the last thing): TPDF; "16-bit shaped" pushes its noise up, where the ear is least sensitive
    juce::Random ditherRng; std::array<float, 2> ditherErr {};   // before the clipper and after it (see ClipModes.h)
    ps::HalfDelay scopeHalf;
    bool smoothCeiling() const noexcept { return apvts.getRawParameterValue ("ceil")->load() > 0.5f; }
    bool safeOn() const noexcept { return apvts.getRawParameterValue ("safe")->load() > 0.5f; }
    // the 1 ms peak limiter (and its latency) is in when CEILING is SMOOTH and there is oversampling or SAFE is on
    bool guardFor (int stages) const noexcept { return smoothCeiling() && (stages > 0 || safeOn()); }
    bool hpActive = false, lpActive = false;
    // LONG LOWS (the clip band's way since 1.3): the look-ahead gain driven by the lows, its gains this block and the
    // last few of the block before (to line them up with the oversampler)
    ps::LongLows longLows;
    std::vector<float> llGain;
    static constexpr int kLlHist = 256;
    float llHist[kLlHist] {};
    bool lastLows = true;
    // it only works (and only adds its latency) while the HPF is on: with the clip band at its default the clipper is
    // exactly as before 1.3. (SECTIONS - MANUAL can set the HPF per part: the block's own value is used there)
    bool longLowsOn() const noexcept
    {
        return apvts.getRawParameterValue ("lows")->load() > 0.5f
            && (partsManual ? parts.value (1) : apvts.getRawParameterValue ("hpf")->load()) > kFilterMin + 0.5f;
    }
    double baseSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PeakSlayerProcessor)
};
