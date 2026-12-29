/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
#include "PluginEditor.h"
#include "SwtdGesture.h"
#include "SwtdMidiLearn.h"
#include "SwtdPresets.h"
#include "PatchFolderIO.h"
#include "BinaryData.h"
#include <typeinfo>
#include <cmath>
#include <mutex>
#include "../common/SwtdPicture.h"

using namespace sg_ui;
using juce::Colour;
using sg_art::Tone;

namespace {
constexpr float PI = 3.14159265f;
const Colour C_INK(0xff35373b), C_DIM(0xff6d7075), C_WHITE(0xfff1f0ec), C_SLATE(0xff4c4a5e), C_RED(0xffe23a35);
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
/* (the print larger and bolder than the hardware's: read at a glance on a small screen) */
constexpr float FS = 1.4f;    /* (1.4: readable on a 1080p screen too, the window at ~82 %) */
juce::Font Fonts::label(float h) const { return juce::Font(juce::FontOptions(bold).withHeight(h * FS)).withExtraKerningFactor(0.02f); }
juce::Font Fonts::heading(float h) const { return juce::Font(juce::FontOptions(bold).withHeight(h * FS)).withExtraKerningFactor(0.07f); }
juce::Font Fonts::display(float h) const { return juce::Font(juce::FontOptions(mono).withHeight(h)).withExtraKerningFactor(0.04f); }

UiResources::UiResources() {}
UiResources::~UiResources()
{
    Fonts::release(); sg_art::releaseCaches(); sg_art::releaseRendered();
}

/* the print: a slightly condensed grotesk, as the panel's (a hair off its place, its ink a little uneven) */
/* the print's size in one place (the arturia-like readability): small print grows most, a name never under 10 */
static float printSize(float size) { return size < 12.0f ? juce::jmax(10.0f, size * 1.32f) : size; }
static void print(juce::Graphics &g, const juce::String &s, juce::Rectangle<float> r, float size, juce::Justification j, Colour c, bool bold = false)
{
    auto &F = Fonts::get();
    const float grown = printSize(size);
    r = r.withSizeKeepingCentre(r.getWidth(), juce::jmax(r.getHeight(), grown * 1.3f));
    size = grown;
    juce::Graphics::ScopedSaveState ss(g);
    const float cx = j.testFlags(juce::Justification::left) ? r.getX() : j.testFlags(juce::Justification::right) ? r.getRight() : r.getCentreX();
    g.addTransform(juce::AffineTransform::scale(0.9f, 1.0f, cx, r.getCentreY()));
    auto rr = r.withX(cx - (cx - r.getX()) / 0.9f).withWidth(r.getWidth() / 0.9f);
    auto f = bold ? F.heading(size) : F.label(size);
    const float w = juce::GlyphArrangement::getStringWidth(f, s);
    if (w > rr.getWidth() + 2.0f && w > 0.0f) {   /* (squeezed into its place, not over its neighbour; then a hair smaller, never cut) */
        float k = (rr.getWidth() + 2.0f) / w;
        if (k < 0.72f) {
            float h = juce::jmax(size / 1.32f, size * k / 0.72f);
            f = bold ? F.heading(h) : F.label(h);
            k = juce::jmin(1.0f, (rr.getWidth() + 2.0f) / juce::GlyphArrangement::getStringWidth(f, s));
        }
        f = f.withHorizontalScale(juce::jmax(0.6f, k));
    }
    g.setFont(f);
    g.setColour(c);
    g.drawFittedText(s, rr.toNearestInt().expanded(2, 0), j, 1, 0.55f);   /* (fitted: squeezed, never cut) */
}
static float printWidth(const juce::String &s, float size)
{
    size = printSize(size);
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
    swtd::MidiLearn::showMenuFor(*this, panel.proc.param(index()));   /* MIDI Learn / Forget MIDI, then the host's menu */
    return true;
}
void Control::begin()
{
    swtd::gestureBegin(panel.proc.param(index()));
    if (mirror) { int m = mirror(); if (m >= 0) swtd::gestureBegin(panel.proc.param(m)); }
    panel.touched(index());
}
void Control::end()
{
    swtd::gestureEnd(panel.proc.param(index()));
    if (mirror) { int m = mirror(); if (m >= 0) swtd::gestureEnd(panel.proc.param(m)); }
}
/* where the areas of two controls of one kind lie on each other, each has the half that is its own */
bool Control::hitTest(int x, int y)
{
    const auto p = juce::Point<int>(x, y) + getPosition();
    const auto far2 = [&p](const juce::Component &c) { return c.getBounds().toFloat().getCentre().getDistanceSquaredFrom(p.toFloat()); };
    if (auto *all = getParentComponent())
        for (auto *c : all->getChildren())
            if (c != this && c->isVisible() && c->getBounds().contains(p) && typeid(*c) == typeid(*this) && far2(*c) < far2(*this)) return false;
    return true;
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
    auto c = getLocalBounds().toFloat().getCentre();
    sg_art::knobPointer(g, juce::Rectangle<float>(diameter / 0.84f, diameter / 0.84f).withCentre(c), norm(index(), value()), sweep, tone);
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
        if (w.deltaY != 0) { begin(); setValue(value() + ((float) swtd::wheelSteps(this, w))); end(); }
        return;
    }
    begin(); setValue(value() + w.deltaY * 0.05f); end();
}

/* ---------------------------------------------------------------------------------- encoder --- */
Encoder::Encoder(Panel &p, float d) : diameter(d), panel(p) {}
void Encoder::paint(juce::Graphics &g)
{
    auto c = getLocalBounds().toFloat().getCentre();
    float pos = std::fmod(angle / (2.0f * PI) + 100.5f, 1.0f);
    sg_art::knobPointer(g, juce::Rectangle<float>(diameter / 0.84f, diameter / 0.84f).withCentre(c), pos, 1.0f, sg_art::WHITE);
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
    if (horizontal) return { 18.0f, (float)getHeight() * 0.5f - 2.0f, length, 4.0f };
    return { (float)getWidth() * 0.5f - 2.0f, 16.0f, 4.0f, length };
}
void Fader::paint(juce::Graphics &g)
{
    auto t = track();
    float v = norm(index(), value());
    /* the cap: rendered, each its own (a hair off the slot's middle, its own wear) */
    juce::uint32 vr = variant ^ ((juce::uint32)getX() * 73856093u) ^ ((juce::uint32)getY() * 19349663u);
    vr = (vr ^ (vr >> 15)) * 2246822519u; vr ^= vr >> 13;
    const int seed = (int)(vr % 100000u);
    const float jit = ((float)(vr % 7u) - 3.0f) * 0.12f;          /* (sideways: the cap's play on its stem) */
    const float lag = ((float)((vr >> 9) % 9u) - 4.0f) * 0.28f;   /* (along: never quite on the printed line) */
    if (horizontal) {
        float x = t.getX() + v * t.getWidth() + lag;
        sg_art::faderCapBody(g, juce::Rectangle<float>(22.0f, 30.0f).withCentre({ x, t.getCentreY() + jit }), seed, 8.5f, tone);
    } else {
        float y = t.getBottom() - v * t.getHeight() + lag;
        sg_art::faderCapBody(g, juce::Rectangle<float>(30.0f, 21.0f).withCentre({ t.getCentreX() + jit, y }), seed, 8.5f, tone);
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
    /* a real miniature toggle, modelled as a solid (common/SwtdToggle.h) */
    auto b = getLocalBounds().toFloat();
    int v = spring ? 1 + sprung : (int)std::lround(value());
    int pos = spring ? v : positions - 1 - juce::jlimit(0, positions - 1, v);
    const int variant = (int)((((juce::uint32)getX() * 73856093u) ^ ((juce::uint32)getY() * 19349663u)) >> 7);
    float lx, ly, lz;
    sg_art::lightVector(lx, ly, lz);                                               /* (the scene's lamp: the shadow falls away from it) */
    sheet->load(BinaryData::toggledark_png, BinaryData::toggledark_pngSize);
    sheet->draw(g, b.getCentre(), 1.0f, swtd::ToggleSheet::way(pos, positions, vertical), variant, lx > 0.1f, ly > 0.1f);
}
void Toggle::throwTo(int pos)
{
    pos = juce::jlimit(0, positions - 1, pos);
    if (pos == current()) return;
    begin(); setValue((float)(positions - 1 - pos)); end();
    repaint();
}
/* a click always moves the lever: on the other side it jumps there, on the lever itself it flips over
   (3 positions: from the middle toward the half clicked, from an end back to the middle); a drag throws it too */
void Toggle::mouseDown(const juce::MouseEvent &e)
{
    dragFrom = -1;
    if (!spring && hostMenu(e)) return;
    float f = vertical ? (float)e.y / (float)std::max(1, getHeight()) : (float)e.x / (float)std::max(1, getWidth());
    int pos = juce::jlimit(0, positions - 1, (int)(f * (float)positions));
    if (spring) { sprung = pos - 1; if (sprung) spring(sprung); repaint(); return; }
    const int cur = current();
    if (pos == cur)
        pos = positions == 2 ? 1 - cur : cur == 1 ? (f < 0.5f ? 0 : 2) : 1;
    dragFrom = pos;
    begin();                                 /* (one gesture from the press to the release) */
    throwTo(pos);
}
void Toggle::mouseDrag(const juce::MouseEvent &e)
{
    if (spring || menuClick || dragFrom < 0) return;
    const int d = vertical ? e.getDistanceFromDragStartY() : e.getDistanceFromDragStartX();
    if (std::abs(d) >= 10) throwTo(dragFrom + (d > 0 ? 1 : -1) * (positions == 2 ? 1 : 1 + std::abs(d) / 30));
}
void Toggle::mouseUp(const juce::MouseEvent &) { if (dragFrom >= 0) end(); menuClick = false; dragFrom = -1; if (spring) { sprung = 0; repaint(); } }
void Toggle::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w)
{
    if (spring || std::abs(w.deltaY) < 0.01f) return;
    throwTo(current() + ((-swtd::wheelSteps(this, w))));
}

/* ----------------------------------------------------------------------------------- button --- */
Button::Button(Panel &p, bool dk, juce::String l) : Control(p, [] { return 0; }, std::move(l)), dark(dk) {}
void Button::paint(juce::Graphics &g)
{
    auto b = getLocalBounds().toFloat().reduced(8.0f, 8.0f);
    sg_art::buttonBody(g, b, dark, down, (int)(hashOf(label, getX(), getY()) % 1000000u));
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

/* ------------------------------------------------------------------------- the 90s car-radio LCD --- */
/* fourteen-segment characters, a little slanted, amber on the dark glass; the unlit segments faintly there */
namespace lcd14 {
enum : unsigned { A = 1, B = 2, C = 4, D = 8, E = 16, F = 32, G1 = 64, G2 = 128, H = 256, I = 512, J = 1024, K = 2048, L = 4096, M = 8192 };
static unsigned segs(juce::juce_wchar ch)
{
    switch (juce::CharacterFunctions::toUpperCase(ch)) {
    case '0': return A | B | C | D | E | F;          case '1': return B | C;
    case '2': return A | B | G1 | G2 | E | D;         case '3': return A | B | C | D | G2;
    case '4': return F | G1 | G2 | B | C;             case '5': return A | F | G1 | G2 | C | D;
    case '6': return A | F | E | D | C | G1 | G2;     case '7': return A | B | C;
    case '8': return A | B | C | D | E | F | G1 | G2; case '9': return A | B | C | D | F | G1 | G2;
    case 'A': return A | B | C | E | F | G1 | G2;     case 'B': return A | B | C | D | I | L | G2;
    case 'C': return A | D | E | F;                   case 'D': return A | B | C | D | I | L;
    case 'E': return A | D | E | F | G1 | G2;         case 'F': return A | E | F | G1;
    case 'G': return A | C | D | E | F | G2;          case 'H': return B | C | E | F | G1 | G2;
    case 'I': return A | D | I | L;                   case 'J': return B | C | D | E;
    case 'K': return E | F | G1 | J | M;              case 'L': return D | E | F;
    case 'M': return B | C | E | F | H | J;           case 'N': return B | C | E | F | H | M;
    case 'O': return A | B | C | D | E | F;           case 'P': return A | B | E | F | G1 | G2;
    case 'Q': return A | B | C | D | E | F | M;       case 'R': return A | B | E | F | G1 | G2 | M;
    case 'S': return A | C | D | F | G1 | G2;         case 'T': return A | I | L;
    case 'U': return B | C | D | E | F;               case 'V': return E | F | K | J;
    case 'W': return B | C | E | F | K | M;           case 'X': return H | J | K | M;
    case 'Y': return H | J | L;                       case 'Z': return A | D | J | K;
    case '-': return G1 | G2;                         case '+': return G1 | G2 | I | L;
    case '/': return J | K;                           case '\\': return H | M;
    case '<': return J | M;                           case '>': return H | K;
    case '(': return J | M;                           case ')': return H | K;
    case '_': return D;                               case '\'': return I;
    case '*': return G1 | G2 | H | I | J | K | L | M; case '%': return J | K | F | C;
    case '&': return A | H | G1 | E | D | M | I;      case '=': return G2 | G1 | D;
    case '#': return B | C | G1 | G2 | I | L | D;     case '?': return A | B | G2 | L;
    default: return 0;
    }
}
/* one character in box r (before the slant); on: its lit colour */
static void draw(juce::Graphics &g, juce::Rectangle<float> r, unsigned on, juce::Colour lit, juce::Colour ghost, bool dot)
{
    const float t = juce::jmax(1.2f, r.getHeight() * 0.11f), gap = t * 0.55f;
    const float x0 = r.getX() + t * 0.5f, x1 = r.getRight() - t * 0.5f, xm = r.getCentreX();
    const float y0 = r.getY() + t * 0.5f, y1 = r.getBottom() - t * 0.5f, ym = r.getCentreY();
    struct S { unsigned bit; float ax, ay, bx, by; };
    const S sg[] = { { A, x0, y0, x1, y0 }, { B, x1, y0, x1, ym }, { C, x1, ym, x1, y1 }, { D, x0, y1, x1, y1 },
                     { E, x0, ym, x0, y1 }, { F, x0, y0, x0, ym }, { G1, x0, ym, xm, ym }, { G2, xm, ym, x1, ym },
                     { H, x0, y0, xm, ym }, { I, xm, y0, xm, ym }, { J, x1, y0, xm, ym }, { K, x0, y1, xm, ym },
                     { L, xm, ym, xm, y1 }, { M, x1, y1, xm, ym } };
    auto bar = [&](const S &s, float w) {
        juce::Point<float> a(s.ax, s.ay), b(s.bx, s.by);
        auto d = b - a; float len = d.getDistanceFromOrigin();
        if (len < 1e-3f) return;
        auto u = d / len;
        juce::Path p;
        p.startNewSubPath(a + u * gap); p.lineTo(b - u * gap);
        g.strokePath(p, juce::PathStrokeType(w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    };
    g.setColour(ghost);
    for (auto &s : sg) if (!(on & s.bit)) bar(s, t);
    /* lit: a soft halo of the backlight, then the segment */
    g.setColour(lit.withAlpha(0.18f));
    for (auto &s : sg) if (on & s.bit) bar(s, t * 2.2f);
    g.setColour(lit);
    for (auto &s : sg) if (on & s.bit) bar(s, t);
    g.setColour(dot ? lit : ghost);
    g.fillEllipse(r.getRight() + t * 0.35f, y1 - t * 0.5f, t, t);
}
/* a line of text, n cells starting at (x, y), each w x h with a step; returns nothing (what does not fit is cut) */
static void line(juce::Graphics &g, const juce::String &text, float x, float y, float w, float h, float step, int n, juce::Colour lit, juce::Colour ghost)
{
    juce::Graphics::ScopedSaveState ss(g);
    g.addTransform(juce::AffineTransform::shear(-0.12f, 0.0f).translated(0.12f * (y + h), 0.0f));   /* (the slant, about the line's foot) */
    int cell = 0;
    for (int i = 0; i < text.length() && cell < n; i++) {
        auto ch = text[i];
        if (ch == '.' || ch == ',') continue;
        bool dot = i + 1 < text.length() && (text[i + 1] == '.' || text[i + 1] == ',');
        draw(g, { x + step * (float)cell, y, w, h }, segs(ch), lit, ghost, dot);
        cell++;
    }
    for (; cell < n; cell++) draw(g, { x + step * (float)cell, y, w, h }, 0, lit, ghost, false);
}
} // namespace lcd14

static void paintCarRadio(juce::Graphics &g, Display &d, Panel &panel, const juce::String &name, int prog, const juce::String &l1, const juce::String &l2)
{
    auto r = d.getLocalBounds().toFloat().reduced(2.0f);
    auto &P = panel.proc;
    auto &F = Fonts::get();
    /* the bezel, the glass: dark, a hint of the amber backlight bleeding through */
    juce::Path p; p.addRoundedRectangle(r, 5.0f);
    g.setColour(Colour(0x55ffffff)); g.drawRoundedRectangle(r.expanded(1.0f).translated(0.4f, 0.8f), 6.0f, 0.9f);
    g.setColour(Colour(0xff050506)); g.fillPath(p);
    auto glass = r.reduced(4.0f);
    juce::Path gp; gp.addRoundedRectangle(glass, 3.0f);
    juce::ColourGradient bg(Colour(0xff1d1206), glass.getCentreX(), glass.getCentreY(), Colour(0xff0b0704), glass.getX(), glass.getY(), true);
    g.setGradientFill(bg); g.fillPath(gp);
    const Colour lit(0xffffa531), ghost = Colour(0xffffa531).withAlpha(0.075f);
    /* the program number and name, large */
    auto nm = name.toUpperCase();
    juce::String num = juce::String(prog + 1).paddedLeft('0', 3);
    const float x = glass.getX() + 10.0f;
    lcd14::line(g, num, x, glass.getY() + 8.0f, 12.0f, 24.0f, 17.0f, 3, lit.withAlpha(0.8f), ghost);
    lcd14::line(g, nm, x + 58.0f, glass.getY() + 8.0f, 12.0f, 24.0f, 17.5f, 16, lit, ghost);
    /* the second line, smaller */
    juce::String info = (l2.isNotEmpty() ? l1 + "  " + l2 : l1).replace(":", "").replace("   ", " ").replace("   ", " ").trim();
    lcd14::line(g, info, x, glass.getY() + 42.0f, 7.5f, 14.0f, 11.2f, 31, lit.withAlpha(0.92f), ghost);
    /* the little legends along the bottom, each lit when it is so (as the radio's ST, LOUD, TP) */
    int km = (int)std::lround(P.value(P_KEYMODE));
    bool chim = P.value(P_CHIMERA) > 0.5f;
    bool arp = P.value(panel.lp(MP_A_ON)) > 0.5f;
    struct Ic { const char *t; bool on; };
    const Ic ic[] = { { "UPPER", km != KM_SINGLE || !panel.sel() }, { "LOWER", km != KM_SINGLE || panel.sel() },
                      { "DUAL", km == KM_DUAL }, { "SPLIT", km == KM_SPLIT }, { "ARP", arp },
                      { "BINAURAL", P.value(panel.lp(MP_V_BIN)) > 0.5f }, { "CHIMERA", chim } };
    float ix = x;
    const float iy = glass.getBottom() - 17.0f;
    for (auto &c : ic) {
        auto f = F.display(10.5f);
        g.setFont(f);
        float w = juce::GlyphArrangement::getStringWidth(f, c.t) + 8.0f;
        auto box = juce::Rectangle<float>(ix, iy, w, 13.0f);
        g.setColour(c.on ? lit.withAlpha(0.95f) : ghost.withAlpha(0.12f));
        g.drawText(c.t, box, juce::Justification::centred, false);
        if (c.on) { g.setColour(lit.withAlpha(0.12f)); g.fillRoundedRectangle(box.reduced(0, 1.0f), 2.0f); }
        ix += w + 4.0f;
    }
    /* the glass: a dull reflection across its top */
    juce::ColourGradient gl(Colour(0x14ffffff), glass.getX(), glass.getY(), Colour(0x00ffffff), glass.getX(), glass.getY() + glass.getHeight() * 0.45f, false);
    g.setGradientFill(gl); g.fillPath(gp);
}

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
    int prog = P.currentPatch();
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
    if (SgProcessor::setting("lcdCarRadio", 0) > 0.5) {
        g.fillAll(Colour(0xff2a2d31));
        paintCarRadio(g, *this, panel, P.getProgramName(prog), prog, l1, l2);
        return;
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
        int n = proc.numPatches(), cur = proc.currentPatch();
        int target = k < 8 ? (cur / 8) * 8 + k : (k - 8) * 8 + cur % 8;
        if (target < n) proc.loadPatch(target);
        else if (k >= 8 && (k - 8) * 8 < n) proc.loadPatch((k - 8) * 8);
        lastTouched = -1; lastMessage = {};
        break;
    }
    case PATCH:
        if (k >= 8) { patchBank = k - 8; break; }
        if (patchBank * 8 + k < proc.numPatches()) {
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
        int cur = const_cast<SgProcessor &>(proc).currentPatch(), n = const_cast<SgProcessor &>(proc).numPatches();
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
    swtd::gestureBegin(pr);
    proc.setValue(i, proc.value(i) + delta);
    swtd::gestureEnd(pr);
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
    int n = proc.numPatches();
    if (n <= 0) return;
    proc.loadPatch(((proc.currentPatch() + d) % n + n) % n);
    lastTouched = -1; lastMessage = {};
    display.repaint();
    repaint();
}

/* every performance at once: the factory ones by bank (8 each, as the buttons pick them), each with its kind; the
 * user's own after them; the one playing ticked; SAVE */
void Panel::presetMenu()
{
    juce::PopupMenu m;
    int cur = proc.currentPatch();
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
        swtd::presets::addGrouped(m, proc.userCategories, cur - SG_NPRESETS, [&](juce::PopupMenu &t, int i) {
            int idx = SG_NPRESETS + i;
            t.addItem(idx + 1, juce::String(idx + 1).paddedLeft('0', 3) + "  " + proc.userPresets[(size_t)i].name, true, idx == cur);
        });
    }
    m.addSeparator();
    m.addItem(10000, "SAVE PERFORMANCE...");
    m.addItem(900001, "Open preset folder");
    m.addItem(900002, "Import presets... (.gemein files or a .zip)");
    {
        juce::PopupMenu q;
        int qv = (int)std::lround(proc.value(P_QUALITY));
        q.addItem(10101, "ECO 1X (the least CPU)", true, qv == 0);
        q.addItem(10102, "HIGH 2X", true, qv == 1);
        q.addItem(10103, "ULTRA 4X", true, qv == 2);
        m.addSubMenu("QUALITY", q);
    }
    {   /* VOICE LIMIT: the instrument's (kept with the project), not a sound's */
        juce::PopupMenu vl;
        const int cap = (int)std::lround(proc.apvts.getRawParameterValue("voice_limit")->load());
        vl.addItem(900300 + SG_VOICES, "OFF (all 20 voices)", true, cap >= SG_VOICES);
        for (int k = SG_VOICES - 1; k >= 1; k--) vl.addItem(900300 + k, juce::String(k) + (k == 1 ? " VOICE" : " VOICES"), true, cap == k);
        m.addSubMenu("VOICE LIMIT (less CPU)", vl);
    }
    {   /* VCM: each voice its own small, fixed character, as on an instrument built from voice cards */
        juce::PopupMenu vm;
        const float vcur = proc.apvts.getRawParameterValue("vcm")->load();
        for (int k = 0; k <= 4; k++)
            vm.addItem(900100 + k, k == 0 ? juce::String("OFF") : juce::String(k * 25) + " %", true, std::abs(vcur - (float)(k * 25)) < 12.5f);
        m.addSubMenu("VCM (each voice its own character)", vm);
    }
    proc.slideSet.addTo(m, 900200, true);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&display).withMinimumWidth(280), [this](int r) {
        if (r <= 0) return;
        if (proc.slideSet.handle(r, 900200)) return;
        if (r == 900001) { pfio::open(proc.presetFolder()); return; }
        if (r == 900002) {
            auto *pr = &proc;
            pfio::choose(*this, pr->presetFolder(), ".gemein", "preset", [pr] { pr->loadUserPresets(); });
            return;
        }
        if (r > 900300 && r <= 900300 + SG_VOICES) {
            auto *q = proc.apvts.getParameter("voice_limit");
            swtd::gestureBegin(q);
            q->setValueNotifyingHost(q->convertTo0to1((float)(r - 900300)));
            swtd::gestureEnd(q);
            message("VOICE LIMIT " + q->getCurrentValueAsText().toUpperCase());
            return;
        }
        if (r >= 900100 && r <= 900104) {
            if (auto *vp = proc.apvts.getParameter("vcm")) vp->setValueNotifyingHost(vp->convertTo0to1((float)((r - 900100) * 25)));
            return;
        }
        if (r > 10100) { proc.setValue(P_QUALITY, (float)(r - 10101)); touched(P_QUALITY); return; }
        if (r == 10000) {
            auto *w = new juce::AlertWindow("SAVE", "The performance's name:", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor("name", proc.getProgramName(proc.currentPatch()));
            w->addButton("SAVE", 1, juce::KeyPress(juce::KeyPress::returnKey));
            w->addButton("CANCEL", 0, juce::KeyPress(juce::KeyPress::escapeKey));
            juce::Component::SafePointer<juce::Component> open(this);
            w->enterModalState(true, juce::ModalCallbackFunction::create([this, w, open](int res) {
                if (open == nullptr) return;   /* (the window was closed while the dialog was open) */
                if (res == 1) { int p = proc.savePreset(w->getTextEditorContents("name")); message(p >= 0 ? "SAVED" : "NOT SAVED"); }
            }), true);
            return;
        }
        proc.loadPatch(r - 1);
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
    /* the desktop layout (no keys): each layer's row cut in two, the oscillator side above the filter side (each half
       as on the hardware: the upper layer, the section names, the lower layer); the strip's sections in a column at the
       right; the window, the volume and the name along the top; the bender and the ribbon below */
    const float kx = 1.12f, L = 60.0f;
    segs = {
        { { 0, 0, 1960, 50 }, 0, 0, 1, 0 },                       /* (the top bar's own places) */
        { { 380, 40, 1076, 380 }, 392, L, kx, 68 },               /* LFO 1 .. MIXER */
        { { 1456, 40, 1104, 380 }, 1460, L, kx, 413 },            /* VCF .. DLY */
        { { 0, 410, 226, 150 }, 22, 556, 1, -430 },               /* MANUAL, TEMPO: in the top bar */
        { { 226, 410, 414, 150 }, 228, 1300, 1, -298 },           /* HOLD, KEYBOARD, LAYER */
        { { 640, 410, 186, 150 }, 644, 1720, 1, -298 },           /* VOICE ASSIGN */
        { { 826, 410, 514, 150 }, 828, 1300, 1, -158 },           /* ARPEGGIATOR / SEQUENCER */
        { { 2230, 410, 126, 150 }, 2236, 808, 1, -412 },          /* CHORUS: in the top bar */
        { { 2356, 410, 204, 150 }, 2358, 1720, 1, 168 },          /* DELAY */
        { { 0, 676, 400, 260 }, 16, 1300, 1, -104 },              /* LFO 2, DEST, the bender's amounts */
        { { 0, 560, 400, 116 }, 40, 1324, 1, 264 },               /* OCTAVE, PORTAMENTO */
        { { 0, 936, 400, 104 }, 92, 40, 1, -96 },                 /* the bender */
    };
    sg_art::setHQ(SgProcessor::lastHQ());
    {   /* the light as it was left */
        auto l = sg_art::scene((int)SgProcessor::setting("lightScene", 0));
        l.u = (float)SgProcessor::setting("lampU", l.u); l.v = (float)SgProcessor::setting("lampV", l.v);
        l.warm = (float)SgProcessor::setting("lightWarm", l.warm); l.hard = (float)SgProcessor::setting("lightHard", l.hard);
        l.custom = SgProcessor::setting("lightCustom", 0) > 0.5;
        sg_art::setLight(l);
    }
    build();
    relocate();
    proc.keyboardState.addListener(this);
    tag = swtd::soft(juce::ImageCache::getFromMemory(BinaryData::swtdr34mztag_png, BinaryData::swtdr34mztag_pngSize));
    /* (the "?" and the Ko-fi cup: the editor places them as a pair, centred under the tag - SgEditor::resized) */
    startTimerHz(30);
}
Panel::~Panel() { stopTimer(); proc.keyboardState.removeListener(this); }

const Panel::Seg *Panel::segAt(float x, float y) const
{
    for (auto &s : segs) if (s.src.contains(x, y)) return &s;
    return nullptr;
}
juce::Point<float> Panel::M(float x, float y) const
{
    auto *s = segAt(x, y);
    if (s == nullptr) return { x, y };
    return { s->tx + (x - s->sx) * s->kx, y + s->dy };
}
juce::Rectangle<float> Panel::MR(juce::Rectangle<float> r) const
{
    auto *s = segAt(r.getCentreX(), r.getCentreY());
    if (s == nullptr) return r;
    return { s->tx + (r.getX() - s->sx) * s->kx, r.getY() + s->dy, r.getWidth() * s->kx, r.getHeight() };
}
void Panel::head(const juce::String &t, float x0, float x1, float y, bool white)
{
    auto *s = segAt((x0 + x1) * 0.5f, y);
    if (s != nullptr) { x0 = s->tx + (x0 - s->sx) * s->kx; x1 = s->tx + (x1 - s->sx) * s->kx; y += s->dy; }
    heads.push_back({ t, x0, x1, y, white });
}

Knob *Panel::knob(std::function<int()> t, const char *label, float x, float y, float d, Tone tone)
{
    auto p = M(x, y);
    auto *k = new Knob(*this, std::move(t), label, d, tone);
    owned.emplace_back(k); addAndMakeVisible(k); knobs.push_back(k); controls.push_back(k);
    float s = d + 16.0f;
    k->setBounds((int)std::lround(p.x - s * 0.5f), (int)std::lround(p.y - s * 0.5f), (int)s, (int)s);
    return k;
}
Fader *Panel::fader(std::function<int()> t, const char *label, float x, float y, float len, Tone tone, bool slate, const char *alt)
{
    auto p = M(x, y);
    auto *f = new Fader(*this, std::move(t), label, tone, false, len);
    owned.emplace_back(f); addAndMakeVisible(f); faders.push_back(f); controls.push_back(f);
    f->setBounds((int)p.x - 22, (int)p.y - 16, 44, (int)len + 32);
    if (*label) rawText(p.x, p.y + len + 23.0f, label, 10.0f, 1, slate ? 1 : 0);   /* (below a cap at 0: never under it) */
    if (*alt) rawText(p.x, p.y + len + 37.0f, alt, 8.0f, 1, 2);
    return f;
}
Toggle *Panel::toggle(std::function<int()> t, float x, float y, int n, bool vertical, std::vector<juce::String> names, bool slate)
{
    auto p = M(x, y);
    x = p.x; y = p.y;
    auto *tg = new Toggle(*this, std::move(t), n, vertical);
    owned.emplace_back(tg); addAndMakeVisible(tg); controls.push_back(tg); toggles.push_back(tg);
    if (vertical) tg->setBounds((int)x - 26, (int)y - 36, 52, 72);
    else tg->setBounds((int)x - 36, (int)y - 26, 72, 52);
    for (int i = 0; i < (int)names.size(); i++) {
        float yy = n == 3 ? y - 14.0f + 14.0f * (float)i : y - 9.0f + 18.0f * (float)i;
        if (names[(size_t)i].startsWith("~")) texts.push_back({ { x + 26.0f, yy }, names[(size_t)i], 8.0f, 3, slate ? 1 : 0 });
        else rawText(x + 17.0f, yy, names[(size_t)i], 7.5f, 0, slate ? 1 : 0);
    }
    return tg;
}
Button *Panel::button(bool dark, const char *label, float x, float y, std::function<void()> f, float w, float h)
{
    auto p = M(x, y);
    auto *b = new Button(*this, dark, label);
    owned.emplace_back(b); addAndMakeVisible(b); buttons.push_back(b);
    b->setBounds((int)(p.x - w * 0.5f - 8.0f), (int)(p.y - h * 0.5f - 8.0f), (int)w + 16, (int)h + 16);
    b->onPress = std::move(f);
    return b;
}

/* one layer's row: LFO 1, the DDS MODULATOR, the OSCILLATORS, the MIXER, the VCF, the VCA, the ENVELOPES, the delay's
 * SEND; the upper layer white, the lower one cyan */
void Panel::buildRow(int m)
{
    const float y0 = m ? 233.0f : 58.0f, fy = y0 + 16.0f, fl = 92.0f;
    const Tone tn = m ? sg_art::CYAN : sg_art::WHITE, dk = sg_art::DARK;
    auto L = [this](int p) { return [this, p] { return PP(sel(), p); }; };   /* (one panel: it edits the chosen layer) */
    auto LS = [this](int p, int alt) { return [this, p, alt] { return PP(sel(), shift ? alt : p); }; };
    auto ledAt = [this](std::function<float()> l, float x, float y, float r) {
        auto *c = new Led(std::move(l), r);
        owned.emplace_back(c); addAndMakeVisible(c);
        auto p = M(x, y);
        c->setBounds((int)(p.x - 12), (int)(p.y - 12), 24, 24);
    };
    /* LFO 1 */
    ledAt([this] { return 0.5f + 0.5f * proc.lfo1[sel()].load(); }, 404, y0 + 8, 2.6f);
    fader(L(MP_L1_RATE), "RATE", 428, fy, fl, tn);
    fader(L(MP_L1_DELAY), "DELAY", 466, fy, fl, tn);
    fader(LS(MP_L1_PHASE, MP_L1_PHASE), "LR PHASE", 520, fy, fl, tn, false, "SPREAD");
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
    text(892, y0 - 1, "DETUNE", 8.0f, 1); text(930, y0 - 1, "WAVE", 8.0f, 1);
    fader(LS(MP_DETUNE, MP_DRIFT), "PW", 892, fy, fl, dk, false, "DRIFT");
    fader(L(MP_PWM), "PWM", 930, fy, fl, tn);
    toggle(L(MP_PWM_SRC), 968, y0 + 62, 3, true, { "ENV 1", "LFO 1", "MANUAL" });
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
        texts.push_back({ M(1292, y0 + 101), "~sin", 8.0f, 3, 1 });
        texts.push_back({ M(1292, y0 + 114), "~sqr", 8.0f, 3, 1 });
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
    toggle(L(MP_VCA_SRC), 1870, y0 + 110, 3, true, { "~gr", "~g", "ENV 2" });
    fader(L(MP_VCA_LEVEL), "ENV LEVEL", 1940, fy, fl, dk);
    fader(L(MP_VCA_LFO1), "LFO 1", 1992, fy, fl, tn);
    fader(L(MP_VCA_DDS2), "DDS 2", 2030, fy, fl, tn);
    /* the ENVELOPES (on their slate fields) */
    toggle(L(MP_E1_KTRK), 2072, y0 + 40, 3, true, { "ON", "1/2", "OFF" }, true);
    text(2084, y0 + 74, "KEYTRACK", 8.0f, 1, 1);
    toggle(L(MP_E1_MODE), 2072, y0 + 112, 3, true, { "LOOP", "INV", "NORM" }, true);
    ledAt([this] { return (int)std::lround(proc.value(PP(sel(), MP_E1_MODE))) == EM_LOOP ? proc.env1[sel()].load() : 0.0f; }, 2112, y0 + 99, 2.4f);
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
    slates.push_back(MR({ 1068, y0 - 4, 104, 156 }));
    slates.push_back(MR({ 1176, y0 - 4, 198, 156 }));
    slates.push_back(MR({ 2050, y0 - 4, 220, 156 }));
    slates.push_back(MR({ 2274, y0 - 4, 176, 156 }));
}

void Panel::build()
{
    auto G = [](int p) { return [p] { return p; }; };
    auto ledAt = [this](std::function<float()> l, float x, float y, float r = 2.6f) {
        auto *c = new Led(std::move(l), r);
        owned.emplace_back(c); addAndMakeVisible(c);
        auto p = M(x, y);
        c->setBounds((int)(p.x - 12), (int)(p.y - 12), 24, 24);
    };
    auto toggleParam = [this](int i) { proc.setValue(i, proc.value(i) > 0.5f ? 0.0f : 1.0f); touched(i); };
    auto cycle = [this](int i, int n) { proc.setValue(i, (float)(((int)std::lround(proc.value(i)) + 1) % n)); touched(i); };

    {
        size_t first = owned.size();
        buildRow(0);
        /* BOTH: what is turned on the one layer goes to the other too */
        for (size_t k = first; k < owned.size(); k++)
            if (auto *c = dynamic_cast<Control *>(owned[k].get()))
                if (!c->mirror) c->mirror = [this, c] {
                    if (!editBoth) return -1;
                    int i = c->index(), l = sg_param_layer(i);
                    return l < 0 ? -1 : PP(1 - l, i - PP(l, 0));
                };
    }
    /* the headers between the rows */
    head("LFO 1", 392, 644, 217);
    head("DDS MODULATOR", 652, 1060, 217);
    head("OSCILLATORS", 1068, 1374, 217);
    head("MIXER", 1382, 1452, 217);
    head("VCF", 1460, 1852, 217);
    head("VCA", 1860, 2042, 217);
    head("ENVELOPES", 2050, 2450, 217);
    head("DLY", 2462, 2536, 217);

    /* the top bar: the window, PREV / NEXT, (MANUAL, TEMPO from the strip), MASTER VOLUME, the layers' DETUNE */
    addAndMakeVisible(display);
    display.setBounds(26, 8, 380, 98);
    button(false, "PREV", 448, 40, [this] { stepPreset(-1); }, 40, 24)->leds = 0;
    button(false, "NEXT", 500, 40, [this] { stepPreset(1); }, 40, 24)->leds = 0;
    rawText(448, 66, "PREV", 8.5f); rawText(500, 66, "NEXT", 8.5f);
    rawText(474, 90, "SAVE: CLICK THE WINDOW", 6.0f, 1, 4);
    {
        auto *k = knob(G(P_VOLUME), "MASTER VOLUME", 1018, 46, 40, sg_art::BLACK);
        scales.push_back({ k, "0", "+4dB", false });
        rawText(1018, 94, "MASTER VOLUME", 9.0f);
        auto *d = knob([this] { return shift ? P_PDETUNE : P_LDETUNE; }, "DETUNE", 1166, 46, 40, sg_art::CYAN);
        scales.push_back({ d, "-", "+", false });
        rawText(1166, 88, "DETUNE", 9.5f);
        rawText(1166, 103, "PERF DETUNE", 7.0f, 1, 2);
        played.push_back({ 1018, 46 });
    }
    {   /* the graphics' quality: HQ (every part its own, finest) or SQ (lighter, for slower computers); remembered */
        auto *q = button(false, "GRAPHICS", 1238, 46, [this] {
            bool hq = !sg_art::isHQ();
            sg_art::setHQ(hq);
            SgProcessor::rememberHQ(hq);
            sg_art::releaseRendered();
            background = juce::Image();
            backgroundScale = 0.0f;
            message(hq ? "GRAPHICS: HQ (FINEST)" : "GRAPHICS: SQ (LIGHTER)");
            repaint();
        }, 26, 30);
        q->leds = 2;
        q->led1 = [] { return sg_art::isHQ() ? 1.0f : 0.0f; };
        q->led2 = [] { return sg_art::isHQ() ? 0.0f : 1.0f; };
        rawText(1238, 16, "GRAPHICS", 7.0f);
        rawText(1238, 78, "HQ / SQ", 7.0f);
    }

    /* ------------------------------------------------------------------- the strip --- */
    const float by = 494.0f;
    boxes.push_back({ MR({ 22, 436, 116, 112 }), "" });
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
    head("HOLD", 228, 344, 428);
    for (int m = 0; m < 2; m++) {
        float x = m ? 262.0f : 308.0f;
        auto *b = button(m == 1, m ? "HOLD LOWER" : "HOLD UPPER", x, by, [this, m, toggleParam] { toggleParam(PP(m, MP_HOLD)); });
        b->led1 = [this, m] { return proc.value(PP(m, MP_HOLD)) > 0.5f ? 1.0f : 0.0f; };
        text(x, 456, m ? "LOWER" : "UPPER", 8.5f);
    }
    head("KEYBOARD", 350, 500, 428);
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
    boxes.push_back({ MR({ 506, 418, 132, 134 }), "", true });
    head("LAYER", 512, 632, 428, true);
    for (int m = 0; m < 2; m++) {
        float x = m ? 548.0f : 594.0f;
        auto *b = button(false, m ? "LAYER LOWER" : "LAYER UPPER", x, by, [this, m] { proc.setValue(P_LAYER, (float)m); touched(P_LAYER); seqCache = proc.seqShown(m); });
        b->led1 = [this, m] { return sel() == m ? 1.0f : 0.0f; };
        text(x, 456, m ? "LOWER" : "UPPER", 8.5f, 1, 1);
    }
    slates.push_back(MR({ 506, 418, 132, 134 }));
    head("VOICE ASSIGN", 644, 822, 428);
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
        auto *u = button(false, "UNISON", 756, by, [this, toggleParam] { toggleParam(lp(MP_V_UNI)); });
        u->led1 = [this] { return proc.value(lp(MP_V_UNI)) > 0.5f ? 1.0f : 0.0f; };
        text(756, 456, "UNISON", 8.5f);
        auto *bi = button(false, "BINAURAL", 808, by, [this, toggleParam] { toggleParam(lp(MP_V_BIN)); });
        bi->led1 = [this] { return proc.value(lp(MP_V_BIN)) > 0.5f ? 1.0f : 0.0f; };
        text(808, 456, "BINAURAL", 8.0f, 1, 2);
    }
    head("ARPEGGIATOR / SEQUENCER", 828, 1330, 428);
    {
        auto *on = button(false, "ARP ON", 858, by, [this, toggleParam] { toggleParam(lp(MP_A_ON)); });
        on->led1 = [this] { return proc.value(lp(MP_A_ON)) > 0.5f ? 1.0f : 0.0f; };
        text(858, 456, "ON", 8.5f);
        auto *cd = knob([this] { return lp(MP_A_DIV); }, "CLK DIV", 934, by + 2, 30, sg_art::WHITE);
        cd->rotary = true; cd->sweep = 0.7f;
        static const char *const CD[8] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T" };
        for (int i = 0; i < 8; i++) {
            float a = -0.7f * PI + 1.4f * PI * (float)i / 7.0f, lx = 934.0f + std::sin(a) * 27.0f, ly = by + 2.0f - std::cos(a) * 27.0f;
            ledAt([this, i] { return (int)std::lround(proc.value(lp(MP_A_DIV))) == i ? 1.0f : 0.0f; }, lx, ly, 2.0f);
            float tx = 934.0f + std::sin(a) * 40.0f, ty = by + 2.0f - std::cos(a) * 38.0f;
            text(tx, ty, CD[i], 7.0f, std::sin(a) < -0.2f ? 2 : std::sin(a) > 0.2f ? 0 : 1);
        }
        text(934, 538, "CLK DIV", 8.0f);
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
        auto *rec = button(true, "SEQ REC", 1220, by, [this] {
            if (shift) { shift = false; message("STORE: SAVE THE PERFORMANCE (CLICK THE WINDOW)"); return; }
            int m = sel();
            int now = proc.seqRecStep[m].load();
            proc.seqEdit(m, SgProcessor::SEQ_REC, 0, now >= 0 ? -1 : seqPage * 16);
            message(now >= 0 ? "SEQ REC OFF" : "SEQ REC: PLAY THE STEPS");
        });
        rec->led1 = [this] { return proc.seqRecStep[sel()].load() >= 0 ? ((blinkPhase / 5) % 2 ? 1.0f : 0.2f) : 0.0f; };
        texts.push_back({ M(1220, 456), "SEQ REC", 8.5f, 1, 4 });
        text(1220, 534, "STORE", 7.5f, 1, 2);
        auto *tr = button(false, "TRACK", 1256, by, [this] { seqTrack = (seqTrack + 1) % 5; static const char *const T[5] = { "STEP", "SLIDE", "ACCENT", "REST", "LENGTH" }; message(juce::String("TRACK: ") + T[seqTrack]); });
        tr->leds = 0;
        static const char *const TR[5] = { "STEP", "SLIDE", "ACCENT", "REST", "LENGTH" };
        for (int i = 0; i < 5; i++) {
            ledAt([this, i] { return seqTrack == i ? 1.0f : 0.0f; }, 1280, 469.0f + 12.0f * (float)i, 2.1f);
            text(1286, 469.0f + 12.0f * (float)i, TR[i], 7.0f, 0);
        }
        text(1256, 456, "TRACK", 8.5f);
    }
    buildMod();
    head("CHORUS", 2236, 2352, 428);
    for (int c = 0; c < 2; c++) {
        float x = c ? 2318.0f : 2270.0f;
        auto *b = button(false, c ? "CHORUS II" : "CHORUS I", x, by, [this, c, toggleParam] { toggleParam(lp(c ? MP_CH2 : MP_CH1)); });
        b->led1 = [this, c] { return proc.value(lp(c ? MP_CH2 : MP_CH1)) > 0.5f ? 1.0f : 0.0f; };
        text(x, 456, c ? "II" : "I", 9.0f);
    }
    head("DELAY", 2358, 2540, 428);
    {
        auto *t = knob([this] { return lp(MP_DL_TIME); }, "TIME", 2404, by, 36, sg_art::WHITE);
        scales.push_back({ t, "1ms", "1s", false });
        ledAt([this] { return proc.dly[sel()].load(); }, 2432, 468);
        text(2404, 538, "TIME", 9.0f);
        auto *f = knob([this] { return lp(MP_DL_FB); }, "FEEDBACK", 2494, by, 36, sg_art::WHITE);
        scales.push_back({ f, "0", "10", false });
        text(2494, 538, "FEEDBACK", 9.0f);
    }

    /* ------------------------------------------------------------------ the ribbon --- */
    {
        auto *rb = new Ribbon(*this);
        owned.emplace_back(rb); addAndMakeVisible(rb);
        rb->setBounds(300, 828, 974, 80);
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
        auto pp = M(196, 622);
        pt->setBounds((int)pp.x, (int)pp.y - 22, 120, 44);
        text(254, 652, "PORTAMENTO", 8.5f);
        toggle([] { return P_SEL_PORTA; }, 340, 626, 3, true, {});
        text(353, 613, "UPPER", 7.5f, 0); text(353, 626, "LOWER", 7.5f, 0); text(353, 639, "BOTH", 7.5f, 0);
    }
    head("LFO 2", 20, 258, 684);
    head("DEST", 266, 384, 684);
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
        auto *dt = toggle(DS(MP_DEST), 274, 734, 3, true, { "DDS 2", "1+2", "DDS 1" });
        dt->mirror = DSm(MP_DEST);
        toggle([] { return P_SEL_DEST; }, 338, 734, 3, true, {});
        text(351, 721, "UPPER", 7.5f, 0); text(351, 734, "LOWER", 7.5f, 0); text(351, 747, "BOTH", 7.5f, 0);
        boxes.push_back({ MR({ 16, 788, 366, 134 }), "" });
        auto *tg = toggle(DS(MP_L2_TRIG), 32, 856, 3, true, { "LFO2 ON", "AT+TRIG", "TRIG" });
        tg->mirror = DSm(MP_L2_TRIG);
        text(32, 888, "AT>BEND", 6.5f, 1, 2);
        const float fy = 813.0f, fl = 66.0f;
        auto mk = [&](int p, const char *lab, float x, Tone t) { auto *f = fader(DS(p), lab, x, fy, fl, t); f->mirror = DSm(p); };
        mk(MP_L2_RMOD, "LFO2 RATE", 112, sg_art::DARK);
        mk(MP_L2_DDS, "DDS", 156, sg_art::WHITE);
        mk(MP_L2_VCF, "VCF", 194, sg_art::WHITE);
        mk(MP_L2_VCA, "VCA", 232, sg_art::WHITE);
        mk(MP_BEND_DDS, "DDS", 292, sg_art::WHITE);
        mk(MP_BEND_VCF, "VCF", 330, sg_art::WHITE);
        text(194, 797, "LFO 2", 7.5f, 1, 4); text(311, 797, "BENDER", 7.5f, 1, 4);
        auto *bd = new Bender(*this);
        owned.emplace_back(bd); addAndMakeVisible(bd);
        auto bp = M(110, 940);
        bd->setBounds((int)bp.x, (int)bp.y, 160, 72);
        text(92, 1004, juce::String::fromUTF8("\xe2\x96\xb3"), 9.0f);
        text(292, 976, juce::String::fromUTF8("\xe2\x97\x81 \xe2\x96\xb7"), 9.0f);
    }

    buildLight();
    buildChimera();

    /* the sections a click on their name shows large */
    auto zoom = [this](juce::Rectangle<float> area, const char *t, float x, float y) {
        auto p = M(x, y);
        zooms.push_back({ MR(area), t, p.x, p.y });
    };
    zoom({ 388, 52, 258, 344 }, "LFO 1", 518, 217);
    zoom({ 648, 52, 416, 344 }, "DDS MODULATOR", 856, 217);
    zoom({ 1064, 52, 314, 344 }, "OSCILLATORS", 1221, 217);
    zoom({ 1460, 52, 394, 344 }, "VCF", 1656, 217);
    zoom({ 1856, 52, 188, 344 }, "VCA", 1951, 217);
    /* (the rest placed where the panel shows them: their names' centres, the areas round what they hold) */
    auto at = [this](juce::Rectangle<float> area, const char *t, float x, float y) { zooms.push_back({ area, t, x, y }); };
    at({ 716, 465, 452, 344 }, "ENVELOPES", 945, 630);
    at({ 1162, 120, 100, 344 }, "MIXER", 1208, 285);
    at({ 1176, 465, 92, 344 }, "DLY", 1224, 630);
    at({ 796, 4, 140, 104 }, "CHORUS", 866, 16);
    at({ 1294, 118, 120, 138 }, "HOLD", 1358, 130);
    at({ 1416, 118, 160, 138 }, "KEYBOARD", 1497, 130);
    at({ 1577, 118, 134, 138 }, "LAYER", 1644, 130);
    at({ 1714, 118, 236, 138 }, "VOICE ASSIGN", 1809, 130);
    at({ 1298, 258, 508, 140 }, "ARPEGGIATOR / SEQUENCER", 1559, 270);
    at({ 1292, 402, 656, 168 }, "MOD ASSIGN", 1620, 410);
    at({ 1296, 576, 376, 250 }, "LFO 2", 1423, 580);
    at({ 1296, 830, 380, 108 }, "PORTAMENTO", 1538, 916);
    at({ 1680, 580, 268, 150 }, "DELAY", 1811, 596);
    at({ 1680, 730, 268, 206 }, "LIGHT", 1821, 744);
    /* CHIMERA: the strip is wide, so each of its parts on its own */
    at({ 12, 942, 512, 134 }, "CHIMERA", 200, 984);
    at({ 526, 944, 304, 130 }, "TWINS", 678, 960);
    at({ 842, 944, 196, 130 }, "SCAN", 940, 960);
    at({ 1050, 944, 216, 130 }, "FILTER", 1158, 960);
    at({ 1278, 944, 188, 130 }, "DIRT", 1372, 960);
    at({ 1478, 944, 332, 130 }, "SPACE", 1644, 960);
    at({ 1822, 944, 128, 130 }, "PLAY", 1886, 960);
    /* the knobs played most: the coat polished round them (the cutoffs, the resonances, the mixes) */
    for (auto *f : faders)
        if (f->label == "LPF" || f->label == "RES") played.push_back(f->getBounds().toFloat().getCentre().translated(0, 6));
    for (auto *k : knobs)
        if (k->label == "MIX" || k->label == "TUNE" || k->label == "TIME") played.push_back(k->getBounds().toFloat().getCentre());
}

/* MOD AMOUNT, MOD ASSIGN, the sixteen select buttons in two rows (1-8: the sources, A-H: the destinations), PERF,
 * PATCH, SHIFT, WAVE */
void Panel::buildMod()
{
    heads.push_back({ "MOD ASSIGN", 1298, 1942, 410, false });
    encoder = new Encoder(*this, 34);
    owned.emplace_back(encoder); addAndMakeVisible(encoder);
    encoder->setBounds(1342 - 25, 490 - 25, 50, 50);
    rawText(1342, 444, "MOD AMOUNT", 7.5f, 1, 2);
    rawText(1342, 540, "FINE ADJ", 7.0f, 1, 2);
    auto *ma = button(false, "MOD ASSIGN", 1414, 490, [this] {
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
    rawText(1414, 448, "MOD ASSIGN", 7.5f);
    rawText(1414, 536, "CLEAR", 7.0f, 1, 2);
    static const char *const SRC[8] = { "DDS 2", "LFO 2", "ENV 1", "VEL", "AT", "EXPR", "RIBN", "NOTE" };
    static const char *const DST[8] = { "LFO 1", "X MOD", "WAVE", "MIX", "HPF", "RES", "ENV1-D", "DLY T" };
    for (int k = 0; k < 16; k++) {
        const bool lo = k >= 8;
        float x = 1474.0f + 40.0f * (float)(k & 7), y = lo ? 526.0f : 458.0f;
        auto *b = button(lo, (juce::String("SEL ") + juce::String(k)).toRawUTF8(), x, y, [this, k] { grid(k); }, 26, 30);
        b->led1 = [this, k] { return gridLed(k); };
        if (!lo) {
            rawText(x, 424, SRC[k], 6.5f, 1, 4);
            rawText(x, 436, juce::String(k + 1), 8.0f);
            rawText(x, 484, "W" + juce::String(k + 1), 6.0f, 1, 4);
        } else {
            rawText(x, 500, juce::String::charToString((juce::juce_wchar)('A' + k - 8)), 8.0f);
            rawText(x, 552, DST[k - 8], 6.5f, 1, 4);
            rawText(x, 564, "W" + juce::String(k + 1), 6.0f, 1, 4);
        }
    }
    auto *pf = button(false, "PERF", 1826, 458, [this] { mode = PERF; repaint(); });
    pf->leds = 2;
    pf->led1 = [this] { return mode == PERF ? 1.0f : 0.0f; };
    pf->led2 = [] { return 0.0f; };
    auto *pa = button(false, "PATCH", 1890, 458, [this] { mode = PATCH; patchPick = -1; repaint(); });
    pa->leds = 2;
    pa->led1 = [this] { return mode == PATCH ? 1.0f : 0.0f; };
    pa->led2 = [] { return 0.0f; };
    rawText(1826, 428, "PERF", 8.0f); rawText(1890, 428, "PATCH", 8.0f);
    rawText(1826, 488, "A / B", 6.5f); rawText(1890, 488, "A / B", 6.5f);
    auto *sh = button(true, "SHIFT", 1826, 526, [this] { shift = !shift; for (auto *c : controls) c->repaint(); repaint(); });
    sh->led1 = [this] { return shift ? ((blinkPhase / 8) % 2 == 0 ? 1.0f : 0.35f) : 0.0f; };
    rawText(1826, 558, "SHIFT", 7.5f, 1, 2);
    auto *wv = button(false, "WAVE", 1890, 526, [this] { if (mode == WAVE) waveCh ^= 1; else { mode = WAVE; waveCh = 0; } repaint(); });
    wv->leds = 2;
    wv->led1 = [this] { return mode == WAVE && waveCh == 0 ? 1.0f : 0.0f; };
    wv->led2 = [this] { return mode == WAVE && waveCh == 1 ? 1.0f : 0.0f; };
    rawText(1890, 558, "WAVE A / B", 7.5f);
}


/* ---------------------------------------------------------------------------- the twin console --- */
juce::Point<float> Panel::RL(juce::Point<float> p) const
{
    for (auto &m : moves) if (m.from.contains(p)) return p.translated(m.dx, m.dy);
    return p;
}
juce::Rectangle<float> Panel::RLR(juce::Rectangle<float> r) const
{
    auto c = r.getCentre(), n = RL(c);
    return r.translated(n.x - c.x, n.y - c.y);
}
void Panel::relocate()
{
    /* a grid of framed sections, row by row, each row filling the width (as PIPAPO, PROBLEM 6, HD-0815):
       1  LFO 1 | DDS MODULATOR | OSCILLATORS | MIXER | VCF
       2  EDIT | VCA | ENVELOPES | DLY | DELAY | LIGHT
       3  HOLD | KEYBOARD | VOICE ASSIGN | ARPEGGIATOR / SEQUENCER | MOD ASSIGN
       4  LFO 2 / DEST | PERFORMANCE (portamento, bender, ribbon) | CHIMERA */
    struct T { const char *title; juce::Rectangle<float> from, content; float w = 0; };
    using R = juce::Rectangle<float>;
    std::vector<std::vector<T>> rows = {
        { { "LFO 1", R(30, 112, 316, 160), R(52, 118, 294, 150) },
          { "DDS MODULATOR", R(346, 112, 468, 160), R(350, 118, 465, 150) },
          { "OSCILLATORS", R(814, 112, 348, 160), R(806, 118, 356, 150) },
          { "MIXER", R(1162, 112, 123, 160), R(1165, 118, 97, 150) },
          { "VCF", R(14, 463, 488, 163), R(40, 466, 460, 156) } },
        { { "EDIT", R(), R(0, 0, 250, 160) },
          { "VCA", R(502, 463, 212, 163), R(505, 466, 207, 156) },
          { "ENVELOPES", R(714, 463, 458, 163), R(714, 466, 456, 156) },
          { "DLY", R(1172, 463, 113, 163), R(1175, 466, 93, 156) },
          { "DELAY", R(1692, 568, 263, 164), R(1700, 604, 248, 124) },
          { "LIGHT", R(1692, 732, 263, 210), R(1700, 752, 248, 184) } },
        { { "HOLD", R(1285, 112, 134, 144), R(1292, 134, 126, 122) },
          { "KEYBOARD", R(1419, 112, 157, 144), R(1420, 134, 155, 122) },
          { "VOICE ASSIGN", R(1712, 112, 243, 144), R(1715, 134, 233, 122) },
          { "ARPEGGIATOR / SEQUENCER", R(1285, 256, 670, 144), R(1296, 268, 510, 130) },
          { "MOD ASSIGN", R(1285, 400, 670, 168), R(1292, 416, 656, 152) } },
        { { "LFO 2  /  DEST", R(1280, 568, 412, 262), R(1288, 590, 384, 240) },
          { "PERFORMANCE", R(), R(0, 0, 420, 240) },
          { "", R(), R(0, 0, 1090, 240) } } };
    const float rowY[4] = { 118, 316, 538, 716 }, rowH[4] = { 192, 216, 172, 270 }, X0 = 12, WR = 1936, G = 6;
    moves.clear(); tiles.clear();
    juce::Rectangle<float> perf, chim, edit;
    for (int r = 0; r < 4; r++) {
        float sum = 0; for (auto &t : rows[(size_t)r]) sum += t.content.getWidth() + 24.0f;
        float extra = (WR - sum - G * (float)(rows[(size_t)r].size() - 1)) / (float)rows[(size_t)r].size(), x = X0;
        for (auto &t : rows[(size_t)r]) {
            float w = t.content.getWidth() + 24.0f + extra;
            R tile(x, rowY[r], w, rowH[r]);
            x += w + G;
            juce::String ti(t.title);
            if (ti == "PERFORMANCE") perf = tile;
            if (ti.isEmpty()) { chim = tile; continue; }
            if (ti == "EDIT") edit = tile;
            tiles.push_back({ tile, ti });
            if (t.from.isEmpty()) continue;
            float nx = tile.getX() + (w - t.content.getWidth()) * 0.5f, ny = tile.getY() + 26.0f;
            moves.push_back({ t.from, nx - t.content.getX(), ny - t.content.getY() });
        }
    }
    auto mv = [&](R from, float cx0, float cy0, float nx, float ny) { moves.push_back({ from, nx - cx0, ny - cy0 }); };
    mv({ 1576, 112, 136, 144 }, 1578, 116, -4000, 0);                                   /* (LAYER: EDIT does it now) */
    mv({ 1280, 830, 412, 112 }, 1290, 840, perf.getX() + 14, perf.getY() + 28);          /* OCTAVE, PORTAMENTO */
    mv({ 20, 812, 260, 130 }, 60, 830, perf.getX() + 18, perf.getY() + 150);             /* the bender */
    /* CHIMERA: its name and WAKE at the left, its parts in two rows */
    chimTile = chim;
    mv({ 0, 942, 400, 138 }, 200, 984, chim.getX() + 92, chim.getY() + 34);
    mv({ 400, 942, 126, 138 }, 466, 1004, chim.getX() + 92, chim.getY() + 168);
    mv({ 526, 942, 744, 138 }, 530, 946, chim.getX() + 190, chim.getY() + 8);
    mv({ 1270, 942, 690, 138 }, 1278, 946, chim.getX() + 194, chim.getY() + 122);
    auto gone = [](juce::Point<float> p) { return p.x < -1000.0f; };
    for (auto &o : owned) {
        auto b = o->getBounds().toFloat();
        auto n = RL(b.getCentre());
        o->setBounds(b.translated(n.x - b.getCentreX(), n.y - b.getCentreY()).toNearestInt());
        if (gone(n)) o->setVisible(false);
        if (auto *rb = dynamic_cast<Ribbon *>(o.get()))
            rb->setBounds((int)perf.getX() + 186, (int)perf.getY() + 150, (int)perf.getWidth() - 198, 72);
    }
    std::vector<Text> nt;
    for (auto &t : texts) { t.at = RL(t.at); if (!gone(t.at)) nt.push_back(t); }
    texts = nt;
    std::vector<R> ns;
    for (auto &s : slates) { if (s.getY() > 936.0f && s.getWidth() > 1500.0f) continue; s = RLR(s); if (!gone(s.getCentre())) ns.push_back(s); }
    ns.push_back(chim);
    slates = ns;
    for (auto &b : boxes) b.r = RLR(b.r);
    for (auto &p : played) p = RL(p);
    /* the names: each framed section's at its top; CHIMERA's parts keep theirs */
    std::vector<Head> nh;
    for (auto &hd : heads)
        if (hd.y < 108.0f) nh.push_back(hd);
        else if (hd.y > 940.0f) { float cx = (hd.x0 + hd.x1) * 0.5f; auto n = RL({ cx, hd.y }); nh.push_back({ hd.title, hd.x0 + n.x - cx, hd.x1 + n.x - cx, n.y, hd.white }); }
    std::vector<Zoom> nz;
    for (auto &z : zooms)
        if (z.y > 940.0f && z.title != "CHIMERA") nz.push_back({ RLR(z.area), z.title, RL({ z.x, z.y }).x, RL({ z.x, z.y }).y });
    for (auto &t : tiles) {
        nh.push_back({ t.title, t.r.getX() + 10.0f, t.r.getRight() - 10.0f, t.r.getY() + 12.0f, false });
        nz.push_back({ t.r, t.title, t.r.getCentreX(), t.r.getY() + 18.0f });
    }
    nz.push_back({ chim, "CHIMERA", chim.getX() + 92.0f, chim.getY() + 34.0f });
    heads = nh;
    zooms = nz;
    editTile = edit;
    buildEdit();
}

/* the edit block: which layer the one panel edits - UPPER, LOWER, or BOTH at once; the panel's caps take its colour */
void Panel::buildEdit()
{
    auto e = editTile;
    float step = (e.getWidth() - 24.0f) / 3.0f;
    auto mk = [&](int k, const char *name, std::function<void()> fn, std::function<float()> led) {
        float cx = e.getX() + 12.0f + step * ((float)k + 0.5f);
        auto *b = button(true, name, 0, 0, std::move(fn), 34, 44);
        b->setBounds((int)(cx - 30.0f), (int)(e.getY() + 50.0f), 60, 66);
        b->led1 = std::move(led);
        rawText(cx, e.getY() + 136.0f, name, 13.0f, 1, 0);
    };
    mk(0, "UPPER", [this] { editBoth = false; proc.setValue(P_LAYER, 0); touched(P_LAYER); retone(); },
       [this] { return !editBoth && sel() == 0 ? 1.0f : 0.0f; });
    mk(1, "LOWER", [this] { editBoth = false; proc.setValue(P_LAYER, 1); touched(P_LAYER); retone(); },
       [this] { return !editBoth && sel() == 1 ? 1.0f : 0.0f; });
    mk(2, "BOTH", [this] { editBoth = true; message("EDITING BOTH LAYERS"); retone(); }, [this] { return editBoth ? 1.0f : 0.0f; });
    rawText(e.getCentreX(), e.getY() + 172.0f, "the knobs edit this layer - their colour shows which", 8.0f, 1, 0);
    retone();
}

void Panel::retone()
{
    shownLayer = sel();
    const Tone t = editBoth ? sg_art::WHITE : (shownLayer ? sg_art::CYAN : sg_art::WHITE);
    for (auto &o : owned) {
        auto *c = dynamic_cast<Control *>(o.get());
        if (!c || !c->mirror || sg_param_layer(c->index()) < 0) continue;
        if (auto *k = dynamic_cast<Knob *>(c)) { if (k->tone != sg_art::DARK) k->tone = t; }
        else if (auto *f = dynamic_cast<Fader *>(c)) { if (f->tone != sg_art::DARK) f->tone = t; }
        c->repaint();
    }
    repaint();
}

/* ------------------------------------------------------------------------------- CHIMERA --- */
/* the strip along the bottom (the plugin's own): CHIMERA wakes the monster - the twins talking to each other, the
 * waves scanned, the filter's other modes and the folder, DIRT and CRUSH, a reverb, the delay crossing over; and,
 * always, the ribbon's HOLD and MPE */
void Panel::buildChimera()
{
    auto G = [](int p) { return [p] { return p; }; };
    slates.push_back({ 12, 942, 1936, 132 });
    rawText(200, 984, "CHIMERA", 26.0f, 1, 1);
    rawText(200, 1018, "the twins awake  -  the monster mode", 8.5f, 1, 1);
    rawText(200, 1036, "(off: the synth as it was built)", 7.5f, 1, 1);
    auto *b = button(true, "CHIMERA", 466, 1004, [this] {
        int i = P_CHIMERA;
        proc.setValue(i, proc.value(i) > 0.5f ? 0.0f : 1.0f); touched(i); repaint();
    }, 34, 44);
    b->led1 = [this] { return proc.value(P_CHIMERA) > 0.5f ? 1.0f : 0.0f; };
    rawText(466, 960, "WAKE", 8.0f, 1, 1);
    rawText(466, 1050, "ON / OFF", 9.0f, 1, 1);
    auto kn = [&](int p, const char *label, float x, float d = 32.0f) {
        auto *k = knob(G(p), label, x, 1004, d, sg_art::CYAN);
        rawText(x, 1050, label, 9.5f, 1, 1);
        return k;
    };
    heads.push_back({ "TWINS", 530, 826, 960, true });
    kn(P_XFM, "U>L FM", 576); kn(P_XRING, "RING", 678); kn(P_MORPH, "MORPH", 780);
    heads.push_back({ "SCAN", 846, 1034, 960, true });
    kn(P_SCAN, "SCAN", 892); kn(P_SCANMOD, "SCAN LFO", 988);
    heads.push_back({ "FILTER", 1054, 1262, 960, true });
    {
        auto *m = kn(P_FMODE, "MODE", 1106, 28.0f);
        m->rotary = true; m->sweep = 0.5f;
        rotaryMarks.push_back({ m, { "LP4", "LP2", "BP", "HP" } });
    }
    kn(P_FOLD, "FOLD", 1214);
    heads.push_back({ "DIRT", 1282, 1462, 960, true });
    kn(P_DIRT, "DIRT", 1326); kn(P_CRUSH, "CRUSH", 1418);
    heads.push_back({ "SPACE", 1482, 1806, 960, true });
    {
        auto *r = kn(P_REV, "REVERB", 1532, 28.0f);
        r->rotary = true; r->sweep = 0.5f;
        rotaryMarks.push_back({ r, { "OFF", "PLT", "HALL", "SHIM" } });
    }
    kn(P_REVSIZE, "SIZE", 1624); kn(P_REVMIX, "MIX", 1702);
    toggle(G(P_PINGPONG), 1766, 1002, 2, true, { "ON", "OFF" }, true);
    rawText(1772, 1050, "PING-PONG", 8.5f, 1, 1);
    heads.push_back({ "PLAY", 1826, 1946, 960, true });
    toggle(G(P_RIBHOLD), 1846, 1002, 2, true, { "ON", "OFF" }, true);
    rawText(1852, 1050, "RIB HOLD", 8.5f, 1, 1);
    toggle(G(P_MPE), 1906, 1002, 2, true, { "ON", "OFF" }, true);
    rawText(1912, 1050, "MPE", 9.0f, 1, 1);
}

/* ---------------------------------------------------------------------------------- the light --- */
/* the LIGHT section (the plugin's own, below DELAY): the lamp's field, SCENE, COLOUR, SHADOW */
void Panel::buildLight()
{
    heads.push_back({ "LIGHT", 1700, 1942, 744, false });
    lampPad = new LampPad(*this);
    owned.emplace_back(lampPad); addAndMakeVisible(lampPad);
    lampPad->setBounds(1704, 758, 108, 108);
    rawText(1758, 880, "LAMP", 7.5f);
    auto *sb = button(false, "SCENE", 1878, 794, [this] {
        auto l = sg_art::scene((sg_art::light().scene + 1) % sg_art::NSCENES);
        applyLight(l, true);
        message(juce::String("LIGHT: ") + sg_art::sceneName(l.scene));
    }, 30, 30);
    sb->leds = 0;
    rawText(1878, 766, "SCENE", 7.5f);
    for (int i = 0; i < 2; i++) {
        auto *k = new LightKnob(*this, i);
        owned.emplace_back(k); addAndMakeVisible(k);
        k->setBounds(i ? 1890 : 1826, 846, 40, 40);
        rawText(i ? 1910.0f : 1846.0f, 898, i ? "SOFT / HARD" : "WARM / COOL", 6.5f);
    }
}

void Panel::applyLight(const sg_art::Light &l, bool render)
{
    sg_art::setLight(l);
    if (render) {
        sg_art::releaseRendered();
        background = juce::Image();
        backgroundScale = 0.0f;
    }
    SgProcessor::remember({ { "lightScene", (double)l.scene }, { "lampU", (double)l.u }, { "lampV", (double)l.v }, { "lightWarm", (double)l.warm },
                            { "lightHard", (double)l.hard }, { "lightCustom", l.custom ? 1.0 : 0.0 } });
    repaint();
}

void LampPad::paint(juce::Graphics &g)
{
    auto r = getLocalBounds().toFloat().reduced(3.0f);
    const auto &L = panel.lampDragging ? sg_art::light() : sg_art::light();
    float u = panel.lampDragging ? panel.lampPreview.x : L.u, v = panel.lampDragging ? panel.lampPreview.y : L.v;
    /* a dark recessed field */
    g.setColour(Colour(0x40ffffff)); g.drawRoundedRectangle(r.translated(0.6f, 0.9f), 6.0f, 1.0f);
    juce::ColourGradient bg(Colour(0xff15171b), r.getX(), r.getY(), Colour(0xff23262c), r.getX(), r.getBottom(), false);
    g.setGradientFill(bg); g.fillRoundedRectangle(r, 6.0f);
    g.setColour(Colour(0xff000000)); g.drawRoundedRectangle(r, 6.0f, 1.0f);
    const auto c = r.getCentre().translated(0, 4.0f);
    const float R = r.getWidth() * 0.40f;
    /* the reach of the lamp (high in the middle, low at the rim), the panel seen from above */
    g.setColour(Colour(0x30dbe9f2)); g.drawEllipse(c.x - R, c.y - R, 2 * R, 2 * R, 0.8f);
    g.setColour(Colour(0x18dbe9f2)); g.drawEllipse(c.x - R * 0.5f, c.y - R * 0.5f, R, R, 0.6f);
    auto mini = juce::Rectangle<float>(R * 1.3f, R * 1.3f * 940.0f / 1960.0f).withCentre(c);
    g.setColour(Colour(0xffd9d7d1)); g.fillRoundedRectangle(mini, 1.5f);
    /* its shadow side: a hint of where the shadows fall */
    float m = juce::jmin(1.0f, std::hypot(u, v));
    auto shOff = juce::Point<float>(-u, -v) * (2.0f + 5.0f * m);
    g.setColour(Colour(0x60000000)); g.fillRoundedRectangle(mini.translated(shOff.x, shOff.y).expanded(0.5f), 1.5f);
    g.setColour(Colour(0xffe9e7e1)); g.fillRoundedRectangle(mini, 1.5f);
    /* the lamp: a glowing dot, its colour */
    auto lp = c + juce::Point<float>(u, v) * R;
    Colour lc = L.warm >= 0 ? Colour(0xffffffff).interpolatedWith(Colour(0xffffb060), L.warm) : Colour(0xffffffff).interpolatedWith(Colour(0xff8cc4ff), -L.warm);
    juce::ColourGradient glow(lc.withAlpha(0.55f), lp.x, lp.y, lc.withAlpha(0.0f), lp.x + 12.0f + 6.0f * (1.0f - L.hard), lp.y, true);
    g.setGradientFill(glow); g.fillEllipse(lp.x - 18, lp.y - 18, 36, 36);
    g.setColour(lc); g.fillEllipse(lp.x - 3.2f, lp.y - 3.2f, 6.4f, 6.4f);
    g.setColour(Colour(0x50dbe9f2)); g.drawLine(lp.x, lp.y, c.x, c.y, 0.7f);
    /* the scene's name */
    g.setFont(Fonts::get().display(10.5f));
    g.setColour(Colour(0xffdbe9f2).withAlpha(0.85f));
    g.drawText(juce::String(sg_art::sceneName(L.scene)) + (L.custom ? " *" : ""), r.withHeight(16.0f).translated(0, 2.0f), juce::Justification::centred, false);
}
void LampPad::moveTo(juce::Point<float> p)
{
    auto r = getLocalBounds().toFloat().reduced(3.0f);
    auto c = r.getCentre().translated(0, 4.0f);
    const float R = r.getWidth() * 0.40f;
    auto q = (p - c) / R;
    float m = std::hypot(q.x, q.y);
    if (m > 1.0f) q = q / m;
    panel.lampPreview = q;
    panel.lampDragging = true;
    panel.repaint();
}
void LampPad::mouseDown(const juce::MouseEvent &e) { moveTo(e.position); }
void LampPad::mouseDrag(const juce::MouseEvent &e) { moveTo(e.position); }
void LampPad::mouseUp(const juce::MouseEvent &)
{
    if (!panel.lampDragging) return;
    panel.lampDragging = false;
    auto l = sg_art::light();
    l.u = panel.lampPreview.x; l.v = panel.lampPreview.y; l.custom = true;
    panel.applyLight(l, true);
}
void LampPad::mouseDoubleClick(const juce::MouseEvent &)
{
    panel.lampDragging = false;
    panel.applyLight(sg_art::scene(sg_art::light().scene), true);
}

float LightKnob::get() const { const auto &L = sg_art::light(); return which ? L.hard : 0.5f - 0.5f * L.warm; }
void LightKnob::set(float v, bool done)
{
    v = juce::jlimit(0.0f, 1.0f, v);
    auto l = sg_art::light();
    if (which) l.hard = v; else l.warm = 1.0f - 2.0f * v;
    l.custom = true;
    if (which == 0 || done) panel.applyLight(l, which == 1 && done);     /* (the colour at once; the shadow when let go) */
    else { sg_art::setLight(l); }
    repaint();
    if (panel.lampPad) panel.lampPad->repaint();
}
void LightKnob::paint(juce::Graphics &g)
{
    auto c = getLocalBounds().toFloat().getCentre();
    const float d = 24.0f / 0.84f;
    auto r = juce::Rectangle<float>(d, d).withCentre(c);
    sg_art::knobBody(g, r, which ? 4242 : 2424, which ? sg_art::DARK : sg_art::WHITE);
    sg_art::knobPointer(g, r, get(), 0.75f, which ? sg_art::DARK : sg_art::WHITE);
}
void LightKnob::mouseDown(const juce::MouseEvent &) { startV = get(); }
void LightKnob::mouseDrag(const juce::MouseEvent &e) { set(startV - (float)e.getDistanceFromDragStartY() / 160.0f, false); }
void LightKnob::mouseUp(const juce::MouseEvent &) { set(get(), true); }
void LightKnob::mouseDoubleClick(const juce::MouseEvent &)
{
    auto s = sg_art::scene(sg_art::light().scene);
    set(which ? s.hard : 0.5f - 0.5f * s.warm, true);
}

/* over everything: the light's colour (a pool round the lamp), the room's dark, the corners, and in a dim room the
 * LEDs' and the window's glow on the coat */
void Panel::paintOverChildren(juce::Graphics &g)
{
    {   /* CHIMERA: asleep, its sections dimmed; awake, a cyan glow round its button and along the strip */
        const bool awake = proc.value(P_CHIMERA) > 0.5f;
        if (!awake) {
            g.setColour(Colour(0xff0c0d10).withAlpha(0.42f));
            g.fillRoundedRectangle(chimTile.withTrimmedLeft(180.0f).reduced(2.0f), 6.0f);
        } else {
            const float bx = chimTile.getX() + 92.0f, by = chimTile.getY() + 168.0f;
            juce::ColourGradient gl(Colour(0xff2ef0ff).withAlpha(0.38f), bx, by, Colour(0x002ef0ff), bx + 70.0f, by, true);
            g.setGradientFill(gl); g.fillEllipse(bx - 70.0f, by - 70.0f, 140.0f, 140.0f);
            g.setColour(Colour(0xff2ef0ff).withAlpha(0.55f));
            g.drawRoundedRectangle(chimTile.reduced(0.5f), 5.0f, 1.2f);
        }
    }
    const auto &L = sg_art::light();
    const float u = lampDragging ? lampPreview.x : L.u, v = lampDragging ? lampPreview.y : L.v;
    const auto r = juce::Rectangle<float>(0, 0, (float)W, (float)H);
    const float m = juce::jmin(1.0f, std::hypot(u, v));
    const juce::Point<float> pool(r.getCentreX() + u * (float)W * 0.42f, r.getCentreY() + v * (float)H * 0.55f);
    if (std::abs(L.warm) > 0.01f) {
        Colour tc = L.warm > 0 ? Colour(0xffff9440) : Colour(0xff4f98ff);
        float a = std::abs(L.warm);
        juce::ColourGradient cg(tc.withAlpha(0.19f * a), pool.x, pool.y, tc.withAlpha(0.06f * a), pool.x + (float)W * 0.9f, pool.y, true);
        g.setGradientFill(cg); g.fillRect(r);
    }
    if (L.room < 0.999f) {
        float d = 1.0f - L.room;
        juce::ColourGradient dg(Colour(0xff0a0806).withAlpha(juce::jmin(0.5f, d * 0.45f)), pool.x, pool.y, Colour(0xff0a0806).withAlpha(juce::jmin(0.9f, d * 1.18f)),
                                pool.x + (float)W * (0.55f + 0.3f * (1.0f - m)), pool.y, true);
        g.setGradientFill(dg); g.fillRect(r);
    }
    if (L.vignette > 0.001f) {
        juce::ColourGradient vg(Colour(0x00000000), r.getCentreX(), r.getCentreY(), Colour(0xff000000).withAlpha(L.vignette * 0.55f),
                                r.getCentreX() + (float)W * 0.62f, r.getCentreY(), true);
        vg.addColour(0.55, Colour(0x00000000));
        g.setGradientFill(vg); g.fillRect(r);
    }
    if (lampDragging) {                                        /* (the lamp's place, before it is drawn again) */
        juce::ColourGradient pg(Colour(0x22ffffff), pool.x, pool.y, Colour(0x00ffffff), pool.x + 220.0f, pool.y, true);
        g.setGradientFill(pg); g.fillEllipse(pool.x - 220, pool.y - 220, 440, 440);
    }
    /* the lit LEDs: the dimmer the room, the more their light shows */
    const float dark = 1.0f - L.room;
    if (dark > 0.05f) {
        auto glow = [&](juce::Point<float> p, float lvl) {
            if (lvl < 0.05f) return;
            float rad = 7.0f + 16.0f * dark;
            juce::ColourGradient gg(Colour(0xffff3a1e).withAlpha(juce::jmin(1.0f, 0.5f * lvl * dark)), p.x, p.y, Colour(0x00ff3a1e), p.x + rad, p.y, true);
            g.setGradientFill(gg); g.fillEllipse(p.x - rad, p.y - rad, 2 * rad, 2 * rad);
            g.setColour(Colour(0xffff8a6a).withAlpha(juce::jmin(1.0f, lvl * dark * 1.2f)));
            g.fillEllipse(p.x - 1.6f, p.y - 1.6f, 3.2f, 3.2f);
        };
        for (auto &o : owned)
            if (auto *l = dynamic_cast<Led *>(o.get())) glow(l->getBounds().toFloat().getCentre(), juce::jlimit(0.0f, 1.0f, l->level()));
        for (auto *b : buttons) {
            auto bb = b->getBounds().toFloat().reduced(8.0f);
            float y = bb.getY() + 8.5f;
            if (b->leds == 1 && b->led1) glow({ bb.getCentreX(), y }, b->led1());
            if (b->leds == 2) {
                if (b->led1) glow({ bb.getCentreX() - 5.0f, y }, b->led1());
                if (b->led2) glow({ bb.getCentreX() + 5.0f, y }, b->led2());
            }
        }
        auto db = display.getBounds().toFloat();
        juce::ColourGradient wg(Colour(0xffbfe4ff).withAlpha(0.16f * dark), db.getCentreX(), db.getCentreY(), Colour(0x00bfe4ff),
                                db.getCentreX() + db.getWidth() * 0.75f, db.getCentreY(), true);
        g.setGradientFill(wg); g.fillRect(db.expanded(90.0f));
    }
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

void Panel::paintFace(juce::Graphics &g, float density)
{
    auto &F = Fonts::get();
    const auto face = juce::Rectangle<float>(0, 0, (float)W, (float)H);
    const float px = 1.0f / juce::jmax(0.5f, density);   /* (one screen pixel, in panel units) */
    /* the white powder-coated steel: its colour, the coat thicker and thinner, the slate print on it, the coat's
       fine orange-peel over all of it (the print is under the clear top of the coat), the lamp's fall-off */
    g.setColour(Colour(0xffe4ddcc));    /* (eggshell: a creamy white that does not glare in a dark room) */
    g.fillRect(face);
    sg_art::coatPatches(g, face);
    juce::uint32 sd = 3;
    for (auto &s : slates) sg_art::slateField(g, s, sd++);
    for (auto &b : boxes) if (b.slate) sg_art::slateField(g, b.r, sd++);
    sg_art::coatFace(g, face, density);
    sg_art::lampFalloff(g, face);
    /* the framed sections */
    for (auto &t : tiles) {
        g.setColour(Colour(0xfff6f1e4).withAlpha(0.16f)); g.fillRoundedRectangle(t.r, 5.0f);   /* (a hair lighter than the coat, same cream) */
        g.setColour(Colour(0xff000000).withAlpha(0.10f)); g.drawRoundedRectangle(t.r.translated(0.6f, 0.9f), 5.0f, 1.3f);
        g.setColour(C_INK.withAlpha(0.42f)); g.drawRoundedRectangle(t.r, 5.0f, 1.0f);
    }
    g.setColour(C_INK.withAlpha(0.35f)); g.fillRect(18.0f, 110.0f, 1924.0f, 1.0f);
    /* the strip's frames */
    /* (the strip's frames left out: the parts stand on the coat on their own) */
    /* the headers: a red rule, the name in its gap */
    for (auto &h : heads) {
        float tw = printWidth(h.title, 11.0f) + 12.0f, cx = (h.x0 + h.x1) * 0.5f;
        g.setColour(Colour(0xff12b0c6));
        g.fillRect(h.x0, h.y - 0.9f, cx - tw * 0.5f - h.x0, 1.8f);
        g.fillRect(cx + tw * 0.5f, h.y - 0.9f, h.x1 - cx - tw * 0.5f, 1.8f);
        print(g, h.title, { cx - tw * 0.5f, h.y - 8.0f, tw, 16.0f }, 11.0f, juce::Justification::centred, h.white ? C_WHITE : C_INK, true);
    }
    /* the oscillators' and envelopes' numbers */
    for (int m = 0; m < 1; m++) {
        float y0 = 58.0f;
        for (auto x : { 1074.0f, 1182.0f, 2056.0f, 2280.0f }) {
            auto q = RL(M(x, y0));
            juce::Rectangle<float> nb(q.x, q.y, 14, 14);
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
            print(g, pw ? "B" : lev ? "4dB" : "10", { t.getX() - 34.0f, t.getY() - 6.0f, 22.0f, 12.0f }, 7.5f, juce::Justification::centredRight, ink);
            print(g, pw ? "A" : "0", { t.getX() - 26.0f, t.getBottom() - 6.0f, 14.0f, 12.0f }, 7.5f, juce::Justification::centredRight, ink);
            if (lev) {
                float y0 = t.getBottom() - t.getHeight() * 0.631f;
                print(g, "0dB", { t.getX() - 35.0f, y0 - 6.0f, 21.0f, 12.0f }, 7.0f, juce::Justification::centredRight, ink);
            }
        } else {
            print(g, "0", { t.getX() - 30.0f, t.getCentreY() - 6.0f, 10.0f, 12.0f }, 7.5f, juce::Justification::centredRight, ink);
            print(g, "10", { t.getRight() + 16.0f, t.getCentreY() - 6.0f, 14.0f, 12.0f }, 7.5f, juce::Justification::centredLeft, ink);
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
    /* the print: a centred name gets only the room to its neighbours on the same line (textWidth: squeezed, never over them) */
    auto onSlateP = [this](juce::Point<float> p) {
        for (auto &sl : slates) if (sl.contains(p)) return true;
        for (auto &b : boxes) if (b.slate && b.r.contains(p)) return true;
        return false;
    };
    for (auto &t : texts) {
        if (t.s.isEmpty()) continue;
        Colour c = t.style == 1 ? C_WHITE : t.style == 3 ? C_RED : t.style == 4 ? C_DIM : C_INK;
        if (t.just == 3) { waveIcon(g, t.s, juce::Rectangle<float>(t.at.x - 5.5f, t.at.y - 3.5f, 11.0f, 7.0f), c); continue; }
        juce::String s = t.s;
        if (s == "SEQ REC") {                                     /* (its red dot) */
            g.setColour(C_RED); g.fillEllipse(t.at.x - printWidth(s, t.size) * 0.5f - 8.0f, t.at.y - 2.5f, 5.0f, 5.0f);
        }
        float tw = textWidth(t);
        if (t.style == 2) {                                       /* a second function: printed in the accent, no box */
            juce::Rectangle<float> box(t.at.x - tw * 0.5f, t.at.y - t.size, tw, t.size * 2.0f);
            print(g, s, box, t.size, juce::Justification::centred, onSlateP(t.at) ? Colour(0xff8fe6f2) : Colour(0xff0f8fa3), true);
            continue;
        }
        juce::Rectangle<float> r = t.just == 1 ? juce::Rectangle<float>(t.at.x - tw * 0.5f, t.at.y - t.size, tw, t.size * 2.0f)
                                 : t.just == 2 ? juce::Rectangle<float>(t.at.x - tw, t.at.y - t.size, tw, t.size * 2.0f)
                                               : juce::Rectangle<float>(t.at.x, t.at.y - t.size, tw, t.size * 2.0f);
        auto j = t.just == 1 ? juce::Justification::centred : t.just == 2 ? juce::Justification::centredRight : juce::Justification::centredLeft;
        print(g, s, r, t.size, j, c.withMultipliedAlpha(0.92f));
    }
    /* the name and what it is, the maker's tag (dark, as printed) */
    {
        juce::GlyphArrangement ga;
        auto nf = juce::Font(juce::FontOptions(F.bold).withHeight(46.0f)).withExtraKerningFactor(0.06f).withHorizontalScale(1.18f);
        ga.addLineOfText(nf, "SUPER GEMEIN", 1300.0f, 62.0f);
        juce::Path np; ga.createPath(np);
        g.setColour(C_INK); g.fillPath(np);
        print(g, "TWO LAYERS  -  TWENTY VOICES  -  ONE CHIMERA", { 1300, 70, 520, 16 }, 10.0f, juce::Justification::centredLeft, C_INK, true);
        print(g, "a binaural hybrid polysynth by swtdr34mz", { 1300, 86, 520, 16 }, 10.0f, juce::Justification::centredLeft, C_INK, true);
        g.setColour(C_INK); g.fillRect(1280.0f, 18.0f, 1.6f, 82.0f);
        if (tag.isValid()) {
            float th = 20.0f, tw = th * (float)tag.getWidth() / (float)tag.getHeight();
            g.setColour(C_INK);
            g.drawImage(tag, juce::Rectangle<float>(1930.0f - tw, 40.0f, tw, th), juce::RectanglePlacement::centred, true);
        }
    }
    /* the lamp's reflection in the coat, the years of use (never on the controls), the folded edge */
    {
        std::vector<juce::Rectangle<float>> keep;
        for (auto &c : owned) keep.push_back(c->getBounds().toFloat());
        sg_art::lampReflection(g, face, px);
        sg_art::wear(g, face, px, {}, keep);   /* (no polished rings on the anodising: they read as smudges) */
        sg_art::panelEdge(g, face);
    }
    /* the knobs' bodies, rendered */
    for (auto *k : knobs) {
        auto c = k->getBounds().toFloat().getCentre();
        float d = k->diameter / 0.84f;
        sg_art::knobBody(g, juce::Rectangle<float>(d, d).withCentre(c), (int)(hashOf(k->label, k->getX(), k->getY()) % 100000u), k->tone);
    }
    if (encoder) {
        auto c = encoder->getBounds().toFloat().getCentre();
        float d = encoder->diameter / 0.84f;
        sg_art::knobBody(g, juce::Rectangle<float>(d, d).withCentre(c), 7717, sg_art::WHITE);
    }
}

void Panel::paint(juce::Graphics &g)
{
    /* the face at the screen's own pixel density (sharp at any window size), kept until the size changes; under the
       section zoom the whole panel at the size without the zoom, the shown section sharp on top */
    float sc = g.getInternalContext().getPhysicalPixelScaleFactor();
    float full = sharp.full(sc);
    if (sharp.remake(background, backgroundScale, full)) {
        backgroundScale = full;
        background = swtd::picture(juce::Image::RGB, juce::jmax(1, (int)std::ceil(W * full)), juce::jmax(1, (int)std::ceil(H * full)), false);
        juce::Graphics bg(background);
        bg.addTransform(juce::AffineTransform::scale(full));
        paintFace(bg, full);
    }
    g.drawImage(background, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    sharp.draw(g, sc, backgroundScale, [this](juce::Graphics &zg, float d) { paintFace(zg, d); });
}

/* every printed label's box, as the face prints it; every control's (for the check that nothing sits on anything) */
/* the width a name is printed in: its own, but a centred one only up to its neighbours on the same line (a short
 * neighbour leaves more) and never over the edge of a dark field it stands in - the paint and the check alike */
float Panel::textWidth(const Text &t) const
{
    float tw = printWidth(t.s, t.size) * (t.style == 2 ? 1.12f : 1.0f) + 6.0f;
    if (t.just != 1) return tw;
    for (auto &o : texts) {
        if (&o == &t || o.s.isEmpty() || o.just == 3) continue;
        if (std::abs(o.at.y - t.at.y) > 0.8f * juce::jmax(printSize(o.size), printSize(t.size))) continue;
        float d = std::abs(o.at.x - t.at.x);
        if (d < 0.5f) continue;
        float ow = juce::jmin(d, printWidth(o.s, o.size) + 6.0f);
        tw = juce::jmin(tw, 2.0f * (d - 0.5f * ow) - 14.0f);
    }
    for (auto &sl : slates)
        if (sl.contains(t.at)) tw = juce::jmin(tw, 2.0f * juce::jmin(t.at.x - sl.getX(), sl.getRight() - t.at.x) - 12.0f);
    return tw;
}
std::vector<std::pair<juce::Rectangle<float>, juce::String>> Panel::printBoxes() const
{
    std::vector<std::pair<juce::Rectangle<float>, juce::String>> v;
    for (auto &t : texts) {
        if (t.s.isEmpty()) continue;
        if (t.just == 3) { v.push_back({ { t.at.x - 5.5f, t.at.y - 3.5f, 11.0f, 7.0f }, t.s }); continue; }
        float tw = textWidth(t) - 6.0f, th = printSize(t.size) * FS * 0.78f;
        float x = t.just == 1 ? t.at.x - tw * 0.5f : t.just == 2 ? t.at.x - tw - 3.0f : t.at.x + 3.0f;
        v.push_back({ { x, t.at.y - th * 0.5f, tw, th }, t.s });
    }
    for (auto &h : heads) {
        float tw = printWidth(h.title, 11.0f), cx = (h.x0 + h.x1) * 0.5f;
        v.push_back({ { cx - tw * 0.5f, h.y - 6.0f, tw, 12.0f }, h.title });
    }
    for (auto &s : scales) {
        auto b = s.k->getBounds().toFloat();
        float cx = b.getCentreX(), cy = b.getCentreY(), R = s.k->diameter * 0.5f + 9.0f;
        float a0 = -s.k->sweep * PI, a1 = s.k->sweep * PI;
        float tw0 = printWidth(s.lo, 7.5f), tw1 = printWidth(s.hi, 7.5f);
        v.push_back({ { cx + std::sin(a0) * R - tw0 - 2.0f, cy - std::cos(a0) * R + 1.0f, tw0, 9.0f }, s.lo });
        v.push_back({ { cx + std::sin(a1) * R + 2.0f, cy - std::cos(a1) * R + 1.0f, tw1, 9.0f }, s.hi });
    }
    return v;
}
std::vector<std::pair<juce::Rectangle<float>, juce::String>> Panel::controlBoxes() const
{
    std::vector<std::pair<juce::Rectangle<float>, juce::String>> v;
    for (auto *k : knobs) v.push_back({ juce::Rectangle<float>(k->diameter + 6.0f, k->diameter + 6.0f).withCentre(k->getBounds().toFloat().getCentre()), "knob " + k->label });
    for (auto *f : faders) {
        auto t = f->track().translated((float)f->getX(), (float)f->getY());
        v.push_back({ f->horizontal ? t.expanded(11.0f, 15.0f) : t.expanded(15.0f, 11.0f), "fader " + f->label });
    }
    for (auto *t : toggles) v.push_back({ t->vertical ? juce::Rectangle<float>(20.0f, 34.0f).withCentre(t->getBounds().toFloat().getCentre())
                                                     : juce::Rectangle<float>(34.0f, 20.0f).withCentre(t->getBounds().toFloat().getCentre()), "toggle" });
    for (auto *b : buttons) v.push_back({ b->getBounds().toFloat().reduced(8.0f), "button " + b->label });
    if (encoder) v.push_back({ juce::Rectangle<float>(40.0f, 40.0f).withCentre(encoder->getBounds().toFloat().getCentre()), "encoder" });
    v.push_back({ display.getBounds().toFloat(), "display" });
    return v;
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
    if (int p = watch.poll(proc); p >= 0 && p < SG_NPARAM) { lastTouched = p; lastMessage = {}; touchedAt = juce::Time::getMillisecondCounter(); display.repaint(); }
    blinkPhase++;
    int m = sel();
    if (m != shownLayer) retone();
    if (gridMode() == SEQ || proc.seqRecStep[m].load() >= 0) seqCache = proc.seqShown(m);
    if (splitLearn) {
        int n = lastOn.exchange(-1);
        if (n >= 0) {
            proc.setValue(P_SPLIT, juce::jlimit(0.0f, 1.0f, (float)(n - 24) / 72.0f));
            splitLearn = false;
            message("SPLIT POINT: " + sgValueText(P_SPLIT, proc.value(P_SPLIT)));
        }
    } else lastOn.store(-1);
    for (auto *c : controls) if (c->changed()) c->repaint();
    for (auto *b : buttons) if (b->looksNew()) b->repaint();
    for (auto &o : owned)
        if (auto *l = dynamic_cast<Led *>(o.get())) {
            float v = juce::jlimit(0.0f, 1.0f, l->level());
            if (std::abs(v - l->shown) > 0.02f) { l->shown = v; l->repaint(); }
        }
    if (juce::Time::getMillisecondCounter() - touchedAt < 2200) display.repaint();
    else if ((blinkPhase % 10) == 0) display.repaint();
}

/* ----------------------------------------------------------------------------------- editor --- */
SgEditor::SgEditor(SgProcessor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    tips.setFinder([this](juce::Component &c, juce::Point<int>) -> swtd::Found {
        swtd::Found f;
        if (auto *k = dynamic_cast<sg_ui::Control *>(&c)) { int i = k->index(); if (i >= 0 && i < (int)proc.getParameters().size()) f.param = proc.param(i); f.label = k->label; }
        return f;
    });
    /* the size: the project's (or, in a new instance, the last one used); read before the limits, which resize the
       editor on their own and would otherwise overwrite it with their minimum */
    const float s = juce::jlimit(0.35f, 1.5f, proc.uiScale.load());
    addAndMakeVisible(panel);
    help.withZoom();
    addAndMakeVisible(help);
    zoom.setSections(panel.zoomSections());
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio((double)sg_ui::Panel::W / sg_ui::Panel::H);
    setResizeLimits(sg_ui::Panel::W * 35 / 100, sg_ui::Panel::H * 35 / 100, sg_ui::Panel::W * 3 / 2, sg_ui::Panel::H * 3 / 2);
    ready = true;
    setSize((int)std::lround(sg_ui::Panel::W * s), (int)std::lround(sg_ui::Panel::H * s));
    if (welcome::pending("SUPER GEMEIN")) {
        welcome::Card::Info wi;
        wi.plugin = "SUPER GEMEIN";
        wi.title = "SUPER GEMEIN";
        wi.glow = C_RED;
        for (int i = 1; i < SG_NPRESETS && i <= 3; i++)
            { juce::String n(SG_PRESETS[i].name); wi.signature.add(n.startsWith("SIG ") ? n.substring(4) : n); }
        welcomeCard = std::make_unique<welcome::Card>(wi);
        welcomeCard->onClose = [sp = juce::Component::SafePointer<SgEditor>(this)] {
            if (sp != nullptr)
                sp->welcomeCard.reset();
        };
        addAndMakeVisible(*welcomeCard);
        welcomeCard->setBounds(getLocalBounds());
    }
    swtd::fitToScreen(*this);   /* never larger than the screen it opens on, HiDPI included */
}
SgEditor::~SgEditor() { SgProcessor::rememberScale(proc.uiScale.load()); }
void SgEditor::resized()
{
    if (welcomeCard != nullptr)
        welcomeCard->setBounds(getLocalBounds());
    float s = (float)getWidth() / (float)sg_ui::Panel::W;
    /* the "?" and beside it the Ko-fi cup, as a pair centred under the maker's tag, on the subtitle's height */
    {
        const float W = (float)sg_ui::Panel::W, H = (float)sg_ui::Panel::H, d = 22.0f, gap = 8.0f;
        const float cx = panel.tagCentreX();
        help.kofiNear((d + gap) / d, 0.0f);
        help.place((cx - (d + gap) * 0.5f) / W, 77.0f / H, d / W);
    }
    zoom.resized();
    if (ready) proc.uiScale.store(s);
}
