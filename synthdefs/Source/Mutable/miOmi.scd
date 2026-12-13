(
~synthCreator.value("MiOmi", {|n|
	var input, inSend, gate, on, vel, pitch, contour, detune, level1, level2, ratio1, ratio2;
	var fm1, fm2, fb, xfb, filterMode, cutoff, reson, strength, envAmt, rotate, space, amp, sig;

	pitch = OceanodeParameterLag.ar(\pitch, 48, n, 0, 127, "vf", 1/30, true);
	// The gate is a level: how loud the note is
	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf").asArray.collect { |g| OceanodeLevelGate.ar(g) }.flop;
	on = gate[0];
	vel = gate[1];
	// Envelope: AD .. ADSR
	contour = OceanodeParameterLag.ar(\contour, 0.2, n, 0, 1, "vf", 1/30, true);
	// Two FM oscillators
	detune = OceanodeParameterLag.ar(\detune, 0.25, n, 0, 1, "vf", 1/30, true);
	level1 = OceanodeParameterLag.ar(\level1, 0.5, n, 0, 1, "vf", 1/30, true);
	level2 = OceanodeParameterLag.ar(\level2, 0.5, n, 0, 1, "vf", 1/30, true);
	ratio1 = OceanodeParameterLag.ar(\ratio1, 0.5, n, 0, 1, "vf", 1/30, true);
	ratio2 = OceanodeParameterLag.ar(\ratio2, 0.5, n, 0, 1, "vf", 1/30, true);
	fm1 = OceanodeParameterLag.ar(\fm1, 0, n, 0, 1, "vf", 1/30, true);
	fm2 = OceanodeParameterLag.ar(\fm2, 0, n, 0, 1, "vf", 1/30, true);
	fb = OceanodeParameterLag.ar(\fb, 0, n, 0, 1, "vf", 1/30, true);
	xfb = OceanodeParameterLag.ar(\xfb, 0, n, 0, 1, "vf", 1/30, true);
	// Filter: LP .. HP .. BP
	filterMode = OceanodeParameterLag.ar(\filtermode, 0, n, 0, 1, "vf", 1/30, true);
	cutoff = OceanodeParameterLag.ar(\cutoff, 0.5, n, 0, 1, "vf", 1/30, true);
	reson = OceanodeParameterLag.ar(\reson, 0, n, 0, 1, "vf", 1/30, true);
	strength = OceanodeParameterLag.ar(\strength, 0.5, n, 0, 1, "vf", 1/30, true);
	envAmt = OceanodeParameterLag.ar(\envamt, 0.5, n, 0, 1, "vf", 1/30, true);
	// Stereo image
	rotate = OceanodeParameterLag.ar(\rotate, 0.2, n, 0, 1, "vf", 1/30, true);
	space = OceanodeParameterLag.ar(\space, 0.5, n, 0, 1, "vf", 1/30, true);
	amp = OceanodeParameterLag.ar(\amp, 0.5, n, 0, 1, "vf", 1/30, true);

	// Audio input: external modulation of the oscillators
	input = In.ar(OceanodeInput.kr(\in), n);
	inSend = OceanodeParameterLag.ar(\insend, 0, n, 0, 1, "vf", 1/30, true);

	sig = n.collect { |c|
		var o = MiOmi.ar(input[c] * inSend[c], on[c], pitch[c], contour[c], detune[c],
			level1[c], level2[c], ratio1[c], ratio2[c], fm1[c], fm2[c], fb[c], xfb[c],
			filterMode[c], cutoff[c], reson[c], strength[c], envAmt[c], rotate[c], space[c]);
		// stereo out: odd channels take the left side, even ones the right
		o[c % 2] * vel[c]
	};
	sig = sig * amp.lincurve(0, 1, 0, 1, 4);

	OceanodeVoice.mark(velocity: false);   // it takes the gate's level itself
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments Ominous dual FM voice with multimode filter and envelope", category: "Source/Mutable");
)
