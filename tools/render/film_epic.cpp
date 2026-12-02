/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The epic clip (0.4.0): about 30 seconds at 72 BPM, D minor to D major. Strings and a bass from the filmed panel
 * (SPLIT: OCTAVE BASS below, HALO STRINGS above), a brass horn melody from a second instance; CHIMERA wakes for the
 * last chords, the hall and then the shimmer. Was: "a day", about 77 seconds at 70 BPM. Night, a few glass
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
constexpr double BPM = 72.0, FPS = 30.0, SR = 48000.0;
constexpr double BEATS = 36.0;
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

    SgProcessor proc, horn;
    for (auto *p : { &proc, &horn }) { p->setPlayConfigDetails(0, 2, SR, SPF); p->prepareToPlay(SR, SPF); p->setNonRealtime(true); }
    auto U = [](int p) { return PU(p); };
    auto Lo = [](int p) { return PL(p); };
    /* the panel: HALO STRINGS above the split, OCTAVE BASS below it (C3) */
    proc.setCurrentProgram(3);
    proc.loadPatch(27, 1);
    proc.setValue(P_KEYMODE, (float)KM_SPLIT);
    proc.setValue(P_SPLIT, (48.0f - 24.0f) / 72.0f);
    proc.setValue(P_TEMPO, (float)((BPM - 30.0) / 270.0));
    proc.setValue(U(MP_V_BIN), 1.0f);
    proc.setValue(U(MP_L2_DDS), 0.025f);          /* (a breath of vibrato, not a wobble) */
    proc.setValue(U(MP_CH2), 1.0f);               /* (the ensemble: both choruses, wide) */
    proc.setValue(U(MP_SUPER), (float)SU_ON);
    proc.setValue(Lo(MP_V_BIN), 1.0f);
    proc.setValue(Lo(MP_CH1), 1.0f);
    proc.setValue(P_LAYER, 0.0f);
    proc.setValue(P_CHIMERA, 1.0f);
    proc.setValue(P_REV, (float)RV_HALL);
    proc.setValue(P_REVSIZE, 0.78f);
    proc.setValue(P_REVMIX, 0.16f);
    /* the horn: SUPER BRASS, a hall of its own */
    horn.setCurrentProgram(15);
    horn.setValue(P_CHIMERA, 1.0f);
    horn.setValue(P_REV, (float)RV_HALL);
    horn.setValue(P_REVSIZE, 0.8f);
    horn.setValue(P_REVMIX, 0.26f);
    horn.setValue(PU(MP_L2_DDS), 0.035f);
    horn.setValue(PU(MP_L2_DELAY), 0.55f);         /* (the vibrato comes late in a long note, as a player's) */
    horn.setValue(PU(MP_V_BIN), 1.0f);

    /* ---- the notes: Dm9 | Bbmaj7 | F | C | Gm | Bb | Asus4-A | D (held): an original piece */
    std::vector<Note> strings, horns;
    auto chord = [&](double at, double len, std::initializer_list<int> ns, int vel) {
        for (int n : ns) strings.push_back({ at, len, n, vel });
        int lo = *ns.begin(); strings.push_back({ at, len, lo + 7, vel });   /* (a fifth in the low middle: body) */
    };
    auto bass = [&](double at, double len, int n, int vel) { strings.push_back({ at, len, n, vel }); };
    auto mel = [&](double at, double len, int n, int vel) { horns.push_back({ at, len, n, vel }); };
    chord(0, 3.95, { 50, 57, 64, 65 }, 64);       bass(0, 3.95, 38, 90);
    chord(4, 3.95, { 50, 57, 62, 65, 70 }, 70);   bass(4, 3.95, 34, 92);
    chord(8, 3.95, { 53, 57, 60, 65, 69 }, 78);   bass(8, 3.95, 41, 96);
    chord(12, 3.95, { 52, 55, 60, 64, 67 }, 84);  bass(12, 3.95, 36, 98);
    chord(16, 3.95, { 50, 55, 58, 62, 67 }, 92);
    chord(20, 3.95, { 50, 53, 58, 62, 65, 70 }, 98);
    chord(24, 1.95, { 50, 52, 57, 62, 64, 69 }, 104);
    chord(26, 1.95, { 49, 52, 57, 61, 64, 69 }, 110);
    chord(28, 8.0, { 50, 54, 57, 62, 64, 66, 69 }, 116);
    /* the roots in the low middle (above the split): the body of the sound */
    strings.push_back({ 0, 3.95, 50, 96 });
    strings.push_back({ 4, 3.95, 58, 96 });
    strings.push_back({ 8, 3.95, 53, 96 });
    strings.push_back({ 12, 3.95, 48, 96 });
    strings.push_back({ 16, 3.95, 55, 96 });
    strings.push_back({ 20, 3.95, 58, 96 });
    strings.push_back({ 24, 1.95, 57, 96 });
    strings.push_back({ 26, 1.95, 57, 96 });
    strings.push_back({ 28, 8.0, 50, 96 });
    /* the bass drives from the Gm on: quarter notes, then the octave on the dominant */
    for (int b = 16; b < 20; b++) bass(b, 0.9, 31, 100 + (b % 2) * 12);
    for (int b = 20; b < 24; b++) bass(b, 0.9, 34, 102 + (b % 2) * 12);
    for (int b = 24; b < 28; b++) bass(b, 0.9, b % 2 ? 45 : 33, 108 + (b % 2) * 10);
    bass(28, 8.0, 38, 124);
    /* the horn call */
    mel(8.0, 1.0, 69, 92); mel(9.0, 2.0, 74, 100); mel(11.0, 0.5, 76, 96); mel(11.5, 0.5, 77, 98);
    mel(12.0, 1.5, 76, 102); mel(13.5, 0.5, 72, 94); mel(14.0, 2.0, 67, 96);
    mel(16.0, 1.0, 67, 100); mel(17.0, 1.0, 70, 104); mel(18.0, 2.0, 74, 110);
    mel(20.0, 1.5, 77, 114); mel(21.5, 0.5, 76, 106); mel(22.0, 1.0, 74, 108); mel(23.0, 1.0, 72, 104);
    mel(24.0, 2.0, 76, 116); mel(26.0, 1.0, 73, 112); mel(27.0, 1.0, 76, 118);
    mel(28.0, 2.0, 78, 124); mel(30.0, 6.0, 81, 127);

    /* ---- the hands on the panel: the strings' filter and level open with the piece, the layer switched (the caps
            turn cyan for the bass), CHIMERA's hall grows and turns to shimmer for the D major */
    auto play = [&](double t) {
        proc.setValue(U(MP_LPF), ramp(t, 0, 30, 0.58f, 0.86f));
        proc.setValue(U(MP_VCA_LEVEL), t < 28 ? ramp(t, 0, 26, 0.66f, 0.84f) : ramp(t, 28, 30, 0.84f, 0.9f));
        proc.setValue(U(MP_DETUNE), ramp(t, 0, 20, 0.6f, 0.78f));
        proc.setValue(U(MP_L1_PHASE), 0.72f + 0.12f * swell(t, 12, 28, 0.0f, 1.0f));
        proc.setValue(U(MP_RES), 0.12f + swell(t, 18, 30, 0.0f, 0.14f));
        proc.setValue(U(MP_E2_A), ramp(t, 0, 10, 0.5f, 0.46f));
        proc.setValue(Lo(MP_LPF), t < 16 ? 0.5f : ramp(t, 16, 28, 0.5f, 0.68f));
        proc.setValue(Lo(MP_VCA_LEVEL), ramp(t, 14, 28, 0.5f, 0.6f));
        proc.setValue(Lo(MP_L1_PHASE), 0.6f);
        proc.setValue(P_LAYER, (t >= 10.5 && t < 13.5) || (t >= 16 && t < 22) ? 1.0f : 0.0f);
        proc.setValue(P_REVMIX, t < 24 ? ramp(t, 0, 24, 0.16f, 0.24f) : ramp(t, 24, 30, 0.24f, 0.36f));
        proc.setValue(P_REV, t >= 28 ? (float)RV_SHIMMER : (float)RV_HALL);
        horn.setValue(P_REV, t >= 28 ? (float)RV_SHIMMER : (float)RV_HALL);
        horn.setValue(PU(MP_LPF), ramp(t, 8, 30, 0.55f, 0.72f));
        proc.setValue(P_VOLUME, t < 33 ? 0.74f : ramp(t, 33, 36, 0.74f, 0.0f));
        horn.setValue(P_VOLUME, t < 33 ? 0.62f : ramp(t, 33, 36, 0.62f, 0.0f));
    };

    std::unique_ptr<SgEditor> ed(dynamic_cast<SgEditor *>(proc.createEditor()));
    ed->setSize(sg_ui::Panel::W, sg_ui::Panel::H);
    auto &panel = ed->getPanel();
    panel.setTransform({});
    sg_art::setHQ(true);
    {   /* the studio light, warm towards the end */
        auto l = sg_art::scene(0);
        panel.applyLight(l, true);
    }

    const int frames = (int)std::lround(BEATS * 60.0 / BPM * FPS);
    juce::AudioBuffer<float> all(2, frames * SPF), blk(2, SPF), blk2(2, SPF);
    juce::JPEGImageFormat jpg;
    jpg.setQuality(0.92f);
    const int IW = juce::jmax(1, (int)std::lround(sg_ui::Panel::W * scale)), IH = juce::jmax(1, (int)std::lround(sg_ui::Panel::H * scale));
    const double spb = SR * 60.0 / BPM;
    std::vector<bool> on(strings.size(), false), off(strings.size(), false), on2(horns.size(), false), off2(horns.size(), false);
    auto events = [&](std::vector<Note> &ns, std::vector<bool> &o, std::vector<bool> &x, double s0, juce::MidiBuffer &m) {
        for (size_t i = 0; i < ns.size(); i++) {
            double a = ns[i].at * spb - s0, b = (ns[i].at + ns[i].len) * spb - s0;
            if (!o[i] && a < SPF) { m.addEvent(juce::MidiMessage::noteOn(1, ns[i].note, (juce::uint8)ns[i].vel), juce::jlimit(0, SPF - 1, (int)a)); o[i] = true; }
            if (o[i] && !x[i] && b < SPF) { m.addEvent(juce::MidiMessage::noteOff(1, ns[i].note), juce::jlimit(0, SPF - 1, (int)b)); x[i] = true; }
        }
    };
    for (int f = 0; f < frames; f++) {
        const double t0 = f * BPM / 60.0 / FPS, s0 = (double)f * SPF;
        play(t0);
        { static int lastLayer = -1; int ly = proc.value(P_LAYER) > 0.5f ? 1 : 0; if (ly != lastLayer) { panel.retone(); lastLayer = ly; } }
        juce::MidiBuffer m, m2;
        events(strings, on, off, s0, m);
        events(horns, on2, off2, s0, m2);
        blk.clear(); blk2.clear();
        proc.processBlock(blk, m);
        horn.processBlock(blk2, m2);
        for (int c = 0; c < 2; c++) { all.copyFrom(c, f * SPF, blk, c, 0, SPF); all.addFrom(c, f * SPF, blk2, c, 0, SPF, 0.85f); }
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
