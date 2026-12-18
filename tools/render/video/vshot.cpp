// Video demo renderer: runs a WAV through one Noise Division plugin several times (one pass per value of the
// swept control) and records, for every pass, the plugin's output AND a video of its own window reacting to it.
//
//   <plugin>_vshot in.wav outdir --sweep id=v1,v2,... [--preset "Name"] [--set id=value ...] [--sidechain sc.wav]
//                 [--bpm 120] [--fps 30] [--scale 1] [--size WxH] [--secs N]
//                 [--prop key=value ...] [--scan] [--still S]
//   --prop: a property on the plugin's state (HAZMAT: view=map opens the KIT MAP); --scan: start the plugin's SCAN as the audio
//   starts; --still: also save the window at S seconds as outdir/still<i>.png (S seconds of audio in)
//
// Writes outdir/pass<i>.wav (the output, latency removed) and outdir/pass<i>.mp4 (the window, no sound).
// The window is drawn offscreen: after each video frame's worth of audio the message loop runs for one
// frame's time, so the editor's own timers (meters, scopes) update exactly as they would in a host.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include PROC_HEADER
#if __has_include("PresetManager.h")
 #include "PresetManager.h"
#endif
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct Transport : juce::AudioPlayHead
{
    double bpm = 120.0, sr = 48000.0; juce::int64 sample = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (true); p.setBpm (bpm); p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        p.setTimeInSamples (sample); p.setTimeInSeconds ((double) sample / sr); p.setPpqPosition ((double) sample / sr * bpm / 60.0);
        return p;
    }
};

static juce::AudioBuffer<float> readWav (const juce::File& f, double& sr)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { std::cerr << "can't read " << f.getFullPathName() << "\n"; std::exit (1); }
    juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    sr = r->sampleRate;
    return b;
}

static bool setParam (juce::AudioProcessor& proc, const juce::String& id, float v)
{
    for (auto* p : proc.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->getParameterID() == id) { rp->beginChangeGesture(); rp->setValueNotifyingHost (rp->convertTo0to1 (v)); rp->endChangeGesture(); return true; }
    std::cerr << "no parameter " << id << "\n";
    return false;
}

static bool setProp (PROC_CLASS& p, const juce::String& key, const juce::String& value)
{
#if defined(PROP_SET)
    PROP_SET; return true;
#else
    juce::ignoreUnused (p, key, value); std::cerr << "this plugin takes no --prop\n"; return false;
#endif
}
static bool startScan (PROC_CLASS& p)
{
#if defined(SCAN_START)
    SCAN_START; return true;
#else
    juce::ignoreUnused (p); std::cerr << "this plugin has no scan\n"; return false;
#endif
}

static bool loadPreset (PROC_CLASS& p, const juce::String& name)
{
#if defined(PRESET_LOAD)
    return PRESET_LOAD;
#else
    juce::ignoreUnused (p, name); std::cerr << "this plugin has no presets\n"; return false;
#endif
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 4) { std::cerr << "usage: vshot in.wav outdir --sweep id=v1,v2 [...]\n"; return 1; }
    double sr = 48000.0, scRate = 0.0, bpm = 0.0, fps = 25.0, scale = 1.0, secs = 0.0, maxW = 0.0; int crf = 30;
    auto cwd = juce::File::getCurrentWorkingDirectory();
    auto in = readWav (cwd.getChildFile (argv[1]), sr);
    auto outDir = cwd.getChildFile (argv[2]); outDir.createDirectory();
    juce::AudioBuffer<float> sc;
    juce::StringArray sets, sweepVals, props; juce::String preset, sweepId; int sizeW = 0, sizeH = 0; bool scan = false; double still = -1;
    for (int i = 3; i < argc; ++i)
    {
        const juce::String a = juce::String::fromUTF8 (argv[i]);
        auto next = [&] { return juce::String::fromUTF8 (argv[++i]); };
        if (a == "--preset" && i + 1 < argc) preset = next();
        else if (a == "--set" && i + 1 < argc) sets.add (next());
        else if (a == "--prop" && i + 1 < argc) props.add (next());
        else if (a == "--scan") scan = true;
        else if (a == "--still" && i + 1 < argc) still = next().getDoubleValue();
        else if (a == "--sweep" && i + 1 < argc) { auto s = next(); sweepId = s.upToFirstOccurrenceOf ("=", false, false); sweepVals.addTokens (s.fromFirstOccurrenceOf ("=", false, false), ",", ""); }
        else if (a == "--bpm" && i + 1 < argc) bpm = next().getDoubleValue();
        else if (a == "--fps" && i + 1 < argc) fps = next().getDoubleValue();
        else if (a == "--scale" && i + 1 < argc) scale = next().getDoubleValue();
        else if (a == "--secs" && i + 1 < argc) secs = next().getDoubleValue();
        else if (a == "--maxw" && i + 1 < argc) maxW = next().getDoubleValue();
        else if (a == "--crf" && i + 1 < argc) crf = next().getIntValue();
        else if (a == "--size" && i + 1 < argc) { auto s = next(); sizeW = s.upToFirstOccurrenceOf ("x", false, false).getIntValue(); sizeH = s.fromFirstOccurrenceOf ("x", false, false).getIntValue(); }
        else if (a == "--sidechain" && i + 1 < argc) sc = readWav (cwd.getChildFile (next()), scRate);
    }
    if (sweepVals.isEmpty()) sweepVals.add ("");     // one pass, nothing swept
    if (secs > 0) in.setSize (2, juce::jmin (in.getNumSamples(), (int) (secs * sr)), true);

    for (int pass = 0; pass < sweepVals.size(); ++pass)
    {
        std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
        auto* typed = dynamic_cast<PROC_CLASS*> (proc.get());
        auto layout = proc->getBusesLayout();
        for (auto& s : layout.inputBuses)  s = juce::AudioChannelSet::stereo();
        for (auto& s : layout.outputBuses) s = juce::AudioChannelSet::stereo();
        proc->setBusesLayout (layout);
        const int block = 256;
        proc->setRateAndBufferSizeDetails (sr, block);
        Transport transport; transport.bpm = bpm; transport.sr = sr;
        if (bpm > 0.0) proc->setPlayHead (&transport);
        proc->prepareToPlay (sr, block);
        if (preset.isNotEmpty() && ! loadPreset (*typed, preset)) { std::cerr << "no preset " << preset << "\n"; return 1; }
        for (auto& s : sets) if (! setParam (*proc, s.upToFirstOccurrenceOf ("=", false, false), s.fromFirstOccurrenceOf ("=", false, false).getFloatValue())) return 1;
        if (sweepId.isNotEmpty() && ! setParam (*proc, sweepId, sweepVals[pass].getFloatValue())) return 1;
        for (auto& s : props) if (! setProp (*typed, s.upToFirstOccurrenceOf ("=", false, false), s.fromFirstOccurrenceOf ("=", false, false))) return 1;
        if (scan && ! startScan (*typed)) return 1;
        // let the preset/parameter changes settle (async updaters) before the audio starts
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);

        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorIfNeeded());
        if (sizeW > 0) ed->setSize (sizeW, sizeH);
        ed->setVisible (true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        const double vsc = maxW > 0 ? juce::jmin (scale, maxW / ed->getWidth()) : scale;      // (a wide window is drawn smaller)
        const int W = juce::roundToInt (ed->getWidth() * vsc) & ~1, H = juce::roundToInt (ed->getHeight() * vsc) & ~1;

        auto vid = outDir.getChildFile ("pass" + juce::String (pass) + ".mp4");
        vid.deleteFile();
        const juce::String cmd = "ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s " + juce::String (W) + "x" + juce::String (H)
            + " -r " + juce::String (fps) + " -i - -c:v libx264 -preset medium -crf " + juce::String (crf) + " -g " + juce::String ((int) fps * 2) + " -pix_fmt yuv420p -movflags +faststart -an \"" + vid.getFullPathName() + "\"";
        FILE* pipe = popen (cmd.toRawUTF8(), "w");
        if (pipe == nullptr) { std::cerr << "no ffmpeg\n"; return 1; }

        const int latency = proc->getLatencySamples();
        const int total = in.getNumSamples() + latency;
        const int chans = juce::jmax (proc->getTotalNumInputChannels(), proc->getTotalNumOutputChannels());
        juce::AudioBuffer<float> out (2, total), io (chans, block);
        juce::MidiBuffer midi;
        const double perFrame = sr / fps;
        int frame = 0, pos = 0;
        std::vector<uint8_t> rgba ((size_t) W * (size_t) H * 4);
        const int frames = (int) std::ceil (in.getNumSamples() / perFrame);
        for (frame = 0; frame < frames; ++frame)
        {
            const int until = juce::jmin (total, (int) std::round ((frame + 1) * perFrame) + latency);
            while (pos < until)
            {
                const int n = juce::jmin (block, until - pos);
                io.setSize (chans, n, false, false, true);
                io.clear();
                for (int c = 0; c < 2; ++c)
                    if (pos < in.getNumSamples()) io.copyFrom (c, 0, in, c, pos, juce::jmin (n, in.getNumSamples() - pos));
                if (chans >= 4 && sc.getNumSamples() > 0)
                    for (int c = 0; c < 2; ++c)
                        if (pos < sc.getNumSamples()) io.copyFrom (2 + c, 0, sc, c, pos, juce::jmin (n, sc.getNumSamples() - pos));
                transport.sample = pos;
                proc->processBlock (io, midi);
                for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, io, c, 0, n);
                pos += n;
            }
            // the editor's timers run for one frame's time, then its picture is taken
            juce::MessageManager::getInstance()->runDispatchLoopUntil ((int) std::round (1000.0 / fps));
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, (float) vsc).convertedToFormat (juce::Image::ARGB);
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < H; ++y)
                std::memcpy (rgba.data() + (size_t) y * W * 4, bd.getLinePointer (juce::jmin (y, img.getHeight() - 1)), (size_t) juce::jmin (W, img.getWidth()) * 4);
            fwrite (rgba.data(), 1, rgba.size(), pipe);
            if (still >= 0 && frame == juce::jmin (frames - 1, (int) (still * fps)))
            {
                juce::File png = outDir.getChildFile ("still" + juce::String (pass) + ".png"); png.deleteFile();
                auto big = ed->createComponentSnapshot (ed->getLocalBounds(), true, (float) scale);
                juce::FileOutputStream os (png); juce::PNGImageFormat().writeImageToStream (big, os);
            }
            if (frame == frames / 2)
            {   // a still from the middle (the poster)
                juce::File png = outDir.getChildFile ("pass" + juce::String (pass) + ".png"); png.deleteFile();
                juce::FileOutputStream os (png); juce::PNGImageFormat().writeImageToStream (img, os);
            }
        }
        pclose (pipe);
        ed.reset();
        proc->releaseResources();

        juce::AudioBuffer<float> trimmed (2, in.getNumSamples());
        for (int c = 0; c < 2; ++c) trimmed.copyFrom (c, 0, out, c, latency, in.getNumSamples());
        auto of = outDir.getChildFile ("pass" + juce::String (pass) + ".wav"); of.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (of), sr, 2, 32, {}, 0));
        w->writeFromAudioSampleBuffer (trimmed, 0, trimmed.getNumSamples());
        std::cout << "pass " << pass << " " << sweepId << "=" << sweepVals[pass] << "  " << W << "x" << H << "  latency " << latency << "  fps " << fps << std::endl;
    }
    return 0;
}
