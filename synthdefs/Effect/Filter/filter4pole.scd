~synthCreator.value("Filter4Pole", {|n|
	var input, lpf, hpf, filtered, freq, res, type, dry, mix, sig, fmin;

	// Parameters
	freq = OceanodeParameterLag.ar(\cutp, 128, n, 20, 135, "vf", 0.05, true).midicps;
	res = OceanodeParameter.ar(\q, 1, n, 0.1, 4, "vf");
	type = OceanodeParameterDropdown.ar(\type, 0, n, "LowPass:HighPass");
	mix = OceanodeParameter.ar(\mix, 1, n, 0, 1, "vf");
	fmin = OceanodeParameterLag.ar(\fm_in, 0, n, -1, 1, "vf", 1/30, true);

	// Input stage
	input = In.ar(OceanodeInput.kr(\in), n);
	dry = input;

	// Apply 4-pole filters
	lpf = { BLowPass4.ar(input, freq + fmin, res) };
	hpf = { BHiPass4.ar(input, freq + fmin, res) };

	// Smooth crossfade between filter types with lag
	// Both filters run and are crossfaded; a single-type build holds one alone (OceanodeTypeBuild: 1.30 % of a core at 13 channels, 0.67 to 0.77 % with one filter)
	filtered = OceanodeTypeBuild.pick([lpf, hpf], { |all|
		type = Lag.ar(type, 0.008); // Add smoothing to the type parameter
		XFade2.ar(all[0], all[1], type * 2 - 1)
	});

	// Mix dry and wet signals
	sig = XFade2.ar(dry, filtered, mix * 2 - 1);

	// Output
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "4-pole filter with lowpass and highpass modes", category: "Effect/Filter");