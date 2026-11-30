// Alloy engine: the C interface the Mac plug-in calls (implemented at the end of alloy_engine.cc).
// Parameters are the MPC version's string keys and values (alloy_params.h); "state" gets and sets them all.
// One instance is never called from two threads at once: the plug-in calls it from the audio thread only.
#ifndef ALLOY_API_H_
#define ALLOY_API_H_
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void* alloy_create(double out_rate);                      // NULL if out of memory
void alloy_destroy(void* h);
void alloy_midi(void* h, const uint8_t* msg, int len);    // one complete MIDI message
void alloy_set(void* h, const char* key, const char* val);
int alloy_get(void* h, const char* key, char* buf, int len);
void alloy_render(void* h, float* l, float* r, int frames);
void alloy_render_i16(void* h, int16_t* lr, int frames); // the MPC version's output format, for tests
// Once per host block, before rendering it: song position in quarter notes (-1 if unknown), tempo, transport.
void alloy_song_pos(void* h, double ppq, double bpm, int playing);
int alloy_hold(void* h);         // HOLD as the engine has it (All Sound Off lets it go)
long alloy_strikes(void* h);     // times the gate has risen (for tests)
long alloy_resets(void* h);      // recoveries from a broken voice (must stay 0)
#ifdef __cplusplus
}
#endif
#endif
