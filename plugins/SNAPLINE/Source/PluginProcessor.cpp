#include "PluginProcessor.h"
#include "PluginEditor.h"

FlatlineProcessor::FlatlineProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    // PARTS: a part's GAIN is what the GAIN knob is while it plays (0..20 dB, empty: the knob's own GAIN)
    partsModel.absGain = true; partsModel.gainMin = 0.0f; partsModel.gainMax = 20.0f;
}

juce::AudioProcessorValueTreeState::ParameterLayout FlatlineProcessor::createLayout()
{
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool; using C = juce::AudioParameterChoice;
    using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto id = [] (const char* s) { return juce::ParameterID { s, 1 }; };
    auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    auto db = [minus] (bool plus, int dec) { return Attr().withLabel ("dB").withStringFromValueFunction ([=] (float v, int)
        { const float a = std::abs (v) < 0.05f ? 0.0f : v; return (plus && a > 0 ? "+" : a < 0 ? minus : juce::String()) + juce::String (std::abs (a), dec) + " dB"; }); };
    auto pct = Attr().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; });

    l.add (std::make_unique<F> (id ("gain"), "Gain", juce::NormalisableRange<float> (0.0f, 20.0f, 0.1f), 0.0f, db (true, 1)));
    l.add (std::make_unique<F> (id ("ceiling"), "Ceiling", juce::NormalisableRange<float> (-3.0f, 0.0f, 0.1f), -1.0f,
        Attr().withLabel ("dB").withStringFromValueFunction ([minus] (float v, int) { return (v < -0.05f ? minus : juce::String()) + juce::String (std::abs (v), 1) + " dB"; })));
    l.add (std::make_unique<C> (id ("style"), "Style", juce::StringArray { "Transparent", "Punch", "Dense", "Safe", "Snap" }, 0));
    l.add (std::make_unique<B> (id ("autoRelease"), "Auto Release", true));
    juce::NormalisableRange<float> rel (1.0f, 10000.0f, 0.1f); rel.setSkewForCentre (150.0f);
    l.add (std::make_unique<F> (id ("release"), "Release", rel, 100.0f,
        Attr().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
        { return v >= 1000.0f ? juce::String (v / 1000.0f, v < 9950.0f ? 2 : 1) + " s" : juce::String (v, v < 10 ? 1 : 0) + " ms"; })));
    l.add (std::make_unique<F> (id ("link"), "Stereo Link", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pct));
    l.add (std::make_unique<F> (id ("transient"), "Transients", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<B> (id ("upOn"), "Upward On", false));
    l.add (std::make_unique<F> (id ("upAmount"), "Upward Amount", juce::NormalisableRange<float> (0.0f, 12.0f, 0.1f), 3.0f, db (true, 1)));
    l.add (std::make_unique<F> (id ("upBelow"), "Upward Below", juce::NormalisableRange<float> (6.0f, 40.0f, 0.1f), 14.0f,
        Attr().withLabel ("dB").withStringFromValueFunction ([minus] (float v, int) { return minus + juce::String (juce::roundToInt (v)) + " dB"; })));
    l.add (std::make_unique<B> (id ("clipOn"), "Clipper On", false));
    l.add (std::make_unique<F> (id ("clipDrive"), "Clipper Drive", juce::NormalisableRange<float> (0.0f, 12.0f, 0.01f), 1.5f, db (true, 2)));   // (0.01 dB steps: the drawer's fine slider)
    l.add (std::make_unique<B> (id ("clipHard"), "Clipper Hard", false));
    l.add (std::make_unique<B> (id ("clipMask"), "Clipper Mask", false));   // MASK clipping (with clipOn); wins over clipHard
    l.add (std::make_unique<F> (id ("target"), "Target", juce::NormalisableRange<float> (-24.0f, -4.0f, 0.5f), -11.0f,
        Attr().withLabel ("LUFS").withStringFromValueFunction ([minus] (float v, int) { return minus + juce::String (std::abs (v), std::abs (v - std::round (v)) > 0.01f ? 1 : 0) + " LUFS"; })));
    l.add (std::make_unique<B> (id ("truePeak"), "True Peak", false));
    l.add (std::make_unique<C> (id ("lookahead"), "Lookahead", juce::StringArray { "Auto", "0.5 ms", "1 ms", "1.5 ms", "2 ms", "3 ms", "4 ms", "5 ms" }, 0));
    l.add (std::make_unique<C> (id ("dither"), "Dither", juce::StringArray { "Off", "24-bit", "16-bit" }, 0));
    l.add (std::make_unique<B> (id ("bypass"), "Bypass (level matched)", false));
    l.add (std::make_unique<B> (id ("delta"), "Delta", false));
    // SNAP (STYLE 5): TIME (0 = CLIP .. 20 ms, HIGH latency 60 ms; SNAP adds up to 15 ms of latency, HIGH ~90 ms), SNAP (how much of each gain change goes where the wave moves fastest),
    // BITE (how quickly it lets go between peaks, by the music's pitch)
    auto idv2 = [] (const char* s) { return juce::ParameterID { s, 2 }; };
    l.add (std::make_unique<F> (idv2 ("snapTime"), "Snap Time", juce::NormalisableRange<float> (0.0f, 60.0f, 0.01f, 0.4f), 8.0f,
        Attr().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return v < 0.01f ? juce::String ("CLIP") : juce::String (v, v < 10.0f ? 2 : 1) + " ms"; })));
    l.add (std::make_unique<F> (idv2 ("snapAmount"), "Snap", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pct));
    l.add (std::make_unique<F> (idv2 ("snapBite"), "Snap Bite", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add (std::make_unique<B> (idv2 ("snapSmart"), "Snap Smart", false));
    // LOW FOCUS: the low end's contrast. Right: TIGHT (the lows' tails and mud under the hits go down), left: DENSE
    l.add (std::make_unique<F> (juce::ParameterID ("lowFocus", 3), "Low Focus", juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
        Attr().withStringFromValueFunction ([] (float v, int) { return std::abs (v) < 0.5f ? juce::String ("OFF")
                                                                        : (v > 0 ? "TIGHT " : "DENSE ") + juce::String (juce::roundToInt (std::abs (v))); })));
    // SECTIONS: less push into the clipper/limiter in the parts quieter than the loudest (intro, breakdown)
    l.add (std::make_unique<F> (juce::ParameterID ("sections", 3), "Sections", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    // LOW FOCUS PUSH: lifts the lows by up to this much, only where the limiter has room (never on the hits)
    l.add (std::make_unique<F> (juce::ParameterID ("focusPush", 3), "Low Focus Push", juce::NormalisableRange<float> (0.0f, 6.0f, 0.01f), 0.0f,
        Attr().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return v < 0.005f ? juce::String ("OFF") : "+" + juce::String (v, 2) + " dB"; })));
    l.add (std::make_unique<B> (idv2 ("snapHigh"), "Snap High Latency", false));
    // the clipper's mode (replaces SOFT/HARD and MASK; old sessions are mapped in setStateInformation)
    l.add (std::make_unique<C> (idv2 ("clipMode"), "Clip Mode", juce::StringArray { "Clean", "Soft", "Hard", "Mask", "Slay", "Drums" }, 0));
    // the clipper's drawer: PEAKSLAYER's curves
    auto v3 = [] (const char* s) { return juce::ParameterID { s, 3 }; };
    auto sided = [] (const char* neg, const char* pos, const char* zero, float scale, int dec)
    { return Attr().withStringFromValueFunction ([=] (float v, int) { return std::abs (v) < 0.5f / scale ? juce::String (zero) : juce::String (v < 0 ? neg : pos) + " " + juce::String (std::abs (v) * scale, dec); }); };
    l.add (std::make_unique<F> (v3 ("clipShape"), "Clip Shape", juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f, sided ("SOFT", "HARD", "MATCHED", 100.0f, 0)));
    l.add (std::make_unique<F> (v3 ("clipAsym"), "Clip Split", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        Attr().withStringFromValueFunction ([minus] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("EVEN") : juce::String (v < 0 ? "TOP " : "BTM ") + minus + juce::String (std::abs (v), 1) + " dB"; })));
    l.add (std::make_unique<F> (v3 ("slayShred"), "Slay Shred", juce::NormalisableRange<float> (0.0f, 12.0f, 0.1f, 0.6f), 3.0f, db (false, 1)));
    l.add (std::make_unique<F> (v3 ("slayTilt"), "Slay Tilt", juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, sided ("DARK", "BRIGHT", "CENTRE", 1.0f, 0)));
    l.add (std::make_unique<F> (v3 ("slayEdge"), "Slay Edge", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f, pct));
    l.add (std::make_unique<F> (v3 ("slayStereo"), "Slay Stereo", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
    l.add (std::make_unique<F> (v3 ("maskHide"), "Mask Hide", juce::NormalisableRange<float> (0.0f, 20.0f, 0.1f), 10.0f, db (false, 1)));
    l.add (std::make_unique<F> (v3 ("maskTilt"), "Mask Tilt", juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, sided ("DARK", "BRIGHT", "CENTRE", 1.0f, 0)));
    // GLUE: a compressor before everything. LOUD / MEDIUM / SUBTLE = SOLID's Loud master bus / Classic center /
    // Subtle glue presets, CLEAN WIDE = MASTERFUSE's main knob in its CLEAN way (without its limiter). GLUE dials it in
    l.add (std::make_unique<C> (idv2 ("glueType"), "Glue Type", juce::StringArray { "Loud", "Medium", "Subtle", "Clean Wide" }, 2));
    l.add (std::make_unique<F> (idv2 ("glue"), "Glue", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pct));
    // LONG LOWS (1.4): short tops, long lows, in the limiter and before the clipper. On for new instances; sessions from
    // before 1.4 open with both off (setStateInformation), so they sound as they did
    auto v4 = [] (const char* s) { return juce::ParameterID { s, 4 }; };
    l.add (std::make_unique<B> (v4 ("limLows"), "Limiter Long Lows", true));
    l.add (std::make_unique<B> (v4 ("clipLows"), "Clipper Long Lows", true));
    return l;
}

const std::vector<FlatlineProcessor::Preset>& FlatlineProcessor::presets()
{
    // GAIN is 0 in every preset: turn it up yourself (or use LEARN)
    static const std::vector<Preset> p = {
        { "Default", "Clean and transparent: turn GAIN up until the loudness feels right",
          { { "gain", 0 }, { "ceiling", -1 }, { "style", 0 }, { "autoRelease", 1 }, { "link", 100 }, { "transient", 0 }, { "upOn", 0 }, { "clipOn", 0 }, { "truePeak", 0 }, { "target", -11 } } },
        { "Streaming -14", "Aimed at Spotify and YouTube: nothing for them to turn down, true peak safe through their encoders",
          { { "gain", 0 }, { "ceiling", -1 }, { "style", 0 }, { "autoRelease", 1 }, { "link", 100 }, { "transient", 0 }, { "upOn", 0 }, { "clipOn", 0 }, { "truePeak", 1 }, { "target", -14 } } },
        { "Loud Pop -9", "Loud and polished: some upward lift, a clean clip on the very tips",
          { { "gain", 0 }, { "ceiling", -1 }, { "style", 1 }, { "autoRelease", 1 }, { "link", 100 }, { "transient", 15 }, { "upOn", 1 }, { "upAmount", 2.5f }, { "upBelow", 14 }, { "clipOn", 1 }, { "clipDrive", 1.5f }, { "clipHard", 0 }, { "truePeak", 0 }, { "target", -9 } } },
        { "Club -7", "As loud as it gets cleanly: dense limiting, with MASK clipping hiding the distortion under the music",
          { { "gain", 0 }, { "ceiling", -0.5f }, { "style", 2 }, { "autoRelease", 1 }, { "link", 100 }, { "transient", 0 }, { "upOn", 0 }, { "clipOn", 1 }, { "clipDrive", 3 }, { "clipHard", 0 }, { "clipMask", 1 }, { "truePeak", 0 }, { "target", -7 } } },
        { "Redline -4", "Everything up to the red line: MASK clipping does the heavy lifting, the limiter only cleans up what's left",
          { { "gain", 0 }, { "ceiling", -0.5f }, { "style", 0 }, { "autoRelease", 1 }, { "link", 100 }, { "transient", 25 }, { "upOn", 0 }, { "clipOn", 1 }, { "clipDrive", 7.5f }, { "clipHard", 0 }, { "clipMask", 1 }, { "truePeak", 0 }, { "target", -4 } } },
        { "Punch Keeper", "Emphasises the attacks and lets the front of every hit through",
          { { "gain", 0 }, { "ceiling", -1 }, { "style", 1 }, { "autoRelease", 1 }, { "link", 80 }, { "transient", 40 }, { "upOn", 0 }, { "clipOn", 0 }, { "truePeak", 0 }, { "target", -10 } } },
        { "Dense Wall", "Quiet parts up, peaks down: thick and even",
          { { "gain", 0 }, { "ceiling", -1 }, { "style", 2 }, { "autoRelease", 1 }, { "link", 100 }, { "transient", 0 }, { "upOn", 1 }, { "upAmount", 6 }, { "upBelow", 10 }, { "clipOn", 1 }, { "clipDrive", 2 }, { "clipHard", 0 }, { "truePeak", 0 }, { "target", -8 } } },
        { "Gentle Master", "Slow and safe, true peak: catches the peaks, barely touches the rest",
          { { "gain", 0 }, { "ceiling", -1 }, { "style", 3 }, { "autoRelease", 1 }, { "link", 100 }, { "transient", 0 }, { "upOn", 0 }, { "clipOn", 0 }, { "truePeak", 1 }, { "target", -12 } } },
        { "Hard Clip Edge", "Hard clipping into the limiter: crisp, aggressive transients",
          { { "gain", 0 }, { "ceiling", -1 }, { "style", 1 }, { "autoRelease", 1 }, { "link", 100 }, { "transient", 20 }, { "upOn", 0 }, { "clipOn", 1 }, { "clipDrive", 4 }, { "clipHard", 1 }, { "truePeak", 0 }, { "target", -8 } } },
    };
    return p;
}

void FlatlineProcessor::loadPreset (int index)
{
    const auto& all = presets();
    currentPreset = juce::jlimit (0, (int) all.size() - 1, index);
    if (auto* m = apvts.getParameter ("clipMask")) m->setValueNotifyingHost (0.0f);   // presets without "clipMask" use SOFT or HARD
    if (auto* m = apvts.getParameter ("clipHard")) m->setValueNotifyingHost (0.0f);
    if (auto* m = apvts.getParameter ("glue")) m->setValueNotifyingHost (0.0f);       // GLUE starts off
    float hard = 0, mask = 0;
    for (const auto& [pid, v] : all[(size_t) currentPreset].values)
    {
        if (juce::String (pid) == "clipHard") hard = v;
        if (juce::String (pid) == "clipMask") mask = v;
        if (auto* prm = apvts.getParameter (pid)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    }
    // the clip mode: MASK and HARD as they were; the rest use the new default, CLEAN
    if (auto* m = apvts.getParameter ("clipMode")) m->setValueNotifyingHost (m->convertTo0to1 (mask > 0.5f ? 3.0f : hard > 0.5f ? 2.0f : 0.0f));
    apvts.state.setProperty ("preset", currentPreset, nullptr);
    apvts.state.setProperty ("secRefK", dsp.sec.refK.load(), nullptr);      // SECTIONS: the session remembers the calibrated drop
    apvts.state.setProperty ("secRefLow", dsp.sec.refLow.load(), nullptr);
    { auto old = apvts.state.getChildWithName ("PARTS"); if (old.isValid()) apvts.state.removeChild (old, nullptr); apvts.state.appendChild (partsModel.toTree(), nullptr); }
}

fl::Settings FlatlineProcessor::settings() const
{
    auto v = [this] (const char* p) { return (double) apvts.getRawParameterValue (p)->load(); };
    fl::Settings s;
    s.gainDb = v ("gain"); s.ceilingDb = v ("ceiling");
    s.style = (fl::Style) juce::jlimit (0, 4, (int) std::lround (v ("style")));
    s.autoRelease = v ("autoRelease") > 0.5; s.releaseMs = v ("release");
    s.link = v ("link") * 0.01; s.transient = v ("transient") * 0.01;
    s.upOn = v ("upOn") > 0.5; s.upAmountDb = v ("upAmount"); s.upBelowDb = v ("upBelow");
    s.clipOn = v ("clipOn") > 0.5; s.clipDriveDb = v ("clipDrive"); s.clipHard = v ("clipHard") > 0.5; s.clipMask = v ("clipMask") > 0.5;
    s.truePeak = v ("truePeak") > 0.5;
    { static const double looks[8] = { -1, 0.5, 1, 1.5, 2, 3, 4, 5 }; s.lookaheadMs = looks[juce::jlimit (0, 7, (int) std::lround (v ("lookahead")))]; } s.dither = (int) std::lround (v ("dither"));
    s.bypass = v ("bypass") > 0.5; s.delta = v ("delta") > 0.5;
    s.clipMode = juce::jlimit (0, 5, (int) std::lround (v ("clipMode")));
    s.clipShape = v ("clipShape"); s.clipAsymDb = v ("clipAsym"); s.slayShredDb = v ("slayShred"); s.slayTilt = v ("slayTilt") * 0.01;
    s.slayEdge = v ("slayEdge") * 0.01; s.slayStereo = v ("slayStereo") * 0.01; s.maskDb = v ("maskHide"); s.maskTilt = v ("maskTilt") * 0.01;
    s.glueType = juce::jlimit (0, 3, (int) std::lround (v ("glueType"))); s.glueAmount = v ("glue") * 0.01;
    s.snapSmart = v ("snapSmart") > 0.5; s.lowFocus = v ("lowFocus") * 0.01; s.focusPushDb = v ("focusPush"); s.sections = v ("sections") * 0.01; s.snapHigh = v ("snapHigh") > 0.5;
    s.limLows = v ("limLows") > 0.5; s.clipLows = v ("clipLows") > 0.5;
    s.snapTimeMs = v ("snapTime"); s.snapAmount = v ("snapAmount") * 0.01; s.snapBite = v ("snapBite") * 0.01;
    return s;
}

bool FlatlineProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && out == l.getMainInputChannelSet();
}

void FlatlineProcessor::prepareToPlay (double sampleRate, int)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    rate.store (sampleRate);
    dsp.setMaskPath (apvts.getRawParameterValue ("clipOn")->load() > 0.5f && juce::roundToInt (apvts.getRawParameterValue ("clipMode")->load()) == 3);
    dsp.setSnapPath (juce::roundToInt (apvts.getRawParameterValue ("style")->load()) == 4, apvts.getRawParameterValue ("snapHigh")->load() > 0.5f);
    dsp.prepare (sampleRate, getTotalNumInputChannels()); parts.prepare (sampleRate);
    wantLatency.store (dsp.latency());
    setLatencySamples (dsp.latency());
}

void FlatlineProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void FlatlineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());
    const int numCh = juce::jmin (2, buffer.getNumChannels());
    if (numCh == 0 || buffer.getNumSamples() == 0) return;
    float* io[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0) };
    auto s = settings();
    // SECTIONS - MANUAL: where the song is -> which part plays, its push (per sample, in the engine) and its settings
    bool playing = false, hasPos = false; double ppq = -1.0, secs = -1.0, bpm = 0.0, barLen = 4.0, beatLen = 1.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; hasPos = true; }
            if (auto t = pos->getTimeInSeconds()) { secs = *t; hasPos = true; }
            if (auto ts = pos->getTimeSignature()) { barLen = ts->numerator * 4.0 / juce::jmax (1, ts->denominator); beatLen = 4.0 / juce::jmax (1, ts->denominator); }
        }
    if (secs < 0.0 && ppq >= 0.0 && bpm > 0.0) secs = ppq * 60.0 / bpm;
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const float knobs[3] = { v ("glue"), v ("lowFocus"), v ("clipDrive") };
    parts.beginBlock (hasPos, playing, ppq, secs, bpm, juce::jmax (0.25, barLen), beatLen, buffer.getNumSamples(), knobs);
    s.parts = &parts;
    if (parts.manual.load())
    {   // (the part's settings, at the block's end of their crossfade)
        s.glueAmount = parts.value (0) * 0.01; s.lowFocus = parts.value (1) * 0.01; s.clipDriveDb = parts.value (2);
        // GAIN: the knob's own value; the playing part's GAIN comes on top of it sample-exact, as an offset (the knob shows the sum)
        if (const float gb = parts.gainBase.load(); ! std::isnan (gb)) s.gainDb = gb;
    }
    dsp.process (io, numCh, buffer.getNumSamples(), s);
    if (dsp.latency() != wantLatency.load()) { wantLatency.store (dsp.latency()); triggerAsyncUpdate(); }
}

juce::AudioProcessorEditor* FlatlineProcessor::createEditor() { return new FlatlineEditor (*this); }

void FlatlineProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    apvts.state.setProperty ("preset", currentPreset, nullptr);
    apvts.state.setProperty ("secRefK", dsp.sec.refK.load(), nullptr);      // SECTIONS: the session remembers the calibrated drop
    apvts.state.setProperty ("secRefLow", dsp.sec.refLow.load(), nullptr);
    { auto old = apvts.state.getChildWithName ("PARTS"); if (old.isValid()) apvts.state.removeChild (old, nullptr); apvts.state.appendChild (partsModel.toTree(), nullptr); }
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void FlatlineProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            // a session from before the clip modes: SOFT / HARD / MASK carried over
            bool hasMode = false, hasLimLows = false, hasClipLows = false; float hard = 0, mask = 0;
            for (auto* e : xml->getChildIterator())
            {
                const auto id = e->getStringAttribute ("id");
                if (id == "clipMode") hasMode = true;
                else if (id == "limLows") hasLimLows = true;
                else if (id == "clipLows") hasClipLows = true;
                else if (id == "clipHard") hard = (float) e->getDoubleAttribute ("value");
                else if (id == "clipMask") mask = (float) e->getDoubleAttribute ("value");
            }
            if (! hasMode)
            {
                auto* e = xml->createNewChildElement ("PARAM");
                e->setAttribute ("id", "clipMode"); e->setAttribute ("value", mask > 0.5f ? 3 : hard > 0.5f ? 2 : 1);
            }
            // a session from before LONG LOWS: both off, as it sounded
            for (auto [has, pid] : { std::pair<bool, const char*> { hasLimLows, "limLows" }, { hasClipLows, "clipLows" } })
                if (! has) { auto* e = xml->createNewChildElement ("PARAM"); e->setAttribute ("id", pid); e->setAttribute ("value", 0); }
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentPreset = (int) apvts.state.getProperty ("preset", 0);
            dsp.sec.refKIn.store ((float) (double) apvts.state.getProperty ("secRefK", -120.0));   // (none: CALIBRATE)
            dsp.sec.refLowIn.store ((float) (double) apvts.state.getProperty ("secRefLow", -120.0));
            dsp.sec.refPending.store (true);
            partsModel.fromTree (apvts.state.getChildWithName ("PARTS"), apvts.getRawParameterValue ("gain")->load()); partsModel.apply (parts);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FlatlineProcessor(); }
