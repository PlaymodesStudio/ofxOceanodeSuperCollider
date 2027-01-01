(
// Each input channel is a source at (Position X, Position Y) metres around the
// listener: the delay of its distance (moving it bends the pitch), a level and
// a low-pass that fall with distance, and its angle on a ring of any number of
// speakers. Variable size since 2027-01-01 (it had as many speakers as inputs;
// with Num Speakers equal to them it is the same sound).
~synthCreator.value("PanAzDoppler", {|n, variables|
	var numSpeakers, signals, width, posX, posY, distance, amplitude, filtmin, filtmax, filt, falloffRate, gain, angle;

	numSpeakers = variables[0];
	signals = In.ar(OceanodeInput.kr(\in), n).asArray;

	width = OceanodeParameterLag.ar(\width, 2, n, 1, 13, "vf", 1/30, true).asArray;
	posX = OceanodeParameterLag.ar(\position_x, 1, n, -20, 20, "vf", 1/30, true).asArray;
	posY = OceanodeParameterLag.ar(\position_y, 1, n, -20, 20, "vf", 1/30, true).asArray;
	falloffRate = OceanodeParameterLag.ar(\falloff, 1, n, 0.1, 5, "vf", 1/30, true).asArray;
	filtmin = OceanodeParameter.ar(\cutmin, 20, n, 20, 130, "vf").asArray;
	filtmax = OceanodeParameter.ar(\cutmax, 130, n, 20, 130, "vf").asArray;
	gain = OceanodeParameterLag.ar(\levels, 1, n, 0, 1, "vf", 1/30, true).asArray;

	// How much of the ring the angle covers: 1 = the real angle, 2 = twice as wide,
	// with everything behind the listener held at the ends (legacy panazdoppler6)
	angle = OceanodeParameterLag.ar(\angle, 1, n, 0, 2, "vf", 1/30, true).asArray;

	distance = hypot(posX, posY);
	// Rounded levels off at 1 near the listener; Inverse square keeps growing
	// (legacy panazdoppler6 = Inverse square with Falloff 1 / sqrt(40) = 0.158).
	amplitude = (distance * falloffRate).squared;
	amplitude = Select.ar(OceanodeParameterDropdown.kr(\law, 0, n, "Rounded:Inverse square"), [
		1 / (1 + amplitude), 1 / amplitude.max(0.0025)
	]);
	filt = ((amplitude * (filtmax - filtmin)) + filtmin).clip(20, 130).midicps;

	signals = LPF.ar(signals, filt);
	signals = DelayC.ar(signals, 110/344, distance/344);
	signals = PanAz.ar(numSpeakers, signals, (atan2(posY, posX) / pi * angle).clip2(1), amplitude * gain, width);

	Out.ar(OceanodeOutput.kr(\out), signals.flop.collect(Mix(_)));

	// Identical UGens built once per channel or band become one (same output)
	OceanodeShare.mark;
}, description: "Spatial panner with doppler effect, for any number of speakers", category: "Spatial/Panning", variables: ["NumSpeakers"], variableDimensions: [32], variableDefaults: [2]);
)
