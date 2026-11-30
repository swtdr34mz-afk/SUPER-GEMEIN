/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The panel's materials, drawn once and kept as images (at 2x, sharp when the window is scaled up): light grey
 * powder-coated steel with a lamp's soft reflection in its satin, the dark slate-violet print fields, white and red
 * knurled knobs (black for the master volume and the tempo), white, red and dark fader caps, chrome bat toggles in
 * their black housings, square plastic buttons with their LEDs, the ribbon, the keys. The light comes from the top
 * left; nothing is perfectly alike. */
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <atomic>
#include <vector>

namespace sg_art {

constexpr float SCALE = 2.0f;            /* the images' pixels per panel unit */
enum Tone { WHITE, CYAN, DARK, BLACK };

/* the powder-coated face: its colour, its fine orange-peel, the room's light and a lamp's reflection (stop: given up
 * when set, an invalid image returned) */
juce::Image powder(int w, int h, juce::uint32 seed, const std::atomic<bool> *stop = nullptr);
/* a printed slate field (its own matte paint, a little worn at the edges) */
void slateField(juce::Graphics &g, juce::Rectangle<float> r, juce::uint32 seed);
juce::Image dust(int w, int h, float scale, juce::uint32 seed, const std::vector<juce::Rectangle<float>> &dark);
void releaseCaches();

/* ----------------------------------------------------- drawn at the screen's own pixel density --- */
/* the white powder coat on the steel (PROBLEM 6's and TREEGONE's coat, white): a dense field of tiny round bumps lit
 * from the top left, the coat thicker and thinner in soft patches, the lamp's fall-off; sc: pixels per panel unit */
void coatFace(juce::Graphics &g, juce::Rectangle<float> r, float sc);
void coatPatches(juce::Graphics &g, juce::Rectangle<float> r);      /* (the coat thicker and thinner: under the print) */
void lampFalloff(juce::Graphics &g, juce::Rectangle<float> r);
void releaseRendered();
/* the rendering's quality: HQ (every knob, cap and button its own; four samples a pixel; the lamp a broad soft box)
 * or SQ (a few of each shared; one sample; a smaller lamp): for slower computers */
void setHQ(bool hq);
/* the light: the lamp's place (u, v: -1..1 across the panel, the middle straight above, the edge low), its colour
 * (warm > 0, cool < 0), its hardness (0 a big soft box, 1 a small hard lamp), the room's brightness, the corners'
 * shade; scenes: STUDIO, DAYLIGHT, EVENING, STAGE, NIGHT. Direction and hardness are rendered (setLight, then the
 * caches released); colour, room and corners are laid over the finished panel. */
struct Light { float u = -0.36f, v = -0.45f, warm = 0.08f, hard = 0.55f, room = 1.0f, vignette = 0.0f; int scene = 0; bool custom = false; };
void setLight(const Light &l);
const Light &light();
void lightVector(float &x, float &y, float &z);
Light scene(int i);
const char *sceneName(int i);
constexpr int NSCENES = 5;
bool isHQ();
/* a bat toggle traced in light (HEXENKESSEL's): c its centre, size its scale (1: 40 x 54 units), position 0 the lever
 * up (or left), one of three variants */
void toggleTraced(juce::Graphics &g, juce::Point<float> c, float size, int position, int positions, int variant, bool horizontal);
void releaseToggles();
/* the lamp's reflection: a long soft streak where a smooth sheet would mirror it, caught only by the coat's crowns */
void lampReflection(juce::Graphics &g, juce::Rectangle<float> r, float px);
/* a few years of use: the coat polished round the knobs played most, grease where hands rest (never on the
 * controls: keepOut), scuffs, fine scratches, chips at the edges, the print worn in pin-holes */
void wear(juce::Graphics &g, juce::Rectangle<float> r, float px, const std::vector<juce::Point<float>> &played,
          const std::vector<juce::Rectangle<float>> &keepOut);
void panelEdge(juce::Graphics &g, juce::Rectangle<float> r);
/* a knob rendered pixel by pixel (ribbed skirt, rounded edge, dished top; seen a little from in front, lit by the
 * lamp): r its square; pointer: the printed line (pos 0..1 over +-sweep pi) */
void knobBody(juce::Graphics &g, juce::Rectangle<float> r, int seed, Tone tone);
void knobPointer(juce::Graphics &g, juce::Rectangle<float> r, float pos, float sweep, Tone tone);
/* a fader cap rendered the same way: its box, the dish across its top, fine ribs, the line moulded in */
void faderCapBody(juce::Graphics &g, juce::Rectangle<float> cap, int seed, float height, Tone tone);
/* a square button rendered the same way (its shadow, its use): r the cap */
void buttonBody(juce::Graphics &g, juce::Rectangle<float> r, bool dark, bool down, int seed);

juce::Image knob(float diameter, Tone tone, juce::uint32 variant);   /* a knurled knob, its top without the pointer */
juce::Image faderCap(Tone tone, juce::uint32 variant);               /* 34 x 26 (the image 40 x 34, the cap centred) */
void faderSlot(juce::Graphics &g, juce::Rectangle<float> r);
/* a miniature toggle: its black housing, the threaded chrome bushing, the bat lever thrown toward tilt */
void toggleHousing(juce::Graphics &g, juce::Rectangle<float> r, bool vertical, juce::uint32 variant);
void toggleBat(juce::Graphics &g, juce::Point<float> c, juce::Point<float> tilt, float length, juce::uint32 variant);
/* a square button: its plastic cap (light or dark), pressed or not, its LED windows (0, 1 or 2, lit 0..1) */
void button(juce::Graphics &g, juce::Rectangle<float> r, bool dark, bool down, juce::uint32 variant);
void led(juce::Graphics &g, juce::Point<float> c, float r, float on);
void ribbon(juce::Graphics &g, juce::Rectangle<float> r);
void bender(juce::Graphics &g, juce::Rectangle<float> slot, float x, float push);

} // namespace sg_art
