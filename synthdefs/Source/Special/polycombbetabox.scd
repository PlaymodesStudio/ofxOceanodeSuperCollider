(
// PolycombBetaBox — the signal path of the Reaktor ensemble PolyComb 10 ("espills quad cristalls"), voice for voice,
// decoded from the ensemble's structure and checked against renders of the ensemble (tools/sandglassdust). It is its own
// synth and leaves PolyCombBox alone. 24 voices, one played note; per voice:
//
//   saw x LFO1 x key scaling -> PRE-CUT (Reaktor's Multi/LP 4-Pole, LP2) -> pre tremolo -> resonator (dry / wet)
//   -> POST-CUT (same filter, with resonance) -> saturator -> post tremolo x LFO1 -> / 24 -> random place on the outputs
//   then all voices: amp envelope x level -> 8 Hz high-pass.
//
// Resonator, two circuits of the ensemble:
//   Comb2  y = x1 + gain * LP2(delay(y)): no saturator, loop gain just under 1 (0.9945: the comb rings for many seconds), loop low-pass at 0.8 * pitch + 36 + 60 * (127 - color) / 127 semitones,
//          input through a 1-pole low-pass at 3464 Hz, wet = the loop sum (input included).
//   Color  y = x + fb * d, the line fed through a 2-pole low-pass at 127 - color semitones, wet = the delayed signal d.
// Pitches: the hirajoshi-type table sc, degree i = 12 * floor(i / 5) + sc[i mod 5], counted from the played note + base.
//   Saws: Random = a random degree 0 .. oscrand per voice, drawn again on every note; Triangle = 12 - |V - 13|.
//   Octave random: each voice also 0, 1 or 2 octaves up at random (the ensemble's "8rnd").
//   Resonators: degree combstep * (V - 1) + random 0 .. combrand, drawn again on every note.
// LFO1 (per voice, 0..1) multiplies the saw and the output; LFO2 (per voice, 0..1, a random walk through cubic
// curves) moves the cutoffs and the resonator's mix; Mono LFO moves the post cutoff of all voices together.
// Vib A / Vib F / Fine / Bend / Detune are the ensemble's Global Pitch knobs in their own 0..1 ranges.
// Defaults: the ensemble's state "A" of the sandglassdust project.
~synthCreator.value("PolycombBetaBox", {|n|
	var nv = 24, sc = [0, 2, 3, 7, 8];
	var f = { |name, def, lo, hi| OceanodeParameter.kr(name, def, 1, lo, hi, "f").asArray[0] };
	var vnum = (1 .. nv);
	var pitch, gate, transpose, cut, viba, vibf, fine, bend, detune, level, attack, release, bps;
	var combtype, combgain, combfb, combshelf, color, combmix, combmixmod, combkey, mixlaw;
	var oscmap, oscbase, oscrand, combbase, combstep, combrand, octrand, oscdet, combdet, detbeats, osckey, osclevel;
	var precut, premod1, premod2, postres, postmod2, postmono, monobeats;
	var pretrem, pretremrate, posttrem, posttremrate;
	var lfo1wave, lfo1beats, lfo1rnd, lfo1spread, lfo1exp, lfo2beats, lfo2rnd, lfo2exp, lfo2steps, lfo2smooth;
	var oscvib, oscvibrate, combvib, combvibrate;
	var gateK, redraw, detTrig, note, deg, brown, onepole;
	var oscIdx, combIdx, oscPitch, combPitch, oscFreq, combFreq;
	var u1, u2, um, f1, f2, sig, x1, wetA, wetB, wet, mix, pre, post, pos, outs, env;

	pitch = OceanodeParameter.kr(\pitch, 57, 1, 0, 127, "vf").asArray[0];
	gate = OceanodeParameter.kr(\gate, 1, 1, 0, 1, "vf").asArray[0];
	transpose = f.(\transpose, 0, -48, 48);
	cut = f.(\cut, 0.17, 0, 1);                 // POST-CUT "Cut": 20 + 100 * cut semitones
	viba = f.(\viba, 0, 0, 1);                  // Global Pitch: vibrato +- viba semitones, one LFO for everything
	vibf = f.(\vibf, 0, 0, 1);                  //   its rate 0.0625 .. 16 Hz
	fine = f.(\fine, 0.5, 0, 1);                //   +- 1 semitone
	bend = f.(\bend, 0.5, 0, 1);                //   +- 12 semitones
	detune = f.(\detune, 0, 0, 1);              //   added to both detune amounts
	level = f.(\level, 0.99, 0, 4);
	attack = f.(\attack, 0.001, 0.001, 10);
	release = f.(\release, 0.355, 0.001, 20);
	bps = f.(\bpm, 80, 20, 300) / 60;

	combtype = OceanodeParameterDropdown.kr(\combtype, 0, 1, "Comb2:Color").asArray[0];
	combgain = f.(\combgain, 0.9945, 0, 0.9999);     // Comb2: loop gain (the ensemble's Feed 0.8 through its table; its ring-out agrees: about 3 dB per second at 70 Hz)
	combfb = f.(\combfb, 0.99, 0, 1.2);              // Color: feedback
	combshelf = f.(\combshelf, -0.5, -6, 6);         // Comb2: dB of the low shelf in the loop (below 132 Hz): the low teeth ring less
	color = f.(\color, 8, 0, 127);
	combmix = f.(\combmix, 0.68, 0, 1);
	combmixmod = f.(\combmixmod, 0.3, 0, 1);         // share of the mix that follows LFO2
	combkey = f.(\combkey, 0.6, 0, 1);               // wet falls with the resonator's pitch (36 .. 96)
	mixlaw = OceanodeParameterDropdown.kr(\mixlaw, 1, 1, "Linear:Equal power").asArray[0];

	oscmap = OceanodeParameterDropdown.kr(\oscmap, 0, 1, "Random:Triangle").asArray[0];
	oscbase = f.(\oscbase, -51, -72, 48);
	oscrand = f.(\oscrand, 23, 0, 48);
	combbase = f.(\combbase, -51, -72, 48);
	combstep = f.(\combstep, 0, 0, 4);
	combrand = f.(\combrand, 23, 0, 48);
	octrand = f.(\octrand, 2, 0, 4);                 // each voice 0 .. octrand octaves up at random (2: none 1/4, one 1/2, two 1/4), saws and resonators apart
	oscdet = f.(\oscdet, 0.16, 0, 2);
	combdet = f.(\combdet, 0.14, 0, 2);
	detbeats = f.(\detbeats, 4, 0, 64);              // detune drawn again every so many beats (0: only on a note)
	osckey = f.(\osckey, 0.46, 0, 1);                // saw level 1 - osckey * pitch / 127
	osclevel = f.(\osclevel, 0.4, 0, 4);             // saw level into the chain (the saturator after the post filter depends on it)

	precut = f.(\precut, 107.4, 0, 135);
	premod1 = f.(\premod1, 41.5, -100, 100);         // semitones x LFO1
	premod2 = f.(\premod2, 0, -100, 100);            // semitones x LFO2
	postres = f.(\postres, 0.424, 0, 1);
	postmod2 = f.(\postmod2, 54, -100, 100);
	postmono = f.(\postmono, 42.2, -100, 100);       // semitones x Mono LFO
	monobeats = f.(\monobeats, 4, 0.125, 64);

	pretrem = f.(\pretrem, 0.764, 0, 1);
	pretremrate = f.(\pretremrate, 5.75, 0, 20);     // each voice at a random rate up to this
	posttrem = f.(\posttrem, 0.709, 0, 1);
	posttremrate = f.(\posttremrate, 2.75, 0, 20);

	lfo1wave = OceanodeParameterDropdown.kr(\lfo1wave, 0, 1, "Random:Sine").asArray[0];
	lfo1beats = f.(\lfo1beats, 8, 0.125, 64);
	lfo1rnd = f.(\lfo1rnd, 0, 0, 4);                 // Hz, times a random square per voice
	lfo1spread = f.(\lfo1spread, 0, 0, 16);          // cycles of phase across the voices
	lfo1exp = f.(\lfo1exp, 0.83, 0, 8);
	lfo2beats = f.(\lfo2beats, 12, 0.125, 64);
	lfo2rnd = f.(\lfo2rnd, 0, 0, 4);
	lfo2exp = f.(\lfo2exp, 1, 0, 8);
	lfo2steps = f.(\lfo2steps, 0, 0, 64);            // quantized to this many steps (0: off)
	lfo2smooth = f.(\lfo2smooth, 0.005, 0.001, 10);  // seconds

	oscvib = f.(\oscvib, 0.15, 0, 2);                // each voice's own slow pitch sine, semitones
	oscvibrate = f.(\oscvibrate, 1.375, 0, 20);
	combvib = f.(\combvib, 0.126, 0, 2);
	combvibrate = f.(\combvibrate, 1.5625, 0, 20);

	// ── a note: the gate rising or the pitch changing draws the random things again ──
	gateK = gate > 0.5;
	redraw = Trig1.kr(Changed.kr(pitch) + (gateK - Delay1.kr(gateK)).max(0) + Impulse.kr(0), ControlDur.ir);
	detTrig = redraw + (Impulse.kr(bps / detbeats.max(0.125)) * (detbeats > 0));

	onepole = { |x, hz| OnePole.kr(x, exp(-2pi * hz / ControlRate.ir)) };
	// degree -> semitones in the table, octave by octave (also below 0)
	deg = { |i| var o = (i / 5).floor; (12 * o) + Select.kr((i - (5 * o)).clip(0, 4), sc) };
	// the ensemble's "bRWN2": one random value per cycle, joined by a cubic through the last four, -1..1
	brown = { |rate, phase|
		var trig = Impulse.kr(rate, phase);
		var p3 = TRand.kr(-1, 1, trig + Impulse.kr(0));
		var p2 = Latch.kr(Delay1.kr(p3), trig);
		var p1 = Latch.kr(Delay1.kr(p2), trig);
		var p0 = Latch.kr(Delay1.kr(p1), trig);
		var t = Sweep.kr(trig, rate).clip(0, 1);
		(p1 + (0.5 * t * ((p2 - p0) + (t * (((2 * p0) - (5 * p1) + (4 * p2) - p3) + (t * ((3 * (p1 - p2)) + p3 - p0))))))).clip(-1, 1)
	};

	// ── pitch ──
	note = Lag.kr(pitch, 0.015) + transpose + ((fine - 0.5) * 2) + ((bend - 0.5) * 24)
		+ (viba * SinOsc.kr(0.0625 + (15.9375 * vibf)));
	oscIdx = vnum.collect { |v|
		Select.kr(oscmap, [(TRand.kr(0, 1, redraw) * oscrand).round, 12 - (v - 13).abs])
	};
	combIdx = vnum.collect { |v| ((combstep * (v - 1)) + (TRand.kr(0, 1, redraw) * combrand)).round };
	oscPitch = vnum.collect { |v, i|
		note + oscbase + (12 * TRand.kr(octrand.neg, octrand, redraw).round.abs) + Lag.kr(deg.(oscIdx[i]), 0.02) + ((oscdet + detune) * TRand.kr(-1, 1, detTrig))
			+ (oscvib * SinOsc.kr(Rand(0, 1) * oscvibrate, Rand(0, 2pi)))
	};
	combPitch = vnum.collect { |v, i|
		note + combbase + (12 * TRand.kr(octrand.neg, octrand, redraw).round.abs) + Lag.kr(deg.(combIdx[i]), 0.01) + ((combdet + detune) * TRand.kr(-1, 1, detTrig))
			+ (combvib * SinOsc.kr(Rand(0, 1) * combvibrate, Rand(0, 2pi)))
	};
	oscFreq = oscPitch.clip(0, 135).midicps;
	combFreq = combPitch.clip(0, 135).midicps;

	// ── modulators ──
	f1 = vnum.collect { (bps / lfo1beats) + (lfo1rnd * Rand(0, 1).squared) };
	u1 = vnum.collect { |v, i|
		var ph = (v / nv) * lfo1spread;
		var w = Select.kr(lfo1wave, [brown.(f1[i], 0), SinOsc.kr(f1[i], (2pi * ph) - 0.5pi)]);
		onepole.(((w + 1) * 0.5).max(0).pow(lfo1exp), 200)
	};
	f2 = vnum.collect { (bps / lfo2beats) + (lfo2rnd * Rand(0, 1).squared) };
	u2 = vnum.collect { |v, i|
		var u = ((brown.(f2[i], Rand(0, 1)) + 1) * 0.5).max(0).pow(lfo2exp);
		u = Select.kr(lfo2steps > 0.5, [u, (u * lfo2steps).round / lfo2steps.max(1)]);
		onepole.(u, 1 / lfo2smooth)
	};
	um = (brown.(bps / monobeats, 0) + 1) * 0.5;

	// ── the voices ──
	sig = vnum.collect { |v, i|
		// the ensemble's saw: a ramp -1..1 with a two-sample polynomial correction at the jump (no low-frequency wander when the pitch moves)
		var dt = oscFreq[i] * SampleDur.ir;
		var ph = (Phasor.ar(0, dt, 0, 1) + Rand(0, 1)).wrap(0, 1);
		var t1 = ph / dt, t2 = (ph - 1) / dt;
		var saw = (2 * ph) - 1 - ((((2 * t1) - t1.squared - 1) * (ph < dt)) + ((t2.squared + (2 * t2) + 1) * (ph > (1 - dt))));
		var x = saw * osclevel * u1[i] * (1 - (osckey * oscPitch[i].clip(0, 127) / 127));
		var tre = { |depth, rate| (1 - depth) + (depth * (SinOsc.kr(Rand(0, 1) * rate, Rand(0, 2pi)) + 1) * 0.5) };
		var pr = combPitch[i];
		var lpA = ((0.8 * pr) + 36 + (60 * (127 - color) / 127)).clip(0, 136).midicps;
		var xin, y, yb, wA, wB, m, w;
		x = ReaktorSVF4.ar(x, (precut + (premod1 * u1[i]) + (premod2 * u2[i])).clip(0, 135).midicps, 0, 2);
		x = x * tre.(pretrem, pretremrate);
		// Comb2
		xin = OnePole.ar(x, exp(-2pi * 3464 * SampleDur.ir));
		xin = xin - OnePole.ar(xin, exp(-2pi * 8.18 * SampleDur.ir));
		y = ReaktorComb2.ar(xin, combFreq[i], combgain, lpA, 131.7, combshelf);
		wA = y - OnePole.ar(y, exp(-2pi * 8.18 * SampleDur.ir));
		// Color
		yb = ReaktorColorComb.ar(x, combFreq[i], combfb, (127 - color).clip(0, 135).midicps, 0);
		wB = (yb - x) / combfb.max(0.01);
		w = Select.ar(combtype, [wA, wB]);
		m = combmix * ((1 - combmixmod) + (combmixmod * u2[i])) * (1 - (combkey * (pr.clip(36, 96) - 36) / 60));
		x = Select.ar(mixlaw, [(x * (1 - m)) + (w * m), (x * (1 - m).max(0).sqrt) + (w * m.max(0).sqrt)]);
		x = ReaktorSVF4.ar(x, (20 + (100 * cut) + (postmod2 * u2[i]) + (postmono * um)).clip(0, 135).midicps, postres, 2);
		x = x.clip(-4, 4);
		x = x * (1 - (x.abs / 8));                      // the ensemble's Saturator: +-2 out at +-4 in
		x * tre.(posttrem, posttremrate) * u1[i] / nv
	};

	// ── each voice at a random place along the outputs, drawn again on every note ──
	outs = Mix(vnum.collect { |v, i|
		var p = TRand.kr(0, 1, redraw) * (n - 1).max(0);
		n.collect { |c| sig[i] * if(n > 1) { (1 - (p - c).abs).max(0).sqrt } { 1 } }
	});
	env = EnvGen.kr(Env.asr(attack, 1, release, -4), gateK) * level;
	outs = outs * env;
	outs = outs - OnePole.ar(outs, exp(-2pi * 8.18 * SampleDur.ir));
	Out.ar(OceanodeOutput.kr(\out), outs.asArray);
}, description: "The Reaktor PolyComb 10 ensemble's voice chain: 24 saws and resonators on a scale, two comb circuits", category: "Source/Special");
)
