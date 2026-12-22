// VERDICT, the verdicts on the song's tone (what the balance stage acts on). No JUCE in here.
//
// Two engines from VITALS, read from the whole song instead of from the last minute:
//   - the tonal balance: the song's spectrum in 1/3 octaves against the EDM range (the same tables and the same
//     levelling as VITALS and TRANSPLANT: +4.5 dB/oct tilt, levelled on the 100 Hz - 5 kHz mean), and each part of
//     the song against the song as a whole;
//   - the peak map: the peak events (what uses up the headroom), and what the loudest of them have in common.
// Each verdict says what was seen, how sure that is, and what move (if any) the balance stage would make.
// How sure: for the range, how far outside and for how much of the song; for a part of the song, how far from the
// rest (most often that is the arrangement, so it is never rated above 50 %: shown, and made only if you say so);
// for the peak verdicts, VITALS' own figures. These are rules, not fitted to listening tests.
#pragma once
#include "VerdictAnalysis.h"
#include <array>
#include <cstdint>
#include <deque>
#include <string>

namespace verdict
{
// ---------------------------------------------------------------------------------------------------- the peak map
struct PeakEvent
{
    int64_t start = 0, end = 0, peakAt = 0; double t = 0;      // samples at the analysis rate; seconds into the song
    float samplePk = -120, truePk = -120, durMs = 0, rmsDb = -120, crestDb = 0, riseMs = 0, punchDb = 0, sideShare = 0;
    int cls = 3; float conf = 0;                                // 0 sharp transient, 1 short transient, 2 sustained, 3 complex, 4 tonal, 5 noise-like
    std::array<float, 7> share {};                              // % of its energy in 20-100, 100-250, 250-1k, 1-2.5k, 2.5-5k, 5-10k, 10-20k
};

class PeakLog
{
public:
    static constexpr int kBands = 7;
    static double bandLo (int b) { static const double f[] = { 20, 100, 250, 1000, 2500, 5000, 10000, 20000 }; return f[std::clamp (b, 0, kBands)]; }
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (int p = 0; p < kOver; ++p) for (int k = 0; k < kTaps; ++k)
        {
            const double x = (k - kTaps / 2 + 1) - (double) p / kOver, w = 0.42 + 0.5 * std::cos (kPi * x / (kTaps / 2)) + 0.08 * std::cos (2.0 * kPi * x / (kTaps / 2));
            const double s = std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x); taps[(size_t) p][(size_t) k] = (float) (s * std::max (0.0, w));
        }
        fft.init (kN); bufM.resize ((size_t) kN); bufS.resize ((size_t) kN); win.resize ((size_t) kN); for (int i = 0; i < kN; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * (float) kPi * (float) i / (float) (kN - 1));
        hl.assign ((size_t) 1 << kHBits, 0.0f); hr.assign ((size_t) 1 << kHBits, 0.0f); clearAll();
    }
    void clearAll() { events.clear(); pending.clear(); maxSample = maxTrue = -120.0f; refLin = 0; inEvent = false; hStart = hEnd = 0; expect = -1; lastEnd = -(1 << 30); }
    // new audio, at its place in the song (samples). A jump starts a fresh look; a part heard again replaces what was found there.
    void process (const float* l, const float* r, int n, int64_t pos)
    {
        if (fs <= 0 || n <= 0) return;
        if (pos != expect) { inEvent = false; pending.clear(); hStart = pos; hEnd = pos; refLin = 0; lastEnd = pos - (1 << 20); }
        expect = pos + n;
        for (auto it = events.begin(); it != events.end();) if (it->peakAt >= pos && it->peakAt < pos + n) it = events.erase (it); else ++it;
        const double decay = std::pow (10.0, -1.5 / 20.0 / fs); const float floorLin = 0.0158f;
        const int gap = std::max (1, (int) (0.025 * fs)), maxLen = (int) (0.5 * fs), bridge = (int) (0.006 * fs);
        for (int i = 0; i < n; ++i)
        {
            const int64_t p = pos + i; const float a0 = std::isfinite (l[i]) ? l[i] : 0.0f, b0 = std::isfinite (r[i]) ? r[i] : 0.0f;
            hl[(size_t) (p & kHMask)] = a0; hr[(size_t) (p & kHMask)] = b0; hEnd = p + 1;
            const float a = std::max (std::abs (a0), std::abs (b0)); refLin = std::max ((double) a, refLin * decay);
            const float thr = std::max (floorLin, (float) refLin * 0.708f);      // an event starts within 3 dB of the recent loudest peak
            if (! inEvent) { if (a > thr && p - lastEnd >= gap) { inEvent = true; cur = PeakEvent(); cur.start = p; cur.peakAt = p; pk = a; below = 0; evThr = thr; lastNear = p; } }
            else
            {
                if (a > pk) { pk = a; cur.peakAt = p; } if (a >= pk * 0.708f) lastNear = p; below = a < evThr * 0.708f ? below + 1 : 0;
                if (below >= gap || p - lastNear > bridge || p - cur.start >= maxLen) { cur.end = p - below; pending.push_back (cur); inEvent = false; lastEnd = p; }
            }
        }
        while (! pending.empty() && hEnd >= pending.front().peakAt + std::max ((int64_t) (kN / 2), (int64_t) (kLook * fs)) + kTaps && hEnd >= pending.front().end + kTaps) { auto e = pending.front(); pending.erase (pending.begin()); close (e); }
    }
    std::deque<PeakEvent> events; float maxSample = -120, maxTrue = -120;
    double rate() const { return fs; }

private:
    static constexpr double kLook = 0.4; static constexpr int kOver = 8, kTaps = 16, kN = 4096, kKeep = 600, kHBits = 17; static constexpr int64_t kHMask = (1 << kHBits) - 1;
    double fs = 0, refLin = 0; bool inEvent = false; float pk = 0, evThr = 0; int below = 0; int64_t lastNear = 0, lastEnd = 0, hStart = 0, hEnd = 0, expect = -1; PeakEvent cur;
    std::array<std::array<float, kTaps>, kOver> taps {}; std::vector<float> hl, hr, win; std::vector<PeakEvent> pending; FFT fft; std::vector<std::complex<float>> bufM, bufS;
    float L (int64_t p) const { return p >= hStart && p < hEnd && hEnd - p <= (1 << kHBits) ? hl[(size_t) (p & kHMask)] : 0.0f; }
    float R (int64_t p) const { return p >= hStart && p < hEnd && hEnd - p <= (1 << kHBits) ? hr[(size_t) (p & kHMask)] : 0.0f; }
    static float db (double v) { return (float) (20.0 * std::log10 (std::max (1.0e-9, v))); }
    float truePeak (int64_t h0, int64_t h1) const
    {
        double m = 0;
        for (int64_t p = h0; p <= h1; ++p) for (int ch = 0; ch < 2; ++ch)
        {
            m = std::max (m, (double) std::abs (ch ? R (p) : L (p)));
            for (int ph = 1; ph < kOver; ++ph) { double s = 0; for (int k = 0; k < kTaps; ++k) { const auto q = p + k - kTaps / 2 + 1; s += taps[(size_t) ph][(size_t) k] * (ch ? R (q) : L (q)); } m = std::max (m, std::abs (s)); }
        }
        return db (m);
    }
    void close (PeakEvent e)
    {
        const int64_t h0 = e.start, h1 = std::max (e.start, e.end), hp = e.peakAt; e.t = (double) e.peakAt / fs;
        auto lv = [&] (int64_t p) { return std::max (std::abs (L (p)), std::abs (R (p))); };
        {   // its length: how long it stays within 3 dB of its peak (gaps under 6 ms bridged)
            const double top = lv (hp) * 0.708; const int bridge = (int) (0.006 * fs), look = (int) (kLook * fs); int64_t a = hp, b = hp;
            for (int64_t p = hp - 1, last = hp; p >= hp - look && last - p <= bridge; --p) if (lv (p) >= top) { last = p; a = p; }
            for (int64_t p = hp + 1, last = hp; p <= hp + look && p - last <= bridge; ++p) if (lv (p) >= top) { last = p; b = p; }
            e.durMs = (float) ((b - a + 1) * 1000.0 / fs);
        }
        double sq = 0, ms = 0, ss = 0, lp = 0, rp = 0; int cnt = 0;
        for (int64_t p = h0; p <= h1; ++p) { const double a = L (p), b = R (p), m = 0.5 * (a + b), s = 0.5 * (a - b); sq += 0.5 * (a * a + b * b); ms += m * m; ss += s * s; ++cnt; lp = std::max (lp, std::abs (a)); rp = std::max (rp, std::abs (b)); }
        e.samplePk = db (std::max (lp, rp)); e.rmsDb = db (std::sqrt (sq / std::max (1, cnt))); e.crestDb = e.samplePk - e.rmsDb; e.sideShare = (float) (ms + ss > 1e-18 ? 100.0 * ss / (ms + ss) : 0.0);
        e.truePk = std::max (e.samplePk, truePeak (h0 - 2, h1 + 2));
        {   // how it rises (10 % to 90 % over the 30 ms before the peak), and how far it stands over the 50 ms before it
            const int pre = (int) (0.030 * fs), warm = (int) (0.010 * fs); const double a1 = 1.0 - std::exp (-1.0 / (0.001 * fs)); std::vector<double> env ((size_t) pre + 1); double v = 0;
            for (int k = -warm; k <= pre; ++k) { v += a1 * (lv (hp - pre + k) - v); if (k >= 0) env[(size_t) k] = v; }
            const double top = std::max (1e-9, env.back()); double lo = top; int lowAt = pre; for (int k = pre; k >= 0; --k) if (env[(size_t) k] < lo) { lo = env[(size_t) k]; lowAt = k; }
            int i10 = lowAt, i90 = pre; for (int k = pre; k >= lowAt; --k) if (env[(size_t) k] < lo + 0.9 * (top - lo)) { i90 = k; break; } for (int k = i90; k >= lowAt; --k) if (env[(size_t) k] < lo + 0.1 * (top - lo)) { i10 = k; break; }
            e.riseMs = (float) ((i90 - i10) * 1000.0 / fs); double bsq = 0; const int b = (int) (0.050 * fs); for (int k = 1; k <= b; ++k) { const auto p = h0 - k; bsq += 0.5 * (L (p) * L (p) + R (p) * R (p)); } e.punchDb = e.samplePk - db (std::sqrt (bsq / b));
        }
        double flatness = 0.5;
        {   // where its energy sits
            for (int k = 0; k < kN; ++k) { const auto p = hp - kN / 2 + k; bufM[(size_t) k] = { 0.5f * (L (p) + R (p)) * win[(size_t) k], 0.0f }; bufS[(size_t) k] = { 0.5f * (L (p) - R (p)) * win[(size_t) k], 0.0f }; }
            fft.run (bufM); fft.run (bufS); std::array<double, kBands> pw {}; double lg = 0, ar = 0, tot = 0; int nf = 0;
            for (int k = 1; k < kN / 2; ++k)
            {
                const double f = k * fs / kN, m2 = std::norm (bufM[(size_t) k]), s2 = std::norm (bufS[(size_t) k]);
                for (int b = 0; b < kBands; ++b) if (f >= bandLo (b) && f < bandLo (b + 1)) { pw[(size_t) b] += m2 + s2; break; }
                if (f > 30 && f < 16000) { lg += std::log (m2 + 1e-20); ar += m2; ++nf; }
            }
            if (nf > 0 && ar > 0) flatness = std::exp (lg / nf) / (ar / nf + 1e-20); for (double v : pw) tot += v; for (int b = 0; b < kBands; ++b) e.share[(size_t) b] = (float) (tot > 1e-20 ? 100.0 * pw[(size_t) b] / tot : 0.0);
        }
        {   // its character, and how clearly
            auto ramp = [] (double x, double a, double b) { return std::clamp ((x - a) / (b - a), 0.0, 1.0); }; const double dur = e.durMs, rise = e.riseMs, crest = e.crestDb, punch = e.punchDb; std::array<double, 6> s {};
            s[0] = ramp (-rise, -3.0, -0.8) * ramp (-dur, -40.0, -15.0) * ramp (punch, 4.0, 10.0); s[1] = ramp (-rise, -20.0, -6.0) * ramp (rise, 1.5, 4.0) * ramp (-dur, -160.0, -60.0) * ramp (punch, 2.0, 6.0);
            s[2] = std::max (ramp (dur, 150.0, 350.0), ramp (-crest, -6.0, -3.5) * ramp (dur, 30.0, 80.0)); s[4] = ramp (-flatness, -0.12, -0.03) * ramp (dur, 40.0, 120.0); s[5] = ramp (flatness, 0.35, 0.6) * ramp (dur, 5.0, 20.0); s[3] = 0.3;
            int best = 3; for (int c = 0; c < 6; ++c) if (s[(size_t) c] > s[(size_t) best]) best = c; double second = 0; for (int c = 0; c < 6; ++c) if (c != best) second = std::max (second, s[(size_t) c]);
            e.cls = best; e.conf = (float) (0.5 + 0.5 * (s[(size_t) best] - second) / std::max (1e-6, s[(size_t) best])); if (best == 3) e.conf = (float) (0.35 + 0.25 * (0.3 - second) / 0.3);
        }
        maxSample = std::max (maxSample, e.samplePk); maxTrue = std::max (maxTrue, e.truePk); events.push_back (e);
        if ((int) events.size() > kKeep) { auto low = events.begin(); for (auto it = events.begin(); it != events.end(); ++it) if (it->truePk < low->truePk) low = it; events.erase (low); }
    }
};

// ---------------------------------------------------------------------------------------------------- the tonal balance
constexpr int kToneBands = 31;
inline const float kToneHz[kToneBands] = { 20, 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
// the EDM range (VITALS / TRANSPLANT): 1/3 octaves on a +4.5 dB/oct tilt, levelled on the 100 Hz - 5 kHz mean
inline const float kRangeLo[kToneBands] = { -36, -31, -25, -8, -2.5f, -1.5f, -2, -1.5f, -1.5f, -2, -4.5f, -5.5f, -5.5f, -4, -4, -3.5f, -3.5f, -3.5f, -3, -3, -3, -3, -3, -3, -3, -2.5f, -2.5f, -3, -4, -7, -14 };
inline const float kRangeHi[kToneBands] = { 4, 8, 12, 15, 16, 16, 16, 16, 15.5f, 14, 10, 6, 3, 2, 1.5f, 2, 1.5f, 1.5f, 2, 2, 2, 2.5f, 3, 3, 3.5f, 5, 5.5f, 6, 5.5f, 4, 1 };
constexpr int kToneFirst = 3, kToneLast = 28;      // 40 Hz .. 12.5 kHz (what the song map holds)

struct ToneFind
{
    int kind = 0;                       // 0 outside the range, 1 a part of the song against the rest, 2 from the peak map (with a move), 3 from the peak map (a note: nothing an equaliser should do)
    double hz = 1000; float widthOct = 1, amountDb = 0, gainDb = 0, share = 0, confidence = 0; bool whole = true;
    std::vector<Section> sections; std::string title, reason, advice;
};
struct ToneReport { std::vector<ToneFind> finds; std::array<float, kToneBands> curve {}; bool hasCurve = false; int peakEvents = 0; float maxTruePk = -120; };

inline std::string hzName (double f) { char b[32]; if (f >= 1000) std::snprintf (b, sizeof b, f >= 9950 ? "%.0fk" : "%.1fk", f / 1000.0); else std::snprintf (b, sizeof b, "%.0f", f); std::string s (b); const auto p = s.find (".0k"); if (p != std::string::npos) s.erase (p, 2); return s; }
inline std::string clockName (double s) { char b[16]; const int t = (int) std::max (0.0, s); std::snprintf (b, sizeof b, "%d:%02d", t / 60, t % 60); return b; }

inline ToneReport toneVerdict (const Analyzer& an, const PeakLog& peaks, bool fullMix)
{
    ToneReport rep; auto sig = [] (double z) { return 1.0 / (1.0 + std::exp (-z)); };
    auto fmt = [] (const char* f, double a = 0, double b = 0) { char s[200]; std::snprintf (s, sizeof s, f, a, b); return std::string (s); };
    const int F = an.numFrames(); const double fps = an.framesPerSecond(), blockSec = 4.0; const int per = std::max (1, (int) std::lround (fps * blockSec)), nb = F / per;
    static const std::array<float, 256> lut = [] { std::array<float, 256> t {}; for (int i = 0; i < 256; ++i) t[(size_t) i] = std::pow (10.0f, fromQ ((uint8_t) i) / 10.0f); return t; }();
    const int nt = kToneLast - kToneFirst + 1;
    auto curveOf = [&] (const std::vector<double>& P, float* Z)      // P: mean power per map bin
    {
        double m = 0; int mn = 0;
        for (int i = 0; i < nt; ++i)
        {
            const double f = kToneHz[kToneFirst + i], c = hzToBin (f), sg = kPerOct / 6.0; double acc = 0, w = 0;
            for (int k = std::max (0, (int) (c - 3 * sg)); k <= std::min (kBins - 1, (int) (c + 3 * sg)); ++k) { const double ww = std::exp (-0.5 * ((k - c) / sg) * ((k - c) / sg)); acc += ww * P[(size_t) k]; w += ww; }
            Z[i] = (float) (10.0 * std::log10 (acc / std::max (1e-12, w) + 1e-14) + 4.5 * std::log2 (f / 1000.0)); if (f >= 100 && f <= 5000) { m += Z[i]; ++mn; }
        }
        for (int i = 0; i < nt; ++i) Z[i] -= (float) (m / std::max (1, mn));
    };
    std::vector<std::array<float, 32>> Zt ((size_t) std::max (0, nb)); std::vector<char> loud ((size_t) std::max (0, nb), 0); std::vector<double> lvl ((size_t) std::max (0, nb), -200.0), song ((size_t) kBins, 0.0); int nLoud = 0;
    // (only the full parts of the song are judged, within 10 dB of its loudest: a breakdown is meant to sound different)
    if (nb >= 3)
    {
        std::vector<std::vector<double>> P ((size_t) nb, std::vector<double> ((size_t) kBins, 0.0)); double top = -200;
        for (int b = 0; b < nb; ++b)
        {
            int cnt = 0; auto& p = P[(size_t) b];
            for (int f = b * per; f < (b + 1) * per; ++f) if (const uint8_t* r = an.row (f)) { for (int k = 0; k < kBins; ++k) p[(size_t) k] += lut[r[k]]; ++cnt; }
            if (cnt * 2 < per) continue; double tot = 0; for (auto& v : p) { v /= cnt; tot += v; } lvl[(size_t) b] = 10.0 * std::log10 (tot + 1e-14); top = std::max (top, lvl[(size_t) b]);
        }
        for (int b = 0; b < nb; ++b) if (lvl[(size_t) b] > top - 10.0) { loud[(size_t) b] = 1; ++nLoud; for (int k = 0; k < kBins; ++k) song[(size_t) k] += P[(size_t) b][(size_t) k]; curveOf (P[(size_t) b], Zt[(size_t) b].data()); }
    }
    float Zs[32] {}; const bool has = nLoud >= 3;
    if (has) { for (auto& v : song) v /= nLoud; curveOf (song, Zs); rep.hasCurve = true; for (int i = 0; i < nt; ++i) rep.curve[(size_t) (kToneFirst + i)] = Zs[i]; }
    auto lo = [] (int i) { return kRangeLo[kToneFirst + i]; }; auto hi = [] (int i) { return kRangeHi[kToneFirst + i]; };
    auto outBy = [&] (float z, int i) { return z > hi (i) ? z - hi (i) : z < lo (i) ? z - lo (i) : 0.0f; };
    auto sectionsOf = [&] (const std::vector<char>& in) { std::vector<Section> s; int gapLeft = 0; for (int b = 0; b < nb; ++b) { if (in[(size_t) b]) { if (! s.empty() && gapLeft > 0) s.back().to = (float) ((b + 1) * blockSec); else s.push_back ({ (float) (b * blockSec), (float) ((b + 1) * blockSec) }); gapLeft = 2; } else if (gapLeft > 0) --gapLeft; } return s; };
    std::vector<int> taken ((size_t) nt, 0);      // bands a range verdict already speaks for (+1 too much, -1 too little)

    // ---- the song against the range
    if (has && fullMix)
        for (int i = 0; i < nt;)
        {
            const float d = outBy (Zs[i], i); if (std::abs (d) < 0.75f) { ++i; continue; }
            int j = i; while (j + 1 < nt && outBy (Zs[j + 1], j + 1) * d > 0 && std::abs (outBy (Zs[j + 1], j + 1)) >= 0.75f) ++j;
            int pkI = i; double wsum = 0, lf = 0; for (int k = i; k <= j; ++k) { const double a = std::abs (outBy (Zs[k], k)); if (a > std::abs (outBy (Zs[pkI], pkI))) pkI = k; wsum += a; lf += a * std::log2 ((double) kToneHz[kToneFirst + k]); }
            const float amt = outBy (Zs[pkI], pkI);
            if (std::abs (amt) >= 1.5f)      // (VERDICT reads the curve within about 1 dB of VITALS)
            {
                ToneFind t; t.kind = 0; t.hz = std::pow (2.0, lf / wsum); t.widthOct = std::max (0.67f, (float) (j - i + 1) / 3.0f); t.amountDb = amt;
                std::vector<char> in ((size_t) nb, 0); int c = 0; for (int b = 0; b < nb; ++b) if (loud[(size_t) b] && outBy (Zt[(size_t) b][(size_t) pkI], pkI) * amt > 0 && std::abs (outBy (Zt[(size_t) b][(size_t) pkI], pkI)) >= 0.25f) { in[(size_t) b] = 1; ++c; }
                t.share = (float) c / (float) nLoud; t.whole = t.share >= 0.75f; t.sections = sectionsOf (in); t.confidence = (float) sig (1.2 * (std::abs (amt) - 2.0) + 3.0 * (t.share - 0.6));
                t.gainDb = (amt > 0 ? -1.0f : 1.0f) * std::clamp (0.5f * std::abs (amt), 0.5f, 2.5f);      // half the way back, 2.5 dB at most
                const std::string band = i == j ? hzName (kToneHz[kToneFirst + i]) + " Hz" : hzName (kToneHz[kToneFirst + i]) + "-" + hzName (kToneHz[kToneFirst + j]) + " Hz";
                t.title = (amt > 0 ? "TOO MUCH " : "TOO LITTLE ") + band; t.reason = fmt (amt > 0 ? "%.1f dB above the tonal balance range, through %.0f %% of the song." : "%.1f dB below the tonal balance range, through %.0f %% of the song.", std::abs (amt), 100.0 * t.share);
                rep.finds.push_back (t); for (int k = i; k <= j; ++k) taken[(size_t) k] = amt > 0 ? 1 : -1;
            }
            i = j + 1;
        }

    // ---- each part of the song against the song
    if (has)
    {
        struct Run { int band, b0, b1; float x; bool out; }; std::vector<Run> runs;
        for (int i = 0; i < nt; ++i)
        {
            std::vector<float> x ((size_t) nb, 0.0f); for (int b = 0; b < nb; ++b) if (loud[(size_t) b]) x[(size_t) b] = Zt[(size_t) b][(size_t) i] - Zs[i];
            std::vector<float> xm = x; for (int b = 1; b + 1 < nb; ++b) { float a = x[(size_t) b - 1], c = x[(size_t) b], d = x[(size_t) b + 1]; xm[(size_t) b] = std::max (std::min (a, c), std::min (std::max (a, c), d)); }
            for (int b = 0; b < nb;)
            {
                const float v = xm[(size_t) b]; if (! loud[(size_t) b] || std::abs (v) < 3.0f) { ++b; continue; }
                int e = b; while (e + 1 < nb && loud[(size_t) e + 1] && xm[(size_t) e + 1] * v > 0 && std::abs (xm[(size_t) e + 1]) >= 3.0f) ++e;
                if (e - b + 1 >= 3 && taken[(size_t) i] * v <= 0) { double s = 0, o = 0; for (int k = b; k <= e; ++k) { s += xm[(size_t) k]; o += outBy (Zt[(size_t) k][(size_t) i], i); } const int n = e - b + 1; runs.push_back ({ i, b, e, (float) (s / n), fullMix && (o / n) * v > 0.5 }); }
                b = e + 1;
            }
        }
        std::sort (runs.begin(), runs.end(), [] (const Run& a, const Run& b) { return std::abs (a.x) * (a.b1 - a.b0 + 1) > std::abs (b.x) * (b.b1 - b.b0 + 1); }); std::vector<Run> kept;
        for (auto& r : runs) { bool dup = false; for (auto& k : kept) if (std::abs (k.band - r.band) <= 3 && r.b0 <= k.b1 && k.b0 <= r.b1 && k.x * r.x > 0) { dup = true; break; } if (! dup && kept.size() < 6) kept.push_back (r); }
        for (auto& r : kept)
        {
            ToneFind t; t.kind = 1; t.hz = kToneHz[kToneFirst + r.band]; t.widthOct = 1.0f; t.amountDb = r.x; t.whole = false; t.share = (float) (r.b1 - r.b0 + 1) / (float) nLoud; t.sections.push_back ({ (float) (r.b0 * blockSec), (float) ((r.b1 + 1) * blockSec) });
            const double c = sig (0.9 * (std::abs (r.x) - 3.0) + 0.8); t.confidence = (float) (0.5 * c * (r.out ? 1.0 : 0.8)); t.gainDb = (r.x > 0 ? -1.0f : 1.0f) * std::clamp (0.4f * std::abs (r.x), 0.5f, 2.0f);
            const std::string when = clockName (r.b0 * blockSec) + "-" + clockName ((r.b1 + 1) * blockSec);
            t.title = std::string (r.x > 0 ? "MORE " : "LESS ") + hzName (t.hz) + " Hz IN " + when;
            t.reason = fmt (r.x > 0 ? "Around %.1f dB more here than in the song as a whole" : "Around %.1f dB less here than in the song as a whole", std::abs (r.x)) + (r.out ? ", and outside the tonal balance range there. It may still be the arrangement." : ". Probably the arrangement.");
            rep.finds.push_back (t);
        }
    }

    // ---- what the loudest peak events have in common (VITALS' PEAKMAP)
    rep.peakEvents = (int) peaks.events.size(); rep.maxTruePk = peaks.maxTrue;
    if (peaks.events.size() >= 8)
    {
        std::vector<const PeakEvent*> ev; for (auto& e : peaks.events) ev.push_back (&e); std::sort (ev.begin(), ev.end(), [] (auto* a, auto* b) { return a->truePk > b->truePk; });
        const size_t topN = std::min<size_t> (20, ev.size()); auto mean = [&] (auto f) { double s = 0; for (size_t i = 0; i < topN; ++i) s += f (*ev[i]); return s / (double) topN; };
        auto median = [&] (auto f) { std::vector<double> v; for (size_t i = 0; i < topN; ++i) v.push_back (f (*ev[i])); std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); return v[v.size() / 2]; };
        const double low = mean ([] (const PeakEvent& e) { return e.share[0] + e.share[1]; }), high = mean ([] (const PeakEvent& e) { return e.share[5] + e.share[6]; });
        const double side = median ([] (const PeakEvent& e) { return (double) e.sideShare; }), punch = median ([] (const PeakEvent& e) { return (double) e.punchDb; });
        int trans = 0, sus = 0, isp = 0, flat = 0; for (size_t i = 0; i < topN; ++i) { trans += ev[i]->cls <= 1; sus += ev[i]->cls == 2; isp += ev[i]->truePk - ev[i]->samplePk > 0.5f; flat += std::abs (ev[i]->samplePk - peaks.maxSample) < 0.05f; }
        auto conf = [] (double x, double a0, double a1) { return (float) std::clamp (0.5 + 0.47 * (x - a0) / (a1 - a0), 0.5, 0.97); };
        auto add = [&] (int kind, const char* title, std::string seen, const char* advice, float c, double hz = 1000, float gain = 0) { ToneFind t; t.kind = kind; t.title = title; t.reason = std::move (seen); t.advice = advice; t.confidence = c; t.hz = hz; t.widthOct = 1.5f; t.gainDb = gain; t.whole = true; rep.finds.push_back (t); };
        if (flat * 4 >= (int) topN * 3) add (3, "ALREADY LIMITED", fmt ("%.0f of the %.0f loudest peaks stop at the same level: a limiter or clipper has been here.", flat, (double) topN), "For what drives the peaks, put VERDICT before the limiter.", conf ((double) flat / topN, 0.75, 1.0));
        if (low > 55) add (2, "LOW END DRIVES THE PEAKS", fmt ("%.0f %% of the loudest peaks' energy is under 250 Hz.", low), "Kick and sub set the limiter's work. Better fixed at the kick and the bass than here.", conf (low, 55, 85), 80.0, -1.0f);
        if (trans * 2 >= (int) topN && punch > 6) add (3, "TRANSIENTS DRIVE THE PEAKS", std::string(), "Short hits use headroom without adding loudness. A job for a clipper, not an equaliser.", conf (punch, 6, 14));
        if (sus * 2 >= (int) topN && low > 45) add (3, "SUSTAINED LOW END", "Most of the loudest peaks are long and low-heavy.", "A limiter pumps on long bass peaks. Look at the bass level, not at faster limiting.", conf ((double) sus / topN, 0.5, 0.9));
        if (side > 30) add (3, "THE SIDE CARRIES THE PEAKS", fmt ("%.0f %% of the loudest peaks' energy is in the side.", side), "Wide hits raise the peaks in each channel. A matter of width, not of tone.", conf (side, 30, 55));
        if (high > 30) add (2, "HIGH-FREQUENCY PEAKS", fmt ("%.0f %% of the loudest peaks' energy is over 5 kHz.", high), "Bright percussion sets the peaks.", conf (high, 30, 60), 8000.0, -1.0f);
        if (isp * 4 >= (int) topN) add (3, "INTER-SAMPLE PEAKS", fmt ("%.0f of the %.0f loudest peaks read over 0.5 dB higher as true peak.", isp, (double) topN), "Converters and encoders can clip them. Use true-peak limiting or a lower ceiling.", conf ((double) isp / topN, 0.25, 0.75));
        // the third number of the transient line (three values, the helper takes two)
        for (auto& t : rep.finds) if (t.title == "TRANSIENTS DRIVE THE PEAKS") { char s[200]; std::snprintf (s, sizeof s, "%d of the %d loudest peaks are hits, %.1f dB over what comes before them.", trans, (int) topN, punch); t.reason = s; }
    }
    std::stable_sort (rep.finds.begin(), rep.finds.end(), [] (const ToneFind& a, const ToneFind& b) { return a.confidence > b.confidence; });
    if (rep.finds.size() > 12) rep.finds.resize (12);
    return rep;
}
}
