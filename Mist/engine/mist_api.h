// Mist engine: the C interface the Mac plug-in calls (implemented at the end of mist_engine.cc).
// Parameters are the MPC version's string keys and values (mist_params.h), plus "midi_pitch" (0 = any channel,
// 1..16) and "midi_trig" (0 = off, 1 = any channel, 2..17 = channels 1..16). "state" gets and sets them all.
// One instance is never called from two threads at once: the plug-in calls it from the audio thread only.
#ifndef MIST_API_H_
#define MIST_API_H_
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void* mist_create(double host_rate);                      // NULL if out of memory
void mist_destroy(void* h);
void mist_midi(void* h, const uint8_t* msg, int len);     // one complete MIDI message
void mist_set(void* h, const char* key, const char* val);
int mist_get(void* h, const char* key, char* buf, int len);
void mist_process(void* h, const float* in_l, const float* in_r, float* out_l, float* out_r, int frames);
void mist_process_i16(void* h, const int16_t* in_lr, int16_t* out_lr, int frames);   // the MPC's format, for tests
// Once per host block, before processing it: song position in quarter notes (-1 if unknown), tempo, transport.
void mist_song_pos(void* h, double ppq, double bpm, int playing);
int mist_note(void* h);              // the note Pitch Follow follows, -1 while the Root knob is used
int mist_freeze(void* h);            // FREEZE as the engine has it (it lets go when the buffer's format changes)
long mist_underruns(void* h);        // output blocks that came up short (must stay 0)
long mist_midi_trigs(void* h);       // notes that fired TRIG
double mist_latency_seconds(void);   // the effect's delay (the output queued ahead of the DSP)
#ifdef __cplusplus
}
#endif
#endif
