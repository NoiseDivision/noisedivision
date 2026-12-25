#include "PluginEditor.h"

namespace
{
constexpr int kInX = 20, kInY = 92, kInW = 292, kInH = 384;          // INGREDIENTS
constexpr int kScX = 326, kScY = 92, kScW = 854, kScH = 384;         // the display
inline float ySpec (float db) { return 28.0f - db * 3.6f; }           // spectra: 0 dB at y 28
inline float yCut (float cut) { return 28.0f + cut * 13.0f; }         // the cut: 0 at y 28, 13 px per dB
juce::String hzText (float v)
{
    if (v >= 1000) return juce::String (v / 1000.0f, v >= 10000 ? 1 : 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";
    return juce::String (juce::roundToInt (v)) + " Hz";
}
juce::String dbText (float cut) { return cut < 0.05f ? juce::String ("0.0") : "-" + juce::String (cut, 1); }
void glassRim (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    juce::Path p; p.addRoundedRectangle (r.expanded (3), corner + 3);
    juce::DropShadow (juce::Colour (0x73000000), 22, { 0, 10 }).drawForPath (g, p);
    g.setColour (juce::Colours::white.withAlpha (0.55f)); g.fillRoundedRectangle (r.expanded (3), corner + 3);
    g.setColour (sx::rim); g.fillRoundedRectangle (r.expanded (2), corner + 2);
    juce::ColourGradient gl (sx::glassTop, 0, r.getY(), sx::glassLow, 0, r.getBottom(), false);
    g.setGradientFill (gl); g.fillRoundedRectangle (r, corner);
}
}

// ================================================================ INGREDIENTS
Ingredients::Ingredients (SauceProcessor& p, SauceLookAndFeel& l) : proc (p), lnf (l)
{
    for (auto* b : { &groupBtn, &bodyBaseBtn, &sameRoleBtn }) { b->getProperties().set ("kind", "glass"); addAndMakeVisible (*b); }
    bodyBaseBtn.getProperties().set ("lamp", true); sameRoleBtn.getProperties().set ("lamp", true);
    groupBtn.setTooltip ("GROUP: SAUCE instances only hear the ones in the same group. Use separate groups to keep parts of a project apart (a drum bus and a vocal chain, say).");
    groupBtn.onClick = [this]
    {
        juce::PopupMenu m;
        const int g = juce::roundToInt (param ("group"));
        for (int i = 0; i < 4; ++i) m.addItem (i + 1, "GROUP " + juce::String::charToString ((juce::juce_wchar) ('A' + i)), true, i == g);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (groupBtn), [this] (int r) { if (r > 0) { proc.setParam ("group", (float) (r - 1)); update(); } });
    };
    bodyBaseBtn.setTooltip ("BODY > BASE: when this track is a BASE, it also makes room for the BODY tracks, not only for the HEROES.");
    bodyBaseBtn.onClick = [this] { proc.setParam ("bodyToBase", param ("bodyToBase") > 0.5f ? 0.0f : 1.0f); update(); };
    sameRoleBtn.setTooltip ("SAME ROLE: this track also makes some room (at half strength) for the others with its own role. Off: a BODY never ducks another BODY.");
    sameRoleBtn.onClick = [this] { proc.setParam ("sameRole", param ("sameRole") > 0.5f ? 0.0f : 1.0f); update(); };
    setTooltip ("Every SAUCE in this group. HEROES are what must be heard; BODY and BASE tracks make room for them. "
                "S solos one source: only it is listened to, so you see (and with STRAINED, hear) what it alone takes. "
                "A hero's row opens with its WEIGHT and how much it may ask of the Mid and the Side; drag them. Double-click this track's name to rename it.");
}

juce::String Ingredients::soloName() const
{
    const auto solo = proc.engine.soloUid.load();
    if (solo == 0) return {};
    if (solo == 1) return "EXTERNAL SIDECHAIN";
    for (const auto& r : rows) if (r.ing.uid == solo) return r.ing.name;
    return {};
}

void Ingredients::update()
{
    const auto st = proc.currentSettings();
    auto list = sauce::LinkBoard::get().ingredients (proc.engine.slot(), st);
    // the external sidechain is an ingredient too, when it plays
    if (proc.engine.scSource.load() & 1 || proc.engine.soloUid.load() == 1)
        list.insert (list.begin(), { -1, 1, 1, "EXTERNAL SC", 0, 0, 1, 1, 1, false, true });
    // this track always shows, even when it has no role
    bool hasSelf = false; for (auto& i : list) hasSelf |= i.self;
    if (! hasSelf) list.push_back ({ proc.engine.slot(), proc.engine.id(), st.role, proc.trackName().isNotEmpty() ? proc.trackName().toUpperCase() : juce::String ("THIS TRACK"),
                                     proc.engine.cutNowA.load(), -120, st.weight, st.midInfl, st.sideInfl, true, false });
    const auto solo = proc.engine.soloUid.load();
    if (solo > 1) { bool found = false; for (auto& i : list) found |= i.uid == solo; if (! found) proc.engine.soloUid.store (0); }
    std::vector<Row> nr;
    for (auto& i : list)
    {
        Row r; r.ing = i;
        if (i.self) { r.ing.cut = std::max (proc.engine.cutNowA.load(), proc.engine.cutNowB.load()); r.ing.weight = st.weight; r.ing.mid = st.midInfl; r.ing.side = st.sideInfl; }
        r.open = i.role == sauce::hero && i.slot >= 0 && (i.self || i.uid == solo);
        nr.push_back (r);
    }
    rows = std::move (nr);
    groupBtn.setButtonText ("GROUP " + juce::String::charToString ((juce::juce_wchar) ('A' + juce::roundToInt (param ("group")))) + "  \xe2\x96\xbe  " + juce::String ((int) rows.size()));
    bodyBaseBtn.getProperties().set ("lit", param ("bodyToBase") > 0.5f); sameRoleBtn.getProperties().set ("lit", param ("sameRole") > 0.5f);
    bodyBaseBtn.repaint(); sameRoleBtn.repaint();
    layoutRows();
    repaint();
}

void Ingredients::layoutRows()
{
    float y = 40 - scroll;
    for (auto& r : rows)
    {
        const float h = r.open ? 72.0f : 40.0f;
        r.r = { 10, y, (float) getWidth() - 20, h };
        r.solo = { r.r.getRight() - 30, y + 4, 22, 18 };
        const float sx0 = r.r.getX() + 50, sw = (r.r.getWidth() - 50 - 8 - 16) / 3.0f;
        for (int k = 0; k < 3; ++k) r.sliders[(size_t) k] = { sx0 + (float) k * (sw + 8), y + 44, sw, 22 };
        y += h + 4;
    }
    contentH = y + scroll - 36;
}

void Ingredients::resized()
{
    groupBtn.setBounds (getWidth() - 138, 10, 128, 24);
    bodyBaseBtn.setBounds (10, getHeight() - 38, (getWidth() - 26) / 2, 28);
    sameRoleBtn.setBounds (bodyBaseBtn.getRight() + 6, getHeight() - 38, (getWidth() - 26) / 2, 28);
    layoutRows();
}

void Ingredients::paint (juce::Graphics& g)
{
    g.setFont (lnf.label (14).withExtraKerningFactor (0.22f)); g.setColour (sx::steelText);
    g.drawText ("INGREDIENTS", juce::Rectangle<float> (10, 10, 150, 24), juce::Justification::centredLeft, false);
    const auto listArea = juce::Rectangle<float> (0, 38, (float) getWidth(), (float) getHeight() - 38 - 46);
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (listArea.toNearestInt());
    const int role = juce::roundToInt (param ("link"));
    const auto solo = proc.engine.soloUid.load();
    for (const auto& r : rows)
    {
        const auto& i = r.ing;
        const bool soloed = solo != 0 && i.uid == solo;
        const bool dim = solo != 0 && ! soloed && ! i.self;
        g.setColour (i.self ? juce::Colours::white.withAlpha (0.07f) : (soloed ? sx::red.withAlpha (0.10f) : juce::Colours::white.withAlpha (dim ? 0.015f : 0.03f)));
        g.fillRoundedRectangle (r.r, 5);
        if (i.self || soloed) { g.setColour (i.self ? sx::steelText.withAlpha (0.45f) : sx::red.withAlpha (0.6f)); g.drawRoundedRectangle (r.r.reduced (0.5f), 5, 1); }
        // the role
        const auto pill = juce::Rectangle<float> (r.r.getX() + 8, r.r.getY() + 5, 42, 16);
        if (i.role > 0) { g.setColour (sx::roleColour (i.role)); g.fillRoundedRectangle (pill, 3); }
        else { g.setColour (juce::Colours::white.withAlpha (0.15f)); g.drawRoundedRectangle (pill, 3, 1); }
        g.setFont (lnf.label (11).withExtraKerningFactor (0.12f)); g.setColour (i.role > 0 ? sx::roleInk (i.role) : sx::steelSoft);
        g.drawText (i.slot < 0 ? "SC" : (i.role > 0 ? juce::String (sx::roleName (i.role)) : juce::String ("OFF")), pill, juce::Justification::centred, false);
        // the name
        g.setFont (lnf.mono (13, true)); g.setColour (juce::Colour (0xfff0efee).withAlpha (dim ? 0.5f : 1.0f));
        g.drawText (i.name, juce::Rectangle<float> (pill.getRight() + 8, r.r.getY() + 4, r.r.getWidth() - 110, 18), juce::Justification::centredLeft, true);
        // activity, and the solo key (not for this track itself)
        const bool active = i.level > -70.0f || i.slot < 0;
        SauceLookAndFeel::led (g, juce::Rectangle<float> (8, 8).withCentre ({ r.solo.getX() - 12, r.solo.getCentreY() }), active && ! dim, true);
        if (! i.self && i.heard)
        {
            juce::ColourGradient sg (soloed ? sx::red : juce::Colour (0xff3d3d42), 0, r.solo.getY(), soloed ? sx::deep : juce::Colour (0xff2a2a2e), 0, r.solo.getBottom(), false);
            g.setGradientFill (sg); g.fillRoundedRectangle (r.solo, 3);
            g.setColour (juce::Colour (0xff0c0c0d)); g.drawRoundedRectangle (r.solo, 3, 1);
            g.setFont (lnf.label (11)); g.setColour (soloed ? juce::Colours::white : sx::steelText);
            g.drawText ("S", r.solo, juce::Justification::centred, false);
        }
        // what it asks for, or how far it gives way
        juce::String info; float bar = 0; juce::Colour barCol = sx::sauce;
        if (i.slot < 0) { info = "THE SIDECHAIN INPUT"; bar = 1; barCol = sx::steelText; }
        else if (i.role == sauce::hero)
        {
            const auto dot = juce::String::fromUTF8 (" \xc2\xb7 ");
            info = (i.self ? "THIS TRACK" + dot : juce::String()) + "WEIGHT " + juce::String (juce::roundToInt (i.weight * 100)) + "%" + dot + "M " + juce::String (juce::roundToInt (i.mid * 100)) + " S " + juce::String (juce::roundToInt (i.side * 100));
            bar = i.weight; barCol = juce::Colour (0xffbfc0c1);
            if (i.out) { info = (i.self ? "THIS TRACK" + dot : juce::String()) + "SWITCHED OUT" + dot + "ASKS FOR NOTHING"; bar = 0; }
        }
        else { info = (i.self ? "THIS TRACK" + juce::String::fromUTF8 (" \xc2\xb7 ") : juce::String ("GIVING WAY ")) + dbText (i.cut) + " dB"; bar = juce::jlimit (0.0f, 1.0f, i.cut / 12.0f); }
        if (i.self && i.role == 0) info = role == 0 ? "PICK A ROLE TO JOIN" : info;
        g.setFont (lnf.label (11, false).withExtraKerningFactor (0.1f)); g.setColour (juce::Colour (0xff9d9ea1));
        g.drawText (info, juce::Rectangle<float> (pill.getRight() + 8, r.r.getY() + 22, r.r.getWidth() - 130, 15), juce::Justification::centredLeft, true);
        const auto br = juce::Rectangle<float> (r.r.getRight() - 64, r.r.getY() + 28, 56, 4);
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (br, 2);
        g.setColour (barCol); g.fillRoundedRectangle (br.withWidth (br.getWidth() * bar), 2);
        // a hero's three settings
        if (r.open)
        {
            const char* names[3] = { "WEIGHT", "MID", "SIDE" };
            const float vals[3] = { i.weight, i.mid, i.side };
            for (int k = 0; k < 3; ++k)
            {
                const auto sr = r.sliders[(size_t) k];
                g.setFont (lnf.label (10).withExtraKerningFactor (0.12f)); g.setColour (juce::Colour (0xffbfc0c1));
                g.drawText (names[k], sr.withHeight (12), juce::Justification::centredLeft, false);
                g.setFont (lnf.mono (10)); g.setColour (sx::sauce);
                g.drawText (juce::String (juce::roundToInt (vals[k] * 100)) + "%", sr.withHeight (12), juce::Justification::centredRight, false);
                const auto tr = juce::Rectangle<float> (sr.getX(), sr.getY() + 16, sr.getWidth(), 4);
                g.setColour (juce::Colour (0xff0b0b0c)); g.fillRoundedRectangle (tr, 2);
                g.setColour (sx::red); g.fillRoundedRectangle (tr.withWidth (tr.getWidth() * vals[k]), 2);
                const auto th = juce::Rectangle<float> (8, 12).withCentre ({ tr.getX() + tr.getWidth() * vals[k], tr.getCentreY() });
                juce::ColourGradient tg (juce::Colour (0xfff2f2f0), 0, th.getY(), juce::Colour (0xff8d8e90), 0, th.getBottom(), false);
                g.setGradientFill (tg); g.fillRoundedRectangle (th, 2);
            }
        }
    }
    // when there is nothing to hear
    if (rows.size() <= 1)
    {
        g.setFont (lnf.label (14, false)); g.setColour (sx::steelSoft);
        const juce::String msg = proc.engine.slot() < 0 ? "The kitchen is full: " + juce::String (sauce::LinkBoard::kSlots) + " SAUCE instances are already running.\nThis one works alone (with its sidechain only)."
                               : role == 0 ? "ROLE is OFF.\nPick HERO, BODY or BASE (bottom right) to join the kitchen, or route a sidechain in."
                                           : "Alone in this group.\nPut SAUCE on other tracks in the same GROUP. (Your DAW must run plug-ins in one process for them to meet.)";
        g.drawFittedText (msg, juce::Rectangle<int> (20, 100, getWidth() - 40, 120), juce::Justification::centredTop, 5);
    }
}

void Ingredients::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const float maxS = std::max (0.0f, contentH - ((float) getHeight() - 38 - 46));
    scroll = juce::jlimit (0.0f, maxS, scroll - w.deltaY * 60.0f);
    layoutRows(); repaint();
}

void Ingredients::mouseDown (const juce::MouseEvent& e)
{
    dragRow = dragSlider = -1;
    for (int k = 0; k < (int) rows.size(); ++k)
    {
        auto& r = rows[(size_t) k];
        if (! r.ing.self && r.ing.heard && r.solo.expanded (3).contains (e.position))
        {
            auto& solo = proc.engine.soloUid;
            solo.store (solo.load() == r.ing.uid ? 0 : r.ing.uid);
            update(); return;
        }
        if (r.open)
            for (int s = 0; s < 3; ++s)
                if (r.sliders[(size_t) s].expanded (2, 4).contains (e.position)) { dragRow = k; dragSlider = s; mouseDrag (e); return; }
    }
}
void Ingredients::mouseDrag (const juce::MouseEvent& e)
{
    if (dragRow < 0 || dragRow >= (int) rows.size()) return;
    auto& r = rows[(size_t) dragRow];
    const auto sr = r.sliders[(size_t) dragSlider];
    const float v = juce::jlimit (0.0f, 1.0f, (e.position.x - sr.getX()) / sr.getWidth());
    if (r.ing.self) { const char* ids[3] = { "weight", "midInfl", "sideInfl" }; proc.setParam (ids[dragSlider], v * 100.0f); }
    else sauce::LinkBoard::get().request (r.ing.slot, dragSlider, v);
    (dragSlider == 0 ? r.ing.weight : (dragSlider == 1 ? r.ing.mid : r.ing.side)) = v;
    repaint();
}
void Ingredients::mouseUp (const juce::MouseEvent&) { dragRow = dragSlider = -1; }
void Ingredients::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (auto& r : rows)
        if (r.ing.self && r.r.contains (e.position) && ! r.solo.contains (e.position))
        {
            dialog = std::make_unique<juce::AlertWindow> ("NAME THIS TRACK", "The name the other SAUCE instances show for this track (empty: the DAW's track name):",
                                                          juce::MessageBoxIconType::NoIcon, this);
            dialog->setLookAndFeel (&lnf);
            dialog->addTextEditor ("name", proc.apvts.state.getProperty ("trackName").toString());
            dialog->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            dialog->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<Ingredients> safe (this);
            dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int res)
            {
                if (safe == nullptr || safe->dialog == nullptr) return;
                if (res == 1) safe->proc.setTrackName (safe->dialog->getTextEditorContents ("name"));
                safe->dialog.reset();
            }), false);
            return;
        }
}

// ================================================================ the display
float Screen::valueAt (const std::array<float, sauce::NB>& v, float f) const
{
    const float e0 = sauce::warp (20.0f), e1 = sauce::warp (20000.0f);
    const float pos = juce::jlimit (0.0f, (float) sauce::NB - 1.001f, (sauce::warp (f) - e0) / (e1 - e0) * sauce::NB - 0.5f);
    const int i = (int) pos; const float t = pos - (float) i;
    auto at = [&] (int k) { return v[(size_t) juce::jlimit (0, sauce::NB - 1, k)]; };
    const float p0 = at (i - 1), p1 = at (i), p2 = at (i + 1), p3 = at (i + 2);
    return p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
}

void Screen::update()
{
    auto& e = proc.engine;
    for (int b = 0; b < sauce::NB; ++b)
    {
        const size_t i = (size_t) b;
        auto follow = [] (float& shown, float now) { shown = now > shown ? shown + 0.6f * (now - shown) : shown + 0.18f * (now - shown); };
        follow (m[i], juce::jmax (-120.0f, e.mainOut[i].load()));
        follow (s[i], juce::jmax (-120.0f, e.scOut[i].load()));
        ca[i] += 0.5f * (e.cutOutA[i].load() - ca[i]);
        cb[i] += 0.5f * (e.cutOutB[i].load() - cb[i]);
    }
    nowA += 0.3f * (e.cutNowA.load() - nowA); nowB += 0.3f * (e.cutNowB.load() - nowB); peakDb = e.peakDb.load(); peakOk = e.peakOk.load();
    repaint();
}

void Screen::paint (juce::Graphics& g)
{
    const int sm = juce::roundToInt (param ("stereo"));
    const bool two = sm >= sauce::midSide;
    g.setColour (juce::Colour (0x0dffffff));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) g.drawVerticalLine ((int) xOf (f), 0, H);
    for (int d : { 3, 6, 9, 12 }) g.drawHorizontalLine ((int) yCut ((float) d), 0, W);
    g.setFont (lnf.mono (10)); g.setColour (sx::steelSoft);
    for (int d : { 0, 3, 6, 9, 12 }) g.drawText (d == 0 ? juce::String ("0 dB") : "-" + juce::String (d), juce::Rectangle<float> (8, yCut ((float) d) - 13, 40, 11), juce::Justification::centredLeft, false);

    const float lo = param ("lowHz"), hi = juce::jmax (param ("highHz"), lo * 1.5f);
    const int N = 300;
    juce::Path target, infl, lineA, fillA, lineB;
    target.startNewSubPath (0, H); fillA.startNewSubPath (0, yCut (0));
    bool any = false;
    const auto& main = sm == sauce::sideOnly ? cb : ca;
    for (int k = 0; k <= N; ++k)
    {
        const float x = W * (float) k / N, f = fOf (x);
        const float yt = juce::jmin (H, ySpec (valueAt (m, f))), yi = juce::jmin (H, ySpec (valueAt (s, f)));
        const float ya = yCut (juce::jmax (0.0f, valueAt (main, f))), yb = yCut (juce::jmax (0.0f, valueAt (cb, f)));
        target.lineTo (x, yt);
        if (k == 0) { infl.startNewSubPath (x, yi); lineA.startNewSubPath (x, ya); lineB.startNewSubPath (x, yb); }
        else { infl.lineTo (x, yi); lineA.lineTo (x, ya); lineB.lineTo (x, yb); }
        fillA.lineTo (x, ya);
        any |= yi < H - 1;
    }
    target.lineTo (W, H); target.closeSubPath();
    fillA.lineTo (W, yCut (0)); fillA.closeSubPath();
    {
        juce::ColourGradient tg (juce::Colour (0x578f9196), 0, 0, juce::Colour (0x0a8f9196), 0, H, false);
        g.setGradientFill (tg); g.fillPath (target);
        g.setColour (juce::Colour (0x80c8cacf)); g.strokePath (target, juce::PathStrokeType (1.2f));
    }
    if (any)
    {
        juce::Path wide; juce::PathStrokeType (5.0f, juce::PathStrokeType::curved).createStrokedPath (wide, infl);
        g.setColour (sx::steelText.withAlpha (0.12f)); g.fillPath (wide);
        g.setColour (sx::steelText); g.strokePath (infl, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    {
        juce::ColourGradient cg (juce::Colour (0x0dff3b20), 0, yCut (0), juce::Colour (0x47e3261f), 0, yCut (10), false);
        g.setGradientFill (cg); g.fillPath (fillA);
        juce::Path wide; juce::PathStrokeType (6.0f, juce::PathStrokeType::curved).createStrokedPath (wide, lineA);
        g.setColour (sx::glow.withAlpha (0.25f)); g.fillPath (wide);
        g.setColour (sx::sauce); g.strokePath (lineA, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    if (two)
    {
        juce::Path dashed; const float d[] = { 6, 4 };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, lineB, d, 2);
        g.setColour (sx::sideLine); g.fillPath (dashed);
    }
    g.setColour (sx::red.withAlpha (0.5f)); g.drawHorizontalLine ((int) yCut (0), 0, W);

    // LOW and HIGH
    const float lx = xOf (lo), hx = xOf (hi);
    g.setColour (juce::Colour (0x80000000)); g.fillRect (0.0f, 0.0f, lx, H); g.fillRect (hx, 0.0f, W - hx, H);
    g.setColour (juce::Colour (0xffbfc0c1)); g.fillRect (lx - 0.75f, 0.0f, 1.5f, H); g.fillRect (hx - 0.75f, 0.0f, 1.5f, H);
    for (float x : { lx, hx }) { g.setColour (sx::steelLine); g.fillRoundedRectangle (x - 7, 326, 14, 20, 3); }
    g.setFont (lnf.label (12).withExtraKerningFactor (0.14f)); g.setColour (juce::Colour (0xffbfc0c1));
    g.drawText ("LOW " + hzText (lo), juce::Rectangle<float> (lx + 12, 330, 150, 14), juce::Justification::centredLeft, false);
    g.drawText ("HIGH " + hzText (hi), juce::Rectangle<float> (hx - 162, 330, 150, 14), juce::Justification::centredRight, false);

    // the scale strip
    g.setColour (juce::Colour (0x09ffffff)); g.fillRect (0.0f, H, (float) getWidth(), (float) getHeight() - H);
    g.setColour (juce::Colour (0x29ffffff)); g.drawHorizontalLine ((int) H, 0, (float) getWidth()); g.drawVerticalLine ((int) W, 0, H);
    g.setFont (lnf.mono (11)); g.setColour (sx::steelSoft);
    for (auto [f, t] : { std::pair<float, const char*> { 20.0f, "20" }, { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" },
                         { 1000.0f, "1k" }, { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
        g.drawText (t, juce::Rectangle<float> ((f == 20.0f ? 12.0f : xOf (f)) - 25, H + 12, 50, 14), juce::Justification::centred, false);

    // the M and S meters
    const float mvals[2] = { sm == sauce::stereo ? nowA : (sm == sauce::sideOnly ? 0.0f : nowA), sm == sauce::stereo ? nowA : (sm == sauce::midOnly ? 0.0f : nowB) };
    for (int k = 0; k < 2; ++k)
    {
        const float x = 810.0f + 20.0f * (float) k;
        g.setColour (juce::Colour (0xff050506)); g.fillRoundedRectangle (x, 28, 14, 300, 2);
        g.setColour (juce::Colour (0x1affffff)); g.drawRoundedRectangle (x, 28, 14, 300, 2, 1);
        g.setColour (k == 0 || ! two ? sx::sauce : sx::sideLine);
        g.fillRoundedRectangle (x, 28, 14, 300.0f * juce::jlimit (0.0f, 1.0f, mvals[k] / 12.0f), 2);
        g.setFont (lnf.label (12)); g.setColour (juce::Colour (0xffbfc0c1));
        g.drawText (k == 0 ? (sm == sauce::stereo ? "L" : "M") : (sm == sauce::stereo ? "R" : "S"), juce::Rectangle<float> (x - 3, 8, 20, 14), juce::Justification::centred, false);
        g.setFont (lnf.mono (10)); g.setColour (sx::sauce);
        g.drawText (dbText (mvals[k]), juce::Rectangle<float> (x - 6, 334, 26, 12), juce::Justification::centred, false);
    }

    // the legend
    auto& e = proc.engine;
    const int src = e.scSource.load(), nl = e.linkedCount.load(), role = juce::roundToInt (param ("link"));
    juce::String what;
    const auto soloN = ingredients.soloName();
    if (soloN.isNotEmpty()) what = "INGREDIENT: " + soloN + " (SOLO)";
    else if (role == sauce::hero) what = "THIS TRACK IS A HERO";
    else if (src == 3) what = "LISTENING TO " + juce::String (nl) + " + THE SIDECHAIN";
    else if (src == 2) what = "LISTENING TO " + juce::String (nl) + (nl == 1 ? " INGREDIENT" : " INGREDIENTS");
    else if (src == 1) what = "LISTENING TO THE SIDECHAIN";
    else what = role == 0 ? "NOTHING TO LISTEN TO: ROLE OFF" : "NOTHING TO LISTEN TO YET";
    const juce::String self = "THIS TRACK" + (role > 0 ? " (" + juce::String (sx::roleName (role)) + ")" : juce::String());
    const float lx0 = 500, ly0 = 40, lw = 290, lh = two ? 112.0f : 92.0f;
    g.setColour (juce::Colour (0xd9080809)); g.fillRoundedRectangle (lx0, ly0, lw, lh, 6);
    g.setColour (juce::Colour (0x14ffffff)); g.drawRoundedRectangle (lx0, ly0, lw, lh, 6, 1);
    g.setFont (lnf.label (13).withExtraKerningFactor (0.1f));
    auto line = [&] (int k, juce::Colour c, bool box, bool dash, const juce::String& t)
    {
        const float y = ly0 + 10 + 20.0f * (float) k;
        if (box) { g.setColour (juce::Colour (0x598f9196)); g.fillRect (lx0 + 12, y + 3, 18.0f, 9.0f); g.setColour (juce::Colour (0x99c8cacf)); g.drawRect (lx0 + 12, y + 3, 18.0f, 9.0f, 1.0f); }
        else if (dash) { g.setColour (c); for (int q = 0; q < 3; ++q) g.fillRect (lx0 + 12 + 7.0f * (float) q, y + 7, 4.0f, 2.0f); }
        else { g.setColour (c); g.fillRect (lx0 + 12, y + 6.5f, 18.0f, 2.5f); }
        g.setColour (sx::steelText); g.drawText (t, juce::Rectangle<float> (lx0 + 40, y, lw - 50, 16), juce::Justification::centredLeft, true);
    };
    line (0, sx::steelText, false, false, what);
    line (1, {}, true, false, self);
    if (two) { line (2, sx::sauce, false, false, "MID REDUCED: " + dbText (nowA) + " dB"); line (3, sx::sideLine, false, true, "SIDE REDUCED: " + dbText (nowB) + " dB"); }
    else line (2, sx::sauce, false, false, (sm == sauce::midOnly ? "MID REDUCED: " : (sm == sauce::sideOnly ? "SIDE REDUCED: " : "REDUCED NOW: ")) + dbText (sm == sauce::sideOnly ? nowB : nowA) + " dB");
    {   // PEAK: how much higher the cuts leave the peaks over the loudness (last 10 s); red over 0.5 dB
        const juce::String v = ! peakOk ? juce::String ("--.-") : (peakDb >= 0.05f ? "+" : (peakDb <= -0.05f ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (peakDb), 1) + " dB";
        const float y = ly0 + 10 + 20.0f * (two ? 4.0f : 3.0f);
        g.setColour (peakOk && peakDb > 0.5f ? sx::sauce : sx::steelText); g.drawText ("PEAK ADDED: " + v, juce::Rectangle<float> (lx0 + 40, y, lw - 50, 16), juce::Justification::centredLeft, true);
    }

    // what you hear, when it isn't the plain result
    juce::String banner;
    if (soloN.isNotEmpty()) banner = "INGREDIENT SOLO: " + soloN;
    if (param ("sclisten") > 0.5f) banner = "TASTE SC: YOU HEAR THE SIDECHAIN";
    else if (param ("delta") > 0.5f) banner = "STRAINED: YOU HEAR ONLY WHAT IS TAKEN OUT";
    else if (param ("power") < 0.5f) banner = "OUT: SAUCE IS BYPASSED";
    if (param ("mono") > 0.5f) banner = banner.isEmpty() ? juce::String ("MONO CHECK") : banner + "  ·  MONO";
    if (banner.isNotEmpty())
    {
        g.setFont (lnf.label (13).withExtraKerningFactor (0.16f));
        const float bw = g.getCurrentFont().getStringWidthFloat (banner) + 28;
        const auto r = juce::Rectangle<float> (W * 0.42f - bw * 0.5f, 8, bw, 22);
        juce::Path bp; bp.addRoundedRectangle (r, 4); juce::DropShadow (sx::glow, 14, {}).drawForPath (g, bp);
        g.setColour (sx::red); g.fillPath (bp);
        g.setColour (juce::Colours::white); g.drawText (banner, r, juce::Justification::centred, false);
    }
}

int Screen::handleAt (float x) const
{
    if (x > W) return -1;
    const float lx = xOf (param ("lowHz")), hx = xOf (param ("highHz"));
    const float dl = std::abs (x - lx), dh = std::abs (x - hx);
    if (dl > 12 && dh > 12) return -1;
    return dl <= dh ? 0 : 1;
}
void Screen::mouseMove (const juce::MouseEvent& e) { setMouseCursor (handleAt (e.position.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }
void Screen::mouseDown (const juce::MouseEvent& e)
{
    dragging = handleAt (e.position.x);
    if (dragging >= 0) if (auto* p = proc.apvts.getParameter (dragging == 0 ? "lowHz" : "highHz")) p->beginChangeGesture();
}
void Screen::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    float v = fOf (juce::jlimit (0.0f, W, e.position.x));
    if (dragging == 0) v = juce::jmin (v, param ("highHz") / 1.5f); else v = juce::jmax (v, param ("lowHz") * 1.5f);
    if (auto* p = proc.apvts.getParameter (dragging == 0 ? "lowHz" : "highHz")) p->setValueNotifyingHost (p->convertTo0to1 (v));
}
void Screen::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0) if (auto* p = proc.apvts.getParameter (dragging == 0 ? "lowHz" : "highHz")) p->endChangeGesture();
    dragging = -1;
}
void Screen::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position.x);
    if (h < 0) return;
    if (auto* p = proc.apvts.getParameter (h == 0 ? "lowHz" : "highHz")) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
}

// ================================================================ the preset window
void PresetDisplay::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0x66ffffff)); g.fillRoundedRectangle (r.translated (0, 1), 6);
    juce::ColourGradient bg (juce::Colour (0xff0c0c0d), 0, 0, juce::Colour (0xff050506), 0, r.getBottom(), false);
    g.setGradientFill (bg); g.fillRoundedRectangle (r, 6);
    for (int i = 0; i < 5; ++i) { g.setColour (juce::Colours::black.withAlpha (0.5f - 0.1f * (float) i)); g.drawHorizontalLine ((int) r.getY() + 1 + i, r.getX() + 5, r.getRight() - 5); }
    auto t = r.reduced (12, 0);
    const auto arrow = [&] (juce::Rectangle<float> a, bool left)
    {
        juce::Path p; const auto c = a.getCentre();
        if (left) p.addTriangle (c.x + 3, c.y - 5, c.x + 3, c.y + 5, c.x - 4, c.y); else p.addTriangle (c.x - 3, c.y - 5, c.x - 3, c.y + 5, c.x + 4, c.y);
        g.setColour (sx::sauce.withAlpha (0.6f)); g.fillPath (p);
    };
    arrow (t.removeFromLeft (14), true); arrow (t.removeFromRight (14), false);
    t.reduce (8, 0);
    g.setFont (lnf.mono (14)); g.setColour (sx::sauce.withAlpha (0.6f));
    g.drawText (juce::String (idx).paddedLeft ('0', 2), t.removeFromRight (24), juce::Justification::centredRight, false);
    g.setFont (lnf.label (11).withExtraKerningFactor (0.1f)); g.setColour (sx::sauce.withAlpha (0.7f));
    g.drawText ("RECIPE", t.removeFromLeft (46), juce::Justification::centredLeft, false);
    float h = 15.5f;
    while (h > 11 && lnf.mono (h).getStringWidthFloat (name) > t.getWidth() - 6) h -= 0.5f;
    g.setFont (lnf.mono (h));
    g.setColour (sx::glow.withAlpha (0.25f));
    for (auto d : { juce::Point<float> (-1, 0), juce::Point<float> (1, 0), juce::Point<float> (0, -1), juce::Point<float> (0, 1) })
        g.drawText (name, t.translated (d.x, d.y), juce::Justification::centredLeft, false);
    g.setColour (sx::sauce); g.drawText (name, t, juce::Justification::centredLeft, false);
}
void PresetDisplay::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasDraggedSinceMouseDown()) return;
    if (e.position.x < 28) { if (onStep) onStep (-1); }
    else if (e.position.x > (float) getWidth() - 28) { if (onStep) onStep (1); }
    else if (onClick) onClick();
}

// ================================================================ the UI
SauceUI::SauceUI (SauceProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    letters = sx::img (BinaryData::sauceletters_png, BinaryData::sauceletters_pngSize);
    juce::PropertiesFile::Options o; o.applicationName = "Settings"; o.filenameSuffix = ".xml"; o.folderName = "Noise Division/SAUCE"; o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);

    addAndMakeVisible (ingredients); addAndMakeVisible (screen); addAndMakeVisible (display);
    screen.setTooltip ("Grey: this track. White: what it listens to (the heroes it makes room for, weighted). Red: the cut it makes right now; "
                       "in M+S and SMART the dashed line is the Side cut. Drag LOW and HIGH to choose where it may cut; double-click a handle to reset it." + juce::String (" PEAK ADDED: how much higher the cuts leave the peaks over the loudness, over the last 10 seconds (0 = none; above 0.5 dB, try COOK on SLOW-COOKED, or less REDUCE)."));
    display.setTooltip ("The recipe. Click for the list, to save your own or to delete one of yours. The arrows at the ends step through them.");
    display.onClick = [this] { showPresetMenu(); };
    display.onStep = [this] (int d) { stepPreset (d); };
    for (auto* b : { &abBtn, &undoBtn, &helpBtn }) addAndMakeVisible (*b);
    abBtn.setTooltip ("A / B: two settings to compare. Click to switch; right-click to copy this one to the other.");
    abBtn.onClick = [this]
    {
        if (juce::ModifierKeys::currentModifiers.isPopupMenu())
        {
            juce::PopupMenu m; m.addItem (1, lastAb == 1 ? "Copy B to A" : "Copy A to B");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (abBtn), [this] (int r) { if (r == 1) proc.copyToOther(); });
            return;
        }
        proc.toggleAB();
    };
    undoBtn.setTooltip ("UNDO the last change. Right-click: redo.");
    undoBtn.onClick = [this] { if (juce::ModifierKeys::currentModifiers.isPopupMenu()) proc.undo.redo(); else proc.undo.undo(); };
    helpBtn.setTooltip ("Help is on: hover over anything to see what it does. Click to turn the pop-ups off.");
    helpBtn.onClick = [this] { setHelp (! helpBtn.getToggleState()); };

    inBtn.getProperties().set ("kind", "in"); addAndMakeVisible (inBtn);
    inBtn.setTooltip ("IN: switch SAUCE in and out. Out, the track passes untouched, at the same latency.");
    inBtn.onClick = [this] { setParam ("power", param ("power") > 0.5f ? 0.0f : 1.0f); };

    addKnob ("amount", "REDUCE", "AMOUNT", { 86, 570 }, 104, "OFF", "hi", "REDUCE: how deep SAUCE cuts where this track covers a hero completely. Where it only partly covers it, less.");
    addKnob ("sens", "TASTE", "SENS", { 206, 574 }, 66, "MILD", "HOT", "TASTE: how close under a hero this track may be before it counts as covering it, and how quiet a hero still counts. Hotter: more bands, more often.");
    addKnob ("attack", "ATTACK", "IN", { 290, 574 }, 66, "FAST", "SLOW", "ATTACK: how fast the cut comes in when a hero starts. Short for drums, longer for vocals.");
    addKnob ("release", "RELEASE", "OUT", { 374, 574 }, 66, "FAST", "SLOW", "RELEASE: how fast this track comes back when the hero stops.");
    addKnob ("range", "DEPTH", "RANGE", { 458, 574 }, 66, "lo", "hi", "DEPTH: the deepest any single band is ever cut. REDUCE can't go past it.");
    addKnob ("mix", "BLEND", "MIX", { 542, 574 }, 66, "DRY", "WET", "BLEND: mixes the untouched track back in, perfectly aligned. WET is the full effect.");
    addKnob ("midDepth", "MID", "DEPTH", { 650, 602 }, 44, {}, {}, "MID DEPTH (M+S, SMART): how much of the Mid cut is applied.");
    addKnob ("sideDepth", "SIDE", "DEPTH", { 743, 602 }, 44, {}, {}, "SIDE DEPTH (M+S, SMART): how much of the Side cut is applied. Lower keeps the width.");
    addKnob ("preserve", "PRESERVE", "WIDTH", { 836, 602 }, 44, {}, {}, "PRESERVE: keeps the track's width from swinging. In M+S it keeps the Mid and Side cuts close (100 %: they move together). In SMART the room a hero needs is never given back: only the lighter cut is lifted towards the deeper one, and only where both halves really hold energy; where one half barely exists, they stay free.");

    addRow ("stereo", { "STEREO", "MID", "SIDE", "M+S", "SMART" },
            { "STEREO: left and right are cut the same.", "MID: only the centre makes room; the width stays.", "SIDE: only the sides make room; the centre stays whole.",
              "M+S: the Mid and the Side are cut apart, each by what is covered there and by what each hero may ask of it (its MID and SIDE).",
              "SMART: M+S, and each half is cut only as far as it holds energy in each band." });
    addRow ("link", { "OFF", "HERO", "BODY", "BASE" },
            { "ROLE OFF: SAUCE listens to its sidechain input only.", "HERO: what must be heard (kick, snare, lead vocal). It tells the others where it is; it is never ducked by BODY or BASE.",
              "BODY: makes room for every HERO. Bass, keys, guitars, lead synths.", "BASE: makes room for the HEROES (and the BODY, with BODY > BASE). Pads, reverbs, delays, atmospheres." },
            { sx::steelSoft, sx::roleColour (1), sx::roleColour (2), sx::roleColour (3) });
    addRow ("mode", { "CHOP", "SIMMER" },
            { "CHOP: reacts most to the heroes' hits, less to their steady parts. A short analysis window for fast timing.",
              "SIMMER: reacts to everything the heroes play. A longer window for finer frequency detail." });
    addRow ("quality", { "QUICK", "SLOW-COOKED" },
            { "QUICK: 32 smooth bell filters follow the analysis. No latency, very little CPU.",
              "SLOW-COOKED: the cut is made in the frequency domain, exact per frequency. Adds about 21 ms of latency (your DAW compensates). With a sidechain routed in it looks ahead: the cut is there before the hit. With linked tracks it does not (it lands a few ms later than QUICK): for kick and bass, use QUICK or route the kick to the sidechain." });

    addToggle ("autoAmt", "AUTO SEASON", "AUTO SEASON: cuts deeper when the heroes are buried, backs off when they already stand out. REDUCE is the middle.");
    addToggle ("lufs", "PLATE MATCH", "PLATE MATCH: brings this track's loudness back up (up to +6 dB, slowly), so IN / OUT compares the space, not the level.");
    addToggle ("sclisten", "TASTE SC", "TASTE SC: hear the sidechain input, to check it's the right one.");
    addToggle ("delta", "STRAINED", "STRAINED: hear only what SAUCE takes out of this track. With an ingredient soloed: what that one source takes.");
    addToggle ("mono", "MONO CHECK", "MONO CHECK: listen in mono, to check the M/S cuts.");
    alignInfo.setFont (lnf.label (11).withExtraKerningFactor (0.12f)); alignInfo.setColour (juce::Label::textColourId, sx::printSoft);
    alignInfo.setJustificationType (juce::Justification::centredLeft); alignInfo.setInterceptsMouseClicks (false, false); alignInfo.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (alignInfo);
    addToggle ("align", "ALIGN", "ALIGN (on BODY and BASE tracks): lines this track's low end up with the anchor, so the two add up instead of cancelling, before SAUCE makes room. "
               "The anchor is whatever is on the sidechain input, or else the HERO with the highest WEIGHT in this group (normally the kick); without a sidechain it learns while the DAW plays. "
               "It learns over a few hits, then locks and is saved with the project; if the sounds change and the lock stops helping, it learns again by itself. It flips the polarity and turns the phase only: no level changes, no latency. "
               "The readout shows how many dB the low end of the two gains. To learn again at once, switch it off and on. Put SAUCE last on the track.");

    setHelp (settings->getBoolValue ("help", false));
    setSize (kW, kH);
    renderPanel();
    refresh();
    ingredients.update();
    startTimerHz (30);
}

SauceUI::~SauceUI() { stopTimer(); tips.reset(); setLookAndFeel (nullptr); }

void SauceUI::addKnob (const juce::String& id, const juce::String& name, const juce::String& sub, juce::Point<float> c, float d,
                       const juce::String& lo, const juce::String& hi, const juce::String& tip)
{
    auto* k = knobs.add (new Knob());
    k->id = id; k->name = name; k->sub = sub; k->lo = lo; k->hi = hi; k->c = c; k->d = d;
    k->s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k->s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k->s.getProperties().set ("d", d);
    k->s.setTooltip (tip);
    k->s.pixelsForRange = 500.0f;
    k->s.doubleClickResets = true;
    addAndMakeVisible (k->s);
    k->a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->s);
    auto* prm = proc.apvts.getParameter (id);
    k->s.setDefault (prm->convertFrom0to1 (prm->getDefaultValue()));
    k->s.onValueChange = [this] { repaint (0, 620, 900, 60); };
}

void SauceUI::addRow (const juce::String& id, const juce::StringArray& opts, const juce::StringArray& tipList, juce::Array<juce::Colour> leds)
{
    auto* r = rows.add (new Row());
    r->id = id;
    for (int i = 0; i < opts.size(); ++i)
    {
        auto* b = r->opts.add (new juce::TextButton (opts[i]));
        b->getProperties().set ("kind", "seg");
        b->getProperties().set ("first", i == 0); b->getProperties().set ("last", i == opts.size() - 1);
        if (i < leds.size()) b->getProperties().set ("led", (juce::int64) leds[i].getARGB());
        b->setTooltip (tipList[i]);
        b->onClick = [this, id, i] { setParam (id, (float) i); ingredients.update(); };
        addAndMakeVisible (b);
    }
}

void SauceUI::addToggle (const juce::String& id, const juce::String& text, const juce::String& tip)
{
    auto* t = toggles.add (new Toggle());
    t->id = id;
    t->b.setButtonText (text);
    t->b.getProperties().set ("lamp", true);
    t->b.setTooltip (tip);
    t->b.onClick = [this, t] { setParam (t->id, param (t->id) > 0.5f ? 0.0f : 1.0f); };
    addAndMakeVisible (t->b);
}

void SauceUI::refresh()
{
    for (auto* r : rows)
    {
        const int v = juce::roundToInt (param (r->id));
        for (int i = 0; i < r->opts.size(); ++i) r->opts[i]->setToggleState (i == v, juce::dontSendNotification);
    }
    for (auto* t : toggles) t->b.setToggleState (param (t->id) > 0.5f, juce::dontSendNotification);
    const int sm = juce::roundToInt (param ("stereo"));
    for (auto* k : knobs) if (k->id == "midDepth" || k->id == "sideDepth" || k->id == "preserve") k->s.setAlpha (sm >= sauce::midSide ? 1.0f : 0.45f);
    inBtn.setToggleState (param ("power") > 0.5f, juce::dontSendNotification);
    repaint();
}

void SauceUI::setHelp (bool on)
{
    helpBtn.setToggleState (on, juce::dontSendNotification);
    tips = on ? std::make_unique<juce::TooltipWindow> (this, 500) : nullptr;
    if (tips) tips->setLookAndFeel (&lnf);
    settings->setValue ("help", on);
}

void SauceUI::stepPreset (int d)
{
    const auto all = PresetManager::getAllNames();
    if (all.isEmpty()) return;
    const int i = all.indexOf (proc.presets.getCurrentName());
    proc.presets.load (all[((i < 0 ? 0 : i + d) % all.size() + all.size()) % all.size()]);
    refresh();
}

void SauceUI::showPresetMenu()
{
    juce::PopupMenu m;
    const auto cur = proc.presets.getCurrentName();
    const auto fac = PresetManager::getFactoryNames();
    juce::String group;
    int id = 1;
    for (const auto& n : fac)
    {
        const auto g = n.upToFirstOccurrenceOf (juce::String::fromUTF8 (" \xc2\xb7"), false, false);
        if (g != group && id > 1) m.addSeparator();
        group = g;
        m.addItem (id++, n, true, n == cur);
    }
    const auto mine = PresetManager::getUserNames();
    if (! mine.isEmpty()) { m.addSectionHeader ("YOURS"); for (const auto& n : mine) m.addItem (id++, n, true, n == cur); }
    m.addSeparator();
    m.addItem (1000, "Save as a new recipe...");
    m.addItem (1001, "Delete \"" + cur + "\"", ! PresetManager::isFactory (cur) && mine.contains (cur));
    m.addItem (1002, "Show the recipes folder");
    juce::Component::SafePointer<SauceUI> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (display), [safe, fac, mine, cur] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r < 1000)
        {
            juce::StringArray all (fac); all.addArray (mine);
            if (r - 1 < all.size()) safe->proc.presets.load (all[r - 1]);
            safe->refresh();
        }
        else if (r == 1000)
        {
            safe->dialog = std::make_unique<juce::AlertWindow> ("SAVE RECIPE", "A name for your recipe:", juce::MessageBoxIconType::NoIcon, safe.getComponent());
            safe->dialog->setLookAndFeel (&safe->lnf);
            safe->dialog->addTextEditor ("name", PresetManager::isFactory (cur) ? juce::String() : cur);
            safe->dialog->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
            safe->dialog->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            safe->dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int res)
            {
                if (safe == nullptr || safe->dialog == nullptr) return;
                if (res == 1) safe->proc.presets.save (safe->dialog->getTextEditorContents ("name"));
                safe->dialog.reset();
            }), false);
        }
        else if (r == 1001) safe->proc.presets.remove (cur);
        else if (r == 1002) { PresetManager::getUserDir().createDirectory(); PresetManager::getUserDir().startAsProcess(); }
    });
}

void SauceUI::timerCallback()
{
    screen.update();
    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction();
    undoBtn.setEnabled (proc.undo.canUndo());
    const auto name = proc.presets.getCurrentName();
    display.set (name, PresetManager::getAllNames().indexOf (name) + 1);
    if (proc.abSlot() != lastAb) { lastAb = proc.abSlot(); abBtn.setButtonText (lastAb == 1 ? "B" : "A"); }
    ++frame;
    if (frame % 3 == 0) ingredients.update();
    if (frame % 3 == 0)
        for (auto* t : toggles) if (t->id == "align")
        {   // ALIGN's button doubles as its readout
            auto& a = proc.aligner; juce::String txt = "ALIGN";
            const int role = juce::roundToInt (param ("link"));
            if (param ("align") > 0.5f)
            {
                if (role == 1) txt = "ALIGN: ANCHOR";
                else if (role == 0) txt = "ALIGN: SET A ROLE";
                else switch (a.state.load())
                {
                    case sauce::Aligner::noAnchor:       txt = "ALIGN: NO HERO"; break;
                    case sauce::Aligner::waiting:        txt = "ALIGN: PRESS PLAY"; break;
                    case sauce::Aligner::learning:       txt = "ALIGN: LEARNING " + juce::String (a.progress.load()) + " %"; break;
                    case sauce::Aligner::locked:         txt = "ALIGN: LOCKED +" + juce::String (juce::jmax (0.0f, a.matchDb.load()), 1) + " dB"; break;
                    case sauce::Aligner::lockedNoChange: txt = "ALIGN: IN PHASE"; break;
                    default: break;
                }
            }
            txt = txt.fromFirstOccurrenceOf ("ALIGN", false, false).trimCharactersAtStart (": ");
            if (txt != alignInfo.getText()) alignInfo.setText (txt, juce::dontSendNotification);
        }
    if (frame % 6 == 0) refresh();
}

void SauceUI::resized()
{
    auto widthOf = [this] (const juce::String& t, bool lamp) { return juce::jmax (54, (int) std::ceil (lnf.label (14.5f).withExtraKerningFactor (0.14f).getStringWidthFloat (t)) + 30 + (lamp ? 33 : 0)); };
    int x = 1180;
    for (auto* b : { &helpBtn, &undoBtn, &abBtn })
    {
        const int w = widthOf (b == &abBtn ? juce::String ("A / B") : b->getButtonText(), false) + 2;
        x -= w; b->setBounds (x, 17, w, 52); x -= 6;
    }
    x -= 2; display.setBounds (x - 330, 20, 330, 46);
    ingredients.setBounds (kInX, kInY, kInW, kInH);
    screen.setBounds (kScX, kScY, kScW, kScH);
    for (auto* k : knobs)
    {
        const float box = k->d + 24;
        k->s.setBounds (juce::Rectangle<float> (box, box).withCentre (k->c).toNearestInt());
    }
    auto layoutRow = [] (Row& r, juce::Rectangle<int> area)
    {
        const int n = r.opts.size();
        for (int k = 0; k < n; ++k) r.opts[k]->setBounds (area.getX() + area.getWidth() * k / n, area.getY(), area.getWidth() * (k + 1) / n - area.getWidth() * k / n, area.getHeight());
    };
    layoutRow (*rows[0], { 610, 522, 266, 28 });          // STEREO FIELD
    layoutRow (*rows[1], { 902, 514, 278, 34 });          // ROLE
    layoutRow (*rows[2], { 902, 576, 278, 34 });          // PREP
    layoutRow (*rows[3], { 902, 638, 278, 34 });          // COOK
    x = 20;
    for (auto* t : toggles) { const int w = widthOf (t->b.getButtonText(), true); t->b.setBounds (x, 697, w, 50); x += w + 6; }
    alignInfo.setBounds (x + 4, 697, 1040 - x - 8, 50);      // ALIGN's readout, in the space left before IN
    inBtn.setBounds (1050, 686, 140, 70);
}

// what never changes, drawn once (at 2x, so it stays sharp when the window is enlarged)
void SauceUI::renderPanel()
{
    const float sc = 2.0f;
    panel = juce::Image (juce::Image::ARGB, (int) (kW * sc), (int) (kH * sc), true);
    juce::Graphics g (panel);
    g.addTransform (juce::AffineTransform::scale (sc));
    const auto all = juce::Rectangle<float> (0, 0, (float) kW, (float) kH);
    // brushed steel
    {
        juce::Path body; body.addRoundedRectangle (all, 10);
        juce::Graphics::ScopedSaveState st (g); g.reduceClipRegion (body);
        juce::ColourGradient bg (juce::Colour (0xffcfd2d6), 0, 0, juce::Colour (0xff92969d), 0, (float) kH, false);
        bg.addColour (0.46, juce::Colour (0xffaeb2b8));
        g.setGradientFill (bg); g.fillRect (all);
        juce::Random rng (11);
        for (int i = 0; i < 2600; ++i)
        {
            const float y = rng.nextFloat() * (float) kH, x0 = rng.nextFloat() * (float) kW, len = 40 + rng.nextFloat() * 380;
            g.setColour ((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.02f + 0.04f * rng.nextFloat()));
            g.fillRect (x0, y, len, 0.6f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.7f)); g.drawHorizontalLine (0, 0, (float) kW);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRect (0.0f, (float) kH - 2, (float) kW, 2.0f);
    }
    // the name, set into the steel
    {
        const auto lr = juce::Rectangle<float> (24, 22, 300, 43);
        g.setColour (juce::Colours::white.withAlpha (0.65f));
        g.drawImage (letters, lr.translated (0, 1), juce::RectanglePlacement::stretchToFit, true);      // the light edge below
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawImage (letters, lr.translated (0, -1), juce::RectanglePlacement::stretchToFit, true);     // the shadow above
        g.setOpacity (1.0f);
        g.drawImage (letters, lr, juce::RectanglePlacement::stretchToFit);
    }
    SauceLookAndFeel::print (g, "MIX BALANCER", { 342, 24, 260, 20 }, lnf.label (16), sx::print, juce::Justification::centredLeft, 0.34f);
    SauceLookAndFeel::print (g, "NOISE DIVISION", { 342, 46, 260, 17 }, lnf.label (13, false), juce::Colour (0xff45484e), juce::Justification::centredLeft, 0.34f);
    // the glass: INGREDIENTS and the display
    glassRim (g, { (float) kInX, (float) kInY, (float) kInW, (float) kInH }, 8);
    glassRim (g, { (float) kScX, (float) kScY, (float) kScW, (float) kScH }, 8);
    // the stereo field tray
    {
        const auto tr = juce::Rectangle<float> (600, 494, 286, 186);
        g.setColour (juce::Colours::white.withAlpha (0.7f)); g.fillRoundedRectangle (tr.translated (0, 1), 8);
        juce::ColourGradient tg (juce::Colour (0xffa3a7ad), 0, tr.getY(), juce::Colour (0xffb9bdc2), 0, tr.getBottom(), false);
        g.setGradientFill (tg); g.fillRoundedRectangle (tr, 8);
        g.setColour (juce::Colours::black.withAlpha (0.25f)); g.drawRoundedRectangle (tr.reduced (0.5f), 8, 1);
        SauceLookAndFeel::print (g, "STEREO FIELD", { 610, 500, 160, 18 }, lnf.label (13), sx::print, juce::Justification::centredLeft, 0.22f);
        SauceLookAndFeel::print (g, "MID / SIDE", { 760, 500, 116, 18 }, lnf.label (10, false), sx::printSoft, juce::Justification::centredRight, 0.2f);
    }
    // the switch labels
    const std::tuple<float, const char*, const char*> labels[] = { { 494, "ROLE", "LINK" }, { 556, "PREP", "MODE" }, { 618, "COOK", "QUALITY" } };
    for (auto [y, l, s] : labels)
    {
        SauceLookAndFeel::print (g, l, { 902, y, 150, 16 }, lnf.label (13), sx::print, juce::Justification::centredLeft, 0.22f);
        SauceLookAndFeel::print (g, s, { 1030, y, 150, 16 }, lnf.label (10, false), sx::printSoft, juce::Justification::centredRight, 0.2f);
    }
    // the knobs' names, and the ends of their scales printed on the panel
    for (auto* k : knobs)
    {
        const bool small = k->d < 50;
        const float ly = k->c.y + k->d * 0.5f + (small ? 8.0f : (k->d > 80 ? 20.0f : 24.0f));
        SauceLookAndFeel::print (g, k->name, { k->c.x - 60, ly, 120, 18 }, lnf.label (small ? 13.0f : (k->d > 80 ? 17.0f : 15.0f)), sx::print, juce::Justification::centred, 0.12f);
        if (k->lo.isNotEmpty())
        {
            const float ang = juce::degreesToRadians (k->d > 80 ? 136.0f : 152.0f), rr = k->d * 0.5f + (k->d > 80 ? 12.0f : 8.0f);
            for (int side : { -1, 1 })
            {
                const auto p = juce::Point<float> (k->c.x + rr * std::sin (ang * (float) side), k->c.y - rr * std::cos (ang));
                SauceLookAndFeel::print (g, side < 0 ? k->lo : k->hi, juce::Rectangle<float> (44, 14).withCentre (p), lnf.label (10), sx::print, juce::Justification::centred, 0.08f);
            }
        }
    }
}

void SauceUI::paint (juce::Graphics& g)
{
    g.drawImage (panel, getLocalBounds().toFloat());
    // the rows' outer edges
    for (auto* r : rows)
        if (r->opts.size() > 0)
        {
            const auto gr = r->opts.getFirst()->getBounds().getUnion (r->opts.getLast()->getBounds()).toFloat();
            g.setColour (juce::Colour (0x66000000)); g.fillRoundedRectangle (gr.translated (0, 2), 5);
            g.setColour (juce::Colour (0xff3f4248)); g.drawRoundedRectangle (gr.expanded (0.5f), 5.5f, 1.0f);
        }
    // the knobs' sub-labels and values
    for (auto* k : knobs)
    {
        const bool small = k->d < 50;
        const float ly = k->c.y + k->d * 0.5f + (small ? 8.0f : (k->d > 80 ? 20.0f : 24.0f)) + (small ? 16.0f : 19.0f);
        const auto sub = k->sub + " \xc2\xb7 ";
        const auto val = proc.apvts.getParameter (k->id)->getCurrentValueAsText();
        const auto fs = lnf.label (10, false).withExtraKerningFactor (0.18f), fv = lnf.mono (10.5f);
        const float w1 = fs.getStringWidthFloat (juce::String::fromUTF8 (sub.toRawUTF8())), w2 = fv.getStringWidthFloat (val);
        const float x0 = k->c.x - (w1 + w2) * 0.5f;
        g.setFont (fs); g.setColour (sx::printSoft); g.drawText (juce::String::fromUTF8 (sub.toRawUTF8()), juce::Rectangle<float> (x0, ly, w1 + 4, 13), juce::Justification::centredLeft, false);
        g.setFont (fv); g.setColour (sx::ink); g.drawText (val, juce::Rectangle<float> (x0 + w1, ly, w2 + 4, 13), juce::Justification::centredLeft, false);
    }
}
