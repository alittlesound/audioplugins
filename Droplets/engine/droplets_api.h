// Droplets engine: the C interface the Mac plug-in calls (implemented at the end of droplets_engine.cc).
// Parameters are the MPC version's string keys and values (droplets_params.h), plus "midi_pitch" (0 = any channel,
// 1..16) and "midi_seed" (0 = off, 1 = any channel, 2..17 = channels 1..16). "state" gets and sets the MPC set.
// One instance is never called from two threads at once: the plug-in calls it from the audio thread only.
#ifndef DROPLETS_API_H_
#define DROPLETS_API_H_
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void* droplets_create(double host_rate);                      // NULL if out of memory
void droplets_destroy(void* h);
void droplets_midi(void* h, const uint8_t* msg, int len);     // one complete MIDI message
void droplets_set(void* h, const char* key, const char* val);
int droplets_get(void* h, const char* key, char* buf, int len);
void droplets_process(void* h, const float* in_l, const float* in_r, float* out_l, float* out_r, int frames);
void droplets_process_i16(void* h, const int16_t* in_lr, int16_t* out_lr, int frames);   // the MPC's format, for tests
// Once per host block, before processing it: song position in quarter notes (-1 if unknown), tempo, transport.
void droplets_song_pos(void* h, double ppq, double bpm, int playing);
// A parameter the engine changed itself ("freeze", "seed_mode", or a "view..." label key): 1 and its key, else 0.
int droplets_changed(void* h, char* key, int len);
int droplets_note(void* h);              // the note Pitch Follow follows, -1 while the Root knob is used
float droplets_density_held(void* h);    // where delay mode's hysteresis holds Density (0..1), -1 while rebuilding
long droplets_underruns(void* h);        // output blocks that came up short (must stay 0)
long droplets_midi_seeds(void* h);       // notes that played SEED
long droplets_seed_gates(void* h);       // blocks with the SEED gate high
double droplets_latency_seconds(int quality);   // the effect's delay: the output queued ahead of the DSP, and the
                                                // middle of Worn Cassette's (quality 3) wandering tape delay
#ifdef __cplusplus
}
#endif
#endif
