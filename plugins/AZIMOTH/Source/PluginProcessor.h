#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "HostSafety.h"
#include "Engine.h"
#include "Link.h"
#include "Presets.h"
#include "Delay.h"

// the last 8192 samples of a signal, for the analyser (the audio thread writes, the display reads; a torn read only blurs a frame)
struct Scope
{
    static constexpr int N = 8192;
    std::array<float, N> buf {}; std::atomic<int> w { 0 };
    void push (float x) { const int i = w.load (std::memory_order_relaxed); buf[(size_t) i] = x; w.store ((i + 1) & (N - 1), std::memory_order_release); }
    void latest (float* dst, int n) const { const int e = w.load (std::memory_order_acquire); for (int i = 0; i < n; ++i) dst[i] = buf[(size_t) ((e - n + i) & (N - 1))]; }
};

// the last 4 s of this track, every 10 ms: the dry level, the reverb's level and how far it's ducked (for the tail-over-dry strip)
struct History
{
    static constexpr int N = 400;
    std::array<float, N> dry {}, wet {}, gr {};
    std::atomic<int> w { 0 };
    float pd = 0, pw = 0, pg = 0; int count = 0;
    void add (float d, float wv, float g, int every)
    {
        pd = std::max (pd, d); pw = std::max (pw, wv); pg = std::min (pg, g);
        if (++count < every) return;
        const int i = w.load (std::memory_order_relaxed);
        dry[(size_t) i] = pd; wet[(size_t) i] = pw; gr[(size_t) i] = pg;
        w.store ((i + 1) % N, std::memory_order_release);
        pd = pw = pg = 0; count = 0;
    }
};

class AzimothProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    float cpuPercent() const { return cpuLoad.load(); }    // this copy's share of one core, smoothed (the time in processBlock against the block's length)
    AzimothProcessor();
    ~AzimothProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // bypassed by the host: the dry sound, at the reported latency
    nd::HostBypass hostBypass;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "AZIMOTH"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return param ("freeze") > 0.5f ? std::numeric_limits<double>::infinity() : 8.0; }   // (frozen: it rings on)
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    void updateTrackProperties (const TrackProperties&) override;

    juce::UndoManager undo;                    // (before apvts: it records into this)
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();

    // the link
    int slot() const { return mySlot; }
    void tickLink();                           // (the timer; public for tests)
    int coreRebuilds() const { return engine.rebuildCount(); }   // (tests)
    juce::RangedAudioParameter* sharedParam (int k)            // the shared ids' parameters, looked up once
    {
        if (sharedP[0] == nullptr) for (int i = 0; i < az::kShared; ++i) sharedP[(size_t) i] = apvts.getParameter (az::sharedIds()[i]);
        return sharedP[(size_t) k];
    }
    az::RoomSettings roomFromParams() const;
    void pushEqs();
    float decayAt (int i) const { return engine.decayAt (i); }
    const az::EchoSnap& echogram() const { return engine.echogram(); }
    // the delay as it runs now: its left / right times in seconds (notes at the song's tempo when synced, up to 2 s)
    void delayTimes (double& tL, double& tR) const
    {
        const bool sync = param ("dlySync") > 0.5f, link = param ("dlyLink") > 0.5f;
        const double beat = 60.0 / juce::jlimit (30.0, 300.0, (double) hostBpm.load());
        tL = sync ? az::delayNoteBeats ((int) param ("dlyNoteL")) * beat : param ("dlyTimeL") * 0.001;
        tR = link ? tL : sync ? az::delayNoteBeats ((int) param ("dlyNoteR")) * beat : param ("dlyTimeR") * 0.001;
        tL = std::min (2.0, tL); tR = std::min (2.0, tR);
    }
    float delayDuckDb() const { return (float) delay.duckDb(); }   // how far DUCK holds the echoes down now (0: not at all)
    float bpm() const { return hostBpm.load(); }
    // the room's decay at 1 kHz, seconds, as the display shows it (PLATE / SPRING: their DECAY knob, the curve doesn't apply)
    float roomDecay() const
    {
        const int m = (int) param ("mode");
        if (m == az::PlateM || m == az::SpringM) return param ("decay") > 0 ? param ("decay") : 2.0f;
        if (az::convMode (m)) return m == az::IRM ? (param ("decay") > 0 ? param ("decay") : 2.0f) : (float) az::Engine::shapeLength (roomFromParams());
        const double p = std::log (1000.0 / 20.0) / std::log (1000.0) * (az::kCurve - 1);
        const int i = juce::jlimit (0, az::kCurve - 2, (int) p); const double t = p - i;
        return (float) (decayAt (i) * (1 - t) + decayAt (i + 1) * t);
    }
    // the browser's category: PREV / NEXT step through it (kept with the session)
    juce::String browseTag() const { return apvts.state.getProperty ("browseTag", "ALL").toString(); }
    void setBrowseTag (const juce::String& t) { apvts.state.setProperty ("browseTag", t, nullptr); }
    float userPresetDecay (const juce::String& name) const;
    // IR mode: the impulse response's file (shared by linked tracks, kept with the session and in user presets)
    juce::String irPath() const { return apvts.state.getProperty ("irPath", "").toString(); }
    void setIrPath (const juce::String& p) { apvts.state.setProperty ("irPath", p, nullptr); }
    bool irMissing() const { return irMissingFlag; }
    bool convReady() const { return engine.convLoaded(); }
    // TEST IT: a moth flutters through this track's placement only (no room), looping, in place of the track
    void setTest (bool on) { testOn = on && ! isClassic(); }
    bool testing() const { return testOn.load(); }
    // the delay's presets (its own list): loading one sets only the delay
    juce::String delayPresetName() const { return apvts.state.getProperty ("dlyPreset", "").toString(); }
    bool loadDelayPreset (const juce::String& name);
    az::DecayEq decayEqFromParams() const;
    Scope inScope, roomScope, roomL, roomR;     // (roomL / R: the reverb's left and right, for the stereo view)
    History history;
    void switchAB (int to);
    // presets: the room only (see Presets.h)
    juce::StringArray presetNames() const;          // factory first, then the user's
    bool loadPreset (const juce::String& name);
    bool saveUserPreset (const juce::String& name);
    bool isUserPreset (const juce::String& name) const { return az::userPresetDir().getChildFile (name + ".azpreset").existsAsFile(); }
    juce::String presetName() const { return apvts.state.getProperty ("presetName", "INIT").toString(); }
    int abSlot() const { return abCur; }
    void roomDims (double& W, double& L, double& H) const { az::roomDims (roomFromParams(), W, L, H); }
    double sampleRate() const { return fs; }
    bool isClassic() const { return param ("place") > 0.5f; }
    // the drawn room (CUSTOM): kept in the session (undoable), shared by linked tracks, saved in user presets
    az::Outline customOutline() const { return az::outlineFrom (apvts.state.getProperty ("customShape", "").toString().toStdString()); }
    bool setCustomOutline (const az::Outline& o, bool undoable = true)
    {
        if (! o.valid()) return false;
        apvts.state.setProperty ("customShape", juce::String (az::outlineText (o)), undoable ? &undo : nullptr);
        return true;
    }
    az::Outline currentOutline() const { return az::outlineOf ((int) param ("shape"), customOutline()); }   // (as pieces: what the engine uses)
    az::Outline shapeCorners() const                                                                         // (as corners and curves: what EDIT edits)
    { const int s = (int) param ("shape"); const auto c = customOutline(); return s == az::Custom && c.valid() ? c : az::factoryOutline (s == az::Custom ? az::ShoeBox : s); }
    int outChannels() const { return engine.renderCfg().nOut; }
    juce::String layoutName() const { return getBus (false, 0) != nullptr ? getBus (false, 0)->getCurrentLayout().getDescription() : juce::String ("Stereo"); }
    bool hasSidechain() const { return getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled(); }
    static az::RenderCfg renderFor (const juce::AudioChannelSet& layout, bool binaural, bool classic);
    static constexpr float kClassicGain = 2.6f;     // CLASSIC's reverb level, so MIX 100 % is about as loud as the dry track
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float v);

private:
    void timerCallback() override { tickLink(); }

    az::Engine engine;
    std::vector<float> mono, lcB, key;
    std::array<std::vector<float>, az::kMaxCh> dirB, roomB, dryB;
    az::DelayFx delay;
    std::atomic<bool> testOn { false }; double testPos = 0;
    static const juce::AudioBuffer<float>& mothSound();     // (decoded once, 48 kHz mono)
    // REVERSE: the dry and direct sound wait (latency), so the reversed swell ends on the hit. Made the first time it's needed
    struct DelayBank
    {
        int cap = 0, w = 0; std::vector<std::vector<float>> ch;
        DelayBank (int nCh, int capacity) : cap (capacity), ch ((size_t) nCh, std::vector<float> ((size_t) capacity, 0.0f)) {}
        void run (float* const* x, int nCh, int n, int lat)
        {
            lat = juce::jlimit (0, cap - 1, lat); int w2 = w;
            for (int c = 0; c < std::min (nCh, (int) ch.size()); ++c)
            {
                auto& b = ch[(size_t) c]; w2 = w;
                for (int s = 0; s < n; ++s) { b[(size_t) w2] = x[c][s]; x[c][s] = b[(size_t) ((w2 - lat + cap) % cap)]; w2 = (w2 + 1) % cap; }
            }
            w = w2;
        }
    };
    std::unique_ptr<DelayBank> bank; std::atomic<DelayBank*> bankLive { nullptr }; std::atomic<int> latN { 0 }; int latNow = 0, bankCh = 0;
    juce::String loadedIr { "\x01" }; bool irMissingFlag = false;
    void ensureBank();
    void loadIrFile (const juce::String& path);
    int outL = 0, outR = 1;
    double fs = 48000;
    int mySlot = -1, lastRoom = -1;
    std::uint64_t uid = 0;
    std::uint32_t seenVersion = 0;
    std::array<juce::RangedAudioParameter*, az::kShared> sharedP {};
    std::array<float, az::kShared> lastLocal {}; juce::String lastShapeText, lastIrText;
    bool haveLocal = false;
    std::atomic<float> meter { -120.0f }, hostBpm { 120.0f }, hostBeatsPerBar { 4.0f }, cpuLoad { 0.0f };
    std::array<juce::ValueTree, 2> ab; int abCur = 0;
    double levelComp = 1.0;
    juce::String trackName { "TRACK" }; juce::Colour trackColour { 0xffffc56b };
};
