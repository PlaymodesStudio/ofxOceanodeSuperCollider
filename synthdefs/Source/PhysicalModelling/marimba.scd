(
~synthCreator.value("Marimba", {|n|
	var mode, freq, levels, att, dec, rel, decCoef, position, ampSlope;
	var trig, excite, snd, input, mallet, trigSignal, velocity;

	// Mode selector as a dropdown parameter
	mode = OceanodeParameterDropdown.kr(\mode, 0, n, "Trigger:Drone:Input");

	// Common parameters with lag for smooth transitions
	freq = OceanodeParameterLag.ar(\pitch, 78, n, 0, 130, "vf", 1/30, true).midicps;
	levels = OceanodeParameterLag.ar(\levels, 1, n, 0, 1, "vf", 1/30, true);

	// Material and excitation parameters
	att = OceanodeParameter.ar(\att, 0.001, n, 0.001, 1, "vf");
	dec = OceanodeParameter.ar(\dec, 0.01, n, 0, 1, "vf");
	rel = OceanodeParameter.ar(\rel, 0.395, n, 0, 1, "vf");
	decCoef = OceanodeParameter.ar(\deccoef, 0.84, n, 0, 1, "vf");
	position = OceanodeParameter.ar(\position, 0.414, n, 0, 1, "vf");
	ampSlope = OceanodeParameter.ar(\ampslope, 3, n, 0, 6, "vf");

	// Mode-specific parameters
	trig = OceanodeParameter.ar(\trigger, 0, n, 0, 1, "vf").asArray;
	excite = OceanodeParameter.ar(\excite, 0.2, n, 0, 1, "vf");

	// Input signal for the input-driven mode
	input = In.ar(OceanodeInput.kr(\in), n);

	// The trigger is a level: how hard the mallet hits. A trigger of 1 plays
	// as it always did. The hit is the first 5 ms the trigger is up.
	velocity = Array.newClear(n);
	trigSignal = n.collect({ |chan|
		var current, prev;
		# current, prev = OceanodeLevelGate.ar(K2A.ar(trig[chan]));
		velocity[chan] = prev;
		prev = DelayN.ar(current, 0.01, 0.005);
		current * (prev <= 0.5);
	});

	// Generate signal for each channel
	snd = n.collect({ |chan|
		var freqs, amps, decs;

		// Calculate frequency ratios for marimba sound (30 partials)
		freqs = Array.fill(30, { |i|
			var ratio = if(i <= 1) {
				Select.kr(i, [1.50561873, 2.49975267])
			} {
				i + 1.5
			} / 1.50561873;
			ratio * freq[chan];
		});

		// Calculate amplitudes based on strike position and frequency scaling
		amps = Array.fill(30, { |i|
			var thisFreq = freqs[i];
			Select.kr(
				thisFreq <= 20000,
				[
					0,
					sin(((i + 1) * pi) * position[chan]) *
					(ampSlope[chan] * (thisFreq/freq[chan]).log2).dbamp
				]
			);
		});

		// Calculate decay times with material coefficient
		decs = Array.fill(30, { |i|
			exp(-1 * i * decCoef[chan]) * rel[chan]
		});

		// Different excitation mechanisms based on mode
		mallet = Select.ar(mode[chan], [
			// Mode 0: Triggered mallet hit (now with proper edge detection)
			Decay2.ar(trigSignal[chan] * velocity[chan], att[chan], dec[chan], 0.1),

			// Mode 1: Continuous excitation (drone)
			WhiteNoise.ar() * 0.02 * excite[chan],

			// Mode 2: Input-driven
			input[chan] * 0.1
		]);

		// Use DynKlank for dynamic resonator bank
		DynKlank.ar(
			specificationsArrayRef: Ref.new([
				freqs,    // frequencies
				amps,     // amplitudes
				decs      // decay times
			]),
			input: mallet
		) * levels[chan]
	});

	// Output with limiter for safety
	OceanodeVoice.mark(velocity: false);   // it takes the trigger's level itself
	Out.ar(OceanodeOutput.kr(\out), Limiter.ar(snd, 0.95, 0.01));

}, description: "Modal synthesis marimba with triggering drone and input modes", category: "Source/PhysicalModelling");
)