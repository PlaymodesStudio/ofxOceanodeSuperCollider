var dir = "/private/tmp/claude-501/s/082639364471/scratchpad/santi1/bench";
var nv = 24;
SynthDef(\bnull, { Out.ar(0, DC.ar(0) ! 2) }).writeDefFile(dir);
SynthDef(\bssaw, {
	var sig = (1..nv).collect { |v|
		var fr = (36 + v).midicps;
		var f = fr + (SinOscFB.ar(fr, 0) * fr * 0.3 * 8);
		var d = fr * 0.05;
		HPF.ar([0, -0.11002313, -0.06288439, -0.01952356, 0.01991221, 0.06216538, 0.10745242].collect { |k| LFSaw.ar(f + (d * k), Rand(0, 2)) }.sum * (1/7), fr)
	};
	Out.ar(0, Splay.ar(sig));
}).writeDefFile(dir);
SynthDef(\bsaw1, {   // the existing single source for scale: PolyCombOsc Saw
	var sig = (1..nv).collect { |v| var fr = (36 + v).midicps; PolyCombOsc.ar(fr, 0, 0, 1, fr, 0, 0.5) };
	Out.ar(0, Splay.ar(sig));
}).writeDefFile(dir);
SynthDef(\blp, {
	var sig = (1..nv).collect { |v| var x = WhiteNoise.ar; var fr = (80 + (v * 0.5)).midicps;
		XFade2.ar(LPF.ar(x, fr), BLowPass4.ar(x, fr, 1.0), -0.4) };
	Out.ar(0, Splay.ar(sig));
}).writeDefFile(dir);
SynthDef(\bm4, {
	var sig = (1..nv).collect { |v| var x = WhiteNoise.ar; var fr = (60 + v).midicps; ReaktorMulti4.ar(x, fr, 0.2, 9) };
	Out.ar(0, Splay.ar(sig));
}).writeDefFile(dir);
SynthDef(\bsvf, {
	var sig = (1..nv).collect { |v| var x = WhiteNoise.ar; var fr = (60 + v).midicps; ReaktorSVF4.ar(x, fr, 0.2, 2) };
	Out.ar(0, Splay.ar(sig));
}).writeDefFile(dir);
SynthDef(\bnoise, {
	var sig = (1..nv).collect { |v| WhiteNoise.ar };
	Out.ar(0, Splay.ar(sig));
}).writeDefFile(dir);
SynthDef(\bshape, {
	var sig = (1..nv).collect { |v| var x = WhiteNoise.ar * 0.5; XFade2.ar(x, (x * 0.42).sin, 0.23 * 2 - 1) };
	Out.ar(0, Splay.ar(sig));
}).writeDefFile(dir);
"PCBOX COMPILE DONE".postln;
