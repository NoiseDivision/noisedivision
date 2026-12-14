#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <vector>

// SECTIONS (shared, identical in PEAKSLAYER and SNAPLINE): the intro and the breakdown aren't pushed like the drop.
//
// 1. CALIBRATE: click the readout and play the loudest part of the song (the drop). It listens to ~9 s of it
//    (3 s to settle, then 6 s) and keeps two references: the drop's loudness (K-weighted, 3 s) and its low end
//    (under 120 Hz, 3 s) - each at the drop's own quieter moments (its 20th percentile), so the drop's normal dips
//    sit inside the reference. Saved with the session.
// 2. After that, a part counts as quieter only if it sits under the drop in BOTH loudness and low end (loudness
//    alone hears little of the bass, so a drop carried by its bass would read as quiet as a breakdown).
// 3. Two states. LOUD (the default): full push, nothing moves. A part switches to QUIET only when it has stayed
//    more than 1.5 dB under the drop - and its low end at least 3 dB under the drop's (an intro or a breakdown has
//    lost the drop's bass; a smaller drop hasn't) - for 3 s straight; then the push eases in (over ~2 s) by  amount x 3 dB  for
//    every dB the part sits more than 1.5 dB under (100 %: a breakdown 3 dB under the drop gets 4.5 dB less push),
//    up to 10 dB, following a slow (5 s) average so it doesn't move with the beat. Back to LOUD - full push within
//    ~150 ms - as soon as the music comes within 1 dB of the drop. Dips inside a drop never ease it.
namespace nd
{
struct SectionsRider
{
    static constexpr double kLowGateDb = 3.0;   // a QUIET part has lost the drop's low end (at least this much of it)
    static constexpr double kSlope = 3.0, kDeadDb = 1.5, kHystDb = 0.5, kMomDb = 1.0, kCapDb = 10.0, kAvgS = 5.0;
    static constexpr double kHoldS = 3.0, kInS = 2.0, kUpMs = 150.0, kSettleS = 3.0, kListenS = 6.0, kPercentile = 0.2;
    enum State { Uncalibrated = 0, Calibrating = 1, Calibrated = 2 };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        const double pi = 3.14159265358979323846;
        {   // K-weighting: the shelf, then the high-pass (BS.1770)
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (pi * f0 / fs), a0 = 1.0 + K / Q + K * K;
            hp = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
        {   // the low end: under 120 Hz, 4th order (two Butterworth sections)
            const double w = 2 * pi * 120.0 / fs, cw = std::cos (w), al = std::sin (w) / (2 * 0.7071067811865476), a0 = 1 + al;
            lp = { (1 - cw) / 2 / a0, (1 - cw) / a0, (1 - cw) / 2 / a0, -2 * cw / a0, (1 - al) / a0 };
        }
        blockLen = std::max (1, (int) std::lround (0.1 * fs));
        upC = std::exp (-1.0 / (kUpMs * 0.001 * fs)); inC = std::exp (-1.0 / (kInS / 3.0 * fs));
        for (auto& s : st) s = {};
        accK = accL = 0.0; accN = 0; bK.fill (0.0); bL.fill (0.0); nBlocks = 0; head = 0;
        momK = stK = momL = stL = -120.0; underFor = 0.0; secDb = 0.0; quiet = false; uAcc = 0.0; uN = 0;
        calK.reserve (128); calL.reserve (128);
    }

    // per sample (SNAPLINE) - the input before anything else; amount 0..1. Returns how far the push eases now (dB)
    double tick (double l, double r, double amount)
    {
        handleRequests();
        double eK = 0.0, eL = 0.0; const double x[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            auto& z = st[(size_t) c];
            const double y = run (hp, z[2], z[3], run (shelf, z[0], z[1], x[c]));
            const double v = run (lp, z[6], z[7], run (lp, z[4], z[5], x[c]));
            eK += y * y; eL += 0.5 * v * v;
        }
        accK += eK; accL += eL;
        if (++accN >= blockLen) endBlock (amount);
        const double c = wantDb < secDb ? upC : inC;
        secDb = c * secDb + (1.0 - c) * wantDb;
        return secDb;
    }
    // per block (PEAKSLAYER)
    double process (const float* const* ch, int numCh, int n, double amount)
    {
        for (int i = 0; i < n; ++i) tick (ch[0][i], numCh > 1 ? ch[1][i] : ch[0][i], amount);
        publish();
        return secDb;
    }
    void publish()
    {
        easeDb.store ((float) secDb); refK.store ((float) rK); refLow.store ((float) rL); state.store (st_);
        calProgress.store ((float) std::clamp (calSeen / (kSettleS + kListenS), 0.0, 1.0));
    }

    // (FILL FROM SONG) is this a QUIET part now, and how much 100 % would ease it
    bool isQuiet() const { return quiet; }
    float suggestedEaseDb() const { return (float) std::clamp (kSlope * (uSlow - kDeadDb), 0.0, kCapDb); }

    // the editor / the session
    std::atomic<float> easeDb { 0.0f }, refK { -120.0f }, refLow { -120.0f }, calProgress { 0.0f };
    std::atomic<int> state { Uncalibrated };
    std::atomic<bool> startCal { false }, forget { false }, refPending { false };
    std::atomic<float> refKIn { -120.0f }, refLowIn { -120.0f };   // from a saved session (then refPending)

private:
    struct Bq { double b0, b1, b2, a1, a2; };
    static double run (const Bq& b, double& z1, double& z2, double x)
    {
        const double y = b.b0 * x + z1; z1 = b.b1 * x - b.a1 * y + z2; z2 = b.b2 * x - b.a2 * y; return y;
    }
    void handleRequests()
    {
        if (forget.exchange (false)) { rK = rL = -120.0; st_ = Uncalibrated; wantDb = 0; underFor = 0; quiet = false; }
        if (refPending.exchange (false)) { rK = refKIn.load(); rL = refLowIn.load(); st_ = rK > -60.0 ? Calibrated : Uncalibrated; }
        if (startCal.exchange (false)) { st_ = Calibrating; calSeen = 0; calK.clear(); calL.clear(); wantDb = 0; underFor = 0; quiet = false; }
    }
    void endBlock (double amount)
    {
        bK[(size_t) head] = accK / accN; bL[(size_t) head] = accL / accN; head = (head + 1) % 30; nBlocks = std::min (nBlocks + 1, 30);
        accK = accL = 0.0; accN = 0;
        auto mean = [&] (const std::array<double, 30>& b, int k) { k = std::min (k, nBlocks); double s = 0; for (int i = 1; i <= k; ++i) s += b[(size_t) ((head - i + 30) % 30)]; return k ? s / k : 0.0; };
        auto db = [] (double ms) { return 10.0 * std::log10 (ms + 1e-20); };
        momK = -0.691 + db (mean (bK, 4)); stK = -0.691 + db (mean (bK, 30)); momL = db (mean (bL, 4)); stL = db (mean (bL, 30));
        const double blockS = 0.1;

        if (st_ == Calibrating)
        {   // only while it plays (silence, a stopped transport: it waits)
            if (momK > -50.0)
            {
                calSeen += blockS;
                if (calSeen > kSettleS) { calK.push_back (stK); calL.push_back (stL); }
                if (calSeen >= kSettleS + kListenS && ! calK.empty())
                {
                    auto pct = [] (std::vector<double>& v) { std::sort (v.begin(), v.end()); return v[(size_t) (kPercentile * (double) (v.size() - 1))]; };   // (in place: nothing allocated here)
                    rK = pct (calK); rL = pct (calL); st_ = Calibrated;
                }
            }
            wantDb = 0.0; return;
        }
        if (st_ != Calibrated || amount <= 0.0 || stK < -70.0) { wantDb = 0.0; underFor = 0.0; quiet = false; uAcc = 0.0; uN = 0; return; }

        // how far under the drop this part is: in loudness and in the low end, whichever is less
        const double underK = rK - std::max (stK, momK - kMomDb);
        const double underL = rL > -100.0 ? rL - std::max (stL, momL - kMomDb) : underK;
        const double under = std::min (underK, underL);
        if (! quiet)
        {   // LOUD: full push; a QUIET part has to stay under for kHoldS
            wantDb = 0.0;
            const bool bassGone = rL <= -100.0 || underL > kLowGateDb;
            if (under > kDeadDb && bassGone) { underFor += blockS; uAcc += under; ++uN; if (underFor >= kHoldS) { quiet = true; uSlow = uAcc / uN; } }
            else { underFor = 0.0; uAcc = 0.0; uN = 0; }
        }
        if (quiet)
        {
            if (under < kDeadDb - kHystDb) { quiet = false; underFor = 0.0; uAcc = 0.0; uN = 0; wantDb = 0.0; return; }   // loud again: full push
            uSlow += (1.0 - std::exp (-blockS / kAvgS)) * (under - uSlow);
            wantDb = std::clamp (amount * kSlope * (uSlow - kDeadDb), 0.0, kCapDb);
        }
    }

    double fs = 48000.0, accK = 0.0, accL = 0.0, momK = -120.0, stK = -120.0, momL = -120.0, stL = -120.0;
    double rK = -120.0, rL = -120.0, secDb = 0.0, wantDb = 0.0, upC = 0.0, inC = 0.0, underFor = 0.0, calSeen = 0.0, uAcc = 0.0, uSlow = 0.0;
    bool quiet = false; int uN = 0;
    int accN = 0, blockLen = 4800, nBlocks = 0, head = 0, st_ = Uncalibrated;
    std::array<double, 30> bK {}, bL {};
    std::array<std::array<double, 8>, 2> st {};
    std::vector<double> calK, calL;
    Bq shelf { 1, 0, 0, 0, 0 }, hp { 1, 0, 0, 0, 0 }, lp { 1, 0, 0, 0, 0 };
};
} // namespace nd
