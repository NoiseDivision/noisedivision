#include "PluginProcessor.h"
#include "PluginEditor.h"

PeakSlayerProcessor::PeakSlayerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& s : scopeIn)  s.store (0.0f);
    for (auto& s : scopeOut) s.store (0.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout PeakSlayerProcessor::createLayout()
{
    using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // CLIP: 0..1 internally, shown as 0..11. Starts at 5; 6.8 is the measured reference setting.
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "clip", 1 }, "Clip",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), kClipDefault,
        Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v * 11.0f, 1); })
              .withValueFromStringFunction ([] (const juce::String& t)
                  { return juce::jlimit (0.0f, 1.0f, t.getFloatValue() / 11.0f); })));

    // SHAPE: -1 soft .. 0 matched .. +1 hard
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "shape", 1 }, "Shape",
        juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f,
        Attr().withStringFromValueFunction ([] (float v, int)
                  {
                      const int pct = juce::roundToInt (std::abs (v) * 100.0f);
                      if (pct == 0) return juce::String ("MATCHED");
                      return juce::String (v < 0.0f ? "SOFT " : "HARD ") + juce::String (pct);
                  })
              .withValueFromStringFunction ([] (const juce::String& t)
                  {
                      const float mag = t.retainCharacters ("0123456789.").getFloatValue() / 100.0f;
                      const bool soft = t.containsIgnoreCase ("soft") || t.contains ("-");
                      return juce::jlimit (-1.0f, 1.0f, soft ? -mag : mag);
                  })));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "hq", 1 }, "HQ", true));

    // SAFE: nothing leaves the plugin over the -0.1 dB ceiling (after MIX, the clip band and OUTPUT), the CEILING way
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "safe", 1 }, "Safe", false));

    auto dbText = [] (float v, int) { return juce::String (v, 1); };

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "in", 1 }, "Input",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
        Attr().withLabel ("dB").withStringFromValueFunction (dbText)));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "out", 1 }, "Output",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
        Attr().withLabel ("dB").withStringFromValueFunction (dbText)));

    // Clip band edges. HPF is off at 20 Hz, LPF is off at 20 kHz (= clip everything).
    juce::NormalisableRange<float> freqRange (kFilterMin, kFilterMax, 1.0f);
    freqRange.setSkewForCentre (1000.0f);
    auto hzText = [] (float v, int) { return juce::String (juce::roundToInt (v)); };

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "hpf", 1 }, "High Pass", freqRange, kFilterMin,
        Attr().withLabel ("Hz").withStringFromValueFunction (hzText)));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lpf", 1 }, "Low Pass", freqRange, kFilterMax,
        Attr().withLabel ("Hz").withStringFromValueFunction (hzText)));

    // Dry/wet mix in percent (100 = fully clipped signal)
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "mix", 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
        Attr().withLabel ("%").withStringFromValueFunction (hzText)));

    // ---- v1.1: modes, split lines, erosion, masking
    // MODE: CLEAN (transparent), DRUMS (the original curve: the default, so old sessions sound the same), MASK, ERODE,
    // SLAY (the erosion clipper; internally Erode)
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 2 }, "Mode", juce::StringArray { "Clean", "Drums", "Mask", "Slay" }, (int) Drums));

    // CEILING: how the ceiling holds after the oversampling. HARD (as 1.0) or SMOOTH
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "ceil", 2 }, "Ceiling", juce::StringArray { "Hard", "Smooth" }, 0));

    // OS: how much oversampling HQ uses. AUTO = 4x (CLEAN 8x), as in 1.0
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "osf", 2 }, "Oversampling", juce::StringArray { "Auto", "2x", "4x", "8x", "16x" }, 0));

    // ASYM: how far the bottom line sits from the top one (dB). + = the bottom clips deeper, - = the top does
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "asym", 2 }, "Asymmetry",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        Attr().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
              { return std::abs (v) < 0.05f ? juce::String ("LINKED") : (v > 0 ? "BOTTOM " : "TOP ") + juce::String (std::abs (v), 1) + " dB"; })));

    // ERODE: how deep the moving threshold reaches under the ceiling (the SHRED line), its colour, edge focus, stereo
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "erode", 2 }, "Shred",
        juce::NormalisableRange<float> (0.0f, 12.0f, 0.1f, 0.6f), 2.0f,
        Attr().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tilt", 2 }, "Erode Tilt",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
        Attr().withStringFromValueFunction ([] (float v, int)
              { const int k = juce::roundToInt (v); return k == 0 ? juce::String ("WHITE") : (k < 0 ? "DARK " : "BRIGHT ") + juce::String (std::abs (k)); })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "edge", 2 }, "Erode Edge",
        juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f,
        Attr().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "stereo", 2 }, "Erode Stereo",
        juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f,
        Attr().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })));

    // MASK: how far under the music's masking threshold the clipping distortion is kept
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "hide", 2 }, "Mask Hide",
        juce::NormalisableRange<float> (0.0f, 20.0f, 0.1f), 10.0f,
        Attr().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    // DELTA: hear only what the clipping takes away. DITHER: for a fixed-point export
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "delta", 3 }, "Delta", false));
    // the clip band's way. LONG LOWS (1.3): short tops, long lows - under the HPF nothing is split off; a look-ahead gain
    // turns the sound down by as much as the lows alone would go over, then everything is clipped (the LPF has no
    // part). SPLIT (before 1.3): only the band between HPF and LPF is clipped, the rest passes unclipped
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "lows", 4 }, "Clip Band Way",
                                                              juce::StringArray { "SPLIT", "LONG LOWS" }, 1));
    // SECTIONS: the intro and breakdown get less push into the clipper than the drop (0 = as before)
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sections", 3 }, "Sections",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return v < 0.05f ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " %"; })));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "dither", 3 }, "Dither",
        juce::StringArray { "Off", "24-bit", "16-bit", "16-bit shaped" }, 0));
    // MASK TILT: where the clipping's correction may go (DARK: lower down, a warmer clip; BRIGHT: higher up)
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "mtilt", 3 }, "Mask Tilt",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
        Attr().withStringFromValueFunction ([] (float v, int)
              { const int k = juce::roundToInt (v); return k == 0 ? juce::String ("FLAT") : (k < 0 ? "DARK " : "BRIGHT ") + juce::String (std::abs (k)); })));

    // the transient shapers, before the clipper (IN) and after it (OUT): TRAN = the attack of each hit,
    // SUST = what rings on after it. -100 .. +100 %
    auto pct = [] (float v, int) { const int k = juce::roundToInt (v); return k == 0 ? juce::String ("0 %") : (k > 0 ? "+" : "") + juce::String (k) + " %"; };
    for (auto [id, name] : { std::pair<const char*, const char*> { "itran", "In Transient" }, { "isust", "In Sustain" },
                             { "otran", "Out Transient" }, { "osust", "Out Sustain" } })
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 3 }, name, juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
            Attr().withLabel ("%").withStringFromValueFunction (pct)));

    return layout;
}

bool PeakSlayerProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && out == l.getMainInputChannelSet();
}

void PeakSlayerProcessor::setErodeFilters (double rate) noexcept
{
    // the erosion's shaping: lows out under 250 Hz, the top rolled off from 7 kHz (TILT moves it: 2.9 .. 17 kHz)
    double hpHz = 250.0, lpHz = 7000.0 * std::pow (2.0, 1.3 * (double) apvts.getRawParameterValue ("tilt")->load() * 0.01);
       #if PS_TEST_HOOKS
    if (auto* v = std::getenv ("PS_ERO_HP")) hpHz = std::atof (v);
    if (auto* v = std::getenv ("PS_ERO_LP")) lpHz = std::atof (v);
       #endif
    eroHpA = std::exp (-2.0 * juce::MathConstants<double>::pi * hpHz / rate);                         // one-pole high-pass: y = a (y + x - x')
    eroLpA = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * juce::jmin (lpHz, 0.45 * rate) / rate);
}

void PeakSlayerProcessor::setProcessingRate (double rate) noexcept
{
    setErodeFilters (rate);
    const float drive = juce::Decibels::decibelsToGain (driveDbFromKnob (apvts.getRawParameterValue ("clip")->load())
                                                        + apvts.getRawParameterValue ("in")->load());
    driveSmoothed.reset (rate, 0.02);
    driveSmoothed.setCurrentAndTargetValue (drive);
    kneeSmoothed.reset (rate, 0.02);
    kneeSmoothed.setCurrentAndTargetValue (kneeFromShape (apvts.getRawParameterValue ("shape")->load()));
    mixSmoothed.reset (rate, 0.02);
    mixSmoothed.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    asymSmoothed.reset (rate, 0.02);
    asymSmoothed.setCurrentAndTargetValue (apvts.getRawParameterValue ("asym")->load());
    erodeSmoothed.reset (rate, 0.02);
    erodeSmoothed.setCurrentAndTargetValue (1.0f - juce::Decibels::decibelsToGain (-apvts.getRawParameterValue ("erode")->load()));
    dcAmount.reset (rate, 0.05);
    dcAmount.setCurrentAndTargetValue (std::abs (apvts.getRawParameterValue ("asym")->load()) > 0.05f ? 1.0f : 0.0f);
    dcState = { 0.0f, 0.0f };
    erodeNoise.prepare (rate);
}

int PeakSlayerProcessor::latencyFor (int mode, int stages) const noexcept
{
    auto* os = osFor (mode, stages);
    const int osLat = os != nullptr ? (int) std::round (os->getLatencyInSamples()) : 0;
    return (masked (mode) ? maskClipper.latency() : 0) + osLat + (guardFor (stages) ? peakGuard.latency() : 0)
         + (longLowsOn() ? longLows.latency() : 0);
}

void PeakSlayerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    baseSampleRate = sampleRate; preparedBlock = juce::jmax (1, samplesPerBlock);

    using OS = juce::dsp::Oversampling<float>;
    for (size_t st = 1; st <= 4; ++st)
    {
        if (osIir[st] == nullptr)
        {
            osIir[st]  = std::make_unique<OS> (2, st, OS::filterHalfBandPolyphaseIIR);
            osFir[st]  = std::make_unique<OS> (2, st, OS::filterHalfBandFIREquiripple, true, true);
            osQuad[st] = std::make_unique<OS> (4, st, OS::filterHalfBandPolyphaseIIR);
        }
        for (auto* o : { osIir[st].get(), osFir[st].get(), osQuad[st].get() }) { o->initProcessing ((size_t) samplesPerBlock); o->reset(); }
    }
    maskQuad.setSize (4, samplesPerBlock);
    peakGuard.prepare (sampleRate, 4);
    maskWet.setSize (2, samplesPerBlock);

    longLows.prepare (sampleRate, juce::jmax (2, getTotalNumOutputChannels()));
    llGain.assign ((size_t) samplesPerBlock + 64, 1.0f); std::fill (std::begin (llHist), std::end (llHist), 1.0f);
    lastLows = longLowsOn();
    maskClipper.prepare (sampleRate);
    maskClipper.reset();
    for (auto* d : { &maskBandDelay, &maskRestDelay }) for (auto& x : *d) x.setSize (maskClipper.latency());
    for (auto& x : maskDryDelay) x.setSize (maskClipper.latency());

    lastHq = apvts.getRawParameterValue ("hq")->load() > 0.5f;
    lastMode = (int) apvts.getRawParameterValue ("mode")->load();
    lastStages = stagesFor (lastMode, lastHq, (int) apvts.getRawParameterValue ("osf")->load());
    lastSmooth = smoothCeiling();
    lastGuard = guardFor (lastStages) ? (safeOn() ? 3 : 1) : 0;
    latencyReport.now (latencyFor (lastMode, lastStages));
    setProcessingRate (masked (lastMode) ? sampleRate : sampleRate * (double) (1 << lastStages));
    fadeLen = juce::jmax (1, (int) (0.02 * sampleRate));
    fadePos = 1 << 30;

    const auto channels = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    for (size_t r = 0; r < 5; ++r)
    {
        const double f = (double) (1 << r);
        const double rate = sampleRate * f;
        const juce::dsp::ProcessSpec spec { rate, (juce::uint32) (samplesPerBlock * (int) f), channels };
        hpFilter[r].prepare (spec);
        lpFilter[r].prepare (spec);
        hpFilter[r].setType (juce::dsp::StateVariableTPTFilterType::highpass);
        lpFilter[r].setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    }
    hpActive = lpActive = false;

    meter.prepare (sampleRate);
    sections.prepare (sampleRate); parts.prepare (sampleRate);
   #if PS_TEST_HOOKS
    // (tests: PS_SEC_REF="loudness,low" = a calibrated drop, as a saved session has it; PS_SEC_CAL=seconds: CALIBRATE
    // is clicked at that point of the render)
    if (auto* v = std::getenv ("PS_SEC_REF")) { const auto s = juce::StringArray::fromTokens (v, ",", ""); sections.refKIn.store (s[0].getFloatValue()); sections.refLowIn.store (s.size() > 1 ? s[1].getFloatValue() : -120.0f); sections.refPending.store (true); }
    // (tests: PS_PARTS="start,push[,clip];..." = MANUAL parts, starts as typed in the panel (4/4))
    if (auto* v = std::getenv ("PS_PARTS"))
    {
        partsModel.parts.clear(); const float fadeAll = std::getenv ("PS_FADE") ? (float) std::atof (std::getenv ("PS_FADE")) : 0.0f;
        for (auto& e : juce::StringArray::fromTokens (v, ";", ""))
        {
            const auto t = juce::StringArray::fromTokens (e, ",", ""); nd::PartsModel::Part q;
            if (! nd::PartsModel::parseStart (t[0], 4.0, 1.0, q.ppq, q.sec)) continue;
            q.push = t[1].getFloatValue(); q.fadeMs = fadeAll; if (t.size() > 2) { q.has[0] = true; q.val[0] = t[2].getFloatValue() / 11.0f; }
            partsModel.parts.push_back (q);
        }
        partsModel.sort (120.0); partsModel.apply (parts);
    }
        testCalAt = -1; testPos = 0; if (auto* v = std::getenv ("PS_SEC_CAL")) testCalAt = (long long) (std::atof (v) * sampleRate);
   #endif
    inShaper.prepare (sampleRate); outShaper.prepare (sampleRate);

    outSmoothed.reset (sampleRate, 0.02);
    outSmoothed.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (
        apvts.getRawParameterValue ("out")->load()));
}

// Linear below the knee, a quadratic soft knee centred on the ceiling, then flat.
// knee = knee width relative to the ceiling (0 = hard clip, 0.413 = measured curve).
float PeakSlayerProcessor::clip (float x, float ceiling, float knee) noexcept
{
    const float u  = std::abs (x);
    const float w  = knee * ceiling;
    const float lo = ceiling - 0.5f * w;

    float y;
    if (u <= lo)                                     y = u;
    else if (w < 1.0e-6f || u >= ceiling + 0.5f * w) y = ceiling;
    else { const float d = u - lo;                   y = u - (d * d) / (2.0f * w); }

    return std::copysign (y, x);
}

void PeakSlayerProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void PeakSlayerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumSamples() > preparedBlock)   // a block larger than the host announced: in pieces (the oversamplers and MASK's buffers are sized for the announced block)
    {
        for (int pos = 0; pos < buffer.getNumSamples(); pos += preparedBlock)
        {
            const int len = juce::jmin (preparedBlock, buffer.getNumSamples() - pos);
            juce::AudioBuffer<float> part (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), pos, len);
            juce::MidiBuffer m; processBlock (part, m);
        }
        return;
    }
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());

    const int numCh = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (numCh == 0 || numSamples == 0)
        return;

    // the DAW's position, for the display's bars
    {
        bool playing = false, hasPos = false; double ppq = 0.0, bpm = 0.0, barLen = 4.0, barStart = 0.0, beatLen = 1.0, secs = -1.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                playing = pos->getIsPlaying();
                if (auto b = pos->getBpm()) bpm = *b;
                if (auto q = pos->getPpqPosition()) { ppq = *q; hasPos = true; } else playing = false;
                if (auto t = pos->getTimeInSeconds()) { secs = *t; hasPos = true; }
                if (auto ts = pos->getTimeSignature()) { barLen = ts->numerator * 4.0 / juce::jmax (1, ts->denominator); beatLen = 4.0 / juce::jmax (1, ts->denominator); }
                if (auto lb = pos->getPpqPositionOfLastBarStart()) barStart = *lb;
                else barStart = std::floor (ppq / barLen) * barLen;
            }
        syncSeq.fetch_add (1, std::memory_order_acq_rel);
        syncPos.store (scopeWrite.load (std::memory_order_relaxed));
        syncPpq.store (ppq); syncBpm.store (bpm); syncBarLen.store (juce::jmax (0.25, barLen)); syncBarStart.store (barStart);
        syncPlaying.store (playing && bpm > 0.0);
        syncSeq.fetch_add (1, std::memory_order_acq_rel);
        // SECTIONS - MANUAL: which part plays (the song position), and its CLIP / band
        const float knobs[3] = { apvts.getRawParameterValue ("clip")->load(), apvts.getRawParameterValue ("hpf")->load(), apvts.getRawParameterValue ("lpf")->load() };
        if (secs < 0.0 && bpm > 0.0) secs = ppq * 60.0 / bpm;
        parts.beginBlock (hasPos, pos_playing (playing, hasPos), hasPos ? ppq : -1.0, secs, bpm, juce::jmax (0.25, barLen), beatLen, numSamples, knobs);
        partPushDb = (float) parts.advance (numSamples);
        partsManual = parts.manual.load();
        learnPos[0] = hasPos ? ppq : -1.0; learnPos[1] = secs; learnPos[2] = bpm; learnPlaying = playing; learnHasPos = hasPos;
    }

    const float knob  = partsManual ? parts.value (0) : apvts.getRawParameterValue ("clip")->load();
    const float shape = apvts.getRawParameterValue ("shape")->load();
    const float inDb  = apvts.getRawParameterValue ("in")->load();
    const float outDb = apvts.getRawParameterValue ("out")->load();
    const float mix   = apvts.getRawParameterValue ("mix")->load() * 0.01f;
    const bool  hq    = apvts.getRawParameterValue ("hq")->load() > 0.5f;
    const bool  safe  = apvts.getRawParameterValue ("safe")->load() > 0.5f;
    const int   mode  = juce::jlimit (0, (int) kModes - 1, (int) apvts.getRawParameterValue ("mode")->load());
    const float asym  = apvts.getRawParameterValue ("asym")->load();

    const int osChoice = (int) apvts.getRawParameterValue ("osf")->load();
    const int stages = stagesFor (mode, hq, osChoice);
    const bool guard = guardFor (stages);
    // SAFE: the output is held at the plugin's ceiling (-0.1 dB) after MIX, the clip band and OUTPUT, the CEILING
    // switch's way: SMOOTH = the 1 ms peak limiter on the final output (it takes over from the one after the
    // clipper, so the latency stays the same), HARD = pinned
    const bool safeGuard = guard && safe;
    safeGuardNow = safeGuard;
    const bool delta = apvts.getRawParameterValue ("delta")->load() > 0.5f;
    deltaNow = delta;
    auto* os = osFor (mode, stages);
    const int factor = masked (mode) ? 1 : (1 << stages);       // MASK oversamples only its last stage
    const double rate = baseSampleRate * (double) factor;

    // a new mode or oversampling: the latency may change, so the sound goes quiet for 20 ms and fades back in over
    // 20 ms (no click, and the DAW has time to re-align)
    const bool smooth = smoothCeiling();
    const int guardAt = (guard ? 1 : 0) + (safeGuard ? 2 : 0);
    const bool longL = longLowsOn();
    if (hq != lastHq || mode != lastMode || stages != lastStages || smooth != lastSmooth || guardAt != lastGuard || longL != lastLows)
    {
        lastHq = hq; lastMode = mode; lastStages = stages; lastSmooth = smooth; lastGuard = guardAt; lastLows = longL;
        longLows.reset(); std::fill (std::begin (llHist), std::end (llHist), 1.0f);
        for (auto* a : { &osIir, &osFir, &osQuad }) for (auto& o : *a) if (o) o->reset();
        maskClipper.reset();
        for (auto* d : { &maskBandDelay, &maskRestDelay, &maskDryDelay }) for (auto& x : *d) x.clear();
        adaa = {}; peakGuard.reset();
        hpActive = lpActive = false; // forces a filter reset below
        setProcessingRate (rate);
        latencyReport.set (latencyFor (mode, stages));              // (the host is told from the message thread)
        fadePos = 0;
    }

    // SECTIONS rides the push (INPUT + CLIP) by the song's parts, from the input as it arrives
   #if PS_TEST_HOOKS
    if (testCalAt >= 0 && testPos <= testCalAt && testPos + numSamples > testCalAt) sections.startCal.store (true);
    testPos += numSamples;
   #endif
    // SECTIONS: the playing part's GAIN on top of the push (INPUT + CLIP); the total never under 0 dB (the input level)
    const float ownDb = driveDbFromKnob (knob) + inDb;
    const float partDb = partsManual ? juce::jmax (partPushDb.load(), -juce::jmax (0.0f, ownDb)) : 0.0f;
    partGainNowDb.store (partDb);
    driveSmoothed.setTargetValue (juce::Decibels::decibelsToGain (ownDb + partDb));
    kneeSmoothed.setTargetValue (mode == Clean ? kneeClean (shape) : kneeFromShape (shape));
    mixSmoothed.setTargetValue (mix);
    outSmoothed.setTargetValue (juce::Decibels::decibelsToGain (outDb));
    asymSmoothed.setTargetValue (asym);
    erodeSmoothed.setTargetValue (1.0f - juce::Decibels::decibelsToGain (-apvts.getRawParameterValue ("erode")->load()));
    dcAmount.setTargetValue (std::abs (asym) > 0.05f ? 1.0f : 0.0f);

    // Input meter: peak of the signal as it arrives, before any gain
    {
        float pk = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            pk = juce::jmax (pk, buffer.getMagnitude (ch, 0, numSamples));
        if (pk > inputPeak.load (std::memory_order_relaxed))
            inputPeak.store (pk, std::memory_order_relaxed);
    }

    // IN transient shaper: on the sound as it arrives, before INPUT and the clipper
    inShaper.setAmounts (apvts.getRawParameterValue ("itran")->load() * 0.01f, apvts.getRawParameterValue ("isust")->load() * 0.01f);
    if (! inShaper.idle())
        for (int i = 0; i < numSamples; ++i) inShaper.process (buffer.getArrayOfWritePointers(), numCh, i);

    // Clip band: which filters are in use this block
    const float hpHz  = partsManual ? parts.value (1) : apvts.getRawParameterValue ("hpf")->load();
    const float lpHz  = partsManual ? parts.value (2) : apvts.getRawParameterValue ("lpf")->load();
    const size_t r = (size_t) (masked (mode) ? 0 : stages);     // which filter set (by rate)
    const float maxHz = (float) (rate * 0.45);
    const bool hpOn = hpHz > kFilterMin + 0.5f;
    const bool lpOn = lpHz < kFilterMax - 0.5f;

    // LONG LOWS: nothing is split off (the filters only measure, in longLows); SPLIT: the band between them is clipped
    const bool wayLong = apvts.getRawParameterValue ("lows")->load() > 0.5f;     // LONG LOWS chosen (it works when the HPF is on)
    const bool splitHp = hpOn && ! wayLong, splitLp = lpOn && ! wayLong;
    if (splitHp) { if (! hpActive) hpFilter[r].reset(); hpFilter[r].setCutoffFrequency (juce::jmin (hpHz, maxHz)); }
    if (splitLp) { if (! lpActive) lpFilter[r].reset(); lpFilter[r].setCutoffFrequency (juce::jmin (lpHz, maxHz)); }
    hpActive = splitHp; lpActive = splitLp;

    // LONG LOWS: the sound waits 2 ms (in place) while the lows say how far to turn it down; the gain per sample is
    // applied where the clipper sees the sound (the dry, DELTA and the display keep it unturned)
    if (longL)
    {
        longLows.setLowsHz ((double) hpHz);
        const float driveNow = juce::Decibels::decibelsToGain (ownDb + partDb);
        // the lows are aimed 1 dB under the ceiling: the lows filter is a little behind and under a low note's real
        // peak, so aimed at the ceiling itself the clip still squares some of it. Measured, a held 60 / 100 Hz tone
        // pushed 6 dB over: 3.1 / 7.6 % harmonics aimed at the ceiling, 2.1 / 3.9 % at -1 dB, 0.2 to 0.5 dB quieter;
        // further down the loudness drops and the drums get peakier for little more roundness
        constexpr float llAim = 0.89125094f;      // -1 dB
        if ((int) llGain.size() < numSamples) llGain.resize ((size_t) numSamples, 1.0f);   // (never: prepared with the block size)
        float frame[8];
        const int fc = juce::jmin (numCh, 8);
        for (int i = 0; i < numSamples; ++i)
        {
            for (int ch = 0; ch < fc; ++ch) frame[ch] = buffer.getSample (ch, i);
            llGain[(size_t) i] = longLows.process (frame, fc, driveNow, kCeilingLin * llAim, true);
            for (int ch = 0; ch < fc; ++ch) buffer.setSample (ch, i, frame[ch]);
        }
    }

    const int startPos = scopeWrite.load (std::memory_order_relaxed);
    const int smask = scopeSize - 1;
    const float chScale = 1.0f / (float) numCh;
    const float inGain = juce::Decibels::decibelsToGain (inDb);   // the display shows the sound after INPUT

    if (masked (mode))
    {
        processMask (buffer, stages);
    }
    else
    {
        // Everything below happens at the clipper's rate (4x when HQ is on, 8x in CLEAN), so the clipped
        // band, the unclipped rest and the dry signal all stay perfectly lined up.
        juce::dsp::AudioBlock<float> fullBlock (buffer);
        auto block = os != nullptr ? os->processSamplesUp (fullBlock) : fullBlock;
        const int n = (int) block.getNumSamples();

        // ERODE
        const float tilt   = apvts.getRawParameterValue ("tilt")->load() * 0.01f;
        const float edge   = apvts.getRawParameterValue ("edge")->load() * 0.01f;
        const float stereo = apvts.getRawParameterValue ("stereo")->load() * 0.01f;
        if (mode == Erode && tilt != lastEroTilt) { erodeNoise.setTilt (tilt); lastEroTilt = tilt; setErodeFilters (rate); }
        const float dcK = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 5.0f / (float) rate);
        float erodeSum = 0.0f;
        // LONG LOWS: the gain at the clipper's rate, lined up with the oversampler's delay (the gain is smooth, so its
        // low-frequency delay is the one that counts), from this block's gains after the last few of the one before
        const float osLat = os != nullptr ? (float) os->getLatencyInSamples() : 0.0f;
        auto gainAt = [&] (int i) noexcept -> float
        {
            if (! longL) return 1.0f;
            const float t = (float) i / (float) factor - osLat;          // in base-rate samples, from this block's start
            const float u = t + (float) kLlHist;                          // into [history | this block]
            const int j = juce::jlimit (0, kLlHist + numSamples - 2, (int) std::floor (u));
            const float f = juce::jlimit (0.0f, 1.0f, u - (float) j);
            auto at = [&] (int k) { return k < kLlHist ? llHist[k] : llGain[(size_t) (k - kLlHist)]; };
            return at (j) + f * (at (j + 1) - at (j));
        };

        for (int i = 0; i < n; ++i)
        {
            const float gl = gainAt (i);
            const float d = driveSmoothed.getNextValue();
            const float k = kneeSmoothed.getNextValue();
            const float m = mixSmoothed.getNextValue();
            const float as = asymSmoothed.getNextValue();
            const float dc = dcAmount.getNextValue();
            const float D = erodeSmoothed.getNextValue();
            float cT = kCeilingLin, cB = kCeilingLin;
            if (as != 0.0f) asymLevels (as, cT, cB);
            float noise[2] { 0.0f, 0.0f };
            if (mode == Erode) { erodeNoise.next (stereo, noise, numCh); erodeSum += noise[0] * D; }
            float sumIn = 0.0f, sumOut = 0.0f;

            for (int ch = 0; ch < numCh; ++ch)
            {
                float* p = block.getChannelPointer ((size_t) ch);
                const float dry  = p[i];
                const float full = dry * d;             // drive on the whole signal keeps the tonal balance
                const float fullG = full * gl;          // LONG LOWS: turned down by what the lows put over

                float band = fullG;                     // the part that gets clipped
                if (splitHp) band = hpFilter[r].processSample (ch, band);
                if (splitLp) band = lpFilter[r].processSample (ch, band);
                const float rest = fullG - band;        // the part that passes unclipped (SPLIT)

                float clipped;
                if (mode == Erode)
                {
                    // One curve, anti-aliased as a whole: the soft knee (SHAPE) bending towards the ceiling, cut
                    // flat at a second threshold under it that the noise moves every sample, down to the SHRED line
                    // (D = the share of the ceiling it can take away). EDGE: in the middle of a peak far over the
                    // ceiling the threshold is lifted back up (a clean flat top), so it moves where the peak goes
                    // into and comes out of the clip: the corners, where the aliasing is made.
                    // Anti-aliased (ADAA, first order): the clipped wave's average between this sample and the
                    // last, from the curve's integral, so the corners fold back far less. It stays under the
                    // threshold, so the ceiling holds.
                    const bool pos = band >= 0.0f;
                    const float c = pos ? cT : cB;
                    const float over = (std::abs (band) - c) / c;
                    const float lift = edge * juce::jlimit (0.0f, 1.0f, over / juce::jmax (1.0e-4f, 2.0f * D));
                    const float thr = c * (1.0f - D * noise[juce::jmin (ch, 1)] * (1.0f - lift));
                    auto& st = adaa[(size_t) juce::jmin (ch, 1)];
                    ps::ErodeCurve cp { (double) cT, (double) (k * cT), (double) (pos ? thr : cT) },
                                   cn { (double) cB, (double) (k * cB), (double) (pos ? cB : thr) };
                    // the same threshold for this sample on its own side, for both points of the step
                    auto Gx = [&] (double v) { return v >= 0.0 ? cp.G (v) : cn.G (-v); };
                    auto gx = [&] (double v) { return v >= 0.0 ? cp.g (v) : -cn.g (-v); };
                    const double x0 = st.x, x1 = band, dx = x1 - x0;
                    // where the wave stays under the knee, it is only delayed half a sample, its top intact; where it
                    // clips, the anti-aliased average (which can't pass the threshold); a short blend between
                    const double avgClip = std::abs (dx) < 1.0e-6 ? gx (0.5 * (x0 + x1)) : (Gx (x1) - Gx (x0)) / dx;
                    const float flat = st.band.process (band);
                    const double knee = juce::jmin (cp.lo(), cn.lo(), (double) thr) * (1.0 - D);
                    const double wLin = juce::jlimit (0.0, 1.0, (knee - juce::jmax (std::abs (x0), std::abs (x1))) / (0.2 * knee) );
                    const double eroded = avgClip + wLin * ((double) flat - 0.5 * (x0 + x1));
                    // the same step through the plain curve (no erosion): the erosion's own part is the difference.
                    // That part is shaped before it goes back in: the lows out (a dip in a bass-heavy peak takes a
                    // chunk of bass with it: a muddy thump) and the top softened (fizz the music can't hide), so it
                    // is the grainy crunch in the presence range, where the music covers it best
                    ps::ErodeCurve pp { (double) cT, (double) (k * cT), (double) cT }, pn { (double) cB, (double) (k * cB), (double) cB };
                    auto Gp = [&] (double v) { return v >= 0.0 ? pp.G (v) : pn.G (-v); };
                    auto gp = [&] (double v) { return v >= 0.0 ? pp.g (v) : -pn.g (-v); };
                    const double avgPlain = std::abs (dx) < 1.0e-6 ? gp (0.5 * (x0 + x1)) : (Gp (x1) - Gp (x0)) / dx;
                    const double kneeP = juce::jmin (pp.lo(), pn.lo());
                    const double wLinP = juce::jlimit (0.0, 1.0, (kneeP - juce::jmax (std::abs (x0), std::abs (x1))) / (0.2 * kneeP));
                    const double plain = avgPlain + wLinP * ((double) flat - 0.5 * (x0 + x1));
                    const double e = eroded - plain;
                    // high-pass (2 poles, Butterworth-ish via two one-poles' difference) and low-pass
                    const double h1 = eroHpA * (st.hp1 + e - st.hpx1);  st.hpx1 = e;  st.hp1 = h1;
                    const double h2 = eroHpA * (st.hp2 + h1 - st.hpx2); st.hpx2 = h1; st.hp2 = h2;
                    st.lp += eroLpA * (h2 - st.lp); st.lp2 += eroLpA * (st.lp - st.lp2);
                    clipped = juce::jlimit (-cB, cT, (float) (plain + st.lp2));
                   #if PS_TEST_HOOKS
                    static const bool noAdaa = std::getenv ("PS_NO_ADAA") != nullptr;   // the tests compare with and without
                    if (noAdaa) clipped = (float) gx (x1);
                   #endif
                    st.x = band;
                }
                else if (mode == Clean)
                {
                    // CLEAN: the curve anti-aliased (ADAA, as in ERODE, with no erosion): with HQ off it still folds
                    // back far less; with HQ on, 8x linear-phase oversampling does the rest
                    auto& st = adaa[(size_t) juce::jmin (ch, 1)];
                    ps::ErodeCurve cp { (double) cT, (double) (k * cT), (double) cT }, cn { (double) cB, (double) (k * cB), (double) cB };
                    auto Gx = [&] (double v) { return v >= 0.0 ? cp.G (v) : cn.G (-v); };
                    auto gx = [&] (double v) { return v >= 0.0 ? cp.g (v) : -cn.g (-v); };
                    const double x0 = st.x, x1 = band, dx = x1 - x0;
                    const double avgClip = std::abs (dx) < 1.0e-6 ? gx (0.5 * (x0 + x1)) : (Gx (x1) - Gx (x0)) / dx;
                    const float flat = st.band.process (band);
                    const double knee = juce::jmin (cp.lo(), cn.lo());
                    const double wLin = juce::jlimit (0.0, 1.0, (knee - juce::jmax (std::abs (x0), std::abs (x1))) / (0.2 * knee));
                    clipped = juce::jlimit (-cB, cT, (float) (avgClip + wLin * ((double) flat - 0.5 * (x0 + x1))));
                    st.x = band;
                }
                else
                {
                    clipped = (as == 0.0f) ? clip (band, kCeilingLin, k) : clipAsym (band, cT, cB, k);
                }

                // split lines: a lopsided clip leaves a DC offset in what was clipped; a gentle 5 Hz filter takes
                // it out, and the ceiling holds (taking the offset out moves the flat tops a little)
                if (dc > 0.0f && ch < 2)
                {
                    dcState[(size_t) ch] += dcK * (clipped - dcState[(size_t) ch]);
                    clipped = juce::jlimit (-kCeilingLin, kCeilingLin, clipped - dc * dcState[(size_t) ch]);
                }

                float restA = rest, dryA = dry;
                if ((mode == Erode || mode == Clean) && ch < 2)   // the anti-aliased clip is half a sample late: so are these
                {
                    auto& st = adaa[(size_t) ch];
                    restA = st.rest.process (rest); dryA = st.dry.process (dry);
                }
                const float wet = clipped + restA;

                sumIn  += full;
                sumOut += wet;
                if (delta)
                {
                    // DELTA: only what the clipping takes away (the wet against the same signal unclipped)
                    const float fullA = ((mode == Erode || mode == Clean) && ch < 2) ? adaa[(size_t) ch].full.process (full) : full;
                    p[i] = m * (wet - fullA);
                }
                else p[i] = dryA + m * (wet - dryA);    // dry/wet mix
            }

            // the anti-aliased modes are half a sample late: so is the display's input copy (the audibility lane
            // compares the two)
            if (mode == Clean || mode == Erode) sumIn = scopeHalf.process (sumIn);

            // Scope: the sound after INPUT (before CLIP's drive) and what the clipper made of it, on the same
            // scale, so the lines on the display sit where clipping starts. One point per output sample
            if (i % factor == 0)
            {
                const float toLine = inGain / d;
                const auto pos = (size_t) ((startPos + i / factor) & smask);
                scopeIn [pos].store (sumIn  * chScale * toLine, std::memory_order_relaxed);
                scopeOut[pos].store (sumOut * chScale * toLine, std::memory_order_relaxed);
            }
        }
        if (mode == Erode) erodeNow.store (erodeSum / (float) juce::jmax (1, n), std::memory_order_relaxed);

        if (os != nullptr)
        {
            os->processSamplesDown (fullBlock);

            // The downsampling filter can ring slightly past the ceiling. When the whole signal went through the
            // clipper: CEILING SMOOTH turns it down with the 1 ms peak limiter, HARD pins it (as in 1.0)
            if (guard && ! safeGuard)
            {
                if (! splitHp && ! splitLp && mix >= 0.999f && ! mixSmoothed.isSmoothing())
                    for (int i = 0; i < numSamples; ++i) peakGuard.process (buffer.getArrayOfWritePointers(), numCh, i, kCeilingLin, numCh);
                else
                    for (int i = 0; i < numSamples; ++i) peakGuard.process (buffer.getArrayOfWritePointers(), numCh, i, 1.0e9f, numCh);   // only the delay (the latency stays the same)
            }
            else if (! splitHp && ! splitLp && mix >= 0.999f && ! mixSmoothed.isSmoothing())
                for (int ch = 0; ch < numCh; ++ch)
                    juce::FloatVectorOperations::clip (buffer.getWritePointer (ch), buffer.getReadPointer (ch),
                                                       -kCeilingLin, kCeilingLin, numSamples);
        }
    }

    // LONG LOWS: the last gains, for lining the next block up
    if (longL && numSamples >= kLlHist)
        for (int k = 0; k < kLlHist; ++k) llHist[k] = llGain[(size_t) (numSamples - kLlHist + k)];
    else if (longL)
    {
        for (int k = 0; k < kLlHist - numSamples; ++k) llHist[k] = llHist[k + numSamples];
        for (int k = 0; k < numSamples; ++k) llHist[kLlHist - numSamples + k] = llGain[(size_t) k];
    }

    // Output gain
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = outSmoothed.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
            buffer.getWritePointer (ch)[i] *= g;
    }

    // OUT transient shaper: after the clipper, MIX and OUTPUT. Turning TRAN up lifts the hits over the ceiling
    // again: SAFE holds them (its HARD / SMOOTH way)
    outShaper.setAmounts (apvts.getRawParameterValue ("otran")->load() * 0.01f, apvts.getRawParameterValue ("osust")->load() * 0.01f);
    if (! outShaper.idle())
        for (int i = 0; i < numSamples; ++i) outShaper.process (buffer.getArrayOfWritePointers(), numCh, i);

    if (safeGuard)
        for (int i = 0; i < numSamples; ++i) peakGuard.process (buffer.getArrayOfWritePointers(), numCh, i, kCeilingLin, numCh);

    // after a mode / HQ change: quiet, then a fade in
    if (fadePos < 2 * fadeLen)
    {
        for (int i = 0; i < numSamples; ++i, ++fadePos)
        {
            const float g = fadePos < fadeLen ? 0.0f : juce::jmin (1.0f, (float) (fadePos - fadeLen) / (float) fadeLen);
            for (int ch = 0; ch < numCh; ++ch) buffer.getWritePointer (ch)[i] *= g;
        }
    }

    // SAFE: nothing leaves the plugin above the ceiling (HARD: this is the pin; SMOOTH: the limiter has done it)
    if (safe)
        for (int ch = 0; ch < numCh; ++ch)
            juce::FloatVectorOperations::clip (buffer.getWritePointer (ch), buffer.getReadPointer (ch),
                                               -kCeilingLin, kCeilingLin, numSamples);

    // DITHER: the very last step, for a fixed-point export (off / 24-bit / 16-bit / 16-bit shaped)
    if (const int dith = juce::roundToInt (apvts.getRawParameterValue ("dither")->load()); dith > 0)
    {
        const float lsb = dith == 1 ? 1.0f / 8388608.0f : 1.0f / 32768.0f;
        for (int ch = 0; ch < juce::jmin (numCh, 2); ++ch)
        {
            auto* p = buffer.getWritePointer (ch);
            float& err = ditherErr[(size_t) ch];
            for (int i = 0; i < numSamples; ++i)
            {
                const float tpdf = (ditherRng.nextFloat() - ditherRng.nextFloat()) * lsb;
                const float in = dith == 3 ? p[i] - err : p[i];          // shaped: first-order error feedback (noise up 6 dB/oct)
                const float q = std::round ((in + tpdf) / lsb) * lsb;
                if (dith == 3) err = q - in;
                p[i] = q;
            }
        }
    }

    meter.process (buffer.getArrayOfReadPointers(), numCh, numSamples);

    scopeCount.fetch_add (numSamples, std::memory_order_relaxed);
    scopeWrite.store ((startPos + numSamples) & smask, std::memory_order_release);
}

// MASK: the mask clipper on the clip band, at the normal rate (it finds the overs at 2x itself), then the plain
// ceiling for what is left (4x in HQ). The rest of the band and the dry signal wait for it (its latency, 1024 samples
// at 44.1 / 48 kHz).
void PeakSlayerProcessor::processMask (juce::AudioBuffer<float>& buffer, int stages)
{
    const bool hq = stages > 0;
    auto* osq = osQuad[(size_t) juce::jlimit (0, 4, stages)].get();
    const int numCh = buffer.getNumChannels(), n = buffer.getNumSamples();
    const float hide = apvts.getRawParameterValue ("hide")->load();
    maskClipper.setTilt (apvts.getRawParameterValue ("mtilt")->load() * 0.01);
    const bool hpOn = hpActive, lpOn = lpActive, llOn = longLowsOn();
    const float inGain = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("in")->load());
    const int startPos = scopeWrite.load (std::memory_order_relaxed);
    const int smask = scopeSize - 1;
    float cT = kCeilingLin, cB = kCeilingLin;
    const float dcK = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 5.0f / (float) baseSampleRate);

    maskQuad.setSize (4, n, false, false, true);
    for (int i = 0; i < n; ++i)
    {
        const float d = driveSmoothed.getNextValue();
        kneeSmoothed.getNextValue();
        const float as = asymSmoothed.getNextValue();
        cT = cB = kCeilingLin;
        if (as != 0.0f) asymLevels (as, cT, cB);
        float band[2] {}, rest[2] {}, full[2] {}, dry[2] {};
        for (int ch = 0; ch < 2; ++ch)
        {
            const int src = juce::jmin (ch, numCh - 1);
            dry[ch] = buffer.getSample (src, i);
            full[ch] = dry[ch] * d;
            float b = full[ch] * (llOn ? llGain[(size_t) i] : 1.0f);      // LONG LOWS: turned down by what the lows put over
            const float fullG = b;
            if (ch < numCh)
            {
                if (hpOn) b = hpFilter[0].processSample (ch, b);
                if (lpOn) b = lpFilter[0].processSample (ch, b);
            }
            band[ch] = b; rest[ch] = fullG - b;
        }
        double l = band[0], rr = band[1];
        maskClipper.process (l, rr, true, (double) cT, (double) hide, (double) cB);
        float shaped[2] { (float) l, (float) rr };
        const float dc = dcAmount.getNextValue();
        if (dc > 0.0f)
            for (int ch = 0; ch < 2; ++ch)
            {
                dcState[(size_t) ch] += dcK * (shaped[ch] - dcState[(size_t) ch]);
                shaped[ch] -= dc * dcState[(size_t) ch];
            }
        float sumIn = 0.0f, sumOut = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            const float restD = maskRestDelay[(size_t) ch].push (rest[ch]);
            const float fullD = maskBandDelay[(size_t) ch].push (full[ch]);
            const float dryD  = maskDryDelay[(size_t) ch].push (dry[ch]);
            const float wet = shaped[ch] + restD;
            maskQuad.setSample (ch, i, deltaNow ? wet - fullD : wet);   // DELTA: only what the clipping takes away
            maskQuad.setSample (2 + ch, i, deltaNow ? 0.0f : dryD);
            if (ch < numCh) { sumIn += fullD; sumOut += wet; }
        }
        const float toLine = inGain / d;
        const auto pos = (size_t) ((startPos + i) & smask);
        scopeIn [pos].store (sumIn  / (float) numCh * toLine, std::memory_order_relaxed);
        scopeOut[pos].store (sumOut / (float) numCh * toLine, std::memory_order_relaxed);
    }

    // what the masking left over the ceiling, oversampled in HQ (the dry goes through the same stage, so MIX lines up)
    juce::dsp::AudioBlock<float> quad (maskQuad);
    auto up = (hq && osq != nullptr) ? osq->processSamplesUp (quad) : quad;
    const int un = (int) up.getNumSamples();
   #if PS_TEST_HOOKS
    static const bool noCeil = std::getenv ("PS_NO_CEIL") != nullptr;   // the tests look at what the masking alone did
   #else
    static constexpr bool noCeil = false;
   #endif
    if (! noCeil)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* p = up.getChannelPointer ((size_t) ch);
            for (int i = 0; i < un; ++i) p[i] = juce::jlimit (-kCeilingLin, kCeilingLin, p[i]);
        }
    }
    if (hq && osq != nullptr)
    {
        osq->processSamplesDown (quad);
        // the downsampler's ring over the ceiling: SMOOTH = the 1 ms peak limiter on the wet (the dry delayed the same);
        // HARD = pinned below, as in the other modes
        if (smoothCeiling() && ! safeGuardNow)
        {
            float* const* q = maskQuad.getArrayOfWritePointers();
            for (int i = 0; i < n; ++i) peakGuard.process (q, 4, i, noCeil ? 1.0e9f : kCeilingLin, 2);
        }
    }

    for (int i = 0; i < n; ++i)
    {
        const float m = mixSmoothed.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
        {
            float wet = maskQuad.getSample (ch, i);
            if (hq && ! noCeil && ! safeGuardNow) wet = juce::jlimit (-kCeilingLin, kCeilingLin, wet);   // (the peak limiter has done it; a safety net)
            const float dryV = maskQuad.getSample (2 + ch, i);
            buffer.setSample (ch, i, dryV + m * (wet - dryV));
        }
    }
}

juce::AudioProcessorEditor* PeakSlayerProcessor::createEditor()
{
    return new PeakSlayerEditor (*this);
}

void PeakSlayerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    apvts.state.setProperty ("secRefK", sections.refK.load(), nullptr);      // SECTIONS: the session remembers the calibrated drop
    { auto old = apvts.state.getChildWithName ("PARTS"); if (old.isValid()) apvts.state.removeChild (old, nullptr); apvts.state.appendChild (partsModel.toTree(), nullptr); }   // and its parts
    apvts.state.setProperty ("secRefLow", sections.refLow.load(), nullptr);
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void PeakSlayerProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            // a session from before 1.3 has no clip band way: it keeps SPLIT, so it sounds as it did
            bool hasLows = false;
            for (auto* e : xml->getChildIterator()) if (e->getStringAttribute ("id") == "lows") hasLows = true;
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            if (! hasLows) if (auto* prm = apvts.getParameter ("lows")) prm->setValueNotifyingHost (0.0f);
            sections.refKIn.store ((float) (double) apvts.state.getProperty ("secRefK", -120.0));   // (none: CALIBRATE)
            sections.refLowIn.store ((float) (double) apvts.state.getProperty ("secRefLow", -120.0)); sections.refPending.store (true);
            partsModel.fromTree (apvts.state.getChildWithName ("PARTS")); partsModel.apply (parts);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PeakSlayerProcessor();
}
