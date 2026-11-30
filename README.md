# SUPER GEMEIN

A twenty-voice, two-layer binaural hybrid synthesizer by **swtdr34mz**, after the UDO Super Gemini: two identical
layers (UPPER and LOWER), each voice a super-wave DDS 1 (a centroid and six sister oscillators across the stereo field),
DDS 2 with RING, SYNC and the SUB, CROSS MOD, an analogue-modelled 4-pole low-pass after a high-pass and DRIVE, two
envelopes, LFO 1 per voice (up to audio rate), LFO 2, the matrix, an arpeggiator and a 64-step sequencer per layer,
CHORUS and DELAY per layer. With BINAURAL on every super voice is a full left and a full right synth. SINGLE, DUAL, SPLIT.
VST3 for Windows, VST3 / AU for the Mac, VST3 / LV2 for Linux.

![SUPER GEMEIN](docs/panel.png)

## Download

[Releases](https://github.com/swtdr34mz-afk/SUPER-GEMEIN/releases) → the newest → **SUPERGEMEIN-<version>-Windows.zip**,
**SUPERGEMEIN-<version>-macOS.zip** or **SUPERGEMEIN-<version>-Linux.tar.gz**.

## Installieren

- **Windows:** Zip entpacken, den Ordner `SUPER-GEMEIN.vst3` nach `C:\Program Files\Common Files\VST3\` kopieren, in
  der DAW die Plugins neu einlesen. Hersteller: swtdr34mz.
- **Mac:** Zip entpacken. `SUPER-GEMEIN.vst3` nach `~/Library/Audio/Plug-Ins/VST3/`, `SUPER-GEMEIN.component` nach
  `~/Library/Audio/Plug-Ins/Components/` (Logic, Ableton als AU). Beim ersten Start meldet macOS ggf., dass der
  Entwickler nicht verifiziert ist: Systemeinstellungen → Datenschutz & Sicherheit → *Trotzdem öffnen*.
- **Linux:** `tar xzf SUPERGEMEIN-<version>-Linux.tar.gz`; `SUPER-GEMEIN.vst3` nach `~/.vst3/`, `SUPER-GEMEIN.lv2` nach
  `~/.lv2/` (Bitwig, Reaper, Ardour). `SUPER-GEMEIN` ist die Standalone-App (JACK oder ALSA).

## Bedienung

**Die Desktop-Ansicht (ohne Tasten):** Jede Schicht-Reihe des Super Gemini ist in zwei Hälften geteilt. Oben die
Oszillator-Seite (LFO 1, DDS MODULATOR, OSCILLATORS, MIXER), darunter die Filter-Seite (VCF, VCA, ENVELOPES, DLY). In
jeder Hälfte ist es wie am Gerät: **oben die UPPER-Schicht (weiß), darunter die LOWER-Schicht (cyan)**, dazwischen die
Namen der Sektionen. Die Leiste des Geräts steht rechts in einer Spalte. Sie gilt für die Schicht, die die Tasten
**LAYER UPPER / LOWER** wählen. Fenster, Lautstärke und CHORUS sind oben, Bender und Ribbon unten. So passt das Panel
auch auf kleine Bildschirme. Die Fenstergröße (an der Ecke ziehen) merkt sich der Synth.
**GRAPHICS HQ / SQ** (oben neben DETUNE): HQ zeichnet jedes Bauteil einzeln und am feinsten, SQ ist leichter für
langsamere Rechner. Die Wahl wird gemerkt.
**LIGHT** (rechts unten): **SCENE** wechselt zwischen STUDIO, DAYLIGHT, EVENING, STAGE und NIGHT. Im Feld **LAMP** die
Lampe mit der Maus irgendwohin ziehen (Mitte: von oben, Rand: flach mit langen Schatten); beim Loslassen werden
Schatten, Glanz und Spiegelung neu gezeichnet. Doppelklick: zurück zur Szene. **WARM / COOL** färbt das Licht sofort,
**SOFT / HARD** macht die Schatten weich oder scharf. Alles wird gemerkt.

- **KEYBOARD:** SINGLE (die gewählte Schicht allein, 20 Stimmen), DUAL (beide übereinander), SPLIT (ab dem Splitpunkt
  UPPER, darunter LOWER). SPLIT noch einmal drücken und eine Taste spielen: das ist der neue Splitpunkt.
- **BINAURAL** (VOICE ASSIGN): jede Stimme ein linker und ein rechter Synth. Ohne BINAURAL wird **LR PHASE** zu
  **SPREAD** (die Stimmen im Panorama verteilt).
- **SHIFT** (blinkt): die zweiten Funktionen in den dunklen Feldern – PW → DRIFT, MIX → PAN, A → AH, D → DH, LR PHASE →
  SPREAD, DETUNE → PERF DETUNE, MODE → U. SIZE, RANGE → SWING, MOD AMOUNT → FINE ADJ, OCT-Schalter → Transponieren,
  **SHIFT + MANUAL UPPER/LOWER**: der INIT PATCH in diese Schicht.
- **Die 16 Wahltasten** (1–8, A–H):
  - **PERF:** 1–8 die Performance, A–H die Bank.
  - **PATCH:** lädt die UPPER-Schicht einer Performance in die gewählte Schicht (A–H die Bank) – so kombiniert man
    zwei Klänge.
  - **MOD ASSIGN:** 1–8 eine Quelle (DDS 2, LFO 2, ENV 1, VEL, AT, EXPR, RIBN, NOTE), A–H ein Ziel; **MOD AMOUNT**
    dreht die Stärke (die LEDs zeigen sie von −100 % bis +100 %). Mit gewählter Quelle einen Fader bewegen: eine
    direkte Zuweisung zu diesem Fader (bis zu sechs). **SHIFT + MOD ASSIGN** löscht.
  - **WAVE:** die 32 Alternativwellen von DDS 1 (Kanal A, nochmal WAVE: Kanal B; eine Taste zweimal: W17–W32). Hören
    kann man sie, wenn der WAVE-Schalter von DDS 1 ganz rechts steht; PWM/WAVE blendet von A nach B.
  - **Sequencer** (ARP ON, MODE auf SEQ): die 16 Tasten sind die Schritte, RANGE blättert die vier Seiten, **TRACK**
    wählt STEP, SLIDE, ACCENT, REST oder LENGTH. **SEQ REC** und dann Töne oder Akkorde spielen (jeder Schritt, wenn
    alle Tasten losgelassen sind). Eine Taste halten spielt die Sequenz, transponiert von C4 aus; mit HOLD läuft sie
    weiter. **SEQ REC + MOD ASSIGN** löscht die Sequenz.
- **Das Fenster oben links:** die Performance und was zuletzt bewegt wurde. Klick darauf: alle Performances nach Bänken,
  **SAVE PERFORMANCE…** (eigene Presets in Dokumente/SUPER GEMEIN/Presets) und die Qualität (ECO, HIGH, ULTRA).
  PREV / NEXT darunter.
- **Spielen:** MIDI aus der DAW oder vom Keyboard, der **Bender** (seitlich: Tonhöhe und Filter mit den Fadern DDS / VCF, nach oben
  schieben: LFO 2), das **Ribbon** (biegt gehaltene Töne von da, wo der Finger aufsetzt). Die Schalter UPPER / LOWER /
  BOTH neben PORTAMENTO und unter DEST wählen, für welche Schicht diese Regler gelten.
- **Regler:** ziehen (Shift: fein), Doppelklick: Grundwert, Mausrad. **Rechtsklick:** das Menü der DAW für diesen
  Parameter (MIDI Learn, Automation …). **CC 74** verschiebt den LPF beider Schichten um die Faderstellung herum,
  **CC 69** ist DELAY FREEZE, Poly-Aftertouch wird verstanden.

**CHIMERA** (die Leiste unten, ab 0.2.0): der Monster-Modus. Der Knopf **WAKE** schaltet ihn ein (er leuchtet
cyan); ausgeschaltet klingt der Synth genau wie vorher, und die Regler der Leiste sind abgedunkelt.
- **TWINS:** **U>L FM** – die UPPER-Schicht bewegt das Filter der LOWER-Schicht. **RING** – beide Schichten
  ringmoduliert. **MORPH** – die Regler der UPPER-Schicht gleiten zu denen der LOWER-Schicht (halb: ein dritter Klang).
- **SCAN:** fährt DDS 1 durch die 32 Alternativwellen (der WAVE-Schalter von DDS 1 ganz rechts), **SCAN LFO** bewegt
  das von selbst.
- **FILTER:** **MODE** LP4 / LP2 / BP / HP, **FOLD** faltet die Welle vor dem Filter.
- **DIRT:** Band-Sättigung, **CRUSH:** weniger Bits und Abtastrate.
- **SPACE:** Hall (**PLATE**, **HALL**, **SHIMMER** mit Oktaven im Nachhall), **SIZE**, **MIX**, und **PING-PONG** für
  das Delay.
- **PLAY** (gilt auch ohne CHIMERA): **RIB HOLD** – das Ribbon hält die Tonhöhe, wenn man loslässt. **MPE** – für
  MPE-Controller (Roli, Linnstrument, Osmose …): jede Note ihre eigene Tonhöhe (±48 Halbtöne), ihr Druck und ihr
  Slide (CC 74 öffnet das Filter dieser einen Note).

**Section zoom:** click a section's name (every section has one: LFO 1, DDS MODULATOR, OSCILLATORS, MIXER, VCF, VCA,
ENVELOPES, DLY, CHORUS, HOLD, KEYBOARD, LAYER, VOICE ASSIGN, ARPEGGIATOR / SEQUENCER, MOD ASSIGN, LFO 2, PORTAMENTO,
DELAY, LIGHT, and in CHIMERA its name, TWINS, SCAN, FILTER, DIRT, SPACE, PLAY) and that section fills the middle of the
window, sharp and fully playable. The X, ESC, a click beside it or on its name again brings the whole panel back.

## Building

    cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release

JUCE 8 comes from GitHub (or `-DSG_JUCE_DIR=/path/to/JUCE`). The engine (`dsp/`) is plain C; its tests:

    cd tests && mkdir -p out && cc -O2 -o demo demo.c ../dsp/gemein.c ../dsp/params.c ../dsp/params_data.c ../dsp/presets.c -lm && ./demo

## License

MPL-2.0. SUPER GEMEIN is an independent tribute; the Super Gemini is a product of UDO Audio, who have nothing to do
with this plugin.
