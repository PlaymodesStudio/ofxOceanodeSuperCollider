(
~synthCreator.value("MiVerb", {|n|
	var input, time, mix, damp, hp, freeze, diff, amp, sig;

	input = In.ar(OceanodeInput.kr(\in), n);
	time = OceanodeParameterLag.ar(\time, 0.7, n, 0, 1.05, "vf", 1/30, true);
	mix = OceanodeParameterLag.ar(\mix, 0.5, n, 0, 1, "vf", 1/30, true);
	damp = OceanodeParameterLag.ar(\damp, 0.5, n, 0, 1, "vf", 1/30, true);
	hp = OceanodeParameterLag.ar(\hp, 0.05, n, 0, 1, "vf", 1/30, true);
	diff = OceanodeParameterLag.ar(\diff, 0.625, n, 0, 1, "vf", 1/30, true);
	freeze = OceanodeParameter.ar(\freeze, 0, n, 0, 1, "vi");
	amp = OceanodeParameterLag.ar(\amp, 1, n, 0, 1, "vf", 1/30, true);

	sig = n.collect { |c|
		// (a stereo input: with a mono one the right side carries no dry signal)
		var o = MiVerb.ar([input[c], input[c]], time[c], mix[c], damp[c], hp[c], freeze[c], diff[c]);
		// stereo out: odd channels take the left side, even ones the right
		o[c % 2]
	};
	sig = sig * amp;

	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments reverb (from Clouds / Rings / Elements), with freeze", category: "Effect/Mutable");
)
