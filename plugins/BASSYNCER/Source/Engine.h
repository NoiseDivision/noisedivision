#pragma once
// BASSYNCER: the MIX engine (layers several basses with note-relative handovers) and the FOCUS engine (fixes the low
// end of a mix or master). Both run per sample on the audio thread; nothing here allocates after prepare().
#include "Dsp.h"
#include "PeakChange.h"

namespace bs
{
constexpr int kLayers = 5;                      // SUB, LOW, BODY, TOP, AIR (bottom to top)
constexpr int kTop = 3;                         // TOP is the main input: the reference every other layer aligns to
constexpr int kHandovers = 4;                   // the handover above SUB, LOW, BODY and TOP
inline const char* layerName (int i) { static const char* n[] = { "SUB", "LOW", "BODY", "TOP", "AIR" }; return n[i]; }

// what the editor reads (written by the audio thread)
struct Telemetry
{
    // shared
    std::atomic<float> f0 { 0 }, peakL { 0 }, peakR { 0 }, glueGrDb { 0 };   // glueGrDb: GLUE's gain reduction now (dB, <= 0)
    std::atomic<int> pitchFrom { 0 };           // 0 none, 1 MIDI, 2 audio
    std::atomic<float> fsNow { 48000 };
    std::atomic<float> peakDb { 0 }; std::atomic<bool> peakOk { false };   // FOCUS's PEAK: how much higher it leaves the peaks over the loudness (last 10 s)
    // MIX
    std::array<std::atomic<bool>, kLayers> active {};
    std::array<std::atomic<float>, kLayers> levelDb {}, thetaDeg {}, evenDb {};
    std::array<std::atomic<float>, kHandovers> fc {}, measHz {}, residualDeg {}, coherence {};
    std::array<std::atomic<bool>, kHandovers> hoActive {};
    std::atomic<int> waveHandover { 0 };        // which handover the editor shows (0..3), set by the editor
    std::array<ScopeRing<16384>, kLayers> layerScope;
    ScopeRing<8192> waveLower, waveUpper, waveBefore;
    ScopeRing<2048> noteHist, fcHist;           // every 10 ms: the note (Hz, 0 = none) and the first handover (Hz)
    // LINK: the group as this instance sees it
    std::atomic<bool> linkSynced { false }, linkHasMain { false };
    std::atomic<int> linkSlot { -1 };
    std::array<std::atomic<int>, kLayers> linkSlotOf {};
    std::array<std::atomic<float>, kLayers> linkLvl {}, linkFol {};
    std::array<std::array<std::atomic<float>, 4>, kHandovers> linkZ {};   // at each handover: the lower layer's phasor (re, im), the upper's
    static constexpr int kMaxMembers = 6;                                  // tracks sharing one role, shown
    std::array<std::array<std::atomic<int>, kMaxMembers>, kLayers> linkMembers {};
    std::atomic<bool> linkIsLeader { true };
    std::atomic<float> linkMatchDb { 0 }, linkBestDb { 0 }, linkMemberRes { 0 };   // this track: its MATCH gain, its deepest BEST cut, its phase to its leader
    // FOCUS
    ScopeRing<16384> inScope, outScope;
    std::array<std::atomic<float>, 128> noteBefore {}, noteAfter {};
    std::array<std::atomic<int>, 8> recentNotes {};   // the last distinct notes (MIDI numbers, -1 = none), newest first
    std::array<std::atomic<float>, 500> envIn {}, envOut {};
    std::atomic<int> hits { 0 };
    std::atomic<float> lufsIn { -120 }, lufsOut { -120 }, lowPeakDb { -120 }, headroomDb { 0 }, lowCrestDb { 0 }, monoPct { 0 }, splitHz { 120 }, matchDb { 0 }, regLoHz { 20 };
    // FOCUS's gain curve (the display): the region's gain now (linear, display-smoothed), its edges, the CLEAN MUD notches
    std::atomic<float> curveGain { 1.0f }, curveEdgeOct { 0.0f }, curveFsL { 1500.0f }, curveClean { 0.0f };
    std::array<std::atomic<float>, 4> curveNotchHz {};
    Telemetry()
    {
        for (auto& a : active) a = false; for (auto& a : levelDb) a = -120.0f; for (auto& a : thetaDeg) a = 0.0f; for (auto& a : evenDb) a = 0.0f;
        for (auto& a : fc) a = 0.0f; for (auto& a : measHz) a = 0.0f; for (auto& a : residualDeg) a = 0.0f; for (auto& a : coherence) a = 0.0f; for (auto& a : hoActive) a = false;
        for (auto& a : noteBefore) a = -120.0f; for (auto& a : noteAfter) a = -120.0f; for (auto& a : recentNotes) a = -1;
        for (auto& a : envIn) a = 0.0f; for (auto& a : envOut) a = 0.0f;
        for (auto& a : linkSlotOf) a = -1; for (auto& a : linkLvl) a = 0.0f; for (auto& a : linkFol) a = 0.0f; for (auto& z : linkZ) for (auto& v : z) v = 0.0f; for (auto& m : linkMembers) for (auto& v : m) v = -1;
    }
};

// a table of level per note (semitone), for EVEN NOTES: each note's typical level, and their average
struct NoteTable
{
    std::array<double, 128> db {}; std::array<double, 128> weight {};
    void reset() { db.fill (-120); weight.fill (0); }
    void update (int note, double levelDb, double a)
    {
        if (note < 0 || note > 127) return;
        auto& w = weight[(size_t) note]; auto& v = db[(size_t) note];
        if (w <= 0) { v = levelDb; w = a; } else { v += a * (levelDb - v); w = std::min (1.0, w + a); }
    }
    double target() const
    {
        double s = 0, w = 0; for (int i = 0; i < 128; ++i) if (weight[(size_t) i] > 0.02) { s += db[(size_t) i] * weight[(size_t) i]; w += weight[(size_t) i]; }
        return w > 0 ? s / w : -120.0;
    }
    bool known (int note) const { return note >= 0 && note < 128 && weight[(size_t) note] > 0.02; }
};

// mono below a frequency, subtractively: the side minus its own low end (LR4). The mid isn't touched at all, so with
// nothing below the frequency the signal comes out exactly as it went in (an allpass on a limited master can add
// several dB to its peaks)
struct MonoBelow
{
    LR4 sideLp; double hz = 0, fs = 48000;
    void prepare (double rate) { fs = rate; set (80); sideLp.reset(); }
    void set (double f) { if (std::abs (f - hz) > 1e-3) { hz = f; if (f >= 10) sideLp.set (f, fs); } }
    void run (double& l, double& r)
    {
        if (hz < 10) return;
        const double m = 0.5 * (l + r); double s = 0.5 * (l - r);
        s -= sideLp.lp (s);
        l = m + s; r = m - s;
    }
};

//==============================================================================
struct MixParams
{
    std::array<float, kHandovers> ratio { 1.5f, 3.5f, 8.0f, 24.0f };
    float glideMs = 8, monoHz = 62, even = 0.6f, outDb = 0, glue = 0; int glueStyle = 1;
    bool evenOn = false, phaseAuto = true;
    std::array<float, kLayers> levelDb {}, follow {};
    std::array<bool, kLayers> solo {}, mute {}, flip {};
    int pitchSource = 0;                        // 0 auto (MIDI if notes come, else audio), 1 MIDI, 2 audio
};

class MixEngine
{
public:
    void prepare (double rate, int lookahead)
    {
        fs = rate; look = lookahead;
        for (auto& L : lay)
        {
            for (int c = 0; c < 2; ++c) { L.hil[c].prepare (fs); L.dly[c].prepare ((int) (0.06 * fs)); L.dly[c].setDelay (look); }
            L.presence.set (0.002, 0.8, fs); L.env.set (0.003, 0.06, fs); L.rms.setTime (0.05, fs);
            L.gEven.setTime (0.04, fs); L.gFollow.setTime (0.003, fs); L.gFollow.y = 1; L.logRatio.setTime (2.0, fs); L.gEven.y = 0;
        }
        for (auto& H : ho) { H.hil[0].prepare (fs); H.hil[1].prepare (fs); H.hil[2].prepare (fs); H.re.setTime (0.04, fs); H.im.setTime (0.04, fs); H.ea.setTime (0.04, fs); H.eb.setTime (0.04, fs); }
        tracker.prepare (fs); mono.prepare (fs); f0Smooth = 0; f0Target = 0; table.reset();
        topEnv.set (0.003, 0.06, fs); outGain.setTime (0.02, fs); outGain.y = 1;
        glue.prepare (fs); glueMs.setTime (0.005, fs); glueGain.setTime (0.002, fs); glueGain.y = 1; glueDb = 0;
        histEvery = std::max (1, (int) (0.01 * fs)); histCnt = 0; ctrl = 0; stable = 0; lastNote = -1;
        peakL = peakR = 0; peakFall = std::exp (-1.0 / (0.3 * fs));
        // the alignment loop: each turn step is a fraction of the measured error (about 0.1 s to settle)
        mu = std::min (0.05, 16.0 / (0.1 * fs));
        reset();
    }
    void reset()
    {
        for (auto& L : lay) { for (int c = 0; c < 2; ++c) { L.hil[c].reset(); L.dly[c].reset(); L.hp[c].reset(); L.lp[c].reset(); } L.presence.y = 0; L.on = false; L.theta = 0; L.c = 1; L.s = 0; }
        for (auto& H : ho) { H.bpa.reset(); H.bpb.reset(); H.bpc.reset(); for (auto& h : H.hil) h.reset(); H.re.y = H.im.y = H.ea.y = H.eb.y = 0; H.d = 0; H.coh = 0; }
        tracker.reset(); mono.sideLp.reset();
    }
    int latency() const { return look; }
    void setLookahead (int n) { look = n; for (auto& L : lay) for (int c = 0; c < 2; ++c) { L.dly[c].setDelay (n); L.dly[c].reset(); } }

    // in[i]: layer i's input (L and R), or nullptr when that input isn't connected. midiHz: the lowest held MIDI note
    // (0 = none). Writes out.
    void process (const float* const* in[kLayers], int n, float* outL, float* outR, double midiHz, const MixParams& p, Telemetry& t)
    {
        const bool midiOk = p.pitchSource != 2 && midiHz > 0, audioOk = p.pitchSource != 1;
        mono.set (p.monoHz); autoPhase = p.phaseAuto;
        const double glideA = p.glideMs <= 0.05f ? 1.0 : 1.0 - std::exp (-1.0 / (p.glideMs * 0.001 * fs));
        bool anySolo = false; for (int i = 0; i < kLayers; ++i) anySolo = anySolo || (p.solo[(size_t) i] && in[i] != nullptr);
        for (int s = 0; s < n; ++s)
        {
            // presence: an input that has been silent for a second drops out of the stack
            std::array<double, kLayers> rawM {};
            for (int i = 0; i < kLayers; ++i)
            {
                auto& L = lay[(size_t) i];
                if (in[i] == nullptr) { L.on = false; continue; }
                const double l = in[i][0][s], r = in[i][1] != nullptr ? in[i][1][s] : l;
                rawM[(size_t) i] = 0.5 * (l + r);
                L.presence.run (std::abs (rawM[(size_t) i]));
                L.on = i == kTop || L.presence.y > 3.0e-4;
            }
            // pitch: MIDI, or tracked from the lowest layer playing (a sub is nearly a sine: the easiest to track)
            int lowest = kTop; for (int i = 0; i < kLayers; ++i) if (lay[(size_t) i].on) { lowest = i; break; }
            if (audioOk) tracker.push (rawM[(size_t) lowest]);
            if (midiOk) { f0Target = midiHz; from = 1; }
            else if (audioOk && tracker.hz > 0) { f0Target = tracker.hz; from = 2; }
            else from = f0Target > 0 ? from : 0;
            if (f0Target > 0) { const double lt = std::log2 (f0Target); fLog = f0Smooth <= 0 ? lt : fLog + glideA * (lt - fLog); f0Smooth = std::exp2 (fLog); }

            // every 16 samples: the handover frequencies and a step of the alignment
            if ((ctrl++ & 15) == 0) control (p);

            double sumL = 0, sumR = 0; const double topEnvNow = topEnv.run (std::abs (rawM[(size_t) kTop]));
            for (int i = 0; i < kLayers; ++i)
            {
                auto& L = lay[(size_t) i];
                if (! L.on) continue;
                double x[2], plain[2];
                for (int c = 0; c < 2; ++c)
                {
                    const float* ch = in[i][c] != nullptr ? in[i][c] : in[i][0];
                    double v = L.dly[c].run (ch[s]);
                    if (L.hasLow) v = L.hp[c].hp (v);
                    if (L.hasHigh) v = L.lp[c].lp (v);
                    // TOP is the reference and is never turned (its sound stays exactly as it was); the others turn to
                    // meet their neighbour at the handover (and with PHASE AUTO off they pass untouched too)
                    if (i == kTop || ! autoPhase) { x[c] = plain[c] = v; }
                    else { double a, b; L.hil[c].run (v, a, b); x[c] = a * L.c - b * L.s; plain[c] = a; }
                }
                L.outM = 0.5 * (x[0] + x[1]); L.plainM = 0.5 * (plain[0] + plain[1]);
                // even notes (the lowest layer only) and follow (the shape of TOP's envelope)
                double g = dbToGain (p.levelDb[(size_t) i]) * (p.flip[(size_t) i] ? -1.0 : 1.0);
                L.meter = L.rms.run (L.outM * L.outM);
                if (i == evenLayer && p.evenOn) g *= dbToGain (L.gEven.run (evenGainDb)); else L.gEven.run (0.0);
                if (i != kTop && p.follow[(size_t) i] > 0.001f)
                {
                    const double e = L.env.run (std::abs (L.outM));
                    if (topEnvNow > 1e-4 && e > 1e-4) L.logRatio.run (std::log (topEnvNow / e));
                    const double lr = std::log ((topEnvNow + 1e-7) / (e + 1e-7)) - L.logRatio.y;
                    g *= L.gFollow.run (std::clamp (std::exp (p.follow[(size_t) i] * lr), 0.06, 2.0));
                }
                if (p.mute[(size_t) i] || (anySolo && ! p.solo[(size_t) i])) g = 0;
                sumL += x[0] * g; sumR += x[1] * g;
                t.layerScope[(size_t) i].push ((float) (L.outM * std::abs (g)));
            }
            measure (t);
            // GLUE: one compressor on the whole stack (every layer moves together)
            glueMs.run (0.5 * (sumL * sumL + sumR * sumR));
            if (((ctrl - 1) & 15) == 0) glueDb = glue.run (10.0 * std::log10 (glueMs.y + 1e-12), 16, p.glue, p.glueStyle);
            const double gg = glueGain.run (dbToGain (glueDb)); sumL *= gg; sumR *= gg;
            mono.run (sumL, sumR);
            const double og = outGain.run (dbToGain (p.outDb));
            sumL *= og; sumR *= og;
            outL[s] = (float) sumL; outR[s] = (float) sumR;
            peakL = std::max (std::abs (sumL), peakL * peakFall); peakR = std::max (std::abs (sumR), peakR * peakFall);
            if (++histCnt >= histEvery)
            {
                histCnt = 0;
                t.noteHist.push ((float) (voicedNow() ? f0Smooth : 0.0));
                int first = -1; for (int k = 0; k < kHandovers; ++k) if (ho[(size_t) k].on) { first = k; break; }
                t.fcHist.push (first >= 0 ? (float) ho[(size_t) first].fc : 0.0f);
            }
        }
        t.f0 = (float) (voicedNow() ? f0Smooth : 0.0); t.pitchFrom = from; t.peakL = (float) peakL; t.peakR = (float) peakR; t.fsNow = (float) fs; t.glueGrDb = (float) glue.gr;
        for (int i = 0; i < kLayers; ++i)
        {
            auto& L = lay[(size_t) i];
            t.active[(size_t) i] = L.on; t.levelDb[(size_t) i] = (float) (10.0 * std::log10 (L.meter + 1e-12));
            t.thetaDeg[(size_t) i] = (float) (wrapPi (L.theta) * 180.0 / kPi); t.evenDb[(size_t) i] = (float) L.gEven.y;
        }
        for (int k = 0; k < kHandovers; ++k)
        {
            auto& H = ho[(size_t) k];
            t.hoActive[(size_t) k] = H.on; t.fc[(size_t) k] = (float) H.fc; t.measHz[(size_t) k] = (float) H.measHz; t.residualDeg[(size_t) k] = (float) (H.d * 180.0 / kPi); t.coherence[(size_t) k] = (float) H.coh;
        }
    }

private:
    struct Layer
    {
        Hilbert hil[2]; Delay dly[2]; LR4 hp[2], lp[2];
        Env presence, env; OnePole rms, gEven, gFollow, logRatio;
        bool on = false, hasLow = false, hasHigh = false; double theta = 0, c = 1, s = 0, outM = 0, plainM = 0, meter = 0;
    };
    struct Handover
    {
        bool on = false; int lower = -1, upper = -1; double fc = 0, measHz = 0, d = 0, coh = 0;
        Svf bpa, bpb, bpc; Hilbert hil[3]; OnePole re, im, ea, eb;
    };
    std::array<Layer, kLayers> lay; std::array<Handover, kHandovers> ho;
    PitchTracker tracker; MonoBelow mono; NoteTable table; Env topEnv; OnePole outGain, glueMs, glueGain; Glue glue; double glueDb = 0;
    double fs = 48000, f0Target = 0, f0Smooth = 0, fLog = 0, peakL = 0, peakR = 0, peakFall = 0.999, evenGainDb = 0, mu = 0.003;
    int look = 0, from = 0, ctrl = 0, histEvery = 480, histCnt = 0, evenLayer = -1, stable = 0, lastNote = -1; bool autoPhase = true;

    bool voicedNow() const { return f0Smooth > 0 && (from == 1 || tracker.hz > 0); }

    void control (const MixParams& p)
    {
        // the stack: the layers playing, bottom to top; a handover sits above each but the top one
        std::array<int, kLayers> order {}; int m = 0;
        for (int i = 0; i < kLayers; ++i) if (lay[(size_t) i].on) order[(size_t) m++] = i;
        for (auto& H : ho) H.on = false;
        const double f0 = f0Smooth > 0 ? f0Smooth : 55.0;
        for (int j = 0; j < m; ++j) { auto& L = lay[(size_t) order[(size_t) j]]; L.hasLow = j > 0; L.hasHigh = j < m - 1; }
        for (int j = 0; j + 1 < m; ++j)
        {
            const int lo = order[(size_t) j], hi = order[(size_t) j + 1];
            const int k = std::min (lo, kHandovers - 1);              // the handover above the lower layer
            auto& H = ho[(size_t) k];
            if (H.lower != lo || H.upper != hi) { H.re.y = H.im.y = H.ea.y = H.eb.y = 0; }
            H.on = true; H.lower = lo; H.upper = hi; H.fc = std::clamp (p.ratio[(size_t) k] * f0, 20.0, 0.45 * fs);
            // measured at the harmonic just under the handover: the one both layers play (between harmonics they share nothing)
            H.measHz = f0Smooth > 0 ? std::max (1.0, std::floor (p.ratio[(size_t) k] + 1e-6)) * f0Smooth : H.fc;
            H.bpa.set (H.measHz, 6.0, fs); H.bpb.set (H.measHz, 6.0, fs); H.bpc.set (H.measHz, 6.0, fs);
            for (int c = 0; c < 2; ++c) { lay[(size_t) lo].lp[c].set (H.fc, fs); lay[(size_t) hi].hp[c].set (H.fc, fs); }
        }
        // the alignment, closed-loop: below TOP each layer turns toward the one above it, above TOP toward the one below,
        // by a fraction of what is measured between their outputs at the handover, until it reads 0
        if (autoPhase)
            for (auto& H : ho)
            {
                if (! H.on || H.coh < 0.35) continue;
                if (H.upper <= kTop) lay[(size_t) H.lower].theta += mu * H.d;      // the lower lags by d: turn it forward
                else lay[(size_t) H.upper].theta -= mu * H.d;                       // the upper leads by d: turn it back
            }
        else for (auto& L : lay) L.theta = 0;
        for (auto& L : lay) { L.theta = wrapPi (L.theta); L.c = std::cos (L.theta); L.s = std::sin (L.theta); }
        // even notes: each note's level in the lowest layer, against the average of all the notes heard
        evenLayer = m > 0 ? order[0] : -1;
        const int note = voicedNow() ? (int) std::lround (hzToMidi (f0Smooth)) : -1;
        stable = note == lastNote ? stable + 16 : 0; lastNote = note;
        if (evenLayer >= 0 && evenLayer != kTop && note >= 0)
        {
            const double lvl = 10.0 * std::log10 (lay[(size_t) evenLayer].meter + 1e-12);
            if (stable > (int) (0.06 * fs) && lvl > -60) table.update (note, lvl, 16.0 / fs);
            evenGainDb = table.known (note) ? std::clamp ((table.target() - table.db[(size_t) note]) * p.even, -9.0, 4.0) : 0.0;
        }
        else evenGainDb = 0;
    }

    // what is left between each pair at their handover: their outputs in the band around it, as analytic signals,
    // correlated (the angle: how far the upper leads the lower; coherence: how much they share there)
    void measure (Telemetry& t)
    {
        const int shown = std::clamp (t.waveHandover.load (std::memory_order_relaxed), 0, kHandovers - 1);
        if (! ho[(size_t) shown].on) { t.waveLower.push (0); t.waveUpper.push (0); t.waveBefore.push (0); }
        for (int k = 0; k < kHandovers; ++k)
        {
            auto& H = ho[(size_t) k]; if (! H.on) continue;
            const auto& Lo = lay[(size_t) H.lower]; const auto& Up = lay[(size_t) H.upper];
            const double a0 = H.bpa.bp (Lo.outM), b0 = H.bpb.bp (Up.outM);
            double ar, ai, br, bi; H.hil[0].run (a0, ar, ai); H.hil[1].run (b0, br, bi);
            const double re = br * ar + bi * ai, im = bi * ar - br * ai;
            H.re.run (re); H.im.run (im); H.ea.run (ar * ar + ai * ai); H.eb.run (br * br + bi * bi);
            H.d = std::atan2 (H.im.y, H.re.y); H.coh = std::hypot (H.re.y, H.im.y) / std::sqrt (H.ea.y * H.eb.y + 1e-30);
            if (k == shown)
            {   // HANDOVER WAVES: the two layers' outputs in the band around the handover, and the sum the unturned one would make
                const bool upperTurns = H.lower >= kTop;
                const double c0 = H.bpc.bp (upperTurns ? Up.plainM : Lo.plainM);
                double cr, ci; H.hil[2].run (c0, cr, ci);
                t.waveLower.push ((float) ar); t.waveUpper.push ((float) br); t.waveBefore.push ((float) (upperTurns ? ar + cr : cr + br));
            }
        }
    }
};

//==============================================================================
struct FocusParams
{
    bool punchy = true, gainMatch = true, delta = false, solo = false;   // SOLO: hear only the region (as processed)
    float contrast = 0.35f, tighten = 0.4f, even = 0.7f, clean = 0.5f, monoHz = 80, outDb = 0, glue = 0; int glueStyle = 1;
    float lowGainDb = 0, transDb = 0, susDb = 0;                     // GAIN of the region; TRANSIENT / SUSTAIN (dB)
    bool manualRegion = false; float regLo = 20, regHi = 120;
    bool softEdge = false;                                           // EDGES: SHARP (~50 Hz) or SOFT (an octave around each handle)        // REGION: AUTO (below 3 x the note) or MANUAL handles
    int pitchSource = 0;
};

class FocusEngine
{
public:
    void prepare (double rate, int lookahead)
    {
        fs = rate; look = lookahead;
        for (int c = 0; c < 2; ++c) { dly[c].prepare ((int) (0.06 * fs)); dly[c].setDelay (look); band[c].prepare (fs); xd[c].prepare (band[c].latency() + 8); xd[c].setDelay (band[c].latency()); }
        tracker.prepare (fs); mono.prepare (fs); lin.prepare (fs); lout.prepare (fs); peakChange.prepare (fs);
        trackLp1.set (180, 0.7071, fs); trackLp2.set (180, 0.7071, fs);
        fast.set (0.0005, 0.025, fs); slow.set (0.015, 0.15, fs); tEnv.set (0.001, 0.03, fs);
        gDispUp = 1.0 - std::exp (-1.0 / (0.005 * fs)); gDispDown = 1.0 - std::exp (-1.0 / (0.12 * fs)); gDisp = 1.0;
        cPunch.set (0.0005, 0.03, fs); cSmooth.set (0.01, 0.2, fs); cRef.y = -40; refUp = 1.0 - std::exp (-1.0 / (0.05 * fs)); refDown = 1.0 - std::exp (-1.0 / (3.0 * fs)); gTS.setTime (0.001, fs); gTS.y = 1; gLow.setTime (0.02, fs); gLow.y = 1;
        gC.setTime (0.001, fs); gT.setTime (0.002, fs); gE.setTime (0.04, fs); gC.y = gT.y = 1; gE.y = 0;
        rmsIn.setTime (0.05, fs); rmsOut.setTime (0.05, fs);
        msIn.setTime (3.0, fs); msOut.setTime (3.0, fs); gm.setTime (1.0, fs); gm.y = 1; outGain.setTime (0.02, fs); outGain.y = 1;
        capEnvIn.set (0.0002, 0.01, fs); capEnvOut.set (0.0002, 0.01, fs);
        monoM.setTime (1.0, fs); monoS.setTime (1.0, fs); lowRms.setTime (3.0, fs);
        holdLen = (int) (0.02 * fs); phRel = std::exp (-1.0 / (0.4 * fs)); peakFall = std::exp (-1.0 / (3.0 * fs)); meterFall = std::exp (-1.0 / (0.3 * fs));
        capStep = std::max (1, (int) (0.001 * fs)); before.reset(); after.reset(); recent.fill (-1);
        glue.prepare (fs); glueMs.setTime (0.005, fs); glueGain.setTime (0.002, fs); glueGain.y = 1; glueDb = 0;
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { dly[c].reset(); band[c].reset(); xd[c].reset(); for (auto& nf : notch[c]) nf.reset(); }
        tracker.reset(); f0 = 0; fsplit = 120; ph = 0; hold = 0; capPos = -1; sinceHit = 1 << 30;
        pkIn = pkOut = pkLow = 0;
    }

    void process (const float* inL, const float* inR, int n, float* outL, float* outR, double midiHz, const FocusParams& p, Telemetry& t)
    {
        mono.set (p.monoHz); monoSplitL.set (std::max (20.0f, p.monoHz), 0.7071, fs); monoSplitS.set (std::max (20.0f, p.monoHz), 0.7071, fs);
        for (int s = 0; s < n; ++s)
        {
            const double l0 = inL[s], r0 = inR != nullptr ? inR[s] : inL[s];
            // pitch (from the undelayed signal: HQ's look-ahead lets the changes land on time)
            if (p.pitchSource != 1) tracker.push (trackLp2.lp (trackLp1.lp (0.5 * (l0 + r0))));   // (the low end only: on a full mix the bass is what to follow)
            if (p.pitchSource != 2 && midiHz > 0) { f0 = midiHz; from = 1; }
            else if (p.pitchSource != 1 && tracker.hz > 0 && tracker.hz < 160) { f0 = tracker.hz; from = 2; }
            const double l = dly[0].run ((float) l0), r = dly[1].run ((float) r0);
            if ((ctrl++ & 15) == 0) control (p);
            // the region: AUTO = below three times the note (the note's first two harmonics); MANUAL = between the handles
            // (linear phase: the band is exactly in phase with the delayed input, so a gain on it is exactly that gain, and
            // untouched it returns the input exactly)
            double lo[2], rest[2], xD[2]; const double xin[2] = { l, r };
            for (int c = 0; c < 2; ++c) { lo[c] = band[c].run (xin[c]); xD[c] = xd[c].run ((float) xin[c]); rest[c] = xD[c] - lo[c]; }
            const double lowM = 0.5 * (lo[0] + lo[1]);
            // EVEN NOTES: this note's usual level against all the notes'
            const double lvIn = rmsIn.run (lowM * lowM);
            double ge = 0;
            if (note >= 0 && stable > (int) (0.06 * fs) && 10 * std::log10 (lvIn + 1e-12) > -60) before.update (note, 10 * std::log10 (lvIn + 1e-12), 1.0 / fs);
            if (note >= 0 && before.known (note)) ge = std::clamp ((before.target() - before.db[(size_t) note]) * p.even, -9.0, 4.0);   // (quiet notes come up a little, loud ones down more: headroom)
            const double gEven = dbToGain (gE.run (ge));
            // CONTRAST (both ways): the region's level against its own recent average. + : what's louder than usual
            // comes forward and the background falls away (clearer); - : everything closer in level (denser).
            // PUNCHY follows fast (the hits), SMOOTH slowly (the sustained notes)
            const double a = std::abs (lowM), ef = fast.run (a), es = slow.run (a);
            const double ratio = (ef + 1e-9) / (es + 1e-9);
            const double ce = p.punchy ? cPunch.run (a) : cSmooth.run (a);
            const double ld = 20 * std::log10 (ce * 1.4142 + 1e-9);
            // (the reference: the region's loud level - rises in 50 ms, falls over 3 s - so + mostly takes the background
            // down and leaves the main hits where they are, and - lifts what's under them toward them)
            if (ld > -70) { if (ld > cRef.y) cRef.y += refUp * (ld - cRef.y); else cRef.y += refDown * (ld - cRef.y); }
            double gcDb = 0;
            if (ld > -80 && std::abs (p.contrast) > 0.001f)
            {
                const double below = ld - cRef.y;                                                   // (<= 0 mostly)
                if (p.contrast > 0) gcDb = std::clamp (0.6 * p.contrast * below, -14.0, 2.0);
                else gcDb = std::clamp (0.6 * p.contrast * below, -2.0, 8.0) * std::clamp ((below + 36.0) / 12.0, 0.0, 1.0);   // (not the noise floor)
            }
            const double gc = gC.run (dbToGain (gcDb));
            // TRANSIENT / SUSTAIN: how much of this moment is a hit (the fast envelope over the slow) -> its gain
            const double hitness = std::clamp (std::log2 (ratio) / 1.5, 0.0, 1.0);
            const double gts = gTS.run (dbToGain (p.transDb * hitness + p.susDb * (1.0 - hitness)));
            const double gl = gLow.run (dbToGain (p.lowGainDb));
            // TIGHTEN: against the recent peak, the tail is pulled down sooner
            const double e = tEnv.run (a);
            if (e > ph) { ph = e; hold = holdLen; } else if (hold > 0) --hold; else ph *= phRel;
            const double gt = gT.run (p.tighten > 0.001f && ph > 1e-6 ? std::clamp (std::pow (e / ph, 1.5 * p.tighten), 0.06, 1.0) : 1.0);
            // CLEAN MUD: notches between the note's harmonics, mixed in by the amount
            const double g = gEven * gc * gts * gt * gl;
            gDisp += (g > gDisp ? gDispUp : gDispDown) * (g - gDisp);                    // (the curve: quick up, ~120 ms down)
            double yo[2];
            for (int c = 0; c < 2; ++c)
            {
                double v = lo[c];
                for (int k = 0; k < kNotches; ++k) if (notchOn[(size_t) k]) v = v + p.clean * (notch[c][(size_t) k].notch (v) - v);
                yo[c] = v * g;
            }
            // GLUE: the low end compressed as one
            { const double m = 0.5 * (yo[0] + yo[1]); glueMs.run (m * m); }
            if ((ctrl & 15) == 1) glueDb = glue.run (10.0 * std::log10 (glueMs.y + 1e-12), 16, p.glue, p.glueStyle);
            { const double gg = glueGain.run (dbToGain (glueDb)); yo[0] *= gg; yo[1] *= gg; }
            const double lowOutM = 0.5 * (yo[0] + yo[1]);
            const double lvOut = rmsOut.run (lowOutM * lowOutM);
            if (note >= 0 && stable > (int) (0.06 * fs) && 10 * std::log10 (lvOut + 1e-12) > -60) after.update (note, 10 * std::log10 (lvOut + 1e-12), 1.0 / fs);
            double oL = yo[0] + rest[0], oR = yo[1] + rest[1];
            mono.run (oL, oR);
            // GAIN MATCH: the same loudness out as in (3 s averages)
            msIn.run (xD[0] * xD[0] + xD[1] * xD[1]); msOut.run (oL * oL + oR * oR);
            const double target = msOut.y > 1e-12 && msIn.y > 1e-12 ? std::clamp (std::sqrt (msIn.y / msOut.y), 0.25, 4.0) : gm.y;
            const double gmNow = gm.run (p.gainMatch ? target : 1.0);
            oL *= gmNow; oR *= gmNow;
            // the readouts
            lin.run (xD[0], xD[1]); lout.run (oL, oR);
            pkIn = std::max (std::max (std::abs (xD[0]), std::abs (xD[1])), pkIn * peakFall); pkOut = std::max (std::max (std::abs (oL), std::abs (oR)), pkOut * peakFall);
            const double lowAbs = std::abs (lowOutM * gmNow); pkLow = std::max (lowAbs, pkLow * peakFall); lowRms.run (lowOutM * lowOutM * gmNow * gmNow);
            { const double mm = monoSplitL.lp (0.5 * (oL + oR)), ss = monoSplitS.lp (0.5 * (oL - oR)); monoM.run (mm * mm); monoS.run (ss * ss); }
            capture (lowM, lowOutM * gmNow, ef, es, t);
            if (! p.solo && ! p.delta) peakChange.push (xD[0], xD[1], oL, oR);      // PEAK: the dry mix against FOCUS's, before OUT
            if (p.solo)
            {   // SOLO: only the region, as FOCUS leaves it (with DELTA: only what FOCUS changes in it)
                oL = yo[0] * gmNow; oR = yo[1] * gmNow;
                if (p.delta) { oL -= lo[0]; oR -= lo[1]; }
            }
            else if (p.delta) { oL -= xD[0]; oR -= xD[1]; }
            const double og = outGain.run (dbToGain (p.outDb));
            oL *= og; oR *= og;
            outL[s] = (float) oL; outR[s] = (float) oR;
            mL = std::max (std::abs (oL), mL * meterFall); mR = std::max (std::abs (oR), mR * meterFall);
            t.inScope.push ((float) (0.5 * (xD[0] + xD[1]))); t.outScope.push ((float) (0.5 * (oL + oR)));
        }
        t.f0 = (float) (voiced() ? f0 : 0.0); t.pitchFrom = voiced() ? from : 0; t.fsNow = (float) fs; t.splitHz = (float) fsplit; t.regLoHz = (float) (underOn ? flow : 20.0);
        t.curveGain.store ((float) gDisp); t.curveEdgeOct.store ((float) edgeOct); t.curveFsL.store ((float) band[0].lowRate()); t.curveClean.store (p.clean);
        for (int k = 0; k < kNotches; ++k) t.curveNotchHz[(size_t) k].store (notchHzNow[(size_t) k]);
        t.peakL = (float) mL; t.peakR = (float) mR; t.glueGrDb = (float) glue.gr;
        { bool ok = false; const double d = peakChange.change (ok); t.peakDb.store ((float) d); t.peakOk.store (ok); }
        t.lufsIn = (float) lin.lufs; t.lufsOut = (float) lout.lufs; t.lowPeakDb = (float) gainToDb (pkLow);
        t.headroomDb = (float) (gainToDb (pkIn) - gainToDb (pkOut)); t.matchDb = (float) gainToDb (gm.y);
        t.lowCrestDb = (float) (gainToDb (pkLow) - 10.0 * std::log10 (lowRms.y + 1e-12));
        t.monoPct = (float) (100.0 * monoM.y / (monoM.y + monoS.y + 1e-12));
        for (int i = 0; i < 128; ++i) { t.noteBefore[(size_t) i] = before.known (i) ? (float) before.db[(size_t) i] : -120.0f; t.noteAfter[(size_t) i] = after.known (i) ? (float) after.db[(size_t) i] : -120.0f; }
        for (int i = 0; i < 8; ++i) t.recentNotes[(size_t) i] = recent[(size_t) i];
    }
    int latency() const { return look + band[0].latency(); }                 // (the look-ahead, and the linear-phase band)
    void setLookahead (int n) { look = n; for (int c = 0; c < 2; ++c) { dly[c].setDelay (n); dly[c].reset(); } }

private:
    static constexpr int kNotches = 4;
    double fs = 48000, f0 = 0, fsplit = 120, ph = 0, phRel = 0.9999, peakFall = 0.9999, meterFall = 0.999, pkIn = 0, pkOut = 0, pkLow = 0, mL = 0, mR = 0;
    int look = 0, ctrl = 0, from = 0, hold = 0, holdLen = 960, note = -1, lastNote = -1, stable = 0, capStep = 48, capPos = -1, capCnt = 0, sinceHit = 1 << 30;
    Delay dly[2]; PitchTracker tracker; MonoBelow mono; Loudness lin, lout;
    LinBand band[2]; Delay xd[2]; bool underOn = false; double edgeOct = 0.0, gDisp = 1.0, gDispUp = 0.01, gDispDown = 0.001; std::array<float, 4> notchHzNow {}; double flow = 20; Env cPunch, cSmooth; OnePole cRef, gTS, gLow; double refUp = 0.001, refDown = 0.00001; std::array<Svf, kNotches> notch[2]; std::array<bool, kNotches> notchOn {};
    nd::PeakChange peakChange;
    Env fast, slow, tEnv, capEnvIn, capEnvOut; OnePole gC, gT, gE, rmsIn, rmsOut, msIn, msOut, gm, outGain, monoM, monoS, lowRms;
    Svf monoSplitL, monoSplitS, trackLp1, trackLp2; NoteTable before, after; Glue glue; OnePole glueMs, glueGain; double glueDb = 0; std::array<int, 8> recent {};
    std::array<double, 500> capIn {}, capOut {};

    bool voiced() const { return f0 > 0 && (from == 1 || tracker.hz > 0); }

    void control (const FocusParams& p)
    {
        double target = voiced() ? std::clamp (3.0 * f0, 70.0, 250.0) : fsplit, lowT = 20;
        if (p.manualRegion) { lowT = std::clamp ((double) p.regLo, 20.0, 280.0); target = std::clamp ((double) p.regHi, lowT * 1.25, 320.0); }
        fsplit += 0.2 * (target - fsplit); flow += 0.2 * (lowT - flow);
        underOn = flow > 21.0;
        edgeOct = p.softEdge ? 1.1 : 0.0;
        for (int c = 0; c < 2; ++c) band[c].setBand (underOn ? flow : 0.0, fsplit, edgeOct);
        for (int k = 0; k < kNotches; ++k)
        {
            const double f = (k + 1.5) * f0;
            notchOn[(size_t) k] = voiced() && f < fsplit * 1.4 && f > flow;
            notchHzNow[(size_t) k] = notchOn[(size_t) k] ? (float) f : 0.0f;
            if (notchOn[(size_t) k]) for (int c = 0; c < 2; ++c) notch[c][(size_t) k].set (f, 3.0, fs);
        }
        const int nn = voiced() ? (int) std::lround (hzToMidi (f0)) : -1;
        stable = nn == lastNote ? stable + 16 : 0; lastNote = nn; note = nn;
        if (nn >= 0 && stable == (int) std::lround (0.1 * fs / 16) * 16 && recent[0] != nn)
        {   // a new note has held for 100 ms: the list of recent notes (distinct, newest first)
            int at = 7; for (int i = 0; i < 8; ++i) if (recent[(size_t) i] == nn) { at = i; break; }
            for (int i = at; i > 0; --i) recent[(size_t) i] = recent[(size_t) i - 1];
            recent[0] = nn;
        }
    }

    // PUNCH AND TAIL: the low band's envelope for 500 ms after each hit, in and out, averaged over the hits
    void capture (double lowIn, double lowOut, double ef, double es, Telemetry& t)
    {
        const double ei = capEnvIn.run (std::abs (lowIn)), eo = capEnvOut.run (std::abs (lowOut));
        ++sinceHit;
        if (capPos < 0 && ef > 2.0 * es && ef > 0.003 && sinceHit > (int) (0.15 * fs)) { capPos = 0; capCnt = 0; sinceHit = 0; }
        if (capPos < 0) return;
        if (++capCnt < capStep) return;
        capCnt = 0;
        capIn[(size_t) capPos] = ei; capOut[(size_t) capPos] = eo;
        if (++capPos >= 500)
        {
            const int h = t.hits.load(); const float a = h == 0 ? 1.0f : 0.3f;
            for (int i = 0; i < 500; ++i)
            {
                t.envIn[(size_t) i] = t.envIn[(size_t) i] + a * ((float) capIn[(size_t) i] - t.envIn[(size_t) i]);
                t.envOut[(size_t) i] = t.envOut[(size_t) i] + a * ((float) capOut[(size_t) i] - t.envOut[(size_t) i]);
            }
            t.hits = h + 1; capPos = -1;
        }
    }
};
}
