/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The demo film, played and filmed by the plugin itself: "a day", about 77 seconds at 70 BPM. Night, a few glass
 * bells; the dawn and a binaural pad; the day and a shimmering arpeggio; the evening, a slow bell melody, the lamp
 * dragged across the panel; the night falls, the delay frozen, the LEDs glowing. Every frame of the panel drawn as
 * the plugin draws it (the knobs, the faders, the LEDs, the light), and its sound (one original piece).
 *   sg_film OUTDIR [scale]     -> OUTDIR/f00000.jpg ..., OUTDIR/audio.wav                                    */
#include "../../src/PluginEditor.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

namespace {
constexpr double BPM = 70.0, FPS = 30.0, SR = 48000.0;
constexpr double BEATS = 90.0;
constexpr int SPF = (int)(SR / FPS);
float sstep(float a, float b, float x) { float t = juce::jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
/* from a to b between beats t0 and t1 (eased) */
float ramp(double t, double t0, double t1, float a, float b) { return a + (b - a) * sstep((float)t0, (float)t1, (float)t); }
/* there and back: a to b at the middle, back to a by t1 */
float swell(double t, double t0, double t1, float a, float b)
{
    double m = 0.5 * (t0 + t1);
    return t < m ? ramp(t, t0, m, a, b) : ramp(t, m, t1, b, a);
}
struct Note { double at, len; int note, vel; };
} // namespace

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "film");
    const float scale = argc > 2 ? (float)std::atof(argv[2]) : 2.0f;
    out.createDirectory();

    SgProcessor proc;
    proc.setPlayConfigDetails(0, 2, SR, SPF);
    proc.prepareToPlay(SR, SPF);
    proc.setNonRealtime(true);
    auto U = [](int p) { return PU(p); };
    auto Lo = [](int p) { return PL(p); };

    /* ---- the performance: GEMEIN PAD's binaural super-saw pad above, CROSS BELL's glass below (two octaves up,
            split at G3), the lower layer's arpeggio and delay for the shimmer */
    proc.setCurrentProgram(0);
    proc.loadPatch(20, 1);                                         /* (CROSS BELL into LOWER) */
    proc.setValue(P_KEYMODE, (float)KM_SPLIT);
    proc.setValue(P_SPLIT, (55.0f - 24.0f) / 72.0f);
    proc.setValue(P_TEMPO, (float)((BPM - 30.0) / 270.0));
    proc.setValue(Lo(MP_OCTAVE), 4.0f);                            /* (+2 octaves) */
    proc.setValue(Lo(MP_A_MODE), (float)AM_UD);
    proc.setValue(Lo(MP_A_RANGE), 1.0f);
    proc.setValue(Lo(MP_A_DIV), (float)CD_16);
    proc.setValue(Lo(MP_A_SYNC), 0.0f);
    proc.setValue(Lo(MP_A_ON), 0.0f);
    proc.setValue(Lo(MP_DL_SEND), 0.55f);
    proc.setValue(Lo(MP_DL_TIME), 0.80f);
    proc.setValue(Lo(MP_DL_FB), 0.52f);
    proc.setValue(Lo(MP_CH1), 1.0f);
    proc.setValue(Lo(MP_VCA_LEVEL), 1.0f);
    proc.setValue(Lo(MP_V_BIN), 1.0f);
    proc.setValue(Lo(MP_L1_PHASE), 0.5f);
    proc.setValue(U(MP_VCA_LEVEL), 0.5f);
    proc.setValue(U(MP_HPF), 0.3f);
    proc.setValue(U(MP_D2_RANGE), (float)R2_8);
    proc.setValue(U(MP_DL_SEND), 0.4f);
    proc.setValue(P_VOLUME, 0.7f);
    proc.setValue(P_LAYER, 0.0f);

    /* ---- the notes (an original piece in D: Dmaj9, Bm11, Gmaj7#11, A6/9, Em7, Cmaj7#11, Gmaj9, Asus4 - A, Dmaj9) */
    std::vector<Note> notes;
    auto chord = [&](double at, double len, std::initializer_list<int> ns, int vel) { for (int n : ns) notes.push_back({ at, len, n, vel }); };
    auto bell = [&](double at, double len, int n, int vel) { notes.push_back({ at, len, n, juce::jmin(124, vel + 36) }); };
    /* night: the first bells (they sound two octaves up) */
    bell(0.5, 0.6, 45, 70); bell(2.0, 0.6, 52, 62); bell(3.5, 0.6, 54, 74); bell(5.0, 0.6, 49, 60); bell(6.0, 0.6, 50, 72);
    bell(7.25, 0.6, 45, 58);
    /* the pad */
    chord(8.0, 7.95, { 62, 66, 69, 73, 76 }, 84);
    chord(16.0, 7.95, { 59, 62, 64, 66, 69 }, 84);
    chord(24.0, 7.95, { 55, 59, 62, 66, 73 }, 86);
    chord(32.0, 7.95, { 57, 61, 64, 66, 71 }, 86);
    chord(40.0, 7.95, { 59, 62, 64, 67, 71 }, 84);
    chord(48.0, 7.95, { 55, 60, 64, 66, 71 }, 86);
    chord(56.0, 7.95, { 55, 59, 62, 66, 69 }, 86);
    chord(64.0, 3.95, { 57, 62, 64, 69, 71 }, 84);
    chord(68.0, 3.95, { 57, 61, 64, 69, 71 }, 84);
    chord(72.0, 12.0, { 62, 64, 66, 69, 73 }, 82);
    /* dawn: bells over the pad */
    bell(9.0, 0.6, 50, 60); bell(11.5, 0.6, 54, 64); bell(13.0, 0.6, 52, 58); bell(15.0, 0.6, 45, 62);
    bell(17.0, 0.6, 47, 60); bell(19.5, 0.6, 54, 66); bell(21.0, 0.6, 50, 58); bell(23.0, 0.6, 52, 62);
    /* day: the arpeggio (held chords, the arpeggiator plays them) */
    chord(24.0, 7.9, { 43, 47, 50, 54 }, 72);
    chord(32.0, 7.9, { 45, 49, 52, 54 }, 74);
    /* evening: the melody */
    bell(40.0, 1.4, 47, 78); bell(41.5, 0.45, 50, 66); bell(42.0, 1.9, 52, 80); bell(44.0, 0.9, 54, 72); bell(45.0, 0.9, 52, 68);
    bell(46.0, 1.9, 47, 74);
    bell(48.0, 0.9, 48, 76); bell(49.0, 0.9, 52, 70); bell(50.0, 1.4, 54, 82); bell(51.5, 0.45, 52, 66); bell(52.0, 1.9, 47, 74);
    bell(54.0, 1.9, 50, 70);
    bell(56.0, 0.9, 43, 74); bell(57.0, 0.9, 47, 70); bell(58.0, 0.9, 50, 76); bell(59.0, 0.9, 54, 80); bell(60.0, 2.9, 52, 78);
    bell(63.0, 0.9, 50, 66);
    /* the arpeggio again, frozen in the delay as the night falls */
    chord(64.0, 6.9, { 45, 50, 52, 54 }, 70);
    bell(73.0, 0.8, 50, 64); bell(76.0, 0.8, 45, 58); bell(79.0, 0.8, 54, 60);

    /* ---- the knobs and switches, as a player would move them (beat t) */
    auto play = [&](double t) {
        proc.setValue(U(MP_LPF), t < 16 ? ramp(t, 6, 16, 0.42f, 0.6f) : t < 40 ? 0.6f : t < 56 ? swell(t, 40, 56, 0.6f, 0.74f) : ramp(t, 64, 84, 0.6f, 0.5f));
        proc.setValue(U(MP_DETUNE), swell(t, 16, 24, 0.55f, 0.78f));
        proc.setValue(U(MP_RES), swell(t, 46, 56, 0.15f, 0.36f));
        proc.setValue(U(MP_MIX), swell(t, 32, 40, 0.3f, 0.52f));
        proc.setValue(U(MP_F_LFO1), t < 24 ? 0.0f : ramp(t, 24, 32, 0.0f, 0.18f));
        proc.setValue(Lo(MP_LPF), t < 24 ? 0.85f : t < 40 ? swell(t, 24, 40, 0.85f, 0.6f) : 0.85f);
        proc.setValue(Lo(MP_DL_FB), t < 56 ? 0.52f : ramp(t, 56, 64, 0.52f, 0.66f));
        proc.setValue(Lo(MP_PAN), swell(t, 28, 36, 0.5f, 0.62f));
        proc.setValue(Lo(MP_A_ON), (t >= 23.9 && t < 39.9) || (t >= 63.9 && t < 70.9) ? 1.0f : 0.0f);
        proc.setValue(Lo(MP_A_DIV), t < 28 ? (float)CD_8 : (float)CD_16);
        proc.setValue(Lo(MP_CH2), t >= 32 && t < 72 ? 1.0f : 0.0f);
        proc.setValue(U(MP_CH2), t >= 48 ? 1.0f : 0.0f);
        proc.setValue(P_LAYER, t >= 24 && t < 76 ? 1.0f : 0.0f);
        proc.setValue(P_VOLUME, t < 84 ? 0.7f : ramp(t, 84, 90, 0.7f, 0.0f));
    };

    /* ---- the light: night, dawn, day, the lamp dragged into the evening, the night again */
    std::unique_ptr<SgEditor> ed(dynamic_cast<SgEditor *>(proc.createEditor()));
    ed->setSize(sg_ui::Panel::W, sg_ui::Panel::H);
    auto &panel = ed->getPanel();
    panel.setTransform({});
    sg_art::setHQ(true);
    auto light = [&](double t, sg_art::Light &l, int &rerender, bool &drag, juce::Point<float> &dragAt) {
        rerender = -1;
        drag = false;
        if (t < 16) { l = sg_art::scene(4); l.u = -0.9f; l.v = -0.15f; l.hard = 0.4f; }
        else if (t < 54) { l = sg_art::scene(0); }
        else { l = sg_art::scene(2); }
        l.room = t < 16 ? ramp(t, 0, 14, 0.30f, 1.0f) : t < 48 ? 1.0f : t < 64 ? ramp(t, 48, 56, 1.0f, 0.78f) : ramp(t, 64, 78, 0.78f, 0.30f);
        l.warm = t < 16 ? ramp(t, 0, 14, 0.3f, -0.35f) : t < 48 ? ramp(t, 16, 40, -0.35f, 0.05f) : t < 64 ? ramp(t, 48, 54, 0.05f, 0.8f) : ramp(t, 64, 78, 0.8f, 0.35f);
        l.vignette = t < 16 ? ramp(t, 0, 14, 0.5f, 0.06f) : t < 48 ? 0.04f : t < 64 ? ramp(t, 48, 56, 0.04f, 0.32f) : ramp(t, 64, 78, 0.32f, 0.5f);
        if (t >= 48 && t < 54) {                                   /* the lamp dragged across the panel */
            drag = true;
            float k = sstep(48.5f, 53.5f, (float)t);
            dragAt = { -0.36f + (0.85f + 0.36f) * k, -0.45f + 0.1f * k - 0.25f * std::sin(k * 3.14159f) };
        }
        if (t >= 72) l.scene = 4;
    };
    int lastLamp = -1;

    const int frames = (int)std::lround(BEATS * 60.0 / BPM * FPS);
    juce::AudioBuffer<float> all(2, frames * SPF), blk(2, SPF);
    juce::JPEGImageFormat jpg;
    jpg.setQuality(0.92f);
    const int IW = juce::jmax(1, (int)std::lround(sg_ui::Panel::W * scale)), IH = juce::jmax(1, (int)std::lround(sg_ui::Panel::H * scale));
    const double spb = SR * 60.0 / BPM;                            /* samples a beat */
    std::vector<bool> on(notes.size(), false), off(notes.size(), false);
    bool frozen = false;
    for (int f = 0; f < frames; f++) {
        const double t0 = f * BPM / 60.0 / FPS, s0 = (double)f * SPF;
        play(t0);
        /* the light: the lamp drawn again where it moves (the room, its colour and the corners every frame) */
        sg_art::Light l;
        int rr; bool drag; juce::Point<float> dragAt;
        light(t0, l, rr, drag, dragAt);
        int lampKey = t0 < 16 ? 0 : t0 < 54 ? 1 : 2;
        if (lampKey != lastLamp) { panel.applyLight(l, true); lastLamp = lampKey; }
        else sg_art::setLight(l);
        panel.lampDragging = drag;
        panel.lampPreview = dragAt;
        /* the notes within this frame */
        juce::MidiBuffer m;
        for (size_t i = 0; i < notes.size(); i++) {
            double a = notes[i].at * spb - s0, b = (notes[i].at + notes[i].len) * spb - s0;
            if (!on[i] && a < SPF) { m.addEvent(juce::MidiMessage::noteOn(1, notes[i].note, (juce::uint8)notes[i].vel), juce::jlimit(0, SPF - 1, (int)a)); on[i] = true; }
            if (on[i] && !off[i] && b < SPF) { m.addEvent(juce::MidiMessage::noteOff(1, notes[i].note), juce::jlimit(0, SPF - 1, (int)b)); off[i] = true; }
        }
        bool wantFreeze = t0 >= 70.0 && t0 < 86.0;
        if (wantFreeze != frozen) { m.addEvent(juce::MidiMessage::controllerEvent(1, 69, wantFreeze ? 127 : 0), 0); frozen = wantFreeze; }
        blk.clear();
        proc.processBlock(blk, m);
        for (int c = 0; c < 2; c++) all.copyFrom(c, f * SPF, blk, c, 0, SPF);
        /* the picture (scale 0: the sound alone) */
        if (scale <= 0.0f) continue;
        juce::Image img(juce::Image::RGB, IW, IH, true);
        {
            juce::Graphics g(img);
            g.addTransform(juce::AffineTransform::scale(scale));
            panel.paintEntireComponent(g, true);
        }
        juce::File jf = out.getChildFile(juce::String::formatted("f%05d.jpg", f));
        jf.deleteFile();
        { juce::FileOutputStream os(jf); jpg.writeImageToStream(img, os); }
        if (f % 150 == 0) { std::printf("frame %d / %d (beat %.1f)\n", f, frames, t0); std::fflush(stdout); }
    }
    juce::File wf = out.getChildFile("audio.wav");
    wf.deleteFile();
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os(new juce::FileOutputStream(wf));
        auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(SR).withNumChannels(2).withBitsPerSample(24);
        auto w = wav.createWriterFor(os, opts);
        w->writeFromAudioSampleBuffer(all, 0, all.getNumSamples());
    }
    std::printf("%d frames, %.1f s\n", frames, frames / FPS);
    return 0;
}
