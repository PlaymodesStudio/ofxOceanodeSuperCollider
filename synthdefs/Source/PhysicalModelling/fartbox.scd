(
// FartBox: a physically informed model of flatulence. One channel is one voice.
//
//   reservoir  the gate's level times \pressure is the push of the abdomen on a
//              store of gas (\gas). The store is refilled when the gate rises
//              and drains through the flow, so the pressure falls while the
//              gate is held; releasing the gate stops the push.
//   valve      the sphincter is a valve that pressure blows open. It stays shut
//              below a threshold set by \tension (a tight one can hold it all
//              in). Just above the threshold it lets separate pops through
//              (sputter); with more pressure it flaps at its own frequency,
//              set by \tension (stiffness) and \size (mass), pulled up a
//              little by the pressure. Each flap lets a pulse of gas through
//              (Bernoulli: the flow grows with the root of the overpressure).
//   gas        \density (1 = air; 0.3 hydrogen and methane, 1.5 carbon dioxide)
//              sets the speed of sound, so every resonance moves with it, and
//              the turbulence.
//   tract      the rectum as a tube closed at one end (\length, cm; odd
//              harmonics of c/4L, ringing longer when wide) and the cavity
//              behind it (\diameter, cm: the wider the deeper the boom).
//   matter     \solids block the way at random (gaps, then bursts), make the
//              flow gritty and drop a plop now and then; \liquid adds bubbles
//              and a gargle.
//   outside    \cheeks muffles it: 0 in the open air, 1 sat on a chair.
//
// The fast loop (valve against flow) is computed forward as a pulse oscillator;
// the slow loop (flow draining the reservoir) is a real feedback, one control
// block late.
~synthCreator.value("FartBox", {|n|
	var gate, levels, size, tension, pressure, gas, diameter, length, density;
	var solids, liquid, turbulence, irregular, cheeks;
	var flowIn, flows, sig;

	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf").asArray;
	levels = OceanodeParameterLag.ar(\levels, 0.5, n, 0, 1, "vf", 1/30, true).asArray;

	size = OceanodeParameter.kr(\size, 1, n, 0.3, 3, "vf").asArray;                 // of the opening: 1 average, small squeaks, large rumbles
	tension = OceanodeParameter.kr(\tension, 0.5, n, 0, 1, "vf").asArray;           // 0 slack .. 1 clenched
	pressure = OceanodeParameter.kr(\pressure, 0.5, n, 0, 1, "vf").asArray;         // the push, times the gate's level
	gas = OceanodeParameter.kr(\gas, 1, n, 0.1, 60, "vf").asArray;                  // how much there is: about seconds at a moderate flow
	diameter = OceanodeParameter.kr(\diameter, 4, n, 1, 10, "vf").asArray;          // of the intestine, cm
	length = OceanodeParameter.kr(\length, 15, n, 4, 80, "vf").asArray;             // of the tube behind the valve, cm
	density = OceanodeParameter.kr(\density, 1, n, 0.2, 3, "vf").asArray;           // of the gas, air = 1
	solids = OceanodeParameter.kr(\solids, 0, n, 0, 1, "vf").asArray;
	liquid = OceanodeParameter.kr(\liquid, 0.1, n, 0, 1, "vf").asArray;
	turbulence = OceanodeParameter.kr(\turbulence, 0.3, n, 0, 1, "vf").asArray;     // hiss of the gas through the gap
	irregular = OceanodeParameter.kr(\irregular, 0.4, n, 0, 1, "vf").asArray;       // how unevenly the valve flaps
	cheeks = OceanodeParameter.kr(\cheeks, 0.2, n, 0, 1, "vf").asArray;

	flowIn = LocalIn.kr(n).asArray;
	flows = Array.newClear(n);

	sig = n.collect({ |c|
		var push = A2K.kr(LagUD.ar(gate[c].clip(0, 1), 0.12, 0.06));
		var onset = T2K.kr(HPZ1.ar(gate[c] > 0.001) > 0);                            // seen at audio rate: a gap of one sample refills
		var sz = size[c].max(0.05);
		var irr = irregular[c];
		var sol = solids[c], liq = liquid[c];
		var cf = density[c].max(0.05) ** -0.5;                                        // speed of sound against air
		var used, fill, wobble, tens, pth, p, obst, pass, burst, x;
		var fmech, fk, jit, f, ph, cyc, rnd, alt, sub, topen, duty, pp, skew, runs, area, vel, u;
		var flowEnv, closing, slap, exc, turb, bub, plop, tube, body, mix, out;

		// reservoir
		used = Integrator.kr(flowIn[c].max(0) * ControlDur.ir * 10 / gas[c].max(0.05), 1 - onset);
		fill = (1 - used).clip(0, 1);
		// the muscles never push evenly: the pressure swells and sags a few times a second
		wobble = LFDNoise3.kr(LFDNoise1.kr(0.5).range(2, 7));
		p = push * pressure[c] * (fill ** 0.6) * (1 + (irr * 0.6 * wobble));

		// valve: threshold, then overpressure x
		tens = (tension[c] + (irr * 0.07 * LFDNoise3.kr(1.3))).clip(0, 1);
		pth = 0.03 + (0.35 * tens);
		obst = LFDNoise1.kr(2 + (9 * sol)).range(0, 1);
		pass = (((1.1 - (0.6 * sol)) - obst) * 10).clip(0, 1).lag(0.012);              // solids in the way
		burst = 1 + (2 * (pass - pass.lag(0.12)).max(0));                             // what built up behind them
		x = (((p - pth) / (0.1 + pth)).max(0) * pass * burst - 0.02).max(0);

		fmech = 120 * (2 ** ((tens - 0.5) * 3.2)) / (sz ** 1.2) * (1 - (0.25 * sol));
		fk = fmech * (1 - (x * -10).exp) * ((1 + x) ** 0.15);
		jit = irr * (1 + (1 / (1 + (3 * x))))
			* irr * ((LFDNoise1.ar((fmech * 0.5).clip(8, 400)) * 0.5) + (LFDNoise3.ar(4) * 0.25));
		f = (fk * (2 ** jit)).clip(0, 3000);
		runs = (fk > 5).lag(0.006);

		ph = Phasor.ar(0, f * SampleDur.ir, 0, 1);
		cyc = ph < Delay1.ar(ph);
		rnd = TRand.ar(1 - ((0.25 + (0.5 / (1 + (3 * x)))) * irr).min(0.9), 1, cyc);                                      // no two flaps alike
		alt = ToggleFF.ar(cyc);
		sub = 1 - (alt * irr * LFDNoise1.kr(0.8).range(0, 0.5));                      // every other flap weaker: the rattle
		// the valve opens for a moment that depends on the flesh, not on how often: one or two
		// milliseconds. At a low rate that is a row of separate pops, at a high one they join.
		topen = 0.0013 * sz.sqrt * (1.5 - tens) * (1 + (0.3 * x.clip(0, 1)));
		duty = (topen * fk).clip(0.01, 0.7);
		pp = (ph / duty).clip(0, 1);
		skew = 1 + tens;                                                              // tighter: opens slowly, shuts hard
		area = ((pp ** skew) * pi).sin.max(0).squared * rnd * sub * runs;
		vel = 0.02 + x.min(5);
		u = area * vel * (sz ** 0.7) * 0.6;
		u = u * (1 - (sol * 0.6 * LFDNoise3.ar(180 + (500 * sol)).range(0, 1)))
			* (1 - (liq * 0.5 * LFDNoise3.ar(37).range(0, 1)));

		flows[c] = A2K.kr(LPF.ar(area * vel, 15)) + (0.03 * runs);
		flowEnv = LPF.ar(u, 40).clip(0, 2);

		// what the flow radiates: its change, plus the slap of the valve shutting
		closing = (pp >= 1) * (Delay1.ar(pp) < 1);
		slap = LPF.ar(Decay2.ar(closing * rnd * vel, 0.0003, 0.006), 1400);
		turb = BPF.ar(WhiteNoise.ar, ((1500 + (2500 * x.min(4).sqrt)) * cf / sz.sqrt).clip(200, 9000), 1)
			* (Lag.ar(u, 0.002) + (0.02 * vel * runs)) * turbulence[c] * density[c].sqrt * 7;
		// what is heard is the change of the flow: each pulse is a pop
		exc = (Slope.ar(u) / 2500) + (HPF.ar(u, 40) * 0.25) + (slap * 0.1) + turb;

		bub = 3.collect({
			var t = Dust.ar(liq.squared * 30 * flowEnv);
			var fr = TExpRand.ar(300, 2200, t) * cf / sz.sqrt;
			SinOsc.ar(fr * (1 + Sweep.ar(t, 14).min(0.8))) * Decay2.ar(t, 0.0005, TRand.ar(0.008, 0.03, t))
				* TRand.ar(0.3, 1, t)
		}).sum * 0.35;
		plop = { var t = Dust.ar(sol * 2.5 * runs);
			SinOsc.ar(TExpRand.ar(70, 160, t) * (1 - Sweep.ar(t, 4).min(0.5))) * Decay2.ar(t, 0.002, 0.07) * sol * 0.8 }.value;

		// tract
		tube = LPF.ar(CombL.ar(exc, 0.03, (length[c] * 0.02 / (343 * cf)).clip(0.0002, 0.03),
			(0.002 + (0.0012 * diameter[c])).neg), 3500);
		body = Resonz.ar(exc, (330 * cf * 4 / diameter[c].max(0.5)).clip(50, 2500), 0.8)
			* (0.3 + (0.15 * diameter[c]));
		mix = (exc * 0.8) + (tube * 0.3) + body + bub + plop;

		// outside
		mix = LPF.ar(mix, cheeks[c].linexp(0, 1, 9000, 500));
		mix = BPeakEQ.ar(mix, 220, 1, cheeks[c] * 8);
		out = (LeakDC.ar(mix) * 0.5).tanh;
		out * levels[c]
	});

	LocalOut.kr(flows);
	OceanodeVoice.mark(velocity: false);
	Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "Physical model of flatulence: a pressure valve, a store of gas, a tube and what is in the way", category: "Source/PhysicalModelling");
)
