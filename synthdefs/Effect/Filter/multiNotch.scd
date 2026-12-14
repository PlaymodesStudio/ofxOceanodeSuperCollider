(
// MultiNotch — up to eight notches moving through the sound, each with its own LFO.
// Several narrow notches sweeping at different speeds through a harmonically rich sound
// (detuned saws) is the moving part of a reese bass; before a distortion the notches come
// out as harmonics that shift around.
//  * \cutp      centre of the bank (MIDI note; a value or an audio cable).
//  * \notches   how many (1..8). Fractions fade the next notch in.
//  * \spread    semitones between neighbouring notches, placed around \cutp.
//  * \width     of each notch in octaves; \depth 1 = full cancellation at its centre.
//  * \rate \amount  each notch's sine LFO: Hz and sweep (± semitones). Rate 0 = they stand still.
//  * \ratespread    0 = all at \rate; 1 = from \rate (first) down to a third of it (last),
//                   so the pattern never repeats soon.
//  * \phasespread   start phase of each LFO: 0 = together, 1 = spread over the cycle.
//  * \reset     when it rises from 0 (a value or an audio cable, e.g. the note's gate at any
//               level) the LFOs restart, so every note gets the same movement.
//  * \mix       against the dry signal.
// The notches are in series, each a ZdfSVF (our OceanodePrimitives UGen): its centre moves at
// audio rate and it stays bounded however fast it is swept, which direct-form biquads
// (BRF, BBandStop) do not: those gave peaks up to 28 times the input in the same test
// (tools/reesebass/multinotch_test.py).
~synthCreator.value("MultiNotch", {|n|
	var maxNotches = 8;
	var input, sig, cutp, notches, spread, width, depth, rate, amount, rateSpread, phaseSpread, reset, mix;

	cutp        = OceanodeParameter.ar(\cutp, 84, n, 20, 135, "vf").asArray;
	notches     = OceanodeParameterLag.kr(\notches, 4, n, 1, maxNotches, "vf", 1/30, true).asArray;
	spread      = OceanodeParameterLag.kr(\spread, 7, n, 0, 36, "vf", 1/30, true).asArray;
	width       = OceanodeParameterLag.kr(\width, 0.3, n, 0.02, 2, "vf", 1/30, true).asArray;
	depth       = OceanodeParameterLag.kr(\depth, 1, n, 0, 1, "vf", 1/30, true).asArray;
	rate        = OceanodeParameter.kr(\rate, 0.2, n, 0, 20, "vf").asArray;
	amount      = OceanodeParameterLag.kr(\amount, 12, n, 0, 48, "vf", 1/30, true).asArray;
	rateSpread  = OceanodeParameter.kr(\ratespread, 0.5, n, 0, 1, "vf").asArray;
	phaseSpread = OceanodeParameter.kr(\phasespread, 1, n, 0, 1, "vf").asArray;
	reset       = OceanodeParameter.ar(\reset, 0, n, 0, 1, "vf").asArray;
	mix         = OceanodeParameterLag.ar(\mix, 1, n, 0, 1, "vf", 1/30, true);

	input = In.ar(OceanodeInput.kr(\in), n).asArray;

	sig = n.collect { |c|
		var x = input[c];
		var rst = reset[c] > 0.001;
		var q = (2 * sinh(0.34657359 * width[c])).reciprocal;                  // octaves -> Q
		maxNotches.do { |k|
			var on = (notches[c] - k).clip(0, 1);
			var place = k - ((notches[c].ceil - 1) * 0.5);                      // around the centre
			var r = rate[c] * (1 - (rateSpread[c] * (k / (maxNotches - 1)) * 0.667));
			var ph = Phasor.ar(rst, r * SampleDur.ir, 0, 1, 0) + (phaseSpread[c] * k * 0.618);
			var note = cutp[c] + (place * spread[c]) + ((ph * 2pi).sin * amount[c]);
			x = x + ((ZdfSVF.ar(x, note.midicps, q, 3) - x) * (depth[c] * on));
		};
		x
	};

	Out.ar(OceanodeOutput.kr(\out), LinXFade2.ar(input, sig, mix * 2 - 1));
	// Identical UGens built once per channel or band become one (same output)
	OceanodeShare.mark;
}, description: "Up to eight notches around a centre note each swept by its own LFO with a reset trigger", category: "Effect/Filter");
)
