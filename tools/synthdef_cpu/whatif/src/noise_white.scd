(
~synthCreator.value("NoiseWhiteOnly", {|n|
	var d, waves, finalSig;

	// Density parameter controls noise behavior (normalized 0-1)
	d = OceanodeParameterLag.ar(\density, 0.5, n, 0, 1, "vf", 1/30, true);



	// Select noise type
	finalSig = WhiteNoise.ar(1 ! n, 0);

	// Apply level control with proper dB scaling
	finalSig = finalSig * OceanodeParameterLag.ar(\levels, 0, n, 0, 1, "vf", 1/30, true);

	// Output to the specified bus
	// A continuous sound: in Voice Mode the node gives each note a gate and
	// an envelope of its own
	OceanodeVoice.mark(envelope: true);
	Out.ar(OceanodeOutput.kr(\out), finalSig);

}, description: "Noise generator with different noise types", category: "Source/Noise");
)