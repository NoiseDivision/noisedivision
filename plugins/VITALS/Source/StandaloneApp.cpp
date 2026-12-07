// VITALS standalone: no DAW needed. It meters what your computer plays (or any input), and never plays anything back.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Render.h"
#include "Capture.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>

#if JucePlugin_Build_Standalone && JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP

using namespace vtc;

namespace
{
juce::String U (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

// ---- a WAV played in real time (for testing without any audio device: set VITALS_TEST_WAV)
class FileSource : private juce::Thread
{
public:
    using Push = std::function<void (const float*, const float*, int, double)>;
    FileSource() : juce::Thread ("VITALS test file") {}
    ~FileSource() override { stop(); }
    bool start (const juce::File& f, Push p)
    {
        stop();
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        reader.reset (fm.createReaderFor (f));
        if (reader == nullptr) return false;
        push = std::move (p); pos = 0;
        startThread (juce::Thread::Priority::high);
        return true;
    }
    void stop() { stopThread (2000); }
    juce::String name() const { return reader != nullptr ? juce::String ("test file") : juce::String(); }
private:
    void run() override
    {
        juce::AudioBuffer<float> b (2, 512); const double sr = reader->sampleRate;
        auto t0 = juce::Time::getMillisecondCounterHiRes(); juce::int64 sent = 0;
        while (! threadShouldExit())
        {
            if (pos >= reader->lengthInSamples) pos = 0;
            reader->read (&b, 0, 512, pos, true, true); pos += 512;
            push (b.getReadPointer (0), b.getReadPointer (1), 512, sr); sent += 512;
            const double due = t0 + sent / sr * 1000.0, now = juce::Time::getMillisecondCounterHiRes();
            if (due > now) wait ((int) (due - now));
        }
    }
    std::unique_ptr<juce::AudioFormatReader> reader; Push push; juce::int64 pos = 0;
};

// ---- feeds the processor from one source at a time: the computer's audio, an input, or the test file
class Feeder : private juce::AudioIODeviceCallback
{
public:
    enum Kind { none, system, input, file };
    explicit Feeder (VitalsProcessor& p) : proc (p) {}
    ~Feeder() override { stopAll(); }

    void stopAll()
    {
        if (capture != nullptr) { capture->stop(); capture.reset(); }
        dm.removeAudioCallback (this); dm.closeAudioDevice();
        fileSrc.stop();
        kind = none; error.clear();
    }
    bool useSystem()
    {
        stopAll(); kind = system;
        capture = vt::SystemCapture::create();
        if (capture == nullptr) { error = "Computer audio: " + juce::String (vt::SystemCapture::unsupportedReason()); return false; }
        capture->setUndoSystemVolume (undoVolume);
        if (! capture->start ([this] (const float* l, const float* r, int n, double sr) { push (l, r, n, sr); }))
        { error = juce::String (capture->error()); return false; }
        return true;
    }
    juce::StringArray inputs()
    {
        if (auto* t = deviceType()) { t->scanForDevices(); return t->getDeviceNames (true); }
        return {};
    }
    bool useInput (const juce::String& name)
    {
        stopAll(); kind = input; inputName = name;
        auto err = dm.initialise (2, 0, nullptr, false);
        auto setup = dm.getAudioDeviceSetup();
        setup.inputDeviceName = name; setup.outputDeviceName = {};
        setup.useDefaultInputChannels = true; setup.useDefaultOutputChannels = false; setup.outputChannels.clear();
        err = dm.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty()) { error = err; return false; }
        dm.addAudioCallback (this);
        return true;
    }
    bool useFile (const juce::File& f)
    {
        stopAll(); kind = file;
        if (! fileSrc.start (f, [this] (const float* l, const float* r, int n, double sr) { push (l, r, n, sr); })) { error = "Can't read " + f.getFileName(); return false; }
        return true;
    }

    // Windows' volume slider: undone, so the meters read the music itself (see Capture.h)
    void setUndoVolume (bool on) { undoVolume = on; if (capture != nullptr) capture->setUndoSystemVolume (on); }
    juce::String volumeNote() const { return kind == system && capture != nullptr ? juce::String (capture->volumeNote()) : juce::String(); }

    // for the status line
    Kind current() const { return kind; }
    juce::String problem() const
    {
        if (error.isNotEmpty()) return error;
        if (kind == system && capture != nullptr) return juce::String (capture->error());
        return {};
    }
    juce::String deviceName() const
    {
        if (kind == system && capture != nullptr) return juce::String (juce::CharPointer_UTF8 (capture->deviceName().c_str()));
        if (kind == input) return dm.getCurrentAudioDevice() != nullptr ? dm.getCurrentAudioDevice()->getName() : inputName;
        if (kind == file) return "test file";
        return {};
    }
    double rate() const { return prepared.load(); }
    float takePeak() { return peak.exchange (0.0f); }
    double msSinceSound() const { return juce::Time::getMillisecondCounterHiRes() - lastSound.load(); }
    double msSinceData() const { return juce::Time::getMillisecondCounterHiRes() - lastData.load(); }

private:
    juce::AudioIODeviceType* deviceType()
    {
        auto& types = dm.getAvailableDeviceTypes();
        if (types.isEmpty()) return nullptr;
        const auto cur = dm.getCurrentAudioDeviceType();
        for (auto* t : types) if (t->getTypeName() == cur) return t;
        return types[0];
    }
    void push (const float* l, const float* r, int n, double sr)
    {
        if (n <= 0) return;
        if (sr > 0 && sr != prepared.load()) { proc.setRateAndBufferSizeDetails (sr, 4096); proc.prepareToPlay (sr, 4096); prepared = sr; }
        float* ch[2] = { const_cast<float*> (l), const_cast<float*> (r != nullptr ? r : l) };
        for (int off = 0; off < n; off += 4096)
        {
            const int k = std::min (4096, n - off);
            float* part[2] = { ch[0] + off, ch[1] + off };
            juce::AudioBuffer<float> b (part, 2, k);
            midi.clear(); proc.processBlock (b, midi);
        }
        float p = 0; for (int i = 0; i < n; ++i) p = std::max (p, std::max (std::abs (l[i]), std::abs (ch[1][i])));
        float old = peak.load(); while (p > old && ! peak.compare_exchange_weak (old, p)) {}
        const double now = juce::Time::getMillisecondCounterHiRes();
        lastData = now; if (p > 1.0e-5f) lastSound = now;
    }
    // input devices
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);   // never plays anything
        if (numIn <= 0 || in[0] == nullptr) return;
        push (in[0], numIn > 1 && in[1] != nullptr ? in[1] : in[0], n, devRate);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { devRate = d->getCurrentSampleRate(); }
    void audioDeviceStopped() override {}

    VitalsProcessor& proc; juce::MidiBuffer midi;
    juce::AudioDeviceManager dm; double devRate = 48000; juce::String inputName;
    std::unique_ptr<vt::SystemCapture> capture; FileSource fileSrc;
    Kind kind = none; juce::String error; bool undoVolume = true;
    std::atomic<double> prepared { 0 }, lastSound { 0 }, lastData { 0 }; std::atomic<float> peak { 0 };
};

// ---- the window's content: the source bar on top, the VITALS editor under it
class HostComponent : public juce::Component, private juce::Timer
{
public:
    static constexpr int barH = 44;
    HostComponent (VitalsProcessor& p, Feeder& f, juce::PropertiesFile& s) : proc (p), feeder (f), settings (s)
    {
        setLookAndFeel (&lnf);
        sourceBox.setTooltip ("What VITALS listens to. Computer audio: everything your computer plays, captured directly. Nothing is played back.");
        sourceBox.onChange = [this] { choose (sourceBox.getSelectedId()); };
        addAndMakeVisible (sourceBox);
       #if JUCE_WINDOWS
        // Windows' volume slider sits before the capture on most devices: undo it (on by default), so the readings match a DAW
        undoVolBtn.setClickingTogglesState (true);
        undoVolBtn.setToggleState (settings.getBoolValue ("undoWinVolume", true), juce::dontSendNotification);
        undoVolBtn.setTooltip ("On: the meters read the music as it is, whatever the Windows volume is set to (like a meter in your DAW). "
                               "Off: they read what comes out after the Windows volume. Only matters for sound devices whose volume Windows applies itself.");
        undoVolBtn.onClick = [this] { feeder.setUndoVolume (undoVolBtn.getToggleState()); settings.setValue ("undoWinVolume", undoVolBtn.getToggleState()); settings.saveIfNeeded(); };
        feeder.setUndoVolume (undoVolBtn.getToggleState());
        addChildComponent (undoVolBtn);
       #endif
        editor.reset (proc.createEditor());
        if (juce::SystemStats::getEnvironmentVariable ("VITALS_DEBUG", {}).isNotEmpty()) fprintf (stderr, "editor %s uiW %s\n", editor->getBounds().toString().toRawUTF8(), proc.state.getProperty ("uiW").toString().toRawUTF8());
        addAndMakeVisible (*editor);
        fillSources();
        // the source used last time (computer audio the first time)
        const auto last = settings.getValue ("source", "system");
        int id = 1;
        if (last.startsWith ("input:")) { const int i = inputNames.indexOf (last.fromFirstOccurrenceOf ("input:", false, false)); if (i >= 0) id = 100 + i; }
        if (last == "file" && hasTestFile()) id = 900;
        if (id == 1 && ! systemOk) id = inputNames.isEmpty() ? 0 : 100;
        if (juce::SystemStats::getEnvironmentVariable ("VITALS_TEST_WAV", {}).isNotEmpty()) id = 900;
        if (id > 0) { sourceBox.setSelectedId (id, juce::dontSendNotification); choose (id); }
        setSize (editor->getWidth(), editor->getHeight() + barH);
        startTimerHz (10);
    }
    ~HostComponent() override { editor.reset(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        auto bar = getLocalBounds().removeFromTop (barH).toFloat();
        g.setColour (voidc); g.fillRect (bar);
        g.setColour (grid2); g.fillRect (bar.removeFromBottom (1));
        auto r = bar.reduced (16, 0);
        if (undoVolBtn.isVisible()) r.removeFromRight (206.0f);
        g.setFont (Fonts::get().title (11.0f, 0.16f)); g.setColour (dim);
        g.drawText ("LISTENING TO", r.removeFromLeft (100), juce::Justification::centredLeft);
        r.removeFromLeft ((float) sourceBox.getWidth() + 16);
        // the level
        auto lv = r.removeFromLeft (70).withSizeKeepingCentre (70, 6);
        g.setColour (vtc::well); g.fillRoundedRectangle (lv, 3);
        const float f = juce::jlimit (0.0f, 1.0f, (levelDb + 60.0f) / 60.0f);
        g.setColour (levelDb > -1 ? alert : ecg); g.fillRoundedRectangle (lv.withWidth (std::max (2.0f, lv.getWidth() * f)), 3);
        r.removeFromLeft (14);
        g.setColour (statusCol); g.fillEllipse (r.removeFromLeft (8).withSizeKeepingCentre (7, 7));
        r.removeFromLeft (8);
        g.setFont (Fonts::get().body (11.5f)); g.setColour (statusCol == alert || statusCol == resp ? statusCol : text);
        g.drawFittedText (status, r.toNearestInt(), juce::Justification::centredLeft, 1, 0.85f);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop (barH).reduced (16, 0);
        bar.removeFromLeft (100);
        sourceBox.setBounds (bar.removeFromLeft (340).withSizeKeepingCentre (340, 30));
        undoVolBtn.setBounds (bar.removeFromRight (190).withSizeKeepingCentre (190, 26));
        if (editor != nullptr && ! resizingEditor) { const juce::ScopedValueSetter<bool> s (resizingEditor, true); editor->setBounds (r); }
    }
    void childBoundsChanged (juce::Component* c) override
    {
        // the editor's own corner resizer: the window follows
        if (c == editor.get() && ! resizingEditor) { const juce::ScopedValueSetter<bool> s (resizingEditor, true); setSize (editor->getWidth(), editor->getHeight() + barH); }
    }

private:
    static bool hasTestFile() { return juce::SystemStats::getEnvironmentVariable ("VITALS_TEST_WAV", {}).isNotEmpty(); }
    void fillSources()
    {
        sourceBox.clear (juce::dontSendNotification);
        auto probe = vt::SystemCapture::create();
        systemOk = probe != nullptr;
        sourceBox.addItem (systemOk ? U ("Computer audio (everything you hear)") : "Computer audio (" + juce::String (vt::SystemCapture::unsupportedReason()) + ")", 1);
        sourceBox.setItemEnabled (1, systemOk);
        inputNames = feeder.inputs();
        if (! inputNames.isEmpty())
        {
            sourceBox.addSectionHeading ("INPUTS");
            for (int i = 0; i < inputNames.size(); ++i) sourceBox.addItem (inputNames[i], 100 + i);
        }
        if (hasTestFile()) { sourceBox.addSectionHeading ("TEST"); sourceBox.addItem ("Test file", 900); }
    }
    void choose (int id)
    {
        if (id == 1) { feeder.useSystem(); settings.setValue ("source", "system"); }
        else if (id >= 100 && id < 100 + inputNames.size()) { feeder.useInput (inputNames[id - 100]); settings.setValue ("source", "input:" + inputNames[id - 100]); }
        else if (id == 900) { feeder.useFile (juce::File (juce::SystemStats::getEnvironmentVariable ("VITALS_TEST_WAV", {}))); settings.setValue ("source", "file"); }
        settings.saveIfNeeded();
        timerCallback();
    }
    void timerCallback() override
    {
        const float pk = feeder.takePeak();
        levelDb = std::max (20.0f * std::log10 (pk + 1e-9f), levelDb - 3.0f);
        const auto prob = feeder.problem(); const auto kind = feeder.current();
        const double sr = feeder.rate();
        const juce::String rateText = sr > 0 ? U ("  \xc2\xb7  ") + juce::String (sr / 1000.0, std::abs (sr - std::round (sr / 1000.0) * 1000.0) > 1 ? 1 : 0) + " kHz" : juce::String();
        if (kind == Feeder::none) { status = "Choose what to listen to"; statusCol = dim; }
        else if (prob.isNotEmpty()) { status = prob; statusCol = alert; }
        else if (feeder.msSinceData() > 2000) { status = "Waiting for audio..."; statusCol = resp; }
        else
        {
            status = (kind == Feeder::system ? juce::String ("COMPUTER AUDIO") : kind == Feeder::input ? juce::String ("INPUT") : juce::String ("TEST FILE"))
                     + (feeder.deviceName().isNotEmpty() ? U ("  \xc2\xb7  ") + feeder.deviceName() : juce::String()) + rateText;
            statusCol = ecg;
            const auto vn = feeder.volumeNote();
            if (vn.isNotEmpty()) { status += U ("  \xc2\xb7  ") + vn; if (vn.contains ("WINDOWS IS MUTED") || vn.contains ("VOLUME MIXER")) statusCol = resp; }
           #if JUCE_MAC
            if (kind == Feeder::system && feeder.msSinceSound() > 4000)
            { status = U ("Silent. If music is playing, allow VITALS in System Settings \xe2\x80\xba Privacy & Security \xe2\x80\xba Screen & System Audio Recording"); statusCol = resp; }
           #endif
        }
        undoVolBtn.setVisible (kind == Feeder::system && feeder.volumeNote().contains ("WINDOWS VOLUME"));
        undoVolBtn.setButtonText (undoVolBtn.getToggleState() ? "WIN VOLUME: UNDONE" : "WIN VOLUME: IN READING");
        repaint (getLocalBounds().removeFromTop (barH));
    }

    VitalsProcessor& proc; Feeder& feeder; juce::PropertiesFile& settings;
    juce::ComboBox sourceBox; juce::TextButton undoVolBtn; std::unique_ptr<juce::AudioProcessorEditor> editor;
    juce::StringArray inputNames; bool systemOk = false, resizingEditor = false;
    juce::String status; juce::Colour statusCol = dim; float levelDb = -100;
    vtc::LookAndFeel lnf;
};

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (VitalsProcessor& p, Feeder& f, juce::PropertiesFile& s)
        : juce::DocumentWindow ("VITALS", voidc, juce::DocumentWindow::allButtons), settings (s)
    {
        setUsingNativeTitleBar (true);
        auto* host = new HostComponent (p, f, s);
        setContentOwned (host, true);
        setResizable (true, false);
        setResizeLimits (960, 600 + HostComponent::barH, 2880, 1800 + HostComponent::barH);
        const auto pos = s.getValue ("window");
        if (pos.isNotEmpty()) restoreWindowStateFromString (pos);
        else if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr) centreWithSize (getWidth(), getHeight());
        setVisible (true);
        vt::applyRenderer (*this, vt::prefs::gpu());
    }
    ~MainWindow() override { settings.setValue ("window", getWindowStateAsString()); }
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
private:
    juce::PropertiesFile& settings;
};
}

class VitalsStandaloneApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "VITALS"; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "VITALS Standalone"; o.filenameSuffix = ".settings"; o.folderName = "Noise Division/VITALS"; o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile> (o);
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
        proc = std::make_unique<VitalsProcessor>();
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (settings->getValue ("state"))) proc->setStateInformation (mb.getData(), (int) mb.getSize());
        proc->setRateAndBufferSizeDetails (48000, 4096); proc->prepareToPlay (48000, 4096);
        if (const auto tp = juce::SystemStats::getEnvironmentVariable ("VITALS_TEST_PRESET", {}); tp.isNotEmpty()) proc->state.setProperty ("presetId", tp, nullptr);   // for automated checks
        if (const auto ts = juce::SystemStats::getEnvironmentVariable ("VITALS_TEST_STRIP", {}); ts.isNotEmpty())
        { proc->state.setProperty ("stripPreset", "f" + ts, nullptr); proc->state.removeProperty ("stripSlots", nullptr); proc->state.setProperty ("stripPalette", juce::SystemStats::getEnvironmentVariable ("VITALS_TEST_PALETTE", "5").getIntValue(), nullptr); proc->state.setProperty ("stripOpen", true, nullptr); }
        feeder = std::make_unique<Feeder> (*proc);
        window = std::make_unique<MainWindow> (*proc, *feeder, *settings);
        // the strip and the window take turns: the window goes down while the strip runs, and comes back when it closes
        proc->onStripChanged = [this] (bool on)
        {
            if (window == nullptr) return;
            if (on) window->setMinimised (true);
            else { window->setMinimised (false); window->toFront (true); }
        };
        if (proc->stripOpen()) proc->onStripChanged (true);
        if (juce::SystemStats::getEnvironmentVariable ("VITALS_DEBUG", {}).isNotEmpty()) fprintf (stderr, "window %s content %s\n", window->getBounds().toString().toRawUTF8(), window->getContentComponent()->getBounds().toString().toRawUTF8());
        // for automated checks: VITALS_SNAPSHOT=<png> takes a picture of the window after a while, then quits
        const auto snap = juce::SystemStats::getEnvironmentVariable ("VITALS_SNAPSHOT", {});
        if (snap.isNotEmpty())
            juce::Timer::callAfterDelay (juce::SystemStats::getEnvironmentVariable ("VITALS_SNAPSHOT_AFTER", "8").getIntValue() * 1000, [this, snap]
            {
                if (window == nullptr) return;
                if (auto* c = window->getContentComponent())
                {
                    auto img = c->createComponentSnapshot (c->getLocalBounds(), true, 1.0f);
                    juce::File f (snap); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
                }
                if (proc != nullptr && proc->strip != nullptr)   // the strip too, when it's open
                {
                    auto img = proc->strip->createComponentSnapshot (proc->strip->getLocalBounds(), true, 1.0f);
                    juce::File f (juce::File (snap).getSiblingFile (juce::File (snap).getFileNameWithoutExtension() + "-strip.png")); f.deleteFile();
                    juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
                }
                systemRequestedQuit();
            });
    }
    void shutdown() override
    {
        if (feeder != nullptr) feeder->stopAll();   // nothing feeds the processor from here on
        if (proc != nullptr && settings != nullptr)
        {
            juce::MemoryBlock mb; proc->getStateInformation (mb);
            settings->setValue ("state", mb.toBase64Encoding()); settings->saveIfNeeded();
        }
        window.reset(); feeder.reset();
        if (proc != nullptr) { proc->onStripChanged = nullptr; proc->setStripOpen (false); proc->setShotOpen (false); }
        proc.reset(); settings.reset();
    }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted (const juce::String&) override { if (window != nullptr) window->toFront (true); }

private:
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<VitalsProcessor> proc;
    std::unique_ptr<Feeder> feeder;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (VitalsStandaloneApp)
#endif
