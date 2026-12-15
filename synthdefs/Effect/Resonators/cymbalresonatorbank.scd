(
// CymbalResonator builds its 100 resonators whatever Resonum says. This one
// builds as many as its Resonators variable (1..1000). Resonum still mutes
// the ones above it; it starts at 1000, all of them. With Resonators = 100
// this is CymbalResonator's graph; that one is kept for the presets that use
// it.
~synthCreator.value("CymbalResonatorBank", {|n, variables|
	var minFreq, maxFreq, resonNum, time, resoLevel, amp;
	var freqs, res, input, send, mix;
	var maxResonators = variables[0];
	var chanInput, wet, isActive, lo, hi, ratio;

	// Control parameters
	minFreq = OceanodeParameterLag.ar(\minfreq, 300, n, 0, 20000, "vf", 1/30, true);
	maxFreq = OceanodeParameterLag.ar(\maxfreq, 20000, n, 0, 20000, "vf", 1/30, true);
	time = OceanodeParameterLag.ar(\decay, 5, n, 0.001, 20, "vf", 1/30, true);
	resoLevel = OceanodeParameterLag.ar(\resolevel, 1, n, 0, 1, "vf", 1/30, true);
	resonNum = OceanodeParameter.kr(\resonum, 1000, n, 1, 1000, "vi");
	
	// Mix and send parameters
	mix = OceanodeParameter.ar(\mix, 0.5, n, 0, 1, "vf");
	send = OceanodeParameterLag.ar(\send, 1, n, 0, 1, "vf", 1/30, true).lincurve(0, 1, 0, 1, 4);

	// Output level with proper curve scaling
	amp = OceanodeParameterLag.ar(\amp, 0.5, n, 0, 1, "vf", 1/30, true).lincurve(0, 1, 0, 1, 4);

	// Input signal
	input = In.ar(OceanodeInput.kr(\in), n);

	// Generate per-channel signals
	res = n.collect({ |chan|
		chanInput = input[chan] * send[chan];
		
		// Resonator frequencies: a fixed random position per resonator (Rand, chosen at synth start)
		// spread exponentially between min and max. (exprand on UGens made a new random value every
		// sample, so the Ringz frequencies jumped at audio rate and blew up; min 0 also gave log(0).)
		// (The range is the same for every resonator: built once per channel.)
		lo = minFreq[chan].max(20);
		hi = maxFreq[chan].max(lo);
		ratio = hi / lo;
		freqs = { lo * (ratio ** Rand(0, 1)) } ! maxResonators;
		
		// Create resonators
		wet = Mix.fill(maxResonators, { |i|
			isActive = i < resonNum[chan];
			Ringz.ar(
				chanInput,
				freqs[i],
				time[chan]
			) * isActive
		}) / maxResonators * resoLevel[chan] * amp[chan];
		
		// Mix dry and wet signals
		XFade2.ar(input[chan], wet, mix[chan] * 2 - 1);
	});

	// Output
	Out.ar(OceanodeOutput.kr(\out), res);
}, description: "Cymbal resonator effect with any number of resonant filters", category: "Effect/Resonators", variables: ["Resonators"], variableDimensions: [1000]);
)
