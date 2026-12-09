// AbyssBox tests: AbyssKernel.h alone on the host, from reference's parameter dump (the voice, no envelope)
//   kernel_test params.txt <note> out.f32 [sample rate]
#include "AbyssKernel.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
enum { P_OSC1, P_OSC2, P_OSC3, P_NOISE, P_MIX, P_CUTOFF, P_RES, P_WAVE1, P_WAVE2, P_WAVE3, P_PW, P_DETUNE, P_NTYPE, P_SUB,
       P_LVL1, P_LVL2, P_LVL3, P_ATK, P_DEC, P_SUS, P_REL, P_ENVF, P_FM, P_XMOD, P_RING, P_SYNC, P_CHAOS };
int main(int argc, char** argv)
{
    // kt params.txt note out.f32 [rate]
    std::vector<int> p; FILE* f = fopen(argv[1], "r"); int v; while (fscanf(f, "%d", &v) == 1) p.push_back(v); fclose(f);
    int note = atoi(argv[2]); double sr = argc > 4 ? atof(argv[4]) : abyss::kOrigRate;
    abyss::Voice vo; vo.init(sr, 0);
    abyss::Controls& c = vo.c;
    float det = (p[P_DETUNE] * 64 / 100) / 64.0f;
    c.pitch = note + p[P_OSC1]; c.tune2 = p[P_OSC2] + det; c.tune3 = p[P_OSC3] - det;
    for (int k = 0; k < 3; k++) c.wave[k] = p[P_WAVE1 + k];
    c.pw = p[P_PW] / 100.0f;
    float mixa = p[P_MIX] <= 50 ? 1 : (100 - p[P_MIX]) / 50.0f, mixb = p[P_MIX] >= 50 ? 1 : p[P_MIX] / 50.0f;
    c.gain[0] = p[P_LVL1] / 100.0f * mixa; c.gain[1] = p[P_LVL2] / 100.0f * mixb; c.gain[2] = p[P_LVL3] / 100.0f * mixb;
    c.gain[3] = p[P_SUB] / 100.0f * mixa; c.gain[4] = p[P_NOISE] / 100.0f;
    c.noiseType = p[P_NTYPE]; c.fm = p[P_FM] / 100.0f; c.xmod = p[P_XMOD] / 100.0f; c.ring = p[P_RING] / 100.0f;
    c.chaos = p[P_CHAOS] / 100.0f; c.sync = p[P_SYNC];
    c.cutoff = 10.0f * std::pow(900.0f, p[P_CUTOFF] / 127.0f); c.res = p[P_RES] / 100.0f; c.filterType = p[39];
    long n = (long)(4.0 * sr);
    FILE* o = fopen(argv[3], "wb");
    for (long i = 0; i < n; i++) { float y = vo.process(); fwrite(&y, 4, 1, o); }
    fclose(o);
}
