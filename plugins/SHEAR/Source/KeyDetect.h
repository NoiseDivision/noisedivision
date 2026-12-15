#pragma once
// SHEAR (from VITALS): the key, live. The same reading as TRANSPLANT 1.7: the bass line (notes, kicks left out, tuning included)
// decides the home note, the chords decide minor or major. Here it runs on a rolling window, plus the chord now.
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <deque>
#include <string>

namespace vt
{
constexpr double kPi = 3.14159265358979323846;
struct Key { int tonic = -1; bool minor = true; float confidence = 0; };
inline const char* noteName (int pc) { static const char* n[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; return pc >= 0 ? n[pc % 12] : "?"; }
inline std::string keyName (const Key& k) { return k.tonic < 0 ? std::string ("--") : std::string (noteName (k.tonic)) + (k.minor ? " MIN" : " MAJ"); }
inline int camelotNumber (const Key& k) { if (k.tonic < 0) return 0; const int t = k.minor ? k.tonic : (k.tonic + 9) % 12; return (7 * t + 4) % 12 + 1; }
inline std::string camelot (const Key& k) { return k.tonic < 0 ? std::string() : std::to_string (camelotNumber (k)) + (k.minor ? "A" : "B"); }

inline double keyCorr (const std::array<double, 12>& a, const double* p, int t)
{
    double ma = 0, mb = 0; for (int i = 0; i < 12; ++i) { ma += a[(size_t) i]; mb += p[i]; } ma /= 12; mb /= 12;
    double ab = 0, aa = 0, bb = 0;
    for (int i = 0; i < 12; ++i) { const double x = a[(size_t) ((i + t) % 12)] - ma, y = p[i] - mb; ab += x * y; aa += x * x; bb += y * y; }
    return ab / std::sqrt (aa * bb + 1e-30);
}

// 36 bins (1/3 semitone) -> 12 notes, after taking out the tuning
inline void foldChroma (const std::array<double, 36>& treb36, const std::array<double, 36>& bass36, std::array<double, 12>& tb, std::array<double, 12>& bb, double& cents)
{
    double re = 0, im = 0;
    for (int k = 0; k < 36; ++k) { const double a = 2.0 * kPi * (k % 3) / 3.0; re += treb36[(size_t) k] * std::cos (a); im += treb36[(size_t) k] * std::sin (a); }
    cents = std::atan2 (im, re) / (2.0 * kPi) * 100.0;
    auto fold = [&] (const std::array<double, 36>& c)
    {
        std::array<double, 36> t {}; const double sh = -cents / 100.0 * 3.0;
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
    tb = fold (treb36); bb = fold (bass36);
}

inline Key keyFromFeatures (const std::array<double, 36>& bass36, const std::array<double, 36>& treb36, double wb = 2.0)
{
    double tot = 0; for (int k = 0; k < 36; ++k) tot += bass36[(size_t) k] + treb36[(size_t) k];
    Key key; if (tot <= 0) return key;
    std::array<double, 12> tb, bb; double cents; foldChroma (treb36, bass36, tb, bb, cents);
    static const double scMaj[12] = { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 }, scMin[12] = { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 };
    static const double bMaj[12] = { 1.0, 0, 0.35, 0, 0.3, 0.7, 0, 0.7, 0, 0.6, 0, 0.1 }, bMin[12] = { 1.0, 0, 0.15, 0.6, 0, 0.6, 0, 0.5, 0.7, 0, 0.6, 0.05 };
    std::array<double, 24> s {};
    for (int t = 0; t < 12; ++t)
    {
        s[(size_t) t] = keyCorr (tb, scMaj, t) + wb * keyCorr (bb, bMaj, t);
        s[(size_t) (12 + t)] = keyCorr (tb, scMin, t) + wb * keyCorr (bb, bMin, t) + 0.1;
    }
    int bi = 0; for (int i = 1; i < 24; ++i) if (s[(size_t) i] > s[(size_t) bi]) bi = i;
    key.tonic = bi % 12; key.minor = bi >= 12;
    {   // minor or its relative major
        static const double eMaj[12] = { 1., 0.2875, 0.5020, 0.4048, 0.6050, 0.5614, 0.3205, 0.7966, 0.3159, 0.4506, 0.4202, 0.3889 };
        static const double eMin[12] = { 1., 0.3096, 0.4415, 0.5827, 0.3262, 0.4948, 0.2889, 0.7804, 0.4328, 0.2903, 0.5331, 0.3217 };
        const int tm = key.minor ? key.tonic : (key.tonic + 9) % 12, tM = (tm + 3) % 12;
        double bs = 0; for (double v : bb) bs += v;
        const double d = keyCorr (tb, eMin, tm) - keyCorr (tb, eMaj, tM) + 0.5 * (keyCorr (bb, bMin, tm) - keyCorr (bb, bMaj, tM))
                       + 2.0 * (bb[(size_t) tm] - bb[(size_t) tM]) / (bs + 1e-30) + 0.2;
        key.minor = d > 0; key.tonic = key.minor ? tm : tM;
    }
    double other = -1e9;
    for (int i = 0; i < 24; ++i) { Key k; k.tonic = i % 12; k.minor = i >= 12; if (camelotNumber (k) != camelotNumber (key)) other = std::max (other, s[(size_t) i]); }
    key.confidence = (float) std::clamp ((s[(size_t) bi] - other) / 0.3, 0.0, 1.0);
    return key;
}

// the chord now: the best-fitting major or minor triad over the notes of the last couple of seconds, with the bass as its root hint
inline std::string chordName (const std::array<double, 36>& bass36, const std::array<double, 36>& treb36)
{
    double tot = 0; for (int k = 0; k < 36; ++k) tot += treb36[(size_t) k] + bass36[(size_t) k];
    if (tot <= 0) return "--";
    std::array<double, 12> tb, bb; double cents; foldChroma (treb36, bass36, tb, bb, cents);
    double bs = 0; for (double v : bb) bs += v;
    int best = -1; double bv = -1e9;
    for (int r = 0; r < 12; ++r)
        for (int q = 0; q < 2; ++q)
        {
            double tri[12] = {}; tri[0] = 1; tri[q ? 3 : 4] = 0.8; tri[7] = 0.8;
            const double v = keyCorr (tb, tri, r) + 1.2 * (bs > 0 ? bb[(size_t) r] / bs : 0.0);
            if (v > bv) { bv = v; best = r * 2 + q; }
        }
    return std::string (noteName (best / 2)) + (best % 2 ? "m" : "");
}

// the features, per half second: bass notes (harmonic sum, median over 9 frames) and spectral peaks with 4 harmonics
class KeyTracker
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; order = fs > 70000.0 ? 16 : 15; NK = 1 << order; hop = NK / 8;
        fft = std::make_unique<juce::dsp::FFT> (order);
        win.resize ((size_t) NK); for (int i = 0; i < NK; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / NK));
        ring.assign ((size_t) NK, 0.0f); work.assign ((size_t) NK * 2, 0.0f); pos = fill = since = 0;
        kmax = (int) (3700.0 * NK / fs) + 3;
        hist.assign (9, std::vector<float> ((size_t) kmax, 0.0f)); histN = 0; med.assign ((size_t) kmax, 0.0f);
        cand.clear();
        for (int j = 0; j < 96; ++j)
        {
            Cand cd; const double m = 28.0 + j / 3.0, f0 = 440.0 * std::pow (2.0, (m - 69.0) / 12.0);
            const double hw[4] = { 1.0, 0.7, 0.5, 0.35 };
            for (int h = 0; h < 4; ++h) { const double k = f0 * (h + 1) * NK / fs; cd.k[h] = (int) k; cd.fr[h] = (float) (k - (int) k); cd.w[h] = (float) hw[h]; cd.ok[h] = f0 * (h + 1) < 800.0; }
            cd.bin = (84 + j) % 36; cand.push_back (cd);
        }
        slices.clear(); cur = {}; curFrames = 0; sliceLen = (int) std::lround (fs * 0.5 / hop);
    }
    void push (const float* mono, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            ring[(size_t) pos] = mono[i]; pos = (pos + 1) % NK;
            if (fill < NK) ++fill;
            if (++since >= hop && fill == NK) { since = 0; frame(); }
        }
    }
    // the key of the last 'seconds' (0 = everything kept, up to 10 minutes)
    Key key (double seconds) const { std::array<double, 36> b {}, t {}; sum (seconds, b, t); return keyFromFeatures (b, t); }
    std::string chord (double seconds) const { std::array<double, 36> b {}, t {}; sum (seconds, b, t); return chordName (b, t); }
    double heardSeconds() const { return slices.size() * 0.5; }
    void clear() { slices.clear(); cur = {}; curFrames = 0; histN = 0; fill = 0; }

private:
    struct Slice { std::array<double, 36> bass {}, treb {}; };
    struct Cand { int k[4]; float fr[4], w[4]; bool ok[4]; int bin; };
    void sum (double seconds, std::array<double, 36>& b, std::array<double, 36>& t) const
    {
        const size_t n = seconds <= 0 ? slices.size() : std::min (slices.size(), (size_t) (seconds / 0.5));
        for (size_t i = slices.size() - n; i < slices.size(); ++i) for (int k = 0; k < 36; ++k) { b[(size_t) k] += slices[i].bass[(size_t) k]; t[(size_t) k] += slices[i].treb[(size_t) k]; }
    }
    void frame()
    {
        for (int i = 0; i < NK; ++i) work[(size_t) i] = ring[(size_t) ((pos + i) % NK)] * win[(size_t) i];
        std::fill (work.begin() + NK, work.end(), 0.0f);
        fft->performFrequencyOnlyForwardTransform (work.data(), true);
        auto& slot = hist[(size_t) (histN % 9)]; ++histN;
        for (int k = 0; k < kmax; ++k) slot[(size_t) k] = work[(size_t) k];
        if (histN >= 9)
        {
            float v[9];
            for (int k = 0; k < kmax; ++k) { for (int j = 0; j < 9; ++j) v[j] = hist[(size_t) j][(size_t) k]; std::nth_element (v, v + 4, v + 9); med[(size_t) k] = v[4]; }
            features();
        }
        if (++curFrames >= sliceLen) { slices.push_back (cur); cur = {}; curFrames = 0; if (slices.size() > 1200) slices.pop_front(); }
    }
    void features()
    {
        double best = 0, sumv = 0; int bi = 0;
        for (size_t j = 0; j < cand.size(); ++j)
        {
            const auto& cd = cand[j]; double s = 0;
            for (int h = 0; h < 4; ++h) if (cd.ok[h] && cd.k[h] + 1 < kmax) s += cd.w[h] * (med[(size_t) cd.k[h]] * (1 - cd.fr[h]) + med[(size_t) cd.k[h] + 1] * cd.fr[h]);
            sumv += s; if (s > best) { best = s; bi = (int) j; }
        }
        const double clar = best / (sumv / (double) cand.size() + 1e-12);
        if (best > 0) cur.bass[(size_t) cand[(size_t) bi].bin] += best * std::min (1.0, std::max (0.0, (clar - 1.0) / 2.0));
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
        std::array<double, 36> fv {}; double fs_ = 0; const double hw[4] = { 1.0, 0.6, 0.36, 0.22 };
        for (auto& [f, amp] : peaks)
            for (int h = 0; h < 4; ++h)
            {
                const double pitch = 12.0 * std::log2 (f / (h + 1) / 440.0) + 69.0;
                double p = std::fmod (pitch * 3.0, 36.0); if (p < 0) p += 36.0;
                const int k = (int) p; const double r = p - k;
                fv[(size_t) (k % 36)] += amp * hw[h] * (1 - r); fv[(size_t) ((k + 1) % 36)] += amp * hw[h] * r; fs_ += amp * hw[h];
            }
        if (fs_ > 0) for (int k = 0; k < 36; ++k) cur.treb[(size_t) k] += fv[(size_t) k] / fs_ * std::sqrt (fs_);
    }
    double fs = 48000; int order = 15, NK = 32768, hop = 4096, pos = 0, fill = 0, since = 0, kmax = 0, histN = 0, sliceLen = 6, curFrames = 0;
    std::unique_ptr<juce::dsp::FFT> fft; std::vector<float> win, ring, work, med;
    std::vector<std::vector<float>> hist; std::vector<Cand> cand; std::vector<std::pair<double, double>> peaks;
    std::deque<Slice> slices; Slice cur;
};
}
