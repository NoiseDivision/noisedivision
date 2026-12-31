#pragma once
#include "BackdraftEngine.h"
#include <functional>

// The key of a short sample: which notes ring in it (their overtones taken out one note at a time), and which key they fit best.
namespace bd
{
struct Key { int root = -1; int mode = -1; float sure = 0; bool found() const { return root >= 0; } };   // root 0..11 (C..B); mode 0 major, 1 minor, -1: only the note is clear; sure 0..1

// one voice or one string: the pitch it holds (YIN), as a note number with its cents; < 0 if there is none
inline double heldPitch (const std::vector<float>& x, double rate)
{
    const long W = (long) (0.05 * rate), most = (long) (rate / 45), least = (long) (rate / 1400), n = (long) x.size(); const long step = std::max (1L, std::max ((long) (0.01 * rate), (n - W - most) / 150)); std::vector<std::pair<double, double>> at; double all = 0;
    std::vector<double> d ((size_t) most + 2);
    for (long a = 0; a + W + most + 2 < n; a += step)
    {   double e = 0; for (long i = 0; i < W; i += 2) e += x[(size_t) (a + i)] * x[(size_t) (a + i)]; all += e; if (e < 1e-7 * W) continue;
        double run = 0; long hit = -1; d[0] = 1; for (long t = 1; t <= most + 1; ++t) { double q = 0; for (long i = 0; i < W; i += 2) { const double v = x[(size_t) (a + i)] - x[(size_t) (a + i + t)]; q += v * v; } run += q; d[(size_t) t] = q * t / std::max (1e-12, run); if (hit < 0 && t > least + 1 && d[(size_t) t - 1] < 0.15 && d[(size_t) t] >= d[(size_t) t - 1]) { hit = t - 1; break; } }
        if (hit < 1) continue; const double p = d[(size_t) hit - 1], q = d[(size_t) hit], v = d[(size_t) hit + 1], fine = hit + 0.5 * (p - v) / std::max (1e-9, p - 2 * q + v); at.push_back ({ 69 + 12 * std::log2 (rate / fine / 440), e }); }
    double held = 0; for (auto& q : at) held += q.second; if (at.empty() || held < 0.4 * all) return -1;
    std::sort (at.begin(), at.end()); double sum = 0; for (auto& q : at) { sum += q.second; if (sum >= 0.5 * held) return q.first; } return -1;
}

inline Key findKey (const Stereo& s, double rate, float from = 0, float to = 1, std::array<double, 12>* show = nullptr)
{
    Key k; const long total = (long) s[0].size(); long a = (long) (std::clamp (from, 0.0f, 1.0f) * total), b = (long) (std::clamp (to, 0.0f, 1.0f) * total); if (b - a < (long) (0.03 * rate)) return k;
    const int order = rate > 50000 ? 16 : 15; const Fft fft (order); const long N = fft.n, W = std::min (b - a, (long) (0.37 * rate)), hop = std::max (1L, W / 3);
    const int lo = 36, notes = 60; std::array<double, 12> chroma {}; double weight = 0, clear = 0, loud = 0;                        // (C2 to B6)
    std::vector<std::complex<float>> x ((size_t) N); std::vector<double> m ((size_t) N / 2);
    for (long at = a; at + W <= b; at += hop)
    {   std::fill (x.begin(), x.end(), std::complex<float>()); double e = 0;
        for (long i = 0; i < W; ++i) { const float v = 0.5f * (s[0][(size_t) (at + i)] + s[1][(size_t) (at + i)]); e += v * v; x[(size_t) i] = v * (float) (0.5 - 0.5 * std::cos (2 * kPi * (i + 0.5) / W)); }
        if (e < 1e-9) continue; fft.run (x.data(), false);
        {   // how much of the sound lies on its few strongest lines: a voice or a chord nearly all, a cymbal or a hat well under half
            std::vector<float> p; double whole = 0, lines = 0; for (long i = (long) (50 * N / rate); i < (long) (5000 * N / rate); ++i) { p.push_back (std::norm (x[(size_t) i])); whole += p.back(); }
            const size_t few = p.size() / 50; std::nth_element (p.begin(), p.begin() + (long) few, p.end(), std::greater<float>()); for (size_t i = 0; i < few; ++i) lines += p[i]; if (whole > 0) clear += e * lines / whole; loud += e; }
        double sum = 0; for (long i = 0; i < N / 2; ++i) { m[(size_t) i] = std::sqrt (std::abs (x[(size_t) i])); }          // (square root: a loud overtone doesn't drown a quiet note)
        // peaks only: noise and breath have none worth the name
        {   const long w = std::max (4L, (long) (90.0 * N / rate)); std::vector<double> run ((size_t) N / 2 + 1); for (long i = 0; i < N / 2; ++i) run[(size_t) i + 1] = run[(size_t) i] + m[(size_t) i];
            for (long i = 0; i < N / 2; ++i) { const long p = std::max (0L, i - w), q = std::min (N / 2, i + w + 1); m[(size_t) i] = std::max (0.0, m[(size_t) i] - 1.15 * (run[(size_t) q] - run[(size_t) p]) / (q - p)); sum += m[(size_t) i]; } }
        if (sum < 1e-9) continue;
        auto near = [&] (double hz, double tol) { const long p = std::max (1L, (long) std::floor (hz * (1 - tol) * N / rate)), q = std::min (N / 2 - 1, (long) std::ceil (hz * (1 + tol) * N / rate)); double v = 0; for (long i = p; i <= q; ++i) v = std::max (v, m[(size_t) i]); return v; };
        double first = 0;
        for (int round = 0; round < 5; ++round)
        {   int best = -1; double most = 0;
            for (int n = 0; n < notes; ++n)
            {   const double f = 440 * std::pow (2.0, (lo + n - 69) / 12.0); double v = 0; for (int h = 1; h <= 10 && f * h < 5000; ++h) v += near (f * h, 0.022) * std::pow (0.82, h - 1); v *= near (f, 0.026) > 0 ? 1 : 0.6; if (v > most) { most = v; best = n; } }
            if (best < 0 || most < 0.25 * first) break; if (round == 0) first = most;
            chroma[(size_t) ((lo + best) % 12)] += most / first * std::sqrt (e); weight += std::sqrt (e);
            const double f = 440 * std::pow (2.0, (lo + best - 69) / 12.0); for (int h = 1; h <= 16 && f * h < 0.49 * rate; ++h) { const long p = std::max (0L, (long) std::floor (f * h * 0.972 * N / rate)), q = std::min (N / 2 - 1, (long) std::ceil (f * h * 1.028 * N / rate)); for (long i = p; i <= q; ++i) m[(size_t) i] *= 0.12; } }
        if (W == b - a) break; }
    if (weight <= 0 || clear < 0.47 * loud) return k; if (show != nullptr) *show = chroma;
    {   // one note only, however it slides: nearly everything lies within three neighbours
        double whole = 0, best = 0; for (double c : chroma) whole += c; for (int i = 0; i < 12; ++i) best = std::max (best, chroma[(size_t) i] + chroma[(size_t) ((i + 1) % 12)] + chroma[(size_t) ((i + 2) % 12)]);
        if (best > 0.85 * whole) { std::vector<float> one; for (long i = a; i < b; ++i) one.push_back (0.5f * (s[0][(size_t) i] + s[1][(size_t) i])); const double p = heldPitch (one, rate); if (p > 0) { k.root = ((int) std::lround (p) % 12 + 12) % 12; k.sure = (float) (1 - std::abs (p - std::round (p))); return k; } } }
    // the 24 keys (Krumhansl's listening tests)
    static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 }, min[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    double top = -2, next = -2; double cm = 0; for (double c : chroma) cm += c / 12;
    for (int md = 0; md < 2; ++md) { const double* p = md ? min : maj; double pm = 0; for (int i = 0; i < 12; ++i) pm += p[i] / 12;
        for (int r = 0; r < 12; ++r) { double xy = 0, xx = 1e-12, yy = 1e-12; for (int i = 0; i < 12; ++i) { const double u = chroma[(size_t) ((i + r) % 12)] - cm, v = p[i] - pm; xy += u * v; xx += u * u; yy += v * v; } 
            auto has = [&] (int st) { return chroma[(size_t) ((r + st) % 12)]; }; double len = 1e-12; for (double u : chroma) len += u * u;
            const double c = 0.5 * xy / std::sqrt (xx * yy) + 0.5 * (has (0) + 0.8 * has (md ? 3 : 4) + 0.8 * has (7)) / std::sqrt (len * 2.28); if (c > top) { if (r != k.root) next = top; top = c; k.root = r; k.mode = md; } else if (r != k.root && c > next) next = c; } }
    const double t4 = chroma[(size_t) ((k.root + 4) % 12)], t3 = chroma[(size_t) ((k.root + 3) % 12)], one = *std::max_element (chroma.begin(), chroma.end());
    if (std::max (t3, t4) < 0.12 * one || std::abs (t3 - t4) < 0.35 * std::max (t3, t4)) k.mode = -1; else k.mode = t3 > t4 ? 1 : 0;
    k.sure = (float) std::clamp ((top - 0.4) * 1.2 + (top - next), 0.0, 1.0); return k;
}
}
