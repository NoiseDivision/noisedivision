#pragma once
// VITALS: the deeper analysis behind the PRO, ORIGINAL and LAB modules. Runs inside the engine (message thread).
#include <juce_dsp/juce_dsp.h>
#include "Loudness.h"
#include "KeyDetect.h"
#include <deque>

namespace vt
{
class Engine;

// 1/3-octave bands, 20 Hz - 20 kHz (ISO centres)
constexpr int kBands = 31;
inline const float kBandHz[kBands] = { 20, 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };

// the EDM tonal balance range from TRANSPLANT: 1/3 octaves on a +4.5 dB/oct tilt, levelled on the 100 Hz - 5 kHz mean
namespace edm
{
    inline const float lo[kBands] = { -36, -31, -25, -8, -2.5f, -1.5f, -2, -1.5f, -1.5f, -2, -4.5f, -5.5f, -5.5f, -4, -4, -3.5f, -3.5f, -3.5f, -3, -3, -3, -3, -3, -3, -3, -2.5f, -2.5f, -3, -4, -7, -14 };
    inline const float hi[kBands] = { 4, 8, 12, 15, 16, 16, 16, 16, 15.5f, 14, 10, 6, 3, 2, 1.5f, 2, 1.5f, 1.5f, 2, 2, 2, 2.5f, 3, 3, 3.5f, 5, 5.5f, 6, 5.5f, 4, 1 };
    inline double untilt (double f) { return -4.5 * std::log2 (f / 1000.0); }
    // a smooth curve through one of the tables (cubic Hermite in log frequency), still tilted (as in TRANSPLANT)
    inline double at (const float* t, double f)
    {
        f = std::clamp (f, (double) kBandHz[0], (double) kBandHz[30]);
        const double lf = std::log2 (f);
        int i = 0; while (i < 29 && std::log2 ((double) kBandHz[i + 1]) < lf) ++i;
        const double x0 = std::log2 ((double) kBandHz[i]), x1 = std::log2 ((double) kBandHz[i + 1]);
        const double u = std::clamp ((lf - x0) / (x1 - x0), 0.0, 1.0);
        const double m0 = i > 0 ? (t[i + 1] - t[i - 1]) / (x1 - std::log2 ((double) kBandHz[i - 1])) * (x1 - x0) : t[i + 1] - t[i];
        const double m1 = i < 29 ? (t[i + 2] - t[i]) / (std::log2 ((double) kBandHz[i + 2]) - x0) * (x1 - x0) : t[i + 1] - t[i];
        const double u2 = u * u, u3 = u2 * u;
        return (2 * u3 - 3 * u2 + 1) * t[i] + (u3 - 2 * u2 + u) * m0 + (-2 * u3 + 3 * u2) * t[i + 1] + (u3 - u2) * m1;
    }
}

// listening systems for TRANSLATE: a rough response (dB at a frequency) of each
struct Speaker { const char* name; bool mono; double (*gain) (double f); };
const Speaker* speakers (int& count);

class Lab
{
public:
    Lab() { prepare (48000); }               // usable (silent) before the engine first prepares
    void prepare (double fs);
    void reset();
    void process (const float* l, const float* r, int n, juce::int64 pos0, const Engine& e);

    // ---- stereo and level per 1/3 octave (smoothed ~0.4 s), and the long-term average of the session
    std::array<float, kBands> width {}, corr {}, monoLoss {}, midDb {}, ltMid {}, ltStereo {};   // %, -1..1, dB, dB/bin
    std::array<float, kBands> ltWidth {};          // % in the sides over the session (its parts that aren't silent)
    bool hasBands = false;
    struct PhaseEvent { double t; int band; };
    std::deque<PhaseEvent> phaseEvents;           // a band out of phase (correlation under -0.3 for 150 ms)
    float centroid = 1000;                        // Hz, of the mid

    // ---- dynamics (from 100 ms blocks)
    float crest = 0, psr = 0, plr = 0, dr = 0, peak3 = -120, rms3 = -120;
    std::deque<float> psrHist, crestHist;         // 10 per second
    // CLEAN (an estimate from the finished audio): the share of the loud 10 ms moments of the last 3 s whose peak
    // stays more than 1 dB under the loudest one. A limiter pins the peaks to its ceiling; unlimited music rarely does.
    float clean = -1, cleanSession = -1;          // %, -1 = not enough loud audio (or a steady tone)
    // ---- bits, DC, clips, silence
    int bits = 0; bool floatData = false, sawSignal = false;
    double dcL = 0, dcR = 0; juce::int64 clipRuns = 0; double leadSilence = 0, tailSilence = 0, seconds = 0;
    // ---- bass tuner: the strongest low note now, a histogram of the sub notes, and the kick's pitch
    float bassHz = 0, bassDb = -120, kickHz = 0; std::array<float, 12> bassPc {};
    // ---- clash: how far each kick stands over the bass around it (dB)
    struct Punch { double t; float db; };
    std::deque<Punch> punches;
    // ---- groove: hits against the 1/16 grid
    struct Hit { double t; float offMs; int step; bool low; };
    std::deque<Hit> hits; float swing = 50, pushMs = 0, spreadMs = 0; bool gridFromDaw = false;
    // ---- three-band scope (GALAXY) and band energies
    static constexpr int kG = 4096;
    std::array<std::vector<float>, 3> gL, gR; juce::int64 gW = 0;
    float eLow = 0, eMid = 0, eHigh = 0;          // smoothed power, ~50 ms
    // ---- the session as a ribbon (DNA), every 0.25 s
    struct Dna { float lo, mi, hi, loud; };
    std::vector<Dna> dna;
    std::deque<float> lowShare;                   // 10 per second: share of energy under 150 Hz (ENERGY MAP)
    // ---- RECORD: the last 60 seconds
    std::vector<float> recL, recR; juce::int64 recW = 0;   // recW: the analysis position (samples) of the newest
    // ---- PUMP: the level over one beat (64 steps, dB), the whole mix and the lows (< 200 Hz), averaged over the last bars
    std::array<float, 64> pumpFull {}, pumpLow {}; int pumpBeats = 0;
    // ---- KICK SHAPE: the envelope of each kick (1 ms steps, 10 before the hit, 300 after; dB), the last one's
    // waveform (4 kHz) and its pitch over time
    static constexpr int kKickEnv = 310;
    std::deque<std::array<float, kKickEnv>> kickEnvs; std::vector<float> kickWave; std::vector<std::pair<float, float>> kickPitch;   // (ms, Hz)
    int kicksShaped = 0;
    // ---- TAILS: how far the floor between the hits sits under them (dB: the 20th against the 95th percentile of a 5 ms
    // envelope above 300 Hz, last 4 s), the decay after the hits (RT60 estimate, s), the average shape after a hit (0-250 ms)
    struct Tail { double t; float gapDb, rt60; };
    std::deque<Tail> tails; std::array<float, 48> tailShape {}; bool tailShapeSet = false;
    // ---- MUD and HARSH: 250-500 Hz and 2-5 kHz against the middle of the EDM range (dB), smoothed; 10 per second
    float mud = 0, harsh = 0; std::deque<float> mudHist, harshHist; bool mudValid = false;
    // ---- SUB CONE: how hard the sub pushes now (0..1, against its own recent peak)
    float subPush = 0;
    bool writeClip (const juce::File& f, double secondsBack) const;

private:
    double fs = 48000;
    // band FFT
    int N = 8192, hop = 2048, since = 0, fill = 0, rpos = 0;
    std::unique_ptr<juce::dsp::FFT> fft; std::vector<float> win, ringL, ringR, bufL, bufR;
    std::array<int, kBands> k0 {}, k1 {}; std::array<double, kBands> kc {};
    std::array<double, kBands> sPL {}, sPR {}, sX {}, sM {}, sS {}, accM {}, accLR {}, accS {}; double accN = 0;
    std::array<double, kBands> negSince {};
    void bandFrame (double t);
    // dynamics blocks
    struct Block { float peak, ms; };
    std::vector<Block> blocks; double bPeak = 0, bMs = 0; int bN = 0, blockLen = 4800;
    void dynamics (const Engine& e);
    std::vector<float> cbPeak, cbRms; int cbPos = 0, cbFill = 0, cbN = 0, cbLen = 480, cbSince = 0; double cbP = 0, cbS = 0, cleanSum = 0, cleanCount = 0;
    void cleanUpdate();
    // bits
    juce::uint32 orBits = 0; double sumL = 0, sumR = 0; juce::int64 count = 0; int runL = 0, runR = 0; double lastLoud = -1, firstLoud = -1;
    // bass: decimated mid
    Biquad bA, bB, bC, bD; int dec = 16, decCnt = 0; std::vector<float> bRing; int bPos = 0, bFill = 0, bSince = 0;
    std::unique_ptr<juce::dsp::FFT> bfft; std::vector<float> bWin, bBuf;
    void bassFrame();
    // clash and kick pitch: low band every 5 ms; the low-passed signal for zero crossings
    Biquad cA, cB; int cHop = 240, cCnt = 0; double cAcc = 0; std::deque<std::pair<double, float>> lowEnv;
    std::vector<float> lowSig; juce::int64 lowW = 0; double lastKickDone = -1; std::deque<float> kickHzs;
    void clash (const Engine& e, double tNow);
    // groove onsets
    Biquad gLo1, gLo2, gHi1, gHi2; double fl = 0, sl = 0, fh = 0, sh = 0, aF = 0, rF = 0, aS = 0; double lastLow = -1, lastHigh = -1; bool armL = true, armH = true;
    void hit (const Engine& e, double t, bool low);
    // pump
    int pumpN = 0, pumpLen = 240; double pumpF = 0, pumpL = 0, pumpEnvA = 0.01;
    std::deque<float> decays;
    // kick shape
    double lastShapeDone = -1; void kickShape (const Engine& e, double tNow);
    // tails: a 5 ms envelope above 300 Hz
    Biquad tA, tB; double tAcc = 0; int tCnt = 0; std::deque<std::pair<double, float>> tailEnv; double lastHitT = -1, lastTailT = -1;
    void tailSegment (double t0, double t1);
    // sub cone
    double subFast = 0, subPeak = 1e-6, subA = 0, subR = 0, subPk = 0;
    // three bands
    Biquad sLo[2], sMidA[2], sMidB[2], sHi[2]; double aE = 0, dnaAcc[4] {}; int dnaN = 0, dnaLen = 12000; double shareAcc[2] {}; int shareN = 0, shareLen = 4800;
};
}
