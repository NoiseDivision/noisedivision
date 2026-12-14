#pragma once
// PEAKMAP: what consumes the headroom. Peak EVENTS (grouped, not one per sample), each with its sample peak, true peak
// (8x interpolated), duration, loudness around it, crest, how fast it rises, its signal character (with how sure that
// is), where its energy sits by band, and mid / side. Runs with the rest of VITALS' analysis (the engine's timer, from
// the ring of audio the plugin passes through): never on the audio thread.
//
// Honest labels: ENERGY SHARE is each band's share of the event's energy. It describes the event; it is not how much
// each band causes the broadband peak (phase decides that). CHARACTER is about the signal (transient, sustained, tonal,
// noise-like), not which instrument it is.
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <deque>
#include <vector>
#include <cmath>

namespace vt
{
struct PeakEvent
{
    int id = 0;
    juce::int64 start = 0, end = 0, peakAt = 0;   // analysis positions (samples)
    double t = 0;                                  // seconds since the analysis started
    float samplePk = -120, truePk = -120;          // dBFS, dBTP
    float durMs = 0, rmsDb = -120, crestDb = 0, riseMs = 0, punchDb = 0;   // punch: the peak over the 50 ms before it
    float lPk = -120, rPk = -120, mPk = -120, sPk = -120, sideShare = 0;   // side share: % of the event's energy in the side
    int cls = 3; float conf = 0;                   // CHARACTER (see className) and how sure (0..1)
    static constexpr int kBands = 7;
    std::array<float, kBands> share {}, sideOf {}; // % of the event's energy per band; how much of each band is side (%)
    int dominant = 0;
};

class PeakMap
{
public:
    static constexpr int kBands = PeakEvent::kBands;
    static const char* bandName (int b) { static const char* n[] = { "20-100", "100-250", "250-1K", "1-2.5K", "2.5-5K", "5-10K", "10-20K" }; return n[juce::jlimit (0, kBands - 1, b)]; }
    static double bandLo (int b) { static const double f[] = { 20, 100, 250, 1000, 2500, 5000, 10000, 20000 }; return f[juce::jlimit (0, kBands, b)]; }
    static const char* className (int c) { static const char* n[] = { "SHARP TRANSIENT", "SHORT TRANSIENT", "SUSTAINED PEAK", "COMPLEX", "TONAL", "NOISE-LIKE" }; return n[juce::jlimit (0, 5, c)]; }

    // the settings: how far under the recent loudest peak an event starts (dB); the shortest gap between events (ms)
    float sensitivityDb = 3.0f, gapMs = 25.0f;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // 8x interpolation for the true peak: a windowed sinc, 8 phases of 16 taps
        for (int p = 0; p < kOver; ++p)
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = (k - kTaps / 2 + 1) - (double) p / kOver;   // where this tap sits from the point
                const double w = 0.42 + 0.5 * std::cos (juce::MathConstants<double>::pi * x / (kTaps / 2)) + 0.08 * std::cos (2.0 * juce::MathConstants<double>::pi * x / (kTaps / 2));
                const double s = std::abs (x) < 1e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                taps[(size_t) p][(size_t) k] = (float) (s * std::max (0.0, w));
            }
        fft = std::make_unique<juce::dsp::FFT> (kFftOrder);
        fftBuf.assign ((size_t) (2 << kFftOrder), 0.0f); fftBuf2.assign ((size_t) (2 << kFftOrder), 0.0f);
        win.resize ((size_t) (1 << kFftOrder));
        for (size_t i = 0; i < win.size(); ++i) win[i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (win.size() - 1));
        reset();
    }
    void reset()
    {
        events.clear(); pending.clear(); nextId = 1; selected = -1; maxSample = maxTrue = -120.0f; refLin = 0; inEvent = false; seen = 0; total = 0;
        std::fill (hl.begin(), hl.end(), 0.0f); std::fill (hr.begin(), hr.end(), 0.0f); hEnd = 0; lastEnd = -(1 << 30);
        hist.fill (0);
    }

    // new audio (pos: the analysis position of its first sample)
    void process (const float* l, const float* r, int n, juce::int64 pos)
    {
        if (fs <= 0) return;
        const double decay = std::pow (10.0, -1.5 / 20.0 / fs);       // the reference falls 1.5 dB a second
        const float floorLin = 0.0158f;                                 // nothing under -36 dBFS is an event
        // an event ends when the level dips: more than 6 ms without a sample within 3 dB of its peak (so a kick's decay
        // ends it, and the next hit is its own event, even on a dense mix where the level never falls far), or after
        // half a second (a steady tone, or a master limited flat)
        const int gap = std::max (1, (int) (gapMs * 0.001 * fs)), maxLen = (int) (0.5 * fs), bridge = (int) (0.006 * fs);
        for (int i = 0; i < n; ++i)
        {
            const juce::int64 p = pos + i;
            hl[(size_t) (p & kHMask)] = l[i]; hr[(size_t) (p & kHMask)] = r[i]; hEnd = p + 1;
            const float a = std::max (std::abs (l[i]), std::abs (r[i]));
            refLin = std::max ((double) a, refLin * decay);
            const float thr = std::max (floorLin, (float) refLin * std::pow (10.0f, -sensitivityDb / 20.0f));
            if (! inEvent)
            {
                if (a > thr && p - lastEnd >= gap) { inEvent = true; cur = {}; cur.start = p; cur.peakAt = p; pk = a; below = 0; evThr = thr; lastNear = p; }
            }
            else
            {
                if (a > pk) { pk = a; cur.peakAt = p; }
                if (a >= pk * 0.708f) lastNear = p;
                below = a < evThr * 0.708f ? below + 1 : 0;                  // 3 dB of hysteresis under where it started
                if (below >= gap || p - lastNear > bridge || p - cur.start >= maxLen) { cur.end = p - below; pending.push_back (cur); inEvent = false; lastEnd = p; }
            }
        }
        seen = pos + n;
        // measure each closed event once the audio after its peak is in (the FFT around the peak needs it)
        // (and the 400 ms after it, for how long it stays near its peak)
        while (! pending.empty() && hEnd >= pending.front().peakAt + std::max ((juce::int64) (1 << (kFftOrder - 1)), (juce::int64) (kLook * fs)) + kTaps && hEnd >= pending.front().end + kTaps)
        {
            auto e = pending.front(); pending.erase (pending.begin()); close (e);   // (not cur: that is the event being found)
        }
    }

    std::deque<PeakEvent> events;                  // in the order found (the strongest kKeep)
    int selected = -1;                             // the id of the event the modules show (-1: the strongest recent one)
    float maxSample = -120, maxTrue = -120;        // the highest of the session's events
    std::array<int, 60> hist {};                   // events by true peak, 0.5 dB steps from -27 to +3 dBTP
    juce::int64 seen = 0;                          // analysis position analysed up to
    int total = 0;                                 // events found this session (the list keeps the strongest 400)
    // events this session within dB of the highest, a minute (from the histogram: all of them, not just the kept)
    double nearTopPerMin (float dB) const
    {
        int n = 0; for (int b = 0; b < 60; ++b) if (-27.0f + (b + 1) * 0.5f > maxTrue - dB) n += hist[(size_t) b];
        return seen > 0 ? n * 60.0 * fs / (double) seen : 0.0;
    }

    const PeakEvent* find (int id) const { for (auto& e : events) if (e.id == id) return &e; return nullptr; }
    // the event the detail modules show: the chosen one, else the highest true peak of the last 20 s
    const PeakEvent* focus() const
    {
        if (auto* e = find (selected)) return e;
        const PeakEvent* best = nullptr;
        for (auto& e : events) if (seen - e.peakAt < (juce::int64) (20.0 * fs) && (best == nullptr || e.truePk > best->truePk)) best = &e;
        return best;
    }
    double rate() const { return fs; }

private:
    static constexpr double kLook = 0.4;   // how far either side of the peak its length is measured
    static constexpr int kOver = 8, kTaps = 16, kFftOrder = 12, kKeep = 400;
    static constexpr int kHBits = 17; static constexpr juce::int64 kHMask = (1 << kHBits) - 1;   // ~2.7 s at 48 kHz of history
    double fs = 0, refLin = 0; bool inEvent = false; float pk = 0, evThr = 0; int below = 0; juce::int64 lastNear = 0, lastEnd = -(1 << 30);
    PeakEvent cur; int nextId = 1;
    std::array<std::array<float, kTaps>, kOver> taps {};
    std::vector<float> hl = std::vector<float> ((size_t) 1 << kHBits, 0.0f), hr = std::vector<float> ((size_t) 1 << kHBits, 0.0f); juce::int64 hEnd = 0;
    std::vector<PeakEvent> pending;   // closed, waiting for the audio after the peak
    std::unique_ptr<juce::dsp::FFT> fft; std::vector<float> fftBuf, fftBuf2, win;

    // the history, by analysis position (zero outside what it holds)
    float L (juce::int64 p) const { return p >= 0 && p < hEnd && hEnd - p <= (1 << kHBits) ? hl[(size_t) (p & kHMask)] : 0.0f; }
    float R (juce::int64 p) const { return p >= 0 && p < hEnd && hEnd - p <= (1 << kHBits) ? hr[(size_t) (p & kHMask)] : 0.0f; }
    static float db (double v) { return (float) (20.0 * std::log10 (std::max (1.0e-9, v))); }

    float truePeak (juce::int64 h0, juce::int64 h1) const
    {
        double m = 0;
        for (juce::int64 p = h0; p <= h1; ++p)
            for (int ch = 0; ch < 2; ++ch)
            {
                m = std::max (m, (double) std::abs (ch ? R (p) : L (p)));
                for (int ph = 1; ph < kOver; ++ph)
                {
                    double s = 0;
                    for (int k = 0; k < kTaps; ++k) { const auto q = p + k - kTaps / 2 + 1; s += taps[(size_t) ph][(size_t) k] * (ch ? R (q) : L (q)); }
                    m = std::max (m, std::abs (s));
                }
            }
        return db (m);
    }

    void close (PeakEvent e)
    {
        e.id = nextId++;
        const juce::int64 h0 = e.start, h1 = std::max (e.start, e.end), hp = e.peakAt;
        e.t = (double) e.peakAt / fs;
        // its length: how long it stays within 3 dB of its peak (gaps under 6 ms bridged, so a bass wave's cycles count as one)
        {
            const double top = std::max (std::abs (L (hp)), std::abs (R (hp))) * 0.708;
            const int bridge = (int) (0.006 * fs), look = (int) (kLook * fs);
            auto lv = [&] (juce::int64 p) { return std::max (std::abs (L (p)), std::abs (R (p))); };
            juce::int64 a = hp, b = hp;
            for (juce::int64 p = hp - 1, last = hp; p >= hp - look && last - p <= bridge; --p) if (lv (p) >= top) { last = p; a = p; }
            for (juce::int64 p = hp + 1, last = hp; p <= hp + look && p - last <= bridge; ++p) if (lv (p) >= top) { last = p; b = p; }
            e.durMs = (float) ((b - a + 1) * 1000.0 / fs);
        }
        double sq = 0, ms = 0, ss = 0, lp = 0, rp = 0, mp = 0, sp = 0; int cnt = 0;
        for (juce::int64 p = h0; p <= h1; ++p)
        {
            const double a = L (p), b = R (p), m = 0.5 * (a + b), s = 0.5 * (a - b);
            sq += 0.5 * (a * a + b * b); ms += m * m; ss += s * s; ++cnt;
            lp = std::max (lp, std::abs (a)); rp = std::max (rp, std::abs (b)); mp = std::max (mp, std::abs (m)); sp = std::max (sp, std::abs (s));
        }
        e.samplePk = db (std::max (lp, rp)); e.lPk = db (lp); e.rPk = db (rp); e.mPk = db (mp); e.sPk = db (sp);
        e.rmsDb = db (std::sqrt (sq / std::max (1, cnt))); e.crestDb = e.samplePk - e.rmsDb;
        e.sideShare = (float) (ms + ss > 1e-18 ? 100.0 * ss / (ms + ss) : 0.0);
        e.truePk = std::max (e.samplePk, truePeak (h0 - 2, h1 + 2));
        // how it rises: a 1 ms envelope (warmed up first) over the 30 ms before the peak, from 10% to 90% of the way
        // from the lowest point in that window (what was already playing) to the peak
        {
            const int pre = (int) (0.030 * fs), warm = (int) (0.010 * fs); const double a1 = 1.0 - std::exp (-1.0 / (0.001 * fs));
            std::vector<double> env ((size_t) pre + 1); double v = 0;
            for (int k = -warm; k <= pre; ++k) { const auto p = hp - pre + k; v += a1 * (std::max (std::abs (L (p)), std::abs (R (p))) - v); if (k >= 0) env[(size_t) k] = v; }
            const double top = std::max (1e-9, env.back()); double lo = top; int lowAt = pre;
            for (int k = pre; k >= 0; --k) if (env[(size_t) k] < lo) { lo = env[(size_t) k]; lowAt = k; }
            int i10 = lowAt, i90 = pre;
            for (int k = pre; k >= lowAt; --k) if (env[(size_t) k] < lo + 0.9 * (top - lo)) { i90 = k; break; }
            for (int k = i90; k >= lowAt; --k) if (env[(size_t) k] < lo + 0.1 * (top - lo)) { i10 = k; break; }
            e.riseMs = (float) ((i90 - i10) * 1000.0 / fs);
            double bsq = 0; const int b = (int) (0.050 * fs);
            for (int k = 1; k <= b; ++k) { const auto p = h0 - k; bsq += 0.5 * (L (p) * L (p) + R (p) * R (p)); }
            e.punchDb = e.samplePk - db (std::sqrt (bsq / b));
        }
        // where its energy sits: an FFT around the peak, mid and side, power per band
        double flatness = 0.5;
        {
            const int N = 1 << kFftOrder;
            std::fill (fftBuf.begin(), fftBuf.end(), 0.0f); std::fill (fftBuf2.begin(), fftBuf2.end(), 0.0f);
            for (int k = 0; k < N; ++k) { const auto p = hp - N / 2 + k; fftBuf[(size_t) k] = 0.5f * (L (p) + R (p)) * win[(size_t) k]; fftBuf2[(size_t) k] = 0.5f * (L (p) - R (p)) * win[(size_t) k]; }
            fft->performFrequencyOnlyForwardTransform (fftBuf.data()); fft->performFrequencyOnlyForwardTransform (fftBuf2.data());
            std::array<double, kBands> pm {}, ps {}; double lg = 0, ar = 0; int nf = 0;
            for (int k = 1; k < N / 2; ++k)
            {
                const double f = k * fs / N; const double m2 = (double) fftBuf[(size_t) k] * fftBuf[(size_t) k], s2 = (double) fftBuf2[(size_t) k] * fftBuf2[(size_t) k];
                for (int b = 0; b < kBands; ++b) if (f >= bandLo (b) && f < bandLo (b + 1)) { pm[(size_t) b] += m2; ps[(size_t) b] += s2; break; }
                if (f > 30 && f < 16000) { lg += std::log (m2 + 1e-20); ar += m2; ++nf; }
            }
            if (nf > 0 && ar > 0) flatness = std::exp (lg / nf) / (ar / nf + 1e-20);
            double tot = 0; for (int b = 0; b < kBands; ++b) tot += pm[(size_t) b] + ps[(size_t) b];
            float best = -1;
            for (int b = 0; b < kBands; ++b)
            {
                const double t = pm[(size_t) b] + ps[(size_t) b];
                e.share[(size_t) b] = (float) (tot > 1e-20 ? 100.0 * t / tot : 0.0);
                e.sideOf[(size_t) b] = (float) (t > 1e-20 ? 100.0 * ps[(size_t) b] / t : 0.0);
                if (e.share[(size_t) b] > best) { best = e.share[(size_t) b]; e.dominant = b; }
            }
        }
        // CHARACTER: soft scores from rise, length, crest and how noise-like the spectrum is; the winner and its margin
        {
            auto ramp = [] (double x, double a, double b) { return juce::jlimit (0.0, 1.0, (x - a) / (b - a)); };   // 0 at a, 1 at b
            const double dur = e.durMs, rise = e.riseMs, crest = e.crestDb, punch = e.punchDb;
            std::array<double, 6> s {};
            s[0] = ramp (-rise, -3.0, -0.8) * ramp (-dur, -40.0, -15.0) * ramp (punch, 4.0, 10.0);             // sharp transient
            s[1] = ramp (-rise, -20.0, -6.0) * ramp (rise, 1.5, 4.0) * ramp (-dur, -160.0, -60.0) * ramp (punch, 2.0, 6.0);   // short transient (a body, e.g. a kick's first wave)
            s[2] = std::max (ramp (dur, 150.0, 350.0), ramp (-crest, -6.0, -3.5) * ramp (dur, 30.0, 80.0));   // sustained (a low crest only counts over a while)
            s[4] = ramp (-flatness, -0.12, -0.03) * ramp (dur, 40.0, 120.0);                                  // tonal
            s[5] = ramp (flatness, 0.35, 0.6) * ramp (dur, 5.0, 20.0);                                       // noise-like (a burst, not a click)
            s[3] = 0.3;                                                                                       // complex: when nothing fits well
            int best = 3; for (int c = 0; c < 6; ++c) if (s[(size_t) c] > s[(size_t) best]) best = c;
            double second = 0; for (int c = 0; c < 6; ++c) if (c != best) second = std::max (second, s[(size_t) c]);
            // how sure: how clearly the winner beats the runner-up (50% = a coin toss, 100% = nothing else fits)
            e.cls = best; e.conf = (float) (0.5 + 0.5 * (s[(size_t) best] - second) / std::max (1e-6, s[(size_t) best]));
            if (best == 3) e.conf = (float) (0.35 + 0.25 * (0.3 - second) / 0.3);   // COMPLEX means nothing fits: never sure
        }
        maxSample = std::max (maxSample, e.samplePk); maxTrue = std::max (maxTrue, e.truePk);
        ++hist[(size_t) juce::jlimit (0, 59, (int) std::floor ((e.truePk + 27.0f) * 2.0f))];
        ++total; events.push_back (e);
        // full: drop the lowest (never the chosen one), so the session's strongest stay
        if ((int) events.size() > kKeep)
        {
            auto low = events.end();
            for (auto it = events.begin(); it != events.end(); ++it) if (it->id != selected && (low == events.end() || it->truePk < low->truePk)) low = it;
            if (low != events.end()) events.erase (low);
        }
    }
};
}
