#pragma once
// AZIMOTH preset browser: every preset (factory and the user's) in one list, found by typing or by tags (the category, what
// it's for, how it sounds), favourites starred. A click loads (so you can audition while it stays open), a double-click loads
// and closes. Tags come from each preset's name and description (see presetTags), so the user's presets get theirs too.
#include "PluginProcessor.h"
#include "Theme.h"
#include "Widgets.h"

namespace az
{
// the tags of a preset: its category (the name before the dot), then what its name and description mention
inline juce::StringArray presetTags (const juce::String& name, const juce::String& desc, bool user, float rt = 0)
{
    juce::StringArray t;
    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7"));
    t.add (user ? juce::String ("USER") : name.contains (dot) ? name.upToFirstOccurrenceOf (dot, false, false).trim() : juce::String ("INIT"));
    const auto s = (name + " " + desc).toUpperCase();
    struct K { const char* tag; std::initializer_list<const char*> words; };
    static const K keys[] = {
        { "DRUMS", { "DRUM", "SNARE", "KICK", "PUNCH", "CLAP", "OPEN HAT", "CLOSED HAT" } }, { "VOCAL", { "VOCAL", "VOICE", "WORDS", "SIBILAN" } }, { "PIANO", { "PIANO" } }, { "GUITAR", { "GUITAR" } },
        { "STRINGS", { "STRING" } }, { "SYNTH", { "SYNTH", "PAD" } }, { "BRASS", { "BRASS", "HORN" } },
        { "BRIGHT", { "BRIGHT", "AIR", "SHEEN", "GLOSS" } }, { "DARK", { "DARK" } }, { "WARM", { "WARM" } },
        { "EARLY", { "REFLECTION" } }, { "MOVING", { "MOVE", "CHORUS", "MOVING" } }, { "VINTAGE", { "80S", "VINTAGE", "GRAIN" } } };
    for (auto& k : keys) for (auto* w : k.words) if (s.contains (w)) { t.addIfNotAlreadyThere (k.tag); break; }
    // its size, from how long it rings at 1 kHz (measured): SMALL < 0.8 s, MEDIUM < 1.8 s, LARGE < 4 s, VERY LARGE beyond
    if (rt > 0) t.add (rt < 0.8f ? "SMALL" : rt < 1.8f ? "MEDIUM" : rt < 4.0f ? "LARGE" : "VERY LARGE");
    return t;
}
inline juce::File favouritesFile();
inline juce::StringArray loadFavourites();
// every preset with this tag (ALL: every one; FAVOURITES: the starred), in the browser's order: PREV / NEXT step through these
inline juce::StringArray presetsInTag (const AzimothProcessor& proc, const juce::String& tag)
{
    juce::StringArray out; const auto favs = tag == "FAVOURITES" ? loadFavourites() : juce::StringArray();
    auto take = [&] (const juce::String& n, const juce::String& d, bool user, float rt)
    {   if (tag == "ALL" || (tag == "FAVOURITES" ? favs.contains (n) : presetTags (n, d, user, rt).contains (tag))) out.add (n); };
    for (auto& f : factoryPresets()) take (nameOf (f), juce::String (juce::CharPointer_UTF8 (f.desc)), false, f.rt);
    for (auto& n : proc.presetNames()) if (proc.isUserPreset (n)) take (n, "Your preset", true, proc.userPresetDecay (n));
    return out;
}
inline juce::File favouritesFile() { return userPresetDir().getChildFile ("favourites.txt"); }
inline juce::StringArray loadFavourites() { juce::StringArray a; a.addLines (favouritesFile().loadFileAsString()); a.removeEmptyStrings(); return a; }
inline void saveFavourites (const juce::StringArray& a) { favouritesFile().replaceWithText (a.joinIntoString ("\n")); }
} // namespace az

class PresetBrowser : public juce::Component, private juce::ListBoxModel
{
public:
    explicit PresetBrowser (AzimothProcessor& p) : proc (p)
    {
        search.setTextToShowWhenEmpty ("Search presets", theme::dim2);
        search.setFont (theme::text (14));
        search.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0a0d14));
        search.setColour (juce::TextEditor::outlineColourId, theme::line);
        search.setColour (juce::TextEditor::focusedOutlineColourId, theme::amber);
        search.setColour (juce::TextEditor::textColourId, theme::ink);
        search.onTextChange = [this] { refilter(); };
        search.onEscapeKey = [this] { close(); };
        addAndMakeVisible (search);
        list.setModel (this);
        list.setRowHeight (40);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff06080d));
        list.setOutlineThickness (0);
        addAndMakeVisible (list);
        for (auto* b : { &saveB, &deleteB, &closeB }) { stylePill (*b, 11.5f, theme::ink); addAndMakeVisible (b); }
        saveB.setButtonText ("SAVE AS..."); deleteB.setButtonText ("DELETE"); closeB.setButtonText ("CLOSE");
        saveB.onClick = [this] { if (onSave) onSave(); };
        deleteB.onClick = [this] { deleteCurrent(); };
        closeB.onClick = [this] { close(); };
        const char* tagNames[] = { "ALL", "FAVOURITES", "ROOM", "STUDIO", "HALL", "CHURCH", "PLATE", "VOCAL", "AMBIENCE", "MICS",
                                   "SHAPE", "VINTAGE", "USER", "DRUMS", "GUITAR", "PIANO", "STRINGS", "SYNTH", "BRASS",
                                   "BRIGHT", "DARK", "WARM", "EARLY", "MOVING", "SMALL", "MEDIUM", "LARGE", "VERY LARGE" };
        for (auto* t : tagNames)
        {
            auto* b = tags.add (new juce::TextButton (juce::String (t) == "FAVOURITES" ? juce::String (juce::CharPointer_UTF8 ("\xe2\x98\x85")) : juce::String (t)));
            stylePill (*b, 10.5f, theme::dim); b->setColour (juce::TextButton::buttonOnColourId, theme::blue);
            b->setClickingTogglesState (false);
            const juce::String tag (t);
            b->onClick = [this, tag] { activeTag = tag; proc.setBrowseTag (tag); refilter(); };
            if (tag == "FAVOURITES") b->setTooltip ("Your starred presets");
            addAndMakeVisible (b);
        }
    }

    // fill the list again (presets saved or deleted elsewhere) and show it
    void open()
    {
        all.clear();
        for (auto& f : az::factoryPresets()) all.push_back ({ az::nameOf (f), juce::String (juce::CharPointer_UTF8 (f.desc)), false, {}, f.rt });
        for (auto& n : proc.presetNames()) if (proc.isUserPreset (n)) all.push_back ({ n, "Your preset", true, {}, proc.userPresetDecay (n) });
        for (auto& e : all) e.tags = az::presetTags (e.name, e.desc, e.user, e.rt);
        activeTag = proc.browseTag();
        favs = az::loadFavourites();
        setVisible (true); toFront (true);
        refilter();
        const int i = shown.indexOf (proc.presetName());
        if (i >= 0) { list.selectRow (i); list.scrollToEnsureRowIsOnscreen (i); }
        search.grabKeyboardFocus();
    }
    void close() { setVisible (false); if (onClose) onClose(); }
    std::function<void()> onSave, onClose, onLoaded;
    int shownCount() const { return shown.size(); }
    void setSearchForTest (const juce::String& s, const juce::String& tag = "ALL") { activeTag = tag; proc.setBrowseTag (tag); search.setText (s, false); refilter(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xd8020308));
        g.setColour (theme::panel); g.fillRoundedRectangle (box, 12); g.setColour (theme::line2); g.drawRoundedRectangle (box, 12, 1);
        auto r = box.reduced (26, 18);
        theme::caps (g, "Presets", r.removeFromTop (26), juce::Justification::centredLeft, 15, theme::amber, true, 0.2f);
        theme::caps (g, juce::String (shown.size()) + " of " + juce::String ((int) all.size()) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  the room only: where each track sits stays")),
                     box.reduced (26, 18).removeFromTop (26).withTrimmedLeft (110), juce::Justification::centredLeft, 10.5f, theme::dim, false, 0.12f);
        theme::caps (g, juce::String (juce::CharPointer_UTF8 ("click: load  \xc2\xb7  double-click: load and close  \xc2\xb7  star: favourite")), box.reduced (26, 14).removeFromBottom (18),
                     juce::Justification::centredLeft, 10, theme::dim2, false, 0.12f);
    }
    void resized() override
    {
        box = getLocalBounds().toFloat().withSizeKeepingCentre (820, 640);
        auto r = box.toNearestInt().reduced (26, 18);
        r.removeFromTop (34);
        search.setBounds (r.removeFromTop (34));
        r.removeFromTop (10);
        {   // the tags, in three rows: categories, instruments, character and size
            const int perRow = 10, gap = 5, h = 24; const float w = (r.getWidth() - gap * (perRow - 1)) / (float) perRow;
            for (int i = 0; i < tags.size(); ++i)
                tags[i]->setBounds (r.getX() + (int) std::round ((i % perRow) * (w + gap)), r.getY() + (i / perRow) * (h + 6), (int) std::round (w), h);
            r.removeFromTop (3 * h + 2 * 6 + 12);
        }
        auto bottom = r.removeFromBottom (58).withTrimmedTop (14).withTrimmedBottom (18);
        closeB.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (8);
        deleteB.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (8);
        saveB.setBounds (bottom.removeFromRight (110));
        list.setBounds (r);
    }
    void mouseDown (const juce::MouseEvent& e) override { if (! box.contains (e.position)) close(); }

private:
    struct Entry { juce::String name, desc; bool user; juce::StringArray tags; float rt = 0; };
    AzimothProcessor& proc;
    juce::TextEditor search; juce::ListBox list; juce::TextButton saveB, deleteB, closeB; juce::OwnedArray<juce::TextButton> tags;
    std::vector<Entry> all; juce::StringArray shown, favs; juce::String activeTag { "ALL" };
    juce::Rectangle<float> box;

    const Entry* entry (const juce::String& n) const { for (auto& e : all) if (e.name == n) return &e; return nullptr; }
    void refilter()
    {
        shown.clear();
        const auto words = juce::StringArray::fromTokens (search.getText().toUpperCase(), " ", "");
        for (auto& e : all)
        {
            if (activeTag == "FAVOURITES" ? ! favs.contains (e.name) : activeTag != "ALL" && ! e.tags.contains (activeTag)) continue;
            const auto hay = (e.name + " " + e.desc + " " + e.tags.joinIntoString (" ")).toUpperCase();
            bool ok = true; for (auto& w : words) if (w.isNotEmpty() && ! hay.contains (w)) { ok = false; break; }
            if (ok) shown.add (e.name);
        }
        for (auto* b : tags) b->setToggleState (b->getButtonText() == activeTag || (activeTag == "FAVOURITES" && b->getButtonText() == juce::String (juce::CharPointer_UTF8 ("\xe2\x98\x85"))), juce::dontSendNotification);
        list.updateContent(); list.repaint();
        deleteB.setEnabled (proc.isUserPreset (proc.presetName()));
        repaint();
    }
    void deleteCurrent()
    {
        const auto n = proc.presetName();
        if (! proc.isUserPreset (n)) return;
        az::userPresetDir().getChildFile (n + ".azpreset").deleteFile();
        favs.removeString (n); az::saveFavourites (favs);
        proc.loadPreset ("INIT");
        open();
    }
    void load (int row)
    {
        if (! juce::isPositiveAndBelow (row, shown.size())) return;
        proc.loadPreset (shown[row]);
        deleteB.setEnabled (proc.isUserPreset (proc.presetName()));
        list.repaint();
        if (onLoaded) onLoaded();
    }

    // ListBoxModel
    int getNumRows() override { return shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, shown.size())) return;
        const auto* e = entry (shown[row]);
        const bool cur = shown[row] == proc.presetName();
        if (cur || selected) { g.setColour (cur ? theme::line2 : theme::line); g.fillRoundedRectangle (juce::Rectangle<float> (0, 2, (float) w, (float) h - 4), 6); }
        const bool fav = favs.contains (shown[row]);
        g.setFont (theme::text (17)); g.setColour (fav ? theme::amber : theme::dim2);
        g.drawText (juce::String (juce::CharPointer_UTF8 (fav ? "\xe2\x98\x85" : "\xe2\x98\x86")), 6, 0, 26, h, juce::Justification::centred);
        theme::caps (g, shown[row], { 40.0f, 3.0f, 300.0f, (float) h / 2 + 2 }, juce::Justification::centredLeft, 12, cur ? theme::amber : theme::ink, true, 0.1f);
        if (e != nullptr)
        {
            g.setFont (theme::text (11.5f)); g.setColour (theme::dim);
            g.drawText (e->desc, 40, h / 2, 420, h / 2 - 3, juce::Justification::centredLeft, true);
            theme::caps (g, e->tags.joinIntoString ("  "), { 470.0f, 0.0f, (float) w - 480, (float) h }, juce::Justification::centredRight, 9.5f, theme::blue, false, 0.12f);
        }
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (e.x < 36 && juce::isPositiveAndBelow (row, shown.size()))
        {   // the star
            const auto n = shown[row];
            if (favs.contains (n)) favs.removeString (n); else favs.add (n);
            az::saveFavourites (favs);
            if (activeTag == "FAVOURITES") refilter(); else list.repaint();
            return;
        }
        load (row);
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) override { if (e.x >= 36) { load (row); close(); } }
    void returnKeyPressed (int row) override { load (row); close(); }
};
