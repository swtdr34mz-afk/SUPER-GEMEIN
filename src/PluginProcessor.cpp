/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
#include "PluginProcessor.h"
#include "SwtdPresets.h"
#include "PluginEditor.h"
#include "SwtdWelcome.h"
#include <cmath>
#include "SwtdFolder.h"
#include "../common/SwtdReachXml.h"
#include "../dsp/EnvReach.h"

/* the ENV AMOUNT knobs: a project or a preset from before their longer reach is converted when it is read */
static bool isEnvAmount(const juce::String &id) { return id == SgProcessor::paramId(PU(MP_F_ENV)) || id == SgProcessor::paramId(PL(MP_F_ENV)); }

/* ------------------------------------------------------------------------------- parameters --- */
juce::String sgValueText(int i, float v)
{
    char t[48];
    sg_value_text(i, v, t, (int)sizeof t);
    return juce::String(t);
}

juce::AudioProcessorValueTreeState::ParameterLayout SgProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    std::vector<float> def((size_t)SG_NPARAM);
    sg_preset_values(-1, def.data());                   /* (the defaults: the INIT PATCH, what a double-click returns to) */
    for (int i = 0; i < SG_NPARAM; i++) {
        const sg_param_t *d = sg_param_info(i);
        juce::ParameterID id{ paramId(i), 1 };
        if (d->kind == PK_CHOICE) {
            juce::StringArray ch;
            for (int k = 0; k < d->count; k++) {
                char t[48];
                sg_value_text(i, (float)k, t, (int)sizeof t);
                ch.add(t);
            }
            layout.add(std::make_unique<juce::AudioParameterChoice>(id, d->name, ch, (int)def[(size_t)i]));
        } else if (d->kind == PK_SWITCH) {
            layout.add(std::make_unique<juce::AudioParameterChoice>(id, d->name, juce::StringArray{ "OFF", "ON" }, def[(size_t)i] > 0.5f ? 1 : 0));
        } else {
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                id, d->name, juce::NormalisableRange<float>(0.0f, 1.0f), def[(size_t)i],
                juce::AudioParameterFloatAttributes().withStringFromValueFunction([i](float v, int) { return sgValueText(i, v); })));
        }
    }
    /* VCM (not part of a sound: the instrument's own voice cards, for every sound; 0 = off) */
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{ "vcm", 1 }, "VCM", juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f,
                                                           juce::AudioParameterFloatAttributes().withLabel("%")));
    /* VOICE LIMIT (not part of a sound: kept with the project; at the end of the list, so older projects and automation stay) */
    layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{ "voice_limit", 1 }, "Voice Limit", 1, SG_VOICES, SG_VOICES,
                                                         juce::AudioParameterIntAttributes().withStringFromValueFunction(
                                                             [](int v, int) { return v >= SG_VOICES ? juce::String("Off") : juce::String(v); })));
    return layout;
}

SgProcessor::SgProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "SUPERGEMEIN", createLayout())
{
    for (int i = 0; i < SG_NPARAM; i++) {
        params.push_back(apvts.getParameter(paramId(i)));
        raw.push_back(apvts.getRawParameterValue(paramId(i)));
        sent[i] = -1.0f;
    }
    for (int m = 0; m < 2; m++) {
        env1[m].store(0); lfo1[m].store(0); lfo2[m].store(0); dly[m].store(0); meter[m].store(0);
        seqRecStep[m].store(-1); seqPlayStep[m].store(-1);
        sg_preset_seq(0, m, &shown[m]);
    }
    seqCmds.reserve(256);
    {   /* a new instance starts from the INIT PATCH */
        std::vector<float> v((size_t)SG_NPARAM);
        sg_preset_values(0, v.data());
        for (int i = 0; i < SG_NPARAM; i++) params[(size_t)i]->setValueNotifyingHost(params[(size_t)i]->convertTo0to1(v[(size_t)i]));
    }
    engine = sg_new(44100.0f);
    for (int m = 0; m < 2; m++) sg_seq_set(engine, m, &shown[m]);
    ui = std::make_shared<juce::SharedResourcePointer<sg_ui::UiResources>>();   /* (the panel drawn now, in the background) */
    uiScale.store(lastScale());
    keepLegacyBank();
    loadUserPresets();
}

static juce::File settingsFile()
{
    return swtd::folder::of("SUPER GEMEIN").getChildFile("settings.xml");
}
double SgProcessor::setting(const char *name, double def)
{
    if (auto xml = juce::XmlDocument::parse(settingsFile())) return xml->getDoubleAttribute(name, def);
    return def;
}
void SgProcessor::remember(const std::vector<std::pair<const char *, double>> &values)
{
    juce::XmlElement xml("SUPERGEMEIN");
    if (auto old = juce::XmlDocument::parse(settingsFile())) xml = *old;
    for (auto &v : values) xml.setAttribute(v.first, v.second);
    settingsFile().getParentDirectory().createDirectory();
    xml.writeTo(settingsFile());
}
bool SgProcessor::lastHQ()
{
    if (auto xml = juce::XmlDocument::parse(settingsFile()))
        return xml->getBoolAttribute("hqGraphics", true);
    return true;
}
void SgProcessor::rememberHQ(bool hq)
{
    juce::XmlElement xml("SUPERGEMEIN");
    if (auto old = juce::XmlDocument::parse(settingsFile())) xml = *old;
    xml.setAttribute("hqGraphics", hq);
    settingsFile().getParentDirectory().createDirectory();
    xml.writeTo(settingsFile());
}
float SgProcessor::lastScale()
{
    if (auto xml = juce::XmlDocument::parse(settingsFile()))
        return (float)juce::jlimit(0.35, 1.5, xml->getDoubleAttribute("uiScale", 0.56));
    return 0.56f;
}
void SgProcessor::rememberScale(float s)
{
    juce::XmlElement xml("GEMEINSETTINGS");
    if (auto old = juce::XmlDocument::parse(settingsFile())) xml = *old;
    xml.setAttribute("uiScale", (double)juce::jlimit(0.35f, 1.5f, s));
    settingsFile().getParentDirectory().createDirectory();
    xml.writeTo(settingsFile());
}

SgProcessor::~SgProcessor() { sg_free(engine); }

bool SgProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void SgProcessor::prepareToPlay(double sampleRate, int)
{
    const juce::ScopedLock sl(stateLock);
    sg_set_rate(engine, (float)sampleRate);
    for (int i = 0; i < SG_NPARAM; i++) sent[i] = -1.0f;
    sendParams(true);
    keyboardState.reset();
}

void SgProcessor::sendParams(bool all)
{
    /* CHIMERA's MORPH: the upper layer's knobs and faders on their way to the lower layer's (switches stay) */
    const float morph = raw[(size_t)P_CHIMERA]->load() > 0.5f ? raw[(size_t)P_MORPH]->load() : 0.0f;
    for (int i = 0; i < SG_NPARAM; i++) {
        float v = raw[(size_t)i]->load();
        if (morph > 0.0f && i < MP_COUNT && i < MP_MX0) {
            auto k = sg_param_info(i)->kind;
            if (k == PK_KNOB || k == PK_BIPOLAR) v += (raw[(size_t)PL(i)]->load() - v) * morph;
        }
        if (all || v != sent[i]) { sg_param(engine, i, v); sent[i] = v; }
    }
}

void SgProcessor::setValue(int i, float v)
{
    auto *p = params[(size_t)i];
    p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(0.0f, sg_param_max(i), v)));
}

/* ------------------------------------------------------------------------------- sequences --- */
static void applyOp(sg_seq_t &s, int op, int step, int value, const sg_seq_t &whole)
{
    switch (op) {
    case SgProcessor::SEQ_FLAG: if (step >= 0 && step < SG_SEQ_STEPS) s.flags[step] ^= (uint8_t)value; break;
    case SgProcessor::SEQ_LENGTH: s.length = (int8_t)juce::jlimit(1, SG_SEQ_STEPS, value); break;
    case SgProcessor::SEQ_CLEAR:
        memset(s.note, -1, sizeof s.note); memset(s.flags, 0, sizeof s.flags); s.length = 16;
        break;
    case SgProcessor::SEQ_LOAD: s = whole; break;
    default: break;
    }
}
void SgProcessor::seqEdit(int layer, SeqOp op, int step, int value, const sg_seq_t *whole)
{
    const juce::SpinLock::ScopedLockType l(seqLock);
    SeqCmd c{ layer & 1, (int)op, step, value, {} };
    if (whole) c.whole = *whole;
    if (op != SEQ_REC) applyOp(shown[layer & 1], op, step, value, c.whole);   /* (the panel sees it at once) */
    else seqRecStep[layer & 1].store(value);
    if (seqCmds.size() >= 256) seqCmds.erase(seqCmds.begin());
    seqCmds.push_back(c);
}
sg_seq_t SgProcessor::seqShown(int layer)
{
    const juce::SpinLock::ScopedLockType l(seqLock);
    return shown[layer & 1];
}
void SgProcessor::applySeqCmds()
{
    const juce::SpinLock::ScopedTryLockType l(seqLock);
    if (!l.isLocked()) return;
    for (auto &c : seqCmds) {
        if (c.op == SEQ_REC) { sg_seq_record(engine, c.layer, c.value); continue; }
        sg_seq_t s;
        sg_seq_get(engine, c.layer, &s);
        applyOp(s, c.op, c.step, c.value, c.whole);
        sg_seq_set(engine, c.layer, &s);
    }
    seqCmds.clear();
}

juce::String SgProcessor::seqToText(const sg_seq_t &s)
{
    juce::String t = juce::String((int)s.length);
    for (int i = 0; i < SG_SEQ_STEPS; i++) {
        t << ";" << (int)s.flags[i];
        for (int k = 0; k < SG_SEQ_NOTES; k++) if (s.note[i][k] >= 0) t << "," << (int)s.note[i][k];
    }
    return t;
}
void SgProcessor::seqFromText(const juce::String &t, sg_seq_t &s)
{
    memset(s.note, -1, sizeof s.note); memset(s.flags, 0, sizeof s.flags); s.length = 16;
    auto steps = juce::StringArray::fromTokens(t, ";", "");
    if (steps.isEmpty()) return;
    s.length = (int8_t)juce::jlimit(1, SG_SEQ_STEPS, steps[0].getIntValue());
    for (int i = 1; i < steps.size() && i <= SG_SEQ_STEPS; i++) {
        auto f = juce::StringArray::fromTokens(steps[i], ",", "");
        if (f.isEmpty()) continue;
        s.flags[i - 1] = (uint8_t)(f[0].getIntValue() & 7);
        for (int k = 1; k < f.size() && k <= SG_SEQ_NOTES; k++) s.note[i - 1][k - 1] = (int8_t)juce::jlimit(0, 127, f[k].getIntValue());
    }
}

/* ------------------------------------------------------------------------------------ MIDI --- */
void SgProcessor::handleMidi(const juce::MidiMessage &m)
{
    /* a learned CC comes first (the fixed CCs below skip it); an MPE note's own CCs stay the note's */
    if (midiLearn.handle(m, *this, false))
        return;
    /* MPE (lower zone): channel 1 the whole instrument's, 2..16 one note each - its bend (48 semitones or what the
       controller sends), its
       pressure, its slide (CC 74) */
    const int ch = m.getChannel();
    /* RPNs: 0 = a member channel's bend range (taken over from the controller), 6 = MPE on/off (MCM) */
    if (m.isController() && ch >= 1 && ch <= 16) {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc == 101) { rpnMsb[ch] = v; return; }
        if (cc == 100) { rpnLsb[ch] = v; return; }
        if (cc == 6 && rpnMsb[ch] == 0) {
            if (rpnLsb[ch] == 6 && ch == 1) { mpeAuto = v > 0; return; }
            if (rpnLsb[ch] == 0 && ch >= 2) { mpeRange = (float)juce::jlimit(1, 96, v); return; }
        }
    }
    /* no switch needed: notes held on two member channels at once mean an MPE controller */
    if (ch >= 2 && ch <= 16) {
        if (m.isNoteOn()) {
            for (int c = 2; c <= 16; c++) if (c != ch && heldOn[c] > 0) mpeAuto = true;
            heldOn[ch]++;
        } else if (m.isNoteOff() && heldOn[ch] > 0) heldOn[ch]--;
    }
    if ((mpeAuto || raw[(size_t)P_MPE]->load() > 0.5f) && ch >= 2 && ch <= 16) {
        if (m.isNoteOn()) {
            mpeNote[ch] = m.getNoteNumber();
            sg_note_bend(engine, mpeNote[ch], mpeBend[ch]);
            sg_note_slide(engine, mpeNote[ch], mpeSlide[ch]);
            sg_note_on(engine, m.getNoteNumber(), m.getFloatVelocity());
        } else if (m.isNoteOff()) {
            sg_note_off(engine, m.getNoteNumber());
            if (mpeNote[ch] == m.getNoteNumber()) mpeNote[ch] = -1;
        } else if (m.isPitchWheel()) {
            mpeBend[ch] = (float)(m.getPitchWheelValue() - 8192) / 8192.0f * mpeRange;
            if (mpeNote[ch] >= 0) sg_note_bend(engine, mpeNote[ch], mpeBend[ch]);
        } else if (m.isChannelPressure()) {
            if (mpeNote[ch] >= 0) sg_poly_pressure(engine, mpeNote[ch], (float)m.getChannelPressureValue() / 127.0f);
        } else if (m.isController() && m.getControllerNumber() == 74) {
            mpeSlide[ch] = slideSet.map((float)m.getControllerValue() / 127.0f);   /* (as MPE SLIDE says) */
            if (mpeNote[ch] >= 0) sg_note_slide(engine, mpeNote[ch], mpeSlide[ch]);
        } else if (m.isController() && (m.getControllerNumber() == 120 || m.getControllerNumber() == 123)) sg_all_off(engine);
        else if (m.isController() && m.getControllerNumber() == 64) sg_sustain(engine, m.getControllerValue() >= 64);
        else if (m.isController() && m.getControllerNumber() == 121) sg_sustain(engine, 0);
        return;
    }
    if (m.isNoteOn()) sg_note_on(engine, m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) sg_note_off(engine, m.getNoteNumber());
    else if (m.isPitchWheel()) sg_bend(engine, (float)(m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isChannelPressure()) sg_pressure(engine, (float)m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch()) sg_poly_pressure(engine, m.getNoteNumber(), (float)m.getAfterTouchValue() / 127.0f);
    else if (m.isController()) {
        int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc == 1) sg_modwheel(engine, (float)v / 127.0f);              /* (the bender pushed up: LFO 2's TRIG) */
        else if (cc == 11) sg_expression(engine, (float)v / 127.0f);
        else if (cc == 64) sg_sustain(engine, v >= 64);
        else if (cc == 69) sg_freeze(engine, -1, v >= 64);               /* DELAY FREEZE */
        else if (cc == 74) sg_brightness(engine, (float)v / 127.0f);     /* (around the LPF fader: never holds it) */
        else if (cc == 120 || cc == 123) sg_all_off(engine);
        else if (cc == 121) sg_sustain(engine, 0);                       /* (all controllers back: the pedal is up) */
    } else if (m.isAllNotesOff()) sg_all_off(engine);
}

void SgProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::ScopedTryLock sl(stateLock);
    int n = buffer.getNumSamples();
    if (!sl.isLocked()) { buffer.clear(); return; }
    keyboardState.processNextMidiBuffer(midi, 0, n, true);
    sendParams(false);
    applySeqCmds();
    sg_offline(engine, isNonRealtime() ? 1 : 0);
    {
        float bpm = 0.0f; double ppq = 0.0; bool playing = false;
        if (auto *ph = getPlayHead())
            if (auto pos = ph->getPosition()) {
                if (auto b = pos->getBpm()) bpm = (float)*b;
                if (auto q = pos->getPpqPosition()) ppq = *q;
                playing = pos->getIsPlaying();
            }
        sg_transport(engine, bpm, ppq, playing ? 1 : 0);
        tempo.store(bpm > 0.0f ? bpm : 30.0f + 270.0f * value(P_TEMPO));
    }
    if (panicRequest.exchange(0)) sg_all_off(engine);
    if (auto *vcmp = apvts.getRawParameterValue("vcm")) sg_vcm(engine, vcmp->load() / 100.0f);   /* (VCM) */
    sg_voice_limit(engine, (int)std::lround(apvts.getRawParameterValue("voice_limit")->load()));
    if (clearFx.exchange(0)) sg_clear_fx(engine);
    if (uiBendMoved.exchange(0)) { sg_bend(engine, uiBend.load()); sg_modwheel(engine, uiPush.load()); }
    sg_ribbon(engine, uiRibbonTouched.load(), uiRibbonPos.load());

    float *l = buffer.getWritePointer(0);
    float *r = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    std::vector<float> tmp;
    if (!r) { tmp.resize((size_t)n); r = tmp.data(); }
    int pos = 0;
    for (const auto meta : midi) {
        int at = juce::jlimit(0, n, meta.samplePosition);
        if (at > pos) { sg_render(engine, l + pos, r + pos, at - pos); pos = at; }
        handleMidi(meta.getMessage());
    }
    if (pos < n) sg_render(engine, l + pos, r + pos, n - pos);
    if (buffer.getNumChannels() == 1) for (int i = 0; i < n; i++) l[i] = 0.5f * (l[i] + r[i]);
    for (int c = 2; c < buffer.getNumChannels(); c++) buffer.clear(c, 0, n);
    for (int m = 0; m < 2; m++) {
        env1[m].store(sg_env(engine, m, 0));
        lfo1[m].store(sg_lfo(engine, m, 0)); lfo2[m].store(sg_lfo(engine, m, 1));
        dly[m].store(sg_delay_led(engine, m));
        meter[m].store(sg_level(engine, m));
        seqPlayStep[m].store(sg_seq_play_step(engine, m));
    }
    {   /* (what the panel shows of the sequences: the engine's, recorded into or edited) */
        const juce::SpinLock::ScopedTryLockType l2(seqLock);
        if (l2.isLocked() && seqCmds.empty())
            for (int m = 0; m < 2; m++) { sg_seq_get(engine, m, &shown[m]); seqRecStep[m].store(sg_seq_rec_step(engine, m)); }
    }
}

/* -------------------------------------------------------------------------------- programs --- */
static bool keptOnProgramChange(int i) { return i == P_QUALITY || i == P_VOLUME || i == P_SEL_PORTA || i == P_SEL_DEST; }

void SgProcessor::setCurrentProgram(int index)
{
    /* from the host: the program it already shows is no change (it echoes its own value back, after a state too) */
    if (index < 0 || index >= SG_NPRESETS || index == getCurrentProgram()) return;
    loadPatch(index);
}

void SgProcessor::loadPatch(int index)
{
    if (index < 0 || index >= numPatches()) return;
    program = index;
    if (index < SG_NPRESETS) hostProgram = index;
    std::vector<float> v((size_t)SG_NPARAM);
    sg_seq_t s[2];
    if (index < SG_NPRESETS) { sg_preset_values(index, v.data()); for (int m = 0; m < 2; m++) sg_preset_seq(index, m, &s[m]); }
    else { auto &u = userPresets[(size_t)(index - SG_NPRESETS)]; v = u.v; s[0] = u.seq[0]; s[1] = u.seq[1]; }
    for (int i = 0; i < SG_NPARAM; i++) {
        if (keptOnProgramChange(i)) continue;
        auto *p = params[(size_t)i];
        p->setValueNotifyingHost(p->convertTo0to1(v[(size_t)i]));
    }
    for (int m = 0; m < 2; m++) seqEdit(m, SEQ_LOAD, 0, 0, &s[m]);
    clearFx.store(1);                        /* (as the hardware: a new performance starts with an empty delay) */
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

const juce::String SgProcessor::getProgramName(int index)
{
    if (index >= 0 && index < SG_NPRESETS) return SG_PRESETS[index].name;
    if (index >= SG_NPRESETS && index < numPatches()) return userPresets[(size_t)(index - SG_NPRESETS)].name;
    return {};
}

void SgProcessor::loadPatch(int index, int into)
{
    if (index < 0 || index >= numPatches()) return;
    std::vector<float> v((size_t)SG_NPARAM);
    sg_seq_t s;
    if (index < SG_NPRESETS) { sg_preset_values(index, v.data()); sg_preset_seq(index, 0, &s); }
    else { auto &u = userPresets[(size_t)(index - SG_NPRESETS)]; v = u.v; s = u.seq[0]; }
    for (int i = 0; i < MP_COUNT; i++) setValue(PP(into, i), v[(size_t)PU(i)]);   /* (a performance's UPPER layer is its patch) */
    seqEdit(into, SEQ_LOAD, 0, 0, &s);
}

void SgProcessor::initPatch(int layer)
{
    for (int i = 0; i < MP_COUNT; i++) setValue(PP(layer, i), sg_param_info(PP(layer, i))->def);
    setValue(P_KEYMODE, KM_SINGLE);          /* (as the hardware: the INIT PATCH switches to SINGLE) */
    setValue(P_LAYER, (float)layer);
}

juce::File SgProcessor::presetFolder()
{
    return swtd::folder::of("SUPER GEMEIN").getChildFile("Presets");
}

/* the factory is now the INIT PATCH and three SIGNATURE sounds; a player who had SUPER GEMEIN before keeps the old
 * bank, written once as their own presets into Presets/Legacy (new players start without it). Their own presets are
 * never touched. */
void SgProcessor::keepLegacyBank()
{
    bool usedBefore = settingsFile().existsAsFile() || presetFolder().getParentDirectory().isDirectory();
    if (!welcome::firstRun("SUPER GEMEIN", usedBefore))
        return;
    auto folder = presetFolder().getChildFile("Legacy");
    if (!folder.createDirectory())
        return;
    std::vector<float> v((size_t)SG_NPARAM);
    for (int k = 0; k < SG_NLEGACY; k++) {
        sg_legacy_values(k, v.data());
        juce::XmlElement xml("GEMEINPRESET");
        xml.setAttribute("name", juce::String(SG_LEGACY[k].name));
        xml.setAttribute("version", 1);
        swtd::reach::mark(xml);
        for (int i = 0; i < SG_NPARAM; i++) xml.setAttribute("p" + juce::String(i), (double)v[(size_t)i]);
        for (int m = 0; m < 2; m++) {
            sg_seq_t q;
            sg_legacy_seq(k, m, &q);
            xml.setAttribute(m ? "seqLower" : "seqUpper", seqToText(q));
        }
        auto f = folder.getChildFile(juce::String(k + 1).paddedLeft('0', 3) + " " + juce::File::createLegalFileName(SG_LEGACY[k].name) + ".gemein");
        if (!f.existsAsFile())
            xml.writeTo(f);
    }
}

void SgProcessor::loadUserPresets()
{
    userPresets.clear();
    userCategories.clear();
    /* every subfolder is a category (Bass, Pads ...); loose files first, the old bank (Legacy) last */
    auto files = swtd::presets::files(presetFolder(), "*.gemein");
    std::vector<float> def((size_t)SG_NPARAM);
    sg_preset_values(-1, def.data());
    for (auto &f : files)
        if (auto xml = swtd::reach::upgraded(juce::XmlDocument::parse(f), ENV_REACH, isEnvAmount)) {
            if (!xml->hasTagName("GEMEINPRESET")) continue;
            UserPreset u;
            u.name = xml->getStringAttribute("name", f.getFileNameWithoutExtension());
            u.v.resize((size_t)SG_NPARAM);
            for (int i = 0; i < SG_NPARAM; i++)
                u.v[(size_t)i] = juce::jlimit(0.0f, sg_param_max(i), (float)xml->getDoubleAttribute("p" + juce::String(i), def[(size_t)i]));
            for (int m = 0; m < 2; m++) seqFromText(xml->getStringAttribute(m ? "seqLower" : "seqUpper"), u.seq[m]);
            userPresets.push_back(std::move(u));
            userCategories.push_back(swtd::presets::categoryOf(f, presetFolder()));
        }
}

int SgProcessor::savePreset(const juce::String &name)
{
    auto clean = name.trim().toUpperCase().substring(0, 20);
    if (clean.isEmpty()) return -1;
    juce::XmlElement xml("GEMEINPRESET");
    xml.setAttribute("name", clean);
    xml.setAttribute("version", 1);
    swtd::reach::mark(xml);
    for (int i = 0; i < SG_NPARAM; i++) xml.setAttribute("p" + juce::String(i), (double)value(i));
    for (int m = 0; m < 2; m++) xml.setAttribute(m ? "seqLower" : "seqUpper", seqToText(seqShown(m)));
    auto folder = presetFolder();
    folder.createDirectory();
    if (!xml.writeTo(folder.getChildFile(juce::File::createLegalFileName(clean) + ".gemein"))) return -1;
    loadUserPresets();
    for (size_t i = 0; i < userPresets.size(); i++)
        if (userPresets[i].name == clean) {
            program = SG_NPRESETS + (int)i;
            updateHostDisplay(ChangeDetails().withProgramChanged(true));
            return program;
        }
    return -1;
}

/* ----------------------------------------------------------------------------------- state --- */
void SgProcessor::getStateInformation(juce::MemoryBlock &dest)
{
    auto state = apvts.copyState();
    slideSet.save(state);
    midiLearn.save(state, *this);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    xml->setAttribute("program", program);
    xml->setAttribute("hostProgram", hostProgram);
    xml->setAttribute("patchName", patchName(program));
    xml->setAttribute("uiScale", (double)uiScale.load());
    for (int m = 0; m < 2; m++) xml->setAttribute(m ? "seqLower" : "seqUpper", seqToText(seqShown(m)));
    swtd::reach::mark(*xml);
    copyXmlToBinary(*xml, dest);
}

void SgProcessor::setStateInformation(const void *data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(swtd::reach::upgraded(getXmlFromBinary(data, size), ENV_REACH, isEnvAmount));
    if (!xml || !xml->hasTagName(apvts.state.getType())) return;
    program = juce::jlimit(0, numPatches() - 1, xml->getIntAttribute("program", 0));
    hostProgram = juce::jlimit(0, SG_NPRESETS - 1, xml->getIntAttribute("hostProgram", program < SG_NPRESETS ? program : 0));
    if (program < SG_NPRESETS) hostProgram = program;
    /* a user patch: found by its name (the folder may have changed since) */
    auto savedName = xml->getStringAttribute("patchName");
    if (savedName.isNotEmpty() && program >= SG_NPRESETS && patchName(program) != savedName)
        for (int i = SG_NPRESETS; i < numPatches(); i++)
            if (patchName(i) == savedName) { program = i; break; }
    uiScale.store((float)juce::jlimit(0.35, 1.5, xml->getDoubleAttribute("uiScale", (double)lastScale())));
    for (int m = 0; m < 2; m++)
        if (xml->hasAttribute(m ? "seqLower" : "seqUpper")) {
            sg_seq_t s;
            seqFromText(xml->getStringAttribute(m ? "seqLower" : "seqUpper"), s);
            seqEdit(m, SEQ_LOAD, 0, 0, &s);
        }
    auto mlState = juce::ValueTree::fromXml(*xml);
    slideSet.load(mlState);
    midiLearn.load(mlState, *this);
    apvts.replaceState(mlState);
}

juce::AudioProcessorEditor *SgProcessor::createEditor() { return new SgEditor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new SgProcessor(); }
