(
// An acoustic double bass, plucked or bowed, on BassVoice (ugens/OceanodeBass):
// a waveguide string with two polarisations, a finger as wide as its contact, a
// friction bow, the fingerboard's slap and the body's modes. Tuned against real
// upright bass notes (Freesound, 2026-12-25).
//   gate      a level. Rising: the finger plucks at it (Pluck). Up: the bow draws
//             at Bow x the level. Falling: the finger mutes the string (Damp).
//   pluck     how much a rising gate plucks (0 = arco only)
//   bow       how hard the bow draws while the gate is up (0 = pizzicato only)
//   pluckpos  where the finger plucks, from the bridge (0.42: over the end of the
//             fingerboard, jazz, matched to real notes; lower is thinner, slap-like)
//   finger    the finger's width in ms at A2 (wider = rounder, darker)
//   bowforce, bowspeed, bowpos, rosin   the bow (bowpos from the bridge)
//   sustain   ring time at the note (s); brightness: ring time at 600 Hz (s)
//   buzz      the string slapping the fingerboard on hard plucks (the growl)
//   body      body modes against the bridge's own sound; bodysize scales them
//   damp      how fast the finger mutes after the gate falls (s)
//   snap      the click as the string slips off the finger, with the flesh's noise (the attack's bite)
//   hiloss    how long the highs ring (s at 1.5 kHz): short = the bite fades in tens of ms
//   glide     cents sharp at the start of a full pluck, settling over glidetime (the string's
//             stretch); negative scoops up into the note
//   slide     glide time when the pitch changes (a slide on a held gate)
//   vibrato   depth in cents, vibrate its rate, vibdelay its fade-in after the start
// One voice per note (Voice Mode) or a fixed slot: on a fixed slot a held gate
// with a new pitch slides instead of plucking again.
~synthCreator.value("DoubleBass", {|n|
	var pitch, gate, levels, pluck, bow, pluckpos, finger, bowforce, bowspeed, bowpos, rosin;
	var sustain, brightness, buzz, body, bodysize, damp, pol, thump, slide, vibrato, vibrate, vibdelay;
	var snap, hiloss, glide, glidetime;
	var on, vib, freq, sig;

	pitch = OceanodeParameter.ar(\pitch, 33, n, 12, 84, "vf");
	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf");
	levels = OceanodeParameterLag.ar(\levels, 0.7, n, 0, 1, "vf", 1/30, true);
	pluck = OceanodeParameterLag.kr(\pluck, 1, n, 0, 1, "vf", 1/30, true);
	bow = OceanodeParameterLag.kr(\bow, 0, n, 0, 1, "vf", 1/30, true);
	pluckpos = OceanodeParameterLag.kr(\pluckpos, 0.42, n, 0.03, 0.5, "vf", 1/30, true);
	finger = OceanodeParameterLag.kr(\finger, 3.5, n, 0.3, 12, "vf", 1/30, true);
	bowforce = OceanodeParameterLag.kr(\bowforce, 0.5, n, 0, 1, "vf", 1/30, true);
	bowspeed = OceanodeParameterLag.kr(\bowspeed, 0.5, n, 0, 1, "vf", 1/30, true);
	bowpos = OceanodeParameterLag.kr(\bowpos, 0.13, n, 0.03, 0.3, "vf", 1/30, true);
	rosin = OceanodeParameterLag.kr(\rosin, 0.3, n, 0, 1, "vf", 1/30, true);
	sustain = OceanodeParameterLag.kr(\sustain, 8, n, 0.2, 30, "vf", 1/30, true);
	brightness = OceanodeParameterLag.kr(\brightness, 3.5, n, 0.05, 20, "vf", 1/30, true);
	buzz = OceanodeParameterLag.kr(\buzz, 0.2, n, 0, 1, "vf", 1/30, true);
	body = OceanodeParameterLag.kr(\body, 0.7, n, 0, 1, "vf", 1/30, true);
	bodysize = OceanodeParameterLag.kr(\bodysize, 1, n, 0.5, 2, "vf", 1/30, true);
	damp = OceanodeParameterLag.kr(\damp, 0.25, n, 0.01, 5, "vf", 1/30, true);
	pol = OceanodeParameterLag.kr(\pol, 1.5, n, 0, 10, "vf", 1/30, true);
	thump = OceanodeParameterLag.kr(\thump, 0.3, n, 0, 1, "vf", 1/30, true);
	snap = OceanodeParameterLag.kr(\snap, 0.5, n, 0, 1, "vf", 1/30, true);
	hiloss = OceanodeParameterLag.kr(\hiloss, 0.18, n, 0.02, 5, "vf", 1/30, true);
	glide = OceanodeParameterLag.kr(\glide, 20, n, -60, 60, "vf", 1/30, true);
	glidetime = OceanodeParameterLag.kr(\glidetime, 0.08, n, 0.005, 1, "vf", 1/30, true);
	slide = OceanodeParameter.kr(\slide, 0, n, 0, 2, "vf");
	vibrato = OceanodeParameterLag.kr(\vibrato, 0, n, 0, 50, "vf", 1/30, true);
	vibrate = OceanodeParameterLag.kr(\vibrate, 5, n, 0.5, 10, "vf", 1/30, true);
	vibdelay = OceanodeParameter.kr(\vibdelay, 0.3, n, 0, 3, "vf");

	on = gate > 0;
	// vibrato fades in after the start (a player settles first), only while the gate is up
	vib = SinOsc.kr(vibrate) * vibrato * EnvGen.kr(Env([0, 0, 1], [vibdelay, 0.4]), A2K.kr(on)) / 100;
	freq = (Lag.ar(pitch, slide) + K2A.ar(vib)).midicps;

	sig = BassVoice.ar(freq, gate, pluck, bow, pluckpos, finger, bowforce, bowspeed, bowpos, rosin,
		sustain, brightness, buzz, body, bodysize, damp, pol, thump, snap, glide, glidetime, hiloss);

	OceanodeVoice.mark(velocity: false, floor: 0.0005);
	Out.ar(OceanodeOutput.kr(\out), sig * levels);
}, description: "Acoustic double bass: pizzicato and arco on a waveguide string with body (BassVoice UGen)", category: "Source/PhysicalModelling");
)
