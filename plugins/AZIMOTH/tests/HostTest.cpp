// AZIMOTH host test: several copies in one process (as in a DAW), the room link, and renders.
//   AzHost [outDir]
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include <thread>
#include <map>

static int fails = 0, passes = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
    (ok ? passes : fails)++;
}
static bool approx (float a, float b, float tol = 1e-3f) { return std::abs (a - b) <= tol; }

static juce::AudioBuffer<float> load (const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    return b;
}
static void save (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, (unsigned) b.getNumChannels(), 24, {}, 0));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
// run a buffer (made stereo, with a tail) through a processor in 512-sample blocks
static juce::AudioBuffer<float> render (AzimothProcessor& p, const juce::AudioBuffer<float>& in, double tailS, double sr,
                                        std::function<void (int)> atBlock = {})
{
    const int n = in.getNumSamples() + (int) (tailS * sr), bs = 512;
    juce::AudioBuffer<float> out (2, n); out.clear();
    for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), 0, in.getNumSamples());
    juce::MidiBuffer m;
    for (int s = 0, k = 0; s < n; s += bs, ++k)
    {
        if (atBlock) atBlock (k);
        const int len = juce::jmin (bs, n - s);
        juce::AudioBuffer<float> blk (out.getArrayOfWritePointers(), 2, s, len);
        p.processBlock (blk, m);
    }
    return out;
}
static double rmsDb (const juce::AudioBuffer<float>& b, int ch, int from, int to)
{
    double s = 0; for (int i = from; i < to; ++i) s += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return 10 * std::log10 (s / juce::jmax (1, to - from) + 1e-20);
}
static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > 8) return false;
    return true;
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? argv[1] : "/tmp/azout");
    outDir.createDirectory();
    const double sr = 48000;

    if (std::getenv ("AZ_SIZES") != nullptr)
    {   // each factory preset's decay at 1 kHz (for Presets.h's rt: the browser's size tags)
        for (auto& f : az::factoryPresets())
        {
            AzimothProcessor p; p.setParam ("link", 0); p.prepareToPlay (sr, 512); p.loadPreset (az::nameOf (f)); p.tickLink();
            juce::AudioBuffer<float> b (2, 512); b.clear(); juce::MidiBuffer m; for (int i = 0; i < 4; ++i) { p.processBlock (b, m); b.clear(); }
            std::printf ("%s\t%.2f\n", az::nameOf (f).toRawUTF8(), p.roomDecay());
        }
        return 0;
    }
    if (std::getenv ("AZ_MANY") != nullptr)
    {   // a big session with every window open (AZ_MANY=14): all copies linked, audio for all of them on one thread in real time,
        // the windows on the desktop painting as they would; how busy the message thread gets, and the memory
        const int N = juce::jmax (1, juce::String (std::getenv ("AZ_MANY")).getIntValue());
        auto rss = [] { long kb = 0; juce::StringArray l; l.addLines (juce::File ("/proc/self/status").loadFileAsString()); for (auto& x : l) if (x.startsWith ("VmRSS:")) kb = x.fromFirstOccurrenceOf (":", false, false).trim().getLargeIntValue(); return kb / 1024.0; };
        std::vector<std::unique_ptr<AzimothProcessor>> P;
        for (int i = 0; i < N; ++i) { P.push_back (std::make_unique<AzimothProcessor>()); P.back()->setParam ("link", 1); P.back()->setParam ("az", -150.0f + 300.0f * i / juce::jmax (1, N - 1)); P.back()->prepareToPlay (sr, 512); }
        const double m0 = rss();
        std::atomic<bool> run { true }; std::atomic<double> audioLoad { 0 };
        std::thread audio ([&]
        {   juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; juce::Random r (1); double busy = 0, total = 0;
            while (run.load())
            {   const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (auto& p : P) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.1f * (r.nextFloat() * 2 - 1)); p->processBlock (b, m); }
                const auto dt = juce::Time::getMillisecondCounterHiRes() - t0; busy += dt; total += juce::jmax (dt, 512.0 / 48.0);
                audioLoad = busy / juce::jmax (1.0, total);
                if (dt < 512.0 / 48.0) std::this_thread::sleep_for (std::chrono::microseconds ((int) ((512.0 / 48.0 - dt) * 1000))); } });
        std::vector<std::unique_ptr<juce::AudioProcessorEditor>> E;
        for (int i = 0; i < N; ++i)
        {
            E.push_back (std::unique_ptr<juce::AudioProcessorEditor> (P[(size_t) i]->createEditor()));
            E.back()->setVisible (true);         // (offscreen: painted below by hand, every window ~30 times a second, the whole of it)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
        }
        const double m1 = rss();
        double worst = 0, sum = 0, busyMs = 0; int n = 0;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        while (juce::Time::getMillisecondCounterHiRes() - t0 < 20000)
        {
            const auto a = juce::Time::getMillisecondCounterHiRes();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
            for (auto& e : E)
            {   // as a host would: the moving views' areas only, when their window's frame rule says so (AZ_FULL=1: the whole window every frame)
                if (std::getenv ("AZ_NOPAINT") != nullptr) continue;
                if (std::getenv ("AZ_FULL") != nullptr) { (void) e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f); continue; }
                std::vector<juce::Component*> moving;
                std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { const juce::String t (typeid (*ch).name()); if (azui::shown (*ch) && (t.contains ("Stage") || t.contains ("TailStrip") || t.contains ("EqDisplay"))) moving.push_back (ch); else if (azui::shown (*ch)) find (*ch); } };
                find (*e);
                static std::map<juce::Component*, int> ticks;
                if (moving.empty() || ! azui::frameDue (*moving[0], ticks[e.get()])) continue;
                for (auto* mc : moving) (void) e->createComponentSnapshot (e->getLocalArea (mc, mc->getLocalBounds()), true, 1.0f);
            }
            const double took = juce::Time::getMillisecondCounterHiRes() - a;
            if (took < 33) juce::MessageManager::getInstance()->runDispatchLoopUntil ((int) (33 - took));
            const double over = juce::Time::getMillisecondCounterHiRes() - a - 33; worst = juce::jmax (worst, over); sum += juce::jmax (0.0, over); ++n; busyMs += took;
            if (std::getenv ("AZ_MOVE") != nullptr && n % 50 == 0) P[(size_t) (n / 50 % N)]->setParam ("az", (float) ((n * 37) % 300 - 150));   // (AZ_MOVE: someone moves a track now and then)
        }
        if (std::getenv ("AZ_PAINTPROF") != nullptr)
        {   // each part's own paint (and its children's), on its own image
            std::function<void (juce::Component&, int)> prof = [&] (juce::Component& c, int depth)
            {
                for (auto* ch : c.getChildren())
                {
                    if (! ch->isVisible() || ch->getWidth() < 2) continue;
                    juce::Image img (juce::Image::ARGB, ch->getWidth(), ch->getHeight(), true);
                    const auto t = juce::Time::getMillisecondCounterHiRes();
                    for (int k = 0; k < 5; ++k) { juce::Graphics g (img); ch->paintEntireComponent (g, true); }
                    const double ms = (juce::Time::getMillisecondCounterHiRes() - t) / 5;
                    if (ms > 0.4) std::printf ("%*s%-40s %4dx%-4d %6.2f ms%s\n", depth * 2, "", (juce::String (typeid (*ch).name()).substring (0, 38) + " " + ch->getComponentID()).toRawUTF8(), ch->getWidth(), ch->getHeight(), ms, ch->isOpaque() ? "  opaque" : "");
                    if (depth < 2 && ms > 1.0) prof (*ch, depth + 1);
                }
            };
            prof (*E[0], 0);
            {
                std::function<void (juce::Component&)> each = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { const juce::String t (typeid (*ch).name());
                    if (ch->isVisible() && (t.contains ("Stage") || t.contains ("TailStrip") || t.contains ("EqDisplay")))
                    {   const auto area = E[0]->getLocalArea (ch, ch->getLocalBounds());
                        auto t0 = juce::Time::getMillisecondCounterHiRes();
                        for (int k = 0; k < 5; ++k) (void) E[0]->createComponentSnapshot (area, true, 1.0f);
                        std::printf ("region repaint %s %s: %.2f ms\n", t.toRawUTF8(), area.toString().toRawUTF8(), (juce::Time::getMillisecondCounterHiRes() - t0) / 5);
                    } else each (*ch); } };
                each (*E[0]);
            }
            if (auto* mainC = E[0]->getChildComponent (0))
            {
                juce::Image img (juce::Image::ARGB, mainC->getWidth(), mainC->getHeight(), true);
                auto t = juce::Time::getMillisecondCounterHiRes();
                for (int k = 0; k < 5; ++k) { juce::Graphics g (img); mainC->paint (g); }
                std::printf ("Main's own paint (no children): %.2f ms\n", (juce::Time::getMillisecondCounterHiRes() - t) / 5);
                for (auto* ch : mainC->getChildren())
                {
                    if (! ch->isVisible() || ch->getWidth() < 100) continue;
                    t = juce::Time::getMillisecondCounterHiRes();
                    for (int k = 0; k < 5; ++k) { juce::Graphics g (img); g.reduceClipRegion (ch->getBounds()); mainC->paint (g); }
                    std::printf ("  Main's paint clipped to %s %s: %.2f ms\n", typeid (*ch).name(), ch->getBounds().toString().toRawUTF8(), (juce::Time::getMillisecondCounterHiRes() - t) / 5);
                }
            }
        }
        // what one window's full paint costs
        const auto a = juce::Time::getMillisecondCounterHiRes();
        for (int k = 0; k < 5; ++k) (void) E[0]->createComponentSnapshot (E[0]->getLocalBounds(), true, 1.0f);
        const double paintMs = (juce::Time::getMillisecondCounterHiRes() - a) / 5;
        std::printf ("MANY %d: memory %.0f MB with no windows, %.0f MB with them (%.1f MB a window); a 33 ms frame late by %.1f ms on average (worst %.0f); message thread %.0f %% busy; one window's full paint %.1f ms; audio thread %.0f %% busy\n",
                     N, m0, m1, (m1 - m0) / N, sum / juce::jmax (1, n), worst, 100 * busyMs / juce::jmax (1.0, juce::Time::getMillisecondCounterHiRes() - t0), paintMs, 100 * audioLoad.load());
        E.clear(); run = false; audio.join();
        return 0;
    }
    if (std::getenv ("AZ_LIFECYCLE") != nullptr)
    {   // the editor's life as FL Studio leads it (AZ_LIFECYCLE=1; run it under AddressSanitizer too): audio on its own thread the whole time; the editor open on the desktop in CLASSIC, a
        // preset, PLACE, the azimuth moved, the editor closed and opened again, over and over
        AzimothProcessor p; p.setParam ("link", 1); p.prepareToPlay (sr, 512);
        AzimothProcessor other; other.setParam ("link", 1); other.prepareToPlay (sr, 512);     // a second track in the room
        std::atomic<bool> run { true };
        std::thread audio ([&]
        {   juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; juce::Random r (1);
            while (run.load())
            {   for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.1f * (r.nextFloat() * 2 - 1));
                p.processBlock (b, m); other.processBlock (b, m);
                std::this_thread::sleep_for (std::chrono::milliseconds (2)); } });
        auto pump = [&] (int ms) { for (int t = 0; t < ms; t += 20) { other.tickLink(); juce::MessageManager::getInstance()->runDispatchLoopUntil (20); } };
        const auto& F = az::factoryPresets();
        for (int it = 0; it < 40; ++it)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            ed->setVisible (true); pump (150); (void) ed->createComponentSnapshot (ed->getLocalBounds());
            p.setParam ("place", 1); pump (120);
            p.loadPreset (az::nameOf (F[(size_t) ((it * 7) % (int) F.size())])); pump (120);
            if (it % 3 == 0) { ed.reset(); pump (60); ed.reset (p.createEditor()); ed->setVisible (true); pump (100); (void) ed->createComponentSnapshot (ed->getLocalBounds()); }
            p.setParam ("place", 0); pump (120);
            for (float a : { -60.0f, 30.0f, 120.0f, -150.0f }) { p.setParam ("az", a); pump (40); (void) ed->createComponentSnapshot (ed->getLocalBounds()); }
            if (it % 2 == 0) { ed->setVisible (false); pump (60); ed->setVisible (true); pump (60); }   // "minimised", back
            ed.reset(); pump (80);
            std::printf ("round %d ok (az %.0f)\n", it, p.param ("az"));
        }
        run = false; audio.join();
        std::printf ("LIFECYCLE DONE\n");
        return 0;
    }
    // ---------------------------------------------------------------- the link
    std::vector<std::unique_ptr<AzimothProcessor>> P;
    for (int i = 0; i < 4; ++i) { P.push_back (std::make_unique<AzimothProcessor>()); P.back()->prepareToPlay (sr, 512); }
    auto tickAll = [&] { for (auto& p : P) if (p) p->tickLink(); };
    // A, B, C in ROOM 1, D in ROOM 2
    P[3]->setParam ("link", 2);
    P[3]->setParam ("decay", 5.0f);
    tickAll(); tickAll();
    check (P[0]->slot() >= 0 && P[3]->slot() >= 0, "every copy has a slot on the board");
    check (az::Board::get().others (1, P[0]->slot()) == 2, "ROOM 1 sees 2 other copies (" + juce::String (az::Board::get().others (1, P[0]->slot())) + ")");

    P[0]->setParam ("decay", 3.0f); P[0]->setParam ("mode", az::Chamber); P[0]->setParam ("walls", 1 + az::Brick);
    tickAll(); tickAll();
    check (approx (P[1]->param ("decay"), 3.0f, 0.01f) && approx (P[2]->param ("decay"), 3.0f, 0.01f), "decay set on A: B and C follow");
    check ((int) P[1]->param ("mode") == az::Chamber && (int) P[2]->param ("walls") == 1 + az::Brick, "mode and walls follow too");
    check (approx (P[3]->param ("decay"), 5.0f, 0.01f) && (int) P[3]->param ("mode") == az::Hall, "D in ROOM 2 keeps its own room");
    check (approx (P[1]->param ("az"), 0.0f) && approx (P[1]->param ("dist"), 0.5f, 0.01f), "position stays per track (not shared; distance starts at 0.5 m)");

    P[2]->setParam ("width", 60.0f); tickAll(); tickAll();
    check (approx (P[0]->param ("width"), 60.0f, 0.5f) && approx (P[1]->param ("width"), 60.0f, 0.5f), "a change on C goes to A and B");

    // D joins ROOM 1: a room in use keeps its settings
    P[3]->setParam ("link", 1); tickAll(); tickAll();
    check (approx (P[3]->param ("decay"), 3.0f, 0.01f) && (int) P[3]->param ("mode") == az::Chamber, "D joins ROOM 1 and takes its room (not its old one)");
    check (approx (P[0]->param ("decay"), 3.0f, 0.01f), "the room isn't overwritten by the copy that joins");

    // a move asked from another copy's stage
    auto& B = az::Board::get();
    B.slots[(size_t) P[2]->slot()].reqAz = 90.0f; B.slots[(size_t) P[2]->slot()].reqDist = 6.0f;
    tickAll();
    check (approx (P[2]->param ("az"), 90.0f, 0.1f) && approx (P[2]->param ("dist"), 6.0f, 0.05f), "a drag from another copy moves C (az 90, 6 m)");
    check (approx (B.slots[(size_t) P[2]->slot()].az.load(), 90.0f, 0.1f), "C publishes its new position");

    // OFF: unlinked
    P[1]->setParam ("link", 0); tickAll();
    P[0]->setParam ("decay", 1.5f); tickAll(); tickAll();
    check (approx (P[1]->param ("decay"), 3.0f, 0.01f) && approx (P[3]->param ("decay"), 1.5f, 0.01f), "B set to OFF ignores the room; D still follows");

    // a copy that goes away: no longer counted
    const int before = B.others (1, P[0]->slot());
    P[3].reset(); tickAll();
    check (B.others (1, P[0]->slot()) == before - 1, "a removed copy leaves the room");

    // a saved session reloads: the copy rejoins and a room in use wins
    {
        juce::MemoryBlock st; P[2]->getStateInformation (st);
        auto fresh = std::make_unique<AzimothProcessor>(); fresh->prepareToPlay (sr, 512);
        fresh->setStateInformation (st.getData(), (int) st.getSize());
        fresh->tickLink();
        check (approx (fresh->param ("az"), 90.0f, 0.1f) && approx (fresh->param ("decay"), 1.5f, 0.01f), "state restores position and rejoins the room");
    }

    // automation on one copy every block (a sweep): the others track it
    for (int k = 0; k < 20; ++k) { P[0]->setParam ("size", 0.8f + 0.02f * k); tickAll(); }
    tickAll();
    check (approx (P[2]->param ("size"), P[0]->param ("size"), 0.01f), "an automated sweep on A is followed by C");
    P[2]->setParam ("eco", 1); tickAll(); tickAll();
    check (P[0]->param ("eco") > 0.5f && P[1]->param ("eco") < 0.5f, "ECO on one linked track (C) switches the whole room to ECO (A follows; B, not linked, keeps its own)");
    P[0]->setParam ("eco", 0); tickAll(); tickAll();
    check (P[2]->param ("eco") < 0.5f, "and off again from another (A turns it off, C follows)");
    P.clear();

    // a big linked session in a host that echoes every parameter change back a hair off (as FL Studio does): one change
    // on one track must settle in a tick or two, not bounce between the copies for ever
    {
        struct Echo : juce::AudioProcessorParameter::Listener
        {
            std::vector<std::pair<juce::AudioProcessorParameter*, float>> due; bool echoing = false;
            juce::AudioProcessor* proc = nullptr;
            void parameterValueChanged (int i, float v) override { if (! echoing) due.push_back ({ proc->getParameters()[i], v }); }
            void parameterGestureChanged (int, bool) override {}
            void flush()
            {
                echoing = true;
                for (auto& [p, v] : due) { p->setValue (juce::jlimit (0.0f, 1.0f, v + (v < 0.5f ? 3e-7f : -3e-7f))); p->sendValueChangedMessageToListeners (p->getValue()); }
                due.clear(); echoing = false;
            }
        };
        const int N = 16;
        std::vector<std::unique_ptr<AzimothProcessor>> S; std::vector<std::unique_ptr<Echo>> E;
        for (int i = 0; i < N; ++i)
        {
            S.push_back (std::make_unique<AzimothProcessor>()); S.back()->setParam ("link", 3);
            S.back()->setParam ("az", -150.0f + 20.0f * i); S.back()->prepareToPlay (sr, 512);
            E.push_back (std::make_unique<Echo>()); E.back()->proc = S.back().get();
            for (auto* prm : S.back()->getParameters()) prm->addListener (E.back().get());
        }
        auto round = [&] { for (auto& p : S) p->tickLink(); for (auto& e : E) e->flush(); };
        for (int k = 0; k < 6; ++k) round();
        auto& rec = B.rooms[3];
        const int v0 = rec.version.load(); int r0 = 0; for (auto& p : S) r0 += p->coreRebuilds();
        S[5]->setParam ("decay", 2.2f);
        for (int k = 0; k < 30; ++k) round();
        int r1 = 0; for (auto& p : S) r1 += p->coreRebuilds();
        const int pubs = rec.version.load() - v0, rebuilds = r1 - r0;
        bool same = true; for (auto& p : S) same &= approx (p->param ("decay"), 2.2f, 0.01f);
        check (same && pubs <= 2 && rebuilds <= 2 * N, juce::String::formatted ("%d linked copies, host echoes: one change settles (%d publishes, %d room rebuilds in 30 ticks)", N, pubs, rebuilds));
        for (auto& p : S) for (auto* prm : p->getParameters()) prm->removeListener (E[(size_t) (&p - &S[0])].get());
    }

    // typed values (double-click a knob's value) and a preset that sets the track's SEND
    {
        float v = 0; bool ok = true;
        ok &= Knob::parseTyped ("1.2k", "Hz", v) && approx (v, 1200.0f);
        ok &= Knob::parseTyped ("-16 dB", "dB", v) && approx (v, -16.0f);
        ok &= Knob::parseTyped (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "4.5")), "dB", v) && approx (v, -4.5f);
        ok &= Knob::parseTyped ("350 ms", "s", v) && approx (v, 0.35f);
        ok &= Knob::parseTyped ("2.4 s", "ms", v) && approx (v, 2400.0f);
        ok &= Knob::parseTyped ("40 %", "%", v) && approx (v, 40.0f);
        ok &= ! Knob::parseTyped ("loud", "dB", v);
        check (ok, "typed values: 1.2k, -16 dB, a typographic minus, 350 ms into seconds, 2.4 s into ms, 40 %; words refused");
        AzimothProcessor q; q.setParam ("link", 0); q.setParam ("send", -3);
        q.loadPreset (juce::String (juce::CharPointer_UTF8 ("MICS \xc2\xb7 STONE STAIRWELL DRUMS")));
        check (approx (q.param ("rlevel"), -16.0f, 0.01f) && approx (q.param ("send"), -3.0f, 0.01f), "STONE STAIRWELL DRUMS comes in 16 dB down (its LEVEL), the track's SEND kept");
        q.loadPreset (juce::String (juce::CharPointer_UTF8 ("MICS \xc2\xb7 ECHO CHAMBER")));
        check (approx (q.param ("rlevel"), -6.0f, 0.01f) && approx (q.param ("send"), -3.0f, 0.01f), "ECHO CHAMBER comes in 6 dB down (its LEVEL), the track's SEND kept");
    }

    // ---------------------------------------------------------------- audio
    juce::AudioBuffer<float> imp (1, (int) (0.1 * sr)); imp.clear(); imp.setSample (0, 100, 1.0f);
    {   // direction: a source on the right comes in louder on the right
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Room); p.setParam ("az", 60); p.setParam ("dist", 2); p.prepareToPlay (sr, 512); p.tickLink();
        p.prepareToPlay (sr, 512);
        auto o = render (p, imp, 1.0, sr);
        const int w = (int) (0.0095 * sr);    // the direct sound (2 m: arrives at 5.8 ms), before the first reflection
        const double l = rmsDb (o, 0, 0, w), r = rmsDb (o, 1, 0, w);
        check (r - l > 6, juce::String::formatted ("az +60: direct sound %.1f dB louder on the right", r - l));
        p.setParam ("az", -60); p.prepareToPlay (sr, 512);
        o = render (p, imp, 1.0, sr);
        check (rmsDb (o, 0, 0, (int) (0.0095 * sr)) - rmsDb (o, 1, 0, (int) (0.0095 * sr)) > 6, "az -60: left louder");
        // straight across while playing (no prepare): -90 to +90 must swing round, not stay where it was
        p.setParam ("az", -90); p.prepareToPlay (sr, 512); { juce::AudioBuffer<float> z (1, 4800); z.clear(); render (p, z, 0.0, sr); }
        p.setParam ("az", 90); { juce::AudioBuffer<float> z (1, 9600); z.clear(); render (p, z, 0.0, sr); }
        o = render (p, imp, 0.2, sr);
        const double across = rmsDb (o, 1, 0, (int) (0.0095 * sr)) - rmsDb (o, 0, 0, (int) (0.0095 * sr));
        check (across > 6, juce::String::formatted ("az -90 -> +90 while playing: 0.2 s later the right is %.1f dB louder", across));
    }
    for (int m = 0; m < az::kModes; ++m)
    {   // every mode: finite, a tail that ends (SWELL / REVERSE: once their convolution is built; IR: no file loaded, so only finite)
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", (float) m); p.prepareToPlay (sr, 512); p.tickLink(); p.prepareToPlay (sr, 512);
        if (m == az::SwellM || m == az::ReverseM) { for (int t = 0; t < 600 && ! p.convReady(); ++t) { juce::Thread::sleep (10); p.tickLink(); } juce::Thread::sleep (400); }
        auto o = render (p, imp, 12.0, sr);
        const double tail = rmsDb (o, 0, (int) (0.2 * sr), (int) (0.7 * sr)), end = rmsDb (o, 0, o.getNumSamples() - 4800, o.getNumSamples());
        const bool ok = m == az::IRM ? finite (o) : finite (o) && tail > -90 && end < tail - 40;
        check (ok, juce::String::formatted ("%s: finite, tail %.0f dB, end %.0f dB", az::modeName (m), tail, end));
    }
    {   // the room changes while audio runs: no click (crossfade), and a fast orbit stays smooth
        AzimothProcessor p; p.setParam ("link", 0); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> sine (1, (int) (4 * sr));
        for (int i = 0; i < sine.getNumSamples(); ++i) sine.setSample (0, i, 0.3f * (float) std::sin (2 * az::PI * 220 * i / sr));
        int k0 = -1;
        auto o = render (p, sine, 0.5, sr, [&] (int k)
        {
            p.setParam ("az", (float) std::fmod (k * 6.0, 360.0) - 180.0f);       // a full turn every 60 blocks (0.64 s)
            if (k == 150) { p.setParam ("mode", az::Chamber); p.setParam ("walls", 1 + az::Glass); p.tickLink(); k0 = k; }
            if (k == 250) { p.setParam ("size", 1.6f); p.tickLink(); }
        });
        double worst = 0; int at = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = (int) (0.05 * sr); i < (int) (4 * sr); ++i)     // (from 50 ms: the sine's own start is a step)
            {   // second difference: a click jumps out of a 220 Hz sine
                const double d2 = std::abs (o.getSample (c, i) - 2 * o.getSample (c, i - 1) + o.getSample (c, i - 2));
                if (d2 > worst) { worst = d2; at = i; }
            }
        check (finite (o) && worst < 0.008, juce::String::formatted ("room changes and a fast orbit: no clicks (worst step %.4f at %.2f s)", worst, at / sr));
        save (outDir.getChildFile ("orbit_roomchange.wav"), o, sr);
        juce::ignoreUnused (k0);
    }

    // ---------------------------------------------------------------- the EQs
    {   // decay EQ: high x2 rings longer up top, low x0.5 shorter down low; the display's curve says the same
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Hall); p.prepareToPlay (sr, 512);
        const float hiBefore = p.decayAt (az::kCurve - 12), loBefore = p.decayAt (10);
        auto t60 = [&] (AzimothProcessor& q, double f)
        {   // the decay time in a band around f: Schroeder backward integral, -5 to -25 dB, x3
            auto o = render (q, imp, 12.0, sr);
            juce::dsp::IIR::Filter<float> a, b; a.coefficients = b.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, f, 2.0);
            const int n = o.getNumSamples(); std::vector<double> e ((size_t) n); double acc = 0;
            for (int i = 0; i < n; ++i) { const float y = b.processSample (a.processSample (o.getSample (0, i))); e[(size_t) i] = (double) y * y; }
            for (int i = n - 1; i >= 0; --i) { acc += e[(size_t) i]; e[(size_t) i] = acc; }
            int i5 = -1, i25 = -1;
            for (int i = 0; i < n; ++i) { const double db = 10 * std::log10 (e[(size_t) i] / e[0]); if (i5 < 0 && db < -5) i5 = i; if (db < -25) { i25 = i; break; } }
            return i25 > 0 ? 3.0 * (i25 - i5) / sr : 99.0;
        };
        const double hi0 = t60 (p, 6000), lo0 = t60 (p, 80);
        p.setParam ("d3m", 200); p.setParam ("d1m", 50); p.prepareToPlay (sr, 512);
        const double hi1 = t60 (p, 6000), lo1 = t60 (p, 80);
        check (hi1 > hi0 * 1.5 && lo1 < lo0 * 0.7, juce::String::formatted ("decay EQ: 6 kHz rings %.2f -> %.2f s, 80 Hz %.2f -> %.2f s", hi0, hi1, lo0, lo1));
        check (p.decayAt (az::kCurve - 12) > hiBefore * 1.6f && p.decayAt (10) < loBefore * 0.65f,
               juce::String::formatted ("decay curve: %.2f -> %.2f s up top, %.2f -> %.2f s down low", hiBefore, p.decayAt (az::kCurve - 12), loBefore, p.decayAt (10)));
        // everything at x4, overlapping: still dies away
        for (int i = 1; i <= 6; ++i) { const juce::String id = "d" + juce::String (i); p.setParam (id + "on", 1); p.setParam (id + "m", 400); p.setParam (id + "f", 700.0f + 100 * i); p.setParam (id + "q", 0.3f); }
        p.setParam ("bright", 100); p.prepareToPlay (sr, 512);
        auto o = render (p, imp, 40.0, sr);
        const double t1 = rmsDb (o, 0, (int) (1 * sr), (int) (2 * sr)), tEnd = rmsDb (o, 0, o.getNumSamples() - 9600, o.getNumSamples());
        check (finite (o) && tEnd < t1 - 30, juce::String::formatted ("all 6 decay dots at x4 overlapping, brightness +100: still dies away (%.0f -> %.0f dB)", t1, tEnd));
    }
    {   // reverb EQ: a high cut at 2 kHz takes the top off the reverb, not the dry sound
        juce::AudioBuffer<float> noise (1, (int) sr); juce::Random rnd (3);
        for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (0, i, rnd.nextFloat() * 0.5f - 0.25f);
        auto top = [&] (const juce::AudioBuffer<float>& b)
        {
            juce::dsp::IIR::Filter<float> hp; hp.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, 8000);
            double e = 0; for (int i = 0; i < b.getNumSamples(); ++i) { const float y = hp.processSample (b.getSample (0, i)); if (i > sr * 1.05) e += y * y; }
            return 10 * std::log10 (e + 1e-20);
        };
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Room); p.prepareToPlay (sr, 512);
        const double a = top (render (p, noise, 0.8, sr));
        p.setParam ("hicut", 2000); p.prepareToPlay (sr, 512);
        const double b = top (render (p, noise, 0.8, sr));
        check (b < a - 15, juce::String::formatted ("high cut 2 kHz: the reverb above 8 kHz drops %.1f dB", a - b));
    }
    {   // the EQ pools: dots added and removed; brightness brightens the reverb
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Hall); p.prepareToPlay (sr, 512);
        EqDisplay view (p);
        const int before = (int) view.dots().size();
        bool ok = true;
        for (int i = 0; i < 3; ++i) ok = ok && view.addDot (0, 500.0 + 300 * i);
        check (ok && ! view.addDot (0, 9000) && (int) view.dots().size() == before + 3, "decay dots: 3 more added, the 7th refused (pool of 6)");
        for (int i = 0; i < 5; ++i) view.addDot (1, 200.0 * (i + 1), 2.0f);
        check (! view.addDot (1, 9000), "EQ dots: pool of 8 fills up");
        view.removeDot ({ 1, 4 });
        check (p.param ("p5on") < 0.5f && view.addDot (1, 3000, -3.0f) && p.param ("p5on") > 0.5f, "a removed dot frees its band for the next one");
        juce::AudioBuffer<float> noise (1, (int) sr); juce::Random rnd (5);
        for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (0, i, rnd.nextFloat() * 0.5f - 0.25f);
        auto top = [&] (const juce::AudioBuffer<float>& b)
        {
            juce::dsp::IIR::Filter<float> hp; hp.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, 6000);
            double e = 0; for (int i = 0; i < b.getNumSamples(); ++i) { const float y = hp.processSample (b.getSample (0, i)); if (i > sr * 1.1) e += y * y; }
            return 10 * std::log10 (e + 1e-20);
        };
        AzimothProcessor q; q.setParam ("link", 0); q.setParam ("mode", az::Hall); q.prepareToPlay (sr, 512);
        const double a = top (render (q, noise, 1.5, sr));
        q.setParam ("bright", 100); q.prepareToPlay (sr, 512);
        const double b = top (render (q, noise, 1.5, sr));
        check (b > a + 6, juce::String::formatted ("brightness +100: the reverb's top end %+.1f dB", b - a));
    }
    {   // the window, with sound going through and two more tracks linked into the room
        AzimothProcessor p; p.setParam ("link", 3); p.setParam ("mode", az::Hall); p.setParam ("walls", 1 + az::Brick);
        p.setParam ("az", 32); p.setParam ("el", 10); p.setParam ("dist", 3.4f); p.setParam ("send", -6); p.setParam ("duck", 40); p.setParam ("heat", 12);
        p.setParam ("d3m", 60); p.setParam ("d1m", 140); p.setParam ("d2f", 600); p.setParam ("d2m", 130);
        p.setParam ("d4on", 1); p.setParam ("d4f", 3000); p.setParam ("d4m", 80);
        p.setParam ("lowcut", 90); p.setParam ("p2g", -4.5f); p.setParam ("p2f", 600); p.setParam ("p3g", 2.0f); p.setParam ("hicut", 14000);
        p.setParam ("p4on", 1); p.setParam ("p4f", 2800); p.setParam ("p4g", 3.0f); p.setParam ("p4q", 1.6f); p.setParam ("bright", 20);
        juce::AudioProcessor::TrackProperties tp; tp.name = "Vocal"; p.updateTrackProperties (tp);
        AzimothProcessor kick, pad, snare;
        struct O { AzimothProcessor* q; const char* name; float az, dist; } others[] = { { &kick, "Kick", 0, 2.2f }, { &pad, "Pad L", -70, 5.5f }, { &snare, "Snare", -25, 3.6f } };
        for (auto& o : others) { o.q->setParam ("link", 3); o.q->setParam ("az", o.az); o.q->setParam ("dist", o.dist); juce::AudioProcessor::TrackProperties t; t.name = o.name; o.q->updateTrackProperties (t); }
        p.prepareToPlay (sr, 512);
        for (int i = 0; i < 3; ++i) { p.tickLink(); for (auto& o : others) o.q->tickLink(); }
        auto vocal = load (juce::File ("/tmp/shr/vocal.wav")), drums = load (juce::File ("/tmp/shr/drums.wav"));
        juce::AudioBuffer<float> mix (2, juce::jmin (vocal.getNumSamples(), drums.getNumSamples()));
        for (int c = 0; c < 2; ++c) { mix.copyFrom (c, 0, vocal, c, 0, mix.getNumSamples()); mix.addFrom (c, 0, drums, c, 0, mix.getNumSamples(), 0.7f); }
        std::unique_ptr<AzimothEditor> ed (dynamic_cast<AzimothEditor*> (p.createEditor()));
        juce::MidiBuffer m;
        const int start = (int) (1.0 * sr);
        for (int s = start, k = 0; s < start + (int) (4.2 * sr); s += 512, ++k)
        {
            juce::AudioBuffer<float> blk (2, 512);
            for (int c = 0; c < 2; ++c) blk.copyFrom (c, 0, mix, c, s, 512);
            p.processBlock (blk, m);
            if (k % 3 == 0) ed->refreshAnalysers();
            if (k % 8 == 0) { p.tickLink(); for (auto& o : others) o.q->tickLink(); }
        }
        auto shot = [&] (const char* name)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            for (float scale : { 1.0f, 2.0f })
            {
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
                juce::FileOutputStream os (outDir.getChildFile (juce::String (name) + (scale > 1 ? "@2x.png" : ".png"))); os.setPosition (0); os.truncate();
                juce::PNGImageFormat().writeImageToStream (img, os);
            }
        };
        shot ("window");
        if (std::getenv ("AZ_DUMP") != nullptr)
        {   // every visible part's place in the window and what it says (for the manual's numbered picture)
            std::function<void (juce::Component&, int)> dump = [&] (juce::Component& c, int depth)
            {
                for (auto* ch : c.getChildren())
                {
                    if (! ch->isVisible() || ch->getWidth() < 6) continue;
                    juce::String label;
                    if (auto* b = dynamic_cast<juce::Button*> (ch)) label = b->getButtonText();
                    else if (auto* k = dynamic_cast<Knob*> (ch)) label = "KNOB " + k->getTitle();
                    else if (auto* cb = dynamic_cast<juce::ComboBox*> (ch)) label = "COMBO " + cb->getText();
                    const auto r = ed->getLocalArea (ch, ch->getLocalBounds());
                    std::printf ("DUMP %d %s %s | %s\n", depth, juce::String (typeid (*ch).name()).getLastCharacters (24).toRawUTF8(), r.toString().toRawUTF8(), label.toRawUTF8());
                    if (depth < 4) dump (*ch, depth + 1);
                }
            };
            dump (*ed, 0);
        }
        {   // double-click a value: type it (one small knob, one big one)
            std::vector<Knob*> ks;
            std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { if (auto* k = dynamic_cast<Knob*> (ch)) if (k->isVisible() && k->getParentComponent()->isVisible()) ks.push_back (k); find (*ch); } };
            find (*ed);
            Knob* small = nullptr; Knob* bigK = nullptr;
            for (auto* k : ks) { if (k->big && bigK == nullptr) bigK = k; if (! k->big && small == nullptr) small = k; }
            if (small != nullptr) small->startTyping();
            if (bigK != nullptr) bigK->startTyping();
            shot ("window_typing");
            check (small != nullptr && bigK != nullptr, "typing a value: a small and a big knob open their text box (window_typing.png)");
            for (auto* k : { small, bigK }) if (k != nullptr) k->endTyping();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }
        ed->editTrackForTest (kick.slot()); ed->toggleTracksForTest(); shot ("window_tracks");
        check (ed->editingSlotForTest() == kick.slot(), "another linked track picked for editing");
        ed->editTrackForTest (-1); ed->toggleTracksForTest();
        ed->openEq (true); ed->refreshAnalysers(); shot ("window_eq");
        check (true, "window drawn (window.png, window_eq.png)");
        ed->openEq (false);
        ed->openBrowserForTest(); ed->browserForTest().setSearchForTest ("vocal"); shot ("window_presets");
        const int vocals = ed->browserForTest().shownCount();
        ed->browserForTest().setSearchForTest ("", "PLATE"); const int plates = ed->browserForTest().shownCount();
        ed->browserForTest().setSearchForTest ("dark", "HALL"); const int darkHalls = ed->browserForTest().shownCount();
        check (vocals >= 9 && plates == 4 && darkHalls >= 1, juce::String::formatted ("preset browser: 'vocal' finds %d, tag PLATE %d, 'dark' in HALL %d", vocals, plates, darkHalls));
        {   // sizes: every factory preset has one of the four; PREV / NEXT keep to the browser's category
            int n[4] = {}; const char* sz[] = { "SMALL", "MEDIUM", "LARGE", "VERY LARGE" };
            for (int i = 0; i < 4; ++i) { ed->browserForTest().setSearchForTest ("", sz[i]); n[i] = ed->browserForTest().shownCount(); }
            check (n[0] > 0 && n[1] > 0 && n[2] > 0 && n[3] > 0 && n[0] + n[1] + n[2] + n[3] >= (int) az::factoryPresets().size(),
                   juce::String::formatted ("size tags: SMALL %d, MEDIUM %d, LARGE %d, VERY LARGE %d", n[0], n[1], n[2], n[3]));
            ed->browserForTest().setSearchForTest ("", "PLATE"); ed->browserForTest().close();
            const juce::String gold (juce::CharPointer_UTF8 ("PLATE \xc2\xb7 GOLD"));
            check (p.loadPreset (gold), "PLATE GOLD loads by name"); juce::StringArray seen;
            for (int i = 0; i < 4; ++i) { ed->stepPresetForTest (1); seen.add (p.presetName()); }
            bool plates = true; for (auto& s : seen) plates = plates && s.startsWith ("PLATE");
            ed->stepPresetForTest (-1);
            check (plates && seen[3] == gold && seen[0] != gold && p.presetName() == seen[2] && p.browseTag() == "PLATE",
                   "NEXT / PREV step through the browser's category (PLATE: " + seen.joinIntoString (", ") + ")");
            p.setBrowseTag ("ALL");
        }
        p.setParam ("place", 1); p.setParam ("freeze", 1); p.setParam ("mod", 35); ed->applyModeForTest(); ed->refreshAnalysers(); shot ("window_classic");
        p.setParam ("place", 0); p.setParam ("freeze", 0); p.setParam ("render", 1); ed->applyModeForTest(); shot ("window_speakers");
        p.setParam ("render", 0); p.setParam ("roomUse", 1); ed->applyModeForTest(); shot ("window_early");
        p.setParam ("roomUse", 0); p.setParam ("shape", (float) az::Horseshoe); ed->applyModeForTest(); shot ("window_shape");
        p.setParam ("shape", (float) az::ShoeBox); p.setParam ("mode", (float) az::Hall); p.setParam ("lisX", 40); p.setParam ("lisY", 30); p.setParam ("lisTurn", -40); ed->applyModeForTest(); juce::MessageManager::getInstance()->runDispatchLoopUntil (2500); shot ("window_listener");
        p.setParam ("lisX", 50); p.setParam ("lisY", 42); p.setParam ("lisTurn", 0);
        p.loadPreset (juce::String (juce::CharPointer_UTF8 ("MICS \xc2\xb7 LONDON SCORING ROOM"))); p.tickLink(); ed->applyModeForTest(); ed->updateMicsForTest(); juce::MessageManager::getInstance()->runDispatchLoopUntil (2500); shot ("window_mics");
        p.setParam ("micSetup", (float) az::MicORTF); ed->updateMicsForTest(); shot ("window_mics_ortf");
        p.setParam ("micSetup", (float) az::MicAB); p.setParam ("micSpace", 1.0f); ed->updateMicsForTest(); shot ("window_mics_ab");
        p.setParam ("micSetup", (float) az::MicBlumlein); ed->updateMicsForTest(); shot ("window_mics_blumlein");
        p.loadPreset (juce::String (juce::CharPointer_UTF8 ("MICS \xc2\xb7 LONDON SCORING ROOM"))); p.setParam ("micClose", -6); p.tickLink(); ed->updateMicsForTest(); juce::MessageManager::getInstance()->runDispatchLoopUntil (2500); shot ("window_mics_positions");
        p.setParam ("micClose", -60);
        {   // 3D: the room in perspective, plain and with its materials; a shaped room; the cost of drawing it (the UI thread)
            auto timeIt = [&] { const auto t0 = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < 10; ++i) ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); return (juce::Time::getMillisecondCounterHiRes() - t0) / 10.0; };
            const double t2d = timeIt();
            ed->set3dForTest (true, false); juce::MessageManager::getInstance()->runDispatchLoopUntil (300); shot ("window_3d_mics");
            ed->set3dForTest (true, true); shot ("window_3d_materials");
            const double t3d = timeIt();
            p.setParam ("render", 0); p.loadPreset ("INIT"); p.setParam ("shape", (float) az::Horseshoe); p.setParam ("walls", (float) (az::Brick + 1)); p.setParam ("floor", (float) (az::Carpet + 1)); p.tickLink(); ed->updateMicsForTest(); ed->applyModeForTest();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (2500); shot ("window_3d_shape");
            ed->set3dForTest (true, false); p.setParam ("shape", 0); p.setParam ("walls", 0); p.setParam ("floor", 0); p.tickLink(); juce::MessageManager::getInstance()->runDispatchLoopUntil (2500); shot ("window_3d");
            ed->set3dForTest (false, false); ed->applyModeForTest();
            check (t3d < t2d * 3 + 20, juce::String::formatted ("3D view: the whole window draws in %.1f ms with materials on (2D: %.1f ms), software only", t3d, t2d));
        }
        {   // the strip's views (hover arrows / right-click drawer in the plugin), each drawn with this session's audio
            juce::AudioBuffer<float> mus (2, (int) (2 * sr)); juce::Random rn (9);
            for (int i = 0; i < mus.getNumSamples(); ++i) { const float v = (rn.nextFloat() * 2 - 1) * 0.2f * ((i / 9600) % 2 ? 1.0f : 0.1f); mus.setSample (0, i, v); mus.setSample (1, i, v * 0.8f); }
            render (p, mus, 0.0, sr);
            static const char* names[] = { "tail", "echogram", "decay", "load", "masking", "stereo" };
            for (int v = 1; v < 6; ++v) { ed->setStripViewForTest (v); juce::MessageManager::getInstance()->runDispatchLoopUntil (700); shot ((juce::String ("window_view_") + names[v]).toRawUTF8()); }
            ed->setStripViewForTest (6); p.setParam ("dlyOn", 0); juce::MessageManager::getInstance()->runDispatchLoopUntil (200); shot ("window_view_delay_off");
            p.loadDelayPreset (az::delayPresetName (az::delayPresets()[10])); render (p, mus, 0.0, sr); juce::MessageManager::getInstance()->runDispatchLoopUntil (200); shot ("window_view_delay");
            p.setParam ("dlyMode", 0); p.setParam ("dlyLink", 0); p.setParam ("dlyNoteR", 7); juce::MessageManager::getInstance()->runDispatchLoopUntil (200); shot ("window_view_delay_normal");
            p.setParam ("dlyOn", 0);
            ed->setStripViewForTest (1, true); shot ("window_view_drawer");
            p.setParam ("place", 1); ed->applyModeForTest(); ed->setStripViewForTest (1, false); shot ("window_classic_closed"); ed->openClassicStripForTest(); juce::MessageManager::getInstance()->runDispatchLoopUntil (500); shot ("window_classic_strip"); ed->openClassicStripForTest();
            p.setParam ("place", 0); ed->applyModeForTest();
            ed->setStripViewForTest (0, false);
        }
        p.setParam ("render", 0); p.loadPreset ("INIT"); p.tickLink(); ed->updateMicsForTest(); ed->applyModeForTest();
        p.loadDelayPreset (juce::String (juce::CharPointer_UTF8 ("Dub \xc2\xb7 Roots Echo"))); ed->showDelayForTest (true); shot ("window_delay");
        p.setParam ("place", 1); ed->applyModeForTest(); shot ("window_classic_delay");
        ed->showDelayForTest (false); p.setParam ("dlyOn", 0);
        p.setParam ("mode", (float) az::IRM); ed->applyModeForTest(); shot ("window_classic_ir");
        p.setParam ("place", 0); ed->applyModeForTest(); shot ("window_ir");
        p.setParam ("mode", (float) az::Hall); ed->applyModeForTest();
        p.setParam ("shape", (float) az::Dome); p.setParam ("duck", 0);
        double dw0, dl0, dh0; p.roomDims (dw0, dl0, dh0);
        p.prepareToPlay (sr, 512); auto domeA0 = render (p, imp, 3.0, sr);
        p.prepareToPlay (sr, 512); auto domeA = render (p, imp, 3.0, sr);
        ed->setEditingForTest (true); shot ("window_edit_dome");

        double dw1, dl1, dh1; p.roomDims (dw1, dl1, dh1);
        p.prepareToPlay (sr, 512); auto domeB = render (p, imp, 3.0, sr);
        check (std::abs (rmsDb (domeA0, 0, 0, (int) (0.08 * sr)) - rmsDb (domeA, 0, 0, (int) (0.08 * sr))) < 0.05, "a fresh start sounds the same each time (nothing of the last run leaks in)");
        const double eA = rmsDb (domeA, 0, 0, (int) (0.08 * sr)), eB = rmsDb (domeB, 0, 0, (int) (0.08 * sr));
        const double lA = rmsDb (domeA, 0, (int) (0.3 * sr), (int) (2.0 * sr)), lB = rmsDb (domeB, 0, (int) (0.3 * sr), (int) (2.0 * sr));
        check (approx ((float) dw1, (float) dw0, 0.01f) && approx ((float) dl1, (float) dl0, 0.01f) && approx ((float) dh1, (float) dh0, 0.01f) && std::abs (eA - eB) < 0.5 && std::abs (lA - lB) < 0.5,
               juce::String::formatted ("EDIT on the DOME keeps its box (%.1f x %.1f x %.1f m) and its sound (early %+.2f dB, late %+.2f dB)", dw1, dl1, dh1, eB - eA, lB - lA));
        check ((int) p.param ("shape") == az::Custom && p.customOutline().pts.size() == 4, "EDIT on the DOME gives 4 corners and 4 curves");
        ed->setEditingForTest (false);
        p.setParam ("shape", (float) az::LShape); shot ("window_lshape");
        ed->setEditingForTest (true);
        { auto o = p.customOutline(); o.mats[1] = az::Glass; o.bends = o.bendsOr0(); o.bends[0] = -0.12f; o.bends[2] = 0.2f; check (p.setCustomOutline (o), "a drawing with two curved walls is taken"); }
        shot ("window_edit");
        check ((int) p.param ("shape") == az::Custom && p.customOutline().pts.size() == 6, "EDIT on the L-SHAPE copies it into CUSTOM (6 corners)");
        ed->setEditingForTest (false);
        p.setParam ("shape", 0); ed->applyModeForTest();
        ed->setSize (960, 615);
        check (ed->getWidth() == 960, "window scales down to 75 %");
    }

    {   // KEEP LEVEL: the direct sound as loud at 10 m as at 0.5 m; off, it drops with distance
        auto directDb = [&] (float dist, bool keep)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Hall); p.setParam ("send", -60); p.setParam ("dist", dist); p.setParam ("keepLevel", keep ? 1.0f : 0.0f);
            p.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> sine (1, (int) (1.5 * sr));
            for (int i = 0; i < sine.getNumSamples(); ++i) sine.setSample (0, i, 0.25f * (float) std::sin (2 * az::PI * 300 * i / sr));
            auto o = render (p, sine, 0.0, sr);
            return 0.5 * (rmsDb (o, 0, (int) (0.8 * sr), (int) (1.4 * sr)) + rmsDb (o, 1, (int) (0.8 * sr), (int) (1.4 * sr)));
        };
        const double n05 = directDb (0.5f, true), n10 = directDb (10, true), f05 = directDb (0.5f, false), f10 = directDb (10, false);
        check (std::abs (n10 - n05) < 3.0 && f05 - f10 > 15, juce::String::formatted ("KEEP LEVEL: 0.5 m -> 10 m changes %+.1f dB (off: %+.1f dB)", n10 - n05, f10 - f05));
    }
    {   // presets: every factory preset loads, plays (finite, a tail that ends), and a linked track follows it
        AzimothProcessor a, b; a.setParam ("link", 4); b.setParam ("link", 4);
        a.prepareToPlay (sr, 512); b.prepareToPlay (sr, 512);
        a.tickLink(); b.tickLink(); a.tickLink(); b.tickLink();
        int ok = 0, n = 0; juce::String bad;
        for (auto& f : az::factoryPresets())
        {
            ++n;
            const float az0 = a.param ("az"), d0 = a.param ("dist");
            a.loadPreset (az::nameOf (f)); a.tickLink(); b.tickLink(); b.tickLink();
            a.prepareToPlay (sr, 512);
            auto o = render (a, imp, 9.0, sr);
            const double end = rmsDb (o, 0, o.getNumSamples() - 4800, o.getNumSamples());
            const bool follows = (int) b.param ("mode") == f.mode && approx (b.param ("decay"), f.decay, 0.01f);
            if (finite (o) && end < -80 && follows && a.param ("az") == az0 && a.param ("dist") == d0) ++ok;
            else bad << az::nameOf (f) << juce::String::formatted (" [fol %d a%d b%d m%d d%.2f/%.2f] ", (int) follows, (int) a.param ("mode"), (int) b.param ("mode"), f.mode, b.param ("decay"), f.decay);
        }
        check (ok == n, juce::String (ok) + " of " + juce::String (n) + " factory presets load, play and reach the linked track " + bad);
        check (a.saveUserPreset ("Test room") && a.presetNames().contains ("Test room") && a.loadPreset ("Test room"), "a user preset saves and loads");
        az::userPresetDir().getChildFile ("Test room.azpreset").deleteFile();
    }

    // ---------------------------------------------------------------- a band in one room
    // three tracks, three copies, ROOM 1. The room is set on the drums copy only; the others follow through the link.
    {
        struct T { const char* file; float az, el, dist, send; };
        const T tracks[] = { { "drums", -25, 0, 5.5f, 0 }, { "bass", 15, 0, 3.5f, -6 }, { "vocal", 0, 5, 2.0f, -2 } };
        std::vector<std::unique_ptr<AzimothProcessor>> band;
        std::vector<juce::AudioBuffer<float>> ins;
        int len = 0;
        for (auto& t : tracks)
        {
            ins.push_back (load (juce::File ("/tmp/shr").getChildFile (juce::String (t.file) + ".wav")));
            len = juce::jmax (len, ins.back().getNumSamples());
            band.push_back (std::make_unique<AzimothProcessor>());
            auto& p = *band.back();
            p.setParam ("az", t.az); p.setParam ("el", t.el); p.setParam ("dist", t.dist); p.setParam ("send", t.send);
        }
        for (auto& p : band) p->tickLink();
        auto renderRoom = [&] (const char* name, std::function<void (AzimothProcessor&)> setRoom)
        {
            setRoom (*band[0]);
            for (int i = 0; i < 3; ++i) for (auto& p : band) p->tickLink();
            bool same = true;
            for (auto* id : { "mode", "decay", "walls", "floor", "size" })
                for (auto& p : band) same = same && approx (p->param (id), band[0]->param (id), 0.01f);
            check (same, juce::String (name) + ": all three tracks share the drums' room");
            juce::AudioBuffer<float> mix (2, len + (int) (3 * sr)); mix.clear();
            for (size_t i = 0; i < band.size(); ++i)
            {
                band[i]->prepareToPlay (sr, 512);
                auto o = render (*band[i], ins[i], 3.0, sr);
                for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, o, c, 0, o.getNumSamples(), 0.6f);
            }
            const float pk = mix.getMagnitude (0, mix.getNumSamples());
            if (pk > 0.98f) mix.applyGain (0.98f / pk);
            check (finite (mix), juce::String (name) + juce::String::formatted (": mix rendered (peak %.2f)", pk));
            save (outDir.getChildFile (juce::String ("band_") + name + ".wav"), mix, sr);
        };
        {   // the dry band for comparison (each stem as it is, the same 0.6 sum)
            juce::AudioBuffer<float> dry (2, len); dry.clear();
            for (auto& b : ins) for (int c = 0; c < 2; ++c) dry.addFrom (c, 0, b, juce::jmin (c, b.getNumChannels() - 1), 0, b.getNumSamples(), 0.6f);
            save (outDir.getChildFile ("band_dry.wav"), dry, sr);
        }
        renderRoom ("chamber_brick", [] (AzimothProcessor& p) { p.setParam ("mode", az::Chamber); p.setParam ("walls", 1 + az::Brick); p.setParam ("decay", 0); });
        renderRoom ("room_wood", [] (AzimothProcessor& p) { p.setParam ("mode", az::Room); p.setParam ("walls", 1 + az::Wood); p.setParam ("floor", 1 + az::Wood); p.setParam ("decay", 0); });
        renderRoom ("hall", [] (AzimothProcessor& p) { p.setParam ("mode", az::Hall); p.setParam ("walls", 0); p.setParam ("floor", 0); p.setParam ("decay", 0); });
    }


    // ---------------------------------------------------------------- 0.6: CLASSIC, SPEAKERS, surround, FREEZE, MODULATION, sidechain, undo
    auto vocal = load (juce::File ("/tmp/shr/vocal.wav"));
    if (vocal.getNumChannels() < 2) { juce::AudioBuffer<float> st (2, vocal.getNumSamples()); st.copyFrom (0, 0, vocal, 0, 0, vocal.getNumSamples()); st.copyFrom (1, 0, vocal, 0, 0, vocal.getNumSamples()); vocal = st; }
    const int vlen = juce::jmin (vocal.getNumSamples(), (int) (8 * sr));
    {   // CLASSIC: MIX 0 leaves the track untouched; MIX 100 is the reverb alone, about as loud as the track; true stereo
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("place", 1); p.setParam ("mix", 0);
        p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> v (2, vlen); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, c, 0, vlen);
        auto o = render (p, v, 0.0, sr);
        double err = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < vlen; ++i) err = std::max (err, (double) std::abs (o.getSample (c, i) - v.getSample (c, i)));
        check (err < 1e-6, juce::String::formatted ("CLASSIC, MIX 0: the track passes untouched (max diff %.1g)", err));
        p.setParam ("mix", 100); p.setParam ("roomUse", 2); p.prepareToPlay (sr, 512);
        auto byp = render (p, v, 0.0, sr); err = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < vlen; ++i) err = std::max (err, (double) std::abs (byp.getSample (c, i) - v.getSample (c, i)));
        check (err < 1e-6, "CLASSIC + DRY: the track passes untouched even at MIX 100");
        p.setParam ("roomUse", 0);
        p.setParam ("mix", 100); p.prepareToPlay (sr, 512);
        auto w = render (p, v, 3.0, sr);
        const double dryDb = 0.5 * (rmsDb (v, 0, 0, vlen) + rmsDb (v, 1, 0, vlen)), wetDb = 0.5 * (rmsDb (w, 0, 0, vlen) + rmsDb (w, 1, 0, vlen));
        check (finite (w) && std::abs (wetDb - dryDb) < 4.0, juce::String::formatted ("CLASSIC, MIX 100: the reverb %+.1f dB against the dry track", wetDb - dryDb));
        save (outDir.getChildFile ("classic_vocal_hall.wav"), w, sr);
        // true stereo: a click on the left only comes back louder on the left (the first 80 ms)
        juce::AudioBuffer<float> clickL (2, (int) sr); clickL.clear(); clickL.setSample (0, 100, 1.0f);
        p.prepareToPlay (sr, 512);
        auto cl = render (p, clickL, 0.5, sr);
        const double l = rmsDb (cl, 0, 0, (int) (0.08 * sr)), r = rmsDb (cl, 1, 0, (int) (0.08 * sr));
        check (l - r > 2.0 && r > -120, juce::String::formatted ("CLASSIC is true stereo: a left-only click's early sound %.1f dB louder left (right still gets the room)", l - r));
    }
    {   // PRE-DELAY holds back the whole room (its reflections too), not only the late tail; in PLACE the direct sound stays put
        juce::AudioBuffer<float> click (2, (int) sr); click.clear(); click.setSample (0, 100, 1.0f); click.setSample (1, 100, 1.0f);
        auto onsetMs = [&] (const juce::AudioBuffer<float>& b, int from)
        {   double pk = 0; for (int i = from; i < b.getNumSamples(); ++i) pk = std::max (pk, (double) std::abs (b.getSample (0, i)));
            for (int i = from; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > 0.01 * pk) return (i - 100) * 1000.0 / sr;
            return -1.0; };
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("place", 1); p.setParam ("mix", 100);
        p.setParam ("predelay", 0); p.prepareToPlay (sr, 512); const double a = onsetMs (render (p, click, 0.5, sr), 0);
        p.setParam ("predelay", 100); p.prepareToPlay (sr, 512); const double b = onsetMs (render (p, click, 0.5, sr), 0);
        check (a >= 0 && std::abs ((b - a) - 100.0) < 1.5, juce::String::formatted ("PRE-DELAY 100 ms (CLASSIC): the reverb starts %.1f ms later (%.1f -> %.1f ms)", b - a, a, b));
        AzimothProcessor q; q.setParam ("link", 0); q.setParam ("mix", 100);
        q.setParam ("predelay", 0); q.prepareToPlay (sr, 512); auto q0 = render (q, click, 0.5, sr);
        q.setParam ("predelay", 100); q.prepareToPlay (sr, 512); auto q1 = render (q, click, 0.5, sr);
        const int s5 = 100 + (int) (0.005 * sr), s90 = 100 + (int) (0.09 * sr);
        double dDiff = 0; for (int i = 0; i < s5; ++i) dDiff = std::max (dDiff, (double) std::abs (q0.getSample (0, i) - q1.getSample (0, i)));
        const double e0 = rmsDb (q0, 0, s5, s90), e1 = rmsDb (q1, 0, s5, s90);
        check (dDiff < 1e-6 && e0 - e1 > 20, juce::String::formatted ("PRE-DELAY 100 ms (PLACE): the direct sound is unchanged, the room before 90 ms drops %.0f dB", e0 - e1));
        // LEVEL: the reverb's own level; in PLACE the direct sound stays as it is
        q.setParam ("predelay", 0); q.setParam ("rlevel", -12); q.prepareToPlay (sr, 512); auto q2 = render (q, click, 0.5, sr);
        double dD = 0; for (int i = 0; i < s5; ++i) dD = std::max (dD, (double) std::abs (q0.getSample (0, i) - q2.getSample (0, i)));
        const double r0 = rmsDb (q0, 0, s5 + (int) (0.02 * sr), (int) (0.45 * sr)), r2 = rmsDb (q2, 0, s5 + (int) (0.02 * sr), (int) (0.45 * sr));
        check (dD < 1e-6 && std::abs ((r0 - r2) - 12.0) < 0.5, juce::String::formatted ("LEVEL -12 dB (PLACE): the room %.1f dB down, the direct sound unchanged", r0 - r2));
        // MIX is locked: a preset (factory or user) never changes this track's MIX, OUTPUT, DUCK, SEND or place
        AzimothProcessor m; m.setParam ("link", 0);
        const char* own[] = { "mix", "out", "duck", "send", "az", "el", "dist" }; const float vals[] = { 37, -4, 20, -9, 70, 15, 6 };
        for (int i = 0; i < 7; ++i) m.setParam (own[i], vals[i]);
        bool kept = true; int tried = 0;
        for (auto& f : az::factoryPresets()) { m.loadPreset (az::nameOf (f)); ++tried; for (int i = 0; i < 7; ++i) kept = kept && std::abs (m.param (own[i]) - vals[i]) < 0.01f; }
        kept = kept && m.saveUserPreset ("Mix lock test") && m.loadPreset ("Mix lock test");
        for (int i = 0; i < 7; ++i) kept = kept && std::abs (m.param (own[i]) - vals[i]) < 0.01f;
        az::userPresetDir().getChildFile ("Mix lock test.azpreset").deleteFile();
        check (kept, juce::String::formatted ("MIX is locked: %d factory presets and a user preset leave MIX, OUTPUT, DUCK, SEND and the place alone", tried));
        {   // each factory preset's stored decay (its size tag) is what the engine makes of it now
            int off = 0; juce::String worst;
            for (auto& f : az::factoryPresets())
            {
                AzimothProcessor q; q.setParam ("link", 0); q.prepareToPlay (sr, 512); q.loadPreset (az::nameOf (f)); q.tickLink();
                juce::AudioBuffer<float> b (2, 512); b.clear(); juce::MidiBuffer mb; for (int i = 0; i < 4; ++i) { q.processBlock (b, mb); b.clear(); }
                const float t = q.roomDecay();
                if (std::abs (t - f.rt) > std::max (0.05f, 0.1f * f.rt)) { ++off; worst = az::nameOf (f) + juce::String::formatted (" %.2f s, stored %.2f", t, f.rt); }
            }
            check (off == 0, "every preset's stored decay matches the engine (Presets.h rt; AZ_SIZES=1 AzHost re-measures)" + (off ? ": " + worst : juce::String()));
        }
        // PRE-DELAY SYNC: a 1/8 note at 120 BPM is 250 ms; 1/4 dotted is held at 500 ms
        AzimothProcessor y; y.setParam ("link", 0); y.setParam ("place", 1); y.setParam ("mix", 100);
        y.setParam ("preSync", 1); y.setParam ("preNote", 7); y.prepareToPlay (sr, 512); const double c8 = onsetMs (render (y, click, 0.8, sr), 0);
        y.setParam ("preNote", 11); y.prepareToPlay (sr, 512); const double c4d = onsetMs (render (y, click, 1.0, sr), 0);
        check (std::abs ((c8 - a) - 250.0) < 1.5 && std::abs ((c4d - a) - 500.0) < 1.5,
               juce::String::formatted ("PRE-DELAY SYNC at 120 BPM: 1/8 starts %.1f ms later, 1/4D %.1f ms (held at 500)", c8 - a, c4d - a));
    }
    {   // ---- 0.6, second round: AUTO GATE, IR, SWELL / REVERSE, the listener, the delay
        auto wait = [&] (AzimothProcessor& q)
        {   // the convolution built, then 0.3 s of silence through it (its first kernel fades in over 0.15 s)
            for (int t = 0; t < 600 && ! q.convReady(); ++t) { juce::Thread::sleep (10); q.tickLink(); }
            juce::Thread::sleep (400); juce::AudioBuffer<float> z (2, (int) (0.3 * sr)); z.clear(); render (q, z, 0.0, sr); };
        auto db = [&] (const juce::AudioBuffer<float>& b, double t0, double t1) { return 0.5 * (rmsDb (b, 0, (int) (t0 * sr), (int) (t1 * sr)) + rmsDb (b, 1, (int) (t0 * sr), (int) (t1 * sr))); };
        juce::AudioBuffer<float> burst (2, (int) (2 * sr)); burst.clear(); juce::Random rnd (5);
        for (int i = 0; i < (int) (0.3 * sr); ++i) { const float v = 0.3f * (rnd.nextFloat() * 2 - 1); burst.setSample (0, i, v); burst.setSample (1, i, v); }
        {   // AUTO GATE: the tail is cut once the track stops (off: it rings on)
            AzimothProcessor g; g.setParam ("link", 0); g.setParam ("place", 1); g.setParam ("mix", 100); g.prepareToPlay (sr, 512); g.tickLink();
            const double off = db (render (g, burst, 0.0, sr), 0.6, 0.7);
            g.setParam ("gate", -40); g.setParam ("gateRel", 100); g.prepareToPlay (sr, 512);
            const double on = db (render (g, burst, 0.0, sr), 0.6, 0.7);
            check (off > -60 && on < off - 40, juce::String::formatted ("AUTO GATE: 0.3 s after the track stops the reverb is %.0f dB (off: %.0f dB)", on, off));
        }
        juce::AudioBuffer<float> click (2, (int) (3 * sr)); click.clear(); click.setSample (0, 1000, 0.5f); click.setSample (1, 1000, 0.5f);
        {   // IR: a 1 s decaying noise file is the room; PRE-DELAY moves it; DECAY trims it
            const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("az_test_ir.wav"); f.deleteFile();
            {   juce::AudioBuffer<float> ir (2, 44100); juce::Random r2 (9);
                for (int i = 0; i < 44100; ++i) for (int c = 0; c < 2; ++c) ir.setSample (c, i, 0.3f * (r2.nextFloat() * 2 - 1) * std::exp (-6.9f * i / 44100.0f));
                juce::WavAudioFormat wf; std::unique_ptr<juce::AudioFormatWriter> w (wf.createWriterFor (new juce::FileOutputStream (f), 44100, 2, 24, {}, 0)); w->writeFromAudioSampleBuffer (ir, 0, 44100); }
            AzimothProcessor a; a.setParam ("link", 0); a.setParam ("place", 1); a.setParam ("mix", 100); a.setParam ("mode", (float) az::IRM); a.setIrPath (f.getFullPathName());
            a.prepareToPlay (sr, 512); a.tickLink(); wait (a);
            auto o1 = render (a, click, 0.0, sr);
            const double early = db (o1, 0.021, 0.12), late = db (o1, 1.3, 1.5);
            a.setParam ("predelay", 100); a.tickLink(); juce::Thread::sleep (300); a.tickLink(); juce::Thread::sleep (300);
            auto o2 = render (a, click, 0.0, sr);
            const double gapNow = db (o2, 0.025, 0.1), afterNow = db (o2, 0.13, 0.25);
            a.setParam ("predelay", 0); a.setParam ("decay", 0.3f); a.tickLink(); wait (a); juce::Thread::sleep (500); a.tickLink(); juce::Thread::sleep (300);
            auto o3 = render (a, click, 0.0, sr);
            const double trimmed = db (o3, 0.5, 0.9);
            check (a.irPath() == f.getFullPathName() && ! a.irMissing() && early > -60 && late < early - 40 && afterNow > gapNow + 20 && trimmed < -100,
                   juce::String::formatted ("IR: the file plays (%.0f dB, gone after: %.0f), PRE-DELAY 100 ms (%.0f -> %.0f dB), DECAY 0.3 s trims it (%.0f dB)", early, late, gapNow, afterNow, trimmed));
            AzimothProcessor b; b.setParam ("link", 3); b.prepareToPlay (sr, 512);
            AzimothProcessor c; c.setParam ("link", 3); c.prepareToPlay (sr, 512);
            for (int i = 0; i < 3; ++i) { b.tickLink(); c.tickLink(); }
            b.setIrPath (f.getFullPathName()); b.setParam ("mode", (float) az::IRM);
            for (int i = 0; i < 3; ++i) { b.tickLink(); c.tickLink(); }
            check (c.irPath() == f.getFullPathName() && (int) c.param ("mode") == az::IRM, "IR: the file follows the room to a linked track");
            f.deleteFile();
        }
        {   // SWELL rises after the hit; REVERSE rises into it, the track LENGTH later (latency)
            AzimothProcessor s; s.setParam ("link", 0); s.setParam ("place", 1); s.setParam ("mix", 100); s.setParam ("mode", (float) az::SwellM); s.setParam ("decay", 1.0f);
            s.prepareToPlay (sr, 512); s.tickLink(); wait (s);
            auto o = render (s, click, 0.0, sr);
            const double a0 = db (o, 0.03, 0.2), a1 = db (o, 0.85, 1.0), a2 = db (o, 1.1, 1.4);
            AzimothProcessor v; v.setParam ("link", 0); v.setParam ("place", 1); v.setParam ("mix", 50); v.setParam ("mode", (float) az::ReverseM); v.setParam ("decay", 1.0f);
            v.prepareToPlay (sr, 512); v.tickLink(); wait (v);
            const int lat = v.getLatencySamples();
            auto w = render (v, click, 0.0, sr);
            int pk = 0; float best = 0; for (int i = 0; i < w.getNumSamples(); ++i) if (std::abs (w.getSample (0, i)) > best) { best = std::abs (w.getSample (0, i)); pk = i; }
            const double rise = db (w, 0.6, 1.0) - db (w, 0.05, 0.3);
            float early = 0; for (int i = 0; i < 1000 + lat - 4800; ++i) early = std::max (early, std::abs (w.getSample (0, i)));
            const float dryAt = std::abs (w.getSample (0, 1000 + lat));
            check (a1 > a0 + 10 && a2 < a1 - 40 && lat == (int) sr && dryAt > 0.2f && early < 0.1f && rise > 10,
                   juce::String::formatted ("SWELL rises %.0f dB and stops; REVERSE: latency %d, the dry hit %.2f at +1 s (the swell's loudest before it %.2f, no click), rising %.0f dB into it", a1 - a0, lat, dryAt, early, rise));
        }
        {   // the listener: turned round, a track on the right is heard on the left; moved far off, it arrives later
            auto dirLR = [&] (float turn, float x, float y, double& arrive)
            {   AzimothProcessor q; q.setParam ("link", 0); q.setParam ("az", 60); q.setParam ("dist", 3); q.setParam ("keepLevel", 0);
                q.setParam ("lisTurn", turn); q.setParam ("lisX", x); q.setParam ("lisY", y); q.prepareToPlay (sr, 512); q.tickLink(); q.prepareToPlay (sr, 512);
                auto o = render (q, click, 0.0, sr);
                int i = 1000; while (i < o.getNumSamples() && std::abs (o.getSample (0, i)) + std::abs (o.getSample (1, i)) < 1e-3f) ++i;
                arrive = (i - 1000) * 1000.0 / sr;
                return rmsDb (o, 0, i, i + 480) - rmsDb (o, 1, i, i + 480); };
            double t0, t1, t2; const double front = dirLR (0, 50, 42, t0), back = dirLR (180, 50, 42, t1); dirLR (0, 10, 90, t2);
            check (front < -6 && back > 6 && t2 > t0 + 20, juce::String::formatted ("LISTENER: a track at +60: L-R %+.0f dB facing front, %+.0f dB turned round; moved to a far corner it arrives %.0f ms later", front, back, t2 - t0));
        }
        {   // TEST IT: a moth through the placement only (no room), with nothing coming in; on the right at +60
            AzimothProcessor t; t.setParam ("link", 0); t.setParam ("az", 60); t.setParam ("mix", 30); t.prepareToPlay (sr, 512); t.tickLink();
            juce::AudioBuffer<float> silence (2, (int) sr); silence.clear();
            t.setTest (true); auto o = render (t, silence, 0.0, sr);
            const double l = rmsDb (o, 0, 4800, (int) sr), r = rmsDb (o, 1, 4800, (int) sr);
            t.setTest (false); auto q = render (t, silence, 1.0, sr);
            const double after = rmsDb (q, 1, (int) (0.1 * sr), (int) (0.9 * sr));
            check (r > -50 && r - l > 6 && after < -70, juce::String::formatted ("TEST IT: the moth plays on the right (%.0f dB, left %.0f), dry; off: silence (%.0f dB)", r, l, after));
        }
        {   // the delay: echoes on time, ping-pong left / right, off = nothing; its presets load
            AzimothProcessor d; d.setParam ("link", 0); d.setParam ("place", 1); d.setParam ("mix", 0); d.setParam ("dlyOn", 1); d.setParam ("dlySync", 0);
            d.setParam ("dlyTimeL", 250); d.setParam ("dlyFb", 50); d.setParam ("dlyMix", 50); d.prepareToPlay (sr, 512);
            auto e = render (d, click, 0.0, sr);
            auto at = [&] (const juce::AudioBuffer<float>& b, int c, double t) { float m = 0; for (int i = 1000 + (int) (t * sr) - 200; i < 1000 + (int) (t * sr) + 1500; ++i) m = std::max (m, std::abs (b.getSample (c, i))); return 20 * std::log10 (m + 1e-9); };
            const double e1 = at (e, 0, 0.25), e2 = at (e, 0, 0.5), gap = at (e, 0, 0.125);
            d.setParam ("dlyMode", 1); d.prepareToPlay (sr, 512); auto pp = render (d, click, 0.0, sr);
            const bool ping = at (pp, 0, 0.25) > at (pp, 1, 0.25) + 40 && at (pp, 1, 0.5) > at (pp, 0, 0.5) + 40;
            d.setParam ("dlyOn", 0); d.prepareToPlay (sr, 512); auto off = render (d, click, 0.0, sr);
            float after = 0; for (int i = 1200; i < off.getNumSamples(); ++i) after = std::max (after, std::abs (off.getSample (0, i)));
            int loaded = 0; for (auto& p2 : az::delayPresets()) if (d.loadDelayPreset (az::delayPresetName (p2)) && d.param ("dlyOn") > 0.5f) ++loaded;
            check (e1 > -30 && e2 < e1 - 3 && gap < -100 && ping && after == 0.0f && loaded == (int) az::delayPresets().size(),
                   juce::String::formatted ("DELAY: echoes at 250 / 500 ms (%.0f, %.0f dB, nothing between), ping-pong alternates, off adds nothing, %d presets load", e1, e2, loaded));
        }
        {   // the delay's DUCK: echoes held down while the track plays, back once it stops
            juce::AudioBuffer<float> phrase (2, (int) (3 * sr)); phrase.clear();
            juce::Random rn (3); for (int i = 0; i < (int) (1.5 * sr); ++i) { const float v = (rn.nextFloat() * 2 - 1) * 0.3f; phrase.setSample (0, i, v); phrase.setSample (1, i, v); }
            auto echoes = [&] (float duck, double& during, double& after)
            {   AzimothProcessor d; d.setParam ("link", 0); d.setParam ("place", 1); d.setParam ("mix", 0); d.setParam ("dlyOn", 1); d.setParam ("dlySync", 0);
                d.setParam ("dlyTimeL", 300); d.setParam ("dlyFb", 60); d.setParam ("dlyMix", 100); d.setParam ("dlyDuck", duck); d.prepareToPlay (sr, 512);
                auto o = render (d, phrase, 0.0, sr);     // MIX 100: only the echoes come out
                during = rmsDb (o, 0, 1000 + (int) (0.6 * sr), 1000 + (int) (1.4 * sr)); after = rmsDb (o, 0, 1000 + (int) (2.0 * sr), 1000 + (int) (2.4 * sr)); };
            double d0, a0, d1, a1; echoes (0, d0, a0); echoes (100, d1, a1);
            check (d1 < d0 - 20 && a1 > a0 - 6, juce::String::formatted ("DELAY DUCK: echoes under the track %.0f dB (%.0f without), after it stops %.0f dB (%.0f without)", d1, d0, a1, a0));
        }
        {   // MICS: each setup hears a track on the right on the right; spaced pairs add the time difference, coincident ones none;
            // cardioids hear less of the tail than omnis; a figure-8 pair hears behind in reverse; every setup stays finite
            struct Take { double lr = 0, dt = 0, tail = 0; bool ok = true; };
            auto take = [&] (int setup, float az, float space)
            {   AzimothProcessor q; q.setParam ("link", 0); q.setParam ("render", 2); q.setParam ("micSetup", (float) setup); q.setParam ("micSpace", space);
                q.setParam ("az", az); q.setParam ("dist", 4); q.setParam ("keepLevel", 0); q.setParam ("mode", (float) az::Hall);
                q.prepareToPlay (sr, 512); q.tickLink(); q.prepareToPlay (sr, 512);
                auto o = render (q, click, 0.0, sr); Take t;
                auto first = [&] (int c) { int i = 1000; while (i < o.getNumSamples() && std::abs (o.getSample (c, i)) < 1e-3f) ++i; return i; };
                const int iL = first (0), iR = first (1), i0 = std::min (iL, iR);
                t.lr = rmsDb (o, 0, i0, i0 + 480) - rmsDb (o, 1, i0, i0 + 480); t.dt = (iL - iR) * 1000.0 / sr;
                t.tail = 0.5 * (rmsDb (o, 0, 1000 + (int) (0.3 * sr), 1000 + (int) (0.9 * sr)) + rmsDb (o, 1, 1000 + (int) (0.3 * sr), 1000 + (int) (0.9 * sr)));
                for (int c = 0; c < 2; ++c) for (int i = 0; i < o.getNumSamples(); ++i) if (! std::isfinite (o.getSample (c, i))) t.ok = false;
                return t; };
            const auto xy = take (az::MicXY, 60, 2), ortf = take (az::MicORTF, 60, 2), ab = take (az::MicAB, 60, 2), bl = take (az::MicBlumlein, 60, 2), dec = take (az::MicDecca, 60, 2), front = take (az::MicDecca, 0, 2), nos = take (az::MicNOS, 60, 2);
            const bool allRight = xy.lr < -3 && ortf.lr < -3 && nos.lr < -3 && bl.lr < -3 && ab.dt > 3 && dec.lr < -0.5;   // (DECCA: its centre mic reaches both sides first)
            check (allRight && std::abs (xy.dt) < 0.1 && ab.dt > 3.5 && std::abs (front.lr) < 1 && std::abs (front.dt) < 0.1 && xy.tail < ab.tail - 1.5
                   && xy.ok && ortf.ok && ab.ok && bl.ok && dec.ok && nos.ok,
                   juce::String::formatted ("MICS at +60: XY L-R %+.0f dB / %.2f ms, ORTF %+.0f dB / %.2f ms, AB 2 m %+.0f dB / %.1f ms, BLUMLEIN %+.0f dB, DECCA %+.1f dB (in front: %+.1f dB, %.2f ms), NOS %+.0f dB; "
                                            "tail XY %.0f dB vs AB %.0f dB", xy.lr, xy.dt, ortf.lr, ortf.dt, ab.lr, ab.dt, bl.lr, dec.lr, front.lr, front.dt, nos.lr, xy.tail, ab.tail));
        }
        {   // MIC TYPE: estimates of classic models. On a spaced pair, a track in front: the sphere brighter, the ribbon darker,
            // the dynamic thinner than IDEAL; up close the large tube gets proximity bass (IDEAL doesn't); the sphere's tail darker
            // (it beams forward up top, so it hears less of the room's highs); every type finite
            auto bands = [&] (int setup, int type, float dist, double& hi, double& lo, double& tailHi, bool& ok, bool dry = true)
            {   AzimothProcessor q; q.setParam ("link", 0); q.setParam ("render", 2); q.setParam ("micSetup", (float) setup); q.setParam ("micType", (float) type);
                q.setParam ("micSpace", 1.0f); q.setParam ("az", 0); q.setParam ("el", 0); q.setParam ("dist", dist); q.setParam ("keepLevel", 0); q.setParam ("mode", (float) az::Hall); q.setParam ("roomUse", dry ? 2.0f : 0.0f);   // DRY: the direct sound alone
                q.prepareToPlay (sr, 512); q.tickLink(); q.prepareToPlay (sr, 512);
                juce::AudioBuffer<float> nz (2, (int) (2 * sr)); nz.clear(); juce::Random rn (5);
                for (int i = 1000; i < 1000 + (int) (0.5 * sr); ++i) { const float v = (rn.nextFloat() * 2 - 1) * 0.3f; nz.setSample (0, i, v); nz.setSample (1, i, v); }
                auto o = render (q, nz, 0.0, sr); ok = true;
                az::Biquad h; h.hp (6000, 0.7, sr); az::OnePoleLP l; l.set (200, sr); az::OnePoleHP mh; mh.set (300, sr); az::OnePoleLP ml; ml.set (1000, sr);   // highs, lows, and a mid band to compare them with
                double eh = 0, el = 0, et = 0, ehT = 0, etT = 0;
                for (int i = 0; i < o.getNumSamples(); ++i)
                {
                    const double x = o.getSample (0, i); if (! std::isfinite (x)) ok = false;
                    const double yh = h.run (x), yl = l.run (x), ym = ml.run (mh.run (x));
                    if (i > 1000 + 4800 && i < 1000 + (int) (0.45 * sr)) { eh += yh * yh; el += yl * yl; et += ym * ym; }
                    if (i > 1000 + (int) (0.6 * sr) && i < 1000 + (int) (1.2 * sr)) { ehT += yh * yh; etT += ym * ym; }
                }
                hi = 10 * std::log10 (eh / et + 1e-20); lo = 10 * std::log10 (el / et + 1e-20); tailHi = 10 * std::log10 (ehT / (etT + 1e-30) + 1e-20); };
            double hI, lI, tI, hS, lS, tS, hR, lR, tR, hD, lD, tD, x1, x2, x3; bool o1, o2, o3, o4, okAll = true;
            bands (az::MicAB, az::MicIdeal, 3, hI, lI, x3, o1); bands (az::MicAB, az::MicSphere, 3, hS, lS, x3, o2);
            bands (az::MicAB, az::MicIdeal, 3, x1, x2, tI, o1, false); bands (az::MicAB, az::MicSphere, 3, x1, x2, tS, o2, false);   // the tails (the room on)
            bands (az::MicAB, az::MicRibbon, 3, hR, lR, tR, o3); bands (az::MicAB, az::MicDynamic, 3, hD, lD, tD, o4);
            for (int t = 0; t < az::kMicTypes; ++t) { bool ok; bands (az::MicDecca, t, 3, x1, x2, x3, ok, false); okAll = okAll && ok; }
            double hiNear, loNearI, loNearT, loFarI, loFarT, dummy; bool ok5;
            bands (az::MicXY, az::MicIdeal, 0.5f, hiNear, loNearI, dummy, ok5); bands (az::MicXY, az::MicIdeal, 4, hiNear, loFarI, dummy, ok5);
            bands (az::MicXY, az::MicTube, 0.5f, hiNear, loNearT, dummy, ok5); bands (az::MicXY, az::MicTube, 4, hiNear, loFarT, dummy, ok5);
            const double proxT = loNearT - loFarT, proxI = loNearI - loFarI;
            check (o1 && o2 && o3 && o4 && okAll && hS > hI + 2 && hR < hI - 3 && lD < lI - 1.5 && proxT > proxI + 2 && (hS - hI) > (tS - tI) + 1.5,   // (the bands are gentle filters: they read less than the curves)
                   juce::String::formatted ("MIC TYPES: highs vs IDEAL: sphere %+.1f dB, ribbon %+.1f dB; dynamic lows %+.1f dB; large tube up close +%.1f dB of lows (IDEAL %+.1f); "
                                            "the sphere's tail highs only %+.1f dB (it narrows up top); all 7 types finite on a Decca tree", hS - hI, hR - hI, lD - lI, proxT, proxI, tS - tI));
        }
        {   // MIC POSITIONS: OUTRIGGERS widen (less correlated left / right); AMBIENT alone is mostly room (much less direct sound
            // against the tail); CLOSE arrives first (a spot mic beats the main pair) and sits where the track is; MAIN off with
            // nothing else: silence; everything on: finite
            struct Pos { double corr = 0, drr = 0, first = 0, lr = 0; float peak = 0; bool ok = true; };
            auto run = [&] (float mainDb, float outDb, float ambDb, float closeDb, int setup, float az, float dist)
            {   AzimothProcessor q; q.setParam ("link", 0); q.setParam ("render", 2); q.setParam ("micSetup", (float) setup); q.setParam ("mode", (float) az::Hall);
                q.setParam ("micMain", mainDb); q.setParam ("micOut", outDb); q.setParam ("micAmb", ambDb); q.setParam ("micClose", closeDb);
                q.setParam ("az", az); q.setParam ("dist", dist); q.setParam ("keepLevel", 0);
                q.prepareToPlay (sr, 512); q.tickLink(); q.prepareToPlay (sr, 512);
                auto o = render (q, click, 0.0, sr); Pos r;
                int i0 = 1000; while (i0 < o.getNumSamples() && std::abs (o.getSample (0, i0)) + std::abs (o.getSample (1, i0)) < 1e-4f) ++i0;
                r.first = (i0 - 1000) * 1000.0 / sr;
                double lr = 0, ll = 0, rr2 = 0, dirE = 0, tailE = 0;
                for (int i = 0; i < o.getNumSamples(); ++i)
                {
                    const double a = o.getSample (0, i), b = o.getSample (1, i);
                    if (! std::isfinite (a) || ! std::isfinite (b)) r.ok = false;
                    r.peak = std::max (r.peak, (float) std::max (std::abs (a), std::abs (b)));
                    if (i > 1000 + (int) (0.08 * sr) && i < 1000 + (int) (0.8 * sr)) { lr += a * b; ll += a * a; rr2 += b * b; tailE += a * a + b * b; }
                    if (i >= i0 && i < i0 + (int) (0.004 * sr)) dirE += a * a + b * b;
                }
                r.corr = lr / std::sqrt (ll * rr2 + 1e-30); r.drr = 10 * std::log10 ((dirE + 1e-20) / (tailE + 1e-20));
                r.lr = rmsDb (o, 0, i0, i0 + 200) - rmsDb (o, 1, i0, i0 + 200);
                return r; };
            const auto xy = run (0, -60, -60, -60, az::MicXY, 0, 4), xyOut = run (0, 0, -60, -60, az::MicXY, 0, 4);
            const auto amb = run (-60, -60, 0, -60, az::MicXY, 0, 4);
            const auto tree = run (0, -60, -60, -60, az::MicDecca, 60, 6), close = run (0, -60, -60, 0, az::MicDecca, 60, 6);
            const auto none = run (-60, -60, -60, -60, az::MicXY, 0, 4), all = run (0, 0, 0, 0, az::MicDecca, 30, 5);
            check (xyOut.corr < xy.corr - 0.1 && amb.drr < xy.drr - 6 && close.first < tree.first - 10 && close.lr < -3 && none.peak < 1e-6f && all.ok && all.peak > 1e-3f,
                   juce::String::formatted ("MIC POSITIONS: XY L/R correlation %.2f, with OUTRIGGERS %.2f; AMBIENT alone %+.0f dB direct against the room (MAIN %+.0f); "
                                            "CLOSE arrives %.1f ms (the tree %.1f ms), L-R %+.0f dB at +60; MAIN off and nothing else: peak %.1e; all four on: finite",
                                            xy.corr, xyOut.corr, amb.drr, xy.drr, close.first, tree.first, close.lr, (double) none.peak));
        }
        {   // the MICS presets: each switches to MICS with its setup, and plays
            int ok = 0, n = 0;
            for (auto& f : az::factoryPresets())
                if (f.mic >= 0)
                {
                    ++n; AzimothProcessor q; q.setParam ("link", 0); q.loadPreset (az::nameOf (f)); q.prepareToPlay (sr, 512); q.tickLink(); q.prepareToPlay (sr, 512);
                    auto o = render (q, click, 0.0, sr);
                    if (q.param ("render") > 1.5f && (int) q.param ("micSetup") == f.mic && (int) q.param ("micType") == f.micType && rmsDb (o, 0, 1000, 1000 + (int) (0.5 * sr)) > -75) ++ok;   // (a click through a ribbon: quiet, the top gone)
                }
            check (n >= 10 && ok == n, juce::String::formatted ("MICS presets: %d of %d switch to their mic setup and type, and play", ok, n));
        }
        {   // the listener in a room-less mode (PLATE): it still moves and turns (it used to be pinned to the middle)
            auto plateLR = [&] (float turn)
            {   AzimothProcessor q; q.setParam ("link", 0); q.setParam ("mode", (float) az::PlateM); q.setParam ("az", 60); q.setParam ("dist", 3); q.setParam ("lisTurn", turn);
                q.prepareToPlay (sr, 512); q.tickLink(); q.prepareToPlay (sr, 512);
                auto o = render (q, click, 0.0, sr); return rmsDb (o, 0, 1000, 1500) - rmsDb (o, 1, 1000, 1500); };
            const double f0 = plateLR (0), f1 = plateLR (180);
            check (f0 < -6 && f1 > 6, juce::String::formatted ("LISTENER in PLATE: a track at +60 L-R %+.0f dB, turned round %+.0f dB", f0, f1));
        }
        {   // the ECHOGRAM's data: the direct sound on time, first bounces off the right surfaces in their materials
            AzimothProcessor q; q.setParam ("link", 0); q.setParam ("mode", (float) az::Hall); q.setParam ("floor", (float) (az::Carpet + 1));
            q.setParam ("az", 30); q.setParam ("dist", 3.43f); q.prepareToPlay (sr, 512); q.tickLink(); q.prepareToPlay (sr, 512); render (q, click, 0.0, sr);
            const auto& e = q.echogram(); const int n = e.n.load();
            int firsts = 0, floorCarpet = 0, wallsPlaster = 0; float earliest = 1e9f;
            for (int i = 0; i < n; ++i)
            {
                const int sd = e.side[(size_t) i].load(), mt = e.mat[(size_t) i].load();
                if (sd >= 0) { ++firsts; if (sd == 4 && mt == az::Carpet) ++floorCarpet; if (sd < 4 && mt == az::Plaster) ++wallsPlaster; }
                earliest = juce::jmin (earliest, e.ms[(size_t) i].load());
            }
            check (n > 20 && std::abs (e.dirMs.load() - 10.0f) < 0.6f && firsts >= 6 && floorCarpet == 1 && wallsPlaster >= 4 && earliest > e.dirMs.load(),
                   juce::String::formatted ("ECHOGRAM: %d reflections, the direct sound at %.1f ms (3.43 m: 10 ms), %d first bounces (the floor's carpet, %d plaster walls), none before the direct",
                                            n, e.dirMs.load(), firsts, wallsPlaster));
        }
        {   // the CPU readout: something, after a few blocks
            AzimothProcessor q; q.setParam ("link", 0); q.prepareToPlay (sr, 512); render (q, click, 0.0, sr);
            check (q.cpuPercent() > 0 && q.cpuPercent() < 400, juce::String::formatted ("CPU readout: %.2f %% of a core", q.cpuPercent()));
        }
    }
    {   // the editor stays calm with a preset full of EQ bands: the EQ view's chips settle once (they used to flip between long
        // and short names for ever, keeping the UI thread busy: the stage stopped answering and FL Studio could fall over)
        AzimothProcessor p; p.setParam ("link", 0); p.prepareToPlay (sr, 512);
        std::unique_ptr<AzimothEditor> ed (dynamic_cast<AzimothEditor*> (p.createEditor()));
        ed->setSize (1280, 820); ed->openEq (true);               // the EQ view open: it refreshes 30 times a second, no more
        int most = 0; juce::String worst;
        for (auto& f : az::factoryPresets())
        {
            if (f.decayEq.size() + f.postEq.size() < 9) continue;
            p.loadPreset (az::nameOf (f)); p.tickLink();
            const int before = ed->overlayRefreshesForTest();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            if (ed->overlayRefreshesForTest() - before > most) { most = ed->overlayRefreshesForTest() - before; worst = az::nameOf (f); }
        }
        p.setParam ("place", 1); ed->applyModeForTest(); p.setParam ("place", 0); ed->applyModeForTest();
        { const int before = ed->overlayRefreshesForTest(); juce::MessageManager::getInstance()->runDispatchLoopUntil (300); most = std::max (most, ed->overlayRefreshesForTest() - before); }
        check (most < 20, "EQ view settles with many bands: at most " + juce::String (most) + " refreshes in 150 ms, open (" + worst + ")");
    }
    {   // SPEAKERS: no ear delay and no head shadow: the direct sound is the same on both sides, only louder on one
        auto corr = [&] (bool speakers)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("send", -60); p.setParam ("az", 60); p.setParam ("dist", 2);
            p.setParam ("render", speakers ? 1.0f : 0.0f); p.prepareToPlay (sr, 512);
            juce::Random rnd (7); juce::AudioBuffer<float> nz (1, (int) sr);
            for (int i = 0; i < nz.getNumSamples(); ++i) nz.setSample (0, i, 0.2f * (rnd.nextFloat() * 2 - 1));
            auto o = render (p, nz, 0.0, sr);
            double ll = 0, rr = 0, lr = 0;
            for (int i = (int) (0.2 * sr); i < (int) sr; ++i) { const double a = o.getSample (0, i), b = o.getSample (1, i); ll += a * a; rr += b * b; lr += a * b; }
            return std::make_pair (lr / std::sqrt (ll * rr), 10 * std::log10 (rr / ll));
        };
        const auto hp = corr (false), sp = corr (true);
        check (sp.first > 0.99 && hp.first < 0.9 && sp.second > 6,
               juce::String::formatted ("SPEAKERS: left / right correlation %.3f (HEADPHONES %.3f), right %+.1f dB at az +60", sp.first, hp.first, sp.second));
    }
    auto makeSurround = [&] (AzimothProcessor& p, const juce::AudioChannelSet& out, bool sidechain = false)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (juce::AudioChannelSet::stereo()); l.inputBuses.add (sidechain ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
        l.outputBuses.add (out);
        return p.setBusesLayout (l);
    };
    auto renderN = [&] (AzimothProcessor& p, const juce::AudioBuffer<float>& in, double tailS, const juce::AudioBuffer<float>* sc = nullptr)
    {   // main in (2) + sidechain (2, if any) in, nOut out: the buffer holds max (ins, outs) channels
        const int nOut = p.getBus (false, 0)->getNumberOfChannels(), nIn = 2 + (sc != nullptr ? 2 : 0), n = in.getNumSamples() + (int) (tailS * sr);
        juce::AudioBuffer<float> out (nOut, n); out.clear();
        juce::AudioBuffer<float> work (juce::jmax (nOut, nIn), 512);
        juce::MidiBuffer m;
        for (int s = 0; s < n; s += 512)
        {
            const int len = juce::jmin (512, n - s);
            work.clear();
            juce::AudioBuffer<float> blk (work.getArrayOfWritePointers(), work.getNumChannels(), 0, len);
            for (int c = 0; c < 2; ++c) if (s < in.getNumSamples()) blk.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), s, juce::jmin (len, in.getNumSamples() - s));
            if (sc != nullptr) for (int c = 0; c < 2; ++c) if (s < sc->getNumSamples()) blk.copyFrom (2 + c, 0, *sc, c, s, juce::jmin (len, sc->getNumSamples() - s));
            p.processBlock (blk, m);
            for (int c = 0; c < nOut; ++c) out.copyFrom (c, s, blk, c, 0, len);
        }
        return out;
    };
    {   // surround: 7.1.4. A track placed behind on the right lands on the right surrounds; the LFE stays silent; every speaker
        // gets the tail; CLASSIC and 9.1.6 render too
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("az", 130); p.setParam ("dist", 3); p.setParam ("send", -60);
        const bool ok = makeSurround (p, juce::AudioChannelSet::create7point1point4());
        p.prepareToPlay (sr, 512);
        juce::Random rnd (3); juce::AudioBuffer<float> nz (1, (int) sr);
        for (int i = 0; i < nz.getNumSamples(); ++i) nz.setSample (0, i, 0.2f * (rnd.nextFloat() * 2 - 1));
        auto o = renderN (p, nz, 0.0);
        const auto types = juce::AudioChannelSet::create7point1point4().getChannelTypes();
        int loudest = 0; double best = -999;
        for (int c = 0; c < o.getNumChannels(); ++c) { const double d = rmsDb (o, c, 0, o.getNumSamples()); if (d > best) { best = d; loudest = c; } }
        const int lfe = types.indexOf (juce::AudioChannelSet::LFE);
        const auto nm = juce::AudioChannelSet::getAbbreviatedChannelTypeName (types[loudest]);
        check (ok && o.getNumChannels() == 12 && (nm == "Rrs" || nm == "Rs" || nm == "Rss") && o.getMagnitude (lfe, 0, o.getNumSamples()) == 0.0f,
               "7.1.4: a track at az +130 is loudest on " + nm + " (LFE silent)");
        p.setParam ("send", 0); p.setParam ("mix", 100); p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> click (1, (int) sr); click.clear(); click.setSample (0, 100, 1.0f);
        auto t = renderN (p, click, 2.0);
        int tailed = 0;
        for (int c = 0; c < t.getNumChannels(); ++c) if (c != lfe && rmsDb (t, c, (int) (0.6 * sr), (int) (1.2 * sr)) > -75) ++tailed;
        check (finite (t) && tailed == 11, juce::String (tailed) + " of 11 speakers carry the tail (7.1.4)");
        juce::AudioBuffer<float> st (2, t.getNumSamples()); // a stereo fold of the 7.1.4 render, to listen to
        for (int c = 0; c < t.getNumChannels(); ++c) if (c != lfe) { const float a = p.renderFor (juce::AudioChannelSet::create7point1point4(), false, false).az[(size_t) c]; st.addFrom (a <= 0 ? 0 : 1, 0, t, c, 0, t.getNumSamples(), 0.5f); }
        AzimothProcessor q; q.setParam ("link", 0); q.setParam ("place", 1); q.setParam ("mix", 100);
        const bool ok2 = makeSurround (q, juce::AudioChannelSet::create9point1point6());
        q.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> v (2, (int) (3 * sr)); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, c, 0, v.getNumSamples());
        auto cq = renderN (q, v, 2.0);
        check (ok2 && cq.getNumChannels() == 16 && finite (cq), "CLASSIC on 9.1.6: 16 channels, finite");
        {   // the window on a 7.1.4 bus
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (outDir.getChildFile ("window_714.png")); os.setPosition (0); os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
    }
    {   // FREEZE: the tail holds (and takes in nothing new); off again, it dies away
        AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mix", 100); p.setParam ("send", 0); p.setParam ("mode", az::Hall); p.setParam ("decay", 2.0f);
        p.prepareToPlay (sr, 512);
        juce::Random rnd (5); juce::AudioBuffer<float> in (1, (int) (12 * sr)); in.clear();
        for (int i = 0; i < (int) (0.5 * sr); ++i) in.setSample (0, i, 0.3f * (rnd.nextFloat() * 2 - 1));
        for (int i = (int) (4 * sr); i < (int) (4.3 * sr); ++i) in.setSample (0, i, 0.6f * (rnd.nextFloat() * 2 - 1));     // a new burst while frozen
        const int perS = (int) (sr / 512);
        auto o = render (p, in, 0.0, sr, [&] (int k) { if (k == (int) (0.8 * perS)) p.setParam ("freeze", 1); if (k == 8 * perS) p.setParam ("freeze", 0); });
        const double a = rmsDb (o, 0, (int) (1.2 * sr), (int) (1.7 * sr)), b = rmsDb (o, 0, (int) (6.5 * sr), (int) (7.5 * sr)), c = rmsDb (o, 0, (int) (11 * sr), (int) (12 * sr));
        // (the burst at 4 s passes dry: MIX 100 in PLACE still has the direct sound; look at the room after it)
        check (finite (o) && std::abs (b - a) < 4.0 && c < b - 30, juce::String::formatted ("FREEZE: the tail holds (%.1f -> %.1f dB over 5 s), then dies when released (%.1f dB)", a, b, c));
    }
    {   // MODULATION: the tail changes, and still dies away
        auto tailOf = [&] (float mod)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mod", mod); p.setParam ("mode", az::Hall); p.prepareToPlay (sr, 512);
            return render (p, imp, 8.0, sr);
        };
        auto a = tailOf (0), b = tailOf (100);
        double diff = 0, ref = 0;
        for (int i = (int) (0.3 * sr); i < (int) (1.3 * sr); ++i) { diff += std::pow (a.getSample (0, i) - b.getSample (0, i), 2); ref += std::pow (a.getSample (0, i), 2); }
        const double end = rmsDb (b, 0, b.getNumSamples() - 4800, b.getNumSamples());
        check (finite (b) && 10 * std::log10 (diff / ref) > -10 && end < -80, juce::String::formatted ("MODULATION 100 %%: the tail differs (%.1f dB) and still ends (%.0f dB)", 10 * std::log10 (diff / ref), end));
    }
    {   // DUCK from the sidechain: the reverb dips while the key plays, not while the track plays
        auto wetIn = [&] (bool keyOn)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("place", 1); p.setParam ("mix", 100); p.setParam ("duck", 100); p.setParam ("duckKey", 1);
            makeSurround (p, juce::AudioChannelSet::stereo(), true);
            p.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> tone (2, (int) (3 * sr)), key (2, (int) (3 * sr)); key.clear();
            for (int i = 0; i < tone.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) tone.setSample (c, i, 0.2f * (float) std::sin (2 * az::PI * 220 * i / sr));
            if (keyOn) for (int i = (int) (1.5 * sr); i < (int) (2.5 * sr); ++i) for (int c = 0; c < 2; ++c) key.setSample (c, i, 0.5f * (float) std::sin (2 * az::PI * 60 * i / sr));
            auto o = renderN (p, tone, 0.0, &key);
            return rmsDb (o, 0, (int) (1.8 * sr), (int) (2.4 * sr));
        };
        const double off = wetIn (false), on = wetIn (true);
        check (off - on > 8, juce::String::formatted ("DUCK on the sidechain: the reverb dips %.1f dB while the key plays", off - on));
    }

    {   // ROOM USE: DRY is the placed sound alone (as SEND off), EARLY keeps the reflections and drops the tail, switching is smooth,
        // and what's off costs nothing
        auto run = [&] (int use, float send, const juce::AudioBuffer<float>& in, double tail, std::function<void (AzimothProcessor&, int)> at = {})
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("az", 40); p.setParam ("dist", 3); p.setParam ("keepLevel", 0);
            p.setParam ("roomUse", (float) use); p.setParam ("send", send); p.prepareToPlay (sr, 512);
            return render (p, in, tail, sr, at ? [&] (int k) { at (p, k); } : std::function<void (int)> {});
        };
        auto dry = run (2, 0, imp, 1.0), off = run (0, -60, imp, 1.0);
        double d = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < dry.getNumSamples(); ++i) d = std::max (d, (double) std::abs (dry.getSample (c, i) - off.getSample (c, i)));
        check (d < 1e-4 && dry.getMagnitude (0, dry.getNumSamples()) > 0.01f, juce::String::formatted ("DRY: the placed sound alone, as SEND off (max diff %.1g)", d));
        auto full = run (0, 0, imp, 2.2), early = run (1, 0, imp, 2.2);
        const double fe = rmsDb (full, 0, (int) (0.012 * sr), (int) (0.06 * sr)), ee = rmsDb (early, 0, (int) (0.012 * sr), (int) (0.06 * sr));
        const double ft = rmsDb (full, 0, (int) (1.0 * sr), (int) (2.0 * sr)), et = rmsDb (early, 0, (int) (1.0 * sr), (int) (2.0 * sr));
        check (std::abs (fe - ee) < 3.0 && ft - et > 30 && et < ee - 60, juce::String::formatted ("EARLY: the reflections stay (%+.1f dB), the tail goes (%.0f dB under ROOM's, %.0f dB under its own start)", ee - fe, ft - et, ee - et));
        // switching while a track plays: ROOM -> DRY -> EARLY -> ROOM, no clicks, and the tail comes back from silence
        juce::Random rnd (9); juce::AudioBuffer<float> nz (1, (int) (6 * sr));
        for (int i = 0; i < nz.getNumSamples(); ++i) nz.setSample (0, i, 0.15f * (float) std::sin (2 * az::PI * 330 * i / sr));
        const int perS = (int) (sr / 512);
        auto sw = run (0, 0, nz, 0.0, [&] (AzimothProcessor& p, int k) { if (k == perS) p.setParam ("roomUse", 2); if (k == 2 * perS) p.setParam ("roomUse", 1); if (k == 3 * perS) p.setParam ("roomUse", 0); });
        double worst = 0, ref = 0;
        for (int i = 1; i < sw.getNumSamples(); ++i) { worst = std::max (worst, (double) std::abs (sw.getSample (0, i) - sw.getSample (0, i - 1))); }
        for (int i = 1; i < (int) (0.9 * sr); ++i) ref = std::max (ref, (double) std::abs (sw.getSample (0, i) - sw.getSample (0, i - 1)));
        check (finite (sw) && worst < ref * 1.5 + 0.002, juce::String::formatted ("ROOM -> DRY -> EARLY -> ROOM while playing: no clicks (worst step %.4f, steady %.4f)", worst, ref));
        auto speed = [&] (int use)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("roomUse", (float) use); p.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> v (2, (int) (8 * sr)); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, c, 0, v.getNumSamples());
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); render (p, v, 0.0, sr); return 8000.0 / (juce::Time::getMillisecondCounterHiRes() - t0);
        };
        const double sRoom = speed (0), sEarly = speed (1), sDry = speed (2);
        check (sDry > 3 * sRoom, juce::String::formatted ("speed (x real time, one copy): ROOM %.0f, EARLY %.0f, DRY %.0f", sRoom, sEarly, sDry));
    }

    {   // ROOM SHAPES: every shape builds, plays and dies away; shapes change the early sound; round a corner is dull and quieter
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        for (int sh = 0; sh < az::Custom; ++sh) az::planPaths (az::outlineOf (sh, {}), 24, 36);
        const double tBuild = juce::Time::getMillisecondCounterHiRes() - t0;
        int ok = 0; juce::String bad;
        std::vector<juce::AudioBuffer<float>> irs;
        for (int sh = 0; sh < az::Custom; ++sh)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Hall); p.setParam ("shape", (float) sh); p.setParam ("az", 25); p.setParam ("dist", 6);
            p.setParam ("keepLevel", 0);
            p.prepareToPlay (sr, 512);
            auto o = render (p, imp, 9.0, sr);
            const double early = rmsDb (o, 0, (int) (0.01 * sr), (int) (0.1 * sr)), end = rmsDb (o, 0, o.getNumSamples() - 4800, o.getNumSamples());
            if (finite (o) && early > -60 && end < -80) ++ok; else bad << az::shapeName (sh) << juce::String::formatted (" (%.0f / %.0f) ", early, end);
            irs.push_back (o);
        }
        check (ok == az::Custom, juce::String::formatted ("%d of %d shapes build, play and die away (all paths found in %.0f ms) ", ok, (int) az::Custom, tBuild) + bad);
        // early reflections differ from the shoebox's (first 80 ms)
        int differ = 0;
        for (int sh = 1; sh < az::Custom; ++sh)
        {
            double dsum = 0, ref = 0;
            for (int c = 0; c < 2; ++c) for (int i = (int) (0.022 * sr); i < (int) (0.1 * sr); ++i) { dsum += std::pow (irs[(size_t) sh].getSample (c, i) - irs[0].getSample (c, i), 2); ref += std::pow (irs[0].getSample (c, i), 2); }   // (after the direct sound)
            if (10 * std::log10 (dsum / ref) > -6) ++differ;
        }
        check (differ == az::Custom - 1, juce::String (differ) + " of " + juce::String ((int) az::Custom - 1) + " shapes give different early reflections from the shoebox");
        // L-SHAPE: a track up the other arm (ahead-left, round the corner) against the same spot in the shoebox: quieter and duller direct
        auto direct = [&] (int sh)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Room); p.setParam ("size", 2.0f); p.setParam ("shape", (float) sh);
            p.setParam ("az", -15); p.setParam ("dist", 8.5f); p.setParam ("roomUse", 2); p.setParam ("keepLevel", 0); p.prepareToPlay (sr, 512);
            juce::Random rnd (2); juce::AudioBuffer<float> nz (1, (int) sr);
            for (int i = 0; i < nz.getNumSamples(); ++i) nz.setSample (0, i, 0.2f * (rnd.nextFloat() * 2 - 1));
            auto o = render (p, nz, 0.0, sr);
            juce::AudioBuffer<float> hi (o); juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 4000));
            f.processSamples (hi.getWritePointer (0), hi.getNumSamples());
            return std::make_pair (rmsDb (o, 0, (int) (0.2 * sr), (int) sr), rmsDb (hi, 0, (int) (0.2 * sr), (int) sr));
        };
        const auto box = direct (az::ShoeBox), corner = direct (az::LShape);
        check (box.first - corner.first > 6 && (box.second - corner.second) > (box.first - corner.first) + 3,
               juce::String::formatted ("L-SHAPE: round the corner the direct sound is %.1f dB down, %.1f dB down above 4 kHz", box.first - corner.first, box.second - corner.second));
        auto speed = [&] (int sh)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Hall); p.setParam ("shape", (float) sh); p.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> v (2, (int) (8 * sr)); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, c, 0, v.getNumSamples());
            const auto a = juce::Time::getMillisecondCounterHiRes(); render (p, v, 0.0, sr, [&] (int k) { p.setParam ("az", (float) (k % 360) - 180); });
            return 8000.0 / (juce::Time::getMillisecondCounterHiRes() - a);
        };
        juce::String sp; double worst = 1e9;
        for (int sh = 0; sh < az::Custom; ++sh) { const double x = speed (sh); worst = std::min (worst, x); sp << az::shapeName (sh) << " " << juce::String (juce::roundToInt (x)) << "  "; }
        check (worst > 6, "speed by shape (x real time, one copy, HALL, the track moving): " + sp);
        // a band in each shape, to listen to (drums, bass, vocal on ROOM 7; HALL, the same materials)
        struct T { const char* file; float az, el, dist, send; };
        const T tracks[] = { { "drums", -25, 0, 5.5f, 0 }, { "bass", 15, 0, 3.5f, -6 }, { "vocal", 0, 5, 2.0f, -2 } };
        std::vector<juce::AudioBuffer<float>> ins; int len = 0;
        for (auto& t : tracks) { ins.push_back (load (juce::File ("/tmp/shr").getChildFile (juce::String (t.file) + ".wav"))); len = juce::jmax (len, ins.back().getNumSamples()); }
        len = juce::jmin (len, (int) (12 * sr));
        for (int sh = 0; sh < az::Custom; ++sh)
        {
            juce::AudioBuffer<float> mix (2, len + (int) (3 * sr)); mix.clear();
            for (size_t i = 0; i < 3; ++i)
            {
                AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Hall); p.setParam ("shape", (float) sh); p.setParam ("size", 0.7f);
                p.setParam ("az", tracks[i].az); p.setParam ("el", tracks[i].el); p.setParam ("dist", tracks[i].dist); p.setParam ("send", tracks[i].send);
                p.prepareToPlay (sr, 512);
                juce::AudioBuffer<float> in (ins[i].getNumChannels(), len); for (int c = 0; c < in.getNumChannels(); ++c) in.copyFrom (c, 0, ins[i], c, 0, juce::jmin (len, ins[i].getNumSamples()));
                auto o = render (p, in, 3.0, sr);
                for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, o, c, 0, mix.getNumSamples(), 0.2f);     // (headroom: no clipping in the file)
            }
            save (outDir.getChildFile (juce::String ("shape_") + az::shapeName (sh) + ".wav"), mix, sr);
        }
    }

    {   // THE ROOM EDITOR: a drawn room is checked, shared with linked tracks, sounds, can be undone and saved
        az::Outline bad; bad.pts = { { 0, 0 }, { 1, 1 }, { 1, 0 }, { 0, 1 } }; bad.mats.assign (4, -1);           // crossing walls
        az::Outline out; out.pts = { { 0, 0 }, { 0.3, 0 }, { 0.3, 0.3 }, { 0, 0.3 } }; out.mats.assign (4, -1);    // the listener outside
        az::Outline ok; ok.pts = { { 0.1, 0 }, { 1, 0.1 }, { 0.9, 1 }, { 0.5, 0.75 }, { 0, 1 } }; ok.mats = { -1, -1, az::Glass, -1, -1 };
        check (! bad.valid() && ! out.valid() && ok.valid(), "drawn rooms: crossing walls and a listener outside are refused, a good one is taken");
        AzimothProcessor a, b; a.setParam ("link", 5); b.setParam ("link", 5);
        a.prepareToPlay (sr, 512); b.prepareToPlay (sr, 512);
        for (int i = 0; i < 2; ++i) { a.tickLink(); b.tickLink(); }
        a.undo.beginNewTransaction();
        const bool took = a.setCustomOutline (ok); a.setParam ("shape", (float) az::Custom);
        for (int i = 0; i < 3; ++i) { a.tickLink(); b.tickLink(); }
        check (took && (int) b.param ("shape") == az::Custom && b.customOutline() == a.customOutline() && b.customOutline().mats[2] == az::Glass,
               "a drawn room (5 corners, one glass wall) reaches the linked track");
        auto o1 = render (b, imp, 6.0, sr);
        check (finite (o1) && rmsDb (o1, 0, o1.getNumSamples() - 4800, o1.getNumSamples()) < -80, "the linked track plays the drawn room, and it dies away");
        // a wall's own material: every wall curtains against the default plaster: a shorter room
        auto curt = ok; curt.mats.assign (5, az::Curtains);
        a.setParam ("link", 0); a.setParam ("mode", az::Hall); a.setParam ("decay", 0);
        a.setCustomOutline (ok); a.prepareToPlay (sr, 512); auto plain = render (a, imp, 4.0, sr);
        a.setCustomOutline (curt); a.prepareToPlay (sr, 512); auto soft = render (a, imp, 4.0, sr);
        const double p1 = rmsDb (plain, 0, (int) (1.0 * sr), (int) (1.5 * sr)), p2 = rmsDb (soft, 0, (int) (1.0 * sr), (int) (1.5 * sr));
        check (p1 - p2 > 10, juce::String::formatted ("walls given their own material (curtains): the room is %.0f dB quieter at 1 s", p1 - p2));
        // undo goes back through the drawing
        auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (80); };
        pump(); a.undo.beginNewTransaction();
        auto moved = ok; moved.pts[3] = { 0.5, 0.6 }; a.setCustomOutline (moved); pump();
        a.undo.undo(); pump();
        check (a.customOutline() == curt, "undo puts the moved corner back");
        a.setCustomOutline (ok); a.setParam ("shape", (float) az::Custom);
        check (a.saveUserPreset ("Drawn room") && (a.setCustomOutline (moved), a.loadPreset ("Drawn room")) && a.customOutline() == ok, "a user preset keeps the drawn room");
        az::userPresetDir().getChildFile ("Drawn room.azpreset").deleteFile();
    }

    {   int okF = 0; for (int sh = 0; sh < az::Custom; ++sh) okF += az::factoryOutline (sh).valid() ? 1 : 0;
        check (okF == az::Custom, juce::String (okF) + " of 13 factory shapes are valid drawings (EDIT can start from any)"); }
    {   // CURVED WALLS: a bend bows a wall into an arc of 6 pieces; checked, shared, saved; it changes the reflections; still quick
        az::Outline r; r.pts = { { 0.1, 0.05 }, { 0.9, 0.05 }, { 0.9, 0.95 }, { 0.1, 0.95 } }; r.mats.assign (4, -1); r.bends = { 0.0f, 0.0f, 0.0f, 0.0f };
        auto apse = r; apse.bends[0] = 0.06f;                       // the back wall bowed out (a concave mirror behind the listener)
        auto bay = r;  bay.bends[0] = -0.2f;                        // ... bowed in
        auto out = r;  out.bends[2] = 0.3f;                         // the front wall bowed past the box
        auto many = r; for (auto& b : many.bends) b = -0.1f;        // 4 curves, all bowed in = 24 pieces: fine
        az::Outline tooMany; for (int i = 0; i < 6; ++i) { const double a = 2 * az::PI * i / 6 - az::PI / 2; tooMany.pts.push_back ({ 0.5 + 0.45 * std::cos (a), 0.5 + 0.45 * std::sin (a) }); }
        tooMany.mats.assign (6, -1); tooMany.bends.assign (6, -0.05f);   // 6 curves = 36 pieces
        check (apse.valid() && bay.valid() && many.valid() && ! out.valid() && ! tooMany.valid() && (int) az::pieces (apse).pts.size() == 9,
               juce::String ("curved walls: checked (past the box: \"") + (out.problem() ? out.problem() : "-") + "\", 36 pieces: \"" + (tooMany.problem() ? tooMany.problem() : "-") + "\")");
        const auto back = az::outlineFrom (az::outlineText (bay));
        check (back == bay && std::abs (back.bend (0) + 0.2f) < 1e-3, "a bend survives the session text");
        AzimothProcessor a, b; a.setParam ("link", 6); b.setParam ("link", 6);
        a.prepareToPlay (sr, 512); b.prepareToPlay (sr, 512);
        for (int i = 0; i < 2; ++i) { a.tickLink(); b.tickLink(); }
        a.setCustomOutline (bay); a.setParam ("shape", (float) az::Custom);
        for (int i = 0; i < 3; ++i) { a.tickLink(); b.tickLink(); }
        check (b.customOutline() == bay, "a curved wall reaches the linked track");
        auto erOf = [&] (const az::Outline& o)
        {
            AzimothProcessor p; p.setParam ("link", 0); p.setParam ("mode", az::Chamber); p.setParam ("az", 20); p.setParam ("dist", 3);
            p.setCustomOutline (o); p.setParam ("shape", (float) az::Custom); p.prepareToPlay (sr, 512);
            return render (p, imp, 4.0, sr);
        };
        auto e0 = erOf (r), e1 = erOf (apse), e2 = erOf (bay);
        auto diffDb = [&] (const juce::AudioBuffer<float>& x, const juce::AudioBuffer<float>& y)
        { double d = 0, rf = 0; for (int c = 0; c < 2; ++c) for (int i = (int) (0.004 * sr); i < (int) (0.12 * sr); ++i) { d += std::pow (x.getSample (c, i) - y.getSample (c, i), 2); rf += std::pow (y.getSample (c, i), 2); } return 10 * std::log10 (d / rf); };
        check (finite (e1) && finite (e2) && diffDb (e1, e0) > -10 && diffDb (e2, e0) > -10 && rmsDb (e2, 0, e2.getNumSamples() - 4800, e2.getNumSamples()) < -80,
               juce::String::formatted ("a back wall bowed out / in changes the early reflections (%.0f / %.0f dB from straight), and dies away", diffDb (e1, e0), diffDb (e2, e0)));
        az::Outline big; for (int i = 0; i < 8; ++i) { const double a2 = 2 * az::PI * i / 8 - az::PI / 2 + 0.2; big.pts.push_back ({ 0.5 + 0.48 * std::cos (a2), 0.5 + 0.48 * std::sin (a2) }); }
        big.mats.assign (8, -1); big.bends.assign (8, 0.0f); for (int i = 0; i < 4; ++i) big.bends[(size_t) (2 * i)] = -0.08f;   // 4 + 24 = 28 pieces
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto paths = az::planPaths (az::pieces (big), 24, 36);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        check (big.valid() && ! paths.empty() && ms < 200, juce::String::formatted ("a %d-piece room's paths found in %.0f ms", (int) az::pieces (big).pts.size(), ms));
    }
    {   // TREE: off by default and in every preset; on, only the reverb's sides change (its mono sum stays), shaped like TARE's TREE
        AzimothProcessor d; const bool offNew = d.param ("tree") < 0.5f;
        d.setParam ("tree", 1); d.loadPreset (az::nameOf (az::factoryPresets().front())); const bool offPreset = d.param ("tree") < 0.5f;
        juce::AudioBuffer<float> burst (2, (int) (0.3 * sr)); burst.clear(); juce::Random rnd (21);
        for (int i = 0; i < burst.getNumSamples(); ++i) { const float v = (rnd.nextFloat() * 2 - 1) * 0.3f * std::exp (-i / (0.05f * (float) sr)); burst.setSample (0, i, v); burst.setSample (1, i, v); }
        auto make = [&] (bool tree) { auto p = std::make_unique<AzimothProcessor>(); p->setParam ("link", 0); p->setParam ("place", 1); p->setParam ("mix", 100); p->setParam ("decay", 2.5f);
                                      p->setParam ("tree", tree ? 1.0f : 0.0f); p->setParam ("treeAmt", 100); p->prepareToPlay (sr, 512); return p; };
        auto a = make (false), b = make (true);
        const auto oa = render (*a, burst, 3.0, sr), ob = render (*b, burst, 3.0, sr);
        if (std::getenv ("AZ_TREE_DUMP") != nullptr) { save (juce::File ("/tmp/az_tree_off.wav"), oa, sr); save (juce::File ("/tmp/az_tree_on.wav"), ob, sr); }
        double monoDiff = 0, monoPk = 0;
        for (int i = 0; i < oa.getNumSamples(); ++i) { const double ma = oa.getSample (0, i) + oa.getSample (1, i), mb = ob.getSample (0, i) + ob.getSample (1, i); monoDiff = std::max (monoDiff, std::abs (ma - mb)); monoPk = std::max (monoPk, std::abs (ma)); }
        // the side's level in a band (a third of an octave either side), on and off: the tail after the burst, by FFT
        auto sideDb = [&] (const juce::AudioBuffer<float>& o, double hz)
        {   const int from = (int) (0.35 * sr), order = 17, N = 1 << order; juce::dsp::FFT fft (order); std::vector<float> d ((size_t) N * 2, 0.0f);
            for (int i = 0; i < N && from + i < o.getNumSamples(); ++i) d[(size_t) i] = 0.5f * (o.getSample (0, from + i) - o.getSample (1, from + i));
            fft.performFrequencyOnlyForwardTransform (d.data()); double e = 0;
            for (int k = 1; k < N / 2; ++k) { const double f = k * sr / N; if (f > hz / 1.26 && f < hz * 1.26) e += (double) d[(size_t) k] * d[(size_t) k]; }
            return 10 * std::log10 (e + 1e-20); };
        const double d1k = sideDb (ob, 1000) - sideDb (oa, 1000), d250 = sideDb (ob, 250) - sideDb (oa, 250), d45 = sideDb (ob, 4500) - sideDb (oa, 4500), d16 = sideDb (ob, 16000) - sideDb (oa, 16000);
        check (offNew && offPreset && monoPk > 1e-3 && monoDiff < 1e-4 * std::max (1.0, monoPk) && std::abs (d1k) < 0.5 && d250 > 1.0 && d45 > 1.0 && d16 < -8.0 && finite (ob),
               juce::String::formatted ("TREE: off when new and after a preset; on, the reverb's mono sum unchanged (largest difference %.1e of %.2f); its sides %+.1f dB at 250 Hz, %+.1f at 1 kHz, %+.1f at 4.5 kHz, %+.1f at 16 kHz",
                                        monoDiff, monoPk, d250, d1k, d45, d16));
    }
    {   // undo: two changes, undo one, redo it
        AzimothProcessor p; p.setParam ("link", 0);
        auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (120); };
        p.undo.beginNewTransaction(); p.setParam ("decay", 3.0f); pump();
        p.undo.beginNewTransaction(); p.setParam ("decay", 6.0f); pump();
        p.undo.undo(); pump();
        const float u = p.param ("decay");
        p.undo.redo(); pump();
        check (approx (u, 3.0f, 0.01f) && approx (p.param ("decay"), 6.0f, 0.01f), juce::String::formatted ("undo: decay 6 -> %.1f, redo -> %.1f", u, p.param ("decay")));
    }
    {   // CPU: seconds of audio per second of work, per copy
        auto speed = [&] (std::function<void (AzimothProcessor&)> set, const juce::AudioChannelSet& out)
        {
            AzimothProcessor p; p.setParam ("link", 0); set (p); makeSurround (p, out); p.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> v (2, (int) (8 * sr)); for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, vocal, c, 0, v.getNumSamples());
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); renderN (p, v, 0.0); const auto t1 = juce::Time::getMillisecondCounterHiRes();
            return 8000.0 / (t1 - t0);
        };
        const double a = speed ([] (AzimothProcessor&) {}, juce::AudioChannelSet::stereo());
        const double b = speed ([] (AzimothProcessor& p) { p.setParam ("render", 1); }, juce::AudioChannelSet::stereo());
        const double c = speed ([] (AzimothProcessor& p) { p.setParam ("place", 1); }, juce::AudioChannelSet::stereo());
        const double d = speed ([] (AzimothProcessor&) {}, juce::AudioChannelSet::create7point1point4());
        const double e = speed ([] (AzimothProcessor& p) { p.setParam ("place", 1); }, juce::AudioChannelSet::create7point1point4());
        check (a > 5 && c > 5 && e > 2, juce::String::formatted ("speed (x real time, one copy, Hall): PLACE headphones %.0f, speakers %.0f, CLASSIC %.0f, PLACE 7.1.4 %.0f, CLASSIC 7.1.4 %.0f", a, b, c, d, e));
    }

    if (auto* path = std::getenv ("AZ_VST3"))
    {   // the built VST3, loaded as a host would: stereo, then 7.1.4 with the sidechain on
        juce::VST3PluginFormat fmt; juce::OwnedArray<juce::PluginDescription> found;
        fmt.findAllTypesForFile (found, path);
        juce::String err;
        auto inst = found.isEmpty() ? nullptr : fmt.createInstanceFromDescription (*found[0], sr, 512, err);
        check (inst != nullptr, "VST3 loads in a host " + err);
        if (inst != nullptr)
        {
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (juce::AudioChannelSet::stereo()); l.inputBuses.add (juce::AudioChannelSet::stereo());
            l.outputBuses.add (juce::AudioChannelSet::create7point1point4());
            const bool ok = inst->setBusesLayout (l);
            inst->prepareToPlay (sr, 512);
            juce::AudioBuffer<float> b (12, 512); juce::MidiBuffer m; double e = 0;
            for (int k = 0; k < 200; ++k) { b.clear(); b.setSample (0, 0, k % 50 == 0 ? 1.0f : 0.0f); inst->processBlock (b, m); for (int c = 0; c < 12; ++c) e += b.getRMSLevel (c, 0, 512); }
            check (ok && e > 0 && std::isfinite (e), juce::String::formatted ("VST3 takes 7.1.4 + sidechain (%d params) and renders", inst->getParameters().size()));
            std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
            check (ed != nullptr && ed->getWidth() > 0, "VST3 window opens");
            ed.reset(); inst->releaseResources();
        }
    }
    std::printf ("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
