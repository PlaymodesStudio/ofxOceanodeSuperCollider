(
// MSMax — the maximizer of the Reaktor ensemble MSMAX (Twisted Tools), measured from the ensemble
// (tools/sandglassdust/msmax_*.py): a gain into a zero-latency peak limiter, mixed with the dry
// signal, then an output limiter.
//  * Max: in x Amount dB into a limiter at 0 dBFS. The limiter has no lookahead and no attack time:
//    the gain is 1/|x| on the very sample that passes 0 dBFS, then it recovers, doubling
//    at most every Release ms (MSMAX's Rel knob 0 .. 1 = 10 .. 1000 ms, 0.5 = 100; Amt 0.25 = 6 dB, 0.5 = 12 dB).
//  * Mix: MSMAX's FX Mix law, dry x (1 - m^2) + max x (1 - (1 - m)^2): both at 0.75 in the middle,
//    so Mix 0.5 with Amount 6 is +7 dB below the ceiling (parallel maximizing).
//  * Limit: the same kind of limiter after the mix, with its own Limitrelease.
//  Against the ensemble (offline, same input): the difference is below -100 dB on sines, noise and a drum loop driven up to 12 dB over.
// Every channel works on its own (MSMAX's L/R or M/S pair without linking).
~synthCreator.value("MSMax", {|n|
	var in, wet, sig, amount, rel, limrel, mix, maxOn, limOn, lim;

	amount = OceanodeParameterLag.ar(\amount, 6, n, 0, 40, "vf", 1/30, true);             // dB
	rel    = OceanodeParameter.kr(\release, 100, n, 10, 1000, "vf").clip(1, 10000);       // ms for the gain to double
	maxOn  = OceanodeParameterDropdown.kr(\max, 1, n, "Off:On");
	mix    = OceanodeParameterLag.ar(\mix, 0.5, n, 0, 1, "vf", 1/30, true).clip(0, 1);
	limOn  = OceanodeParameterDropdown.kr(\limit, 1, n, "Off:On");
	limrel = OceanodeParameter.kr(\limitrelease, 100, n, 10, 1000, "vf").clip(1, 10000);  // ms for the gain to double

	// peak detector: up at once; below the held peak it falls towards |x| by a fixed factor per sample
	// (halving every ms when the input is far below it, slower while the input stays near the peak: no
	// pumping inside a low note's cycle). Gain = 1 / the detector, above 0 dBFS only.
	lim = { |x, ms| x / PeakFollower.ar(x, 0.5 ** (SampleDur.ir * 1000 / ms)).max(1) };

	in  = In.ar(OceanodeInput.kr(\in), n);
	wet = Select.ar(maxOn, [in, lim.(in * amount.dbamp, rel)]);
	sig = (in * (1 - mix.squared)) + (wet * (1 - (1 - mix).squared));
	sig = Select.ar(limOn, [sig, lim.(sig, limrel)]);
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Zero latency parallel maximizer and limiter after the Reaktor ensemble MSMAX", category: "Effect/Dynamics");
)
