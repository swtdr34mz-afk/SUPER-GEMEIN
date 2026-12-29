# SUPER GEMEIN – changes

The newest first. Pull requests write their notes under "## Unreleased", one point per line, and leave VERSION
alone: after the merge into main the release is made by itself (auto-release.yml), the downloads are built into it,
and the website and the Discord post follow.

## Unreleased

## 2.4
- Fix: closing the window while the save dialog is open no longer crashes the DAW <!-- no-announce -->

## 2.3
- Fix: no note rings on forever any more. It happened when a key was struck again while the sustain pedal held it, or when a DAW sent a note-on twice
- A key struck again while the pedal holds it now starts a new note

## 2.2
- The filter envelope now opens the filter all the way: with CUTOFF closed and the envelope amount at its end it used to stop short of the top. The lower half of the amount knob is as before, the upper half reaches further. Your projects and presets sound as they did. <!-- no-announce -->

## 2.1
- VOICE LIMIT, from 1 to all 20 voices, for a computer that is short of power: click the display, the menu has it. Off as it comes, kept with your project and not with the sound. <!-- no-announce -->

## 2.0
- Faders and switches that stand close together: a click takes the one you mean, not its neighbour. <!-- no-announce -->

## 1.9
- MPE: the slide (CC 74) no longer shuts the filter on controllers that start it at 0 (like the Osmose). New MPE SLIDE menu: UP ONLY (new default), AROUND KNOB (the old way, kept by older projects) or OFF, plus its depth. <!-- no-announce -->

## 1.8
- Windows: dragging the window's corner is smooth again. One picture is stretched, and drawn sharp the moment you stop. <!-- no-announce -->

## 1.7
- Windows: the open window needs less CPU while knobs move, by automation or MIDI. It looks the same as before. <!-- no-announce -->
- While you drag the window's corner the panel is only stretched, and drawn sharp again the moment you stop. <!-- no-announce -->
- The buttons are only drawn when their lamps change, not thirty times a second. <!-- no-announce -->

## 1.6
- The toggle switches are rebuilt as real 3D models: up, down and middle now read at a glance. <!-- no-announce -->

## 1.5
- Fix: the echo no longer chirps when its TIME is thrown from one end to the other, and the first echo after a program change is in tune at once. <!-- no-announce -->

## 1.4
- Fix: dragging a toggle switch writes one clean automation move. <!-- no-announce -->

## 1.3
- MIDI Learn keeps the channel: the same CC on two channels can drive two controls (CH1 CC45 and CH2 CC45); CCs learned before still answer on every channel <!-- no-announce -->
- Fix: a knob turned with the mouse wheel just before the window closes no longer loses its automation in the DAW <!-- no-announce -->

## 1.2
- Fix: knobs and the mouse wheel send the DAW one clean automation move each (no stuck touch, no jagged curve); trackpad scrolling no longer races; the phone remote keeps the order of quick moves. <!-- no-announce -->

## 1.1
- New: the preset menu opens your preset folder (Explorer, Finder or file manager) and imports presets: .gemein files or a .zip of them. <!-- no-announce -->

## 1.0
- Version 1.0: version numbers are now the same scheme across all plugins. <!-- no-announce -->

## 0.6
- Windows: no longer needs the Visual C++ runtime installed – fixes the plugin not showing up in some DAWs (e.g. Ableton Live on Windows 10). <!-- no-announce -->

## 0.5.18
- Sound: a warmer filter - its first stage a hair lopsided like a real transistor pair (a touch of 2nd harmonic), and the lows thin a little less when the resonance goes up.
- Sound: a fuller SUPER swarm - the six sisters a little louder against the centroid and spread a little further.
- Sound: more headroom before the output stage, so full chords and pads breathe instead of being pressed down by the limiter.
- Look: a creamy eggshell panel with a fine satin coat, nearly new; bigger, clearer print everywhere, second functions without boxes, a little more room between the controls.
- New: a ? button under the logo, beside the Ko-fi cup: the manual and tooltips on or off.

## 0.5.17
- Mac: the download now comes with an installer (.pkg) that puts VST3, AU and the app in place, no extra steps.

## 0.5.16
- Sound: VCM key follow - each voice card now also has its own slight tuning scale, spot on at middle C and a few cents sharp or flat towards the ends of the keyboard, like the expo converters of real voice cards. <!-- no-announce -->

## 0.5.15
- New: a small Ko-fi button under the maker's tag (and the cup has a rim now). <!-- no-announce -->

## 0.5.14
- Look: the Ko-fi cup has a rim now. <!-- no-announce -->
- New: the Mac app has its own icon. <!-- no-announce -->
- Fix: built with JUCE 8.0.15 (window under Wine). <!-- no-announce -->

## 0.5.13
- Fix: MIDI Learn now writes clean automation (no host calls from the audio thread). <!-- no-announce -->

## 0.5.12
- Fix: presets you moved or deleted (e.g. the Legacy folder) no longer come back on the next start or update. <!-- no-announce -->

## 0.5.11
- Sound: more analogue - the oscillators drift slowly like real VCOs (a gentle wander every few seconds instead of a fast wobble), and a new output stage keeps big chords clean: a limiter rides the level instead of clipping, a little low-end weight, shrill highs tamed, never past -3 dBFS. <!-- no-announce -->

## 0.5.10
- MIDI Learn in the plugin itself: right click on a control, "MIDI Learn", move a knob on your controller - works in every DAW (Ableton too) and the Standalone; "Forget MIDI" removes it; saved with the project <!-- no-announce -->

## 0.5.9
- Fix: the toggle switches always react now. A click on the lever itself flips it over (before, it only moved when you hit the other side); you can also drag a switch up or down or use the mouse wheel. (Thanks XtremeSounds for the report!)

## 0.5.8
- Fixed: old hover-tip texts could stay on screen over the panel after the tip faded out (Windows, e.g. Studio One) until the window was resized. <!-- no-announce -->

## 0.5.7
- HiDPI screens (Cubase on Windows at 150 % or 200 %): the window fits the screen, resize corner included <!-- no-announce -->

## 0.5.6
- MPE now switches itself on: as soon as an MPE controller plays (or sends its MPE message), no setting needed. The bend range comes from the controller, otherwise 48 semitones. The MPE switch still forces it on.

## 0.5.5
- Your own files (presets, settings) now live together in one main folder, Documents/swtdr34mz/<plugin>, instead of a folder per plugin directly in Documents. An existing folder moves in by itself on the first start. <!-- no-announce -->

## 0.5.4
- Your own presets come back: sounds saved in another place (an older name of the plugin's folder, or Documents/AppData when one of them was blocked on a start) are gathered once into your presets, folders included; nothing is overwritten or deleted <!-- no-announce -->

## 0.5.3
- Lighter on the CPU: with no key down and the echoes gone, the synth rests instead of computing silence <!-- no-announce -->

## 0.5.2
- Your own presets can live in folders now: every subfolder of your preset folder (Bass, Pluck, Pads ...) shows up as its own category in the preset menu <!-- no-announce -->

## 0.5.1
- Mac: the standalone app no longer crashes when you press "Bluetooth MIDI" in the Audio/MIDI settings - macOS now asks once for Bluetooth access and Bluetooth MIDI devices work

## 0.5.0
- A fresh start: the factory is now the INIT PATCH plus three SIGNATURE sounds to learn from - GEMEIN PAD (pad), GEMEIN POLY (poly) and DRIVE BASS (bass). SUPER GEMEIN is an instrument to learn, not a preset dispenser
- Already had SUPER GEMEIN? Your own presets stay right where they are, and the old factory presets are kept for you in Presets/Legacy
- New players get a short welcome card on the first start: start from INIT, learn from the SIGNATURE sounds, share your best sound on Discord - the Preset of the Month ships in the next update

## 0.4.9
- Tooltips explain every control: hover a knob, key or fader for a line on what it does (from the new manual on the homepage).

## 0.4.8
- Fix: the ping-pong delay sits as loud on the right as on the left (it leaned to the left)

## 0.4.7
- New: VCM (menu > VCM): every voice gets its own small, fixed character - a few cents off, a filter a little brighter or darker, a touch louder or quieter - like a real instrument built from voice cards. OFF by default, so existing sounds stay as they are
- New: CLAP version in every download (Windows: put the .clap into C:\Program Files\Common Files\CLAP, Linux: ~/.clap; the Mac installer does it for you)
<!-- no-announce -->

## 0.4.6
- New: Cmd/Ctrl-click a knob or fader and type its value (Enter sets it, Esc or a click elsewhere cancels). Hovering a control now shows its name.

## 0.4.5
- Tests: a click test (wave, the effects in and out, a cutoff jump while a chord sounds) and a NaN test with every parameter at random run on every build. <!-- no-announce -->

## 0.4.4
- Fix: no more hanging notes when you change the program while holding keys (e.g. to a program with the arpeggiator on, or back). Letting go of the keys now always ends the notes.
- The release now follows each merge by itself (as in the other plugins). <!-- no-announce -->
- Fix: your own patches stay selected. After WRITE (or loading one of yours) the panel no longer jumps back to the last factory patch, and a project or DAW preset now remembers which patch was open, yours included (Cubase). (Thanks for the reports on Discord!)

## 0.4.3
- The display now also shows what you turn on a MIDI controller (MIDI learn) or what host automation moves: name and value, just like turning a knob with the mouse.

## 0.4.2
- Envelopes: long ATTACK, DECAY and RELEASE times work again - every stage was cut off after a few dozen milliseconds, so notes stopped dead when the key came up no matter how far S and R were turned up.
- HPF: the lowest settings now sit where they should instead of a little higher.

## 0.4.1
- Arpeggiator: the pattern keeps rolling when a DAW ends one part and starts the next, loops, or sends all-notes-off - it no longer jumps back to the first note now and then.
- Arpeggiator: chord changes written in the DAW keep every note - a note shared by both chords (its new start arriving before the old end) no longer drops out of the arpeggio.
- Arpeggiator: a tiny wobble in the host's song position no longer skips a step.

## 0.4.0
- A new face, closer to how the hardware is played: one panel instead of two.
- EDIT: UPPER, LOWER or BOTH chooses which layer the knobs edit; the caps turn white for UPPER and cyan for LOWER.
- The sections sit in framed tiles, row by row in the order of the signal: LFO 1, DDS modulator, oscillators, mixer, VCF; VCA, envelopes, delay send, DELAY, LIGHT; the playing sections; LFO 2, PERFORMANCE and CHIMERA.
- A light panel again, and a clear display.
- Smaller overall (1960 x 996), so everything shows larger in the window.
- The sound, the presets and the automation stay exactly as they were.

## 0.3.0
- A new face: the twin console. Graphite satin anodised aluminium instead of the white panel.
- The two layers now sit side by side as twins, UPPER on the left and LOWER on the right, each in its own bay with its own section names.
- CHIMERA runs across the middle; below it everything the twins share: HOLD, KEYBOARD, LAYER, VOICE ASSIGN, the arpeggiator, MOD ASSIGN, LFO 2, portamento and bender, delay, light and the ribbon.
- Section zoom for each twin's sections on their own (34 sections in all).
- The sound and every preset stay exactly as they were.

## 0.2.2
- Larger print on the panel, easier to read, also on a 1080p screen; a long name is squeezed into its place instead of running over its neighbour.

## 0.2.1
- Section zoom on every section: besides LFO 1, DDS MODULATOR, OSCILLATORS, VCF, VCA, ENVELOPES, ARPEGGIATOR / SEQUENCER, MOD ASSIGN and LFO 2 now also MIXER, DLY, CHORUS, HOLD, KEYBOARD, LAYER, VOICE ASSIGN, PORTAMENTO, DELAY, LIGHT and each part of CHIMERA (TWINS, SCAN, FILTER, DIRT, SPACE, PLAY).
- A zoomed section always sits in the middle of the window, small sections up to five times their size.
- The ARPEGGIATOR / SEQUENCER zoom shows exactly that section.

## 0.2.0
- CHIMERA: a new strip along the bottom of the panel. One button wakes the monster mode; off, the synth plays exactly as before.
- TWINS: U>L FM (the upper layer sweeps the lower layer's filter), RING (the two layers ring-modulated) and MORPH (the upper layer's knobs and faders glide towards the lower layer's).
- SCAN: sweeps DDS 1 through the 32 alternative waves, with SCAN LFO moving it on its own (DDS 1's wave switch on ALT).
- FILTER: MODE LP4 / LP2 / BP / HP from the same 4-pole core, and FOLD, a wavefolder before the filter.
- DIRT (tape-style saturation) and CRUSH (fewer bits, lower sample rate).
- SPACE: a reverb (PLATE, HALL, SHIMMER) with SIZE and MIX, and the delay as PING-PONG.
- PLAY: RIBBON HOLD keeps the ribbon's bend after you let go; MPE (lower zone, ±48 semitones per note, pressure, slide on CC 74), also without CHIMERA.
- Six new CHIMERA performances: TWIN STORM, SHIMMER HALL, FOLD BASS, CRUSHED CHOIR, MORPH PAD, SCAN BELLS.
- CHORUS closer to the bucket-brigade original: rounder sweep, two-pole anti-alias filters, the compander's soft edge.
- DELAY warmer: each repeat darker and thinner, a little saturated, the read point drifting slightly like the hardware.
- All performances about 2 dB louder.

## 0.1.0
- First version: a twenty-voice, two-layer binaural hybrid synth after the UDO Super Gemini - UPPER and LOWER, SINGLE (20 voices, or 10 binaural super voices), DUAL and SPLIT (10 each).
- BINAURAL: every super voice a full left and a full right synth, each ear its own oscillators, LFO 1 phase (LR PHASE apart) and envelopes a hair apart; without it SPREAD pans the voices.
- DDS 1: SINE, SAW, TRI, SQUARE, NOISE and 32 alternative waves (two at a time, A and B, chosen with WAVE and the select buttons), RANGE 64' to 2', SUPER OFF / 1/2 / ON with six sister oscillators across the stereo field.
- DDS 2: six waves, RANGE LFO and 32' to 2', TUNE +-7, NORM / RING / SYNC; in the LFO range an LFO of its own and the square or sine SUB an octave down.
- DDS MODULATOR (LFO 1 and ENV 1 to DDS 1, 1+2 or DDS 2, PW/DETUNE with DRIFT, PWM/WAVE from MANUAL, LFO 1 or ENV 1, CROSS MOD), MIXER with PAN, VCF (DRIVE OFF/1/2, HPF, a 4-pole low-pass, ENV 1 / 1+2 / ENV 2, LFO 1, DDS 2, KEYTRACK), VCA (ENV LEVEL to +4 dB, LFO 1, DDS 2, ENV 2 or the fixed envelopes, DYNAMICS).
- ENV 1 with ATTACK HOLD, DECAY HOLD, KEYTRACK, NORMAL / INVERT / LOOP; ENV 2 with DECAY HOLD; LFO 1 per voice with HF and HF TRK (as a third oscillator into DDS 1 or DDS 2), FREE / ONCE / RESET, clock SYNC.
- The performance section: the bender (DDS, VCF; push up for LFO 2), LFO 2 with its six waves and TRIG / AT + TRIG / ON (AT > BEND), portamento, octave and transpose, each for UPPER, LOWER or BOTH; the ribbon; HOLD; LOWER DETUNE and PERF DETUNE; poly aftertouch.
- SOLO, LEGATO, POLY 1, POLY 2, UNISON with its four sizes; the matrix (8 sources by 8 destinations with MOD ASSIGN and MOD AMOUNT) and six direct mappings to the panel's faders.
- Arpeggiator and 64-step sequencer per layer: UP, DOWN, U&D, RANDOM, RANGE, CLK DIV, SWING; SEQ REC from the keys, SLIDE, ACCENT, REST, LENGTH; the sequences saved with the project and the presets.
- CHORUS I, II, I + II and a stereo DELAY per layer (TIME, FEEDBACK to an endless loop, SEND, FREEZE on CC 69).
- A compact desktop panel (no keys): each layer's row split into the oscillator side and the filter side, the strip in a column at the right, so it fits small screens; the window size is remembered, section zoom on every section's name.
- White powder-coated steel with the lamp's light and its broken reflection, a few years of wear, slate fields; knobs, fader caps and buttons rendered as solid plastic (white for UPPER, cyan for LOWER), each with its own slight signs of use and its traced shadow, chrome bat toggles traced in light (washer, hex nut, threaded bushing, polished lever), larger and bolder print, sharp at any window size.
- GRAPHICS HQ / SQ at the top: HQ renders every part its own and finest, SQ is lighter for slower computers (remembered); the panel is built on all the cores.
- LIGHT: five scenes (STUDIO, DAYLIGHT, EVENING, STAGE, NIGHT), the lamp dragged anywhere over the panel (shadows, gloss and reflection follow), WARM / COOL and SOFT / HARD; in a dim room the LEDs glow; remembered.
- The ribbon and the bender to play; a small window names the performance and what you touch.
- 41 factory performances: pads, keys, brass, leads, basses, arps and sequences.
- VST3 for Windows, VST3 / AU / Standalone for the Mac, VST3 / LV2 / Standalone for Linux.
