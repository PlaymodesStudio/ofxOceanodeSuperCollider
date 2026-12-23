(
~synthCreator.value("KickBestia", {|n|
	var body, bodyfreq, bodyamp, gate, pitch, curvp, curva, pdec, adec, tune, harm, amp;
	var note, model, fine, sweep, hold, release, drive, click, eq, egate, ens;
	
	// Parameters with appropriate ranges
	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf");
	note = OceanodeParameterLag.ar(\pitch, 36, n, 24, 60, "vf", 1/30, true);
	pitch = note.midicps;
	curvp = OceanodeParameter.kr(\pitchcurve, -4, n, -20, 0, "vf");
	curva = OceanodeParameter.kr(\ampcurve, -4, n, -20, 0, "vf");
	pdec = OceanodeParameter.ar(\pitchdecay, 4, n, 0.1, 8, "vf");
	adec = OceanodeParameter.ar(\ampdecay, 4, n, 0.1, 8, "vf");
	tune = OceanodeParameter.kr(\hitune, 300, n, 100, 5000, "vf");
	harm = OceanodeParameter.ar(\harmonics, 40, n, 1, 100, "vf");
	amp = OceanodeParameter.ar(\amp, 1, n, 0, 1, "vf").lincurve(0, 1, 0, 1, 4);

	// Model. Classic: the kick below, as it always was. Ensemble: the Reaktor
	// ensemble this synth was drawn from (kick_bestia_espills.ens, macro
	// "Kick 2"), module by module, measured against Reaktor (2026-12-23). It
	// reads Gate (its level is the velocity), Pitch, Hitune (the ensemble's
	// "tune": Hz added to the pitch, falling away), Harmonics ("harm", 4..40)
	// and Amp, and the controls after this one; the two curves and the two
	// decays are Classic's alone. The new controls start at the ensemble's
	// saved sound (with Harmonics 4, Fine 0.2 and Amp 0.808 it is the kick of
	// sandglassdust).
	model = OceanodeParameterDropdown.kr(\model, 0, n, "Classic:Ensemble");
	fine = OceanodeParameter.kr(\fine, 0, n, -12, 12, "vf");               // semitones on Pitch
	sweep = OceanodeParameter.kr(\sweep, 27.54, n, 1, 500, "vf");          // "p decay": ms for the added Hz to fall to 1/e
	hold = OceanodeParameter.kr(\hold, 149.7, n, 0, 2000, "vf");           // "decay": ms at full level
	release = OceanodeParameter.kr(\release, 595.3, n, 1, 4000, "vf");     // then ms to fall to 1/e
	drive = OceanodeParameter.kr(\drive, 0.7, n, 0, 1, "vf");              // level into the clipper (the ensemble: 0.3..0.7)
	click = OceanodeParameter.kr(\click, 0.4646, n, 0, 1, "vf");           // "pulse"
	eq = OceanodeParameter.kr(\eq, 0, n, 0, 127, "vf");                    // "eq": one-pole low-pass at pitch 127 - eq
	
	// Frequency and amplitude envelopes - using multichannel expansion
	// The two envelopes get control-rate copies of the decay times. Given the
	// audio-rate ones they read them again after their own output had been
	// written over them: the first hit after the synth was made was silent
	// and every later one a short blip, whatever the decays said. Every build
	// did that until 2026-12-10 (the user chose to put it right in the fixed
	// slots too, so old presets now play the kick their settings describe).
	pdec = A2K.kr(pdec); adec = A2K.kr(adec);
	bodyfreq = EnvGen.ar(Env([0, tune, pitch], [0, pdec], curve: curvp), gate);
	bodyamp = EnvGen.ar(Env([0, 1, 0], [0, adec], curve: curva), gate);
	
	// Sound generation with multichannel expansion
	body = LFTri.ar(bodyfreq) * harm * bodyamp;
	body = body.tanh * amp;
	
	// The ensemble, one voice per channel. A new note restarts everything, as
	// the ensemble's single voice does; its end is the envelope's, whenever
	// the gate falls.
	// It reads the gate through UGens of its own. Classic's amplitude
	// envelope is the last reader of the gate above, so scsynth writes that
	// envelope into the gate's buffer and the envelope then hears itself as
	// its gate: one more reader would undo that and change every Classic
	// preset (the buffer trap of Oceanode/oceanodeShare.sc).
	egate = Select.ar(\gate_sel.kr(0), [K2A.ar(\gate.kr(0 ! n)), \gate_ar.ar(0 ! n)]);
	ens = n.collect({|i|
		var sd = SampleDur.ir;
		var g = egate.asArray.wrapAt(i);
		var on = g > 0, rise = HPZ1.ar(on) > 0;
		var level = OceanodeLevelGate.ar(g)[1];                      // where the gate rose to: the velocity
		var started = PulseCount.ar(rise).min(1);
		var t = Sweep.ar(rise, 1);                                   // seconds into the note
		// The note's pitch is Pitch where it is going, not the 1/30 s glide
		// Classic hears: the control reaches the synth as a ramp per block
		// towards a value 26 % nearer its target, so the ramp's first step
		// tells the target (a guess for the note's first block, exact from
		// the next one). An audio cable is read as it is when the gate rises.
		var p = note.asArray.wrapAt(i), p1 = Delay1.ar(p);
		var blk = Impulse.ar(ControlRate.ir), blocks = PulseCount.ar(blk, rise);
		var gain = 1 / (1 - (0.001.log / (ControlRate.ir / 30)).exp);
		var guess = Latch.ar(p1 + ((p - p1) * BlockSize.ir * gain), rise);
		var pb1 = DelayN.ar(p, ControlDur.ir, ControlDur.ir);
		var exact = Latch.ar(pb1 + ((p - pb1) * gain), blk * (blocks <= 1));
		var target = Select.ar(K2A.ar(\pitch_sel.kr(0)), [Select.ar((blocks >= 1) * started, [guess, exact]), Latch.ar(p, rise)]);
		var f0 = (target + fine.asArray.wrapAt(i)).midicps;
		var tn = tune.asArray.wrapAt(i), taup = sweep.asArray.wrapAt(i) * 0.001;
		// the oscillators' phase: pitch + tune Hz falling away. Reaktor's
		// oscillators are 1.3 samples into their cycle on the note's first
		// sample (measured).
		var lead = 1.315;
		var inc = (f0 + (tn * ((t + ((lead + 0.5) * sd)).neg / taup).exp)) * sd;
		var phase = Phasor.ar(rise, inc) + ((f0 + tn) * sd * (lead - 1));
		// body: triangle of amplitude harm through the parabolic saturator
		// (Core cell "Parabol Sat", L = 2.1), plus a trace of low noise
		var x = ((phase * 4).fold(-1, 1) * harm.asArray.wrapAt(i)).clip2(4.2);
		var noise = WhiteNoise.ar(0.837);                           // the ensemble's Noise module is 1.55 dB under full scale (measured)
		var sat = (x * (1 - (x.abs * (0.25 / 2.1)))) + (0.025 * OnePole.ar(noise, 1 - (2pi * 40.midicps * sd)));
		var envb = started * ((t - (hold.asArray.wrapAt(i) * 0.001)).max(0).neg / (release.asArray.wrapAt(i) * 0.001)).exp;
		var bd = sat * envb * drive.asArray.wrapAt(i);
		// one-pole high-pass at the note (Reaktor's one-poles move by
		// 2 pi f / sample rate of the way each sample, 0.99 at most: measured)
		var hp = bd - OnePole.ar(bd, 1 - (2pi * f0 * sd).min(0.99));
		// the click: a pulse on the same phase, high for the fifth of the
		// cycle that ends at its middle, with no DC (-0.4 / 1.6), averaged
		// over each sample; held for a tenth of the first cycle, then 1 ms
		var pb = phase - (0.146 * inc), pa = pb - (1.07 * inc);
		var area = {|p| var fr = p.wrap(0, 1); ((p - fr) * 0.2) + (fr - 0.3).clip(0, 0.2) };
		var pulse = (2 * (area.(pb) - area.(pa)) / (pb - pa).max(1e-9)) - 0.4;
		var envp = started * ((t + (0.587 * sd) - (0.1 / (f0 + tn))).max(0).neg / 0.001).exp;
		// a burst of noise, added after the clipper
		var burst = OnePole.ar(noise * LFNoise0.ar(140.midicps) * started * (t.neg / (10 ** (24 / 20) * 0.001)).exp, 1 - (2pi * 88.midicps * sd));
		var sig = (hp + (pulse * envp * 12 * click.asArray.wrapAt(i))).clip2(1) + burst;
		// "eq" (at 0 it does next to nothing), the +3 dB low shelf at pitch
		// 48, and the ensemble's Filter macro wide open, resonance 0
		// (measured: two one-poles that move 0.8 of the way each sample)
		sig = OnePole.ar(sig, 1 - (2pi * (127 - eq.asArray.wrapAt(i)).midicps * sd).min(0.99));
		sig = sig + ((10 ** (3 / 20) - 1) * OnePole.ar(sig, (-2pi * 48.midicps / (10 ** (3 / 40)) * sd).exp));
		sig = OnePole.ar(OnePole.ar(sig, (-2pi * 11220 * sd).exp), (-2pi * 11220 * sd).exp);
		// 1.0758: the ensemble's Destroy macro at 0 (measured; its mixer says +1 dB)
		sig * 1.0758 * level * amp.asArray.wrapAt(i)
	});
	body = n.collect({|i| Select.ar(model.asArray.wrapAt(i), [body.asArray.wrapAt(i), ens[i]]) });

	// Output directly - no need for wrapExtend as multichannel expansion handles this
	OceanodeVoice.mark;
	Out.ar(OceanodeOutput.kr(\out), body);
}, description: "Kick drum with triangle oscillator and harmonic control", category: "Source/Percussion");
)