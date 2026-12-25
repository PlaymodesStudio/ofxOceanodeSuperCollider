// Test SynthDefs for tools/doublebass/render.py (written to the directory in d)
SynthDef(\bassTest, { |out = 0, freq = 55, gate = 0, pluck = 1, bow = 0, ppos = 0.42, pwidth = 3.5, bforce = 0.5, bspeed = 0.5,
		bpos = 0.13, rosin = 0.3, t60lo = 8, t60hi = 3.5, buzz = 0.2, body = 0.7, bodysize = 1, damp = 0.25, pol = 1.5, thump = 0.3, snap = 0.5, glide = 20, glidet = 0.08, hiloss = 0.18, amp = 1|
	Out.ar(out, BassVoice.ar(freq, gate, pluck, bow, ppos, pwidth, bforce, bspeed, bpos, rosin, t60lo, t60hi, buzz, body,
		bodysize, damp, pol, thump, snap, glide, glidet, hiloss) * amp);
}).writeDefFile(d);
// the baselines the user named: sc3-plugins' plucked and bowed strings
SynthDef(\dwgPluckTest, { |out = 0, freq = 55, gate = 0, amp = 0.5, pos = 0.27, c1 = 1, c3 = 30|
	var sig = DWGPlucked.ar(freq, amp, gate, pos, c1, c3, LPF.ar(Impulse.ar(0), 800) * 0 + K2A.ar(Trig.kr(gate, 0.004)) * 0.5, 0.1);
	Out.ar(out, sig);
}).writeDefFile(d);
SynthDef(\dwgBowTest, { |out = 0, freq = 55, gate = 0, amp = 0.5, force = 1, pos = 0.12, velb = 0.5|
	var sig = DWGBowed.ar(freq, velb, force, gate, pos, 0.1, 1, 3) * amp;
	Out.ar(out, DWGSoundBoard.ar(sig));
}).writeDefFile(d);
