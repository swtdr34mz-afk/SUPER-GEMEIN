/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
#include "PluginEditor.h"
#include "BinaryData.h"
#include <cmath>
#include <mutex>

using namespace sg_ui;
using juce::Colour;
using sg_art::Tone;

namespace {
constexpr float PI = 3.14159265f;
const Colour C_INK(0xff35373b), C_DIM(0xff6d7075), C_WHITE(0xfff1f0ec), C_SLATE(0xff4c4a5e), C_RED(0xffe23a35);
juce::Image *powderImg = nullptr;            /* (the coat: drawn once, kept while the plugin is loaded) */
juce::Image *faceImg = nullptr;              /* (the panel's face, the same in every window) */
std::mutex powderLock;
std::thread *warmThread = nullptr;
juce::Image makePowder(const std::atomic<bool> *stop) { return sg_art::powder(sg_ui::Panel::W, sg_ui::Panel::H, 0x6E31u, stop); }
juce::uint32 hashOf(const juce::String &s, int x, int y) { return (juce::uint32)(s.hashCode() ^ (x * 31 + y * 7919)) * 2654435761u; }
}

/* ------------------------------------------------------------------------------------ fonts --- */
static Fonts *fonts = nullptr;
Fonts &Fonts::get()
{
    if (fonts == nullptr) {
        fonts = new Fonts();
        fonts->semi = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
        fonts->bold = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize);
        fonts->mono = juce::Typeface::createSystemTypefaceFor(BinaryData::AnonymousProBold_ttf, BinaryData::AnonymousProBold_ttfSize);
    }
    return *fonts;
}
void Fonts::release() { delete fonts; fonts = nullptr; }
juce::Font Fonts::label(float h) const { return juce::Font(juce::FontOptions(semi).withHeight(h)).withExtraKerningFactor(0.03f); }
juce::Font Fonts::heading(float h) const { return juce::Font(juce::FontOptions(semi).withHeight(h)).withExtraKerningFactor(0.08f); }
juce::Font Fonts::display(float h) const { return juce::Font(juce::FontOptions(mono).withHeight(h)).withExtraKerningFactor(0.04f); }

UiResources::UiResources()
{
    warm = std::thread([this] {
        auto img = makePowder(&stop);
        if (img.isValid()) { std::lock_guard<std::mutex> l(powderLock); if (powderImg == nullptr) powderImg = new juce::Image(img); }
    });
    warmThread = &warm;
}
UiResources::~UiResources()
{
    stop = true;
    if (warm.joinable()) warm.join();
    warmThread = nullptr;
    Fonts::release(); sg_art::releaseCaches();
    delete powderImg; powderImg = nullptr;
    delete faceImg; faceImg = nullptr;
}
const juce::Image &UiResources::powder()
{
    if (warmThread != nullptr && warmThread->joinable()) warmThread->join();
    std::lock_guard<std::mutex> l(powderLock);
    if (powderImg == nullptr) powderImg = new juce::Image(makePowder(nullptr));
    return *powderImg;
}
juce::Image &UiResources::face()
{
    if (faceImg == nullptr) faceImg = new juce::Image();
    return *faceImg;
}

/* the print: a slightly condensed grotesk, as the panel's (a hair off its place, its ink a little uneven) */
static void print(juce::Graphics &g, const juce::String &s, juce::Rectangle<float> r, float size, juce::Justification j, Colour c, bool bold = false)
{
    auto &F = Fonts::get();
    juce::Graphics::ScopedSaveState ss(g);
    const float cx = j.testFlags(juce::Justification::left) ? r.getX() : j.testFlags(juce::Justification::right) ? r.getRight() : r.getCentreX();
    g.addTransform(juce::AffineTransform::scale(0.9f, 1.0f, cx, r.getCentreY()));
    auto rr = r.withX(cx - (cx - r.getX()) / 0.9f).withWidth(r.getWidth() / 0.9f);
    g.setFont(bold ? F.heading(size) : F.label(size));
    g.setColour(c);
    g.drawText(s, rr, j, false);
}
static float printWidth(const juce::String &s, float size)
{
    return juce::GlyphArrangement::getStringWidth(Fonts::get().label(size), s) * 0.9f;
}

/* ---------------------------------------------------------------------------------- control --- */
Control::Control(Panel &p, std::function<int()> t, juce::String l) : label(std::move(l)), target(std::move(t)), panel(p) {}
float Control::value() const { return panel.proc.value(index()); }
void Control::setValue(float v)
{
    panel.proc.setValue(index(), v);
    if (mirror) { int m = mirror(); if (m >= 0) panel.proc.setValue(m, v); }
    panel.touched(index());
}
bool Control::hostMenu(const juce::MouseEvent &e)
{
    menuClick = e.mods.isPopupMenu();
    if (!menuClick) return false;
    /* the host's own menu for this parameter: MIDI learn, automation */
    if (auto *ed = findParentComponentOfClass<juce::AudioProcessorEditor>())
        if (auto *host = ed->getHostContext())
            if (auto menu = host->getContextMenuForParameter(panel.proc.param(index())))
                menu->showNativeMenu(ed->getMouseXYRelative());
    return true;
}
void Control::begin()
{
    panel.proc.param(index())->beginChangeGesture();
    if (mirror) { int m = mirror(); if (m >= 0) panel.proc.param(m)->beginChangeGesture(); }
    panel.touched(index());
}
void Control::end()
{
    panel.proc.param(index())->endChangeGesture();
    if (mirror) { int m = mirror(); if (m >= 0) panel.proc.param(m)->endChangeGesture(); }
}
bool Control::changed()
{
    float v = value();
    if (v == drawn && index() == drawnIndex) return false;
    drawn = v; drawnIndex = index();
    return true;
}
static float norm(int i, float v) { float m = sg_param_max(i); return m > 0 ? v / m : 0.0f; }

/* ------------------------------------------------------------------------------------- knob --- */
Knob::Knob(Panel &p, std::function<int()> t, juce::String l, float d, Tone tn) : Control(p, std::move(t), std::move(l)), diameter(d), tone(tn) {}
void Knob::paint(juce::Graphics &g)
{
    /* the pointer: a line printed on the top (the body is in the panel's face) */
    float R = diameter * 0.5f, cx = (float)getWidth() * 0.5f, cy = (float)getHeight() * 0.5f - 2.0f;
    float a = -sweep * PI + 2.0f * sweep * PI * norm(index(), value());
    float sx = std::sin(a), sy = -std::cos(a), r0 = R * 0.12f, r1 = R * 0.72f;
    float w = diameter > 36 ? 2.2f : 1.8f;
    Colour ink = tone == sg_art::WHITE ? Colour(0xff2e3034) : Colour(0xfff6f5f1);
    g.setColour(ink.withAlpha(0.25f));
    g.drawLine(cx + sx * r0 + 0.3f, cy + sy * r0 + 0.5f, cx + sx * r1 + 0.3f, cy + sy * r1 + 0.5f, w + 0.6f);
    g.setColour(ink);
    g.drawLine(cx + sx * r0, cy + sy * r0, cx + sx * r1, cy + sy * r1, w);
}
void Knob::mouseDown(const juce::MouseEvent &e) { if (hostMenu(e)) return; startV = value(); begin(); }
void Knob::mouseDrag(const juce::MouseEvent &e)
{
    if (menuClick || e.mods.isPopupMenu()) return;
    float range = sg_param_max(index());
    bool choice = sg_param_info(index())->kind == PK_CHOICE;
    float sens = choice ? 22.0f * range : (e.mods.isShiftDown() ? 900.0f : 220.0f);
    float v = startV - (float)(e.getDistanceFromDragStartY() - e.getDistanceFromDragStartX() * 0.5f) / sens * range;
    if (choice) v = std::round(v);
    setValue(v);
}
void Knob::mouseUp(const juce::MouseEvent &) { if (!menuClick) end(); menuClick = false; }
void Knob::mouseDoubleClick(const juce::MouseEvent &e)
{
    if (e.mods.isPopupMenu() || rotary) return;
    begin(); setValue(sg_param_info(index())->def); end();
}
void Knob::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w)
{
    if (sg_param_info(index())->kind == PK_CHOICE) {
        if (w.deltaY != 0) { begin(); setValue(value() + (w.deltaY > 0 ? 1.0f : -1.0f)); end(); }
        return;
    }
    begin(); setValue(value() + w.deltaY * 0.05f); end();
}

/* ---------------------------------------------------------------------------------- encoder --- */
Encoder::Encoder(Panel &p, float d) : diameter(d), panel(p) {}
void Encoder::paint(juce::Graphics &g)
{
    float R = diameter * 0.5f, cx = (float)getWidth() * 0.5f, cy = (float)getHeight() * 0.5f - 2.0f;
    float sx = std::sin(angle), sy = -std::cos(angle);
    g.setColour(Colour(0xff2e3034));
    g.drawLine(cx + sx * R * 0.12f, cy + sy * R * 0.12f, cx + sx * R * 0.72f, cy + sy * R * 0.72f, 2.0f);
}
void Encoder::mouseDown(const juce::MouseEvent &e) { lastY = (float)e.y; }
void Encoder::mouseDrag(const juce::MouseEvent &e)
{
    float dy = lastY - (float)e.y;
    lastY = (float)e.y;
    angle += dy * 0.035f;
    panel.modAmount(dy / (e.mods.isShiftDown() ? 900.0f : 220.0f), 0);
    repaint();
}
void Encoder::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w)
{
    angle += w.deltaY * 0.6f;
    panel.modAmount(w.deltaY * 0.04f, 0);
    repaint();
}

/* ------------------------------------------------------------------------------------ fader --- */
Fader::Fader(Panel &p, std::function<int()> t, juce::String l, Tone tn, bool h, float len)
    : Control(p, std::move(t), std::move(l)), tone(tn), horizontal(h), length(len), variant(hashOf(label, 0, 0)) {}
juce::Rectangle<float> Fader::track() const
{
    if (horizontal) return { 16.0f, (float)getHeight() * 0.5f - 2.0f, length, 4.0f };
    return { (float)getWidth() * 0.5f - 2.0f, 16.0f, 4.0f, length };
}
void Fader::paint(juce::Graphics &g)
{
    auto t = track();
    float v = norm(index(), value());
    auto cap = sg_art::faderCap(tone, variant + (juce::uint32)getX() * 7u);
    if (horizontal) {
        float x = t.getX() + v * t.getWidth();
        juce::Graphics::ScopedSaveState ss(g);
        g.addTransform(juce::AffineTransform::rotation(-PI * 0.5f, x, t.getCentreY()));
        g.drawImage(cap, juce::Rectangle<float>(x - 20.0f, t.getCentreY() - 16.0f, 40.0f, 34.0f), juce::RectanglePlacement::stretchToFit);
    } else {
        float y = t.getBottom() - v * t.getHeight();
        g.drawImage(cap, juce::Rectangle<float>(t.getCentreX() - 20.0f, y - 16.0f, 40.0f, 34.0f), juce::RectanglePlacement::stretchToFit);
    }
}
void Fader::mouseDown(const juce::MouseEvent &e) { if (hostMenu(e)) return; startV = value(); begin(); }
void Fader::mouseDrag(const juce::MouseEvent &e)
{
    if (menuClick || e.mods.isPopupMenu()) return;
    float sens = length * (e.mods.isShiftDown() ? 4.0f : 1.0f);
    float d = horizontal ? (float)e.getDistanceFromDragStartX() : -(float)e.getDistanceFromDragStartY();
    setValue(startV + d / sens);
}
void Fader::mouseUp(const juce::MouseEvent &) { if (!menuClick) end(); menuClick = false; }
void Fader::mouseDoubleClick(const juce::MouseEvent &e)
{
    if (e.mods.isPopupMenu()) return;
    begin(); setValue(sg_param_info(index())->def); end();
}
void Fader::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) { begin(); setValue(value() + w.deltaY * 0.05f); end(); }

/* ----------------------------------------------------------------------------------- toggle --- */
/* positions from the top (or the left): the top is the highest value (as the panel prints them) */
Toggle::Toggle(Panel &p, std::function<int()> t, int n, bool v) : Control(p, std::move(t), {}), positions(n), vertical(v) {}
void Toggle::paint(juce::Graphics &g)
{
    auto b = getLocalBounds().toFloat();
    int v = spring ? 1 + sprung : (int)std::lround(value());
    int pos = spring ? v : positions - 1 - juce::jlimit(0, positions - 1, v);
    const auto variant = (juce::uint32)(getX() * 73856093) ^ (juce::uint32)(getY() * 19349663);
    auto hb = vertical ? juce::Rectangle<float>(15.0f, 33.0f).withCentre(b.getCentre()) : juce::Rectangle<float>(33.0f, 15.0f).withCentre(b.getCentre());
    sg_art::toggleHousing(g, hb, vertical, variant);
    const float len = 13.5f;
    float t = positions == 1 ? 0.0f : (float)pos / (float)(positions - 1) * 2.0f - 1.0f;   /* -1 .. 1 */
    juce::Point<float> tilt = vertical ? juce::Point<float>(0.03f, t * 0.95f) : juce::Point<float>(t * 0.95f, -0.08f);
    if (positions == 3 && pos == 1) tilt = { 0.04f, -0.16f };
    sg_art::toggleBat(g, b.getCentre(), tilt, len, variant);
}
void Toggle::mouseDown(const juce::MouseEvent &e)
{
    if (!spring && hostMenu(e)) return;
    float f = vertical ? (float)e.y / (float)std::max(1, getHeight()) : (float)e.x / (float)std::max(1, getWidth());
    int pos = juce::jlimit(0, positions - 1, (int)(f * (float)positions));
    if (spring) { sprung = pos - 1; if (sprung) spring(sprung); repaint(); return; }
    begin(); setValue((float)(positions - 1 - pos)); end();
    repaint();
}
void Toggle::mouseUp(const juce::MouseEvent &) { menuClick = false; if (spring) { sprung = 0; repaint(); } }

/* ----------------------------------------------------------------------------------- button --- */
Button::Button(Panel &p, bool dk, juce::String l) : Control(p, [] { return 0; }, std::move(l)), dark(dk) {}
void Button::paint(juce::Graphics &g)
{
    auto b = getLocalBounds().toFloat().reduced(5.0f, 5.0f).translated(0, down ? 0.8f : -0.8f);
    sg_art::button(g, b, dark, down, hashOf(label, getX(), getY()));
    float y = b.getY() + 8.5f;
    if (leds == 1) sg_art::led(g, { b.getCentreX(), y }, 2.8f, led1 ? led1() : 0.0f);
    else if (leds == 2) {
        sg_art::led(g, { b.getCentreX() - 5.0f, y }, 2.6f, led1 ? led1() : 0.0f);
        sg_art::led(g, { b.getCentreX() + 5.0f, y }, 2.6f, led2 ? led2() : 0.0f);
    }
}
void Button::mouseDown(const juce::MouseEvent &e)
{
    if (e.mods.isPopupMenu()) return;
    down = true;
    if (onPress) onPress();
    repaint();
}
void Button::mouseUp(const juce::MouseEvent &) { down = false; repaint(); }

/* a lamp on the panel */
namespace {
class Led : public juce::Component
{
public:
    Led(std::function<float()> l, float r) : level(std::move(l)), rad(r) { setInterceptsMouseClicks(false, false); }
    void paint(juce::Graphics &g) override { sg_art::led(g, getLocalBounds().toFloat().getCentre(), rad, juce::jlimit(0.0f, 1.0f, level())); }
    std::function<float()> level;
    float rad, shown = -1;
};
}

/* ---------------------------------------------------------------------------------- display --- */
/* a small dark window: the performance (its number, its name, its kind), below it what was touched last or what the
 * select buttons do now */
void Display::paint(juce::Graphics &g)
{
    auto r = getLocalBounds().toFloat().reduced(2.0f);
    auto &P = panel.proc;
    auto &F = Fonts::get();
    juce::Path p; p.addRoundedRectangle(r, 4.0f);
    g.setColour(Colour(0x55ffffff)); g.drawRoundedRectangle(r.expanded(1.0f).translated(0.4f, 0.8f), 5.0f, 0.9f);
    juce::ColourGradient bg(Colour(0xff101216), r.getX(), r.getY(), Colour(0xff1b1e24), r.getX(), r.getBottom(), false);
    g.setGradientFill(bg); g.fillPath(p);
    g.setColour(Colour(0xff000000)); g.drawRoundedRectangle(r, 4.0f, 1.0f);
    auto in = r.reduced(10.0f, 7.0f);
    const Colour c(0xffdbe9f2);
    int prog = P.getCurrentProgram();
    auto top = in.removeFromTop(24.0f);
    g.setFont(F.display(17.0f));
    g.setColour(c.withAlpha(0.55f));
    g.drawText(juce::String(prog + 1).paddedLeft('0', 3), top.removeFromLeft(36.0f), juce::Justification::left);
    g.setColour(c);
    g.drawText(P.getProgramName(prog).toUpperCase(), top, juce::Justification::left, true);
    in.removeFromTop(4.0f);
    g.setColour(c.withAlpha(0.18f)); g.drawHorizontalLine((int)in.getY(), in.getX(), in.getRight());
    in.removeFromTop(5.0f);
    juce::String l1, l2;
    bool spy = juce::Time::getMillisecondCounter() - panel.touchedAt < 1800;
    if (spy && panel.lastMessage.isNotEmpty()) l1 = panel.lastMessage;
    else if (spy && panel.lastTouched >= 0) {
        int i = panel.lastTouched;
        l1 = juce::String(sg_param_label(i));
        if (sg_param_layer(i) >= 0) l1 = juce::String(sg_param_layer(i) ? "LOWER " : "UPPER ") + l1;
        l2 = sgValueText(i, P.value(i));
    } else {
        static const char *const KM[3] = { "SINGLE", "DUAL", "SPLIT" };
        int km = (int)std::lround(P.value(P_KEYMODE));
        l1 = juce::String(KM[km]) + (km == KM_SINGLE ? (panel.sel() ? "  LOWER" : "  UPPER") : "") + "   " +
             (prog < SG_NPRESETS ? juce::String(SG_PRESETS[prog].category) : juce::String("USER"));
        static const char *const MODES[5] = { "PERF: 1-8 SOUND, A-H BANK", "PATCH: INTO THE LAYER", "MOD ASSIGN", "WAVE", "SEQUENCER" };
        int gm = panel.gridMode();
        l2 = MODES[gm];
        if (gm == Panel::PATCH) l2 = juce::String("PATCH: INTO ") + (panel.sel() ? "LOWER" : "UPPER");
        if (gm == Panel::WAVE) {
            int w = (int)std::lround(P.value(panel.lp(panel.waveCh ? MP_D1_ALTB : MP_D1_ALTA)));
            l2 = juce::String("WAVE ") + (panel.waveCh ? "B: W" : "A: W") + juce::String(w + 1) + " " + sg_alt_name(w);
        }
        if (gm == Panel::SEQ) {
            static const char *const TR[5] = { "STEP", "SLIDE", "ACCENT", "REST", "LENGTH" };
            l2 = juce::String("SEQ ") + TR[panel.seqTrack] + "  PAGE " + juce::String(panel.seqPage + 1);
            if (P.seqRecStep[panel.sel()].load() >= 0) l2 += "  REC " + juce::String(P.seqRecStep[panel.sel()].load() + 1);
        }
        if (gm == Panel::MOD) {
            int mp = panel.modParam();
            l2 = mp >= 0 ? juce::String(sg_param_label(mp)).fromFirstOccurrenceOf("MOD ", false, false) + " " + sgValueText(mp, P.value(mp))
                         : juce::String("MOD ASSIGN: 1-8 SOURCE, A-H DEST");
        }
    }
    g.setFont(F.display(14.5f));
    g.setColour(c.withAlpha(0.85f));
    g.drawText(l1.toUpperCase(), in.removeFromTop(19.0f), juce::Justification::left, true);
    g.setFont(F.display(spy && l2.isNotEmpty() ? 18.0f : 13.0f));
    g.setColour(c);
    g.drawText(l2.toUpperCase(), in.removeFromTop(22.0f), juce::Justification::left, true);
    /* the glass */
    juce::ColourGradient gl(Colour(0x10ffffff), r.getX(), r.getY(), Colour(0x00ffffff), r.getX() + r.getWidth() * 0.5f, r.getBottom(), false);
    g.setGradientFill(gl); g.fillPath(p);
}
void Display::mouseDown(const juce::MouseEvent &) { panel.presetMenu(); }

/* -------------------------------------------------------------------------------------- keys --- */
static juce::uint8 c8key(float v) { return (juce::uint8)juce::jlimit(0, 255, (int)std::lround(v)); }
Keys::Keys(Panel &p) : panel(p) { panel.proc.keyboardState.addListener(this); }
Keys::~Keys() { panel.proc.keyboardState.removeListener(this); }
void Keys::handleNoteOn(juce::MidiKeyboardState *, int, int note, float) { dirty.store(1); lastOn.store(note); }
void Keys::handleNoteOff(juce::MidiKeyboardState *, int, int, float) { dirty.store(1); }
juce::Rectangle<float> Keys::keyRect(int note) const
{
    const float w = (float)getWidth(), h = (float)getHeight();
    const float ww = w / 36.0f;                              /* (36 white keys) */
    static const int WHITE_IDX[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    int oct = (note - LO) / 12, k = (note - LO) % 12;
    float x = ((float)(oct * 7 + WHITE_IDX[k])) * ww;
    if (!isBlack(note)) return { x, 0.0f, ww, h };
    static const float OFF[12] = { 0, 0.62f, 0, 0.75f, 0, 0, 0.58f, 0, 0.68f, 0, 0.78f, 0 };
    float bw = ww * 0.56f;
    return { x + ww * OFF[k] + ww * 0.05f, 0.0f, bw, h * 0.6f };
}
int Keys::noteAt(juce::Point<float> p, float &vel) const
{
    for (int n = LO; n <= HI; n++) if (isBlack(n) && keyRect(n).contains(p)) { vel = juce::jlimit(0.2f, 1.0f, p.y / keyRect(n).getHeight()); return n; }
    for (int n = LO; n <= HI; n++) if (!isBlack(n) && keyRect(n).contains(p)) { vel = juce::jlimit(0.2f, 1.0f, p.y / keyRect(n).getHeight()); return n; }
    return -1;
}
void Keys::paint(juce::Graphics &g)
{
    auto &ks = panel.proc.keyboardState;
    const float h = (float)getHeight();
    /* the keybed's dark gap behind the keys */
    g.setColour(Colour(0xff141416)); g.fillRect(getLocalBounds());
    for (int n = LO; n <= HI; n++) {
        if (isBlack(n)) continue;
        auto r = keyRect(n).reduced(0.9f, 0.0f);
        bool on = ks.isNoteOnForChannels(0xffff, n);
        juce::uint32 v = hashOf("k", n, 0);
        float tint = ((float)((v >> 8) & 255) / 255.0f - 0.5f) * 4.0f;
        Colour top = Colour(c8key(244 + tint), c8key(242 + tint), c8key(236 + tint)), bot = Colour(c8key(226 + tint), c8key(224 + tint), c8key(217 + tint));
        if (on) { top = top.darker(0.08f); bot = bot.darker(0.12f); }
        juce::ColourGradient kg(top, r.getX(), r.getY(), bot, r.getX(), r.getBottom(), false);
        g.setGradientFill(kg); g.fillRoundedRectangle(r.withTrimmedTop(-3.0f), 2.5f);
        /* the shadow the panel's lip casts, the front edge's rounding, the gloss */
        juce::ColourGradient lip(Colour(0x60000000), 0, r.getY(), Colour(0x00000000), 0, r.getY() + (on ? 26.0f : 18.0f), false);
        g.setGradientFill(lip); g.fillRect(r.withHeight(28.0f));
        g.setColour(Colour(0x18000000)); g.fillRect(r.withTop(r.getBottom() - 7.0f));
        g.setColour(Colour(0x40ffffff)); g.drawLine(r.getX() + 1.5f, r.getY() + 30.0f, r.getX() + 1.5f, r.getBottom() - 8.0f, 0.8f);
        g.setColour(Colour(0x50000000)); g.drawLine(r.getRight(), r.getY(), r.getRight(), r.getBottom(), 0.8f);
    }
    for (int n = LO; n <= HI; n++) {
        if (!isBlack(n)) continue;
        auto r = keyRect(n);
        bool on = ks.isNoteOnForChannels(0xffff, n);
        juce::Path kp; kp.addRoundedRectangle(r, 2.0f);
        juce::DropShadow(Colour(0x80000000), 6, { 3, 4 }).drawForPath(g, kp);
        juce::ColourGradient kg(Colour(on ? 0xff202022 : 0xff2a2a2d), r.getX(), r.getY(), Colour(0xff050506), r.getX(), r.getBottom(), false);
        g.setGradientFill(kg); g.fillPath(kp);
        auto topf = r.reduced(r.getWidth() * 0.14f, 0.0f).withTrimmedBottom(r.getHeight() * (on ? 0.1f : 0.14f));
        juce::ColourGradient tg(Colour(0xff3a3a3e), topf.getX(), topf.getY(), Colour(0xff141416), topf.getX(), topf.getBottom(), false);
        g.setGradientFill(tg); g.fillRoundedRectangle(topf, 1.5f);
        g.setColour(Colour(0x55ffffff)); g.drawLine(topf.getX() + 1.0f, topf.getY() + 18.0f, topf.getX() + 1.0f, topf.getBottom() - 4.0f, 0.9f);
        g.setColour(Colour(0x30ffffff)); g.fillRect(topf.getX() + 2.0f, topf.getBottom() - 2.5f, topf.getWidth() - 4.0f, 1.2f);
    }
    /* the panel's lip over the keys */
    juce::ColourGradient lip(Colour(0x70000000), 0, 0, Colour(0x00000000), 0, 10.0f, false);
    g.setGradientFill(lip); g.fillRect(0.0f, 0.0f, (float)getWidth(), 10.0f);
    /* SPLIT: the split point marked */
    if ((int)std::lround(panel.proc.value(P_KEYMODE)) == KM_SPLIT) {
        int sp = 24 + (int)std::lround(72.0f * panel.proc.value(P_SPLIT));
        if (sp >= LO && sp <= HI) {
            auto r = keyRect(sp);
            g.setColour(C_RED.withAlpha(panel.splitLearn ? 0.95f : 0.7f));
            g.fillRect(r.getX() + 2.0f, h - 14.0f, r.getWidth() - 4.0f, 4.0f);
        }
    }
}
void Keys::mouseDown(const juce::MouseEvent &e)
{
    float vel = 0.8f;
    int n = noteAt(e.position, vel);
    if (n < 0) return;
    held = n;
    panel.proc.keyboardState.noteOn(1, n, vel);
}
void Keys::mouseDrag(const juce::MouseEvent &e)
{
    float vel = 0.8f;
    int n = noteAt(e.position, vel);
    if (n == held || n < 0) return;
    if (held >= 0) panel.proc.keyboardState.noteOff(1, held, 0.0f);
    held = n;
    panel.proc.keyboardState.noteOn(1, n, vel);
}
void Keys::mouseUp(const juce::MouseEvent &)
{
    if (held >= 0) panel.proc.keyboardState.noteOff(1, held, 0.0f);
    held = -1;
}

/* ------------------------------------------------------------------------------ ribbon, bender --- */
void Ribbon::paint(juce::Graphics &g)
{
    auto r = getLocalBounds().toFloat().reduced(4.0f, 8.0f);
    sg_art::ribbon(g, r);
    /* its print: the marks along it, the arrows */
    auto strip = r.withTrimmedLeft(92.0f).withTrimmedRight(92.0f);
    g.setColour(Colour(0x80dfe3e8));
    for (int i = 0; i <= 24; i++) {
        float x = strip.getX() + strip.getWidth() * (float)i / 24.0f;
        float len = i % 6 == 0 ? 7.0f : 4.0f;
        g.drawLine(x, strip.getY() + 4.0f, x, strip.getY() + 4.0f + len, 0.8f);
        g.drawLine(x, strip.getBottom() - 4.0f - len, x, strip.getBottom() - 4.0f, 0.8f);
    }
    for (int i = 1; i < 4; i++) {
        float x = strip.getX() + strip.getWidth() * (float)i / 4.0f;
        juce::Path a;
        a.addTriangle(x - 4.0f, strip.getY() + 8.0f, x + 4.0f, strip.getY() + 8.0f, x, strip.getY() + 14.0f);
        a.addTriangle(x - 4.0f, strip.getBottom() - 8.0f, x + 4.0f, strip.getBottom() - 8.0f, x, strip.getBottom() - 14.0f);
        g.setColour(Colour(0xb0e8ecf0)); g.fillPath(a);
    }
    if (pos >= 0.0f) {                                         /* the finger's pressure in the surface */
        float x = strip.getX() + strip.getWidth() * pos;
        juce::ColourGradient fg(Colour(0x40000000), x, r.getCentreY(), Colour(0x00000000), x + 22.0f, r.getCentreY(), true);
        g.setGradientFill(fg); g.fillEllipse(x - 22.0f, r.getY() + 4.0f, 44.0f, r.getHeight() - 8.0f);
    }
}
static float ribbonPos(const Ribbon &rb, float x) { float x0 = 4.0f + 92.0f, x1 = (float)rb.getWidth() - 4.0f - 92.0f; return juce::jlimit(0.0f, 1.0f, (x - x0) / (x1 - x0)); }
void Ribbon::mouseDown(const juce::MouseEvent &e) { pos = ribbonPos(*this, e.position.x); panel.proc.uiRibbonPos.store(pos); panel.proc.uiRibbonTouched.store(1); repaint(); }
void Ribbon::mouseDrag(const juce::MouseEvent &e) { pos = ribbonPos(*this, e.position.x); panel.proc.uiRibbonPos.store(pos); repaint(); }
void Ribbon::mouseUp(const juce::MouseEvent &) { pos = -1.0f; panel.proc.uiRibbonTouched.store(0); repaint(); }

void Bender::paint(juce::Graphics &g) { sg_art::bender(g, getLocalBounds().toFloat().reduced(10.0f, 14.0f), x, push); }
void Bender::mouseDown(const juce::MouseEvent &e) { start = e.position; }
void Bender::mouseDrag(const juce::MouseEvent &e)
{
    x = juce::jlimit(-1.0f, 1.0f, (e.position.x - start.x) / ((float)getWidth() * 0.35f));
    push = juce::jlimit(0.0f, 1.0f, (start.y - e.position.y) / 40.0f);
    panel.proc.uiBend.store(x); panel.proc.uiPush.store(push); panel.proc.uiBendMoved.store(1);
    repaint();
}
void Bender::mouseUp(const juce::MouseEvent &)
{
    x = 0.0f; push = 0.0f;                                     /* (it springs back) */
    panel.proc.uiBend.store(0.0f); panel.proc.uiPush.store(0.0f); panel.proc.uiBendMoved.store(1);
    repaint();
}


/* ------------------------------------------------------------------------- the select buttons --- */
int Panel::gridMode() const
{
    if (mode == PERF || mode == PATCH) {
        int m = sel();
        if (proc.value(PP(m, MP_A_ON)) > 0.5f && (int)std::lround(proc.value(PP(m, MP_A_MODE))) == AM_SEQ) return SEQ;
    }
    return mode;
}
int Panel::modParam() const
{
    if (gridMode() != MOD) return -1;
    if (modSrc >= 0 && modDst >= 0) return lp(MX(modSrc, modDst));
    if (directSlot >= 0) return lp(DR_AMT(directSlot));
    return -1;
}
static bool mapped(const SgProcessor &p, int m, int s, int d)   /* (s or d -1: any) */
{
    for (int a = 0; a < SG_NMSRC; a++)
        for (int b = 0; b < SG_NMDST; b++)
            if ((s < 0 || s == a) && (d < 0 || d == b) && std::abs(const_cast<SgProcessor &>(p).value(PP(m, MX(a, b))) - 0.5f) > 0.002f) return true;
    if (d < 0)
        for (int k = 0; k < SG_NDIRECT; k++)
            if ((s < 0 || (int)std::lround(const_cast<SgProcessor &>(p).value(PP(m, DR_SRC(k)))) == s + 1) &&
                (int)std::lround(const_cast<SgProcessor &>(p).value(PP(m, DR_SRC(k)))) > 0 && std::abs(const_cast<SgProcessor &>(p).value(PP(m, DR_AMT(k))) - 0.5f) > 0.002f) return true;
    return false;
}

void Panel::grid(int k)
{
    int m = sel();
    switch (gridMode()) {
    case PERF: {
        int n = proc.getNumPrograms(), cur = proc.getCurrentProgram();
        int target = k < 8 ? (cur / 8) * 8 + k : (k - 8) * 8 + cur % 8;
        if (target < n) proc.setCurrentProgram(target);
        else if (k >= 8 && (k - 8) * 8 < n) proc.setCurrentProgram((k - 8) * 8);
        lastTouched = -1; lastMessage = {};
        break;
    }
    case PATCH:
        if (k >= 8) { patchBank = k - 8; break; }
        if (patchBank * 8 + k < proc.getNumPrograms()) {
            patchPick = patchBank * 8 + k;
            proc.loadPatch(patchPick, m);
            message(juce::String(m ? "LOWER: " : "UPPER: ") + proc.getProgramName(patchPick));
        }
        break;
    case MOD:
        directSlot = -1;
        if (k < 8) { if (modSrc == k && modDst < 0) modSrc = -1; else { modSrc = k; if (modDst >= 0 && modDst < 0) modDst = -1; } }
        else { if (modDst == k - 8 && modSrc < 0) modDst = -1; else modDst = k - 8; }
        if (k < 8 && modDst >= 0 && modSrc == k) { /* (a source after a destination: the mapping) */ }
        break;
    case WAVE: {
        int pi = lp(waveCh ? MP_D1_ALTB : MP_D1_ALTA);
        int cur = (int)std::lround(proc.value(pi));
        int w = cur == k ? k + 16 : cur == k + 16 ? k : (cur >= 16 ? k + 16 : k);
        proc.setValue(pi, (float)w);
        touched(pi);
        break;
    }
    case SEQ: {
        int step = seqPage * 16 + k;
        switch (seqTrack) {
        case 0: proc.seqEdit(m, SgProcessor::SEQ_REC, step, step); break;             /* STEP: record from here */
        case 1: proc.seqEdit(m, SgProcessor::SEQ_FLAG, step, SQ_SLIDE); break;
        case 2: proc.seqEdit(m, SgProcessor::SEQ_FLAG, step, SQ_ACCENT); break;
        case 3: proc.seqEdit(m, SgProcessor::SEQ_FLAG, step, SQ_REST); break;
        default: proc.seqEdit(m, SgProcessor::SEQ_LENGTH, 0, step + 1); break;
        }
        seqCache = proc.seqShown(m);
        break;
    }
    default: break;
    }
    repaint();
}

float Panel::gridLed(int k) const
{
    bool blink = (blinkPhase / 6) % 2 == 0, fast = (blinkPhase / 3) % 2 == 0;
    int m = sel();
    switch (gridMode()) {
    case PERF: {
        int cur = const_cast<SgProcessor &>(proc).getCurrentProgram(), n = const_cast<SgProcessor &>(proc).getNumPrograms();
        if (k < 8) return cur % 8 == k ? 1.0f : 0.0f;
        return cur / 8 == k - 8 ? 1.0f : ((k - 8) * 8 < n ? 0.12f : 0.0f);
    }
    case PATCH:
        if (k < 8) return patchPick == patchBank * 8 + k ? 1.0f : 0.0f;
        return patchBank == k - 8 ? 1.0f : 0.0f;
    case MOD: {
        int mp = modParam();
        if (mp >= 0) {                                            /* the amount, from -100 % (1) to +100 % (H) */
            float a = (proc.value(mp) - 0.5f) * 2.0f, pos = -1.0f + 2.0f * (float)k / 15.0f;
            if (std::abs(a) < 0.01f) return k == 7 || k == 8 ? 0.35f : 0.0f;
            if (a > 0) return pos >= -0.07f && pos <= a + 0.01f ? 1.0f : 0.0f;
            return pos <= 0.07f && pos >= a - 0.01f ? 1.0f : 0.0f;
        }
        if (k < 8) return modSrc == k ? 1.0f : (mapped(proc, m, k, modDst) && blink ? 0.8f : 0.0f);
        return modDst == k - 8 ? 1.0f : (mapped(proc, m, modSrc, k - 8) && blink ? 0.8f : 0.0f);
    }
    case WAVE: {
        int cur = (int)std::lround(proc.value(lp(waveCh ? MP_D1_ALTB : MP_D1_ALTA)));
        if (cur % 16 != k) return 0.0f;
        return cur >= 16 ? (blink ? 1.0f : 0.1f) : 1.0f;
    }
    case SEQ: {
        int step = seqPage * 16 + k;
        const sg_seq_t &s = seqCache;
        bool on = false;
        switch (seqTrack) {
        case 0: on = s.note[step][0] >= 0 && step < s.length && !(s.flags[step] & SQ_REST); break;
        case 1: on = (s.flags[step] & SQ_SLIDE) != 0; break;
        case 2: on = (s.flags[step] & SQ_ACCENT) != 0; break;
        case 3: on = !(s.flags[step] & SQ_REST); break;
        default: on = step < s.length; break;
        }
        float v = on ? 1.0f : 0.0f;
        if (proc.seqRecStep[m].load() == step) v = fast ? 1.0f : 0.0f;
        if (proc.seqPlayStep[m].load() == step) v = on ? 0.15f : 0.9f;
        return v;
    }
    default: return 0.0f;
    }
}

/* MOD AMOUNT: the selected mapping's amount; with SHIFT the fine tuning (FINE ADJ) */
void Panel::modAmount(float delta, int)
{
    int i = shift ? P_FINE : modParam();
    if (i < 0) { message("MOD ASSIGN: CHOOSE A MAPPING"); return; }
    auto *pr = proc.param(i);
    pr->beginChangeGesture();
    proc.setValue(i, proc.value(i) + delta);
    pr->endChangeGesture();
    touched(i);
}

/* a control moved in MOD ASSIGN with a source chosen: a direct mapping to it (when it is one of the panel's continuous
 * controls outside the matrix) */
void Panel::touched(int i)
{
    lastTouched = i; lastMessage = {}; touchedAt = juce::Time::getMillisecondCounter();
    display.repaint();
    if (gridMode() == MOD && modSrc >= 0 && modDst < 0 && sg_param_layer(i) == sel()) {
        int p = i % MP_COUNT, dd = -1;
        for (int k = 0; k < NDD; k++) if (SG_DIRECT_PARAM[k] == p) dd = k;
        if (dd < 0) return;
        int slot = -1;
        for (int k = 0; k < SG_NDIRECT && slot < 0; k++)
            if ((int)std::lround(proc.value(lp(DR_SRC(k)))) == modSrc + 1 && (int)std::lround(proc.value(lp(DR_DST(k)))) == dd) slot = k;
        for (int k = 0; k < SG_NDIRECT && slot < 0; k++)
            if ((int)std::lround(proc.value(lp(DR_SRC(k)))) == 0) {
                slot = k;
                proc.setValue(lp(DR_SRC(k)), (float)(modSrc + 1));
                proc.setValue(lp(DR_DST(k)), (float)dd);
                proc.setValue(lp(DR_AMT(k)), 0.5f);
            }
        if (slot < 0) { message("ALL SIX DIRECT MAPPINGS IN USE"); return; }
        directSlot = slot;
        message("DIRECT " + juce::String(slot + 1) + ": " + sgValueText(lp(DR_SRC(slot)), (float)(modSrc + 1)) + " > " +
                sgValueText(lp(DR_DST(slot)), (float)dd));
    }
}
void Panel::message(const juce::String &s) { lastMessage = s; lastTouched = -1; touchedAt = juce::Time::getMillisecondCounter(); display.repaint(); }

/* ------------------------------------------------------------------------------- the presets --- */
void Panel::stepPreset(int d)
{
    int n = proc.getNumPrograms();
    if (n <= 0) return;
    proc.setCurrentProgram(((proc.getCurrentProgram() + d) % n + n) % n);
    lastTouched = -1; lastMessage = {};
    display.repaint();
    repaint();
}

/* every performance at once: the factory ones by bank (8 each, as the buttons pick them), each with its kind; the
 * user's own after them; the one playing ticked; SAVE */
void Panel::presetMenu()
{
    juce::PopupMenu m;
    int cur = proc.getCurrentProgram();
    m.addSectionHeader("PERFORMANCES");
    for (int b = 0; b * 8 < SG_NPRESETS; b++) {
        juce::PopupMenu sub;
        for (int i = b * 8; i < std::min(SG_NPRESETS, b * 8 + 8); i++)
            sub.addItem(i + 1, juce::String(i + 1).paddedLeft('0', 3) + "  " + SG_PRESETS[i].name + "   (" + SG_PRESETS[i].category + ")", true, i == cur);
        bool here = cur >= b * 8 && cur < b * 8 + 8;
        m.addSubMenu("BANK " + juce::String::charToString((juce::juce_wchar)('A' + b)) + "   " + juce::String(b * 8 + 1).paddedLeft('0', 3) + "-" +
                     juce::String(std::min(SG_NPRESETS, b * 8 + 8)).paddedLeft('0', 3), sub, true, juce::Image(), here);
    }
    if (!proc.userPresets.empty()) {
        m.addSeparator();
        m.addSectionHeader("USER");
        for (size_t i = 0; i < proc.userPresets.size(); i++) {
            int idx = SG_NPRESETS + (int)i;
            m.addItem(idx + 1, juce::String(idx + 1).paddedLeft('0', 3) + "  " + proc.userPresets[i].name, true, idx == cur);
        }
    }
    m.addSeparator();
    m.addItem(10000, "SAVE PERFORMANCE...");
    {
        juce::PopupMenu q;
        int qv = (int)std::lround(proc.value(P_QUALITY));
        q.addItem(10101, "ECO 1X (the least CPU)", true, qv == 0);
        q.addItem(10102, "HIGH 2X", true, qv == 1);
        q.addItem(10103, "ULTRA 4X", true, qv == 2);
        m.addSubMenu("QUALITY", q);
    }
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&display).withMinimumWidth(280), [this](int r) {
        if (r <= 0) return;
        if (r > 10100) { proc.setValue(P_QUALITY, (float)(r - 10101)); touched(P_QUALITY); return; }
        if (r == 10000) {
            auto *w = new juce::AlertWindow("SAVE", "The performance's name:", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor("name", proc.getProgramName(proc.getCurrentProgram()));
            w->addButton("SAVE", 1, juce::KeyPress(juce::KeyPress::returnKey));
            w->addButton("CANCEL", 0, juce::KeyPress(juce::KeyPress::escapeKey));
            w->enterModalState(true, juce::ModalCallbackFunction::create([this, w](int res) {
                if (res == 1) { int p = proc.savePreset(w->getTextEditorContents("name")); message(p >= 0 ? "SAVED" : "NOT SAVED"); }
            }), true);
            return;
        }
        proc.setCurrentProgram(r - 1);
        lastTouched = -1; lastMessage = {};
        display.repaint();
        repaint();
    });
}

/* ------------------------------------------------------------------------------------ panel --- */
Panel::Panel(SgProcessor &p) : proc(p)
{
    setSize(W, H);
    seqCache = proc.seqShown(sel());
    build();
    tag = juce::ImageCache::getFromMemory(BinaryData::swtdr34mztag_png, BinaryData::swtdr34mztag_pngSize);
    startTimerHz(30);
}
Panel::~Panel() { stopTimer(); }

Knob *Panel::knob(std::function<int()> t, const char *label, float x, float y, float d, Tone tone)
{
    auto *k = new Knob(*this, std::move(t), label, d, tone);
    owned.emplace_back(k); addAndMakeVisible(k); knobs.push_back(k); controls.push_back(k);
    float s = d + 16.0f;
    k->setBounds((int)std::lround(x - s * 0.5f), (int)std::lround(y - s * 0.5f + 2.0f), (int)s, (int)s);
    return k;
}
Fader *Panel::fader(std::function<int()> t, const char *label, float x, float y, float len, Tone tone, bool slate, const char *alt)
{
    auto *f = new Fader(*this, std::move(t), label, tone, false, len);
    owned.emplace_back(f); addAndMakeVisible(f); faders.push_back(f); controls.push_back(f);
    f->setBounds((int)x - 20, (int)y - 16, 40, (int)len + 32);
    if (*label) text(x, y + len + 23.0f, label, 10.0f, 1, slate ? 1 : 0);   /* (below a cap at 0: never under it) */
    if (*alt) text(x, y + len + 36.0f, alt, 8.5f, 1, 2);
    return f;
}
Toggle *Panel::toggle(std::function<int()> t, float x, float y, int n, bool vertical, std::vector<juce::String> names, bool slate)
{
    auto *tg = new Toggle(*this, std::move(t), n, vertical);
    owned.emplace_back(tg); addAndMakeVisible(tg); controls.push_back(tg); toggles.push_back(tg);
    if (vertical) tg->setBounds((int)x - 14, (int)y - 26, 28, 52);
    else tg->setBounds((int)x - 26, (int)y - 14, 52, 28);
    for (int i = 0; i < (int)names.size(); i++) {
        float yy = n == 3 ? y - 13.0f + 13.0f * (float)i : y - 9.0f + 18.0f * (float)i;
        if (names[(size_t)i].startsWith("~")) texts.push_back({ { x + 21.0f, yy }, names[(size_t)i], 8.5f, 3, slate ? 1 : 0 });
        else text(x + 13.0f, yy, names[(size_t)i], 8.5f, 0, slate ? 1 : 0);
    }
    return tg;
}
Button *Panel::button(bool dark, const char *label, float x, float y, std::function<void()> f, float w, float h)
{
    auto *b = new Button(*this, dark, label);
    owned.emplace_back(b); addAndMakeVisible(b); buttons.push_back(b);
    b->setBounds((int)(x - w * 0.5f - 5.0f), (int)(y - h * 0.5f - 5.0f), (int)w + 10, (int)h + 10);
    b->onPress = std::move(f);
    return b;
}

/* one layer's row: LFO 1, the DDS MODULATOR, the OSCILLATORS, the MIXER, the VCF, the VCA, the ENVELOPES, the delay's
 * SEND; the upper layer white, the lower one red */
void Panel::buildRow(int m)
{
    const float y0 = m ? 233.0f : 58.0f, fy = y0 + 16.0f, fl = 92.0f;
    const Tone tn = m ? sg_art::RED : sg_art::WHITE, dk = sg_art::DARK;
    auto L = [m](int p) { return [m, p] { return PP(m, p); }; };
    auto LS = [this, m](int p, int alt) { return [this, m, p, alt] { return PP(m, shift ? alt : p); }; };
    auto ledAt = [this](std::function<float()> l, float x, float y, float r) {
        auto *c = new Led(std::move(l), r);
        owned.emplace_back(c); addAndMakeVisible(c);
        c->setBounds((int)(x - 12), (int)(y - 12), 24, 24);
    };
    /* LFO 1 */
    ledAt([this, m] { return 0.5f + 0.5f * proc.lfo1[m].load(); }, 404, y0 + 8, 2.6f);
    fader(L(MP_L1_RATE), "RATE", 438, fy, fl, tn);
    fader(L(MP_L1_DELAY), "DELAY", 476, fy, fl, tn);
    fader(LS(MP_L1_PHASE, MP_L1_PHASE), "LR PHASE", 516, fy, fl, tn, false, "SPREAD");
    {
        auto *w = knob(L(MP_L1_WAVE), "LFO 1 WAVE", 586, y0 + 38, 28, tn);
        w->rotary = true; w->sweep = 0.62f;
        rotaryMarks.push_back({ w, { "~tri", "~rsaw", "~sh", "~sqr", "HF", "TRK" } });
    }
    toggle(L(MP_L1_MODE), 566, y0 + 110, 3, true, { "RESET", "ONCE", "FREE" });
    text(626, y0 + 97, "DDS 2", 7.5f, 1, 2); text(626, y0 + 110, "DDS 1", 7.5f, 1, 2); text(626, y0 + 123, "NORM", 7.5f, 1, 2);
    /* the DDS MODULATOR */
    fader(L(MP_DM_LFO1), "LFO 1", 686, fy, fl, tn);
    fader(L(MP_DM_ENV1), "ENV 1", 724, fy, fl, tn);
    toggle(L(MP_DM_TGT), 772, y0 + 62, 3, true, { "DDS 2", "1+2", "DDS 1" });
    toggle(L(MP_SUPER), 832, y0 + 62, 3, true, { "ON", "1/2", "OFF" });
    text(832, y0 + 6, "SUPER (DDS 1)", 8.0f, 1, 2);
    text(892, y0 + 6, "DETUNE", 8.0f, 1); text(930, y0 + 6, "WAVE", 8.0f, 1);
    fader(LS(MP_DETUNE, MP_DRIFT), "PW", 892, fy, fl, dk, false, "DRIFT");
    fader(L(MP_PWM), "PWM", 930, fy, fl, tn);
    toggle(L(MP_PWM_SRC), 976, y0 + 62, 3, true, { "ENV 1", "LFO 1", "MANUAL" });
    fader(L(MP_XMOD), "CROSS MOD", 1042, fy, fl, dk, false, "RING MOD");
    /* the OSCILLATORS (on their slate fields) */
    {
        auto *w = knob(L(MP_D1_WAVE), "DDS 1 WAVE", 1121, y0 + 42, 30, tn);
        w->rotary = true; w->sweep = 0.62f;
        rotaryMarks.push_back({ w, { "~sin", "~saw", "~tri", "~sqr", "~nse", "~alt" } });
        auto *r = knob(L(MP_D1_RANGE), "DDS 1 RANGE", 1121, y0 + 114, 30, tn);
        r->rotary = true; r->sweep = 0.62f;
        rotaryMarks.push_back({ r, { "64", "32", "16", "8", "4", "2" } });
        auto *w2 = knob(L(MP_D2_WAVE), "DDS 2 WAVE", 1220, y0 + 42, 30, tn);
        w2->rotary = true; w2->sweep = 0.62f;
        rotaryMarks.push_back({ w2, { "~sin", "~saw", "~sqr", "~tri", "~nse", "~pls" } });
        auto *r2 = knob(L(MP_D2_RANGE), "DDS 2 RANGE", 1220, y0 + 114, 30, tn);
        r2->rotary = true; r2->sweep = 0.62f;
        rotaryMarks.push_back({ r2, { "LFO", "32", "16", "8", "4", "2" } });
        auto *t = knob(L(MP_D2_TUNE), "TUNE", 1322, y0 + 40, 34, tn);
        scales.push_back({ t, "-7", "+7", true });
        text(1322, y0 + 76, "TUNE", 9.5f, 1, 1);
        toggle(L(MP_D2_MODE), 1318, y0 + 114, 3, true, { "SYNC", "RING", "NORM" }, true);
        texts.push_back({ { 1292, y0 + 101 }, "~sin", 8.0f, 3, 1 });
        texts.push_back({ { 1292, y0 + 114 }, "~sqr", 8.0f, 3, 1 });
        text(1292, y0 + 127, "OFF", 7.0f, 1, 1);
        text(1300, y0 + 143, "SUB OSC", 7.5f, 1, 1);
    }
    /* the MIXER */
    {
        auto *k = knob(LS(MP_MIX, MP_PAN), "MIX", 1416, y0 + 60, 34, tn);
        scales.push_back({ k, "DDS 1", "DDS 2", false });
        text(1416, y0 + 24, "1+2", 8.0f, 1);
        text(1416, y0 + 112, "MIX", 10.0f, 1);
        text(1416, y0 + 126, "PAN", 8.5f, 1, 2);
    }
    /* the VCF */
    toggle(L(MP_DRIVE), 1478, y0 + 62, 3, true, { "2", "1", "OFF" });
    text(1484, y0 + 100, "DRIVE", 9.0f, 1);
    fader(L(MP_HPF), "HPF", 1530, fy, fl, tn);
    fader(L(MP_LPF), "LPF", 1600, fy, fl, dk);
    fader(L(MP_RES), "RES", 1638, fy, fl, tn);
    toggle(L(MP_F_SRC), 1688, y0 + 40, 3, true, { "ENV 2", "1+2", "ENV 1" });
    toggle(L(MP_KTRK), 1688, y0 + 104, 3, true, { "ON", "1/2", "OFF" });
    text(1702, y0 + 138, "KEYTRACK", 8.5f, 1);
    fader(L(MP_F_ENV), "ENV", 1762, fy, fl, tn);
    fader(L(MP_F_LFO1), "LFO 1", 1798, fy, fl, tn);
    fader(L(MP_F_DDS2), "DDS 2", 1834, fy, fl, tn);
    /* the VCA */
    toggle(L(MP_DYN), 1878, y0 + 40, 3, true, { "ON", "1/2", "OFF" });
    text(1890, y0 + 76, "DYNAMICS", 8.5f, 1);
    toggle(L(MP_VCA_SRC), 1878, y0 + 110, 3, true, { "~gr", "~g", "ENV 2" });
    fader(L(MP_VCA_LEVEL), "ENV LEVEL", 1946, fy, fl, dk);
    fader(L(MP_VCA_LFO1), "LFO 1", 1986, fy, fl, tn);
    fader(L(MP_VCA_DDS2), "DDS 2", 2024, fy, fl, tn);
    /* the ENVELOPES (on their slate fields) */
    toggle(L(MP_E1_KTRK), 2072, y0 + 40, 3, true, { "ON", "1/2", "OFF" }, true);
    text(2084, y0 + 74, "KEYTRACK", 8.0f, 1, 1);
    toggle(L(MP_E1_MODE), 2072, y0 + 112, 3, true, { "LOOP", "INV", "NORM" }, true);
    ledAt([this, m] { return (int)std::lround(proc.value(PP(m, MP_E1_MODE))) == EM_LOOP ? proc.env1[m].load() : 0.0f; }, 2112, y0 + 99, 2.4f);
    fader(LS(MP_E1_A, MP_E1_AH), "A", 2140, fy, fl, tn, true, "AH");
    fader(LS(MP_E1_D, MP_E1_DH), "D", 2176, fy, fl, tn, true, "DH");
    fader(L(MP_E1_S), "S", 2212, fy, fl, tn, true);
    fader(L(MP_E1_R), "R", 2248, fy, fl, tn, true);
    fader(L(MP_E2_A), "A", 2310, fy, fl, tn, true);
    fader(LS(MP_E2_D, MP_E2_DH), "D", 2346, fy, fl, tn, true, "DH");
    fader(L(MP_E2_S), "S", 2382, fy, fl, tn, true);
    fader(L(MP_E2_R), "R", 2418, fy, fl, tn, true);
    /* the delay's SEND */
    fader(L(MP_DL_SEND), "SEND", 2498, fy, fl, tn);
    slates.push_back({ 1068, y0 - 4, 104, 156 });
    slates.push_back({ 1176, y0 - 4, 198, 156 });
    slates.push_back({ 2050, y0 - 4, 220, 156 });
    slates.push_back({ 2274, y0 - 4, 176, 156 });
}

void Panel::build()
{
    auto G = [](int p) { return [p] { return p; }; };
    auto ledAt = [this](std::function<float()> l, float x, float y, float r = 2.6f) {
        auto *c = new Led(std::move(l), r);
        owned.emplace_back(c); addAndMakeVisible(c);
        c->setBounds((int)(x - 12), (int)(y - 12), 24, 24);
    };
    auto toggleParam = [this](int i) { proc.setValue(i, proc.value(i) > 0.5f ? 0.0f : 1.0f); touched(i); };
    auto cycle = [this](int i, int n) { proc.setValue(i, (float)(((int)std::lround(proc.value(i)) + 1) % n)); touched(i); };

    buildRow(0);
    buildRow(1);
    /* the headers between the rows */
    heads.push_back({ "LFO 1", 392, 644, 217 });
    heads.push_back({ "DDS MODULATOR", 652, 1060, 217 });
    heads.push_back({ "OSCILLATORS", 1068, 1374, 217 });
    heads.push_back({ "MIXER", 1382, 1452, 217 });
    heads.push_back({ "VCF", 1460, 1852, 217 });
    heads.push_back({ "VCA", 1860, 2042, 217 });
    heads.push_back({ "ENVELOPES", 2050, 2450, 217 });
    heads.push_back({ "DLY", 2462, 2536, 217 });
    heads.push_back({ "LOWER", 288, 380, 217 });

    /* the window, PREV / NEXT, MASTER VOLUME; the lower layer's DETUNE */
    addAndMakeVisible(display);
    display.setBounds(22, 62, 238, 98);
    button(false, "PREV", 62, 188, [this] { stepPreset(-1); }, 40, 24)->leds = 0;
    button(false, "NEXT", 118, 188, [this] { stepPreset(1); }, 40, 24)->leds = 0;
    text(62, 206, "PREV", 8.5f); text(118, 206, "NEXT", 8.5f);
    text(204, 188, "SAVE: CLICK THE WINDOW", 7.0f, 1, 0);
    {
        auto *k = knob(G(P_VOLUME), "MASTER VOLUME", 332, 116, 40, sg_art::BLACK);
        scales.push_back({ k, "0", "+4dB", false });
        text(332, 160, "MASTER VOLUME", 9.0f);
        auto *d = knob([this] { return shift ? P_PDETUNE : P_LDETUNE; }, "DETUNE", 332, 292, 40, sg_art::RED);
        scales.push_back({ d, "-", "+", false });
        text(332, 336, "DETUNE", 9.5f);
        text(332, 350, "PERF DETUNE", 8.0f, 1, 2);
    }

    /* ------------------------------------------------------------------- the strip --- */
    const float by = 494.0f;
    boxes.push_back({ { 22, 436, 116, 112 }, "" });
    button(true, "MANUAL LOWER", 56, by, [this] { if (shift) { proc.initPatch(1); shift = false; message("INIT PATCH: LOWER"); } else proc.setValue(P_LAYER, 1); });
    button(false, "MANUAL UPPER", 104, by, [this] { if (shift) { proc.initPatch(0); shift = false; message("INIT PATCH: UPPER"); } else proc.setValue(P_LAYER, 0); });
    text(56, 448, "MANUAL", 8.0f); text(56, 459, "LOWER", 8.0f); text(104, 448, "MANUAL", 8.0f); text(104, 459, "UPPER", 8.0f);
    text(80, 534, "INIT PATCH", 8.0f, 1, 2);
    {
        auto *k = knob(G(P_TEMPO), "TEMPO", 180, by, 34, sg_art::BLACK);
        scales.push_back({ k, "30", "300", false });
        text(180, 452, "TEMPO", 9.5f);
        text(180, 536, "BPM", 7.5f);
        ledAt([this] { float bpm = proc.tempo.load(); double t = juce::Time::getMillisecondCounterHiRes() * 0.001 * bpm / 60.0; return (float)(t - std::floor(t) < 0.15 ? 1.0 : 0.0); }, 206, 468);
    }
    heads.push_back({ "HOLD", 228, 344, 428 });
    for (int m = 0; m < 2; m++) {
        float x = m ? 262.0f : 308.0f;
        auto *b = button(m == 1, m ? "HOLD LOWER" : "HOLD UPPER", x, by, [this, m, toggleParam] { toggleParam(PP(m, MP_HOLD)); });
        b->led1 = [this, m] { return proc.value(PP(m, MP_HOLD)) > 0.5f ? 1.0f : 0.0f; };
        text(x, 456, m ? "LOWER" : "UPPER", 8.5f);
    }
    heads.push_back({ "KEYBOARD", 350, 500, 428 });
    {
        static const char *const KM[3] = { "SINGLE", "DUAL", "SPLIT" };
        for (int i = 0; i < 3; i++) {
            float x = 382.0f + 44.0f * (float)i;
            auto *b = button(i > 0, KM[i], x, by, [this, i] {
                if (i == KM_SPLIT && (int)std::lround(proc.value(P_KEYMODE)) == KM_SPLIT) { splitLearn = !splitLearn; }
                else { proc.setValue(P_KEYMODE, (float)i); touched(P_KEYMODE); splitLearn = i == KM_SPLIT; }
                if (splitLearn) message("PLAY A KEY: THE SPLIT POINT");
            });
            b->led1 = [this, i] { return (int)std::lround(proc.value(P_KEYMODE)) == i ? (i == KM_SPLIT && splitLearn && (blinkPhase / 4) % 2 ? 0.2f : 1.0f) : 0.0f; };
            text(x, 456, KM[i], 8.5f);
        }
        text(470, 534, "(NOTE)", 8.0f);
    }
    boxes.push_back({ { 506, 418, 132, 134 }, "", true });
    heads.push_back({ "LAYER", 512, 632, 428, true });
    for (int m = 0; m < 2; m++) {
        float x = m ? 548.0f : 594.0f;
        auto *b = button(false, m ? "LAYER LOWER" : "LAYER UPPER", x, by, [this, m] { proc.setValue(P_LAYER, (float)m); touched(P_LAYER); seqCache = proc.seqShown(m); });
        b->led1 = [this, m] { return sel() == m ? 1.0f : 0.0f; };
        text(x, 456, m ? "LOWER" : "UPPER", 8.5f, 1, 1);
    }
    slates.push_back({ 506, 418, 132, 134 });
    heads.push_back({ "VOICE ASSIGN", 644, 822, 428 });
    {
        auto *b = button(false, "VOICE MODE", 668, by, [this, cycle] {
            if (shift) { cycle(lp(MP_V_USIZE), 4); shift = false; } else cycle(lp(MP_V_MODE), 4);
        });
        b->leds = 0;
        static const char *const VM[4] = { "SOLO", "LEGATO", "POLY 1", "POLY 2" };
        for (int i = 0; i < 4; i++) {
            ledAt([this, i] {
                if (shift) return (int)std::lround(proc.value(lp(MP_V_USIZE))) >= i ? 1.0f : 0.0f;
                return (int)std::lround(proc.value(lp(MP_V_MODE))) == i ? 1.0f : 0.0f;
            }, 692, 474.0f + 13.0f * (float)i, 2.2f);
            text(698, 474.0f + 13.0f * (float)i, VM[i], 7.5f, 0);
        }
        text(668, 456, "MODE", 8.5f);
        text(668, 534, "U. SIZE", 7.5f, 1, 2);
        auto *u = button(false, "UNISON", 758, by, [this, toggleParam] { toggleParam(lp(MP_V_UNI)); });
        u->led1 = [this] { return proc.value(lp(MP_V_UNI)) > 0.5f ? 1.0f : 0.0f; };
        text(758, 456, "UNISON", 8.5f);
        auto *bi = button(false, "BINAURAL", 802, by, [this, toggleParam] { toggleParam(lp(MP_V_BIN)); });
        bi->led1 = [this] { return proc.value(lp(MP_V_BIN)) > 0.5f ? 1.0f : 0.0f; };
        text(802, 456, "BINAURAL", 8.0f, 1, 2);
    }
    heads.push_back({ "ARPEGGIATOR / SEQUENCER", 828, 1330, 428 });
    {
        auto *on = button(false, "ARP ON", 858, by, [this, toggleParam] { toggleParam(lp(MP_A_ON)); });
        on->led1 = [this] { return proc.value(lp(MP_A_ON)) > 0.5f ? 1.0f : 0.0f; };
        text(858, 456, "ON", 8.5f);
        auto *cd = knob([this] { return lp(MP_A_DIV); }, "CLK DIV", 942, by + 2, 30, sg_art::WHITE);
        cd->rotary = true; cd->sweep = 0.7f;
        static const char *const CD[8] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T" };
        for (int i = 0; i < 8; i++) {
            float a = -0.7f * PI + 1.4f * PI * (float)i / 7.0f, lx = 942.0f + std::sin(a) * 27.0f, ly = by + 2.0f - std::cos(a) * 27.0f;
            ledAt([this, i] { return (int)std::lround(proc.value(lp(MP_A_DIV))) == i ? 1.0f : 0.0f; }, lx, ly, 2.0f);
            float tx = 942.0f + std::sin(a) * 40.0f, ty = by + 2.0f - std::cos(a) * 38.0f;
            text(tx, ty, CD[i], 7.0f, std::sin(a) < -0.2f ? 2 : std::sin(a) > 0.2f ? 0 : 1);
        }
        text(942, 538, "CLK DIV", 8.0f);
        auto *sy = button(false, "SYNC", 1018, by, [this, toggleParam] { if (shift) { shift = false; message("EXT CLK: THE HOST'S CLOCK"); } else toggleParam(lp(MP_A_SYNC)); });
        sy->led1 = [this] { return proc.value(lp(MP_A_SYNC)) > 0.5f ? 1.0f : 0.0f; };
        text(1018, 456, "SYNC", 8.5f);
        text(1018, 534, "EXT CLK", 7.5f, 1, 2);
        auto *rg = button(false, "RANGE", 1060, by, [this, cycle] {
            if (gridMode() == SEQ) { seqPage = (seqPage + 1) % 4; message("PAGE " + juce::String(seqPage + 1) + ": STEPS " + juce::String(seqPage * 16 + 1) + "-" + juce::String(seqPage * 16 + 16)); }
            else if (shift) { cycle(lp(MP_A_SWING), 5); shift = false; }
            else cycle(lp(MP_A_RANGE), 4);
        });
        rg->leds = 0;
        for (int i = 0; i < 4; i++) {
            ledAt([this, i] {
                if (gridMode() == SEQ) return seqPage == 3 - i ? 1.0f : 0.0f;
                if (shift) return (int)std::lround(proc.value(lp(MP_A_SWING))) >= 4 - i ? 1.0f : 0.0f;
                return (int)std::lround(proc.value(lp(MP_A_RANGE))) == 3 - i ? 1.0f : 0.0f;
            }, 1084, 474.0f + 13.0f * (float)i, 2.2f);
            text(1090, 474.0f + 13.0f * (float)i, juce::String(4 - i), 7.5f, 0);
        }
        text(1060, 456, "RANGE", 8.5f);
        text(1060, 534, "SWING", 7.5f, 1, 2);
        auto *md = button(false, "ARP MODE", 1122, by, [this] {
            if (shift) { shift = false; message("LOAD: THE SEQUENCES COME WITH THE PERFORMANCES"); return; }
            int i = lp(MP_A_MODE), v = (int)std::lround(proc.value(i));
            int n = proc.value(lp(MP_A_ON)) > 0.5f && v != AM_SEQ ? 4 : 5;   /* (with the arpeggiator on, SEQ is skipped) */
            proc.setValue(i, (float)((v + 1) % n)); touched(i);
            seqCache = proc.seqShown(sel());
        });
        md->leds = 0;
        static const char *const AM[5] = { "UP", "DOWN", "U&D", "RANDOM", "SEQ" };
        for (int i = 0; i < 5; i++) {
            ledAt([this, i] { return (int)std::lround(proc.value(lp(MP_A_MODE))) == i ? 1.0f : 0.0f; }, 1146, 469.0f + 12.0f * (float)i, 2.1f);
            text(1152, 469.0f + 12.0f * (float)i, AM[i], 7.0f, 0);
        }
        text(1122, 456, "MODE", 8.5f);
        text(1122, 534, "LOAD", 7.5f, 1, 2);
        auto *rec = button(true, "SEQ REC", 1212, by, [this] {
            if (shift) { shift = false; message("STORE: SAVE THE PERFORMANCE (CLICK THE WINDOW)"); return; }
            int m = sel();
            int now = proc.seqRecStep[m].load();
            proc.seqEdit(m, SgProcessor::SEQ_REC, 0, now >= 0 ? -1 : seqPage * 16);
            message(now >= 0 ? "SEQ REC OFF" : "SEQ REC: PLAY THE STEPS");
        });
        rec->led1 = [this] { return proc.seqRecStep[sel()].load() >= 0 ? ((blinkPhase / 5) % 2 ? 1.0f : 0.2f) : 0.0f; };
        texts.push_back({ { 1212, 456 }, "SEQ REC", 8.5f, 1, 4 });
        text(1212, 534, "STORE", 7.5f, 1, 2);
        auto *tr = button(false, "TRACK", 1256, by, [this] { seqTrack = (seqTrack + 1) % 5; static const char *const T[5] = { "STEP", "SLIDE", "ACCENT", "REST", "LENGTH" }; message(juce::String("TRACK: ") + T[seqTrack]); });
        tr->leds = 0;
        static const char *const TR[5] = { "STEP", "SLIDE", "ACCENT", "REST", "LENGTH" };
        for (int i = 0; i < 5; i++) {
            ledAt([this, i] { return seqTrack == i ? 1.0f : 0.0f; }, 1280, 469.0f + 12.0f * (float)i, 2.1f);
            text(1286, 469.0f + 12.0f * (float)i, TR[i], 7.0f, 0);
        }
        text(1256, 456, "TRACK", 8.5f);
    }
    /* MOD AMOUNT, MOD ASSIGN, the select buttons, PERF, PATCH, SHIFT, WAVE */
    {
        encoder = new Encoder(*this, 34);
        owned.emplace_back(encoder); addAndMakeVisible(encoder);
        encoder->setBounds(1374 - 25, 498 - 25 + 2, 50, 50);
        text(1374, 446, "MOD AMOUNT", 8.0f, 1, 2);
        text(1374, 538, "FINE ADJ", 7.5f, 1, 2);
        auto *ma = button(false, "MOD ASSIGN", 1440, 500, [this] {
            int m = sel();
            if (proc.seqRecStep[m].load() >= 0) { proc.seqEdit(m, SgProcessor::SEQ_CLEAR); proc.seqEdit(m, SgProcessor::SEQ_REC, 0, -1); seqCache = proc.seqShown(m); message("SEQUENCE CLEARED"); return; }
            if (shift && mode == MOD) {                            /* CLEAR: the source's, the destination's or every mapping */
                for (int s = 0; s < SG_NMSRC; s++)
                    for (int d = 0; d < SG_NMDST; d++)
                        if ((modSrc < 0 || modSrc == s) && (modDst < 0 || modDst == d)) proc.setValue(lp(MX(s, d)), 0.5f);
                if (modDst < 0)
                    for (int k = 0; k < SG_NDIRECT; k++)
                        if (modSrc < 0 || (int)std::lround(proc.value(lp(DR_SRC(k)))) == modSrc + 1) { proc.setValue(lp(DR_SRC(k)), 0); proc.setValue(lp(DR_AMT(k)), 0.5f); }
                shift = false; directSlot = -1;
                message("MAPPINGS CLEARED");
                return;
            }
            mode = MOD; modSrc = modDst = directSlot = -1;
        });
        ma->led1 = [this] { return gridMode() == MOD ? ((blinkPhase / 6) % 2 ? 1.0f : 0.3f) : 0.0f; };
        text(1440, 446, "MOD ASSIGN", 8.0f);
        text(1440, 538, "CLEAR", 7.5f, 1, 2);
        static const char *const SRC[8] = { "DDS 2", "LFO 2", "ENV 1", "VEL", "AT", "EXPR", "RIBN", "NOTE" };
        static const char *const DST[8] = { "LFO 1", "X MOD", "WAVE", "MIX", "HPF", "RES", "ENV1-D", "DLY TIME" };
        for (int k = 0; k < 16; k++) {
            float x = k < 8 ? 1494.0f + 31.5f * (float)k : 1766.0f + 31.5f * (float)(k - 8);
            auto *b = button(k >= 8, (juce::String("SEL ") + juce::String(k)).toRawUTF8(), x, 500, [this, k] { grid(k); }, 26, 34);
            b->led1 = [this, k] { return gridLed(k); };
            text(x, 447, k < 8 ? SRC[k] : DST[k - 8], 7.0f, 1, 4);
            text(x, 462, k < 8 ? juce::String(k + 1) : juce::String::charToString((juce::juce_wchar)('A' + k - 8)), 9.0f);
            text(x, 536, "W" + juce::String(k + 1), 7.0f, 1, 4);
        }
        text(1494, 433, "-100%", 7.0f); text(1740, 433, "0%", 7.0f); text(1987, 433, "+100%", 7.0f);
        auto *pf = button(false, "PERF", 2048, 500, [this] { mode = PERF; repaint(); });
        pf->leds = 2;
        pf->led1 = [this] { return mode == PERF ? 1.0f : 0.0f; };
        pf->led2 = [] { return 0.0f; };
        auto *pa = button(false, "PATCH", 2098, 500, [this] { mode = PATCH; patchPick = -1; repaint(); });
        pa->leds = 2;
        pa->led1 = [this] { return mode == PATCH ? 1.0f : 0.0f; };
        pa->led2 = [] { return 0.0f; };
        text(2048, 456, "PERF", 8.5f); text(2073, 444, "EDIT", 7.5f); text(2098, 456, "PATCH", 8.5f);
        text(2048, 534, "A / B", 7.5f); text(2098, 534, "A / B", 7.5f);
        auto *sh = button(true, "SHIFT", 2148, 500, [this] { shift = !shift; for (auto *c : controls) c->repaint(); repaint(); });
        sh->led1 = [this] { return shift ? ((blinkPhase / 8) % 2 == 0 ? 1.0f : 0.35f) : 0.0f; };
        text(2148, 534, "SHIFT", 8.0f, 1, 2);
        auto *wv = button(false, "WAVE", 2198, 500, [this] { if (mode == WAVE) waveCh ^= 1; else { mode = WAVE; waveCh = 0; } repaint(); });
        wv->leds = 2;
        wv->led1 = [this] { return mode == WAVE && waveCh == 0 ? 1.0f : 0.0f; };
        wv->led2 = [this] { return mode == WAVE && waveCh == 1 ? 1.0f : 0.0f; };
        text(2193, 456, "A", 7.5f); text(2203, 456, "B", 7.5f);
        text(2198, 534, "WAVE", 8.0f);
    }
    heads.push_back({ "CHORUS", 2236, 2352, 428 });
    for (int c = 0; c < 2; c++) {
        float x = c ? 2318.0f : 2270.0f;
        auto *b = button(false, c ? "CHORUS II" : "CHORUS I", x, by, [this, c, toggleParam] { toggleParam(lp(c ? MP_CH2 : MP_CH1)); });
        b->led1 = [this, c] { return proc.value(lp(c ? MP_CH2 : MP_CH1)) > 0.5f ? 1.0f : 0.0f; };
        text(x, 456, c ? "II" : "I", 9.0f);
    }
    heads.push_back({ "DELAY", 2358, 2540, 428 });
    {
        auto *t = knob([this] { return lp(MP_DL_TIME); }, "TIME", 2404, by, 36, sg_art::WHITE);
        scales.push_back({ t, "1ms", "1s", false });
        ledAt([this] { return proc.dly[sel()].load(); }, 2432, 468);
        text(2404, 538, "TIME", 9.0f);
        auto *f = knob([this] { return lp(MP_DL_FB); }, "FEEDBACK", 2494, by, 36, sg_art::WHITE);
        scales.push_back({ f, "0", "10", false });
        text(2494, 538, "FEEDBACK", 9.0f);
    }

    /* ------------------------------------------------------------ the ribbon, the name --- */
    {
        auto *rb = new Ribbon(*this);
        owned.emplace_back(rb); addAndMakeVisible(rb);
        rb->setBounds(420, 590, 1380, 80);
    }

    /* ---------------------------------------------------------- the performance section --- */
    auto PS = [this](int p) { return [this, p] { return (int)std::lround(proc.value(P_SEL_PORTA)) == SL_LOWER ? PL(p) : PU(p); }; };
    auto PSm = [this](int p) { return [this, p] { return (int)std::lround(proc.value(P_SEL_PORTA)) == SL_BOTH ? PL(p) : -1; }; };
    auto DS = [this](int p) { return [this, p] { return (int)std::lround(proc.value(P_SEL_DEST)) == SL_LOWER ? PL(p) : PU(p); }; };
    auto DSm = [this](int p) { return [this, p] { return (int)std::lround(proc.value(P_SEL_DEST)) == SL_BOTH ? PL(p) : -1; }; };
    {
        static const char *const OL[5] = { "-2", "-1", "", "+1", "+2" };
        for (int i = 0; i < 5; i++) {
            float x = 58.0f + 22.0f * (float)i;
            ledAt([this, i] {
                int pi = (int)std::lround(proc.value(P_SEL_PORTA)) == SL_LOWER ? PL(MP_OCTAVE) : PU(MP_OCTAVE);
                bool tr = std::abs(proc.value(P_TRANSPOSE) - 0.5f) > 0.01f;
                if (i == 2 && tr) return (blinkPhase / 6) % 2 ? 1.0f : 0.2f;
                return (int)std::lround(proc.value(pi)) == i ? 1.0f : 0.0f;
            }, x, 600, i == 2 ? 2.8f : 2.4f);
            if (*OL[i]) text(x + (i < 2 ? -10.0f : 10.0f), 600, OL[i], 7.5f, 1);
        }
        text(102, 584, "TRANSPOSED", 7.5f);
        auto *oc = toggle(PS(MP_OCTAVE), 102, 634, 3, false, {});
        oc->spring = [this](int d) {
            if (shift) {                                          /* SHIFT: the global transpose, +-12 */
                proc.setValue(P_TRANSPOSE, juce::jlimit(0.0f, 1.0f, proc.value(P_TRANSPOSE) + (float)d / 24.0f)); touched(P_TRANSPOSE); return;
            }
            int s = (int)std::lround(proc.value(P_SEL_PORTA));
            for (int m = 0; m < 2; m++)
                if (s == SL_BOTH || s == m) { int i = PP(m, MP_OCTAVE); proc.setValue(i, juce::jlimit(0.0f, 4.0f, proc.value(i) + (float)d)); touched(i); }
        };
        text(64, 634, "OCT-", 8.0f, 2); text(140, 634, "OCT+", 8.0f, 0);
        text(52, 649, "ST-", 7.0f, 1, 2); text(152, 649, "ST+", 7.0f, 1, 2);
        auto *pt = new Fader(*this, PS(MP_PORTA), "PORTAMENTO", sg_art::WHITE, true, 84.0f);
        pt->mirror = PSm(MP_PORTA);
        owned.emplace_back(pt); addAndMakeVisible(pt); faders.push_back(pt); controls.push_back(pt);
        pt->setBounds(196, 622 - 20, 116, 40);
        text(254, 652, "PORTAMENTO", 8.5f);
        toggle([] { return P_SEL_PORTA; }, 340, 626, 3, true, {});
        text(353, 613, "UPPER", 7.5f, 0); text(353, 626, "LOWER", 7.5f, 0); text(353, 639, "BOTH", 7.5f, 0);
    }
    heads.push_back({ "LFO 2", 20, 258, 684 });
    heads.push_back({ "DEST", 266, 384, 684 });
    {
        auto *w = knob(DS(MP_L2_WAVE), "LFO 2 WAVE", 56, 734, 30, sg_art::WHITE);
        w->rotary = true; w->sweep = 0.62f; w->mirror = DSm(MP_L2_WAVE);
        rotaryMarks.push_back({ w, { "~sin", "~rsaw", "~sh", "~sqr", "~saw", "~nse" } });
        auto *r = knob(DS(MP_L2_RATE), "RATE", 138, 734, 34, sg_art::WHITE);
        r->mirror = DSm(MP_L2_RATE);
        scales.push_back({ r, ".05Hz", "50Hz", false });
        ledAt([this] { int pi = (int)std::lround(proc.value(P_SEL_DEST)) == SL_LOWER ? 1 : 0; return proc.lfo2[pi].load(); }, 162, 708);
        text(138, 770, "RATE", 8.5f);
        auto *d = knob(DS(MP_L2_DELAY), "DELAY", 212, 734, 34, sg_art::WHITE);
        d->mirror = DSm(MP_L2_DELAY);
        scales.push_back({ d, "0", "5s", false });
        text(212, 770, "DELAY", 8.5f);
        auto *dt = toggle(DS(MP_DEST), 284, 734, 3, true, { "DDS 2", "1+2", "DDS 1" });
        dt->mirror = DSm(MP_DEST);
        toggle([] { return P_SEL_DEST; }, 338, 734, 3, true, {});
        text(351, 721, "UPPER", 7.5f, 0); text(351, 734, "LOWER", 7.5f, 0); text(351, 747, "BOTH", 7.5f, 0);
        boxes.push_back({ { 16, 788, 366, 134 }, "" });
        auto *tg = toggle(DS(MP_L2_TRIG), 32, 856, 3, true, { "LFO2 ON", "AT+TRIG", "TRIG" });
        tg->mirror = DSm(MP_L2_TRIG);
        text(32, 888, "AT>BEND", 6.5f, 1, 2);
        const float fy = 806.0f, fl = 72.0f;
        auto mk = [&](int p, const char *lab, float x, Tone t) { auto *f = fader(DS(p), lab, x, fy, fl, t); f->mirror = DSm(p); };
        mk(MP_L2_RMOD, "LFO2 RATE", 104, sg_art::DARK);
        mk(MP_L2_DDS, "DDS", 156, sg_art::WHITE);
        mk(MP_L2_VCF, "VCF", 194, sg_art::WHITE);
        mk(MP_L2_VCA, "VCA", 232, sg_art::WHITE);
        mk(MP_BEND_DDS, "DDS", 292, sg_art::WHITE);
        mk(MP_BEND_VCF, "VCF", 330, sg_art::WHITE);
        text(194, 797, "LFO 2", 7.5f, 1, 4); text(311, 797, "BENDER", 7.5f, 1, 4);
        auto *bd = new Bender(*this);
        owned.emplace_back(bd); addAndMakeVisible(bd);
        bd->setBounds(110, 940, 160, 72);
        text(92, 1004, juce::String::fromUTF8("\xe2\x96\xb3"), 9.0f);
        text(292, 976, juce::String::fromUTF8("\xe2\x97\x81 \xe2\x96\xb7"), 9.0f);
    }
    keys = new Keys(*this);
    owned.emplace_back(keys); addAndMakeVisible(keys);
    keys->setBounds(398, 736, 2154, 300);

    /* the sections a click on their name shows large */
    zooms.push_back({ { 388, 52, 258, 344 }, "LFO 1", 518, 217 });
    zooms.push_back({ { 648, 52, 416, 344 }, "DDS MODULATOR", 856, 217 });
    zooms.push_back({ { 1064, 52, 314, 344 }, "OSCILLATORS", 1221, 217 });
    zooms.push_back({ { 1378, 52, 476, 344 }, "VCF", 1656, 217 });
    zooms.push_back({ { 1856, 52, 188, 344 }, "VCA", 1951, 217 });
    zooms.push_back({ { 2046, 52, 494, 344 }, "ENVELOPES", 2250, 217 });
    zooms.push_back({ { 640, 418, 692, 136 }, "ARPEGGIATOR / SEQUENCER", 1079, 428 });
    zooms.push_back({ { 12, 572, 376, 456 }, "LFO 2", 139, 684 });
}

/* --------------------------------------------------------------------------- the panel's face --- */
static void waveIcon(juce::Graphics &g, const juce::String &kind, juce::Rectangle<float> r, Colour c)
{
    juce::Path p;
    float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), ym = r.getCentreY(), w = r.getWidth();
    juce::String k = kind.substring(1);
    if (k == "sin") { p.startNewSubPath(x0, ym); for (int i = 1; i <= 16; i++) { float t = (float)i / 16.0f; p.lineTo(x0 + w * t, ym - std::sin(t * 2 * PI) * r.getHeight() * 0.5f); } }
    else if (k == "saw") { p.startNewSubPath(x0, y1); p.lineTo(x0 + w * 0.5f, y0); p.lineTo(x0 + w * 0.5f, y1); p.lineTo(x1, y0); }
    else if (k == "rsaw") { p.startNewSubPath(x0, y0); p.lineTo(x0 + w * 0.5f, y1); p.lineTo(x0 + w * 0.5f, y0); p.lineTo(x1, y1); }
    else if (k == "sqr") { p.startNewSubPath(x0, y1); p.lineTo(x0, y0); p.lineTo(x0 + w * 0.5f, y0); p.lineTo(x0 + w * 0.5f, y1); p.lineTo(x1, y1); p.lineTo(x1, y0); }
    else if (k == "pls") { p.startNewSubPath(x0, y1); p.lineTo(x0, y0); p.lineTo(x0 + w * 0.22f, y0); p.lineTo(x0 + w * 0.22f, y1); p.lineTo(x1, y1); p.lineTo(x1, y0); }
    else if (k == "tri") { p.startNewSubPath(x0, ym); p.lineTo(x0 + w * 0.25f, y0); p.lineTo(x0 + w * 0.75f, y1); p.lineTo(x1, ym); }
    else if (k == "sh") { p.startNewSubPath(x0, ym); p.lineTo(x0 + w * 0.25f, ym); p.lineTo(x0 + w * 0.25f, y0); p.lineTo(x0 + w * 0.5f, y0); p.lineTo(x0 + w * 0.5f, y1); p.lineTo(x0 + w * 0.75f, y1); p.lineTo(x0 + w * 0.75f, ym + 1); p.lineTo(x1, ym + 1); }
    else if (k == "alt") {                                          /* (the alternative waves: a little grid) */
        auto b = r.withSizeKeepingCentre(r.getHeight() * 1.2f, r.getHeight() * 1.2f);
        g.setColour(c);
        g.drawRect(b, 0.9f);
        g.drawLine(b.getCentreX(), b.getY(), b.getCentreX(), b.getBottom(), 0.7f);
        g.drawLine(b.getX(), b.getCentreY(), b.getRight(), b.getCentreY(), 0.7f);
        return;
    }
    else if (k == "gr") { p.startNewSubPath(x0, y1); p.lineTo(x0 + w * 0.1f, y0); p.lineTo(x0 + w * 0.55f, y0); p.lineTo(x1, y1); }
    else if (k == "g") { p.startNewSubPath(x0, y1); p.lineTo(x0 + w * 0.12f, y1); p.lineTo(x0 + w * 0.12f, y0); p.lineTo(x0 + w * 0.88f, y0); p.lineTo(x0 + w * 0.88f, y1); p.lineTo(x1, y1); }
    else { p.startNewSubPath(x0, ym); for (int i = 1; i <= 10; i++) p.lineTo(x0 + w * (float)i / 10.0f, ym + (float)(((i * 7919) % 9) - 4) * r.getHeight() * 0.11f); }
    g.setColour(c);
    g.strokePath(p, juce::PathStrokeType(1.1f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
}

void Panel::paintFace(juce::Graphics &g)
{
    auto &F = Fonts::get();
    const juce::Image &coat = UiResources::powder();
    g.drawImage(coat, juce::Rectangle<float>(0, 0, (float)W, (float)H), juce::RectanglePlacement::stretchToFit);
    /* the slate fields */
    juce::uint32 sd = 3;
    for (auto &s : slates) sg_art::slateField(g, s, sd++);
    /* grease where hands rest (in the paint, under the controls): a faint dulled patch, a print's ridges */
    {
        struct Smudge { float x, y, r; };
        static const Smudge SM[] = { { 1360, 560, 34 }, { 470, 690, 40 }, { 2150, 170, 24 }, { 1600, 168, 18 }, { 120, 700, 30 } };
        for (auto &s : SM) {
            juce::ColourGradient sg(Colour(0x0d000000), s.x, s.y, Colour(0x00000000), s.x + s.r, s.y, true);
            g.setGradientFill(sg); g.fillEllipse(s.x - s.r, s.y - s.r * 0.8f, 2 * s.r, 1.6f * s.r);
            g.setColour(Colour(0x07000000));
            for (float rr = 1.5f; rr < s.r * 0.55f; rr += 1.1f) g.drawEllipse(s.x - rr, s.y - rr * 0.75f, 2 * rr, 1.5f * rr, 0.3f);
        }
    }
    /* the panel's edges: a folded steel edge, light on top, a shadow down the sides */
    {
        auto b = juce::Rectangle<float>(0, 0, (float)W, (float)H);
        g.setColour(Colour(0x90ffffff)); g.drawLine(2, 1.2f, (float)W - 2, 1.2f, 1.6f);
        for (int i = 0; i < 6; i++) { g.setColour(Colour(0x0a000000)); g.drawRect(b.reduced((float)i), 1.0f); }
        juce::ColourGradient lip(Colour(0x00000000), 0, 712, Colour(0x30000000), 0, 736, false);   /* (over the keys' bed) */
        g.setGradientFill(lip); g.fillRect(398.0f, 712.0f, 2154.0f, 24.0f);
    }
    /* the strip's frames */
    for (auto &b : boxes) {
        if (b.slate) { sg_art::slateField(g, b.r, sd++); continue; }
        g.setColour(C_INK.withAlpha(0.75f)); g.drawRect(b.r, 0.9f);
    }
    /* the headers: a red rule, the name in its gap */
    for (auto &h : heads) {
        float tw = printWidth(h.title, 11.0f) + 12.0f, cx = (h.x0 + h.x1) * 0.5f;
        g.setColour(C_RED.withAlpha(0.92f));
        g.fillRect(h.x0, h.y - 0.7f, cx - tw * 0.5f - h.x0, 1.5f);
        g.fillRect(cx + tw * 0.5f, h.y - 0.7f, h.x1 - cx - tw * 0.5f, 1.5f);
        print(g, h.title, { cx - tw * 0.5f, h.y - 8.0f, tw, 16.0f }, 11.0f, juce::Justification::centred, h.white ? C_WHITE : C_INK, true);
    }
    /* the oscillators' and envelopes' numbers */
    for (int m = 0; m < 2; m++) {
        float y0 = m ? 233.0f : 58.0f;
        for (auto x : { 1074.0f, 1182.0f, 2056.0f, 2280.0f }) {
            juce::Rectangle<float> nb(x, y0, 13, 13);
            g.setColour(C_WHITE.withAlpha(0.85f)); g.drawRect(nb, 0.8f);
            print(g, x == 1074.0f || x == 2056.0f ? "1" : "2", nb, 9.0f, juce::Justification::centred, C_WHITE);
        }
    }
    /* the fader slots and their scales */
    auto onSlate = [this](float x, float y) { for (auto &s : slates) if (s.contains(x, y)) return true; return false; };
    for (auto *f : faders) {
        auto t = f->track().translated((float)f->getX(), (float)f->getY());
        bool sl = onSlate(t.getCentreX(), t.getCentreY());
        Colour ink = sl ? C_WHITE.withAlpha(0.8f) : C_INK.withAlpha(0.8f);
        sg_art::faderSlot(g, t.expanded(f->horizontal ? 1.0f : 0.6f, f->horizontal ? 0.6f : 1.0f));
        for (int i = 0; i <= 10; i++) {
            bool major = i == 0 || i == 5 || i == 10;
            g.setColour(ink.withMultipliedAlpha(major ? 1.0f : 0.7f));
            if (f->horizontal) {
                float x = t.getX() + t.getWidth() * (float)i / 10.0f;
                g.drawLine(x, t.getY() - (major ? 9.0f : 7.0f), x, t.getY() - 4.0f, major ? 0.9f : 0.6f);
            } else {
                float y = t.getBottom() - t.getHeight() * (float)i / 10.0f;
                g.drawLine(t.getX() - (major ? 10.0f : 8.0f), y, t.getX() - 4.0f, y, major ? 0.9f : 0.6f);
                g.drawLine(t.getRight() + 4.0f, y, t.getRight() + (major ? 10.0f : 8.0f), y, major ? 0.9f : 0.6f);
            }
        }
        if (!f->horizontal) {
            bool pw = f->label == "PWM", lev = f->label == "ENV LEVEL";
            print(g, pw ? "B" : lev ? "4dB" : "10", { t.getX() - 26.0f, t.getY() - 6.0f, 14.0f, 12.0f }, 7.5f, juce::Justification::centredRight, ink);
            print(g, pw ? "A" : "0", { t.getX() - 26.0f, t.getBottom() - 6.0f, 14.0f, 12.0f }, 7.5f, juce::Justification::centredRight, ink);
            if (lev) {
                float y0 = t.getBottom() - t.getHeight() * 0.631f;
                print(g, "0dB", { t.getX() - 30.0f, y0 - 6.0f, 18.0f, 12.0f }, 7.0f, juce::Justification::centredRight, ink);
            }
        } else {
            print(g, "0", { t.getX() - 14.0f, t.getCentreY() - 6.0f, 10.0f, 12.0f }, 7.5f, juce::Justification::centredRight, ink);
            print(g, "10", { t.getRight() + 4.0f, t.getCentreY() - 6.0f, 14.0f, 12.0f }, 7.5f, juce::Justification::centredLeft, ink);
        }
    }
    /* the knobs' scales: an arc of ticks, the ends named */
    for (auto *k : knobs) {
        if (k->rotary) continue;
        auto b = k->getBounds().toFloat();
        float cx = b.getCentreX(), cy = b.getCentreY() - 2.0f, R = k->diameter * 0.5f + 4.0f;
        bool sl = onSlate(cx, cy);
        for (int i = 0; i <= 10; i++) {
            float a = -k->sweep * PI + 2.0f * k->sweep * PI * (float)i / 10.0f;
            bool major = i == 0 || i == 5 || i == 10;
            g.setColour((sl ? C_WHITE : C_INK).withAlpha(major ? 0.85f : 0.55f));
            float r0 = R + (major ? 0.0f : 1.0f), r1 = R + (major ? 4.5f : 3.5f);
            g.drawLine(cx + std::sin(a) * r0, cy - std::cos(a) * r0, cx + std::sin(a) * r1, cy - std::cos(a) * r1, major ? 0.9f : 0.6f);
        }
    }
    for (auto &s : scales) {
        auto b = s.k->getBounds().toFloat();
        float cx = b.getCentreX(), cy = b.getCentreY() - 2.0f, R = s.k->diameter * 0.5f + 9.0f;
        float a0 = -s.k->sweep * PI, a1 = s.k->sweep * PI;
        Colour ink = s.slate ? C_WHITE.withAlpha(0.85f) : C_INK.withAlpha(0.85f);
        float tw0 = printWidth(s.lo, 7.5f) + 4.0f, tw1 = printWidth(s.hi, 7.5f) + 4.0f;
        print(g, s.lo, { cx + std::sin(a0) * R - tw0, cy - std::cos(a0) * R, tw0, 11.0f }, 7.5f, juce::Justification::centredRight, ink);
        print(g, s.hi, { cx + std::sin(a1) * R, cy - std::cos(a1) * R, tw1, 11.0f }, 7.5f, juce::Justification::centredLeft, ink);
    }
    /* the rotary switches' positions */
    for (auto &ri : rotaryMarks) {
        auto *k = ri.first;
        auto b = k->getBounds().toFloat();
        float cx = b.getCentreX(), cy = b.getCentreY() - 2.0f, R = k->diameter * 0.5f + 11.0f;
        bool sl = onSlate(cx, cy);
        Colour ink = sl ? C_WHITE.withAlpha(0.9f) : C_INK.withAlpha(0.9f);
        int n = (int)ri.second.size();
        for (int i = 0; i < n; i++) {
            float a = -k->sweep * PI + 2.0f * k->sweep * PI * (float)i / (float)(n - 1);
            float x = cx + std::sin(a) * R, y = cy - std::cos(a) * R;
            const auto &s = ri.second[(size_t)i];
            if (s.startsWith("~")) waveIcon(g, s, juce::Rectangle<float>(x - 5.5f, y - 3.5f, 11.0f, 7.0f), ink);
            else print(g, s, { x - 14.0f, y - 6.0f, 28.0f, 12.0f }, 7.5f, juce::Justification::centred, ink);
        }
    }
    /* the print */
    for (auto &t : texts) {
        if (t.s.isEmpty()) continue;
        Colour c = t.style == 1 ? C_WHITE : t.style == 3 ? C_RED : t.style == 4 ? C_DIM : C_INK;
        if (t.just == 3) { waveIcon(g, t.s, juce::Rectangle<float>(t.at.x - 5.5f, t.at.y - 3.5f, 11.0f, 7.0f), c); continue; }
        juce::String s = t.s;
        if (s == "SEQ REC") {                                     /* (its red dot) */
            g.setColour(C_RED); g.fillEllipse(t.at.x - printWidth(s, t.size) * 0.5f - 8.0f, t.at.y - 2.5f, 5.0f, 5.0f);
        }
        float tw = printWidth(s, t.size) + 6.0f;
        if (t.style == 2) {                                       /* an inverse label: white on a slate box */
            juce::Rectangle<float> box(t.at.x - tw * 0.5f, t.at.y - t.size * 0.62f, tw, t.size * 1.25f);
            g.setColour(C_SLATE); g.fillRect(box);
            print(g, s, box, t.size, juce::Justification::centred, C_WHITE);
            continue;
        }
        juce::Rectangle<float> r = t.just == 1 ? juce::Rectangle<float>(t.at.x - tw * 0.5f, t.at.y - t.size, tw, t.size * 2.0f)
                                 : t.just == 2 ? juce::Rectangle<float>(t.at.x - tw, t.at.y - t.size, tw, t.size * 2.0f)
                                               : juce::Rectangle<float>(t.at.x, t.at.y - t.size, tw, t.size * 2.0f);
        auto j = t.just == 1 ? juce::Justification::centred : t.just == 2 ? juce::Justification::centredRight : juce::Justification::centredLeft;
        print(g, s, r, t.size, j, c.withMultipliedAlpha(0.92f));
    }
    /* the legend of MOD AMOUNT: a wedge from -100 % to +100 % */
    {
        juce::Path w;
        w.startNewSubPath(1494, 440); w.lineTo(1740, 437.5f); w.lineTo(1987, 435); w.lineTo(1987, 440); w.closeSubPath();
        g.setColour(C_INK.withAlpha(0.55f)); g.fillPath(w);
    }
    /* the name and what it is, the maker's tag (dark, as printed) */
    {
        juce::GlyphArrangement ga;
        auto nf = juce::Font(juce::FontOptions(F.bold).withHeight(40.0f)).withExtraKerningFactor(0.06f).withHorizontalScale(1.22f);
        ga.addLineOfText(nf, "SUPER GEMEIN", 2092.0f, 642.0f);
        juce::Path np; ga.createPath(np);
        g.setColour(C_INK); g.fillPath(np);
        print(g, "20 VOICE DUAL LAYER POLYPHONIC BINAURAL HYBRID", { 2092, 650, 460, 13 }, 10.5f, juce::Justification::centredLeft, C_INK, true);
        print(g, "SYNTHESIZER WITH SUPER-WAVE OSCILLATORS", { 2092, 664, 460, 13 }, 10.5f, juce::Justification::centredLeft, C_INK, true);
        g.setColour(C_INK); g.fillRect(2074.0f, 604.0f, 1.4f, 70.0f);
        if (tag.isValid()) {
            float th = 17.0f, tw = th * (float)tag.getWidth() / (float)tag.getHeight();
            g.setColour(C_INK);
            g.drawImage(tag, juce::Rectangle<float>(2060.0f - tw, 630.0f, tw, th), juce::RectanglePlacement::centred, true);
        }
    }
    /* the jacks' legends along the top edge (as printed above the sockets behind) */
    {
        struct Leg { float x0, x1; const char *t; };
        static const Leg LEG[] = { { 120, 330, "LAYER OUTPUTS" }, { 386, 452, "MIX OUTPUTS" }, { 486, 540, "DELAY FREEZE" },
                                   { 980, 1106, "PEDALS" }, { 1136, 1252, "MIDI" }, { 1290, 1314, "USB" } };
        for (auto &l : LEG) {
            g.setColour(C_INK.withAlpha(0.7f)); g.drawLine(l.x0, 30.0f, l.x1, 30.0f, 0.7f);
            print(g, l.t, { l.x0, 32, l.x1 - l.x0, 11 }, 7.0f, juce::Justification::centred, C_INK.withAlpha(0.85f));
        }
    }
    /* the dust (under the controls) */
    g.drawImage(sg_art::dust(W, H, 2.0f, 0xD057u, slates), juce::Rectangle<float>(0, 0, (float)W, (float)H), juce::RectanglePlacement::stretchToFit);
    /* the knobs' bodies */
    for (auto *k : knobs) {
        auto b = k->getBounds().toFloat();
        float d = k->diameter, size = d + 26.0f, cx = b.getCentreX(), cy = b.getCentreY() - 2.0f;
        auto img = sg_art::knob(d, k->tone, hashOf(k->label, k->getX(), k->getY()));
        g.drawImage(img, juce::Rectangle<float>(cx - size * 0.5f, cy - size * 0.5f + 2.0f, size, size), juce::RectanglePlacement::stretchToFit);
    }
    if (encoder) {
        auto b = encoder->getBounds().toFloat();
        float d = encoder->diameter, size = d + 26.0f;
        g.drawImage(sg_art::knob(d, sg_art::WHITE, 0xE7Cu), juce::Rectangle<float>(b.getCentreX() - size * 0.5f, b.getCentreY() - 2.0f - size * 0.5f + 2.0f, size, size),
                    juce::RectanglePlacement::stretchToFit);
    }
}

void Panel::paint(juce::Graphics &g)
{
    auto &face = UiResources::face();
    if (!face.isValid()) {
        face = juce::Image(juce::Image::RGB, W * 2, H * 2, false, juce::SoftwareImageType());
        juce::Graphics fg(face);
        fg.addTransform(juce::AffineTransform::scale(2.0f));
        paintFace(fg);
    }
    g.drawImage(face, juce::Rectangle<float>(0, 0, (float)W, (float)H), juce::RectanglePlacement::stretchToFit);
    sharp.draw(g, g.getInternalContext().getPhysicalPixelScaleFactor(), 2.0f, [this](juce::Graphics &zg, float) { paintFace(zg); });
}

std::vector<szoom::Section> Panel::zoomSections() const
{
    std::vector<szoom::Section> v;
    for (auto &z : zooms) {
        float tw = printWidth(z.title, 11.0f) + 12.0f;
        v.push_back({ z.area, { z.x - tw * 0.5f, z.y - 9.0f, tw + 16.0f, 18.0f } });
    }
    return v;
}

void Panel::timerCallback()
{
    blinkPhase++;
    int m = sel();
    if (gridMode() == SEQ || proc.seqRecStep[m].load() >= 0) seqCache = proc.seqShown(m);
    if (splitLearn && keys != nullptr) {
        int n = keys->lastOn.exchange(-1);
        if (n >= 0) {
            proc.setValue(P_SPLIT, juce::jlimit(0.0f, 1.0f, (float)(n - 24) / 72.0f));
            splitLearn = false;
            message("SPLIT POINT: " + sgValueText(P_SPLIT, proc.value(P_SPLIT)));
            keys->repaint();
        }
    } else if (keys != nullptr) keys->lastOn.store(-1);
    for (auto *c : controls) if (c->changed()) c->repaint();
    for (auto *b : buttons) b->repaint();
    for (auto &o : owned)
        if (auto *l = dynamic_cast<Led *>(o.get())) {
            float v = juce::jlimit(0.0f, 1.0f, l->level());
            if (std::abs(v - l->shown) > 0.02f) { l->shown = v; l->repaint(); }
        }
    if (keys != nullptr) keys->repaint();
    if (juce::Time::getMillisecondCounter() - touchedAt < 2200) display.repaint();
    else if ((blinkPhase % 10) == 0) display.repaint();
}

/* ----------------------------------------------------------------------------------- editor --- */
SgEditor::SgEditor(SgProcessor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    /* the size: the project's (or, in a new instance, the last one used); read before the limits, which resize the
       editor on their own and would otherwise overwrite it with their minimum */
    const float s = juce::jlimit(0.35f, 1.5f, proc.uiScale.load());
    addAndMakeVisible(panel);
    zoom.setSections(panel.zoomSections());
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio((double)sg_ui::Panel::W / sg_ui::Panel::H);
    setResizeLimits(sg_ui::Panel::W * 35 / 100, sg_ui::Panel::H * 35 / 100, sg_ui::Panel::W * 3 / 2, sg_ui::Panel::H * 3 / 2);
    ready = true;
    setSize((int)std::lround(sg_ui::Panel::W * s), (int)std::lround(sg_ui::Panel::H * s));
}
SgEditor::~SgEditor() { SgProcessor::rememberScale(proc.uiScale.load()); }
void SgEditor::resized()
{
    float s = (float)getWidth() / (float)sg_ui::Panel::W;
    zoom.resized();
    if (ready) proc.uiScale.store(s);
}
