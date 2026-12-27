// MATCH PAIR's DIFFERENCE: how much the chain between a BEFORE and an AFTER changed the sound, at equal loudness.
// A BEFORE copies what it sends into the chain into a ring in shared memory; the AFTER keeps a ring of what comes back.
// A search (on a thread of its own) finds how late the chain's output is: the whole samples by a phase-weighted
// cross-correlation, the fraction of a sample from the slope of the phase. The audio thread then compares the two in
// blocks: each block of BEFORE is moved by that delay (the fraction in the spectrum, so it is exact), the result is
// set to the same loudness (K-weighted energy, over everything heard so far) and subtracted. What is left, against
// BEFORE, is the DIFFERENCE: in dB, in % of the level, and per band. No JUCE in here: the tests use it as it is.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tdiff
{
using cd = std::complex<double>;
static constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- a ring the audio thread writes, any thread reads
static constexpr int kRingBits = 17, kRing = 1 << kRingBits, kMask = kRing - 1;
struct Ring
{
    float L[kRing] {}, R[kRing] {};
    std::atomic<uint64_t> written { 0 };
    void push (const float* l, const float* r, int n)
    {
        const uint64_t w = written.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { const size_t j = (size_t) ((w + (uint64_t) i) & kMask); L[j] = l[i]; R[j] = r[i]; }
        written.store (w + (uint64_t) n, std::memory_order_release);
    }
    float l (uint64_t i) const { return L[(size_t) (i & kMask)]; }
    float r (uint64_t i) const { return R[(size_t) (i & kMask)]; }
};

// ---------------------------------------------------------------- an FFT of one size (power of two), tables made once
struct Fft
{
    int n = 0; std::vector<cd> tw; std::vector<int> rev;
    void init (int size)
    {
        n = size; tw.resize ((size_t) n / 2); rev.resize ((size_t) n);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0, -2.0 * kPi * i / n);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
    }
    void run (cd* a, bool inverse) const
    {
        for (int i = 0; i < n; ++i) if (i < rev[(size_t) i]) std::swap (a[i], a[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < len / 2; ++j)
                {
                    cd w = tw[(size_t) (j * step)]; if (inverse) w = std::conj (w);
                    const cd u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v;
                }
        }
        if (inverse) for (int i = 0; i < n; ++i) a[i] /= (double) n;
    }
};

// ---------------------------------------------------------------- the K weighting of BS.1770, as a power per frequency
inline double kWeightPower (double f, double sr)
{
    auto mag2 = [] (double b0, double b1, double b2, double a1, double a2, double w)
    {   const cd z1 = std::polar (1.0, -w), z2 = z1 * z1; const cd h = (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2); return std::norm (h); };
    const double w = 2.0 * kPi * f / sr;
    double s;
    {   const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = std::tan (kPi * f0 / sr);
        const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1.0 + K / Q + K * K;
        s = mag2 ((Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0, w); }
    double h;
    {   const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / sr), a0 = 1.0 + K / Q + K * K;
        h = mag2 (1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0, w); }
    return s * h;
}

// ---------------------------------------------------------------- the meter, on the AFTER
class Meter
{
public:
    static constexpr int kBands = 3;                     // LOWS under 200 Hz, MIDS to 4 kHz, TOP above
    static constexpr double kEdge1 = 200.0, kEdge2 = 4000.0;
    static constexpr int kN = 8192, kHop = 4096;         // the comparison: blocks of 8192, half overlapping
    static constexpr int kSearchW = 32768, kNeg = 1024;  // the search: 32768 samples of AFTER, BEFORE up to kNeg early
    static constexpr int kSearchFft = 1 << 17;

    Ring mine;                                           // what comes into this AFTER

    // results, for any thread
    std::atomic<bool> valid { false }, flipped { false };
    std::atomic<float> diffDb { -200.0f }, recentDb { -200.0f }, gainDb { 0.0f }, delay { 0.0f }, seconds { 0.0f };
    std::atomic<float> bandDb[kBands] { { -200.0f }, { -200.0f }, { -200.0f } };
    std::atomic<float> toneDb[kBands] { { 0.0f }, { 0.0f }, { 0.0f } };   // each band's level after, against before, once the loudness is matched (+ louder)
    float louderDb() const { return -gainDb.load(); }  // how much louder AFTER is than BEFORE (K-weighted, like LUFS)
    std::atomic<int> generation { 0 };                   // goes up when the delay found changes (the sums start again)
    std::atomic<double> gainNow { 1.0 };                 // the loudness match, as a factor (for listening)
    std::atomic<int64_t> offsetNow { 0 };                // BEFORE's count minus this one's, at the end of the last block

    void prepare (double rate)
    {
        sr = rate; fftN.init (kN); fftS.init (kSearchFft);
        win.resize (kN); for (int i = 0; i < kN; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / kN);
        winB.resize (kN); for (int i = 0; i < kN; ++i) winB[(size_t) i] = std::sin (kPi * (i + 0.5) / kN);   // the comparison's window: its squares add up to 1 at half overlap, so every moment weighs the same
        winSum2 = 0; for (double v : winB) winSum2 += v * v;
        kw.resize (kN / 2 + 1); band.resize (kN / 2 + 1);
        for (int k = 0; k <= kN / 2; ++k) { const double f = k * sr / kN; kw[(size_t) k] = kWeightPower (std::max (f, 1.0), sr); band[(size_t) k] = f < kEdge1 ? 0 : (f < kEdge2 ? 1 : 2); }
        a.assign (kN, cd()); b.assign (kN, cd()); fx.assign (kN, cd()); fy.assign (kN, cd()); cross.assign (kN / 2 + 1, cd()); pbb.assign (kN / 2 + 1, 0.0); accD = INT64_MIN;
        sa.assign (kSearchFft, cd()); sb.assign (kSearchFft, cd());
        maxDelay = std::min ((int) std::lround (0.75 * sr), kRing - kSearchW - kNeg - 16384);
        restart();
    }
    void restart()
    {   for (auto* s : { &tot, &rec }) *s = Sums {}; nextHop = 0; shownGen = generation.load(); diffDb = -200.0f; recentDb = -200.0f; seconds = 0.0f;
        for (auto& v : bandDb) v = -200.0f; for (auto& v : toneDb) v = 0.0f; }
    void forget() { valid = false; agree = 0; }          // the alignment is lost: look again (what was measured stays shown until then)

    // audio thread: after mine.push() of this block, with BEFORE's ring
    void process (const Ring& before)
    {
        const uint64_t mw = mine.written.load (std::memory_order_relaxed), bw = before.written.load (std::memory_order_acquire);
        const int64_t k = (int64_t) bw - (int64_t) mw;
        if (k != lastK) { lastK = k; if (haveK) forget(); haveK = true; }
        offsetNow.store (k);
        if (generation.load() != shownGen) restart();
        if (nextHop == 0) nextHop = mw - (mw % kHop) + kHop;
        if (! valid.load()) { nextHop = std::max (nextHop, mw + kHop); return; }
        const double D = delay.load(); const int64_t Dint = (int64_t) std::llround (D); const double frac = D - (double) Dint;
        while (nextHop <= mw)
        {
            const uint64_t end = nextHop;
            const int64_t bStart = (int64_t) end - kN + k - Dint;                // BEFORE's sample that lines up with the block's first
            if (bStart + kN > (int64_t) bw) break;                               // BEFORE has not sent it yet: next time
            nextHop += kHop;
            if (end < (uint64_t) kN || bStart < 0 || (uint64_t) bStart + kRing < bw + 4096) continue;   // before the start, or written over
            block (end - kN, (uint64_t) bStart, frac, before);
        }
        publish();
    }

    // search thread: look for the delay; returns true when it found one it trusts
    bool search (const Ring& before)
    {
        if (sr <= 0) return false;
        const uint64_t mw = mine.written.load (std::memory_order_acquire); const int64_t k = offsetNow.load();
        const uint64_t bw = before.written.load (std::memory_order_acquire);
        const int W = kSearchW, M = maxDelay, lenB = W + M + kNeg;
        if (mw < (uint64_t) (W + kNeg + 64)) return false;
        const uint64_t t0 = mw - (uint64_t) W - (uint64_t) kNeg;               // AFTER: [t0, t0 + W)
        const int64_t b0 = (int64_t) t0 + k - M;                                // BEFORE: [b0, b0 + lenB)
        if (b0 < 0 || (uint64_t) (b0 + lenB) > bw) return false;
        double ea = 0, eb = 0;
        for (int i = 0; i < kSearchFft; ++i) { sa[(size_t) i] = 0; sb[(size_t) i] = 0; }
        for (int i = 0; i < W; ++i) { const double v = 0.5 * ((double) mine.l (t0 + (uint64_t) i) + mine.r (t0 + (uint64_t) i)); sa[(size_t) i] = v; ea += v * v; }
        for (int i = 0; i < lenB; ++i) { const uint64_t j = (uint64_t) b0 + (uint64_t) i; const double v = 0.5 * ((double) before.l (j) + before.r (j)); sb[(size_t) i] = v; eb += v * v; }
        if (before.written.load() > (uint64_t) b0 + kRing - 2048) return false;   // it was written over while being read
        if (ea < 1.0e-9 * W || eb < 1.0e-9 * W) return false;                    // too quiet to tell
        fftS.run (sa.data(), false); fftS.run (sb.data(), false);
        const double lo = 40.0 * kSearchFft / sr, hi = std::min (0.45, 16000.0 / sr) * kSearchFft;
        for (int i = 0; i < kSearchFft; ++i)
        {   const int f = i <= kSearchFft / 2 ? i : kSearchFft - i;
            cd x = std::conj (sa[(size_t) i]) * sb[(size_t) i]; const double m = std::abs (x);
            sa[(size_t) i] = (f >= lo && f <= hi && m > 1.0e-20) ? x / m : cd(); }       // PHAT: only the phase counts, so an EQ does not move the peak
        fftS.run (sa.data(), true);
        int best = -1; double peak = 0, sum2 = 0; const int last = M + kNeg;
        for (int m = 0; m <= last; ++m) { const double v = sa[(size_t) m].real(); sum2 += v * v; if (std::abs (v) > peak) { peak = std::abs (v); best = m; } }
        const double rms = std::sqrt (sum2 / (last + 1));
        if (best < 0 || peak < 12.0 * rms) return false;                          // no clear peak: not the same music
        const bool flip = sa[(size_t) best].real() < 0;
        const int64_t Dint = M - best;
        const double frac = fraction (before, t0, k, Dint, flip);
        const double D = (double) Dint + frac;
        // trust it: a new delay must be found twice in a row; the same one refines the fraction
        if (valid.load() && std::abs (D - delay.load()) < 0.6 && flip == flipped.load())
        {   delay.store ((float) (0.8 * delay.load() + 0.2 * D)); agree = 2; return true; }
        if (agree > 0 && std::abs (D - candidate) < 0.6 && flip == candFlip)
        {   if (++agree >= 2) { delay.store ((float) D); flipped.store (flip); valid.store (true); generation.fetch_add (1); } }
        else { candidate = D; candFlip = flip; agree = 1; }
        return valid.load();
    }

    double sampleRate() const { return sr; }

private:
    struct Sums { double saa[kBands] {}, sbb[kBands] {}, sab[kBands] {}, ka = 0, kb = 0, n = 0; };
    double sr = 0, winSum2 = 1; Fft fftN, fftS; std::vector<double> win, winB, kw; std::vector<int> band;
    std::vector<cd> a, b, sa, sb, fx, fy, cross; std::vector<double> pbb; int64_t accD = INT64_MIN; bool accFlip = false;               // a, b: the audio thread's; the rest: the search's
    Sums tot, rec; uint64_t nextHop = 0; int shownGen = 0; int maxDelay = 0;
    int64_t lastK = 0; bool haveK = false; std::atomic<int> agree { 0 }; double candidate = 0; bool candFlip = false;

    // the fraction of a sample, from the phase between the two once lined up to the whole sample. A delay turns the phase
    // by the same slope at every frequency. An EQ turns it too, but how depends on its kind: a linear-phase EQ adds no
    // turn of its own, a minimum-phase EQ (most EQs) adds exactly the turn its gain curve implies (the Hilbert pair of
    // the log gain). So two readings are tried: the phase as it is, and the phase less the minimum-phase turn of the
    // gain curve measured between the two. Each gives its slope (the fraction); the one whose phase then fits a
    // straight line better wins. A limiter or a clipper changes little of either, and then both agree.
    double fraction (const Ring& before, uint64_t t0, int64_t k, int64_t Dint, bool flip)
    {
        std::vector<cd>& x = fx; std::vector<cd>& y = fy; const double sgn = flip ? -1.0 : 1.0;
        // the spectra add up over the searches while the whole-sample delay stays the same: the longer it listens, the surer the fraction
        if (Dint != accD || flip != accFlip) { std::fill (cross.begin(), cross.end(), cd()); std::fill (pbb.begin(), pbb.end(), 0.0); accD = Dint; accFlip = flip; }
        for (int part = 0; part < kSearchW / kN; ++part)
        {
            const uint64_t ta = t0 + (uint64_t) (part * kN); const int64_t tb = (int64_t) ta + k - Dint;
            for (int i = 0; i < kN; ++i) { const uint64_t j = (uint64_t) (tb + i);
                x[(size_t) i] = win[(size_t) i] * 0.5 * ((double) mine.l (ta + (uint64_t) i) + mine.r (ta + (uint64_t) i));
                y[(size_t) i] = win[(size_t) i] * 0.5 * sgn * ((double) before.l (j) + before.r (j)); }
            fftN.run (x.data(), false); fftN.run (y.data(), false);
            for (int i = 0; i <= kN / 2; ++i) { cross[(size_t) i] += x[(size_t) i] * std::conj (y[(size_t) i]); pbb[(size_t) i] += std::norm (y[(size_t) i]); }
        }
        // the gain curve, smoothed over a sixth of an octave, then its minimum-phase turn by the folded cepstrum
        const int H = kN / 2;
        for (int i = 0; i <= H; ++i)
        {   const int w = std::max (1, (int) (i * 0.06)); double mag = 0, sb2 = 0;     // the gain: the part of AFTER that follows BEFORE, over BEFORE (noise and distortion left out)
            for (int j = std::max (1, i - w); j <= std::min (H, i + w); ++j) { mag += std::abs (cross[(size_t) j]); sb2 += pbb[(size_t) j]; }
            const double lg = (mag > 0 && sb2 > 0) ? std::log (mag / sb2) : 0.0;
            x[(size_t) i] = std::clamp (lg, -12.0, 12.0); if (i > 0 && i < H) x[(size_t) (kN - i)] = x[(size_t) i]; }
        x[0] = x[1];
        {   // above the top of the fit the gain is held where it was: a resampler's roll-off up there has no phase of its own
            const int top = (int) std::floor (std::min (0.4 * sr, 16000.0) * kN / sr);
            for (int i = top + 1; i <= H; ++i) { x[(size_t) i] = x[(size_t) top]; if (i < H) x[(size_t) (kN - i)] = x[(size_t) top]; } }
        fftN.run (x.data(), true);
        for (int i = 1; i < H; ++i) { x[(size_t) i] *= 2.0; x[(size_t) (kN - i)] = 0.0; }
        fftN.run (x.data(), false);                                  // now imag(x) is the minimum-phase turn
        const int lo = (int) std::ceil (80.0 * kN / sr), hi = (int) std::floor (std::min (0.4 * sr, 16000.0) * kN / sr);
        auto wrap = [] (double v) { return std::remainder (v, 2.0 * kPi); };
        double best = 0, bestErr = 1.0e300;
        for (int model = 0; model < 2; ++model)
        {
            double num = 0, den = 0;
            for (int i = lo; i <= hi; ++i) { const double w = std::abs (cross[(size_t) i]); if (w <= 0) continue; const double om = 2.0 * kPi * i / kN;
                const double ph = wrap (std::arg (cross[(size_t) i]) - (model ? x[(size_t) i].imag() : 0.0)); num += w * om * ph; den += w * om * om; }
            if (den <= 0) continue;
            const double d = std::clamp (-num / den, -0.5, 0.5); double err = 0, wsum = 0;
            for (int i = lo; i <= hi; ++i) { const double w = std::abs (cross[(size_t) i]); if (w <= 0) continue; const double om = 2.0 * kPi * i / kN;
                const double e = wrap (std::arg (cross[(size_t) i]) - (model ? x[(size_t) i].imag() : 0.0) + om * d); err += w * e * e; wsum += w; }
            err /= std::max (wsum, 1.0e-30);
            if (err < bestErr) { bestErr = err; best = d; }
        }
        return best;
    }

    void block (uint64_t aStart, uint64_t bStart, double frac, const Ring& before)
    {
        const double sgn = flipped.load() ? -1.0 : 1.0;
        for (int i = 0; i < kN; ++i)
        {   const double w = winB[(size_t) i];
            a[(size_t) i] = cd (w * mine.l (aStart + (uint64_t) i), w * mine.r (aStart + (uint64_t) i));
            b[(size_t) i] = cd (w * sgn * before.l (bStart + (uint64_t) i), w * sgn * before.r (bStart + (uint64_t) i)); }
        fftN.run (a.data(), false); fftN.run (b.data(), false);
        Sums s;
        for (int k = 0; k <= kN / 2; ++k)
        {
            const cd xa = a[(size_t) k], xa2 = std::conj (a[(size_t) ((kN - k) % kN)]), xb = b[(size_t) k], xb2 = std::conj (b[(size_t) ((kN - k) % kN)]);
            const cd aL = 0.5 * (xa + xa2), aR = cd (0, -0.5) * (xa - xa2);
            const cd ph = std::polar (1.0, -2.0 * kPi * k / kN * frac);         // BEFORE moved by the fraction: after(t) = before(t - frac)
            const cd bL = 0.5 * (xb + xb2) * ph, bR = cd (0, -0.5) * (xb - xb2) * ph;
            const double wgt = (k == 0 || k == kN / 2) ? 1.0 : 2.0;                // the bins above Nyquist mirror these
            const int bd = band[(size_t) k];
            const double paa = std::norm (aL) + std::norm (aR), pbb = std::norm (bL) + std::norm (bR), pab = (aL * std::conj (bL) + aR * std::conj (bR)).real();
            s.saa[bd] += wgt * paa; s.sbb[bd] += wgt * pbb; s.sab[bd] += wgt * pab; s.ka += wgt * kw[(size_t) k] * paa; s.kb += wgt * kw[(size_t) k] * pbb;
        }
        // silence is not compared: BEFORE under about -60 LUFS in this block
        const double ms = s.kb / (double) kN / winSum2 / 2.0;
        if (ms < 1.0e-6) return;
        const double decay = std::exp (-(double) kHop / (3.0 * sr));             // RECENT: the last 3 seconds or so
        for (int i = 0; i < kBands; ++i) { tot.saa[i] += s.saa[i]; tot.sbb[i] += s.sbb[i]; tot.sab[i] += s.sab[i];
                                           rec.saa[i] = rec.saa[i] * decay + s.saa[i]; rec.sbb[i] = rec.sbb[i] * decay + s.sbb[i]; rec.sab[i] = rec.sab[i] * decay + s.sab[i]; }
        tot.ka += s.ka; tot.kb += s.kb; tot.n += 1;
    }

    void publish()
    {
        if (tot.n < 1 || tot.ka <= 0) return;
        const double g = std::sqrt (tot.kb / tot.ka); gainNow.store (g); gainDb.store ((float) (20.0 * std::log10 (g)));
        auto res = [g] (const Sums& s, int i) { return std::max (0.0, g * g * s.saa[i] - 2.0 * g * s.sab[i] + s.sbb[i]); };
        double rt = 0, bt = 0, rr = 0, br = 0;
        for (int i = 0; i < kBands; ++i)
        {   const double r = res (tot, i); rt += r; bt += tot.sbb[i]; rr += res (rec, i); br += rec.sbb[i];
            bandDb[i].store (tot.sbb[i] > 0 ? (float) (10.0 * std::log10 (std::max (r, 1.0e-30) / tot.sbb[i])) : -200.0f);
            toneDb[i].store (tot.sbb[i] > 0 && tot.saa[i] > 0 ? (float) (10.0 * std::log10 (g * g * tot.saa[i] / tot.sbb[i])) : 0.0f); }
        diffDb.store (bt > 0 ? (float) (10.0 * std::log10 (std::max (rt, 1.0e-30) / bt)) : -200.0f);
        recentDb.store (br > 0 ? (float) (10.0 * std::log10 (std::max (rr, 1.0e-30) / br)) : -200.0f);
        seconds.store ((float) (tot.n * kHop / sr));
    }
};
}
