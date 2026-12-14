(
// MultibandDrive — three bands, each with its own curve and drive, anti-aliased.
// Made for basses: the low band can stay clean (the sub keeps its level and its phase) while the
// mids and highs are driven hard, each as much as it takes.
//  * \lowfreq \highfreq   the two crossovers (Linkwitz-Riley 4, allpass compensated: with every
//                         band Clean the output is the input, and Mix is phase-matched).
//  * \lowtype \midtype \hightype   Clean (the band passes untouched), Tanh (soft), Hard (clip),
//                         Fold (sine folder: more drive = more folds, a moving metallic tone),
//                         Tube (asymmetric: even harmonics).
//  * \lowdrive \middrive \highdrive   dB into the curve.
//  * \lowlevel \midlevel \highlevel   dB after it.
//  * \bias      shifts the curves off-centre: even harmonics on the symmetric ones.
//  * \autogain  gives back half of the drive (in dB), which keeps a driven band about as loud
//               as it came in. Off: the band comes out at the curve's ceiling (0 dBFS).
//  * \tone      lowpass on the sum of the bands (20000 = none); \output dB; \mix against the dry signal.
// Anti-aliasing: first-order antiderivative (ADAA) on every curve, as in SaturatorPro: the
// output is the curve's average between two consecutive samples, (F(u) - F(u1)) / (u - u1).
// MultibandDistortion is the simpler one: a tanh per band, a subtractive split, no anti-aliasing.
~synthCreator.value("MultibandDrive", {|n|
	var input, dry, low, mid, high, rest, wet, bands;
	var lowFreq, highFreq, types, drives, levels, bias, auto, tone, output, mix;
	var logcosh = { |v| v.abs + (1 + (-2 * v.abs).exp).log - 2.log };   // overflow-safe
	var options = "Clean:Tanh:Hard:Fold:Tube";

	lowFreq  = OceanodeParameter.kr(\lowfreq, 120, n, 40, 500, "vf");
	highFreq = OceanodeParameter.kr(\highfreq, 2500, n, 500, 10000, "vf").max(lowFreq * 1.5);
	types = [
		OceanodeParameterDropdown.kr(\lowtype, 0, n, options).asArray,
		OceanodeParameterDropdown.kr(\midtype, 1, n, options).asArray,
		OceanodeParameterDropdown.kr(\hightype, 1, n, options).asArray
	];
	drives = [
		OceanodeParameterLag.ar(\lowdrive, 0, n, 0, 36, "vf", 1/30, true).dbamp.asArray,
		OceanodeParameterLag.ar(\middrive, 18, n, 0, 36, "vf", 1/30, true).dbamp.asArray,
		OceanodeParameterLag.ar(\highdrive, 12, n, 0, 36, "vf", 1/30, true).dbamp.asArray
	];
	levels = [
		OceanodeParameterLag.ar(\lowlevel, 0, n, -24, 12, "vf", 1/30, true).dbamp.asArray,
		OceanodeParameterLag.ar(\midlevel, 0, n, -24, 12, "vf", 1/30, true).dbamp.asArray,
		OceanodeParameterLag.ar(\highlevel, 0, n, -24, 12, "vf", 1/30, true).dbamp.asArray
	];
	bias   = (OceanodeParameterLag.ar(\bias, 0, n, 0, 1, "vf", 1/30, true) * 0.5).asArray;
	auto   = OceanodeParameterDropdown.kr(\autogain, 1, n, "Off:On").asArray;
	tone   = OceanodeParameterLag.kr(\tone, 20000, n, 500, 20000, "vf", 1/30, true);
	output = OceanodeParameterLag.ar(\output, 0, n, -24, 12, "vf", 1/30, true).dbamp;
	mix    = OceanodeParameterLag.ar(\mix, 1, n, 0, 1, "vf", 1/30, true);

	input = In.ar(OceanodeInput.kr(\in), n);

	low  = BAllPass.ar(LPF.ar(LPF.ar(input, lowFreq), lowFreq), highFreq, 2.sqrt);
	rest = HPF.ar(HPF.ar(input, lowFreq), lowFreq);
	mid  = LPF.ar(LPF.ar(rest, highFreq), highFreq);
	high = HPF.ar(HPF.ar(rest, highFreq), highFreq);
	dry  = low + mid + high;

	bands = [low, mid, high].collect { |band, b|
		band = band.asArray;
		n.collect { |c|
			var type = types[b][c], drive = drives[b][c];
			var curve = (type - 1).max(0);
			var u  = ((band[c] * drive) + bias[c]).clip(-64, 64);
			var u1 = Delay1.ar(u) + (Impulse.ar(0) * u);   // previous sample = current at start
			var m  = (u + u1) * 0.5, du = u - u1;
			var prim = Select.ar(curve, [                  // the curves' antiderivatives
				logcosh.(u),
				Select.ar(u.abs > 1, [u.squared * 0.5, u.abs - 0.5]),
				u.cos.neg,
				Select.ar(u < 0, [logcosh.(u), 4 * logcosh.(u * 0.5)])
			]);
			var prim1 = Delay1.ar(prim) + (Impulse.ar(0) * prim);
			var at = { |v| Select.ar(curve, [v.tanh, v.clip2(1), v.sin, Select.ar(v < 0, [v.tanh, 2 * (v * 0.5).tanh])]) };
			var y = Select.ar(du.abs < 0.01, [(prim - prim1) / du, at.(m)]);
			y = LeakDC.ar(y - at.(bias[c]), 0.9995);       // the bias's own offset, then what is left
			y = y * Select.ar(auto[c], [K2A.ar(1), drive.sqrt.reciprocal]);
			Select.ar(type > 0, [band[c], y]) * levels[b][c]
		}
	};

	wet = bands.sum;
	wet = Select.ar(tone > 19990, [LPF.ar(wet, tone.min(SampleRate.ir * 0.45)), wet]) * output;   // fully open = no filter
	Out.ar(OceanodeOutput.kr(\out), LinXFade2.ar(dry, wet, mix * 2 - 1));
	// Identical UGens built once per channel or band become one (same output)
	OceanodeShare.mark;
}, description: "Three band distortion with a curve and drive per band clean low band option and anti aliasing", category: "Effect/Distortion");
)
