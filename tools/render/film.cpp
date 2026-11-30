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

    /* ---- the performance: GEMEIN PAD's binaural super-saw pad above, VOX ANGELS' airy choir below (an octave or two
            up, split at G3): soft voices, never a pluck; the lower layer's arpeggio a slow, breathing pulse */
    proc.setCurrentProgram(0);
    proc.loadPatch(5, 1);                                          /* (VOX ANGELS into LOWER) */
    proc.setValue(P_KEYMODE, (float)KM_SPLIT);
    proc.setValue(P_SPLIT, (55.0f - 24.0f) / 72.0f);
    proc.setValue(P_TEMPO, (float)((BPM - 30.0) / 270.0));
    proc.setValue(Lo(MP_A_MODE), (float)AM_UD);
    proc.setValue(Lo(MP_A_RANGE), 1.0f);
    proc.setValue(Lo(MP_A_SYNC), 0.0f);
    proc.setValue(Lo(MP_A_ON), 0.0f);
    proc.setValue(Lo(MP_DL_SEND), 0.5f);
    proc.setValue(Lo(MP_DL_TIME), 0.82f);
    proc.setValue(Lo(MP_CH1), 1.0f);
    proc.setValue(Lo(MP_V_BIN), 1.0f);
    proc.setValue(U(MP_HPF), 0.3f);
    proc.setValue(U(MP_D2_RANGE), (float)R2_8);
    proc.setValue(U(MP_DL_SEND), 0.4f);
    proc.setValue(P_SEL_DEST, (float)SL_UPPER);
    proc.setValue(P_LAYER, 0.0f);

    /* ---- the notes (an original piece in D: Dmaj9, Bm11, Gmaj7#11, A6/9, Em7, Cmaj7#11, Gmaj9, Asus4 - A, Dmaj9) */
    std::vector<Note> notes;
    auto chord = [&](double at, double len, std::initializer_list<int> ns, int vel) { for (int n : ns) notes.push_back({ at, len, n, vel }); };
    auto voice = [&](double at, double len, int n, int vel) { notes.push_back({ at, len, n, vel }); };
    /* night: a choir, far away (below the split: it sounds an octave or two up) */
    voice(0.0, 3.6, 45, 100); voice(2.0, 4.0, 50, 104); voice(4.0, 3.8, 54, 110); voice(6.2, 1.8, 52, 100);
    /* the pad */
    chord(8.0, 7.95, { 62, 66, 69, 73, 76 }, 70);
    chord(16.0, 7.95, { 59, 62, 64, 66, 69 }, 82);
    chord(24.0, 7.95, { 55, 59, 62, 66, 73 }, 90);
    chord(32.0, 7.95, { 57, 61, 64, 66, 71 }, 96);
    chord(40.0, 7.95, { 59, 62, 64, 67, 71 }, 104);
    chord(48.0, 7.95, { 55, 60, 64, 66, 71 }, 118);
    chord(56.0, 7.95, { 55, 59, 62, 66, 69 }, 100);
    chord(64.0, 3.95, { 57, 62, 64, 69, 71 }, 84);
    chord(68.0, 3.95, { 57, 61, 64, 69, 71 }, 78);
    chord(72.0, 12.0, { 62, 64, 66, 69, 73 }, 76);
    /* dawn: the choir answers the pad */
    voice(9.0, 3.0, 50, 70); voice(12.0, 3.8, 54, 76); voice(17.0, 2.9, 52, 76); voice(20.0, 3.8, 50, 80);
    /* day: the arpeggio, slow and breathing (held chords, the arpeggiator plays them) */
    chord(24.0, 7.9, { 43, 47, 50, 54 }, 84);
    chord(32.0, 7.9, { 45, 49, 52, 54 }, 90);
    /* evening: the melody, sung legato */
    voice(40.0, 1.5, 47, 96); voice(41.5, 0.5, 50, 90); voice(42.0, 2.0, 52, 104); voice(44.0, 1.0, 54, 100); voice(45.0, 1.0, 52, 96);
    voice(46.0, 2.0, 47, 98);
    voice(48.0, 1.0, 48, 104); voice(49.0, 1.0, 52, 108); voice(50.0, 1.5, 54, 120); voice(51.5, 0.5, 52, 104); voice(52.0, 2.0, 47, 110);
    voice(54.0, 2.0, 50, 104);
    voice(56.0, 1.0, 43, 98); voice(57.0, 1.0, 47, 94); voice(58.0, 1.0, 50, 98); voice(59.0, 1.0, 54, 104); voice(60.0, 3.0, 52, 96);
    voice(63.0, 1.0, 50, 84);
    /* the arpeggio again, frozen in the delay as the night falls */
    chord(64.0, 6.9, { 45, 50, 52, 54 }, 80);
    voice(73.0, 3.0, 50, 70); voice(76.0, 3.0, 45, 64); voice(79.0, 4.0, 54, 62);

    /* ---- the knobs, faders and switches, as a player would move them (beat t): always something in the shot
            moving, and the music's dynamics on the faders - the night soft, the evening at its fullest, the night again */
    auto wob = [](double t, double rate, double ph) { return (float)std::sin(t * rate * 6.2831853 / 4.0 + ph); };   /* (a slow hand) */
    auto play = [&](double t) {
        /* the dynamics: the layers' levels (the ENV LEVEL faders) */
        float up = t < 8 ? 0.0f : t < 16 ? ramp(t, 8, 15, 0.30f, 0.48f) : t < 40 ? ramp(t, 16, 38, 0.48f, 0.56f)
                 : t < 56 ? swell(t, 40, 60, 0.56f, 0.74f) : t < 72 ? ramp(t, 58, 70, 0.62f, 0.46f) : ramp(t, 72, 84, 0.5f, 0.38f);
        float lo = t < 8 ? ramp(t, 0, 6, 0.9f, 1.0f) : t < 24 ? 0.66f : t < 40 ? ramp(t, 24, 36, 0.58f, 0.7f)
                 : t < 64 ? swell(t, 40, 62, 0.74f, 0.92f) : t < 72 ? 0.66f : ramp(t, 72, 84, 0.66f, 0.5f);
        proc.setValue(U(MP_VCA_LEVEL), up);
        proc.setValue(Lo(MP_VCA_LEVEL), lo);
        /* the upper layer: its filter opens with the day, wide in the evening, closes into the night */
        float lpf = t < 16 ? ramp(t, 6, 16, 0.38f, 0.58f) : t < 40 ? 0.58f + 0.04f * wob(t, 0.5, 0.0) : t < 64 ? swell(t, 40, 60, 0.6f, 0.8f)
                  : ramp(t, 62, 82, 0.62f, 0.44f);
        proc.setValue(U(MP_LPF), lpf);
        proc.setValue(U(MP_RES), 0.14f + 0.1f * std::max(0.0f, wob(t, 0.35, 1.0)) + (t > 44 && t < 60 ? swell(t, 44, 60, 0.0f, 0.18f) : 0.0f));
        proc.setValue(U(MP_F_ENV), 0.32f + 0.08f * wob(t, 0.3, 2.0));
        proc.setValue(U(MP_F_LFO1), t < 24 ? ramp(t, 10, 22, 0.0f, 0.1f) : 0.1f + 0.08f * (0.5f + 0.5f * wob(t, 0.4, 0.5)));
        proc.setValue(U(MP_DETUNE), t < 16 ? 0.5f : swell(t, 16, 26, 0.5f, 0.76f) + (t > 44 && t < 60 ? swell(t, 44, 60, 0.0f, 0.12f) : 0.0f));
        proc.setValue(U(MP_MIX), 0.3f + 0.12f * (0.5f + 0.5f * wob(t, 0.45, 3.0)));
        proc.setValue(U(MP_PWM), 0.25f + 0.2f * (0.5f + 0.5f * wob(t, 0.6, 1.5)));
        proc.setValue(U(MP_L1_RATE), 0.25f + 0.1f * wob(t, 0.3, 0.7));
        proc.setValue(U(MP_L1_PHASE), 0.42f + 0.12f * wob(t, 0.25, 2.2));
        proc.setValue(U(MP_L1_DELAY), 0.3f + 0.15f * wob(t, 0.2, 4.0));
        proc.setValue(U(MP_HPF), 0.3f + 0.06f * wob(t, 0.33, 5.0));
        proc.setValue(U(MP_E2_A), 0.62f + 0.06f * wob(t, 0.27, 0.3));
        proc.setValue(U(MP_E2_R), 0.78f + 0.06f * wob(t, 0.31, 1.3));
        proc.setValue(U(MP_E1_D), 0.74f + 0.06f * wob(t, 0.29, 2.3));
        proc.setValue(U(MP_DL_SEND), 0.36f + 0.1f * (0.5f + 0.5f * wob(t, 0.22, 0.9)));
        proc.setValue(U(MP_CH2), t >= 40 && t < 64 ? 1.0f : 0.0f);
        /* the lower layer: the choir brighter as the day comes, its envelope shorter for the arpeggio (a breath, not a pluck) */
        proc.setValue(Lo(MP_LPF), t < 24 ? ramp(t, 0, 20, 0.72f, 0.66f) : t < 40 ? swell(t, 24, 40, 0.6f, 0.72f) : t < 64 ? swell(t, 40, 64, 0.62f, 0.74f) : ramp(t, 64, 80, 0.62f, 0.52f));
        bool arp = (t >= 23.9 && t < 39.9) || (t >= 63.9 && t < 70.9);
        proc.setValue(Lo(MP_A_ON), arp ? 1.0f : 0.0f);
        proc.setValue(Lo(MP_A_DIV), t < 32 ? (float)CD_8 : (float)CD_16);
        proc.setValue(Lo(MP_OCTAVE), arp ? 3.0f : 4.0f);
        proc.setValue(Lo(MP_E2_A), t < 22 ? 0.42f + 0.18f * (float)std::min(1.0, t / 22.0) : t < 40 ? ramp(t, 22, 26, 0.6f, 0.38f) : t < 62 ? ramp(t, 38, 42, 0.38f, 0.52f) : ramp(t, 62, 66, 0.52f, 0.4f));
        proc.setValue(Lo(MP_E2_D), 0.7f + 0.05f * wob(t, 0.3, 1.1));
        proc.setValue(Lo(MP_E2_S), 0.86f + 0.06f * wob(t, 0.26, 2.6));
        proc.setValue(Lo(MP_E2_R), t < 40 ? 0.72f : 0.8f);
        proc.setValue(Lo(MP_PWM), 0.6f + 0.35f * (0.5f + 0.5f * wob(t, 0.35, 0.4)));          /* (VOX A to VOX O) */
        proc.setValue(Lo(MP_L1_RATE), 0.26f + 0.08f * wob(t, 0.28, 3.3));
        proc.setValue(Lo(MP_L1_PHASE), 0.5f + 0.15f * wob(t, 0.22, 1.7));
        proc.setValue(Lo(MP_DETUNE), 0.3f + 0.12f * (0.5f + 0.5f * wob(t, 0.3, 2.9)));
        proc.setValue(Lo(MP_PAN), 0.5f + 0.12f * wob(t, 0.2, 0.0));
        proc.setValue(Lo(MP_DL_FB), t < 56 ? 0.45f + 0.06f * wob(t, 0.25, 0.6) : ramp(t, 56, 66, 0.48f, 0.64f));
        proc.setValue(Lo(MP_DL_SEND), 0.45f + 0.1f * (0.5f + 0.5f * wob(t, 0.3, 1.9)));
        proc.setValue(Lo(MP_CH2), t >= 32 && t < 72 ? 1.0f : 0.0f);
        /* LFO 2 (the performance section) breathing */
        proc.setValue(U(MP_L2_RATE), 0.45f + 0.12f * wob(t, 0.3, 0.2));
        proc.setValue(U(MP_L2_DELAY), 0.3f + 0.2f * (0.5f + 0.5f * wob(t, 0.25, 1.0)));
        proc.setValue(U(MP_L2_VCF), 0.08f + 0.06f * (0.5f + 0.5f * wob(t, 0.33, 2.0)));
        proc.setValue(P_LAYER, t >= 24 && t < 76 ? 1.0f : 0.0f);
        proc.setValue(P_VOLUME, t < 84 ? 0.72f : ramp(t, 84, 90, 0.72f, 0.0f));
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
