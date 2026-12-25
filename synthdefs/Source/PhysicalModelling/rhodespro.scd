(
// A Fender Rhodes from its mechanism (Rhodes is kept as it was for the presets
// that use it). The hammer strikes the tine; the tine swings past the magnetic
// pickup; the pickup's output is the change of the field it sees, and the field
// falls off around the pole piece (a bell curve, offset by the tine's voicing).
// A soft note swings little and stays round; a hard one swings across the curve
// and the pickup barks (2nd and 3rd harmonics up to the note's level): the level of the
// gate is the strike, and it changes the timbre, not only the loudness.
//   gate     a level: rising, the hammer strikes at it; falling, the damper
//   bark     the tine's voicing against the pickup: more = more even harmonics
//   tone     how far the tine swings at full strike (the pickup's closeness)
//   bell     the tine's high bending mode (about 7 x), the attack's "ding"
//   decay    x the measured ring times (the fundamental: about 20 s at F3)
//   release  how fast the damper stops the tine
//   hammer   the hammer's felt thump
//   beat     Hz between the tine and its tone bar (the slow shimmer)
//   drive    the preamp, before Lpf
// Targets: tim.kahn's Mark II notes on Freesound (2026-12-25): h2 -15..-20 dB,
// h3 -11..-32 dB at a medium strike, the fundamental ringing 16..22 s (fitted as the tests do).
~synthCreator.value("RhodesPro", {|n|
	var pitch, gate, levels, bark, tone, bell, decay, release, hammer, beat, drive, lpf;
	var on, strike, vel, freq, t1, tb, th, amp, env, damper, x, off, phi, sig, thump;

	pitch = OceanodeParameterLag.ar(\pitch, 60, n, 12, 120, "vf", 1/30, true);
	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf");
	levels = OceanodeParameterLag.ar(\levels, 0.5, n, 0, 1, "vf", 1/30, true);
	bark = OceanodeParameterLag.kr(\bark, 0.5, n, 0, 1, "vf", 1/30, true);
	tone = OceanodeParameterLag.kr(\tone, 0.5, n, 0, 1, "vf", 1/30, true);
	bell = OceanodeParameterLag.kr(\bell, 0.5, n, 0, 1, "vf", 1/30, true);
	decay = OceanodeParameterLag.kr(\decay, 1, n, 0.1, 4, "vf", 1/30, true);
	release = OceanodeParameterLag.kr(\release, 0.15, n, 0.02, 2, "vf", 1/30, true);
	hammer = OceanodeParameterLag.kr(\hammer, 0.3, n, 0, 1, "vf", 1/30, true);
	beat = OceanodeParameterLag.kr(\beat, 0.4, n, 0, 5, "vf", 1/30, true);
	drive = OceanodeParameterLag.kr(\drive, 0.2, n, 0, 1, "vf", 1/30, true);
	lpf = OceanodeParameterLag.kr(\lpf, 9000, n, 500, 20000, "vf", 1/30, true);

	// the strike: the gate's level (its highest since the note started: an
	// Oceanode value ramps over a block)
	on = gate > 0;
	vel = RunningMax.ar(gate, on);
	// the hammer strikes a block later, when the level has settled (its contact time is read then)
	strike = DelayN.ar(on, 0.05, ControlDur.ir);
	freq = pitch.midicps;
	t1 = decay * (10 * (175 / freq).sqrt).clip(2, 25);           // the tine's ring (to -60 dB)
	tb = (0.25 * (300 / freq).pow(0.3)).clip(0.05, 0.5);           // its bell mode's
	th = 0.003 - (0.0022 * vel);                                     // a harder strike, a shorter contact
	// how far the tine swings: 0.02 (softest) .. 1 (hardest: across the pickup's field, the 2nd and
	// 3rd harmonics as loud as the note) at Tone 0.5. Matched to the five velocity layers of
	// jRhodes3d (a 1977 Mark I, 2026-12-25): soft h2 -22 dB, hardest h2 >= h1
	amp = (0.02 + (1.0 * vel.pow(1.6))) * (0.6 + (tone * 0.8));

	// (envelope times are read when the hammer strikes: control rate)
	env = EnvGen.ar(Env([0, 1, 0.001], [A2K.kr(th), A2K.kr(t1)], [\sin, \exp]), strike);
	damper = EnvGen.ar(Env.asr(0, 1, release, -6), on);

	// the tine: its fundamental, the tone bar a few tenths of a Hz away, the bell mode
	x = SinOsc.ar(freq) + (SinOsc.ar(freq + beat) * 0.25);
	x = x * env * amp * damper;
	x = x + (SinOsc.ar((freq * 6.8).min(SampleRate.ir * 0.4)) * EnvGen.ar(Env.perc(0.0003, A2K.kr(tb)), strike) * bell * 0.08 * amp * vel);

	// the pickup: the change of a bell-curve field, offset by the voicing
	off = 0.7 - (0.35 * bark);
	phi = (((x + off).squared) * -1).exp;
	sig = HPF.ar(phi - Delay1.ar(phi), 20) * (SampleRate.ir / (2pi * freq)) / (2 * off * (off.squared * -1).exp);

	// the hammer's felt
	thump = LPF.ar(WhiteNoise.ar, 900) * EnvGen.ar(Env.perc(0.0005, 0.02), strike) * hammer * vel.squared * 0.15;
	sig = sig + thump;

	// the preamp
	sig = (sig * (1 + (drive * 4))).tanh / (1 + (drive * 4));   // (unity gain for small signals)
	sig = LPF.ar(sig, lpf.min(SampleRate.ir * 0.45));
	sig = LeakDC.ar(sig);

	OceanodeVoice.mark(velocity: false, floor: 0.0005);
	// (the pickup saturates on hard strikes: the strike also sets the loudness, about 30 dB soft to hard)
	Out.ar(OceanodeOutput.kr(\out), sig * levels * vel.sqrt * 2);
}, description: "Fender Rhodes from its mechanism: the strike changes the timbre (pickup bark), tine bell, tone bar, damper", category: "Source/PhysicalModelling");
)
