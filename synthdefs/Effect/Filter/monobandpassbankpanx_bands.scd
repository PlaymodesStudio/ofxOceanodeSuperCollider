(
// MonoBandPassBank128PanX / 256PanX with as many bands as its Bands variable
// says (1..2048): control-rate arrays, one filter per band, PanX. The fixed
// ones are kept for the presets that use them; with Bands = 256 this is
// MonoBandPassBank256PanX's graph.
~synthCreator.value("MonoBandPassBankPanX", {|n, variables|
	var input, dry, bands, freqs, qs, amps, pans, output, levels, finalOutput, mix;
	var numBands = variables[0];
	var scaling = 1/numBands.sqrt;

	input = In.ar(OceanodeInput.kr(\in), n);
	dry = input;

	input = Mix(input) / n.max(1);

	freqs = OceanodeParameterLag.kr(\pitcharray, 60, numBands, 0, 130, "vf", 1/30, true).midicps;
	qs = OceanodeParameterLag.kr(\qarray, 1, numBands, 0.005, 1, "vf", 1/30, true);
	amps = OceanodeParameterLag.kr(\amparray, 0, numBands, 0, 1, "vf", 1/30, true);
	pans = OceanodeParameterLag.kr(\panarray, 0.5, numBands, 0, 1, "vf", 1/30, true);

	mix = OceanodeParameterLag.kr(\mix, 1, n, 0, 1, "vf", 1/30, true);

	bands = Array.fill(numBands, { |i|
		var bpf1 = BPF.ar(input, freqs[i], qs[i]);
		PanX.ar(n, bpf1 * amps[i], pans[i])
	});

	output = Mix(bands) * scaling;

	levels = OceanodeParameterLag.ar(\levels, 1, n, 0, 1, "vf", 1/30, true).lincurve(0, 1, 0, 1, 4);
	output = output * levels;

	finalOutput = Array.fill(n, { |i|
		XFade2.ar(dry[i], output[i], mix[i].linlin(0, 1, -1, 1))
	});

	Out.ar(OceanodeOutput.kr(\out), finalOutput);
}, description: "Bandpass filter bank with PanX spectral panning and any number of bands", category: "Effect/Filter", variables: ["Bands"], variableDimensions: [2048]);
)
