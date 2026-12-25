/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* SUPER GEMEIN's panel, laid out as the Super Gemini's: the UPPER layer's controls in the top row (white), the LOWER
 * layer's in the second (red); the shared strip below them (MANUAL, TEMPO, HOLD, KEYBOARD, LAYER, VOICE ASSIGN, the
 * ARPEGGIATOR / SEQUENCER, MOD AMOUNT and MOD ASSIGN, the sixteen select buttons, PERF, PATCH, SHIFT, WAVE, CHORUS,
 * DELAY); the ribbon; the performance section left of the keys (octave, portamento, LFO 2, the bender); the keys.
 * The light grey steel, its slate fields, the print. A small window at the top left names the performance and what
 * was touched last (the plugin's addition: the hardware has no display). Drawn at 2560 x 1040, scaled to the window. */
#pragma once
#include <atomic>
#include <thread>
#include "PluginProcessor.h"
#include "SwtdHelp.h"
#include "TipsText.h"
#include "SectionZoom.h"
#include "SwtdWelcome.h"
#include "Art.h"
#include "../common/SwtdToggle.h"
#include "../common/SwtdPicture.h"

juce::String sgValueText(int i, float v);

namespace sg_ui {

struct Fonts {
    juce::Typeface::Ptr semi, bold, mono;
    static Fonts &get();
    static void release();
    juce::Font label(float h) const;
    juce::Font heading(float h) const;
    juce::Font display(float h) const;
};

/* what all the windows share: the fonts, the powder coat and the panel's face (drawn once; the coat on a background
 * thread as soon as the plugin is loaded) */
struct UiResources {
    UiResources();
    ~UiResources();
};

class Panel;

/* a control on the panel: the parameter it moves is found when it is used (the layer, SHIFT's second function, the
 * performance section's layer switch); mirror: a second parameter set with it (BOTH) */
class Control : public juce::Component
{
public:
    Control(Panel &p, std::function<int()> target, juce::String label);
    int index() const { return target(); }
    float value() const;
    void setValue(float v);
    void begin();
    void end();
    bool changed();
    bool hitTest(int x, int y) override;     /* (the faders stand close: each takes the mouse up to the middle between two) */
    juce::String label;
    std::function<int()> target, mirror;
protected:
    bool hostMenu(const juce::MouseEvent &e);
    bool menuClick = false;
    Panel &panel;
    float drawn = -100.0f;
    int drawnIndex = -1;
};

class Knob : public Control
{
public:
    Knob(Panel &p, std::function<int()> t, juce::String label, float diameter, sg_art::Tone tone);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    float diameter;
    sg_art::Tone tone;
    bool rotary = false;                     /* a rotary switch: steps */
    float sweep = 0.75f;                     /* (its travel: +-0.75 pi, a rotary switch's often less) */
private:
    float startV = 0;
};

/* an endless encoder (MOD AMOUNT): it turns, what it moves depends on the mode */
class Encoder : public juce::Component
{
public:
    Encoder(Panel &p, float diameter);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    float diameter, angle = 0.0f;
private:
    Panel &panel;
    float lastY = 0;
};

class Fader : public Control
{
public:
    Fader(Panel &p, std::function<int()> t, juce::String label, sg_art::Tone tone, bool horizontal, float length);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    juce::Rectangle<float> track() const;
    sg_art::Tone tone;
    bool horizontal;
    float length;
private:
    float startV = 0;
    juce::uint32 variant;
};

/* a bat toggle in its housing: 2 or 3 positions; spring: it snaps back to the middle and reports the throw */
class Toggle : public Control
{
public:
    Toggle(Panel &p, std::function<int()> t, int positions, bool vertical);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    int positions;
    bool vertical;
    std::function<void(int)> spring;         /* (the octave switch: -1 or +1) */
    int sprung = 0;
private:
    juce::SharedResourcePointer<swtd::ToggleSheet> sheet;
    int current() const { return positions - 1 - juce::jlimit(0, positions - 1, (int)std::lround(value())); }
    void throwTo(int pos);
    int dragFrom = -1;                       /* (the position when the press began; -1: no drag) */
};

/* a square button with its LEDs (lit: on; ledLevel: a brightness; two LEDs: led2) */
class Button : public Control
{
public:
    Button(Panel &p, bool dark, juce::String label);
    std::function<void()> onPress;
    std::function<float()> led1, led2;
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    bool dark, down = false;
    int leds = 1;
    /* whether its lamps look different from the last time asked (in 40 steps) */
    bool looksNew() { const int k = (led1 ? (int)std::lround(led1() * 40.0f) : 0) + 1000 * (led2 ? (int)std::lround(led2() * 40.0f) : 0); const bool n = k != look; look = k; return n; }
    int look = -1;
};

/* the window at the top left: the performance, what was touched last; a click (or right-click) lists every one */
class Display : public juce::Component
{
public:
    explicit Display(Panel &p) : panel(p) {}
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
private:
    Panel &panel;
};

class Ribbon : public juce::Component
{
public:
    explicit Ribbon(Panel &p) : panel(p) {}
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    float pos = -1.0f;
private:
    Panel &panel;
};

class Bender : public juce::Component
{
public:
    explicit Bender(Panel &p) : panel(p) {}
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    float x = 0.0f, push = 0.0f;
private:
    Panel &panel;
    juce::Point<float> start;
};

/* the LIGHT section: a small field to drag the lamp around the panel (its middle: straight above; its edge: low,
 * long shadows), double-click: the scene's own place; the scene's name in it */
class LampPad : public juce::Component
{
public:
    explicit LampPad(Panel &p) : panel(p) {}
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
private:
    void moveTo(juce::Point<float> p);
    Panel &panel;
};
/* a small knob of the LIGHT section (not a sound parameter): COLOUR (warm .. cool), SHADOW (soft .. hard) */
class LightKnob : public juce::Component
{
public:
    LightKnob(Panel &p, int which) : panel(p), which(which) {}
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    float get() const;
    void set(float v, bool done);
private:
    Panel &panel;
    int which;
    float startV = 0.0f;
};

class Panel : public juce::Component, private juce::Timer, private juce::MidiKeyboardState::Listener
{
public:
    explicit Panel(SgProcessor &p);
    ~Panel() override;
    void paint(juce::Graphics &) override;
    void paintOverChildren(juce::Graphics &) override;  /* (the light's colour, the room, the corners, the LEDs' glow) */
    void touched(int index);
    swtd::ParamWatch watch;  /* (controller and automation moves show in the display too) */
    /* the light: set (render: direction or hardness changed, the panel drawn again), remembered; while the lamp is
       dragged its place previewed */
    void applyLight(const sg_art::Light &l, bool render);
    bool lampDragging = false;
    juce::Point<float> lampPreview;
    LampPad *lampPad = nullptr;
    void message(const juce::String &s);     /* (a line in the window for a moment) */
    SgProcessor &proc;
    int sel() const { return (int)std::lround(proc.value(P_LAYER)); }
    int lp(int p) const { return PP(sel(), p); }
    bool shift = false;
    /* the sixteen select buttons' mode */
    enum Mode { PERF, PATCH, MOD, WAVE, SEQ };
    int mode = PERF, patchBank = 0, patchPick = -1;
    int modSrc = -1, modDst = -1, directSlot = -1, waveCh = 0, seqPage = 0, seqTrack = 0;
    bool splitLearn = false;
    int gridMode() const;                    /* the mode as the buttons show it (SEQ when the sequencer is on) */
    void grid(int k);                        /* buttons 1..8 (0..7), A..H (8..15) */
    float gridLed(int k) const;
    void modAmount(float delta, int steps);  /* the MOD AMOUNT encoder */
    int modParam() const;                    /* the amount the encoder moves now (-1: none) */
    void stepPreset(int d);
    void presetMenu();
    int lastTouched = -1;
    juce::String lastMessage;
    juce::uint32 touchedAt = 0, blinkPhase = 0;
    static constexpr int W = 1960, H = 996;
    szoom::Sharp sharp;
    std::vector<szoom::Section> zoomSections() const;
    juce::Colour red{ 0xff12b8cf }, ink{ 0xff35373b };
    sg_seq_t seqCache;                       /* (the edited layer's sequence, as the buttons show it) */
    Display display{ *this };
private:
    void timerCallback() override;
    void handleNoteOn(juce::MidiKeyboardState *, int, int note, float) override { lastOn.store(note); }
    void handleNoteOff(juce::MidiKeyboardState *, int, int, float) override {}
    std::atomic<int> lastOn{ -1 };           /* (the newest key, for SPLIT learning its point) */
    /* the desktop layout: the hardware's places moved into the compact panel. A region of the hardware's panel (in
       its own units) goes to a place here: x' = tx + (x - sx) * kx, y' = y + dy */
    struct Seg { juce::Rectangle<float> src; float sx, tx, kx, dy; };
    std::vector<Seg> segs;
    const Seg *segAt(float x, float y) const;
    juce::Point<float> M(float x, float y) const;
    juce::Rectangle<float> MR(juce::Rectangle<float> r) const;
    void head(const juce::String &t, float x0, float x1, float y, bool white = false);
    std::vector<juce::Point<float>> played;  /* (the knobs played most: the coat polished round them) */
    /* the twin console: the compact panel's sections (built as before) moved as blocks to their places - the UPPER
       twin on the left, the LOWER twin on the right, CHIMERA between them and the shared sections below */
    struct Move { juce::Rectangle<float> from; float dx, dy; };
    std::vector<Move> moves;
    juce::Point<float> RL(juce::Point<float> p) const;
    juce::Rectangle<float> RLR(juce::Rectangle<float> r) const;
    void relocate();
    void buildEdit();

    void retone();
    bool editBoth = false;
    struct Tile { juce::Rectangle<float> r; juce::String title; };
    std::vector<Tile> tiles;
    juce::Rectangle<float> chimTile, editTile;
    int shownLayer = -1;
    static constexpr float TWIN_X[2] = { 14.0f, 998.0f }, TWIN_Y = 116.0f, TWIN_LINE = 198.0f, CHIM_Y = 942.0f;
public:
    /* the maker's tag's centre (it ends at x 1930, 20 high): where the "?" and the Ko-fi cup sit below it */
    float tagCentreX() const { return 1930.0f - 0.5f * (tag.isValid() ? 20.0f * (float)tag.getWidth() / (float)tag.getHeight() : 120.0f); }
    /* every printed label's box (for the overlap check) and every control's */
    std::vector<std::pair<juce::Rectangle<float>, juce::String>> printBoxes() const;
    std::vector<std::pair<juce::Rectangle<float>, juce::String>> controlBoxes() const;
private:
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<Control *> controls;
    std::vector<Knob *> knobs;
    std::vector<Fader *> faders;
    std::vector<Toggle *> toggles;
    std::vector<Button *> buttons;
    Encoder *encoder = nullptr;
    struct Head { juce::String title; float x0, x1, y; bool white = false; };
    std::vector<Head> heads;                 /* the section names on their red rules */
    struct Box { juce::Rectangle<float> r; juce::String title; bool slate = false; };
    std::vector<Box> boxes;                  /* the strip's frames, the slate fields */
    struct Text { juce::Point<float> at; juce::String s; float size; int just; int style; };   /* style: 0 ink, 1 white, 2 inverse box, 3 red */
    float textWidth(const Text &t) const;
    std::vector<Text> texts;
    struct Zoom { juce::Rectangle<float> area; juce::String title; float x, y; };
    std::vector<Zoom> zooms;
    juce::Image tag;
    Knob *knob(std::function<int()> t, const char *label, float x, float y, float d, sg_art::Tone tone);
    Fader *fader(std::function<int()> t, const char *label, float x, float y, float len, sg_art::Tone tone, bool slate = false, const char *alt = "");
    Toggle *toggle(std::function<int()> t, float x, float y, int n, bool vertical, std::vector<juce::String> names, bool slate = false);
    Button *button(bool dark, const char *label, float x, float y, std::function<void()> f, float w = 30.0f, float h = 38.0f);
    void text(float x, float y, juce::String s, float size = 10.0f, int just = 1, int style = 0) { texts.push_back({ M(x, y), s, size, just, style }); }
    void rawText(float x, float y, juce::String s, float size = 10.0f, int just = 1, int style = 0) { texts.push_back({ { x, y }, s, size, just, style }); }
    void buildMod();
    void buildLight();
    void buildChimera();
    void build();
    void buildRow(int m);
    void paintFace(juce::Graphics &, float density);
    juce::Image background;
    float backgroundScale = 0.0f;
    std::vector<std::pair<Knob *, std::vector<juce::String>>> rotaryMarks;
    struct KnobScale { Knob *k; juce::String lo, hi; bool slate; };
    std::vector<KnobScale> scales;
    std::vector<juce::Rectangle<float>> slates;
};

} // namespace sg_ui

class SgEditor : public juce::AudioProcessorEditor
{
public:
    explicit SgEditor(SgProcessor &);
    ~SgEditor() override;
    void resized() override;
    void paint(juce::Graphics &g) override { g.fillAll(juce::Colour(0xff1a1b1d)); }
    sg_ui::Panel &getPanel() { return panel; }
    szoom::Driver &getZoom() { return zoom; }
private:
    SgProcessor &proc;
    juce::SharedResourcePointer<sg_ui::UiResources> resources;
    sg_ui::Panel panel;
    szoom::Driver zoom{ *this, panel, (float)sg_ui::Panel::W, (float)sg_ui::Panel::H, panel.red, panel.red, &panel.sharp };
    bool ready = false;
    /* tooltips (the control under the mouse: its name and a short line) and Cmd/Ctrl-click a control: type its value */
    swtd::Tips tips { this, "super-gemein", kTips };
    swtd::HelpButton help { "super-gemein" };   /* (the manual, tooltips; its Ko-fi cup beside it) */
    swtd::ValueEntry values { this, tips };
    std::unique_ptr<welcome::Card> welcomeCard;   /* the first start of a new player (SwtdWelcome.h) */
    swtd::SoftWindow softWindow{*this};          /* Windows: drawn in software (SwtdPicture.h) */
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SgEditor)
};
