(
// MultiBandCompressor with as many bands as its Bands variable says (1..32,
// 5 unless set): the same soft-knee compressor and Linkwitz-Riley split. The
// bands lie between lowfreq and highfreq, evenly in pitch.
//   attack, release, thresh, ratio, gain   one value per band, lowest first
// knee, mastergain and mix are per channel. A band's value is the same on
// every channel (MultiBandCompressor has named controls per channel instead,
// and its four crossovers are set one by one).
~synthCreator.value("MultibandCompressorBank", {|n, variables|
	var numBands = variables[0];
	var sigIn, compressor, lr, ap, rest, bands, comp, dryAP, crossovers;
	var lowFreq, highFreq, attacks, releases, thresholds, ratios, gains, masterGain, mix, knee;

	sigIn = In.ar(OceanodeInput.kr(\in), n);
	lowFreq  = OceanodeParameter.kr(\lowfreq, 150, n, 20, 500, "f");
	highFreq = OceanodeParameter.kr(\highfreq, 5000, n, 500, 10000, "f").max(lowFreq * 1.1).min(20000);
	attacks    = OceanodeParameter.kr(\attack, 0.01, numBands, 0.001, 0.2, "vf").asArray;
	releases   = OceanodeParameter.kr(\release, 0.1, numBands, 0.01, 0.5, "vf").asArray;
	thresholds = OceanodeParameter.kr(\thresh, -12, numBands, -60, 0, "vf").asArray;
	ratios     = OceanodeParameter.kr(\ratio, 4, numBands, 1, 20, "vf").asArray;
	gains      = OceanodeParameter.kr(\gain, 1, numBands, 0, 2, "vf").asArray;
	knee       = OceanodeParameter.kr(\knee, 6, n, 0, 24, "f").max(0.01);
	masterGain = OceanodeParameter.kr(\mastergain, 1, n, 0, 2, "f");
	mix        = OceanodeParameter.kr(\mix, 1, n, 0, 1, "f");

	compressor = { |snd, attack, release, threshold, ratio|
		var over, xk, gr;
		over = snd.abs.max(-120.dbamp).ampdb - threshold;
		xk   = (over + (knee * 0.5)).clip(0, knee);
		gr   = (1 - ratio.max(1).reciprocal) * ((xk.squared / (2 * knee)) + (over - (knee * 0.5)).max(0));
		gr   = Lag.ar(LagUD.ar(gr, 0, release * 6.9078), attack * 6.9078);
		snd * gr.neg.dbamp;
	};
	lr = { |x, f| [LPF.ar(LPF.ar(x, f), f), HPF.ar(HPF.ar(x, f), f)] };   // Linkwitz-Riley 4
	ap = { |x, f| BAllPass.ar(x, f, 2.sqrt) };                            // = LR4 low + high

	crossovers = (numBands - 1).collect { |k|
		if(numBands <= 2) { lowFreq } {
			if(k == 0) { lowFreq } {
				if(k == (numBands - 2)) { highFreq } { lowFreq * ((highFreq / lowFreq) ** (k / (numBands - 2))) }
			}
		}
	};

	rest = sigIn;
	bands = (numBands - 1).collect { |k|
		var lo;
		#lo, rest = lr.(rest, crossovers[k]);
		(numBands - 2 - k).max(0).do { |i| lo = ap.(lo, crossovers[k + 1 + i]) };   // (a range would count down)
		lo
	};
	bands = bands.add(rest);

	comp = bands.collect { |band, b|
		compressor.(band, attacks[b], releases[b], thresholds[b], ratios[b]) * gains[b]
	};
	dryAP = bands.sum;
	sigIn = LinXFade2.ar(dryAP, comp.sum, (mix * 2) - 1) * masterGain.lincurve(0, 1, 0, 1, 4);
	Out.ar(OceanodeOutput.kr(\out), sigIn);
}, description: "Multiband compressor with any number of bands and independent controls per band", category: "Effect/Dynamics", variables: ["Bands"], variableDimensions: [32], variableDefaults: [5]);
)
