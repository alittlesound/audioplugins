/* FMDrum81: implementation of the FmdApi table for one copy of the ported firmware.
 * Built once per engine copy with -DFMD_API_NAME=fmd_api_<n>; only that symbol is exported.
 * SPDX-License-Identifier: GPL-3.0-only */
#include <string.h>
#include <stdio.h>
#include "stm32f7xx_hal.h"
#include "fmd_api.h"
#include "fmd_engine.h"
#include "fmd_params.h"
#include "fmd_port.h"
#include "fmd_xparams.h"
#include "fmd_fxbuses.h"
#include "ff.h"
#include "Parameters.h"
#include "menu/menu.h"
#include "menu/CcNr2Text.h"
#include "Preset/PresetManager.h"
#include "Soundengine/Sequencer/sequencer.h"
#include "Soundengine/Sequencer/EuklidGenerator.h"
#include "Soundengine/Sequencer/clockSync.h"
#include "Soundengine/MIDI/MidiParser.h"
#include "Soundengine/MIDI/MidiMessages.h"
#include "Soundengine/MIDI/MidiVoiceControl.h"

#ifndef FMD_API_NAME
#define FMD_API_NAME fmd_api_0
#endif

extern uint8_t fmd_trackDirection[NUM_PATTERN][NUM_TRACKS];
extern uint8_t fmd_ratchetSkip[NUM_PATTERN][NUM_TRACKS][NUM_STEPS];
uint8_t fmd_seq_playStep(uint8_t track);
void fmd_seq_locate(uint32_t sixteenth);
int fmd_fileImportKit(const char* path, int slot, const char* dataRoot);
int fmd_fileExportKit(const char* path, int slot, const char* dataRoot);
void preset_sendDrumsetParametersImmediate(void);
uint8_t voiceFromModTargValue(uint8_t val);
void seq_setSongModeEnabled(uint8_t onOff);
extern uint8_t seq_songModeEnabled;
extern FMD_GPIO_Port fmd_gpiob, fmd_gpiod;
extern uint8_t sync_clockCnt;

static char g_dataRoot[1024] = ".";

/* ---------------- engine ---------------- */
static void api_init(const char* dataFolder)
{
    snprintf(g_dataRoot, sizeof g_dataRoot, "%s", dataFolder ? dataFolder : ".");
    fmd_engine_init(g_dataRoot);
    for (int p = 0; p < NUM_PATTERN; p++) seq_clearPattern((uint8_t)p);
    for (int k = 0; k < NUM_KIT_SLOTS; k++) {
        if (k) memcpy(savefileNames[k][KIT_NAMES], savefileNames[0][KIT_NAMES], 8);
    }
    /* desktop default: one MIDI channel, General-MIDI-style trigger notes per voice
     * (the LXR-02 default has every voice on note 48) */
    static const uint8_t notes[7] = { 36, 45, 48, 38, 49, 42, 46 };
    for (int v = 0; v < 7; v++) fmd_setParameter(PAR_MIDI_NOTE1 + v, notes[v]);
    /* keep the current kit when the pattern changes (the hardware default loads each pattern's kit,
     * which would undo sound edits in a DAW project) */
    fmd_setParameter(PAR_PATTERN_MODE, 0);
    seq_copyPatternToBackupBuffer(0); /* as the hardware does at boot */
}
static void api_midiIn(uint8_t s, uint8_t d1, uint8_t d2)
{
    MidiMsg m; memset(&m, 0, sizeof m); m.status = s; m.data1 = d1; m.data2 = d2;
    midiParser_parseMidiMessage(m);
}
static void api_setAux(int available)
{
    if (available) { fmd_gpiob.IDR = GPIO_PIN_4 | GPIO_PIN_6; fmd_gpiod.IDR = GPIO_PIN_6 | GPIO_PIN_7; }
    else { fmd_gpiob.IDR = 0; fmd_gpiod.IDR = GPIO_PIN_6 | GPIO_PIN_7; }
}

/* ---------------- modulation targets ---------------- */
static int api_modTargetCount(void) { return getNumModTargets(); }
void fmd_modTargetName(int idx, char* out, int n); /* in the menu bridge, where the name tables live */
static void api_modTargetName(int idx, char* out, int n) { fmd_modTargetName(idx, out, n); }
static int api_modTargetVoice(int idx)
{
    if (idx <= 0 || idx >= getNumModTargets() || modTargets[idx].param == PAR_NONE) return 0;
    return voiceFromModTargValue((uint8_t)idx);
}
/* A step's lock destination is stored as an engine parameter number (+1 below 128, as the
 * front panel sends it). Convert between that and the target-list index the UI uses. */
static uint8_t lockFromTarget(uint8_t idx)
{
    if (idx == 0 || idx >= getNumModTargets()) return NO_AUTOMATION;
    uint8_t v = (uint8_t)modTargets[idx].param;
    if (v == PAR_NONE) return NO_AUTOMATION;
    if (v && v < 128) v++;
    return v;
}
static uint8_t targetFromLock(uint8_t v)
{
    if (v == NO_AUTOMATION || v == 0) return 0;
    for (int i = 1; i < getNumModTargets(); i++) if (lockFromTarget((uint8_t)i) == v) return (uint8_t)i;
    return 0;
}

/* ---------------- kits ---------------- */
static void api_kitLoad(int slot) { if (slot >= 0 && slot < NUM_KIT_SLOTS) preset_loadDrumsetRam((uint8_t)slot, 0, 1); }
static void api_kitStore(int slot) { if (slot >= 0 && slot < NUM_KIT_SLOTS) memcpy(mainParameters[slot], activeParameters, END_OF_SOUND_PARAMETERS); }
static void api_kitName(int slot, char* out, int n)
{
    char b[9]; memcpy(b, savefileNames[slot][KIT_NAMES], 8); b[8] = 0;
    for (int i = 7; i >= 0 && (b[i] == ' ' || b[i] == 0); i--) b[i] = 0;
    snprintf(out, (size_t)n, "%s", b);
}
static void api_kitSetName(int slot, const char* name)
{
    char b[8]; memset(b, ' ', 8);
    for (int i = 0; i < 8 && name[i]; i++) b[i] = name[i];
    memcpy(savefileNames[slot][KIT_NAMES], b, 8);
}

/* ---------------- transport ---------------- */
static void api_seqSetRunning(int on) { seq_setRunning((uint8_t)(on != 0)); }
static int api_seqIsRunning(void) { return seq_isRunning(); }
static void api_seqSetTempo(int bpm) { if (bpm < 1) bpm = 1; if (bpm > 1000) bpm = 1000; seq_setBpm((uint16_t)bpm); }
static void api_seqSetExtSync(int on) { seq_setExtSync(on ? 2 : 0); }
static void api_seqClock(void) { seq_sync(); }
void fmd_seq_clockNow(void);
static void api_seqClockLate(void) { fmd_seq_clockNow(); }
void fmd_sync_prefill(float bpm);
static void api_seqLocate(uint32_t sixteenth) { fmd_seq_locate(sixteenth); sync_clockCnt = 0; fmd_sync_prefill((float)seq_getBpm()); }
static void api_seqStopAndReset(void) { seq_setRunning(0); seq_resetPosition(); }
static int api_seqPlayStep(int track) { if (!seq_isRunning()) return -1; const uint8_t s = fmd_seq_playStep((uint8_t)track); return s == 0xff ? -1 : s; }
static int api_seqActivePattern(void) { return seq_activePattern; }
static int api_seqPendingPattern(void) { return seq_pendingPattern; }
static void api_seqSetNextPattern(int p) { seq_setNextPattern((uint8_t)p); }
static void api_seqSetMute(int t, int m) { seq_setMute((uint8_t)t, (uint8_t)(m != 0)); }
static int api_seqIsMuted(int t) { return seq_isTrackMuted((uint8_t)t); }
static void api_seqSetRoll(int v, int on) { seq_setRoll((uint8_t)v, (uint8_t)(on != 0)); }
static void api_trigger(int v, int vel, int note) { seq_triggerVoice((uint8_t)v, (uint8_t)vel, (uint8_t)note); }

/* ---------------- pattern data ---------------- */
static int api_stepIsOn(int p, int t, int s) { return seq_isMainStepActive((uint8_t)t, (uint8_t)s, (uint8_t)p) != 0; }
static void api_stepGet(int p, int t, int s, FmdStep* o)
{
    const Step* st = &seq_patternSet.seq_subStepPattern[p][t][s];
    const StepTiming* tm = &seq_patternSet.seq_stepTiming[p][t][s];
    o->on = (uint8_t)api_stepIsOn(p, t, s);
    o->velocity = st->volume & STEP_VOLUME_MASK;
    o->prob = st->prob;
    o->note = st->note;
    o->ratchet = tm->flam;
    o->shift = (int8_t)((int)tm->shift - 7);
    o->ratchetChance = (uint8_t)(100 - fmd_ratchetSkip[p][t][s]);
    o->lock1Target = targetFromLock(st->param1Nr); o->lock1Value = st->param1Val;
    o->lock2Target = targetFromLock(st->param2Nr); o->lock2Value = st->param2Val;
}
static void api_stepSet(int p, int t, int s, const FmdStep* in)
{
    Step* st = &seq_patternSet.seq_subStepPattern[p][t][s];
    StepTiming* tm = &seq_patternSet.seq_stepTiming[p][t][s];
    seq_setMainStep((uint8_t)p, (uint8_t)t, (uint8_t)s, in->on);
    st->volume = (uint8_t)((st->volume & STEP_ACTIVE_MASK) | (in->velocity & STEP_VOLUME_MASK));
    st->prob = in->prob > 100 ? 100 : in->prob;
    st->note = in->note & 0x7f;
    tm->flam = in->ratchet > 5 ? 5 : in->ratchet;
    int sh = in->shift; if (sh < -7) sh = -7; if (sh > 7) sh = 7; tm->shift = (uint8_t)(sh + 7);
    fmd_ratchetSkip[p][t][s] = (uint8_t)(100 - (in->ratchetChance > 100 ? 100 : in->ratchetChance));
    st->param1Nr = lockFromTarget(in->lock1Target); st->param1Val = in->lock1Value & 0x7f;
    st->param2Nr = lockFromTarget(in->lock2Target); st->param2Val = in->lock2Value & 0x7f;
}
static int api_trackLength(int p, int t) { const int l = seq_patternSet.length[p][t]; return l ? l : 16; }
static void api_trackSetLength(int p, int t, int len) { if (len < 1) len = 1; if (len > 64) len = 64; seq_patternSet.length[p][t] = (uint8_t)len; }
static int api_trackDirection(int p, int t) { return fmd_trackDirection[p][t]; }
static void api_trackSetDirection(int p, int t, int d) { fmd_trackDirection[p][t] = (uint8_t)(d & 3); }
static void api_trackEuclid(int p, int t, int len, int hits, int rot)
{
    if (len < 1) len = 1; if (len > 64) len = 64; if (hits < 1) hits = 1; if (hits > len) hits = len;
    euklid_setLength((uint8_t)t, (uint8_t)len);
    euklid_setRotation((uint8_t)t, (uint8_t)(rot % len), (uint8_t)p);
    euklid_setSteps((uint8_t)t, (uint8_t)hits, (uint8_t)p);
}
static void api_trackClear(int p, int t) { seq_clearTrack((uint8_t)t, (uint8_t)p); fmd_trackDirection[p][t] = 0; memset(fmd_ratchetSkip[p][t], 0, NUM_STEPS); }
static void api_trackCopy(int p, int src, int dst)
{
    seq_copyTrack((uint8_t)src, (uint8_t)dst, (uint8_t)p);
    fmd_trackDirection[p][dst] = fmd_trackDirection[p][src];
    memcpy(fmd_ratchetSkip[p][dst], fmd_ratchetSkip[p][src], NUM_STEPS);
}
static void api_patternClear(int p) { seq_clearPattern((uint8_t)p); memset(fmd_trackDirection[p], 0, NUM_TRACKS); memset(fmd_ratchetSkip[p], 0, sizeof fmd_ratchetSkip[p]); }
static void api_patternCopy(int src, int dst)
{
    seq_copyPattern((uint8_t)src, (uint8_t)dst);
    memcpy(fmd_trackDirection[dst], fmd_trackDirection[src], NUM_TRACKS);
    memcpy(fmd_ratchetSkip[dst], fmd_ratchetSkip[src], sizeof fmd_ratchetSkip[src]);
}
static int api_patternKit(int p) { return seq_patternSet.kitNr[p]; }
static void api_patternSetKit(int p, int k) { seq_patternSet.kitNr[p] = (uint8_t)k; }

/* ---------------- song ---------------- */
static int api_songGet(int pos) { return seq_activeSong[pos]; }
static void api_songSet(int pos, int pat) { seq_activeSong[pos] = (uint8_t)pat; }
static void api_songSetEnabled(int on) { seq_setSongModeEnabled((uint8_t)(on != 0)); }
static int api_songIsEnabled(void) { return seq_songModeEnabled; }

/* ---------------- state ----------------
 * Layout: "FMD81ST" + version byte, then sections of {4-char tag, u32 size, bytes}. Unknown tags are
 * skipped and short sections zero-filled, so later versions can add data. */
typedef struct { const char* tag; void* ptr; uint32_t size; } Section;
static int sections(Section* s)
{
    int n = 0;
    s[n++] = (Section){ "KITS", mainParameters, sizeof mainParameters };
    s[n++] = (Section){ "PARS", activeParameters, sizeof activeParameters };
    s[n++] = (Section){ "NAME", savefileNames, sizeof savefileNames };
    s[n++] = (Section){ "PATS", &seq_patternSet, sizeof seq_patternSet };
    s[n++] = (Section){ "SONG", seq_songData, sizeof seq_songData };
    s[n++] = (Section){ "DIRS", fmd_trackDirection, sizeof fmd_trackDirection };
    s[n++] = (Section){ "RCHC", fmd_ratchetSkip, sizeof fmd_ratchetSkip };
    s[n++] = (Section){ "XPAR", fmd_xpar, FMD_XPAR_COUNT };
    return n;
}
static int api_stateSize(void) { Section s[16]; int n = sections(s), t = 8; for (int i = 0; i < n; i++) t += 8 + (int)s[i].size; return t + 8 + 2; /* + MISC */ }
static int api_stateSave(uint8_t* buf, int size)
{
    Section s[16]; int n = sections(s);
    if (size < api_stateSize()) return 0;
    uint8_t* w = buf; memcpy(w, "FMD81ST", 7); w[7] = 1; w += 8;
    for (int i = 0; i < n; i++) { memcpy(w, s[i].tag, 4); memcpy(w + 4, &s[i].size, 4); memcpy(w + 8, s[i].ptr, s[i].size); w += 8 + s[i].size; }
    uint32_t extra = 2; memcpy(w, "MISC", 4); memcpy(w + 4, &extra, 4); w[8] = seq_activePattern; w[9] = seq_songModeEnabled; w += 10;
    return (int)(w - buf);
}
static int api_stateLoad(const uint8_t* buf, int size)
{
    if (size < 8 || memcmp(buf, "FMD81ST", 7) != 0) return 0;
    Section s[16]; int n = sections(s);
    const uint8_t* r = buf + 8; const uint8_t* end = buf + size;
    uint8_t activePat = 0, songOn = 0;
    seq_setRunning(0);
    fmd_fxbuses_init(); /* projects saved before FX2-FX4 existed get their defaults */
    while (r + 8 <= end) {
        uint32_t sz; memcpy(&sz, r + 4, 4);
        if (r + 8 + sz > end) break;
        for (int i = 0; i < n; i++) if (memcmp(r, s[i].tag, 4) == 0) {
            const uint32_t c = sz < s[i].size ? sz : s[i].size;
            memcpy(s[i].ptr, r + 8, c);
            if (c < s[i].size) memset((uint8_t*)s[i].ptr + c, 0, s[i].size - c);
        }
        if (memcmp(r, "MISC", 4) == 0 && sz >= 2) { activePat = r[8]; songOn = r[9]; }
        r += 8 + sz;
    }
    seq_activePattern = seq_pendingPattern = activePat < NUM_PATTERN ? activePat : 0;
    seq_setSongModeEnabled(songOn);
    preset_sendDrumsetParametersImmediate();
    fmd_fxbuses_reapply();
    seq_setShuffle(activeParameters[PAR_SHUFFLE] / 127.f);
    seq_setRollRate(activeParameters[PAR_ROLL]);
    fmd_setParameter(PAR_PATTERN_MODE, 0); /* keep the kit on pattern changes (see api_init) */
    return 1;
}

extern uint16_t fmd_voicePeak[6];
static float api_voicePeak(int v)
{
    if (v < 0 || v > 5) return 0.f;
    const float p = fmd_voicePeak[v] / 32768.f; fmd_voicePeak[v] = 0; return p;
}
extern float fmd_masterPeak[2];
static float api_masterPeak(int ch) { if (ch < 0 || ch > 1) return 0.f; const float p = fmd_masterPeak[ch]; fmd_masterPeak[ch] = 0.f; return p; }
int fmd_modTargetParam(int idx); /* in the menu bridge */
static void api_setDirectAvailable(int on) { fmd_fxbuses_setDirectAvailable(on); }
static int api_importKit(const char* path, int slot) { return fmd_fileImportKit(path, slot, g_dataRoot); }
static int api_exportKit(const char* path, int slot) { return fmd_fileExportKit(path, slot, g_dataRoot); }

__attribute__((visibility("default"))) const FmdApi FMD_API_NAME = {
    FMD_API_VERSION,
    api_init, fmd_engine_render, api_midiIn, fmd_popMidiOut, fmd_setFader, api_setAux,
    fmd_param_count, fmd_param_dtype, fmd_param_range, fmd_getParameter, fmd_setParameter, fmd_param_text, fmd_param_textFor,
    api_modTargetCount, api_modTargetName, api_modTargetVoice,
    api_kitLoad, api_kitStore, api_kitName, api_kitSetName,
    api_seqSetRunning, api_seqIsRunning, api_seqSetTempo, api_seqSetExtSync, api_seqClock, api_seqClockLate, api_seqLocate,
    api_seqStopAndReset, api_seqPlayStep, api_seqActivePattern, api_seqPendingPattern, api_seqSetNextPattern,
    api_seqSetMute, api_seqIsMuted, api_seqSetRoll, api_trigger,
    api_stepGet, api_stepSet, api_trackLength, api_trackSetLength, api_trackDirection, api_trackSetDirection,
    api_trackEuclid, api_trackClear, api_trackCopy, api_patternClear, api_patternCopy, api_patternKit, api_patternSetKit,
    api_songGet, api_songSet, api_songSetEnabled, api_songIsEnabled,
    api_stateSize, api_stateSave, api_stateLoad,
    api_importKit, api_exportKit,
    api_voicePeak,
    fmd_engine_renderOuts, api_setDirectAvailable, api_masterPeak, fmd_modTargetParam,
};
