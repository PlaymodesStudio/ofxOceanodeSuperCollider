(
// Limiter — SC Limiter (lookahead brickwall). Fixes: mix defaults to 1, DC removal is applied
// before the split and the dry path is delayed by the limiter's latency, so Mix doesn't comb.
~synthCreator.value("Limiter", {|n|
	var source, sig, dry, level, send, dur = 0.01;

	level = OceanodeParameter.ar(\level, 1, n, 0.01, 1, "vf");
	send  = OceanodeParameterLag.ar(\send, 1, n, 0, 1, "vf", 1/30, true);

	// What is taken for DC: under ~4 Hz, or under ~38 Hz as the Limiter of
	// 2022-24, which turned the lows and so made it work harder on loud basses
	source = LeakDC.ar(In.ar(OceanodeInput.kr(\in), n) * send,
		Select.kr(OceanodeParameterDropdown.kr(\dcfilter, 0, n, "4 Hz:38 Hz"), [0.9995, 0.995]));
	sig = Limiter.ar(source, level, dur) * level.reciprocal;
	dry = DelayN.ar(source, 2 * dur, 2 * dur);

	sig = LinXFade2.ar(dry, sig, OceanodeParameter.ar(\mix, 1, n, 0, 1, "vf") * 2 - 1);
	Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "Hard limiter with DC offset removal", category: "Effect/Dynamics");
)
