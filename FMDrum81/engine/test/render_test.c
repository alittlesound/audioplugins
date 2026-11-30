#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include "fmd_engine.h"
#include "Soundengine/Sequencer/sequencer.h"
static void wav_header(FILE* f, int frames, int rate) {
    int32_t data = frames * 4, riff = 36 + data, fmtLen = 16, srate = rate, brate = rate * 4;
    int16_t pcm = 1, ch = 2, align = 4, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmtLen, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&srate, 4, 1, f); fwrite(&brate, 4, 1, f);
    fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
}
int main(int argc, char** argv) {
    fmd_engine_init(argc > 2 ? argv[2] : "/tmp/fmd_data");
    const int blocks = (int)(4.0 * 44140 / 64);
    FILE* f = fopen(argc > 1 ? argv[1] : "/tmp/fmd_test.wav", "wb");
    wav_header(f, blocks * 64, 44140);
    float L[64], R[64], aL[64], aR[64]; double peak = 0, sum = 0;
    for (int b = 0; b < blocks; b++) {
        int t = b * 64; int beat = (int)(44140 * 0.25);  /* a hit every 250 ms, cycling the 6 voices */
        if (t % beat < 64) fmd_triggerVoice((t / beat) % 6, 100, 60);
        fmd_engine_render(L, R, aL, aR);
        for (int i = 0; i < 64; i++) {
            float l = L[i] + aL[i], r = R[i] + aR[i];
            if (fabsf(l) > peak) peak = fabsf(l); sum += l * l;
            int16_t s[2] = { (int16_t)(fmaxf(-1, fminf(1, l)) * 32767), (int16_t)(fmaxf(-1, fminf(1, r)) * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.3f rms %.4f\n", peak, sqrt(sum / (blocks * 64.0)));
    return 0;
}
