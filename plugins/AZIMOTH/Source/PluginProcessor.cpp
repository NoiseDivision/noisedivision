#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginEditor.h"

namespace
{
juce::StringArray materialChoices (const char* first)
{
    juce::StringArray s { first };
    for (int i = 0; i < az::kMaterials; ++i) s.add (az::materials()[i].name);
    return s;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout AzimothProcessor::layout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto fl = [&] (const char* id, const char* name, float lo, float hi, float def, const char* unit, float skewCentre = -1)
    {
        NormalisableRange<float> r (lo, hi);
        if (skewCentre > 0) r.setSkewForCentre (skewCentre);
        const String u (unit);
        auto text = [u, hi] (float v, int)
        {   // readable values: 1.50 kHz, 120 Hz, +3.0 dB, 2.40 s, x1.20
            if (u == "Hz") return v >= 1000 ? String (v / 1000.0f, v >= 10000 ? 1 : 2) + " kHz" : String (roundToInt (v)) + " Hz";
            if (u == "dB") return (v > 0 ? "+" : "") + String (v, 1);
            if (u == "s") return v <= 0 ? String ("AUTO") : String (v, 2);
            if (u == "%" || u == "deg" || u == "ms") return String (roundToInt (v));
            return String (v, hi <= 10 ? 2 : 1);
        };
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes().withLabel (u == "Hz" ? "" : u).withStringFromValueFunction (text)
                                                    .withValueFromStringFunction ([] (const String& t) { const float v = t.getFloatValue(); return t.containsIgnoreCase ("k") ? v * 1000.0f : v; })));
    };
    auto ch = [&] (const char* id, const char* name, const StringArray& items, int def)
    { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };

    // this track
    fl ("az", "Azimuth", -180, 180, 0, "deg");
    fl ("el", "Elevation", -90, 90, 0, "deg");
    fl ("dist", "Distance", 0.5f, 30, 0.5f, "m", 4.0f);
    fl ("send", "Room", -60, 6, 0, "dB");
    fl ("mix", "Mix", 0, 100, 100, "%");
    fl ("out", "Output", -24, 12, 0, "dB");
    ch ("link", "Room link", { "OFF", "ROOM 1", "ROOM 2", "ROOM 3", "ROOM 4", "ROOM 5", "ROOM 6", "ROOM 7", "ROOM 8" }, 1);
    // the room (shared by linked tracks)
    StringArray modes; for (int m = 0; m < az::kModes; ++m) modes.add (az::modeName (m));
    ch ("mode", "Mode", modes, az::Hall);
    StringArray shapes; for (int i = 0; i < az::kShapes; ++i) shapes.add (az::shapeName (i));
    ch ("shape", "Shape", shapes, 0);                         // the floor plan (Shapes.h)
    fl ("size", "Size", 0.5f, 2.0f, 1.0f, "x", 1.0f);
    fl ("decay", "Decay", 0, 12, 0, "s", 2.0f);              // 0 = from the materials
    fl ("predelay", "Pre-delay", 0, 500, 0, "ms", 40.0f);
    fl ("lisX", "Listener left-right", 0, 100, 50, "%");      // where the listener stands: % of the room's width (50: the middle)
    fl ("lisY", "Listener back-front", 0, 100, 42, "%");      //   and of its length from the back (42: the usual spot)
    fl ("lisTurn", "Listener facing", -180, 180, 0, "deg");
    ch ("preSync", "Pre-delay sync", { "MS", "SYNC" }, 0);       // SYNC: the pre-delay is a note value at the song's tempo
    ch ("preNote", "Pre-delay note", az::preNoteNames(), 4);
    ch ("walls", "Walls", materialChoices ("AUTO"), 0);
    ch ("floor", "Floor", materialChoices ("AUTO"), 0);
    ch ("ceiling", "Ceiling", materialChoices ("AUTO"), 0);
    ch ("wallL", "Left wall", materialChoices ("AS WALLS"), 0);
    ch ("wallR", "Right wall", materialChoices ("AS WALLS"), 0);
    ch ("wallB", "Back wall", materialChoices ("AS WALLS"), 0);
    ch ("wallF", "Front wall", materialChoices ("AS WALLS"), 0);
    ch ("era", "Era", { "'78", "'84", "'92" }, 1);
    fl ("twang", "Twang", 0, 100, 35, "%");
    fl ("width", "Width", 0, 150, 100, "%");
    fl ("diffusion", "Diffusion", 0, 100, 50, "%");
    fl ("heat", "Heat", 0, 100, 0, "%");
    fl ("mono", "Mono below", 20, 500, 120, "Hz", 120.0f);
    ch ("tree", "Tree", { "OFF", "ON" }, 0);                       // TREE: the reverb's width shaped like TARE's TREE
    fl ("treeAmt", "Tree amount", 0, 100, 100, "%");
    ch ("tail", "Tail sync", { "FREE", "1/4 BAR", "1/2 BAR", "1 BAR", "2 BARS", "4 BARS" }, 0);
    fl ("duck", "Duck", 0, 100, 0, "%");
    fl ("gate", "Auto gate", -80, 0, -80, "dB");                // the threshold; -80: off
    // the delay (this track's way out)
    ch ("dlyOn", "Delay", { "OFF", "ON" }, 0);
    ch ("dlyMode", "Delay mode", { "NORMAL", "PING-PONG" }, 0);
    ch ("dlySync", "Delay sync", { "MS", "SYNC" }, 1);
    ch ("dlyLink", "Delay link", { "UNLINKED", "LINKED" }, 1);
    fl ("dlyTimeL", "Delay left", 1, 2000, 300, "ms", 300.0f);
    fl ("dlyTimeR", "Delay right", 1, 2000, 300, "ms", 300.0f);
    ch ("dlyNoteL", "Delay left note", az::delayNoteNames(), 10);
    ch ("dlyNoteR", "Delay right note", az::delayNoteNames(), 10);
    fl ("dlyFb", "Delay feedback", 0, 100, 35, "%");
    fl ("dlyFreq", "Delay filter", 100, 12000, 2000, "Hz", 1500.0f);
    fl ("dlyQ", "Delay Q", 0.1f, 3.0f, 0.5f, "x", 0.7f);
    fl ("dlyDrive", "Delay drive", 0, 100, 0, "%");
    fl ("dlyMix", "Delay mix", 0, 100, 25, "%");
    fl ("dlyDuck", "Delay duck", 0, 100, 0, "%");               // the echoes dip under the track (DUCK KEY: this track or the sidechain)
    fl ("dlyDuckRel", "Delay duck release", 30, 2000, 300, "ms", 300.0f);
    fl ("gateRel", "Gate close", 20, 2000, 250, "ms", 250.0f);
    // KEEP LEVEL: the track stays as loud wherever it's placed (the far-away sound comes from the room, not from it getting quieter)
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "keepLevel", 1 }, "Keep level", true));
    // PLACE: this track placed in the room (the stage). CLASSIC: a traditional reverb (the dry track as it is, a true-stereo
    // reverb from its left and right): on a send, a bus, or any track
    ch ("place", "Mode of use", { "PLACE", "CLASSIC" }, 0);
    // how PLACE is heard in stereo: HEADPHONES (ear cues: delays and head shadow per ear), SPEAKERS (panned, nothing coloured)
    // or MICS (a stereo microphone setup in the room: XY, ORTF, NOS, AB, BLUMLEIN, DECCA TREE)
    ch ("render", "Listen on", { "HEADPHONES", "SPEAKERS", "MICS" }, 0);
    // MICS: a stereo microphone setup where the listener stands (shared with the room, like the listener)
    ch ("micSetup", "Mic setup", az::micSetupNames(), az::MicORTF);
    fl ("micSpace", "Mic spacing", 0.2f, 4.0f, 2.0f, "m", 1.2f);       // AB and DECCA TREE: left to right
    fl ("micHeight", "Mic height", 0.5f, 6.0f, 2.0f, "m", 2.0f);
    ch ("micType", "Mic type", az::micTypeNames(), az::MicIdeal);   // IDEAL, or an estimate of a classic model (see the manual)
    // the mic positions' faders (-60: off, not worked out): MAIN (the setup), OUTRIGGERS, AMBIENT, CLOSE (each track's spot mic)
    fl ("micMain", "Mic main", -60, 6, 0, "dB", -12.0f);
    fl ("micOut", "Mic outriggers", -60, 6, -60, "dB", -12.0f);
    fl ("micAmb", "Mic ambient", -60, 6, -60, "dB", -12.0f);
    fl ("micClose", "Mic close", -60, 6, -60, "dB", -12.0f);
    // FREEZE: the tail holds as it is; MODULATION: the tail moves (shared with the room); DUCK KEY: what DUCK listens to
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "freeze", 1 }, "Freeze", false));
    fl ("mod", "Modulation", 0, 100, 0, "%");
    fl ("rlevel", "Reverb level", -24, 12, 0, "dB");            // the room's own level (presets set it); the direct and dry sound don't move
    ch ("duckKey", "Duck key", { "THIS TRACK", "SIDECHAIN" }, 0);
    // ROOM USE (this track): ROOM (reflections + tail), EARLY (the reflections only: near / far without a wash), DRY (placement only)
    ch ("roomUse", "Room use", { "ROOM", "EARLY", "DRY", "TAIL" }, 0);
    ch ("eco", "CPU", { "FULL", "ECO" }, 0);                    // ECO: fewer reflections (2nd order), for big sessions
    // DECAY EQ: a pool of bands (x the room's own decay around their frequency); three on to start with
    const StringArray types { "LOW SHELF", "BELL", "HIGH SHELF" };
    const float dF[] = { 150, 1500, 6000, 400, 3000, 10000 }; const int dT[] = { 0, 1, 2, 1, 1, 1 };
    for (int i = 1; i <= az::kDecayPool; ++i)
    {
        const String n (i), id = "d" + n;
        p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id + "on", 1 }, "Decay band " + n + " on", i <= 3));
        ch ((id + "type").toRawUTF8(), ("Decay band " + n + " type").toRawUTF8(), types, dT[i - 1]);
        fl ((id + "f").toRawUTF8(), ("Decay band " + n + " freq").toRawUTF8(), 20, 18000, dF[i - 1], "Hz", 1000.0f);
        fl ((id + "m").toRawUTF8(), ("Decay band " + n).toRawUTF8(), 25, 400, 100, "%", 100.0f);
        fl ((id + "q").toRawUTF8(), ("Decay band " + n + " Q").toRawUTF8(), 0.3f, 6, 0.7f, "", 1.0f);
    }
    // REVERB EQ: low cut, a pool of bands (three on to start with), high cut
    fl ("lowcut", "Low cut", 20, 1000, 120, "Hz", 120.0f);
    const float pF[] = { 250, 2000, 7000, 120, 600, 1200, 4000, 10000 }; const int pT[] = { 0, 1, 2, 1, 1, 1, 1, 1 };
    for (int i = 1; i <= az::kPostPool; ++i)
    {
        const String n (i), id = "p" + n;
        p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id + "on", 1 }, "EQ band " + n + " on", i <= 3));
        ch ((id + "type").toRawUTF8(), ("EQ band " + n + " type").toRawUTF8(), types, pT[i - 1]);
        fl ((id + "f").toRawUTF8(), ("EQ band " + n + " freq").toRawUTF8(), 20, 18000, pF[i - 1], "Hz", 1000.0f);
        fl ((id + "g").toRawUTF8(), ("EQ band " + n).toRawUTF8(), -18, 18, 0, "dB");
        fl ((id + "q").toRawUTF8(), ("EQ band " + n + " Q").toRawUTF8(), 0.3f, 6, 0.8f, "", 1.0f);
    }
    fl ("hicut", "High cut", 1000, 20000, 20000, "Hz", 6000.0f);
    fl ("bright", "Brightness", -100, 100, 0, "%");
    return { p.begin(), p.end() };
}

AzimothProcessor::AzimothProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undo, "AZIMOTH", layout())
{
    uid = (std::uint64_t) juce::Random::getSystemRandom().nextInt64() | 1u;
    mySlot = az::Board::get().claim (uid);
    startTimerHz (30);
}

AzimothProcessor::~AzimothProcessor()
{
    stopTimer();
    az::Board::get().release (mySlot);
}

// the outputs AZIMOTH renders to: stereo and the surround / immersive beds up to 9.1.6
static const std::vector<juce::AudioChannelSet>& outLayouts()
{
    using S = juce::AudioChannelSet;
    static const std::vector<S> v { S::stereo(), S::create5point0(), S::create5point1(), S::create7point0(), S::create7point1(),
                                    S::create5point0point2(), S::create5point1point2(), S::create5point0point4(), S::create5point1point4(),
                                    S::create7point0point2(), S::create7point1point2(), S::create7point0point4(), S::create7point1point4(),
                                    S::create7point0point6(), S::create7point1point6(), S::create9point0point4(), S::create9point1point4(),
                                    S::create9point0point6(), S::create9point1point6() };
    return v;
}

bool AzimothProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet(), in = l.getMainInputChannelSet();
    if (std::find (outLayouts().begin(), outLayouts().end(), out) == outLayouts().end()) return false;
    if (! (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono() || in == out)) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        if (! (sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo())) return false;
    }
    return true;
}

// each output channel's speaker: where it points (degrees: azimuth, 0 ahead, + right; elevation), LFE left out
az::RenderCfg AzimothProcessor::renderFor (const juce::AudioChannelSet& layout, bool binaural, bool classic)
{
    using T = juce::AudioChannelSet::ChannelType;
    az::RenderCfg c; c.nOut = juce::jlimit (1, az::kMaxCh, layout.size()); c.binaural = binaural; c.classic = classic;
    const auto types = layout.getChannelTypes();
    for (int i = 0; i < c.nOut; ++i)
    {
        float a = 0, e = 0; bool lfe = false;
        switch (types[i])
        {
            case T::left: a = -30; break;               case T::right: a = 30; break;              case T::centre: a = 0; break;
            case T::LFE: case T::LFE2: lfe = true; break;
            case T::leftSurround: a = -110; break;      case T::rightSurround: a = 110; break;
            case T::leftSurroundSide: a = -90; break;   case T::rightSurroundSide: a = 90; break;
            case T::leftSurroundRear: a = -150; break;  case T::rightSurroundRear: a = 150; break;
            case T::centreSurround: a = 180; break;     case T::leftCentre: a = -15; break;        case T::rightCentre: a = 15; break;
            case T::wideLeft: a = -60; break;           case T::wideRight: a = 60; break;
            case T::topFrontLeft: a = -45; e = 45; break;  case T::topFrontRight: a = 45; e = 45; break;  case T::topFrontCentre: a = 0; e = 45; break;
            case T::topRearLeft: a = -135; e = 45; break;  case T::topRearRight: a = 135; e = 45; break;  case T::topRearCentre: a = 180; e = 45; break;
            case T::topSideLeft: a = -90; e = 45; break;   case T::topSideRight: a = 90; e = 45; break;   case T::topMiddle: a = 0; e = 90; break;
            default: break;
        }
        c.az[(size_t) i] = a; c.el[(size_t) i] = e; c.lfe[(size_t) i] = lfe;
    }
    if (c.nOut == 1) c.lfe[0] = false;
    return c;
}

void AzimothProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostBypass.prepare (sampleRate, juce::jmax (1, getMainBusNumInputChannels()), 2.1);
    fs = sampleRate;
    const int n = juce::jmax (1, samplesPerBlock);
    for (auto* v : { &mono, &lcB, &key }) v->assign ((size_t) n, 0.0f);
    for (auto* arr : { &dirB, &roomB, &dryB }) for (auto& v : *arr) v.assign ((size_t) n, 0.0f);
    const auto layout = getBus (false, 0)->getCurrentLayout();
    auto rc = renderFor (layout, param ("render") < 0.5f, isClassic()); rc.eco = param ("eco") > 0.5f;
    if (param ("render") > 1.5f && rc.nOut == 2 && ! rc.classic) { rc.mic = (int) param ("micSetup"); rc.micSpace = std::round (param ("micSpace") * 20.0f) / 20.0f; rc.micHeight = std::round (param ("micHeight") * 10.0f) / 10.0f; rc.micType = (int) param ("micType"); rc.micOut = param ("micOut") > -59.9f; rc.micAmb = param ("micAmb") > -59.9f; }
    delay.prepare (sampleRate);
    {   // REVERSE's delay bank: the dry and direct channels (remade here if the layout or rate changed; playback is stopped)
        const int want = juce::jmin (getTotalNumInputChannels(), az::kMaxCh) + rc.nOut;
        if (bank != nullptr && (want != bankCh || (int) bank->ch.size() != want || bank->cap != (int) sampleRate * 2 + 1024)) { bankLive = nullptr; bank.reset(); }
        bankCh = want;
        if (latN.load() > 0) ensureBank();
    }
    outL = 0; outR = juce::jmin (1, rc.nOut - 1);
    {   // the front left / right of the layout (the dry track goes there when it comes in stereo)
        const auto types = layout.getChannelTypes();
        for (int i = 0; i < types.size(); ++i) { if (types[i] == juce::AudioChannelSet::left) outL = i; if (types[i] == juce::AudioChannelSet::right) outR = i; }
    }
    engine.setPosition ({ param ("az"), param ("el"), param ("dist") });
    engine.setRoom (roomFromParams());
    pushEqs();
    engine.prepare (sampleRate, n, rc);
    // KEEP LEVEL starts where it belongs (no fade-in from wherever it was before)
    levelComp = ! isClassic() && param ("roomUse") < 1.5f && param ("keepLevel") > 0.5f ? juce::jlimit (0.25, 32.0, 1.0 / juce::jmax (1e-3, engine.directGain())) : 1.0;
}

az::DecayEq AzimothProcessor::decayEqFromParams() const
{
    az::DecayEq d;
    for (int i = 0; i < az::kDecayPool; ++i)
    {
        const juce::String id = "d" + juce::String (i + 1);
        d.b[(size_t) i] = { param (id + "on") > 0.5f, (int) param (id + "type"), param (id + "f"), param (id + "m") / 100.0f, param (id + "q") };
    }
    d.bright = param ("bright") / 100.0f;
    return d;
}

void AzimothProcessor::ensureBank()
{   // message thread (or prepare): two seconds for every dry and direct channel; made once, kept
    if (bank != nullptr || bankCh <= 0) return;
    bank = std::make_unique<DelayBank> (bankCh, (int) (getSampleRate() > 0 ? getSampleRate() : 48000.0) * 2 + 1024);
    bankLive = bank.get();
}

void AzimothProcessor::loadIrFile (const juce::String& path)
{
    juce::AudioBuffer<float> b; double rate = 48000; irMissingFlag = false;
    const juce::File f (path);
    if (path.isNotEmpty())
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> r { f.existsAsFile() ? fm.createReaderFor (f) : nullptr })
        {
            const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 30));   // (at most 30 s)
            b.setSize ((int) juce::jlimit (1u, 2u, r->numChannels), n); r->read (&b, 0, n, 0, true, b.getNumChannels() > 1);
            rate = r->sampleRate;
        }
        else irMissingFlag = true;
    }
    engine.setImportedIR (b, rate);
}

void AzimothProcessor::pushEqs()
{
    az::DecayEq d = decayEqFromParams(); az::PostEq q;
    for (int i = 0; i < az::kPostPool; ++i)
    {
        const juce::String id = "p" + juce::String (i + 1);
        q.b[(size_t) i] = { param (id + "on") > 0.5f, (int) param (id + "type"), param (id + "f"), param (id + "g"), param (id + "q") };
    }
    q.bright = param ("bright") / 100.0f;
    q.lowCut = param ("lowcut"); q.highCut = param ("hicut");
    engine.setDecayEq (d);
    engine.setPostEq (q);
}

az::RoomSettings AzimothProcessor::roomFromParams() const
{
    az::RoomSettings r;
    r.mode = (int) param ("mode");
    r.shape = juce::jlimit (0, az::kShapes - 1, (int) param ("shape"));
    if (r.shape == az::Custom) r.custom = customOutline();
    // rounded to steps far below hearing: a value handed back a hair off by the host doesn't rebuild the room
    const auto q = [] (double v, double step) { return std::round (v / step) * step; };
    r.size = q (param ("size"), 1e-4);
    r.decay = q (param ("decay"), 1e-3);
    r.predelayMs = q (param ("predelay"), 0.01);
    r.lisX = q (param ("lisX") / 100.0, 1e-4); r.lisY = q (param ("lisY") / 100.0, 1e-4); r.lisTurn = q (param ("lisTurn"), 0.01);
    if (param ("preSync") > 0.5f)   // a note at the host's tempo (rounded to 0.1 ms, so a drifting tempo doesn't rebuild the room), at most 500 ms
        r.predelayMs = juce::jmin (500.0, std::round (az::preNoteBeats ((int) param ("preNote")) * 60000.0 / juce::jlimit (30.0, 300.0, (double) hostBpm.load()) * 10.0) / 10.0);
    r.walls = (int) param ("walls") - 1; r.floor = (int) param ("floor") - 1; r.ceiling = (int) param ("ceiling") - 1;
    r.wall = { (int) param ("wallL") - 1, (int) param ("wallR") - 1, (int) param ("wallB") - 1, (int) param ("wallF") - 1 };
    static const int eras[] = { 78, 84, 92 }; r.era = eras[juce::jlimit (0, 2, (int) param ("era"))];
    r.twang = q (param ("twang") / 100.0, 1e-4);
    r.width = q (param ("width") / 100.0, 1e-4);
    r.diffusion = q (param ("diffusion") / 100.0, 1e-4);
    {   // TAIL in bars: the decay follows the song's tempo (rounded, so a drifting tempo doesn't rebuild the room)
        static const double bars[] = { 0, 0.25, 0.5, 1, 2, 4 };
        const int t = juce::jlimit (0, 5, (int) param ("tail"));
        if (t > 0) r.decay = std::round (bars[t] * hostBeatsPerBar.load() * 60.0 / juce::jlimit (30.0, 300.0, (double) hostBpm.load()) * 100.0) / 100.0;
    }
    return r;
}

void AzimothProcessor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void AzimothProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    ::nd::cleanInput (buffer);
    hostBypass.bypass (buffer, getMainBusNumInputChannels(), getTotalNumOutputChannels(), getLatencySamples());
}

void AzimothProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    if (! mono.empty())
    {
        const int lim = (int) mono.size();
        if (buffer.getNumSamples() > lim)   // a block larger than the host announced: in pieces, so the room keeps sounding
        {
            for (int pos = 0; pos < buffer.getNumSamples(); pos += lim)
            {
                const int len = juce::jmin (lim, buffer.getNumSamples() - pos);
                juce::AudioBuffer<float> part (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), pos, len);
                juce::MidiBuffer m; processBlock (part, m);
            }
            return;
        }
    }
    ::nd::cleanInput (buffer);                                        // a NaN or infinity from upstream must not get stuck in here
    hostBypass.push (buffer, getMainBusNumInputChannels());
    const int n = buffer.getNumSamples();
    struct CpuClock
    {   // the time this block took, against its length: the CPU readout
        AzimothProcessor& p; int n; juce::int64 t0 = juce::Time::getHighResolutionTicks();
        ~CpuClock()
        {
            if (n <= 0 || p.fs <= 0) return;
            const double pct = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / (n / p.fs) * 100.0;
            const float o = p.cpuLoad.load(); p.cpuLoad.store ((float) (o + (pct - o) * 0.05));
        }
    } cpuClock { *this, n };
    auto inBus = getBusBuffer (buffer, true, 0);
    auto outBus = getBusBuffer (buffer, false, 0);
    const int inCh = inBus.getNumChannels(), outCh = outBus.getNumChannels(), nOut = engine.renderCfg().nOut;
    if (n > (int) mono.size() || outCh != nOut || inCh < 1) return;   // (a host breaking its promises: leave the block as it is)
    const bool classic = isClassic();
    // the dry track, kept (the output overwrites the same buffer)
    for (int c = 0; c < juce::jmin (inCh, az::kMaxCh); ++c) std::copy (inBus.getReadPointer (c), inBus.getReadPointer (c) + n, dryB[(size_t) c].data());
    const bool test = testOn.load() && ! classic;
    if (test)
    {   // TEST IT: the moth in place of the track (looped, at this rate)
        const auto& m = mothSound(); const int len = m.getNumSamples();
        if (len > 1)
        {
            const double step = 48000.0 / fs; const float* src = m.getReadPointer (0);
            for (int s = 0; s < n; ++s)
            {
                const int i = (int) testPos; const double f = testPos - i;
                const float v = (float) (src[i % len] + (src[(i + 1) % len] - src[i % len]) * f);
                for (int c = 0; c < juce::jmin (inCh, az::kMaxCh); ++c) dryB[(size_t) c][(size_t) s] = v;
                testPos += step; if (testPos >= len) testPos -= len;
            }
        }
    }
    const float* inL = dryB[0].data();
    const float* inR = inCh > 1 ? dryB[1].data() : inL;
    double sum = 0;
    for (int s = 0; s < n; ++s)
    {
        const float x = 0.5f * (inL[s] + inR[s]);
        mono[(size_t) s] = x; sum += (double) x * x;
    }
    meter = (float) (10.0 * std::log10 (sum / juce::jmax (1, n) + 1e-12));
    // DUCK's key: this track, or the sidechain (when the host feeds it)
    const float* keyP = mono.data();
    if (param ("duckKey") > 0.5f && hasSidechain())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0)
        {
            const float g = 1.0f / (float) sc.getNumChannels();
            for (int s = 0; s < n; ++s) { float v = 0; for (int c = 0; c < sc.getNumChannels(); ++c) v += sc.getReadPointer (c)[s]; key[(size_t) s] = v * g; }
            keyP = key.data();
        }
    }
    engine.setPosition ({ param ("az"), param ("el"), param ("dist") });
    pushEqs();                                   // (a compare when nothing changed; EQ automation follows block by block)
    engine.setOutput (param ("heat") / 100.0f, param ("mono"), param ("duck") / 100.0f);
    engine.setTree (param ("tree") > 0.5f, param ("treeAmt") / 100.0f);
    engine.setGate (param ("gate"), param ("gateRel"));
    {   // the mic positions' faders (live: no rebuild)
        auto g = [this] (const char* id) { const float d = param (id); return d <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (d); };
        engine.setMicMix (g ("micMain"), g ("micOut"), g ("micAmb"), g ("micClose"));
    }
    engine.setTail (param ("freeze") > 0.5f, param ("mod") / 100.0f);
    const int use = test ? 2 : juce::jlimit (0, 3, (int) param ("roomUse"));    // (TEST IT: the placement only, no room)
    engine.setUse (use);
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) hostBpm = (float) *bpm;
            if (auto sig = pos->getTimeSignature()) hostBeatsPerBar = (float) sig->numerator * 4.0f / (float) juce::jmax (1, sig->denominator);
        }
    float* dp[az::kMaxCh]; float* rp[az::kMaxCh];
    for (int c = 0; c < nOut; ++c) { dp[c] = dirB[(size_t) c].data(); rp[c] = roomB[(size_t) c].data(); }
    engine.process (classic ? inL : mono.data(), classic ? inR : mono.data(), keyP, dp, rp, n);
    if (const int L = latN.load(); L > 0)
        if (auto* b = bankLive.load())
        {
            float* ch[2 * az::kMaxCh]; int k = 0;
            for (int c = 0; c < juce::jmin (inCh, az::kMaxCh); ++c) ch[k++] = dryB[(size_t) c].data();
            for (int c = 0; c < nOut; ++c) ch[k++] = dirB[(size_t) c].data();
            b->run (ch, k, n, L);
        }
    const float send = juce::Decibels::decibelsToGain (param ("send"), -60.0f) * juce::Decibels::decibelsToGain (param ("rlevel")), mix = test ? 1.0f : param ("mix") / 100.0f, out = juce::Decibels::decibelsToGain (param ("out"));
    // KEEP LEVEL (PLACE): undo the distance's drop in level (the direct sound back at unity), on the whole placed sound
    // (DRY: no room to carry the distance, so the level does: KEEP LEVEL stands aside)
    const double compTarget = ! classic && use < 2 && param ("keepLevel") > 0.5f ? juce::jlimit (0.25, 32.0, 1.0 / juce::jmax (1e-3, engine.directGain())) : 1.0;
    const double compK = 1.0 - std::exp (-1.0 / (0.03 * fs));
    const float wetK = classic ? send * kClassicGain : send;
    const bool classicDry = classic && use == 2;   // CLASSIC + DRY: no reverb at all, so the track passes as it is (whatever MIX says)
    for (int s = 0; s < n; ++s)
    {
        const float rL = roomB[(size_t) outL][(size_t) s], rR = roomB[(size_t) outR][(size_t) s];
        inScope.push (mono[(size_t) s]);
        roomScope.push (0.5f * send * (rL + rR));
        roomL.push (send * rL); roomR.push (send * rR);
        history.add (std::abs (mono[(size_t) s]), 0.5f * send * (std::abs (rL) + std::abs (rR)), engine.duckDb(), (int) (fs * 0.01));
        levelComp += (compTarget - levelComp) * compK;
        lcB[(size_t) s] = (float) levelComp;
    }
    for (int c = 0; c < nOut; ++c)
    {
        // the dry track on this channel: as it came (same layout in and out), or its left / right on the front pair
        const float* dry = inCh == outCh ? dryB[(size_t) c].data() : c == outL ? inL : c == outR ? inR : nullptr;
        auto* o = outBus.getWritePointer (c);
        const auto* d = dirB[(size_t) c].data(); const auto* r = roomB[(size_t) c].data();
        for (int s = 0; s < n; ++s)
        {
            const float wet = classic ? wetK * r[s] : lcB[(size_t) s] * (d[s] + send * r[s]);
            o[s] = out * (classicDry ? (dry != nullptr ? dry[s] : 0.0f) : mix * wet + (dry != nullptr ? (1 - mix) * dry[s] : 0.0f));
        }
    }
    {   // the delay, last: on the front left / right
        az::DelaySettings d;
        d.on = param ("dlyOn") > 0.5f && ! test; d.mode = (int) param ("dlyMode");
        const bool sync = param ("dlySync") > 0.5f, link = param ("dlyLink") > 0.5f;
        const double beat = 60.0 / juce::jlimit (30.0, 300.0, (double) hostBpm.load());
        d.tL = sync ? az::delayNoteBeats ((int) param ("dlyNoteL")) * beat : param ("dlyTimeL") * 0.001;
        d.tR = link ? d.tL : sync ? az::delayNoteBeats ((int) param ("dlyNoteR")) * beat : param ("dlyTimeR") * 0.001;
        d.tL = std::min (2.0, d.tL); d.tR = std::min (2.0, d.tR);
        d.fb = param ("dlyFb") / 100.0; d.freq = param ("dlyFreq"); d.q = param ("dlyQ"); d.drive = param ("dlyDrive") / 100.0; d.mix = param ("dlyMix") / 100.0;
        d.duck = param ("dlyDuck") / 100.0; d.duckRel = param ("dlyDuckRel") * 0.001;
        if (outCh >= 2) delay.process (outBus.getWritePointer (outL), outBus.getWritePointer (outR), n, d, keyP);
        else if (outCh == 1) { auto* m = outBus.getWritePointer (0); std::vector<float>& t = lcB; std::copy (m, m + n, t.begin()); delay.process (m, t.data(), n, d, keyP); }
    }
}

const juce::AudioBuffer<float>& AzimothProcessor::mothSound()
{
    static const juce::AudioBuffer<float> b = []
    {
        juce::AudioBuffer<float> out;
        juce::FlacAudioFormat flac;
        if (std::unique_ptr<juce::AudioFormatReader> r { flac.createReaderFor (new juce::MemoryInputStream (BinaryData::moth_test_flac, BinaryData::moth_test_flacSize, false), true) })
        { out.setSize (1, (int) r->lengthInSamples); r->read (&out, 0, (int) r->lengthInSamples, 0, true, false); }
        return out;
    }();
    return b;
}

bool AzimothProcessor::loadDelayPreset (const juce::String& name)
{
    for (auto& d : az::delayPresets())
        if (az::delayPresetName (d) == name)
        {
            az::setP (apvts, "dlyOn", 1); az::setP (apvts, "dlyMode", (float) d.mode); az::setP (apvts, "dlySync", d.sync ? 1.0f : 0.0f);
            az::setP (apvts, "dlyLink", d.noteL == d.noteR && d.msL == d.msR ? 1.0f : 0.0f);
            az::setP (apvts, "dlyNoteL", (float) d.noteL); az::setP (apvts, "dlyNoteR", (float) d.noteR);
            if (! d.sync) { az::setP (apvts, "dlyTimeL", d.msL); az::setP (apvts, "dlyTimeR", d.msR); }
            az::setP (apvts, "dlyFb", d.fb); az::setP (apvts, "dlyFreq", d.freq); az::setP (apvts, "dlyQ", d.q);
            az::setP (apvts, "dlyDrive", d.drive); az::setP (apvts, "dlyMix", d.mix); az::setP (apvts, "dlyDuck", d.duck);
            apvts.state.setProperty ("dlyPreset", name, nullptr);
            return true;
        }
    return false;
}

void AzimothProcessor::tickLink()
{
    engine.setRoom (roomFromParams());
    {
        const bool mics = param ("render") > 1.5f && outChannels() == 2 && ! isClassic();
        engine.setRender (param ("render") < 0.5f, isClassic(), param ("eco") > 0.5f, mics ? (int) param ("micSetup") : -1,
                          std::round (param ("micSpace") * 20.0f) / 20.0f, std::round (param ("micHeight") * 10.0f) / 10.0f, (int) param ("micType"), param ("micOut") > -59.9f, param ("micAmb") > -59.9f);   // (steps: a drag rebuilds a few times, not every pixel)
    }
    engine.collect();
    {   // the convolution (IR / SWELL / REVERSE) and REVERSE's latency
        const auto rs = roomFromParams();
        if (rs.mode == az::IRM && irPath() != loadedIr) { loadedIr = irPath(); loadIrFile (loadedIr); }
        engine.updateConv (rs, { param ("az"), param ("el"), param ("dist") }, decayEqFromParams());
        const int L = engine.reverseLatency (rs);
        if (L != latNow) { if (L > 0) ensureBank(); latN = L; latNow = L; setLatencySamples (L); }
    }
    auto& B = az::Board::get();
    if (mySlot < 0) mySlot = B.claim (uid);
    if (mySlot < 0) return;
    auto& me = B.slots[(size_t) mySlot];
    const int room = (int) param ("link");

    // moves asked for by another copy (a drag on its stage)
    if (me.reqAz.load() > -900) { setParam ("az", me.reqAz.exchange (-999)); }
    if (me.reqEl.load() > -900) { setParam ("el", me.reqEl.exchange (-999)); }
    if (me.reqDist.load() > -900) { setParam ("dist", me.reqDist.exchange (-999)); }
    if (me.reqSend.load() > -900) { setParam ("send", me.reqSend.exchange (-999)); }

    // what this copy publishes
    me.room = room; me.stamp = az::nowMs(); me.colour = trackColour.getARGB(); me.classic = isClassic() ? 1 : 0;
    B.setName (mySlot, trackName.toRawUTF8());
    me.az = param ("az"); me.el = param ("el"); me.dist = param ("dist"); me.send = param ("send"); me.levelDb = meter.load();

    // the shared room. Compared with a little give: a host may hand a value back a hair off (FL Studio does), and that must
    // not count as a change, or every linked copy republishes and readopts the room for ever (and the host drowns in updates)
    std::array<float, az::kShared> cur {};
    for (int k = 0; k < az::kShared; ++k) cur[(size_t) k] = param (az::sharedIds()[k]);
    auto differs = [this] (int k, float a, float b)
    {
        if (a == b) return false;
        auto* p = sharedParam (k);
        return p == nullptr || std::abs (p->convertTo0to1 (a) - p->convertTo0to1 (b)) > 2e-5f;
    };
    auto changedHere = [&]
    {
        for (int k = 0; k < az::kShared; ++k) if (differs (k, cur[(size_t) k], lastLocal[(size_t) k])) return true;
        return false;
    };
    const auto shapeText = apvts.state.getProperty ("customShape", "").toString();
    auto publish = [&] (az::Board::RoomRec& rec)
    {
        for (int k = 0; k < az::kShared; ++k) rec.v[(size_t) k] = cur[(size_t) k];
        {   // the drawn room goes with it
            const auto o = az::outlineFrom (shapeText.toStdString());
            const int n = o.valid() ? (int) o.pts.size() : 0;
            for (int i = 0; i < n; ++i) { rec.pts[(size_t) (4 * i)] = (float) o.pts[(size_t) i].x; rec.pts[(size_t) (4 * i + 1)] = (float) o.pts[(size_t) i].y; rec.pts[(size_t) (4 * i + 2)] = (float) o.mats[(size_t) i]; rec.pts[(size_t) (4 * i + 3)] = o.bend (i); }
            rec.box[0] = (float) o.sw; rec.box[1] = (float) o.sl; rec.box[2] = (float) o.sh;
            rec.nPts = n;
        }
        rec.setIr (irPath()); lastIrText = irPath();
        rec.writer = uid;
        seenVersion = rec.version.fetch_add (1) + 1;
        lastLocal = cur; lastShapeText = shapeText;
    };
    auto adopt = [&] (az::Board::RoomRec& rec)
    {
        for (int k = 0; k < az::kShared; ++k)                        // (only what differs: each one is a message to the host)
            if (const float v = rec.v[(size_t) k].load(); differs (k, param (az::sharedIds()[k]), v)) setParam (az::sharedIds()[k], v);
        if (const int n = rec.nPts.load(); n >= 3)
        {
            az::Outline o;
            for (int i = 0; i < n; ++i) { o.pts.push_back ({ (double) rec.pts[(size_t) (4 * i)].load(), (double) rec.pts[(size_t) (4 * i + 1)].load() }); o.mats.push_back ((int) std::lround (rec.pts[(size_t) (4 * i + 2)].load())); o.bends.push_back (rec.pts[(size_t) (4 * i + 3)].load()); }
            o.sw = rec.box[0].load(); o.sl = rec.box[1].load(); o.sh = rec.box[2].load();
            setCustomOutline (o, false);
        }
        { const auto p = rec.getIr(); if (p != irPath()) setIrPath (p); lastIrText = p; }
        seenVersion = rec.version.load();
        for (int k = 0; k < az::kShared; ++k) lastLocal[(size_t) k] = param (az::sharedIds()[k]);
        lastShapeText = apvts.state.getProperty ("customShape", "").toString();
    };
    if (room >= 1 && room <= az::kRooms)
    {
        auto& rec = B.rooms[(size_t) room];
        if (room != lastRoom)
        {   // joining a room: one that's already in use keeps its settings; an empty one takes this copy's
            if (B.others (room, mySlot) > 0 && rec.version.load() > 0) adopt (rec); else publish (rec);
        }
        else if (changedHere() || shapeText != lastShapeText || irPath() != lastIrText) publish (rec);   // changed here (by hand or automation): the room follows
        else if (rec.version.load() != seenVersion) adopt (rec);  // changed on another linked track: follow it
    }
    lastRoom = room;
}

void AzimothProcessor::switchAB (int to)
{
    if (to == abCur) return;
    ab[(size_t) abCur] = apvts.copyState();
    if (ab[(size_t) to].isValid()) apvts.replaceState (ab[(size_t) to].createCopy());
    abCur = to;
}

juce::StringArray AzimothProcessor::presetNames() const
{
    juce::StringArray n;
    for (auto& f : az::factoryPresets()) n.add (az::nameOf (f));
    juce::StringArray u;
    for (auto& f : az::userPresetDir().findChildFiles (juce::File::findFiles, false, "*.azpreset")) u.add (f.getFileNameWithoutExtension());
    u.sortNatural(); n.addArray (u);
    return n;
}

bool AzimothProcessor::loadPreset (const juce::String& name)
{
    for (auto& f : az::factoryPresets()) if (name == az::nameOf (f)) { az::applyPreset (apvts, f); return true; }
    if (auto xml = juce::XmlDocument::parse (az::userPresetDir().getChildFile (name + ".azpreset")))
    {
        if (xml->hasAttribute ("customShape")) setCustomOutline (az::outlineFrom (xml->getStringAttribute ("customShape").toStdString()));
        if (xml->hasAttribute ("irPath")) setIrPath (xml->getStringAttribute ("irPath"));
        az::setP (apvts, "tree", 0); az::setP (apvts, "treeAmt", 100);      // (a preset from before TREE: without it)
        for (auto* e : xml->getChildWithTagNameIterator ("P")) az::setP (apvts, e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("v"));
        apvts.state.setProperty ("presetName", name, nullptr);
        return true;
    }
    return false;
}

float AzimothProcessor::userPresetDecay (const juce::String& name) const
{
    if (auto xml = juce::XmlDocument::parse (az::userPresetDir().getChildFile (name + ".azpreset"))) return (float) xml->getDoubleAttribute ("rt", 0.0);
    return 0;
}

bool AzimothProcessor::saveUserPreset (const juce::String& raw)
{
    const auto name = juce::File::createLegalFileName (raw.trim());
    if (name.isEmpty()) return false;
    for (auto& f : az::factoryPresets()) if (name == az::nameOf (f)) return false;       // (a factory name stays the factory's)
    juce::XmlElement x ("AZIMOTHPRESET");
    for (int k = 0; k < az::kShared; ++k)
    {
        if (juce::String (az::sharedIds()[k]).startsWith ("lis") || juce::String (az::sharedIds()[k]) == "eco") continue;      // (a preset is the room, not where you stand in it, nor the session's CPU setting)
        auto* e = x.createNewChildElement ("P");
        e->setAttribute ("id", az::sharedIds()[k]); e->setAttribute ("v", param (az::sharedIds()[k]));
    }
    if ((int) param ("shape") == az::Custom) x.setAttribute ("customShape", apvts.state.getProperty ("customShape", "").toString());
    x.setAttribute ("rt", roomDecay());
    if ((int) param ("mode") == az::IRM) x.setAttribute ("irPath", irPath());                                                   // (its size tag in the browser)
    if (! x.writeTo (az::userPresetDir().getChildFile (name + ".azpreset"))) return false;
    apvts.state.setProperty ("presetName", name, nullptr);
    return true;
}

void AzimothProcessor::updateTrackProperties (const TrackProperties& t)
{
    if (t.name.isNotEmpty()) trackName = t.name.toUpperCase();
    if (t.colour != juce::Colour()) trackColour = t.colour;
}

void AzimothProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void AzimothProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
    lastRoom = -1;   // rejoin: a room already in use keeps its settings
}

juce::AudioProcessorEditor* AzimothProcessor::createEditor() { return new AzimothEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AzimothProcessor(); }
