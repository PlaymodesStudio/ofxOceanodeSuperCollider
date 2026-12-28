(
~synthCreator.value("Echo", {|n|
	var filters, fb, del, cut, res, selfilt, sig, mx, dry, feedback, wet, send, weights;

	// Parameters
	fb = OceanodeParameter.ar(\feed, 0.5, n, 0, 1, "vf");
	del = OceanodeTime.ar(\delay, 0.2, n, 0.01, 2, "vf", 1/30, true);   // Sec / Beats
	cut = OceanodeParameterLag.ar(\cutoff, 60, n, 12, 120, "vf", 1/30, true).midicps;
	res = OceanodeParameter.ar(\resonance, 0.2, n, 0, 1, "vf");
	selfilt = OceanodeParameterDropdown.ar(\filtertype, 0, n, "LowPass:HighPass:BandPass:PeakEQ");
	mx = OceanodeParameter.ar(\mix, 0, n, 0, 1, "vf");
	send = OceanodeParameterLag.ar(\send, 1, n, 0, 1, "vf", 1/30, true);

	// Input processing
	dry = In.ar(OceanodeInput.kr(\in), n);
	feedback = LocalIn.ar(n);
	wet = LeakDC.ar(feedback * fb + (dry * send));

	// Filter options
	filters = [
		RLPF.ar(wet, cut, (1-res).max(0.05)),
		RHPF.ar(wet, cut, (1-res).max(0.05)),
		BPF.ar(wet, cut, (1-res).max(0.05)),
		BPeakEQ.ar(wet, cut, 1, res*12)
	];

	// Select filter type
	weights = NamedControl.kr(\filterweights, 0 ! 4).lag(0.03);
	wet = Select.ar(weights.sum > 0, [Select.ar(selfilt, filters),
        Mix(filters.collect { |signal, i| signal * weights[i] })]);

	// Feedback loop
	LocalOut.ar(DelayC.ar(wet, 2, del));

	// Mix dry and wet signals
	sig = XFade2.ar(dry, wet, mx*2-1);

	// Output
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Echo effect with feedback and filtering options", category: "Effect/Time/Delay");
)