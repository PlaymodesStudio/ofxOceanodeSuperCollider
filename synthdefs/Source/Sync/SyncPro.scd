(
// SyncPro — a hard-sync lead / bass in one synth. One channel = one mono voice.
//
//   unison of synced oscillators (MorphOsc, band-limited, exact resets) --+-> drive -> lowpass -> VCA
//   body: the master's own saw, softened, with its own decay ----------------+
//
// Modelled on a classic analog-modelled sync patch: the sound is the sweep. At each note the
// slave starts many harmonics above the master and falls towards it (the bright formant that
// slides down), while a round body at the master's pitch fades under it.
//
//  note      \pitch (MIDI), \gate, \attack \decay \sustain \release, \glide.
//            A gate is a level: it sets how loud the note is, taken when the gate stops rising.
//            While the gate stays up a new pitch glides (legato) and nothing restarts.
//  sweep     the slave's frequency as a ratio of the master's: from \ratiostart at the note to
//            \ratioend after \sweeptime seconds (\sweepcurve 0 = a straight line in Hz, negative
//            falls fast first and slows down, positive late). \sweepmode Loop: the sweep is
//            periodic, it starts again every \sweeptime seconds for as long as the note lasts
//            (each note restarts it from \ratiostart); Once: it falls once and stays at \ratioend.
//            \ratiomod adds semitones to the ratio (cable an LFO or an envelope into it: it moves
//            at audio rate).
//            Ratios below 1 give the master's period with less inside it.
//            Each time the ratio crosses a whole number the sound pulses once (the slave's last,
//            partial tooth shrinks to a sliver at the reset): the sweep's speed in whole ratios
//            per second is the pulse rate, ~20 / s is a buzz of clicks. Keep it slow (the model
//            sweeps ~13 -> 5.5 in a second, ~8 / s), or fast enough to be a single 'zap'.
//  fade      the synced oscillators enter at \syncfloor of their level and rise to full in
//            \syncfade seconds (exponential), while the body fades: the note opens from round to bright.
//  slave     \shape 0 saw, 0.5 triangle, 1 square (through a sine); \pw its width.
//  unison    \unison 1..3 synced oscillators, each with its own master \detune cents apart
//            (one alone is in tune). Channels draw their offsets in a different order, so two
//            channels used as left / right come out wide.
//  soft      0..1: a window on the synced oscillators, closing just before each master reset and
//            opening after it, over this part of the master's cycle. The reset's step (a click
//            every cycle: the buzz of a saw at the note's pitch under the sound) fades out:
//            0 = raw hard sync, 0.2 clean edges, 1 = a smooth bell (vocal, CZ-like formant).
//  lows      \synchp: the synced oscillators are high-passed (4 poles) at this many harmonics of
//            the master. The resets put a strong saw at the master's pitch under the formant;
//            the model keeps its low end to the body alone, round and clean. 0.5 = nearly all lows kept.
//  body      \body level of the master's saw, lowpassed at \bodytone harmonics, decaying in
//            \bodydecay seconds to \bodysustain of its level; \bodyoct one octave down or at pitch.
//  colour    \drive dB into an anti-aliased tanh (half given back), \cutp (MIDI) \res lowpass
//            (ZdfSVF, safe when swept); \cutenv semitones above \cutp at the note, closing with
//            the sweep (the top fades as the formant falls, as in the model). \levels output level.
// No chorus or stereo inside: for the width of the model put a chorus after it
// (Effect/Time/Phase/chorus), or use two channels.
~synthCreator.value("SyncPro", {|n|
	var pitch, gate, attack, decay, sustain, release, glide, levels;
	var ratioStart, ratioEnd, sweepTime, sweepCurve, ratioMod, shape, pw;
	var sweepMode;
	var syncFade, syncFloor, unison, detune, body, bodyTone, bodyDecay, bodySustain, bodyOct, syncHP, soft, drive, cutp, res, cutEnv;
	var offsets = [0, -1, 1];                                  // in units of \detune
	var logcosh = { |v| v.abs + (1 + (-2 * v.abs).exp).log - 2.log };
	var tanhAA = { |x, driveDb|                                // first-order antiderivative anti-aliasing
		var d = driveDb.dbamp;
		var u  = (x * d).clip(-64, 64);
		var u1 = Delay1.ar(u) + (Impulse.ar(0) * u);
		var du = u - u1;
		var prim = logcosh.(u), prim1 = Delay1.ar(prim) + (Impulse.ar(0) * prim);
		Select.ar(du.abs < 0.01, [(prim - prim1) / du, ((u + u1) * 0.5).tanh]) * d.sqrt.reciprocal
	};

	pitch   = OceanodeParameter.ar(\pitch, 36, n, 0, 127, "vf").asArray;                    // no lag: \glide decides
	gate    = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf").asArray;
	attack  = OceanodeParameter.kr(\attack, 0.003, n, 0.001, 2, "vf").asArray;
	decay   = OceanodeParameter.kr(\decay, 0.6, n, 0.01, 5, "vf").asArray;
	sustain = OceanodeParameter.kr(\sustain, 0.3, n, 0, 1, "vf").asArray;
	release = OceanodeParameter.kr(\release, 0.06, n, 0.005, 5, "vf").asArray;
	glide   = OceanodeParameter.kr(\glide, 0, n, 0, 2, "vf").asArray;

	ratioStart = OceanodeParameterLag.kr(\ratiostart, 13, n, 0.5, 48, "vf", 1/30, true).asArray;
	ratioEnd   = OceanodeParameterLag.kr(\ratioend, 5.5, n, 0.5, 48, "vf", 1/30, true).asArray;
	sweepTime  = OceanodeParameter.kr(\sweeptime, 1.0, n, 0.01, 8, "vf").asArray;
	sweepCurve = OceanodeParameter.kr(\sweepcurve, -1.5, n, -8, 8, "vf").asArray;
	sweepMode  = OceanodeParameterDropdown.kr(\sweepmode, 0, n, "Loop:Once").asArray;
	ratioMod   = OceanodeParameterLag.ar(\ratiomod, 0, n, -48, 48, "vf", 1/30, true).asArray;
	shape      = OceanodeParameterLag.ar(\shape, 0, n, 0, 1, "vf", 1/30, true).asArray;
	pw         = OceanodeParameterLag.ar(\pw, 0.5, n, 0.01, 1, "vf", 1/30, true).asArray;

	syncFade    = OceanodeParameter.kr(\syncfade, 0.7, n, 0.001, 5, "vf").asArray;
	syncFloor   = OceanodeParameter.kr(\syncfloor, 0.1, n, 0, 1, "vf").asArray;
	unison      = OceanodeParameterLag.kr(\unison, 2, n, 1, 3, "vf", 1/30, true).asArray;
	detune      = OceanodeParameterLag.kr(\detune, 9, n, 0, 50, "vf", 1/30, true).asArray;
	body        = OceanodeParameterLag.ar(\body, 0.8, n, 0, 1, "vf", 1/30, true).asArray;
	bodyTone    = OceanodeParameterLag.kr(\bodytone, 2.5, n, 1, 16, "vf", 1/30, true).asArray;
	bodyDecay   = OceanodeParameter.kr(\bodydecay, 1.0, n, 0.01, 5, "vf").asArray;
	bodySustain = OceanodeParameter.kr(\bodysustain, 0.12, n, 0, 1, "vf").asArray;
	soft        = OceanodeParameterLag.ar(\soft, 0.4, n, 0, 1, "vf", 1/30, true).asArray;
	syncHP      = OceanodeParameterLag.ar(\synchp, 4, n, 0.5, 16, "vf", 1/30, true).asArray;
	bodyOct     = OceanodeParameterDropdown.kr(\bodyoct, 1, n, "OctaveDown:AtPitch").asArray;
	drive       = OceanodeParameterLag.ar(\drive, 6, n, 0, 36, "vf", 1/30, true).asArray;
	cutp        = OceanodeParameterLag.ar(\cutp, 121, n, 20, 135, "vf", 1/30, true).asArray;
	cutEnv      = OceanodeParameterLag.ar(\cutenv, 12, n, -48, 48, "vf", 1/30, true).asArray;
	res         = OceanodeParameterLag.ar(\res, 0, n, 0, 1, "vf", 1/30, true).asArray;
	levels      = OceanodeParameterLag.ar(\levels, 0.5, n, 0, 1, "vf", 1/30, true).asArray;

	OceanodeVoice.mark(velocity: false);
	Out.ar(OceanodeOutput.kr(\out), n.collect { |c|
		var g = gate[c];
		var up = g > (Delay1.ar(g) * (1 - Impulse.ar(0)));        // rising; a gate already up when the synth starts counts
		var trig = Delay1.ar(up) * (1 - up) * (g > 0.001);       // the sample where the gate stops rising
		var level = Latch.ar(g, trig);
		var open = SetResetFF.ar(trig, g <= 0.001);               // from the reset to the gate's fall
		var env = EnvGen.ar(Env.adsr(attack[c], decay[c], sustain[c], release[c], 1, -4), open) * Lag.ar(level, 0.003);
		// the sweep 1 -> 0: a ramp each note restarts, periodic (Loop) or held at its end (Once),
		// bent as an Env curve would bend it
		var swRaw = Sweep.ar(trig, sweepTime[c].max(0.01).reciprocal);
		var swPh = Select.ar(K2A.ar(sweepMode[c]), [swRaw.wrap(0, 1), swRaw.clip(0, 1)]);
		var swCu = sweepCurve[c];
		var swFlat = swCu.abs < 0.001;
		var swSafe = Select.kr(swFlat, [swCu, 1]);
		var sweep = 1 - Select.ar(K2A.ar(swFlat), [(1 - (swSafe * swPh).exp) / (1 - swSafe.exp), swPh]);
		var syncEnv = EnvGen.ar(Env([1, 1, 0], [0, syncFade[c]], 0), trig);   // 1 -> 0: syncFloor -> full, a straight line in dB
		var bodyEnv = EnvGen.ar(Env([1, 1, bodySustain[c]], [0, bodyDecay[c]], -2), trig);
		var f0 = Lag.ar(pitch[c], glide[c]).midicps;
		var ratio = (ratioEnd[c] + ((ratioStart[c] - ratioEnd[c]) * sweep)).max(0.05) * ratioMod[c].midiratio;
		var sh = shape[c] * 2;
		var skew = (1 - sh).clip(0, 1), round = (sh - 1).clip(0, 1);   // saw -> triangle -> sine -> square
		var nyq = SampleRate.ir * 0.45;
		var order = [[0, 1, 2], [0, 2, 1]][c % 2];                   // channels draw the offsets in another order
		var weights = 3.collect { |k| (unison[c] - k).clip(0, 1) };
		var norm = weights.collect(_.squared).sum.sqrt.max(1).reciprocal;
		var sd = SampleDur.ir;
		var synced, bph, bdt, t1, t2, blep, bodySig, x;

		synced = 3.collect { |k|
			var fm = f0 * (offsets[order[k]] * detune[c] * 0.01 * (unison[c] - 1).clip(0, 1)).midiratio;   // one alone is in tune
			// the window follows the master's phase; MorphOsc's decimators delay it ~18 samples (measured)
			var mph = Phasor.ar(0, fm.min(nyq) * sd, 0, 1, 0);
			var edge = mph.min(1 - mph) / (soft[c] * 0.5).max(1e-4);
			var win = Select.ar(soft[c] < 0.001, [(edge.clip(0, 1) * 0.5pi).sin.squared, DC.ar(1)]);
			MorphOsc.ar((fm * ratio).clip(1, nyq), 0, skew, round, pw[c], 1, fm.min(nyq))
				* DelayL.ar(win, 0.01, 17.75 * sd) * weights[k]
		}.sum * norm;
		synced = LeakDC.ar(synced, 0.9995) * (syncFloor[c].max(0.001) ** syncEnv);
		synced = ZdfSVF.ar(ZdfSVF.ar(synced, (f0 * syncHP[c]).clip(10, nyq), 0.54, 2), (f0 * syncHP[c]).clip(10, nyq), 1.31, 2);   // Butterworth 4-pole

		// the body: the master's saw (polyBLEP), lowpassed to a round tone
		bdt = (f0 * Select.kr(bodyOct[c], [0.5, 1]) * sd).clip(1e-6, 0.45);
		bph = Phasor.ar(0, bdt, 0, 1, 0);
		t1 = bph / bdt; t2 = (bph - 1) / bdt;
		blep = ((bph < bdt) * ((2 * t1) - t1.squared - 1)) + ((bph > (1 - bdt)) * (t2.squared + (2 * t2) + 1));
		bodySig = ZdfSVF.ar(1 - (2 * bph) + blep, (f0 * bodyTone[c]).clip(20, nyq), 0.6, 0);
		bodySig = ZdfSVF.ar(bodySig, (f0 * bodyTone[c]).clip(20, nyq), 0.6, 0) * bodyEnv * body[c];

		x = tanhAA.((synced * 0.7) + bodySig, drive[c]);
		x = ZdfSVF.ar(x, (cutp[c] + (cutEnv[c] * sweep)).clip(20, 135).midicps.min(nyq), 0.6 * (13.0 ** res[c]), 0);
		x * env * levels[c]
	});
}, description: "Hard sync lead with a falling sync sweep unison of band limited synced oscillators a round body drive and lowpass", category: "Source/Sync");
)
