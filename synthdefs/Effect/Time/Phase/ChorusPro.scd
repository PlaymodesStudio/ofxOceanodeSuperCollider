(
// ChorusPro — a warm analog-style chorus, with a Hyper mode (a Serum "Hyper"-style unison).
// Channel c is processed on its own; the channels' LFOs are offset (\spread), so a mono source
// on two channels (left / right) comes out wide.
//
//   in -> highpass (\lowcut: the bass stays dry and centred) -> 1..6 modulated delays -> tone + drive -> mix
//
//  \mode     Classic: the chorus below. Hyper: unison-style detune after geikha's "hyper" SynthDef
//            (scsynth.org, 2026-12-21): six sine LFOs at slightly different rates, their depth divided
//            by their rate so the detune stays the same whatever \rate is, the lines staggered by
//            1.2 ms, and the lows (below \lowcut, Linkwitz-Riley split) added back into the wet, so a
//            full wet keeps its sub. Unlike the post, voices are not panned across the channels:
//            each channel runs its own lines (rate table rotated per channel), as in Classic.
//  \voices   delay lines: Classic 1..4 (above 4 counts as 4), Hyper 1..6. LFOs evenly spread over the cycle.
//  \rate     LFO Hz; \shape 0 triangle (the Juno's) .. 1 sine; \drift adds a slow random wander
//            to each line (0..1 of \depth), so the movement never repeats exactly. (Classic)
//            Hyper: the lines run at \rate x 0.89 .. 1.11; \shape and \drift are not used.
//  \delay    centre delay ms (Classic); \depth sweep ms either side (kept above 0.5 ms).
//            Hyper: \depth is the sweep at 1 Hz (2.5 ms = about 27 cents), divided by each line's
//            rate (at least 0.25 Hz) and capped at 14 ms; the centre is sweep + 1.5 ms + 1.2 ms per line.
//  \spread   0..1: LFO offset between channels, in parts of the gap between voices (1: with two
//            channels, the right line sits halfway between the left ones: the widest).
//  \lowcut   Hz: the wet path starts above it. \tone Hz: the wet low-passed (bucket-brigade dark).
//  \drive    0..1: a soft saturation on the wet. \mix 0 dry .. 1 wet (equal power), \send input gain.
~synthCreator.value("ChorusPro", {|n|
	var send, mix, mode, voices, rate, shape, drift, delay, depth, spread, lowcut, tone, drive;
	var source, m, hyperRates;

	send   = OceanodeParameterLag.ar(\send, 1, n, 0, 1, "vf", 1/30, true).asArray;
	mix    = OceanodeParameterLag.ar(\mix, 0.5, n, 0, 1, "vf", 1/30, true).asArray;
	mode   = OceanodeParameterDropdown.kr(\mode, 0, 1, "Classic:Hyper");
	voices = OceanodeParameterLag.kr(\voices, 2, n, 1, 6, "vf", 1/30, true).asArray;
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
	// 0 Classic .. 1 Hyper, glided so a switch slides the lines instead of clicking; exactly 0 in Classic
	m = Lag.kr(mode.asArray[0].clip(0, 1), 0.1);
	hyperRates = [0.89, 1.03, 0.95, 1.11, 0.92, 1.07];

	Out.ar(OceanodeOutput.kr(\out), n.collect { |c|
		var dry = source[c];
		var x = HPF.ar(HPF.ar(dry * send[c], lowcut[c]), lowcut[c]);
		var vc = voices[c].min(4);   // Classic: up to four lines
		var vh = voices[c].clip(1, 6);
		var ph0 = Phasor.ar(0, rate[c] * SampleDur.ir, 0, 1, 0) + (c / n.max(2) * spread[c] / vc.max(1));   // within one voice spacing: more would land on another voice
		var weights = 6.collect { |k| var wc = (vc - k).clip(0, 1); wc + (m * ((vh - k).clip(0, 1) - wc)) };
		var norm = weights.sum.max(1).reciprocal.sqrt;
		var wet = 6.collect { |k|
			var ph = (ph0 + (k / vc.max(1))).wrap(0, 1);
			var tri = 1 - (4 * ((ph + 0.25).wrap(0, 1) - 0.5).abs);   // -1..1, starts rising at 0
			var sn = (ph * 2pi).sin;
			var lfo = (tri * (1 - shape[c])) + (sn * shape[c]);
			var wander = if(k < 4) { LFDNoise3.ar(rate[c] * (0.7 + (k * 0.23))) * drift[c] } { 0 };
			var d = (delay[c] + (depth[c] * ((lfo * (1 - (drift[c] * 0.5))) + wander))).max(0.5) * 0.001;
			// Hyper line: rate from the table (rotated by channel), sweep = depth / rate, phases k / voices
			var hr = hyperRates.wrapAt(k + (c * 3)) * rate[c].max(0.01);
			var hamp = ((depth[c] * 0.001) / hr.max(0.25)).min(0.014);
			var hph = ((k + 1) / vh) + (2.sqrt / 100) + (c / n.max(2) * spread[c] / vh);
			var dh = SinOsc.ar(hr, hph * 2pi, hamp, hamp + 0.0015 + (k * 0.0012));
			d = d + (m * (dh - d));
			DelayC.ar(x, 0.05, d) * weights[k]
		}.sum * norm;
		var g = 1 + (drive[c] * 6);
		wet = LPF.ar(LPF.ar(wet, tone[c]), tone[c]);
		wet = (wet * g).tanh / g.tanh.max(1e-3) * (1 - (drive[c] * 0.3));
		// Hyper: the band below \lowcut joins the wet (LR4: low + high sum flat), the voices unboosted
		wet = (wet * (1.25 - (m * 0.25))) + (m * LPF.ar(LPF.ar(dry * send[c], lowcut[c]), lowcut[c]));
		(dry * (mix[c] * 0.5pi).cos) + (wet * (mix[c] * 0.5pi).sin)
	});
}, description: "Analog style chorus with up to four lines or Hyper unison mode with up to six detuned lines triangle or sine LFO drift stereo spread low cut tone and drive", category: "Effect/Time/Phase");
)
