// Halo engine: the C interface the Mac plug-in calls (implemented at the end of halo_engine.cc).
// Parameters are the MPC version's string keys and values (halo_params.h); "state" gets and sets them all.
// One instance is never called from two threads at once: the plug-in calls it from the audio thread only.
#ifndef HALO_API_H_
#define HALO_API_H_
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void* halo_create(double out_rate);                       // NULL if out of memory
void halo_destroy(void* h);
void halo_midi(void* h, const uint8_t* msg, int len);     // one complete MIDI message
void halo_set(void* h, const char* key, const char* val);
int halo_get(void* h, const char* key, char* buf, int len);
void halo_render(void* h, float* l, float* r, int frames);
void halo_render_i16(void* h, int16_t* lr, int frames);  // the MPC version's output format, for tests
// Once per host block, before rendering it: song position in quarter notes (-1 if unknown), tempo, transport.
void halo_song_pos(void* h, double ppq, double bpm, int playing);
#ifdef __cplusplus
}
#endif
#endif
