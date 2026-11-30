#pragma once
// TRANSPLANT: the sound engine, without any JUCE (so it can be tested on its own).
//
//  analysis : a track (the reference from a file, or your track while it plays) becomes 0.5 s "slices": the spectrum in
//             1/24-octave bins, loudness and pitch classes. From the slices: the sections (intro, build, drop, break,
//             outro), each section's typical spectrum (its loudest half), and the key.
//  match    : for each of your sections: the reference's spectrum, its low end moved into your key, minus yours = the
//             curve. SMOOTH blurs it and sets how many points describe it; you can move, add and remove points.
//  filter   : the curve becomes a long FIR (linear phase, or minimum phase = NATURAL), run as a partitioned convolution.
//             Each section has its own filter; switching between them crossfades with the input history intact.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <map>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

namespace tp
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kBins = 240;                     // 1/24 octave, 20 Hz .. 20.5 kHz
constexpr int kPerOct = 24;
constexpr double kSlice = 0.5;                 // seconds per slice
inline double binHz (double b) { return 20.0 * std::pow (2.0, (b + 0.5) / kPerOct); }
inline double hzBin (double f) { return kPerOct * std::log2 (std::max (1.0, f) / 20.0) - 0.5; }
using Spec = std::array<float, kBins>;
inline double toDb (double p) { return 10.0 * std::log10 (p + 1e-20); }

// ---------------------------------------------------------------- FFT (radix 2, in place)
template <typename T>
struct FFT
{
    int n = 0;
    std::vector<std::complex<T>> tw;
    void init (int size)
    {
        n = size; tw.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar ((T) 1, (T) (-2.0 * kPi * i / n));
    }
    void run (std::complex<T>* x, bool inverse) const
    {
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit;
            if (i < j) std::swap (x[i], x[j]);
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < half; ++j)
                {
                    auto w = tw[(size_t) (j * step)]; if (inverse) w = std::conj (w);
                    const auto v = x[i + j + half] * w;
                    x[i + j + half] = x[i + j] - v; x[i + j] += v;
                }
        }
        if (inverse) { const T s = (T) 1 / (T) n; for (int i = 0; i < n; ++i) x[i] *= s; }
    }
};

// ---------------------------------------------------------------- slices
struct Slice
{
    float t = 0;                       // song time of the slice's start, seconds
    float loud = -120;                 // loudness, dB (roughly K-weighted)
    Spec pow {};                       // power per bin (linear), of the mid (L+R)/2
    Spec side {};                      // power per bin of the side (L-R)/2
    std::array<float, 12> chroma {};   // pitch classes C..B (normalised): the key reading of 1.6 and earlier
    // the key (1.7): the bass notes played, and the notes of the chords and melody, on a 1/3-semitone grid (bin 3n = note n at A440)
    std::array<float, 36> bass36 {}, treb36 {};
};

class SliceMaker
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; N = fs > 70000.0 ? 16384 : 8192; hop = N / 4;
        fft.init (N); win.resize ((size_t) N); buf.assign ((size_t) N, 0.0f); ring.assign ((size_t) N, 0.0f); rpos = 0; fill = 0; sinceHop = 0; acc.clear();
        double ws = 0;
        for (int i = 0; i < N; ++i) { win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / N)); ws += win[(size_t) i]; }
        norm = 4.0 / (ws * ws);
        // which FFT bins feed each 1/24-octave bin (narrow low bins: interpolate between two FFT bins)
        lo.assign (kBins, 0); hi.assign (kBins, 0); centre.assign (kBins, 0.0);
        for (int b = 0; b < kBins; ++b)
        {
            const double f0 = 20.0 * std::pow (2.0, b / (double) kPerOct), f1 = 20.0 * std::pow (2.0, (b + 1) / (double) kPerOct);
            lo[(size_t) b] = (int) std::ceil (f0 * N / fs); hi[(size_t) b] = (int) std::ceil (f1 * N / fs);
            centre[(size_t) b] = binHz (b) * N / fs;
        }
        kw.resize ((size_t) N / 2 + 1); pc.assign ((size_t) N / 2 + 1, -1);
        for (int k = 0; k <= N / 2; ++k)
        {
            const double f = k * fs / N;
            // K-weighting, roughly: high shelf +4 dB above ~1.5 kHz, high-pass around 40 Hz
            const double shelf = 1.0 + 0.585 * (f * f) / (f * f + 1500.0 * 1500.0);
            const double hp = (f * f * f * f) / (f * f * f * f + std::pow (40.0, 4));
            kw[(size_t) k] = shelf * shelf * hp;
            if (f >= 50.0 && f <= 2000.0) pc[(size_t) k] = (((int) std::lround (12.0 * std::log2 (f / 261.6256))) % 12 + 12) % 12;
        }
        X.resize ((size_t) N); sbuf.assign ((size_t) N, 0.0f); sring.assign ((size_t) N, 0.0f);
        // the key: a long window (fine bass resolution), every ~85 ms
        NK = fs > 70000.0 ? 65536 : 32768; hopK = NK / 8;
        fftK.init (NK); XK.resize ((size_t) NK); winK.resize ((size_t) NK); kring.assign ((size_t) NK, 0.0f); kpos = kfill = ksince = 0;
        for (int i = 0; i < NK; ++i) winK[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / NK));
        kmax = (int) (3700.0 * NK / fs) + 3;
        hist.assign (9, std::vector<float> ((size_t) kmax, 0.0f)); histT.assign (9, -1.0); histN = 0;
        // bass candidates: MIDI 28 (E1) to 59.67 in thirds of a semitone, with their first four harmonics
        cand.clear();
        for (int j = 0; j < 96; ++j)
        {
            Cand cd; const double m = 28.0 + j / 3.0, f0 = 440.0 * std::pow (2.0, (m - 69.0) / 12.0);
            const double hw[4] = { 1.0, 0.7, 0.5, 0.35 };
            for (int h = 0; h < 4; ++h) { const double k = f0 * (h + 1) * NK / fs; cd.k[h] = (int) k; cd.fr[h] = (float) (k - (int) k); cd.w[h] = (float) hw[h]; }
            cd.bin = (84 + j) % 36; cand.push_back (cd);
        }
    }
    // mid (and side) samples; t0 = the song time of x[0]
    void push (const float* x, const float* sd, int n, double t0)
    {
        for (int i = 0; i < n; ++i)
        {
            ring[(size_t) rpos] = x[i]; sring[(size_t) rpos] = sd ? sd[i] : 0.0f; rpos = (rpos + 1) % N;
            kring[(size_t) kpos] = x[i]; kpos = (kpos + 1) % NK;
            if (kfill < NK) ++kfill;
            if (++ksince >= hopK && kfill == NK) { ksince = 0; keyFrame (t0 + (i + 1) / fs - 0.5 * NK / fs); }
            if (fill < N) ++fill;
            if (++sinceHop >= hop && fill == N)
            {
                sinceHop = 0;
                for (int k = 0; k < N; ++k) { buf[(size_t) k] = ring[(size_t) ((rpos + k) % N)]; sbuf[(size_t) k] = sring[(size_t) ((rpos + k) % N)]; }
                frame (t0 + (i + 1) / fs - 0.5 * N / fs);
            }
        }
    }
    std::vector<Slice> slices() const
    {
        std::vector<Slice> out;
        for (const auto& [idx, a] : acc)
        {
            if (a.n == 0) continue;
            Slice s; s.t = (float) (idx * kSlice); s.loud = (float) toDb (a.loud / a.n);
            for (int b = 0; b < kBins; ++b) { s.pow[(size_t) b] = (float) (a.pow[(size_t) b] / a.n); s.side[(size_t) b] = (float) (a.side[(size_t) b] / a.n); }
            if (auto it = keyAcc.find (idx); it != keyAcc.end())
                for (int k = 0; k < 36; ++k) { s.bass36[(size_t) k] = (float) it->second.bass[(size_t) k]; s.treb36[(size_t) k] = (float) it->second.treb[(size_t) k]; }
            double cs = 0; for (double c : a.chroma) cs += c;
            for (int c = 0; c < 12; ++c) s.chroma[(size_t) c] = (float) (cs > 0 ? a.chroma[(size_t) c] / cs : 0.0);
            out.push_back (s);
        }
        return out;
    }
    void clear() { acc.clear(); keyAcc.clear(); fill = 0; sinceHop = 0; rpos = 0; std::fill (ring.begin(), ring.end(), 0.0f); std::fill (sring.begin(), sring.end(), 0.0f); resetKey(); }
    void resetStream() { fill = 0; sinceHop = 0; rpos = 0; resetKey(); }   // a jump in the song: don't mix audio from before it into the next frame
    double seconds() const { return acc.empty() ? 0.0 : (double) acc.size() * kSlice; }

private:
    struct Acc { std::array<double, kBins> pow {}, side {}; std::array<double, 12> chroma {}; double loud = 0; int n = 0; };
    // ---- the key: frames of the long window; a median over 9 of them keeps notes and drops drum hits
    struct KeyAcc { std::array<double, 36> bass {}, treb {}; };
    struct Cand { int k[4]; float fr[4], w[4]; int bin; };
    void resetKey() { kfill = ksince = kpos = 0; histN = 0; for (auto& t : histT) t = -1.0; }
    void keyFrame (double tCentre)
    {
        for (int i = 0; i < NK; ++i) XK[(size_t) i] = { (double) kring[(size_t) ((kpos + i) % NK)] * winK[(size_t) i], 0.0 };
        fftK.run (XK.data(), false);
        auto& slot = hist[(size_t) (histN % 9)];
        for (int k = 0; k < kmax; ++k) slot[(size_t) k] = (float) std::abs (XK[(size_t) k]);
        histT[(size_t) (histN % 9)] = tCentre; ++histN;
        if (histN < 9) return;
        // the median frame, centred on the frame 4 back
        const double tMid = histT[(size_t) ((histN - 5) % 9)];
        if (tMid < 0) return;
        med.resize ((size_t) kmax);
        float v[9];
        for (int k = 0; k < kmax; ++k) { for (int j = 0; j < 9; ++j) v[j] = hist[(size_t) j][(size_t) k]; std::nth_element (v, v + 4, v + 9); med[(size_t) k] = v[4]; }
        auto& a = keyAcc[(int) std::floor (tMid / kSlice)];
        // the bass note: the candidate whose harmonics are strongest
        double best = 0, sum = 0; int bi = 0;
        for (size_t j = 0; j < cand.size(); ++j)
        {
            const auto& cd = cand[j]; double s = 0;
            for (int h = 0; h < 4; ++h) if (cd.k[h] + 1 < kmax && cd.k[h] * fs / NK < 800.0) s += cd.w[h] * (med[(size_t) cd.k[h]] * (1 - cd.fr[h]) + med[(size_t) cd.k[h] + 1] * cd.fr[h]);
            sum += s; if (s > best) { best = s; bi = (int) j; }
        }
        const double clar = best / (sum / (double) cand.size() + 1e-12);
        if (best > 0) a.bass[(size_t) cand[(size_t) bi].bin] += best * std::min (1.0, std::max (0.0, (clar - 1.0) / 2.0));
        // the chords and melody: spectral peaks 200 Hz - 3.5 kHz, each counted at its note and as a possible harmonic (2nd-4th)
        const int k0 = (int) (200.0 * NK / fs), k1 = std::min (kmax - 2, (int) (3500.0 * NK / fs));
        float mx = 0; for (int k = k0 - 2; k <= k1 + 1; ++k) mx = std::max (mx, med[(size_t) k]);
        if (mx <= 0) return;
        peaks.clear();
        for (int k = k0 - 1; k <= k1; ++k)
        {
            const float m0 = med[(size_t) k - 1], m1 = med[(size_t) k], m2 = med[(size_t) k + 1];
            if (m1 > m0 && m1 >= m2 && m1 > mx * 0.01f)
            {
                const double la = std::log (m0 + 1e-12), lb = std::log (m1 + 1e-12), lc = std::log (m2 + 1e-12);
                const double d = 0.5 * (la - lc) / (la - 2 * lb + lc - 1e-12);
                peaks.push_back ({ (k + d) * fs / NK, std::exp (lb - 0.25 * (la - lc) * d) });
            }
        }
        if (peaks.size() > 40) { std::partial_sort (peaks.begin(), peaks.begin() + 40, peaks.end(), [] (auto& p, auto& q) { return p.second > q.second; }); peaks.resize (40); }
        std::array<double, 36> fv {}; double fs_ = 0;
        const double hw[4] = { 1.0, 0.6, 0.36, 0.22 };
        for (auto& [f, amp] : peaks)
            for (int h = 0; h < 4; ++h)
            {
                const double pitch = 12.0 * std::log2 (f / (h + 1) / 440.0) + 69.0;
                double pos = std::fmod (pitch * 3.0, 36.0); if (pos < 0) pos += 36.0;
                const int k = (int) pos; const double r = pos - k;
                fv[(size_t) (k % 36)] += amp * hw[h] * (1 - r); fv[(size_t) ((k + 1) % 36)] += amp * hw[h] * r;
                fs_ += amp * hw[h];
            }
        if (fs_ > 0) for (int k = 0; k < 36; ++k) a.treb[(size_t) k] += fv[(size_t) k] / fs_ * std::sqrt (fs_);
    }
    int NK = 32768, hopK = 4096, kpos = 0, kfill = 0, ksince = 0, kmax = 0, histN = 0;
    FFT<double> fftK; std::vector<std::complex<double>> XK; std::vector<float> winK, kring, med;
    std::vector<std::vector<float>> hist; std::vector<double> histT; std::vector<Cand> cand;
    std::vector<std::pair<double, double>> peaks;
    std::map<int, KeyAcc> keyAcc;
    void frame (double tCentre)
    {
        if (tCentre < 0) return;
        // mid in the real part, side in the imaginary part: one FFT for both
        for (int i = 0; i < N; ++i) X[(size_t) i] = { (double) buf[(size_t) i] * win[(size_t) i], (double) sbuf[(size_t) i] * win[(size_t) i] };
        fft.run (X.data(), false);
        auto P = [&] (int k) { const auto a = X[(size_t) k], b = std::conj (X[(size_t) ((N - k) % N)]); return std::norm (0.5 * (a + b)) * norm; };
        auto PS = [&] (int k) { const auto a = X[(size_t) k], b = std::conj (X[(size_t) ((N - k) % N)]); return std::norm (0.5 * (a - b)) * norm; };
        auto& a = acc[(int) std::floor (tCentre / kSlice)];
        double loud = 0;
        for (int k = 1; k <= N / 2; ++k)
        {
            const double p = P (k);
            loud += p * kw[(size_t) k];
            if (pc[(size_t) k] >= 0) a.chroma[(size_t) pc[(size_t) k]] += std::sqrt (p);
        }
        for (int b = 0; b < kBins; ++b)
        {
            const int k0 = lo[(size_t) b], k1 = std::min (hi[(size_t) b], N / 2);
            double v, vs;
            if (k1 > k0) { v = vs = 0; for (int k = k0; k < k1; ++k) { v += P (k); vs += PS (k); } v /= (k1 - k0); vs /= (k1 - k0); }
            else { const double c = centre[(size_t) b]; const int k = (int) c; const double fr = c - k, k2 = std::min (k + 1, N / 2);
                   v = P (k) * (1 - fr) + P ((int) k2) * fr; vs = PS (k) * (1 - fr) + PS ((int) k2) * fr; }
            a.pow[(size_t) b] += v; a.side[(size_t) b] += vs;
        }
        a.loud += loud; ++a.n;
    }
    double fs = 48000, norm = 1; int N = 8192, hop = 2048, fill = 0, sinceHop = 0, rpos = 0;
    FFT<double> fft; std::vector<std::complex<double>> X;
    std::vector<float> win, buf, ring, sbuf, sring; std::vector<int> lo, hi, pc; std::vector<double> centre, kw;
    std::map<int, Acc> acc;
};

// ---------------------------------------------------------------- key
struct Key { int tonic = -1; bool minor = true; float confidence = 0; };   // tonic: 0 = C
// spelled as on the Camelot wheel (Mixed In Key, DJ software): Db, Eb, Ab, Bb; F# stays F#
inline const char* noteName (int pc) { static const char* n[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; return pc >= 0 ? n[pc % 12] : "?"; }
inline std::string keyName (const Key& k) { return k.tonic < 0 ? std::string ("?") : std::string (noteName (k.tonic)) + (k.minor ? " MIN" : " MAJ"); }

inline Key findKey (const std::vector<Slice>& s)
{
    std::array<double, 12> c {};
    float maxL = -200; for (const auto& x : s) maxL = std::max (maxL, x.loud);
    for (const auto& x : s)
        if (x.loud > maxL - 25)
            for (int i = 0; i < 12; ++i) c[(size_t) i] += x.chroma[(size_t) i] * std::pow (10.0, (x.loud - maxL) / 20.0);
    static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto corr = [&] (const double* prof, int t)
    {
        double ma = 0, mb = 0; for (int i = 0; i < 12; ++i) { ma += c[(size_t) ((i + t) % 12)]; mb += prof[i]; } ma /= 12; mb /= 12;
        double sab = 0, saa = 0, sbb = 0;
        for (int i = 0; i < 12; ++i) { const double a = c[(size_t) ((i + t) % 12)] - ma, b = prof[i] - mb; sab += a * b; saa += a * a; sbb += b * b; }
        return sab / std::sqrt (saa * sbb + 1e-20);
    };
    Key k; double best = -2, second = -2;
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < 2; ++m)
        {
            const double r = corr (m ? mnr : maj, t);
            if (r > best) { second = best; best = r; k.tonic = t; k.minor = m == 1; }
            else if (r > second) second = r;
        }
    k.confidence = (float) std::clamp (0.5 + (best - second) * 4.0, 0.0, 1.0) * (float) std::clamp (best, 0.0, 1.0);
    return k;
}
// ---- the key from the bass and the chords (1.7): the scale from both, the tonic mostly from the bass
inline int camelotNumber (const Key& k) { if (k.tonic < 0) return 0; const int t = k.minor ? k.tonic : (k.tonic + 9) % 12; return (7 * t + 4) % 12 + 1; }
inline std::string camelot (const Key& k) { return k.tonic < 0 ? std::string() : std::to_string (camelotNumber (k)) + (k.minor ? "A" : "B"); }
inline double keyCorr (const std::array<double, 12>& a, const double* p, int t)
{
    double ma = 0, mb = 0; for (int i = 0; i < 12; ++i) { ma += a[(size_t) i]; mb += p[i]; } ma /= 12; mb /= 12;
    double ab = 0, aa = 0, bb_ = 0;
    for (int i = 0; i < 12; ++i) { const double x = a[(size_t) ((i + t) % 12)] - ma, y = p[i] - mb; ab += x * y; aa += x * x; bb_ += y * y; }
    return ab / std::sqrt (aa * bb_ + 1e-30);
}
struct KeyScores { std::array<double, 24> s {}; double cents = 0; std::array<double, 12> tb {}, bb {}; };   // 0-11 major C..B, 12-23 minor
// wb: how much the bass counts (2 when there's a real bass line; less in parts without one)
inline KeyScores scoreKeys (const std::array<double, 36>& bass36, const std::array<double, 36>& treb36, double wb = 2.0)
{
    KeyScores r;
    // tuning: where within the semitone the chords' energy sits
    double re = 0, im = 0;
    for (int k = 0; k < 36; ++k) { const double a = 2.0 * kPi * (k % 3) / 3.0; re += treb36[(size_t) k] * std::cos (a); im += treb36[(size_t) k] * std::sin (a); }
    r.cents = std::atan2 (im, re) / (2.0 * kPi) * 100.0;
    auto fold = [&] (const std::array<double, 36>& c)
    {
        std::array<double, 36> t {}; const double sh = -r.cents / 100.0 * 3.0;
        for (int k = 0; k < 36; ++k)
        {
            double src = std::fmod (k - sh, 36.0); if (src < 0) src += 36.0;
            const int i0 = (int) src; const double fr = src - i0;
            t[(size_t) k] = c[(size_t) (i0 % 36)] * (1 - fr) + c[(size_t) ((i0 + 1) % 36)] * fr;
        }
        std::array<double, 12> o {};
        for (int n = 0; n < 12; ++n) o[(size_t) n] = t[(size_t) ((3 * n + 35) % 36)] + t[(size_t) (3 * n)] + t[(size_t) (3 * n + 1)];
        return o;
    };
    const auto tb = fold (treb36), bb = fold (bass36);
    r.tb = tb; r.bb = bb;
    // the scale (chords and melody), and the roots a bass line plays in a key (the tonic most)
    static const double scMaj[12] = { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 }, scMin[12] = { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 };
    static const double bMaj[12] = { 1.0, 0, 0.35, 0, 0.3, 0.7, 0, 0.7, 0, 0.6, 0, 0.1 }, bMin[12] = { 1.0, 0, 0.15, 0.6, 0, 0.6, 0, 0.5, 0.7, 0, 0.6, 0.05 };
    for (int t = 0; t < 12; ++t)
    {
        r.s[(size_t) t] = keyCorr (tb, scMaj, t) + wb * keyCorr (bb, bMaj, t);
        r.s[(size_t) (12 + t)] = keyCorr (tb, scMin, t) + wb * keyCorr (bb, bMin, t) + 0.1;   // EDM leans minor
    }
    return r;
}
// prefer (a section): the song's key gets 'bonus', so a section keeps it unless it clearly moves to another key
inline Key keyFromFeatures (const std::array<double, 36>& bass36, const std::array<double, 36>& treb36, const Key* prefer = nullptr, double bonus = 0, double wb = 2.0)
{
    double tot = 0; for (int k = 0; k < 36; ++k) tot += bass36[(size_t) k] + treb36[(size_t) k];
    Key key; if (tot <= 0) return key;
    auto r = scoreKeys (bass36, treb36, wb);
    if (prefer != nullptr && prefer->tonic >= 0)
        for (int i = 0; i < 24; ++i) { Key k; k.tonic = i % 12; k.minor = i >= 12; if (camelotNumber (k) == camelotNumber (*prefer)) r.s[(size_t) i] += bonus; }
    int bi = 0; for (int i = 1; i < 24; ++i) if (r.s[(size_t) i] > r.s[(size_t) bi]) bi = i;
    key.tonic = bi % 12; key.minor = bi >= 12;
    // minor or its relative major (the same notes, so the same Camelot number and the same shift): the EDM profiles
    // (Faraldo et al.) of the chords, and which of the two tonics the bass plays more
    {
        static const double eMaj[12] = { 1., 0.2875, 0.5020, 0.4048, 0.6050, 0.5614, 0.3205, 0.7966, 0.3159, 0.4506, 0.4202, 0.3889 };
        static const double eMin[12] = { 1., 0.3096, 0.4415, 0.5827, 0.3262, 0.4948, 0.2889, 0.7804, 0.4328, 0.2903, 0.5331, 0.3217 };
        static const double bMaj[12] = { 1.0, 0, 0.35, 0, 0.3, 0.7, 0, 0.7, 0, 0.6, 0, 0.1 }, bMin[12] = { 1.0, 0, 0.15, 0.6, 0, 0.6, 0, 0.5, 0.7, 0, 0.6, 0.05 };
        const int tm = key.minor ? key.tonic : (key.tonic + 9) % 12, tM = (tm + 3) % 12;
        double bs = 0; for (double v : r.bb) bs += v;
        const double d = keyCorr (r.tb, eMin, tm) - keyCorr (r.tb, eMaj, tM) + 0.5 * (keyCorr (r.bb, bMin, tm) - keyCorr (r.bb, bMaj, tM))
                       + 2.0 * (r.bb[(size_t) tm] - r.bb[(size_t) tM]) / (bs + 1e-30) + 0.2;
        key.minor = d > 0; key.tonic = key.minor ? tm : tM;
    }
    // how sure: the lead over the best key with another Camelot number (that would change the shift)
    double other = -1e9;
    for (int i = 0; i < 24; ++i) { Key k; k.tonic = i % 12; k.minor = i >= 12; if (camelotNumber (k) != camelotNumber (key)) other = std::max (other, r.s[(size_t) i]); }
    key.confidence = (float) std::clamp ((r.s[(size_t) bi] - other) / 0.3, 0.0, 1.0);
    return key;
}
inline bool hasKeyFeatures (const std::vector<Slice>& s) { for (const auto& x : s) for (float v : x.treb36) if (v > 0) return true; return false; }
// the key of the slices in [t0, t1): the 1.7 reading when the slices have it, else the old one
inline Key keyOfSlices (const std::vector<Slice>& s, double t0, double t1, const Key* prefer = nullptr, double bonus = 0)
{
    if (! hasKeyFeatures (s))
    {
        std::vector<Slice> in; for (const auto& x : s) if (x.t >= t0 - 1e-6 && x.t < t1 - 1e-6) in.push_back (x);
        return in.size() >= 8 ? findKey (in) : Key();
    }
    std::array<double, 36> b {}, tr {}; int n = 0; double bs = 0;
    for (const auto& x : s) if (x.t >= t0 - 1e-6 && x.t < t1 - 1e-6) { ++n; for (int k = 0; k < 36; ++k) { b[(size_t) k] += x.bass36[(size_t) k]; tr[(size_t) k] += x.treb36[(size_t) k]; bs += x.bass36[(size_t) k]; } }
    if (n < 8) return Key();
    double wb = 2.0;
    if (prefer != nullptr)
    {
        // a part of the song: its bass counts as much as there is of it (an intro or break held on a pad has no bass line to go by)
        std::vector<double> per; per.reserve (s.size());
        for (const auto& x : s) { double v = 0; for (float q : x.bass36) v += q; per.push_back (v); }
        std::nth_element (per.begin(), per.begin() + (long) (per.size() * 3 / 4), per.end());
        const double ratio = bs / n / (per[per.size() * 3 / 4] + 1e-30);
        wb = 2.0 * std::min (1.0, ratio * ratio);
    }
    return keyFromFeatures (b, tr, prefer, bonus, wb);
}
// semitones to move the reference's low end into your key (the shorter way round); major keys count as their relative minor
inline int keyShift (const Key& mine, const Key& ref)
{
    if (mine.tonic < 0 || ref.tonic < 0) return 0;
    const int a = mine.minor ? mine.tonic : (mine.tonic + 9) % 12, b = ref.minor ? ref.tonic : (ref.tonic + 9) % 12;
    int d = ((a - b) % 12 + 12) % 12; if (d > 6) d -= 12;
    return d;
}

// ---------------------------------------------------------------- sections
enum SectionType { kIntro = 0, kBuild, kDrop, kBreak, kOutro, kFull };
inline const char* typeName (int t) { static const char* n[] = { "INTRO", "BUILD", "DROP", "BREAK", "OUTRO", "FULL" }; return n[std::clamp (t, 0, 5)]; }
struct Section
{
    int type = kFull, index = 1;      // e.g. DROP 2 (sections of one kind in a row share the number: a drop split in two is still DROP 2)
    int part = 0;                     // 0, then 1, 2... for the next sections of the same kind in a row ("DROP 2 B")
    bool numbered = false;            // more than one of its kind: show the number
    double t0 = 0, t1 = 0;
    Spec pow {};                      // typical spectrum (its loudest half), linear power
    Spec side {};                     // the same for the side
    Key key;                          // this section's own key
    float loud = -120;                // loudness of its loudest half, dB (for level matching)
    std::string id, label;            // id: stays the same when the section is renamed or moved; label: a name the user gave it
    std::string autoName() const
    {
        if (type == kFull) return "WHOLE TRACK";
        return std::string (typeName (type)) + (numbered ? " " + std::to_string (index) : std::string()) + (part > 0 ? " " + std::string (1, (char) ('A' + part)) : std::string());
    }
    std::string name() const { return label.empty() ? autoName() : label; }
};

// the loudest half of the slices in [t0, t1), averaged
// a section's loudness the way integrated LUFS counts it: everything more than 10 dB under its average is left out
inline float typicalLoudness (const std::vector<Slice>& s, double t0, double t1)
{
    std::vector<double> p;
    for (const auto& x : s) if (x.t >= t0 - 1e-6 && x.t < t1 - 1e-6) p.push_back (std::pow (10.0, x.loud / 10.0));
    if (p.empty()) return -120.0f;
    const double all = std::accumulate (p.begin(), p.end(), 0.0) / p.size(), gate = all * 0.1;
    double a = 0; int n = 0; for (double v : p) if (v >= gate) { a += v; ++n; }
    return (float) toDb (n ? a / n : all);
}
inline Spec typicalSpectrum (const std::vector<Slice>& s, double t0, double t1, bool side = false)
{
    std::vector<const Slice*> in;
    for (const auto& x : s) if (x.t >= t0 - 1e-6 && x.t < t1 - 1e-6) in.push_back (&x);
    Spec out {}; if (in.empty()) return out;
    std::sort (in.begin(), in.end(), [] (auto* a, auto* b) { return a->loud > b->loud; });
    const size_t n = std::max<size_t> (1, (in.size() + 1) / 2);
    for (size_t i = 0; i < n; ++i) for (int b = 0; b < kBins; ++b) out[(size_t) b] += (side ? in[i]->side : in[i]->pow)[(size_t) b] / (float) n;
    return out;
}
// the key of the slices in [t0, t1)
inline Key keyBetween (const std::vector<Slice>& s, double t0, double t1) { return keyOfSlices (s, t0, t1); }
constexpr double kSectionKeyBonus = 0.5;   // how much more a section needs to read as another key than the song's


struct TrackInfo
{
    std::vector<Slice> slices;
    std::vector<Section> sections;
    Section whole;                     // the whole track
    Key key;
    double length = 0;
    bool hasSide = true;               // false: analysed by 1.5 or earlier (no side spectrum kept)
    bool keyOld = false;               // the key was read the 1.6 way (no bass and chord features kept): less reliable
    bool keySet = false;               // the key was set by you, not detected
    double barLen = 0, barPhase = 0;   // the bar grid (seconds): a bar starts at barPhase + k * barLen. 0: unknown
    float bpm = 0;
    bool valid() const { return ! slices.empty(); }
};

// spectra, side, loudness and key of a section, from the slices
inline void fillSection (const std::vector<Slice>& s, Section& sec, const Key* songKey = nullptr)
{
    const double t1 = sec.type == kFull ? 1e9 : sec.t1;
    sec.pow = typicalSpectrum (s, sec.t0, t1); sec.side = typicalSpectrum (s, sec.t0, t1, true);
    sec.loud = typicalLoudness (s, sec.t0, t1); sec.key = keyOfSlices (s, sec.t0, t1, songKey, kSectionKeyBonus);
}

// DROP 1, BREAK, DROP 2, DROP 2 B...: a kind's number goes up each time it comes back after another kind
inline void numberSections (std::vector<Section>& out)
{
    int counts[6] = {}; int prevType = -1;
    for (auto& sec : out)
    {
        if (sec.type != prevType) { sec.index = ++counts[sec.type]; sec.part = 0; }
        else { sec.index = counts[sec.type]; sec.part = (&sec - &out.front()) > 0 ? (&sec - 1)->part + 1 : 0; }
        prevType = sec.type;
    }
    for (auto& sec : out) sec.numbered = counts[sec.type] > 1;
}

inline void analyseTrack (TrackInfo& tr)
{
    auto& s = tr.slices;
    std::sort (s.begin(), s.end(), [] (const Slice& a, const Slice& b) { return a.t < b.t; });
    tr.sections.clear();
    tr.length = s.empty() ? 0.0 : s.back().t + kSlice;
    tr.whole = Section(); tr.whole.type = kFull; tr.whole.t0 = 0; tr.whole.t1 = tr.length; tr.whole.id = "WHOLE TRACK";
    tr.key = keyOfSlices (s, -1.0, 1e9); tr.keyOld = ! hasKeyFeatures (s);
    fillSection (s, tr.whole); tr.whole.key = tr.key;
    if (s.size() < 8) { tr.sections.push_back (tr.whole); return; }
    // loudness on the slice grid (gaps: nearest heard slice), smoothed over 4 s
    const int G = (int) std::ceil (tr.length / kSlice);
    std::vector<double> L ((size_t) G, -200.0);
    for (const auto& x : s) { const int i = (int) std::lround (x.t / kSlice); if (i >= 0 && i < G) L[(size_t) i] = x.loud; }
    for (int i = 0, last = -1; i < G; ++i) { if (L[(size_t) i] > -199) last = i; else if (last >= 0) L[(size_t) i] = L[(size_t) last]; }
    for (int i = G - 1, next = -1; i >= 0; --i) { if (L[(size_t) i] > -199) next = i; else if (next >= 0) L[(size_t) i] = L[(size_t) next]; }
    std::vector<double> Ls ((size_t) G);
    for (int i = 0; i < G; ++i)
    {
        double a = 0; int n = 0;
        for (int j = std::max (0, i - 4); j <= std::min (G - 1, i + 3); ++j) { a += std::pow (10.0, L[(size_t) j] / 10.0); ++n; }
        Ls[(size_t) i] = toDb (a / n);
    }
    std::vector<double> sorted;
    const double mx = *std::max_element (Ls.begin(), Ls.end());
    for (double v : Ls) if (v > mx - 45) sorted.push_back (v);
    std::sort (sorted.begin(), sorted.end());
    auto pct = [&] (double p) { return sorted[(size_t) std::clamp ((int) (p * (sorted.size() - 1)), 0, (int) sorted.size() - 1)]; };
    const double hiL = pct (0.9), loL = pct (0.15);
    if (hiL - loL < 3.0) { tr.sections.push_back (tr.whole); tr.sections.back().type = kFull; return; }
    const double thr = loL + 0.62 * (hiL - loL);
    std::vector<int> high ((size_t) G);
    for (int i = 0; i < G; ++i) high[(size_t) i] = Ls[(size_t) i] > thr ? 1 : 0;
    // majority over 9 slices, then no run shorter than 8 s
    { auto h = high; for (int i = 0; i < G; ++i) { int c = 0, n = 0; for (int j = std::max (0, i - 4); j <= std::min (G - 1, i + 4); ++j) { c += h[(size_t) j]; ++n; } high[(size_t) i] = 2 * c > n ? 1 : 0; } }
    struct Run { int a, b, h; };
    auto runs = [&]
    {
        std::vector<Run> r;
        for (int i = 0; i < G; ++i) { if (r.empty() || r.back().h != high[(size_t) i]) r.push_back ({ i, i + 1, high[(size_t) i] }); else r.back().b = i + 1; }
        return r;
    };
    for (int pass = 0; pass < 8; ++pass)
    {
        auto r = runs(); bool changed = false;
        for (size_t k = 0; k < r.size(); ++k)
            if (r[k].b - r[k].a < 16 && r.size() > 1)
            {
                for (int i = r[k].a; i < r[k].b; ++i) high[(size_t) i] = 1 - r[k].h;
                changed = true; break;
            }
        if (! changed) break;
    }
    auto r = runs();
    std::vector<Section> out;
    for (size_t k = 0; k < r.size(); ++k)
    {
        Section sec; sec.t0 = r[k].a * kSlice; sec.t1 = r[k].b * kSlice;
        if (r[k].h) sec.type = kDrop;
        else sec.type = k == 0 && r.size() > 1 ? kIntro : (k == r.size() - 1 && r.size() > 1 ? kOutro : kBreak);
        // a quiet part right before a drop: its rising end is the build
        if (! r[k].h && k + 1 < r.size())
        {
            int i = r[k].b - 1, start = i;
            while (i > r[k].a && Ls[(size_t) i - 1] <= Ls[(size_t) i] + 0.3) { --i; start = i; }
            const double rise = Ls[(size_t) r[k].b - 1] - Ls[(size_t) start];
            if ((r[k].b - start) * kSlice >= 6.0 && rise >= 3.0)
            {
                if ((start - r[k].a) * kSlice >= 8.0)
                {
                    Section before = sec; before.t1 = start * kSlice; out.push_back (before);
                    sec.t0 = start * kSlice;
                }
                sec.type = kBuild;
            }
        }
        out.push_back (sec);
    }
    for (auto& sec : out) fillSection (s, sec, &tr.key);
    numberSections (out);
    for (auto& sec : out) sec.id = sec.autoName();     // automatic sections are known by their names (as in 1.4 and earlier)
    tr.sections = out;
}

// sections the user laid out: boundaries, names and kinds of their own; spectra and loudness from the slices
struct LayoutSec { std::string id, label; int type = kDrop; double t0 = 0, t1 = 0; };
inline void applyLayout (TrackInfo& tr, const std::vector<LayoutSec>& lay)
{
    if (lay.empty() || ! tr.valid()) return;
    std::vector<Section> out;
    for (auto& l : lay)
    {
        Section sec; sec.type = std::clamp (l.type, (int) kIntro, (int) kOutro); sec.t0 = l.t0; sec.t1 = l.t1; sec.id = l.id; sec.label = l.label;
        fillSection (tr.slices, sec, &tr.key);
        out.push_back (sec);
    }
    std::sort (out.begin(), out.end(), [] (const Section& a, const Section& b) { return a.t0 < b.t0; });
    out.front().t0 = 0; out.back().t1 = tr.length;
    numberSections (out);
    tr.sections = out;
}

// ---------------------------------------------------------------- the bar grid (for snapping section edges)
// how strongly each moment starts a new low-end hit (kicks, mostly): the rise of the energy under 150 Hz, every 'hop' samples
struct OnsetEnv
{
    // kicks (under 150 Hz) and snares and hats (over 3 kHz) together, so a half-time kick doesn't halve the tempo
    void prepare (double fs)
    {
        hop = std::max (64, (int) std::lround (fs * 0.0116)); hopSec = hop / fs;
        a = 1.0 - std::exp (-2.0 * 3.141592653589793 * 150.0 / fs); ah = 1.0 - std::exp (-2.0 * 3.141592653589793 * 3000.0 / fs);
        env.clear(); y1 = y2 = h1 = acc = acch = 0; cnt = 0; last = lasth = 0;
    }
    void push (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            y1 += a * (x[i] - y1); y2 += a * (y1 - y2);
            h1 += ah * (x[i] - h1); const double hp = x[i] - h1;
            acc += y2 * y2; acch += hp * hp;
            if (++cnt == hop)
            {
                const double e = 10.0 * std::log10 (acc / hop + 1e-12), eh = 10.0 * std::log10 (acch / hop + 1e-12);
                env.push_back ((float) (std::max (0.0, e - last) + std::max (0.0, eh - lasth))); last = e; lasth = eh; acc = acch = 0; cnt = 0;
            }
        }
    }
    std::vector<float> env; double hopSec = 0;
private:
    int hop = 512, cnt = 0; double a = 0, ah = 0, y1 = 0, y2 = 0, h1 = 0, acc = 0, acch = 0, last = 0, lasth = 0;
};

// the tempo (85 - 185 BPM, favouring the faster of two that fit) and where bars start, assuming 4/4
// and that the first drop starts on a bar
inline void estimateBars (TrackInfo& tr, const std::vector<float>& env, double hopSec)
{
    tr.barLen = tr.barPhase = 0; tr.bpm = 0;
    const int N = (int) env.size();
    if (N < 400 || hopSec <= 0) return;
    std::vector<double> e (env.begin(), env.end());
    double mean = 0; for (double x : e) mean += x; mean /= N;
    for (auto& x : e) x -= mean;
    auto score = [&] (double lag)    // autocorrelation at a fractional lag, over a few multiples (bars line up too)
    {
        double s = 0;
        for (int m = 1; m <= 4; ++m)
        {
            const double L = lag * m; const int li = (int) L; const double fr = L - li;
            if (li + 1 >= N) break;
            double a = 0;
            for (int i = 0; i + li + 1 < N; ++i) a += e[(size_t) i] * (e[(size_t) (i + li)] * (1 - fr) + e[(size_t) (i + li + 1)] * fr);
            s += a / (m == 1 ? 1.0 : 2.0);
        }
        return s;
    };
    double best = -1e30, bestLag = 0;
    for (double bpm = 85; bpm <= 185; bpm += 0.25)
    {
        const double lag = 60.0 / bpm / hopSec, sc = score (lag);
        if (sc > best) { best = sc; bestLag = lag; }
    }
    double bpm = 60.0 / (bestLag * hopSec);
    if (bpm * 2 <= 185 && score (bestLag / 2) > 0.7 * best) { bpm *= 2; bestLag /= 2; }
    // round to a tidy tempo when it's close (most electronic music is in whole BPM)
    if (std::abs (bpm - std::round (bpm)) < 0.3) { bpm = std::round (bpm); bestLag = 60.0 / bpm / hopSec; }
    // beat phase: where the hits line up best
    double bestP = 0, bestS = -1e30;
    for (double ph = 0; ph < bestLag; ph += 0.25)
    {
        double s = 0;
        for (double t = ph; t < N - 1; t += bestLag) { const int i = (int) t; const double fr = t - i; s += e[(size_t) i] * (1 - fr) + e[(size_t) (i + 1)] * fr; }
        if (s > bestS) { bestS = s; bestP = ph; }
    }
    const double beat = bestLag * hopSec, bar = 4 * beat;
    double phase = bestP * hopSec;
    // which of the four beats starts the bar: the one nearest the first drop's start (or the loudest section's)
    const Section* anchor = nullptr;
    for (auto& s : tr.sections) if (s.type == kDrop) { anchor = &s; break; }
    if (anchor == nullptr) for (auto& s : tr.sections) if (anchor == nullptr || s.loud > anchor->loud) anchor = &s;
    if (anchor != nullptr && anchor->t0 > 0)
    {
        const double k = std::round ((anchor->t0 - phase) / beat);
        phase = phase + k * beat;
    }
    tr.bpm = (float) bpm; tr.barLen = bar; tr.barPhase = std::fmod (std::fmod (phase, bar) + bar, bar);
}
// a time moved to the nearest bar line (or to the analysis grid of half a second when the bars are unknown or snapping is off)
inline double snapTime (const TrackInfo& tr, double t, bool bars)
{
    if (bars && tr.barLen > 0) return tr.barPhase + std::round ((t - tr.barPhase) / tr.barLen) * tr.barLen;
    return std::round (t / kSlice) * kSlice;
}

// ---------------------------------------------------------------- the match curve
struct Node { float bin = 0, db = 0; bool user = false; };

// the reference's low end moved by 'semis' (1 semitone = 2 bins), fading back to unshifted over half an octave above zoneHz
inline Spec shiftLowEnd (const Spec& refDb, int semis, double zoneHz)
{
    if (semis == 0) return refDb;
    Spec out = refDb; const double zb = hzBin (zoneHz);
    for (int b = 0; b < kBins; ++b)
    {
        const double w = std::clamp ((zb + 12.0 - b) / 12.0, 0.0, 1.0);
        if (w <= 0) continue;
        const double src = std::clamp (b - 2.0 * semis, 0.0, kBins - 1.0);
        const int i = (int) src; const double fr = src - i;
        const double v = refDb[(size_t) i] * (1 - fr) + refDb[(size_t) std::min (i + 1, kBins - 1)] * fr;
        out[(size_t) b] = (float) (w * v + (1 - w) * refDb[(size_t) b]);
    }
    return out;
}
inline Spec toDbSpec (const Spec& p) { Spec o; for (int b = 0; b < kBins; ++b) o[(size_t) b] = (float) toDb (p[(size_t) b]); return o; }

// above 'fromBin': single narrow peaks and notches (one song's notes and resonances, not its tonal balance) are pulled
// toward the local average: peaks to at most +3 dB over it, notches to at most -6 dB under it. Broad shapes stay exact.
inline Spec tame (const Spec& db, double fromBin)
{
    Spec env {}, out = db; const double sg = 4.0; const int R = 12;
    for (int b = 0; b < kBins; ++b)
    {
        double a = 0, w = 0;
        for (int k = -R; k <= R; ++k) { const int j = std::clamp (b + k, 0, kBins - 1); const double g = std::exp (-0.5 * k * k / (sg * sg)); a += g * db[(size_t) j]; w += g; }
        env[(size_t) b] = (float) (a / w);
    }
    for (int b = 0; b < kBins; ++b)
    {
        const double w = std::clamp ((b - fromBin) / 12.0, 0.0, 1.0);
        const double t = std::clamp ((double) db[(size_t) b], env[(size_t) b] - 6.0, env[(size_t) b] + 3.0);
        out[(size_t) b] = (float) (w * t + (1 - w) * db[(size_t) b]);
    }
    return out;
}

inline double tiltDb (int b) { return (b - hzBin (1000.0)) * 4.5 / kPerOct; }
// reference minus yours, level-matched over the middle of the spectrum; bins where either is (near) silent count less
inline double midOffset (const Spec& yoursDb, const Spec& refDb)
{
    double m = 0; int n = 0;
    for (int b = 0; b < kBins; ++b) { const double f = binHz (b); if (f > 100 && f < 6000) { m += refDb[(size_t) b] - yoursDb[(size_t) b]; ++n; } }
    return m / std::max (1, n);
}
inline Spec difference (const Spec& yoursDb, const Spec& refDb, const double* offset = nullptr)
{
    Spec d {}; const float ym = *std::max_element (yoursDb.begin(), yoursDb.end()), rm = *std::max_element (refDb.begin(), refDb.end());
    double ytMax = -300; for (int b = 0; b < kBins; ++b) ytMax = std::max (ytMax, yoursDb[(size_t) b] + tiltDb (b));
    const double m = offset ? *offset : midOffset (yoursDb, refDb);
    for (int b = 0; b < kBins; ++b)
    {
        const double q = std::min (yoursDb[(size_t) b] - (ym - 75.0), refDb[(size_t) b] - (rm - 75.0));   // how far above "silent"
        const double w = std::clamp (q / 15.0, 0.0, 1.0);
        double v = w * (refDb[(size_t) b] - yoursDb[(size_t) b] - m);
        // no big boosts where your track has (almost) nothing: there's nothing there to bring up.
        // ("nothing" on a +4.5 dB/octave tilt, so a normal mix reads level from lows to highs)
        if (v > 0) v *= std::clamp ((yoursDb[(size_t) b] + tiltDb (b) - (ytMax - 42.0)) / 12.0, 0.0, 1.0);
        d[(size_t) b] = (float) v;
    }
    return d;
}

// SMOOTH 0..1: 0 = every 1/24 octave, 1 = about an octave wide
inline double smoothSigmaBins (double smooth) { return 0.35 * std::pow (40.0, std::clamp (smooth, 0.0, 1.0)); }
inline double smoothOctaves (double smooth) { return std::max (1.0 / kPerOct, 2.355 * smoothSigmaBins (smooth) / kPerOct); }
inline Spec smoothCurve (const Spec& d, double smooth)
{
    const double sg = smoothSigmaBins (smooth);
    if (sg < 0.4) return d;
    Spec o {}; const int R = (int) std::ceil (sg * 3);
    for (int b = 0; b < kBins; ++b)
    {
        double a = 0, w = 0;
        for (int k = -R; k <= R; ++k) { const int j = std::clamp (b + k, 0, kBins - 1); const double g = std::exp (-0.5 * k * k / (sg * sg)); a += g * d[(size_t) j]; w += g; }
        o[(size_t) b] = (float) (a / w);
    }
    return o;
}

// the fewest points that describe the curve within a tolerance (smoother = coarser = fewer points)
inline std::vector<Node> extractNodes (const Spec& c, double smooth)
{
    const double tol = 0.25 + 1.6 * std::clamp (smooth, 0.0, 1.0);
    std::vector<int> keep { 0, kBins - 1 };
    std::vector<std::pair<int, int>> stack { { 0, kBins - 1 } };
    while (! stack.empty())
    {
        auto [a, b] = stack.back(); stack.pop_back();
        double worst = 0; int wi = -1;
        for (int i = a + 1; i < b; ++i)
        {
            const double y = c[(size_t) a] + (c[(size_t) b] - c[(size_t) a]) * (i - a) / (double) (b - a);
            const double e = std::abs (c[(size_t) i] - y);
            if (e > worst) { worst = e; wi = i; }
        }
        if (wi > 0 && worst > tol) { keep.push_back (wi); stack.push_back ({ a, wi }); stack.push_back ({ wi, b }); }
    }
    std::sort (keep.begin(), keep.end());
    std::vector<Node> out;
    for (int i : keep) out.push_back ({ (float) i, c[(size_t) i], false });
    return out;
}

// a smooth curve through the points (monotone cubic: no overshoot between points); flat beyond the ends
inline Spec curveThrough (std::vector<Node> n)
{
    Spec o {};
    std::sort (n.begin(), n.end(), [] (const Node& a, const Node& b) { return a.bin < b.bin; });
    if (n.empty()) return o;
    if (n.size() == 1) { o.fill (n[0].db); return o; }
    const size_t m = n.size();
    std::vector<double> dl (m - 1), sl (m);
    for (size_t i = 0; i + 1 < m; ++i) dl[i] = (n[i + 1].db - n[i].db) / std::max (1e-3, (double) (n[i + 1].bin - n[i].bin));
    sl[0] = dl[0]; sl[m - 1] = dl[m - 2];
    for (size_t i = 1; i + 1 < m; ++i) sl[i] = dl[i - 1] * dl[i] <= 0 ? 0.0 : 2.0 / (1.0 / dl[i - 1] + 1.0 / dl[i]);
    size_t j = 0;
    for (int b = 0; b < kBins; ++b)
    {
        const double x = b;
        if (x <= n[0].bin) { o[(size_t) b] = n[0].db; continue; }
        if (x >= n[m - 1].bin) { o[(size_t) b] = n[m - 1].db; continue; }
        while (j + 1 < m && n[j + 1].bin < x) ++j;
        const double h = std::max (1e-3, (double) (n[j + 1].bin - n[j].bin)), t = (x - n[j].bin) / h;
        const double h00 = 2 * t * t * t - 3 * t * t + 1, h10 = t * t * t - 2 * t * t + t, h01 = -2 * t * t * t + 3 * t * t, h11 = t * t * t - t * t;
        o[(size_t) b] = (float) (h00 * n[j].db + h10 * h * sl[j] + h01 * n[j + 1].db + h11 * h * sl[j + 1]);
    }
    return o;
}

// the analysis' points, with the user's points and removals applied, AMOUNT on the analysis' points only
inline std::vector<Node> mergeNodes (const std::vector<Node>& autoN, const std::vector<Node>& userN, const std::vector<float>& removed, double amount)
{
    std::vector<Node> out;
    for (auto a : autoN)
    {
        bool skip = false;
        for (auto& u : userN) if (std::abs (u.bin - a.bin) < 3.0f) skip = true;           // a user point owns 1/8 octave around it
        for (float r : removed) if (std::abs (r - a.bin) < 1.5f) skip = true;
        if (a.bin <= 0 || a.bin >= kBins - 1) skip = skip && false;                         // the two ends always stay
        if (! skip) { a.db = (float) (a.db * amount); out.push_back (a); }
    }
    for (auto u : userN) { u.user = true; out.push_back (u); }
    std::sort (out.begin(), out.end(), [] (const Node& a, const Node& b) { return a.bin < b.bin; });
    return out;
}
// how much an EQ curve changes a section's loudness (roughly K-weighted), dB
inline double eqLoudnessChange (const Spec& powLin, const Spec& curveDb)
{
    double a = 0, b = 0;
    for (int i = 0; i < kBins; ++i)
    {
        const double f = binHz (i), bw = f * (std::pow (2.0, 1.0 / (2 * kPerOct)) - std::pow (2.0, -1.0 / (2 * kPerOct)));
        const double shelf = 1.0 + 0.585 * (f * f) / (f * f + 1500.0 * 1500.0), hp = std::pow (f, 4) / (std::pow (f, 4) + std::pow (40.0, 4));
        const double w = powLin[(size_t) i] * bw * shelf * shelf * hp;
        a += w * std::pow (10.0, curveDb[(size_t) i] / 10.0); b += w;
    }
    return b > 0 ? toDb (a / b) : 0.0;
}
inline Spec limitRange (Spec c, double range) { for (auto& v : c) v = (float) std::clamp ((double) v, -range, range); return c; }
// matching only between FROM and TO: the curve fades to 0 dB over a third of an octave outside them
inline Spec limitBand (Spec c, double fromHz, double toHz)
{
    const double a = hzBin (fromHz), b = hzBin (toHz);
    for (int i = 0; i < kBins; ++i)
    {
        const double w = std::clamp (1.0 - (a - i) / 8.0, 0.0, 1.0) * std::clamp (1.0 - (i - b) / 8.0, 0.0, 1.0);
        c[(size_t) i] = (float) (c[(size_t) i] * w);
    }
    return c;
}

// ---------------------------------------------------------------- the filter
// curve (dB per bin) -> FIR of length L. Linear phase: symmetric, delay L/2. Minimum phase (NATURAL): no delay.
inline std::vector<float> designIR (const Spec& curveDb, double fs, int L, bool linear)
{
    const int M = linear ? L : L * 4;
    std::vector<double> mag ((size_t) M / 2 + 1);
    for (int k = 0; k <= M / 2; ++k)
    {
        const double b = std::clamp (hzBin (std::max (1.0, k * fs / M)), 0.0, kBins - 1.0);
        const int i = (int) b; const double fr = b - i;
        double db = curveDb[(size_t) i] * (1 - fr) + curveDb[(size_t) std::min (i + 1, kBins - 1)] * fr;
        const double f = k * fs / M;
        if (f < 20.0) db *= std::clamp (f / 20.0, 0.0, 1.0) * 0 + 1.0;            // hold the lowest value below 20 Hz
        mag[(size_t) k] = std::pow (10.0, db / 20.0);
    }
    FFT<double> fft; fft.init (M);
    std::vector<std::complex<double>> X ((size_t) M);
    std::vector<float> h ((size_t) L, 0.0f);
    if (linear)
    {
        for (int k = 0; k < M; ++k) X[(size_t) k] = mag[(size_t) (k <= M / 2 ? k : M - k)];
        fft.run (X.data(), true);
        for (int i = 0; i < L; ++i)
        {
            const int src = (i - L / 2 + M) % M;
            const double t = (i + 0.5) / L;
            const double w = 0.42 - 0.5 * std::cos (2 * kPi * t) + 0.08 * std::cos (4 * kPi * t);   // Blackman
            h[(size_t) i] = (float) (X[(size_t) src].real() * w);
        }
    }
    else
    {
        for (int k = 0; k < M; ++k) X[(size_t) k] = std::log (std::max (1e-6, mag[(size_t) (k <= M / 2 ? k : M - k)]));
        fft.run (X.data(), true);                                     // real cepstrum
        for (int i = 1; i < M / 2; ++i) X[(size_t) i] *= 2.0;
        for (int i = M / 2 + 1; i < M; ++i) X[(size_t) i] = 0.0;
        fft.run (X.data(), false);
        for (auto& v : X) v = std::exp (v);
        fft.run (X.data(), true);
        const int fadeStart = L * 3 / 4;
        for (int i = 0; i < L; ++i)
        {
            const double w = i < fadeStart ? 1.0 : 0.5 + 0.5 * std::cos (kPi * (i - fadeStart) / (double) (L - fadeStart));
            h[(size_t) i] = (float) (X[(size_t) i].real() * w);
        }
    }
    return h;
}

// uniformly partitioned convolution (overlap-save), both channels in one complex FFT (left = real, right = imaginary).
// Latency: one block (B samples). Filters can be swapped at any time: the input history is kept, so the new filter is
// right at once; the change is crossfaded over 'fadeBlocks' blocks.
class Convolver
{
public:
    using C = std::complex<float>;
    // H: the filter for both channels. Mid/side: H = (mid + side) / 2 and Hd = (mid - side) / 2, applied to z = mid + j side
    // as H z + Hd conj(z), which gives mid * hMid + j side * hSide in one complex convolution
    struct Filter { std::vector<C> H, Hd; int parts = 0; };                  // parts * 2B bins

    void prepare (int blockSize, int partitions)
    {
        B = blockSize; P = partitions; fft.init (2 * B);
        fdl.assign ((size_t) (P * 2 * B), C {}); slot = 0;
        tin.assign ((size_t) 2 * B, C {}); Y.assign ((size_t) 2 * B, C {}); Y2.assign ((size_t) 2 * B, C {});
        inL.assign ((size_t) B, 0.0f); inR.assign ((size_t) B, 0.0f); outL.assign ((size_t) B, 0.0f); outR.assign ((size_t) B, 0.0f);
        pos = 0; cur = old = nullptr; fade = 0;
    }
    Filter makeFilter (const std::vector<float>& ir) const
    {
        Filter f; f.parts = P; f.H.assign ((size_t) (P * 2 * B), C {});
        std::vector<C> t ((size_t) 2 * B);
        for (int p = 0; p < P; ++p)
        {
            std::fill (t.begin(), t.end(), C {});
            for (int i = 0; i < B; ++i) { const size_t s = (size_t) (p * B + i); if (s < ir.size()) t[(size_t) i] = ir[s]; }
            fft.run (t.data(), false);
            std::copy (t.begin(), t.end(), f.H.begin() + (long) (p * 2 * B));
        }
        return f;
    }
    Filter makeFilterMS (const std::vector<float>& irMid, const std::vector<float>& irSide) const
    {
        std::vector<float> a (irMid.size()), d (irMid.size());
        for (size_t i = 0; i < irMid.size(); ++i) { const float s = i < irSide.size() ? irSide[i] : 0.0f; a[i] = 0.5f * (irMid[i] + s); d[i] = 0.5f * (irMid[i] - s); }
        Filter f = makeFilter (a); f.Hd = makeFilter (d).H;
        return f;
    }
    int latency() const { return B; }
    bool fading() const { return fade > 0; }
    // in place, any block size. f: the filter to use now (nullptr = pass through, delayed by the latency)
    void process (float* l, float* r, int n, const Filter* f)
    {
        if (f != cur)
        {
            old = cur; cur = f; fade = fadeBlocks;
        }
        for (int i = 0; i < n; ++i)
        {
            const float xl = l[i], xr = r ? r[i] : xl;
            l[i] = outL[(size_t) pos]; if (r) r[i] = outR[(size_t) pos];
            inL[(size_t) pos] = xl; inR[(size_t) pos] = xr;
            if (++pos == B) { pos = 0; block(); }
        }
    }
    int fadeBlocks = 16;

private:
    void apply (const Filter* f, std::vector<C>& out)
    {
        std::fill (out.begin(), out.end(), C {});
        const int N2 = 2 * B;
        for (int p = 0; p < P; ++p)
        {
            const C* x = fdl.data() + (size_t) (((slot - p + P) % P) * N2);
            const C* h = f->H.data() + (size_t) (p * N2);
            for (int k = 0; k < N2; ++k) out[(size_t) k] += x[k] * h[k];
            if (! f->Hd.empty())
            {
                const C* hd = f->Hd.data() + (size_t) (p * N2);
                out[0] += std::conj (x[0]) * hd[0];
                for (int k = 1; k < N2; ++k) out[(size_t) k] += std::conj (x[N2 - k]) * hd[k];
            }
        }
        fft.run (out.data(), true);
    }
    void block()
    {
        // overlap-save: [previous B | these B]
        for (int i = 0; i < B; ++i) { tin[(size_t) i] = tin[(size_t) (i + B)]; tin[(size_t) (i + B)] = C (inL[(size_t) i], inR[(size_t) i]); }
        slot = (slot + 1) % P;
        C* x = fdl.data() + (size_t) (slot * 2 * B);
        std::copy (tin.begin(), tin.end(), x);
        fft.run (x, false);
        auto emit = [&] (const std::vector<C>* a, const std::vector<C>* b, float g0, float g1)
        {
            for (int i = 0; i < B; ++i)
            {
                const float w = g0 + (g1 - g0) * (i + 0.5f) / B;
                C v = a ? (*a)[(size_t) (i + B)] : tin[(size_t) (i + B)];
                if (b) v = v * w + (*b)[(size_t) (i + B)] * (1 - w);
                outL[(size_t) i] = v.real(); outR[(size_t) i] = v.imag();
            }
        };
        const std::vector<C>* a = nullptr;
        if (cur) { apply (cur, Y); a = &Y; }
        if (fade > 0)
        {
            const std::vector<C>* b = nullptr;
            if (old) { apply (old, Y2); b = &Y2; } else { for (int i = 0; i < B; ++i) Y2[(size_t) (i + B)] = tin[(size_t) (i + B)]; b = &Y2; }
            if (! a) { for (int i = 0; i < B; ++i) Y[(size_t) (i + B)] = tin[(size_t) (i + B)]; a = &Y; }
            const float g0 = 1.0f - fade / (float) fadeBlocks, g1 = 1.0f - (fade - 1) / (float) fadeBlocks;
            emit (a, b, g0, g1);
            if (--fade == 0) old = nullptr;
        }
        else emit (a, nullptr, 1, 1);
    }
    int B = 256, P = 32, pos = 0, slot = 0, fade = 0;
    FFT<float> fft;
    std::vector<C> fdl, tin, Y, Y2;
    std::vector<float> inL, inR, outL, outR;
    const Filter* cur = nullptr; const Filter* old = nullptr;
};

// BS.1770 K-weighting (the filter LUFS uses), for measuring what you actually hear
struct KWeight
{
    struct BQ { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0; double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
    BQ shelf {}, hp {};
    void prepare (double fs)
    {
        { const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
          const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
          const double a0 = 1.0 + K / Q + K * K;
          shelf = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 }; }
        { const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / fs);
          const double a0 = 1.0 + K / Q + K * K;
          hp = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 }; }
    }
    double run (double x) { return hp.run (shelf.run (x)); }
    void reset() { shelf.z1 = shelf.z2 = hp.z1 = hp.z2 = 0; }
};

// integrated loudness the LUFS way: 400 ms blocks, quiet ones gated out (-70 absolute, -10 relative). Keeps the last 4 minutes.
struct GatedLoudness
{
    static constexpr int kMax = 600;
    double blk[kMax] {}; int count = 0, pos = 0; double cur = 0; int curN = 0, blockLen = 19200;
    void prepare (double fs) { blockLen = (int) (0.4 * fs); reset(); }
    void reset() { count = pos = 0; cur = 0; curN = 0; }
    void add (double powerSum, int n)       // the sum over n samples of the K-weighted power (both channels)
    {
        cur += powerSum; curN += n;
        if (curN >= blockLen) { blk[pos] = cur / curN; pos = (pos + 1) % kMax; count = std::min (count + 1, kMax); cur = 0; curN = 0; }
    }
    bool valid() const { return count >= 5; }     // 2 seconds
    double db() const
    {
        double s = 0; int n = 0;
        for (int i = 0; i < count; ++i) if (blk[i] > 1e-7) { s += blk[i]; ++n; }
        if (n == 0) return -120;
        const double gate = s / n * 0.1; s = 0; n = 0;
        for (int i = 0; i < count; ++i) if (blk[i] > 1e-7 && blk[i] >= gate) { s += blk[i]; ++n; }
        return n ? toDb (s / n) : -120;
    }
};

// live meters for one stereo source: short-term loudness, true peak, width, and low / mid / high balance
class LiveMeter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; blockLen = std::max (1, (int) (0.1 * fs));
        for (auto& k : kw) k.prepare (fs);
        auto lp = [this] (double f) { const double K = std::tan (kPi * f / fs), q = 0.70710678, a0 = 1 + K / q + K * K;
                                      return KWeight::BQ { K * K / a0, 2 * K * K / a0, K * K / a0, 2 * (K * K - 1) / a0, (1 - K / q + K * K) / a0 }; };
        auto hp = [this] (double f) { const double K = std::tan (kPi * f / fs), q = 0.70710678, a0 = 1 + K / q + K * K;
                                      return KWeight::BQ { 1 / a0, -2 / a0, 1 / a0, 2 * (K * K - 1) / a0, (1 - K / q + K * K) / a0 }; };
        for (int c = 0; c < 2; ++c) { lo1[c] = lo2[c] = lp (150.0); hi1[c] = hi2[c] = hp (5000.0); }
        // true peak: 4x, a 48-tap windowed sinc (12 taps per phase)
        for (int ph = 0; ph < 4; ++ph)
            for (int k = 0; k < 12; ++k)
            {
                const double x = (k - 6 + ph / 4.0) , w = 0.5 + 0.5 * std::cos (kPi * x / 6.5);
                tpc[ph][k] = (float) ((std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x)) * w);
            }
        reset();
    }
    void reset()
    {
        for (auto& b : ring) b = Block(); pos = filled = 0; cur = Block(); curN = 0; tpMax = 0;
        for (auto& h : hist) for (auto& v : h) v = 0; hp_ = 0;
    }
    void resetPeak() { tpMax = 0; }
    void add (float l, float r)
    {
        const float x[2] = { l, r };
        double kp = 0;
        for (int c = 0; c < 2; ++c)
        {
            const double k = kw[c].run (x[c]); kp += k * k;
            const double lo = lo2[c].run (lo1[c].run (x[c])), hi = hi2[c].run (hi1[c].run (x[c]));
            lowNow[c] = lo;
            cur.low += lo * lo; cur.high += hi * hi; cur.all += (double) x[c] * x[c];
            hist[c][(size_t) hp_] = x[c];
        }
        hp_ = (hp_ + 1) % 12;
        for (int c = 0; c < 2; ++c)
            for (int ph = 0; ph < 4; ++ph)
            {
                double s = 0; for (int k = 0; k < 12; ++k) s += tpc[ph][k] * hist[c][(size_t) ((hp_ + k) % 12)];
                tpMax = std::max (tpMax, std::abs (s));
            }
        const double m = 0.5 * (l + r), sd = 0.5 * (l - r);
        cur.mid += m * m; cur.side += sd * sd; cur.k += kp;
        cur.lr += (double) l * r; cur.ll += (double) l * l; cur.rr += (double) r * r;
        { const double lm = 0.5 * (lowNow[0] + lowNow[1]), ls = 0.5 * (lowNow[0] - lowNow[1]); cur.lowM += lm * lm; cur.lowS += ls * ls; }
        if (++curN >= blockLen) { cur.n = curN; ring[(size_t) pos] = cur; pos = (pos + 1) % 30; filled = std::min (filled + 1, 30); cur = Block(); curN = 0; }
    }
    // read on the audio thread after a block, publish as plain numbers
    bool valid() const { return filled >= 5; }
    double shortTermLufs() const { Block s = sum (30); return s.n ? -0.691 + toDb (s.k / s.n) : -120; }
    double truePeakDb() const { return toDb (tpMax * tpMax); }
    double widthPct() const { Block s = sum (30); return s.mid + s.side > 1e-12 ? 100.0 * s.side / (s.mid + s.side) : 0.0; }
    // the low end (under 150 Hz): how much of it is in the sides
    double lowWidthPct() const { Block s = sum (30); return s.lowM + s.lowS > 1e-12 ? 100.0 * s.lowS / (s.lowM + s.lowS) : 0.0; }
    // correlation of left and right: +1 mono, 0 unrelated, -1 out of phase
    double correlation() const { Block s = sum (30); return s.ll * s.rr > 1e-18 ? s.lr / std::sqrt (s.ll * s.rr) : 1.0; }
    double bandDb (int band) const     // 0 low (<150 Hz), 1 mid, 2 high (>5 kHz), relative to the whole
    {
        Block s = sum (30); if (s.all <= 1e-12) return -60;
        const double v = band == 0 ? s.low : band == 2 ? s.high : std::max (1e-12, s.all - s.low - s.high);
        return toDb (v / s.all);
    }
private:
    struct Block { double k = 0, low = 0, high = 0, all = 0, mid = 0, side = 0, lr = 0, ll = 0, rr = 0, lowM = 0, lowS = 0; int n = 0; };
    Block sum (int blocks) const
    {
        Block s; const int nb = std::min (blocks, filled);
        for (int i = 0; i < nb; ++i) { const auto& b = ring[(size_t) ((pos - 1 - i + 30) % 30)]; s.k += b.k; s.low += b.low; s.high += b.high; s.all += b.all; s.mid += b.mid; s.side += b.side; s.lr += b.lr; s.ll += b.ll; s.rr += b.rr; s.lowM += b.lowM; s.lowS += b.lowS; s.n += b.n; }
        return s;
    }
    double fs = 48000; int blockLen = 4800, pos = 0, filled = 0, curN = 0, hp_ = 0;
    KWeight kw[2]; KWeight::BQ lo1[2] {}, lo2[2] {}, hi1[2] {}, hi2[2] {};
    std::array<Block, 30> ring {}; Block cur;
    float tpc[4][12] {}; std::array<std::array<float, 12>, 2> hist {}; double tpMax = 0; double lowNow[2] {};
};

// FIR length for a sample rate (about 0.34 s: enough for 1/24-octave detail down to ~60 Hz)
inline int firLength (double fs) { return fs > 140000 ? 65536 : fs > 70000 ? 32768 : 16384; }

// ---- the EDM tonal balance range: where loud electronic masters usually sit (a guide, not a rule).
// Given in 1/3 octaves on a +4.5 dB/oct tilt, levelled on the 100 Hz - 5 kHz mean.
namespace edm
{
    inline const float fc[31] = { 20, 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
    inline const float lo[31] = { -36, -31, -25, -8, -2.5f, -1.5f, -2, -1.5f, -1.5f, -2, -4.5f, -5.5f, -5.5f, -4, -4, -3.5f, -3.5f, -3.5f, -3, -3, -3, -3, -3, -3, -3, -2.5f, -2.5f, -3, -4, -7, -14 };
    inline const float hi[31] = { 4, 8, 12, 15, 16, 16, 16, 16, 15.5f, 14, 10, 6, 3, 2, 1.5f, 2, 1.5f, 1.5f, 2, 2, 2, 2.5f, 3, 3, 3.5f, 5, 5.5f, 6, 5.5f, 4, 1 };
    inline double untilt (double f) { return -4.5 * std::log2 (f / 1000.0); }
    // a smooth curve through one of the tables (cubic Hermite in log frequency), still tilted
    inline double at (const float* t, double f)
    {
        f = std::clamp (f, (double) fc[0], (double) fc[30]);
        const double lf = std::log2 (f);
        int i = 0; while (i < 29 && std::log2 ((double) fc[i + 1]) < lf) ++i;
        const double x0 = std::log2 ((double) fc[i]), x1 = std::log2 ((double) fc[i + 1]);
        const double u = std::clamp ((lf - x0) / (x1 - x0), 0.0, 1.0);
        const double m0 = i > 0 ? (t[i + 1] - t[i - 1]) / (x1 - std::log2 ((double) fc[i - 1])) * (x1 - x0) : t[i + 1] - t[i];
        const double m1 = i < 29 ? (t[i + 2] - t[i]) / (std::log2 ((double) fc[i + 2]) - x0) * (x1 - x0) : t[i + 1] - t[i];
        const double u2 = u * u, u3 = u2 * u;
        return (2 * u3 - 3 * u2 + 1) * t[i] + (u3 - 2 * u2 + u) * m0 + (-2 * u3 + 3 * u2) * t[i + 1] + (u3 - u2) * m1;
    }
    inline double middle (double f) { return 0.5 * (at (lo, f) + at (hi, f)); }
    // the middle of the range as a spectrum (dB per 1/24-octave bin), to match to instead of a reference
    inline Spec target()
    {
        Spec s {};
        for (int b = 0; b < kBins; ++b) { const double f = binHz (b); s[(size_t) b] = (float) (middle (f) + untilt (std::clamp (f, 20.0, 20000.0))); }
        return s;
    }
}

// ---- how loud the ear hears each frequency: the equal-loudness contours of ISO 226:2003
namespace iso226
{
    inline const double f[29]  = { 20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500 };
    inline const double af[29] = { 0.532, 0.506, 0.480, 0.455, 0.432, 0.409, 0.387, 0.367, 0.349, 0.330, 0.315, 0.301, 0.288, 0.276, 0.267, 0.259, 0.253, 0.250, 0.246, 0.244, 0.243, 0.243, 0.243, 0.242, 0.242, 0.245, 0.254, 0.271, 0.301 };
    inline const double Lu[29] = { -31.6, -27.2, -23.0, -19.1, -15.9, -13.0, -10.3, -8.1, -6.2, -4.5, -3.1, -2.0, -1.1, -0.4, 0.0, 0.3, 0.5, 0.0, -2.7, -4.1, -1.0, 1.7, 2.5, 1.2, -2.1, -7.1, -11.2, -10.7, -3.1 };
    inline const double Tf[29] = { 78.5, 68.7, 59.5, 51.1, 44.0, 37.5, 31.5, 26.5, 22.1, 17.9, 14.4, 11.4, 8.6, 6.2, 4.4, 3.0, 2.2, 2.4, 3.5, 1.7, -1.3, -4.2, -6.0, -5.4, -1.5, 6.0, 12.6, 13.9, 12.3 };
    // the sound pressure level (dB SPL) at table point i that sounds as loud as `phon`
    inline double splAt (int i, double phon)
    {
        const double Af = 4.47e-3 * (std::pow (10.0, 0.025 * phon) - 1.15) + std::pow (0.4 * std::pow (10.0, (Tf[i] + Lu[i]) / 10.0 - 9.0), af[i]);
        return 10.0 / af[i] * std::log10 (Af) - Lu[i] + 94.0;
    }
    // the shape of a contour: how many dB louder than at 1 kHz a frequency must be to sound as loud, at `phon`
    inline double shape (double hz, double phon)
    {
        const double lf = std::log2 (std::clamp (hz, f[0], f[28]));
        int i = 0; while (i < 27 && std::log2 (f[i + 1]) < lf) ++i;
        const double u = std::clamp ((lf - std::log2 (f[i])) / (std::log2 (f[i + 1]) - std::log2 (f[i])), 0.0, 1.0);
        const double a = splAt (i, phon), b = splAt (i + 1, phon);
        return a + (b - a) * u - splAt (17, phon);
    }
    // what the ear loses (+) at `quietPhon` compared with `loudPhon`: the EQ that makes the quieter level sound like the louder one
    inline double lost (double hz, double loudPhon, double quietPhon) { return shape (hz, quietPhon) - shape (hz, loudPhon); }
}

// FULLNESS: the bass and treble the ear stops hearing when music is `quieterDb` below a loud drop (85 phon), given back
inline Spec fullnessCurve (double quieterDb)
{
    Spec s {};
    if (quieterDb <= 0) return s;
    const double loud = 85.0, quiet = std::max (30.0, loud - quieterDb);
    for (int b = 0; b < kBins; ++b)
    {
        const double f = binHz (b), below = 1.0 / (1.0 + std::pow (28.0 / f, 4.0));   // nothing for the rumble under 30 Hz
        s[(size_t) b] = (float) (std::clamp (iso226::lost (f, loud, quiet), -3.0, 9.0) * below);
    }
    return s;
}

// HEAR ON: roughly how a track sounds through other systems at their usual levels, heard at your desk (about 75 dB SPL).
// Approximations of typical systems, for checking a mix: not measurements of any product.
namespace place
{
    enum { off, club, car, laptop, phone, earbuds, quiet, monoSum, count };
    inline const char* const names[count] = { "Studio", "Club", "Car", "Laptop", "Phone", "Earbuds", "Quiet room", "Mono" };
    inline const double level[count] = { 75, 100, 85, 70, 70, 80, 60, 75 };      // typical listening level, dB SPL
    inline const double mono[count]  = { 0, 0, 0, 0.7, 1.0, 0, 0, 1.0 };          // how much the sides fold into the middle
    inline double hp (double f, double fc, int n) { return -10.0 * std::log10 (1.0 + std::pow (fc / f, 2.0 * n)); }
    inline double lp (double f, double fc, int n) { return -10.0 * std::log10 (1.0 + std::pow (f / fc, 2.0 * n)); }
    inline double bell (double f, double f0, double g, double oct) { const double x = std::log2 (f / f0) / oct; return g * std::exp (-0.5 * x * x); }
    inline double lowShelf (double f, double fc, double g) { return g / (1.0 + std::pow (f / fc, 2.0)); }
    inline double system (int p, double f)
    {
        switch (p)
        {
            case club:    return lowShelf (f, 70, 4) + hp (f, 28, 4) + lp (f, 15000, 2) + bell (f, 250, -1.5, 0.7);
            case car:     return lowShelf (f, 70, 7) + hp (f, 25, 2) + bell (f, 180, -3, 0.6) + lp (f, 11000, 2);
            case laptop:  return hp (f, 220, 3) + bell (f, 1200, 4, 1.0) + bell (f, 4500, 2, 0.6) + lp (f, 13000, 2);
            case phone:   return hp (f, 380, 4) + bell (f, 2600, 5, 0.8) + lp (f, 9500, 3);
            case earbuds: return hp (f, 55, 2) + bell (f, 3200, 3, 0.7) + lp (f, 15000, 1);
            default:      return 0.0;
        }
    }
    // the whole picture, levelled at 1 kHz: the system's response, plus how the ear hears at that level against 75 dB SPL
    inline Spec curve (int p)
    {
        Spec s {};
        if (p <= off || p >= count) return s;
        const double ref = system (p, 1000.0);
        for (int b = 0; b < kBins; ++b)
        {
            const double f = binHz (b);
            s[(size_t) b] = (float) std::clamp (system (p, f) - ref + iso226::lost (f, level[p], 75.0), -60.0, 10.0);
        }
        // levelled in the mids (250 Hz - 4 kHz), where the ear judges loudness, so switching compares tone, not level
        double a = 0; int n = 0;
        for (int b = 0; b < kBins; ++b) { const double f = binHz (b); if (f >= 250 && f <= 4000) { a += s[(size_t) b]; ++n; } }
        float top = 0; for (int b = 0; b < kBins; ++b) top = std::max (top, s[(size_t) b]);
        const float g = (float) std::clamp (-a / std::max (1, n), -9.0, 9.0)
                      - 0.5f * std::max (0.0f, top + (float) std::clamp (-a / std::max (1, n), -9.0, 9.0) - 3.0f);   // and some room for a boosted low end
        for (auto& x : s) x += g;
        return s;
    }
}
}
