// Renders the SHEAR UI to PNGs (one per SHEAR BY view, plus a 2x one), with audio run through first.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetManager.h"

static void feed (ShearProcessor& p, double seconds)
{
    const double fs = 48000; const int block = 512;
    juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
    static double t = 0, ph = 0; juce::Random rnd (3);
    for (int b = 0; b < (int) (seconds * fs / block); ++b)
    {
        for (int i = 0; i < block; ++i)
        {
            const double beat = std::fmod (t, 0.5), f = 55.0 * (std::fmod (t, 2.0) < 1.0 ? 1.0 : 1.5);
            ph += f / fs; ph -= std::floor (ph);
            double v = 0.3 * (2 * ph - 1) + 0.15 * std::sin (2 * juce::MathConstants<double>::pi * ph * 2);
            v += 0.5 * std::exp (-beat * 30) * std::sin (2 * juce::MathConstants<double>::pi * (50 + 200 * std::exp (-beat * 40)) * beat);
            v += 0.06 * std::exp (-std::fmod (t + 0.25, 0.5) * 60) * (rnd.nextFloat() * 2 - 1);
            buf.setSample (0, i, (float) v); buf.setSample (1, i, (float) v);
            t += 1.0 / fs;
        }
        p.processBlock (buf, midi);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? argv[1] : "/tmp/shear_shots");
    out.createDirectory();
    ShearProcessor p;
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setVisible (true);
    auto set = [&] (const char* id, float v) { auto* prm = p.apvts.getParameter (id); if (prm == nullptr) return; prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    struct V { const char* name; float axis; int slices; int sel; };
    const V views[] = { { "band", 0, 3, 2 }, { "texture", 1, 3, 1 }, { "polarity", 2, 2, 1 }, { "time", 3, 3, 0 }, { "band4", 0, 4, 3 } };
    set ("type3", 11); set ("drive3", 14);
    if (argc > 2) { set ("type1", (float) shr::WallFuzz); set ("type2", (float) shr::Chebyshev); set ("type3", (float) shr::Cassette); set ("type4", (float) shr::Bitwise); } set ("fMix", 100); set ("fb", 35);
    for (auto& v : views)
    {
        set ("axis", v.axis); set ("slices", (float) v.slices); p.setSelectedSlice (v.sel);
        for (int k = 0; k < 8; ++k) { feed (p, 0.11); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (juce::String (v.name) + ".png"));
        os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        if (juce::String (v.name) == "band")
        {
            auto img2 = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            juce::FileOutputStream os2 (out.getChildFile ("band_2x.png")); os2.setPosition (0); os2.truncate(); png.writeImageToStream (img2, os2);
        }
    }
    // BAND grown from 3 to 4 (clean band in below), a value being typed
    {
        set ("axis", 0); set ("slices", 3); set ("type1", (float) shr::Tube); set ("drive1", 8);
        for (int k = 0; k < 4; ++k) { feed (p, 0.11); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
        p.setSliceCount (4); p.setSelectedSlice (2);
        for (int k = 0; k < 8; ++k) { feed (p, 0.11); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
        std::function<void (juce::Component&)> findK = [&] (juce::Component& c)
        {
            if (auto* k = dynamic_cast<Knob*> (&c)) if (k->paramId == "drive3") k->startTyping();
            for (auto* ch : c.getChildren()) findK (*ch);
        };
        findK (*ed);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile ("band_grow.png")); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
    }
    // the LFOs: a preset with four of them, then the editor open on a shark fin and on a random shape
    {
        ed.reset (p.createEditor()); ed->setVisible (true);   // fresh: nothing left being typed
        p.presets->load (juce::String::fromUTF8 ("BASS \xc2\xb7 NEURO RIP"));
        p.setSelectedSlice (2);
        auto shot = [&] (const char* name, float scale = 2.0f)
        {
            for (int k = 0; k < 10; ++k) { feed (p, 0.08); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
            juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile (name)); os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
        };
        shot ("lfo_rings.png");
        p.setRouteBypass (1, {}, true); p.hoverSource = 0;
        shot ("lfo_hover.png");
        p.setRouteBypass (1, {}, false); p.hoverSource = -1;
        LfoPanel* panel = nullptr;
        std::function<void (juce::Component&)> find = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { if (auto* l = dynamic_cast<LfoPanel*> (ch)) panel = l; find (*ch); } };
        find (*ed);
        if (panel != nullptr)
        {
            p.selectedLfo = 0; panel->onEditor (true); shot ("lfo_editor.png"); shot ("lfo_editor_2x.png", 2.0f);
            p.selectedLfo = 3; panel->onEditor (true); shot ("lfo_random.png");
            panel->onEditor (false);
            p.presets->load (juce::String::fromUTF8 ("BASS \xc2\xb7 SHEAR SPLIT")); shot ("filter_shear.png");
            // CYCLE: BEND and SYNC in the slices and the scope
            p.presets->load (juce::String::fromUTF8 ("808 \xc2\xb7 BEND PUNCH")); p.setSelectedSlice (1);
            for (int w = 0; w < 4; ++w) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
            shot ("cycle_bend.png");
            set ("type1", (float) shr::CycleSync); set ("drive1", 14); set ("char1", 30);
            for (int w = 0; w < 4; ++w) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
            shot ("cycle_sync.png");
            // DIFFUSER at a few settings (the view shows a saw through it)
            const float dset[6][3] = { { 900, 50, 80 }, { 300, 15, 55 }, { 2500, 80, 100 }, { 400, 50, 85 }, { 200, 30, 70 }, { 1500, 40, 40 } };
            for (int k = 0; k < 6; ++k)
            {
                set ("fType", (float) shr::FDiffuser); set ("fMix", 100); set ("cutoff", dset[k][0]); set ("res", dset[k][1]); set ("morph", dset[k][2]);
                for (int w = 0; w < 4; ++w) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                shot (("filter_diffuser_" + juce::String (k) + ".png").toRawUTF8());
            }
            // a loud bass in BAND: the spectrum must fit; an LFO sweeping the NOTCH > PEAK: the view must follow it
            p.presets->load (juce::String::fromUTF8 ("REESE \xc2\xb7 NOTCH TO PEAK")); p.setSelectedSlice (2);
            for (int w = 0; w < 10; ++w) { feed (p, 0.11); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
            shot ("band_fit_lfo_a.png");
            for (int w = 0; w < 30; ++w) { feed (p, 0.11); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
            shot ("band_fit_lfo_b.png");
            p.presets->load (juce::String::fromUTF8 ("FX \xc2\xb7 METAL ROOM")); shot ("filter_reverb.png");
            ResonatePanel* rp = nullptr;
            std::function<void (juce::Component&)> findR = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { if (auto* r = dynamic_cast<ResonatePanel*> (ch)) rp = r; findR (*ch); } };
            findR (*ed);
            p.presets->load (juce::String::fromUTF8 ("BASS \xc2\xb7 FM INTO SLICES")); p.setSelectedSlice (2);
            if (rp != nullptr) rp->showTab (1);
            shot ("mod_carrier.png");
            HelpOverlay* ho = nullptr;
            std::function<void (juce::Component&)> findH = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { if (auto* h = dynamic_cast<HelpOverlay*> (ch)) ho = h; findH (*ch); } };
            findH (*ed);
            if (ho != nullptr) { ho->setVisible (true); ho->toFront (false); shot ("help.png"); ho->setVisible (false); }
            if (rp != nullptr) rp->showTab (0);
            p.presets->load (juce::String::fromUTF8 ("BASS \xc2\xb7 VOWEL TALK")); panel->showView (1); shot ("env.png");
            p.presets->load (juce::String::fromUTF8 ("BASS \xc2\xb7 SHEAR SPLIT")); panel->showView (2); shot ("macro.png");
            ShearUI* ui = nullptr;
            std::function<void (juce::Component&)> findU = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { if (auto* u = dynamic_cast<ShearUI*> (ch)) ui = u; findU (*ch); } };
            findU (*ed);
            p.presets->load (juce::String::fromUTF8 ("BASS \xc2\xb7 REESE TEETH")); set ("type2", (float) shr::Draw); p.setSelectedSlice (2); panel->showView (0);
            if (ui != nullptr) ui->openCurve (1);
            shot ("draw.png");
            panel->onEditor (false);
            p.presets->load (juce::String::fromUTF8 ("MIX \xc2\xb7 WIDE DIRT")); shot ("midside.png");
            // 1.1: the EQ open (PRE, a low boost and a bell), REJECT in the filter, GLUE in OTT
            p.presets->load (juce::String::fromUTF8 ("BASS \xc2\xb7 NEURO RIP")); p.setSelectedSlice (2);
            set ("eqLoG", 6); set ("eqLoF", 90); set ("eqB1G", 9); set ("eqB1F", 1800); set ("eqB1Q", 1.6f); set ("eqB2G", -5); set ("eqB2F", 5000);
            set ("fType", (float) shr::FReject); set ("cutoff", 900); set ("morph", 40); set ("res", 75); set ("fMix", 100);
            set ("glueMode", 1); set ("glue", 60);
            EqEditor* eqe = nullptr;
            std::function<void (juce::Component&)> findE = [&] (juce::Component& c) { for (auto* ch : c.getChildren()) { if (auto* e = dynamic_cast<EqEditor*> (ch)) eqe = e; findE (*ch); } };
            findE (*ed);
            if (eqe != nullptr) { eqe->setVisible (true); eqe->toFront (false); }
            shot ("eq_reject_ott.png");
            set ("morph", 15); set ("res", 100); shot ("reject_narrow.png"); set ("morph", 75); set ("res", 40); shot ("reject_wide.png");
            if (eqe != nullptr) eqe->setVisible (false);
        }
    }
    // website: presets at 2x (hero and gallery)
    ed.reset (p.createEditor()); ed->setVisible (true);   // fresh: nothing left being typed
    for (auto* pr : { "BASS \xc2\xb7 NEURO RIP", "DRUMS \xc2\xb7 HIP HOP PUNCH", "VOCAL \xc2\xb7 RASP", "BASS \xc2\xb7 FM THEN FUZZ", "REESE \xc2\xb7 DARK WALL", "MASTER \xc2\xb7 KISS", "BASS \xc2\xb7 SAG PLUCK" })
    {
        p.presets->load (juce::String::fromUTF8 (pr)); p.setSelectedSlice (1);
        for (int k = 0; k < 14; ++k) { feed (p, 0.11); juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png; juce::FileOutputStream os (out.getChildFile ("site_" + juce::String::fromUTF8 (pr).fromFirstOccurrenceOf (" ", false, false).trim().replace (" ", "_").toLowerCase() + ".png"));
        os.setPosition (0); os.truncate(); png.writeImageToStream (img, os);
    }
    ed.reset();
    return 0;
}
