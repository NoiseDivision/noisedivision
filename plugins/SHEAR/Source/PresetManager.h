#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ShearDSP.h"
#include "LfoShapes.h"
#include <BinaryData.h>
#include <functional>
#include <algorithm>
#include <utility>
#include <vector>

// Factory presets (built in) plus user presets saved as small XML files in
//   Windows: %APPDATA%\SHEAR\Presets
//   macOS:   ~/Library/Application Support/SHEAR/Presets
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : apvts (s) {}
    std::function<void()> onModChanged;      // the processor rebuilds the LFO routing

    static constexpr int kMaxDescription = 70;

    static juce::File getUserDir()
    {
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support");
       #endif
        return base.getChildFile ("SHEAR").getChildFile ("Presets");
    }

    // the groups in the order the list shows them (presets keep their own order inside a group)
    static const juce::StringArray& groupOrder()
    {
        static const juce::StringArray g { "BASS", "REESE", "808", "DRUMS", "KICK", "SNARE", "PERC", "SYNTH", "LEAD", "PAD", "KEYS",
                                           "VOCAL", "TEXTURE", "FX", "LO-FI", "MIX", "MASTER" };
        return g;
    }
    static juce::StringArray getFactoryNames()
    {
        static const juce::StringArray sorted = []
        {
            std::vector<std::pair<int, juce::String>> v;
            int i = 0;
            for (auto& f : factory())
            {
                const auto grp = groupOf (f.name);
                const int gi = grp.isEmpty() ? -1 : (groupOrder().contains (grp) ? groupOrder().indexOf (grp) : groupOrder().size());
                v.push_back ({ gi * 1000 + i++, f.name });
            }
            std::sort (v.begin(), v.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
            juce::StringArray n; for (auto& e : v) n.add (e.second);
            return n;
        }();
        return sorted;
    }
    static juce::StringArray getUserNames()
    {
        juce::StringArray names;
        for (const auto& f : getUserDir().findChildFiles (juce::File::findFiles, false, "*.shearpreset"))
            names.add (f.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    }
    static juce::StringArray getAllNames() { auto a = getFactoryNames(); a.addArray (getUserNames()); return a; }
    static bool isFactory (const juce::String& name) { return getFactoryNames().contains (name); }
    static juce::String getDescription (const juce::String& name)
    {
        for (auto& f : factory()) if (f.name == name) return f.description;
        if (auto xml = juce::parseXML (fileFor (name))) { auto d = xml->getStringAttribute ("description").trim(); if (d.isNotEmpty()) return d; }
        return "Your preset";
    }
    // the group a factory preset belongs to (the part before " · ")
    static juce::String groupOf (const juce::String& name) { return name.containsChar (0xb7) ? name.upToFirstOccurrenceOf (juce::String::fromUTF8 (" ·"), false, false) : juce::String(); }

    juce::String getCurrentName() const { return apvts.state.getProperty ("presetName", "INIT").toString(); }
    void setCurrentName (const juce::String& n) { apvts.state.setProperty ("presetName", n, nullptr); }

    bool load (const juce::String& name)
    {
        if (apvts.undoManager != nullptr) apvts.undoManager->beginNewTransaction ("Preset " + name);
        for (const auto& f : factory())
            if (f.name == name && f.xml != nullptr)
            {   // a factory preset kept as its file (made in SHEAR and saved)
                if (auto xml = juce::parseXML (juce::String::fromUTF8 (f.xml))) { applyXml (*xml, name); return true; }
                return false;
            }
            else if (f.name == name)
            {
                for (auto* p : apvts.processor.getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                        rp->setValueNotifyingHost (rp->getDefaultValue());
                for (const auto& [id, v] : f.values) setParam (id, v);
                // the LFOs: shapes and routes
                clearMod();
                auto lt = juce::ValueTree ("LFOS"), rt = juce::ValueTree ("ROUTES");
                for (int i = 0; i < lfo::kLfos; ++i)
                    if (f.shapes[(size_t) i] != nullptr)
                    {
                        const auto sh = lfo::factoryShape (f.shapes[(size_t) i]);
                        juce::ValueTree c ("LFO");
                        c.setProperty ("index", i, nullptr); c.setProperty ("points", lfo::toString (sh), nullptr);
                        c.setProperty ("random", sh.random, nullptr); c.setProperty ("grid", sh.grid, nullptr); c.setProperty ("name", sh.name, nullptr);
                        lt.appendChild (c, nullptr);
                    }
                for (auto& r : f.routes)
                {
                    juce::ValueTree c ("R");
                    c.setProperty ("lfo", r.lfo, nullptr); c.setProperty ("param", r.id, nullptr); c.setProperty ("depth", r.depth, nullptr);
                    rt.appendChild (c, nullptr);
                }
                auto ct = juce::ValueTree ("CURVES");
                for (int i = 0; i < 4; ++i)
                    if (f.curves[(size_t) i] != nullptr)
                    {
                        const auto sh = lfo::curveShape (f.curves[(size_t) i]);
                        juce::ValueTree c ("CURVE");
                        c.setProperty ("index", i, nullptr); c.setProperty ("points", lfo::toString (sh), nullptr); c.setProperty ("grid", sh.grid, nullptr); c.setProperty ("name", sh.name, nullptr);
                        ct.appendChild (c, nullptr);
                    }
                apvts.state.appendChild (lt, apvts.undoManager); apvts.state.appendChild (rt, apvts.undoManager); apvts.state.appendChild (ct, apvts.undoManager);
                setCurrentName (name);
                if (onModChanged) onModChanged();
                return true;
            }
        if (auto xml = juce::parseXML (fileFor (name))) { applyXml (*xml, name); return true; }
        return false;
    }
    // a preset as a file (a user's, or a factory one kept as its file): every control, the LFOs, routes and curves
    void applyXml (const juce::XmlElement& xml, const juce::String& name)
    {
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                setParam (rp->paramID, xml.hasAttribute (rp->paramID) ? (float) xml.getDoubleAttribute (rp->paramID) : rp->convertFrom0to1 (rp->getDefaultValue()));
        clearMod();
        for (auto* tag : { "LFOS", "ROUTES", "CURVES" })
            if (auto* e = xml.getChildByName (tag)) apvts.state.appendChild (juce::ValueTree::fromXml (*e), apvts.undoManager);
        setCurrentName (name);
        if (onModChanged) onModChanged();
    }

    juce::String save (const juce::String& requested, const juce::String& description)
    {
        auto name = juce::File::createLegalFileName (requested.trim());
        if (name.isEmpty()) return {};
        if (isFactory (name)) name << " (User)";
        juce::XmlElement xml ("ShearPreset");
        xml.setAttribute ("name", name);
        xml.setAttribute ("description", description.trim().substring (0, kMaxDescription));
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                xml.setAttribute (rp->paramID, (double) rp->convertFrom0to1 (rp->getValue()));
        for (auto* tag : { "LFOS", "ROUTES", "CURVES" })
            if (auto t = apvts.state.getChildWithName (tag); t.isValid())
                if (auto e = t.createXml()) xml.addChildElement (e.release());
        if (! getUserDir().createDirectory().wasOk() || ! xml.writeTo (fileFor (name))) return {};
        setCurrentName (name);
        return name;
    }

    bool remove (const juce::String& name)
    {
        if (isFactory (name)) return false;
        const bool ok = fileFor (name).deleteFile();
        if (ok && getCurrentName() == name) setCurrentName ("INIT");
        return ok;
    }

    struct FRoute { int lfo; const char* id; float depth; };
    struct Factory
    {
        juce::String name, description;
        std::vector<std::pair<juce::String, float>> values;
        std::vector<FRoute> routes {};                                 // LFO (0..3) -> control, depth -1..1
        std::array<const char*, lfo::kLfos> shapes { nullptr, nullptr, nullptr, nullptr };   // preset shape names (null: the default)
        std::array<const char*, 4> curves { nullptr, nullptr, nullptr, nullptr };          // DRAW curves per slice (null: SOFT S)
        const char* xml = nullptr;                                     // a preset file in the plugin (Assets/Presets): the rest is unused
    };
    // a factory preset made in SHEAR and saved as a file (Assets/Presets, built into the plugin)
    static Factory fromFile (const juce::String& name, const juce::String& description, const char* xmlData)
    {
        Factory f; f.name = name; f.description = description; f.xml = xmlData; return f;
    }
    static const std::vector<Factory>& factory()
    {
        using namespace shr;
        auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
        // slices: type, drive (dB), character (%), bias (%), mix (%), level (dB)
        static const std::vector<Factory> f {
            { "INIT", "Three bands: the sub clean, triode body, soft-clipped top", {} },

            // ---- BASS
            { u ("BASS · REESE TEETH"), "Sub stays clean, the body growls, the top folds",
              { { "type2", Triode }, { "drive2", 14 }, { "char2", 60 }, { "type3", Fold }, { "drive3", 10 }, { "char3", 45 }, { "smix3", 80 },
                { "xo1", 110 }, { "xo2", 1400 }, { "fType", FClassic }, { "fSlice", 3 }, { "cutoff", 3200 }, { "morph", 15 }, { "res", 35 }, { "fMix", 100 } } },
            { u ("BASS · 808 PHONE"), "Harmonics so an 808 reads on small speakers, sub untouched",
              { { "slices", 2 }, { "xo1", 90 }, { "type2", Harmonics }, { "drive2", 10 }, { "char2", 30 }, { "smix2", 85 } } },
            { u ("BASS · MIDNIGHT"), "Germanium weight above the sub",
              { { "slices", 2 }, { "xo1", 70 }, { "type2", Germ }, { "drive2", 16 }, { "char2", 40 }, { "tilt", -15 } } },
            { u ("BASS · VOWEL TALK"), "Distorted mids talk through a moving vowel filter",
              { { "type2", Overdrive }, { "drive2", 20 }, { "char2", 55 }, { "type3", HardClip }, { "drive3", 12 }, { "xo1", 120 }, { "xo2", 2200 },
                { "fType", FVowel }, { "fSlice", 2 }, { "cutoff", 900 }, { "morph", 20 }, { "res", 60 }, { "fMix", 100 }, { "lfo1div", 1 }, { "lfo1trig", 1 } },
              { { 0, "morph", 0.700f } }, { "SINE", nullptr, nullptr, nullptr } },
            { u ("BASS · GROWL RESO"), "A tuned ring in the key under a folded body",
              { { "type2", Krush }, { "drive2", 6 }, { "char2", 55 }, { "type3", Fold }, { "drive3", 6 }, { "xo1", 100 }, { "xo2", 1800 },
                { "fb", 35 }, { "decay", 260 }, { "rTone", -20 }, { "fType", FClassic }, { "cutoff", 1400 }, { "morph", 40 }, { "res", 50 }, { "fMix", 60 }, { "smix2", 50 }, { "smix3", 50 } } },
            { u ("BASS · PLUS MINUS"), "Top halves tube-warm, bottom halves fold: rich, lopsided",
              { { "axis", Polarity }, { "type1", Tube }, { "drive1", 14 }, { "char1", 60 }, { "type2", Fold }, { "drive2", 4 }, { "char2", 10 }, { "polBias", 20 } } },
            { u ("BASS · STRING SUB"), "The bass excites a tuned string that follows MIDI",
              { { "slices", 2 }, { "xo1", 140 }, { "type2", Tape }, { "drive2", 14 }, { "fb", 30 }, { "decay", 700 }, { "rMode", 1 }, { "rThru", 0 } } },

            { u ("BASS · OCTAVE FUZZ"), "The body rectified an octave up, the sub clean",
              { { "slices", 2 }, { "xo1", 100 }, { "type2", Rectify }, { "drive2", 14 }, { "char2", 70 }, { "smix2", 70 } } },
            { u ("BASS · WALL"), "Two-stage fuzz with the mids scooped: a wall of sustain",
              { { "slices", 2 }, { "xo1", 90 }, { "type2", WallFuzz }, { "drive2", 6 }, { "char2", 60 }, { "tilt", -10 } } },
            { u ("BASS · SUB SPEAKS"), "One exact harmonic over the sub so it reads on phones",
              { { "slices", 2 }, { "xo1", 160 }, { "type1", Chebyshev }, { "drive1", 6 }, { "char1", 17 }, { "smix1", 60 }, { "type2", Clean } } },

            // ---- DRUMS
            { u ("DRUMS · NEON PUNCH"), "Triode bloom on every hit, blended in",
              { { "os", 3 }, { "axis", Time }, { "slices", 2 }, { "type1", Triode }, { "drive1", 6 }, { "type2", Clean }, { "cutHit", 25 }, { "mix", 70 } } },
            { u ("DRUMS · METAL HITS"), "The hits folded into clanky metal, the body left alone",
              { { "os", 3 }, { "axis", Time }, { "slices", 3 }, { "type1", MultiFold }, { "drive1", 20 }, { "char1", 80 }, { "type2", Clean }, { "type3", Clean },
                { "cutHit", 14 }, { "cutBody", 120 }, { "mix", 60 } } },
            { u ("SNARE · CRACK"), "Pentode edge on the crack, body untouched",
              { { "axis", Time }, { "slices", 2 }, { "type1", Pentode }, { "drive1", 3 }, { "type2", Clean }, { "cutHit", 30 }, { "heatLo", 150 } } },
            fromFile (u ("DRUMS · HIP HOP PUNCH"), "Fatter, louder drums with snap", BinaryData::hiphoppunch_shearpreset),

            // ---- TEXTURE (spectral)
            { u ("TEXTURE · TONE HARMONICS"), "Harmonics on the tones only, air and hits untouched",
              { { "axis", Texture }, { "slices", 3 }, { "type1", Harmonics }, { "drive1", 32 }, { "char1", 35 }, { "type2", Clean }, { "type3", Clean } } },
            { u ("TEXTURE · TAPE GHOST"), "Smeared into a washed, broken-tape blur",
              { { "axis", Texture }, { "slices", 3 }, { "type1", Smear }, { "drive1", 20 }, { "char1", 40 }, { "type2", Smear }, { "drive2", 16 }, { "type3", Clean }, { "mix", 60 } } },

            // ---- SYNTH / LEAD / FX
            { u ("FX · COMB METAL"), "Comb filter tuned to the key, rings like a pipe",
              { { "slices", 1 }, { "type1", Diode }, { "drive1", 3 }, { "fType", FComb }, { "fKey", 1 }, { "cutoff", 220 }, { "morph", 85 }, { "res", 75 }, { "fMix", 100 } } },
            { u ("FX · RESONANT ROOM"), "Long tuned feedback through the vowel filter",
              { { "slices", 1 }, { "type1", Tube }, { "drive1", 0 }, { "fb", 70 }, { "decay", 1800 }, { "rTone", 20 }, { "fType", FVowel }, { "morph", 50 }, { "res", 40 }, { "fMix", 0 }, { "mix", 35 } } },
            { u ("LO-FI · 8-BIT SAMPLER"), "Mu-law companding like an old 8-bit sampler",
              { { "slices", 1 }, { "type1", MuLaw }, { "drive1", 6 }, { "char1", 30 }, { "tilt", -15 } } },
            { u ("LO-FI · CASSETTE"), "Squeezed, worn top, a slow wobble",
              { { "slices", 1 }, { "type1", Cassette }, { "drive1", 10 }, { "char1", 70 } } },
            { u ("DRUMS · SAG BLOOM"), "Loud hits sag and bloom back like a tired amp",
              { { "os", 3 }, { "slices", 1 }, { "type1", Sag }, { "drive1", 26 }, { "char1", 70 }, { "mix", 85 } } },


            // ================= the big set: more combinations of splits, shapes, filters, ring and movement
            // ---- BASS
            { u ("BASS · GROWL STACK"), "Sub clean, stacked gain on the body, folds on top",
              { { "xo1", 110 }, { "xo2", 1200 }, { "type2", Stacked }, { "drive2", 14 }, { "char2", 40 }, { "type3", TriFold }, { "drive3", 4 }, { "char3", 20 }, { "smix3", 50 } } },   // gentler top folds: no click on every saw edge
            fromFile (u ("BASS · NEURO RIP"), "Four bands: sub clean, rectified low mids, wall fuzz, folded top", BinaryData::neurorip_shearpreset),
            { u ("BASS · TALKING WOBBLE"), "A vowel that talks in eighths over a fuzzed body",
              { { "slices", 2 }, { "xo1", 120 }, { "type2", GateFuzz }, { "drive2", 18 }, { "char2", 25 },
                { "fType", FVowel }, { "fSlice", 2 }, { "cutoff", 700 }, { "morph", 10 }, { "res", 70 }, { "fMix", 100 }, { "lfo1div", 2 }, { "lfo1trig", 1 }, { "lfo1smooth", 15 } },
              { { 0, "morph", 0.850f } }, { "SINE", nullptr, nullptr, nullptr } },
            { u ("BASS · HOLLOW SQUARE"), "Odd harmonics only: hollow and square, sub kept",
              { { "slices", 2 }, { "xo1", 100 }, { "type2", Poly }, { "drive2", 16 }, { "char2", 100 } } },
            { u ("BASS · WARM 3RD"), "A soft third harmonic over the whole bass",
              { { "slices", 1 }, { "type1", Chebyshev }, { "drive1", 6 }, { "char1", 17 }, { "smix1", 55 } } },
            { u ("BASS · SAG PLUCK"), "Plucks bloom and sag like an amp at its limit",
              { { "slices", 2 }, { "xo1", 90 }, { "type2", Sag }, { "drive2", 20 }, { "char2", 45 } } },
            { u ("BASS · BROKEN SPEAKER"), "Transistor buzz with the top rolled off",
              { { "slices", 2 }, { "xo1", 80 }, { "type2", Transistor }, { "drive2", 18 }, { "char2", 70 }, { "tilt", -35 } } },
            { u ("BASS · SPLIT HALVES"), "Upper half tape-warm, lower half wall fuzz",
              { { "axis", Polarity }, { "type1", Tape }, { "drive1", 12 }, { "type2", WallFuzz }, { "drive2", 14 }, { "char2", 40 }, { "polBias", -15 } } },
            { u ("BASS · ONE SIDE FOLD"), "Only the lower half folds: a lopsided, vocal edge",
              { { "axis", Polarity }, { "type1", Clean }, { "type2", TriFold }, { "drive2", 0 }, { "char2", 55 }, { "polBias", 10 } } },
            { u ("BASS · SUB HARMONIC RING"), "A ring an octave under, following the key",
              { { "slices", 2 }, { "xo1", 120 }, { "type2", Saturate }, { "drive2", 10 }, { "fb", 45 }, { "decay", 500 }, { "rTone", -40 }, { "rPitch", 0.25f }, { "rThru", 0 } } },
            { u ("BASS · ACID SQUELCH"), "Resonant low-pass jumping on every note",
              { { "slices", 1 }, { "type1", Diode }, { "drive1", 8 }, { "char1", 60 },
                { "fType", FClassic }, { "fPost", 0 }, { "cutoff", 500 }, { "morph", 0 }, { "res", 80 }, { "fDrive", 8 }, { "fMix", 100 }, { "lfo1sync", 1 }, { "lfo1hz", 3.33f }, { "lfo1trig", 3 } },
              { { 0, "cutoff", 0.240f } }, { "SHARK FALL", nullptr, nullptr, nullptr } },
            { u ("BASS · TONE ONLY GRIT"), "The notes get harmonics, the noise and attacks stay clean",
              { { "axis", Texture }, { "slices", 2 }, { "type1", Stacked }, { "drive1", 12 }, { "char1", 60 }, { "type2", Clean } } },

            // ---- REESE
            fromFile (u ("REESE · DARK WALL"), "Wall fuzz on the body, phaser drifting on top", BinaryData::darkwall_shearpreset),
            { u ("REESE · WIDE COMB"), "A comb tuned to the key, left and right apart",
              { { "xo1", 120 }, { "xo2", 2000 }, { "type2", Overdrive }, { "drive2", 14 }, { "type3", Foldback }, { "drive3", 8 }, { "char3", 40 },
                { "fType", FComb }, { "fKey", 1 }, { "cutoff", 330 }, { "morph", 80 }, { "res", 55 }, { "spread", 7 }, { "fMix", 65 } } },
            { u ("REESE · MOVING VOWEL"), "Slow vowel sweep across a fuzzed mid band",
              { { "slices", 2 }, { "xo1", 150 }, { "type2", Stacked }, { "drive2", 16 }, { "char2", 55 },
                { "fType", FVowel }, { "fSlice", 2 }, { "cutoff", 900 }, { "res", 60 }, { "fMix", 100 }, { "lfo1div", 2 }, { "lfo1trig", 1 }, { "lfo1smooth", 120 } },
              { { 0, "morph", 1.000f } }, { "SINE", nullptr, nullptr, nullptr } },

            // REESE with a NOTCH > PEAK that wanders: MORPH sits near flat and drifts between a slight notch and a
            // slight peak, CUTOFF drifts with it; smooth random at 4 and 8 bars (both bipolar, around the knob)
            fromFile (u ("REESE · SLOW NOTCH"), "A soft notch that wanders through the body over 8 bars", BinaryData::slownotch_shearpreset),
            { u ("REESE · BREATHING PEAK"), "A gentle peak that rises and sinks on its own, 4 bars at a time",
              { { "xo1", 100 }, { "xo2", 3000 }, { "type2", WallFuzz }, { "drive2", 10 }, { "char2", 40 }, { "type3", Tape }, { "drive3", 8 },
                { "fType", FNotchPeak }, { "cutoff", 1100 }, { "morph", 58 }, { "res", 35 }, { "fMix", 100 },
                { "lfo1div", 1 }, { "lfo1bi", 1 }, { "lfo1smooth", 200 }, { "lfo2div", 0 }, { "lfo2bi", 1 }, { "lfo2smooth", 200 } },
              { { 0, "cutoff", 0.09f }, { 1, "morph", 0.05f } }, { "SMOOTH RANDOM", "DRIFT", nullptr, nullptr } },
            { u ("REESE · WIDE WANDER"), "Left and right notches apart, drifting closer and further over 8 bars",
              { { "xo1", 120 }, { "xo2", 2200 }, { "type2", Overdrive }, { "drive2", 14 }, { "char2", 55 }, { "type3", Foldback }, { "drive3", 6 }, { "char3", 30 },
                { "fType", FNotchPeak }, { "cutoff", 800 }, { "morph", 34 }, { "res", 45 }, { "spread", 5 }, { "fMix", 100 },
                { "lfo1div", 0 }, { "lfo1bi", 1 }, { "lfo1smooth", 250 }, { "lfo2div", 0 }, { "lfo2bi", 1 }, { "lfo2smooth", 250 },
                { "lfo3div", 1 }, { "lfo3bi", 1 }, { "lfo3smooth", 250 } },
              { { 0, "cutoff", 0.08f }, { 1, "spread", 0.10f }, { 2, "morph", 0.07f } }, { "DRIFT", "SMOOTH RANDOM", "SMOOTH RANDOM", nullptr } },
            { u ("REESE · HOLLOW DRIFT"), "Wider, hollow notch on the whole growl, slowly moving",
              { { "xo1", 90 }, { "xo2", 1800 }, { "type2", Tube }, { "drive2", 14 }, { "char2", 60 }, { "type3", SoftClip }, { "drive3", 8 },
                { "fType", FNotchPeak }, { "cutoff", 500 }, { "morph", 34 }, { "res", 20 }, { "fMix", 85 },
                { "lfo1div", 0 }, { "lfo1bi", 1 }, { "lfo1smooth", 300 }, { "lfo2div", 1 }, { "lfo2bi", 1 }, { "lfo2smooth", 300 } },
              { { 0, "cutoff", 0.10f }, { 1, "morph", 0.06f } }, { "SMOOTH RANDOM", "DRIFT", nullptr, nullptr } },
            fromFile (u ("REESE · NOTCH TO PEAK"), "One band drifting from a soft notch to a soft peak and back, over 8 bars", BinaryData::notchtopeak_shearpreset),
            { u ("REESE · GLASS SHIMMER"), "A thin peak high on the body: a slow, glassy shimmer",
              { { "slices", 2 }, { "xo1", 130 }, { "type2", Stacked }, { "drive2", 16 }, { "char2", 60 },
                { "fType", FNotchPeak }, { "cutoff", 2400 }, { "morph", 58 }, { "res", 70 }, { "fMix", 100 }, { "tilt", -10 },
                { "lfo1div", 1 }, { "lfo1bi", 1 }, { "lfo1smooth", 200 }, { "lfo2div", 0 }, { "lfo2bi", 1 }, { "lfo2smooth", 200 } },
              { { 0, "cutoff", 0.07f }, { 1, "morph", 0.06f } }, { "SMOOTH RANDOM", "SMOOTH RANDOM", nullptr, nullptr } },
            // ---- 808
            { u ("808 · DISTORTED TAIL"), "The hit clean, the tail fuzzes up as it rings",
              { { "axis", Time }, { "slices", 2 }, { "type1", Clean }, { "type2", Stacked }, { "drive2", 6 }, { "char2", 45 }, { "cutHit", 60 } } },
            { u ("808 · CLIPPED THUMP"), "Hard-clipped attack, round tail",
              { { "axis", Time }, { "slices", 2 }, { "type1", HardClip }, { "drive1", 12 }, { "type2", Tube }, { "drive2", 6 }, { "cutHit", 25 } } },
            { u ("808 · OCTAVE GROWL"), "Rectified body: the 808 growls an octave up, the sub stays",
              { { "slices", 2 }, { "xo1", 70 }, { "type2", Rectify }, { "drive2", 16 }, { "char2", 80 }, { "smix2", 65 } } },
            { u ("808 · TRAP SATURATION"), "Even harmonics for weight, a touch of clip",
              { { "slices", 1 }, { "type1", Poly }, { "drive1", 12 }, { "char1", 15 }, { "clip", 1 } } },
            // CYCLE: BEND and SYNC reshape each cycle of the note (they follow the 808's pitch, slides too)
            { u ("808 · BEND PUNCH"), "Each cycle bent towards its start: punchy and talking, no fuzz",
              { { "slices", 1 }, { "type1", CycleBend }, { "drive1", 3.6f }, { "char1", 50 }, { "glue", 20 } } },

            // ---- DRUMS
            { u ("DRUMS · OP-AMP SMACK"), "Op-amp rails on the hits, the room left alone",
              { { "os", 3 }, { "axis", Time }, { "slices", 2 }, { "type1", OpAmp }, { "drive1", 3 }, { "char1", 30 }, { "type2", Clean }, { "cutHit", 18 } } },
            { u ("DRUMS · CRUSHED ROOM"), "Clean hits, the room crushed to 8-bit",
              { { "os", 3 }, { "axis", Time }, { "slices", 2 }, { "type1", Clean }, { "type2", MuLaw }, { "drive2", 3 }, { "char2", 50 }, { "cutHit", 30 } } },
            { u ("DRUMS · TRANSIENT FUZZ"), "Only the attacks fuzz: snappy and dirty",
              { { "os", 3 }, { "axis", Time }, { "slices", 3 }, { "type1", GateFuzz }, { "drive1", 16 }, { "char1", 20 }, { "type2", Clean }, { "type3", Clean },
                { "cutHit", 10 }, { "cutBody", 100 } } },
            { u ("DRUMS · NOISE TO DUST"), "The top of the kit (hats, snare air) turned to bit dust, the rest warmed",
              { { "os", 3 }, { "slices", 2 }, { "xo1", 4500 }, { "type1", Tube }, { "drive1", 6 }, { "type2", Bitwise }, { "drive2", 6 }, { "char2", 40 }, { "smix2", 60 } } },
            { u ("DRUMS · BUS CONSOLE"), "Console weight on the kit, the top slightly softened",
              { { "os", 3 }, { "xo1", 120 }, { "xo2", 5000 }, { "type1", Console }, { "drive1", 8 }, { "type2", Console }, { "drive2", 6 }, { "type3", Slew }, { "drive3", 4 }, { "char3", 30 } } },
            { u ("DRUMS · RESONANT KIT"), "Every hit rings a note in the key",
              { { "os", 3 }, { "axis", Time }, { "slices", 2 }, { "type1", Saturate }, { "drive1", 8 }, { "type2", Clean },
                { "fb", 40 }, { "decay", 350 }, { "rTone", 20 }, { "rPitch", 0.75f }, { "rThru", 0 } } },

            // ---- KICK
            { u ("KICK · BEATER BITE"), "Bitwise click on the beater, clean boom",
              { { "axis", Time }, { "slices", 2 }, { "type1", Bitwise }, { "drive1", 4 }, { "char1", 30 }, { "smix1", 50 }, { "type2", Clean }, { "cutHit", 8 } } },
            { u ("KICK · HARD TECHNO"), "Clipped hit, overdriven body, rumble tail",
              { { "axis", Time }, { "slices", 3 }, { "type1", HardClip }, { "drive1", 14 }, { "type2", Overdrive }, { "drive2", 16 }, { "char2", 60 },
                { "type3", WallFuzz }, { "drive3", 14 }, { "char3", 50 }, { "cutHit", 10 }, { "cutBody", 80 }, { "tilt", -10 } } },
            { u ("KICK · ROUND SAG"), "Sag rounds the punch into a softer bloom",
              { { "axis", Time }, { "slices", 2 }, { "type1", Clean }, { "type2", Sag }, { "drive2", 26 }, { "char2", 65 }, { "cutHit", 15 } } },

            // ---- SNARE
            { u ("SNARE · FOLDED BODY"), "The crack clean, the body folded into ring",
              { { "axis", Time }, { "slices", 2 }, { "type1", Clean }, { "type2", TriFold }, { "drive2", 1 }, { "char2", 5 }, { "cutHit", 12 } } },
            { u ("SNARE · TRASHY"), "Noise rectified and gated: trashy and loud",
              { { "axis", Texture }, { "slices", 2 }, { "type1", Tube }, { "drive1", 8 }, { "type2", Rectify }, { "drive2", 14 }, { "char2", 100 }, { "smix2", 60 }, { "mix", 40 } } },
            { u ("SNARE · TUNED RING"), "The snare excites a ring tuned to the key",
              { { "axis", Time }, { "slices", 2 }, { "type1", Pentode }, { "drive1", 12 }, { "type2", Clean },
                { "fb", 50 }, { "decay", 250 }, { "rPitch", 0.75f }, { "fType", FClassic }, { "morph", 50 }, { "cutoff", 2000 }, { "res", 30 } } },

            // ---- PERC
            { u ("PERC · METAL CLANG"), "Multi-fold and comb: clanky metal",
              { { "slices", 1 }, { "type1", MultiFold }, { "drive1", 10 }, { "char1", 70 },
                { "fType", FComb }, { "cutoff", 600 }, { "morph", 90 }, { "res", 60 }, { "fMix", 70 } } },
            { u ("PERC · WOODEN"), "Short sine drive and a vowel: woody knocks",
              { { "axis", Time }, { "slices", 2 }, { "type1", SineDrive }, { "drive1", 4 }, { "char1", 20 }, { "type2", Clean },
                { "fType", FVowel }, { "cutoff", 800 }, { "morph", 75 }, { "res", 50 }, { "fMix", 60 } } },

            // ---- SYNTH
            { u ("SYNTH · WARPED HARMONICS"), "Spectral harmonics on the tones, wobble in time",
              { { "axis", Texture }, { "slices", 2 }, { "type1", Harmonics }, { "drive1", 20 }, { "char1", 60 }, { "type2", Clean }, { "lfo1div", 8 }, { "lfo1trig", 1 } },
              { { 0, "drive1", 0.500f } }, { "SINE", nullptr, nullptr, nullptr } },
            { u ("SYNTH · DIGITAL ARP"), "Mu-law grit gating in sixteenths",
              { { "slices", 1 }, { "type1", MuLaw }, { "drive1", 8 }, { "char1", 70 }, { "mix", 60 }, { "lfo1div", 14 }, { "lfo1trig", 1 }, { "lfo1smooth", 5 } },
              { { 0, "mix", 0.600f } }, { "SINE", nullptr, nullptr, nullptr } },

            // ---- LEAD

            // ---- PAD
            { u ("PAD · TAPE HAZE"), "Cassette wear and a slow phaser",
              { { "slices", 1 }, { "type1", Cassette }, { "drive1", 6 }, { "char1", 80 }, { "fType", FPhaser }, { "cutoff", 700 }, { "morph", 40 }, { "res", 40 }, { "fMix", 50 }, { "lfo1div", 2 }, { "lfo1trig", 1 }, { "lfo1smooth", 200 } },
              { { 0, "cutoff", 0.160f } }, { "SINE", nullptr, nullptr, nullptr } },
            { u ("PAD · SHIMMER RING"), "A bright ring through the vowel, high up",
              { { "slices", 1 }, { "type1", Console }, { "drive1", 4 }, { "fb", 55 }, { "decay", 2500 }, { "rTone", 40 }, { "rPitch", 1.0f },
                { "fType", FVowel }, { "morph", 60 }, { "res", 40 }, { "fMix", 30 } } },
            { u ("PAD · GRAIN CLOUD"), "Tones smeared, the noise scrambled",
              { { "axis", Texture }, { "slices", 2 }, { "type1", Smear }, { "drive1", 18 }, { "char1", 50 }, { "type2", Scramble }, { "drive2", 14 }, { "char2", 40 }, { "mix", 70 } } },

            // ---- KEYS
            { u ("KEYS · OLD UPRIGHT"), "Console warmth and a softened top",
              { { "slices", 2 }, { "xo1", 2500 }, { "type1", Console }, { "drive1", 8 }, { "type2", Slew }, { "drive2", 2 }, { "char2", 40 } } },

            // ---- VOCAL
            { u ("VOCAL · RADIO PHONE"), "Mu-law in a narrow band",
              { { "slices", 1 }, { "type1", MuLaw }, { "drive1", 10 }, { "char1", 60 }, { "heatLo", 300 }, { "heatHi", 3500 } } },
            { u ("VOCAL · AGGRO"), "Transistor bite on the mids, air kept",
              { { "slices", 3 }, { "xo1", 250 }, { "xo2", 5000 }, { "type1", Clean }, { "type2", Transistor }, { "drive2", 12 }, { "char2", 40 }, { "type3", Clean }, { "mix", 60 } } },

            // ---- FX
            { u ("FX · SINGING BOWL"), "A long ring through the comb, in the key",
              { { "slices", 1 }, { "type1", Clean }, { "fb", 75 }, { "decay", 3500 }, { "rTone", 30 }, { "rPitch", 0.75f },
                { "fType", FComb }, { "fKey", 1 }, { "morph", 85 }, { "res", 40 }, { "fMix", 40 }, { "mix", 60 } } },

            // ---- LO-FI
            { u ("LO-FI · VHS"), "Cassette wobble, mu-law grit, dark",
              { { "slices", 2 }, { "xo1", 2000 }, { "type1", Cassette }, { "drive1", 8 }, { "char1", 100 }, { "type2", MuLaw }, { "drive2", 6 }, { "char2", 50 }, { "tilt", -30 } } },
            { u ("LO-FI · DUSTY SAMPLER"), "Bits and a soft top, like an old sampler",
              { { "slices", 1 }, { "type1", Bits }, { "drive1", 10 }, { "char1", 45 }, { "heatHi", 12000 }, { "tilt", -25 } } },


            // ================= LFO presets: shapes, randoms, several LFOs at once
            { u ("BASS · ALIVE GROWL"), "Random vowels and a drifting drive: never the same twice",
              { { "slices", 2 }, { "xo1", 120 }, { "type2", WallFuzz }, { "drive2", 12 }, { "char2", 50 },
                { "fType", FVowel }, { "fSlice", 2 }, { "cutoff", 850 }, { "morph", 30 }, { "res", 60 }, { "fMix", 100 }, { "lfo1div", 2 }, { "lfo2div", 3 } },
              { { 0, "morph", 0.6f }, { 1, "drive2", 0.25f } }, { "SMOOTH RANDOM", "DRIFT", nullptr, nullptr } },
            { u ("BASS · MOVING SPLIT"), "The crossover itself sweeps: the fuzz walks up and down the bass",
              { { "xo1", 100 }, { "xo2", 700 }, { "type2", GateFuzz }, { "drive2", 14 }, { "char2", 30 }, { "type3", Tube }, { "drive3", 6 },
                { "lfo1div", 2 }, { "lfo1bi", 1 } },
              { { 0, "xo2", 0.18f } }, { "TRIANGLE", nullptr, nullptr, nullptr } },
            { u ("REESE · DRIFTING"), "Width and filter that drift on their own",
              { { "xo1", 110 }, { "xo2", 1500 }, { "type2", Stacked }, { "drive2", 12 }, { "type3", Saturate }, { "drive3", 8 },
                { "fType", FComb }, { "fKey", 1 }, { "cutoff", 220 }, { "morph", 75 }, { "res", 45 }, { "fMix", 50 },
                { "lfo1div", 2 }, { "lfo1bi", 1 }, { "lfo2div", 5 } },
              { { 0, "spread", 0.3f }, { 1, "cutoff", 0.12f } }, { "DRIFT", "JITTER SINE", nullptr, nullptr } },
            { u ("DRUMS · RANDOM CRUSH"), "Random gates crush some beats, not others",
              { { "os", 3 }, { "xo1", 150 }, { "xo2", 3000 }, { "type1", Tube }, { "drive1", 4 }, { "type2", Bits }, { "drive2", 14 }, { "char2", 60 }, { "smix2", 0 },
                { "type3", MuLaw }, { "drive3", 6 }, { "smix3", 0 }, { "lfo1div", 3 } },
              { { 0, "smix2", 1.0f }, { 0, "smix3", 0.8f } }, { "RANDOM GATES", nullptr, nullptr, nullptr } },
            { u ("KICK · PUNCH ENVELOPE"), "Drive spikes on each kick, then lets go",
              { { "slices", 1 }, { "type1", Triode }, { "drive1", 0 }, { "lfo1sync", 1 }, { "lfo1hz", 6.0f }, { "lfo1trig", 3 } },
              { { 0, "drive1", 0.45f } }, { "EXP FALL", nullptr, nullptr, nullptr } },
            { u ("PAD · SPARKLE COMB"), "Random sparks open a comb in the key",
              { { "lfo1smooth", 15 }, { "slices", 1 }, { "type1", Console }, { "drive1", 6 }, { "fType", FComb }, { "fKey", 1 }, { "cutoff", 440 }, { "morph", 85 }, { "res", 55 }, { "fMix", 0 },
                { "lfo1div", 14 } },
              { { 0, "fMix", 0.7f } }, { "SPARKS", nullptr, nullptr, nullptr } },


            // ================= the new filters
            { u ("BASS · SHEAR SPLIT"), "SHEAR's own filter: two peaks splitting apart in time with the bar",
              { { "slices", 2 }, { "xo1", 110 }, { "type2", Stacked }, { "drive2", 12 }, { "char2", 45 },
                { "fType", FShear }, { "fSlice", 2 }, { "cutoff", 900 }, { "morph", 10 }, { "res", 55 }, { "fMix", 100 }, { "lfo1div", 1 } },
              { { 0, "morph", 0.40f } }, { "TRIANGLE", nullptr, nullptr, nullptr } },
            { u ("BASS · LADDER PLUCK"), "A 24 dB ladder snapping open on every note",
              { { "slices", 1 }, { "type1", Tube }, { "drive1", 10 }, { "fType", FLadder }, { "fPost", 0 }, { "cutoff", 250 }, { "morph", 100 }, { "res", 70 }, { "fMix", 100 },
                { "lfo1sync", 1 }, { "lfo1hz", 3.0f }, { "lfo1trig", 3 } },
              { { 0, "cutoff", 0.4f } }, { "EXP FALL", nullptr, nullptr, nullptr } },
            { u ("REESE · FLANGED"), "Fuzzed body through a slow, deep flanger",
              { { "xo1", 100 }, { "xo2", 1500 }, { "type2", WallFuzz }, { "drive2", 12 }, { "type3", Saturate }, { "drive3", 6 },
                { "fType", FFlanger }, { "cutoff", 900 }, { "morph", 70 }, { "res", 65 }, { "fMix", 60 } } },
            { u ("LEAD · DIFFUSED"), "All-pass smear: the lead turns into a laser chirp",
              { { "slices", 1 }, { "type1", OpAmp }, { "drive1", 14 }, { "fType", FDiffuser }, { "cutoff", 1500 }, { "morph", 70 }, { "res", 40 }, { "fMix", 70 } } },
            { u ("PAD · TINY ROOM"), "A small tuned room after soft saturation",
              { { "slices", 1 }, { "type1", Console }, { "drive1", 6 }, { "fType", FReverb }, { "fKey", 1 }, { "cutoff", 300 }, { "morph", 50 }, { "res", 60 }, { "fMix", 45 } } },
            { u ("FX · METAL ROOM"), "A bright, ringing metal box",
              { { "slices", 1 }, { "type1", HardClip }, { "drive1", 3 }, { "fType", FReverb }, { "cutoff", 900 }, { "morph", 100 }, { "res", 90 }, { "fMix", 55 }, { "mix", 65 } } },


            // ================= MOD: FM, AM, RM, PD moved by the carrier
            { u ("BASS · FM GROWL"), "FM on the body at twice the note, depth breathing in time",
              { { "slices", 2 }, { "xo1", 110 }, { "type2", ModFM }, { "drive2", 18 }, { "char2", 50 }, { "lfo1div", 3 } },
              { { 0, "drive2", 0.3f } }, { "SHARK FIN", nullptr, nullptr, nullptr } },
            { u ("BASS · RING OCTAVE"), "Ring mod an octave under the note: hollow and dark",
              { { "slices", 2 }, { "xo1", 100 }, { "type2", ModRM }, { "drive2", 28 }, { "char2", 25 }, { "tilt", -10 } } },
            { u ("BASS · PD BEND"), "Phase distortion above a clean sub: the bass gets a bright, talking edge",
              { { "slices", 2 }, { "xo1", 90 }, { "type2", ModPD }, { "drive2", 9 }, { "char2", 25 } } },
            fromFile (u ("BASS · FM THEN FUZZ"), "Four bands: clean sub, FM low mids, wall fuzz, folded top", BinaryData::fmthenfuzz_shearpreset),
            { u ("REESE · FM DETUNE"), "FM with the carrier a few cents off: slow beating movement",
              { { "xo1", 110 }, { "xo2", 1800 }, { "type2", ModFM }, { "drive2", 3.6f }, { "char2", 25 }, { "type3", Saturate }, { "drive3", 6 }, { "carFine", 9 } } },


            // ================= MOD on the whole sound
            fromFile (u ("BASS · FM INTO SLICES"), "FM on everything first, then the split distorts it: a Serum-style warp-then-drive growl", BinaryData::fmintoslices_shearpreset),
            { u ("BASS · SUB OCTAVE AM"), "AM on the whole bass from a carrier an octave down: a pulsing weight",
              { { "wmType", 2 }, { "wmDepth", 10 }, { "wmRatio", 25 }, { "carOct", -1 }, { "type2", Triode }, { "drive2", 8 } } },
            fromFile (u ("FX · PD EVERYTHING"), "Phase distortion bending the whole sound, an octave up", BinaryData::pdeverything_shearpreset),


            // ================= ENV, MACRO, DRAW, MID/SIDE
            { u ("FX · SIDECHAIN DUCK DIRT"), "The distortion ducks when the sidechain (a kick) hits: send it to the sidechain",
              { { "slices", 1 }, { "type1", Stacked }, { "drive1", 22 }, { "env1src", 1 }, { "env1att", 1 }, { "env1rel", 180 }, { "env1gain", 6 } },
              { { 4, "smix1", -0.9f } } },
            { u ("MIX · WIDE DIRT"), "The centre clean, the sides saturated: wider, still mono-safe",
              { { "axis", MidSide }, { "type1", Clean }, { "type2", Tape }, { "drive2", 14 } } },
            { u ("BASS · MONO BODY WIDE FUZZ"), "A warm middle and a fuzzed stereo edge",
              { { "axis", MidSide }, { "type1", Triode }, { "drive1", 6 }, { "type2", WallFuzz }, { "drive2", 14 }, { "char2", 50 }, { "heatLo", 120 } } },

            // ---- MIX
            { u ("MIX · SUB SAFE WARMTH"), "Warmth from 150 Hz up, the low end untouched",
              { { "slices", 1 }, { "type1", Cubic }, { "drive1", 8 }, { "char1", 40 }, { "heatLo", 150 } } },
            { u ("MASTER · CONSOLE GLUE"), "Gentle desk saturation across the mix",
              { { "slices", 1 }, { "type1", Console }, { "drive1", 6 }, { "char1", 40 } } },
            { u ("MASTER · TAPE AND AIR"), "Tape on the body, soft clip on the top",
              { { "slices", 2 }, { "xo1", 6000 }, { "type1", Tape }, { "drive1", 5 }, { "type2", Arctan }, { "drive2", 3 }, { "char2", 30 } } },

            // ---- MIX
            { u ("VOCAL · WARM GRIT"), "Triode grit that thickens a vocal",
              { { "slices", 2 }, { "xo1", 300 }, { "type1", Clean }, { "type2", Triode }, { "drive2", 12 }, { "mix", 70 } } },
            { u ("VOCAL · RASP"), "Pulls the hidden rasp up, blended in",
              { { "axis", Texture }, { "slices", 2 }, { "type1", Clean }, { "type2", SpecClip }, { "drive2", 16 }, { "char2", 35 }, { "mix", 70 } } },
            { u ("MASTER · KISS"), "A touch of tape, the low end clean",
              { { "slices", 2 }, { "xo1", 120 }, { "type1", Clean }, { "type2", Tape }, { "drive2", 6 } } },
            { u ("MIX · WARM GLUE"), "Gentle tube and saturation for buses",
              { { "type1", Tube }, { "drive1", 6 }, { "char1", 40 }, { "type2", Saturate }, { "drive2", 6 }, { "type3", SoftClip }, { "drive3", 4 }, { "char3", 30 }, { "glue", 30 } } },
            { u ("MASTER · GLUED BUS"), "Warm tape and glue that pulls the mix together",
              { { "slices", 2 }, { "xo1", 150 }, { "type1", Clean }, { "type2", Tape }, { "drive2", 8 }, { "char2", 40 }, { "glue", 45 }, { "lvlMatch", 1 } } },
            { u ("DRUMS · SQUASHED ROOM"), "Hard glue on crushed tails: a pumping room",
              { { "os", 3 }, { "axis", Time }, { "slices", 2 }, { "type1", Tube }, { "drive1", 10 }, { "type2", GateFuzz }, { "drive2", 18 }, { "cutHit", 20 }, { "glue", 85 }, { "mix", 25 } } },
            // 1.1: EQ, REJECT, GLUE OTT
            { u ("BASS · OTT GRIT"), "Triode and fuzz over a clean sub, squeezed hard from both sides by OTT",
              { { "slices", 3 }, { "xo1", 120 }, { "xo2", 1500 }, { "type1", Clean }, { "type2", Triode }, { "drive2", 10 }, { "char2", 45 },
                { "type3", WallFuzz }, { "drive3", 8 }, { "level3", -3 }, { "eqB1G", 6 }, { "eqB1F", 900 }, { "eqB1Q", 1.2f },
                { "glueMode", 1 }, { "glue", 55 } } },
            { u ("DRUMS · OTT SMASH"), "Tube and saturation, then OTT: the room and the tails come right up",
              { { "os", 3 }, { "slices", 2 }, { "xo1", 200 }, { "type1", Tube }, { "drive1", 8 }, { "type2", Saturate }, { "drive2", 10 },
                { "glueMode", 1 }, { "glue", 75 }, { "mix", 60 } } },
            { u ("VOCAL · BITE BOOST"), "The EQ pushes 2.5 kHz into the drive, so only the bite breaks up; REJECT takes the mud out after",
              { { "slices", 1 }, { "type1", Overdrive }, { "drive1", 9 }, { "char1", 40 }, { "eqB2G", 10 }, { "eqB2F", 2500 }, { "eqB2Q", 1.4f },
                { "eqLoG", -6 }, { "eqLoF", 150 }, { "fType", FReject }, { "fPost", 1 }, { "cutoff", 350 }, { "morph", 20 }, { "res", 15 }, { "fMix", 100 }, { "mix", 55 } } },
            { u ("FX · CARVED FUZZ"), "Gated fuzz with a hole cut through its middle, the top tamed after",
              { { "slices", 1 }, { "type1", GateFuzz }, { "drive1", 16 }, { "fType", FReject }, { "fPost", 1 }, { "cutoff", 1200 }, { "morph", 45 }, { "res", 70 },
                { "fMix", 100 }, { "eqPost", 1 }, { "eqHiG", -5 }, { "eqHiF", 6000 }, { "eqLoG", 4 }, { "eqLoF", 120 }, { "glue", 30 } } },
        };
        return f;
    }

private:
    void clearMod()
    {
        for (auto* tag : { "LFOS", "ROUTES", "CURVES" })
            for (auto t = apvts.state.getChildWithName (tag); t.isValid(); t = apvts.state.getChildWithName (tag)) apvts.state.removeChild (t, apvts.undoManager);
    }
    void setParam (const juce::String& id, float value)
    {
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (value));
    }
    static juce::File fileFor (const juce::String& name) { return getUserDir().getChildFile (name + ".shearpreset"); }

    juce::AudioProcessorValueTreeState& apvts;
};
