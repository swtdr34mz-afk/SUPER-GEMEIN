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
enum Tone { WHITE, RED, DARK, BLACK };

/* the powder-coated face: its colour, its fine orange-peel, the room's light and a lamp's reflection (stop: given up
 * when set, an invalid image returned) */
juce::Image powder(int w, int h, juce::uint32 seed, const std::atomic<bool> *stop = nullptr);
/* a printed slate field (its own matte paint, a little worn at the edges) */
void slateField(juce::Graphics &g, juce::Rectangle<float> r, juce::uint32 seed);
juce::Image dust(int w, int h, float scale, juce::uint32 seed, const std::vector<juce::Rectangle<float>> &dark);
void releaseCaches();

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
