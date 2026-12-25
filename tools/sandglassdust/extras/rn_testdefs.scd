// Test-only SynthDefs for rn_*.py (written to the folder given as the first argument).
// xRN: the bare RegisterNoise UGen, all inputs as controls (t_res / t_chk are triggers).
// xPrims: every older OceanodePrimitives UGen on one seeded input, for the old-plugin / new-plugin null test.
var dir = thisProcess.argv[0];
SynthDef(\xRN, { |pos = 0, fine = 0, scale = 1, t_res = 0, t_chk = 0, tol = 0|
	Out.ar(0, RegisterNoise.ar(pos, fine, scale, t_res, t_chk, tol))
}).writeDefFile(dir);
SynthDef(\xPrims, { |buf = 0|
	var x = PlayBuf.ar(1, buf, 1, 1, 0, 0, 2);
	var lfo = SinOsc.ar(0.3).range(0, 1), trig = Impulse.ar(3), gate = LFPulse.ar(1.1, 0, 0.6);
	Out.ar(0, [
		CompensatedSVF.ar(x, lfo.linexp(0, 1, 60, 9000), lfo * 0.9, 0),
		CompensatedSVF.ar(x, 700, 0.7, 1),
		CompensatedSVF.ar(x, lfo.linexp(0, 1, 9000, 60), 0.5, 2),
		ZdfSVF.ar(x, lfo.linexp(0, 1, 80, 12000), lfo * 8 + 0.5, 0),
		ZdfSVF.ar(x, 1500, 3, 3),
		FilteredFeedbackDelay.ar(x, lfo * 30 + 2, 0.8, 3000, 0.3, 2, 0.6),
		EventADSRKernel.ar(trig, gate, 5, 80, 0.4, 120, lfo + 0.2),
		AsymmetricFollower.ar(x.abs, 0.002, 0.08),
		CongruentialRandomKernel.ar(trig, 1234, Impulse.ar(0.5), 0),
		CongruentialRandomKernel.ar(0, 77, 0, 1)
	])
}).writeDefFile(dir);
"TESTDEFS_DONE".postln;
0.exit;
