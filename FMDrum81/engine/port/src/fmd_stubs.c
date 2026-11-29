/* FMDrum81 desktop port: replacements for hardware drivers the firmware calls
 * (LCD, LEDs/buttons shift registers, UART/USB MIDI, trigger jacks, faders, codec).
 * SPDX-License-Identifier: GPL-3.0-only */
#include "stm32f7xx_hal.h"
#include "Soundengine/config.h"
#include "Soundengine/MIDI/MidiMessages.h"
#include "IO/DIO.h"
#include "fmd_port.h"

volatile uint32_t systick_ticks;
uint8_t din_inputData[NUM_INPUTS / 8];
uint8_t dout_outputData[NUM_OUTS / 8];
int16_t dma_buffer[OUTPUT_DMA_SIZE * 4];
int16_t dma_buffer2[OUTPUT_DMA_SIZE * 4];
volatile uint8_t bCurrentSampleValid;
uint8_t lcd_process_display_interrupt;
volatile uint8_t screensaver_Active;
uint8_t trigger_dividerClockOut1;
uint8_t trigger_clockReceived;
uint8_t trigger_prescalerClockInput;
uint8_t midi_process_block;

/* ---- faders: the LXR-02 has one volume fader per voice, read as value^2 ---- */
static float g_fader[6] = { 1, 1, 1, 1, 1, 1 };
void fmd_setFader(int idx, float linear01) { if (idx >= 0 && idx < 6) g_fader[idx] = linear01 * linear01; }
float adc_getFaderVolume(uint8_t idx) { return idx < 6 ? g_fader[idx] : 1.f; }

/* ---- MIDI out: collected so the plugin can forward it to the host ---- */
#define FMD_MIDI_Q 512
static MidiMsg g_midiQ[FMD_MIDI_Q];
static unsigned g_midiW, g_midiR;
static void pushMidi(MidiMsg m) { unsigned n = (g_midiW + 1) % FMD_MIDI_Q; if (n != g_midiR) { g_midiQ[g_midiW] = m; g_midiW = n; } }
void uart_sendMidi(MidiMsg msg) { pushMidi(msg); }
void usb_sendMidi(MidiMsg msg) { (void)msg; /* the hardware sends to both ports; keep one copy */ }
int fmd_popMidiOut(uint8_t* status, uint8_t* d1, uint8_t* d2)
{
    if (g_midiR == g_midiW) return 0;
    MidiMsg m = g_midiQ[g_midiR]; g_midiR = (g_midiR + 1) % FMD_MIDI_Q;
    *status = m.status; *d1 = m.data1; *d2 = m.data2; return 1;
}
void usb_tick(void) {}
void uart_processMidi(void) {}
void uart_checkAndParse(void) {}
void uart_clearFrontFifo(void) {}
void uart_sendFrontpanelByte(uint8_t data) { (void)data; }
void uart_sendFrontpanelSysExByte(uint8_t data) { (void)data; }

/* ---- LCD and screensaver: no display on the desktop ---- */
void lcd_string(const char* data) { (void)data; }
void lcd_setcursor(uint8_t x, uint8_t y) { (void)x; (void)y; }
void lcd_clear(void) {}
void lcd_home(void) {}
uint8_t lcd_turnOn_nonblock(uint8_t isOn, uint8_t cursorOn) { (void)isOn; (void)cursorOn; return 1; }
uint8_t lcd_setcursor_nonBlock(uint8_t x, uint8_t y) { (void)x; (void)y; return 1; }
uint8_t lcd_data_nonBlock(uint8_t data) { (void)data; return 1; }
void screensaver_touch(void) {}

/* ---- trigger jacks: not present ---- */
void trigger_reset(uint8_t value) { (void)value; }
void trigger_clockTick(uint8_t onOff, uint8_t cnt) { (void)onOff; (void)cnt; }

int CodecInit(void) { return 0; }
