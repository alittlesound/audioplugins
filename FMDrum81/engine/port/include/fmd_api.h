/* FMDrum81: the interface between the plugin (C++) and one copy of the ported LXR firmware (C).
 * The engine keeps all its state in globals, so the plugin build links several private copies and
 * each plugin instance uses one through this table.
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_API_H
#define FMD_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define FMD_API_VERSION 2
#define FMD_NUM_VOICES 6
#define FMD_NUM_TRACKS 7      /* hi-hat open has its own sequencer track */
#define FMD_NUM_STEPS 64
#define FMD_NUM_PATTERNS 64
#define FMD_NUM_KITS 64
#define FMD_SONG_LENGTH 64
#define FMD_SONG_END 64
#define FMD_SONG_LOOP 65

typedef struct FmdStep {
  uint8_t on;            /* main step active */
  uint8_t velocity;      /* 0-127 */
  uint8_t prob;          /* 0-100 */
  uint8_t note;          /* MIDI note */
  uint8_t ratchet;       /* 0 off, 1 x2, 2 x3, 3 x4, 4 x6, 5 x8 (the firmware's "flam") */
  int8_t shift;          /* -7..7 micro-timing */
  uint8_t ratchetChance; /* 0-100, FMDrum81 addition */
  uint8_t lock1Target;   /* modulation-target index, 0 = none */
  uint8_t lock1Value;
  uint8_t lock2Target;
  uint8_t lock2Value;
} FmdStep;

typedef struct FmdApi {
  int version;
  /* engine */
  void (*init)(const char* dataFolder);
  void (*render)(float* mainL, float* mainR, float* auxL, float* auxR); /* 64 frames at 44140 Hz */
  void (*midiIn)(uint8_t status, uint8_t d1, uint8_t d2);
  int (*midiOut)(uint8_t* status, uint8_t* d1, uint8_t* d2);
  void (*setFader)(int voice, float linear01);
  void (*setAuxAvailable)(int available); /* routes outputs 3/4 to the main pair when 0, like unplugged jacks */
  /* parameters (LXR parameter numbers) */
  int (*paramCount)(void);
  int (*paramDtype)(int paramNr);
  void (*paramRange)(int paramNr, int* lo, int* hi);
  int (*getParam)(int paramNr);
  void (*setParam)(int paramNr, int value);
  void (*paramText)(int paramNr, char* out, int n);
  void (*paramTextFor)(int paramNr, int value, char* out, int n);
  /* modulation targets (LFO, velocity and parameter-lock destinations) */
  int (*modTargetCount)(void);
  void (*modTargetName)(int idx, char* out, int n);
  int (*modTargetVoice)(int idx); /* 1-6, 0 for "off" */
  /* kits */
  void (*kitLoad)(int slot);
  void (*kitStore)(int slot);
  void (*kitName)(int slot, char* out, int n);
  void (*kitSetName)(int slot, const char* name);
  /* transport */
  void (*seqSetRunning)(int on);
  int (*seqIsRunning)(void);
  void (*seqSetTempo)(int bpm);
  void (*seqSetExtSync)(int on);
  void (*seqClock)(void);                 /* one 24-ppq MIDI clock pulse */
  void (*seqClockLate)(void);             /* a pulse that is late: play its step without the 96-ppq tick delay */
  void (*seqLocate)(uint32_t sixteenth);  /* next clock run triggers this step */
  void (*seqStopAndReset)(void);
  int (*seqPlayStep)(int track);          /* step being played (after direction), -1 if stopped */
  int (*seqActivePattern)(void);
  int (*seqPendingPattern)(void);
  void (*seqSetNextPattern)(int pattern);
  void (*seqSetMute)(int track, int muted);
  int (*seqIsMuted)(int track);
  void (*seqSetRoll)(int voice, int on);
  void (*seqTriggerVoice)(int voice, int velocity, int note);
  /* pattern data */
  void (*stepGet)(int pattern, int track, int step, FmdStep* out);
  void (*stepSet)(int pattern, int track, int step, const FmdStep* in);
  int (*trackLength)(int pattern, int track);
  void (*trackSetLength)(int pattern, int track, int length);
  int (*trackDirection)(int pattern, int track);
  void (*trackSetDirection)(int pattern, int track, int dir);
  void (*trackEuclid)(int pattern, int track, int length, int hits, int rotation);
  void (*trackClear)(int pattern, int track);
  void (*trackCopy)(int pattern, int srcTrack, int dstTrack);
  void (*patternClear)(int pattern);
  void (*patternCopy)(int src, int dst);
  int (*patternKit)(int pattern);
  void (*patternSetKit)(int pattern, int kit);
  /* song */
  int (*songGet)(int pos);
  void (*songSet)(int pos, int pattern);
  void (*songSetEnabled)(int on);
  int (*songIsEnabled)(void);
  /* whole-project state */
  int (*stateSize)(void);
  int (*stateSave)(uint8_t* buf, int size);
  int (*stateLoad)(const uint8_t* buf, int size);
  /* LXR-02 SD-card files (kits .SND, patterns .PAT) in the data folder */
  int (*fileImportKit)(const char* path, int slot);
  int (*fileExportKit)(const char* path, int slot);
  /* peak level of a voice (0-1) since the last call */
  float (*voicePeak)(int voice);
  /* version 2: 16 channels - 0-1 main, 2-13 voice 1-6 direct (stereo pairs), 14-15 aux; NULL entries skipped */
  void (*renderOuts)(float** outs);
  void (*setDirectAvailable)(int mask); /* bit v: voice v's output is connected; otherwise "Dir" plays on main */
  float (*masterPeak)(int ch); /* main output peak (0-1, after the master fader) since the last call */
  int (*modTargetParam)(int idx); /* the parameter a lock/modulation target changes */
} FmdApi;

#ifdef __cplusplus
}
#endif
#endif
