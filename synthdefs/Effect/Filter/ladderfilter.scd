(
~synthCreator.value("LadderFilter", {|n|
	var input, sig, freq, res, overdrive, filters, dry, mix, type, makeup;

	// Parameters
	freq = OceanodeParameterLag.ar(\cutp, 130, n, 20, 135, "vf", 1/30, true).midicps;
	res = OceanodeParameter.ar(\res, 0.5, n, 0, 1, "vf");
	overdrive = OceanodeParameterLag.ar(\drive, 0, n, 0, 1, "vf", 1/30, true);
	// VALadder's modes, in its own order (indices unchanged from before).
	type = OceanodeParameterDropdown.kr(\type, 0, n, "LowPass 24:LowPass 12:BandPass 24:BandPass 12:HighPass 24:HighPass 12");
	mix = OceanodeParameter.ar(\mix, 1, n, 0, 1, "vf");

	// Input stage
	input = In.ar(OceanodeInput.kr(\in), n);
	dry = input;

	// VALadder's own gain is far above unity (about x6.8 at res 0), and it
	// saturates inside, so the input is scaled down first, per mode:
	// - low- and high-passes: the passband at unity at every res (a low-pass's
	//   falls with res; a resonant peak stays the effect it is);
	// - band-passes: the peak (about 3x the cutoff, +17 dB) at unity at res 0,
	//   and the loudness (pink noise) held as res rises; it grows x6 by res 1
	//   uncompensated (capped near self-oscillation).
	// Drive's extra gain (up to x1.45) is taken back after the filter.
	makeup = Select.ar(type, [
		0.1475 + (0.551 * res),
		0.147 + (0.55 * res),
		IEnvGen.ar(Env([1, 0.935, 0.877, 0.813, 0.746, 0.680, 0.610, 0.529, 0.439, 0.329, 0.2] * 0.143, 1 ! 10), res * 10),
		IEnvGen.ar(Env([1, 0.971, 0.935, 0.885, 0.833, 0.775, 0.704, 0.621, 0.521, 0.394, 0.25] * 0.143, 1 ! 10), res * 10),
		DC.ar(0.169),
		DC.ar(0.157)
	]);
	filters = 6.collect { |mode| { VALadder.ar(input * makeup, freq, res, overdrive, type: mode) } };
	// Every branch runs and one is selected; a single-type build holds that one alone (OceanodeTypeBuild: 11.40 % of a core at 13 channels, about 2 % with one mode)
	sig = OceanodeTypeBuild.ar(type, filters) / (1 + (0.45 * overdrive));

	// Mix dry and wet signals (linear: no bump halfway)
	sig = LinXFade2.ar(dry, sig, mix * 2 - 1);

	// Output
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Ladder filter with overdrive: low-, band- and high-pass, 12 or 24 dB", category: "Effect/Filter");
)
