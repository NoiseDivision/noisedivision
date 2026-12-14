#pragma once
// VITALS: everything drawn on screen is analysed here, on the message thread, from the audio the plugin passes through.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Loudness.h"
#include "KeyDetect.h"
#include "Analysis.h"
#include "Prefs.h"
#include "PeakMap.h"
#include <deque>

namespace vt
{
struct RefProfile;
// audio thread -> engine: the last ~11 s of the signal, lock-free (one writer, one reader)
struct Ring
{
    static constexpr int N = 1 << 19;
    std::vector<float> l = std::vector<float> (N, 0.0f), r = std::vector<float> (N, 0.0f);
    std::atomic<juce::int64> written { 0 };
    void push (const float* a, const float* b, int n)
    {
        const auto w = written.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { const auto k = (size_t) ((w + i) & (N - 1)); l[k] = a[i]; r[k] = b ? b[i] : a[i]; }
        written.store (w + n, std::memory_order_release);
    }
};

// what the host says, stamped with the ring position it belongs to
struct HostInfo
{
    std::atomic<double> bpm { 0 }, ppq { 0 }, barPpq { 0 }, rate { 48000 };
    std::atomic<int> num { 4 }, den { 4 };
    std::atomic<bool> playing { false }, hasPpq { false };
    std::atomic<juce::int64> atSample { 0 };
};

constexpr int kRowsLt = 1024;
class Engine : private juce::Timer
{
public:
    Engine (Ring& r, Meters& m, HostInfo& h) : ring (r), meters (m), host (h) {}
    ~Engine() override { stopTimer(); }

    void prepare (double sampleRate);
    double sampleRate() const { return fs; }
    // views (also outside the editor: the strip) register; the engine runs while any is shown
    // rate: kFast (the strip) or kModule (the monitor's and SHOT's modules). How often each repaints follows the
    // drawing quality (prefs::moduleFps, stripFps): the engine ticks 60 times a second either way.
    enum { kFast = 1, kModule = 2 };
    void setQuality (int q) { quality = juce::jlimit (0, 2, q); }
    int drawQuality() const { return quality; }
    void addView (juce::Component* c, int every = kFast) { if (! views.contains (c)) { views.add (c); viewEvery.add (std::max (1, every)); } if (! isTimerRunning()) startTimerHz (60); }
    void removeView (juce::Component* c) { const int i = views.indexOf (c); if (i >= 0) { views.remove (i); viewEvery.remove (i); } if (views.isEmpty() && ! keepOn) stopTimer(); }
    void keepRunning (bool on) { keepOn = on; if (on && ! isTimerRunning() && fs > 0) startTimerHz (30); if (! on && views.isEmpty()) stopTimer(); }   // for the masking map

    // ---- the reference track (when one is loaded and shown)
    std::shared_ptr<const RefProfile> refProfile; bool refShown = true;
    const RefProfile* ref() const { return refShown ? refProfile.get() : nullptr; }
    // ---- the live spectrum for the other instances (96 bands, 30 Hz - 16 kHz, dB, ~100 ms)
    int linkId = -1; std::array<float, 96> liveBands {};   // (kFoldBands)
    // ---- SIDECHAIN: a second signal routed into the plugin (the masking map compares the two)
    const Ring* side = nullptr; std::atomic<bool> sideOn { false }; std::atomic<double> sideHeardMs { -1.0e9 };
    bool sideLive() const { return side != nullptr && sideOn.load() && juce::Time::getMillisecondCounterHiRes() - sideHeardMs.load() < 3000.0; }
    // the mid of the newest 8192 samples of the main input (or the sidechain) in the 96 bands, dB; both measured alike
    void bands96 (bool fromSide, std::array<float, 96>& out);
    void tick();                           // analyse what's new (public for the test host)
    juce::int64 now() const { return pos; }   // samples analysed so far
    juce::int64 toRing (juce::int64 p) const { return base + p; }   // an analysis position as a ring (host) position

    Lab lab;                               // the deeper analysis (PRO, ORIGINAL and LAB modules)
    PeakMap peaks;                         // PEAKMAP: the peak events (what consumes the headroom)
    void resetSession() { meters.resetRequest = true; stHist.clear(); tpHist.clear(); keys.clear(); lab.reset(); peaks.reset(); chords.clear(); pitchTrack.clear(); for (auto& f : fold) f.fill (0); foldSeen.fill (0); ltAcc.fill (0); ltN = 0; }
    // ---- the session's spectrum (mid, per row, power-averaged over the loud parts): TONAL BALANCE
    std::array<double, kRowsLt> ltAcc {}; double ltN = 0;
    float ltDb (int r) const { return ltN > 0 ? (float) (10.0 * std::log10 (ltAcc[(size_t) r] / ltN + 1e-14)) : -120.0f; }

    // ---- waveform: columns of 'colLen' samples (about 1.5 per ms), min / max of L, R, mid, side, and band energies
    struct WaveCol { float lo[4], hi[4]; float rms; float eLow, eMid, eHigh; };
    static constexpr int kWave = 1 << 15;
    std::vector<WaveCol> wave = std::vector<WaveCol> (kWave);
    juce::int64 waveWritten = 0; int colLen = 32;
    const WaveCol& waveAt (juce::int64 i) const { return wave[(size_t) (i & (kWave - 1))]; }

    // ---- spectrogram: columns of kRows log-spaced rows (20 Hz - 22 kHz), in 0.5 dB steps (0 = -127.5 dBFS, 255 = 0 dBFS)
    static constexpr int kRows = 1024, kCols = 4096;
    static double rowHz (double r) { return 20.0 * std::pow (1100.0, r / (kRows - 1)); }
    static double hzRow (double f) { return std::log (std::max (1.0, f) / 20.0) / std::log (1100.0) * (kRows - 1); }
    std::vector<juce::uint8> sg = std::vector<juce::uint8> ((size_t) kRows * kCols, 0);
    juce::int64 sgWritten = 0; double colsPerSec = 100.0; int fftOrder = 14; int sgChannel = 0;   // 0 mid, 1 side, 2 left, 3 right
    const juce::uint8* sgCol (juce::int64 i) const { return sg.data() + (size_t) (i & (kCols - 1)) * kRows; }
    juce::int64 lastColAt = 0;            // the sample position of the newest column (for smooth scrolling)
    void setSpectro (int order, double cps) { if (order != fftOrder || cps != colsPerSec) { fftOrder = order; colsPerSec = cps; prepareFFT(); } }

    // ---- spectrum: the same analysis, averaged; dB per row, and a peak hold
    std::array<float, kRows> spec {}, specPeak {};
    float specSmooth = 0.3f;              // seconds
    // the stereo spectrum, always: 0 mid, 1 side, 2 left, 3 right (dB per row, averaged), a peak hold of the mid,
    // how far left and right differ (dB, averaged over 40 Hz - 16 kHz) and the side under the mid (dB)
    std::array<std::array<float, kRows>, 4> spec4 {}; std::array<float, kRows> spec4Peak {};
    std::array<std::array<float, kRows>, 2> spec4Now {};   // mid and side of the newest column, not averaged (the heat)
    float lrDiffer = 0, sideUnderMid = -60;

    // ---- where a moment sits on the 1/16 grid: the DAW's while it plays, else the detected tempo locked to the kicks
    bool gridPos (double tSeconds, double& s16, double& dur16, int& perBar, bool& fromDaw) const;
    // ---- BEAT GRID: the mid spectrum averaged per 1/16 of the bar (power), in kFoldBands bands from 30 Hz to 16 kHz
    static constexpr int kFoldBands = 96;
    static double foldHz (double b) { return 30.0 * std::pow (16000.0 / 30.0, b / kFoldBands); }
    std::array<std::array<float, kFoldBands>, 16> fold {}; std::array<int, 16> foldSeen {}; bool foldFromDaw = false;
    // ---- STEREO SPECTROGRAM: per column and row, the level (0.5 dB steps), where it sits (-127 left .. 127 right), how wide (0..255)
    std::vector<juce::uint8> psLev = std::vector<juce::uint8> ((size_t) kRows * kCols, 0), psWid = std::vector<juce::uint8> ((size_t) kRows * kCols, 0);
    std::vector<juce::int8> psPan = std::vector<juce::int8> ((size_t) kRows * kCols, 0);
    size_t psAt (juce::int64 col) const { return (size_t) (col & (kCols - 1)) * kRows; }
    std::array<std::array<float, 4>, kRows> psSm {};
    // ---- PITCH LINE: the strongest melody (harmonic sum, 110 Hz - 1.4 kHz), with how sure it is
    struct PitchPt { double t; float hz, conf; };
    std::deque<PitchPt> pitchTrack;
    // ---- CHORDS: the chord of each stretch of time
    struct ChordSpan { double t0, t1; int root; bool minor; };
    std::deque<ChordSpan> chords;
    struct Peak { double hz = 0; float db = -120; } peak;

    // ---- scopes
    static constexpr int kScope = 1 << 14;
    std::vector<float> scL = std::vector<float> (kScope, 0.0f), scR = std::vector<float> (kScope, 0.0f);   // the newest kScope samples
    juce::int64 scWritten = 0;
    float corr = 1, corrLow = 1, corrMid = 1, corrHigh = 1, width = 0;   // over ~300 ms
    float vuL = -60, vuR = -60;                                             // dBFS, VU ballistics (300 ms)

    // ---- the key and the pulse
    KeyTracker keys; Key keyNow, keyAll; std::string chordNow = "--";
    std::deque<std::pair<double, float>> kicks;    // time (s) and strength of each kick
    float bpmDetected = 0;
    std::vector<float> onset; int onsetHop = 512, onsetCnt = 0; double oAccL = 0, oAccH = 0, oLastL = 0, oLastH = 0; Biquad oLp1, oLp2, oHp;   // the tempo
    float bpm() const { const double b = host.bpm.load(); return host.playing.load() && b > 20 ? (float) b : bpmDetected; }

    // ---- loudness history (short-term, 10 per second) for the graph
    std::deque<float> stHist, tpHist;     // tpHist: the highest true peak (dBTP) of each 100 ms, beside it

    HostInfo& hostInfo() { return host; }
    Meters& meter() { return meters; }

private:
    std::unique_ptr<juce::dsp::FFT> bandFft; std::vector<float> bandBuf, bandWin;
    void timerCallback() override
    {
        tick(); ++frame;
        const auto vs = views; const auto ev = viewEvery;   // (a view may come or go while it runs)
        const juce::uint32 nMod = (juce::uint32) (60 / vt::prefs::moduleFps (quality)), nFast = (juce::uint32) (60 / vt::prefs::stripFps (quality));
        for (int i = 0; i < vs.size(); ++i) if (frame % (ev[i] == kModule ? nMod : nFast) == 0 && views.contains (vs[i])) vs[i]->repaint();
    }
    juce::uint32 frame = 0; juce::Array<int> viewEvery; int quality = vt::prefs::quality();
    void prepareFFT();
    void column();
    void process (const float* l, const float* r, int n);
    Ring& ring; Meters& meters; HostInfo& host;
    juce::Array<juce::Component*> views;
    double fs = 0; juce::int64 readPos = 0, pos = 0, base = 0;
    double envL = 0, envM = 0, envH = 0, envR = 0, aEnv = 0, aRms = 0;   // band energies and RMS, smoothed (~15 ms, ~8 ms)
    // waveform state
    WaveCol cur {}; int curN = 0; double curSq = 0, eL = 0, eM = 0, eH = 0;
    Biquad lpLow, hpMid, lpMid, hpHigh;
    // spectrogram state
    std::vector<float> hist = std::vector<float> (1 << 16, 0.0f); juce::int64 histW = 0;   // the chosen channel
    std::vector<float> histL = std::vector<float> (1 << 16, 0.0f), histR = std::vector<float> (1 << 16, 0.0f), bufL2, bufR2;
    void stereoSpectrum (double a, float fall);
    void melody (double t);
    std::unique_ptr<juce::dsp::FFT> fftBig, fftSmall; std::vector<float> winBig, winSmall, buf; double gainBig = 1, gainSmall = 1;
    double colPeriod = 480, sinceCol = 0;
    std::vector<float> rowBinLoB, rowBinHiB, rowBinLoS, rowBinHiS;
    // correlation, VU
    Biquad cLo[2], cHiA[2], cHiB[2]; double sLL[4] {}, sRR[4] {}, sLR[4] {}, sM = 0, sS = 0, aCorr = 0, aVu = 0, vL2 = 0, vR2 = 0;
    // pulse
    Biquad kickLp1, kickLp2; double kEnv = 0, kPrev = 0, kAvg = 0; int kCount = 0, kHop = 256; double lastKick = -1;
    std::vector<float> kFlux; double kSince = 0;
    double keyClock = 0, stClock = 0; bool keepOn = false;
};
}
