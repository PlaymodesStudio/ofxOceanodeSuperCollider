(
~synthCreator.value("MiMu", {|n|
	var input, gain, mix, amp, wet, sig;

	input = In.ar(OceanodeInput.kr(\in), n);
	// Gain into the 8-bit mu-law codec: more gain, more grit
	gain = OceanodeParameterLag.ar(\gain, 1, n, 0, 10, "vf", 1/30, true);
	mix = OceanodeParameterLag.ar(\mix, 1, n, 0, 1, "vf", 1/30, true);
	amp = OceanodeParameterLag.ar(\amp, 1, n, 0, 1, "vf", 1/30, true);

	wet = n.collect { |c| MiMu.ar(input[c], gain[c]) };
	sig = XFade2.ar(input, wet, mix * 2 - 1) * amp;

	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments mu-law codec: lo-fi 8-bit companding grit", category: "Effect/Mutable");
)
