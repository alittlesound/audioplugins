#!/usr/bin/env python3
"""Generates the plugin's voice-editor layout (src/generated/Layout.h) from the firmware's own
menu table (firmware/Inc/menu/menuPages.h), so every voice shows exactly the hardware's parameters.
Parameter numbers are read by compiling a tiny C program against firmware/Inc/Parameters.h."""
import json, os, re, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, '..', 'src', 'generated', 'Layout.h')

def pages():
    s = open(os.path.join(ROOT, 'firmware/Inc/menu/menuPages.h'), 'rb').read().decode().replace('\r', '')
    body = s[s.index('const Page menuPages'):]
    body = re.sub(r'//[^\n]*', '', body); body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    toks = re.findall(r'\{|\}|[A-Z_0-9]+', body[body.index('=') + 1:])
    out, depth, page, sub = [], 0, None, None
    for t in toks:
        if t == '{':
            depth += 1
            if depth == 2: page = []
            elif depth == 3: sub = []
        elif t == '}':
            if depth == 3: page.append(sub)
            elif depth == 2: out.append(page)
            elif depth == 1: break
            depth -= 1
        elif depth == 3: sub.append(t)
    return out

LABEL = {
 'COARSE': 'Coarse', 'FINE': 'Fine', 'WAVEFORM': 'Wave', 'PWM': 'PWM', 'NOISE': 'Noise', 'MIX': 'Mix',
 'ATTACK': 'Attack', 'DECAY': 'Decay', 'DECAY_CLOSED': 'Decay cl', 'DECAY_OPEN': 'Decay op', 'EG_SLOPE': 'Slope', 'REPEAT': 'Repeat',
 'PITCH_DECAY': 'Decay', 'MOD_AMOUNT': 'Amount', 'VEL_DEST': 'Dest', 'VEL_AMT': 'Amount', 'VEL_MOD_VOL': 'Vel>Vol',
 'FM_AMOUNT': 'Amount', 'FM_FREQ': 'Freq', 'MODE': 'Mode',
 'MOD_OSC1_FREQ': 'Osc2 freq', 'MOD_OSC2_FREQ': 'Osc3 freq', 'MOD_OSC1_GAIN': 'Osc2 gain', 'MOD_OSC2_GAIN': 'Osc3 gain',
 'TRANSIENT_WAVE': 'Wave', 'TRANSIENT_VOLUME': 'Volume', 'TRANSIENT_FREQ': 'Freq',
 'FILTER_F': 'Freq', 'FILTER_RESO': 'Reso', 'FILTER_TYPE': 'Type', 'FILTER_DRIVE': 'Drive',
 'FREQ_LFO': 'Rate', 'SYNC_LFO': 'Sync', 'MOD_LFO': 'Amount', 'WAVE_LFO': 'Wave', 'RETRIGGER_LFO': 'Retrig',
 'OFFSET_LFO': 'Offset', 'TARGET_VOICE_LFO': 'Voice', 'TARGET_LFO': 'Target',
 'VOLUME': 'Volume', 'PAN': 'Pan', 'SAMPLE_RATE': 'Bit rate', 'DRIVE': 'Drive', 'AUDIO_OUT': 'Out',
 'MIDI_CHANNEL': 'MIDI ch', 'NOTE': 'Note',
 'FX_TYPE': 'Type', 'FX_ROUTING': 'Routing', 'FX_DRY_WET': 'Dry/wet', 'FX_DIST_DRIVE': 'Drive', 'FX_COLOR': 'Color',
 'FX_TONE': 'Tone', 'FX_VOLUME': 'Volume', 'FX_WAVE': 'Wave', 'FX_FREQ': 'Freq', 'FX_RATIO': 'Ratio',
 'FX_COMP_ATTACK': 'Attack', 'FX_COMP_DECAY': 'Release', 'FX_COMP_THRESHOLD': 'Thresh', 'FX_GAIN': 'Gain',
 'FX_TIME': 'Time', 'FX_RANGE': 'Range', 'FX_FEEDBACK': 'Feedback', 'FX_PREDELAY': 'Predelay', 'FX_REFLECTION': 'Reflect',
}
VOICE_GROUPS = ['Oscillator', 'Amp envelope', 'Pitch & velocity', 'FM', 'Transient', 'Filter', 'LFO', 'Output']
NOISE_GROUPS = {3: 'Mod oscillators'}  # cymbal and hi-hat use sub page 4 for their modulator oscillators
SKIP_IN_EDITOR = {'PAR_TRACK_LENGTH', 'PAR_VOL1', 'PAR_VOL2', 'PAR_VOL3', 'PAR_VOL4', 'PAR_VOL5', 'PAR_VOL6',
                  'PAR_PAN1', 'PAR_PAN2', 'PAR_PAN3', 'PAR_PAN4', 'PAR_PAN5', 'PAR_PAN6',
                  'PAR_AUDIO_OUT1', 'PAR_AUDIO_OUT2', 'PAR_AUDIO_OUT3', 'PAR_AUDIO_OUT4', 'PAR_AUDIO_OUT5', 'PAR_AUDIO_OUT6'}

def main():
    P = pages()
    names = set()
    voices = []
    for v in range(7):
        groups = []
        for g, sp in enumerate(P[v]):
            ctrls = []
            for t, p in zip(sp[:8], sp[8:16]):
                if t in ('TEXT_EMPTY', 'TEXT_SKIP') or p == 'PAR_NONE' or p in SKIP_IN_EDITOR: continue
                ctrls.append((LABEL.get(t[5:], t[5:].title()), p)); names.add(p)
            title = VOICE_GROUPS[g]
            if v >= 4 and g == 3: title = 'Mod oscillators'
            if v >= 4 and g == 2: title = 'Velocity'
            if ctrls: groups.append((title, ctrls))
        voices.append(groups)
    # the open hi-hat is a second sequencer track of voice 6: fold its own controls into voice 6
    hat, openHat = voices[5], voices.pop(6)
    for (t, oc), (_, hc) in zip(openHat, hat):
        have = {p for _, p in hc}
        for l, p in oc:
            if p not in have: hc.append((l + ' op' if l in ('MIDI ch', 'Note') else l, p))
    fx = []
    for sp in P[15]:
        ctrls = [(LABEL.get(t[5:], t[5:].title()), p) for t, p in zip(sp[:8], sp[8:16]) if t not in ('TEXT_EMPTY', 'TEXT_SKIP') and p != 'PAR_NONE']
        if ctrls: fx.append(ctrls); names.update(p for _, p in ctrls)
    extra = ['PAR_VOL%d' % i for i in range(1, 7)] + ['PAR_PAN%d' % i for i in range(1, 7)] + ['PAR_AUDIO_OUT%d' % i for i in range(1, 7)] + \
            ['PAR_SHUFFLE', 'PAR_ROLL', 'PAR_MORPH', 'PAR_VOICE_DECIMATION_ALL', 'PAR_MORPH_KIT_DEST'] + \
            ['PAR_MIDI_CHAN_%d' % i for i in range(1, 8)] + ['PAR_MIDI_NOTE%d' % i for i in range(1, 8)]
    names.update(extra)
    # resolve numbers
    with tempfile.TemporaryDirectory() as d:
        c = os.path.join(d, 'p.c')
        with open(c, 'w') as f:
            f.write('#include <stdio.h>\n#include "Parameters.h"\n#include "fmd_xparams.h"\nint main(void){\n')
            f.write('printf("FMD_XPAR_BASE %d\\nFMD_XPAR_END %d\\n", FMD_XPAR_BASE, FMD_XPAR_END);\n')
            for n in sorted(names): f.write(f'printf("{n} %d\\n", (int){n});\n')
            f.write('printf("END_OF_SOUND_PARAMETERS %d\\nNUM_PARAMS %d\\n", (int)END_OF_SOUND_PARAMETERS, (int)NUM_PARAMS);return 0;}\n')
        exe = os.path.join(d, 'p')
        subprocess.check_call([os.environ.get('CC', 'cc'), '-w', '-I' + os.path.join(ROOT, 'port/include'), '-I' + os.path.join(ROOT, 'firmware/Inc'), c, '-o', exe])
        num = dict(l.split() for l in subprocess.check_output([exe]).decode().split('\n') if l)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    L = ['// Generated by engine/tools/gen_layout.py from the LXR firmware menu table. Do not edit.', '#pragma once', '',
         'namespace fmd {', f'constexpr int kLxrEndOfSound = {num["END_OF_SOUND_PARAMETERS"]};', f'constexpr int kLxrNumParams = {num["FMD_XPAR_END"]}; // the firmware\'s {num["NUM_PARAMS"]} plus FMDrum81\'s own (fmd_xparams.h)', '']
    for n in sorted(names, key=lambda x: int(num[x])): L.append(f'constexpr int {n} = {num[n]};')
    L += ['', 'struct CtrlDef { const char* label; int lxr; };', 'struct GroupDef { const char* title; int n; CtrlDef ctrls[8]; };',
          'struct VoiceDef { int nGroups; GroupDef groups[8]; };', '', 'constexpr VoiceDef kVoices[6] = {']
    for groups in voices:
        L.append('  { %d, {' % len(groups))
        for title, ctrls in groups:
            cs = ', '.join('{"%s", %s}' % (l, p) for l, p in ctrls)
            L.append('    {"%s", %d, {%s}},' % (title, len(ctrls), cs))
        L.append('  } },')
    L.append('};')
    L += ['', '// FX bus: index = FX type (0 off, 1 distortion, 2 ring, 3 compressor, 4 delay, 5 reverb)',
          'struct FxDef { int n; CtrlDef ctrls[8]; };', 'constexpr FxDef kFx[%d] = {' % len(fx)]
    for ctrls in fx: L.append('  { %d, {%s} },' % (len(ctrls), ', '.join('{"%s", %s}' % (l, p) for l, p in ctrls)))
    L += ['};', '']
    # every parameter the plugin exposes to the host, with a readable name
    VN = ['Drum1', 'Drum2', 'Drum3', 'Snare', 'Cymbal', 'HiHat']
    GS = {'Oscillator': 'Osc', 'Amp envelope': 'Amp', 'Pitch & velocity': 'Mod', 'Velocity': 'Vel', 'FM': 'FM',
          'Mod oscillators': 'ModOsc', 'Transient': 'Click', 'Filter': 'Filter', 'LFO': 'LFO', 'Output': 'Out'}
    exposed, seen = [], set()
    for v, groups in enumerate(voices):
        for title, ctrls in groups:
            for l, p in ctrls:
                if p in seen: continue
                seen.add(p); exposed.append((p, f'{VN[v]} {GS[title]} {l}'))
        for i, (pre, lab) in enumerate([('PAR_VOL', 'Volume'), ('PAR_PAN', 'Pan'), ('PAR_AUDIO_OUT', 'Output')]):
            p = f'{pre}{v + 1}'; seen.add(p); exposed.append((p, f'{VN[v]} {lab}'))
    for ctrls in fx:
        for l, p in ctrls:
            if p in seen: continue
            if p.startswith('PAR_FX_P') and p[-1].isdigit():
                seen.add(p); exposed.append((p, 'FX Param ' + p[-1])); continue
            seen.add(p); exposed.append((p, 'FX ' + (l if p not in ('PAR_FX_DIST_TYPE', 'PAR_FX_DELAY_TYPE', 'PAR_FX_REVERB_TYPE') else {'PAR_FX_DIST_TYPE': 'Dist type', 'PAR_FX_DELAY_TYPE': 'Delay type', 'PAR_FX_REVERB_TYPE': 'Reverb type'}[p])))
    for p, n in [('PAR_SHUFFLE', 'Shuffle'), ('PAR_ROLL', 'Roll rate'), ('PAR_VOICE_DECIMATION_ALL', 'Bit rate all'),
                 ('PAR_MORPH', 'Morph'), ('PAR_MORPH_KIT_DEST', 'Morph target kit')]:
        if p not in seen: seen.add(p); exposed.append((p, n))
    # per-voice parameter tables (the firmware's numbering is not always consecutive)
    for arr, pre in [('kVolume', 'PAR_VOL'), ('kPan', 'PAR_PAN'), ('kAudioOut', 'PAR_AUDIO_OUT')]:
        L.append('constexpr int %s[6] = { %s };' % (arr, ', '.join('%s%d' % (pre, i) for i in range(1, 7))))
    L += ['constexpr int kMidiNote[7] = { %s };' % ', '.join('PAR_MIDI_NOTE%d' % i for i in range(1, 8)),
          'constexpr int kMidiChan[7] = { %s };' % ', '.join('PAR_MIDI_CHAN_%d' % i for i in range(1, 8)), '']
    # FMDrum81's own parameters (engine/port/include/fmd_xparams.h), appended so existing indices stay
    base = int(num['FMD_XPAR_BASE']); F = 11
    fields = ['Type', 'Out', 'Dry/wet', 'Dist type', 'Param 1', 'Param 2', 'Param 3', 'Param 4', 'Ratio', 'Wave', 'Delay type']
    fx1 = ['PAR_FX_TYPE', 'PAR_FX_ROUTING', 'PAR_FX_DRY_WET', 'PAR_FX_DIST_TYPE', 'PAR_FX_P1', 'PAR_FX_P2', 'PAR_FX_P3', 'PAR_FX_P4', 'PAR_FX_RATIO', 'PAR_FX_WAVE', 'PAR_FX_DELAY_TYPE']
    busRows = ['{ %s }' % ', '.join(fx1)]
    for fx in range(2, 5):
        nums = [base + (fx - 2) * F + f for f in range(F)]
        busRows.append('{ %s }' % ', '.join(map(str, nums)))
        exposed += [(str(n), f'FX{fx} {fields[f]}') for f, n in enumerate(nums)]
    modes = [base + 3 * F + b for b in range(4)]; sl = [base + 3 * F + 4 + v for v in range(6)]; sb = [base + 3 * F + 10 + v for v in range(6)]
    exposed += [(str(n), f'FX{b + 1} Mode') for b, n in enumerate(modes)]
    exposed += [(str(n), f'{VN[v]} Send') for v, n in enumerate(sl)]
    exposed += [(str(n), f'{VN[v]} Send bus') for v, n in enumerate(sb)]
    mst = [base + 3 * F + 16 + f for f in range(F)]; mvol = base + 4 * F + 16
    busRows.append('{ %s }' % ', '.join(map(str, mst)))
    exposed += [(str(n), f'Master FX {fields[f]}') for f, n in enumerate(mst) if f != 1]  # its output is always main
    exposed += [(str(mvol), 'Master volume')]
    L += ['// FX buses: FX1 is the firmware\'s own bus; FX2-FX4, the modes and the sends are FMDrum81 additions',
          'constexpr int kNumBuses = 4;      // FX1-FX4', 'constexpr int kMasterSlot = 4;    // kBusParams[4]: the master insert effect',
          'constexpr int kBusParams[5][11] = { %s };' % ', '.join(busRows), f'constexpr int kMasterVol = {mvol};',
          'constexpr int kBusMode[4] = { %s };' % ', '.join(map(str, modes)),
          'constexpr int kSendLevel[6] = { %s };' % ', '.join(map(str, sl)),
          'constexpr int kSendBus[6] = { %s };' % ', '.join(map(str, sb)),
          'constexpr int kOutFx1 = 6, kOutDirect = 10; // voice output values beyond the firmware\'s St1-R2', '']
    L += ['struct ExposedDef { int lxr; const char* name; };', f'constexpr int kNumExposed = {len(exposed)};',
          'constexpr ExposedDef kExposed[kNumExposed] = {']
    L += ['  {%s, "%s"},' % (p, n) for p, n in exposed]
    L += ['};', '} // namespace fmd', '']
    open(OUT, 'w').write('\n'.join(L))
    print('wrote', OUT, len(names), 'parameters')

if __name__ == '__main__':
    main()
