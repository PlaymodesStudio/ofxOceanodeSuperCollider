(
// The mono band-pass bank with as many bands as its Bands variable says
// (1..2048): one source instead of one per size (MonoBandPassBank6 ...
// MonoBandPassBank1200_, kept for the presets that use them). A count that
// has no build is compiled when it is asked for. With Bands = 256 this is
// MonoBandPassBank256's graph, but for the pan position, read once per block
// (2026-12-22): PanAz with an audio-rate position works out every channel's
// gain for every sample of every band, and at 13 channels x 256 bands that
// was two thirds of this synth (16.5 % of a core, now 6.5 %). Its values come
// from Oceanode 60 times a second and are lagged; with still pans the output
// is the same sample for sample, with moving ones 71 dB under the signal.
~synthCreator.value("MonoBandPassBank", {|n, variables|
	var input, dry, bands, freqs, qs, amps, pans, output, levels, finalOutput, mix;
	var numBands = variables[0];
	var scaling = 1/numBands.sqrt;  // Compensate for band summation

	// Get input signal and store original for dry/wet mix
	input = In.ar(OceanodeInput.kr(\in), n);
	dry = input;

	// Mix to mono for processing
	input = Mix(input) / n.max(1);

	// Get parameter arrays
	// An audio cable into \pitcharray (over 16 bands) is taken as it is, without Global Pitch: see OceanodeGlobalPitch (2026-12-13).
	freqs = OceanodeParameterLag.ar(\pitcharray, 60, numBands, 0, 130, "vf", 1/30, true).midicps;
	qs = OceanodeParameterLag.ar(\qarray, 1, numBands, 0.005, 1, "vf", 1/30, true);
	amps = OceanodeParameterLag.ar(\amparray, 1, numBands, 0, 1, "vf", 1/30, true);
	// The controls and ports of OceanodeParameterLag.ar (value, _sel, the _ar
	// audio cable), at control rate: a cable is read once per block.
	pans = Select.kr(\panarray_sel.kr(0), [
		\panarray.kr(0 ! numBands, lag: 1/30, fixedLag: true, spec: ControlSpec(-1, 1, default: 0, units: "avf")),
		A2K.kr(\panarray_ar.ar(0 ! numBands)).asArray
	]).asArray;

	// Get dry/wet mix parameter
	mix = OceanodeParameterLag.ar(\mix, 1, n, 0, 1, "vf", 1/30, true);

	// Process through band-pass bank with panning
	bands = Array.fill(numBands, { |i|
		var bpf1 = BPF.ar(input, freqs[i], qs[i]);
		var bpf2 = BPF.ar(bpf1, freqs[i], qs[i]);
		PanAz.ar(n, bpf2 * amps[i], pans[i])
	});

	// Mix all bands
	output = Mix(bands) * scaling;

	// Apply level control with proper dB scaling
	levels = OceanodeParameterLag.ar(\levels, 1, n, 0, 1, "vf", 1/30, true).lincurve(0, 1, 0, 1, 4);
	output = output * levels;

	// Apply dry/wet mix using XFade2
	finalOutput = Array.fill(n, { |i|
		XFade2.ar(dry[i], output[i], mix[i].linlin(0, 1, -1, 1))
	});

	// Output the signal
	Out.ar(OceanodeOutput.kr(\out), finalOutput);
}, description: "Bandpass filter bank with spectral panning and any number of bands", category: "Effect/Filter", variables: ["Bands"], variableDimensions: [2048]);
)
