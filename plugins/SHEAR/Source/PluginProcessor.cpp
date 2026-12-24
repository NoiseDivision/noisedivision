#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetManager.h"

namespace
{
juce::StringArray typeNames() { juce::StringArray a; for (int t = 0; t < shr::kTypes; ++t) a.add (shr::typeName (t)); return a; }
juce::StringArray divNames() { juce::StringArray a; for (auto& d : lfo::divisions()) a.add (d.name); return a; }
juce::StringArray filterNames() { juce::StringArray a; for (int t = 0; t < shr::kFilterTypes; ++t) a.add (juce::String::fromUTF8 (shr::filterName (t))); return a; }
juce::StringArray keyNames()
{
    static const char* n[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    juce::StringArray a { "AUTO" };
    for (int i = 0; i < 12; ++i) a.add (juce::String (n[i]) + " MAJ");
    for (int i = 0; i < 12; ++i) a.add (juce::String (n[i]) + " MIN");
    return a;
}
using Float = juce::AudioParameterFloat;
using Choice = juce::AudioParameterChoice;
using Bool = juce::AudioParameterBool;
using Attr = juce::AudioParameterFloatAttributes;

juce::NormalisableRange<float> hzRange (float lo, float hi, float centre)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}
Attr hzAttr() { return Attr().withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String ((int) std::lround (v)) + " Hz"; }); }
Attr dbAttr() { return Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; }); }
Attr pctAttr() { return Attr().withStringFromValueFunction ([] (float v, int) { return juce::String ((int) std::lround (v)) + " %"; }); }
Attr msAttr() { return Attr().withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String ((int) std::lround (v)) + " ms"; }); }
}

juce::AudioProcessorValueTreeState::ParameterLayout ShearProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto pid = [] (const juce::String& id) { return juce::ParameterID { id, 1 }; };

    // ---- the split
    p.push_back (std::make_unique<Choice> (pid ("axis"), "Split By", juce::StringArray { "BAND", "TEXTURE", "POLARITY", "TIME", "MID/SIDE" }, 0));
    p.push_back (std::make_unique<juce::AudioParameterInt> (pid ("slices"), "Slices", 1, 4, 3));
    const float xoDef[3] = { 120.0f, 900.0f, 4000.0f };
    for (int k = 0; k < 3; ++k)
        p.push_back (std::make_unique<Float> (pid ("xo" + juce::String (k + 1)), "Crossover " + juce::String (k + 1), hzRange (30.0f, 16000.0f, 800.0f), xoDef[k], hzAttr()));
    p.push_back (std::make_unique<Float> (pid ("cutHit"), "Hit Length", juce::NormalisableRange<float> (2.0f, 120.0f, 0.0f, 0.5f), 14.0f, msAttr()));
    p.push_back (std::make_unique<Float> (pid ("cutBody"), "Body Length", juce::NormalisableRange<float> (20.0f, 1500.0f, 0.0f, 0.5f), 120.0f, msAttr()));
    p.push_back (std::make_unique<Float> (pid ("polBias"), "Polarity Bias", juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f, pctAttr()));
    p.push_back (std::make_unique<Choice> (pid ("os"), "Oversampling", juce::StringArray { "2x", "4x", "8x", "Low latency" }, 1));

    // ---- the slices
    const int defType[4] = { shr::Clean, shr::Triode, shr::SoftClip, shr::Tape };
    const float defDrive[4] = { 0.0f, 12.0f, 9.0f, 9.0f };
    for (int s = 0; s < shr::kMaxSlices; ++s)
    {
        const auto n = " " + juce::String (s + 1);
        p.push_back (std::make_unique<Choice> (pid (sid ("type", s)), "Type" + n, typeNames(), defType[s]));
        p.push_back (std::make_unique<Float> (pid (sid ("drive", s)), "Drive" + n, juce::NormalisableRange<float> (0.0f, 36.0f), defDrive[s], dbAttr()));
        p.push_back (std::make_unique<Float> (pid (sid ("char", s)), "Character" + n, juce::NormalisableRange<float> (0.0f, 100.0f), 50.0f, pctAttr()));
        p.push_back (std::make_unique<Float> (pid (sid ("bias", s)), "Bias" + n, juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f, pctAttr()));
        p.push_back (std::make_unique<Float> (pid (sid ("smix", s)), "Mix" + n, juce::NormalisableRange<float> (0.0f, 100.0f), 100.0f, pctAttr()));
        p.push_back (std::make_unique<Float> (pid (sid ("level", s)), "Level" + n, juce::NormalisableRange<float> (-24.0f, 12.0f), 0.0f, dbAttr()));
        p.push_back (std::make_unique<Bool> (pid (sid ("solo", s)), "Solo" + n, false));
        p.push_back (std::make_unique<Bool> (pid (sid ("mute", s)), "Mute" + n, false));
    }

    // ---- FILTER
    p.push_back (std::make_unique<Bool> (pid ("fOn"), "Filter On", true));
    p.push_back (std::make_unique<Choice> (pid ("fType"), "Filter Type", filterNames(), 0));
    p.push_back (std::make_unique<Choice> (pid ("fPost"), "Filter Place", juce::StringArray { "PRE", "POST" }, 1));
    p.push_back (std::make_unique<Choice> (pid ("fSlice"), "Filter On Slice", juce::StringArray { "ALL", "1", "2", "3", "4" }, 0));
    p.push_back (std::make_unique<Choice> (pid ("fKey"), "Cutoff Mode", juce::StringArray { "HZ", "KEY" }, 0));
    p.push_back (std::make_unique<Float> (pid ("cutoff"), "Cutoff", hzRange (20.0f, 20000.0f, 900.0f), 800.0f, hzAttr()));
    p.push_back (std::make_unique<Float> (pid ("morph"), "Morph", juce::NormalisableRange<float> (0.0f, 100.0f), 30.0f, pctAttr()));
    p.push_back (std::make_unique<Float> (pid ("spread"), "Spread", juce::NormalisableRange<float> (-24.0f, 24.0f), 0.0f,
                                          Attr().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; })));
    p.push_back (std::make_unique<Float> (pid ("res"), "Resonance", juce::NormalisableRange<float> (0.0f, 100.0f), 40.0f, pctAttr()));
    p.push_back (std::make_unique<Float> (pid ("fDrive"), "Filter Drive", juce::NormalisableRange<float> (0.0f, 24.0f), 0.0f, dbAttr()));
    p.push_back (std::make_unique<Float> (pid ("fMix"), "Filter Mix", juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, pctAttr()));

    // ---- RESONATE
    p.push_back (std::make_unique<Float> (pid ("fb"), "Feedback", juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, pctAttr()));
    p.push_back (std::make_unique<Float> (pid ("decay"), "Decay", juce::NormalisableRange<float> (20.0f, 4000.0f, 0.0f, 0.4f), 400.0f, msAttr()));
    p.push_back (std::make_unique<Float> (pid ("rTone"), "Res Tone", juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f, pctAttr()));
    p.push_back (std::make_unique<Choice> (pid ("rMode"), "Res Pitch From", juce::StringArray { "KEY", "MIDI", "FREE" }, 0));
    p.push_back (std::make_unique<Float> (pid ("rPitch"), "Res Pitch", juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f));
    p.push_back (std::make_unique<Bool> (pid ("rThru"), "Through Filter", true));
    p.push_back (std::make_unique<Choice> (pid ("key"), "Key", keyNames(), 0));

    // ---- MOD carrier
    p.push_back (std::make_unique<Choice> (pid ("carSrc"), "Carrier From", juce::StringArray { "TRACK", "MIDI", "KEY", "FREE", "SIDECHAIN" }, 0));
    p.push_back (std::make_unique<Choice> (pid ("carShape"), "Carrier Shape", juce::StringArray { "SINE", "TRI", "SAW", "SQUARE" }, 0));
    p.push_back (std::make_unique<Float> (pid ("carOct"), "Carrier Octave", juce::NormalisableRange<float> (-4.0f, 4.0f, 1.0f), 0.0f,
                                          Attr().withStringFromValueFunction ([] (float v, int) { const int k = juce::roundToInt (v); return (k > 0 ? "+" : "") + juce::String (k) + " oct"; })));
    p.push_back (std::make_unique<Float> (pid ("carSemi"), "Carrier Semitones", juce::NormalisableRange<float> (-48.0f, 48.0f, 1.0f), 0.0f,
                                          Attr().withStringFromValueFunction ([] (float v, int) { const int k = juce::roundToInt (v); return (k > 0 ? "+" : "") + juce::String (k) + " st"; })));
    p.push_back (std::make_unique<Float> (pid ("carFine"), "Carrier Fine", juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f,
                                          Attr().withStringFromValueFunction ([] (float v, int) { const int k = juce::roundToInt (v); return (k > 0 ? "+" : "") + juce::String (k) + " ct"; })));
    p.push_back (std::make_unique<Float> (pid ("carHz"), "Carrier Hz", hzRange (5.0f, 5000.0f, 200.0f), 110.0f, hzAttr()));
    p.push_back (std::make_unique<Choice> (pid ("carSide"), "Sidechain Carrier", juce::StringArray { "PITCH", "AUDIO" }, 0));
    // ---- MOD on the whole sound
    p.push_back (std::make_unique<Choice> (pid ("wmType"), "Whole MOD", juce::StringArray { "OFF", "FM", "AM", "RM", "PD" }, 0));
    p.push_back (std::make_unique<Float> (pid ("wmDepth"), "Whole MOD Depth", juce::NormalisableRange<float> (0.0f, 100.0f), 50.0f, pctAttr()));
    p.push_back (std::make_unique<Float> (pid ("wmRatio"), "Whole MOD Ratio", juce::NormalisableRange<float> (0.0f, 100.0f), 25.0f,
                                          Attr().withStringFromValueFunction ([] (float v, int) { return shr::modRatioText (v * 0.01f); })));
    p.push_back (std::make_unique<Choice> (pid ("wmPost"), "Whole MOD Place", juce::StringArray { "PRE", "POST" }, 0));

    // ---- envelope followers and macros (modulation sources)
    for (int e = 0; e < shr::kEnvs; ++e)
    {
        const auto b = "env" + juce::String (e + 1), n = "ENV " + juce::String (e + 1) + " ";
        p.push_back (std::make_unique<Choice> (pid (b + "src"), n + "Listens To", juce::StringArray { "INPUT", "SIDECHAIN" }, 0));
        p.push_back (std::make_unique<Float> (pid (b + "att"), n + "Attack", juce::NormalisableRange<float> (0.1f, 200.0f, 0.0f, 0.4f), 5.0f, msAttr()));
        p.push_back (std::make_unique<Float> (pid (b + "rel"), n + "Release", juce::NormalisableRange<float> (5.0f, 2000.0f, 0.0f, 0.4f), 120.0f, msAttr()));
        p.push_back (std::make_unique<Float> (pid (b + "gain"), n + "Gain", juce::NormalisableRange<float> (-24.0f, 36.0f), 0.0f, dbAttr()));
    }
    for (int k = 0; k < shr::kMacros; ++k)
        p.push_back (std::make_unique<Float> (pid ("macro" + juce::String (k + 1)), "Macro " + juce::String (k + 1), juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, pctAttr()));

    // ---- LFOs
    for (int i = 0; i < lfo::kLfos; ++i)
    {
        const auto n = "LFO " + juce::String (i + 1) + " ";
        const auto b = "lfo" + juce::String (i + 1);
        p.push_back (std::make_unique<Choice> (pid (b + "sync"), n + "Rate Mode", juce::StringArray { "BEATS", "HZ" }, 0));
        p.push_back (std::make_unique<Choice> (pid (b + "div"), n + "Rate (beats)", divNames(), lfo::defaultDivision()));
        p.push_back (std::make_unique<Float> (pid (b + "hz"), n + "Rate (Hz)", hzRange (0.01f, 40.0f, 1.0f), 1.0f,
                                              Attr().withStringFromValueFunction ([] (float v, int) { return v < 1.0f ? juce::String (v, 2) + " Hz" : juce::String (v, v < 10 ? 2 : 1) + " Hz"; })));
        p.push_back (std::make_unique<Choice> (pid (b + "trig"), n + "Trigger", juce::StringArray { "FREE", "SYNC", "RETRIG", "ONE SHOT" }, lfo::TrSync));
        p.push_back (std::make_unique<Float> (pid (b + "phase"), n + "Phase", juce::NormalisableRange<float> (0.0f, 360.0f), 0.0f,
                                              Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("\xc2\xb0"); })));
        p.push_back (std::make_unique<Float> (pid (b + "smooth"), n + "Smooth", juce::NormalisableRange<float> (0.0f, 200.0f, 0.0f, 0.5f), 0.0f, msAttr()));
        p.push_back (std::make_unique<Choice> (pid (b + "bi"), n + "Polarity", juce::StringArray { "UNI", "BI" }, 0));
    }

    // ---- OUTPUT
    p.push_back (std::make_unique<Float> (pid ("heatLo"), "Heat Band Low", hzRange (20.0f, 20000.0f, 600.0f), 20.0f, hzAttr()));
    p.push_back (std::make_unique<Float> (pid ("heatHi"), "Heat Band High", hzRange (20.0f, 20000.0f, 600.0f), 20000.0f, hzAttr()));
    p.push_back (std::make_unique<Float> (pid ("glue"), "Glue", juce::NormalisableRange<float> (0.0f, 100.0f), 0.0f, pctAttr()));
    p.push_back (std::make_unique<Float> (pid ("tilt"), "Tilt", juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f, pctAttr()));
    p.push_back (std::make_unique<Float> (pid ("dyn"), "Dynamics", juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f, pctAttr()));
    p.push_back (std::make_unique<Float> (pid ("mix"), "Mix", juce::NormalisableRange<float> (0.0f, 100.0f), 100.0f, pctAttr()));
    p.push_back (std::make_unique<Float> (pid ("out"), "Output", juce::NormalisableRange<float> (-24.0f, 12.0f), 0.0f, dbAttr()));
    p.push_back (std::make_unique<Bool> (pid ("lvlMatch"), "Level Match", true));
    p.push_back (std::make_unique<Bool> (pid ("clip"), "Clip", true));
    p.push_back (std::make_unique<Bool> (pid ("delta"), "Delta", false));
    p.push_back (std::make_unique<Bool> (pid ("linear"), "Linear Phase", false));
    // added in 1.1: version 2, kept at the end so hosts' saved automation keeps its order
    auto pid2 = [] (const juce::String& id) { return juce::ParameterID { id, 2 }; };
    p.push_back (std::make_unique<Choice> (pid2 ("glueMode"), "Glue Mode", juce::StringArray { "BUS", "OTT" }, 0));
    // ---- EQ: low shelf, two bells, high shelf; PRE (into the distortion) or POST (on the wet)
    p.push_back (std::make_unique<Bool> (pid2 ("eqOn"), "EQ On", true));
    p.push_back (std::make_unique<Choice> (pid2 ("eqPost"), "EQ Place", juce::StringArray { "PRE", "POST" }, 0));
    {
        const auto qAttr = Attr().withStringFromValueFunction ([] (float v, int) { return "Q " + juce::String (v, 2); });
        const auto gain = [] { return juce::NormalisableRange<float> (-18.0f, 18.0f); };
        const auto qr = [] { return juce::NormalisableRange<float> (0.2f, 12.0f, 0.0f, 0.4f); };
        p.push_back (std::make_unique<Float> (pid2 ("eqLoF"), "EQ Low Freq", hzRange (20.0f, 1000.0f, 120.0f), 100.0f, hzAttr()));
        p.push_back (std::make_unique<Float> (pid2 ("eqLoG"), "EQ Low Gain", gain(), 0.0f, dbAttr()));
        p.push_back (std::make_unique<Float> (pid2 ("eqB1F"), "EQ Bell 1 Freq", hzRange (20.0f, 20000.0f, 600.0f), 500.0f, hzAttr()));
        p.push_back (std::make_unique<Float> (pid2 ("eqB1G"), "EQ Bell 1 Gain", gain(), 0.0f, dbAttr()));
        p.push_back (std::make_unique<Float> (pid2 ("eqB1Q"), "EQ Bell 1 Q", qr(), 1.0f, qAttr));
        p.push_back (std::make_unique<Float> (pid2 ("eqB2F"), "EQ Bell 2 Freq", hzRange (20.0f, 20000.0f, 600.0f), 2500.0f, hzAttr()));
        p.push_back (std::make_unique<Float> (pid2 ("eqB2G"), "EQ Bell 2 Gain", gain(), 0.0f, dbAttr()));
        p.push_back (std::make_unique<Float> (pid2 ("eqB2Q"), "EQ Bell 2 Q", qr(), 1.0f, qAttr));
        p.push_back (std::make_unique<Float> (pid2 ("eqHiF"), "EQ High Freq", hzRange (1000.0f, 20000.0f, 5000.0f), 8000.0f, hzAttr()));
        p.push_back (std::make_unique<Float> (pid2 ("eqHiG"), "EQ High Gain", gain(), 0.0f, dbAttr()));
    }
    return { p.begin(), p.end() };
}

ShearProcessor::ShearProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undo, "SHEAR", createLayout())
{
    presets = std::make_unique<PresetManager> (apvts);
    presets->onModChanged = [this] { rebuildMod(); };
    auto g = [this] (const juce::String& id) { return P { apvts.getRawParameterValue (id) }; };
    axis = g ("axis"); slices = g ("slices"); for (int k = 0; k < 3; ++k) xo[k] = g ("xo" + juce::String (k + 1));
    cutHit = g ("cutHit"); cutBody = g ("cutBody"); polBias = g ("polBias"); os = g ("os");
    for (int s = 0; s < shr::kMaxSlices; ++s)
    {
        type[s] = g (sid ("type", s)); drive[s] = g (sid ("drive", s)); chr[s] = g (sid ("char", s)); bias[s] = g (sid ("bias", s));
        smix[s] = g (sid ("smix", s)); level[s] = g (sid ("level", s)); solo[s] = g (sid ("solo", s)); mute[s] = g (sid ("mute", s));
    }
    fOn = g ("fOn"); fType = g ("fType"); fPost = g ("fPost"); fSlice = g ("fSlice"); fKey = g ("fKey"); cutoff = g ("cutoff"); morph = g ("morph");
    spread = g ("spread"); res = g ("res"); fDrive = g ("fDrive"); fMix = g ("fMix");
    fb = g ("fb"); decay = g ("decay"); rTone = g ("rTone"); rMode = g ("rMode"); rPitch = g ("rPitch"); rThru = g ("rThru"); key = g ("key");
    for (int e = 0; e < shr::kEnvs; ++e)
    {
        const auto b = "env" + juce::String (e + 1);
        envP[e] = { g (b + "src"), g (b + "att"), g (b + "rel"), g (b + "gain") };
    }
    for (int k = 0; k < shr::kMacros; ++k) macroP[k] = g ("macro" + juce::String (k + 1));
    for (int i = 0; i < lfo::kLfos; ++i)
    {
        const auto b = "lfo" + juce::String (i + 1);
        lfoP[i] = { g (b + "sync"), g (b + "div"), g (b + "hz"), g (b + "trig"), g (b + "phase"), g (b + "smooth"), g (b + "bi") };
    }
    glueMode = g ("glueMode"); eqOn = g ("eqOn"); eqPost = g ("eqPost");
    eqF[0] = g ("eqLoF"); eqG[0] = g ("eqLoG"); eqF[1] = g ("eqB1F"); eqG[1] = g ("eqB1G"); eqQ[1] = g ("eqB1Q");
    eqF[2] = g ("eqB2F"); eqG[2] = g ("eqB2G"); eqQ[2] = g ("eqB2Q"); eqF[3] = g ("eqHiF"); eqG[3] = g ("eqHiG");
    glue = g ("glue"); heatLo = g ("heatLo"); heatHi = g ("heatHi"); tilt = g ("tilt"); dyn = g ("dyn"); mix = g ("mix"); out = g ("out");
    lvlMatch = g ("lvlMatch"); clip = g ("clip"); delta = g ("delta"); linear = g ("linear");
    wmType = g ("wmType"); wmDepth = g ("wmDepth"); wmRatio = g ("wmRatio"); wmPost = g ("wmPost");
    carSrc = g ("carSrc"); carShape = g ("carShape"); carOct = g ("carOct"); carSemi = g ("carSemi"); carFine = g ("carFine"); carHz = g ("carHz"); carSide = g ("carSide");
    apvts.state.setProperty ("presetName", "INIT", nullptr);
    rebuildMod();
    apvts.state.addListener (this);
    startTimerHz (10);
}

ShearProcessor::~ShearProcessor() { stopTimer(); apvts.state.removeListener (this); cancelPendingUpdate(); }

bool ShearProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto o = layouts.getMainOutputChannelSet();
    if (o != juce::AudioChannelSet::mono() && o != juce::AudioChannelSet::stereo()) return false;
    if (layouts.getMainInputChannelSet() != o) return false;
    // the sidechain (for the MOD carrier): off, mono or stereo
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void ShearProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 0.25);
    rate = sampleRate;
    engine.prepare (sampleRate, samplesPerBlock);
    shr::Settings s; readSettings (s); engine.setSettings (s);
    reportedLatency = engine.latency();
    latencyReport.now (reportedLatency);
    // the key tracker listens at about 24 kHz (it only needs the notes under 4 kHz)
    keyDecim = std::max (1, (int) std::lround (sampleRate / 24000.0));
    keyFifo.reset();
    needClear = true;
}

void ShearProcessor::readSettings (shr::Settings& s)
{
    s.axis = (int) axis.get(); s.numSlices = (int) slices.get();
    for (int k = 0; k < 3; ++k) s.crossover[k] = xo[k].get();
    s.cutMs[0] = cutHit.get(); s.cutMs[1] = cutBody.get();
    s.polBias = polBias.get() * 0.01f; s.os = (int) os.get();
    for (int i = 0; i < shr::kMaxSlices; ++i)
    {
        auto& sl = s.slice[(size_t) i];
        sl.type = (int) type[i].get(); sl.driveDb = drive[i].get(); sl.character = chr[i].get() * 0.01f; sl.bias = bias[i].get() * 0.01f;
        sl.mix = smix[i].get() * 0.01f; sl.levelDb = level[i].get(); sl.solo = solo[i].get() > 0.5f; sl.mute = mute[i].get() > 0.5f;
    }
    s.filterOn = fOn.get() > 0.5f; s.filterType = (int) fType.get(); s.filterPost = fPost.get() > 0.5f; s.filterOnSlice = (int) fSlice.get();
    s.cutoffKey = fKey.get() > 0.5f; s.cutoffHz = cutoff.get(); s.morph = morph.get() * 0.01f; s.spreadSt = spread.get(); s.res = res.get() * 0.01f;
    s.filterDriveDb = fDrive.get(); s.filterMix = fMix.get() * 0.01f;
    s.feedback = fb.get() * 0.01f; s.decayMs = decay.get(); s.resTone = rTone.get() * 0.01f; s.pitchMode = (int) rMode.get(); s.resPitch = rPitch.get();
    s.throughFilter = rThru.get() > 0.5f;
    s.keyTonic = keyTonicA.load(); s.keyMinor = keyMinorA.load(); s.midiNote = midiNoteA.load();
    for (int i = 0; i < lfo::kLfos; ++i)
    {
        auto& L = s.lfo[(size_t) i];
        L.hz = lfoP[i].sync.get() > 0.5f; L.div = (int) lfoP[i].div.get(); L.rateHz = lfoP[i].hz.get(); L.trig = (int) lfoP[i].trig.get();
        L.phase = lfoP[i].phase.get() / 360.0f; L.smoothMs = lfoP[i].smooth.get(); L.bipolar = lfoP[i].bi.get() > 0.5f;
    }
    s.midiNotes = midiNoteCount.load();
    for (int e = 0; e < shr::kEnvs; ++e)
        s.env[(size_t) e] = { envP[e].src.get() > 0.5f, envP[e].att.get(), envP[e].rel.get(), envP[e].gain.get() };
    for (int k = 0; k < shr::kMacros; ++k) s.macro[(size_t) k] = macroP[k].get() * 0.01f;
    s.carSource = (int) carSrc.get(); s.carShape = (int) carShape.get(); s.carOct = carOct.get(); s.carSemi = carSemi.get(); s.carFine = carFine.get(); s.carHz = carHz.get();
    s.carSideAudio = carSide.get() > 0.5f;
    { const int wt = (int) wmType.get(); s.wholeType = wt == 0 ? 0 : shr::ModFM + wt - 1; }
    s.wholeDepth = wmDepth.get() * 0.01f; s.wholeRatio = wmRatio.get() * 0.01f; s.wholePost = wmPost.get() > 0.5f;
    s.heatLo = heatLo.get(); s.heatHi = heatHi.get(); s.tilt = tilt.get() * 0.01f; s.glue = glue.get() * 0.01f; s.dynamics = dyn.get() * 0.01f;
    s.glueMode = (int) glueMode.get(); s.eqOn = eqOn.get() > 0.5f; s.eqPost = eqPost.get() > 0.5f;
    for (int k = 0; k < 4; ++k) { s.eqF[(size_t) k] = eqF[k].get(); s.eqG[(size_t) k] = eqG[k].get(); if (k == 1 || k == 2) s.eqQ[(size_t) k] = eqQ[k].get(); }
    s.mix = mix.get() * 0.01f; s.outDb = out.get(); s.levelMatch = lvlMatch.get() > 0.5f; s.clip = clip.get() > 0.5f; s.delta = delta.get() > 0.5f; s.linear = linear.get() > 0.5f;
    shr::sanitize (s);
}

void ShearProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void ShearProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());
    const int n = buffer.getNumSamples();
    for (int c = getMainBusNumInputChannels(); c < getMainBusNumOutputChannels(); ++c) buffer.clear (c, 0, n);
    if (n == 0) return;

    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn()) { midiNoteA.store (msg.getNoteNumber()); midiNoteCount.fetch_add (1); }
    }

    // new shapes or routes from the editor: take them if the lock is free (else next block)
    if (modVersion.load() != modSeen)
    {
        const juce::SpinLock::ScopedTryLockType tl (modLock);
        if (tl.isLocked()) { modAudio = modStaging; targetParamsAudio = targetParams; modSeen = modVersion.load(); }
    }
    // where each modulated knob sits now
    for (int t = 0; t < modAudio.numTargets; ++t)
        if (auto* prm = targetParamsAudio[(size_t) t]) modAudio.targets[(size_t) t].base = prm->getValue();
    engine.setMod (&modAudio);

    shr::Settings s; readSettings (s);
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) s.bpm = *b;
            if (auto q = pos->getPpqPosition()) { s.ppq = *q; s.havePpq = true; }
            s.playing = pos->getIsPlaying();
        }
    engine.setSettings (s);

    const int lat = engine.latency();
    if (lat != reportedLatency) { reportedLatency = lat; latencyReport.set (lat); }      // (the host is told from the message thread)

    auto main = getBusBuffer (buffer, true, 0);
    float* l = main.getWritePointer (0);
    float* r = main.getNumChannels() > 1 ? main.getWritePointer (1) : nullptr;
    // the sidechain, if the host sends one
    const float* scl = nullptr; const float* scr = nullptr;
    if (getBusCount (true) > 1)
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
        {
            auto sc = getBusBuffer (buffer, true, 1);
            if (sc.getNumChannels() > 0) { scl = sc.getReadPointer (0); scr = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : scl; }
        }

    // the key tracker gets the input, averaged down to about 24 kHz (a box filter is enough for notes under 4 kHz)
    {
        int s1, n1, s2, n2;
        const int want = n / keyDecim + 1;
        if (keyFifo.getFreeSpace() >= want)
        {
            float tmp[1024]; int k = 0;
            for (int i = 0; i < n; ++i)
            {
                keyDecimAcc += r != nullptr ? 0.5f * (l[i] + r[i]) : l[i];
                if (++keyDecimN >= keyDecim)
                {
                    tmp[k++] = keyDecimAcc / (float) keyDecimN; keyDecimAcc = 0; keyDecimN = 0;
                    if (k == 1024)
                    {
                        keyFifo.prepareToWrite (k, s1, n1, s2, n2);
                        std::copy (tmp, tmp + n1, keyBuf.begin() + s1); std::copy (tmp + n1, tmp + n1 + n2, keyBuf.begin() + s2);
                        keyFifo.finishedWrite (n1 + n2); k = 0;
                    }
                }
            }
            if (k > 0)
            {
                keyFifo.prepareToWrite (k, s1, n1, s2, n2);
                std::copy (tmp, tmp + n1, keyBuf.begin() + s1); std::copy (tmp + n1, tmp + n1 + n2, keyBuf.begin() + s2);
                keyFifo.finishedWrite (n1 + n2);
            }
        }
    }

    engine.process (l, r, n, scl, scr);
}

void ShearProcessor::timerCallback()
{
    engine.redesignIfWanted();
    const int chosen = (int) key.get();
    if (chosen > 0)
    {
        keyAutoA = false;
        keyTonicA = (chosen - 1) % 12; keyMinorA = chosen > 12;
    }
    else keyAutoA = true;

    if (needClear.exchange (false)) tracker.prepare (rate / keyDecim);
    int s1, n1, s2, n2;
    const int ready = keyFifo.getNumReady();
    if (ready > 0)
    {
        keyFifo.prepareToRead (ready, s1, n1, s2, n2);
        if (n1 > 0) tracker.push (keyBuf.data() + s1, n1);
        if (n2 > 0) tracker.push (keyBuf.data() + s2, n2);
        keyFifo.finishedRead (n1 + n2);
    }
    if (chosen == 0 && ++keyTick >= 10)
    {
        keyTick = 0;
        if (tracker.heardSeconds() >= 2.0)
        {
            const auto k = tracker.key (30.0);
            if (k.tonic >= 0) { keyTonicA = k.tonic; keyMinorA = k.minor; }
        }
    }
}

void ShearProcessor::switchAB (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == abSlot) return;
    abStore[abSlot] = apvts.copyState();
    if (abStore[slot].isValid())
    {
        auto keep = apvts.state.getProperty ("uiScale");
        apvts.replaceState (abStore[slot].createCopy());
        if (! keep.isVoid()) apvts.state.setProperty ("uiScale", keep, nullptr);
    }
    abSlot = slot;
    undo.clearUndoHistory();
    rebuildMod();
}

void ShearProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void ShearProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
    undo.clearUndoHistory();
    rebuildMod();
}

// ---------------------------------------------------------------- LFO shapes and routes
juce::ValueTree ShearProcessor::lfoTree()
{
    auto t = apvts.state.getChildWithName ("LFOS");
    if (! t.isValid()) { t = juce::ValueTree ("LFOS"); apvts.state.appendChild (t, &undo); }
    return t;
}
juce::ValueTree ShearProcessor::routeTree()
{
    auto t = apvts.state.getChildWithName ("ROUTES");
    if (! t.isValid()) { t = juce::ValueTree ("ROUTES"); apvts.state.appendChild (t, &undo); }
    return t;
}
static const char* defaultShapes[lfo::kLfos] = { "SINE", "TRIANGLE", "SAW DOWN", "SMOOTH RANDOM" };

lfo::Shape ShearProcessor::getShape (int i) const
{
    const auto t = apvts.state.getChildWithName ("LFOS");
    for (const auto& c : t)
        if ((int) c.getProperty ("index") == i)
        {
            lfo::Shape s;
            lfo::fromString (s, c.getProperty ("points").toString());
            s.random = juce::jlimit (0, lfo::kRandoms - 1, (int) c.getProperty ("random", 0));
            s.grid = (int) c.getProperty ("grid", 8);
            s.name = c.getProperty ("name").toString();
            return s;
        }
    return lfo::factoryShape (defaultShapes[juce::jlimit (0, lfo::kLfos - 1, i)]);
}

void ShearProcessor::setShape (int i, const lfo::Shape& s)
{
    auto t = lfoTree();
    juce::ValueTree c;
    for (auto ch : t) if ((int) ch.getProperty ("index") == i) c = ch;
    if (! c.isValid()) { c = juce::ValueTree ("LFO"); c.setProperty ("index", i, nullptr); t.appendChild (c, &undo); }
    c.setProperty ("points", lfo::toString (s), &undo);
    c.setProperty ("random", s.random, &undo);
    c.setProperty ("grid", s.grid, &undo);
    c.setProperty ("name", s.name, &undo);
    rebuildMod();
}

juce::ValueTree ShearProcessor::curveTree()
{
    auto t = apvts.state.getChildWithName ("CURVES");
    if (! t.isValid()) { t = juce::ValueTree ("CURVES"); apvts.state.appendChild (t, &undo); }
    return t;
}
lfo::Shape ShearProcessor::getCurve (int slice) const
{
    for (const auto& c : apvts.state.getChildWithName ("CURVES"))
        if ((int) c.getProperty ("index") == slice)
        {
            lfo::Shape s; lfo::fromString (s, c.getProperty ("points").toString());
            s.grid = (int) c.getProperty ("grid", 8); s.name = c.getProperty ("name").toString();
            return s;
        }
    return lfo::curveShape ("SOFT S");
}
void ShearProcessor::setCurve (int slice, const lfo::Shape& s)
{
    auto t = curveTree();
    juce::ValueTree c;
    for (auto ch : t) if ((int) ch.getProperty ("index") == slice) c = ch;
    if (! c.isValid()) { c = juce::ValueTree ("CURVE"); c.setProperty ("index", slice, nullptr); t.appendChild (c, &undo); }
    c.setProperty ("points", lfo::toString (s), &undo);
    c.setProperty ("grid", s.grid, &undo);
    c.setProperty ("name", s.name, &undo);
    rebuildMod();
}

std::vector<ShearProcessor::Route> ShearProcessor::getRoutes() const
{
    std::vector<Route> r;
    for (const auto& c : apvts.state.getChildWithName ("ROUTES"))
        r.push_back ({ (int) c.getProperty ("lfo"), c.getProperty ("param").toString(), (float) c.getProperty ("depth"), (bool) c.getProperty ("bypass", false) });
    return r;
}
std::vector<ShearProcessor::Route> ShearProcessor::routesFor (const juce::String& param) const
{
    std::vector<Route> r;
    for (auto& x : getRoutes()) if (x.param == param) r.push_back (x);
    return r;
}
void ShearProcessor::setRoute (int lfoIndex, const juce::String& param, float depth)
{
    if (! canModulate (param)) return;
    auto t = routeTree();
    for (auto c : t)
        if ((int) c.getProperty ("lfo") == lfoIndex && c.getProperty ("param").toString() == param)
        { c.setProperty ("depth", juce::jlimit (-1.0f, 1.0f, depth), &undo); rebuildMod(); return; }
    juce::ValueTree c ("R");
    c.setProperty ("lfo", lfoIndex, nullptr); c.setProperty ("param", param, nullptr); c.setProperty ("depth", juce::jlimit (-1.0f, 1.0f, depth), nullptr);
    t.appendChild (c, &undo);
    rebuildMod();
}
void ShearProcessor::removeRoute (int lfoIndex, const juce::String& param)
{
    auto t = routeTree();
    for (int k = t.getNumChildren(); --k >= 0;)
    {
        auto c = t.getChild (k);
        if ((lfoIndex < 0 || (int) c.getProperty ("lfo") == lfoIndex) && c.getProperty ("param").toString() == param) t.removeChild (k, &undo);
    }
    rebuildMod();
}

void ShearProcessor::setRouteBypass (int lfoIndex, const juce::String& param, bool bypass)
{
    auto t = routeTree();
    for (auto c : t)
        if ((lfoIndex < 0 || (int) c.getProperty ("lfo") == lfoIndex) && (param.isEmpty() || c.getProperty ("param").toString() == param))
        { if (bypass) c.setProperty ("bypass", true, &undo); else c.removeProperty ("bypass", &undo); }
    rebuildMod();
}
void ShearProcessor::removeSource (int lfoIndex)
{
    auto t = routeTree();
    for (int k = t.getNumChildren(); --k >= 0;) if ((int) t.getChild (k).getProperty ("lfo") == lfoIndex) t.removeChild (k, &undo);
    rebuildMod();
}

void ShearProcessor::rebuildMod()
{
    shr::ModState m;
    for (int i = 0; i < lfo::kLfos; ++i) m.shapes[(size_t) i] = getShape (i);
    // DRAW: each slice's curve as a table
    for (int sIdx = 0; sIdx < 4; ++sIdx)
    {
        const auto c = getCurve (sIdx);
        for (int k = 0; k <= shr::ModState::kCurve; ++k)
            m.curves[(size_t) sIdx][(size_t) k] = 2.0f * lfo::evalDrawn (c, (float) k / shr::ModState::kCurve) - 1.0f;
    }
    std::array<juce::RangedAudioParameter*, shr::ModState::kMaxTargets> params {};
    for (auto& r : getRoutes())
    {
        auto* prm = apvts.getParameter (r.param);
        const auto set = shr::setterFor (r.param);
        if (prm == nullptr || set == nullptr || r.lfo < 0 || r.lfo >= shr::kSources || r.bypass) continue;
        int t = 0;
        while (t < m.numTargets && params[(size_t) t] != prm) ++t;
        if (t == m.numTargets)
        {
            if (m.numTargets >= shr::ModState::kMaxTargets) continue;
            auto& T = m.targets[(size_t) m.numTargets++];
            T.set = set; T.range = &prm->getNormalisableRange(); T.base = prm->getValue(); T.n = 0;
            params[(size_t) t] = prm;
        }
        auto& T = m.targets[(size_t) t];
        if (T.n < shr::kSources) { T.lfo[(size_t) T.n] = r.lfo; T.depth[(size_t) T.n] = r.depth; ++T.n; }
    }
    {
        const juce::SpinLock::ScopedLockType sl (modLock);
        modStaging = m;
        targetParams = params;
        modVersion.fetch_add (1);
    }
    modSerial.fetch_add (1);
}

// ---------------------------------------------------------------- randomize: within ranges that stay musical
void ShearProcessor::randomize (int what)
{
    undo.beginNewTransaction ("Randomize");
    juce::Random rnd;
    auto set = [this] (const juce::String& id, float v) { if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); } };
    auto r = [&rnd] (float lo, float hi) { return lo + (hi - lo) * rnd.nextFloat(); };
    const bool slices = what == RandSmart || what == RandSlices || what == RandAll;
    const bool filter = what == RandSmart || what == RandFilter || what == RandAll;
    const bool mods = what == RandMod || what == RandAll;
    if (slices)
    {
        if (what == RandAll) set ("axis", (float) rnd.nextInt (shr::kAxes));
        // types: mostly ANALOG and SHAPE, sometimes SPECTRAL, MOD or CLEAN; the lowest band often stays clean
        const int axisNow = (int) apvts.getRawParameterValue ("axis")->load();
        for (int sIdx = 0; sIdx < shr::kMaxSlices; ++sIdx)
        {
            int t;
            const float dice = rnd.nextFloat();
            if (axisNow == shr::Band && sIdx == 0 && dice < 0.5f) t = shr::Clean;
            else if (dice < 0.08f) t = shr::Clean;
            else if (dice < 0.3f) t = shr::Tape + rnd.nextInt (5);
            else if (dice < 0.8f) { const int grp = rnd.nextInt (shr::kShapeGroups - 1); const auto& ts = shr::shapeGroupTypes (grp); t = ts[(size_t) rnd.nextInt ((int) ts.size())]; }
            else if (dice < 0.9f) t = shr::Harmonics + rnd.nextInt (6);
            else t = shr::ModFM + rnd.nextInt (4);
            set (sid ("type", sIdx), (float) t);
            set (sid ("drive", sIdx), r (4, 22)); set (sid ("char", sIdx), r (15, 85)); set (sid ("bias", sIdx), rnd.nextFloat() < 0.6f ? 0.0f : r (-40, 40));
            set (sid ("smix", sIdx), rnd.nextFloat() < 0.7f ? 100.0f : r (50, 100)); set (sid ("level", sIdx), r (-3, 1));
        }
        if (axisNow == shr::Band) { const float a = r (70, 180), b = a * r (3, 8), c = b * r (2, 4); set ("xo1", a); set ("xo2", b); set ("xo3", std::min (c, 12000.0f)); }
        if (axisNow == shr::Time) { const float h = r (5, 40); set ("cutHit", h); set ("cutBody", h + r (30, 300)); }
        if (axisNow == shr::Polarity) set ("polBias", r (-40, 40));
    }
    if (filter)
    {
        if (rnd.nextFloat() < 0.65f)
        {
            set ("fType", (float) rnd.nextInt (shr::kFilterTypes)); set ("cutoff", std::exp (r (std::log (200.0f), std::log (5000.0f))));
            set ("morph", r (0, 100)); set ("res", r (10, 70)); set ("fMix", r (40, 100)); set ("fDrive", rnd.nextFloat() < 0.5f ? 0.0f : r (0, 10));
            set ("fPost", (float) rnd.nextInt (2)); set ("spread", rnd.nextFloat() < 0.6f ? 0.0f : r (-7, 7));
        }
        else set ("fMix", 0.0f);
    }
    if (mods)
    {
        // shapes and rates for the LFOs, then 1 - 3 routes to safe targets with small depths
        for (int i = 0; i < lfo::kLfos; ++i)
        {
            const auto& f = lfo::factory()[(size_t) rnd.nextInt ((int) lfo::factory().size())];
            setShape (i, f.shape);
            set ("lfo" + juce::String (i + 1) + "sync", 0.0f); set ("lfo" + juce::String (i + 1) + "div", (float) (2 + rnd.nextInt (13)));
            set ("lfo" + juce::String (i + 1) + "trig", 1.0f);
        }
        auto t = routeTree();
        for (int k = t.getNumChildren(); --k >= 0;) t.removeChild (k, &undo);
        const char* targets[] = { "cutoff", "morph", "drive2", "char2", "smix2", "drive1", "res", "fMix", "drive3" };
        const int nr = 1 + rnd.nextInt (3);
        for (int k = 0; k < nr; ++k) setRoute (rnd.nextInt (lfo::kLfos), targets[rnd.nextInt (9)], r (0.1f, 0.4f) * (rnd.nextBool() ? 1.0f : -1.0f));
    }
    presets->setCurrentName (presets->getCurrentName().upToFirstOccurrenceOf (" (random)", false, false) + " (random)");
    rebuildMod();
}

juce::AudioProcessorEditor* ShearProcessor::createEditor() { return new ShearEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShearProcessor(); }


// ============================================================ slice copy / paste / band count
static const char* const kSliceParams[] = { "type", "drive", "char", "bias", "smix", "level" };

ShearProcessor::SliceData ShearProcessor::getSlice (int slice) const
{
    SliceData d;
    auto v = [this, slice] (const char* b) { auto* p = apvts.getParameter (sid (b, slice)); return p->convertFrom0to1 (p->getValue()); };
    d.type = v ("type"); d.drive = v ("drive"); d.chr = v ("char"); d.bias = v ("bias"); d.smix = v ("smix"); d.level = v ("level");
    d.solo = v ("solo") > 0.5f; d.mute = v ("mute") > 0.5f;
    for (const auto& c : apvts.state.getChildWithName ("CURVES"))
        if ((int) c.getProperty ("index") == slice)
        { d.hasCurve = true; d.curvePoints = c.getProperty ("points").toString(); d.curveName = c.getProperty ("name").toString(); d.curveGrid = (int) c.getProperty ("grid", 8); }
    for (auto& r : getRoutes())
        for (auto* b : kSliceParams)
            if (r.param == sid (b, slice)) d.routes.push_back ({ r.lfo, { juce::String (b), r.depth } });
    return d;
}

void ShearProcessor::setSlice (int slice, const SliceData& d, bool withSoloMute)
{
    auto set = [this, slice] (const char* b, float x)
    {
        if (auto* p = apvts.getParameter (sid (b, slice)))
        { const float n = p->convertTo0to1 (x); if (std::abs (n - p->getValue()) > 1.0e-6f) { p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture(); } }
    };
    set ("type", d.type); set ("drive", d.drive); set ("char", d.chr); set ("bias", d.bias); set ("smix", d.smix); set ("level", d.level);
    if (withSoloMute) { set ("solo", d.solo ? 1.0f : 0.0f); set ("mute", d.mute ? 1.0f : 0.0f); }
    // the DRAW curve
    auto ct = curveTree();
    for (int k = ct.getNumChildren(); --k >= 0;) if ((int) ct.getChild (k).getProperty ("index") == slice) ct.removeChild (k, &undo);
    if (d.hasCurve)
    {
        juce::ValueTree c ("CURVE");
        c.setProperty ("index", slice, nullptr); c.setProperty ("points", d.curvePoints, nullptr);
        c.setProperty ("grid", d.curveGrid, nullptr); c.setProperty ("name", d.curveName, nullptr);
        ct.appendChild (c, &undo);
    }
    // its modulation
    auto rt = routeTree();
    for (int k = rt.getNumChildren(); --k >= 0;)
    {
        const auto prm = rt.getChild (k).getProperty ("param").toString();
        for (auto* b : kSliceParams) if (prm == sid (b, slice)) { rt.removeChild (k, &undo); break; }
    }
    for (auto& r : d.routes)
    {
        juce::ValueTree c ("R");
        c.setProperty ("lfo", r.first, nullptr); c.setProperty ("param", sid (r.second.first.toRawUTF8(), slice), nullptr); c.setProperty ("depth", r.second.second, nullptr);
        rt.appendChild (c, &undo);
    }
    rebuildMod();
}

void ShearProcessor::copySliceTo (int from, int to)
{
    if (from == to) return;
    undo.beginNewTransaction ("Copy slice");
    setSlice (to, getSlice (from), false);
}

void ShearProcessor::swapSlices (int a, int b)
{
    if (a == b) return;
    undo.beginNewTransaction ("Swap slices");
    const auto da = getSlice (a), db = getSlice (b);
    setSlice (a, db, true); setSlice (b, da, true);
}

void ShearProcessor::setSliceCount (int n)
{
    n = juce::jlimit (1, shr::kMaxSlices, n);
    auto* sp = apvts.getParameter ("slices");
    const int old = juce::roundToInt (sp->convertFrom0to1 (sp->getValue()));
    if (n == old) return;
    undo.beginNewTransaction ("Slices");
    auto setP = [this] (const juce::String& id, float x)
    { if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (x)); p->endChangeGesture(); } };
    const int axis = juce::roundToInt (apvts.getRawParameterValue ("axis")->load());
    if (axis == shr::Band)
    {
        const int d = n - old;      // > 0: clean bands come in below; < 0: the lowest bands go
        std::vector<SliceData> was;
        for (int i = 0; i < shr::kMaxSlices; ++i) was.push_back (getSlice (i));
        // the cuts, as the engine sees them (rising)
        std::vector<float> e;
        for (int k = 0; k < old - 1; ++k)
        {
            float f = apvts.getRawParameterValue ("xo" + juce::String (k + 1))->load();
            if (! e.empty()) f = std::max (f, e.back() * 1.15f);
            e.push_back (f);
        }
        if (d > 0)
        {
            for (int k = 0; k < d; ++k) e.insert (e.begin(), e.empty() ? 120.0f : std::max (40.0f, e.front() * 0.5f));
            for (size_t k = 1; k < e.size(); ++k) e[k] = std::max (e[k], e[k - 1] * 1.3f);
        }
        else e.erase (e.begin(), e.begin() + std::min ((int) e.size(), -d));
        for (size_t k = 0; k < e.size(); ++k) setP ("xo" + juce::String ((int) k + 1), juce::jlimit (30.0f, 16000.0f, e[k]));
        for (int j = 0; j < shr::kMaxSlices; ++j)
        {
            const int from = j - d;
            setSlice (j, from >= 0 && from < shr::kMaxSlices && from < old ? was[(size_t) from] : cleanSlice(), true);
        }
        // the filter's slice and the selected slice follow their band
        auto* fs = apvts.getParameter ("fSlice");
        const int f = juce::roundToInt (fs->convertFrom0to1 (fs->getValue()));
        if (f > 0) { const int nf = f + d; setP ("fSlice", nf >= 1 && nf <= n ? (float) nf : 0.0f); }
        const int sel = selectedSlice();
        if (sel > 0) setSelectedSlice (juce::jlimit (1, n, sel + d));
    }
    setP ("slices", (float) n);
}
