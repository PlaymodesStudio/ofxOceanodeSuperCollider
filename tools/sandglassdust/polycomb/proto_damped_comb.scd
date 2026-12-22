(
var n = 16;
SynthDef(\ProtoComb16, {
	var sig = In.ar(\in.kr(0), n);
	var pitch = NamedControl.kr(\combpitch, 0 ! n) + NamedControl.kr(\combtranspose, 0 ! n);
	var fb = NamedControl.kr(\combfeed, 0.7 ! n).clip(-1.2, 1.2);
	var damp = \damp.kr(0).clip(0, 0.9999);        // one-pole coefficient in the loop (0: none)
	var freq = pitch.clip(0, 135).midicps.clip(20, 20000);
	var loop = LocalIn.ar(n);
	var y = sig + (fb * loop);
	var d = DelayC.ar(OnePole.ar(y, damp), 0.11, (freq.reciprocal - ControlDur.ir).max(SampleDur.ir));
	LocalOut.ar(d);
	Out.ar(\out.kr(0), d * \on.kr(1));
}).writeDefFile("/private/tmp/claude-501/s/082639364471/scratchpad/sgd/nrt/defs");
"PROTO_DONE".postln; 0.exit;
)
