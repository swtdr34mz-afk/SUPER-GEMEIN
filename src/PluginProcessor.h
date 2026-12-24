/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* SUPER GEMEIN as a plugin (VST3, AU on the Mac, LV2 and VST3 on Linux) and a standalone app: the engine
 * (dsp/gemein.h), its parameters for the host (automation, MIDI learn through the host, saved with the project), the
 * factory performances as the host's programs, MIDI in, the panel's keyboard, bender and ribbon, the sequences (saved
 * with the project and the user's presets). */
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../common/SwtdSlide.h"
#include <atomic>
#include <memory>
#include <vector>
#include "gemein.h"
#include "SwtdMidiLearn.h"
#include "presets.h"

class SgProcessor : public juce::AudioProcessor, public swtd::MidiLearnHost
{
public:
    swtd::MpeSlide slideSet;                     /* MPE slide: UP ONLY / AROUND KNOB / OFF, its depth (saved with the project) */
    swtd::MidiLearn midiLearn;                   /* the plugin's own MIDI learn (saved with the project) */
    swtd::MidiLearn &getMidiLearn() override { return midiLearn; }
    SgProcessor();
    ~SgProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SUPER-GEMEIN"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    bool supportsMPE() const override { return true; }
    double getTailLengthSeconds() const override { return 12.0; }

    /* the host sees the factory patches only: its program list keeps its length when the user writes a patch
       (a longer list than the host knows made it pull the patch back to the last factory one) */
    int getNumPrograms() override { return SG_NPRESETS; }
    int getCurrentProgram() override { return program < SG_NPRESETS ? program : hostProgram; }
    void setCurrentProgram(int index) override;
    /* all patches, the user's too (the panel's list) */
    int numPatches() const { return SG_NPRESETS + (int)userPresets.size(); }
    int currentPatch() const { return program; }
    juce::String patchName(int index) { return getProgramName(index); }
    void loadPatch(int index);
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}

    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    /* the user's own performances (SAVE): files in Documents/SUPER GEMEIN/Presets, after the factory ones */
    struct UserPreset { juce::String name; std::vector<float> v; sg_seq_t seq[2]; };
    std::vector<UserPreset> userPresets;
    std::vector<juce::String> userCategories;   /* the subfolder each one is in ("" = none) */
    static juce::File presetFolder();
    void loadUserPresets();
    void keepLegacyBank();
    int savePreset(const juce::String &name);
    /* PATCH: one layer of a performance into the layer being edited; MANUAL + SHIFT: the INIT PATCH into a layer */
    void loadPatch(int program, int intoLayer);
    void initPatch(int layer);

    juce::AudioProcessorValueTreeState apvts;
    static juce::String paramId(int i) { return "p" + juce::String(i); }
    juce::RangedAudioParameter *param(int i) const { return params[(size_t)i]; }
    float value(int i) const { auto *p = params[(size_t)i]; return p->convertFrom0to1(p->getValue()); }
    void setValue(int i, float v);

    /* the sequences: what the panel shows (kept by the audio thread), the panel's edits queued for it */
    enum SeqOp { SEQ_FLAG, SEQ_LENGTH, SEQ_REC, SEQ_CLEAR, SEQ_LOAD };
    void seqEdit(int layer, SeqOp op, int step = 0, int value = 0, const sg_seq_t *whole = nullptr);
    sg_seq_t seqShown(int layer);
    std::atomic<int> seqRecStep[2], seqPlayStep[2];

    std::atomic<int> panicRequest{0}, clearFx{0};
    std::atomic<float> uiScale{0.62f};       /* the window's size (the panel's scale), saved with the project */
    static float lastScale();
    static void rememberScale(float s);
    static double setting(const char *name, double def);   /* (the panel's own settings, for every project) */
    static void remember(const std::vector<std::pair<const char *, double>> &values);
    static bool lastHQ();                    /* the panel's graphics: HQ (every part its own, finer) or SQ (lighter) */
    static void rememberHQ(bool hq);
    juce::MidiKeyboardState keyboardState;
    /* the panel's bender (sideways, pushed up) and ribbon */
    std::atomic<float> uiBend{0.0f}, uiPush{0.0f}, uiRibbonPos{0.0f};
    std::atomic<int> uiBendMoved{0}, uiRibbonTouched{0};

    /* for the panel (written each block) */
    std::atomic<float> env1[2], lfo1[2], lfo2[2], dly[2], meter[2];
    std::atomic<float> tempo{120.0f};

private:
    sg_t *engine = nullptr;
    std::vector<juce::RangedAudioParameter *> params;
    std::vector<std::atomic<float> *> raw;
    float sent[SG_NPARAM];
    int mpeNote[17] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    bool mpeAuto = false; float mpeRange = 48.0f; int heldOn[17] = {};
    int rpnMsb[17] = { 127,127,127,127,127,127,127,127,127,127,127,127,127,127,127,127,127 }, rpnLsb[17] = { 127,127,127,127,127,127,127,127,127,127,127,127,127,127,127,127,127 };
    float mpeBend[17] = {}, mpeSlide[17] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
    int program = 0, hostProgram = 0;
    juce::CriticalSection stateLock;
    juce::SpinLock seqLock;
    sg_seq_t shown[2];
    struct SeqCmd { int layer, op, step, value; sg_seq_t whole; };
    std::vector<SeqCmd> seqCmds;
    std::shared_ptr<void> ui;   /* (the panel's art, held while the plugin is loaded: see UiResources) */
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleMidi(const juce::MidiMessage &m);
    void sendParams(bool all);
    void applySeqCmds();
    static juce::String seqToText(const sg_seq_t &s);
    static void seqFromText(const juce::String &t, sg_seq_t &s);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SgProcessor)
};
