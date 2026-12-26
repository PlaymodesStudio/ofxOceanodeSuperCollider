// OceanodeGraph: one control-rate UGen that runs a compiled SynthDef's control-rate
// graph (tools/oceanode_graph/convert.py writes the program into its constant inputs),
// computing only what its outputs need this block.
//
// Exactness: every op below is the SuperCollider 3.13.0 control-rate code of its UGen
// (the server's UGen set, see scServerVersion.h), copied with its types and expression
// shapes, constructor included, so a converted def plays the samples the original
// def plays. What it saves:
//   - Select computes only the input it picks;
//   - a product (*, MulAdd) whose first-evaluated factor is exactly 0 skips the other;
//   - every other stateless op runs only when something needs its value this block;
//   - an op that depends on controls and constants alone ("static") runs only in a block
//     where a control changed (or after a new plan): its last value is still exact.
// Ops with state (HPZ1, OnePole, Lag, Latch, Sweep, RunningMax, Impulse, TRand,
// LFNoise2, In) run every block in graph order, as in the original graph, so their
// state and the random draws (the parent graph's RGen, same order) are the original's.
// Latch reads its input only on the block its trigger rises (it ignores it otherwise).
//
// Inputs: the program (constants: header, constants, nodes, outputs), then the live
// leaves (controls, A2K of InFeedback, ControlRate, ...). Outputs: the program's outputs.
// Program layout (all integers stored as floats):
//   magic 7310, version 2, L leaves, K constants, N nodes, O outputs, P program length
//   K constant values
//   L leaf flags (1: a control, which changes only when set)
//   per node: header (op | special << 5 | nin << 11 | nout << 17, under 2^24), nin input slots
//   O output slots
// A slot: [0, L) a leaf, [L, L + K) a constant, then the nodes' outputs in order.

#include "SC_PlugIn.h"
#include <cmath>
#include <cstdint>
#include <limits>
#include <algorithm>
#include <climits>

using namespace std; // the math functions as BinaryOpUGens.cpp / UnaryOpUGens.cpp call them

static InterfaceTable* ft;

namespace {

enum Op {
    OpBin = 0, OpUn, OpMulAdd, OpSum3, OpSum4, OpClip, OpWrap, OpSelect, OpSanitize,
    OpHPZ1, OpOnePole, OpLag, OpLatch, OpSweep, OpRunningMax, OpImpulse, OpTRand, OpLFNoise2, OpIn,
    OpInRange, OpDelay1, OpPulseCount, OpEnvGen,
    OpCount
};
// BinaryOpUGen / UnaryOpUGen special indices used
enum { bAdd = 0, bSub = 1, bMul = 2, bFDiv = 4, bMod = 5, bLT = 8, bGT = 9, bLE = 10, bGE = 11, bMin = 12, bMax = 13, bRound = 19, bPow = 25 };
enum { uNeg = 0, uAbs = 5, uCeil = 8, uFloor = 9, uFrac = 10, uExp = 15, uSin = 28, uCos = 29 };

inline bool hasState(int op) { return op >= OpHPZ1 && op != OpInRange; }

// EnvGen (LFUGens.cpp)
enum { kEnvGen_gate, kEnvGen_levelScale, kEnvGen_levelBias, kEnvGen_timeScale, kEnvGen_doneAction, kEnvGen_initLevel,
       kEnvGen_numStages, kEnvGen_releaseNode, kEnvGen_loopNode, kEnvGen_nodeOffset };
enum { shape_Step, shape_Linear, shape_Exponential, shape_Sine, shape_Welch, shape_Curve, shape_Squared, shape_Cubed, shape_Hold,
       shape_Sustain = 9999 };
#define ENVGEN_NOT_STARTED 1000000000

// The plan as a flat instruction stream: the common ops inline, the others through
// runNode<true>. Slots resolved, so the loop reads vals[] directly.
enum Code : uint16_t {
    cGeneric = 0, cAdd, cSub, cMul, cMulZ, cDiv, cMod, cLT, cGT, cLE, cGE, cMin, cMax,
    cNeg, cAbs, cFloor, cFrac, cSin, cCos, cMulAdd, cMulAddZ, cSum3, cClip, cSelect2,
    cSum4, cWrap, cSanitize, cHPZ1, cOnePole, cLag, cLatch, cSweep, cRunningMax, cImpulseII, cImpulseKI, cTRand
};
struct Instr {
    uint16_t code;
    uint8_t first;    // cMulZ / cMulAddZ: the factor read first
    uint8_t dec;      // the plan's decision (cMulZ, cMulAddZ, cSelect2)
    int32_t node, out, a, b, c, d;
    int32_t st;       // its state (stateful ops)
};

struct GNode {
    uint8_t op;
    uint8_t special;
    uint8_t nin;
    uint8_t nout;
    uint8_t first;   // *, MulAdd: the factor read first (the smaller input cone)
    int32_t in;      // index of its first input slot in OceanodeGraph::ins
    int32_t out;     // its first output slot
    int32_t state;   // index of its state in OceanodeGraph::st (stateful ops)
    int32_t cone;    // static size of its input cone (cheaper factor first)
};

// per-op state (the original units' members)
struct State {
    double d0, d1, d2;   // HPZ1 x1 | OnePole b1, y1 | Lag b1, y1 | Sweep level | Impulse phase, inc, off
    float f0, f1, f2, f3; // Lag lag | Latch prevtrig, level | Sweep previn | RunningMax prevtrig, level | TRand trig, value
    float f4, f5;         // LFNoise2 nextvalue, nextmidpt
    int32_t i0;           // LFNoise2 counter | In: bus pointer offset
    float fbus;           // In: m_fbusChannel
    // EnvGen's members (Delay1: f0 = m_x1; PulseCount: f0 level, f1 prevtrig, f2 prevreset)
    double ea2, eb1, ey1, ey2, egrow, elevel, eend;
    int32_t ecounter, estage, eshape, erelease;
    float eprevGate;
    bool ereleased;
};

} // namespace

struct OceanodeGraph : public Unit {
    int32_t L, K, N, O;
    int32_t numSlots;
    GNode* nodes;
    int32_t* ins;        // input slots of all nodes
    int32_t* outs;       // the O output slots
    int32_t* owner;      // slot -> node (-1 leaf / constant)
    float* vals;         // slot values
    uint32_t* stamp;     // per node: the block it was computed in
    int32_t* eager;      // stateful nodes, graph order
    int32_t numEager;
    State* st;
    uint32_t block;
    int32_t* plan;       // the nodes to run this block, graph order
    Instr* code;         // the plan compiled: one instruction per planned node, in run order
    Instr* codeAll;      // every node's instruction (prepareCode)
    int32_t* order;      // every node, in run order
    int32_t* level;      // per node: its depth (a topological layering; random draws chained in graph order)
    int32_t* batch;      // batch starts in code[], each a run of one code at one level
    int32_t numBatches;
    int32_t planLen;
    uint8_t* pdec;       // per node: the decision its plan assumed (kAny: all inputs planned)
    uint8_t* unstable;   // per node: its decision flipped lately, so its plan computes every input
    uint8_t* isStatic;   // per node: depends on controls and constants alone
    uint8_t* leafStatic; // per leaf: a control
    float* prevLeaf;     // the leaves' values last block
    uint32_t staticGen;  // bumped when a control changes: a static node is current when its stamp is this
    bool staticPending;  // run the static part next block (a new plan)
    int32_t firstDynamic;// first batch of the dynamic part (static batches come first)
    uint32_t* mark;      // planVisit's visited marks
    uint32_t epoch;
    bool replan;
    bool ok;
};

static void OceanodeGraph_next(OceanodeGraph* unit, int inNumSamples);
static void OceanodeGraph_Dtor(OceanodeGraph* unit);

static inline float slotValue(OceanodeGraph* unit, int32_t slot);
static void evalNode(OceanodeGraph* unit, int32_t n);
#ifdef OG_STATS
static uint64_t ogBlocks = 0, ogNodes = 0, ogLazy = 0, ogReplans = 0, ogPlan = 0, ogBatches = 0, ogMaxNext = 0, ogMaxPlan = 0;
#include <mach/mach_time.h>
#endif

// ── the ops (3.13.0 code) ─────────────────────────────────────────────────────

static const float uninitializedControl = std::numeric_limits<float>::quiet_NaN();

static inline float Impulse_testWrapPhase(double prev_inc, double& phase) {
    if (prev_inc < 0.f) { // negative freqs
        if (phase <= 0.f) {
            phase += 1.f;
            if (phase <= 0.f) { // catch large phase jumps
                phase -= sc_ceil(phase);
            }
            return 1.f;
        } else {
            return 0.f;
        }
    } else { // positive freqs
        if (phase >= 1.f) {
            phase -= 1.f;
            if (phase >= 1.f) {
                phase -= sc_floor(phase);
            }
            return 1.f;
        } else {
            return 0.f;
        }
    }
}

static inline float binop(int special, float xa, float xb) {
    switch (special) {
    case bAdd: return xa + xb;
    case bSub: return xa - xb;
    case bMul: return xa * xb;
    case bFDiv: return xa / xb;
    case bMod: return sc_mod(xa, xb);
    case bLT: return xa < xb ? 1.f : 0.f;
    case bGT: return xa > xb ? 1.f : 0.f;
    case bLE: return xa <= xb ? 1.f : 0.f;
    case bGE: return xa >= xb ? 1.f : 0.f;
    case bMin: return sc_min(xa, xb);
    case bMax: return sc_max(xa, xb);
    case bRound: return sc_round(xa, xb);
    case bPow: return xa >= 0.f ? pow(xa, xb) : -pow(-xa, xb);
    }
    return 0.f;
}

template <typename F> inline F sc_invert(F x) { return -x; }

static inline float unop(int special, float x) {
    switch (special) {
    case uNeg: return sc_invert(x);
    case uAbs: return std::abs(x);
    case uCeil: return ceil(x);
    case uFloor: return floor(x);
    case uFrac: return sc_frac(x);
    case uExp: return exp(x);
    case uSin: return sin(x);
    case uCos: return cos(x);
    }
    return 0.f;
}

static inline const GNode& gnode(OceanodeGraph* unit, int32_t n) { return unit->nodes[n]; }

// the stamp a node carries once current: the block, or for a static node the control generation
static inline uint32_t curStamp(OceanodeGraph* unit, int32_t n) { return unit->isStatic[n] ? unit->staticGen : unit->block; }

// a slot's value this block, computing its node first if it is not current (the lazy path)
static inline float slotValue(OceanodeGraph* unit, int32_t slot) {
    const int32_t n = unit->owner[slot];
    if (n >= 0 && unit->stamp[n] != curStamp(unit, n))
        evalNode(unit, n);
    return unit->vals[slot];
}

// ── EnvGen, control rate (3.13.0: EnvGen_initSegment, check_gate, EnvGen_nextSegment,
// EnvGen_perform, EnvGen_next_k). Its inputs are read from the slots (all planned).
static bool EnvGen_initSegment(OceanodeGraph* unit, const GNode& nd, State& s, int& counter, double& level, double dur = -1) {
    auto Z = [&](int k) -> float { return unit->vals[unit->ins[nd.in + k]]; };
    int stageOffset = (s.estage << 2) + kEnvGen_nodeOffset;
    if (stageOffset + 4 > nd.nin) {
        Print("envelope went past end of inputs.\n");
        unit->vals[nd.out] = 0.f;   // ClearUnitOutputs
        NodeEnd(&unit->mParent->mNode);
        return false;
    }
    float previousEndLevel = s.eend;
    if (s.eshape == shape_Hold)
        level = previousEndLevel;
    double endLevel = Z(stageOffset) * Z(kEnvGen_levelScale) + Z(kEnvGen_levelBias); // scale levels
    if (dur < 0)
        dur = Z(stageOffset + 1) * Z(kEnvGen_timeScale);
    s.eshape = (int32)Z(stageOffset + 2);
    double curve = Z(stageOffset + 3);
    s.eend = endLevel;
    counter = (int32)(dur * unit->mRate->mSampleRate);
    counter = sc_max(1, counter);
    if (counter == 1)
        s.eshape = 1; // shape_Linear
    switch (s.eshape) {
    case shape_Step: { level = endLevel; } break;
    case shape_Hold: { level = previousEndLevel; } break;
    case shape_Linear: { s.egrow = (endLevel - level) / counter; } break;
    case shape_Exponential: { s.egrow = pow(endLevel / level, 1.0 / counter); } break;
    case shape_Sine: {
        double w = pi / counter;
        s.ea2 = (endLevel + level) * 0.5;
        s.eb1 = 2. * cos(w);
        s.ey1 = (endLevel - level) * 0.5;
        s.ey2 = s.ey1 * sin(pi * 0.5 - w);
        level = s.ea2 - s.ey1;
    } break;
    case shape_Welch: {
        double w = (pi * 0.5) / counter;
        s.eb1 = 2. * cos(w);
        if (endLevel >= level) {
            s.ea2 = level;
            s.ey1 = 0.;
            s.ey2 = -sin(w) * (endLevel - level);
        } else {
            s.ea2 = endLevel;
            s.ey1 = level - endLevel;
            s.ey2 = cos(w) * (level - endLevel);
        }
        level = s.ea2 + s.ey1;
    } break;
    case shape_Curve: {
        if (fabs(curve) < 0.001) {
            s.eshape = 1; // shape_Linear
            s.egrow = (endLevel - level) / counter;
        } else {
            double a1 = (endLevel - level) / (1.0 - exp(curve));
            s.ea2 = level + a1;
            s.eb1 = a1;
            s.egrow = exp(curve / counter);
        }
    } break;
    case shape_Squared: {
        s.ey1 = sqrt(level);
        s.ey2 = sqrt(endLevel);
        s.egrow = (s.ey2 - s.ey1) / counter;
    } break;
    case shape_Cubed: {
        s.ey1 = pow(level, 1.0 / 3.0);
        s.ey2 = pow(endLevel, 1.0 / 3.0);
        s.egrow = (s.ey2 - s.ey1) / counter;
    } break;
    };
    return true;
}

static bool EnvGen_check_gate(OceanodeGraph* unit, const GNode& nd, State& s, float prevGate, float gate, int& counter, double level) {
    auto Z = [&](int k) -> float { return unit->vals[unit->ins[nd.in + k]]; };
    if (prevGate <= 0.f && gate > 0.f) {
        s.estage = -1;
        s.ereleased = false;
        counter = 0;
        return false;
    } else if (gate <= -1.f && prevGate > -1.f) {
        // forced release: jump to last segment overriding its duration
        double dur = -gate - 1.f;
        counter = (int32)(dur * unit->mRate->mSampleRate);
        counter = sc_max(1, counter) + 0;
        s.estage = static_cast<int>(Z(kEnvGen_numStages) - 1);
        s.ereleased = true;
        EnvGen_initSegment(unit, nd, s, counter, level, dur);
        return false;
    } else if (prevGate > 0.f && gate <= 0.f && s.erelease >= 0 && !s.ereleased) {
        counter = 0;
        s.estage = s.erelease - 1;
        s.ereleased = true;
        return false;
    }
    return true;
}

static bool EnvGen_nextSegment(OceanodeGraph* unit, const GNode& nd, State& s, int& counter, double& level) {
    auto Z = [&](int k) -> float { return unit->vals[unit->ins[nd.in + k]]; };
    int numstages = (int)Z(kEnvGen_numStages);
    if (s.estage + 1 >= numstages) { // num stages
        counter = INT_MAX;
        s.eshape = 0;
        level = s.eend;
        // doneAction 0 (the converter refuses others): DoneAction does nothing
    } else if (s.estage == ENVGEN_NOT_STARTED) {
        counter = INT_MAX;
        return true;
    } else if (s.estage + 1 == (int)Z(kEnvGen_releaseNode) && !s.ereleased) { // sustain stage
        int loopNode = (int)Z(kEnvGen_loopNode);
        if (loopNode >= 0 && loopNode < numstages) {
            s.estage = loopNode;
            return EnvGen_initSegment(unit, nd, s, counter, level);
        } else {
            counter = INT_MAX;
            s.eshape = shape_Sustain;
            level = s.eend;
        }
    } else {
        s.estage++;
        return EnvGen_initSegment(unit, nd, s, counter, level);
    }
    return true;
}

// EnvGen_next_k (one sample; EnvGen_perform<false> with nsmps 1)
static void EnvGen_next_k(OceanodeGraph* unit, const GNode& nd, State& s) {
    float gate = unit->vals[unit->ins[nd.in + kEnvGen_gate]];
    int counter = s.ecounter;
    double level = s.elevel;
    EnvGen_check_gate(unit, nd, s, s.eprevGate, gate, counter, level);
    s.eprevGate = gate;
    if (counter <= 0) {
        bool success = EnvGen_nextSegment(unit, nd, s, counter, level);
        if (!success)
            return;
    }
    float* out = unit->vals + nd.out;
    switch (s.eshape) {
    case shape_Step:
    case shape_Hold: { *out = level; } break;
    case shape_Linear: { double grow = s.egrow; *out = level; level += grow; } break;
    case shape_Exponential: { double grow = s.egrow; *out = level; level *= grow; } break;
    case shape_Sine: {
        double a2 = s.ea2, b1 = s.eb1, y2 = s.ey2, y1 = s.ey1;
        *out = level;
        double y0 = b1 * y1 - y2;
        level = a2 - y0; y2 = y1; y1 = y0;
        s.ey1 = y1; s.ey2 = y2;
    } break;
    case shape_Welch: {
        double a2 = s.ea2, b1 = s.eb1, y2 = s.ey2, y1 = s.ey1;
        *out = level;
        double y0 = b1 * y1 - y2;
        level = a2 + y0; y2 = y1; y1 = y0;
        s.ey1 = y1; s.ey2 = y2;
    } break;
    case shape_Curve: {
        double a2 = s.ea2, b1 = s.eb1, grow = s.egrow;
        *out = level;
        b1 *= grow;
        level = a2 - b1;
        s.eb1 = b1;
    } break;
    case shape_Squared: {
        double grow = s.egrow, y1 = s.ey1;
        *out = level; y1 += grow; level = y1 * y1;
        s.ey1 = y1;
    } break;
    case shape_Cubed: {
        double grow = s.egrow, y1 = s.ey1;
        *out = level; y1 += grow; y1 = sc_max(y1, 0); level = y1 * y1 * y1;
        s.ey1 = y1;
    } break;
    case shape_Sustain: { *out = level; } break;
    }
    s.elevel = level;
    s.ecounter = counter - 1;
}

// Decisions a plan assumes (OceanodeGraph::pdec): a Select's chosen input, or whether a
// product's first factor is 0. kAny: the plan computes every input (cheap ones), so
// any decision is covered.
static const uint8_t kAny = 255;

// One op. Fast: run from the plan, whose unconditional inputs have run already this
// block (read directly); the conditional ones (a Select's choice, a product's second
// factor, a Latch's input) go through slotValue, and a decision other than the plan's
// asks for a new plan. Not Fast: every input through slotValue (the lazy path).
template <bool Fast> static inline void runNode(OceanodeGraph* unit, int32_t n) {
    const GNode& nd = gnode(unit, n);
    const int32_t* ins = unit->ins + nd.in;
    float* vals = unit->vals;
    auto in = [&](int k) -> float { return Fast ? vals[ins[k]] : slotValue(unit, ins[k]); };
    auto cin = [&](int k) -> float { return slotValue(unit, ins[k]); };
    auto decide = [&](uint8_t d) {
        if (Fast && unit->pdec[n] != kAny && unit->pdec[n] != d) { unit->replan = true; unit->unstable[n] = 1; }
    };
    float* out = vals + nd.out;
    unit->stamp[n] = curStamp(unit, n);
    switch (nd.op) {
    case OpBin:
        if (nd.special == bMul) {
            // the cheaper factor first (nd.first); exactly 0: the other is not needed
            const int f = nd.first;
            const float x = cin(f);
            if (x == 0.f) { decide(1); out[0] = 0.f; return; }
            decide(0);
            const float y = cin(1 - f);
            out[0] = f == 0 ? x * y : y * x;
            return;
        }
        out[0] = binop(nd.special, in(0), in(1));
        return;
    case OpUn:
        out[0] = unop(nd.special, in(0));
        return;
    case OpMulAdd: { // next_scalar: (in0 * in1) + in2
        const int f = nd.first;
        const float x = cin(f);
        if (x == 0.f) { decide(1); out[0] = 0.f + in(2); return; }
        decide(0);
        const float y = cin(1 - f);
        const float in0 = f == 0 ? x : y, in1 = f == 0 ? y : x, in2 = in(2);
        out[0] = (in0 * in1) + in2;
        return;
    }
    case OpSum3: {
        const float a = in(0), b = in(1), c = in(2);
        out[0] = a + b + c;
        return;
    }
    case OpSum4: {
        const float a = in(0), b = in(1), c = in(2), d = in(3);
        out[0] = a + b + c + d;
        return;
    }
    case OpClip: // Clip_next_k
        out[0] = sc_clip(in(0), in(1), in(2));
        return;
    case OpWrap: { // Wrap_next_aa
        const float x = in(0), curlo = in(1), curhi = in(2);
        out[0] = sc_wrap(x, curlo, curhi, curhi - curlo);
        return;
    }
    case OpSelect: { // Select_next_1
        int32 maxindex = nd.nin - 1;
        int32 index = (int32)in(0) + 1;
        index = sc_clip(index, 1, maxindex);
        decide((uint8_t)index);
        out[0] = cin(index);
        return;
    }
    case OpSanitize: { // Sanitize_next_kk
        const float samp = in(0), replace = in(1);
        switch (std::fpclassify(samp)) {
        case FP_INFINITE:
        case FP_NAN:
        case FP_SUBNORMAL:
            out[0] = replace;
            break;
        default:
            out[0] = samp;
        };
        return;
    }
    case OpHPZ1: { // HPZ1_next, one sample
        State& s = unit->st[nd.state];
        double x0;
        double x1 = s.d0;
        x0 = in(0);
        out[0] = 0.5f * (x0 - x1);
        x1 = x0;
        s.d0 = x1;
        return;
    }
    case OpOnePole: { // OnePole_next_k, one sample
        State& s = unit->st[nd.state];
        const float in0 = in(0), in1 = in(1);
        double b1 = s.d0;
        s.d0 = in1;
        double y1 = s.d1;
        if (b1 == s.d0) {
            if (b1 >= 0.f) {
                double y0 = in0; out[0] = y1 = y0 + b1 * (y1 - y0);
            } else {
                double y0 = in0; out[0] = y1 = y0 + b1 * (y1 + y0);
            }
        } else {
            double b1_slope = (s.d0 - b1) * (double)unit->mRate->mSlopeFactor;
            if (b1 >= 0.f && s.d0 >= 0) {
                double y0 = in0; out[0] = y1 = y0 + b1 * (y1 - y0); b1 += b1_slope;
            } else if (b1 <= 0.f && s.d0 <= 0) {
                double y0 = in0; out[0] = y1 = y0 + b1 * (y1 + y0); b1 += b1_slope;
            } else {
                double y0 = in0; out[0] = y1 = (1.f - std::abs(b1)) * y0 + b1 * y1; b1 += b1_slope;
            }
        }
        s.d1 = zapgremlins(y1);
        return;
    }
    case OpLag: { // Lag_next_1
        State& s = unit->st[nd.state];
        const float in0 = in(0);
        float lag = in(1);
        double y1 = s.d1;
        double b1 = s.d0;
        if (lag == s.f0) {
            double y0 = in0;
            out[0] = y1 = y0 + b1 * (y1 - y0);
        } else {
            s.d0 = b1 = lag == 0.f ? 0.f : exp(log001 / (lag * unit->mRate->mSampleRate));
            s.f0 = lag;
            double y0 = in0;
            out[0] = y1 = y0 + b1 * (y1 - y0);
        }
        s.d1 = zapgremlins(y1);
        return;
    }
    case OpLatch: { // Latch_next_ak: the input only when the trigger rises
        State& s = unit->st[nd.state];
        float level = s.f2;
        float curtrig = in(1);
        if (s.f1 <= 0.f && curtrig > 0.f)
            level = cin(0);
        out[0] = level;
        s.f1 = curtrig;
        s.f2 = level;
        return;
    }
    case OpSweep: { // Sweep_next_kk
        State& s = unit->st[nd.state];
        float curin = in(0);
        double rate = in(1) * unit->mRate->mSampleDur;
        float previn = s.f0;
        double level = s.d0;
        if (previn <= 0.f && curin > 0.f) {
            float frac = -previn / (curin - previn);
            level = frac * rate;
        }
        level += rate;
        out[0] = level;
        s.f0 = curin;
        s.d0 = level;
        return;
    }
    case OpRunningMax: { // RunningMax_next_ak
        State& s = unit->st[nd.state];
        float curtrig = in(1);
        float level = s.f2;
        float inlevel;
        inlevel = in(0);
        if (inlevel > level)
            level = inlevel;
        out[0] = level;
        if (s.f1 <= 0.f && curtrig > 0.f)
            level = inlevel;
        s.f1 = curtrig;
        s.f2 = level;
        return;
    }
    case OpImpulse: { // special 0 next_ii, 1 next_ki, 2 next_kk
        State& s = unit->st[nd.state];
        double phase = s.d0;
        if (nd.special == 0) {
            double inc = s.d1;
            out[0] = Impulse_testWrapPhase(inc, phase);
            phase += inc;
            s.d0 = phase;
        } else if (nd.special == 1) {
            double prev_inc = s.d1;
            const float mFreqMul = unit->mRate->mSampleDur;   // Impulse::mFreqMul is a float
            double inc = in(0) * mFreqMul;
            double incSlope = (inc - prev_inc) * (double)unit->mRate->mSlopeFactor;
            out[0] = Impulse_testWrapPhase(prev_inc, phase);
            prev_inc += incSlope;
            phase += prev_inc;
            s.d0 = phase;
            s.d1 = inc;
        } else {
            double prev_inc = s.d1;
            const float mFreqMul = unit->mRate->mSampleDur;
            double inc = in(0) * mFreqMul;
            double incSlope = (inc - prev_inc) * (double)unit->mRate->mSlopeFactor;
            double prev_off = s.d2;
            double off = in(1);
            double phaseSlope = (off - prev_off) * (double)unit->mRate->mSlopeFactor;
            bool phOffChanged = phaseSlope != 0.f;
            out[0] = Impulse_testWrapPhase(prev_inc, phase);
            if (phOffChanged) {
                phase += phaseSlope;
                Impulse_testWrapPhase(prev_inc, phase);
            }
            prev_inc += incSlope;
            phase += prev_inc;
            s.d0 = phase;
            s.d2 = off;
            s.d1 = inc;
        }
        return;
    }
    case OpTRand: { // TRand_next_k
        State& s = unit->st[nd.state];
        float trig = in(2);
        if (trig > 0.f && s.f0 <= 0.f) {
            float lo = in(0);
            float hi = in(1);
            float range = hi - lo;
            RGen& rgen = *unit->mParent->mRGen;
            out[0] = s.f1 = rgen.frand() * range + lo;
        } else {
            out[0] = s.f1;
        }
        s.f0 = trig;
        return;
    }
    case OpLFNoise2: { // LFNoise2_next, one sample
        State& s = unit->st[nd.state];
        float freq = in(0);
        float level = (float)s.d0;
        float slope = (float)s.d1;
        float curve = (float)s.d2;
        int counter = s.i0;
        RGET
        int remain = 1;
        do {
            if (counter <= 0) {
                float value = s.f4;
                s.f4 = frand2(s1, s2, s3);
                level = s.f5;
                s.f5 = (s.f4 + value) * .5;
                counter = (int32)(unit->mRate->mSampleRate / sc_max(freq, .001f));
                counter = sc_max(2, counter);
                float fseglen = (float)counter;
                curve = 2.f * (s.f5 - level - fseglen * slope) / (fseglen * fseglen + fseglen);
            }
            int nsmps = sc_min(remain, counter);
            remain -= nsmps;
            counter -= nsmps;
            for (int i = 0; i < nsmps; ++i) { out[0] = level; slope += curve; level += slope; }
        } while (remain);
        s.d0 = level;
        s.d1 = slope;
        s.d2 = curve;
        s.i0 = counter;
        RPUT
        return;
    }
    case OpInRange: { // InRange_next
        float zin = in(0); float lo = in(1); float hi = in(2);
        out[0] = zin >= lo && zin <= hi ? 1.f : 0.f;
        return;
    }
    case OpDelay1: { // Delay1_next, one sample
        State& s = unit->st[nd.state];
        float x0;
        float x1 = s.f0;
        x0 = in(0);
        out[0] = x1;
        x1 = x0;
        s.f0 = x1;
        return;
    }
    case OpPulseCount: { // special 0: PulseCount_next_0, 1: PulseCount_next_k
        State& s = unit->st[nd.state];
        float curtrig = in(0);
        float level = s.f0;
        if (nd.special == 0) {
            if (s.f1 <= 0.f && curtrig > 0.f) { level += 1.f; }
        } else {
            float curreset = in(1);
            if (s.f2 <= 0.f && curreset > 0.f) level = 0.f;
            else if (s.f1 <= 0.f && curtrig > 0.f) { level += 1.f; }
            s.f2 = curreset;
        }
        out[0] = level;
        s.f1 = curtrig;
        s.f0 = level;
        return;
    }
    case OpEnvGen: { // its inputs read in EnvGen_next_k: make sure they ran
        if (!Fast) for (int k = 0; k < nd.nin; ++k) (void)in(k);
        EnvGen_next_k(unit, nd, unit->st[nd.state]);
        return;
    }
    case OpIn: { // In_next_k
        State& s = unit->st[nd.state];
        World* world = unit->mWorld;
        uint32 numChannels = nd.nout;
        float fbusChannel = in(0);
        if (fbusChannel != s.fbus) {
            s.fbus = fbusChannel;
            int busChannel = (int)fbusChannel;
            int lastChannel = busChannel + numChannels;
            if (!(busChannel < 0 || lastChannel > (int)world->mNumControlBusChannels))
                s.i0 = busChannel;
        }
        const int32 maxChannel = world->mNumControlBusChannels;
        const int32 firstOutputChannel = (int)fbusChannel;
        const float* bus = world->mControlBus + s.i0;
        for (uint32 i = 0; i < numChannels; ++i, bus++)
            out[i] = (firstOutputChannel + (int32)i < maxChannel) ? *bus : 0;
        return;
    }
    }
}

static void evalNode(OceanodeGraph* unit, int32_t n) {
#ifdef OG_STATS
    ++ogLazy;
#endif
    runNode<false>(unit, n);
}

// ── the plan ─────────────────────────────────────────────────────────────────
// The nodes the outputs and the stateful ops need under the decisions of the values
// they hold now, in graph order. A Select or a product whose skipped side is cheap
// (cone <= kCheap) computes it anyway (kAny), so a decision that flips every cycle
// (the classic shape's phase tests) never replans.
static const int32_t kCheap = 24;

static void planVisit(OceanodeGraph* unit, int32_t n) {
    if (unit->mark[n] == unit->epoch) return;
    unit->mark[n] = unit->epoch;
    const GNode& nd = gnode(unit, n);
    const int32_t* ins = unit->ins + nd.in;
    auto visitSlot = [&](int32_t slot) { const int32_t o = unit->owner[slot]; if (o >= 0) planVisit(unit, o); };
    auto coneOf = [&](int32_t slot) { const int32_t o = unit->owner[slot]; return o >= 0 ? unit->nodes[o].cone : 0; };
    auto valueOf = [&](int32_t slot) { return unit->vals[slot]; };
    uint8_t d = kAny;
    if (unit->unstable[n] && nd.op != OpLatch) {   // flipped lately: every input, no decision to watch
        for (int k = 0; k < nd.nin; ++k) visitSlot(ins[k]);
        unit->pdec[n] = kAny;
        unit->plan[unit->planLen++] = n;
        return;
    }
    switch (nd.op) {
    case OpBin:
        if (nd.special == bMul) {
            const int f = nd.first;
            visitSlot(ins[f]);
            if (coneOf(ins[1 - f]) > kCheap && valueOf(ins[f]) == 0.f) d = 1;
            else { visitSlot(ins[1 - f]); d = coneOf(ins[1 - f]) > kCheap ? 0 : kAny; }
            break;
        }
        for (int k = 0; k < nd.nin; ++k) visitSlot(ins[k]);
        break;
    case OpMulAdd: {
        const int f = nd.first;
        visitSlot(ins[f]); visitSlot(ins[2]);
        if (coneOf(ins[1 - f]) > kCheap && valueOf(ins[f]) == 0.f) d = 1;
        else { visitSlot(ins[1 - f]); d = coneOf(ins[1 - f]) > kCheap ? 0 : kAny; }
        break;
    }
    case OpSelect: {
        visitSlot(ins[0]);
        int32 maxindex = nd.nin - 1;
        int32 index = (int32)valueOf(ins[0]) + 1;
        index = sc_clip(index, 1, maxindex);
        int32_t skipped = 0;
        for (int k = 1; k < nd.nin; ++k) if (k != index) skipped += coneOf(ins[k]);
        if (skipped > kCheap) { visitSlot(ins[index]); d = (uint8_t)index; }
        else for (int k = 1; k < nd.nin; ++k) visitSlot(ins[k]);
        break;
    }
    case OpLatch:
        visitSlot(ins[1]);   // its input: on the trigger, lazily
        break;
    default:
        for (int k = 0; k < nd.nin; ++k) visitSlot(ins[k]);
    }
    unit->pdec[n] = d;
    unit->plan[unit->planLen++] = n;
}

// A OnePole whose coefficient was 0 and still is: its output is its input and its y1 is
// never read again (OnePole_next_k's next sample is y0 + b1_old * (...) with b1_old 0,
// whatever the new coefficient). Unless something reads it, it need not run.
static inline bool idleOnePole(OceanodeGraph* unit, int32_t n) {
    const GNode& nd = gnode(unit, n);
    if (nd.op != OpOnePole) return false;
    const State& s = unit->st[nd.state];
    return s.d0 == 0.0 && slotValue(unit, unit->ins[nd.in + 1]) == 0.f;
}

static int cmpInt(const void* a, const void* b) { return *(const int32_t*)a - *(const int32_t*)b; }

// Each node's instruction, fixed at construction (its code does not depend on the plan;
// the plan only sets its decision), and every node's place in run order: the static part
// first, then by level, code and graph order. A plan is then the marked nodes in this
// order: a linear pass, no sort on the audio thread.
static void prepareCode(OceanodeGraph* unit) {
    for (int32_t n = 0; n < unit->N; ++n) {
        const GNode& nd = gnode(unit, n);
        const int32_t* ins = unit->ins + nd.in;
        Instr& c = unit->codeAll[n];
        c.node = n; c.out = nd.out; c.first = nd.first; c.dec = kAny;
        c.a = nd.nin > 0 ? ins[0] : 0; c.b = nd.nin > 1 ? ins[1] : 0; c.c = nd.nin > 2 ? ins[2] : 0; c.d = nd.nin > 3 ? ins[3] : 0;
        c.st = nd.state;
        auto coneOf = [&](int32_t slot) { const int32_t o = unit->owner[slot]; return o >= 0 ? unit->nodes[o].cone : 0; };
        const bool costlyOther = ((nd.op == OpBin && nd.special == bMul) || nd.op == OpMulAdd) ? coneOf(ins[1 - nd.first]) > kCheap : false;
        uint16_t code = cGeneric;
        if (nd.op == OpBin) {
            switch (nd.special) {
            case bAdd: code = cAdd; break; case bSub: code = cSub; break;
            case bMul: code = costlyOther ? cMulZ : cMul; break;
            case bFDiv: code = cDiv; break; case bMod: code = cMod; break;
            case bLT: code = cLT; break; case bGT: code = cGT; break; case bLE: code = cLE; break; case bGE: code = cGE; break;
            case bMin: code = cMin; break; case bMax: code = cMax; break;
            }
        } else if (nd.op == OpUn) {
            switch (nd.special) {
            case uNeg: code = cNeg; break; case uAbs: code = cAbs; break; case uFloor: code = cFloor; break;
            case uFrac: code = cFrac; break; case uSin: code = cSin; break; case uCos: code = cCos; break;
            }
        } else if (nd.op == OpMulAdd) code = costlyOther ? cMulAddZ : cMulAdd;
        else if (nd.op == OpSum3) code = cSum3;
        else if (nd.op == OpClip) code = cClip;
        else if (nd.op == OpSelect && nd.nin == 3) code = cSelect2;
        else if (nd.op == OpSum4) code = cSum4;
        else if (nd.op == OpWrap) code = cWrap;
        else if (nd.op == OpSanitize) code = cSanitize;
        else if (nd.op == OpHPZ1) code = cHPZ1;
        else if (nd.op == OpOnePole) code = cOnePole;
        else if (nd.op == OpLag) code = cLag;
        else if (nd.op == OpLatch) code = cLatch;
        else if (nd.op == OpSweep) code = cSweep;
        else if (nd.op == OpRunningMax) code = cRunningMax;
        else if (nd.op == OpImpulse && nd.special == 0) code = cImpulseII;
        else if (nd.op == OpImpulse && nd.special == 1) code = cImpulseKI;
        else if (nd.op == OpTRand) code = cTRand;
        c.code = code;
        unit->order[n] = n;
    }
    std::sort(unit->order, unit->order + unit->N, [unit](int32_t x, int32_t y) {
        const int sx = unit->isStatic[x], sy = unit->isStatic[y];
        if (sx != sy) return sx > sy;   // the static part first
        const int32_t lx = unit->level[x], ly = unit->level[y];
        if (lx != ly) return lx < ly;
        const uint16_t cx = unit->codeAll[x].code, cy = unit->codeAll[y].code;
        if (cx != cy) return cx < cy;
        return x < y;                    // graph order (the random draws' order)
    });
}

static void buildPlan(OceanodeGraph* unit) {
    ++unit->epoch;
    unit->planLen = 0;
    for (int32_t e = 0; e < unit->numEager; ++e) {
        const int32_t n = unit->eager[e];
        if (idleOnePole(unit, n)) {   // only its coefficient, to see it wake
            const int32_t c = unit->owner[unit->ins[gnode(unit, n).in + 1]];
            if (c >= 0) planVisit(unit, c);
            continue;
        }
        planVisit(unit, n);
    }
    for (int32_t i = 0; i < unit->O; ++i) { const int32_t o = unit->owner[unit->outs[i]]; if (o >= 0) planVisit(unit, o); }
    unit->replan = false;
    // the marked nodes in run order; batches: one code at one level (a level never reads itself)
    int32_t len = 0;
    unit->numBatches = 0;
    unit->firstDynamic = -1;
    const uint32_t ep = unit->epoch;
    for (int32_t i = 0; i < unit->N; ++i) {
        const int32_t n = unit->order[i];
        if (unit->mark[n] != ep) continue;
        Instr& c = unit->code[len];
        c = unit->codeAll[n];
        c.dec = unit->pdec[n];
        if (len == 0 || c.code != unit->code[len - 1].code || unit->level[n] != unit->level[unit->code[len - 1].node]
            || unit->isStatic[n] != unit->isStatic[unit->code[len - 1].node]) {
            if (unit->firstDynamic < 0 && !unit->isStatic[n]) unit->firstDynamic = unit->numBatches;
            unit->batch[unit->numBatches++] = len;
        }
        ++len;
    }
    unit->planLen = len;
    unit->batch[unit->numBatches] = len;
    if (unit->firstDynamic < 0) unit->firstDynamic = unit->numBatches;
    unit->staticPending = true;   // newly planned static nodes may hold old values
}

// The constructors: each op's first sample as its Ctor computes it, in graph order
static void initNode(OceanodeGraph* unit, int32_t n) {
    const GNode& nd = gnode(unit, n);
    float* out = unit->vals + nd.out;
    auto v = [&](int k) { return unit->vals[unit->ins[nd.in + k]]; };   // inputs are already initialised
    State* sp = hasState(nd.op) ? &unit->st[nd.state] : nullptr;
    switch (nd.op) {
    case OpBin: out[0] = binop(nd.special, v(0), v(1)); break;
    case OpUn: out[0] = unop(nd.special, v(0)); break;
    case OpMulAdd: out[0] = (v(0) * v(1)) + v(2); break;
    case OpSum3: out[0] = v(0) + v(1) + v(2); break;
    case OpSum4: out[0] = v(0) + v(1) + v(2) + v(3); break;
    case OpClip: out[0] = sc_clip(v(0), v(1), v(2)); break;
    case OpWrap: { // Wrap_Ctor: Wrap_next_kk once (lo, hi from the inputs, no slope)
        float lo = v(1), hi = v(2);
        out[0] = sc_wrap(v(0), lo, hi, hi - lo);
        break;
    }
    case OpSelect: {
        int32 maxindex = nd.nin - 1;
        int32 index = (int32)v(0) + 1;
        index = sc_clip(index, 1, maxindex);
        out[0] = v(index);
        break;
    }
    case OpSanitize: {
        const float samp = v(0);
        switch (std::fpclassify(samp)) {
        case FP_INFINITE:
        case FP_NAN:
        case FP_SUBNORMAL: out[0] = v(1); break;
        default: out[0] = samp;
        }
        break;
    }
    case OpHPZ1: { // m_x1 = in; HPZ1_next(1)
        double x1 = v(0);
        double x0 = v(0);
        out[0] = 0.5f * (x0 - x1);
        sp->d0 = x0;
        break;
    }
    case OpOnePole: { // m_b1 = coef; m_y1 = 0; OnePole_next_a(1)
        sp->d0 = v(1);
        double y1 = 0.f;
        double y0 = v(0); double b1 = v(1);
        out[0] = y1 = y0 + b1 * (y1 - y0);
        sp->d1 = zapgremlins(y1);
        break;
    }
    case OpLag: { // m_lag uninitialized, m_b1 0, m_y1 = in; Lag_next(1)
        sp->f0 = uninitializedControl;
        sp->d0 = 0.f;
        sp->d1 = v(0);
        float lag = v(1);
        double y1 = sp->d1;
        double b1 = sp->d0;
        if (lag == sp->f0) {
            double y0 = v(0); out[0] = y1 = y0 + b1 * (y1 - y0);
        } else {
            sp->d0 = lag == 0.f ? 0.f : exp(log001 / (lag * unit->mRate->mSampleRate));
            double b1_slope = (sp->d0 - b1) * (double)unit->mRate->mSlopeFactor;
            sp->f0 = lag;
            b1 += b1_slope; double y0 = v(0); out[0] = y1 = y0 + b1 * (y1 - y0);
        }
        sp->d1 = zapgremlins(y1);
        break;
    }
    case OpLatch:
        sp->f1 = 0.f;
        sp->f2 = 0.f;
        out[0] = v(1) > 0.f ? v(0) : 0.f;
        break;
    case OpSweep:
        sp->f0 = v(0);
        out[0] = 0.f;
        sp->d0 = 0.f;
        break;
    case OpRunningMax:
        sp->f1 = 0.f;
        out[0] = sp->f2 = v(0);
        break;
    case OpImpulse: {
        double mPhaseOffset = v(1);
        float mFreqMul = unit->mRate->mSampleDur;   // a float member
        double mPhaseIncrement = v(0) * mFreqMul;
        double initOff = mPhaseOffset;
        double initInc = mPhaseIncrement;
        double initPhase = sc_wrap(initOff, 0.0, 1.0);
        if (initPhase == 0.0 && initInc >= 0.0)
            initPhase = 1.0;
        // func(unit, 1), then the state reset to its initial values
        double phase = initPhase;
        if (nd.special == 0) {
            out[0] = Impulse_testWrapPhase(mPhaseIncrement, phase);
        } else if (nd.special == 1) {
            double prev_inc = mPhaseIncrement;
            out[0] = Impulse_testWrapPhase(prev_inc, phase);
        } else {
            double prev_inc = mPhaseIncrement;
            double off = v(1);
            double phaseSlope = (off - mPhaseOffset) * (double)unit->mRate->mSlopeFactor;
            out[0] = Impulse_testWrapPhase(prev_inc, phase);
            if (phaseSlope != 0.f) { phase += phaseSlope; Impulse_testWrapPhase(prev_inc, phase); }
        }
        sp->d0 = initPhase;
        sp->d2 = initOff;
        sp->d1 = initInc;
        break;
    }
    case OpTRand: {
        float lo = v(0);
        float hi = v(1);
        float range = hi - lo;
        RGen& rgen = *unit->mParent->mRGen;
        out[0] = sp->f1 = rgen.frand() * range + lo;
        sp->f0 = v(2);
        break;
    }
    case OpLFNoise2:
        sp->i0 = 0;
        sp->d1 = 0.f;
        sp->d0 = 0.f;
        sp->d2 = 0.f;
        sp->f4 = unit->mParent->mRGen->frand2();
        sp->f5 = sp->f4 * .5f;
        evalNode(unit, n);
        break;
    case OpInRange: { float zin = v(0); float lo = v(1); float hi = v(2); out[0] = zin >= lo && zin <= hi ? 1.f : 0.f; break; }
    case OpDelay1: { // m_x1 = in; Delay1_next(1)
        sp->f0 = v(0);
        float x0; float x1 = sp->f0;
        x0 = v(0); out[0] = x1; x1 = x0; sp->f0 = x1;
        break;
    }
    case OpPulseCount: { // prevtrig 0, prevreset 0, level 0; PulseCount_next_k(1) whatever the calc function
        sp->f1 = 0.f; sp->f2 = 0.f; sp->f0 = 0.f;
        float curtrig = v(0), curreset = v(1), level = 0.f;
        if (sp->f2 <= 0.f && curreset > 0.f) level = 0.f;
        else if (sp->f1 <= 0.f && curtrig > 0.f) { level += 1.f; }
        out[0] = level;
        sp->f0 = level; sp->f1 = curtrig; sp->f2 = curreset;
        break;
    }
    case OpEnvGen: { // EnvGen_Ctor
        sp->eend = sp->elevel = v(kEnvGen_initLevel) * v(kEnvGen_levelScale) + v(kEnvGen_levelBias);
        sp->ecounter = 0;
        sp->estage = ENVGEN_NOT_STARTED;
        sp->eshape = shape_Hold;
        sp->eprevGate = 0.f;
        sp->ereleased = false;
        sp->erelease = (int)v(kEnvGen_releaseNode);
        sp->ea2 = sp->eb1 = sp->ey1 = sp->ey2 = sp->egrow = 0.0;
        const int initialShape = (int32)v(kEnvGen_nodeOffset + 2);
        if (initialShape == shape_Hold)
            sp->elevel = v(kEnvGen_nodeOffset); // we start at the end level
        out[0] = 0.f;
        EnvGen_next_k(unit, nd, *sp);
        break;
    }
    case OpIn:
        sp->fbus = std::numeric_limits<float>::quiet_NaN();
        sp->i0 = 0;
        evalNode(unit, n);
        break;
    }
}

void OceanodeGraph_Ctor(OceanodeGraph* unit) {
    unit->ok = false;
    unit->nodes = nullptr; unit->ins = nullptr; unit->outs = nullptr; unit->owner = nullptr;
    unit->vals = nullptr; unit->stamp = nullptr; unit->eager = nullptr; unit->st = nullptr;
    unit->plan = nullptr; unit->code = nullptr; unit->codeAll = nullptr; unit->order = nullptr; unit->level = nullptr; unit->batch = nullptr; unit->pdec = nullptr; unit->unstable = nullptr; unit->isStatic = nullptr; unit->leafStatic = nullptr; unit->prevLeaf = nullptr; unit->mark = nullptr;
    SETCALC(OceanodeGraph_next);
    auto P = [unit](int k) { return (int32_t)IN0(k); };
    if (unit->mNumInputs < 7 || P(0) != 7310 || P(1) != 2) {
        Print("OceanodeGraph: not a program (version 2)\n");
        for (uint32 i = 0; i < unit->mNumOutputs; ++i) OUT0(i) = 0.f;
        return;
    }
    const int32_t L = P(2), K = P(3), N = P(4), O = P(5), plen = P(6);
    unit->L = L; unit->K = K; unit->N = N; unit->O = O;
    if (plen + L != (int32_t)unit->mNumInputs || O != (int32_t)unit->mNumOutputs) {
        Print("OceanodeGraph: program and inputs / outputs disagree\n");
        for (uint32 i = 0; i < unit->mNumOutputs; ++i) OUT0(i) = 0.f;
        return;
    }
    // first pass: count inputs, outputs, states
    int32_t pos = 7 + K + L, numIns = 0, numOuts = 0, numStates = 0;
    for (int32_t n = 0; n < N; ++n) {
        const int32_t h = P(pos);
        const int nin = (h >> 11) & 63, nout = (h >> 17) & 63, op = h & 31;
        numIns += nin; numOuts += nout; if (hasState(op)) ++numStates;
        pos += 1 + nin;
    }
    const int32_t numSlots = L + K + numOuts;
    unit->numSlots = numSlots;
    unit->nodes = (GNode*)RTAlloc(unit->mWorld, sizeof(GNode) * std::max(N, 1));
    unit->ins = (int32_t*)RTAlloc(unit->mWorld, sizeof(int32_t) * std::max(numIns, 1));
    unit->outs = (int32_t*)RTAlloc(unit->mWorld, sizeof(int32_t) * std::max(O, 1));
    unit->owner = (int32_t*)RTAlloc(unit->mWorld, sizeof(int32_t) * numSlots);
    unit->vals = (float*)RTAlloc(unit->mWorld, sizeof(float) * numSlots);
    unit->stamp = (uint32_t*)RTAlloc(unit->mWorld, sizeof(uint32_t) * std::max(N, 1));
    unit->eager = (int32_t*)RTAlloc(unit->mWorld, sizeof(int32_t) * std::max(numStates, 1));
    unit->st = (State*)RTAlloc(unit->mWorld, sizeof(State) * std::max(numStates, 1));
    unit->plan = (int32_t*)RTAlloc(unit->mWorld, sizeof(int32_t) * std::max(N, 1));
    unit->code = (Instr*)RTAlloc(unit->mWorld, sizeof(Instr) * std::max(N, 1));
    unit->codeAll = (Instr*)RTAlloc(unit->mWorld, sizeof(Instr) * std::max(N, 1));
    unit->order = (int32_t*)RTAlloc(unit->mWorld, sizeof(int32_t) * std::max(N, 1));
    unit->level = (int32_t*)RTAlloc(unit->mWorld, sizeof(int32_t) * std::max(N, 1));
    unit->batch = (int32_t*)RTAlloc(unit->mWorld, sizeof(int32_t) * (std::max(N, 1) + 1));
    unit->pdec = (uint8_t*)RTAlloc(unit->mWorld, std::max(N, 1));
    unit->unstable = (uint8_t*)RTAlloc(unit->mWorld, std::max(N, 1));
    unit->isStatic = (uint8_t*)RTAlloc(unit->mWorld, std::max(N, 1));
    unit->leafStatic = (uint8_t*)RTAlloc(unit->mWorld, std::max(L, 1));
    unit->prevLeaf = (float*)RTAlloc(unit->mWorld, sizeof(float) * std::max(L, 1));
    unit->mark = (uint32_t*)RTAlloc(unit->mWorld, sizeof(uint32_t) * std::max(N, 1));
    if (!unit->nodes || !unit->ins || !unit->outs || !unit->owner || !unit->vals || !unit->stamp || !unit->eager || !unit->st
        || !unit->plan || !unit->code || !unit->codeAll || !unit->order || !unit->level || !unit->batch || !unit->pdec || !unit->unstable || !unit->isStatic || !unit->leafStatic || !unit->prevLeaf || !unit->mark) {
        Print("OceanodeGraph: out of real-time memory\n");
        for (uint32 i = 0; i < unit->mNumOutputs; ++i) OUT0(i) = 0.f;
        return;
    }
    for (int32_t i = 0; i < numSlots; ++i) unit->owner[i] = -1;
    for (int32_t i = 0; i < L; ++i) unit->vals[i] = IN0(plen + i);
    for (int32_t i = 0; i < K; ++i) unit->vals[L + i] = IN0(7 + i);
    for (int32_t i = 0; i < L; ++i) { unit->leafStatic[i] = P(7 + K + i) != 0; unit->prevLeaf[i] = unit->vals[i]; }
    pos = 7 + K + L;
    int32_t inAt = 0, outAt = L + K, stAt = 0;
    unit->numEager = 0;
    for (int32_t n = 0; n < N; ++n) {
        const int32_t h = P(pos);
        GNode& nd = unit->nodes[n];
        nd.op = h & 31; nd.special = (h >> 5) & 63; nd.nin = (h >> 11) & 63; nd.nout = (h >> 17) & 63;
        nd.in = inAt; nd.out = outAt; nd.state = hasState(nd.op) ? stAt++ : -1;
        int32_t cone = 1;
        for (int k = 0; k < nd.nin; ++k) {
            const int32_t s = P(pos + 1 + k);
            unit->ins[inAt + k] = s;
            if (unit->owner[s] >= 0) cone += unit->nodes[unit->owner[s]].cone;
        }
        nd.cone = cone > (1 << 30) ? (1 << 30) : cone;
        nd.first = 0;
        if ((nd.op == OpBin && nd.special == bMul) || nd.op == OpMulAdd) {
            auto coneOf = [&](int32_t slot) { const int32_t o = unit->owner[slot]; return o >= 0 ? unit->nodes[o].cone : 0; };
            nd.first = coneOf(unit->ins[inAt]) <= coneOf(unit->ins[inAt + 1]) ? 0 : 1;
        }
        for (int k = 0; k < nd.nout; ++k) unit->owner[outAt + k] = n;
        if (hasState(nd.op)) unit->eager[unit->numEager++] = n;
        if (nd.op >= OpCount) {
            Print("OceanodeGraph: unknown op %d\n", (int)nd.op);
            for (uint32 i = 0; i < unit->mNumOutputs; ++i) OUT0(i) = 0.f;
            return;
        }
        inAt += nd.nin; outAt += nd.nout; pos += 1 + nd.nin;
    }
    for (int32_t i = 0; i < O; ++i) unit->outs[i] = P(pos + i);
    // static nodes: stateless, not In, every input a constant, a control leaf or a static node
    for (int32_t n = 0; n < N; ++n) {
        const GNode& nd = unit->nodes[n];
        bool st = !hasState(nd.op) && nd.op != OpIn;
        for (int k = 0; st && k < nd.nin; ++k) {
            const int32_t s = unit->ins[nd.in + k];
            const int32_t o = unit->owner[s];
            if (o >= 0) st = unit->isStatic[o] != 0;
            else if (s < L) st = unit->leafStatic[s] != 0;
        }
        unit->isStatic[n] = st;
    }
    unit->staticGen = 0;
    unit->staticPending = true;
    // the constructors, in graph order
    unit->block = 0;
    for (int32_t n = 0; n < N; ++n) unit->stamp[n] = 0;
    for (int32_t n = 0; n < N; ++n) { initNode(unit, n); unit->stamp[n] = 0; }
    for (int32_t i = 0; i < O; ++i) OUT0(i) = unit->vals[unit->outs[i]];
    {   // levels: 1 + the deepest input. The random draws (TRand, LFNoise2) must run in graph
        // order: one placed at a lower level than the draw before it moves up to that level
        // (same op: the batch runs by node index) or one past it (another op: another batch),
        // which its consumers, later in graph order, follow. Voices keep their common levels.
        int32_t prevLevel = 0, prevOp = -1;
        for (int32_t n = 0; n < N; ++n) {
            const GNode& nd = unit->nodes[n];
            int32_t lv = 0;
            for (int k = 0; k < nd.nin; ++k) { const int32_t o = unit->owner[unit->ins[nd.in + k]]; if (o >= 0 && unit->level[o] > lv) lv = unit->level[o]; }
            lv += 1;
            if (nd.op == OpTRand || nd.op == OpLFNoise2) {
                if (nd.op == prevOp) { if (lv < prevLevel) lv = prevLevel; }
                else if (lv <= prevLevel) lv = prevLevel + 1;
                prevLevel = lv; prevOp = nd.op;
            }
            unit->level[n] = lv;
        }
    }
    unit->epoch = 0;
    for (int32_t n = 0; n < N; ++n) { unit->mark[n] = 0; unit->unstable[n] = 0; }
    prepareCode(unit);
    buildPlan(unit);
    unit->ok = true;
}

static void OceanodeGraph_next(OceanodeGraph* unit, int inNumSamples) {
    if (!unit->ok) return;
#ifdef OG_STATS
    const uint64_t t0 = mach_absolute_time();
#endif
    const int32_t L = unit->L, plen = (int32_t)unit->mNumInputs - L;
    bool controlsChanged = false;
    for (int32_t i = 0; i < L; ++i) {
        const float x = IN0(plen + i);
        unit->vals[i] = x;
        if (unit->leafStatic[i] && !(x == unit->prevLeaf[i] && std::signbit(x) == std::signbit(unit->prevLeaf[i]))) controlsChanged = true;
        unit->prevLeaf[i] = x;
    }
    // a control changed (or a new plan): the static part runs this block, under a new generation
    const bool runStatic = controlsChanged || unit->staticPending;
    if (runStatic) { ++unit->staticGen; unit->staticPending = false; }
    if (++unit->block == 0) { // wrapped: make every stamp stale
        for (int32_t n = 0; n < unit->N; ++n) unit->stamp[n] = 0xffffffffu;
        unit->block = 1;
    }
    // the plan, in graph order; a node a decision already pulled in has run
    float* v = unit->vals;
    uint32_t* stamp = unit->stamp;
    const uint32_t blk = unit->block;
    const Instr* code = unit->code;
    State* st = unit->st;
    const double slopeFactor = (double)unit->mRate->mSlopeFactor;
    const double sampleDur = unit->mRate->mSampleDur;
    // batches: one dispatch per (level, code); stateless ops need no "ran already" test
    // (running one twice gives the same value), stateful ones do
#define OG_RUN(CODE, STATEFUL, ...) \
    case CODE: { \
        auto f = [&](const Instr& c) { __VA_ARGS__ }; \
        for (; it < end; ++it) { if (STATEFUL && stamp[it->node] == blk) continue; f(*it); stamp[it->node] = sblk; } \
        break; \
    }
    for (int32_t bi = runStatic ? 0 : unit->firstDynamic, nb = unit->numBatches; bi < nb; ++bi) {
        const uint32_t sblk = bi < unit->firstDynamic ? unit->staticGen : blk;   // the stamp this batch leaves
        const Instr* it = code + unit->batch[bi];
        const Instr* const end = code + unit->batch[bi + 1];
        switch (it->code) {
        // BinaryOpUGen / UnaryOpUGen *_1, MulAdd / Sum3 / Sum4 next_scalar, Clip_next_k, Wrap_next_aa, Select_next_1
        OG_RUN(cAdd, false, v[c.out] = v[c.a] + v[c.b];)
        OG_RUN(cSub, false, v[c.out] = v[c.a] - v[c.b];)
        OG_RUN(cMul, false, v[c.out] = v[c.a] * v[c.b];)
        OG_RUN(cDiv, false, v[c.out] = v[c.a] / v[c.b];)
        OG_RUN(cMod, false, float xa = v[c.a]; float xb = v[c.b]; v[c.out] = sc_mod(xa, xb);)
        OG_RUN(cLT, false, float xa = v[c.a]; float xb = v[c.b]; v[c.out] = xa < xb ? 1.f : 0.f;)
        OG_RUN(cGT, false, float xa = v[c.a]; float xb = v[c.b]; v[c.out] = xa > xb ? 1.f : 0.f;)
        OG_RUN(cLE, false, float xa = v[c.a]; float xb = v[c.b]; v[c.out] = xa <= xb ? 1.f : 0.f;)
        OG_RUN(cGE, false, float xa = v[c.a]; float xb = v[c.b]; v[c.out] = xa >= xb ? 1.f : 0.f;)
        OG_RUN(cMin, false, float xa = v[c.a]; float xb = v[c.b]; v[c.out] = sc_min(xa, xb);)
        OG_RUN(cMax, false, float xa = v[c.a]; float xb = v[c.b]; v[c.out] = sc_max(xa, xb);)
        OG_RUN(cNeg, false, v[c.out] = sc_invert(v[c.a]);)
        OG_RUN(cAbs, false, v[c.out] = std::abs(v[c.a]);)
        OG_RUN(cFloor, false, v[c.out] = floor(v[c.a]);)
        OG_RUN(cFrac, false, v[c.out] = sc_frac(v[c.a]);)
        OG_RUN(cSin, false, v[c.out] = sin(v[c.a]);)
        OG_RUN(cCos, false, v[c.out] = cos(v[c.a]);)
        OG_RUN(cMulAdd, false, v[c.out] = (v[c.a] * v[c.b]) + v[c.c];)
        OG_RUN(cSum3, false, v[c.out] = v[c.a] + v[c.b] + v[c.c];)
        OG_RUN(cSum4, false, v[c.out] = v[c.a] + v[c.b] + v[c.c] + v[c.d];)
        OG_RUN(cClip, false, v[c.out] = sc_clip(v[c.a], v[c.b], v[c.c]);)
        OG_RUN(cWrap, false, const float x = v[c.a], curlo = v[c.b], curhi = v[c.c]; v[c.out] = sc_wrap(x, curlo, curhi, curhi - curlo);)
        OG_RUN(cSanitize, false,
            const float samp = v[c.a];
            const int cls = std::fpclassify(samp);
            v[c.out] = (cls == FP_INFINITE || cls == FP_NAN || cls == FP_SUBNORMAL) ? v[c.b] : samp;)
        OG_RUN(cMulZ, false,   // the plan skipped (dec 1) or computed (dec 0) the other factor
            if (c.dec == kAny) { v[c.out] = v[c.a] * v[c.b]; return; }   // both factors planned
            const int32_t fs = c.first == 0 ? c.a : c.b, os = c.first == 0 ? c.b : c.a;
            const float x = v[fs];
            if (x == 0.f) { if (c.dec != 1) { unit->replan = true; unit->unstable[c.node] = 1; } v[c.out] = 0.f; return; }
            if (c.dec != 0) { unit->replan = true; unit->unstable[c.node] = 1; }
            const float y = slotValue(unit, os);
            v[c.out] = c.first == 0 ? x * y : y * x;)
        OG_RUN(cMulAddZ, false,
            if (c.dec == kAny) { v[c.out] = (v[c.a] * v[c.b]) + v[c.c]; return; }   // both factors planned
            const int32_t fs = c.first == 0 ? c.a : c.b, os = c.first == 0 ? c.b : c.a;
            const float x = v[fs];
            if (x == 0.f) { if (c.dec != 1) { unit->replan = true; unit->unstable[c.node] = 1; } v[c.out] = 0.f + v[c.c]; return; }
            if (c.dec != 0) { unit->replan = true; unit->unstable[c.node] = 1; }
            const float y = slotValue(unit, os);
            const float in0 = c.first == 0 ? x : y, in1 = c.first == 0 ? y : x;
            v[c.out] = (in0 * in1) + v[c.c];)
        OG_RUN(cSelect2, false,
            int32 index = (int32)v[c.a] + 1;
            index = sc_clip(index, 1, 2);
            if (c.dec != kAny && c.dec != index) { unit->replan = true; unit->unstable[c.node] = 1; }
            v[c.out] = c.dec == kAny ? v[index == 1 ? c.b : c.c] : slotValue(unit, index == 1 ? c.b : c.c);)
        // the stateful ops: the same code as runNode's, state resolved
        OG_RUN(cHPZ1, true,
            State& s = st[c.st];
            double x0 = v[c.a];
            double x1 = s.d0;
            v[c.out] = 0.5f * (x0 - x1);
            s.d0 = x0;)
        OG_RUN(cOnePole, true,
            State& s = st[c.st];
            const float in0 = v[c.a], in1 = v[c.b];
            double b1 = s.d0;
            s.d0 = in1;
            double y1 = s.d1;
            if (b1 == s.d0) {
                if (b1 >= 0.f) { double y0 = in0; v[c.out] = y1 = y0 + b1 * (y1 - y0); }
                else { double y0 = in0; v[c.out] = y1 = y0 + b1 * (y1 + y0); }
            } else {
                double b1_slope = (s.d0 - b1) * slopeFactor;
                if (b1 >= 0.f && s.d0 >= 0) { double y0 = in0; v[c.out] = y1 = y0 + b1 * (y1 - y0); b1 += b1_slope; }
                else if (b1 <= 0.f && s.d0 <= 0) { double y0 = in0; v[c.out] = y1 = y0 + b1 * (y1 + y0); b1 += b1_slope; }
                else { double y0 = in0; v[c.out] = y1 = (1.f - std::abs(b1)) * y0 + b1 * y1; b1 += b1_slope; }
            }
            s.d1 = zapgremlins(y1);)
        OG_RUN(cLag, true,
            State& s = st[c.st];
            const float in0 = v[c.a];
            float lag = v[c.b];
            double y1 = s.d1;
            double b1 = s.d0;
            if (lag == s.f0) {
                double y0 = in0; v[c.out] = y1 = y0 + b1 * (y1 - y0);
            } else {
                s.d0 = b1 = lag == 0.f ? 0.f : exp(log001 / (lag * unit->mRate->mSampleRate));
                s.f0 = lag;
                double y0 = in0; v[c.out] = y1 = y0 + b1 * (y1 - y0);
            }
            s.d1 = zapgremlins(y1);)
        OG_RUN(cLatch, true,
            State& s = st[c.st];
            float level = s.f2;
            float curtrig = v[c.b];
            if (s.f1 <= 0.f && curtrig > 0.f) level = slotValue(unit, c.a);
            v[c.out] = level;
            s.f1 = curtrig;
            s.f2 = level;)
        OG_RUN(cSweep, true,
            State& s = st[c.st];
            float curin = v[c.a];
            double rate = v[c.b] * sampleDur;
            float previn = s.f0;
            double level = s.d0;
            if (previn <= 0.f && curin > 0.f) { float frac = -previn / (curin - previn); level = frac * rate; }
            level += rate;
            v[c.out] = level;
            s.f0 = curin;
            s.d0 = level;)
        OG_RUN(cRunningMax, true,
            State& s = st[c.st];
            float curtrig = v[c.b];
            float level = s.f2;
            float inlevel = v[c.a];
            if (inlevel > level) level = inlevel;
            v[c.out] = level;
            if (s.f1 <= 0.f && curtrig > 0.f) level = inlevel;
            s.f1 = curtrig;
            s.f2 = level;)
        OG_RUN(cImpulseII, true,
            State& s = st[c.st];
            double phase = s.d0;
            double inc = s.d1;
            v[c.out] = Impulse_testWrapPhase(inc, phase);
            phase += inc;
            s.d0 = phase;)
        OG_RUN(cImpulseKI, true,
            State& s = st[c.st];
            double phase = s.d0;
            double prev_inc = s.d1;
            const float mFreqMul = sampleDur;
            double inc = v[c.a] * mFreqMul;
            double incSlope = (inc - prev_inc) * slopeFactor;
            v[c.out] = Impulse_testWrapPhase(prev_inc, phase);
            prev_inc += incSlope;
            phase += prev_inc;
            s.d0 = phase;
            s.d1 = inc;)
        OG_RUN(cTRand, true,
            State& s = st[c.st];
            float trig = v[c.c];
            if (trig > 0.f && s.f0 <= 0.f) {
                float lo = v[c.a];
                float hi = v[c.b];
                float range = hi - lo;
                RGen& rgen = *unit->mParent->mRGen;
                v[c.out] = s.f1 = rgen.frand() * range + lo;
            } else {
                v[c.out] = s.f1;
            }
            s.f0 = trig;)
        default:
            for (; it < end; ++it) if (stamp[it->node] != sblk) runNode<true>(unit, it->node);
            break;
        }
    }
#undef OG_RUN
    // the stateful ops all run every block (normally in the plan already)
    for (int32_t e = 0; e < unit->numEager; ++e) {
        const int32_t n = unit->eager[e];
        if (unit->stamp[n] == unit->block) continue;
        if (idleOnePole(unit, n)) continue;   // its coefficient (in the plan) is still 0
        evalNode(unit, n);
        if (gnode(unit, n).op == OpOnePole) unit->replan = true;   // it woke: plan its input
    }
    for (int32_t i = 0; i < unit->O; ++i) OUT0(i) = slotValue(unit, unit->outs[i]);
#ifdef OG_STATS
    ++ogBlocks; ogNodes = unit->N; ogPlan += unit->planLen; ogBatches += unit->numBatches; if (unit->replan) ++ogReplans;
#endif
#ifdef OG_STATS
#endif
    // every ~6 s, at an offset of its own (instances made together do not replan in one block):
    // decisions may have settled again
    if (((unit->block + (uint32_t)unit->mParent->mNode.mID * 97u) & 4095u) == 0) {
        for (int32_t n = 0; n < unit->N; ++n) unit->unstable[n] = 0;
        unit->replan = true;
    }
#ifdef OG_STATS
    const uint64_t t1 = mach_absolute_time();
#endif
    // at most one instance replans per server block (a replan visits the whole plan); the
    // others keep their plan one more block: the lazy path keeps every value exact meanwhile
    static uint32_t sReplanBlock = 0xffffffffu;
    static const World* sReplanWorld = nullptr;
    if (unit->replan && !(sReplanWorld == unit->mWorld && sReplanBlock == (uint32_t)unit->mWorld->mBufCounter)) {
        sReplanWorld = unit->mWorld;
        sReplanBlock = (uint32_t)unit->mWorld->mBufCounter;
        buildPlan(unit);
    }
#ifdef OG_STATS
    const uint64_t t2 = mach_absolute_time();
    if (t2 - t1 > ogMaxPlan) ogMaxPlan = t2 - t1;
    if (t2 - t0 > ogMaxNext) ogMaxNext = t2 - t0;
#endif
}

static void OceanodeGraph_Dtor(OceanodeGraph* unit) {
    World* w = unit->mWorld;
#ifdef OG_STATS
    if (ogBlocks)
    {
        mach_timebase_info_data_t tb; mach_timebase_info(&tb);
        Print("OG_STATS nodes %llu plan/block %.1f batches/block %.1f lazy/block %.2f replans %llu of %llu blocks; max block %.1f us, max replan %.1f us\n", (unsigned long long)ogNodes,
              (double)ogPlan / ogBlocks, (double)ogBatches / ogBlocks, (double)ogLazy / ogBlocks, (unsigned long long)ogReplans, (unsigned long long)ogBlocks,
              ogMaxNext * tb.numer / tb.denom / 1000.0, ogMaxPlan * tb.numer / tb.denom / 1000.0);
    }
#endif
    if (unit->nodes) RTFree(w, unit->nodes);
    if (unit->ins) RTFree(w, unit->ins);
    if (unit->outs) RTFree(w, unit->outs);
    if (unit->owner) RTFree(w, unit->owner);
    if (unit->vals) RTFree(w, unit->vals);
    if (unit->stamp) RTFree(w, unit->stamp);
    if (unit->eager) RTFree(w, unit->eager);
    if (unit->st) RTFree(w, unit->st);
    if (unit->plan) RTFree(w, unit->plan);
    if (unit->code) RTFree(w, unit->code);
    if (unit->codeAll) RTFree(w, unit->codeAll);
    if (unit->order) RTFree(w, unit->order);
    if (unit->level) RTFree(w, unit->level);
    if (unit->batch) RTFree(w, unit->batch);
    if (unit->pdec) RTFree(w, unit->pdec);
    if (unit->unstable) RTFree(w, unit->unstable);
    if (unit->isStatic) RTFree(w, unit->isStatic);
    if (unit->leafStatic) RTFree(w, unit->leafStatic);
    if (unit->prevLeaf) RTFree(w, unit->prevLeaf);
    if (unit->mark) RTFree(w, unit->mark);
}

PluginLoad(OceanodeGraph) {
    ft = inTable;
    DefineDtorUnit(OceanodeGraph);
}
