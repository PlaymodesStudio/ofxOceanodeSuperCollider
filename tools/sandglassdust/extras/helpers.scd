// Test-only SynthDefs for the extras tests (written to the folder given as the first argument):
// xPlay<n>: plays buffer `buf` (n channels) to audio bus `out` from the synth's first sample, once.
var dir = thisProcess.argv[0];
[1, 2, 4, 6].do { |n|
	SynthDef(("xPlay" ++ n).asSymbol, { |buf = 0, out = 0|
		Out.ar(out, PlayBuf.ar(n, buf, 1, 1, 0, 0, 2))
	}).writeDefFile(dir);
};
"HELPERS_DONE".postln;
0.exit;
