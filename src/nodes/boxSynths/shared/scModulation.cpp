//
//  scModulation.cpp
//  ofxOceanodeSuperCollider
//

#include "scModulation.h"
#include "scSnapshots.h"
#include "scMorphPolicies.h"
#include "ofxOceanodeNodeModel.h"
#include "ofxOceanodeModulationGui.h"
#include "../../../audio/scSynthStartup.h"
#include "../../../audio/scSynthControlBatch.h"
#include "../../../audio/scControlBusBatch.h"
#include "../../../ui/scEnvelopeCurve.h"
#include "../../../audio/scMorphWave.h"
#include <algorithm>
#include <cmath>
#include <random>
#include "../../../audio/scLive.h"

namespace {
float freshRandomSalt() {
    return 1.0f+float(std::random_device{}()>>8)*(8191.0f/16777216.0f);
}
std::vector<float> expand(const std::vector<float>& v, int n, float fallback = 0.0f) {
    if(v.empty()) return std::vector<float>(n, fallback);
    std::vector<float> out(v);
    out.resize(n, v.back());
    return out;
}
float first(const std::vector<float>& v, float fallback = 0.0f) { return v.empty() ? fallback : v[0]; }
float zoom() { return ofxOceanodeShared::getZoomLevel(); }
float gapW() { return 12.0f * zoom(); }
float colW(float w, int n) { return (w - gapW() * (n - 1)) / n; }

namespace pal {
const ImU32 canvas     = IM_COL32( 11,  12,  14, 255);
const ImU32 border     = IM_COL32( 46,  50,  58, 255);
const ImU32 grid       = IM_COL32(255, 255, 255,  14);
const ImU32 gridStrong = IM_COL32(255, 255, 255,  34);
const ImU32 header     = IM_COL32( 30,  32,  38, 255);
const ImU32 headerText = IM_COL32(205, 205, 215, 255);
const ImU32 textDim    = IM_COL32(150, 150, 160, 255);
const ImU32 accent     = IM_COL32(150, 165, 255, 255);
const ImU32 negative   = IM_COL32(236, 178,  96, 255);
const ImU32 lfo[8]     = {IM_COL32(100, 200, 255, 235), IM_COL32(255, 160, 80, 235),
                          IM_COL32(120, 230, 140, 235), IM_COL32(255, 110, 180, 235),
                          IM_COL32(186, 146, 232, 235), IM_COL32(236, 214, 96, 235),
                          IM_COL32(96, 200, 200, 235), IM_COL32(232, 120, 100, 235)};
const ImU32 env[4]     = {IM_COL32(236, 178, 96, 235), IM_COL32(96, 200, 176, 235),
                          IM_COL32(228, 122, 146, 235), IM_COL32(170, 208, 112, 235)};
}
void canvas(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    dl->AddRectFilled(a, b, pal::canvas, 3.0f * zoom());
    dl->AddRect(a, b, pal::border, 3.0f * zoom());
}

// the LFO shapes (the synth's maths), for the previews
float reflectUnit(float v) { return v + ((v < 0.f) * (0.f - v)) + ((v > 1.f) * (1.f - v)); }
float customPow(float value, float pow) {
    const float k1 = 2.0f * pow * 0.99999f;
    const float k2 = k1 / ((-pow * 0.999999f) + 1.0f);
    const float k3 = k2 * std::abs(value) + 1.0f;
    return value * (k2 + 1.0f) / std::max(k3, 1.0e-6f);
}
float biPow(float value, float b) { return reflectUnit((customPow(value * 2.0f - 1.0f, b) + 1.0f) * 0.5f); }
using scmorph::morph;

float quantizeLfo(float value, float steps) {
    const float q = std::clamp(steps, 1.f, 32.f), low = std::floor(q), mix = q-low;
    auto quantize = [value](float count){ return count < 2 ? value : std::min(std::floor(value*count), count-1)/(count-1); };
    return quantize(low)*(1-mix) + quantize(std::min(32.f, low+1))*mix;
}
float morphCentered(float ph, float round, float skew, float pw, float centered) {
    return morph(ph,round,skew,pw,false)*(1-centered)+morph(ph,round,skew,pw,true)*centered;
}
float perlin(float x, float seed) {
    auto grad = [seed](float k){ const float v = std::sin((k + seed) * 12.9898f) * 43758.5453f; return (v - std::floor(v)) * 2.0f - 1.0f; };
    const float i = std::floor(x), f = x - i;
    const float u = f * f * f * (f * (f * 6 - 15) + 10);
    const float n0 = grad(i) * f, n1 = grad(i + 1) * (f - 1);
    return ofClamp((n0 + (n1 - n0) * u) * 1.6f + 0.5f, 0.0f, 1.0f);
}
}

// Smooth 2D value noise, shared with the server's valueNoise2 function.
float scModulation::noise2(float x, float y, float salt) {
    // Stagger each voice's interpolation knots as well as its random values.
    // Unlike gradient noise, integer coordinates have no forced middle value.
    x += 0.371f - y * 0.754877666f;
    y += 0.619f;
    auto value = [salt](float cx, float cy){
        const float a = std::fmod(cx, 4096.0f), b = std::fmod(cy, 4096.0f);
        const float s = std::sin((a < 0 ? a + 4096.0f : a) * 12.9898f + (b < 0 ? b + 4096.0f : b) * 78.233f + salt) * 43758.5453f;
        return s - std::floor(s);
    };
    const float ix = std::floor(x), iy = std::floor(y), fx = x - ix, fy = y - iy;
    const float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    const float n00 = value(ix, iy), n10 = value(ix + 1, iy);
    const float n01 = value(ix, iy + 1), n11 = value(ix + 1, iy + 1);
    const float a = n00 + (n10 - n00) * u, b = n01 + (n11 - n01) * u;
    return ofClamp(a + (b - a) * v, 0.0f, 1.0f);
}

// What the shape goes through after the shape (or the noise): Gain, Steps,
// Pow, BiPow, as a transfer curve 0..1 -> 0..1 (the nodes that run the noise
// themselves read it as a table)
std::vector<float> scModulation::lfoTransfer(int li, int size) const {
    const float gain = first(lfoGain[li].get(), 1.0f), pw2 = first(lfoPow[li].get()), bp = first(lfoBiPow[li].get());
    const std::array<float, 9> key{gain, pw2, bp, (float)lfoSteps[li].get()};
    auto& cache = transferCache[li];
    const int count = std::max(2, size);
    if(cache.values.size() == (size_t)count && cache.key == key) return cache.values;
    std::vector<float> t(count);
    const float steps = lfoGeneratorValue(li, "steps", float(lfoSteps[li].get()));
    for(int i = 0; i < (int)t.size(); i++){
        float v = float(i) / (t.size() - 1);
        v = ofClamp((v - 0.5f) * gain + 0.5f, 0.0f, 1.0f);
        if(std::abs(pw2) > 1e-4f) v = reflectUnit(customPow(v, pw2));
        if(std::abs(bp) > 1e-4f) v = biPow(v, bp);
        v = quantizeLfo(v, steps);
        t[i] = ofClamp(v, 0.0f, 1.0f);
    }
    cache.key = key;
    cache.values = t;
    return t;
}

// ════════════════════════════════════════════════════════════════════════════
// Setup
// ════════════════════════════════════════════════════════════════════════════

void scModulation::setup(Host h, std::vector<Target> t, bool perVoiceLfo, bool hasVelocity, bool hasRandom) {
    host = h;
    targetList = std::move(t);
    perVoice = perVoiceLfo;
    velocity = hasVelocity;
    random = hasRandom;
    matrix.assign(sourceCount() * T(), 0.0f);
    routeBipolar.assign(sourceCount() * T(), 0);
    auto vec = [](ofParameter<std::vector<float>>& p, const std::string& name, float def, float lo, float hi) {
        p.set(name, {def}, {lo}, {hi});
    };
    for(int li = 0; li < MAX_LFOS; li++){
        const std::string L = "LFO" + ofToString(li + 1) + " ";
        const std::string X = nameSuffix;
        auto toLfo = [this, li]() {
            // Snapshot application writes typed editor switches first. Publish only
            // the final effective state in afterLoad/resend, never that interim switch.
            if(scSnapshots::applyingSnapshot()) return;
            generatorMorph.erase(lfoNoiseKeys[li]);
            cycleCache[li].values.clear(); transferCache[li].values.clear(); previewCache[li].valid = false;
            forStates([this, li](ofxSCServer* server, ServerState& st){ sendLfo(server, st, li); }); notify(); };
        auto toRamp=[this,toLfo](){
            if(scSnapshots::applyingSnapshot())return;
            forStates([this](ofxSCServer* sv,ServerState& st){updateSources(sv,st);});toLfo();
        };
        freshSeeds[li]=freshRandomSalt();
        lfoSeed[li].set(L+"Seed"+X,0,0,8388607);host.regI(lfoSeed[li],[this,li,toLfo](){if(lfoSeed[li].get()==0)freshSeeds[li]=freshRandomSalt();toLfo();});
        lfoRandomRepeat[li].set(L+"Random Repeat Loop"+X,false);host.regB(lfoRandomRepeat[li],toLfo);
        lfoTransport[li].set(L+"Transport"+X,false);host.regB(lfoTransport[li],toLfo);
        lfoRamp[li].set(L+"Ramp"+X,false);host.regB(lfoRamp[li],toRamp);
        lfoRampEnabled[li].set(L+"Ramp Enabled"+X,true);host.regB(lfoRampEnabled[li],toLfo);
        lfoRampRate[li].set(L+"Ramp Integrate"+X,false);host.regB(lfoRampRate[li],toLfo);
        lfoRampFrom[li].set(L+"Ramp From"+X,0,-8,8);host.regF(lfoRampFrom[li],toLfo);
        lfoRampTo[li].set(L+"Ramp To"+X,1,-8,8);host.regF(lfoRampTo[li],toLfo);
        lfoRampCurve[li].set(L+"Ramp Curve"+X,0,-8,8);host.regF(lfoRampCurve[li],toLfo);
        lfoRampOffset[li].set(L+"Ramp Offset"+X,0,-32,32);host.regF(lfoRampOffset[li],toLfo);
        lfoRampDuration[li].set(L+"Ramp Duration"+X,1,0.01f,512);host.regF(lfoRampDuration[li],toLfo);
        lfoRampEnd[li].set(L+"Ramp End"+X,0,0,3);host.regI(lfoRampEnd[li],toLfo);
        lfoRampBounds[li].set(L+"Ramp Bounds"+X,0,0,2);host.regI(lfoRampBounds[li],toLfo);
        // (ensembleLfos: 3 Restart, which runs ModLfoXE: the synth may change)
        lfoTrigger[li].set(L + "Trigger Mode" + X, 0, 0, ensembleLfos ? 3 : 2);
        host.regI(lfoTrigger[li], [this, toLfo](){ if(scSnapshots::applyingSnapshot()) return; forStates([this](ofxSCServer* sv, ServerState& st){ updateSources(sv, st); }); toLfo(); });
        lfoRestartBeats[li].set(L + "Restart Beats" + X, 0, 0, 512); host.regF(lfoRestartBeats[li], toLfo);
        lfoPhasePower[li].set(L + "Ramp Power" + X, 1, 0.125f, 8); host.regF(lfoPhasePower[li], toLfo);
        lfoSync[li].set(L + "Sync" + X, true);                    host.regB(lfoSync[li], toLfo);
        vec(lfoBeats[li], L + "Beats" + X, (float)(1 << std::min(li, 4)), 0.03125f, 512); host.regV(lfoBeats[li], toLfo);
        vec(lfoHz[li], L + "Hz" + X, 1, 0.0f, 50);                host.regV(lfoHz[li], toLfo);   // 0: still
        vec(lfoSH[li], L + "S&H" + X, 0, 0, 32);                  host.regV(lfoSH[li], toLfo);
        vec(lfoDetune[li], L + "Detune" + X, 0, 0, 8);            host.regV(lfoDetune[li], toLfo);
        lfoInit[li].set(L + "Phase" + X, 0.0f, 0.0f, 1.0f);       host.regF(lfoInit[li], toLfo);
        vec(lfoRound[li], L + "Round" + X, 0.5f, 0, 1);           host.regV(lfoRound[li], toLfo);
        vec(lfoSkew[li], L + "Skew" + X, 0, -1, 1);               host.regV(lfoSkew[li], toLfo);
        vec(lfoPw[li], L + "Width" + X, 0.5f, 0, 1);              host.regV(lfoPw[li], toLfo);
        lfoCentered[li].set(L + "Centered" + X, true);            host.regB(lfoCentered[li], toLfo);
        // Gain: the shape stretched around its middle and clipped at 0 / 1 (noise
        // rarely reaches them), before S&H, Pow and BiPow
        vec(lfoGain[li], L + "Gain" + X, 1, 1, 16);                host.regV(lfoGain[li], toLfo);
        vec(lfoPow[li], L + "Pow" + X, 0, -1, 1);                 host.regV(lfoPow[li], toLfo);
        vec(lfoBiPow[li], L + "BiPow" + X, 0, -1, 1);             host.regV(lfoBiPow[li], toLfo);
        lfoNoise[li].set(L + "Noise" + X, false);                 host.regB(lfoNoise[li], toLfo);
        lfoNoiseKeys[li] = lfoNoise[li].getEscapedName();         // the generator state's key, read per send
        lfoSHGlide[li].set(L + "S&H Glide" + X, 0.0f, 0.0f, 10.0f); host.regF(lfoSHGlide[li], toLfo);
        lfoNScale[li].set(L + "Noise Scale" + X, 1.0f, 0.0f, 10.0f); host.regF(lfoNScale[li], toLfo);
        // Smooth (s): a one-pole low-pass on the output, cutoff 1 / Smooth Hz (0: off)
        lfoSmooth[li].set(L + "Smooth" + X, 0.0f, 0.0f, 4.0f);   host.regF(lfoSmooth[li], toLfo);
        // Rate Wander: each voice's free-running rate + Wander x its own slow noise (Hz)
        lfoWander[li].set(L + "Wander" + X, 0.0f, 0.0f, 16.0f);  host.regF(lfoWander[li], toLfo);
        lfoWanderRate[li].set(L + "Wander Rate" + X, 0.5f, 0.0001f, 4.0f); host.regF(lfoWanderRate[li], toLfo);
        // Damp: a static gain across the voices, 1 at voice 1 falling to the last
        lfoDamp[li].set(L + "Damp" + X, false);                  host.regB(lfoDamp[li], toLfo);
        lfoDampCurve[li].set(L + "Damp Curve" + X, 0.0f, -1.0f, 1.0f); host.regF(lfoDampCurve[li], toLfo);
        lfoDampInvert[li].set(L + "Damp Invert" + X, false);     host.regB(lfoDampInvert[li], toLfo);
        // Random: each voice a new value per cycle (at its own phase): another SynthDef
        auto toRnd = [this, toLfo]() { forStates([this](ofxSCServer* sv, ServerState& st){ updateSources(sv, st); }); toLfo(); };
        lfoRndType[li].set(L + "Random Type" + X, 0, 0, 3);      host.regI(lfoRndType[li], toRnd);
        lfoRndSmooth[li].set(L + "Random Smooth" + X, 0.0f, 0.0f, 10.0f); host.regF(lfoRndSmooth[li], toLfo);
        // each voice its own random values unless asked for one value for all
        lfoRndSame[li].set(L + "Random Same" + X, false);        host.regB(lfoRndSame[li], toLfo);
        if(unifiedLfoModels){
            lfoModel[li].set(L + "Model" + X, 1, 0, ensembleLfos ? 4 : 3); host.regI(lfoModel[li], toRnd);
            lfoManual[li].set(L + "Value" + X, 0.0f, 0.0f, 1.0f); host.regF(lfoManual[li], toLfo);
        }
        // the ensemble LFO controls (ensembleLfos; registered for every host, neutral at their defaults): a change may
        // switch the LFO between ModLfoX and ModLfoXE (toRnd: the synths again)
        lfoExp[li].set(L + "Exp" + X, 1.0f, 0.01f, 100.0f);              host.regF(lfoExp[li], toRnd);
        lfoStepRound[li].set(L + "Steps Round" + X, false);              host.regB(lfoStepRound[li], toRnd);
        lfoSeq[li].set(L + "Sequence" + X, 0, 0, 3);                     host.regI(lfoSeq[li], toRnd);
        lfoOne[li].set(L + "One Value" + X, false);                      host.regB(lfoOne[li], toRnd);
        lfoOScale[li].set(L + "Out Scale" + X, 1.0f, -1.0f, 1.0f);       host.regF(lfoOScale[li], toRnd);
        lfoOOffset[li].set(L + "Out Offset" + X, 0.0f, -1.0f, 1.0f);     host.regF(lfoOOffset[li], toRnd);
        lfoDetCurve[li].set(L + "Detune Curve" + X, 1.0f, 1.0f, 4.0f);   host.regF(lfoDetCurve[li], toRnd);
        lfoGated[li].set(L + "Gated" + X, false);                        host.regB(lfoGated[li], toRnd);
        lfoGThresh[li].set(L + "Gate Threshold" + X, 0.01f, 0.0f, 1.0f); host.regF(lfoGThresh[li], toLfo);
        lfoGDecay[li].set(L + "Gate Decay" + X, 1.974f, 0.001f, 70.0f);  host.regF(lfoGDecay[li], toLfo);
        lfoGRelease[li].set(L + "Gate Release" + X, 0.784f, 0.001f, 70.0f); host.regF(lfoGRelease[li], toLfo);
        lfoAm[li].set(L + "AM" + X, 0.0f, 0.0f, 1.0f);                   host.regF(lfoAm[li], toRnd);
        lfoAmWave[li].set(L + "AM Wave" + X, 0, 0, 3);                   host.regI(lfoAmWave[li], toLfo);
        lfoAmLen[li].set(L + "AM Length" + X, 1.0f, 0.0f, 8.0f);         host.regF(lfoAmLen[li], toLfo);
        lfoAmPhase[li].set(L + "AM Phase" + X, 0.0f, 0.0f, 1.0f);        host.regF(lfoAmPhase[li], toLfo);
        lfoAmPow[li].set(L + "AM Power" + X, 1.0f, 0.0f, 10.0f);         host.regF(lfoAmPow[li], toLfo);
        lfoAmInv[li].set(L + "AM Invert" + X, false);                    host.regB(lfoAmInv[li], toLfo);
        // Steps: the output quantized to that many levels (0: smooth; server LFOs: ModLfoX)
        lfoSteps[li].set(L + "Steps" + X, 0, 0, 32);              host.regI(lfoSteps[li], toRnd);
        auto phases = [this]() { updatePhases(); notify(); };
        if(grainExtras){
            lfoRegion[li].set(L + "Smp" + X, false);          host.regB(lfoRegion[li], toLfo);
        }
        if(partialLfos){
            lfoPSpread[li].set(L + "Partial Spread" + X, 0.0f, -8.0f, 8.0f); host.regF(lfoPSpread[li], [this]() { notify(); });
            lfoPRand[li].set(L + "Partial Random" + X, 0.0f, 0.0f, 1.0f);  host.regF(lfoPRand[li], [this]() { notify(); });
        }
        lfoNWaves[li].set(L + "Spread" + X, 1.0f, 0.0f, (float)maxVoices);   host.regF(lfoNWaves[li], phases);
        lfoNorm[li].set(L + "Normalize" + X, false);              host.regB(lfoNorm[li], phases);
        lfoInvert[li].set(L + "Invert" + X, 0.0f, 0.0f, 1.0f);    host.regF(lfoInvert[li], phases);
        lfoSym[li].set(L + "Symmetry" + X, 0, 0, maxVoices / 2);              host.regI(lfoSym[li], phases);
        lfoShuffle[li].set(L + "Shuffle" + X, 0.0f, 0.0f, 1.0f);  host.regF(lfoShuffle[li], phases);
        lfoRand[li].set(L + "Random" + X, 0.0f, 0.0f, 1.0f);      host.regF(lfoRand[li], phases);
        lfoOffset[li].set(L + "Offset" + X, 0.0f, -maxVoices * 0.5f, maxVoices * 0.5f);   host.regF(lfoOffset[li], phases);
        lfoQuant[li].set(L + "Quantize" + X, maxVoices, 1, maxVoices);  host.regI(lfoQuant[li], phases);   // max: every voice its own step
        lfoComb[li].set(L + "Combination" + X, 0.0f, 0.0f, 1.0f); host.regF(lfoComb[li], phases);
        lfoModulo[li].set(L + "Modulo" + X, maxVoices, 1, maxVoices);   host.regI(lfoModulo[li], phases);  // max: no wrap
        lfoFold[li].set(L + "Fold" + X, 0, 0, maxVoices);                host.regI(lfoFold[li], phases);    // ensembleLfos: 0 the indexer
        lfoJitter[li].set(L + "Jitter" + X, 0.0f, 0.0f, 1.0f);           host.regF(lfoJitter[li], phases);
        auto& ix = lfoIndexers[li];
        ix.numWaves_Param = 1.0f; ix.normalize_Param = false; ix.indexInvert_Param = 0.0f; ix.symmetry_Param = 0;
        ix.wrapShuffle_Param = false; ix.indexShuffle_Param = 0.0f; ix.indexRand_Param = 0.0f; ix.indexOffset_Param = 0.0f;
        ix.indexQuant_Param = n(); ix.combination_Param = 0.0f; ix.modulo_Param = n(); ix.discrete_Param = false;
        ix.indexCountChanged(n());
        phaseKeyValid[li] = false;
    }
    for(int e = 0; e < MAX_ENVS; e++){
        auto& E = envs[e];
        const std::string L = "Env" + ofToString(e + 1) + " ";
        auto toEnv = [this, e]() { forStates([this, e](ofxSCServer* server, ServerState& st){ sendEnv(server, st, e); }); };
        E.transport.set(L+"Transport"+nameSuffix,false);host.regB(E.transport,toEnv);
        E.beats.set(L + "Beats" + nameSuffix, false); host.regB(E.beats, toEnv);
        E.delay.set(L + "Delay" + nameSuffix, 0.0f, 0.0f, 10.0f);
        E.hold.set(L + "Hold" + nameSuffix, 0.0f, 0.0f, 10.0f);
        if(envelopeStages){ host.regF(E.delay, toEnv); host.regF(E.hold, toEnv); }
        E.a.set(L + "Attack" + nameSuffix, 0.01f, 0.001f, 10.0f);          host.regF(E.a, toEnv);
        E.d.set(L + "Decay" + nameSuffix, 0.5f, 0.001f, 10.0f);            host.regF(E.d, toEnv);
        E.s.set(L + "Sustain" + nameSuffix, ofClamp(defaultEnvSustain, 0.0f, 1.0f), 0.0f, 1.0f); host.regF(E.s, toEnv);
        E.r.set(L + "Release" + nameSuffix, 0.5f, 0.001f, 20.0f);          host.regF(E.r, toEnv);
        E.ca.set(L + "Attack Curve" + nameSuffix, -4.0f, -12.0f, 12.0f);   host.regF(E.ca, toEnv);
        E.cd.set(L + "Decay Curve" + nameSuffix, -4.0f, -12.0f, 12.0f);    host.regF(E.cd, toEnv);
        E.cr.set(L + "Release Curve" + nameSuffix, -4.0f, -12.0f, 12.0f);  host.regF(E.cr, toEnv);
        E.vt.set(L + "Vel" + nameSuffix, 0.0f, 0.0f, 1.0f);                host.regF(E.vt, toEnv);
    }
    for(int k = 0; k < MAX_EXT; k++){
        vec(exts[k], "Ext " + ofToString(k + 1) + nameSuffix, 0, -1, 1);
        host.regV(exts[k], [this]() { forStates([this](ofxSCServer* sv, ServerState& st){ writeSources(sv, st); }); });
    }
    // the module's own controls: never targets of "Modulate"
    auto own = [this](const ofAbstractParameter& q){ if(!q.getName().empty()) ownKeys.insert(q.getEscapedName()); };
    for(int li = 0; li < MAX_LFOS; li++){
        for(auto* q : std::initializer_list<ofAbstractParameter*>{&lfoSeed[li],&lfoRandomRepeat[li],&lfoTransport[li],&lfoRamp[li],&lfoRampEnabled[li],&lfoRampRate[li],&lfoRampFrom[li],&lfoRampTo[li],&lfoRampCurve[li],&lfoRampOffset[li],&lfoRampDuration[li],&lfoRampEnd[li],&lfoRampBounds[li],&lfoTrigger[li], &lfoRestartBeats[li], &lfoPhasePower[li], &lfoSync[li], &lfoBeats[li], &lfoHz[li], &lfoSH[li],
                &lfoDetune[li], &lfoInit[li], &lfoRound[li], &lfoSkew[li], &lfoPw[li], &lfoCentered[li], &lfoGain[li],
                &lfoPow[li], &lfoBiPow[li], &lfoNoise[li], &lfoSHGlide[li], &lfoNScale[li], &lfoRegion[li], &lfoSteps[li],
                &lfoPSpread[li], &lfoPRand[li], &lfoNWaves[li], &lfoNorm[li], &lfoInvert[li], &lfoSym[li], &lfoShuffle[li],
                &lfoRand[li], &lfoOffset[li], &lfoQuant[li], &lfoComb[li], &lfoModulo[li], &lfoRndType[li], &lfoRndSmooth[li], &lfoRndSame[li],
                &lfoSmooth[li], &lfoWander[li], &lfoWanderRate[li], &lfoDamp[li], &lfoDampCurve[li], &lfoDampInvert[li],
                &lfoExp[li], &lfoStepRound[li], &lfoSeq[li], &lfoOne[li], &lfoOScale[li], &lfoOOffset[li], &lfoDetCurve[li], &lfoGated[li], &lfoGThresh[li], &lfoGDecay[li],
                &lfoGRelease[li], &lfoAm[li], &lfoAmWave[li], &lfoAmLen[li], &lfoAmPhase[li], &lfoAmPow[li], &lfoAmInv[li],
                &lfoFold[li], &lfoJitter[li]}) own(*q);
        if(unifiedLfoModels){ own(lfoModel[li]); own(lfoManual[li]); }
    }
    for(auto& E : envs) for(auto* q : std::initializer_list<ofAbstractParameter*>{&E.a, &E.d, &E.s, &E.r, &E.ca, &E.cd, &E.cr, &E.vt, &E.delay, &E.hold, &E.beats, &E.transport}) own(*q);
    for(auto& e : exts) own(e);
    updatePhases();
}

// ════════════════════════════════════════════════════════════════════════════
// Server side
// ════════════════════════════════════════════════════════════════════════════

void scModulation::forStates(const std::function<void(ofxSCServer*, ServerState&)>& f) {
    // A new voice count can precede its rebuild: never resize controls on the
    // old definitions, including LFO phase arrays sent by voicesChanged().
    for(auto& [server, st] : states) if(st.created && st.builtVoices == n()) f(server, st);
}
int scModulation::targetBus(ofxSCServer* server, int t) const {
    auto it = states.find(server);
    return (it != states.end() && it->second.modBlock) ? it->second.modBlock->index + t * busWidth : 0;
}
int scModulation::sourceBus(ofxSCServer* server, int s) const {
    auto it = states.find(server);
    return (it != states.end() && it->second.srcBlock) ? it->second.srcBlock->index + s * busWidth : 0;
}

void scModulation::sendVec(ofxSCSynth* s, const std::string& name, const std::vector<float>& v) {
    if(!s) return;
    if(v.size() <= 1) s->setMultiple(name, first(v), n());
    else s->set(name, expand(v, n()));
}

std::vector<float> scModulation::lfoHzFor(int li) const {
    const float bps = std::max(1.0f, currentBpm) / 60.0f;
    if(lfoRamp[li].get()) return std::vector<float>(n(),(lfoSync[li].get()?bps:1.0f)/std::max(0.01f,lfoRampDuration[li].get()));
    const auto& key = lfoNoiseKeys[li];
    if(generatorMorph.contains(key)){
        const auto& state = generatorMorph.at(key);
        auto hz = expand(scModulationMorph::numbers(state.at("hz")), n(), 0);
        const auto beats = expand(scModulationMorph::numbers(state.at("beatRate")), n(), 0);
        const auto regions = expand(scModulationMorph::numbers(state.at("regionRate")), n(), 0);
        const float seconds = regionSec ? std::max(.001f, regionSec()) : 1.f;
        for(size_t i = 0; i < hz.size(); ++i) hz[i] += beats[i] * bps + regions[i] / seconds;
        return hz;
    }
    if(grainExtras && lfoRegion[li].get()){
        // a cycle = Beats lengths of the region
        const float region = regionSec ? std::max(0.001f, regionSec()) : 1.0f;
        std::vector<float> hz = expand(lfoBeats[li].get(), n(), 1.0f);
        for(auto& v : hz) v = 1.0f / (std::max(v, 0.001f) * region);
        return hz;
    }
    std::vector<float> hz = expand(lfoSync[li].get() ? lfoBeats[li].get() : lfoHz[li].get(), n(), 1.0f);
    if(lfoSync[li].get()) for(auto& v : hz) v = bps / std::max(v, 0.001f);
    return hz;
}
std::vector<float> scModulation::lfoShFor(int li) const {
    const float bps = std::max(1.0f, currentBpm) / 60.0f;
    const auto& key = lfoNoiseKeys[li];
    if(generatorMorph.contains(key)){
        const auto& state = generatorMorph.at(key);
        auto hz = expand(scModulationMorph::numbers(state.at("shHz")), n(), 0);
        const auto beats = expand(scModulationMorph::numbers(state.at("shBeatRate")), n(), 0);
        for(size_t i = 0; i < hz.size(); ++i) hz[i] += beats[i] * bps;
        return hz;
    }
    std::vector<float> sh = expand(lfoSH[li].get(), n(), 0.0f);
    if(lfoSync[li].get()) for(auto& v : sh) v *= bps;
    return sh;
}

std::vector<float> scModulation::slice(const std::vector<float>& v, int c) const {
    const auto all = expand(v, n());
    const int a = c * CHUNK;
    return std::vector<float>(all.begin() + a, all.begin() + a + chunkN(c));
}

void scModulation::sendLfo(ofxSCServer* server, ServerState& st, int li) {
    if(st.builtVoices != n()) return;
    for(int c = 0; c < (int)st.lfo[li].size(); c++) sendLfoPart(server, st, li, c);
}

// Copy c of LFO li: voices c * CHUNK on
void scModulation::sendLfoPart(ofxSCServer* server, ServerState& st, int li, int c) {
    auto* s = c < (int)st.lfo[li].size() ? st.lfo[li][c] : nullptr;
    if(!s) return;
    if((int)st.lfoSent[li].size() <= c) st.lfoSent[li].resize(c + 1);
    // Cached: a morph frame sends only the controls whose values changed.
    scSynthControlBatch controls(s, server, &st.lfoSent[li][c]);
    controls.set("transport",followsTransport(li)?1.0f:0.0f);
    controls.set("transportbus",st.clockBus?float(st.clockBus->index):0.0f);
    // each rate once per send (they were evaluated twice, for cpb and freq)
    const auto hz=lfoSlice(li, lfoHzFor(li),c), sh=lfoSlice(li, lfoShFor(li),c);
    auto cpb=hz;for(auto& x:cpb)x*=60.0f/std::max(1.0f,currentBpm);
    controls.set("repeatloop",lfoRepeatsLoop(li)?1.0f:0.0f);
    controls.set("cpb",cpb);
    auto shcpb=sh;for(auto& x:shcpb)x*=60.0f/std::max(1.0f,currentBpm);
    controls.set("shcpb",shcpb);
    if(lfoRamp[li].get()) {
        controls.set("out",st.srcBlock?st.srcBlock->index+li*busWidth+c*CHUNK:0);
        controls.set("gate",float(st.gateBus+c*CHUNK));
        controls.set("freq",hz);
        controls.set("phoff",lfoSlice(li, lfoPhases[li],c));
        controls.set("trigmode",float(lfoTrigger[li].get()));
        controls.set("reset",float(resetCounter));
        controls.set("restartsec",lfoRestartSeconds(li));
        controls.set("reportdone",stopGo && c==0?1.0f:0.0f);
        controls.set("enabled",lfoRampEnabled[li].get()?1.0f:0.0f);
        controls.set("from",lfoRampFrom[li].get());controls.set("to",lfoRampTo[li].get());
        controls.set("curve",lfoRampCurve[li].get());controls.set("offset",lfoRampOffset[li].get());
        controls.set("pow",lfoSlice(li, lfoPow[li].get(),c));
        controls.set("bipow",lfoSlice(li, lfoBiPow[li].get(),c));
        controls.set("ratemode",lfoRampRate[li].get()?1.0f:0.0f);
        controls.set("ending",float(lfoRampEnd[li].get()));controls.set("bounds",float(lfoRampBounds[li].get()));
        controls.send();return;
    }
    const bool blended = generatorMorph.contains(lfoNoiseKeys[li]);
    const bool held = manualLfo(li) && !blended;   // a still manual LFO: its value as the phase
    const int k = oneValue(li) ? 1 : chunkN(c);
    const std::vector<float> zero(k, 0.0f);
    auto vec = [&](const char* name, const std::vector<float>& v, float heldValue){
        controls.set(name, held ? std::vector<float>(k, heldValue) : lfoSlice(li, v, c));
    };
    controls.set("out", st.srcBlock ? st.srcBlock->index + li * busWidth + c * CHUNK : 0);
    controls.set("voffset", (float)(c * CHUNK));
    controls.set("freq", held ? zero : hz);
    controls.set("sh", held ? zero : sh);
    controls.set("freqdetune", held ? zero : lfoSlice(li, perVoice ? lfoDetune[li].get() : std::vector<float>{0.0f}, c));
    controls.set("initphase", held ? lfoManual[li].get() * 0.5f : lfoInit[li].get());
    vec("round", lfoRound[li].get(), 0.0f);
    vec("skew", lfoSkew[li].get(), 0.0f);
    vec("pw", lfoPw[li].get(), 0.5f);
    controls.set("centered", held ? 1.0f : lfoGeneratorValue(li, "centered", lfoCentered[li].get() ? 1.f : 0.f));
    vec("gain", lfoGain[li].get(), 1.0f);
    vec("pow", lfoPow[li].get(), 0.0f);
    vec("bipow", lfoBiPow[li].get(), 0.0f);
    controls.set("noise", !held && effectiveNoise(li) ? 1.0f : 0.0f);
    controls.set("shglide", lfoSHGlide[li].get());
    controls.set("nscale", perVoice ? lfoNScale[li].get() : 0.0f);
    controls.set("seed",lfoNoiseSeed(li));
    controls.set("phoff", perVoice && !held ? lfoSlice(li, sentPhases(li), c) : zero);
    controls.set("reset", (float)resetCounter);
    controls.set("gate", float(st.gateBus + c * CHUNK));
    controls.set("trigmode", float(lfoTrigger[li].get()));
    controls.set("restartsec", lfoRestartBeats[li].get() * 60.0f / std::max(1.0f,currentBpm));
    controls.set("phasepower", lfoPhasePower[li].get());
    controls.set("rtype", held ? 0.0f : (float)effectiveRandom(li));     // ModLfoX only
    controls.set("steps", held ? 0.0f : lfoGeneratorValue(li, "steps", float(lfoSteps[li].get())));
    controls.set("rsmooth", lfoRndSmooth[li].get());
    controls.set("rshare", perVoice ? lfoGeneratorValue(li, "shared", lfoRndSame[li].get() ? 1.f : 0.f) : 1.f);   // ModLfoX only
    controls.set("hold", held ? 1.0f : 0.0f);
    controls.set("modeweights", lfoModeWeights(li));
    controls.set("manualvalue", lfoManualValue(li));
    // Smooth, Rate Wander, Damp (ModLfoX; their defaults leave the output untouched).
    // One LFO for all voices (perVoice false): no per-voice wander or taper.
    controls.set("smooth", lfoSmooth[li].get());
    controls.set("wander", perVoice && !held ? lfoWander[li].get() : 0.0f);
    controls.set("wanderrate", lfoWanderRate[li].get());
    controls.set("vgain", lfoSlice(li, lfoDampGains(li), c));
    if(st.lfoDef[li] == "ModLfoXE"){   // the ensemble controls (ModLfoXE only)
        controls.set("retrig", float(retrigCounter));
        controls.set("detunecurve", lfoDetCurve[li].get());
        controls.set("exp", held ? 1.0f : lfoExp[li].get());
        controls.set("stepround", lfoStepRound[li].get() ? 1.0f : 0.0f);
        controls.set("rseq", float(lfoSeq[li].get()));
        controls.set("oscale", lfoOScale[li].get());
        controls.set("ooffset", lfoOOffset[li].get());
        controls.set("amamt", lfoAm[li].get());
        controls.set("amwave", float(lfoAmWave[li].get()));
        controls.set("amlen", lfoAmLen[li].get());
        controls.set("amphase", lfoAmPhase[li].get());
        controls.set("ampow", lfoAmPow[li].get());
        controls.set("aminv", lfoAmInv[li].get() ? 1.0f : 0.0f);
        controls.set("amvoices", float(n()));
        const int at = amPhaseTarget ? amPhaseTarget(li) : -1;
        controls.set("amphasebus", at >= 0 && at < T() && st.modBlock ? float(st.modBlock->index + at * busWidth + c * CHUNK) : -1.0f);
        controls.set("gated", lfoGated[li].get() ? 1.0f : 0.0f);
        controls.set("gthresh", lfoGThresh[li].get());
        controls.set("gdecay", lfoGDecay[li].get());
        controls.set("grelease", lfoGRelease[li].get());
    }
    controls.send();
}

std::vector<float> scModulation::lfoSlice(int li, const std::vector<float>& v, int c) const {
    if(!oneValue(li)) return slice(v, c);
    return {v.empty() ? 0.0f : v[0]};
}

// ModLfoXE: an LFO that sets any of the ensemble controls (at their defaults ModLfoXE plays what ModLfoX plays)
bool scModulation::extendedLfo(int li) const {
    if(li < 0 || li >= MAX_LFOS) return false;
    return lfoTrigger[li].get() == 3 || std::abs(lfoExp[li].get() - 1.0f) > 1e-6f || std::abs(lfoOScale[li].get() - 1.0f) > 1e-6f
        || std::abs(lfoOOffset[li].get()) > 1e-6f || std::abs(lfoDetCurve[li].get() - 1.0f) > 1e-4f || lfoGated[li].get()
        || lfoAm[li].get() > 0.0f || lfoStepRound[li].get() || lfoSeq[li].get() > 0;
}

void scModulation::retrigger() {
    ++retrigCounter;
    forStates([this](ofxSCServer*, ServerState& st){
        for(int li = 0; li < lfoCount; li++){
            if(st.lfoDef[li] != "ModLfoXE" || lfoTrigger[li].get() != 3) continue;
            for(size_t c = 0; c < st.lfo[li].size(); c++) if(st.lfo[li][c]){
                st.lfo[li][c]->set("retrig", float(retrigCounter));
                if(c < st.lfoSent[li].size()) st.lfoSent[li][c]["retrig"] = {float(retrigCounter)};
            }
        }
    });
}

// Jitter: one fixed random phase offset per voice, -Jitter .. Jitter cycles (a hash of the Seed, or of the fresh seed)
std::vector<float> scModulation::lfoJitterOffsets(int li) const {
    std::vector<float> out(n(), 0.0f);
    const float j = lfoJitter[li].get();
    if(!(j > 0.0f)) return out;
    const float seed = lfoSeed[li].get() > 0 ? float(lfoSeed[li].get()) : freshSeeds[li];
    for(int i = 0; i < n(); i++){
        const float x = std::sin((i + 1) * 12.9898f + seed * 0.7131f + li * 3.17f) * 43758.5453f;
        out[i] = ((x - std::floor(x)) * 2.0f - 1.0f) * j;
    }
    return out;
}

// One value per cycle, from a hash of the LFO and the cycle (no state): the
// cards' pictures of a random LFO, two cycles wide
float scModulation::rndPreview(int li, float ph, int type, float smooth) const {
    auto value = [&](int cycle){ const float x = std::sin(cycle * 12.9898f + lfoNoiseSeed(li) * 7.13f) * 43758.5453f; return x - std::floor(x); };
    const float pos = ph * 2.0f;
    const int c = (int)std::floor(pos);
    const float f = pos - c;
    float stepped = value(c);
    if(smooth > 0.0f) stepped = value(c - 1) + (stepped - value(c - 1)) * (1.0f - std::exp(-f * 0.5f / std::max(1e-3f, smooth)));
    const float v0 = value(c - 2), v1 = value(c - 1), v2 = value(c), v3 = value(c + 1);
    const float cubic = ofClamp(v1 + 0.5f * f * ((v2 - v0) + f * ((2 * v0 - 5 * v1 + 4 * v2 - v3) + f * (3 * (v1 - v2) + v3 - v0))), 0.0f, 1.0f);
    if(type == 1) return stepped;
    if(type == 2) return cubic;
    const float j = stepped + cubic - 1.0f;
    return j - std::floor(j);
}

void scModulation::sendEnv(ofxSCServer* server, ServerState& st, int e) {
    if(st.builtVoices != n()) return;
    for(int c = 0; c < (int)st.env[e].size(); c++) sendEnvPart(server, st, e, c);
}

void scModulation::sendEnvPart(ofxSCServer* server, ServerState& st, int e, int c) {
    auto* s = c < (int)st.env[e].size() ? st.env[e][c] : nullptr;
    if(!s) return;
    if((int)st.envSent[e].size() <= c) st.envSent[e].resize(c + 1);
    auto& E = envs[e];
    scSynthControlBatch controls(s, server, &st.envSent[e][c]);
    auto fill = [&](const char* name, float v){ controls.set(name, std::vector<float>(chunkN(c), v)); };
    controls.set("gate", st.gateBus + c * CHUNK);
    controls.set("out", st.srcBlock ? st.srcBlock->index + (SRC_ENV + e) * busWidth + c * CHUNK : 0);
    const float timeScale=E.beats.get()?60.0f/std::max(1.0f,E.transport.get()?transportBpm:currentBpm):1.0f;
    fill("atk", E.a.get()*timeScale); fill("dec", E.d.get()*timeScale); fill("sus", E.s.get()); fill("rel", E.r.get()*timeScale);
    fill("delay", E.delay.get()*timeScale); fill("hold", E.hold.get()*timeScale);
    fill("cA", E.ca.get()); fill("cD", E.cd.get()); fill("cR", E.cr.get());
    // velocity tracking: the note's velocity (the velocity source, written by the node's gates)
    controls.set("velbus", st.srcBlock ? st.srcBlock->index + SRC_VEL * busWidth + c * CHUNK : 0);
    controls.set("veltrack", velocity ? E.vt.get() : 0.0f);
    controls.send();
}

void scModulation::writeSources(ofxSCServer* server, ServerState& st) {
    if(!st.srcBlock) return;
    scControlBusBatch batch(server);
    auto setn = [&](int bus, const std::vector<float>& values){
        auto& sent = st.busSent[bus];
        if(sent == values) return;
        sent = values;
        batch.set(bus, values);
    };
    for(int k = 0; k < MAX_EXT; k++){
        std::vector<float> v = expand(exts[k].get(), busWidth, 0.0f);
        for(auto& x : v) x = ofClamp(x, -1.0f, 1.0f);
        setn(st.srcBlock->index + (SRC_EXT + k) * busWidth, v);
    }
    std::vector<float> voice(busWidth, 0.0f);
    for(int i = 0; i < n(); i++) voice[i] = n() > 1 ? (float)i / (n() - 1) * 2.0f - 1.0f : 0.0f;
    setn(st.srcBlock->index + SRC_VOICE * busWidth, voice);
    batch.send();
}

void scModulation::bindRampCompletion(ServerState& st,int li) {
    st.rampDoneListeners[li].reset();
    if(!stopGo || !isRamp(li) || st.lfo[li].empty())return;
    st.rampDoneListeners[li]=std::make_unique<ofEventListener>(st.lfo[li][0]->newFeedbackMessage.newListener([this,li](ofxOscMessage& msg){
        if(msg.getAddress()=="/modRampDone" && li<lfoCount && isRamp(li) && rampEnabled(li) && rampEnding(li)==3 && lfoTriggerMode(li)>0 && stopGo)stopGo();
    }));
}

void scModulation::updateSources(ofxSCServer* server, ServerState& st) {
    if(st.builtVoices != n()) return;
    if(!st.created) return;
    auto trim = [](std::vector<ofxSCSynth*>& v, int keep){
        while((int)v.size() > keep){ if(v.back()){ v.back()->free(); delete v.back(); } v.pop_back(); }
    };
    for(int li = 0; li < MAX_LFOS; li++){
        auto& v = st.lfo[li];
        // LFO algorithms share ModLfoX and its clock. Selecting a Ramp
        // changes the source definition; routing IDs stay unchanged.
        const std::string wanted = lfoRamp[li].get()?"ModRamp":extendedLfo(li)?"ModLfoXE":"ModLfoX";
        const bool one = oneValue(li);
        if(!v.empty() && (st.lfoDef[li] != wanted || st.lfoOneBuilt[li] != one)) {st.rampDoneListeners[li].reset();trim(v,0);trim(st.fan[li],0);}   // legacy engine migration
        if(li>=lfoCount)st.rampDoneListeners[li].reset();
        const int copies = one ? 1 : chunks();
        trim(v, li < lfoCount ? copies : 0);
        while(li < lfoCount && (int)v.size() < copies){
            const int c = (int)v.size();
            st.lfoDef[li] = wanted;
            st.lfoOneBuilt[li] = one;
            if((int)st.lfoSent[li].size() <= c) st.lfoSent[li].resize(c + 1);
            st.lfoSent[li][c].clear();
            auto* s = new ofxSCSynth(one ? wanted + "1" : def(wanted, c), server);
            v.push_back(s);
            scStartConfiguredSynth(s, server, 1, st.sourceGroup, [&](){ sendLfoPart(server, st, li, c); });
            if(c==0)bindRampCompletion(st,li);
        }
        // One Value: the voice copied to every channel, right after the LFO
        auto& f = st.fan[li];
        trim(f, li < lfoCount && one && !v.empty() ? chunks() : 0);
        while(li < lfoCount && one && !v.empty() && v[0] && (int)f.size() < chunks()){
            const int c = (int)f.size();
            auto* s = new ofxSCSynth(def("ModFan", c), server);
            f.push_back(s);
            const int src = st.srcBlock ? st.srcBlock->index + li * busWidth : 0;
            scStartConfiguredSynth(s, server, 3, v[0]->nodeID, [&](){ s->set("src", float(src)); s->set("out", float(src + c * CHUNK)); });
        }
    }
    for(int e = 0; e < MAX_ENVS; e++){
        auto& v = st.env[e];
        trim(v, e < envCount ? chunks() : 0);
        while(e < envCount && (int)v.size() < chunks()){
            const int c = (int)v.size();
            if((int)st.envSent[e].size() <= c) st.envSent[e].resize(c + 1);
            st.envSent[e][c].clear();
            auto* s = new ofxSCSynth(def("ModEnv", c), server);
            v.push_back(s);
            scStartConfiguredSynth(s, server, 1, st.sourceGroup, [&](){ sendEnvPart(server, st, e, c); });
        }
    }
}

void scModulation::syncRoutes(ofxSCServer* server, ServerState& st) {
    if(st.builtVoices != n()) return;
    if(!st.created || !st.modBlock || !st.srcBlock) return;
    std::vector<bool> routed(T(), false);
    for(int s = 0; s < sourceCount(); s++){
        for(int t = 0; t < T(); t++){
            const int idx = s * T() + t;
            const float amount = matrix[idx];
            const bool used = sourceUsed(s) && std::abs(amount) > 1e-4f && !(skipRoute && skipRoute(s, t));
            const float bip = s < MAX_LFOS ? float(cellPolarity(s, t)) : 0.0f;   // 0 up, 1 around, 2 Down (ModRoute)
            auto it = st.routes.find(idx);
            if(used){
                routed[t] = true;
                if(it == st.routes.end()){
                    auto& parts = st.routes[idx];
                    for(int c = 0; c < chunks(); c++){
                        auto* r = new ofxSCSynth(def("ModRoute", c), server);
                        r->set("src", st.srcBlock->index + s * busWidth + c * CHUNK);
                        r->set("out", st.modBlock->index + t * busWidth + c * CHUNK);
                        r->set("bipolar", bip);
                        r->set("scale", targetList[t].range);
                        r->set("amount", amount);
                        r->set("decor", s == SRC_RND && !randomShared ? 1.0f : 0.0f);
                        r->set("salt", t * 7.31f + 1.0f);
                        r->createAndRun(1, st.routeGroup, true);
                        parts.push_back(r);
                    }
                    st.routeSent[idx] = {amount, s == SRC_RND && !randomShared ? 1.0f : 0.0f};
                    st.routeBip[idx] = bip;
                }else{
                    const float decor = s == SRC_RND ? (randomShared ? 0.0f : 1.0f) : 0.0f;
                    auto sent = st.routeSent.find(idx);
                    for(auto* r : it->second){
                        if(sent == st.routeSent.end() || sent->second.first != amount) r->set("amount", amount);
                        if(s == SRC_RND && (sent == st.routeSent.end() || sent->second.second != decor)) r->set("decor", decor);
                    }
                    st.routeSent[idx] = {amount, decor};
                    auto sentBip = st.routeBip.find(idx);
                    if(sentBip == st.routeBip.end() || sentBip->second != bip){ for(auto* r : it->second) r->set("bipolar", bip); st.routeBip[idx] = bip; }
                }
            }else if(it != st.routes.end()){
                for(auto* r : it->second){ r->free(); delete r; }
                st.routes.erase(it);
                st.routeSent.erase(idx);
                st.routeBip.erase(idx);
            }
        }
    }
    // a target with no route keeps its last value on its bus: zero it (and the
    // spare bus) once, when it loses its last route. Only routes write them.
    if((int)st.zeroed.size() != T() + 1) st.zeroed.assign(T() + 1, false);
    ofxOscMessage m;
    m.setAddress("/c_fill");
    for(int t = 0; t <= T(); t++){
        if(t < T() && routed[t]) { st.zeroed[t] = false; continue; }
        if(st.zeroed[t]) continue;
        st.zeroed[t] = true;
        m.addIntArg(st.modBlock->index + t * busWidth);
        m.addIntArg(busWidth);
        m.addFloatArg(0.0f);
    }
    if(m.getNumArgs() > 0) server->sendMsg(m);
}

void scModulation::create(ofxSCServer* server, int sourceGroup, int routeGroup, int gateBus) {
    auto& st = states[server];
    st.sourceGroup = sourceGroup;
    st.routeGroup = routeGroup;
    st.gateBus = gateBus;
    auto control = [&](ofxSCBus*& b, int channels){
        if(scLive::bus(server, b)) return;
        delete b;
        b = new ofxSCBus(RATE_CONTROL, channels, server);
        if(!scLive::bus(server, b)){ b->free(); delete b; b = nullptr; }
    };
    busWidth = fittedBusWidth();
    if(st.srcBlock && st.srcBlock->channels != sourceCount() * busWidth) allocBlocks(server, st);
    control(st.srcBlock, sourceCount() * busWidth);
    control(st.modBlock, (T() + 1) * busWidth);
    st.created = true;
    st.builtVoices = n();
    st.clearSent();
    updatePhases();          // as many offsets as voices now
    writeSources(server, st);
    updateSources(server, st);
    syncRoutes(server, st);
}

void scModulation::free(ofxSCServer* server, bool sendFree) {
    auto it = states.find(server);
    if(it == states.end()) return;
    auto& st = it->second;
    auto drop = [&](ofxSCSynth*& s){ if(s){ if(sendFree) s->free(); delete s; s = nullptr; } };
    for(auto& listener:st.rampDoneListeners)listener.reset();
    for(auto& v : st.lfo){ for(auto*& s : v) drop(s); v.clear(); }
    for(auto& v : st.fan){ for(auto*& s : v) drop(s); v.clear(); }
    for(auto& v : st.env){ for(auto*& s : v) drop(s); v.clear(); }
    for(auto& [idx, v] : st.routes) for(auto* r : v){ if(sendFree) r->free(); delete r; }
    st.routes.clear();
    auto bus = [&](ofxSCBus*& b){ if(b && scLive::bus(server, b)) b->free(); delete b; b = nullptr; };
    drop(st.clock);bus(st.clockBus);
    bus(st.srcBlock);
    bus(st.modBlock);
    states.erase(it);
}

bool scModulation::hasVoiceBank(ofxSCServer* server,int voices) const {
    auto it=states.find(server);
    return it!=states.end() && it->second.created && it->second.builtVoices==voices;
}

bool scModulation::adoptServerState(scModulation& source, ofxSCServer* server) {
    if(&source==this || !source.hasVoiceBank(server,n())) return false;
    auto it=source.states.find(server);
    free(server);
    states.emplace(server,std::move(it->second));
    source.states.erase(it);
    for(int li=0;li<MAX_LFOS;++li)bindRampCompletion(states.at(server),li);
    live=source.live;
    lfoPhases=source.lfoPhases;freshSeeds=source.freshSeeds;
    for(auto& pt:params) {
        auto match=std::find_if(source.params.begin(),source.params.end(),[&](const ParamTarget& other){return other.key==pt.key;});
        if(match!=source.params.end()) pt.voiceWritten=match->voiceWritten;
    }
    return true;
}

void scModulation::rebuild(ofxSCServer* server) {
    auto it = states.find(server);
    if(it == states.end() || !it->second.created) return;
    auto& st = it->second;
    for(int li = 0; li < MAX_LFOS; li++) lfoIndexers[li].indexCountChanged(n());
    phaseKeyValid.fill(false);
    for(auto& listener:st.rampDoneListeners)listener.reset();
    for(auto& v : st.lfo){ for(auto* s : v) if(s){ s->free(); delete s; } v.clear(); }
    for(auto& v : st.fan){ for(auto* s : v) if(s){ s->free(); delete s; } v.clear(); }
    for(auto& v : st.env){ for(auto* s : v) if(s){ s->free(); delete s; } v.clear(); }
    for(auto& [idx, v] : st.routes) for(auto* r : v){ r->free(); delete r; }
    st.routes.clear();
    // fitBusWidth: buses as wide as the new count (the node reads targetBus again)
    if(fittedBusWidth() != busWidth || (st.srcBlock && st.srcBlock->channels != sourceCount() * busWidth)){
        busWidth = fittedBusWidth();
        allocBlocks(server, st);
    }
    st.builtVoices = n();
    st.clearSent();
    updatePhases();
    writeSources(server, st);
    updateSources(server, st);
    syncRoutes(server, st);
}

// The source and target blocks at busWidth (new buses: nothing on them yet)
void scModulation::allocBlocks(ofxSCServer* server, ServerState& st) {
    auto control = [&](ofxSCBus*& b, int channels){
        if(b && scLive::bus(server, b)) b->free();
        delete b;
        b = new ofxSCBus(RATE_CONTROL, channels, server);
        if(!scLive::bus(server, b)){ b->free(); delete b; b = nullptr; }
    };
    control(st.srcBlock, sourceCount() * busWidth);
    control(st.modBlock, (T() + 1) * busWidth);
}

void scModulation::voicesChanged() {
    for(int li = 0; li < MAX_LFOS; li++) lfoIndexers[li].indexCountChanged(n());
    phaseKeyValid.fill(false);
    updatePhases();
}

void scModulation::setGateBus(ofxSCServer* server, int gateBus) {
    auto it = states.find(server);
    if(it == states.end()) return;
    it->second.gateBus = gateBus;
    for(int e = 0; e < MAX_ENVS; e++) sendEnv(server, it->second, e);
}

void scModulation::resend() {
    forStates([](ofxSCServer*, ServerState& st){ st.clearSent(); });
    sendChanged();
}

void scModulation::sendChanged() {
    forStates([this](ofxSCServer* server, ServerState& st){
        for(int li = 0; li < MAX_LFOS; li++) sendLfo(server, st, li);
        for(int e = 0; e < MAX_ENVS; e++) sendEnv(server, st, e);
        writeSources(server, st);
        syncRoutes(server, st);
    });
}

void scModulation::setBpm(float bpm) {
    // Hosts that follow the transport call this every frame: nothing to send
    // while the tempo stands (a new LFO synth gets its rate from sendLfoPart)
    if(bpm == currentBpm) return;
    currentBpm = bpm; notify();
    forStates([this](ofxSCServer* server, ServerState& st){
        for(int e=0;e<envCount;++e) if(envs[e].beats.get()) sendEnv(server,st,e);
        for(int li = 0; li < lfoCount; li++){
            const auto hz = lfoHzFor(li), sh = lfoShFor(li);
            for(int c = 0; c < (int)st.lfo[li].size(); c++) if(st.lfo[li][c]){
                st.lfo[li][c]->set("freq", lfoSlice(li, hz, c));
                st.lfo[li][c]->set("sh", lfoSlice(li, sh, c));
                st.lfo[li][c]->set("restartsec",lfoRestartBeats[li].get()*60.0f/std::max(1.0f,currentBpm));
                if(c < (int)st.lfoSent[li].size()){ st.lfoSent[li][c].erase("freq"); st.lfoSent[li][c].erase("sh"); st.lfoSent[li][c].erase("restartsec"); }
            }
        }
    });
}

void scModulation::resetLfos() {
    ++resetCounter;
    for(int li=0;li<MAX_LFOS;++li)if(lfoSeed[li].get()==0)freshSeeds[li]=freshRandomSalt();
    notify();
    forStates([this](ofxSCServer* server,ServerState& st){for(int li=0;li<MAX_LFOS;++li)sendLfo(server,st,li);});
}

// A published key of this instance (GrainBox: every engine has one, its names end in " 2", " 3"...)
bool scModulation::ownsKey(const std::string& key) const {
    std::string sfx = nameSuffix;
    std::replace(sfx.begin(), sfx.end(), ' ', '_');
    if(!sfx.empty()) return key.size() >= sfx.size() && key.compare(key.size() - sfx.size(), sfx.size(), sfx) == 0;
    const size_t u = key.find_last_of('_');
    if(u == std::string::npos || u + 1 >= key.size()) return true;
    return !std::all_of(key.begin() + u + 1, key.end(), [](char c){ return std::isdigit((unsigned char)c); });
}

void scModulation::sendMatrix() {
    forStates([this](ofxSCServer* sv, ServerState& st){ syncRoutes(sv, st); });
    syncCellParams();
    notify();
}

// ════════════════════════════════════════════════════════════════════════════
// Routing cells as node parameters
// ════════════════════════════════════════════════════════════════════════════

std::string scModulation::stableSourceName(int s) const {
    if(s < MAX_LFOS) return "LFO " + ofToString(s + 1);   // a Ramp keeps its LFO name: a parameter's name is for good
    return sourceName(s);
}

std::string scModulation::columnName(int column) const {
    if(column < 0) return "";
    if(column < T()) return targetList[column].name;
    const size_t i = (size_t)(column - T());
    return i < params.size() ? params[i].name : "";
}

int scModulation::cellColumn(const CellParam& c) const {
    if(c.target >= 0) return c.target < T() ? c.target : -1;
    for(size_t i = 0; i < params.size(); i++) if(params[i].key == c.columnKey) return T() + (int)i;
    return -1;
}

const scModulation::CellParam* scModulation::cellAt(int source, int column) const {
    for(const auto& [key, c] : cellParams) if(c.source == source && cellColumn(c) == column) return &c;
    return nullptr;
}

float scModulation::cellAmount(int source, int column) const {
    if(source < 0 || source >= sourceCount() || column < 0) return 0.0f;
    if(column < T()) return matrix[(size_t)source * T() + column];
    const size_t i = (size_t)(column - T());
    return i < params.size() ? params[i].amount[source] : 0.0f;
}

void scModulation::setCellAmount(int source, int column, float v) {
    if(source < 0 || source >= sourceCount() || column < 0) return;
    v = ofClamp(v, -1.0f, 1.0f);
    if(column < T()){
        float& cell = matrix[(size_t)source * T() + column];
        if(cell == v) return;
        cell = v;
        sendMatrix();
    }else{
        const size_t i = (size_t)(column - T());
        if(i >= params.size() || params[i].amount[source] == v) return;
        params[i].amount[source] = v;
        syncCellParams();
        notify();
    }
}

bool scModulation::cellIsBipolar(int source, int column) const {
    if(column < 0) return false;
    if(column < T()) return cellBipolar(source, column);
    const size_t i = (size_t)(column - T());
    return i < params.size() && params[i].bipolar[source];
}

void scModulation::setCellBipolar(int source, int column, bool b) {
    if(column < 0) return;
    if(column < T()){ const size_t i = (size_t)source * T() + column; if(i < routeBipolar.size()) routeBipolar[i] = b ? 1 : 0; }
    else{ const size_t i = (size_t)(column - T()); if(i < params.size()) params[i].bipolar[source] = b; }
}

ofParameter<float>* scModulation::cellParameter(int source, int column, bool create) {
    if(source < 0 || source >= sourceCount() || column < 0 || column >= T() + (int)params.size()) return nullptr;
    if(const CellParam* c = cellAt(source, column)) return c->p.get();
    if(!create) return nullptr;
    const std::string name = stableSourceName(source) + " to " + columnName(column) + nameSuffix;
    return createCell(source, column < T() ? column : -1, column < T() ? std::string() : params[column - T()].key, name);
}

ofParameter<float>* scModulation::createCell(int source, int target, const std::string& columnKey, const std::string& name) {
    if(!host.regF || name.empty()) return nullptr;
    CellParam c;
    c.source = source;
    c.target = target;
    c.columnKey = columnKey;
    c.p = std::make_unique<ofParameter<float>>();
    c.p->set(name, 0.0f, -1.0f, 1.0f);
    const std::string key = c.p->getEscapedName();
    auto known = cellParams.find(key);
    if(known != cellParams.end()) return known->second.p.get();
    const int column = cellColumn(c);
    if(column >= 0) c.p->setWithoutEventNotifications(cellAmount(source, column));
    ofParameter<float>* p = c.p.get();
    cellParams.emplace(key, std::move(c));
    ownKeys.insert(key);                                       // not a "Modulate with" target itself
    host.regF(*p, [this, key]() { cellParamChanged(key); });   // the host's registry: publish, timeline, MIDI, presets
    if(host.registryChanged) host.registryChanged();
    return p;
}

// The parameter was set (the node's widget, a cable, the timeline, a typed value)
void scModulation::cellParamChanged(const std::string& key) {
    if(cellSyncing) return;
    auto it = cellParams.find(key);
    if(it == cellParams.end()) return;
    // a recall / morph writes the matrix itself: the parameter follows it
    if(scSnapshots::applyingSnapshot()) return;
    const int column = cellColumn(it->second);
    if(column < 0) return;
    setCellAmount(it->second.source, column, it->second.p->get());
}

void scModulation::syncCellParams() {
    if(cellParams.empty() || cellSyncing) return;
    cellSyncing = true;
    for(auto& [key, c] : cellParams){
        const int column = cellColumn(c);
        if(column < 0) continue;
        const float v = cellAmount(c.source, column);
        if(std::abs(c.p->get() - v) > 1e-6f) c.p->set(v);   // notifies the node's cables
    }
    cellSyncing = false;
}

void scModulation::unpublishCells(const std::function<bool(const CellParam&)>& which) {
    if(!host.unpublish) return;
    for(const auto& [key, c] : cellParams) if(which(c)) host.unpublish(key);
}

// The cell's own entries, inside the host's menu of its parameter
void scModulation::drawCellMenuItems(const std::string& key) {
    auto it = cellParams.find(key);
    if(it == cellParams.end()) return;
    const CellParam& c = it->second;
    const int s = c.source, column = cellColumn(c);
    ImGui::Separator();
    if(column < 0){ ImGui::TextDisabled("Its column left the matrix"); return; }
    const float z = zoom();
    const int TT = T() + (int)params.size();
    ImGui::TextDisabled("%s -> %s", sourceName(s).c_str(), columnName(column).c_str());
    float e = cellAmount(s, column);
    ImGui::SetNextItemWidth(120 * z);
    if(ImGui::InputFloat("##cellAmount", &e, 0.05f, 0.1f, "%.3f")) setCellAmount(s, column, e);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Amount: -1..1 of the target's range");
    if(polarityEditable(s, column)){
        const bool bip = cellIsBipolar(s, column);
        auto polarityChanged = [this, column]() { if(column < T()) sendMatrix(); else notify(); };
        const bool down = column < T() && cellPolarity(s, column) == 2;
        if(ImGui::MenuItem("Unipolar: adds up from the value", nullptr, !bip && !down) && (bip || down)){ setCellBipolar(s, column, false); polarityChanged(); }
        if(ImGui::MenuItem("Bipolar: swings around the value", nullptr, bip) && !bip){ setCellBipolar(s, column, true); polarityChanged(); }
        if(column < T() && ImGui::MenuItem("Down: pulls down from the value (its top leaves it there)", nullptr, down) && !down){
            routeBipolar[(size_t)s * T() + column] = 2; polarityChanged();
        }
    }
    if(ImGui::MenuItem("Clear this source's row")){
        for(int k = 0; k < TT; k++){
            if(k < T()) matrix[(size_t)s * T() + k] = 0.0f; else params[k - T()].amount[s] = 0.0f;
        }
        sendMatrix();
    }
    if(ImGui::MenuItem("Clear this target's column")){
        for(int k = 0; k < sourceCount(); k++){
            if(column < T()) matrix[(size_t)k * T() + column] = 0.0f; else params[column - T()].amount[k] = 0.0f;
        }
        if(column < T()) sendMatrix(); else { syncCellParams(); notify(); }
    }
    if(column >= T() && ImGui::MenuItem(("Remove " + columnName(column) + " from the matrix").c_str())){
        removeParam((size_t)(column - T()));
        notify();
    }
}

// ── The LFOs for a node's own copies ─────────────────────────────────────────
float scModulation::lfoNoiseSeed(int li) const {
    if(lfoSeed[li].get()==0)return freshSeeds[li];
    uint32_t x=uint32_t(lfoSeed[li].get());
    x^=x>>16;x*=0x7feb352dU;x^=x>>15;x*=0x846ca68bU;x^=x>>16;
    return 1.0f+float(x&0x7fffffU)*(8191.0f/8388607.0f);
}
float scModulation::rampValue(int li,float phase) const {
    return scRamp::value(phase,lfoRampFrom[li].get(),lfoRampTo[li].get(),lfoRampCurve[li].get(),lfoRampOffset[li].get(),lfoRampRate[li].get(),lfoRampEnd[li].get(),lfoRampBounds[li].get(),first(lfoPow[li].get()),first(lfoBiPow[li].get()));
}
std::vector<float> scModulation::lfoTable(int li, int size) const {
    if(lfoRamp[li].get()) {
        std::vector<float> values(std::max(2,size));
        for(int i=0;i<int(values.size());++i) values[i]=scRamp::value(float(i)/(values.size()-1),lfoRampFrom[li].get(),lfoRampTo[li].get(),lfoRampCurve[li].get(),lfoRampOffset[li].get(),lfoRampRate[li].get(),0,0,first(lfoPow[li].get()),first(lfoBiPow[li].get()));
        return values;
    }
    if(manualLfo(li) && !generatorMorph.contains(lfoNoiseKeys[li])) return std::vector<float>(std::max(2,size),lfoManual[li].get());
    const float rnd = first(lfoRound[li].get(), 0.5f), sk = first(lfoSkew[li].get()), pw = first(lfoPw[li].get(), 0.5f);
    const float pw2 = first(lfoPow[li].get()), bp = first(lfoBiPow[li].get()), gain = first(lfoGain[li].get(), 1.0f);
    const std::array<float, 9> key{rnd, sk, pw, pw2, bp, gain,
        (effectiveNoise(li) ? 1.0f : 0.0f) + effectiveRandom(li) * 2.0f + lfoRndSmooth[li].get() * 10.0f, lfoCentered[li].get() ? 1.0f : 0.0f,
        (float)lfoSteps[li].get()};
    auto& cache = cycleCache[li];
    const int count = std::max(2, size);
    if(cache.values.size() == (size_t)count && cache.key == key && cache.phasePower==lfoPhasePower[li].get() && cache.trigger==lfoTrigger[li].get() && cache.seed==lfoNoiseSeed(li)) return cache.values;
    std::vector<float> t(count);
    const auto weights = lfoModeWeights(li);
    const float active = 1.0f - weights[5];
    const float seed = lfoNoiseSeed(li);
    // Generator values are JSON lookups: once per table, not per point
    const float centered = lfoGeneratorValue(li, "centered", lfoCentered[li].get() ? 1.f : 0.f);
    const float steps = lfoGeneratorValue(li, "steps", float(lfoSteps[li].get()));
    const float manual = lfoManualValue(li), smooth = lfoRndSmooth[li].get();
    for(int i = 0; i < (int)t.size(); i++){
        const float ph = float(i) / (t.size() - 1);
        float v;
        // noise: 4 Perlin steps per cycle, crossfaded into the next cycle's start so it loops
        v = weights[0] * morphCentered(std::pow(std::min(ph,0.999999f),lfoPhasePower[li].get()), rnd, sk, pw, centered)
          + weights[1] * (perlin(ph * 4.0f, seed) * (1.0f - ph) + perlin(ph * 4.0f - 4.0f, seed) * ph);
        for(int mode = 1; mode <= 3; ++mode) if(weights[mode + 1] > 0)
            v += weights[mode + 1] * rndPreview(li, ph, mode, smooth);
        v /= std::max(active, 1e-8f);
        v = ofClamp((v - 0.5f) * gain + 0.5f, 0.0f, 1.0f);
        if(std::abs(pw2) > 1e-4f) v = reflectUnit(customPow(v, pw2));
        if(std::abs(bp) > 1e-4f) v = biPow(v, bp);
        v = quantizeLfo(v, steps);
        t[i] = ofClamp(v, 0.0f, 1.0f) * active + weights[5] * manual;
    }
    if(lfoTrigger[li].get()!=2) t.back() = t.front();
    cache.key = key;
    cache.phasePower=lfoPhasePower[li].get();cache.trigger=lfoTrigger[li].get();cache.seed=lfoNoiseSeed(li);
    cache.values = t;
    return t;
}
float scModulation::lfoVoiceOffset(int li, int voice) const {
    return perVoice && voice >= 0 && voice < (int)lfoPhases[li].size() ? lfoPhases[li][voice] : 0.0f;
}
std::vector<float> scModulation::lfoVoiceOffsets(int li) const {
    return perVoice ? expand(lfoPhases[li], n()) : std::vector<float>(n(), 0.0f);
}
// Damp (Reaktor's): d = 1 - v / n (1 at voice 0), bent by the tension
// x (1 + a) / (1 + a |x|), a = 2k / (1 - k), k = 0.999 x Curve. Invert: 1 - that.
std::vector<float> scModulation::lfoDampGains(int li) const {
    const int count = n();
    std::vector<float> g(count, 1.0f);
    if(!perVoice || !lfoDamp[li].get()) return g;
    const float k = 0.999f * ofClamp(lfoDampCurve[li].get(), -1.0f, 1.0f), a = 2.0f * k / (1.0f - k);
    for(int v = 0; v < count; v++){
        const float d = 1.0f - float(v) / count;
        const float dp = d * (1.0f + a) / std::max(1.0e-6f, 1.0f + a * std::abs(d));
        g[v] = lfoDampInvert[li].get() ? 1.0f - dp : dp;
    }
    return g;
}
float scModulation::lfoSampleHold(int li) const {
    const auto sh = lfoShFor(li);
    return sh.empty() ? 0.0f : sh[0];
}
scModulation::EnvValues scModulation::envValues(int e) const {
    const auto& E = envs[e];
    const float ts=E.beats.get()?60.0f/std::max(1.0f,E.transport.get()?transportBpm:currentBpm):1.0f;
    return {E.a.get()*ts, E.d.get()*ts, E.s.get(), E.r.get()*ts, E.ca.get(), E.cd.get(), E.cr.get()};
}
std::vector<float> scModulation::extValues(int k) const {
    std::vector<float> v = expand(exts[k].get(), n(), 0.0f);
    for(auto& x : v) x = ofClamp(x, -1.0f, 1.0f);
    return v;
}
float scModulation::lfoRate(int li, int voice) const {
    const auto hz = lfoHzFor(li);
    return hz.empty() ? 1.0f : hz[std::clamp(voice, 0, (int)hz.size() - 1)];
}
float scModulation::lfoPhase(int li, int voice) const {
    const float off = perVoice && voice < (int)lfoPhases[li].size() ? lfoPhases[li][voice] : 0.0f;
    return (lfoRamp[li].get()?0:lfoInit[li].get()) + off;
}

void scModulation::updatePhases() {
    for(int li = 0; li < MAX_LFOS; li++){
        auto& ix = lfoIndexers[li];
        // the voice count can change before the node creates anything: the
        // indexer always as wide as the voices (else every voice the same phase)
        const bool resized = (int)ix.getIndexs().size() != n();
        if(resized) ix.indexCountChanged(n());
        ix.numWaves_Param = lfoNWaves[li].get();
        ix.normalize_Param = lfoNorm[li].get();
        ix.indexInvert_Param = lfoInvert[li].get();
        ix.symmetry_Param = std::min(lfoSym[li].get(), n() / 2);
        ix.indexOffset_Param = lfoOffset[li].get();
        ix.indexQuant_Param = lfoQuant[li].get() >= lfoQuant[li].getMax() ? n() : std::clamp(lfoQuant[li].get(), 1, n());
        ix.combination_Param = lfoComb[li].get();
        ix.modulo_Param = lfoModulo[li].get() >= lfoModulo[li].getMax() ? n() : std::clamp(lfoModulo[li].get(), 1, n());
        if(ix.indexShuffle_Param != lfoShuffle[li].get()){ ix.indexShuffle_Param = lfoShuffle[li].get(); ix.indexShuffleChanged(ix.indexShuffle_Param); }
        if(ix.indexRand_Param != lfoRand[li].get()){ ix.indexRand_Param = lfoRand[li].get(); ix.indexRandChanged(ix.indexRand_Param); }
        // Every morph frame lands here for all LFOs: the indexes (and so the
        // phases) only change with these inputs (the shuffle / random orders
        // change only with a count, shuffle or random change, all in the key)
        const std::array<float, 15> key{float(n()), ix.numWaves_Param, ix.normalize_Param ? 1.0f : 0.0f, ix.indexInvert_Param,
            float(ix.symmetry_Param), ix.indexOffset_Param, float(ix.indexQuant_Param), ix.combination_Param,
            float(ix.modulo_Param), ix.indexShuffle_Param, ix.indexRand_Param, float(lfoFold[li].get()), lfoJitter[li].get(),
            float(lfoSeed[li].get()), freshSeeds[li]};
        if(!resized && phaseKeyValid[li] && key == phaseKeys[li]) continue;
        phaseKeys[li] = key; phaseKeyValid[li] = true;
        ix.recomputeIndexs();
        // The same offsets unwrapped (the indexer wraps them into 0..1): a Random Same LFO reads
        // one random series at each voice's offset, so Spread 6 must reach 6 cycles further on
        // (a curve travelling across the voices), not repeat every sixth of them. The indexer is
        // linear in its wave count: run it with fewer waves (no wrap) and scale back up.
        {
            baseIndexer u = ix;
            const float k = std::ceil(std::max(1.0f, ix.numWaves_Param * float(ix.symmetry_Param + 1)
                                               * float(n()) / float(std::max(1, ix.indexQuant_Param)))) + 1.0f;
            u.numWaves_Param = ix.numWaves_Param / k;
            u.recomputeIndexs();
            lfoTravel[li] = expand(u.getIndexs(), n());
            for(auto& x : lfoTravel[li]) x *= k;
        }
        // Called on every afterLoad (each frame of a morph): send the phases
        // only when they moved. A new LFO synth gets them from sendLfoPart.
        auto phases = expand(ix.getIndexs(), n());
        // Fold > 0 (ensembleLfos): the ensemble's law instead of the indexer: voice i (from the last with Invert) +
        // Offset, folded back at Fold, wrapped at Modulo, x Spread / N
        if(lfoFold[li].get() > 0){
            const int N = n();
            const double fold = lfoFold[li].get(), spread = lfoNWaves[li].get();
            const int mod = ix.modulo_Param;
            for(int i = 0; i < N; i++){
                double k = (ix.indexInvert_Param >= 0.5f ? double(N - 1 - i) : double(i)) + lfoOffset[li].get();
                const double range2 = 2.0 * fold;   // SC's fold(0, Fold)
                double c = k - range2 * std::floor(k / range2);
                if(c > fold) c = range2 - c;
                if(mod < N) c = std::fmod(c, double(mod));
                const double ph = c * spread / N;
                phases[i] = float(ph - std::floor(ph));
            }
            lfoTravel[li] = phases;
        }
        // Jitter: each voice's fixed random offset on top (either law)
        if(lfoJitter[li].get() > 0.0f){
            const auto jit = lfoJitterOffsets(li);
            for(int i = 0; i < n(); i++){ phases[i] += jit[i]; phases[i] -= std::floor(phases[i]); }
            if(lfoTravel[li].size() == jit.size()) for(int i = 0; i < n(); i++) lfoTravel[li][i] += jit[i];
        }
        if(phases == lfoPhases[li] && !travelling(li)) continue;
        lfoPhases[li] = std::move(phases);
        forStates([this, li](ofxSCServer*, ServerState& st){
            for(int c = 0; c < (int)st.lfo[li].size(); c++) if(st.lfo[li][c]){
                st.lfo[li][c]->set("phoff", perVoice ? lfoSlice(li, sentPhases(li), c) : std::vector<float>(oneValue(li) ? 1 : chunkN(c), 0.0f));
                if(c < (int)st.lfoSent[li].size()) st.lfoSent[li][c].erase("phoff");
            }
        });
    }
}

int scModulation::transportBus(ofxSCServer* server) const {
    const auto it=states.find(server);return it!=states.end() && it->second.clockBus?it->second.clockBus->index:0;
}
float scModulation::lfoCyclesPerBeat(int li,int voice) const {return lfoRate(li,voice)*60.0f/std::max(1.0f,currentBpm);}
void scModulation::updateTransport() {
    if(!host.node)return;
    bool clocks=false,envTempo=false;
    for(int li=0;li<lfoCount;++li)clocks|=followsTransport(li);
    for(int e=0;e<envCount;++e)envTempo|=envs[e].beats.get() && envs[e].transport.get();
    if(!clocks && !envTempo){transportFollower.reset();return;}
    const auto frame=host.node->getFrameTransportState();
    if(frame.current.isPlaying && (!frame.previous.isPlaying || frame.current.generation!=frame.previous.generation)) {
        bool fresh=false;
        for(int li=0;li<lfoCount;++li)if(followsTransport(li) && lfoSeed[li].get()==0) {freshSeeds[li]=freshRandomSalt();fresh=true;}
        if(fresh) {
            forStates([this](ofxSCServer* sv,ServerState& st){for(int li=0;li<lfoCount;++li)if(followsTransport(li) && lfoSeed[li].get()==0)sendLfo(sv,st,li);});
            notify();
        }
    }
    if(frame.current.bpm>0 && frame.current.bpm!=transportBpm) {
        transportBpm=frame.current.bpm;
        forStates([this](ofxSCServer* sv,ServerState& st){for(int e=0;e<envCount;++e)if(envs[e].transport.get())sendEnv(sv,st,e);});
        notify();
    }
    if(!clocks){transportFollower.reset();return;}
    forStates([this](ofxSCServer* sv,ServerState& st){
        if(!st.created)return;
        if(!st.clock) {
            st.clockBus=new ofxSCBus(RATE_CONTROL,4,sv);
            st.clock=new ofxSCSynth("ModTransportClockV2",sv);
            scStartConfiguredSynth(st.clock,sv,0,st.sourceGroup,[&](){st.clock->set("out",st.clockBus->index);});
            transportFollower.requestAnchor();
            for(int li=0;li<lfoCount;++li)sendLfo(sv,st,li);
            notify();
        }
        if(!st.clock->isCreated())transportFollower.requestAnchor();
    });
    for(const auto& a:transportFollower.poll(frame)) {
        scTransportSync::AnchorScope scope(a);
        const auto anchor=transportStepClock.make(a.beat,a.discontinuity,a.playing);
        ++transportAnchorId;if(anchor.hard)++transportAnchorHard;
        forStates([&](ofxSCServer* sv,ServerState& st){if(st.clock && st.clock->isCreated()) {
            scSynthControlBatch c(st.clock,sv);c.set("bpm",a.bpm);c.set("run",a.playing?1.0f:0.0f);
            c.set("anchorRandomPos",float(scTransportSync::positiveMod(scTransportSync::unwrappedBeatAlong(frame.current,a.offsetSeconds),8192)));
            c.set("anchorPos",float(anchor.pos));c.set("anchorHard",float(transportAnchorHard));c.set("anchorId",float(transportAnchorId));c.send();
        }});
    }
}

void scModulation::update() {
    syncCellParams();   // hosts write matrix cells directly too (presets, morphs)
    updateTransport();
    applyParams();
    const bool forParams = paramsActive() && !liveHook;
    if(!showing && !forParams && !hasLfoOutputs()){ live.clear(); return; }
    // Read at 30 Hz for the editor or published output pins; every frame
    // while the sources move a control
    const float now = ofGetElapsedTimef();
    // 30 Hz for the parameter targets too: they are written at frame rate
    // from values that come back a frame later anyway
    if(now < nextLiveRead){ updateLfoOutputs(); return; }
    nextLiveRead = now + 1.0f / 30.0f;
    live.clear();
    for(auto& [server, st] : states){
        if(!st.created || !scLive::bus(server, st.srcBlock)) continue;
        live = st.srcBlock->readValues;
        // The source block reserves 16 channels for every possible source,
        // but the editor and parameter targets only use active sources and
        // the current voice count. Avoid a large /c_setn reply each refresh.
        for(int s = 0; s < sourceCount(); s++)
            if(sourceUsed(s)) server->requestControlValues(st.srcBlock->index + s * busWidth, n());
        break;
    }
    updateLfoOutputs();
}

scModulation::~scModulation() {
    // A removed pad / engine must also release its output pins. The containing
    // node owns its layout notification and is still alive here.
    if(host.node) for(int li = 0; li < MAX_LFOS; ++li)
        if(lfoOutputPins[li]) host.node->removeParameter(lfoOutputs[li].getName());
}

bool scModulation::hasLfoOutputs() const {
    for(const auto& pin : lfoOutputPins) if(pin) return true;
    return false;
}

bool scModulation::publishLfoOutput(int li, bool publish) {
    if(!host.node || li < 0 || li >= std::min((int)MAX_LFOS, maxLfos)) return false;
    auto& pin = lfoOutputPins[li];
    if(bool(pin) == publish) return false;
    if(publish){
        lfoOutputs[li].set("LFO " + ofToString(li + 1) + " Out" + nameSuffix,
                          std::vector<float>(perVoice ? n() : 1, 0.0f),
                          std::vector<float>{0.0f}, std::vector<float>{1.0f});
        pin = host.node->addOutputParameter(lfoOutputs[li],
            ofxOceanodeParameterFlags_DisableSavePreset | ofxOceanodeParameterFlags_DisableSaveProject);
        nextLiveRead = 0.0f;
        updateLfoOutputs();
    }else{
        if(pin->hasOutConnections()) return false;
        host.node->removeParameter(lfoOutputs[li].getName());
        pin.reset();
    }
    host.node->parameterGroupChanged.notify(host.node);
    return true;
}

void scModulation::updateLfoOutputs() {
    for(int li = 0; li < MAX_LFOS; ++li){
        if(!lfoOutputPins[li]) continue;
        // Match the top display, including AdditiveBox's per-partial bars.
        auto values = li < lfoCount && partialBars ? partialBars(li) : std::vector<float>{};
        if(values.empty()){
            values.resize(perVoice ? n() : 1, 0.0f);
            if(li < lfoCount) for(int v = 0; v < (int)values.size(); ++v) values[v] = liveValue(li, v);
        }
        for(auto& value : values) value = std::isfinite(value) ? ofClamp(value, 0.0f, 1.0f) : 0.0f;
        if(lfoOutputs[li].get() != values) lfoOutputs[li].set(values);   // the pins notify their cables
    }
}

void scModulation::saveLfoOutputs(ofJson& j) const {
    auto& list = j["modulationLfoOutputs"][nameSuffix] = ofJson::array();
    for(int li = 0; li < MAX_LFOS; ++li) if(lfoOutputPins[li]) list.push_back(li);
    // the Routing cells the node publishes (or the timeline / MIDI hold): their
    // parameters exist again before the host restores its published list
    auto& cells = j["modulationCells"][nameSuffix] = ofJson::array();
    if(!host.publishedKeys) return;
    const auto& keys = host.publishedKeys();
    for(const auto& [key, c] : cellParams){
        if(std::find(keys.begin(), keys.end(), key) == keys.end()) continue;
        cells.push_back(ofJson{{"source", c.source}, {"target", c.target}, {"column", c.columnKey}, {"name", c.p->getName()}});
    }
}

void scModulation::loadLfoOutputs(const ofJson& j) {
    std::set<int> wanted;
    if(j.contains("modulationLfoOutputs") && j["modulationLfoOutputs"].is_object()){
        const auto& outputs = j["modulationLfoOutputs"];
        if(outputs.contains(nameSuffix) && outputs[nameSuffix].is_array())
            for(const auto& li : outputs[nameSuffix]) if(li.is_number_integer()) wanted.insert(li.get<int>());
    }
    for(int li = 0; li < std::min((int)MAX_LFOS, maxLfos); ++li) publishLfoOutput(li, wanted.count(li) != 0);
    if(j.contains("modulationCells") && j["modulationCells"].is_object()){
        const auto& cells = j["modulationCells"];
        if(cells.contains(nameSuffix) && cells[nameSuffix].is_array())
            for(const auto& c : cells[nameSuffix]){
                if(!c.is_object() || !c.contains("name") || !c["name"].is_string()) continue;
                const int source = c.value("source", -1), target = c.value("target", -1);
                if(source < 0 || source >= sourceCount() || target >= T()) continue;
                createCell(source, target, c.value("column", std::string()), c["name"].get<std::string>());
            }
    }
}

float scModulation::liveValue(int source, int voice) const {
    if(liveHook) return liveHook(source, voice);
    const int i = source * busWidth + voice;
    return i < (int)live.size() ? live[i] : 0.0f;
}

// ════════════════════════════════════════════════════════════════════════════
// Sources, presets
// ════════════════════════════════════════════════════════════════════════════

std::string scModulation::sourceName(int s) const {
    if(s >= NUM_SOURCES) return s < sourceCount() ? extraSources[s - NUM_SOURCES] : "";
    if(s < MAX_LFOS) return (lfoRamp[s].get()?"Ramp ":"LFO ")+ofToString(s+1);
    if(s < SRC_VEL) return "Env " + ofToString(s - SRC_ENV + 1);
    if(s == SRC_VEL) return "Velocity";
    if(s == SRC_RND) return "Random";
    if(s < SRC_VOICE) return "Ext " + ofToString(s - SRC_EXT + 1);
    return "Voice";
}
bool scModulation::sourceUsed(int s) const {
    if(s >= NUM_SOURCES) return s < sourceCount();
    if(s < MAX_LFOS) return s < lfoCount;
    if(s < SRC_VEL) return s - SRC_ENV < envCount;
    if(s == SRC_VEL) return velocity;
    if(s == SRC_RND) return random;
    if(s < SRC_VOICE) return s - SRC_EXT < extCount;
    return n() > 1;
}
ImU32 scModulation::sourceColor(int s) const {
    if(s >= NUM_SOURCES) return pal::lfo[(s - NUM_SOURCES + 3) % MAX_LFOS];
    if(s < MAX_LFOS) return pal::lfo[s];
    if(s < SRC_VEL) return pal::env[s - SRC_ENV];
    return pal::headerText;
}

void scModulation::save(ofJson& j, const std::string& prefix) const {
    j[prefix + "Matrix"] = matrix;
    j[prefix + "Lfos"] = lfoCount;
    j[prefix + "Envs"] = envCount;
    j[prefix + "Exts"] = extCount;
    j[prefix + "Params"] = paramsJson();
    j[prefix + "RandomShared"] = randomShared;
    if(!generatorMorph.empty()) j[prefix + "Generators"] = generatorMorph;
}

std::vector<float> scModulation::fitMatrix(const std::vector<float>& m, int sources, int targets) {
    if(sources <= 0 || (int)m.size() == sources * targets || m.empty() || m.size() % sources != 0) return m;
    const int old = (int)m.size() / sources;
    if(old > targets) return m;
    std::vector<float> out(sources * targets, 0.0f);
    for(int s = 0; s < sources; s++) for(int t = 0; t < old; t++) out[s * targets + t] = m[s * old + t];
    return out;
}

void scModulation::load(const ofJson& j, const std::string& prefix) { loadState(j, prefix, true); }

bool scModulation::envRoutes(const ofJson& j, const std::string& prefix, int target) const {
    const auto key = prefix + "Matrix";
    if(!j.contains(key) || !j[key].is_array() || target < 0 || target >= T()) return false;
    const auto m = fitMatrix(scModulationMorph::numbers(j[key]), sourceCount(), T());
    if(m.size() % T() != 0) return false;
    int envs = envCount;
    if(j.contains(prefix + "Envs") && j[prefix + "Envs"].is_number()) envs = j[prefix + "Envs"].get<int>();
    envs = std::clamp(envs, 0, std::min((int)MAX_ENVS, maxEnvs));
    for(int e = 0; e < envs; ++e){
        const size_t i = size_t(SRC_ENV + e) * T() + target;
        if(i < m.size() && std::abs(m[i]) > 1e-4f) return true;
    }
    return false;
}

void scModulation::loadState(const ofJson& j, const std::string& prefix, bool generators) {
    if(generators) loadGeneratorState(j, prefix);
    if(generators) {
    for(int li=0;li<MAX_LFOS;++li) {
        if(!j.contains(lfoSeed[li].getEscapedName()))lfoSeed[li]=0;
        if(lfoSeed[li].get()==0)freshSeeds[li]=freshRandomSalt();
        if(!j.contains(lfoRandomRepeat[li].getEscapedName()))lfoRandomRepeat[li]=true;
        if(!j.contains(lfoTransport[li].getEscapedName()))lfoTransport[li]=false;
        if(!j.contains(lfoRamp[li].getEscapedName())) lfoRamp[li]=false;
        if(!j.contains(lfoTrigger[li].getEscapedName())) lfoTrigger[li]=0;
        if(!j.contains(lfoRestartBeats[li].getEscapedName())) lfoRestartBeats[li]=0;
        if(!j.contains(lfoPhasePower[li].getEscapedName())) lfoPhasePower[li]=1;
        // saved before Smooth / Wander / Damp existed: off
        if(!j.contains(lfoSmooth[li].getEscapedName())) lfoSmooth[li]=0;
        if(!j.contains(lfoWander[li].getEscapedName())) lfoWander[li]=0;
        if(!j.contains(lfoWanderRate[li].getEscapedName())) lfoWanderRate[li]=0.5f;
        if(!j.contains(lfoDamp[li].getEscapedName())) lfoDamp[li]=false;
        if(!j.contains(lfoDampCurve[li].getEscapedName())) lfoDampCurve[li]=0;
        if(!j.contains(lfoDampInvert[li].getEscapedName())) lfoDampInvert[li]=false;
        // saved before the ensemble controls existed: neutral
        auto neutral = [&](auto& p, auto v){ if(!j.contains(p.getEscapedName())) p = v; };
        neutral(lfoExp[li], 1.0f); neutral(lfoOScale[li], 1.0f); neutral(lfoOOffset[li], 0.0f); neutral(lfoDetCurve[li], 1.0f);
        neutral(lfoGated[li], false); neutral(lfoAm[li], 0.0f); neutral(lfoStepRound[li], false); neutral(lfoSeq[li], 0); neutral(lfoOne[li], false); neutral(lfoFold[li], 0); neutral(lfoJitter[li], 0.0f);
    }
    for(auto& E:envs) {if(!j.contains(E.beats.getEscapedName())) E.beats=false;
        if(!j.contains(E.transport.getEscapedName())) E.transport=false;}
    }
    auto count = [&](const std::string& k, int& v, int lo, int hi){
        if(j.contains(prefix + k) && j[prefix + k].is_number()) v = std::clamp(j[prefix + k].get<int>(), lo, hi);
    };
    count("Lfos", lfoCount, 0, std::min((int)MAX_LFOS, maxLfos));   // the node's own limits (GrainBox: 4 / 2 / 4)
    count("Envs", envCount, 0, std::min((int)MAX_ENVS, maxEnvs));
    count("Exts", extCount, 0, std::min((int)MAX_EXT, maxExts));
    if(j.contains(prefix + "Matrix") && j[prefix + "Matrix"].is_array()){
        try {
            auto m = j[prefix + "Matrix"].get<std::vector<float>>();
            m = fitMatrix(m, sourceCount(), T());
            rescaleSavedMatrix(m, j.contains(prefix + "Params") ? j[prefix + "Params"] : ofJson::array());
            if((int)m.size() == sourceCount() * T()) matrix = m;
        } catch(...) {}
    }
    loadParamsJson(j.contains(prefix + "Params") ? j[prefix + "Params"] : ofJson::array());
    randomShared = j.value(prefix + "RandomShared", false);
    syncCellParams();
}

void scModulation::afterLoad() {
    applyParamBases();
    syncCellParams();
    notify();
    updatePhases();
    forStates([this](ofxSCServer* server, ServerState& st){ updateSources(server, st); });
    // Every morph frame lands here: only values the server doesn't have yet.
    sendChanged();
}

// ════════════════════════════════════════════════════════════════════════════
// Any control as a target
// ════════════════════════════════════════════════════════════════════════════

bool scModulation::resolveParam(const std::string& key, ParamTarget& pt) const {
    if(ownKeys.count(key) || targetOfKey.count(key) || !host.control) return false;
    ofAbstractParameter* q = host.control(key);
    if(!q) return false;
    const std::string t = q->valueType();
    if(t == typeid(float).name()){
        auto& f = q->cast<float>();
        pt.kind = 0; pt.lo = f.getMin(); pt.hi = f.getMax();
    }else if(t == typeid(int).name()){
        auto& f = q->cast<int>();
        pt.kind = 1; pt.lo = (float)f.getMin(); pt.hi = (float)f.getMax();
    }else if(t == typeid(std::vector<float>).name()){
        auto& f = q->cast<std::vector<float>>();
        pt.kind = 2; pt.lo = first(f.getMin(), 0.0f); pt.hi = first(f.getMax(), 1.0f);
    }else if(t == typeid(std::vector<int>).name()){
        auto& f = q->cast<std::vector<int>>();
        pt.kind = 3;
        pt.lo = f.getMin().empty() ? 0.0f : (float)f.getMin()[0];
        pt.hi = f.getMax().empty() ? 1.0f : (float)f.getMax()[0];
    }else return false;
    if(!(pt.hi > pt.lo) || !std::isfinite(pt.hi - pt.lo)) return false;
    pt.p = q;
    pt.key = key;
    pt.name = q->getName();
    return true;
}

std::vector<float> scModulation::readParam(const ParamTarget& pt) const {
    switch(pt.kind){
        case 0: return {pt.p->cast<float>().get()};
        case 1: return {(float)pt.p->cast<int>().get()};
        case 2: return pt.p->cast<std::vector<float>>().get();
        default: {
            std::vector<float> v;
            for(int x : pt.p->cast<std::vector<int>>().get()) v.push_back((float)x);
            return v;
        }
    }
}

void scModulation::writeParam(ParamTarget& pt, const std::vector<float>& v) {
    if(v.empty()) return;
    switch(pt.kind){
        case 0: pt.p->cast<float>().set(ofClamp(v[0], pt.lo, pt.hi)); break;
        case 1: pt.p->cast<int>().set((int)std::lround(ofClamp(v[0], pt.lo, pt.hi))); break;
        case 2: pt.p->cast<std::vector<float>>().set(v); break;
        default: {
            std::vector<int> iv;
            for(float x : v) iv.push_back((int)std::lround(x));
            pt.p->cast<std::vector<int>>().set(iv);
        }
    }
    pt.written = readParam(pt);
}

scModulation::ParamTarget* scModulation::findParam(const std::string& key) {
    for(auto& pt : params) if(pt.key == key) return &pt;
    return nullptr;
}

bool scModulation::isParamTarget(const std::string& key) const {
    for(auto& pt : params) if(pt.key == key) return true;
    return false;
}

float scModulation::morphVoiceValue(const ofParameter<float>& p,int voice,const scMorphPolicies& policies) const {
    const float current=voiceValue(p,voice);
    if(!policies.hasEffective(p))return current;
    float base=p.get();
    const std::string key=params.empty()?std::string():p.getEscapedName();
    for(const auto& pt:params)if(pt.key==key && !pt.base.empty()){
        base=pt.base[size_t(std::max(0,voice))%pt.base.size()];break;
    }
    return policies.value(p)+(current-base)*policies.neutralGain(p);
}

float scModulation::voiceValue(const ofParameter<float>& p, int voice) const {
    if(params.empty()) return p.get();
    const std::string key = p.getEscapedName();
    for(const auto& pt : params)
        if(pt.key == key && !pt.voiceWritten.empty() && pt.written.size() == 1 && p.get() == pt.written[0])
            return pt.voiceWritten[ofClamp(voice, 0, int(pt.voiceWritten.size()) - 1)];
    return p.get();
}

std::vector<float> scModulation::voiceValues(const ofParameter<float>& p) const {
    std::vector<float> out(n(), p.get());
    if(params.empty()) return out;
    const std::string key = p.getEscapedName();
    for(const auto& pt : params){
        if(pt.key != key || pt.voiceWritten.empty() || pt.written.size() != 1 || p.get() != pt.written[0]) continue;
        for(size_t i = 0; i < out.size(); ++i) out[i] = pt.voiceWritten[std::min(i, pt.voiceWritten.size() - 1)];
        break;
    }
    return out;
}

// A source as it moves a control: LFOs up from the value (0..1: amount 1
// reaches the top of the range from the bottom), or around it when the route
// is bipolar (-0.5..0.5: amount 1 sweeps the whole range); Random, Ext and
// Voice around the value, envelopes and velocity up from it
float scModulation::paramSource(int s, int voice, bool bipolar) const {
    if(s >= NUM_SOURCES) return liveValue(s, voice);    // a host's source: up from the value
    if(s < MAX_LFOS) return liveValue(s, perVoice ? voice : 0) - (bipolar ? 0.5f : 0.0f);
    if(s < SRC_RND) return liveValue(s, voice);
    if(s == SRC_RND) return liveValue(s, voice) * 0.5f;
    if(s < SRC_VOICE){
        const auto& e = exts[s - SRC_EXT].get();
        return e.empty() ? 0.0f : ofClamp(e[std::min((size_t)voice, e.size() - 1)], -1.0f, 1.0f) * 0.5f;
    }
    return n() > 1 ? ((float)voice / (n() - 1) - 0.5f) : 0.0f;
}

bool scModulation::paramsActive() const {
    for(auto& pt : params)
        for(int s = 0; s < sourceCount(); s++) if(std::abs(pt.amount[s]) > 1e-4f && sourceUsed(s)) return true;
    return false;
}

void scModulation::applyParams() {
    const int nv = n();
    bool voicesDirty = false;
    applyParamBases();   // loaded ones (when the node did not call afterLoad)
    for(auto& pt : params){
        if(!pt.p) continue;
        const std::vector<float> cur = readParam(pt);
        // set by the user, a connection or a preset: that is the new base
        if(pt.applied && cur != pt.written) pt.applied = false;
        if(!pt.applied) pt.base = cur;
        bool on = false;
        for(int s = 0; s < sourceCount() && !on; s++) on = std::abs(pt.amount[s]) > 1e-4f && sourceUsed(s);
        if(!on || pt.base.empty()){
            if(!pt.voiceWritten.empty()) { pt.voiceWritten.clear(); voicesDirty = true; }
            if(pt.applied){ writeParam(pt, pt.base); pt.applied = false; }
            continue;
        }
        const bool voiceScalar = pt.kind == 0 && voiceParamKeys.count(pt.key);
        const size_t size = voiceScalar ? (size_t)nv : pt.kind >= 2 ? (pt.base.size() <= 1 ? (size_t)nv : pt.base.size()) : 1;
        const float span = pt.hi - pt.lo;
        const float salt = float(std::hash<std::string>{}(pt.key) % 1000) * 0.913f + 50.0f;   // once, not per voice
        std::vector<float> out(size);
        for(size_t i = 0; i < size; i++){
            const int voice = (int)(i % nv);
            float m = 0.0f;
            for(int s = 0; s < sourceCount(); s++)
                if(std::abs(pt.amount[s]) > 1e-4f && sourceUsed(s)){
                    // Random: this control's own value per note (salted by its key), unless shared
                    if(s == SRC_RND && !randomShared)
                        m += pt.amount[s] * 0.5f * decorrelate(liveValue(s, voice), salt);
                    else m += pt.amount[s] * paramSource(s, voice, pt.bipolar[s]);
                }
            float v = ofClamp(pt.base[std::min(i, pt.base.size() - 1)] + m * span, pt.lo, pt.hi);
            if(pt.kind == 1 || pt.kind == 3) v = std::round(v);
            out[i] = v;
        }
        if(voiceScalar){
            if(out != pt.voiceWritten) { pt.voiceWritten = out; voicesDirty = true; }
            // Keep the scalar editor/connection value at its shared base.
            // Only the DSP reads the separate base + modulation per voice.
            pt.written = cur;
        }else if(out != cur) writeParam(pt, out); else pt.written = cur;
        pt.applied = true;
    }
    if(voicesDirty && host.voiceParamsChanged) host.voiceParamsChanged();
}

void scModulation::removeParam(size_t i) {
    if(i >= params.size()) return;
    auto& pt = params[i];
    unpublishCells([&](const CellParam& c){ return c.target < 0 && c.columnKey == pt.key; });
    const bool voice = !pt.voiceWritten.empty();
    pt.voiceWritten.clear();
    if(pt.applied && pt.p) writeParam(pt, pt.base);
    params.erase(params.begin() + i);
    if(voice && host.voiceParamsChanged) host.voiceParamsChanged();
}

void scModulation::patchBases(ofJson& controls) const {
    if(!controls.is_object()) return;
    for(auto& pt : params){
        if(!pt.applied || pt.base.empty() || !controls.contains(pt.key)) continue;
        ofJson& slot = controls[pt.key];
        if(pt.kind <= 1 || (pt.base.size() == 1 && !slot.is_array())){
            if(pt.kind == 1 || pt.kind == 3) slot = (int)std::lround(pt.base[0]); else slot = pt.base[0];
        }else if(pt.kind == 3){
            std::vector<int> iv;
            for(float x : pt.base) iv.push_back((int)std::lround(x));
            slot = iv;
        }else slot = pt.base;
    }
}

ofJson scModulation::paramsJson() const {
    ofJson a = ofJson::array();
    for(auto& pt : params){
        ofJson e;
        e["key"] = pt.key;
        e["base"] = pt.base;
        ofJson am = ofJson::object();
        ofJson bip = ofJson::array();
        for(int s = 0; s < sourceCount(); s++){
            if(std::abs(pt.amount[s]) > 1e-4f) am[ofToString(s)] = pt.amount[s];
            if(pt.bipolar[s]) bip.push_back(s);
        }
        e["amounts"] = am;
        e["pol"] = 1;                                          // polarity saved (older saves: LFOs bipolar)
        e["bipolar"] = bip;
        a.push_back(e);
    }
    // the built-in cells' polarity: the bipolar ones
    ofJson cells = ofJson::array(), down = ofJson::array();
    for(size_t i = 0; i < routeBipolar.size(); i++){
        if(routeBipolar[i] == 1) cells.push_back((int)i);
        else if(routeBipolar[i] == 2) down.push_back((int)i);
    }
    ofJson routes{{"key", "@routes"}, {"pol", 1}, {"bipolar", cells}};
    if(!down.empty()) routes["down"] = down;   // (Down routes; saves without them are as before)
    a.push_back(routes);
    a.push_back(ofJson{{"key", "@span"}});                    // the targets' ranges are their controls' spans
    return a;
}

bool scModulation::savedWithFullSpans(const ofJson& params) {
    if(params.is_array()) for(const auto& e : params)
        if(e.is_object() && e.value("key", std::string()) == "@span") return true;
    return false;
}

void scModulation::rescaleSavedMatrix(std::vector<float>& m, const ofJson& params) const {
    if(savedWithFullSpans(params) || (int)m.size() != sourceCount() * T()) return;
    for(int t = 0; t < T(); t++){
        const auto& tg = targetList[t];
        if(!(tg.legacyRange > 0) || !(tg.range > 0) || tg.legacyRange == tg.range) continue;
        const float k = tg.legacyRange / tg.range;
        for(int s = 0; s < sourceCount(); s++){
            float& v = m[(size_t)s * T() + t];
            v = ofClamp(v * k, -1.0f, 1.0f);
        }
    }
}

bool scModulation::cellBipolar(int s, int t) const {
    const size_t i = (size_t)s * T() + t;
    return i < routeBipolar.size() && routeBipolar[i] == 1;
}
int scModulation::cellPolarity(int s, int t) const {
    const size_t i = (size_t)s * T() + t;
    return i < routeBipolar.size() ? std::min<int>(routeBipolar[i], 2) : 0;
}

// Server-side LFO routes and the controls' own; a node's own LFO copies
// (GrainBox, AdditiveBox's per-partial lanes) keep their own maths
bool scModulation::polarityEditable(int s, int t) const {
    if(s >= MAX_LFOS) return false;
    if(t >= T()) return true;
    return !liveHook && !(skipRoute && skipRoute(s, t));
}

void scModulation::loadParamsJson(const ofJson& j) {
    // the targets of before stop here (the loaded values are set by the node)
    std::map<std::string, ParamTarget> before;   // already resolved: morph frames reload the same keys
    for(auto& pt : params) before.emplace(pt.key, pt);
    params.clear();
    const auto bipolarBefore = routeBipolar;
    // Saved before routes had a polarity: its LFO routes swung around the
    // value (unless the target was unipolar), so they keep doing so
    routeBipolar.assign(sourceCount() * T(), 0);
    for(int s = 0; s < MAX_LFOS; s++) for(int t = 0; t < T(); t++){
        const size_t i = (size_t)s * T() + t;
        if(i < matrix.size() && std::abs(matrix[i]) > 1e-4f && !targetList[t].unipolar) routeBipolar[i] = 1;
    }
    auto routesChanged = [&]{ if(routeBipolar != bipolarBefore) forStates([this](ofxSCServer* sv, ServerState& st){ syncRoutes(sv, st); }); };
    if(!j.is_array()){ routesChanged(); return; }
    for(auto& e : j){
        if(!e.is_object() || !e.contains("key") || !e["key"].is_string()) continue;
        const auto key = e["key"].get<std::string>();
        if(key == "@span") continue;
        if(key == "@routes"){
            std::fill(routeBipolar.begin(), routeBipolar.end(), 0);
            if(e.contains("bipolar") && e["bipolar"].is_array())
                for(auto& c : e["bipolar"]) if(c.is_number_integer() && c.get<int>() >= 0 && c.get<int>() < (int)routeBipolar.size()) routeBipolar[c.get<int>()] = 1;
            if(e.contains("down") && e["down"].is_array())
                for(auto& c : e["down"]) if(c.is_number_integer() && c.get<int>() >= 0 && c.get<int>() < (int)routeBipolar.size()) routeBipolar[c.get<int>()] = 2;
            continue;
        }
        ParamTarget pt;
        auto known = before.find(key);
        if(known != before.end() && known->second.p){
            pt.p = known->second.p; pt.kind = known->second.kind; pt.lo = known->second.lo; pt.hi = known->second.hi;
            pt.key = key; pt.name = known->second.name;
        }else if(!resolveParam(key, pt)) continue;
        try { if(e.contains("base")) pt.base = e["base"].get<std::vector<float>>(); } catch(...) {}
        if(e.contains("amounts") && e["amounts"].is_object())
            for(auto it = e["amounts"].begin(); it != e["amounts"].end(); ++it){
                const int s = ofToInt(it.key());
                if(s >= 0 && s < sourceCount() && it.value().is_number()) pt.amount[s] = ofClamp(it.value().get<float>(), -1.0f, 1.0f);
            }
        if(e.contains("pol")){
            if(e.contains("bipolar") && e["bipolar"].is_array())
                for(auto& b : e["bipolar"]) if(b.is_number_integer() && b.get<int>() >= 0 && b.get<int>() < sourceCount()) pt.bipolar[b.get<int>()] = true;
        }else for(int s = 0; s < MAX_LFOS; s++) pt.bipolar[s] = std::abs(pt.amount[s]) > 1e-4f;   // older save
        pt.pending = !pt.base.empty();
        params.push_back(std::move(pt));
    }
    routesChanged();
}

void scModulation::applyParamBases() {
    for(auto& pt : params){
        if(!pt.pending) continue;
        pt.pending = false;
        pt.voiceWritten.clear();
        if(pt.p && !pt.base.empty()) writeParam(pt, pt.base);
        pt.applied = false;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Widgets (GrainBox's look)
// ════════════════════════════════════════════════════════════════════════════

void scModulation::sectionHeader(const char* title, float w, ImU32 accent) {
    const float z = zoom();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 cur = ImGui::GetCursorScreenPos();
    const float bh = ImGui::GetFrameHeight() + 6.0f * z;
    dl->AddRectFilled(cur, ImVec2(cur.x + w, cur.y + bh), pal::header, 3.0f * z);
    dl->AddLine(ImVec2(cur.x, cur.y + bh), ImVec2(cur.x + w, cur.y + bh), accent, 1.5f * z);
    ImGui::SetCursorScreenPos(ImVec2(cur.x + 6.0f * z, cur.y + 3.0f * z));
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, pal::headerText);
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(ImVec2(cur.x, cur.y + bh + 4.0f * z));
    ImGui::Dummy(ImVec2(w, 0.0f));
}

void scModulation::slider(ofParameter<float>& p, const char* label, float w, const char* fmt, bool log) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if(host.publishedUnderline) host.publishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(30.0f * z, w - labelW * z));
    float v = p.get();
    if(ImGui::SliderFloat("##v", &v, p.getMin(), p.getMax(), fmt, log ? ImGuiSliderFlags_Logarithmic : 0)) p.set(v);
    if(host.publishMenu) host.publishMenu(key);
    ImGui::PopID();
}

void scModulation::sliderVec(ofParameter<std::vector<float>>& p, const char* label, float w, const char* fmt, bool log) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if(host.publishedUnderline) host.publishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    const float sw = std::max(30.0f * z, w - labelW * z);
    const float lo = first(p.getMin(), 0.0f), hi = first(p.getMax(), 1.0f);
    const auto& values = p.get();
    if(values.size() > 1){
        const ImVec2 a = ImGui::GetCursorScreenPos(), size(sw, ImGui::GetFrameHeight());
        ImGui::InvisibleButton("##bars", size);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        canvas(dl, a, ImVec2(a.x + size.x, a.y + size.y));
        const float bw = size.x / values.size();
        for(size_t i = 0; i < values.size(); i++){
            const float t = ofClamp((values[i] - lo) / std::max(1e-6f, hi - lo), 0.0f, 1.0f);
            dl->AddRectFilled(ImVec2(a.x + i * bw + 1, a.y + size.y * (1 - t)), ImVec2(a.x + (i + 1) * bw - 1, a.y + size.y), pal::accent);
        }
        if(ImGui::IsItemActive()){
            const float t = ofClamp((ImGui::GetMousePos().x - a.x) / size.x, 0.0f, 1.0f);
            p.set({lo + t * (hi - lo)});
        }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("%d values, one per voice (from a connection)\nDrag: one value for every voice", (int)values.size());
    }else{
        ImGui::SetNextItemWidth(sw);
        float v = first(values, lo);
        if(ImGui::SliderFloat("##v", &v, lo, hi, fmt, log ? ImGuiSliderFlags_Logarithmic : 0)) p.set({v});
    }
    if(host.publishMenu) host.publishMenu(key);
    ImGui::PopID();
}

void scModulation::sliderInt(ofParameter<int>& p, const char* label, float w) {
    const float z = zoom();
    const std::string key = p.getEscapedName();
    ImGui::PushID(key.c_str());
    const float x0 = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if(host.publishedUnderline) host.publishedUnderline(key);
    ImGui::SameLine();
    ImGui::SetCursorPosX(x0 + labelW * z);
    ImGui::SetNextItemWidth(std::max(30.0f * z, w - labelW * z));
    int v = p.get();
    if(ImGui::SliderInt("##v", &v, p.getMin(), p.getMax())) p.set(v);
    if(host.publishMenu) host.publishMenu(key);
    ImGui::PopID();
}

void scModulation::toggle(ofParameter<bool>& p, const char* label) {
    bool v = p.get();
    if(ImGui::Checkbox(label, &v)) p.set(v);
    if(host.publishedUnderline) host.publishedUnderline(p.getEscapedName());
    if(host.publishMenu) host.publishMenu(p.getEscapedName());
}

// A new LFO in the next free slot (-1: none left), as the "+ Add" buttons make them
int scModulation::addLfo(int kind) {
    if(lfoCount >= std::min((int)MAX_LFOS, maxLfos)) return -1;
    const int slot = lfoCount++;
    lfoRamp[slot] = kind == NewRamp;
    if(kind == NewRamp) lfoTrigger[slot] = 2;
    else if(kind == NewRandomLfo || kind == NewLfo){
        // a slot used before keeps its settings: the kind asked for, explicitly
        const bool rnd = kind == NewRandomLfo;
        if(unifiedLfoModels) lfoModel[slot] = rnd ? 3 : 1;
        else{ lfoRndType[slot] = rnd ? 1 : 0; lfoNoise[slot] = false; }
    }
    forStates([this](ofxSCServer* sv, ServerState& st){ updateSources(sv, st); syncRoutes(sv, st); });
    notify();
    return slot;
}

int scModulation::addEnvelope() {
    if(envCount >= std::min((int)MAX_ENVS, maxEnvs)) return -1;
    const int slot = envCount++;
    forStates([this](ofxSCServer* sv, ServerState& st){ updateSources(sv, st); syncRoutes(sv, st); });
    return SRC_ENV + slot;
}

// "New modulation source" in a control's right-click menu: the kind chosen is
// created and the window asked to show its editor (jumpFlags, the card
// scrolled into view). Returns the new source, -1 while nothing was chosen.
int scModulation::newSourceMenu() {
    const bool lfoRoom = lfoCount < std::min((int)MAX_LFOS, maxLfos);
    const bool envRoom = envCount < std::min((int)MAX_ENVS, maxEnvs);
    if(!lfoRoom && !envRoom) return -1;
    int made = -1;
    if(ImGui::BeginMenu("New modulation source")){
        if(envRoom && ImGui::MenuItem("Envelope")) made = addEnvelope();
        if(lfoRoom){
            if(ImGui::MenuItem("LFO")) made = addLfo(NewLfo);
            if(ImGui::MenuItem("Random LFO")) made = addLfo(NewRandomLfo);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("An LFO drawing a new random value every cycle");
            if(ImGui::MenuItem("Ramp")) made = addLfo(NewRamp);
        }
        ImGui::EndMenu();
    }
    if(made >= 0){
        jumpTab = made < MAX_LFOS ? JumpLfos : JumpEnvelopes;
        jumpFrame = ImGui::GetFrameCount();
        scrollSource = made;
        scrollFrames = 2;
    }
    return made;
}

// The flags of a host's tab holding the envelopes and / or the LFOs: selected
// once when a source was just made from a control's menu
ImGuiTabItemFlags scModulation::jumpFlags(int tabs) {
    if(!jumpTab) return 0;
    if(!jumpPending()){ jumpTab = 0; return 0; }   // its window is not showing this module
    if(!(jumpTab & tabs)) return 0;
    jumpTab = 0;
    return ImGuiTabItemFlags_SetSelected;
}

// At the top of a source's card: scrolled into view when it was just made
void scModulation::scrollToNewCard(int source) {
    if(scrollSource != source) return;
    ImGui::SetScrollHereY(0.15f);
    if(--scrollFrames <= 0) scrollSource = -1;
}

// Inside a control's right-click menu: route sources to it
int scModulation::overlayRoutes(const std::string& key, int voices, float& reachLow, float& reachHigh,
                                std::vector<float>& offset, const ParamTarget*& pt) {
    reachLow = reachHigh = 0.0f;
    offset.assign(std::max(1, voices), 0.0f);
    pt = nullptr;
    // How far a route reaches, in amounts (1: the control's whole range)
    const auto reach = [&](int s, float a, bool bipolar){
        const bool around = (s < MAX_LFOS && bipolar) || (s >= SRC_RND && s < NUM_SOURCES);
        if(around){ reachLow -= std::abs(a) * 0.5f; reachHigh += std::abs(a) * 0.5f; }
        else{ reachLow += std::min(0.0f, a); reachHigh += std::max(0.0f, a); }
    };
    const int nv = std::max(1, n());
    const auto target = targetOfKey.find(key);
    if(target != targetOfKey.end()){
        const int t = target->second;
        const bool haveLive = liveHook || hasLiveValues();
        bool any = false;
        for(int s = 0; s < sourceCount(); s++){
            const size_t cell = (size_t)s * T() + t;
            if(cell >= matrix.size() || std::abs(matrix[cell]) <= 1e-4f || !sourceUsed(s)) continue;
            any = true;
            const bool bipolar = cellBipolar(s, t);
            if(s < MAX_LFOS && cellPolarity(s, t) == 2){   // Down: amount x (source - 1)
                reachLow += std::min(0.0f, -matrix[cell]); reachHigh += std::max(0.0f, -matrix[cell]);
                if(haveLive) for(size_t v = 0; v < offset.size(); v++) offset[v] += matrix[cell] * (paramSource(s, (int)(v % nv), false) - 1.0f);
                continue;
            }
            reach(s, matrix[cell], bipolar);
            if(haveLive) for(size_t v = 0; v < offset.size(); v++) offset[v] += matrix[cell] * paramSource(s, (int)(v % nv), bipolar);
        }
        return any ? 1 : 0;
    }
    if(const ParamTarget* found = findParam(key)){
        bool any = false;
        for(int s = 0; s < sourceCount(); s++){
            if(std::abs(found->amount[s]) <= 1e-4f || !sourceUsed(s)) continue;
            any = true;
            reach(s, found->amount[s], found->bipolar[s]);
        }
        if(!any || found->base.empty()) return 0;
        pt = found;
        return 2;
    }
    return 0;
}

void scModulation::drawOverlay(const std::string& key, float value, float low, float high, bool logarithmic) {
    if(!(high > low)) return;
    // ImGui's logarithmic slider through zero has no simple mapping: no overlay.
    if(logarithmic && low <= 0.0f) return;
    const auto travel = [&](float x){
        x = ofClamp(x, low, high);
        return logarithmic ? std::log(x / low) / std::log(high / low) : (x - low) / (high - low);
    };
    float reachLow = 0.0f, reachHigh = 0.0f, from = 0.0f, to = 0.0f;
    std::vector<float> offset, positions;
    const ParamTarget* pt = nullptr;
    const int kind = overlayRoutes(key, std::min(n(), 32), reachLow, reachHigh, offset, pt);
    if(kind == 0) return;
    if(kind == 1){
        // An engine target: the control holds the user's value, the server
        // adds the routes. Amount 1 is the control's whole range, so the
        // routes are drawn as shares of the slider's travel.
        const float at = travel(value);
        from = at + reachLow; to = at + reachHigh;
        if(liveHook || hasLiveValues()) for(float o : offset) positions.push_back(at + o);
    }else{
        // "Modulate with...": the control itself holds base + modulation.
        const float span = pt->hi - pt->lo;
        const auto ends = std::minmax_element(pt->base.begin(), pt->base.end());
        from = travel(*ends.first + reachLow * span); to = travel(*ends.second + reachHigh * span);
        const auto& now = pt->voiceWritten.empty() ? pt->written : pt->voiceWritten;
        for(size_t i = 0; i < now.size() && i < 32; i++) positions.push_back(travel(now[i]));
    }
    ofxOceanodeModulationGui::drawSliderOverlay01(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                 from, to, positions.data(), (int)positions.size());
}

void scModulation::drawBarsOverlay(const std::string& key, const std::vector<float>& values, float low, float high, bool logarithmic) {
    if(values.empty() || !(high > low)) return;
    if(logarithmic && low <= 0.0f) return;
    const auto travel = [&](float x){
        x = ofClamp(x, low, high);
        return logarithmic ? std::log(x / low) / std::log(high / low) : (x - low) / (high - low);
    };
    const int count = (int)values.size();
    float reachLow = 0.0f, reachHigh = 0.0f;
    std::vector<float> offset;
    const ParamTarget* pt = nullptr;
    const int kind = overlayRoutes(key, count, reachLow, reachHigh, offset, pt);
    if(kind == 0) return;
    std::vector<float> ribbonLow(count), ribbonHigh(count), line(count);
    for(int i = 0; i < count; i++){
        if(kind == 1){
            // The bars are the user's values; the routes move around them.
            const float at = travel(values[i]);
            ribbonLow[i] = at + reachLow; ribbonHigh[i] = at + reachHigh; line[i] = at + offset[i];
        }else{
            // The bars already hold base + modulation: the ribbon sits on the base.
            const float span = pt->hi - pt->lo;
            const float base = pt->base[std::min((size_t)i, pt->base.size() - 1)];
            ribbonLow[i] = travel(base + reachLow * span); ribbonHigh[i] = travel(base + reachHigh * span);
            line[i] = travel(values[i]);
        }
    }
    ofxOceanodeModulationGui::drawPlotOverlay01(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                               ribbonLow.data(), ribbonHigh.data(), line.data(), count, ImVec2(0.0f, 0.0f));
}

void scModulation::modulateMenu(const std::string& key) {
    if(cellParams.count(key)){ drawCellMenuItems(key); return; }   // a Routing cell: its own entries
    auto it = targetOfKey.find(key);
    if(it != targetOfKey.end()){
        const int t = it->second;
        ImGui::Separator();
        ImGui::TextDisabled("Modulate %s with", targetList[t].name.c_str());
        bool any = false;
        for(int s = 0; s < sourceCount(); s++){
            if(!sourceUsed(s)) continue;
            any = true;
            float& v = matrix[s * T() + t];
            char amount[24] = "";
            if(std::abs(v) > 1e-4f) std::snprintf(amount, sizeof(amount), "%+.2f", v);
            if(ImGui::MenuItem(sourceName(s).c_str(), amount, std::abs(v) > 1e-4f)){
                v = std::abs(v) > 1e-4f ? 0.0f : 0.5f;
                sendMatrix();
            }
        }
        if(const int made = newSourceMenu(); made >= 0){ matrix[made * T() + t] = 0.5f; sendMatrix(); }
        if(any) ImGui::TextDisabled("(amounts: the Routing tab)");
        if(random && sourceUsed(SRC_RND)){
            if(ImGui::MenuItem("Random: one value for every control", nullptr, randomShared)){ randomShared = !randomShared; sendMatrix(); }
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Off: each control routed to Random gets its own random value per note\n"
                                                         "On: they all get the same one (they move together)");
        }
        return;
    }
    // any other control: a target of its own (a column in the Routing tab)
    ParamTarget probe;
    ParamTarget* pt = findParam(key);
    if(!pt && !resolveParam(key, probe)) return;
    const std::string name = pt ? pt->name : probe.name;
    ImGui::Separator();
    ImGui::TextDisabled("Modulate %s with", name.c_str());
    bool any = false;
    for(int s = 0; s < sourceCount(); s++){
        if(!sourceUsed(s)) continue;
        any = true;
        const float v = pt ? pt->amount[s] : 0.0f;
        char amount[24] = "";
        if(std::abs(v) > 1e-4f) std::snprintf(amount, sizeof(amount), "%+.2f", v);
        if(ImGui::MenuItem(sourceName(s).c_str(), amount, std::abs(v) > 1e-4f)){
            if(!pt){ params.push_back(probe); pt = &params.back(); pt->base = readParam(*pt); }
            pt->amount[s] = std::abs(v) > 1e-4f ? 0.0f : 0.25f;
            notify();
        }
    }
    if(const int made = newSourceMenu(); made >= 0){
        if(!pt){ params.push_back(probe); pt = &params.back(); pt->base = readParam(*pt); }
        pt->amount[made] = 0.25f;
        notify();
    }
    if(random && sourceUsed(SRC_RND)){
        if(ImGui::MenuItem("Random: one value for every control", nullptr, randomShared)){ randomShared = !randomShared; sendMatrix(); }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Off: each control routed to Random gets its own random value per note\n"
                                                     "On: they all get the same one (they move together)");
    }
    if(pt && ImGui::MenuItem(("Stop modulating " + name).c_str())){
        for(size_t i = 0; i < params.size(); i++) if(params[i].key == key){ removeParam(i); break; }
        notify();
    }
    if(any) ImGui::TextDisabled("(amounts: the Routing tab)");
}

// ════════════════════════════════════════════════════════════════════════════
// Envelopes
// ════════════════════════════════════════════════════════════════════════════

void scModulation::drawEnvCard(int e, float w) {
    const float z = zoom();
    scrollToNewCard(SRC_ENV + e);
    ImGui::PushID(e + 100);
    ImGui::BeginGroup();
    const ImU32 col = pal::env[e];
    sectionHeader(("Env " + ofToString(e + 1)).c_str(), w, col);
    auto& E = envs[e];
    labelW = 58.0f;
    {   // drag the points; Alt+drag a segment for its curve; each voice's level on the right
        const float h = 110 * z, meterW = 14.0f * z;
        const ImVec2 o = ImGui::GetCursorScreenPos();
        scEnvCurve::ADSR a{E.a.get(), E.d.get(), E.s.get(), E.r.get(), {E.ca.get(), E.cd.get(), E.cr.get()}};
        if(scEnvCurve::editADSR("##env", ImVec2(w - meterW - 4 * z, h), a, col, pal::canvas, false, E.r.getMax())){
            E.a = ofClamp(a.a, E.a.getMin(), E.a.getMax());
            E.d = ofClamp(a.d, E.d.getMin(), E.d.getMax());
            E.s = a.s;
            E.r = ofClamp(a.r, E.r.getMin(), E.r.getMax());
            E.ca = a.curve[0]; E.cd = a.curve[1]; E.cr = a.curve[2];
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 ma(o.x + w - meterW, o.y), mb(o.x + w, o.y + h);
        canvas(dl, ma, mb);
        for(int v = 0; v < n(); v++){
            const float level = ofClamp(liveValue(SRC_ENV + e, v), 0.0f, 1.0f);
            const float x = ma.x + meterW * (0.25f + 0.5f * (n() > 1 ? (float)v / (n() - 1) : 0.5f));
            dl->AddCircleFilled(ImVec2(x, mb.y - 4 * z - level * (h - 8 * z)), 2.2f * z, level > 0.001f ? col : pal::gridStrong);
        }
        ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + h + ImGui::GetStyle().ItemSpacing.y));
        ImGui::Dummy(ImVec2(w, 0));
    }
    toggle(E.beats,"Beats");ImGui::SameLine();toggle(E.transport,"Transport");
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Use global transport tempo for beat durations. Gate still triggers this envelope.");
    const char* timeFormat=E.beats.get()?"%.3f b":"%.3f s";
    if(envelopeStages) slider(E.delay, "Delay", w, timeFormat);
    slider(E.a, "Attack", w, timeFormat, true);
    if(envelopeStages) slider(E.hold, "Hold", w, timeFormat);
    slider(E.d, "Decay", w, timeFormat, true);
    slider(E.s, "Sustain", w, "%.2f");
    slider(E.r, "Release", w, timeFormat, true);
    if(velocity){
        slider(E.vt, "Vel", w, "%.2f");
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Velocity tracking: 0 the same every note, 1 scaled by the note's velocity\n"
                                                     "(the Gate level)");
    }
    {
        ofParameter<float>* cs[3] = {&E.ca, &E.cd, &E.cr};
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Curves");
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * z);
        const float sp = ImGui::GetStyle().ItemSpacing.x;
        const float cw = (w - labelW * z - 2 * sp) / 3.0f;
        const char* fmts[3] = {"A %.1f", "D %.1f", "R %.1f"};
        for(int k = 0; k < 3; k++){
            if(k) ImGui::SameLine();
            ImGui::PushID(k);
            ImGui::SetNextItemWidth(cw);
            float v = cs[k]->get();
            if(ImGui::SliderFloat("##c", &v, -12.0f, 12.0f, fmts[k])) cs[k]->set(v);
            if(host.publishedUnderline) host.publishedUnderline(cs[k]->getEscapedName());
            if(host.publishMenu) host.publishMenu(cs[k]->getEscapedName());
            ImGui::PopID();
        }
    }
    std::string routes;
    for(int t = 0; t < T(); t++){
        const float v = matrix[(SRC_ENV + e) * T() + t];
        if(std::abs(v) > 1e-4f) routes += std::string(routes.empty() ? "" : ", ") + targetList[t].name + " " + ofToString(v, 2);
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
    ImGui::TextColored(ImColor(pal::textDim), "%s", routes.empty() ? "Not routed yet: Routing tab, or right-click a control"
                                                                  : ("-> " + routes).c_str());
    ImGui::PopTextWrapPos();
    if(e == envCount - 1 && ImGui::SmallButton("Remove")){
        for(int t = 0; t < T(); t++) matrix[(SRC_ENV + e) * T() + t] = 0.0f;
        const std::string prefix = "Env" + ofToString(e + 1) + "_";
        const auto keys = host.publishedKeys();
        for(const auto& k : keys) if(k.rfind(prefix, 0) == 0 && ownsKey(k)) host.unpublish(k);
        unpublishCells([e](const CellParam& c){ return c.source == SRC_ENV + e; });
        envCount--;
        forStates([this](ofxSCServer* sv, ServerState& st){ updateSources(sv, st); syncRoutes(sv, st); });
    }
    labelW = 70.0f;
    ImGui::EndGroup();
    ImGui::PopID();
}

void scModulation::refresh() {
    forStates([this](ofxSCServer* sv, ServerState& st){ updateSources(sv, st); syncRoutes(sv, st); });
    notify();
}

void scModulation::drawEnvelopes(float w, const std::function<void(float)>& lead) {
    drawEnvelopeCards(w,lead ? std::vector<std::function<void(float)>>{lead} : std::vector<std::function<void(float)>>{});
}

void scModulation::drawEnvelopeCards(float w, const std::vector<std::function<void(float)>>& leads) {
    const float z = zoom();
    const float cw = colW(w, 4);
    const int first = leads.size();
    const int cards = first + envCount + (envCount < std::min((int)MAX_ENVS, maxEnvs) ? 1 : 0);
    for(int c = 0; c < cards; c++){
        if(c % 4) ImGui::SameLine(0, gapW());
        else if(c) ImGui::Spacing();
        if(c < first){ ImGui::BeginGroup(); leads[c](cw); ImGui::EndGroup(); continue; }
        if(c - first < envCount) drawEnvCard(c - first, cw);
        else{
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.13f, 0.15f, 1.0f));
            if(ImGui::Button("+  Add envelope", ImVec2(cw, 140 * z))) addEnvelope();
            ImGui::PopStyleColor();
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("A new envelope, triggered by each voice's gate;\nroute it to anything in Routing");
        }
    }
}

// ════════════════════════════════════════════════════════════════════════════
// LFOs
// ════════════════════════════════════════════════════════════════════════════

void scModulation::setRampTrigger(int mode) {
    rampTriggerFixed=mode;
    if(mode<0)return;
    for(int li=0;li<MAX_LFOS;++li)
        if(lfoRamp[li].get() && lfoTrigger[li].get()!=mode)lfoTrigger[li]=mode;
}

void scModulation::drawRampCard(int li,float w) {
    const float z=zoom();
    ImGui::PushID(li+200);ImGui::BeginGroup();
    sectionHeader(sourceName(li).c_str(),w,pal::lfo[li]);
    toggle(lfoRampEnabled[li],"Enabled");
    ImGui::SameLine();
    if(ImGui::SmallButton("Use as LFO"))lfoRamp[li]=false;
    const float h=100*z;const ImVec2 a=ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##rampPreview",ImVec2(w,h));
    auto* dl=ImGui::GetWindowDrawList();canvas(dl,a,ImVec2(a.x+w,a.y+h));
    std::array<float,97> values{};float lo=0,hi=1;
    for(int i=0;i<97;++i){values[i]=rampValue(li,i/96.0f);lo=std::min(lo,values[i]);hi=std::max(hi,values[i]);}
    auto y=[&](float v){return a.y+h-4*z-(v-lo)/(hi-lo)*(h-8*z);};
    for(int i=1;i<97;++i)dl->AddLine(ImVec2(a.x+w*(i-1)/96,y(values[i-1])),ImVec2(a.x+w*i/96,y(values[i])),pal::lfo[li],1.5f*z);
    if(host.node && ImGui::BeginPopupContextItem("##rampOutput")) {
        if(!lfoOutputPins[li]) {
            if(ImGui::MenuItem("Publish Ramp output to Node GUI"))publishLfoOutput(li,true);
        } else if(lfoOutputPins[li]->hasOutConnections())ImGui::TextDisabled("Disconnect the output to unpublish");
        else if(ImGui::MenuItem("Unpublish Ramp output from Node GUI"))publishLfoOutput(li,false);
        ImGui::TextDisabled("Node output clips to 0..1; internal routes retain the full Ramp.");
        ImGui::EndPopup();
    }
    ImGui::Text("Output %.3f",liveValue(li,0));
    toggle(lfoSync[li],"Beats");
    slider(lfoRampDuration[li],"Time",w,lfoSync[li].get()?"%.3f b":"%.3f s",true);
    toggle(lfoRampRate[li],"Integrate rate");
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Off: ramp directly from From to To.\nOn: integrate From/To rates, in spans per cycle; useful for scan acceleration and tape braking.");
    slider(lfoRampFrom[li],lfoRampRate[li].get()?"Rate from":"From",w,"%.3f");
    slider(lfoRampTo[li],lfoRampRate[li].get()?"Rate to":"To",w,"%.3f");
    sliderVec(lfoPow[li],"Pow",w,"%+.2f");
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Ease the progression in time. Zero is linear; positive starts faster, negative starts slower.\nIn rate mode this also changes the instantaneous speed.");
    auto choice=[&](ofParameter<int>& p,const char* label,const char* const* choices,int count){
        ImGui::TextUnformatted(label);ImGui::SetNextItemWidth(w);int v=p.get();
        if(ImGui::Combo((std::string("##")+label).c_str(),&v,choices,count))p=v;
        if(host.publishMenu)host.publishMenu(p.getEscapedName());
    };
    const char* endings[]={"Hold end","Loop","Continue end rate","End effect"};choice(lfoRampEnd[li],"After Time",endings,stopGo?4:3);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("End effect: switch the effect off (release the latched Gate) when this\ngated Ramp finishes. The first voice is the completion clock.\nExternally connected gates remain under their input control.");
    if(rampTriggerFixed<0) {
        const char* triggers[]={"Free running","Gate"};int trigger=lfoTrigger[li].get()>0?1:0;
        ImGui::TextUnformatted("Trigger");ImGui::SetNextItemWidth(w);if(ImGui::Combo("##trigger",&trigger,triggers,2))lfoTrigger[li]=trigger?2:0;
        if(host.publishMenu)host.publishMenu(lfoTrigger[li].getEscapedName());
        slider(lfoRestartBeats[li],"Restart",w,"%.3f b");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("0: no extra reset. Otherwise restart every N beats after Gate.");
    } else ImGui::TextDisabled(rampTriggerFixed>0?"Starts when the effect turns on":"Runs continuously (effect always on)");
    // the rarely needed shaping, collapsed; marked when any is in use
    const bool shaped=lfoRampCurve[li].get()!=0 || lfoRampOffset[li].get()!=0 || lfoRampBounds[li].get()!=0 || lfoTransport[li].get()
        || std::any_of(lfoBiPow[li].get().begin(),lfoBiPow[li].get().end(),[](float v){return v!=0;});
    if(ImGui::SmallButton((std::string(rampMore[li]?"Less":"More")+(shaped && !rampMore[li]?" *":"")+"##rampMore").c_str()))rampMore[li]=!rampMore[li];
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Curve, BiPow, Offset, Output bounds and Transport%s",shaped?"\n*: some are in use":"");
    if(rampMore[li]) {
        slider(lfoRampCurve[li],"Curve",w,"%.2f");
        sliderVec(lfoBiPow[li],"BiPow",w,"%+.2f");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Bend both halves of the progression around its midpoint.\nCombine with Pow for ease-in / ease-out; zero leaves timing unchanged.");
        slider(lfoRampOffset[li],"Offset",w,"%.3f");
        const char* bounds[]={"Unbounded","Clamp 0..1","Wrap 0..1"};choice(lfoRampBounds[li],"Output",bounds,3);
        toggle(lfoTransport[li],"Transport");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("With Beats enabled: follow transport position, play/stop, seeks and loops.\nGate starts at the next cycle boundary; Free running stays on the global grid.");
    }
    ImGui::TextDisabled("Route %s in Routing",sourceName(li).c_str());
    ImGui::EndGroup();ImGui::PopID();
}

void scModulation::drawLfoCard(int li, float w) {
    const float z = zoom();
    const int nv = n();
    scrollToNewCard(li);
    if(lfoRamp[li].get()){drawRampCard(li,w);return;}
    ImGui::PushID(li + 200);
    ImGui::BeginGroup();
    sectionHeader(("LFO " + ofToString(li + 1) + (effectiveNoise(li) ? "   noise" : "")).c_str(), w, pal::lfo[li]);
    if(ImGui::SmallButton("Use as Ramp")){lfoRamp[li]=true;lfoTrigger[li]=2;}
    if(unifiedLfoModels){
        static const char* models[] = {"Off", "Classic", "Noise", "Random", "Brown"};
        int model = lfoModel[li].get();
        ImGui::SetNextItemWidth(w);
        if(ImGui::Combo("##model",&model,models,ensembleLfos ? 5 : 4)) lfoModel[li].set(model);
        if(host.publishMenu) host.publishMenu(lfoModel[li].getEscapedName());
    }
    {   // each voice's value now (bars across the whole display), the shape over them
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float h = 64.0f * z;
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + h);
        canvas(dl, a, b);
        // per partial (routed to a per-partial target): one bar per partial
        const std::vector<float> pbars = partialBars ? partialBars(li) : std::vector<float>();
        const bool perPartial = !pbars.empty();
        const int bars = perPartial ? (int)pbars.size() : perVoice ? nv : 1;
        const float bw = (w - 8 * z) / std::max(1, bars);
        for(int v = 0; v < bars; v++){
            const float val = ofClamp(perPartial ? pbars[v] : liveValue(li, v), 0.0f, 1.0f);
            const float x0 = a.x + 4 * z + v * bw, y = b.y - 4 * z - val * (h - 8 * z);
            dl->AddRectFilled(ImVec2(x0 + 1, y), ImVec2(x0 + bw - 1, b.y - 4 * z), (pal::lfo[li] & 0x00FFFFFF) | 0x55000000, 2.0f * z);
            dl->AddLine(ImVec2(x0 + 1, y), ImVec2(x0 + bw - 1, y), pal::lfo[li], 2.0f * z);
        }
        const float rnd = first(lfoRound[li].get(), 0.5f), sk = first(lfoSkew[li].get()), pw = first(lfoPw[li].get(), 0.5f);
        const float pw2 = first(lfoPow[li].get()), bp = first(lfoBiPow[li].get()), gain = first(lfoGain[li].get(), 1.0f);
        const auto weights = lfoModeWeights(li);
        const float active = 1.0f - weights[5];
        const float centered = lfoGeneratorValue(li, "centered", lfoCentered[li].get() ? 1.f : 0.f);
        const float steps = lfoGeneratorValue(li, "steps", float(lfoSteps[li].get()));
        const float manual = lfoManualValue(li), smooth = lfoRndSmooth[li].get();
        auto value = [&](float ph){
            float v = weights[0] * morphCentered(std::pow(std::min(ph,0.999999f),lfoPhasePower[li].get()), rnd, sk, pw, centered)
                    + weights[1] * noise2(ph * 3.0f, 0.0f, lfoNoiseSeed(li));
            for(int mode = 1; mode <= 3; ++mode) if(weights[mode + 1] > 0)
                v += weights[mode + 1] * rndPreview(li, ph, mode, smooth);
            v /= std::max(active, 1e-8f);
            v = ofClamp((v - 0.5f) * gain + 0.5f, 0.0f, 1.0f);
            if(std::abs(pw2) > 1e-4f) v = reflectUnit(customPow(v, pw2));
            if(std::abs(bp) > 1e-4f) v = biPow(v, bp);
            v = quantizeLfo(v, steps);
            return v * active + weights[5] * manual;
        };
        const std::array<float, 8> key{rnd, sk, pw + lfoSteps[li].get() * 3.0f, pw2, bp, manualLfo(li) ? -1.0f-lfoManual[li].get() : gain,
            (effectiveNoise(li) ? 1.0f : 0.0f) + effectiveRandom(li) * 2.0f + lfoRndSmooth[li].get() * 10.0f, lfoCentered[li].get() ? 1.0f : 0.0f};
        auto& preview = previewCache[li];
        if(!preview.valid || preview.key != key || preview.phasePower!=lfoPhasePower[li].get() || preview.seed!=lfoNoiseSeed(li)){
            for(int i = 0; i <= 96; i++) preview.values[i] = value(i / 96.0f);
            preview.key = key;
            preview.phasePower=lfoPhasePower[li].get();preview.seed=lfoNoiseSeed(li);
            preview.valid = true;
        }
        std::array<ImVec2, 97> pts;
        for(int i = 0; i <= 96; i++) pts[i] = ImVec2(a.x + w * i / 96.0f, b.y - 4 * z - preview.values[i] * (h - 8 * z));
        dl->AddPolyline(pts.data(), (int)pts.size(), (pal::lfo[li] & 0x00FFFFFF) | 0x80000000, 0, 1.5f * z);
        if(perVoice)
            for(int v = 0; v < nv && v < (int)lfoPhases[li].size(); v++)
                dl->AddCircleFilled(ImVec2(a.x + w * ofClamp(lfoPhases[li][v], 0.0f, 1.0f), a.y + 5 * z), 2.0f * z, pal::headerText);
        ImGui::Dummy(ImVec2(w, h));
        if(host.node && ImGui::BeginPopupContextItem("##lfoOutput")){
            if(!lfoOutputPins[li]){
                if(ImGui::MenuItem("Publish LFO output to Node GUI")) publishLfoOutput(li, true);
            }else if(lfoOutputPins[li]->hasOutConnections()){
                ImGui::TextDisabled("Disconnect the LFO output to unpublish");
            }else if(ImGui::MenuItem("Unpublish LFO output from Node GUI")) publishLfoOutput(li, false);
            ImGui::TextDisabled("0..1 values, updated at the node frame rate");
            ImGui::EndPopup();
        }
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\nRight-click to publish the LFO values as a node output.",
                              perPartial ? "Bars: each partial's value now (voice 1; this LFO runs per partial).\nLine: the shape. Dots: each voice's phase offset"
                              : perVoice ? "Bars: each voice's value now. Line: the shape. Dots: each voice's phase offset"
                                         : "Bar: the value now. Line: the shape");
    }
    // AdditiveBox: this LFO to the per-partial targets (then it runs per partial)
    if(partialLfos){
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImColor(pal::textDim), "To partials");
        for(int t = 0; t < T(); t++){
            if(targetList[t].name.rfind("P.", 0) != 0) continue;
            ImGui::SameLine();
            float& v = matrix[li * T() + t];
            const bool on = std::abs(v) > 1e-4f;
            if(on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            if(ImGui::SmallButton((targetList[t].name.substr(2) + "##pp" + ofToString(t)).c_str())){
                v = on ? 0.0f : 0.5f;
                sendMatrix();
            }
            if(on) ImGui::PopStyleColor();
            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Route this LFO to %s: it then runs once per partial, each partial at its own\n"
                                  "phase (Partials: Spread / Rand). Amount: the Routing tab.", targetList[t].name.c_str());
        }
    }
    if(manualLfo(li)){
        slider(lfoManual[li], "Value", w, "%.3f");
        ImGui::EndGroup(); ImGui::PopID(); return;
    }
    // Timing toggles use the full card; the two control columns stay beneath
    // the display, with explicit origins independent of group content widths.
    const bool random=effectiveRandom(li)>0;
    const bool classic=!random && !effectiveNoise(li);
    bool region=grainExtras && lfoRegion[li].get();
    if(grainExtras) {
        toggle(lfoRegion[li],"Smp");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("The cycle in sample-region lengths instead of beats / Hz");
        region=lfoRegion[li].get();
        ImGui::SameLine(0,4*z);
    }
    ImGui::BeginDisabled(region);
    toggle(lfoTransport[li],"Transport");
    if(ImGui::IsItemHovered())ImGui::SetTooltip("With Sync enabled: lock the generator to transport beats, including Random steps.\nStop holds the position; seeks and loops follow the transport.");
    ImGui::SameLine(0,4*z);toggle(lfoSync[li],"Sync");
    ImGui::EndDisabled();
    const float gap=8*z,half=perVoice?(w-gap)*0.5f:w;
    const ImVec2 columns=ImGui::GetCursorScreenPos();
    labelW=50.0f;
    ImGui::BeginGroup();
    ImGui::TextColored(ImColor(pal::textDim),"Timing");
    if(region) sliderVec(lfoBeats[li], "Regs", half, "%.3f", true);
    else if(lfoSync[li].get()) sliderVec(lfoBeats[li], "Beats", half, "%.3f", true);
    else sliderVec(lfoHz[li], "Rate", half, "%.3fHz", true);
    if(perVoice && !followsTransport(li)) {
        sliderVec(lfoDetune[li], "Detune", half, "%.2f");
        slider(lfoWander[li], "Wander", half, "%.3fHz", true);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Rate Wander: each voice's rate drifts by up to this many Hz,\nfollowing a slow random curve of its own (0: off; free-running only)");
        slider(lfoWanderRate[li], "W.Rate", half, "%.4fHz", true);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("How fast the rate wander moves");
    }
    slider(lfoInit[li], "Phase", half, "%.2f");
    ImGui::SetNextItemWidth(half);
    int trigger=lfoTrigger[li].get();
    const char* triggers[]={"Free running", "Gate: restart + loop", "Gate: one shot + hold", "Note: restart, runs on"};
    if(ImGui::Combo("##triggerMode",&trigger,triggers,ensembleLfos ? 4 : 3)) lfoTrigger[li]=trigger;
    if(host.publishMenu) host.publishMenu(lfoTrigger[li].getEscapedName());
    if(trigger == 3 && ImGui::IsItemHovered()) ImGui::SetTooltip("A note (gate rising, or a new pitch) restarts the cycle; the LFO keeps running through the release");
    if(trigger) {
        slider(lfoRestartBeats[li],"Restart",half,"%.3f b");
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("0: no periodic reset; otherwise restart every N beats since Gate. Gate off returns output to zero.");
    }
    if(classic) {
        slider(lfoPhasePower[li],"Pow",half,"%.2f");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Power of the phase progression (1: linear).\nThe Shape Pow / BiPow controls below reshape output values.");
        const float buttonW=(half-4*z)*0.5f;
        if(ImGui::Button("Up",ImVec2(buttonW,0))){lfoRound[li]=std::vector<float>{0};lfoSkew[li]=std::vector<float>{-1};lfoPw[li]=std::vector<float>{0.5f};}
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Set a rising ramp waveform");
        ImGui::SameLine(0,4*z);
        if(ImGui::Button("Down",ImVec2(buttonW,0))){lfoRound[li]=std::vector<float>{0};lfoSkew[li]=std::vector<float>{1};lfoPw[li]=std::vector<float>{0.5f};}
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Set a falling ramp waveform");
    }
    ImGui::Spacing();ImGui::TextColored(ImColor(pal::textDim),"Shape");
    if(!random && !unifiedLfoModels) {
        toggle(lfoNoise[li],"Noise");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Smooth random values instead of a waveform");
    }
    if(!unifiedLfoModels){   // Random: per voice, a new value each cycle at the voice's own phase (not S&H's common clock)
        static const char* types[] = {"Off", "Stepped", "Smooth", "Jumps"};
        const std::string key = lfoRndType[li].getEscapedName();
        const float x0 = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Rnd");
        if(host.publishedUnderline) host.publishedUnderline(key);
        ImGui::SameLine();
        ImGui::SetCursorPosX(x0 + labelW * z);
        ImGui::SetNextItemWidth(std::max(30.0f * z, half - labelW * z));
        int t = std::clamp(effectiveRandom(li), 0, 3);
        if(ImGui::Combo(("##rnd" + key).c_str(), &t, types, 4)) lfoRndType[li].set(t);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Random instead of the waveform: each voice draws a new value every cycle,\n"
                                                     "at its own phase. Stepped: held (Smooth glides it); Smooth: a curve through\n"
                                                     "the values; Jumps: both added, wrapped (sudden leaps).");
        if(host.publishMenu) host.publishMenu(key);
        if(perVoice && random){
            toggle(lfoRndSame[li], "Same voices");
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Off: each voice its own random values\nOn: every voice the same values (at its own phase)");
        }
        if(effectiveRandom(li)==1 || effectiveRandom(li)==3){
            slider(lfoRndSmooth[li], "Smooth", half, "%.3f s", true);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("The stepped values glide (one-pole) over this time (0: they jump)");
        }
    }
    if(unifiedLfoModels && random){
        slider(lfoRndSmooth[li], "Smooth", half, "%.3f s", true);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("0: held random steps. Increase to glide between random values.");
        if(perVoice){
            toggle(lfoRndSame[li], "Same voices");
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Off: each voice its own random values\nOn: every voice the same values (at its own phase)");
        }
    }
    if(random){
    }else if(effectiveNoise(li)){
        if(perVoice || partialLfos) slider(lfoNScale[li], "Scale", half, "%.2f");
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("How different the voices' noises are: each voice reads the noise at\n"
                                                     "its own seed (its index x Scale). 0: all the same; 1 and up: independent.\n"
                                                     "(Per partial: the partials' indices.) Rate / Beats: how fast it moves.");
    }else{
        sliderVec(lfoRound[li], "Round", half, "%.2f");
        sliderVec(lfoSkew[li], "Skew", half, "%+.2f");
        sliderVec(lfoPw[li], "Width", half, "%.2f");
    }
    sliderVec(lfoGain[li], "Gain", half, "%.2f", true);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Stretches the shape around its middle and clips it at 0 and 1\n"
                                                 "(noise rarely reaches them). Before S&H, Pow and BiPow.");
    sliderVec(lfoPow[li], "Pow", half, "%+.2f");
    sliderVec(lfoBiPow[li], "BiPow", half, "%+.2f");
    if(random || effectiveNoise(li)) {
        sliderInt(lfoSeed[li],"Seed",half);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("0: no fixed seed; fresh sequence on creation, recall, Reset and transport restart/seek.\nA positive seed repeats the same sequence, every transport loop too. Shared by all voices and servers of this LFO.");
    }
    if(followsTransport(li) && lfoTrigger[li].get()==0 && (random || effectiveNoise(li)) && lfoSeed[li].get()==0) {
        toggle(lfoRandomRepeat[li],"Repeat loop");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("On: replay the same random sequence each transport loop.\nOff: fresh random draws each loop; jump timing remains on transport beats.\nA positive Seed always repeats.");
    }
    sliderVec(lfoSH[li], "S&H", half, "%.2f");
    if(ImGui::IsItemHovered())ImGui::SetTooltip(lfoSync[li].get()?"Sample & hold: steps per beat":"Sample & hold: steps per second");
    sliderInt(lfoSteps[li], "Steps", half);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Quantize to this many levels, including both endpoints (0: smooth).\nFor an 8-beat Pos span: 9 levels = destinations 0, 1, ... 8 beats.\nThe LFO Beats control sets WHEN jumps happen; Steps sets WHERE.");
    if(std::any_of(lfoSH[li].get().begin(),lfoSH[li].get().end(),[](float v){return v>0;})) {
        slider(lfoSHGlide[li], "Glide", half, "%.3f s", true);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("S&H glide: each held value slides to the next over this time (0: steps)");
    }
    if(!effectiveNoise(li) && !random) toggle(lfoCentered[li], "Centered");
    ImGui::Spacing();ImGui::TextColored(ImColor(pal::textDim),"Output");
    slider(lfoSmooth[li], "Smooth", half, "%.3f s", true);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Low-pass on the LFO's output (after Steps): a one-pole of this time,\ncutoff 1 / time Hz, per voice (0: off)");
    ImGui::EndGroup();
    if(perVoice){
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(ImVec2(columns.x+half+gap,columns.y));
        ImGui::BeginGroup();
        ImGui::TextColored(ImColor(pal::textDim), "Voices");
        slider(lfoNWaves[li], "Spread", half, "%.2f");
        slider(lfoInvert[li], "Invert", half, "%.2f");
        sliderInt(lfoSym[li], "Sym", half);
        slider(lfoShuffle[li], "Shuf", half, "%.2f");
        slider(lfoRand[li], "Rand", half, "%.2f");
        slider(lfoOffset[li], "Offset", half, "%.2f");
        sliderInt(lfoQuant[li], "Quant", half);
        slider(lfoComb[li], "Comb", half, "%.2f");
        sliderInt(lfoModulo[li], "Mod", half);
        toggle(lfoNorm[li], "Normalize");
        toggle(lfoDamp[li], "Damp");
        if(ImGui::IsItemHovered())ImGui::SetTooltip("A fixed gain across the voices: 1 at voice 1, falling towards the last");
        if(lfoDamp[li].get()){
            ImGui::SameLine(0,4*z);
            toggle(lfoDampInvert[li], "Invert##damp");
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Invert the taper: 0 at voice 1, rising towards the last");
            slider(lfoDampCurve[li], "Curve", half, "%+.2f");
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Bends the taper (0: linear)");
        }
        if(partialLfos){
            ImGui::TextColored(ImColor(pal::textDim), "Partials");
            slider(lfoPSpread[li], "Spread", half, "%+.2f");
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Cycles across the partials: each partial its own phase\n(when this LFO goes to a per-partial target)");
            slider(lfoPRand[li], "Rand", half, "%.2f");
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("A random phase per partial");
        }
        ImGui::EndGroup();
    }
    if(ensembleLfos) drawEnsembleExtras(li, w);
    labelW = 70.0f;
    ImGui::EndGroup();
    ImGui::PopID();
}

// ensembleLfos: the PolyComb LFO controls under the card (open while any is in use)
void scModulation::drawEnsembleExtras(int li, float w) {
    const float z = zoom();
    const bool used = extendedLfo(li) || lfoFold[li].get() > 0 || lfoJitter[li].get() > 0.0f;
    ImGui::SetNextItemOpen(used, ImGuiCond_Once);
    if(!ImGui::TreeNode("More (PolyComb)")) return;
    const float gap = 8 * z, half = (w - gap) * 0.5f;
    labelW = 58.0f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::BeginGroup();
    slider(lfoExp[li], "Exp", half, "%.3f", true);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("The wave (0..1) to this power, before Gain / Pow / Steps (1: off)");
    toggle(lfoStepRound[li], "Steps round");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Steps: to the nearest level (PolyComb's Q) instead of the level below");
    toggle(lfoOne[li], "One value");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Computed once, every voice the same value (cheaper):\nno phase spread, jitter, detune or per-voice random");
    if(effectiveRandom(li) > 0){
        static const char* seqs[] = {"Random values", "PolyComb Mono 1", "PolyComb Mono 2", "PolyComb Brown"};
        int q = lfoSeq[li].get();
        ImGui::SetNextItemWidth(half);
        if(ImGui::Combo("##seq", &q, seqs, 4)) lfoSeq[li] = q;
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Sequence: the random values, or one of the PolyComb MONO LFOs' fixed sequences\n(the same every time, read on through restarts)");
    }
    slider(lfoOScale[li], "Scale", half, "%+.2f");
    slider(lfoOOffset[li], "Offset", half, "%+.2f");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Out Scale / Offset: the output x Scale + Offset, held in 0..1 (after Steps, before Smooth)");
    if(perVoice){
        slider(lfoDetCurve[li], "Det.Curve", half, "%.2f");
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each voice's random rate (Detune) is Detune x r ^ this, r 0..1 (2: most voices near the rate)");
        sliderInt(lfoFold[li], "Fold", half);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("0: the indexer's phase spread. Above 0: PolyComb's law: voice i (Invert: from the last)\n+ Offset, folded back at Fold, wrapped at Mod, x Spread / voices");
        slider(lfoJitter[li], "Jitter", half, "%.3f");
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Each voice a fixed random phase offset of up to +- this many cycles (Seed > 0: always the same)");
    }
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(at.x + half + gap, at.y));
    ImGui::BeginGroup();
    if(perVoice){
        slider(lfoAm[li], "AM", half, "%.2f");
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("AM across the voices: each voice's LFO x ((1 - AM) + AM x a profile over the voices)");
        if(lfoAm[li].get() > 0.0f){
            static const char* waves[] = {"Sine", "Saw", "Saw Down", "Gate"};
            int wv = lfoAmWave[li].get();
            ImGui::SetNextItemWidth(half);
            if(ImGui::Combo("##amwave", &wv, waves, 4)) lfoAmWave[li] = wv;
            slider(lfoAmLen[li], "Length", half, "%.2f");
            slider(lfoAmPhase[li], "Phase", half, "%.3f");
            slider(lfoAmPow[li], "Power", half, "%.2f");
            toggle(lfoAmInv[li], "Invert##am");
        }
    }
    toggle(lfoGated[li], "Gated");
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("The LFO becomes a pluck each time it rises through Threshold:\n1 ms up to 1, then down to 0 over Decay (Release once it is below)");
    if(lfoGated[li].get()){
        slider(lfoGThresh[li], "Thresh", half, "%.2f");
        slider(lfoGDecay[li], "Decay", half, "%.3f s", true);
        slider(lfoGRelease[li], "Release", half, "%.3f s", true);
    }
    ImGui::EndGroup();
    labelW = 50.0f;
    ImGui::TreePop();
}

void scModulation::drawLfos(float w) {
    const float z = zoom();
    if(ImGui::Button("Reset LFOs / Ramps"))resetLfos();
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Restart local and gate-triggered sources.\nTransport-linked free-running sources stay on the global grid; reset the transport to restart that timeline.");
    ImGui::Spacing();
    const int columns=std::clamp(int((w+gapW())/(280*z+gapW())),1,4);
    const float cw=colW(w,columns);
    float prevBottom = 0.0f;
    for(int li = 0; li < lfoCount; li++){
        if(li % columns) ImGui::SameLine(0, gapW());
        else if(li) ImGui::Spacing();
        drawLfoCard(li, cw);
        const ImVec2 c0 = ImGui::GetItemRectMin(), c1 = ImGui::GetItemRectMax();
        if(li % columns){   // a vertical line between this card and the previous one
            const float x = c0.x - gapW() * 0.5f;
            ImGui::GetWindowDrawList()->AddLine(ImVec2(x, c0.y), ImVec2(x, std::max(c1.y, prevBottom)), pal::grid, 1.0f * z);
        }
        prevBottom = c1.y;
    }
    ImGui::Spacing();
    if(lfoCount < std::min((int)MAX_LFOS, maxLfos)){
        if(ImGui::Button("+  Add LFO", ImVec2(160 * z, 0))) addLfo(NewLfoAsLeft);
        ImGui::SameLine();
    }
    if(lfoCount < std::min((int)MAX_LFOS,maxLfos)) {
        if(ImGui::Button("+ Add Ramp",ImVec2(160*z,0))) addLfo(NewRamp);
        ImGui::SameLine();
    }
    if(lfoCount > 0 && ImGui::Button(("Remove " + sourceName(lfoCount-1)).c_str())){
        const int li = lfoCount - 1;
        for(int t = 0; t < T(); t++) matrix[li * T() + t] = 0.0f;
        const std::string prefix = "LFO" + ofToString(li + 1) + "_";
        const auto keys = host.publishedKeys();
        for(const auto& k : keys) if(k.rfind(prefix, 0) == 0 && ownsKey(k)) host.unpublish(k);
        unpublishCells([li](const CellParam& c){ return c.source == li; });
        lfoCount--;
        forStates([this](ofxSCServer* sv, ServerState& st){ updateSources(sv, st); syncRoutes(sv, st); });
        notify();
    }
    ImGui::SameLine();
    ImGui::TextColored(ImColor(pal::textDim), "Route them in Routing, or right-click a control: Modulate with.");
}

// ════════════════════════════════════════════════════════════════════════════
// Routing: sources (rows) x targets (columns); drag a cell left / right
// ════════════════════════════════════════════════════════════════════════════

void scModulation::drawRouting(float w) {
    const float z = zoom();
    const int nv = n();
    const float rowLabelW = 150.0f * z;
    // columns: the node's targets, then the controls added with "Modulate" (right-click any control)
    const int TT = T() + (int)params.size();
    auto colName = [this](int t) -> const std::string& { return t < T() ? targetList[t].name : params[t - T()].name; };
    auto amountRef = [this](int s, int t) -> float& { return t < T() ? matrix[s * T() + t] : params[t - T()].amount[s]; };
    auto amountChanged = [this](int t) { if(t < T()) sendMatrix(); else { syncCellParams(); notify(); } };
    auto isBipolar = [this](int s, int t) { return t < T() ? cellBipolar(s, t) : params[t - T()].bipolar[s]; };
    auto setBipolar = [this](int s, int t, bool b) {
        if(t < T()){ const size_t i = (size_t)s * T() + t; if(i < routeBipolar.size()) routeBipolar[i] = b ? 1 : 0; }
        else params[t - T()].bipolar[s] = b;
    };
    // the host's own rows (hostRouting) and the columns only they reach
    const int HR = hostRouting.cell ? (int)hostRouting.rows.size() : 0;
    const int HC = HR > 0 ? (int)hostRouting.extraColumns.size() : 0;
    const float cellW = (w - rowLabelW) / std::max(1, TT + HC);
    int removeParamCol = -1;
    const float cellH = 26.0f * z;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::TextColored(ImColor(pal::textDim), "Drag a cell left / right to set how much a source moves a target "
                       "(Shift: fine; double-click: 0; right-click: type it, publish it to the node).");
    if(random && sourceUsed(SRC_RND)){
        ImGui::SameLine(0, 16 * z);
        bool shared = randomShared;
        if(ImGui::Checkbox("Random: one value for every target", &shared)){ randomShared = shared; sendMatrix(); }
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Off: each target routed to Random gets its own random value per note\n"
                                                     "On: they all get the same one (they move together)");
    }
    const ImVec2 o = ImGui::GetCursorScreenPos();
    for(int t = 0; t < TT + HC; t++){
        const char* name = t < TT ? colName(t).c_str() : hostRouting.extraColumns[t - TT].c_str();
        const ImVec2 ts = ImGui::CalcTextSize(name);
        const float x0 = o.x + rowLabelW + t * cellW;
        dl->PushClipRect(ImVec2(x0, o.y), ImVec2(x0 + cellW - 2 * z, o.y + ImGui::GetTextLineHeightWithSpacing()), true);
        dl->AddText(ImVec2(x0 + std::max(2.0f, (cellW - ts.x) * 0.5f), o.y), t < T() ? pal::headerText : t < TT ? pal::accent : pal::textDim, name);
        dl->PopClipRect();
    }
    ImGui::Dummy(ImVec2(w, ImGui::GetTextLineHeightWithSpacing()));
    // The host's rows: every cell one of its own controls
    for(int r = 0; r < HR; r++){
        const ImVec2 rp = ImGui::GetCursorScreenPos();
        const ImU32 rc = r < (int)hostRouting.colors.size() ? hostRouting.colors[r] : pal::headerText;
        dl->AddRectFilled(rp, ImVec2(rp.x + rowLabelW - 6 * z, rp.y + cellH - 2 * z), pal::header, 3.0f * z);
        dl->AddText(ImVec2(rp.x + 6 * z, rp.y + (cellH - 2 * z - ImGui::GetTextLineHeight()) * 0.5f), rc, hostRouting.rows[r].c_str());
        ImGui::Dummy(ImVec2(rowLabelW, cellH));
        for(int t = 0; t < TT + HC; t++){
            const int idx = -2 - (r * 1024 + t);
            const int column = t < T() ? t : t >= TT ? T() + (t - TT) : -1;     // no host cell under a "Modulate with" column
            ImGui::SameLine(0, 0);
            ImGui::PushID(idx);
            const ImVec2 c0 = ImGui::GetCursorScreenPos(), c1(c0.x + cellW - 2 * z, c0.y + cellH - 2 * z);
            ImGui::InvisibleButton("##hostCell", ImVec2(cellW, cellH));
            const HostCell cell = column >= 0 ? hostRouting.cell(r, column) : HostCell{};
            if(!cell.bound){
                dl->AddRectFilled(c0, c1, IM_COL32(13, 14, 17, 255), 3.0f * z);
                ImGui::PopID();
                continue;
            }
            const bool hov = ImGui::IsItemHovered();
            dl->AddRectFilled(c0, c1, (r + t) % 2 ? IM_COL32(24, 26, 32, 255) : IM_COL32(20, 22, 27, 255), 3.0f * z);
            const float inner = c1.x - c0.x - 4 * z, midX = (c0.x + c1.x) * 0.5f;
            const float base = cell.bipolar ? midX : c0.x + 2 * z;
            if(cell.bipolar) dl->AddLine(ImVec2(midX, c0.y + 3 * z), ImVec2(midX, c1.y - 3 * z), pal::grid);
            if(std::abs(cell.value) > 1e-4f){
                const float x = base + cell.value * inner * (cell.bipolar ? 0.5f : 1.0f);
                dl->AddRectFilled(ImVec2(std::min(base, x), c0.y + 4 * z), ImVec2(std::max(base, x), c1.y - 4 * z), (rc & 0x00FFFFFF) | 0xA0000000, 2.0f * z);
                const ImVec2 ts = ImGui::CalcTextSize(cell.text.c_str());
                dl->PushClipRect(c0, c1, true);
                dl->AddText(ImVec2((c0.x + c1.x - ts.x) * 0.5f, (c0.y + c1.y - ts.y) * 0.5f), IM_COL32(255, 255, 255, 230), cell.text.c_str());
                dl->PopClipRect();
            }
            if(hov) dl->AddRect(c0, c1, pal::headerText, 3.0f * z);
            if(ImGui::IsItemActivated()){ matrixDrag = idx; matrixDragStart = ImGui::GetMousePos().x; matrixDragValue = cell.value; }
            if(ImGui::IsItemActive() && matrixDrag == idx && hostRouting.edit){
                const float fine = ImGui::GetIO().KeyShift ? 0.1f : 1.0f;
                const float span = cell.bipolar ? 0.008f : 0.004f;
                const float nv2 = ofClamp(matrixDragValue + (ImGui::GetMousePos().x - matrixDragStart) * span * fine, cell.bipolar ? -1.0f : 0.0f, 1.0f);
                if(nv2 != cell.value) hostRouting.edit(r, column, nv2);
            }
            if(ImGui::IsItemDeactivated()) matrixDrag = -1;
            if(hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && hostRouting.edit){
                hostRouting.edit(r, column, 0.0f);
                matrixDrag = idx; matrixDragValue = 0.0f; matrixDragStart = ImGui::GetMousePos().x;
            }
            if(hov && !ImGui::IsItemActive() && hostRouting.tip){
                const std::string tip = hostRouting.tip(r, column);
                if(!tip.empty()) ImGui::SetTooltip("%s\nDrag left / right (Shift: fine), double-click: 0", tip.c_str());
            }
            if(hostRouting.menu) hostRouting.menu(r, column);
            ImGui::PopID();
        }
    }
    if(HR > 0) ImGui::Dummy(ImVec2(w, 3.0f * z));
    // The published cells by (source, column), built once per frame instead of
    // a scan per cell (cellAt): the first in map order wins, as in cellAt. A
    // cell's column follows params, so a removal from a cell's menu rebuilds it.
    using CellEntry = std::pair<const std::string, CellParam>;
    std::vector<const CellEntry*> cellIndex;
    size_t cellIndexParams = 0, cellIndexCount = 0;
    auto indexCells = [&](){
        cellIndexParams = params.size(); cellIndexCount = cellParams.size();
        const int columns = T() + (int)params.size();
        cellIndex.assign(cellParams.empty() ? 0 : (size_t)sourceCount() * columns, nullptr);
        if(cellIndex.empty()) return;
        for(const auto& entry : cellParams){
            const int column = cellColumn(entry.second), source = entry.second.source;
            if(column < 0 || column >= columns || source < 0 || source >= sourceCount()) continue;
            auto& slot = cellIndex[(size_t)source * columns + column];
            if(!slot) slot = &entry;
        }
    };
    indexCells();
    auto cellEntryAt = [&](int s, int t) -> const CellEntry* {
        if(cellIndexParams != params.size() || cellIndexCount != cellParams.size()) indexCells();
        const int columns = T() + (int)params.size();
        if(cellIndex.empty() || s < 0 || s >= sourceCount() || t < 0 || t >= columns) return nullptr;
        return cellIndex[(size_t)s * columns + t];
    };
    bool anySource = false;
    for(int s = 0; s < sourceCount(); s++){
        if(!sourceUsed(s)) continue;
        anySource = true;
        const ImVec2 r = ImGui::GetCursorScreenPos();
        const ImU32 sc = sourceColor(s);
        dl->AddRectFilled(r, ImVec2(r.x + rowLabelW - 6 * z, r.y + cellH - 2 * z), pal::header, 3.0f * z);
        dl->AddText(ImVec2(r.x + 6 * z, r.y + (cellH - 2 * z - ImGui::GetTextLineHeight()) * 0.5f), sc, sourceName(s).c_str());
        // the source now: one small bar per voice
        std::vector<float> values;
        const int shown = (s < MAX_LFOS && !perVoice) ? 1 : nv;
        if(s < SRC_VEL) for(int v = 0; v < shown; v++) values.push_back(liveValue(s, v));
        else if(s >= SRC_EXT && s < SRC_VOICE){
            const auto& e = exts[s - SRC_EXT].get();
            for(int v = 0; v < nv; v++) values.push_back((e.empty() ? 0.0f : e[std::min((size_t)v, e.size() - 1)]) * 0.5f + 0.5f);
        }else if(s == SRC_VEL) for(int v = 0; v < nv; v++) values.push_back(liveValue(s, v));
        else if(s == SRC_RND) for(int v = 0; v < nv; v++) values.push_back(liveValue(s, v) * 0.5f + 0.5f);
        if(!values.empty()){
            const float mx0 = r.x + 70 * z, mx1 = r.x + rowLabelW - 10 * z, my0 = r.y + 4 * z, my1 = r.y + cellH - 6 * z;
            const float bw = (mx1 - mx0) / values.size();
            dl->AddRectFilled(ImVec2(mx0, my0), ImVec2(mx1, my1), pal::canvas, 2.0f * z);
            for(size_t v = 0; v < values.size(); v++){
                const float val = ofClamp(values[v], 0.0f, 1.0f);
                dl->AddRectFilled(ImVec2(mx0 + v * bw + 1, my1 - val * (my1 - my0)), ImVec2(mx0 + (v + 1) * bw - 1, my1), sc, 1.0f);
            }
        }
        ImGui::Dummy(ImVec2(rowLabelW, cellH));
        for(int t = 0; t < TT; t++){
            const int idx = s * TT + t;
            ImGui::SameLine(0, 0);
            ImGui::PushID(idx);
            const ImVec2 c0 = ImGui::GetCursorScreenPos(), c1(c0.x + cellW - 2 * z, c0.y + cellH - 2 * z);
            ImGui::InvisibleButton("##cell", ImVec2(cellW, cellH));
            const float v = amountRef(s, t);
            const bool hov = ImGui::IsItemHovered();
            dl->AddRectFilled(c0, c1, (s + t) % 2 ? IM_COL32(20, 22, 27, 255) : IM_COL32(16, 18, 22, 255), 3.0f * z);
            const float midX = (c0.x + c1.x) * 0.5f;
            dl->AddLine(ImVec2(midX, c0.y + 3 * z), ImVec2(midX, c1.y - 3 * z), pal::grid);
            if(std::abs(v) > 1e-4f){
                const ImU32 col = v > 0 ? pal::accent : pal::negative;
                const float x = midX + v * (c1.x - c0.x - 4 * z) * 0.5f;
                dl->AddRectFilled(ImVec2(std::min(midX, x), c0.y + 4 * z), ImVec2(std::max(midX, x), c1.y - 4 * z),
                                  (col & 0x00FFFFFF) | 0xA0000000, 2.0f * z);
                char t2[16];
                std::snprintf(t2, sizeof(t2), "%+.2f", v);
                const ImVec2 ts = ImGui::CalcTextSize(t2);
                dl->AddText(ImVec2((c0.x + c1.x - ts.x) * 0.5f, (c0.y + c1.y - ts.y) * 0.5f), IM_COL32(255, 255, 255, 230), t2);
                // a bipolar LFO route: swings around the value instead of adding up from it
                if(polarityEditable(s, t) && isBipolar(s, t))
                    dl->AddText(ImVec2(c0.x + 3 * z, c0.y + 1 * z), IM_COL32(255, 255, 255, 170), "+/-");
                else if(polarityEditable(s, t) && t < T() && cellPolarity(s, t) == 2)
                    dl->AddText(ImVec2(c0.x + 3 * z, c0.y + 1 * z), IM_COL32(255, 255, 255, 170), "dn");
            }
            if(hov) dl->AddRect(c0, c1, pal::headerText, 3.0f * z);
            // the cell as a parameter of the node: made on right-click, then the
            // host's menu (publish, timeline, MIDI...) and marks on this cell
            // (hovered even while another popup is closing on this press: the
            // host's popup opens on the release, the parameter must exist by then)
            const CellEntry* cell = cellEntryAt(s, t);
            if(!cell && host.publishMenu && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup)
               && (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseReleased(ImGuiMouseButton_Right))){
                cellParameter(s, t, true);
                cell = cellEntryAt(s, t);
            }
            // the map's key is the parameter's escaped name
            if(cell && host.publishedUnderline) host.publishedUnderline(cell->first);
            if(ImGui::IsItemActivated()){ matrixDrag = idx; matrixDragStart = ImGui::GetMousePos().x; matrixDragValue = v; }
            if(ImGui::IsItemActive() && matrixDrag == idx){
                const float fine = ImGui::GetIO().KeyShift ? 0.1f : 1.0f;
                const float nvv = ofClamp(matrixDragValue + (ImGui::GetMousePos().x - matrixDragStart) * 0.008f * fine, -1.0f, 1.0f);
                if(nvv != amountRef(s, t)){ amountRef(s, t) = nvv; amountChanged(t); }
            }
            if(ImGui::IsItemDeactivated()) matrixDrag = -1;
            if(hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)){
                amountRef(s, t) = 0.0f;
                matrixDrag = idx;
                matrixDragValue = 0.0f;
                matrixDragStart = ImGui::GetMousePos().x;
                amountChanged(t);
            }
            if(hov && !ImGui::IsItemActive()){
                if(t < T())
                    ImGui::SetTooltip("%s -> %s: %+.2f  (%+.3g %s)%s\nDrag left / right (Shift: fine), double-click: 0",
                                      sourceName(s).c_str(), targetList[t].name.c_str(), v, v * targetList[t].range, targetList[t].unit.c_str(),
                                      !polarityEditable(s, t) ? "" : isBipolar(s, t) ? "  bipolar" : (t < T() && cellPolarity(s, t) == 2) ? "  down" : "  unipolar");
                else{
                    const auto& pt = params[t - T()];
                    ImGui::SetTooltip("%s -> %s: %+.2f  (%+.3g of %.3g..%.3g)%s\nDrag left / right (Shift: fine), double-click: 0\n"
                                      "Right-click: polarity, remove this control from the matrix",
                                      sourceName(s).c_str(), pt.name.c_str(), v, v * (pt.hi - pt.lo), pt.lo, pt.hi,
                                      !polarityEditable(s, t) ? "" : isBipolar(s, t) ? "  bipolar" : (t < T() && cellPolarity(s, t) == 2) ? "  down" : "  unipolar");
                }
            }
            if(cell && host.publishMenu) host.publishMenu(cell->first);   // the cell's entries: drawCellMenuItems
            else if(ImGui::BeginPopupContextItem("##cellMenu")){
                ImGui::Text("%s -> %s", sourceName(s).c_str(), colName(t).c_str());
                float e = amountRef(s, t);
                ImGui::SetNextItemWidth(120 * z);
                if(ImGui::InputFloat("##amount", &e, 0.05f, 0.1f, "%.3f")){ amountRef(s, t) = ofClamp(e, -1.0f, 1.0f); amountChanged(t); }
                if(polarityEditable(s, t)){
                    const bool bip = isBipolar(s, t), down = t < T() && cellPolarity(s, t) == 2;
                    if(ImGui::MenuItem("Unipolar: adds up from the value", nullptr, !bip && !down) && (bip || down)){ setBipolar(s, t, false); amountChanged(t); }
                    if(ImGui::MenuItem("Bipolar: swings around the value", nullptr, bip) && !bip){ setBipolar(s, t, true); amountChanged(t); }
                    if(t < T() && ImGui::MenuItem("Down: pulls down from the value (its top leaves it there)", nullptr, down) && !down){
                        routeBipolar[(size_t)s * T() + t] = 2; amountChanged(t);
                    }
                    ImGui::Separator();
                }
                if(ImGui::MenuItem("Clear this source's row")){
                    for(int k = 0; k < TT; k++) amountRef(s, k) = 0;
                    sendMatrix();
                }
                if(ImGui::MenuItem("Clear this target's column")){ for(int k = 0; k < sourceCount(); k++) amountRef(k, t) = 0; amountChanged(t); }
                if(t >= T() && ImGui::MenuItem(("Remove " + colName(t) + " from the matrix").c_str())) removeParamCol = t - T();
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        for(int k = 0; k < HC; k++){   // the host's own columns: no source reaches them
            ImGui::SameLine(0, 0);
            const ImVec2 c0 = ImGui::GetCursorScreenPos();
            dl->AddRectFilled(c0, ImVec2(c0.x + cellW - 2 * z, c0.y + cellH - 2 * z), IM_COL32(13, 14, 17, 255), 3.0f * z);
            ImGui::Dummy(ImVec2(cellW, cellH));
        }
    }
    if(removeParamCol >= 0){ removeParam((size_t)removeParamCol); notify(); }
    if(!anySource) ImGui::TextColored(ImColor(pal::textDim), "No sources yet: add envelopes or LFOs in their tabs.");
    else ImGui::TextColored(ImColor(pal::textDim), "Any other control: right-click it -> Modulate with... (it joins the matrix as a column).");
    ImGui::Spacing();
    // external sources: Oceanode vectors (publish them), added one by one
    const float cw = colW(w, 4);
    sectionHeader("External sources   (publish them and connect Oceanode vectors, one value per voice)", w, pal::accent);
    for(int k = 0; k < extCount; k++){
        if(k % 4) ImGui::SameLine(0, gapW());
        ImGui::BeginGroup();
        sliderVec(exts[k], ("Ext " + ofToString(k + 1)).c_str(), cw, "%+.2f");
        ImGui::EndGroup();
    }
    const int extMax = std::min((int)MAX_EXT, maxExts);
    if(extCount < extMax && ImGui::Button("+  Add external source")){ extCount++; sendMatrix(); }
    if(extCount < extMax) ImGui::SameLine();
    if(extCount > 0 && ImGui::Button(("Remove Ext " + ofToString(extCount)).c_str())){
        const int k = extCount - 1;
        for(int t = 0; t < T(); t++) matrix[(SRC_EXT + k) * T() + t] = 0.0f;
        for(auto& pt : params) pt.amount[SRC_EXT + k] = 0.0f;
        host.unpublish(exts[k].getEscapedName());
        unpublishCells([k](const CellParam& c){ return c.source == SRC_EXT + k; });
        extCount--;
        sendMatrix();
    }
    ImGui::SameLine(0, 24 * z);
    if(ImGui::Button("Clear all routing")){
        std::fill(matrix.begin(), matrix.end(), 0.0f);
        while(!params.empty()) removeParam(params.size() - 1);
        sendMatrix();
    }
}

std::vector<float> scModulation::lfoModeWeights(int li) const {
    const auto& key = lfoNoiseKeys[li];
    if(generatorMorph.contains(key)) return generatorMorph.at(key).at("weights").get<std::vector<float>>();
    const int mode = manualLfo(li) ? 5 : effectiveRandom(li) > 0 ? effectiveRandom(li) + 1 : effectiveNoise(li) ? 1 : 0;
    std::vector<float> weights(6, 0); weights[std::clamp(mode, 0, 5)] = 1;
    return weights;
}

float scModulation::lfoManualValue(int li) const {
    const auto& key = lfoNoiseKeys[li];
    return generatorMorph.contains(key) ? generatorMorph.at(key).value("manual", 0.f)
         : unifiedLfoModels ? lfoManual[li].get() : 0.f;
}

void scModulation::loadMorph(const ofJson& a,const ofJson& b,float t,bool switched,const std::string& prefix,
                             const scModulationMorph::Blocked& blocked) {
    auto scalar=[](const ofJson& state,const std::string& key,float fallback){
        auto it=state.find(key);if(it==state.end())return fallback;
        const auto values=scModulationMorph::numbers(*it);return values.empty()?fallback:values[0];
    };
    auto blend=[&](auto& p,float fallback,bool discrete){
        const auto key=p.getEscapedName();if(blocked && blocked(key))return;
        const float x=scalar(a,key,fallback),y=scalar(b,key,fallback);
        p=discrete?(switched?y:x):x+(y-x)*t;
    };
    for(int li=0;li<MAX_LFOS;++li){
        blend(lfoSeed[li],0,true);
        blend(lfoRandomRepeat[li],1,true);
        blend(lfoTransport[li],0,true);
        const auto rampKey=lfoRamp[li].getEscapedName();
        if(!blocked || !blocked(rampKey))lfoRamp[li]=scalar(switched?b:a,rampKey,0)>0.5f;
        blend(lfoTrigger[li],0,true);blend(lfoRestartBeats[li],0,false);blend(lfoPhasePower[li],1,false);}
    for(auto& E:envs){
        const auto key=E.beats.getEscapedName();
        if(!blocked || !blocked(key)) E.beats=scalar(switched?b:a,key,0)>0.5f;
        const auto tk=E.transport.getEscapedName();
        if(!blocked || !blocked(tk))E.transport=scalar(switched?b:a,tk,0)>0.5f;
    }
    auto x = a, y = b;
    for(auto* state : {&x, &y}){
        const auto key = prefix + "Matrix";
        if(!state->contains(key)) continue;
        auto m = fitMatrix(scModulationMorph::numbers((*state)[key]), sourceCount(), T());
        // each side rescaled by its own save, then marked so loadState leaves the blend alone
        auto& params = (*state)[prefix + "Params"];
        if(!params.is_array()) params = ofJson::array();
        rescaleSavedMatrix(m, params);
        if(!savedWithFullSpans(params)) params.push_back(ofJson{{"key", "@span"}});
        (*state)[key] = m;
    }
    auto state = scModulationMorph::state(x, y, t, switched, prefix, blocked);
    loadState(state, prefix, false);   // the generators: blended just below
    // a cell whose parameter a cable drives keeps the cable's value
    if(blocked) for(auto& [key, c] : cellParams){
        if(!blocked(key)) continue;
        const int column = cellColumn(c);
        if(column < 0) continue;
        if(column < T()) matrix[(size_t)c.source * T() + column] = ofClamp(c.p->get(), -1.0f, 1.0f);
        else params[column - T()].amount[c.source] = ofClamp(c.p->get(), -1.0f, 1.0f);
    }
    morphGenerators(a, b, t, prefix, blocked);
}

void scModulation::loadGeneratorState(const ofJson& j, const std::string& prefix) {
    const ofJson previous = std::move(generatorMorph);
    generatorMorph = j.value(prefix + "Generators", ofJson::object());
    if(!generatorMorph.is_object()) generatorMorph = ofJson::object();
    for(auto it = generatorMorph.begin(); it != generatorMorph.end(); ){
        bool valid = it.value().is_object() && it.value().contains("weights") && scGeneratorMorph::weightsValid(it.value()["weights"]);
        if(valid) for(const char* key : {"hz", "beatRate", "regionRate", "shHz", "shBeatRate"}){
            if(!it.value().contains(key) || !it.value()[key].is_array() || it.value()[key].empty()){ valid = false; break; }
            for(const auto& v : it.value()[key]) if(!v.is_number() || !std::isfinite(v.get<float>()) || v.get<float>() < 0) valid = false;
        }
        if(!valid) it = generatorMorph.erase(it);
        else {
            auto weights = it.value()["weights"].get<std::vector<float>>();
            float sum = 0; for(float v : weights) sum += v;
            for(auto& v : weights) v /= sum;
            it.value()["weights"] = weights;
            it.value()["manual"] = std::clamp(scGeneratorMorph::scalar(it.value().value("manual", ofJson(0))), 0.f, 1.f);
            ++it;
        }
    }
    // The pictures' caches don't key on blended generators: drop them only
    // when the blend moved (not on every frame of a morph between equal LFOs).
    if(generatorMorph == previous) return;
    for(auto& cache : cycleCache) cache.values.clear();
    for(auto& cache : transferCache) cache.values.clear();
    for(auto& cache : previewCache) cache.valid = false;
}

void scModulation::morphGenerators(const ofJson& a,const ofJson& b,float t,const std::string& prefix,
                                  const scModulationMorph::Blocked& blocked) {
    const auto metadata = prefix + "Generators";
    ofJson state; state[metadata] = ofJson::object();
    for(int li = 0; li < MAX_LFOS; ++li){
        scGeneratorMorph::LfoKeys keys{lfoNoiseKeys[li], lfoRndType[li].getEscapedName(),
            unifiedLfoModels ? lfoModel[li].getEscapedName() : "", lfoSync[li].getEscapedName(),
            lfoHz[li].getEscapedName(), lfoBeats[li].getEscapedName(), lfoSH[li].getEscapedName(),
            unifiedLfoModels ? lfoManual[li].getEscapedName() : "", grainExtras ? lfoRegion[li].getEscapedName() : "",
            lfoRndSame[li].getEscapedName(), lfoCentered[li].getEscapedName(), lfoSteps[li].getEscapedName()};
        ofJson defaults = {{keys.noise, lfoNoise[li].get()}, {keys.random, lfoRndType[li].get()},
            {keys.sync, lfoSync[li].get()}, {keys.hz, lfoHz[li].get()}, {keys.beats, lfoBeats[li].get()}, {keys.sh, lfoSH[li].get()}};
        defaults[keys.shared] = lfoRndSame[li].get(); defaults[keys.centered] = lfoCentered[li].get(); defaults[keys.steps] = lfoSteps[li].get();
        if(grainExtras) defaults[keys.region] = lfoRegion[li].get();
        if(unifiedLfoModels){ defaults[keys.model] = lfoModel[li].get(); defaults[keys.manual] = lfoManual[li].get(); }
        state[metadata][keys.noise] = scGeneratorMorph::blend(
            scGeneratorMorph::endpoint(a, metadata, keys, defaults, blocked),
            scGeneratorMorph::endpoint(b, metadata, keys, defaults, blocked), t);
    }
    loadGeneratorState(state, prefix);
}

float scModulation::lfoGeneratorValue(int li, const char* name, float fallback) const {
    const auto& key = lfoNoiseKeys[li];
    return generatorMorph.contains(key) ? scGeneratorMorph::scalar(generatorMorph.at(key).value(name, ofJson(fallback)), fallback) : fallback;
}
