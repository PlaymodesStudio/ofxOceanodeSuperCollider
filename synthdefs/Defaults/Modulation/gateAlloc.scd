// ModGateAlloc<N>_<K>: a voice pool for the Box synths ("Extra Voices"),
// AnalogBox's ABGateAlloc made general. N gate / pitch / velocity inputs
// (Oceanode values or cables) onto a pool of K voices (N < K), so a new note
// never restarts a voice that is still releasing: each new gate takes the next
// pool voice in turn (simultaneous ones the following), which follows its
// input's gate and pitch while its gate is open, then releases with its own
// pitch (the one it had just before it closed).
//
// Writes as ModGate<K> does: \out each pool voice's gate x level (audio, K),
// \vel level x velocity, \rnd per note (control, K); plus \pitchout (audio, K),
// each pool voice's pitch, for the node's pitch input (\pitch_ar, \pitch_sel 1).
//
// Built for every N 1..16 with K = 2N capped at 8, 16 and 32 (the Boxes'
// voice limits): the node picks K = min(its limit, 2N).
(
var root, dir;
root = if(thisProcess.nowExecutingPath.notNil,
    { thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs" },
    { Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs" });
dir = root +/+ "Modulation";
File.mkdir(root); File.mkdir(dir);

(1..16).do { |n|
    [8, 16, 32].collect { |cap| (n * 2).min(cap) }.asSet.asArray.sort.do { |k|
        if(k > n) {
            SynthDef(("ModGateAlloc" ++ n ++ "_" ++ k).asSymbol, {
                // a cable replaces the Oceanode values (a value left at 1 would hold every gate open)
                var gK = NamedControl.kr(\gate, 0 ! n) * (1 - \gate_sel.kr(0)), gA = (\gate_ar.ar(0 ! n) * \gate_sel.kr(0)).asArray;
                var inGate = ((K2A.ar(gK) + gA) > 0).asArray;
                // a note: a gate's rising edge, or a gate already open when this synth
                // starts (a preset saved with Gate at 1: ModGate's Impulse.ar(0))
                var start = Impulse.ar(0);
                var rise = inGate.collect { |g| ((HPZ1.ar(g) > 0) + (start * g)) > 0 };
                // the level: a cable's exactly at its edge, Oceanode values held at control rate
                var levelIn = n.collect { |i| Latch.ar(gA[i], rise[i]).max(K2A.ar(Gate.kr(gK.asArray[i], gK.asArray[i] > 0))).max(0) };
                var pIn = Select.ar(\pitch_sel.kr(0) > 0.5, [K2A.ar(NamedControl.kr(\pitch, 60 ! n)), \pitch_ar.ar(60 ! n)]).asArray;
                var vIn = Select.ar(\vel_sel.kr(0) > 0.5, [K2A.ar(NamedControl.kr(\velocity, 1 ! n)), \vel_ar.ar(1 ! n)]).asArray;
                var count = rise.sum;
                var base = Integrator.ar(count, 1) - count;                 // notes before this sample
                var slot = n.collect { |i| (base + if(i == 0) { 0 } { rise[0 .. (i - 1)].sum }) % k };
                var cur = n.collect { |i| Latch.ar(slot[i], rise[i]) };      // each input's current pool voice
                var pool = k.collect { |j|
                    var assign = n.collect { |i| rise[i] * ((slot[i] - j).abs < 0.5) };
                    var any = assign.sum > 0;
                    var owner = Latch.ar(n.collect { |i| assign[i] * i }.sum, any);
                    var isCur = (Select.ar(owner, cur) - j).abs < 0.5;
                    var gate = Select.ar(owner, inGate) * isCur;
                    // the level: followed for a block and a half after the note (an
                    // Oceanode value reaches audio rate as a ramp), then held
                    var settle = Trig1.ar(any, ControlDur.ir * 1.5);
                    var liveLevel = Select.ar(owner, levelIn);
                    var level = Select.ar(settle, [Latch.ar(liveLevel, DelayN.ar(any, 0.1, ControlDur.ir * 1.5)), liveLevel]);
                    // its own pitch through the release: while its gate is open the
                    // input's (glides, slides); once closed, what it played 10 ms before
                    // (a new note's pitch may arrive a little ahead of the gates)
                    var open = gate > 0;
                    var live = Select.ar(owner, pIn);
                    var start0 = Impulse.ar(0);   // (at start the input's pitch: the delay line is still empty)
                    var tail = Latch.ar(Select.ar(start0, [DelayN.ar(live, 0.02, 0.01), live]), (HPZ1.ar(open) < 0) + start0);
                    var pitch = Select.ar(open, [tail, live]);
                    // (also latched at start, as ModGate does: a voice's first note is not velocity 0)
                    var vel = Latch.ar(Select.ar(owner, vIn), DelayN.ar(any + Impulse.ar(0), 0.1, ControlDur.ir * 1.5));
                    [gate * level, pitch, vel * level, any]
                };
                Out.ar(\out.kr(0), pool.collect(_[0]));
                Out.ar(\pitchout.kr(0), pool.collect(_[1]));
                Out.kr(\vel.kr(0), A2K.kr(pool.collect(_[2])));
                Out.kr(\rnd.kr(0), A2K.kr(pool.collect { |v| TRand.ar(-1, 1, v[3] + Impulse.ar(0)) }));
            }).writeDefFile(dir);
        };
    };
};
)
