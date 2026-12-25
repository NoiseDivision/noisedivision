#pragma once
// SAUCE: a mix balancer. Put it on the tracks that must be heard (HERO) and on the ones that should make room
// (BODY, BASE). The instances find each other in the project (per GROUP) and share a compact analysis: 32 band
// powers per instance, nothing else. Every instance processes only its own audio.
//
// How a track makes room:
//  * Its own signal is measured in 32 bands (ear-like spacing, finer in the low end), as Mid and Side.
//  * Each source it listens to (each HERO, optionally each BODY, and an external sidechain) is judged ON ITS OWN:
//    in each band, does this track sit within MARGIN dB of that source (would it cover it)? Is the source present
//    there? That gives a cut per source, scaled by the source's WEIGHT and by its MID / SIDE influence. The cuts are
//    then combined by taking the largest, so a loud kick can't drown out what the snare asks for.
//  * The cut is applied by 32 bell filters (QUICK, zero latency) or in the frequency domain with lookahead
//    (SLOW-COOKED), to L/R together (STEREO), to Mid or Side only, or to both independently (M+S, SMART).
//  * Stale sources (bypassed, removed, stopped) expire after 0.4 s, and their influence fades out with RELEASE.
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <vector>
#include <cmath>
#include "PeakChange.h"
#include <complex>
#include <cstring>
#include <algorithm>

namespace sauce
{
constexpr int NB = 32;
enum Role { off = 0, hero = 1, body = 2, base = 3 };
enum Stereo { stereo = 0, midOnly = 1, sideOnly = 2, midSide = 3, smart = 4 };

struct Settings
{
    float amount = 6, sens = 0.5f, attackMs = 10, releaseMs = 150, range = 10, mix = 1, lowHz = 40, highHz = 16000;
    int mode = 1;                 // PREP: 0 chop (transient), 1 simmer (tonal)
    int stereoMode = 0;           // STEREO FIELD
    float midDepth = 1, sideDepth = 1, preserve = 0.5f;
    int role = 0, group = 0;      // ROLE, GROUP A..D
    float weight = 1, midInfl = 1, sideInfl = 1;      // what this track asks of others, when it is a HERO (or a BODY heard by BASE)
    bool bodyToBase = true, sameRole = false;
    int quality = 0;              // COOK: 0 quick (zero latency), 1 slow-cooked (HQ)
    bool autoAmount = false, lufs = false, scListen = false, delta = false, mono = false, power = true;
};

// ---------------------------------------------------------------- the band layout, 20 Hz .. 20 kHz
// Spaced like the ear's bands in the mids and highs (about a quarter to a third of an octave), but finer than the ear's
// in the low end, where mixes need it: the bands sit at 27, 44, 63, 86, 114, 147 Hz..., so a kick and a bass note a
// few semitones apart land in different bands. (warp(f) = ln (1 + f / 60 Hz); the ERB scale is the same with 229 Hz.)
inline float warp (float f) { return std::log (1.0f + f / 60.0f); }
inline float warpInv (float e) { return 60.0f * (std::exp (e) - 1.0f); }
struct Bands
{
    std::array<float, NB + 1> edge {};
    std::array<float, NB> centre {};
    Bands()
    {
        const float e0 = warp (20.0f), e1 = warp (20000.0f);
        for (int i = 0; i <= NB; ++i) edge[(size_t) i] = warpInv (e0 + (e1 - e0) * (float) i / NB);
        for (int i = 0; i < NB; ++i) centre[(size_t) i] = warpInv (e0 + (e1 - e0) * ((float) i + 0.5f) / NB);
    }
    static const Bands& get() { static const Bands b; return b; }
};

// ---------------------------------------------------------------- the link board: what the instances share
struct LinkBoard
{
    static constexpr int kSlots = 256, kMaxSources = 32;        // instances in one project, and sources one track listens to
    struct Slot
    {
        std::atomic<int> used { 0 }, role { 0 }, group { 0 }, out { 0 };      // out: switched out with IN, so it asks nobody for room
        std::atomic<juce::uint64> uid { 0 };
        std::atomic<juce::uint32> stamp { 0 };
        std::array<std::atomic<float>, NB> pw;                // band powers (seqlock-guarded by `seq`)
        std::atomic<juce::uint32> seq { 0 };
        std::atomic<float> cut { 0 }, level { -120 }, weight { 1 }, midInfl { 1 }, sideInfl { 1 };
        std::array<std::atomic<juce::uint64>, 3> name;        // up to 23 bytes of UTF-8
        // edits asked for from another instance's INGREDIENTS list; the owner applies them on its message thread
        std::atomic<float> reqWeight { -1 }, reqMid { -1 }, reqSide { -1 };
        Slot() { for (auto& p : pw) p.store (0.0f); for (auto& n : name) n.store (0); }
    };
    std::array<Slot, kSlots> slots;
    std::atomic<juce::uint32> patience { 400 };              // ms without news before a source counts as gone (longer in a bounce)
    static LinkBoard& get() { static LinkBoard b; return b; }

    int claim (juce::uint64 uid)
    {
        for (int i = 0; i < kSlots; ++i)
        {
            int z = 0;
            if (slots[(size_t) i].used.compare_exchange_strong (z, 1))
            {
                auto& s = slots[(size_t) i];
                s.role.store (0); s.out.store (0); s.uid.store (uid); s.stamp.store (0); s.cut.store (0); s.level.store (-120);
                s.reqWeight.store (-1); s.reqMid.store (-1); s.reqSide.store (-1);
                for (auto& n : s.name) n.store (0);
                return i;
            }
        }
        return -1;
    }
    void release (int i) { if (i >= 0) { slots[(size_t) i].role.store (0); slots[(size_t) i].used.store (0); } }
    bool fresh (const Slot& s, juce::uint32 now) const { return s.used.load() && s.role.load() > 0 && now - s.stamp.load() <= patience.load (std::memory_order_relaxed); }

    void publish (int i, const Settings& st, const float* pw, float cut, float level)
    {
        if (i < 0) return;
        auto& s = slots[(size_t) i];
        s.seq.fetch_add (1, std::memory_order_acq_rel);          // odd: being written
        for (int b = 0; b < NB; ++b) s.pw[(size_t) b].store (pw[b], std::memory_order_relaxed);
        s.seq.fetch_add (1, std::memory_order_acq_rel);          // even: complete
        s.cut.store (cut); s.level.store (level);
        s.weight.store (st.weight); s.midInfl.store (st.midInfl); s.sideInfl.store (st.sideInfl);
        s.group.store (st.group); s.out.store (st.power ? 0 : 1); s.role.store (st.role); s.stamp.store (juce::Time::getMillisecondCounter());
    }
    void unpublish (int i) { if (i >= 0) slots[(size_t) i].role.store (0); }

    void setName (int i, const juce::String& n)
    {
        if (i < 0) return;
        char buf[24] = {};
        n.toUpperCase().copyToUTF8 (buf, sizeof (buf));
        for (int k = 0; k < 3; ++k) { juce::uint64 v = 0; std::memcpy (&v, buf + 8 * k, 8); slots[(size_t) i].name[(size_t) k].store (v); }
    }
    juce::String nameOf (int i) const
    {
        char buf[25] = {};
        for (int k = 0; k < 3; ++k) { const juce::uint64 v = slots[(size_t) i].name[(size_t) k].load(); std::memcpy (buf + 8 * k, &v, 8); }
        const auto n = juce::String::fromUTF8 (buf);
        return n.isNotEmpty() ? n : "TRACK " + juce::String (i + 1);
    }

    // a source this track listens to: its band powers and how strongly it may ask
    struct Source { int slot; float w, mid, side; std::array<float, NB> pw; };
    struct Sources { std::array<Source, kMaxSources> s; int n = 0; };

    // the sources for a track with `role` in `group`; with `solo` (a uid) only that one. Lock-free, no allocation.
    void gather (int self, const Settings& st, juce::uint64 solo, Sources& out) const
    {
        out.n = 0;
        if (st.role < body) return;
        const auto now = juce::Time::getMillisecondCounter();
        for (int i = 0; i < kSlots && out.n < kMaxSources; ++i)
        {
            if (i == self) continue;
            const auto& s = slots[(size_t) i];
            if (! fresh (s, now) || s.group.load() != st.group) continue;
            const int r = s.role.load();
            const bool hears = r == hero || (st.role == base && r == body && st.bodyToBase) || (st.sameRole && r == st.role);
            if (! hears || s.out.load()) continue;                // (a track switched out with IN asks for nothing)
            if (solo != 0 && s.uid.load() != solo) continue;
            auto& src = out.s[(size_t) out.n];
            bool ok = false;
            for (int tries = 0; tries < 3 && ! ok; ++tries)
            {
                const auto a = s.seq.load (std::memory_order_acquire);
                if (a & 1u) continue;
                for (int b = 0; b < NB; ++b) src.pw[(size_t) b] = s.pw[(size_t) b].load (std::memory_order_relaxed);
                ok = s.seq.load (std::memory_order_acquire) == a;
            }
            if (! ok) continue;                                   // being written right now: use it next hop
            src.slot = i;
            src.w = juce::jlimit (0.0f, 1.0f, s.weight.load());
            src.mid = juce::jlimit (0.0f, 1.0f, s.midInfl.load()); src.side = juce::jlimit (0.0f, 1.0f, s.sideInfl.load());
            if (r == st.role) src.w *= 0.5f;                     // same role: half as strong
            ++out.n;
        }
    }

    // the INGREDIENTS list (message thread)
    struct Ingredient { int slot; juce::uint64 uid; int role; juce::String name; float cut, level, weight, mid, side; bool self, heard, out = false; };
    std::vector<Ingredient> ingredients (int self, const Settings& st) const
    {
        std::vector<Ingredient> v;
        const auto now = juce::Time::getMillisecondCounter();
        for (int i = 0; i < kSlots; ++i)
        {
            const auto& s = slots[(size_t) i];
            if (! fresh (s, now) || s.group.load() != st.group) continue;
            const int r = s.role.load();
            const bool heard = i != self && (r == hero || (st.role == base && r == body && st.bodyToBase) || (st.sameRole && r == st.role)) && st.role >= body && ! s.out.load();
            v.push_back ({ i, s.uid.load(), r, nameOf (i), s.cut.load(), s.level.load(), s.weight.load(), s.midInfl.load(), s.sideInfl.load(), i == self, heard, s.out.load() != 0 });
        }
        std::stable_sort (v.begin(), v.end(), [] (const Ingredient& a, const Ingredient& b) { return a.role < b.role; });
        return v;
    }
    void request (int slot, int which, float v)
    {
        if (slot < 0 || slot >= kSlots) return;
        auto& s = slots[(size_t) slot];
        (which == 0 ? s.reqWeight : (which == 1 ? s.reqMid : s.reqSide)).store (juce::jlimit (0.0f, 1.0f, v));
    }
};

// ---------------------------------------------------------------- a biquad (TDF2)
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline float process (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    static void peak (float& b0, float& b1, float& b2, float& a1, float& a2, float cosw, float alpha, float gainDb)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float a0 = 1 + alpha / A;
        b0 = (1 + alpha * A) / a0; b1 = -2 * cosw / a0; b2 = (1 - alpha * A) / a0; a1 = -2 * cosw / a0; a2 = (1 - alpha / A) / a0;
    }
    void setPeak (float cosw, float alpha, float gainDb) { peak (b0, b1, b2, a1, a2, cosw, alpha, gainDb); }
    void setHighShelf (double fs, double f, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * juce::MathConstants<double>::pi * f / fs, cw = std::cos (w), al = std::sin (w) / (2 * q);
        const double sA = 2 * std::sqrt (A) * al, a0 = (A + 1) - (A - 1) * cw + sA;
        b0 = (float) (A * ((A + 1) + (A - 1) * cw + sA) / a0); b1 = (float) (-2 * A * ((A - 1) + (A + 1) * cw) / a0);
        b2 = (float) (A * ((A + 1) + (A - 1) * cw - sA) / a0); a1 = (float) (2 * ((A - 1) - (A + 1) * cw) / a0); a2 = (float) (((A + 1) - (A - 1) * cw - sA) / a0);
    }
    void setHighPass (double fs, double f, double q)
    {
        const double w = 2 * juce::MathConstants<double>::pi * f / fs, cw = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        b0 = (float) ((1 + cw) / 2 / a0); b1 = (float) (-(1 + cw) / a0); b2 = b0; a1 = (float) (-2 * cw / a0); a2 = (float) ((1 - al) / a0);
    }
};

// ---------------------------------------------------------------- the engine
class Engine
{
public:
    Engine()
    {
        uid = (juce::uint64) juce::Random::getSystemRandom().nextInt64() | 2u;      // never 1: that id means the external sidechain
        linkSlot = LinkBoard::get().claim (uid);
    }
    ~Engine() { LinkBoard::get().release (linkSlot); }

    // what the screen draws (dB per band) and the readouts
    std::array<std::atomic<float>, NB> mainOut, scOut, cutOutA, cutOutB;
    std::atomic<float> cutNowA { 0 }, cutNowB { 0 }, autoOut { 1 };
    std::atomic<float> peakDb { 0 }; std::atomic<bool> peakOk { false };   // PEAK: how much higher the cuts leave the peaks over the loudness (last 10 s)
    std::atomic<int> scSource { 0 };            // bit 1: external sidechain heard, bit 2: linked sources heard
    std::atomic<int> linkedCount { 0 };
    std::atomic<juce::uint64> soloUid { 0 };    // INGREDIENT SOLO: only this source counts (0 = all)

    void setName (const juce::String& n) { LinkBoard::get().setName (linkSlot, n); }
    int slot() const { return linkSlot; }
    juce::uint64 id() const { return uid; }
    const Settings& settings() const { return s; }

    void prepare (double sampleRate, int)
    {
        fs = sampleRate; peakChange.prepare (fs);
        const int mul = fs > 100000 ? 4 : (fs > 50000 ? 2 : 1);
        hqN = 1024 * mul; hqOrder = 10 + (mul == 4 ? 2 : (mul == 2 ? 1 : 0)); hqHop = hqN / 4;
        tonalN = 1024 * mul; transN = 512 * mul;
        hqFft = std::make_unique<juce::dsp::FFT> (hqOrder);
        tonalFft = std::make_unique<juce::dsp::FFT> (hqOrder);
        transFft = std::make_unique<juce::dsp::FFT> (hqOrder - 1);
        // the lowest bands are measured with a 4x longer window (SIMMER 4096, CHOP 2048 at 48 kHz): fine enough to
        // tell a 45 Hz kick from a 120 Hz bass note
        lowTonalFft = std::make_unique<juce::dsp::FFT> (hqOrder + 2);
        lowTransFft = std::make_unique<juce::dsp::FFT> (hqOrder + 1);
        winLowTonal = hann (4 * tonalN, false); winLowTrans = hann (4 * transN, false);
        anaMaxN = 4 * tonalN;
        for (auto* r : { &ringM, &ringS, &ringSc }) r->assign ((size_t) anaMaxN, 0.0f);
        fftBuf.assign ((size_t) (2 * std::max (hqN, 4 * tonalN)), 0.0f);
        winTonal = hann (tonalN, false); winTrans = hann (transN, false); winHq = hann (hqN, true);
        for (int c = 0; c < 2; ++c) { hqIn[c].assign ((size_t) hqN, 0.0f); hqOut[c].assign ((size_t) hqN, 0.0f); binGain[c].assign ((size_t) (hqN / 2 + 1), 1.0f); }
        dry[0].assign ((size_t) hqN + 1, 0.0f); dry[1] = dry[0]; scDel[0] = dry[0]; scDel[1] = dry[0];
        buildBinMap();
        buildBank();
        for (auto* k : { &kIn, &kOut }) { (*k)[0].setHighShelf (fs, 1681.97, 0.7071, 3.9998); (*k)[1].setHighPass (fs, 38.135, 0.5003); }
        reset();
    }

    void reset()
    {
        anaPos = anaCount = hqPos = hqCount = dryPos = lowTick = 0; peakChange.reset();
        for (auto* r : { &ringM, &ringS, &ringSc }) std::fill (r->begin(), r->end(), 0.0f);
        for (int c = 0; c < 2; ++c)
        {
            std::fill (hqIn[c].begin(), hqIn[c].end(), 0.0f); std::fill (hqOut[c].begin(), hqOut[c].end(), 0.0f);
            std::fill (dry[c].begin(), dry[c].end(), 0.0f); std::fill (scDel[c].begin(), scDel[c].end(), 0.0f);
            std::fill (binGain[c].begin(), binGain[c].end(), 1.0f);
        }
        for (auto& ch : bank) for (auto& f : ch) f.reset();
        for (int b = 0; b < NB; ++b)
        {
            const size_t i = (size_t) b;
            smA[i] = smB[i] = 0; bankGain[0][i] = bankGain[1][i] = 0;
            mSmT[i] = mSmM[i] = mSmS[i] = -120; avgM[i] = avgS[i] = 0;
            mainOut[i].store (-120); scOut[i].store (-120); cutOutA[i].store (0); cutOutB[i].store (0);
        }
        for (auto& row : sSlow) row.fill (-120.0f);
        for (auto* k : { &kIn, &kOut }) for (auto& f : *k) f.reset();
        pIn = pOut = 1e-9; lufsGain = 1; autoF = 1; powerMix = s.power ? 1.0f : 0.0f; tick = 0;
    }

    void setSettings (const Settings& ns)
    {
        const bool changed = ns.quality != s.quality || ns.mode != s.mode || ns.stereoMode != s.stereoMode;
        s = ns;
        if (changed) reset();
        if (s.role == off) LinkBoard::get().unpublish (linkSlot);
    }
    int latency() const { return s.quality == 1 ? hqN : 0; }
    int hqLatency() const { return hqN; }
    bool lanesAreMS() const { return s.stereoMode != stereo; }

    void process (float* L, float* R, const float* scL, const float* scR, int n)
    {
        const bool stereoIn = R != nullptr;
        const bool hq = s.quality == 1;
        const int lat = latency();
        float scPeak = 0;
        if (scL != nullptr) for (int i = 0; i < n; ++i) scPeak = std::max (scPeak, std::abs (scL[i]) + (scR ? std::abs (scR[i]) : 0.0f));
        if (scPeak > 1e-5f) { extHeard = 1.0f; scQuiet = 0; }
        else if ((scQuiet = std::min (scQuiet, 1 << 28) + n) > (int) (0.5 * fs)) extHeard = 0.0f;         // half a second of silence: no sidechain
        const float powerTarget = s.power ? 1.0f : 0.0f;
        const float pmStep = 1.0f / (float) (0.02 * fs);
        const float aLufs = (float) std::exp (-1.0 / (2.0 * fs));
        const bool ms = lanesAreMS();

        for (int i = 0; i < n; ++i)
        {
            const float l = L[i], r = stereoIn ? R[i] : l;
            const float sl = scL ? scL[i] : 0.0f, sr = scL ? (scR ? scR[i] : sl) : 0.0f;
            const float m = 0.5f * (l + r), sd = 0.5f * (l - r);
            // ---- analysis: this track as Mid and Side, and the external sidechain
            ringM[(size_t) anaPos] = m; ringS[(size_t) anaPos] = sd; ringSc[(size_t) anaPos] = 0.5f * (sl + sr);
            anaPos = (anaPos + 1) % anaMaxN;
            if (++anaCount >= anaHop()) { anaCount = 0; analyse(); }
            // ---- the two lanes: L/R (STEREO) or M/S
            float a = ms ? m : l, b = ms ? sd : r;
            if (hq) hqStep (a, b);
            else
            {
                if ((tick++ & 15) == 0) updateBank();
                a = runBank (0, a);
                b = (stereoIn || ms) ? runBank (1, b) : a;
            }
            float ol = ms ? a + b : a, orr = ms ? a - b : b;
            // ---- dry, aligned to the latency
            float dl = l, dr = r, ql = sl, qr = sr;
            if (lat > 0)
            {
                const int rd = (dryPos + 1) % (lat + 1);
                dl = dry[0][(size_t) rd]; dr = dry[1][(size_t) rd]; ql = scDel[0][(size_t) rd]; qr = scDel[1][(size_t) rd];
                dry[0][(size_t) dryPos] = l; dry[1][(size_t) dryPos] = r; scDel[0][(size_t) dryPos] = sl; scDel[1][(size_t) dryPos] = sr;
                dryPos = rd;
            }
            // ---- BLEND, STRAINED, PLATE MATCH, TASTE SC, MONO CHECK
            float wl = dl + s.mix * (ol - dl), wr = dr + s.mix * (orr - dr);
            if (s.lufs)
            {
                const float ki = kIn[1].process (kIn[0].process (0.5f * (dl + dr))), ko = kOut[1].process (kOut[0].process (0.5f * (wl + wr)));
                pIn = aLufs * pIn + (1 - aLufs) * ki * ki; pOut = aLufs * pOut + (1 - aLufs) * ko * ko;
                const float target = (float) juce::jlimit (1.0, 2.0, std::sqrt ((pIn + 1e-12) / (pOut + 1e-12)));
                lufsGain += (target - lufsGain) * 0.0005f;
                wl *= lufsGain; wr *= lufsGain;
            }
            else lufsGain += (1.0f - lufsGain) * 0.002f;
            if (! s.delta && ! s.scListen) peakChange.push (dl, dr, wl, wr);      // PEAK: the dry sound against the cut one
            if (s.delta) { wl = dl - wl; wr = dr - wr; }
            if (s.scListen) { wl = ql; wr = qr; }
            if (powerMix != powerTarget) powerMix = powerTarget > powerMix ? std::min (powerTarget, powerMix + pmStep) : std::max (powerTarget, powerMix - pmStep);
            float outL = dl + powerMix * (wl - dl), outR = dr + powerMix * (wr - dr);
            if (s.mono) outL = outR = 0.5f * (outL + outR);
            L[i] = outL;
            if (stereoIn) R[i] = outR;
        }
        { bool ok = false; const double d = peakChange.change (ok); peakDb.store ((float) d); peakOk.store (ok); }
    }

    // for the tests
    float bankResponseDb (int lane, float f) const
    {
        std::complex<double> acc (1, 0);
        const double w = 2 * juce::MathConstants<double>::pi * f / fs;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2 * w);
        for (int b = 0; b < NB; ++b)
        {
            const auto& q = bank[(size_t) lane][(size_t) b];
            acc *= ((double) q.b0 + (double) q.b1 * z1 + (double) q.b2 * z2) / (1.0 + (double) q.a1 * z1 + (double) q.a2 * z2);
        }
        return (float) (20 * std::log10 (std::abs (acc) + 1e-12));
    }
    float targetCutDb (int lane, int b) const { return lane == 0 ? smA[(size_t) b] : smB[(size_t) b]; }

private:
    Settings s;
    double fs = 48000;
    juce::uint64 uid = 1;
    int linkSlot = -1;
    int hqN = 1024, hqOrder = 10, hqHop = 256, tonalN = 1024, transN = 512, anaMaxN = 1024;
    std::unique_ptr<juce::dsp::FFT> hqFft, tonalFft, transFft, lowTonalFft, lowTransFft;
    std::array<float, NB> lowM {}, lowS {}, lowSc {};
    int lowTick = 0;
    static constexpr float kLowSplit = 300.0f;                 // bands below this use the long window
    std::vector<float> ringM, ringS, ringSc, fftBuf, winTonal, winTrans, winHq, winLowTonal, winLowTrans;
    int anaPos = 0, anaCount = 0;
    std::array<float, NB> smA {}, smB {}, mSmT {}, mSmM {}, mSmS {}, avgM {}, avgS {};    // avgM/S: SMART's Mid/Side balance, averaged
    std::array<std::array<float, NB>, LinkBoard::kSlots + 1> sSlow {};     // per source, for CHOP (the last row: the external sidechain)
    LinkBoard::Sources sources;
    float autoF = 1, extHeard = 0, lufsGain = 1, powerMix = 1;
    int scQuiet = 0;
    double pIn = 1e-9, pOut = 1e-9;
    std::array<Biquad, 2> kIn, kOut;
    nd::PeakChange peakChange;
    // HQ
    std::vector<float> hqIn[2], hqOut[2], binGain[2];
    int hqPos = 0, hqCount = 0;
    std::vector<int> binBand; std::vector<float> binFrac;
    std::vector<float> dry[2], scDel[2];
    int dryPos = 0;
    // QUICK: the bell banks, one per lane
    std::array<std::array<Biquad, NB>, 2> bank;
    std::array<std::array<float, NB>, 2> bankGain {};
    std::array<float, NB> bankCos {}, bankAlpha {};
    std::array<std::array<float, NB>, NB> solve {};
    unsigned tick = 0;

    int anaN() const { return s.mode == 0 ? transN : tonalN; }
    int anaHop() const { return anaN() / 4; }

    static std::vector<float> hann (int n, bool sqrtWin)
    {
        std::vector<float> w ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const float h = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) n);
            w[(size_t) i] = sqrtWin ? std::sqrt (h) : h;
        }
        return w;
    }

    void buildBinMap()
    {
        const int nb = hqN / 2 + 1;
        binBand.assign ((size_t) nb, 0); binFrac.assign ((size_t) nb, 0.0f);
        const float e0 = warp (20.0f), e1 = warp (20000.0f);
        for (int k = 0; k < nb; ++k)
        {
            const float f = (float) (k * fs / hqN);
            const float pos = (warp (std::max (f, 1.0f)) - e0) / (e1 - e0) * NB - 0.5f;
            const int b = juce::jlimit (0, NB - 2, (int) std::floor (pos));
            binBand[(size_t) k] = b;
            binFrac[(size_t) k] = juce::jlimit (0.0f, 1.0f, pos - (float) b);
        }
    }

    // the bells, and the matrix that turns the wanted cut per band into gains for overlapping bells
    void buildBank()
    {
        const auto& bd = Bands::get();
        for (int b = 0; b < NB; ++b)
        {
            const float fc = std::min (bd.centre[(size_t) b], (float) (fs * 0.45));
            const float bw = bd.edge[(size_t) b + 1] - bd.edge[(size_t) b];
            const float q = juce::jlimit (0.7f, 12.0f, fc / bw);
            const float w = 2.0f * juce::MathConstants<float>::pi * fc / (float) fs;
            bankCos[(size_t) b] = std::cos (w); bankAlpha[(size_t) b] = std::sin (w) / (2 * q);
            for (auto& ch : bank) ch[(size_t) b].setPeak (bankCos[(size_t) b], bankAlpha[(size_t) b], 0.0f);
        }
        // fitted at every band centre AND at every point between two bands (the band edge), so a tone that falls
        // between two centres gets the cut it asked for too. Between centres the wanted cut is the average of the two.
        constexpr int P = 2 * NB - 1;
        std::vector<std::array<double, NB>> A ((size_t) P), T ((size_t) P);
        for (int k = 0; k < P; ++k)
        {
            const bool mid = (k & 1) != 0;
            const double f = mid ? bd.edge[(size_t) (k / 2 + 1)] : bd.centre[(size_t) (k / 2)];
            const double wt = 1.0;
            const double w = 2 * juce::MathConstants<double>::pi * std::min (f, fs * 0.49) / fs;
            const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2 * w);
            for (int j = 0; j < NB; ++j)
            {
                float b0, b1, b2, a1, a2; Biquad::peak (b0, b1, b2, a1, a2, bankCos[(size_t) j], bankAlpha[(size_t) j], -6.0f);
                const auto h = ((double) b0 + (double) b1 * z1 + (double) b2 * z2) / (1.0 + (double) a1 * z1 + (double) a2 * z2);
                A[(size_t) k][(size_t) j] = wt * 20 * std::log10 (std::abs (h)) / -6.0;
                T[(size_t) k][(size_t) j] = 0;
            }
            if (mid) { T[(size_t) k][(size_t) (k / 2)] = 0.5 * wt; T[(size_t) k][(size_t) (k / 2 + 1)] = 0.5 * wt; }
            else T[(size_t) k][(size_t) (k / 2)] = wt;
        }
        // solve = (A^T A + l I)^-1 A^T T
        const double lam = 0.008;
        std::array<std::array<double, 2 * NB>, NB> M {};
        for (int i = 0; i < NB; ++i)
            for (int j = 0; j < NB; ++j)
            {
                double ata = 0, att = 0;
                for (int k = 0; k < P; ++k) { ata += A[(size_t) k][(size_t) i] * A[(size_t) k][(size_t) j]; att += A[(size_t) k][(size_t) i] * T[(size_t) k][(size_t) j]; }
                M[(size_t) i][(size_t) j] = ata + (i == j ? lam : 0.0);
                M[(size_t) i][(size_t) (NB + j)] = att;
            }
        for (int c = 0; c < NB; ++c)
        {
            int piv = c; for (int r = c + 1; r < NB; ++r) if (std::abs (M[(size_t) r][(size_t) c]) > std::abs (M[(size_t) piv][(size_t) c])) piv = r;
            std::swap (M[(size_t) c], M[(size_t) piv]);
            const double d = M[(size_t) c][(size_t) c];
            for (auto& v : M[(size_t) c]) v /= d;
            for (int r = 0; r < NB; ++r)
                if (r != c) { const double f = M[(size_t) r][(size_t) c]; if (f != 0) for (int k = 0; k < 2 * NB; ++k) M[(size_t) r][(size_t) k] -= f * M[(size_t) c][(size_t) k]; }
        }
        for (int i = 0; i < NB; ++i) for (int j = 0; j < NB; ++j) solve[(size_t) i][(size_t) j] = (float) M[(size_t) i][(size_t) (NB + j)];
    }

    void updateBank()
    {
        const float a = std::exp (-16.0f / (0.004f * (float) fs));
        for (int lane = 0; lane < 2; ++lane)
        {
            const auto& want = lane == 0 ? smA : smB;
            auto& gains = bankGain[(size_t) lane];
            for (int b = 0; b < NB; ++b)
            {
                float g = 0;
                for (int j = 0; j < NB; ++j) g += solve[(size_t) b][(size_t) j] * want[(size_t) j];
                g = juce::jlimit (-36.0f, 1.5f, -g);
                const float ng = a * gains[(size_t) b] + (1 - a) * g;
                if (std::abs (ng - gains[(size_t) b]) > 0.002f || (std::abs (ng) < 0.001f && gains[(size_t) b] != 0))
                {
                    gains[(size_t) b] = std::abs (ng) < 0.001f ? 0.0f : ng;
                    bank[(size_t) lane][(size_t) b].setPeak (bankCos[(size_t) b], bankAlpha[(size_t) b], gains[(size_t) b]);
                }
            }
        }
    }
    float runBank (int lane, float x)
    {
        auto& fb = bank[(size_t) lane];
        const auto& gains = bankGain[(size_t) lane];
        for (int b = 0; b < NB; ++b)
        {
            auto& f = fb[(size_t) b];
            if (gains[(size_t) b] != 0.0f || std::abs (f.z1) + std::abs (f.z2) > 1e-9f) x = f.process (x);
            else f.z1 = f.z2 = 0;
        }
        return x;
    }

    void hqStep (float& a, float& b)
    {
        hqIn[0][(size_t) hqPos] = a; hqIn[1][(size_t) hqPos] = b;
        a = hqOut[0][(size_t) hqPos]; b = hqOut[1][(size_t) hqPos];
        hqOut[0][(size_t) hqPos] = 0; hqOut[1][(size_t) hqPos] = 0;
        hqPos = (hqPos + 1) % hqN;
        if (++hqCount >= hqHop) { hqCount = 0; hqFrame(); }
    }
    void hqFrame()
    {
        const int nb = hqN / 2 + 1;
        for (int c = 0; c < 2; ++c)
        {
            const auto& want = c == 0 ? smA : smB;
            auto& bg = binGain[c];
            bool any = false;
            for (int k = 0; k < nb; ++k)
            {
                const int bb = binBand[(size_t) k]; const float fr = binFrac[(size_t) k];
                const float db = -(want[(size_t) bb] * (1 - fr) + want[(size_t) bb + 1] * fr);
                bg[(size_t) k] = db > -0.01f ? 1.0f : juce::Decibels::decibelsToGain (db);
                any |= bg[(size_t) k] != 1.0f;
            }
            float* d = fftBuf.data();
            for (int i = 0; i < hqN; ++i) d[i] = hqIn[c][(size_t) ((hqPos + i) % hqN)] * winHq[(size_t) i];
            if (any)
            {
                std::fill (d + hqN, d + 2 * hqN, 0.0f);
                hqFft->performRealOnlyForwardTransform (d, true);
                for (int k = 0; k < nb; ++k) { d[2 * k] *= bg[(size_t) k]; d[2 * k + 1] *= bg[(size_t) k]; }
                hqFft->performRealOnlyInverseTransform (d);
            }
            for (int i = 0; i < hqN; ++i) hqOut[c][(size_t) ((hqPos + i) % hqN)] += d[i] * winHq[(size_t) i] * 0.5f;
        }
    }

    // band powers (mean square in the band, a full-scale sine = 0 dB) of the last N samples of a ring
    void bandPowers (const std::vector<float>& ring, float* out, bool longWindow = false)
    {
        const int N = longWindow ? 4 * anaN() : anaN();
        const auto& win = longWindow ? (s.mode == 0 ? winLowTrans : winLowTonal) : (s.mode == 0 ? winTrans : winTonal);
        auto& fft = longWindow ? (s.mode == 0 ? *lowTransFft : *lowTonalFft) : (s.mode == 0 ? *transFft : *tonalFft);
        float* d = fftBuf.data();
        for (int i = 0; i < N; ++i) d[i] = ring[(size_t) ((anaPos - N + i + 2 * anaMaxN) % anaMaxN)] * win[(size_t) i];
        std::fill (d + N, d + 2 * N, 0.0f);
        fft.performRealOnlyForwardTransform (d, true);
        double sw2 = 0; for (int i = 0; i < N; ++i) sw2 += (double) win[(size_t) i] * win[(size_t) i];
        const double norm = 2.0 * 2.0 / ((double) N * sw2);
        const auto& bd = Bands::get();
        int k = 1;
        for (int b = 0; b < NB; ++b)
        {
            double acc = 0;
            const double hiBin = bd.edge[(size_t) b + 1] / fs * N;
            int cnt = 0;
            while (k <= N / 2 && (double) k < hiBin) { acc += (double) d[2 * k] * d[2 * k] + (double) d[2 * k + 1] * d[2 * k + 1]; ++k; ++cnt; }
            if (cnt == 0)
            {
                const int kk = juce::jlimit (1, N / 2, (int) std::lround (bd.centre[(size_t) b] / fs * N));
                const double binsInBand = (bd.edge[(size_t) b + 1] - bd.edge[(size_t) b]) / (fs / N);
                acc = ((double) d[2 * kk] * d[2 * kk] + (double) d[2 * kk + 1] * d[2 * kk + 1]) * binsInBand;
            }
            out[b] = (float) (acc * norm);
        }
    }

    static float db (float p) { return 10.0f * std::log10 (p + 1e-14f); }

    void analyse()
    {
        std::array<float, NB> pM {}, pS {}, pT {}, pSc {};
        bandPowers (ringM, pM.data());
        bandPowers (ringS, pS.data());
        const bool ext = extHeard > 0.01f;
        if (ext) bandPowers (ringSc, pSc.data());
        // the low bands from the long window, refreshed every 2nd hop in CHOP and every 4th in SIMMER (about 11 and 21 ms)
        if ((lowTick++ % (s.mode == 0 ? 2 : 4)) == 0)
        {
            bandPowers (ringM, lowM.data(), true); bandPowers (ringS, lowS.data(), true);
            if (ext) bandPowers (ringSc, lowSc.data(), true); else lowSc.fill (0.0f);
        }
        // the long window gives the low end's SHAPE (which band), the short one its TIMING (how loud, right now):
        // each low band = its share of the low end in the long window x the low end's level in the short window
        const auto& bdL = Bands::get();
        auto blend = [&] (std::array<float, NB>& shortP, const std::array<float, NB>& longP)
        {
            float sumS = 0, sumL = 0; int nLow = 0;
            for (int b = 0; b < NB && bdL.edge[(size_t) b + 1] <= kLowSplit; ++b) { sumS += shortP[(size_t) b]; sumL += longP[(size_t) b]; nLow = b + 1; }
            const float k = sumL > 1e-14f ? juce::jlimit (1e-3f, 1e3f, sumS / sumL) : 1.0f;
            for (int b = 0; b < nLow; ++b) shortP[(size_t) b] = longP[(size_t) b] * k;
        };
        blend (pM, lowM); blend (pS, lowS);
        if (ext) blend (pSc, lowSc);
        for (int b = 0; b < NB; ++b) pT[(size_t) b] = pM[(size_t) b] + pS[(size_t) b];

        // ---- LINK: publish this track, gather the sources it listens to
        auto& board = LinkBoard::get();
        const juce::uint64 solo = soloUid.load();
        board.gather (linkSlot, s, solo, sources);
        int heard = (ext && (solo == 0 || solo == 1)) ? 1 : 0;
        if (sources.n > 0) heard |= 2;
        scSource.store (heard);
        linkedCount.store (sources.n);

        const auto& bd = Bands::get();
        const float hop = (float) anaHop();
        const float tauM = s.mode == 0 ? 0.02f : 0.06f;
        const float aM = std::exp (-hop / (tauM * (float) fs)), aSlow = std::exp (-hop / (0.15f * (float) fs));
        const float aAtt = std::exp (-hop / (std::max (0.0005f, s.attackMs * 0.001f) * (float) fs));
        const float aRel = std::exp (-hop / (std::max (0.005f, s.releaseMs * 0.001f) * (float) fs));
        const float margin = 6.0f + 18.0f * s.sens;
        const float floorDb = -55.0f - 25.0f * s.sens;

        // this track, smoothed: fast up, slower down
        float tAll = 0;
        for (int b = 0; b < NB; ++b)
        {
            const size_t i = (size_t) b;
            auto follow = [&] (float& sm, float v) { sm = v > sm ? v : aM * sm + (1 - aM) * v; };
            follow (mSmT[i], db (pT[i])); follow (mSmM[i], db (pM[i])); follow (mSmS[i], db (pS[i]));
            tAll += pT[i] * rangeWeight (bd.centre[i]);
        }

        // one source's wish, per band, for the three views of this track (all of it, its Mid, its Side)
        std::array<float, NB> wantT {}, wantM {}, wantS {}, influence {};
        float sAll = 0;
        auto consider = [&] (const float* p, int row, float w, float mInf, float sInf)
        {
            std::array<float, NB> sDb {}, own {};
            float sMax = -200;
            for (int b = 0; b < NB; ++b)
            {
                // masking spreads further UP in frequency than down: a source covers the band above it (about -12 dB)
                // more than the band below (about -17 dB), and two bands up only a little (about -20 dB)
                const float pS2 = p[b] + 0.06f * (b > 0 ? p[b - 1] : 0) + 0.01f * (b > 1 ? p[b - 2] : 0) + 0.02f * (b < NB - 1 ? p[b + 1] : 0);
                sDb[(size_t) b] = db (pS2); own[(size_t) b] = db (p[b]); sMax = std::max (sMax, own[(size_t) b]);
                influence[(size_t) b] += p[b] * w;
                sAll += p[b] * w * rangeWeight (bd.centre[(size_t) b]);
            }
            auto& slow = sSlow[(size_t) row];
            for (int b = 0; b < NB; ++b)
            {
                const size_t i = (size_t) b;
                slow[i] = aSlow * slow[i] + (1 - aSlow) * own[i];
                // is the source really playing in this band? Judged from its own level there (not the spread): full
                // within 24 dB of its strongest band, nothing below 36 dB (or below TASTE's floor). A trace far under
                // its peak is inaudible under this track anyway, so making room for it would only thin the track.
                float pres = juce::jlimit (0.0f, 1.0f, (own[i] - std::max (floorDb, sMax - 36.0f)) / 12.0f);
                if (s.mode == 0) pres *= juce::jlimit (0.25f, 1.0f, 0.25f + (own[i] - slow[i]) / 6.0f);
                if (pres <= 0) continue;
                auto depth = [&] (float target) { return juce::jlimit (0.0f, 1.0f, (target - (sDb[i] - margin)) / 6.0f); };
                const float k = pres * w;
                wantT[i] = std::max (wantT[i], depth (mSmT[i]) * k * std::max (mInf, sInf));
                wantM[i] = std::max (wantM[i], depth (mSmM[i]) * k * mInf);
                wantS[i] = std::max (wantS[i], depth (mSmS[i]) * k * sInf);
            }
        };
        if (heard & 1) consider (pSc.data(), LinkBoard::kSlots, 1.0f, 1.0f, 1.0f);
        for (int k = 0; k < sources.n; ++k)
        {
            const auto& src = sources.s[(size_t) k];
            consider (src.pw.data(), src.slot, src.w, src.mid, src.side);
        }

        // AUTO SEASON: deeper when the sources are buried, lighter when they already stand out
        if (s.autoAmount && sAll > 1e-9f)
        {
            const float diff = 10 * std::log10 ((sAll + 1e-14f) / (tAll + 1e-14f));
            const float aA = std::exp (-hop / (1.0f * (float) fs));
            autoF = aA * autoF + (1 - aA) * juce::jlimit (0.4f, 1.6f, 1.0f - diff / 18.0f);
        }
        else if (! s.autoAmount) autoF = 1;
        autoOut.store (autoF);
        const float amount = s.amount * autoF;

        const float aAvg = std::exp (-hop / (0.075f * (float) fs));
        for (int b = 0; b < NB; ++b)
        {
            const size_t i = (size_t) b;
            avgM[i] = avgM[i] <= 0 ? pM[i] : aAvg * avgM[i] + (1 - aAvg) * pM[i];
            avgS[i] = avgS[i] <= 0 ? pS[i] : aAvg * avgS[i] + (1 - aAvg) * pS[i];
        }
        float worstA = 0, worstB = 0;
        for (int b = 0; b < NB; ++b)
        {
            const size_t i = (size_t) b;
            const float rw = rangeWeight (bd.centre[i]);
            auto cut = [&] (float want) { return std::min (s.range, amount * want) * rw; };
            float tA = 0, tB = 0;
            switch (s.stereoMode)
            {
                case stereo:   tA = tB = cut (wantT[i]); break;
                case midOnly:  tA = cut (wantM[i]); break;
                case sideOnly: tB = cut (wantS[i]); break;
                default:
                {
                    tA = cut (wantM[i]) * s.midDepth; tB = cut (wantS[i]) * s.sideDepth;
                    if (s.stereoMode == smart)
                    {
                        // cut each half only as far as it actually holds energy in this band
                        // (from the Mid and Side powers averaged over about 75 ms, so the split doesn't jump from frame to frame)
                        const float sum = avgM[i] + avgS[i] + 1e-14f;
                        tA *= juce::jlimit (0.0f, 1.0f, 2.0f * avgM[i] / sum); tB *= juce::jlimit (0.0f, 1.0f, 2.0f * avgS[i] / sum);
                        // PRESERVE, the SMART way. The room a hero needs is never given back: the deeper cut stays, and
                        // only the lighter one is lifted towards it. How far apart they may stay depends on how much
                        // the width would really move: where both halves are strong (balance 1), up to 6 dB at
                        // PRESERVE 0 and none at 100 %; where one half barely exists (balance 0), they stay free,
                        // because cutting the other half hardly changes how wide the track sounds.
                        const float balance = juce::jlimit (0.0f, 1.0f, 2.0f * std::min (avgM[i], avgS[i]) / sum);
                        const float d = (1.0f - s.preserve * balance) * 6.0f + (1.0f - balance) * 6.0f;
                        if (tA > tB) tB = std::max (tB, tA - d); else tA = std::max (tA, tB - d);
                    }
                    else
                    {
                        // PRESERVE (M+S): keep the Mid and Side cuts close, so the width doesn't swing
                        const float mean = 0.5f * (tA + tB), d = (1.0f - s.preserve) * 6.0f;
                        tA = mean + juce::jlimit (-d, d, tA - mean); tB = mean + juce::jlimit (-d, d, tB - mean);
                    }
                }
            }
            smA[i] = (tA > smA[i] ? aAtt : aRel) * smA[i] + (1 - (tA > smA[i] ? aAtt : aRel)) * tA;
            smB[i] = (tB > smB[i] ? aAtt : aRel) * smB[i] + (1 - (tB > smB[i] ? aAtt : aRel)) * tB;
            worstA = std::max (worstA, smA[i]); worstB = std::max (worstB, smB[i]);
            mainOut[i].store (s.stereoMode == midOnly ? db (pM[i]) : (s.stereoMode == sideOnly ? db (pS[i]) : db (pT[i])));
            scOut[i].store (db (influence[i]));
            cutOutA[i].store (smA[i]); cutOutB[i].store (smB[i]);
        }
        cutNowA.store (worstA); cutNowB.store (worstB);

        float level = 0; for (auto p : pT) level += p;
        if (s.role >= hero) board.publish (linkSlot, s, pT.data(), std::max (worstA, worstB), db (level));
    }

    float rangeWeight (float f) const
    {
        const float lo = std::log2 (f / s.lowHz), hi = std::log2 (s.highHz / f);
        return juce::jlimit (0.0f, 1.0f, std::min (lo, hi) * 3.0f + 1.0f);
    }
};
} // namespace sauce
