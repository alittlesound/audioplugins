/* Randomizes every sound + FX parameter repeatedly while triggering all voices; run under ASan/UBSan. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "fmd_engine.h"
#include "fmd_params.h"
#include "Parameters.h"
int main(int argc, char** argv) {
    fmd_engine_init("/tmp/fmd_data");
    srand(argc > 1 ? atoi(argv[1]) : 1);
    float L[64], R[64], aL[64], aR[64]; double peak = 0; long nans = 0;
    for (int round = 0; round < 300; round++) {
        for (int p = 1; p < END_OF_SOUND_PARAMETERS; p++) {
            if (p == PAR_NRPN_DATA_ENTRY_COARSE || p == PAR_NRPN_FINE || p == PAR_NRPN_COARSE || p == PAR_BANK_CHANGE) continue;
            int lo, hi; fmd_param_range(p, &lo, &hi);
            fmd_setParameter(p, lo + rand() % (hi - lo + 1));
        }
        for (int v = 0; v < 7; v++) fmd_triggerVoice(v % 6, 1 + rand() % 127, 30 + rand() % 60);
        for (int b = 0; b < 40; b++) {
            fmd_engine_render(L, R, aL, aR);
            for (int i = 0; i < 64; i++) { float x = fabsf(L[i]) + fabsf(R[i]) + fabsf(aL[i]) + fabsf(aR[i]); if (x != x) nans++; if (x > peak) peak = x; }
        }
    }
    printf("fuzz done peak %.3f nans %ld\n", peak, nans);
    return 0;
}
