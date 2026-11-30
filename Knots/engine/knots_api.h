// Knots engine: the C interface the Mac plug-in calls (implemented at the end of knots_engine.cc).
// Parameters are the MPC version's string keys and values (knots_params.h); "state" gets and sets them all.
// One instance is never called from two threads at once: the plug-in calls it from the audio thread only.
#ifndef KNOTS_API_H_
#define KNOTS_API_H_
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void* knots_create(double out_rate);                      // NULL if out of memory
void knots_destroy(void* h);
void knots_midi(void* h, const uint8_t* msg, int len);    // one complete MIDI message
void knots_set(void* h, const char* key, const char* val);
int knots_get(void* h, const char* key, char* buf, int len);
void knots_render(void* h, float* l, float* r, int frames);
void knots_render_i16(void* h, int16_t* lr, int frames); // the MPC version's output format, for tests
// Once per host block, before rendering it: song position in quarter notes (-1 if unknown), tempo, transport.
void knots_song_pos(void* h, double ppq, double bpm, int playing);
int knots_shown(void* h);        // the model sounding now (the chosen one, or where LFOs on Model have swept it)
int knots_hold(void* h);         // HOLD as the engine has it (All Sound Off lets it go)
int knots_decay_index(void* h);  // the envelope's decay as last used, 0..127 (with LFO modulation), for tests
#ifdef __cplusplus
}
#endif
#endif
