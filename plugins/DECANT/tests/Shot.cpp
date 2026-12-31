// Pictures of DECANT's window: Shot <folder> [song.wav drums.wav bass.wav other.wav vocals.wav]
// With files: those stems (already separated) are used; without, a little made-up song.
#include "PluginEditor.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <chrono>
#include <thread>

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
struct Head : juce::AudioPlayHead
{
    long long pos = 0;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setTimeInSamples (pos); p.setIsPlaying (true); return p; }
};
static bool readWav (const juce::File& f, std::vector<float>& v, double& sr, long& n)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (! r) return false;
    n = (long) r->lengthInSamples; sr = r->sampleRate; juce::AudioBuffer<float> b (2, (int) n); r->read (&b, 0, (int) n, 0, true, true);
    v.resize ((size_t) (2 * n)); for (long i = 0; i < n; ++i) { v[(size_t) (2 * i)] = b.getSample (0, (int) i); v[(size_t) (2 * i + 1)] = b.getSample (r->numChannels > 1 ? 1 : 0, (int) i); }
    return true;
}
static void save (juce::AudioProcessorEditor& ed, const juce::File& f)
{
    const auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f);
    f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat png; png.writeImageToStream (img, o);
    std::printf ("%s\n", f.getFullPathName().toRawUTF8());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("/tmp/decantshots")); out.createDirectory();
    auto song = std::make_shared<dc::Song>();
    if (argc > 6)
    {   long n = 0; double sr = 44100; readWav (juce::File (argv[2]), song->mix, sr, n); song->sr = sr; song->n = n;
        for (int k = 0; k < 4; ++k) { long m = 0; readWav (juce::File (argv[3 + k]), song->stem[(size_t) k], sr, m); song->n = std::min (song->n, m); } }
    else return 1;
    const double sr = song->sr;
    {   // the standalone app: its own player
        DecantProcessor p; p.session.usePlayer (true); p.prepareToPlay (sr, 512); juce::MidiBuffer m;
        { std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* de = dynamic_cast<DecantEditor*> (ed.get()); pump (300); de->ui().pullNow(); save (*ed, out.getChildFile ("decant-app-first.png")); }
        p.session.adoptSong (song, 0, "my song"); pump (300); p.setParam ("target", 1); p.setParam ("trim3", 2); p.session.settingsChanged (p.settingsNow(), false); pump (600);
        p.session.seek (0.3 * song->n / sr); p.session.play (true); for (int i = 0; i < 100; ++i) { juce::AudioBuffer<float> b (2, 512); b.clear(); p.processBlock (b, m); }
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* de = dynamic_cast<DecantEditor*> (ed.get()); de->ui().pullNow(); save (*ed, out.getChildFile ("decant-app-play.png"));
    }
    {
        DecantProcessor p; Head head; p.setPlayHead (&head); p.prepareToPlay (sr, 512);
        p.session.adoptSong (song, 0, "my song (rough mix)"); pump (300);
        p.setParam ("target", 1); p.setParam ("amount", 100); p.setParam ("trim3", 3); p.setParam ("trim1", -2); p.setParam ("sections", 1);
        p.session.settingsChanged (p.settingsNow(), p.useReference()); pump (400);
        for (int i = 0; i < 600 && p.session.busy(); ++i) pump (50);
        {   // a line set by hand, and the last section given the first one's balance
            const auto pl = p.session.view().plan; std::vector<long> st; for (size_t i = 1; i < pl.sections.size(); ++i) st.push_back (pl.sections[i].start);
            st.push_back ((long) (0.8 * song->n)); std::vector<dc::Settings::Copy> cp (st.size() + 1);
            if (! pl.sections.empty()) { cp.back().set = true; cp.back().gainDb = pl.sections[0].gainDb; cp.back().levelDb = pl.sections[0].levelDb; }
            if (cp.size() > 1) cp[1].trimDb[3] = 3.0;                // the second section's vocals trimmed on their own
            p.session.setSections (st, cp); pump (400); for (int i = 0; i < 600 && p.session.busy(); ++i) pump (50); }
        // play to 38% of the song so the playhead sits in it
        juce::MidiBuffer m; const long upto = (long) (0.38 * song->n);
        for (long i = 0; i < upto; i += 4096)
        {   const int b = (int) std::min (4096L, upto - i); juce::AudioBuffer<float> buf (2, b);
            for (int j = 0; j < b; ++j) { buf.setSample (0, j, song->mix[(size_t) (2 * (i + j))]); buf.setSample (1, j, song->mix[(size_t) (2 * (i + j) + 1)]); }
            head.pos = i; p.processBlock (buf, m); }
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* de = dynamic_cast<DecantEditor*> (ed.get());
        de->ui().pullNow();
        de->ui().showPage (dui::UI::Page::main); de->ui().pullNow(); save (*ed, out.getChildFile ("decant-main.png")); de->ui().selectSection (-1); de->ui().pullNow(); save (*ed, out.getChildFile ("decant-whole.png"));
        de->ui().showPage (dui::UI::Page::room, 3); save (*ed, out.getChildFile ("decant-room.png"));
        de->ui().showPage (dui::UI::Page::exporter); save (*ed, out.getChildFile ("decant-export.png"));
        p.setParam ("target", 2); p.setParam ("style", 2); p.setParam ("trim3", 0); p.setParam ("trim1", 0);
        p.session.settingsChanged (p.settingsNow(), p.useReference()); pump (400);
        for (int i = 0; i < 600 && p.session.busy(); ++i) pump (50);
        de->ui().pullNow(); de->ui().showPage (dui::UI::Page::main); save (*ed, out.getChildFile ("decant-style.png"));
        {   // STEM EQ on the vocals, with a test reference that is brighter in the vocals (so the gentle EQ shows)
            dc::Analysis a; a.run (*song); auto eq = dc::tonalBalance (a); eq[3][3] += 3; eq[3][4] += 4; eq[3][0] -= 2;
            p.session.adoptReference (a.now, eq, "test reference"); p.setParam ("target", 0); p.setParam ("eq", 1);
            p.session.settingsChanged (p.settingsNow(), p.useReference()); pump (400);
            for (int i = 0; i < 600 && p.session.busy(); ++i) pump (50);
            p.setParam (DecantProcessor::eqId (3, "g", 0), -4); p.setParam (DecantProcessor::eqId (3, "f", 0), 140);
            p.setParam (DecantProcessor::eqId (3, "g", 2), -3); p.setParam (DecantProcessor::eqId (3, "f", 2), 450); p.setParam (DecantProcessor::eqId (3, "q", 2), 2.2f);
            p.setParam (DecantProcessor::eqId (3, "g", 3), 3.5f); p.setParam (DecantProcessor::eqId (3, "f", 3), 3200); p.setParam (DecantProcessor::eqId (3, "q", 3), 0.8f);
            p.setParam (DecantProcessor::eqId (3, "g", 4), 2); p.setParam (DecantProcessor::eqId (3, "f", 4), 11000);
            de->ui().showPage (dui::UI::Page::eq, 3); de->ui().pullNow(); save (*ed, out.getChildFile ("decant-eq-song.png"));
            for (long i = upto; i < upto + (long) (3 * sr); i += 1024)  // playing: the spectrum as heard
            {   juce::AudioBuffer<float> buf (2, 1024);
                for (int j = 0; j < 1024; ++j) { buf.setSample (0, j, song->mix[(size_t) (2 * (i + j))]); buf.setSample (1, j, song->mix[(size_t) (2 * (i + j) + 1)]); }
                head.pos = i; p.processBlock (buf, m); if (((i - upto) / 1024) % 2 == 0) de->ui().pullNow(); }
            de->ui().pullNow(); save (*ed, out.getChildFile ("decant-eq.png"));
            de->ui().showPage (dui::UI::Page::main); save (*ed, out.getChildFile ("decant-main-eq.png"));
            for (int b = 0; b < dc::kUserBands; ++b) p.setParam (DecantProcessor::eqId (3, "g", b), 0);
            p.setParam ("target", 1); }
        // out of sync, with the DAW at another tempo: the hint in the overview
        for (int k = 0; k < 4; ++k)
        {   juce::AudioBuffer<float> buf (2, 4096); buf.clear(); for (int j = 0; j < 4096; ++j) { const float v = (float) std::sin (j * 0.05); buf.setSample (0, j, v * 0.1f); buf.setSample (1, j, v * 0.1f); }
            head.pos = upto + 777 + k * 4096; p.processBlock (buf, m); }
        de->ui().pullNow(); dc::View tv = p.session.view(); tv.hostBpm = tv.songBpm > 0 ? tv.songBpm - 4 : 124; if (tv.songBpm <= 0) tv.songBpm = 128;
        de->ui().setView (tv); save (*ed, out.getChildFile ("decant-tempo.png"));
    }
    {   // LIVE without its model
        DecantProcessor p; p.setParam ("live", 1); p.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* de = dynamic_cast<DecantEditor*> (ed.get());
        dc::View v = p.session.view(); v.live = true; v.haveLiveModel = false; v.liveLoading = false;
        de->ui().setView (v); save (*ed, out.getChildFile ("decant-live-nomodel.png"));
    }
    if (argc > 7)
    {   // LIVE, really running: argv[7] = a folder with the four live model files; the song plays in real time for 14 s
        const auto files = dc::Session::liveModelFiles (juce::File (argv[7]));
        auto m = std::make_shared<dc::live::Model>(); std::string err;
        if (m->load ({ files[0].getFullPathName().toStdString(), files[1].getFullPathName().toStdString(), files[2].getFullPathName().toStdString(), files[3].getFullPathName().toStdString() }, err))
        {   DecantProcessor p; Head head; p.setPlayHead (&head);
            p.setParam ("live", 1); p.setParam ("target", 2); p.setParam ("amount", 60);
            p.setParam ("gain3", 2.5f); p.setParam ("gain1", -1.5f); p.setParam ("focus", 3);
            p.session.settingsChanged (p.settingsNow(), p.useReference());
            p.session.adoptLiveModel (m); p.prepareToPlay (sr, 512);
            // what plays: DECANT_SHOT_LIVE = raw stereo floats at 44.1 kHz (a real piece of music), else the made-up song
            std::vector<float> x = song->mix;
            if (const char* f = std::getenv ("DECANT_SHOT_LIVE")) { juce::MemoryBlock d; if (juce::File (f).loadFileAsData (d)) { x.resize (d.getSize() / 4); std::memcpy (x.data(), d.getData(), x.size() * 4); } }
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* de = dynamic_cast<DecantEditor*> (ed.get());
            de->ui().pullNow();
            juce::MidiBuffer mb; const long upto = std::min ((long) x.size() / 2, (long) (14 * sr)); const auto t0 = std::chrono::steady_clock::now();
            for (long i = 0; i < upto; i += 512)
            {   const int b = (int) std::min (512L, upto - i); juce::AudioBuffer<float> buf (2, b);
                for (int j = 0; j < b; ++j) { buf.setSample (0, j, x[(size_t) (2 * (i + j))]); buf.setSample (1, j, x[(size_t) (2 * (i + j) + 1)]); }
                head.pos = i; p.processBlock (buf, mb);
                if ((i / 512) % 4 == 0) de->ui().pullNow();
                std::this_thread::sleep_until (t0 + std::chrono::duration<double> ((i + b) / sr)); }
            de->ui().pullNow(); save (*ed, out.getChildFile ("decant-live.png"));
            p.setParam ("focus", 0); de->ui().pullNow(); const auto t1 = std::chrono::steady_clock::now();
            for (long i = upto; i < upto + (long) (1.5 * sr); i += 512)     // a moment more, so the drums' own sound shows
            {   juce::AudioBuffer<float> buf (2, 512);
                for (int j = 0; j < 512; ++j) { buf.setSample (0, j, x[(size_t) (2 * (i + j))]); buf.setSample (1, j, x[(size_t) (2 * (i + j) + 1)]); }
                head.pos = i; p.processBlock (buf, mb); if ((i / 512) % 4 == 0) de->ui().pullNow();
                std::this_thread::sleep_until (t1 + std::chrono::duration<double> ((i - upto + 512) / sr)); }
            de->ui().pullNow();
            save (*ed, out.getChildFile ("decant-live-drums.png")); }
        else std::printf ("live model: %s\n", err.c_str());
    }
    {   // first run, while decanting
        DecantProcessor p; p.prepareToPlay (sr, 512);
        for (int i = 0; i < 100 && p.session.view().lookingForModels; ++i) pump (50);   // (the models found by themselves first)
        pump (200);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* de = dynamic_cast<DecantEditor*> (ed.get());
        dc::View v = p.session.view(); v.stage = dc::Stage::separating; v.progress = 0.62f; v.status = "Decanting my song.wav into stems"; v.haveModel = true; v.modelName = "htdemucs-4s-f16.bin"; v.modelKind = "4-SOURCE"; v.modelDetail = "Balanced speed and quality. The usual choice.";
        de->ui().setView (v); save (*ed, out.getChildFile ("decant-first.png"));
        dc::View n = p.session.view(); n.haveFour = n.haveFine = n.haveModel = n.haveLiveFiles = n.haveLiveModel = false; n.lookingForModels = false;
        de->ui().setView (n); save (*ed, out.getChildFile ("decant-first-nomodel.png"));
    }
    return 0;
}
