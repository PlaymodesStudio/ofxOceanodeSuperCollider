(
~synthCreator.value("Distort", {|n|
	var input, distort, distortions, type, sig, wet, dry, distamp, tp;

	// Parameters
	distamp = OceanodeParameterLag.ar(\pregain, 0.2, n, 0, 1, "vf", 1/30, true).pow(2) * 80;
	tp = OceanodeParameterDropdown.kr(\type, 0, n, "Distort:SoftClip:Clip2:Fold2:Wrap2:Tanh");
	wet = OceanodeParameterLag.ar(\mix, 0, n, 0, 1, "vf", 1/30, true);

	// Input stage
	input = In.ar(OceanodeInput.kr(\in), n);
	input = LeakDC.ar(input);
	dry = input;

	// Different distortion algorithms
	distortions = [
		{ (input * distamp).distort },
		{ (input * distamp).softclip },
		{ (input * distamp).clip2 },
		{ (input * distamp).fold2 },
		{ (input * distamp).wrap2 },
		{ (1 + (2 * (((distamp/80)*2)-1).min(0.999) / (1 - (((distamp/80)*2)-1).min(0.999)))) * input / (1 + ((2 * (((distamp/80)*2)-1).min(0.999) / (1 - (((distamp/80)*2)-1).min(0.999))) * input.abs)) }   // .min(0.999): pregain 1 divided by zero
	];

	// Select distortion type
	// Every branch runs and one is selected; a single-type build holds that one alone (OceanodeTypeBuild: 0.65 % of a core at 13 channels, 0.45 to 0.53 % with one curve)
	distort = OceanodeTypeBuild.ar(tp, distortions);

	// Mix dry and wet: equal power, or the straight cross-fade of 2022-24
	sig = Select.ar(OceanodeParameterDropdown.kr(\mixlaw, 0, n, "Equal power:Linear"), [
		XFade2.ar(dry, distort, wet * 2 - 1), (dry * (1 - wet)) + (distort * wet)
	]);

	// Output
	Out.ar(OceanodeOutput.kr(\out), sig);
	// Identical UGens built once per channel or band become one (same output)
	OceanodeShare.mark;
}, description: "Multi-algorithm distortion effect with various distortion types", category: "Effect/Distortion");
)