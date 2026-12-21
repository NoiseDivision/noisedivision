// MgShot outDir : renders the MERGE window to PNGs with made-up samples loaded
#include "Common.h"
#include "PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 1;
    const juce::File out (argv[1]); out.createDirectory();
    MergeProcessor p; p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto shot = [&] (const juce::String& name)
    {
        p.renderNow(); juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        std::printf ("%s %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
    };
    if (argc > 2 && juce::String (argv[2]) == "release")
    {
        // the pictures for the website and the manual, at the size they are published in
        auto big = [&] (const juce::String& name)
        {
            p.renderNow(); juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2200.0f / 1280.0f);
            juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
            std::printf ("%s %dx%d\n", name.toRawUTF8(), img.getWidth(), img.getHeight());
        };
        auto set = [&] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        p.addLayer (sig::wav (sig::Snare, "snare_fat_room")); p.addLayer (sig::wav (sig::Top, "noise_burst")); p.addLayer (sig::wav (sig::Clap, "clap_dry")); p.addLayer (sig::wav (sig::SnareRim, "snare_tight_rim"));
        p.setLayer (1, MergeProcessor::Part, 1.0f); p.setLayer (2, MergeProcessor::Gain, -3.0f);
        set ("own0", 1 + 8); set ("own1", 1); set ("own2", 1 + 4); set ("own3", 2 + 4);
        set ("atk1", 3.0f); set ("sus3", -4.0f); set ("mAtk", 4.0f); set ("mPump", 2.5f); set ("mSus", -3.0f); set ("match", 1.0f); set ("output", -6.0f);
        { mg::Edit e; e.gain = { { 0, 1.0f }, { 45, 0.85f }, { 160, 0.0f } }; e.filtType = mg::filtHigh; e.cutoff = 900; e.atk = 3; p.setLayerEdit (2, e); }
        ed->resized(); big ("main");
        { mg::Edit e; e.gain = { { 0, 1.0f }, { 70, 0.8f }, { 260, 0.0f } }; e.pitch = { { 0, 0.62f }, { 22, 0.5f } }; e.drive = { { 0, 1.0f }, { 50, 0.25f } };
          e.filtType = mg::filtHigh; e.cutoff = 120; e.reso = 15; e.distType = mg::distSoft; e.driveDb = 10; e.eqMid = -1.5f; e.eqHigh = 2.0f; e.atk = 4; e.sus = -3; e.pan = 0.1f; p.setLayerEdit (3, e); }
        auto press = [&] (const juce::String& text, int which)
        {
            std::vector<juce::TextButton*> found; std::function<void (juce::Component*)> walk = [&] (juce::Component* c) { if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getButtonText().startsWith (text) && b->isVisible() && b->getParentComponent()->isVisible()) found.push_back (b); for (auto* k : c->getChildren()) walk (k); };
            walk (ed.get()); if ((int) found.size() > which && found[(size_t) which]->onClick) found[(size_t) which]->onClick();
        };
        press ("EDIT", 3); big ("edit-level");
        press ("PITCH", 0); big ("edit-pitch");
        press ("DRIVE", 0); big ("edit-drive");
        return 0;
    }
    shot ("empty");
    p.addLayer (sig::wav (sig::Kick, "kick main")); p.addLayer (sig::wav (sig::Snare, "snare crack")); p.addLayer (sig::wav (sig::Top, "clap top"));
    shot ("three-layers");
    p.setLayer (1, MergeProcessor::Part, 1.0f); p.addSub(); p.apvts.getParameter ("match")->setValueNotifyingHost (1.0f);
    ed->resized(); shot ("front-sub-tune");
    {   // EDIT on the snare: a shorter tail, a pitch fall, a high pass, some drive on the attack only
        mg::Edit e; e.gain = { { 0, 1.0f }, { 60, 0.8f }, { 220, 0.0f } }; e.pitch = { { 0, 0.75f }, { 25, 0.5f } };
        e.filtType = mg::filtHigh; e.cutoff = 140; e.distType = mg::distSoft; e.driveDb = 14; e.drive = { { 0, 1.0f }, { 40, 0.2f } }; e.atk = 4; e.sus = -5; e.pan = 0.15f;
        p.setLayerEdit (1, e);
        std::vector<juce::TextButton*> found; std::function<void (juce::Component*)> walk = [&] (juce::Component* c) { if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getButtonText() == "EDIT" && b->isVisible() && b->getParentComponent()->isVisible()) found.push_back (b); for (auto* k : c->getChildren()) walk (k); };
        walk (ed.get()); if (found.size() > 1 && found[1]->onClick) found[1]->onClick();
        shot ("layer-edit");
        std::vector<juce::TextButton*> tabs; std::function<void (juce::Component*)> walk2 = [&] (juce::Component* c) { if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getButtonText().startsWith ("PITCH") && b->getParentComponent()->isVisible()) tabs.push_back (b); for (auto* k : c->getChildren()) walk2 (k); };
        walk2 (ed.get()); if (! tabs.empty() && tabs[0]->onClick) tabs[0]->onClick();
        shot ("layer-edit-pitch");
        {   // dragging a dot: press on the PITCH line's second point (25 ms, the middle) and move the mouse in 20 steps
            EnvView* ev = nullptr; std::function<void (juce::Component*)> find = [&] (juce::Component* c) { if (auto* e = dynamic_cast<EnvView*> (c)) ev = e; for (auto* k : c->getChildren()) find (k); }; find (ed.get());
            if (ev != nullptr)
            {
                const auto pl = ev->getLocalBounds().toFloat().reduced (8, 8); const float span = juce::jlimit (60.0f, 4000.0f, p.latest()->layers[1].shapeMs);
                const juce::Point<float> from (pl.getX() + pl.getWidth() * std::sqrt (25.0f / span), pl.getBottom() - pl.getHeight() * 0.5f), to (from.x + 150.0f, from.y - 60.0f);
                auto at = [&] (juce::Point<float> q, bool drag) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), q, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, ev, ev, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, drag); };
                ev->mouseDown (at (from, false));
                for (int i = 1; i <= 20; ++i) { ev->mouseDrag (at (from + (to - from) * (i / 20.0f), true)); if (i % 5 == 0) { p.renderNow(); juce::MessageManager::getInstance()->runDispatchLoopUntil (60); } }
                ev->mouseUp (at (to, true));
                const auto e2 = p.layerEdit (1); const float wantV = 0.5f + 60.0f / pl.getHeight();
                const bool ok = e2.pitch.size() == 2 && std::abs (e2.pitch[1].v - wantV) < 0.02f && e2.pitch[1].ms > 60.0f;
                std::printf ("drag: the dot went from 25 ms, 0.50 to %.0f ms, %.2f (wanted about %.2f) (%s)\n", e2.pitch.size() == 2 ? e2.pitch[1].ms : -1.0f, e2.pitch.size() == 2 ? e2.pitch[1].v : -1.0f, wantV, ok ? "ok" : "FAIL");
            }
            else std::printf ("drag: no envelope view found (FAIL)\n");
            shot ("layer-edit-dragged");
        }
    }
    for (int i = 0; i < 4; ++i) p.addLayer (sig::wav (sig::Top, "extra " + juce::String (i)));
    ed->resized(); shot ("eight-layers");

    return 0;
}
