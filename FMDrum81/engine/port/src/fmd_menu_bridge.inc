/* FMDrum81 desktop port: included at the end of menu.c (same translation unit) so the plugin
 * can set parameters to absolute values exactly the way the LXR-02's knobs do, and read the
 * menu's value names. Derived from menu_parseKnobValue() and limitPotValue().
 * SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include "fmd_params.h"
#include "fmd_xparams.h"
#include "fmd_fxbuses.h"

/* FMDrum81's own parameters (FX2-FX4, bus modes, sends) behave like the firmware's FX1 parameter
 * they copy; this gives that parameter, or -1 for the ones with no counterpart. */
static int xparTwin(int paramNr)
{
    int i = paramNr - FMD_XPAR_BASE;
    if (paramNr >= FMD_XPAR_MASTER(0) && paramNr < FMD_XPAR_MASTER(FMD_BUS_FIELDS)) i = paramNr - FMD_XPAR_MASTER(0);
    else if (i < 0 || i >= 3 * FMD_BUS_FIELDS) return -1;
    static const int twin[FMD_BUS_FIELDS] = { PAR_FX_TYPE, PAR_FX_ROUTING, PAR_FX_DRY_WET, PAR_FX_DIST_TYPE, PAR_FX_P1, PAR_FX_P2,
                                              PAR_FX_P3, PAR_FX_P4, PAR_FX_RATIO, PAR_FX_WAVE, PAR_FX_DELAY_TYPE };
    return twin[i % FMD_BUS_FIELDS];
}
static int isXpar(int paramNr) { return paramNr >= FMD_XPAR_BASE && paramNr < FMD_XPAR_END; }

int fmd_param_count(void) { return NUM_PARAMS; }
int fmd_param_dtype(int paramNr)
{
    if (isXpar(paramNr)) { const int t = xparTwin(paramNr); return t >= 0 ? (parameter_dtypes[t] & 0xFF) : ((paramNr < FMD_XPAR_SEND_LEVEL(0) || (paramNr >= FMD_XPAR_SEND_BUS(0) && paramNr < FMD_XPAR_SEND_BUS(6))) ? DTYPE_MENU : DTYPE_0B127); }
    return (paramNr >= 0 && paramNr < NUM_PARAMS) ? (parameter_dtypes[paramNr] & 0xFF) : -1;
}
int fmd_param_menuId(int paramNr) { return parameter_dtypes[paramNr] >> 8; }

void fmd_param_range(int paramNr, int* lo, int* hi)
{
    *lo = 0; *hi = 127;
    if (isXpar(paramNr)) {
        const int t = xparTwin(paramNr);
        if (t >= 0) { fmd_param_range(t, lo, hi); return; }
        if (paramNr < FMD_XPAR_SEND_LEVEL(0)) *hi = 1;               /* bus mode: insert / send */
        else if (paramNr >= FMD_XPAR_SEND_BUS(0) && paramNr < FMD_XPAR_SEND_BUS(6)) *hi = FMD_NUM_BUSES - 1;
        return;
    }
    switch (parameter_dtypes[paramNr] & 0xFF) {
    case DTYPE_0B255: *hi = 255; break;
    case DTYPE_AUTOM_TARGET:
    case DTYPE_TARGET_SELECTION_VELO:
    case DTYPE_TARGET_SELECTION_LFO: *hi = getNumModTargets() - 1; break;
    case DTYPE_VOICE_LFO: *lo = 1; *hi = 6; break;
    case DTYPE_1B16: *lo = 1; *hi = 16; break;
    case DTYPE_1B64: *lo = 1; *hi = 64; break;
    case DTYPE_0B15: *hi = 15; break;
    case DTYPE_ON_OFF:
    case DTYPE_0b1: *hi = 1; break;
    case DTYPE_MENU: *hi = getMaxEntriesForMenu((uint8_t)(parameter_dtypes[paramNr] >> 8)) - 1; break;
    case DTYPE_0B100: *hi = 100; break;
    default: break;
    }
}

int fmd_getParameter(int paramNr) { if (isXpar(paramNr)) return fmd_fxbuses_getX(paramNr); return (paramNr >= 0 && paramNr < NUM_PARAMS) ? activeParameters[paramNr] : 0; }

/* Text for an arbitrary value (used to label menus); does not change the engine. */
void fmd_param_text(int paramNr, char* out, int n);
void fmd_param_textFor(int paramNr, int value, char* out, int n)
{
    if (isXpar(paramNr)) {
        const int t = xparTwin(paramNr);
        if (t >= 0) { fmd_param_textFor(t, value, out, n); return; }
        if (paramNr < FMD_XPAR_SEND_LEVEL(0)) snprintf(out, (size_t)n, "%s", value ? "Send" : "Insert");
        else if (paramNr >= FMD_XPAR_SEND_BUS(0) && paramNr < FMD_XPAR_SEND_BUS(6)) snprintf(out, (size_t)n, "FX%d", value + 1);
        else if (paramNr == FMD_XPAR_MASTER_VOL) {
            if (value <= 0) snprintf(out, (size_t)n, "-inf dB");
            else snprintf(out, (size_t)n, "%+.1f dB", 60.0 * log10(value / (double)FMD_MASTER_VOL_DEFAULT));
        }
        else snprintf(out, (size_t)n, "%d", value);
        return;
    }
    const uint8_t keep = activeParameters[paramNr];
    activeParameters[paramNr] = (uint8_t)value;
    fmd_param_text(paramNr, out, n);
    activeParameters[paramNr] = keep;
}

/* Set a parameter as if a knob had moved it straight to `value`. */
void fmd_setParameter(int paramNr, int value)
{
    if (isXpar(paramNr)) {
        int lo, hi; fmd_param_range(paramNr, &lo, &hi);
        if (value < lo) value = lo; if (value > hi) value = hi;
        fmd_fxbuses_setX(paramNr, value);
        return;
    }
    if (paramNr <= 0 || paramNr >= NUM_PARAMS) return;
    int lo, hi; fmd_param_range(paramNr, &lo, &hi);
    if (value < lo) value = lo; if (value > hi) value = hi;
    const int16_t diff = (int16_t)(value - activeParameters[paramNr]);
    uint8_t dtypeValue = (uint8_t)value;
    menu_processSpecialCaseValues((uint16_t)paramNr);
    activeParameters[paramNr] = dtypeValue;

    switch (parameter_dtypes[paramNr] & 0xFF) {
    case DTYPE_TARGET_SELECTION_VELO: {
        uint8_t v = dtypeValue;
        const uint8_t voiceNr = (uint8_t)(paramNr - PAR_VEL_DEST_1);
        if (dtypeValue < modTargetVoiceOffsets[voiceNr].start) v = (diff < 0 || dtypeValue == 0) ? 0 : modTargetVoiceOffsets[voiceNr].start;
        else if (dtypeValue > modTargetVoiceOffsets[voiceNr].end) v = modTargetVoiceOffsets[voiceNr].end;
        activeParameters[paramNr] = v;
        modNode_setDestination(&velocityModulators[voiceNr], (uint8_t)modTargets[v].param);
    } break;
    case DTYPE_VOICE_LFO: {
        const uint8_t newTargVal = getModTargetIdxFromGapIdx((uint8_t)(dtypeValue - 1), menu_TargetVoiceGapIndex);
        activeParameters[PAR_TARGET_LFO1 + (paramNr - PAR_VOICE_LFO1)] = newTargVal;
        const uint8_t v = (uint8_t)modTargets[newTargVal].param;
        frontPanel_sendData(CC_LFO_TARGET, (uint8_t)(((v & 0x80) >> 7) | (((paramNr - PAR_VOICE_LFO1) & 0x3f) << 1)), v & 0x7f);
    } break;
    case DTYPE_TARGET_SELECTION_LFO: {
        uint8_t v = dtypeValue;
        const uint8_t voiceNr = (uint8_t)(activeParameters[PAR_VOICE_LFO1 + (paramNr - PAR_TARGET_LFO1)] - 1);
        if (dtypeValue < modTargetVoiceOffsets[voiceNr].start) v = (diff < 0 || dtypeValue == 0) ? 0 : modTargetVoiceOffsets[voiceNr].start;
        else if (dtypeValue > modTargetVoiceOffsets[voiceNr].end) v = modTargetVoiceOffsets[voiceNr].end;
        activeParameters[paramNr] = v;
        menu_TargetVoiceGapIndex = getModTargetGapIndex(v);
        const uint8_t p = (uint8_t)modTargets[v].param;
        frontPanel_sendData(CC_LFO_TARGET, (uint8_t)(((p & 0x80) >> 7) | (((paramNr - PAR_TARGET_LFO1) & 0x3f) << 1)), p & 0x7f);
    } break;
    default: {
        if (paramNr < END_OF_SOUND_PARAMETERS) {
            if (!((paramNr >= PAR_AUDIO_OUT1) && (paramNr <= PAR_AUDIO_OUT6)))
                dtypeValue = preset_getMorphValue((uint16_t)paramNr, activeParameters[PAR_MORPH]);
        }
        if (paramNr < 128) frontPanel_sendData(MIDI_CC, (uint8_t)paramNr, dtypeValue);
        else if (paramNr < END_OF_SOUND_PARAMETERS) frontPanel_sendData(CC_2, (uint8_t)(paramNr - 128), dtypeValue);
        else menu_parseGlobalParam((uint16_t)paramNr, dtypeValue);
    } break;
    }
}

/* Short value text, as the LXR-02's display would show it (3-4 characters). */
void fmd_param_text(int paramNr, char* out, int n)
{
    if (isXpar(paramNr)) { fmd_param_textFor(paramNr, fmd_fxbuses_getX(paramNr), out, n); return; }
    char b[24]; memset(b, 0, sizeof b);
    const uint8_t v = activeParameters[paramNr];
    switch (parameter_dtypes[paramNr] & 0xFF) {
    case DTYPE_TARGET_SELECTION_VELO:
    case DTYPE_TARGET_SELECTION_LFO:
    case DTYPE_AUTOM_TARGET:
        if (modTargets[v].param == PAR_NONE) snprintf(b, sizeof b, "off");
        else snprintf(b, sizeof b, "%s", (const char*)&longNames[valueNames[modTargets[v].nameIdx].longName]);
        break;
    case DTYPE_ON_OFF: snprintf(b, sizeof b, "%s", v ? "on" : "off"); break;
    case DTYPE_MENU: getMenuItemNameForValue((uint8_t)(parameter_dtypes[paramNr] >> 8), v, b); b[3] = 0; break;
    case DTYPE_PM63: {
        const int isCoarse = (paramNr == PAR_COARSE1) || (paramNr == PAR_COARSE2) || (paramNr == PAR_COARSE3) || (paramNr == PAR_COARSE4) || (paramNr == PAR_COARSE5) || (paramNr == PAR_COARSE6) || (paramNr == PAR_FM_FREQ1) || (paramNr == PAR_FM_FREQ2) || (paramNr == PAR_FM_FREQ3) || (paramNr == PAR_MOD_OSC_F1_CYM) || (paramNr == PAR_MOD_OSC_F2_CYM) || (paramNr == PAR_MOD_OSC_F1) || (paramNr == PAR_MOD_OSC_F2);
        snprintf(b, sizeof b, "%+d", (int)v - (isCoarse ? 60 : 63)); } break;
    case DTYPE_NOTE_NAME:
        if (paramNr >= PAR_MIDI_NOTE1 && paramNr <= PAR_MIDI_NOTE7 && v == 0) snprintf(b, sizeof b, "any");
        else { setNoteName(v, b); b[3] = 0; }
        break;
    case DTYPE_0b1: snprintf(b, sizeof b, "%d", v + 1); break;
    default: snprintf(b, sizeof b, "%d", v); break;
    }
    /* trim the menu's padding */
    int len = (int)strlen(b); while (len > 0 && b[len - 1] == ' ') b[--len] = 0;
    char* s = b; while (*s == ' ') s++;
    snprintf(out, (size_t)n, "%s", s);
}

/* Target name for LFO, velocity and lock destinations: "<category> <long name>". */
int fmd_modTargetParam(int idx) { return (idx >= 0 && idx < getNumModTargets()) ? (int)modTargets[idx].param : 0; }

void fmd_modTargetName(int idx, char* out, int n)
{
    if (idx < 0 || idx >= getNumModTargets() || modTargets[idx].param == PAR_NONE) { snprintf(out, (size_t)n, "off"); return; }
    const uint8_t nameIdx = modTargets[idx].nameIdx;
    char cat[17], lng[17];
    snprintf(cat, sizeof cat, "%s", (const char*)&catNames[valueNames[nameIdx].category]);
    snprintf(lng, sizeof lng, "%s", (const char*)&longNames[valueNames[nameIdx].longName]);
    for (int i = (int)strlen(cat) - 1; i >= 0 && cat[i] == ' '; i--) cat[i] = 0;
    for (int i = (int)strlen(lng) - 1; i >= 0 && lng[i] == ' '; i--) lng[i] = 0;
    snprintf(out, (size_t)n, "%s %s", cat, lng);
}
