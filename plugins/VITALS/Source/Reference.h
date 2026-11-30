#pragma once
// VITALS: a reference track. Analysed once, in the background, with the same engine the meters use;
// its averages are then drawn beside your track's in the modules that compare well.
#include "Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace vt
{
struct RefProfile
{
    juce::String name; double seconds = 0, sampleRate = 0;
    // loudness and peaks
    float integrated = -120, lra = 0, truePeak = -120, plr = 0, psr = 0, crest = 0, dr = 0, shortMax = -120;
    std::vector<float> stHist;                         // short-term, 10 per second
    std::vector<float> lowShare;                       // energy under 150 Hz, 10 per second
    // spectrum: mid and side per engine row (dB, averaged over the loud parts)
    std::array<float, Engine::kRows> specMid {}, specSide {};
    // per 1/3 octave: the long-term mid (dB per bin), stereo width (%), correlation
    std::array<float, kBands> ltMid {}, ltStereo {}, width {}, corr {};
    float corrAll = 1, sideUnderMid = -60, mud = 0, harsh = 0;
    std::array<float, 64> pumpLow {}, pumpFull {}; bool pumpValid = false;
    Key key; float bpm = 0;
};

class RefAnalyser : private juce::Thread
{
public:
    RefAnalyser() : juce::Thread ("VITALS reference") {}
    ~RefAnalyser() override { stopThread (4000); }
    // done is called on the message thread, with the profile (or nullptr and a reason)
    void start (const juce::File& f, std::function<void (std::shared_ptr<const RefProfile>, juce::String)> done);
    void cancel() { stopThread (4000); }
    bool busy() const { return isThreadRunning(); }
    float progress() const { return prog.load(); }
    juce::String fileName() const { return file.getFileNameWithoutExtension(); }
private:
    void run() override;
    juce::File file; std::function<void (std::shared_ptr<const RefProfile>, juce::String)> onDone;
    std::atomic<float> prog { 0 };
};
}
