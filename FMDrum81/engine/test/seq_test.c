/* Programs a 4-on-the-floor + snare + hats pattern, runs the internal clock at 120 BPM for 4 s,
 * and reports when each voice's output first rises (onset detection on the main mix). */
#include <stdio.h>
#include <math.h>
#include "fmd_engine.h"
#include "fmd_params.h"
#include "Parameters.h"
#include "Soundengine/Sequencer/sequencer.h"
int main(void) {
    fmd_engine_init("/tmp/fmd_data");
    for (int s = 0; s < 64; s += 4) seq_setMainStep(0, 0, s, 1);
    for (int s = 4; s < 64; s += 8) seq_setMainStep(0, 3, s, 1);
    for (int s = 2; s < 64; s += 4) seq_setMainStep(0, 5, s, 1);
    seq_setBpm(120);
    seq_setRunning(1);
    FILE* f = fopen("/tmp/fmd_seq.raw", "wb");
    float L[64], R[64], aL[64], aR[64]; float prev = 0; int onsets = 0; double lastOnset = -1;
    const int blocks = (int)(4.0 * 44140 / 64);
    for (int b = 0; b < blocks; b++) {
        fmd_engine_render(L, R, aL, aR);
        float e = 0; for (int i = 0; i < 64; i++) e += L[i] * L[i] + aL[i] * aL[i] + aR[i] * aR[i];
        e = sqrtf(e / 64);
        if (e > 0.02f && e > prev * 3.f && onsets < 24) { double t = b * 64 / 44140.0; printf("onset %.4fs (dt %.4f)\n", t, lastOnset < 0 ? 0 : t - lastOnset); lastOnset = t; onsets++; }
        prev = e; fwrite(L, 4, 64, f);
    }
    fclose(f);
    return 0;
}
