(
// MultibandDrive with as many bands as its Bands variable says (1..32, 3
// unless set): the same anti-aliased curves and Linkwitz-Riley split. The
// bands lie between lowfreq and highfreq, evenly in pitch; with 3 they are
// MultibandDrive's low, mid and high.
//   type    per band: 0 Clean, 1 Tanh, 2 Hard, 3 Fold, 4 Tube
//   drive, bandlevel   dB, one value per band, lowest band first
// The other controls are per channel, as in MultibandDrive. A band's value is
// the same on every channel.
~synthCreator.value("MultibandDriveBank", {|n, variables|
	var numBands = variables[0];
	var input, dry, rest, wet, bands, crossovers;
	var lowFreq, highFreq, types, drives, levels, bias, auto, tone, output, mix;
	var logcosh = { |v| v.abs + (1 + (-2 * v.abs).exp).log - 2.log };   // overflow-safe
	var lr = { |x, f| [LPF.ar(LPF.ar(x, f), f), HPF.ar(HPF.ar(x, f), f)] };   // Linkwitz-Riley 4
	var ap = { |x, f| BAllPass.ar(x, f, 2.sqrt) };                            // = LR4 low + high

	lowFreq  = OceanodeParameter.kr(\lowfreq, 120, n, 40, 500, "vf");
	highFreq = OceanodeParameter.kr(\highfreq, 2500, n, 500, 10000, "vf").max(lowFreq * 1.5);
	types  = OceanodeParameter.kr(\type, 1, numBands, 0, 4, "vi").asArray;
	drives = OceanodeParameterLag.ar(\drive, 12, numBands, 0, 36, "vf", 1/30, true).dbamp.asArray;
	levels = OceanodeParameterLag.ar(\bandlevel, 0, numBands, -24, 12, "vf", 1/30, true).dbamp.asArray;
	bias   = (OceanodeParameterLag.ar(\bias, 0, n, 0, 1, "vf", 1/30, true) * 0.5).asArray;
	auto   = OceanodeParameterDropdown.kr(\autogain, 1, n, "Off:On").asArray;
	tone   = OceanodeParameterLag.kr(\tone, 20000, n, 500, 20000, "vf", 1/30, true);
	output = OceanodeParameterLag.ar(\output, 0, n, -24, 12, "vf", 1/30, true).dbamp;
	mix    = OceanodeParameterLag.ar(\mix, 1, n, 0, 1, "vf", 1/30, true);

	input = In.ar(OceanodeInput.kr(\in), n);

	crossovers = (numBands - 1).collect { |k|
		if(numBands <= 2) { lowFreq } {
			if(k == 0) { lowFreq } {
				if(k == (numBands - 2)) { highFreq } { lowFreq * ((highFreq / lowFreq) ** (k / (numBands - 2))) }
			}
		}
	};

	// Each crossover splits what is left; a band then passes an all-pass at
	// every crossover above its own, so the bands add up flat
	rest = input;
	bands = (numBands - 1).collect { |k|
		var lo;
		#lo, rest = lr.(rest, crossovers[k]);
		(numBands - 2 - k).max(0).do { |i| lo = ap.(lo, crossovers[k + 1 + i]) };   // (a range would count down)
		lo
	};
	bands = bands.add(rest);
	dry = bands.sum;

	bands = bands.collect { |band, b|
		band = band.asArray;
		n.collect { |c|
			var type = types[b], drive = drives[b];
			var curve = (type - 1).max(0);
			var u  = ((band[c] * drive) + bias[c]).clip(-64, 64);
			var u1 = Delay1.ar(u) + (Impulse.ar(0) * u);   // previous sample = current at start
			var m  = (u + u1) * 0.5, du = u - u1;
			var prim = Select.ar(K2A.ar(curve), [          // the curves' antiderivatives
				logcosh.(u),
				Select.ar(u.abs > 1, [u.squared * 0.5, u.abs - 0.5]),
				u.cos.neg,
				Select.ar(u < 0, [logcosh.(u), 4 * logcosh.(u * 0.5)])
			]);
			var prim1 = Delay1.ar(prim) + (Impulse.ar(0) * prim);
			var at = { |v| Select.ar(K2A.ar(curve), [v.tanh, v.clip2(1), v.sin, Select.ar(v < 0, [v.tanh, 2 * (v * 0.5).tanh])]) };
			var y = Select.ar(du.abs < 0.01, [(prim - prim1) / du, at.(m)]);
			y = LeakDC.ar(y - at.(bias[c]), 0.9995);       // the bias's own offset, then what is left
			y = y * Select.ar(K2A.ar(auto[c]), [K2A.ar(1), drive.sqrt.reciprocal]);
			Select.ar(K2A.ar(type > 0), [band[c], y]) * levels[b]
		}
	};
	wet = bands.sum;
	wet = Select.ar(tone > 19990, [LPF.ar(wet, tone.min(SampleRate.ir * 0.45)), wet]) * output;   // fully open = no filter
	Out.ar(OceanodeOutput.kr(\out), LinXFade2.ar(dry, wet, mix * 2 - 1));
	OceanodeShare.mark;
}, description: "Multiband distortion with any number of bands a curve and drive per band and anti aliasing", category: "Effect/Distortion", variables: ["Bands"], variableDimensions: [32], variableDefaults: [3]);
)
