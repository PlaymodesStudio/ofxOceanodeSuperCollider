(
~synthCreator.value("MiWarps", {|n|
	var carrier, modulator, carLevel, modLevel, algo, timbre, osc, freq, vgain, easteregg, mix, amp, wet, sig;

	// In: the carrier (unless an internal oscillator replaces it). In2: the modulator.
	carrier = In.ar(OceanodeInput.kr(\in), n);
	modulator = In.ar(OceanodeInput.kr(\in2), n);
	// Level and saturation of each input
	carLevel = OceanodeParameterLag.ar(\carlevel, 0.5, n, 0, 1, "vf", 1/30, true);
	modLevel = OceanodeParameterLag.ar(\modlevel, 0.5, n, 0, 1, "vf", 1/30, true);
	// Algorithm, a blend: 0 crossfade, 1 fold, 2 analog ring mod, 3 digital ring mod,
	// 4 XOR, 5 comparator, 6..8 vocoder
	algo = OceanodeParameterLag.ar(\algo, 0, n, 0, 8, "vf", 1/30, true);
	timbre = OceanodeParameterLag.ar(\timbre, 0, n, 0, 1, "vf", 1/30, true);
	// Internal carrier oscillator. With Algo 6 and above: Saw, Blit, Noise instead.
	osc = OceanodeParameterDropdown.ar(\osc, 0, n, "External:Sine:Triangle:Saw");
	freq = OceanodeParameterLag.ar(\pitch, 48, n, 0, 127, "vf", 1/30, true).midicps;
	vgain = OceanodeParameterLag.ar(\vgain, 1, n, 1, 10, "vf", 1/30, true);
	// Easter egg: frequency shifter
	easteregg = OceanodeParameter.ar(\easteregg, 0, n, 0, 1, "vi");
	mix = OceanodeParameterLag.ar(\mix, 1, n, 0, 1, "vf", 1/30, true);
	amp = OceanodeParameterLag.ar(\amp, 1, n, 0, 1, "vf", 1/30, true);

	// MiWarps puts out garbage (NaNs and spikes) in its first 2 ms; a NaN on a bus
	// would silence everything after it. Its first 3 ms are muted, and Sanitize stays.
	wet = n.collect { |c|
		Sanitize.ar(MiWarps.ar(carrier[c], modulator[c], carLevel[c], modLevel[c], algo[c], timbre[c],
			osc[c], freq[c], vgain[c], easteregg[c])[0])
	} * EnvGen.ar(Env([0, 0, 1], [0.003, 0.002]));
	sig = XFade2.ar(carrier, wet, mix * 2 - 1) * amp;

	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments Warps signal crossbreeder: ring mod, fold, XOR, comparator, vocoder", category: "Effect/Mutable");
)
