(
~synthCreator.value("PitchDelay", {|n|
	var filters, fb, del, cut, res, selfilt, sig, mx, dry, feedback, wet, send;
	
	// Parameters
	fb = OceanodeParameter.ar(\feed, 0.5, n, 0, 1, "vf");
	del = OceanodeParameterLag.ar(\pitch, 36, n, 24, 96, "vf", 1/30, true).midicps.reciprocal;
	cut = OceanodeParameterLag.ar(\cutoff, 60, n, 20, 120, "vf", 1/30, true).midicps;
	res = OceanodeParameter.ar(\resonance, 0.2, n, 0, 1, "vf");
	selfilt = OceanodeParameterDropdown.kr(\filtertype, 0, n, "LowPass:HighPass:BandPass:PeakEQ");
	mx = OceanodeParameter.ar(\mix, 0, n, 0, 1, "vf");
	send = OceanodeParameterLag.ar(\send, 1, n, 0, 1, "vf", 1/30, true);
	
	// Input processing
	dry = In.ar(OceanodeInput.kr(\in), n);
	feedback = LocalIn.ar(n);
	wet = LeakDC.ar(feedback * fb + (dry * send));
	
	// Filter options
	filters = [
		{ RLPF.ar(wet, cut, (1-res).max(0.05)) },
		{ RHPF.ar(wet, cut, (1-res).max(0.05)) },
		{ BPF.ar(wet, cut, (1-res).max(0.05)) },
		{ BPeakEQ.ar(wet, cut, 1, res*12) }
	];
	
	// Select filter type
	// Every filter runs and one is selected; a single-type build holds that one alone (OceanodeTypeBuild: about 0.9 % of a core at 13 channels, 0.6 % with one filter)
	wet = OceanodeTypeBuild.ar(selfilt, filters);
	
	// Feedback loop with delay time based on pitch
	LocalOut.ar(DelayC.ar(wet, 2, del).softclip);   // softclip bounds the loop: feed 1 + PeakEQ boost ran away to inf/NaN
	
	// Mix dry and wet signals
	sig = XFade2.ar(dry, wet, mx*2-1);
	
	// Output
	Out.ar(OceanodeOutput.kr(\out), sig);
	// Identical UGens built once per channel or band become one (same output)
	OceanodeShare.mark;
}, description: "Delay effect with delay time based on musical pitch", category: "Effect/Time/Delay", variables: [], variableDimensions: []);
)