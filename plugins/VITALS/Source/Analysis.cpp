#include "Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace vt
{
namespace
{
    Biquad lowPass (double fs, double f) { const double K = std::tan (kPi * f / fs), q = 0.70710678, a0 = 1 + K / q + K * K; Biquad b; b.b0 = K * K / a0; b.b1 = 2 * b.b0; b.b2 = b.b0; b.a1 = 2 * (K * K - 1) / a0; b.a2 = (1 - K / q + K * K) / a0; return b; }
    Biquad highPass (double fs, double f) { const double K = std::tan (kPi * f / fs), q = 0.70710678, a0 = 1 + K / q + K * K; Biquad b; b.b0 = 1 / a0; b.b1 = -2 / a0; b.b2 = b.b0; b.a1 = 2 * (K * K - 1) / a0; b.a2 = (1 - K / q + K * K) / a0; return b; }
    double db (double p) { return 10.0 * std::log10 (p + 1e-20); }
    // n-th order roll-offs, in dB
    double hpDb (double f, double fc, int order) { const double x = std::pow (f / fc, 2.0 * order); return 10.0 * std::log10 (x / (1.0 + x)); }
    double lpDb (double f, double fc, int order) { return 10.0 * std::log10 (1.0 / (1.0 + std::pow (f / fc, 2.0 * order))); }
    double bell (double f, double fc, double gainDb, double oct) { const double d = std::log2 (f / fc) / oct; return gainDb * std::exp (-0.5 * d * d); }
}

const Speaker* speakers (int& count)
{
    // rough, typical responses (a guide: real devices differ)
    static const Speaker s[] = {
        { "PHONE",   true,  [] (double f) { return hpDb (f, 550, 4) + bell (f, 2500, 4, 1.0) + lpDb (f, 12000, 2); } },
        { "LAPTOP",  false, [] (double f) { return hpDb (f, 200, 4) + bell (f, 4000, 2, 1.0) + lpDb (f, 15000, 2); } },
        { "EARBUDS", false, [] (double f) { return hpDb (f, 35, 2) + bell (f, 3000, 3, 0.8); } },
        { "CAR",     false, [] (double f) { return hpDb (f, 28, 3) + bell (f, 50, 6, 1.2) + bell (f, 250, -2, 1.0); } },
        { "CLUB",    false, [] (double f) { return hpDb (f, 32, 4) + bell (f, 60, 5, 1.3) + lpDb (f, 14000, 2); } }
    };
    count = 5; return s;
}

void Lab::prepare (double rate)
{
    fs = rate;
    N = fs > 100000 ? 32768 : fs > 50000 ? 16384 : 8192; hop = N / 4;
    fft = std::make_unique<juce::dsp::FFT> ((int) std::lround (std::log2 (N)));
    win.resize ((size_t) N); for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / N));
    ringL.assign ((size_t) N, 0.0f); ringR.assign ((size_t) N, 0.0f); bufL.assign ((size_t) N * 2, 0.0f); bufR.assign ((size_t) N * 2, 0.0f);
    for (int b = 0; b < kBands; ++b)
    {
        const double f = kBandHz[b], lo = f * std::pow (2.0, -1.0 / 6), hi = std::min (f * std::pow (2.0, 1.0 / 6), fs * 0.5);
        k0[(size_t) b] = (int) std::ceil (lo * N / fs); k1[(size_t) b] = std::min (N / 2 + 1, (int) std::ceil (hi * N / fs)); kc[(size_t) b] = f * N / fs;
    }
    blockLen = std::max (1, (int) std::lround (fs * 0.1));
    cbLen = std::max (1, (int) std::lround (fs * 0.01)); cbPeak.assign (300, -120.0f); cbRms.assign (300, -120.0f);
    dec = std::max (1, (int) std::lround (fs / 3000.0));
    bA = lowPass (fs, 400); bB = lowPass (fs, 400); bC = lowPass (fs, 400); bD = lowPass (fs, 400);
    bRing.assign (1024, 0.0f); bfft = std::make_unique<juce::dsp::FFT> (13); bBuf.assign (16384, 0.0f);
    bWin.resize (1024); for (int i = 0; i < 1024; ++i) bWin[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / 1024));
    cA = lowPass (fs, 150); cB = lowPass (fs, 150); cHop = std::max (16, (int) std::lround (fs * 0.005));
    lowSig.assign ((size_t) fs, 0.0f);
    gLo1 = lowPass (fs, 150); gLo2 = lowPass (fs, 150); gHi1 = highPass (fs, 2000); gHi2 = highPass (fs, 2000);
    aF = 1.0 - std::exp (-1.0 / (0.0005 * fs)); rF = 1.0 - std::exp (-1.0 / (0.010 * fs)); aS = 1.0 - std::exp (-1.0 / (0.080 * fs));
    for (int c = 0; c < 2; ++c) { sLo[c] = lowPass (fs, 200); sHi[c] = highPass (fs, 3000); }
    for (auto& v : gL) v.assign (kG, 0.0f);
    for (auto& v : gR) v.assign (kG, 0.0f);
    aE = 1.0 - std::exp (-1.0 / (0.05 * fs));
    dnaLen = std::max (1, (int) std::lround (fs * 0.25)); shareLen = blockLen;
    recL.assign ((size_t) (60.0 * fs), 0.0f); recR.assign ((size_t) (60.0 * fs), 0.0f); recW = 0;
    pumpLen = std::max (16, (int) std::lround (fs * 0.005)); pumpEnvA = 1.0 - std::exp (-1.0 / (0.015 * fs)); tA = highPass (fs, 300); tB = highPass (fs, 300);
    subA = 1.0 - std::exp (-1.0 / (0.004 * fs)); subR = 1.0 - std::exp (-1.0 / (0.09 * fs));
    since = fill = rpos = 0; bPos = bFill = bSince = decCnt = 0; cCnt = 0; cAcc = 0; lowW = 0; gW = 0;
    reset();
}

void Lab::reset()
{
    sPL.fill (0); sPR.fill (0); sX.fill (0); sM.fill (0); sS.fill (0); accM.fill (0); accLR.fill (0); accS.fill (0); ltWidth.fill (0); accN = 0; negSince.fill (-1);
    width.fill (0); corr.fill (1); monoLoss.fill (0); midDb.fill (-120); ltMid.fill (-120); ltStereo.fill (-120); hasBands = false; phaseEvents.clear();
    blocks.clear(); bPeak = bMs = 0; bN = 0; crest = psr = plr = dr = 0;
    clean = cleanSession = -1; cbPos = cbFill = cbN = cbSince = 0; cbP = cbS = cleanSum = cleanCount = 0; peak3 = rms3 = -120; psrHist.clear(); crestHist.clear();
    bits = 0; floatData = false; sawSignal = false; orBits = 0; sumL = sumR = 0; count = 0; runL = runR = 0; clipRuns = 0; lastLoud = firstLoud = -1; dcL = dcR = 0; leadSilence = tailSilence = seconds = 0;
    bassHz = 0; bassDb = -120; kickHz = 0; bassPc.fill (0); punches.clear(); lowEnv.clear(); kickHzs.clear(); lastKickDone = -1;
    hits.clear(); swing = 50; pushMs = spreadMs = 0; lastLow = lastHigh = -1;
    pumpFull.fill (-100); pumpLow.fill (-100); pumpBeats = 0; pumpN = 0; pumpF = pumpL = 0;
    kickEnvs.clear(); kickWave.clear(); kickPitch.clear(); kicksShaped = 0; lastShapeDone = -1;
    tails.clear(); decays.clear(); tailShape.fill (0); tailShapeSet = false; tailEnv.clear(); lastHitT = lastTailT = -1; tAcc = 0; tCnt = 0;
    mud = harsh = 0; mudHist.clear(); harshHist.clear(); mudValid = false; subPush = 0; subFast = 0; subPeak = 1e-6;
    dna.clear(); lowShare.clear(); dnaN = 0; for (auto& d : dnaAcc) d = 0; shareAcc[0] = shareAcc[1] = 0; shareN = 0;
}

void Lab::process (const float* l, const float* r, int n, juce::int64 pos0, const Engine& e)
{
    const juce::int64 recSize = (juce::int64) recL.size();
    if (recW != pos0) { recW = pos0; lowW = pos0; }   // the engine skipped ahead: keep the buffers on its clock
    for (int i = 0; i < n; ++i)
    {
        const float L = l[i], R = r[i], M = 0.5f * (L + R);
        const double t = (pos0 + i) / fs;
        // RECORD
        recL[(size_t) (recW % recSize)] = L; recR[(size_t) (recW % recSize)] = R; ++recW;
        // band FFT ring
        ringL[(size_t) rpos] = L; ringR[(size_t) rpos] = R; rpos = (rpos + 1) % N;
        if (fill < N) ++fill;
        if (++since >= hop && fill == N) { since = 0; bandFrame (t); }
        // dynamics blocks
        const float pk = std::max (std::abs (L), std::abs (R));
        bPeak = std::max (bPeak, (double) pk); bMs += 0.5 * ((double) L * L + (double) R * R);
        if (++bN >= blockLen) { blocks.push_back ({ (float) bPeak, (float) (bMs / bN) }); bPeak = bMs = 0; bN = 0; dynamics (e); }
        cbP = std::max (cbP, (double) pk); cbS += 0.5 * ((double) L * L + (double) R * R);
        if (++cbN >= cbLen)
        {
            cbPeak[(size_t) cbPos] = (float) (20.0 * std::log10 (cbP + 1e-9)); cbRms[(size_t) cbPos] = (float) db (cbS / cbN);
            cbPos = (cbPos + 1) % 300; cbFill = std::min (300, cbFill + 1); cbP = cbS = 0; cbN = 0;
            if (++cbSince >= 10) { cbSince = 0; cleanUpdate(); }
        }
        // bits, DC, clips, silence
        for (int c = 0; c < 2; ++c)
        {
            const float x = c ? R : L;
            if (std::abs (x) < 1.0f)
            {
                const double v = (double) x * 8388608.0; const auto iv = (juce::int64) std::llround (v);
                if (std::abs (v - (double) iv) > 1e-3) floatData = true; else orBits |= (juce::uint32) std::llabs (iv);
            }
            int& run = c ? runR : runL;
            if (std::abs (x) >= 0.9999f) { if (++run == 3) ++clipRuns; } else run = 0;
        }
        sumL += L; sumR += R; ++count;
        if (pk > 0.001f) { if (firstLoud < 0) firstLoud = t; lastLoud = t; sawSignal = true; }
        // bass: decimated mid
        {
            const double y = bD.run (bC.run (bB.run (bA.run (M))));
            if (++decCnt >= dec)
            {
                decCnt = 0; bRing[(size_t) bPos] = (float) y; bPos = (bPos + 1) % 1024; if (bFill < 1024) ++bFill;
                if (++bSince >= 256 && bFill == 1024) { bSince = 0; bassFrame(); }
            }
        }
        // the low band (clash, kick pitch)
        {
            const double y = cB.run (cA.run (M));
            lowSig[(size_t) (lowW % (juce::int64) lowSig.size())] = (float) y; ++lowW;
            { const double ay = std::abs (y); subFast += (ay > subFast ? subA : subR) * (ay - subFast); subPk = std::max (subPk * 0.99998, subFast); }
            cAcc += y * y;
            if (++cCnt >= cHop) { lowEnv.push_back ({ t, (float) db (cAcc / cCnt) }); cAcc = 0; cCnt = 0; while (! lowEnv.empty() && lowEnv.front().first < t - 4.0) lowEnv.pop_front(); }
        }
        // groove onsets: kicks (low) and hats/snares (high), from a fast and a slow envelope
        {
            const double lo = gLo2.run (gLo1.run (M)), hi = gHi2.run (gHi1.run (M)), pl = lo * lo, ph = hi * hi;
            fl += (pl > fl ? aF : rF) * (pl - fl); sl += aS * (pl - sl);
            fh += (ph > fh ? aF : rF) * (ph - fh); sh += aS * (ph - sh);
            if (armL && fl > 6.0 * sl && fl > 1e-5 && t - lastLow > 0.09) { armL = false; lastLow = t; hit (e, t, true); }
            if (! armL && fl < 2.0 * sl) armL = true;
            if (armH && fh > 6.0 * sh && fh > 1e-6 && t - lastHigh > 0.06) { armH = false; lastHigh = t; hit (e, t, false); }
            if (! armH && fh < 2.0 * sh) armH = true;
        }
        // three bands per channel (GALAXY, DNA, AURA, ENERGY MAP)
        {
            float bl[3], br[3];
            const float x[2] = { L, R };
            for (int c = 0; c < 2; ++c)
            {
                const float lo = (float) sLo[c].run (x[c]), hi = (float) sHi[c].run (x[c]);
                (c ? br : bl)[0] = lo; (c ? br : bl)[2] = hi; (c ? br : bl)[1] = x[c] - lo - hi;
            }
            const size_t gi = (size_t) (gW & (kG - 1));
            for (int b = 0; b < 3; ++b) { gL[(size_t) b][gi] = bl[b]; gR[(size_t) b][gi] = br[b]; }
            ++gW;
            const double ml = 0.5 * (bl[0] + br[0]), mm = 0.5 * (bl[1] + br[1]), mh = 0.5 * (bl[2] + br[2]);
            eLow += (float) (aE * (ml * ml - eLow)); eMid += (float) (aE * (mm * mm - eMid)); eHigh += (float) (aE * (mh * mh - eHigh));
            dnaAcc[0] += ml * ml; dnaAcc[1] += mm * mm; dnaAcc[2] += mh * mh; dnaAcc[3] += (double) M * M;
            if (++dnaN >= dnaLen) { dna.push_back ({ (float) (dnaAcc[0] / dnaN), (float) (dnaAcc[1] / dnaN), (float) (dnaAcc[2] / dnaN), (float) (dnaAcc[3] / dnaN) }); for (auto& d : dnaAcc) d = 0; dnaN = 0; if (dna.size() > 28800) dna.erase (dna.begin(), dna.begin() + 14400); }
            shareAcc[0] += ml * ml; shareAcc[1] += (double) M * M;
            pumpF += pumpEnvA * ((double) M * M - pumpF); pumpL += pumpEnvA * (ml * ml - pumpL);   // ~15 ms envelopes
            if (++pumpN >= pumpLen)
            {
                double s16 = 0, dur16 = 0; int perBar = 16; bool daw = false;
                if (e.gridPos (t, s16, dur16, perBar, daw))
                {
                    const double beatFrac = s16 / 4.0 - std::floor (s16 / 4.0); const auto bin = (size_t) juce::jlimit (0, 63, (int) (beatFrac * 64));
                    const float f = (float) db (pumpF), l = (float) db (pumpL);
                    if (f > -80)
                    {
                        const float a = pumpFull[bin] < -99 ? 1.0f : 0.03f;
                        pumpFull[bin] += a * (f - pumpFull[bin]); pumpLow[bin] += (pumpLow[bin] < -99 ? 1.0f : 0.03f) * (l - pumpLow[bin]);
                        if (bin == 0) ++pumpBeats;
                    }
                }
                pumpN = 0;
            }
            { const double hy = tB.run (tA.run (M)); tAcc += hy * hy;
              if (++tCnt >= pumpLen) { tailEnv.push_back ({ t, (float) db (tAcc / tCnt) }); tAcc = 0; tCnt = 0; while (! tailEnv.empty() && tailEnv.front().first < t - 4.0) tailEnv.pop_front(); } }
            if (++shareN >= shareLen) { lowShare.push_back ((float) (shareAcc[0] / (shareAcc[1] + 1e-20))); shareAcc[0] = shareAcc[1] = 0; shareN = 0; if (lowShare.size() > 36000) lowShare.pop_front(); }
        }
    }
    seconds = (pos0 + n) / fs;
    if (count > 0) { dcL = sumL / (double) count; dcR = sumR / (double) count; }
    if (orBits != 0) { int tz = 0; while (tz < 24 && ((orBits >> tz) & 1u) == 0) ++tz; bits = 24 - tz; }
    leadSilence = firstLoud < 0 ? seconds : firstLoud - (seconds - (double) count / fs);
    tailSilence = lastLoud < 0 ? 0 : seconds - lastLoud;
    clash (e, seconds);
    kickShape (e, seconds);
    subPush = (float) juce::jlimit (0.0, 1.0, subFast / std::max (1e-5, subPk));
}

// ---- stereo and level per 1/3 octave
void Lab::bandFrame (double t)
{
    for (int k = 0; k < N; ++k) { const int j = (rpos + k) % N; bufL[(size_t) k] = ringL[(size_t) j] * win[(size_t) k]; bufR[(size_t) k] = ringR[(size_t) j] * win[(size_t) k]; }
    std::fill (bufL.begin() + N, bufL.end(), 0.0f); std::fill (bufR.begin() + N, bufR.end(), 0.0f);
    fft->performRealOnlyForwardTransform (bufL.data(), true); fft->performRealOnlyForwardTransform (bufR.data(), true);
    const double norm = 4.0 / ((N * 0.5) * (N * 0.5));   // a full-scale sine reads 1 (0 dB)
    auto bin = [&] (int k, double& pl, double& pr, double& x, double& m, double& s)
    {
        const double lr = bufL[(size_t) (2 * k)], li = bufL[(size_t) (2 * k + 1)], rr = bufR[(size_t) (2 * k)], ri = bufR[(size_t) (2 * k + 1)];
        pl = (lr * lr + li * li) * norm; pr = (rr * rr + ri * ri) * norm; x = (lr * rr + li * ri) * norm;
        m = ((lr + rr) * (lr + rr) + (li + ri) * (li + ri)) * 0.25 * norm; s = ((lr - rr) * (lr - rr) + (li - ri) * (li - ri)) * 0.25 * norm;
    };
    const double a = 1.0 - std::exp (-(hop / fs) / 0.4);
    double totM = 0, cNum = 0, cDen = 0;
    std::array<double, kBands> fM {}, fLR {}, fS {};
    for (int b = 0; b < kBands; ++b)
    {
        double PL = 0, PR = 0, X = 0, Mm = 0, S = 0;
        const int a0 = k0[(size_t) b], a1 = k1[(size_t) b];
        if (a1 > a0) { for (int k = a0; k < a1; ++k) { double pl, pr, x, m, s; bin (k, pl, pr, x, m, s); PL += pl; PR += pr; X += x; Mm += m; S += s; } const double d = a1 - a0; PL /= d; PR /= d; X /= d; Mm /= d; S /= d; }
        else
        {
            const double c = std::min (kc[(size_t) b], N / 2.0 - 1); const int k = (int) c; const double fr = c - k;
            double p1[5], p2[5]; bin (k, p1[0], p1[1], p1[2], p1[3], p1[4]); bin (k + 1, p2[0], p2[1], p2[2], p2[3], p2[4]);
            PL = p1[0] * (1 - fr) + p2[0] * fr; PR = p1[1] * (1 - fr) + p2[1] * fr; X = p1[2] * (1 - fr) + p2[2] * fr; Mm = p1[3] * (1 - fr) + p2[3] * fr; S = p1[4] * (1 - fr) + p2[4] * fr;
        }
        if (kBandHz[b] > fs * 0.48) { PL = PR = X = Mm = S = 0; }
        const auto B = (size_t) b;
        sPL[B] += a * (PL - sPL[B]); sPR[B] += a * (PR - sPR[B]); sX[B] += a * (X - sX[B]); sM[B] += a * (Mm - sM[B]); sS[B] += a * (S - sS[B]);
        const double lev = 0.5 * (sPL[B] + sPR[B]);
        width[B] = sM[B] + sS[B] > 1e-14 ? (float) (100.0 * sS[B] / (sM[B] + sS[B])) : 0.0f;
        corr[B] = sPL[B] * sPR[B] > 1e-28 ? (float) juce::jlimit (-1.0, 1.0, sX[B] / std::sqrt (sPL[B] * sPR[B])) : 1.0f;
        monoLoss[B] = lev > 1e-14 ? (float) std::max (-40.0, db (sM[B] / lev)) : 0.0f;
        midDb[B] = (float) db (sM[B]);
        fM[B] = Mm; fLR[B] = 0.5 * (PL + PR); fS[B] = S; totM += Mm;
        if (b >= 3 && b <= 29) { cNum += kBandHz[b] * Mm; cDen += Mm; }
        // out of phase for 150 ms: an event
        if (corr[B] < -0.3f && db (lev) > -60.0) { if (negSince[B] < 0) negSince[B] = t; else if (negSince[B] > 0 && t - negSince[B] > 0.15) { phaseEvents.push_back ({ t, b }); negSince[B] = 0; } }
        else if (corr[B] > -0.1f) negSince[B] = -1;
    }
    while (! phaseEvents.empty() && phaseEvents.front().t < t - 120.0) phaseEvents.pop_front();
    if (cDen > 1e-14) centroid += (float) (a * (cNum / cDen - centroid));
    if (totM > 1e-7)   // the session's long-term spectrum, of the parts that aren't silent
    {
        for (int b = 0; b < kBands; ++b) { accM[(size_t) b] += fM[(size_t) b]; accLR[(size_t) b] += fLR[(size_t) b]; accS[(size_t) b] += fS[(size_t) b]; }
        accN += 1;
        for (int b = 0; b < kBands; ++b)
        {
            const auto B = (size_t) b;
            ltMid[B] = (float) db (accM[B] / accN); ltStereo[B] = (float) db (accLR[B] / accN);
            ltWidth[B] = accM[B] + accS[B] > 1e-14 ? (float) (100.0 * accS[B] / (accM[B] + accS[B])) : 0.0f;
        }
        hasBands = accN > 10;
    }
}

// ---- dynamics: crest, PSR, PLR and the DR value (the TT method: 3 s blocks, the loudest 20 %, against the second-highest peak)
void Lab::dynamics (const Engine& e)
{
    const size_t n = blocks.size(), k = std::min<size_t> (30, n);
    double pk = 0, ms = 0; for (size_t i = n - k; i < n; ++i) { pk = std::max (pk, (double) blocks[i].peak); ms += blocks[i].ms; } ms /= (double) std::max<size_t> (1, k);
    peak3 = (float) (20.0 * std::log10 (pk + 1e-12)); rms3 = (float) db (ms);
    crest = ms > 1e-12 ? peak3 - rms3 : 0.0f;
    auto& m = const_cast<Engine&> (e).meter();
    const float st = m.shortTerm.load(), integ = m.integrated.load(), tp = m.truePeak.load();
    psr = st > -70 ? peak3 - st : 0.0f;
    plr = integ > -70 ? tp - integ : 0.0f;
    psrHist.push_back (psr); crestHist.push_back (crest);
    if (hasBands)
    {
        std::array<float, kBands> v {}; double mean = 0; int mn = 0;
        for (int b = 0; b < kBands; ++b) { v[(size_t) b] = midDb[(size_t) b] + 4.5f * (float) std::log2 (kBandHz[b] / 1000.0); if (b >= 7 && b <= 24) { mean += v[(size_t) b]; ++mn; } }
        auto region = [&] (int b0, int b1) { double s = 0; for (int b = b0; b <= b1; ++b) s += v[(size_t) b] - mean / mn - 0.5 * (edm::lo[b] + edm::hi[b]); return (float) (s / (b1 - b0 + 1)); };
        if (mean / mn > -90 && st > -40.0f)   // quiet passages (and the silence after a song) say nothing about the balance
        {
            const float m = region (11, 14), h = region (20, 24);   // 250-500 Hz, 2-5 kHz
            mud = mudValid ? mud + 0.1f * (m - mud) : m; harsh = mudValid ? harsh + 0.1f * (h - harsh) : h; mudValid = true;
            mudHist.push_back (mud); harshHist.push_back (harsh);
            while (mudHist.size() > 600) { mudHist.pop_front(); harshHist.pop_front(); }
        }
    }
    if (psrHist.size() > 36000) { psrHist.pop_front(); crestHist.pop_front(); }
    if (n % 10 == 0 && n >= 30)
    {
        std::vector<double> rms, peaks;
        for (size_t g = 0; g + 30 <= n; g += 30)
        {
            double p = 0, s = 0; for (size_t i = g; i < g + 30; ++i) { p = std::max (p, (double) blocks[i].peak); s += blocks[i].ms; }
            if (p < 0.001) continue;   // silence doesn't count
            rms.push_back (2.0 * s / 30.0); peaks.push_back (p);
        }
        if (! rms.empty())
        {
            std::sort (rms.begin(), rms.end(), std::greater<double>()); std::sort (peaks.begin(), peaks.end(), std::greater<double>());
            const size_t top = std::max<size_t> (1, (size_t) std::lround (rms.size() * 0.2));
            double s = 0; for (size_t i = 0; i < top; ++i) s += rms[i];
            const double p2 = peaks.size() > 1 ? peaks[1] : peaks[0];
            dr = (float) (20.0 * std::log10 (p2 / std::sqrt (s / top)));
        }
    }
    if (blocks.size() > 72000) blocks.erase (blocks.begin(), blocks.begin() + 36000);
}

// ---- CLEAN (estimate): how often the loud moments' peaks sit pinned within 1 dB of the loudest peak
void Lab::cleanUpdate()
{
    if (cbFill < 100) return;
    float maxR = -200; for (int i = 0; i < cbFill; ++i) maxR = std::max (maxR, cbRms[(size_t) i]);
    if (maxR < -50) { clean = -1; return; }   // (near) silence
    float maxP = -200; int loud = 0; double sR = 0, sR2 = 0;
    for (int i = 0; i < cbFill; ++i) if (cbRms[(size_t) i] > maxR - 15) { maxP = std::max (maxP, cbPeak[(size_t) i]); ++loud; sR += cbRms[(size_t) i]; sR2 += (double) cbRms[(size_t) i] * cbRms[(size_t) i]; }
    if (loud < 20) { clean = -1; return; }
    const double meanR = sR / loud, sdR = std::sqrt (std::max (0.0, sR2 / loud - meanR * meanR));
    if (sdR < 0.5 && maxP - meanR < 6.0) { clean = -1; return; }   // a steady tone: nothing to pin
    int pinned = 0; for (int i = 0; i < cbFill; ++i) if (cbRms[(size_t) i] > maxR - 15 && cbPeak[(size_t) i] > maxP - 1.0f) ++pinned;
    const float now = (float) (100.0 * (1.0 - (double) pinned / loud));
    clean = clean < 0 ? now : clean + 0.3f * (now - clean);
    cleanSum += now; cleanCount += 1; cleanSession = (float) (cleanSum / cleanCount);
}

// ---- bass tuner: the strongest note under ~180 Hz of the last 0.34 s
void Lab::bassFrame()
{
    std::fill (bBuf.begin(), bBuf.end(), 0.0f);
    for (int k = 0; k < 1024; ++k) bBuf[(size_t) k] = bRing[(size_t) ((bPos + k) % 1024)] * bWin[(size_t) k];
    bfft->performFrequencyOnlyForwardTransform (bBuf.data(), true);
    const double fsd = fs / dec, binHz = fsd / 8192.0, norm = 4.0 / (512.0 * 512.0);
    auto P = [&] (int k) { return (double) bBuf[(size_t) k] * bBuf[(size_t) k] * norm; };
    const int lo = (int) std::ceil (27.0 / binHz), hi = (int) (180.0 / binHz);
    int best = lo; double mean = 0;
    for (int k = lo; k <= hi; ++k) { mean += P (k); if (P (k) > P (best)) best = k; }
    mean /= (hi - lo + 1);
    // a fundamental an octave down that is nearly as strong: that's the note (the peak was its 2nd harmonic)
    if (best * binHz > 55.0)
    {
        const int h = (int) std::lround (best / 2.0); int b2 = h;
        for (int k = h - 4; k <= h + 4; ++k) if (k >= lo && P (k) > P (b2)) b2 = k;
        if (P (b2) > 0.25 * P (best)) best = b2;
    }
    const double y0 = db (P (best - 1)), y1 = db (P (best)), y2 = db (P (best + 1)), d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2 - 1e-12);
    const double f = (best + std::clamp (d, -0.5, 0.5)) * binHz;
    bassDb = (float) y1;
    const double hopSec = 256.0 * dec / fs, decay = std::exp (-hopSec / 10.0);
    for (auto& v : bassPc) v *= (float) decay;
    if (y1 > -55.0 && y1 - db (mean) > 8.0)
    {
        bassHz = (float) f;
        const int pc = (((int) std::lround (12.0 * std::log2 (f / 440.0)) + 9) % 12 + 12) % 12;   // 0 = C
        bassPc[(size_t) pc] += (float) std::pow (10.0, y1 / 20.0);
    }
    else bassHz = 0;
}

// ---- clash: each kick's peak in the low band against the bass between the kicks; the kick's pitch from zero crossings
void Lab::clash (const Engine& e, double tNow)
{
    for (const auto& [tk, s] : e.kicks)
    {
        if (tk <= lastKickDone || tk + 0.12 > tNow) continue;
        float kp = -200; std::vector<float> gap;
        const double prev = lastKickDone > tk - 1.5 ? lastKickDone : tk - 0.5;
        const double g0 = prev + 0.15, g1 = tk - 0.02;
        for (const auto& [t, d] : lowEnv)
        {
            if (t >= tk - 0.01 && t <= tk + 0.08) kp = std::max (kp, d);
            if (t >= g0 && t <= g1) gap.push_back (d);
        }
        if (gap.size() >= 6 && kp > -80)
        {
            std::nth_element (gap.begin(), gap.begin() + (long) gap.size() / 2, gap.end());
            punches.push_back ({ tk, kp - gap[gap.size() / 2] });
            while (punches.size() > 64) punches.pop_front();
        }
        // the kick's pitch: rising zero crossings of the low band 15-85 ms after it
        const auto size = (juce::int64) lowSig.size(), s0 = (juce::int64) ((tk + 0.015) * fs), s1 = (juce::int64) ((tk + 0.085) * fs);
        if (s0 > lowW - size && s1 < lowW)
        {
            std::vector<double> zc; float prevV = lowSig[(size_t) (s0 % size)];
            for (juce::int64 i = s0 + 1; i <= s1; ++i)
            {
                const float v = lowSig[(size_t) (i % size)];
                if (prevV < 0 && v >= 0) zc.push_back ((double) i - 1 + prevV / (prevV - v));
                prevV = v;
            }
            if (zc.size() >= 3)
            {
                const double f = (zc.size() - 1) * fs / (zc.back() - zc.front());
                if (f > 30 && f < 160) { kickHzs.push_back ((float) f); while (kickHzs.size() > 9) kickHzs.pop_front(); }
                // (empty after RESET until a kick's pitch lands in range: reading its middle then crashed)
                if (! kickHzs.empty()) { std::vector<float> v (kickHzs.begin(), kickHzs.end()); std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); kickHz = v[v.size() / 2]; }
            }
        }
        lastKickDone = tk;
    }
}

// ---- groove: where a hit sits against the 1/16 grid (the DAW's, or the detected tempo locked to the kicks)
void Lab::hit (const Engine& e, double t, bool low)
{
    if (lastHitT > 0 && t - lastHitT >= 0.08 && t - lastHitT <= 1.5) tailSegment (lastHitT, t);
    lastHitT = t;
    double s16 = 0, dur16 = 0; int perBar = 16;
    if (! e.gridPos (t, s16, dur16, perBar, gridFromDaw)) return;
    const double nearest = std::round (s16);
    Hit x; x.t = t; x.offMs = (float) ((s16 - nearest) * dur16 * 1000.0); x.low = low;
    x.step = (int) ((((juce::int64) nearest) % perBar + perBar) % perBar);
    hits.push_back (x); while (hits.size() > 96) hits.pop_front();
    // swing (50 % = straight, 66.7 % = triplet), push (mean, ms; minus = ahead of the grid), spread
    double so = 0, se = 0, sa = 0, sq = 0; int no = 0, ne = 0;
    for (const auto& y : hits) { (y.step % 2 ? so : se) += y.offMs; (y.step % 2 ? no : ne)++; sa += y.offMs; sq += (double) y.offMs * y.offMs; }
    const double na = (double) hits.size();
    pushMs = (float) (sa / na); spreadMs = (float) std::sqrt (std::max (0.0, sq / na - (sa / na) * (sa / na)));
    if (no > 2 && ne > 2) swing = (float) juce::jlimit (25.0, 80.0, 50.0 + 50.0 * ((so / no - se / ne) / 1000.0) / dur16);
}

bool Lab::writeClip (const juce::File& f, double secondsBack) const
{
    const juce::int64 size = (juce::int64) recL.size(), n = std::min<juce::int64> (std::min (recW, size), (juce::int64) (secondsBack * fs));
    if (n <= 0) return false;
    juce::AudioBuffer<float> b (2, (int) n);
    for (juce::int64 i = 0; i < n; ++i) { const auto k = (size_t) ((recW - n + i) % size); b.setSample (0, (int) i, recL[k]); b.setSample (1, (int) i, recR[k]); }
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (os == nullptr) return false;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), fs, 2, 24, {}, 0));
    if (w == nullptr) return false;
    os.release();
    return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
}

namespace vt
{
// ---- tails: the hit's peak, how far the gap sits under it, the decay slope (as an RT60 estimate), the shape
void Lab::tailSegment (double t0, double t1)
{
    // the decay after the hit: its peak, then up to 250 ms (or the next hit)
    {
        float pk = -200; double tp = t0;
        for (const auto& [t, d] : tailEnv) if (t >= t0 - 0.005 && t <= t0 + 0.02 && d > pk) { pk = d; tp = t; }
        if (pk > -60)
        {
            std::array<double, 48> sh {}; std::array<int, 48> cn {}; double sx = 0, sy = 0, sxx = 0, sxy = 0; int nn = 0;
            for (const auto& [t, d] : tailEnv)
            {
                const double x = t - tp; if (x < 0 || x > std::min (0.25, t1 - tp - 0.005)) continue;
                const auto bi = (size_t) juce::jlimit (0, 47, (int) (x / 0.25 * 48)); sh[bi] += d - pk; ++cn[bi];
                if (x > 0.01 && d > pk - 40) { sx += x; sy += d; sxx += x * x; sxy += x * d; ++nn; }
            }
            for (size_t i = 0; i < 48; ++i) if (cn[i] > 0) { const float v = (float) (sh[i] / cn[i]); tailShape[i] = tailShapeSet ? tailShape[i] + 0.05f * (v - tailShape[i]) : v; }
            tailShapeSet = true;
            if (nn >= 6) { const double slope = (nn * sxy - sx * sy) / std::max (1e-12, nn * sxx - sx * sx); decays.push_back (slope < -1.0 ? (float) std::min (10.0, -60.0 / slope) : 10.0f); while (decays.size() > 32) decays.pop_front(); }
        }
    }
    if (t1 - lastTailT < 0.5) return;
    lastTailT = t1;
    std::vector<float> lv; for (const auto& [t, d] : tailEnv) if (d > -90) lv.push_back (d);
    if (lv.size() < 200) return;
    std::sort (lv.begin(), lv.end());
    const float p20 = lv[lv.size() / 5], p95 = lv[lv.size() * 95 / 100];
    std::vector<float> dc (decays.begin(), decays.end()); float rt = 0;
    if (! dc.empty()) { std::nth_element (dc.begin(), dc.begin() + (long) dc.size() / 2, dc.end()); rt = dc[dc.size() / 2]; }
    tails.push_back ({ t1, p20 - p95, rt }); while (tails.size() > 16) tails.pop_front();
    return;
}

// ---- kick shape: 300 ms of every kick, lined up on its attack
void Lab::kickShape (const Engine& e, double tNow)
{
    const juce::int64 size = (juce::int64) recL.size();
    for (const auto& [tk, s] : e.kicks)
    {
        if (tk <= lastShapeDone || tk + 0.33 > tNow) continue;
        lastShapeDone = tk;
        const juce::int64 s0 = (juce::int64) ((tk - 0.03) * fs), s1 = (juce::int64) ((tk + 0.33) * fs);
        if (s0 < recW - size + 1 || s1 >= recW || s0 < 0) continue;
        auto m = [&] (juce::int64 i) { const auto k = (size_t) (i % size); return 0.5f * (recL[k] + recR[k]); };
        const juce::int64 lsize = (juce::int64) lowSig.size();
        auto lo = [&] (juce::int64 i) { return (i > lowW - lsize && i < lowW) ? lowSig[(size_t) (i % lsize)] : 0.0f; };   // the kick band (< 150 Hz)
        // the attack: the first point within 20 dB of the peak of the first 80 ms
        float pk = 0; for (juce::int64 i = s0; i < s0 + (juce::int64) (0.11 * fs); ++i) pk = std::max (pk, std::abs (lo (i)));
        if (pk < 1e-4f) continue;
        juce::int64 a = s0; while (a < s0 + (juce::int64) (0.11 * fs) && std::abs (lo (a)) < pk * 0.1f) ++a;
        const juce::int64 start = a - (juce::int64) (0.010 * fs), ms = std::max<juce::int64> (1, (juce::int64) (fs / 1000));
        if (start < recW - size + 1 || start + kKickEnv * ms >= recW) continue;
        std::array<float, kKickEnv> env {};
        // the envelope: the low band's level, held over its own cycle (~8 ms), so the wave's zero crossings don't show
        std::array<float, kKickEnv> raw {};
        for (int b = 0; b < kKickEnv; ++b) { float mx = 0; for (juce::int64 i = start + b * ms; i < start + (b + 1) * ms; ++i) mx = std::max (mx, std::abs (lo (i))); raw[(size_t) b] = mx; }
        for (int b = 0; b < kKickEnv; ++b) { float mx = 0; for (int j = std::max (0, b - 12); j <= std::min (kKickEnv - 1, b + 12); ++j) mx = std::max (mx, raw[(size_t) j]); env[(size_t) b] = 20.0f * std::log10 (mx + 1e-9f); }
        kickEnvs.push_back (env); while (kickEnvs.size() > 16) kickEnvs.pop_front(); ++kicksShaped;
        // its waveform at 4 kHz, low-passed (the body), and the pitch from the zero crossings
        const int dec = std::max (1, (int) std::lround (fs / 4000.0)), nw = (int) ((kKickEnv * ms) / dec);
        kickWave.assign ((size_t) nw, 0.0f); double lp1 = 0, lp2 = 0; const double al = 1.0 - std::exp (-2.0 * kPi * 250.0 / (fs / dec));
        for (int k = 0; k < nw; ++k)
        {
            double acc = 0; for (int j = 0; j < dec; ++j) acc += m (start + (juce::int64) k * dec + j);
            lp1 += al * (acc / dec - lp1); lp2 += al * (lp1 - lp2); kickWave[(size_t) k] = (float) lp2;
        }
        kickPitch.clear(); double lastZ = -1;
        for (int k = 1; k < nw; ++k)
            if (kickWave[(size_t) k - 1] < 0 && kickWave[(size_t) k] >= 0)
            {
                const double z = k - 1 + kickWave[(size_t) k - 1] / (kickWave[(size_t) k - 1] - kickWave[(size_t) k]);
                if (lastZ >= 0)
                {
                    const double f = (fs / dec) / (z - lastZ), tms = (0.5 * (z + lastZ)) * dec / fs * 1000.0 - 10.0;
                    if (f > 25 && f < 300 && tms > 0 && tms < 200) kickPitch.push_back ({ (float) tms, (float) f });
                }
                lastZ = z;
            }
        // median of 3: one odd crossing doesn't make a jump
        if (kickPitch.size() >= 3)
        {
            auto p2 = kickPitch;
            for (size_t i = 1; i + 1 < p2.size(); ++i) { float v[3] = { kickPitch[i - 1].second, kickPitch[i].second, kickPitch[i + 1].second }; std::sort (v, v + 3); p2[i].second = v[1]; }
            kickPitch = p2;
        }
    }
}
}
