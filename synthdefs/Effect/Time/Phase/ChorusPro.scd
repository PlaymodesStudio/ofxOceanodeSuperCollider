(
// ChorusPro — a warm analog-style chorus. Channel c is processed on its own; the channels'
// LFOs are offset (\spread), so a mono source on two channels (left / right) comes out wide.
//
//   in -> highpass (\lowcut: the bass stays dry and centred) -> 1..4 modulated delays -> tone + drive -> mix
//
//  \voices   1..4 delay lines, their LFOs evenly spread over the cycle (1 = the classic single line).
//  \rate     LFO Hz; \shape 0 triangle (the Juno's) .. 1 sine; \drift adds a slow random wander
//            to each line (0..1 of \depth), so the movement never repeats exactly.
//  \delay    centre delay ms; \depth sweep ms either side (kept above 0.5 ms).
//  \spread   0..1: LFO offset between channels, in parts of the gap between voices (1: with two
//            channels, the right line sits halfway between the left ones: the widest).
//  \lowcut   Hz: the wet path starts above it. \tone Hz: the wet low-passed (bucket-brigade dark).
//  \drive    0..1: a soft saturation on the wet. \mix 0 dry .. 1 wet (equal power), \send input gain.
~synthCreator.value("ChorusPro", {|n|
	var send, mix, voices, rate, shape, drift, delay, depth, spread, lowcut, tone, drive;
	var source;

	send   = OceanodeParameterLag.ar(\send, 1, n, 0, 1, "vf", 1/30, true).asArray;
	mix    = OceanodeParameterLag.ar(\mix, 0.5, n, 0, 1, "vf", 1/30, true).asArray;
	voices = OceanodeParameterLag.kr(\voices, 2, n, 1, 4, "vf", 1/30, true).asArray;
	rate   = OceanodeParameterLag.kr(\rate, 0.5, n, 0.01, 10, "vf", 1/30, true).asArray;
	shape  = OceanodeParameterLag.kr(\shape, 0, n, 0, 1, "vf", 1/30, true).asArray;
	drift  = OceanodeParameterLag.kr(\drift, 0.2, n, 0, 1, "vf", 1/30, true).asArray;
	delay  = OceanodeParameterLag.kr(\delay, 7, n, 1, 30, "vf", 1/30, true).asArray;
	depth  = OceanodeParameterLag.kr(\depth, 2.5, n, 0, 10, "vf", 1/30, true).asArray;
	spread = OceanodeParameterLag.kr(\spread, 1, n, 0, 1, "vf", 1/30, true).asArray;
	lowcut = OceanodeParameterLag.kr(\lowcut, 150, n, 20, 1000, "vf", 1/30, true).asArray;
	tone   = OceanodeParameterLag.kr(\tone, 9000, n, 500, 20000, "vf", 1/30, true).asArray;
	drive  = OceanodeParameterLag.kr(\drive, 0.1, n, 0, 1, "vf", 1/30, true).asArray;

	source = In.ar(OceanodeInput.kr(\in), n).asArray;

	Out.ar(OceanodeOutput.kr(\out), n.collect { |c|
		var dry = source[c];
		var x = HPF.ar(HPF.ar(dry * send[c], lowcut[c]), lowcut[c]);
		var ph0 = Phasor.ar(0, rate[c] * SampleDur.ir, 0, 1, 0) + (c / n.max(2) * spread[c] / voices[c].max(1));   // within one voice spacing: more would land on another voice
		var weights = 4.collect { |k| (voices[c] - k).clip(0, 1) };
		var norm = weights.sum.max(1).reciprocal.sqrt;
		var wet = 4.collect { |k|
			var ph = (ph0 + (k / voices[c].max(1))).wrap(0, 1);
			var tri = 1 - (4 * ((ph + 0.25).wrap(0, 1) - 0.5).abs);   // -1..1, starts rising at 0
			var sn = (ph * 2pi).sin;
			var lfo = (tri * (1 - shape[c])) + (sn * shape[c]);
			var wander = LFDNoise3.ar(rate[c] * (0.7 + (k * 0.23))) * drift[c];
			var d = (delay[c] + (depth[c] * ((lfo * (1 - (drift[c] * 0.5))) + wander))).max(0.5) * 0.001;
			DelayC.ar(x, 0.05, d) * weights[k]
		}.sum * norm;
		var g = 1 + (drive[c] * 6);
		wet = LPF.ar(LPF.ar(wet, tone[c]), tone[c]);
		wet = (wet * g).tanh / g.tanh.max(1e-3) * (1 - (drive[c] * 0.3));
		(dry * (mix[c] * 0.5pi).cos) + (wet * (mix[c] * 0.5pi).sin * 1.25)
	});
}, description: "Analog style chorus with up to four lines triangle or sine LFO drift stereo spread low cut tone and drive", category: "Effect/Time/Phase");
)
