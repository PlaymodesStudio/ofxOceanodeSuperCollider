(
~synthCreator.value("Squine", {|n|
	var p, pulsew, finalSig, vib, trem, tremRate, tremAmount, vibRate, vibAmount,
	    finalP, clip, skew, syncfreq, syncEnabled, fmPitch, fmAmp, fm;

	// Main pitch control with lag for smooth transitions
	p = OceanodeParameterLag.ar(\pitch, 36, n, 0, 127, "vf", 1/30, true);

	// Tremolo and vibrato parameters
	tremRate = OceanodeParameterLag.kr(\tremf, 0, n, 0, 8, "vf", 1/30, true);
	tremAmount = OceanodeParameterLag.kr(\trema, 0, n, 0, 1, "vf", 1/30, true);
	vibRate = OceanodeParameterLag.kr(\vibf, 0, n, 0, 8, "vf", 1/30, true);
	vibAmount = OceanodeParameterLag.kr(\viba, 0, n, 0, 1, "vf", 1/30, true);

	// Squine specific parameters
	clip = OceanodeParameterLag.ar(\clip, 0, n, 0, 1, "vf", 1/30, true);
	skew = OceanodeParameterLag.ar(\skew, 0, n, 0, 1, "vf", 1/30, true);
	fmPitch = OceanodeParameterLag.ar(\fmpitch, 48, n, 12, 96, "vf", 1/30, true);
	fmAmp = OceanodeParameterLag.ar(\fmamp, 0, n, 0, 500, "vf", 1/30, true);

	// Hard sync parameters
	syncfreq = OceanodeParameterLag.ar(\syncfreq, 100, n, 10, 5000, "vf", 1/30, true);
	syncEnabled = OceanodeParameterDropdown.kr(\sync, 0, n, "Off:On");

	// Apply vibrato to pitch
	vib = SinOsc.ar(vibRate, 0, vibAmount, 0);
	finalP = p + vib;
	fm = SinOsc.ar(fmPitch.midicps, 0) * fmAmp;

	// Create either standard Squine or hardsynced Squine based on sync selection
	finalSig = Select.ar(syncEnabled, [
		// Regular Squine (no hardsync)
		Squine.ar(finalP.midicps + fm, clip, skew),

		// Hardsynced Squine
		Squine.ar(syncfreq, clip, skew, Impulse.ar(finalP.midicps + fm))
	]);

	// Apply tremolo to amplitude
	trem = 1 - ((SinOsc.ar(tremRate, 0, 1, 1) / 2) * tremAmount);

	// Apply level control with proper dB scaling
	finalSig = finalSig * OceanodeParameterLag.ar(\levels, 0, n, 0, 1, "vf", 1/30, true) * trem;

	// Output the signal
	// A continuous sound: in Voice Mode the node gives each note a gate and
	// an envelope of its own
	OceanodeVoice.mark(envelope: true);
	Out.ar(OceanodeOutput.kr(\out), finalSig);

}, description: "Squine oscillator with optional hardsync", category: "Source/Analog");
)
