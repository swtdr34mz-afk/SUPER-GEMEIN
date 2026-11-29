# SUPER GEMEIN – changes

The newest first. To release a new version: raise the number in VERSION and put its notes here under
"## <the new number>", each point on one line (the notes go into the Discord post as they are). After the merge into main the release is made by itself (auto-release.yml), the
downloads are built into it, and the website and the Discord post follow.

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
- The panel laid out like the Super Gemini's: light grey powder-coated steel with the lamp's reflection, slate fields, white knobs and faders for UPPER, red ones for LOWER, chrome toggles, the ribbon, the keys to play; a small window names the performance and what you touch. Section zoom on every section's name.
- 41 factory performances: pads, keys, brass, leads, basses, arps and sequences.
- VST3 for Windows, VST3 / AU / Standalone for the Mac, VST3 / LV2 / Standalone for Linux.
