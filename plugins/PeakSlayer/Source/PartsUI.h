#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parts.h"

// SECTIONS - MANUAL: the part list (saved with the session) and its panel. Shared, identical in PEAKSLAYER and
// SNAPLINE; each plugin passes its three settings and its look.
namespace nd
{
struct PartSetting
{
    const char* id;          // the plugin's parameter id
    const char* label;       // column title
    float min, max;          // raw parameter units
    float shown;             // shown value = raw x shown
    int decimals;
    const char* unit;
};

struct PartsModel
{
    struct Part
    {
        juce::String name;
        double ppq = -1.0, sec = -1.0;
        float push = 0.0f, fadeMs = 0.0f;                           // GAIN (dB, -24..+24), FADE in (ms)
        bool hasPush = false;                                       // (absGain: the part sets GAIN; else the knob)
        std::array<float, PartsRuntime::kVals> val {};
        std::array<bool, PartsRuntime::kVals> has {};
    };
    std::vector<Part> parts;
    bool showBars = true;
    int knobEdits = 0;                                              // (counts settings a knob wrote into a part: the panel refreshes)
    // the knobs' own values: what a setting left empty plays (and where its knob goes back to). Kept with the session.
    std::array<float, PartsRuntime::kVals> base { std::nanf (""), std::nanf (""), std::nanf ("") };
    // absGain (SNAPLINE): a part's GAIN is the GAIN knob's value while it plays (empty: the knob), not an offset
    bool absGain = false; float gainMin = -24.0f, gainMax = 24.0f; float gainBase = std::nanf ("");

    double key (const Part& p, double bpm) const { return p.ppq >= 0 ? p.ppq * 60.0 / bpm : p.sec >= 0 ? p.sec : 1e12; }
    void sort (double bpm) { std::stable_sort (parts.begin(), parts.end(), [&] (const Part& a, const Part& b) { return key (a, bpm) < key (b, bpm); }); }

    void apply (PartsRuntime& rt) const
    {
        const int n = std::min ((int) parts.size(), PartsRuntime::kMax);
        for (int i = 0; i < n; ++i)
        {
            auto& s = rt.slots[(size_t) i]; const auto& p = parts[(size_t) i];
            s.ppq.store (p.ppq); s.sec.store (p.sec); s.fadeMs.store (p.fadeMs);
            // absGain: the offset from the knob's own GAIN to the part's (0 when the part leaves GAIN to the knob)
            s.push.store (absGain ? (p.hasPush && ! std::isnan (gainBase) ? p.push - gainBase : 0.0f) : p.push);
            // a setting left empty plays the knob's own value (once it's known), so the switch is sample-exact too
            for (int k = 0; k < PartsRuntime::kVals; ++k)
            {
                const bool b = ! std::isnan (base[(size_t) k]);
                s.val[(size_t) k].store (p.has[(size_t) k] ? p.val[(size_t) k] : (b ? base[(size_t) k] : 0.0f));
                s.has[(size_t) k].store (p.has[(size_t) k] || b);
            }
        }
        rt.gainBase.store (gainBase);
        rt.count.store (n); rt.manual.store (n > 0);                 // (the parts play whenever there are any)
    }
    juce::ValueTree toTree() const
    {
        juce::ValueTree t ("PARTS");
        t.setProperty ("bars", showBars, nullptr);
        for (int k = 0; k < PartsRuntime::kVals; ++k) if (! std::isnan (base[(size_t) k])) t.setProperty ("b" + juce::String (k), base[(size_t) k], nullptr);
        if (absGain) { t.setProperty ("gainAbs", true, nullptr); if (! std::isnan (gainBase)) t.setProperty ("gbase", gainBase, nullptr); }
        for (const auto& p : parts)
        {
            juce::ValueTree c ("PART");
            c.setProperty ("name", p.name, nullptr); c.setProperty ("ppq", p.ppq, nullptr); c.setProperty ("sec", p.sec, nullptr); c.setProperty ("fade", p.fadeMs, nullptr);
            if (! absGain || p.hasPush) c.setProperty ("push", p.push, nullptr);
            for (int k = 0; k < PartsRuntime::kVals; ++k) if (p.has[(size_t) k]) c.setProperty ("v" + juce::String (k), p.val[(size_t) k], nullptr);
            t.appendChild (c, nullptr);
        }
        return t;
    }
    // legacyGain (absGain): the GAIN knob as the session saved it; parts saved before GAIN was absolute had an offset to it
    void fromTree (const juce::ValueTree& t, float legacyGain = std::nanf (""))
    {
        parts.clear(); for (auto& b : base) b = std::nanf (""); gainBase = std::nanf (""); if (! t.isValid()) return;
        showBars = t.getProperty ("bars", true);
        for (int k = 0; k < PartsRuntime::kVals; ++k) if (t.hasProperty ("b" + juce::String (k))) base[(size_t) k] = (float) (double) t.getProperty ("b" + juce::String (k));
        const bool savedAbs = t.getProperty ("gainAbs", false);
        if (absGain) gainBase = t.hasProperty ("gbase") ? (float) (double) t.getProperty ("gbase") : legacyGain;
        for (const auto& c : t)
        {
            Part p; p.name = c.getProperty ("name").toString(); p.ppq = c.getProperty ("ppq", -1.0); p.sec = c.getProperty ("sec", -1.0); p.push = (float) (double) c.getProperty ("push", 0.0); p.fadeMs = (float) (double) c.getProperty ("fade", 0.0);
            if (absGain && savedAbs) p.hasPush = c.hasProperty ("push");
            else if (absGain)
            {   // an older session: GAIN was added to the knob; now it is the knob's value while the part plays
                p.hasPush = std::abs (p.push) > 1.0e-4f && ! std::isnan (legacyGain);
                if (p.hasPush) p.push = juce::jlimit (gainMin, gainMax, legacyGain + p.push);
            }
            for (int k = 0; k < PartsRuntime::kVals; ++k) { const juce::Identifier id ("v" + juce::String (k)); p.has[(size_t) k] = c.hasProperty (id); p.val[(size_t) k] = (float) (double) c.getProperty (id, 0.0); }
            parts.push_back (p);
        }
    }

    // bars: "33", "33.2", "33.2.50" (bar.beat.hundredths of a beat); time: "1:12.5", "72.5s"
    static bool parseStart (const juce::String& s0, double barLen, double beatLen, double& ppq, double& sec)
    {
        const auto s = s0.trim().toLowerCase();
        if (s.isEmpty()) return false;
        if (s.containsChar (':') || s.endsWithChar ('s'))
        {
            double v = 0;
            if (s.containsChar (':')) v = s.upToFirstOccurrenceOf (":", false, false).getDoubleValue() * 60.0 + s.fromFirstOccurrenceOf (":", false, false).trimCharactersAtEnd ("s").getDoubleValue();
            else v = s.trimCharactersAtEnd ("s").getDoubleValue();
            if (v < 0) return false;
            sec = v; ppq = -1.0; return true;
        }
        const auto t = juce::StringArray::fromTokens (s, ".", "");
        const int bar = t[0].getIntValue(); if (bar < 1) return false;
        const int beat = t.size() > 1 ? std::max (1, t[1].getIntValue()) : 1;
        const double frac = t.size() > 2 ? t[2].getDoubleValue() / 100.0 : 0.0;
        ppq = (bar - 1) * barLen + (beat - 1 + frac) * beatLen; sec = -1.0; return true;
    }
    static juce::String barsText (double ppq, double barLen, double beatLen)
    {
        const int bar = (int) std::floor (ppq / barLen + 1e-6);
        const double inBar = ppq - bar * barLen;
        const int beat = (int) std::floor (inBar / beatLen + 1e-6);
        const int hund = juce::roundToInt ((inBar / beatLen - beat) * 100.0);
        return juce::String (bar + 1) + "." + juce::String (beat + 1) + (hund > 0 && hund < 100 ? "." + juce::String (hund).paddedLeft ('0', 2) : juce::String());
    }
    static juce::String timeText (double sec)
    {
        const int m = (int) (sec / 60.0); const double s = sec - m * 60.0;
        return juce::String (m) + ":" + juce::String (s, 2).paddedLeft ('0', 5);
    }
};

struct PartsLook
{
    juce::Colour bg, panel, line, text, dim, accent, accentText, warn;
    std::function<juce::Font (float)> title, body;
};

// The knobs follow the parts. When a part with its own setting starts playing, that setting's knob moves to it (as a
// change from the plugin, so the DAW and the editor see it). While the part plays, turning the knob changes the part's
// setting, and typing a new value into the playing part's row moves the knob. A part that leaves a setting empty takes
// its knob back to the knob's own value (the model's base: turn the knob there to change it). Runs on the message thread (the processor owns it), so it works with the editor closed too.
class PartsKnobs : private juce::Timer
{
public:
    // gainId (SNAPLINE, with model.absGain): the GAIN knob follows the parts' GAIN too
    PartsKnobs (juce::AudioProcessorValueTreeState& s, PartsModel& m, PartsRuntime& r, std::array<const char*, PartsRuntime::kVals> ids, const char* gainId = nullptr)
        : model (m), rt (r)
    {
        for (int k = 0; k < PartsRuntime::kVals; ++k) params[(size_t) k] = dynamic_cast<juce::RangedAudioParameter*> (s.getParameter (ids[(size_t) k]));
        if (gainId != nullptr) gainParam = dynamic_cast<juce::RangedAudioParameter*> (s.getParameter (gainId));
        startTimerHz (30);
    }
    ~PartsKnobs() override { stopTimer(); }

private:
    // one knob: target = the playing part's value, or the knob's own value (base) when the part leaves it empty.
    // A part starting (or its row edited): the knob goes to the target. The knob turned: the part takes it if it has
    // its own value, else the knob's own value does. Returns 1: a part changed, 2: the base changed.
    int follow (juce::RangedAudioParameter& prm, bool started, bool has, float& partVal, float& base, float& lastPart, bool& lastHas, float& lastKnob)
    {
        const auto& range = prm.getNormalisableRange();
        const float eps = (range.end - range.start) * 1.0e-4f;
        const float kv = range.convertFrom0to1 (prm.getValue());
        int changed = 0;
        if (std::isnan (base)) { base = has ? (std::isnan (lastKnob) ? kv : lastKnob) : kv; changed = 2; }   // (first time: the knob as it is)
        const float target = has ? partVal : base;
        const bool edited = has && ! std::isnan (lastPart) && std::abs (partVal - lastPart) > eps;
        if (started || edited || has != lastHas)
        {
            if (std::abs (kv - target) > eps) set (prm, target);
        }
        else if (! std::isnan (lastKnob) && std::abs (kv - lastKnob) > eps)
        {
            if (has) { partVal = range.snapToLegalValue (kv); changed = 1; }
            else { base = range.snapToLegalValue (kv); changed = 2; }
        }
        lastPart = has ? partVal : std::nanf (""); lastHas = has;
        lastKnob = range.convertFrom0to1 (prm.getValue());
        return changed;
    }
    void timerCallback() override
    {
        const int cur = rt.current.load();
        const bool inPart = cur >= 0 && cur < (int) model.parts.size();
        const bool started = cur != lastCur;
        bool wrote = false, based = false;
        for (int k = 0; k < PartsRuntime::kVals; ++k)
        {
            auto* prm = params[(size_t) k]; if (prm == nullptr) continue;
            float dummy = 0.0f;
            const bool has = inPart && model.parts[(size_t) cur].has[(size_t) k];
            float& pv = inPart ? model.parts[(size_t) cur].val[(size_t) k] : dummy;
            const int c = follow (*prm, started, has, pv, model.base[(size_t) k], lastPart[(size_t) k], lastHas[(size_t) k], lastKnob[(size_t) k]);
            wrote = wrote || c == 1; based = based || c == 2;
        }
        if (gainParam != nullptr && model.absGain)
        {
            float dummy = 0.0f;
            const bool has = inPart && model.parts[(size_t) cur].hasPush;
            float& pv = inPart ? model.parts[(size_t) cur].push : dummy;
            const int c = follow (*gainParam, started, has, pv, model.gainBase, lastGainPart, lastGainHas, lastGainKnob);
            wrote = wrote || c == 1; based = based || c == 2;
        }
        if (wrote || based) model.apply (rt);
        if (wrote) ++model.knobEdits;
        lastCur = cur;
    }
    static void set (juce::RangedAudioParameter& p, float v)
    {
        p.beginChangeGesture(); p.setValueNotifyingHost (p.convertTo0to1 (v)); p.endChangeGesture();
    }
    PartsModel& model; PartsRuntime& rt;
    std::array<juce::RangedAudioParameter*, PartsRuntime::kVals> params {};
    juce::RangedAudioParameter* gainParam = nullptr;
    std::array<float, PartsRuntime::kVals> lastPart { std::nanf (""), std::nanf (""), std::nanf ("") }, lastKnob { std::nanf (""), std::nanf (""), std::nanf ("") };
    std::array<bool, PartsRuntime::kVals> lastHas {};
    float lastGainPart = std::nanf (""), lastGainKnob = std::nanf (""); bool lastGainHas = false;
    int lastCur = -2;
};

// the panel: shown over the plugin (click PARTS by SECTIONS)
class PartsPanel : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onClose, onChanged;

    PartsPanel (PartsModel& m, PartsRuntime& r, std::array<PartSetting, PartsRuntime::kVals> s, PartsLook lk)
        : model (m), rt (r), sets (s), look (lk)
    {
        for (auto* b : { &barsBtn, &timeBtn, &addBtn, &closeBtn }) { addAndMakeVisible (b); b->setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        barsBtn.onClick = [this] { model.showBars = true; changed(); };
        timeBtn.onClick = [this] { model.showBars = false; changed(); };
        addBtn.onClick = [this] { addAtPlayhead(); };
        closeBtn.onClick = [this] { if (onClose) onClose(); };
        addBtn.setTooltip ("Add a part where the DAW's cursor is now (put the cursor on the part's first beat).");
        closeBtn.setTooltip ("Close (the parts keep playing).");
        viewport.setViewedComponent (&rows, false); viewport.setScrollBarsShown (true, false); viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);
        // a typed value is kept without ENTER: a click anywhere off the field takes its focus (and keeps the value)
        setWantsKeyboardFocus (true); rows.panel = this;
        // the first part, from the song's start
        if (model.parts.empty()) { PartsModel::Part p; p.ppq = 0.0; p.sec = 0.0; p.name = "PART 1"; model.parts.push_back (p); model.apply (rt); if (onChanged) onChanged(); }
        rebuild(); startTimerHz (15);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        const auto r = frame();
        g.setColour (look.bg); g.fillRoundedRectangle (r, 10); g.setColour (look.line); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
        g.setFont (look.title (15)); g.setColour (look.text); g.drawText ("SECTIONS  -  PARTS", r.getX() + 18, r.getY() + 12, 260, 22, juce::Justification::centredLeft);
        g.setFont (look.body (11)); g.setColour (look.dim);
        g.drawText ("SHOW", (int) r.getX() + 236, (int) r.getY() + 12, 40, 22, juce::Justification::centredRight);
        // where the song is, and which part plays
        juce::String now = "NO SONG POSITION FROM THE HOST";
        if (rt.havePos.load())
            now = "NOW  " + PartsModel::barsText (std::max (0.0, rt.posPpq.load()), rt.posBarLen.load(), rt.posBeatLen.load()) + "   " + PartsModel::timeText (std::max (0.0, rt.posSec.load()));
        const int cur = rt.current.load();
        const juce::String part = cur >= 0 && cur < (int) model.parts.size() ? (model.parts[(size_t) cur].name.isNotEmpty() ? model.parts[(size_t) cur].name : "PART " + juce::String (cur + 1)) : juce::String ("BEFORE THE FIRST PART");
        g.setFont (look.body (12)); g.setColour (look.text); g.drawText (now, (int) r.getX() + 18, (int) r.getY() + 48, 260, 20, juce::Justification::centredLeft);
        g.setColour (look.accent); g.drawText ("PLAYING: " + part, (int) r.getX() + 280, (int) r.getY() + 48, 300, 20, juce::Justification::centredLeft);
        if (juce::Time::getMillisecondCounter() < flashUntil) { g.setColour (look.warn); g.drawText (flash, (int) r.getX() + 18, (int) r.getBottom() - 30, (int) r.getWidth() - 36, 18, juce::Justification::centredLeft); }
        else { g.setFont (look.body (10.5f)); g.setColour (look.dim); g.drawText (model.absGain ? "GAIN and the settings: the knobs move to them while the part plays; left empty: the knob's own value.   FADE: how the part fades in (0 = on its first sample)."
                                                                                      : "GAIN: added to the plugin's own push (-24..+24 dB); the total never goes under 0 dB.   FADE: how the part fades in (0 = on its first sample).   Settings: the knobs move to them while the part plays; left empty: the knob's own value.", (int) r.getX() + 18, (int) r.getBottom() - 30, (int) r.getWidth() - 36, 18, juce::Justification::centredLeft); }
        // column titles
        g.setFont (look.body (10.5f)); g.setColour (look.dim);
        const int hy = (int) r.getY() + 80, x0 = (int) r.getX() + 18;
        const char* t[] = { "PART", "STARTS AT", "", "GAIN DB", "FADE MS" };
        const int cx[] = { 14, 150, 252, 304, 368 };
        for (int i = 0; i < 5; ++i) g.drawText (t[i], x0 + cx[i], hy, 100, 16, juce::Justification::centredLeft);
        for (int k = 0; k < PartsRuntime::kVals; ++k)
            g.drawText (juce::String (sets[(size_t) k].label) + (juce::String (sets[(size_t) k].unit).isNotEmpty() ? " (" + juce::String (sets[(size_t) k].unit) + ")" : juce::String()), x0 + kSetX + k * kSetStep, hy, kSetStep, 16, juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent&) override { grabKeyboardFocus(); }

    void resized() override
    {
        const auto r = frame().toNearestInt();
        barsBtn.setBounds (r.getX() + 280, r.getY() + 12, 52, 22); timeBtn.setBounds (r.getX() + 334, r.getY() + 12, 52, 22);
        closeBtn.setBounds (r.getRight() - 40, r.getY() + 12, 24, 22);
        addBtn.setBounds (r.getRight() - 150, r.getY() + 46, 134, 24);
        viewport.setBounds (r.getX() + 12, r.getY() + 100, r.getWidth() - 24, r.getHeight() - 140);
        rows.setSize (viewport.getWidth() - 10, std::max (viewport.getHeight(), (int) rowComps.size() * kRowH + 4));
        layoutRows();
    }

private:
    static constexpr int kRowH = 30, kSetX = 432, kSetStep = 100;
    struct Btn : juce::TextButton
    {
        Btn (const juce::String& t) : juce::TextButton (t) {}
        bool lit = false; PartsLook* lk = nullptr;
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto b = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (lit ? lk->accent.withAlpha (0.22f) : (over ? lk->panel.brighter (0.15f) : lk->panel)); g.fillRoundedRectangle (b, 4);
            g.setColour (lit ? lk->accent : lk->line); g.drawRoundedRectangle (b, 4, 1);
            g.setFont (lk->body (11)); g.setColour (lit ? lk->accentText : (down ? lk->accent : lk->text));
            g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
        }
    };
    struct Row : juce::Component
    {
        juce::TextEditor name, start, push, fade; std::array<juce::TextEditor, PartsRuntime::kVals> v; Btn set { "SET" }, del { "X" };
        bool playing = false; PartsLook* lk = nullptr; juce::Component* panel = nullptr;
        void mouseDown (const juce::MouseEvent&) override { if (panel != nullptr) panel->grabKeyboardFocus(); }
        void paint (juce::Graphics& g) override
        {
            if (playing) { g.setColour (lk->accent.withAlpha (0.12f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4); g.setColour (lk->accent); g.fillRoundedRectangle (2.0f, 9.0f, 5.0f, 12.0f, 2.0f); }
        }
    };
    struct Rows : juce::Component
    {
        juce::Component* panel = nullptr;
        void mouseDown (const juce::MouseEvent&) override { if (panel != nullptr) panel->grabKeyboardFocus(); }
    };

    juce::Rectangle<float> frame() const { return getLocalBounds().toFloat().reduced (getWidth() * 0.06f, getHeight() * 0.08f); }
    void styleField (juce::TextEditor& t)
    {
        t.setFont (look.body (12)); t.setColour (juce::TextEditor::backgroundColourId, look.panel); t.setColour (juce::TextEditor::textColourId, look.text);
        t.setColour (juce::TextEditor::outlineColourId, look.line); t.setColour (juce::TextEditor::focusedOutlineColourId, look.accent);
        t.setColour (juce::TextEditor::highlightColourId, look.accent.withAlpha (0.35f)); t.setColour (juce::CaretComponent::caretColourId, look.accent);
        t.setIndents (6, 5); t.setSelectAllWhenFocused (true);
    }
    void changed() { model.apply (rt); if (onChanged) onChanged(); syncHeader(); rebuild(); repaint(); }
    void syncHeader()
    {
        barsBtn.lit = model.showBars; timeBtn.lit = ! model.showBars;
        for (auto* b : { &barsBtn, &timeBtn, &addBtn, &closeBtn }) { b->lk = &look; b->repaint(); }
    }
    juce::String startText (const PartsModel::Part& p) const
    {
        const double bl = rt.posBarLen.load(), bt = rt.posBeatLen.load();
        if (model.showBars && p.ppq >= 0) return PartsModel::barsText (p.ppq, bl, bt);
        if (! model.showBars && p.sec >= 0) return PartsModel::timeText (p.sec);
        if (p.ppq >= 0) return PartsModel::barsText (p.ppq, bl, bt);
        if (p.sec >= 0) return PartsModel::timeText (p.sec);
        return {};
    }
    static juce::String gainText (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1); }
    juce::String pushText (const PartsModel::Part& p) const { return model.absGain ? (p.hasPush ? juce::String (p.push, 1) : juce::String()) : gainText (p.push); }
    void readPush (PartsModel::Part& q, const juce::String& t0)
    {
        const auto t = t0.trim();
        if (model.absGain) { q.hasPush = t.isNotEmpty() && t != "-"; if (q.hasPush) q.push = juce::jlimit (model.gainMin, model.gainMax, t.getFloatValue()); }
        else q.push = juce::jlimit (-24.0f, 24.0f, t.getFloatValue());
    }
    juce::String valText (int k, float v) const { const auto& s = sets[(size_t) k]; return juce::String (v * s.shown, s.decimals); }
    void rebuild()
    {
        syncHeader();
        rowComps.clear();
        for (size_t i = 0; i < model.parts.size(); ++i)
        {
            auto r = std::make_unique<Row>(); r->lk = &look; r->set.lk = &look; r->del.lk = &look; r->panel = this;
            auto& p = model.parts[i];
            for (auto* t : { &r->name, &r->start, &r->push, &r->fade }) { styleField (*t); r->addAndMakeVisible (t); }
            for (auto& t : r->v) { styleField (t); r->addAndMakeVisible (t); }
            r->addAndMakeVisible (r->set); r->addAndMakeVisible (r->del);
            r->name.setText (p.name.isNotEmpty() ? p.name : "PART " + juce::String ((int) i + 1), false);
            r->start.setText (startText (p), false);
            r->push.setText (pushText (p), false); if (model.absGain) r->push.setTextToShowWhenEmpty ("knob", look.dim);
            r->fade.setText (juce::String (juce::roundToInt (p.fadeMs)), false); r->fade.setInputRestrictions (5, "0123456789.");
            for (int k = 0; k < PartsRuntime::kVals; ++k) { r->v[(size_t) k].setText (p.has[(size_t) k] ? valText (k, p.val[(size_t) k]) : juce::String(), false); r->v[(size_t) k].setTextToShowWhenEmpty ("knob", look.dim); }
            r->start.setTooltip ("Where the part starts: bars (33.1 = bar 33, beat 1; 33.2.50 = half-way into beat 2) or time (1:12.5 or 72.5s).");
            r->set.setTooltip ("SET: this part starts where the DAW's cursor is now.");
            r->push.setTooltip (model.absGain ? "GAIN: the GAIN knob while this part plays (the knob moves there). Empty: the knob's own GAIN."
                                              : "GAIN: added to the plugin's own push (-24..+24 dB). The total never goes under 0 dB (the signal never under its input).");
            r->fade.setTooltip ("FADE: how long this part fades in (ms). 0 = it switches on its exact first sample.");
            const int idx = (int) i;
            r->name.onReturnKey = r->name.onFocusLost = [this, idx] { if (auto* q = part (idx)) { q->name = rowComps[(size_t) idx]->name.getText().trim(); model.apply (rt); notify(); } };
            r->start.onReturnKey = r->start.onFocusLost = [this, idx]
            {
                if (auto* q = part (idx))
                {
                    double ppq = -1, sec = -1;
                    if (PartsModel::parseStart (rowComps[(size_t) idx]->start.getText(), rt.posBarLen.load(), rt.posBeatLen.load(), ppq, sec)) { q->ppq = ppq; q->sec = sec; resortLater(); }
                    else rowComps[(size_t) idx]->start.setText (startText (*q), false);
                }
            };
            r->push.onReturnKey = r->push.onFocusLost = [this, idx] { if (auto* q = part (idx)) { readPush (*q, rowComps[(size_t) idx]->push.getText()); rowComps[(size_t) idx]->push.setText (pushText (*q), false); model.apply (rt); notify(); } };
            r->fade.onReturnKey = r->fade.onFocusLost = [this, idx] { if (auto* q = part (idx)) { q->fadeMs = juce::jlimit (0.0f, 10000.0f, rowComps[(size_t) idx]->fade.getText().getFloatValue()); rowComps[(size_t) idx]->fade.setText (juce::String (juce::roundToInt (q->fadeMs)), false); model.apply (rt); notify(); } };
            // name, GAIN, FADE and the settings take effect as they're typed (no ENTER needed); leaving the field tidies
            // the text. (STARTS AT waits for ENTER or a click elsewhere: each start re-sorts the parts.)
            r->name.onTextChange = [this, idx] { if (auto* q = part (idx)) { q->name = rowComps[(size_t) idx]->name.getText().trim(); notify(); } };
            r->push.onTextChange = [this, idx] { if (auto* q = part (idx)) { readPush (*q, rowComps[(size_t) idx]->push.getText()); model.apply (rt); notify(); } };
            r->fade.onTextChange = [this, idx] { if (auto* q = part (idx)) { q->fadeMs = juce::jlimit (0.0f, 10000.0f, rowComps[(size_t) idx]->fade.getText().getFloatValue()); model.apply (rt); notify(); } };
            for (int k = 0; k < PartsRuntime::kVals; ++k)
                r->v[(size_t) k].onTextChange = [this, idx, k]
                {
                    if (auto* q = part (idx))
                    {
                        auto& t = rowComps[(size_t) idx]->v[(size_t) k]; const auto& s = sets[(size_t) k];
                        if (t.getText().trim().isEmpty() || t.getText().trim() == "-") q->has[(size_t) k] = false;
                        else { q->has[(size_t) k] = true; q->val[(size_t) k] = juce::jlimit (s.min, s.max, t.getText().getFloatValue() / s.shown); }
                        model.apply (rt); notify();
                    }
                };
            for (int k = 0; k < PartsRuntime::kVals; ++k)
                r->v[(size_t) k].onReturnKey = r->v[(size_t) k].onFocusLost = [this, idx, k]
                {
                    if (auto* q = part (idx))
                    {
                        auto& t = rowComps[(size_t) idx]->v[(size_t) k]; const auto& s = sets[(size_t) k];
                        if (t.getText().trim().isEmpty()) q->has[(size_t) k] = false;
                        else { q->has[(size_t) k] = true; q->val[(size_t) k] = juce::jlimit (s.min, s.max, t.getText().getFloatValue() / s.shown); t.setText (valText (k, q->val[(size_t) k]), false); }
                        model.apply (rt); notify();
                    }
                };
            r->set.onClick = [this, idx] { if (auto* q = part (idx)) { if (! rt.havePos.load()) { noPos(); return; } q->ppq = rt.posPpq.load(); q->sec = rt.posSec.load(); resortLater(); } };
            // (the safe pointer is made out here: in a lambda inside a lambda, MSVC reads "this" as the outer lambda)
            r->del.onClick = [this, idx, self = juce::Component::SafePointer<PartsPanel> (this)] { if (idx < (int) model.parts.size()) { model.parts.erase (model.parts.begin() + idx); juce::MessageManager::callAsync ([sp = self] { if (sp) sp->changed(); }); } };
            rows.addAndMakeVisible (*r); rowComps.push_back (std::move (r));
        }
        resized();
    }
    void layoutRows()
    {
        for (size_t i = 0; i < rowComps.size(); ++i)
        {
            auto& r = *rowComps[i]; r.setBounds (0, (int) i * kRowH + 2, rows.getWidth(), kRowH - 4);
            const int h = r.getHeight();
            r.name.setBounds (14, 0, 130, h); r.start.setBounds (150, 0, 96, h); r.set.setBounds (252, 0, 44, h); r.push.setBounds (304, 0, 58, h); r.fade.setBounds (368, 0, 56, h);
            for (int k = 0; k < PartsRuntime::kVals; ++k) r.v[(size_t) k].setBounds (kSetX + k * kSetStep, 0, kSetStep - 8, h);
            r.del.setBounds (r.getWidth() - 34, 0, 28, h);
        }
    }
    PartsModel::Part* part (int i) { return i >= 0 && i < (int) model.parts.size() ? &model.parts[(size_t) i] : nullptr; }
    void notify() { if (onChanged) onChanged(); }
    void resortLater() { model.sort (rt.posBpm.load()); juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PartsPanel> (this)] { if (sp) sp->changed(); }); }
    void noPos() { flash = "THE HOST ISN'T SENDING A SONG POSITION - PRESS PLAY ONCE (OR TYPE THE START)"; flashUntil = juce::Time::getMillisecondCounter() + 4000; repaint(); }
    void addAtPlayhead()
    {
        if ((int) model.parts.size() >= PartsRuntime::kMax) { flash = "32 PARTS AT MOST"; flashUntil = juce::Time::getMillisecondCounter() + 3000; repaint(); return; }
        if (! rt.havePos.load()) { noPos(); return; }
        PartsModel::Part p; p.ppq = rt.posPpq.load(); p.sec = rt.posSec.load(); p.name = "PART " + juce::String ((int) model.parts.size() + 1);
        model.parts.push_back (p); model.sort (rt.posBpm.load()); changed();
    }
    void timerCallback() override
    {
        // a click into the DAW (the plugin's window loses focus): keep what was typed
        if (auto* peer = getPeer()) if (! peer->isFocused() && hasKeyboardFocus (true) && ! hasKeyboardFocus (false)) grabKeyboardFocus();
        const int cur = rt.current.load();
        for (size_t i = 0; i < rowComps.size(); ++i) { const bool pl = (int) i == cur; if (rowComps[i]->playing != pl) { rowComps[i]->playing = pl; rowComps[i]->repaint(); } }
        if (model.knobEdits != seenKnobEdits)
        {   // a knob changed a part's setting: show it (not in a field that's being typed in)
            seenKnobEdits = model.knobEdits;
            for (size_t i = 0; i < rowComps.size() && i < model.parts.size(); ++i)
            {
                for (int k = 0; k < PartsRuntime::kVals; ++k)
                {
                    auto& t = rowComps[i]->v[(size_t) k]; const auto& p = model.parts[i];
                    if (! t.hasKeyboardFocus (true) && p.has[(size_t) k]) t.setText (valText (k, p.val[(size_t) k]), false);
                }
                if (! rowComps[i]->push.hasKeyboardFocus (true)) rowComps[i]->push.setText (pushText (model.parts[i]), false);
            }
        }
        repaint (frame().toNearestInt().withHeight (80));
        if (flashUntil != 0 && juce::Time::getMillisecondCounter() > flashUntil) { flashUntil = 0; repaint(); }
    }

    PartsModel& model; PartsRuntime& rt; std::array<PartSetting, PartsRuntime::kVals> sets; PartsLook look;
    Btn barsBtn { "BARS" }, timeBtn { "TIME" }, addBtn { "+ ADD AT CURSOR" }, closeBtn { "X" };
    juce::Viewport viewport; Rows rows;
    std::vector<std::unique_ptr<Row>> rowComps;
    juce::String flash; juce::uint32 flashUntil = 0;
    int seenKnobEdits = 0;
};
} // namespace nd
