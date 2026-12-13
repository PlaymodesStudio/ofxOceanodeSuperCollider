(
~synthCreator.value("MiTides", {|n|
	var hz, shape, slope, smooth, shift, trig, ramp, outMode, rate, minVal, maxVal, outs, sig;

	// One Tides: its four related outputs go round the channels (channel 5 = output 1 again).
	// What the four are depends on Output: Gates, Amplitudes, Phases or Frequencies.
	// In AD and AR, Hz sets the attack / release time instead of a frequency.
	hz = OceanodeParameterLag.ar(\hz, 1, 1, 0.01, 2000, "f", 1/30, true)[0];
	shape = OceanodeParameterLag.ar(\shape, 0.5, 1, 0, 1, "f", 1/30, true)[0];
	slope = OceanodeParameterLag.ar(\slope, 0.5, 1, 0, 1, "f", 1/30, true)[0];
	// Below 0.5 a low-pass, above it a wavefolder
	smooth = OceanodeParameterLag.ar(\smooth, 0.5, 1, 0, 1, "f", 1/30, true)[0];
	// How the four outputs differ (in amplitude, time or frequency)
	shift = OceanodeParameterLag.ar(\shift, 0.2, 1, 0, 1, "f", 1/30, true)[0];
	// A rise restarts the cycle (Looping) or fires the envelope (AD); AR follows it as a gate
	trig = OceanodeParameter.ar(\trig, 0, 1, 0, 1, "f")[0];
	ramp = OceanodeParameterDropdown.ar(\ramp, 1, 1, "AD:Looping:AR")[0];
	outMode = OceanodeParameterDropdown.ar(\output, 3, 1, "Gates:Amplitudes:Phases:Frequencies")[0];
	rate = OceanodeParameterDropdown.ar(\rate, 0, 1, "Control:Audio")[0];
	// Where Tides' 0 and full scale land (full scale: 1 for unipolar shapes, -1..1 for bipolar)
	minVal = OceanodeParameterLag.ar(\min, 0, n, -1, 1, "vf", 1/30, true);
	maxVal = OceanodeParameterLag.ar(\max, 1, n, -1, 1, "vf", 1/30, true);

	outs = MiTides.ar(hz, shape, slope, smooth, shift, trig, 0, outMode, ramp, 9, rate);
	// Tides' outputs run 0..0.8 (unipolar) or -0.5..0.5 (bipolar); some combinations
	// (Gates + Looping) can put out garbage on an output, so they are clipped.
	sig = n.collect { |c| Sanitize.ar(outs[c % 4] * 1.25).clip(-1, 1) };
	sig = minVal + ((maxVal - minVal) * sig);

	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments Tides: tidal modulator, four related LFOs or envelopes round the channels", category: "Modulation/Mutable");
)
