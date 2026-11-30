#pragma once
#include "Strip.h"
#include "PluginProcessor.h"
#include "Modules.h"

// the layouts: modules on a 12 x 6 grid. Factory ones ("f0".."f10") and your own ("u:<name>"), kept for every project.
struct LayoutSlot { int type, x, y, w, h; };
const juce::StringArray& layoutNames();                // the factory layouts
std::vector<LayoutSlot> layoutOf (int preset);

class UserLayouts
{
public:
    static UserLayouts& get();
    juce::StringArray names() const;
    bool has (const juce::String& name) const;
    std::vector<LayoutSlot> slots (const juce::String& name) const;
    void put (const juce::String& name, const std::vector<LayoutSlot>&);
    void remove (const juce::String& name);
    void rename (const juce::String& from, const juce::String& to);
    bool isFavourite (const juce::String& id) const;
    void setFavourite (const juce::String& id, bool on);
    juce::StringArray favourites() const;
    static juce::File file();
private:
    UserLayouts();
    void save();
    juce::ValueTree tree { "VITALS_LAYOUTS" };
};
juce::String presetTitle (const juce::String& id);   // "MASTERING", "My chain"
juce::String toGeo (const std::vector<LayoutSlot>&);   // "type,x,y,w,h;..."
std::vector<LayoutSlot> fromGeo (const juce::String&);
constexpr int kEmptyLayout = 15;                      // EMPTY: a shape to choose, then a module for each place
const std::vector<std::pair<juce::String, std::vector<LayoutSlot>>>& emptyShapes();

// ARRANGE: over the monitor or SHOT. Drop a module on another to swap them; drag the line between modules to resize.
class Arranger : public juce::Component
{
public:
    std::function<std::vector<LayoutSlot>()> getSlots;
    std::function<juce::Rectangle<float> (const LayoutSlot&)> rectOf;
    std::function<juce::Point<float> (juce::Point<float>)> cellAt;         // a point -> grid units (fractional)
    std::function<void (const std::vector<LayoutSlot>&)> preview, commit;
    std::function<void()> onDone, onReset;
    int cols = 12, rows = 6, row0 = 0;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
private:
    struct Edge { bool vertical = true; int k = 0; std::vector<int> before, after; };   // a line between modules, and who sits on each side
    bool edgeAt (juce::Point<float> p, Edge& out) const;
    bool valid (const std::vector<LayoutSlot>& s) const;
    int slotAt (juce::Point<float> p) const;
    juce::Rectangle<float> doneR, resetR;
    std::vector<LayoutSlot> start, now; Edge edge; bool resizing = false, dragging = false; int from = -1, hover = -1;
    juce::Point<float> down, at;
};

// MONITOR: the modules of a layout, on the grid
class MonitorGrid : public juce::Component
{
public:
    MonitorGrid (VitalsProcessor&);
    void setPreset (const juce::String& id);
    juce::String presetId() const { return preset; }
    std::vector<LayoutSlot> currentSlots() const;      // with your changes
    void resized() override;
    void rebuild();
    void setSuspended (bool s);                        // while the strip runs: no modules at all (only one analysis view at a time)
    // arranging: the places of the modules (yours: saved into your layout; a factory one: kept with the project)
    void setSlots (const std::vector<LayoutSlot>& s);
    void previewSlots (const std::vector<LayoutSlot>& s) { slots = s; resized(); }
    void resetLayout();
    juce::Rectangle<float> cellRect (const LayoutSlot&) const;
    juce::Point<float> cellAt (juce::Point<float>) const;
    // EMPTY: the shapes to start from
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
private:
    std::vector<juce::Rectangle<float>> pickRects() const;
    bool suspended = false;
    VitalsProcessor& proc; vt::ModCtx ctx; juce::String preset { "f0" };
    std::vector<LayoutSlot> slots; std::vector<std::unique_ptr<vt::ModuleView>> views;
};

// SHOT: a 9:16 picture of modules for TikTok, Reels and Shorts (screen-record it, or pop it out)
const juce::StringArray& shotScenes();
class ShotView : public juce::Component
{
public:
    ShotView (VitalsProcessor&);
    void setScene (int s);
    int scene() const { return sceneNo; }
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Rectangle<int> canvas() const;               // the 9:16 area
    void setSuspended (bool s);
    std::vector<LayoutSlot> currentSlots() const { auto s = slots; for (size_t i = 0; i < s.size() && i < views.size(); ++i) s[i].type = views[i]->type(); return s; }
    void setSlots (const std::vector<LayoutSlot>& s);
    void previewSlots (const std::vector<LayoutSlot>& s) { slots = s; resized(); }
    void resetLayout();
    juce::Rectangle<float> cellRect (const LayoutSlot&) const;
    juce::Point<float> cellAt (juce::Point<float>) const;
private:
    bool suspended = false;
    void rebuild();
    VitalsProcessor& proc; vt::ModCtx ctx; int sceneNo = 0;
    std::vector<LayoutSlot> slots; std::vector<std::unique_ptr<vt::ModuleView>> views;
};

// STRIP: a row of visuals docked on a screen edge, always on top. Made to be watched: edge to edge, one palette,
// the essential numbers in small tags, names on hover. Presets: the factory ones and your own; edit by dragging.
class StripWindow : public juce::Component
{
public:
    StripWindow (VitalsProcessor&);
    ~StripWindow() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void dock();                                   // to the screen edge in the settings (bottom or top)
    void rebuild();                                // after the preset or its slots changed
    bool toolbar() const;                          // reserving its screen edge (Windows), not floating over windows
    void choose (const juce::String& id);          // a preset: "f<n>" (factory) or "u:<name>" (yours)
    juce::String presetId() const;
    juce::String presetName() const;
    bool modified() const;
    void setEditing (bool on);
    void attach();                                 // onto the desktop (an opaque window when solid: far cheaper to draw)
    void shutdown();                               // before it's deleted: give the screen edge back, leave the desktop
    void closeSoon();                              // the x: hide now, close a moment later
    int ctlPressed = 0;
    bool saveAs (const juce::String& name);
    void setPalette (int p);
    // for the test host: draw as if the mouse were at p
    void hoverAt (juce::Point<float> p) { hoverPt = p; hoverOn = true; rend.setHover (p, true); }
    static juce::StringArray presetIds();
    juce::Rectangle<float> slotRect (int i) const { return rend.slotBounds (i); }
private:
    vt::strip::Preset presetFor (const juce::String& id) const;
    std::vector<vt::strip::Slot> current() const;
    int currentPalette() const;
    void store (const std::vector<vt::strip::Slot>& s);
    void menu();
    void slotMenu (int slot, int part);
    void step (int dir);
    bool controlsShown() const { return hoverOn || editing; }
    enum Drop { dropNone, dropBefore, dropAfter, dropSwap, dropStack };
    Drop dropAt (juce::Point<float> p, int& target) const;
    juce::Point<float> dragDown;
    VitalsProcessor& proc; vt::strip::Renderer rend;
    juce::ComponentDragger dragger;
    juce::Rectangle<float> ctlPrev, ctlName, ctlNext, ctlMenu, ctlClose, ctlAll;
    bool editing = false, hoverOn = false, dragging = false; juce::Point<float> hoverPt, dragPt;
    int dragSlot = -1, dragPart = 0, resizeLeft = -1; float dragX0 = 0, wa0 = 0, wb0 = 0; std::vector<vt::strip::Slot> slots0;
};

class VitalsEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit VitalsEditor (VitalsProcessor&);
    ~VitalsEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void paintResting (juce::Graphics&);
    void resized() override;
    MonitorGrid& grid() { return monitor; }
    ShotView& shot() { return shotView; }
    juce::ComboBox& presets() { return presetBox; }
    void choosePreset (const juce::String& id);
    void setShotMode (bool on);
    void stripChanged();                               // the strip opened or closed: rest the monitor, or bring it back
    bool saveLayoutAs (const juce::String& name);  // the current layout, as your own
    void refreshPresets();
    // the reference track: the REF button, or drop an audio file on the window
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void askAboutReferenceLayout();
private:
    void refMenu();
    void chooseReference();
    std::unique_ptr<juce::FileChooser> chooser; bool dragOver = false;
    juce::TextButton refBtn { "REF" };
    // the question after a reference is analysed: drawn inside the window (a desktop dialog can hide behind the DAW)
    struct RefPrompt : juce::Component
    {
        RefPrompt();
        void paint (juce::Graphics&) override;
        void resized() override;
        juce::String name;
        juce::TextButton open { "OPEN IT" }, later { "NOT NOW" }, never { "DON'T ASK AGAIN" };
    } refPrompt;
public:
    juce::Component& referencePrompt() { return refPrompt; }
private:
    void timerCallback() override;
    void presetMenu();
    VitalsProcessor& proc;
    vtc::LookAndFeel lnf;
    MonitorGrid monitor;
    ShotView shotView;
    juce::ComboBox presetBox, sceneBox;
    juce::StringArray presetIds;                   // the ComboBox item id - 1 -> preset id
    juce::TextButton prevBtn, nextBtn;             // the previous / next preset (or SHOT scene)
    void stepPreset (int dir); int stepPos = -1;
    void applyRenderers(); bool rendererSet = false;
    juce::TextButton starBtn, moreBtn { juce::String (juce::CharPointer_UTF8 ("\xe2\x8b\xaf")) };
    juce::TextButton arrangeBtn { "EDIT" }; Arranger arranger; bool arranging = false;
public:
    void setArranging (bool on);
    Arranger& arrangerView() { return arranger; }
private:
    bool stripWas = false, popWas = false; juce::TextButton stripBackBtn { "CLOSE THE STRIP" };
    juce::TextButton monitorBtn { "MONITOR" }, shotBtn { "SHOT" }, stripBtn { "STRIP" }, resetBtn { "RESET" }, popBtn { "POP OUT" };
    bool shotMode = false;
    // DRAW: the drawing quality (frames per second) and the GPU, for this computer. ?: the pop-up help (off at first)
    juce::TextButton drawBtn { "DRAW" }, helpBtn { "?" };
    void showDrawPanel(); void setHelp (bool on);
    std::unique_ptr<juce::TooltipWindow> tips; bool gpuWas = false;
};
