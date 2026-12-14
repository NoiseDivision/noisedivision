#include "Engine.h"
#include "Link.h"

namespace vt
{
namespace
{
    // 2nd-order Butterworth low and high pass
    Biquad lp (double fs, double f) { const double K = std::tan (kPi * f / fs), q = 0.70710678, a0 = 1 + K / q + K * K; Biquad b; b.b0 = K * K / a0; b.b1 = 2 * b.b0; b.b2 = b.b0; b.a1 = 2 * (K * K - 1) / a0; b.a2 = (1 - K / q + K * K) / a0; return b; }
    Biquad hp (double fs, double f) { const double K = std::tan (kPi * f / fs), q = 0.70710678, a0 = 1 + K / q + K * K; Biquad b; b.b0 = 1 / a0; b.b1 = -2 / a0; b.b2 = b.b0; b.a1 = 2 * (K * K - 1) / a0; b.a2 = (1 - K / q + K * K) / a0; return b; }
    void blackmanHarris (std::vector<float>& w, int n, double& gain)
    {
        w.resize ((size_t) n); double s = 0;
        for (int i = 0; i < n; ++i)
        {
            const double x = 2.0 * kPi * i / (n - 1);
            w[(size_t) i] = (float) (0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x));
            s += w[(size_t) i];
        }
        gain = 2.0 / s;   // a full-scale sine reads 0 dBFS
    }
}

void Engine::prepare (double sampleRate)
{
    fs = sampleRate;
    colLen = std::max (8, (int) std::lround (fs / 1500.0));
    lpLow = lp (fs, 200); hpMid = hp (fs, 200); lpMid = lp (fs, 3000); hpHigh = hp (fs, 3000);
    for (int c = 0; c < 2; ++c) { cLo[c] = lp (fs, 250); cHiA[c] = hp (fs, 4000); }
    kickLp1 = lp (fs, 120); kickLp2 = lp (fs, 120); kHop = std::max (64, (int) std::lround (fs * 0.0053));
    std::fill (wave.begin(), wave.end(), WaveCol {}); waveWritten = 0; cur = {}; curN = 0;
    std::fill (sg.begin(), sg.end(), (juce::uint8) 0); sgWritten = 0;
    spec.fill (-120.0f); specPeak.fill (-120.0f);
    for (auto& s4 : spec4) s4.fill (-120.0f);
    for (auto& s4 : spec4Now) s4.fill (-120.0f);
    for (auto& f : fold) f.fill (0);
    foldSeen.fill (0); chords.clear(); pitchTrack.clear();
    std::fill (psLev.begin(), psLev.end(), (juce::uint8) 0); std::fill (psWid.begin(), psWid.end(), (juce::uint8) 0); std::fill (psPan.begin(), psPan.end(), (juce::int8) 0);
    spec4Peak.fill (-120.0f); lrDiffer = 0; sideUnderMid = -60;
    keys.prepare (fs); kicks.clear(); stHist.clear(); tpHist.clear();
    aCorr = 1.0 - std::exp (-1.0 / (0.3 * fs)); aVu = 1.0 - std::exp (-1.0 / (0.065 * fs));
    aEnv = 1.0 - std::exp (-1.0 / (0.015 * fs)); aRms = 1.0 - std::exp (-1.0 / (0.008 * fs));
    onset.clear(); onsetHop = std::max (64, (int) std::lround (fs * 0.0116)); onsetCnt = 0; oAccL = oAccH = oLastL = oLastH = 0;
    oLp1 = lp (fs, 150); oLp2 = lp (fs, 150); oHp = hp (fs, 3000);
    readPos = ring.written.load(); pos = 0; base = readPos;
    lab.prepare (fs);
    peaks.prepare (fs);
    prepareFFT();
}

void Engine::prepareFFT()
{
    if (fs <= 0) return;
    const int ob = fftOrder + (fs > 70000.0 ? 1 : 0), os = ob - 2;
    fftBig = std::make_unique<juce::dsp::FFT> (ob); fftSmall = std::make_unique<juce::dsp::FFT> (os);
    blackmanHarris (winBig, 1 << ob, gainBig); blackmanHarris (winSmall, 1 << os, gainSmall);
    buf.assign ((size_t) (2 << ob), 0.0f); bufL2.assign ((size_t) (2 << ob), 0.0f); bufR2.assign ((size_t) (2 << ob), 0.0f);
    colPeriod = fs / colsPerSec; sinceCol = 0;
    auto map = [&] (int N, std::vector<float>& lo, std::vector<float>& hi)
    {
        lo.resize (kRows); hi.resize (kRows);
        for (int r = 0; r < kRows; ++r) { lo[(size_t) r] = (float) (rowHz (r - 0.5) * N / fs); hi[(size_t) r] = (float) (rowHz (r + 0.5) * N / fs); }
    };
    map (1 << ob, rowBinLoB, rowBinHiB); map (1 << os, rowBinLoS, rowBinHiS);
}

void Engine::tick()
{
    const double hr = host.rate.load();
    if (hr > 0 && hr != fs) prepare (hr);
    if (fs <= 0) return;
    const auto w = ring.written.load (std::memory_order_acquire);
    if (w - readPos > Ring::N - 16384) { const auto skip = (w - Ring::N / 2) - readPos; readPos += skip; pos += skip; }   // fell behind (the window was hidden): skip ahead
    std::vector<float> l (4096), r (4096);
    while (readPos < w)
    {
        const int n = (int) std::min<juce::int64> (4096, w - readPos);
        for (int i = 0; i < n; ++i) { const auto k = (size_t) ((readPos + i) & (Ring::N - 1)); l[(size_t) i] = ring.l[k]; r[(size_t) i] = ring.r[k]; }
        process (l.data(), r.data(), n);
        readPos += n;
    }
    if (linkId >= 0) Link::get().publish (linkId, liveBands, juce::Time::getMillisecondCounterHiRes());
}

void Engine::process (const float* l, const float* r, int n)
{
    std::vector<float> mid ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const float L = l[i], R = r[i], M = 0.5f * (L + R), S = 0.5f * (L - R);
        mid[(size_t) i] = M;
        // waveform column
        const float v[4] = { L, R, M, S };
        if (curN == 0) for (int c = 0; c < 4; ++c) cur.lo[c] = cur.hi[c] = v[c];
        else for (int c = 0; c < 4; ++c) { cur.lo[c] = std::min (cur.lo[c], v[c]); cur.hi[c] = std::max (cur.hi[c], v[c]); }
        const double bl = lpLow.run (M), bm = lpMid.run (hpMid.run (M)), bh = hpHigh.run (M);
        envL += aEnv * (bl * bl - envL); envM += aEnv * (bm * bm - envM); envH += aEnv * (bh * bh - envH); envR += aRms * ((double) M * M - envR);
        if (++curN >= colLen)
        {
            cur.rms = (float) std::sqrt (envR); cur.eLow = (float) envL; cur.eMid = (float) envM; cur.eHigh = (float) envH;
            wave[(size_t) (waveWritten & (kWave - 1))] = cur; ++waveWritten;
            cur = {}; curN = 0; curSq = eL = eM = eH = 0;
        }
        // the spectrogram's channel
        { const auto hw = (size_t) (histW & ((1 << 16) - 1)); hist[hw] = sgChannel == 0 ? M : sgChannel == 1 ? S : sgChannel == 2 ? L : R; histL[hw] = L; histR[hw] = R; ++histW; }
        if ((sinceCol += 1.0) >= colPeriod) { sinceCol -= colPeriod; lastColAt = pos + i; column(); }
        // scopes
        scL[(size_t) (scWritten & (kScope - 1))] = L; scR[(size_t) (scWritten & (kScope - 1))] = R; ++scWritten;
        // correlation (all, low, mid, high) and width
        {
            const double lo0 = cLo[0].run (L), hi0 = cHiA[0].run (L), lo1 = cLo[1].run (R), hi1 = cHiA[1].run (R);
            const double xl[4] = { L, lo0, L - lo0 - hi0, hi0 }, xr[4] = { R, lo1, R - lo1 - hi1, hi1 };
            for (int b = 0; b < 4; ++b) { sLL[b] += aCorr * (xl[b] * xl[b] - sLL[b]); sRR[b] += aCorr * (xr[b] * xr[b] - sRR[b]); sLR[b] += aCorr * (xl[b] * xr[b] - sLR[b]); }
            sM += aCorr * ((double) M * M - sM); sS += aCorr * ((double) S * S - sS);
            vL2 += aVu * ((double) L * L - vL2); vR2 += aVu * ((double) R * R - vR2);
        }
        // the tempo's onsets: kicks under 150 Hz and hats and snares over 3 kHz, every ~11.6 ms (as TRANSPLANT reads tempo)
        {
            const double lo = oLp2.run (oLp1.run (M)), hi = oHp.run (M);
            oAccL += lo * lo; oAccH += hi * hi;
            if (++onsetCnt >= onsetHop)
            {
                const double el = 10.0 * std::log10 (oAccL / onsetCnt + 1e-12), eh = 10.0 * std::log10 (oAccH / onsetCnt + 1e-12);
                onset.push_back ((float) (std::max (0.0, el - oLastL) + std::max (0.0, eh - oLastH))); oLastL = el; oLastH = eh; oAccL = oAccH = 0; onsetCnt = 0;
                const size_t keep = (size_t) (12.0 * fs / onsetHop); if (onset.size() > keep + 256) onset.erase (onset.begin(), onset.end() - (long) keep);
            }
        }
        // the kick: energy under 120 Hz, every ~5 ms; a jump in it is a kick
        {
            const double k = kickLp2.run (kickLp1.run (M));
            kEnv += k * k;
            if (++kCount >= kHop)
            {
                const double e = 10.0 * std::log10 (kEnv / kCount + 1e-14), fl = std::max (0.0, e - kPrev), t = (pos + i) / fs;
                kPrev = e; kAvg = 0.995 * kAvg + 0.005 * fl; kEnv = 0; kCount = 0;
                if (fl > std::max (5.0, 3.5 * kAvg) && e > -48.0 && t - lastKick > 0.17)
                {
                    lastKick = t; kicks.push_back ({ t, (float) std::min (1.0, fl / 16.0) });
                    while (! kicks.empty() && kicks.front().first < t - 20.0) kicks.pop_front();
                }
            }
        }
    }
    lab.process (l, r, n, pos, *this);
    peaks.process (l, r, n, pos);
    pos += n;
    auto corrOf = [] (double ll, double rr, double lr) { return ll * rr > 1e-18 ? (float) (lr / std::sqrt (ll * rr)) : 1.0f; };
    corr = corrOf (sLL[0], sRR[0], sLR[0]); corrLow = corrOf (sLL[1], sRR[1], sLR[1]); corrMid = corrOf (sLL[2], sRR[2], sLR[2]); corrHigh = corrOf (sLL[3], sRR[3], sLR[3]);
    width = sM + sS > 1e-18 ? (float) (100.0 * sS / (sM + sS)) : 0.0f;
    vuL = (float) (10.0 * std::log10 (vL2 + 1e-12)); vuR = (float) (10.0 * std::log10 (vR2 + 1e-12));
    keys.push (mid.data(), n);
    // every half second: the key; every 100 ms: the loudness history; every second: the tempo from the kicks
    keyClock += n / fs; stClock += n / fs;
    while (stClock >= 0.1)
    {
        stClock -= 0.1; stHist.push_back (meters.shortTerm.load());
        const float tp = meters.tpSinceRead.exchange (0.0f); tpHist.push_back (tp > 1e-6f ? 20.0f * std::log10 (tp) : -120.0f);
        if (stHist.size() > 36000) { stHist.pop_front(); tpHist.pop_front(); }
    }
    if (keyClock >= 0.5)
    {
        keyClock = 0;
        keyNow = keys.key (30.0); keyAll = keys.key (0.0); chordNow = keys.chord (2.0);
        {   // the chord timeline
            const double tn = pos / fs; int root = -1; const bool minor = chordNow.size() > 1 && chordNow.back() == 'm';
            const auto rootName = minor ? chordNow.substr (0, chordNow.size() - 1) : chordNow;
            for (int i = 0; i < 12; ++i) if (rootName == noteName (i)) root = i;
            if (root >= 0 && meters.shortTerm.load() > -50.0f)
            {
                if (! chords.empty() && chords.back().root == root && chords.back().minor == minor && tn - chords.back().t1 < 1.5) chords.back().t1 = tn;
                else chords.push_back ({ tn - 0.5, tn, root, minor });
                while (! chords.empty() && chords.front().t1 < tn - 600.0) chords.pop_front();
            }
        }
        // tempo: autocorrelation of the onsets of the last 12 s, 85-185 BPM; the faster of two that fit (half-time kicks)
        const int N = (int) onset.size(), hopN = onsetHop;
        if (N > (int) (6.0 * fs / hopN))
        {
            const double secPerHop = hopN / fs;
            double mean = 0; for (float v : onset) mean += v; mean /= N;
            auto ac = [&] (double lag)
            {
                const int l0 = (int) lag; const double fr = lag - l0; double s = 0;
                for (int i = l0 + 1; i < N; ++i) s += (onset[(size_t) i] - mean) * ((onset[(size_t) (i - l0)] - mean) * (1 - fr) + (onset[(size_t) (i - l0 - 1)] - mean) * fr);
                return s / (N - l0);
            };
            double best = -1e30, bestLag = 0;
            for (double bpmv = 85.0; bpmv <= 185.0; bpmv += 0.25) { const double lag = 60.0 / bpmv / secPerHop, v = ac (lag) + 0.5 * ac (2 * lag) + 0.33 * ac (4 * lag); if (v > best) { best = v; bestLag = lag; } }
            if (best > 0)
            {
                double b2 = 60.0 / (bestLag * secPerHop);
                if (b2 < 120.0 && ac (bestLag / 2) > 0.7 * ac (bestLag)) b2 *= 2.0;
                bpmDetected = (float) (std::round (b2 * 10.0) / 10.0);
            }
        }
    }
}

void Engine::column()
{
    const int Nb = fftBig->getSize(), Ns = fftSmall->getSize();
    const int mask = (1 << 16) - 1;
    auto analyse = [&] (juce::dsp::FFT& f, int N, const std::vector<float>& w, double g, std::vector<float>& out)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = hist[(size_t) ((histW - N + i) & mask)] * w[(size_t) i];
        f.performFrequencyOnlyForwardTransform (buf.data(), true);
        out.resize ((size_t) N / 2 + 1);
        for (int k = 0; k <= N / 2; ++k) out[(size_t) k] = (float) (buf[(size_t) k] * g);
    };
    std::vector<float> mb, ms;
    analyse (*fftBig, Nb, winBig, gainBig, mb); analyse (*fftSmall, Ns, winSmall, gainSmall, ms);
    // each row: the largest bin it covers, or interpolated between bins when it falls between them
    auto rowVal = [] (const std::vector<float>& m, float lo, float hi)
    {
        const int n = (int) m.size() - 1;
        const int a = (int) std::ceil (lo), b = (int) std::floor (hi);
        if (b >= a) { float v = 0; for (int k = std::max (0, a); k <= std::min (n, b); ++k) v = std::max (v, m[(size_t) k]); return v; }
        const float c = std::clamp (0.5f * (lo + hi), 0.0f, (float) n - 1); const int k = (int) c; const float fr = c - k;
        return m[(size_t) k] * (1 - fr) + m[(size_t) k + 1] * fr;
    };
    auto* col = sg.data() + (size_t) (sgWritten & (kCols - 1)) * kRows;
    const double a = 1.0 - std::exp (-(1.0 / colsPerSec) / std::max (0.02, (double) specSmooth));
    const float fall = (float) (12.0 / colsPerSec);   // peak hold falls 12 dB/s
    for (int r = 0; r < kRows; ++r)
    {
        const double f = rowHz (r);
        // the long window below ~400 Hz, the short one above ~1.6 kHz, crossfaded between (sharp lows, quick highs)
        const double x = std::clamp ((std::log2 (f / 400.0)) / 2.0, 0.0, 1.0);
        const float vb = rowVal (mb, rowBinLoB[(size_t) r], rowBinHiB[(size_t) r]), vs = rowVal (ms, rowBinLoS[(size_t) r], rowBinHiS[(size_t) r]);
        const double db = 20.0 * std::log10 ((1.0 - x) * vb + x * vs + 1e-9);
        col[r] = (juce::uint8) std::clamp ((int) std::lround ((db + 127.5) * 2.0), 0, 255);
        spec[(size_t) r] += (float) (a * (db - spec[(size_t) r]));
        specPeak[(size_t) r] = std::max ((float) db, specPeak[(size_t) r] - fall);
    }
    ++sgWritten;
    stereoSpectrum (a, fall);
    if (meters.shortTerm.load() > -40.0f)   // the session's spectrum: only what plays
    {
        for (int r = 0; r < kRows; ++r) ltAcc[(size_t) r] += std::pow (10.0, spec4Now[0][(size_t) r] / 10.0);
        ltN += 1;
    }
    // the loudest peak (30 Hz - 16 kHz), refined between rows
    {   // the mid in 96 bands: live (for the other instances), and into its 1/16 (BEAT GRID)
        std::array<double, kFoldBands> bp {};
        for (int b = 0; b < kFoldBands; ++b)
        {
            const int r0 = (int) hzRow (foldHz (b)), r1 = std::max (r0 + 1, (int) hzRow (foldHz (b + 1)));
            double p = 0; for (int r = r0; r < r1 && r < kRows; ++r) p += std::pow (10.0, spec4Now[0][(size_t) r] / 10.0);
            bp[(size_t) b] = p / (r1 - r0);
            liveBands[(size_t) b] += 0.3f * ((float) (10.0 * std::log10 (bp[(size_t) b] + 1e-14)) - liveBands[(size_t) b]);
        }
        double s16 = 0, dur16 = 0; int perBar = 16;
        if (gridPos (lastColAt / fs, s16, dur16, perBar, foldFromDaw))
        {
            const auto step = (size_t) ((((juce::int64) std::floor (s16)) % 16 + 16) % 16);
            for (int b = 0; b < kFoldBands; ++b)
            {
                const double p = bp[(size_t) b];
                auto& f = fold[step][(size_t) b]; f = foldSeen[step] < 8 ? (float) (f + (p - f) / (foldSeen[step] + 1)) : (float) (f + 0.02 * (p - f));   // about 6 bars
            }
            ++foldSeen[step];
        }
    }
    melody (lastColAt / fs);
    const auto& sm = spec4[0];   // of the mid
    int best = (int) hzRow (30.0); for (int rr = best; rr < (int) hzRow (16000.0); ++rr) if (sm[(size_t) rr] > sm[(size_t) best]) best = rr;
    if (best > 0 && best < kRows - 1)
    {
        const double y0 = sm[(size_t) best - 1], y1 = sm[(size_t) best], y2 = sm[(size_t) best + 1], d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2 - 1e-9);
        peak.hz = rowHz (best + std::clamp (d, -0.5, 0.5)); peak.db = (float) y1;
    }
}

// ---- the stereo spectrum: left and right through the same two windows; mid and side from their complex bins
void Engine::stereoSpectrum (double a, float fall)
{
    const int mask = (1 << 16) - 1;
    std::array<std::vector<float>, 4> big, small;   // magnitudes per bin: mid, side, left, right
    auto analyse = [&] (juce::dsp::FFT& f, int N, const std::vector<float>& w, double g, std::array<std::vector<float>, 4>& out)
    {
        std::fill (bufL2.begin(), bufL2.end(), 0.0f); std::fill (bufR2.begin(), bufR2.end(), 0.0f);
        for (int i = 0; i < N; ++i) { const auto k = (size_t) ((histW - N + i) & mask); bufL2[(size_t) i] = histL[k] * w[(size_t) i]; bufR2[(size_t) i] = histR[k] * w[(size_t) i]; }
        f.performRealOnlyForwardTransform (bufL2.data(), true); f.performRealOnlyForwardTransform (bufR2.data(), true);
        for (auto& o : out) o.resize ((size_t) N / 2 + 1);
        for (int k = 0; k <= N / 2; ++k)
        {
            const double lr = bufL2[(size_t) (2 * k)], li = bufL2[(size_t) (2 * k + 1)], rr = bufR2[(size_t) (2 * k)], ri = bufR2[(size_t) (2 * k + 1)];
            out[0][(size_t) k] = (float) (0.5 * std::hypot (lr + rr, li + ri) * g);
            out[1][(size_t) k] = (float) (0.5 * std::hypot (lr - rr, li - ri) * g);
            out[2][(size_t) k] = (float) (std::hypot (lr, li) * g);
            out[3][(size_t) k] = (float) (std::hypot (rr, ri) * g);
        }
    };
    analyse (*fftBig, fftBig->getSize(), winBig, gainBig, big); analyse (*fftSmall, fftSmall->getSize(), winSmall, gainSmall, small);
    auto rowVal = [] (const std::vector<float>& m, float lo, float hi)
    {
        const int n = (int) m.size() - 1;
        const int a0 = (int) std::ceil (lo), b0 = (int) std::floor (hi);
        if (b0 >= a0) { float v = 0; for (int k = std::max (0, a0); k <= std::min (n, b0); ++k) v = std::max (v, m[(size_t) k]); return v; }
        const float c = std::clamp (0.5f * (lo + hi), 0.0f, (float) n - 1); const int k = (int) c; const float fr = c - k;
        return m[(size_t) k] * (1 - fr) + m[(size_t) k + 1] * fr;
    };
    double diff = 0, pm = 0, ps = 0, gl = 0, grr = 0; int nd = 0, gn = 0;
    const size_t pa = psAt (sgWritten - 1);
    const int r40 = (int) hzRow (40.0), r16k = (int) hzRow (16000.0);
    for (int r = 0; r < kRows; ++r)
    {
        const double x = std::clamp ((std::log2 (rowHz (r) / 400.0)) / 2.0, 0.0, 1.0);
        float raw[4] {};
        for (int s = 0; s < 4; ++s)
        {
            const float vb = rowVal (big[(size_t) s], rowBinLoB[(size_t) r], rowBinHiB[(size_t) r]), vs = rowVal (small[(size_t) s], rowBinLoS[(size_t) r], rowBinHiS[(size_t) r]);
            const double db = 20.0 * std::log10 ((1.0 - x) * vb + x * vs + 1e-9);
            spec4[(size_t) s][(size_t) r] += (float) (a * (db - spec4[(size_t) s][(size_t) r]));
            if (s < 2) spec4Now[(size_t) s][(size_t) r] = (float) db;
            raw[s] = (float) db;
            if (s == 0) spec4Peak[(size_t) r] = std::max ((float) db, spec4Peak[(size_t) r] - fall);
        }
        {
            const double pL = std::pow (10.0, raw[2] / 10.0), pR = std::pow (10.0, raw[3] / 10.0), pM = std::pow (10.0, raw[0] / 10.0), pS = std::pow (10.0, raw[1] / 10.0);
            const double lev = 10.0 * std::log10 (0.5 * (pL + pR) + 1e-14);
            psLev[pa + (size_t) r] = (juce::uint8) std::clamp ((int) std::lround ((lev + 127.5) * 2.0), 0, 255);
            auto& q = psSm[(size_t) r];   // the powers, smoothed (~80 ms): pan and width from them, not from one noisy column
            q[0] += 0.2f * ((float) pL - q[0]); q[1] += 0.2f * ((float) pR - q[1]); q[2] += 0.2f * ((float) pM - q[2]); q[3] += 0.2f * ((float) pS - q[3]);
            const float sp = (q[1] - q[0]) / (q[1] + q[0] + 1e-20f), sw = q[3] / (q[2] + q[3] + 1e-20f);
            psPan[pa + (size_t) r] = (juce::int8) std::clamp ((int) std::lround (127.0f * sp), -127, 127);
            psWid[pa + (size_t) r] = (juce::uint8) std::clamp ((int) std::lround (255.0f * sw), 0, 255);
        }
        if (r >= r40 && r <= r16k)
        {
            pm += std::pow (10.0, spec4[0][(size_t) r] / 10.0); ps += std::pow (10.0, spec4[1][(size_t) r] / 10.0);
            gl += std::pow (10.0, spec4[2][(size_t) r] / 10.0); grr += std::pow (10.0, spec4[3][(size_t) r] / 10.0);
            if (++gn == 32)   // about a third of an octave: left against right, steady enough not to flicker on noise
            {
                if (std::max (gl, grr) > 32 * 1e-9) { diff += std::abs (10.0 * std::log10 ((gl + 1e-20) / (grr + 1e-20))); ++nd; }
                gl = grr = 0; gn = 0;
            }
        }
    }
    const double b = 1.0 - std::exp (-(1.0 / colsPerSec) / 1.0);
    lrDiffer += (float) (b * ((nd ? diff / nd : 0.0) - lrDiffer));
    if (pm > 1e-12) sideUnderMid += (float) (b * (10.0 * std::log10 (ps / pm + 1e-12) - sideUnderMid));
}

// ---- the grid position of a moment
bool Engine::gridPos (double t, double& s16, double& dur16, int& perBar, bool& fromDaw) const
{
    auto& h = const_cast<HostInfo&> (host);
    fromDaw = h.playing.load() && h.hasPpq.load() && h.bpm.load() > 0;
    perBar = 16;
    if (fromDaw)
    {
        const double bpm = h.bpm.load(), ppq = h.ppq.load() + (toRing ((juce::int64) std::llround (t * fs)) - h.atSample.load()) / fs * bpm / 60.0;
        s16 = ppq * 4.0; dur16 = 15.0 / bpm; perBar = std::max (1, h.num.load() * 16 / std::max (1, h.den.load()));
        return true;
    }
    const double bpm = bpmDetected; if (bpm <= 0 || kicks.size() < 4) return false;
    const double beat = 60.0 / bpm; double c = 0, s = 0;
    for (const auto& [tk, st] : kicks) if (tk > t - 8.0) { c += std::cos (2 * kPi * tk / beat); s += std::sin (2 * kPi * tk / beat); }
    const double phase = std::atan2 (s, c) / (2 * kPi) * beat;
    s16 = (t - phase) / beat * 4.0; dur16 = beat / 4.0;
    return true;
}

// ---- the melody: the strongest harmonic series with its fundamental between 110 Hz and 1.4 kHz
void Engine::melody (double t)
{
    const auto& m = spec4Now[0];
    const double rowsPerOct = (kRows - 1) / std::log2 (1100.0);
    const int r0 = (int) hzRow (110.0), r1 = (int) hzRow (1400.0);
    std::vector<double> sal ((size_t) (r1 - r0 + 1), 0.0);
    auto lin = [&] (double r) { const int k = (int) r; if (k < 0 || k >= kRows - 1) return 0.0; const double fr = r - k; return std::pow (10.0, ((1 - fr) * m[(size_t) k] + fr * m[(size_t) k + 1]) / 20.0); };
    int best = -1; double bv = 0;
    for (int r = r0; r <= r1; ++r)
    {
        // the fundamental must be a peak of its own
        if (m[(size_t) r] < m[(size_t) r - 1] || m[(size_t) r] < m[(size_t) r + 1] || m[(size_t) r] < -60) continue;
        double s = 0, w = 1; for (int hn = 1; hn <= 6; ++hn) { s += w * lin (r + std::log2 ((double) hn) * rowsPerOct); w *= 0.8; }
        sal[(size_t) (r - r0)] = s;
        if (s > bv) { bv = s; best = r; }
    }
    if (best < 0) return;
    std::vector<double> sorted; for (double v : sal) if (v > 0) sorted.push_back (v);
    if (sorted.size() < 3) return;
    std::nth_element (sorted.begin(), sorted.begin() + (long) sorted.size() / 2, sorted.end());
    const double conf = bv / (sorted[sorted.size() / 2] * 3.0 + 1e-12);
    const double y0 = m[(size_t) best - 1], y1 = m[(size_t) best], y2 = m[(size_t) best + 1], d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2 - 1e-9);
    if (conf > 1.0) pitchTrack.push_back ({ t, (float) rowHz (best + std::clamp (d, -0.5, 0.5)), (float) std::min (3.0, conf) });
    while (! pitchTrack.empty() && pitchTrack.front().t < t - 20.0) pitchTrack.pop_front();
}

void Engine::bands96 (bool fromSide, std::array<float, 96>& out)
{
    const Ring& rg = fromSide && side != nullptr ? *side : ring;
    constexpr int N = 8192;
    if (bandFft == nullptr)
    {
        bandFft = std::make_unique<juce::dsp::FFT> (13); bandBuf.assign (2 * N, 0.0f); bandWin.resize (N);
        for (int i = 0; i < N; ++i) bandWin[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / (N - 1));
    }
    const auto w = rg.written.load (std::memory_order_acquire);
    std::fill (bandBuf.begin(), bandBuf.end(), 0.0f);
    for (int i = 0; i < N; ++i) { const auto k = (size_t) ((w - N + i) & (Ring::N - 1)); bandBuf[(size_t) i] = 0.5f * (rg.l[k] + rg.r[k]) * bandWin[(size_t) i]; }
    bandFft->performFrequencyOnlyForwardTransform (bandBuf.data());
    const double binHz = std::max (1.0, fs) / N, norm = 4.0 / ((double) N * N * 0.25);   // a full-scale sine ~ 0 dB
    for (int b = 0; b < kFoldBands; ++b)
    {
        const int k0 = std::max (1, (int) std::floor (foldHz (b) / binHz)), k1 = std::max (k0 + 1, (int) std::ceil (foldHz (b + 1) / binHz));
        double p = 0; for (int k = k0; k < k1 && k < N / 2; ++k) p += (double) bandBuf[(size_t) k] * bandBuf[(size_t) k];
        out[(size_t) b] = (float) (10.0 * std::log10 (p * norm / (k1 - k0) + 1e-14));
    }
}
}
