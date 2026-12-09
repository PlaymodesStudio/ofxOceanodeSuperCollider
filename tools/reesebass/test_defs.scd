// Test signals for tools/reesebass. Written to d (set by the caller).
// A gate with two notes: high from t1 for len seconds, and again from t2 for len.
SynthDef(\RBTwoGates, {
	var t = Sweep.ar(0, 1), t1 = \t1.kr(0.1), t2 = \t2.kr(1.1), len = \len.kr(0.5);
	Out.ar(\out.kr(16), (((t >= t1) * (t < (t1 + len))) + ((t >= t2) * (t < (t2 + len)))) * \level.kr(1));
}).writeDefFile(d);
SynthDef(\RBSine, { Out.ar(\out.kr(16), SinOsc.ar(\freq.kr(1000)) * \amp.kr(0.5)) }).writeDefFile(d);
SynthDef(\RBPink, { RandSeed.ir(1, 7); Out.ar(\out.kr(16), PinkNoise.ar * \amp.kr(0.25)) }).writeDefFile(d);
SynthDef(\RBWhite, { RandSeed.ir(1, 7); Out.ar(\out.kr(16), WhiteNoise.ar * \amp.kr(0.25)) }).writeDefFile(d);
// a level staircase: the amplitude steps from lo dB to hi dB, one step every stepdur
SynthDef(\RBStairs, {
	var k = (Sweep.ar(0, 1) / \stepdur.kr(0.5)).floor;
	var lev = (\lo.kr(-60) + (k * \step.kr(6))).min(\hi.kr(0)).dbamp;
	Out.ar(\out.kr(16), SinOsc.ar(\freq.kr(1000)) * lev);
}).writeDefFile(d);
// an exponential sine sweep
SynthDef(\RBSweep, {
	Out.ar(\out.kr(16), SinOsc.ar(XLine.ar(\f0.kr(20), \f1.kr(20000), \dur.kr(10))) * \amp.kr(0.25));
}).writeDefFile(d);
// a line on an audio bus, e.g. to sweep a control through a cable
SynthDef(\RBLine, { Out.ar(\out.kr(18), Line.ar(\a.kr(0), \b.kr(1), \dur.kr(1))) }).writeDefFile(d);
SynthDef(\RBLfo, { Out.ar(\out.kr(18), SinOsc.ar(\freq.kr(100)).range(\lo.kr(0), \hi.kr(1))) }).writeDefFile(d);
// two detuned saws: a plain reese to feed the effects
SynthDef(\RBReese, {
	var f = \freq.kr(55);
	Out.ar(\out.kr(16), (Saw.ar(f * [0.994, 1.006]).sum * 0.5) * \amp.kr(0.5));
}).writeDefFile(d);
// copies two input channels (the dry signal, for reference) to the outputs after the device under test
SynthDef(\RBCopy, { Out.ar(\out.kr(2), In.ar(\in.kr(16), 2)) }).writeDefFile(d);
