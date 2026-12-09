/* AbyssBox tests: the original ABYSS engine (github.com/Tentacletunes/abyss, GPL-3.0-only), rendered on the host.
 * Writes the voice sum (before LEVEL / FX) and the final output (L + R) / 2 as raw float32, and the parameters.
 *   cc -O2 -w -I<generated abyss_tables.h> -I<abyss>/firmware/dsp reference.c -o reference
 *   reference <preset> <mode> voice.f32 out.f32 <note> params.txt
 * mode 0: no noise, chaos or modulation, envelope flat, effects off   3: as 0 with noise and chaos
 *      4: as 3 with the delays   5: as 4 with the reverb   2: as stored, delays and reverb off   1: as stored */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "abyss_tables.h"
#include "abyss_dsp.c"
#include "abyss_presets.h"
int main(int argc, char **argv)
{
    /* ref <preset index> <mode 0 deterministic | 1 as stored | 2 stored, fx off> <out.f32 voice> <out.f32 final L> note params.txt */
    int k = atoi(argv[1]), mode = atoi(argv[2]), n = atoi(argv[5]), b, i;
    FILE *fv = fopen(argv[3], "wb"), *fo = fopen(argv[4], "wb");
    int32_t buf[2 * AB_BLOCK];
    dsp_init();
    ab_preset_values((uint32_t)k, ab.p);
    ab.master = 32767;
    if (mode == 0) { ab.p[P_ATK]=0; ab.p[P_SUS]=100; ab.p[P_ENVF]=0; ab.p[P_CHAOS] = 0; ab.p[P_NOISE] = 0; ab.p[P_L1DEPTH] = ab.p[P_L2DEPTH] = ab.p[P_RDEPTH] = 0; ab.p[P_EAMT] = 0; }
    if (mode == 3) { ab.p[P_ATK]=0; ab.p[P_SUS]=100; ab.p[P_ENVF]=0; ab.p[P_L1DEPTH] = ab.p[P_L2DEPTH] = ab.p[P_RDEPTH] = 0; ab.p[P_EAMT] = 0; }
    if (mode == 4) { ab.p[P_ATK]=0; ab.p[P_SUS]=100; ab.p[P_ENVF]=0; ab.p[P_L1DEPTH] = ab.p[P_L2DEPTH] = ab.p[P_RDEPTH] = 0; ab.p[P_EAMT] = 0; ab.p[P_RMIX] = 0; ab.p[P_RSIZE] = 0; ab.p[P_WIDTH] = 50; }
    if (mode == 5) { ab.p[P_ATK]=0; ab.p[P_SUS]=100; ab.p[P_ENVF]=0; ab.p[P_L1DEPTH] = ab.p[P_L2DEPTH] = ab.p[P_RDEPTH] = 0; ab.p[P_EAMT] = 0; ab.p[P_WIDTH] = 50; }
    if (mode != 1 && mode != 4 && mode != 5) { ab.p[P_WET] = 0; ab.p[P_RMIX] = 0; ab.p[P_RSIZE] = 0; ab.p[P_WIDTH] = 50; }
    ab.p[P_VOICES] = 1;
    { FILE *fp = fopen(argv[6], "w"); for (i = 0; i < P_COUNT; i++) fprintf(fp, "%d\n", ab.p[i]); fclose(fp); }
    long blocks = (long)(4.0 * AB_FS / AB_BLOCK), rel = (long)(2.5 * AB_FS / AB_BLOCK);
    ab.note = (uint8_t)n; ab.gate = 1; ab.trig++; ab.vel = 127;
    for (b = 0; b < blocks; b++) {
        if (b == rel && (mode == 1 || mode == 2)) ab.gate = 0;   /* (the comparisons hold the note) */
        dsp_render(buf, AB_BLOCK);
        for (i = 0; i < (int)AB_BLOCK; i++) {
            float v = ab_sum[i] / 32768.0f, o = (buf[2 * i] + buf[2 * i + 1]) / 65536.0f;
            fwrite(&v, 4, 1, fv); fwrite(&o, 4, 1, fo);
        }
    }
    fclose(fv); fclose(fo);
    printf("%s\n", AB_FACTORY[k].name);
    return 0;
}
