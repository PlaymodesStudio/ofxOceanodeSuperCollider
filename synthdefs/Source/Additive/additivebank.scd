(
// The additive bank with as many partials as its Partials variable says
// (1..2048): one source instead of one per size (Additive32_ ... Additive1200_,
// kept for the presets that use them). A count that has no build is compiled
// when it is asked for. With Partials = 512 this is Additive512_'s graph.
// (Not called "Additive": its build for 32 channels and 2 partials would be
// Additive32_2, the name of Additive32_'s stereo build.)
~synthCreator.value("AdditiveBank", {|n, variables|
	var partials = variables[0];
	var pitch, amps, pans, levels, sigArray, mixedSig, usedpartials, width;

	// Define parameters
	pitch = OceanodeParameter.kr(\pitcharray, 36, partials, 0, 127, "vf").midicps;
	amps = OceanodeParameterLag.kr(\amparray, 0.0, partials, 0, 1, "vf", 1/30, true);
	pans = OceanodeParameterLag.kr(\panarray, 0.0, partials, 0, 1, "vf", 1/30, true);

	// Width parameter for spatial spread
	width = OceanodeParameter.kr(\width, 2, 1, 0.5, 8, "f", 1/30, true);

	// Levels for each output channel
	levels = OceanodeParameterLag.ar(\levels, 1, n, 0, 1, "vf", 1/30, true);

	// Create an array of oscillators with special handling for stereo
	sigArray = Array.fill(partials, { |i|
		var baseFreq = pitch[i];
		var amp = amps[i];
		var sig = SinOsc.ar(baseFreq, Rand(-25, 25), amp);

		if(n == 1) {
			// For mono, no panning needed
			[sig]
		} {
			if(n == 2) {
				// For stereo, use Pan2 which has the behavior we want
				// 0->left, 1->right, 0.5->center
				Pan2.ar(sig, pans[i] * 2 - 1)
			} {
				// For more than 2 channels, use PanAz with orientation 0
				PanAz.ar(n, sig, pans[i] * 2 - 1, 1, width, 0)
			}
		}
	});

	// Mix down to the number of output channels
	mixedSig = Array.fill(n, { |chan|
		Mix.new(sigArray.collect { |sig| sig[chan] });
	});

	// Apply levels after mixing
	mixedSig = mixedSig * levels;

	// Output the final signal with normalized amplitude
	Out.ar(OceanodeOutput.kr(\out), mixedSig / partials);

}, description: "Additive synthesis with any number of sinusoidal oscillators",
   category: "Source/Additive", variables: ["Partials"], variableDimensions: [2048]);
)
