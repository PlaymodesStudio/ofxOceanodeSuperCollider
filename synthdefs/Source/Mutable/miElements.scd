(
~synthCreator.value("MiElements", {|n|
	var input, inBlow, inStrike, gate, on, vel, pitch, strength, contour;
	var bowLevel, blowLevel, strikeLevel, flow, mallet, bowTimb, blowTimb, strikeTimb;
	var geom, bright, damp, pos, space, model, easteregg, amp, sig;

	pitch = OceanodeParameterLag.ar(\pitch, 48, n, 0, 127, "vf", 1/30, true);
	// The gate is a level: how hard the note is played (scales Strength)
	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf").asArray.collect { |g| OceanodeLevelGate.ar(g) }.flop;
	on = gate[0];
	vel = gate[1];
	strength = OceanodeParameterLag.ar(\strength, 0.5, n, 0, 1, "vf", 1/30, true);
	// Envelope of bow and blow: AD .. ADSR .. AR
	contour = OceanodeParameterLag.ar(\contour, 0.2, n, 0, 1, "vf", 1/30, true);

	// Exciter
	bowLevel = OceanodeParameterLag.ar(\bowlevel, 0, n, 0, 1, "vf", 1/30, true);
	bowTimb = OceanodeParameterLag.ar(\bowtimb, 0.5, n, 0, 1, "vf", 1/30, true);
	blowLevel = OceanodeParameterLag.ar(\blowlevel, 0, n, 0, 1, "vf", 1/30, true);
	flow = OceanodeParameterLag.ar(\flow, 0.5, n, 0, 1, "vf", 1/30, true);
	blowTimb = OceanodeParameterLag.ar(\blowtimb, 0.5, n, 0, 1, "vf", 1/30, true);
	strikeLevel = OceanodeParameterLag.ar(\strikelevel, 0.5, n, 0, 1, "vf", 1/30, true);
	mallet = OceanodeParameterLag.ar(\mallet, 0.5, n, 0, 1, "vf", 1/30, true);
	strikeTimb = OceanodeParameterLag.ar(\striketimb, 0.5, n, 0, 1, "vf", 1/30, true);

	// Resonator
	model = OceanodeParameterDropdown.ar(\model, 0, n, "Modal:String:Strings");
	geom = OceanodeParameterLag.ar(\geom, 0.25, n, 0, 1, "vf", 1/30, true);
	bright = OceanodeParameterLag.ar(\bright, 0.5, n, 0, 1, "vf", 1/30, true);
	damp = OceanodeParameterLag.ar(\damp, 0.7, n, 0, 1, "vf", 1/30, true);
	pos = OceanodeParameterLag.ar(\pos, 0.2, n, 0, 1, "vf", 1/30, true);
	space = OceanodeParameterLag.ar(\space, 0.3, n, 0, 1, "vf", 1/30, true);
	// Easter egg: a dark 2x2-op FM synth
	easteregg = OceanodeParameter.ar(\easteregg, 0, n, 0, 1, "vi");
	amp = OceanodeParameterLag.ar(\amp, 0.5, n, 0, 1, "vf", 1/30, true);

	// Audio input: through the blow exciter (shaped by the envelope) and straight into the resonator
	input = In.ar(OceanodeInput.kr(\in), n);
	inBlow = OceanodeParameterLag.ar(\inblow, 0, n, 0, 1, "vf", 1/30, true);
	inStrike = OceanodeParameterLag.ar(\instrike, 0, n, 0, 1, "vf", 1/30, true);

	sig = n.collect { |c|
		var o = MiElements.ar(input[c] * inBlow[c], input[c] * inStrike[c], on[c], pitch[c],
			strength[c] * vel[c], contour[c], bowLevel[c], blowLevel[c], strikeLevel[c],
			flow[c], mallet[c], bowTimb[c], blowTimb[c], strikeTimb[c],
			geom[c], bright[c], damp[c], pos[c], space[c], model[c], easteregg[c]);
		// stereo out: odd channels take the left side, even ones the right
		o[c % 2]
	};
	sig = sig * amp.lincurve(0, 1, 0, 1, 4);

	OceanodeVoice.mark(velocity: false);   // it takes the gate's level itself
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments Elements modal voice: bow, blow and strike exciters into a modal or string resonator", category: "Source/Mutable");
)
