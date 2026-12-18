// SteamPipeBoxPoolGate<K>: SteamPipeBox's Extra Voices (shared/scVoicePool.h).
// The pool's allocator (Defaults/Modulation ModGateAlloc<N>_<K>) writes each
// pool voice's gate x level with the level ramping over the note's first
// block (K2A); SteamPipeVoice latches its velocity at the gate's first sample
// (with Legato, only there), so that ramp would play the note almost silent.
// This passes the gates a block late (\out, the voices' \gatebus and the
// envelopes'), while the voices read the velocity from the allocator's own
// gates (\in, their \velabus): settled by the time the late gate opens.
// No running server needed; plain UGens only.
(
var here=thisProcess.nowExecutingPath.dirname;
var root=here +/+ "CompiledSynthdefs", dir;
dir=root +/+ "SteamPipeBox";File.mkdir(root);File.mkdir(dir);
(2..16).do { |k|
    SynthDef(("SteamPipeBoxPoolGate"++k).asSymbol, {
        var gates=In.ar(\in.kr(0),k);
        Out.ar(\out.kr(0),DelayN.ar(gates,ControlDur.ir,ControlDur.ir));
    }).writeDefFile(dir);
};
)
