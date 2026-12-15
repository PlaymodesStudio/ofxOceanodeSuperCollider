(
// The resonator bank with a frequency, decay and level per resonator and
// channel (arrays of Partials x N Chan), with as many resonators as its
// Partials variable says (1..1024). With Partials = 128 this is
// CustomResonator_128's graph; that one is kept for the presets that use it.
// (.asArray: with one resonator on one channel the control is not an array)
~synthCreator.value("CustomResonatorFreqs", {|n, variables|
	var partials = variables[0];
	var freqs, decays, amps, input, send, mix, levels;
	var sig;

	// Define parameters
	freqs = OceanodeParameterLag.kr(\freqarray, 220, partials*n, 20, 20000, "vf", 1/30, true);
	decays = OceanodeParameterLag.kr(\decayarray, 0.5, partials*n, 0.01, 10, "vf", 1/30, true);
	amps = OceanodeParameterLag.kr(\amparray, 0.0, partials*n, 0, 1, "vf", 1/30, true);

	// Levels for each output channel
	levels = OceanodeParameterLag.ar(\levels, 1, n, 0, 1, "vf", 1/30, true).lincurve(0, 1, 0, 1, 4);

	// Mix and send parameters
	mix = OceanodeParameter.ar(\mix, 0.5, n, 0, 1, "vf");
	send = OceanodeParameterLag.ar(\send, 1, n, 0, 1, "vf", 1/30, true).lincurve(0, 1, 0, 1, 4);

	// Input signal
	input = In.ar(OceanodeInput.kr(\in), n);

	// Reshape parameter arrays for multichannel processing
	freqs = freqs.asArray.reshape(n, partials);
	decays = decays.asArray.reshape(n, partials);
	amps = amps.asArray.reshape(n, partials);

	// Process each channel individually
	sig = n.collect({ |chan|
		var chanInput = input[chan] * send[chan];
		var processed = Mix.ar(
			Array.fill(partials, { |i|
				Ringz.ar(
					chanInput,
					freqs[chan][i],
					decays[chan][i],
					amps[chan][i]
				)
			})
		) * levels[chan];

		// Apply wet/dry mix
		XFade2.ar(input[chan], processed, mix[chan] * 2 - 1);
	});

	// Output the final signal
	Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "Resonator effect with any number of resonators tuned one by one per channel", category: "Effect/Resonators", variables: ["Partials"], variableDimensions: [1024]);
)
