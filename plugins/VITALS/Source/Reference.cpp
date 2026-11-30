#include "Reference.h"

namespace vt
{
void RefAnalyser::start (const juce::File& f, std::function<void (std::shared_ptr<const RefProfile>, juce::String)> done)
{
    stopThread (4000);
    file = f; onDone = std::move (done); prog = 0;
    startThread (juce::Thread::Priority::low);
}

void RefAnalyser::run()
{
    auto finish = [this] (std::shared_ptr<const RefProfile> p, juce::String why)
    {
        if (threadShouldExit()) return;
        auto cb = onDone;
        juce::MessageManager::callAsync ([cb, p, why] { if (cb) cb (p, why); });
    };
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
    if (rd == nullptr || rd->sampleRate <= 0 || rd->lengthInSamples <= 0) { finish (nullptr, "Can't read " + file.getFileName()); return; }

    // the same engine as the meters, fed as fast as it goes
    const double fs = rd->sampleRate; const juce::int64 len = rd->lengthInSamples;
    auto ring = std::make_unique<Ring>(); Meters meters; HostInfo host;
    meters.prepare (fs); host.rate.store (fs);
    auto eng = std::make_unique<Engine> (*ring, meters, host);
    eng->setSpectro (14, 50.0);

    auto p = std::make_shared<RefProfile>();
    p->name = file.getFileNameWithoutExtension(); p->seconds = (double) len / fs; p->sampleRate = fs;
    std::array<double, Engine::kRows> accM {}, accS {}; double nSpec = 0;
    std::array<double, kBands> accW {}, accC {}; double nBands = 0;
    double accCorr = 0, accSide = 0, nCorr = 0, accMud = 0, accHarsh = 0, nMud = 0, accPsr = 0, nPsr = 0, accCrest = 0, nCrest = 0;

    juce::AudioBuffer<float> b (2, 4096);
    for (juce::int64 pos = 0; pos < len; pos += 4096)
    {
        if (threadShouldExit()) return;
        const int n = (int) std::min<juce::int64> (4096, len - pos);
        b.clear();
        rd->read (&b, 0, n, pos, true, true);
        const float* l = b.getReadPointer (0); const float* r = rd->numChannels > 1 ? b.getReadPointer (1) : l;
        meters.process (l, r, n);
        ring->push (l, r, n);
        eng->tick();
        prog = (float) ((double) (pos + n) / (double) len);
        // the averages: of the loud parts only (short-term over -35 LUFS)
        if (meters.shortTerm.load() < -35.0f) continue;
        for (int k = 0; k < Engine::kRows; ++k) { accM[(size_t) k] += std::pow (10.0, eng->spec4[0][(size_t) k] / 10.0); accS[(size_t) k] += std::pow (10.0, eng->spec4[1][(size_t) k] / 10.0); }
        nSpec += 1;
        auto& x = eng->lab;
        if (x.hasBands) { for (int k = 0; k < kBands; ++k) { accW[(size_t) k] += x.width[(size_t) k]; accC[(size_t) k] += x.corr[(size_t) k]; } nBands += 1; }
        accCorr += eng->corr; accSide += eng->sideUnderMid; nCorr += 1;
        if (x.mudValid) { accMud += x.mud; accHarsh += x.harsh; nMud += 1; }
        if (x.psr > 0) { accPsr += x.psr; nPsr += 1; }
        if (x.crest > 0) { accCrest += x.crest; nCrest += 1; }
    }
    auto& x = eng->lab;
    for (int k = 0; k < Engine::kRows; ++k)
    {
        p->specMid[(size_t) k] = nSpec > 0 ? (float) (10.0 * std::log10 (accM[(size_t) k] / nSpec + 1e-14)) : -120.0f;
        p->specSide[(size_t) k] = nSpec > 0 ? (float) (10.0 * std::log10 (accS[(size_t) k] / nSpec + 1e-14)) : -120.0f;
    }
    for (int k = 0; k < kBands; ++k)
    {
        p->width[(size_t) k] = nBands > 0 ? (float) (accW[(size_t) k] / nBands) : 0.0f;
        p->corr[(size_t) k] = nBands > 0 ? (float) (accC[(size_t) k] / nBands) : 1.0f;
    }
    p->ltMid = x.ltMid; p->ltStereo = x.ltStereo;
    p->corrAll = nCorr > 0 ? (float) (accCorr / nCorr) : 1.0f; p->sideUnderMid = nCorr > 0 ? (float) (accSide / nCorr) : -60.0f;
    p->mud = nMud > 0 ? (float) (accMud / nMud) : 0.0f; p->harsh = nMud > 0 ? (float) (accHarsh / nMud) : 0.0f;
    p->psr = nPsr > 0 ? (float) (accPsr / nPsr) : 0.0f; p->crest = nCrest > 0 ? (float) (accCrest / nCrest) : 0.0f;
    p->integrated = meters.integrated.load(); p->lra = meters.lra.load(); p->truePeak = meters.truePeak.load(); p->shortMax = meters.maxShort.load();
    p->plr = p->integrated > -70 ? p->truePeak - p->integrated : 0.0f; p->dr = x.dr;
    p->stHist.assign (eng->stHist.begin(), eng->stHist.end()); p->lowShare.assign (x.lowShare.begin(), x.lowShare.end());
    p->pumpLow = x.pumpLow; p->pumpFull = x.pumpFull; p->pumpValid = x.pumpBeats > 8;
    {   // a beat that swings more than 12 dB is a tempo the grid didn't lock to, not a pump: leave it out
        float mx = -200, mn = 200; for (float v : p->pumpLow) { mx = std::max (mx, v); mn = std::min (mn, v); }
        if (mx - mn > 12.0f) p->pumpValid = false;
    }
    p->key = eng->keyAll; p->bpm = eng->bpmDetected;
    prog = 1.0f;
    finish (p, {});
}
}
