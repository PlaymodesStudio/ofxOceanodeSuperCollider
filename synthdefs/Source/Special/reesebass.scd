(
// ReeseBass — a modern dubstep / neurofunk reese in one synth. One channel = one mono voice.
//
//   saws -> highpass at \xover -> 4 moving notches -> drive -> filter -> drive 2 -> filter 2 -> OTT -+-> soft clip -> VCA
//   sub sine (clean, never processed) ---------------------------------------------------------------+
//
// The oscillators are simple; the sound is the chain: notches sweeping through detuned saws,
// distorted (the notches turn into moving harmonics), filtered, distorted again, and squeezed
// by an upward/downward multiband compressor that brings every detail to the front.
//
//  note      \pitch (MIDI), \gate, \attack \release, \glide.
//            A gate is a level: it sets how loud the note is, taken when the gate stops rising.
//            While the gate stays up a new pitch glides (legato) and nothing restarts.
//  saws      \unison 1..6 saws (1 = one saw in tune, 2 = the classic pair, each \detune cents
//            off; more fill in between), band-limited. \fm: a sine at \fmratio times the pitch bends them (nasal).
//            \retrig Reset: at each note the saws, the sub, the FM sine and the notch LFOs restart
//            from the same phases, so every note has the same beating and movement (neuro).
//            The filters and the compressor keep their memory of what came before, so the first
//            tenths of a second match to about -25 dB and the rest exactly. Free: they run on
//            (each note catches the beating somewhere else: the old jungle reese).
//            \phasespread: 0 = the saws start together (a hard edge), 1 = spread over the cycle.
//  sub       \sub level of a sine at the pitch (\suboct: or an octave below). The saws are
//            highpassed at \xover (Hz), so the low end is this sine alone, mono and steady.
//  notches   four, around \notchcutp, \notchspread semitones apart, \notchwidth octaves wide,
//            each swept ± \notchamt semitones by its own LFO (\notchrate Hz, the others slower).
//            \notchdepth 0 = none.
//  drive     \drive dB into \curve (Tanh, Hard, Fold, Tube), anti-aliased; half the drive is given back.
//  filter    \cutp (MIDI) \res \filter (LP 24 dB, BP, HP, Notch). Cable an LFO or an envelope into
//            \cutp for wobbles and growls: it moves at audio rate.
//  drive 2 / filter 2   the second round: \drive2 \curve2, \cutp2 \res2 \filter2 (12 dB).
//  ott       0..1: depth of the three-band upward/downward compressor (as the OTT synth).
//  \levels   output level. Each stage is level-matched, the end is a soft clip at 0 dBFS.
// No reverb, chorus or stereo inside: one channel is one mono voice.
// Filters and notches are ZdfSVF (OceanodePrimitives): safe when swept fast.
~synthCreator.value("ReeseBass", {|n|
	var pitch, gate, attack, release, glide, levels;
	var unison, detune, retrig, phaseSpread, fm, fmRatio, sub, subOct, xover;
	var notchCutp, notchSpread, notchRate, notchAmt, notchDepth, notchWidth;
	var drive, curve, cutp, res, filter, drive2, curve2, cutp2, res2, filter2, ott;
	var curves = "Tanh:Hard:Fold:Tube", filters = "LowPass:BandPass:HighPass:Notch";
	var sawOffset = [-1, 1, 0, -0.55, 0.55, 0.27];              // in units of \detune
	var sawPhase = [0, 0.618, 0.236, 0.854, 0.472, 0.09];       // start phases (golden-ratio steps)
	var ottSpec = [   // as Effect/Dynamics/ott.scd: down thresh, slope, up thresh, slope, attack, release, gain
		[-33.8, 0.985, -40.8, 0.76, 0.0478, 0.282, 10.3],
		[-30.2, 0.985, -41.8, 0.76, 0.0224, 0.282, 5.7],
		[-35.5, 1.0,   -40.8, 0.76, 0.0135, 0.132, 10.3]
	];
	var logcosh = { |v| v.abs + (1 + (-2 * v.abs).exp).log - 2.log };
	// a curve with first-order antiderivative anti-aliasing (as MultibandDrive)
	var shaper = { |x, driveDb, which|
		var d = driveDb.dbamp;
		var u  = (x * d).clip(-64, 64);
		var u1 = Delay1.ar(u) + (Impulse.ar(0) * u);
		var m  = (u + u1) * 0.5, du = u - u1;
		var prim = Select.ar(which, [
			logcosh.(u),
			Select.ar(u.abs > 1, [u.squared * 0.5, u.abs - 0.5]),
			u.cos.neg,
			Select.ar(u < 0, [logcosh.(u), 4 * logcosh.(u * 0.5)])
		]);
		var prim1 = Delay1.ar(prim) + (Impulse.ar(0) * prim);
		var mid = Select.ar(which, [m.tanh, m.clip2(1), m.sin, Select.ar(m < 0, [m.tanh, 2 * (m * 0.5).tanh])]);
		LeakDC.ar(Select.ar(du.abs < 0.01, [(prim - prim1) / du, mid]), 0.9995) * d.sqrt.reciprocal
	};

	pitch   = OceanodeParameter.ar(\pitch, 33, n, 0, 127, "vf").asArray;                    // no lag: \glide decides
	gate    = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf").asArray;
	attack  = OceanodeParameter.kr(\attack, 0.005, n, 0.001, 2, "vf").asArray;
	release = OceanodeParameter.kr(\release, 0.08, n, 0.005, 5, "vf").asArray;
	glide   = OceanodeParameter.kr(\glide, 0, n, 0, 2, "vf").asArray;

	unison      = OceanodeParameterLag.kr(\unison, 3, n, 1, 6, "vf", 1/30, true).asArray;
	detune      = OceanodeParameterLag.kr(\detune, 22, n, 0, 100, "vf", 1/30, true).asArray;
	retrig      = OceanodeParameterDropdown.kr(\retrig, 1, n, "Free:Reset").asArray;
	phaseSpread = OceanodeParameter.kr(\phasespread, 0.5, n, 0, 1, "vf").asArray;
	fm          = OceanodeParameterLag.ar(\fm, 0, n, 0, 1, "vf", 1/30, true).asArray;
	fmRatio     = OceanodeParameterLag.kr(\fmratio, 1, n, 0.25, 8, "vf", 1/30, true).asArray;
	sub         = OceanodeParameterLag.ar(\sub, 0.7, n, 0, 1, "vf", 1/30, true).asArray;
	subOct      = OceanodeParameterDropdown.kr(\suboct, 1, n, "OctaveDown:AtPitch").asArray;
	xover       = OceanodeParameterLag.kr(\xover, 110, n, 40, 300, "vf", 1/30, true).asArray;

	notchCutp   = OceanodeParameterLag.ar(\notchcutp, 78, n, 20, 135, "vf", 1/30, true).asArray;
	notchSpread = OceanodeParameterLag.kr(\notchspread, 9, n, 0, 36, "vf", 1/30, true).asArray;
	notchRate   = OceanodeParameter.kr(\notchrate, 0.25, n, 0, 20, "vf").asArray;
	notchAmt    = OceanodeParameterLag.kr(\notchamt, 14, n, 0, 48, "vf", 1/30, true).asArray;
	notchDepth  = OceanodeParameterLag.kr(\notchdepth, 0.9, n, 0, 1, "vf", 1/30, true).asArray;
	notchWidth  = OceanodeParameterLag.kr(\notchwidth, 0.4, n, 0.02, 2, "vf", 1/30, true).asArray;

	drive   = OceanodeParameterLag.ar(\drive, 18, n, 0, 36, "vf", 1/30, true).asArray;
	curve   = OceanodeParameterDropdown.kr(\curve, 0, n, curves).asArray;
	cutp    = OceanodeParameterLag.ar(\cutp, 96, n, 20, 135, "vf", 1/30, true).asArray;
	res     = OceanodeParameterLag.ar(\res, 0.3, n, 0, 1, "vf", 1/30, true).asArray;
	filter  = OceanodeParameterDropdown.kr(\filter, 0, n, filters).asArray;
	drive2  = OceanodeParameterLag.ar(\drive2, 10, n, 0, 36, "vf", 1/30, true).asArray;
	curve2  = OceanodeParameterDropdown.kr(\curve2, 0, n, curves).asArray;
	cutp2   = OceanodeParameterLag.ar(\cutp2, 112, n, 20, 135, "vf", 1/30, true).asArray;
	res2    = OceanodeParameterLag.ar(\res2, 0.2, n, 0, 1, "vf", 1/30, true).asArray;
	filter2 = OceanodeParameterDropdown.kr(\filter2, 0, n, filters).asArray;
	ott     = OceanodeParameterLag.kr(\ott, 0.6, n, 0, 1, "vf", 1/30, true).asArray;
	levels  = OceanodeParameterLag.ar(\levels, 0.5, n, 0, 1, "vf", 1/30, true).asArray;

	OceanodeVoice.mark(velocity: false);
	Out.ar(OceanodeOutput.kr(\out), n.collect { |c|
		var g = gate[c];
		var up = g > (Delay1.ar(g) * (1 - Impulse.ar(0)));        // rising; a gate already up when the synth starts counts
		var trig = Delay1.ar(up) * (1 - up) * (g > 0.001);       // the sample where the gate stops rising
		var level = Latch.ar(g, trig);
		var open = SetResetFF.ar(trig, g <= 0.001);               // from the reset to the gate's fall
		var env = EnvGen.ar(Env.asr(attack[c], 1, release[c], -3), open) * Lag.ar(level, 0.003);
		var rst = trig * retrig[c];
		var f0 = Lag.ar(pitch[c], glide[c]).midicps;
		var sd = SampleDur.ir;
		var mod, f, weights, norm, saws, subSig, x, q, bands, lo, mi, hi, rest, dryAP, wet;

		// oscillators
		mod = (Phasor.ar(rst, f0 * fmRatio[c] * sd, 0, 1, 0) * 2pi).sin;
		f = f0 * (1 + (mod * fm[c] * 1.5)).max(0);
		weights = sawOffset.size.collect { |k| (unison[c] - k).clip(0, 1) };
		norm = weights.collect(_.squared).sum.sqrt.max(1).reciprocal;
		saws = sawOffset.collect { |off, k|
			var dt = (f * (off * detune[c] * 0.01 * (unison[c] - 1).clip(0, 1)).midiratio * sd).clip(1e-6, 0.45);   // one saw alone is in tune
			var ph = (Phasor.ar(rst, dt, 0, 1, 0) + (sawPhase[k] * phaseSpread[c])).wrap(0, 1);
			var t1 = ph / dt, t2 = (ph - 1) / dt;                // polyBLEP at the wrap
			var blep = ((ph < dt) * ((2 * t1) - t1.squared - 1)) + ((ph > (1 - dt)) * (t2.squared + (2 * t2) + 1));
			((2 * ph) - 1 - blep) * weights[k]
		}.sum * norm;
		subSig = (Phasor.ar(rst, f0 * Select.kr(subOct[c], [0.5, 1]) * sd, 0, 1, 0) * 2pi).sin;

		// the saws leave the low end to the sub
		x = HPF.ar(HPF.ar(saws, xover[c]), xover[c]);

		// four notches, each with its own LFO (restarted with the note)
		q = (2 * sinh(0.34657359 * notchWidth[c])).reciprocal;
		4.do { |k|
			var r = notchRate[c] * [1, 0.73, 0.57, 0.41][k];
			var ph = Phasor.ar(rst, r * sd, 0, 1, 0) + (k * 0.618);
			var note = notchCutp[c] + ((k - 1.5) * notchSpread[c]) + ((ph * 2pi).sin * notchAmt[c]);
			x = x + ((ZdfSVF.ar(x, note.midicps, q, 3) - x) * notchDepth[c]);
		};

		// drive -> filter, drive 2 -> filter 2
		x = shaper.(x, drive[c], curve[c]);
		q = 0.6 * (13.0 ** res[c]);
		x = ZdfSVF.ar(x, cutp[c].midicps, q, filter[c]);
		x = Select.ar(filter[c].mod(2) < 1, [x, ZdfSVF.ar(x, cutp[c].midicps, 0.6, filter[c])]);   // LP and HP: a second stage
		x = shaper.(x, drive2[c], curve2[c]);
		x = ZdfSVF.ar(x, cutp2[c].midicps, 0.6 * (13.0 ** res2[c]), filter2[c]);

		// OTT: three bands, squeezed from both sides (Effect/Dynamics/ott.scd)
		lo   = BAllPass.ar(LPF.ar(LPF.ar(x, 250), 250), 2500, 2.sqrt);
		rest = HPF.ar(HPF.ar(x, 250), 250);
		mi   = LPF.ar(LPF.ar(rest, 2500), 2500);
		hi   = HPF.ar(HPF.ar(rest, 2500), 2500);
		dryAP = lo + mi + hi;
		wet = [lo, mi, hi].collect { |band, b|
			var dt, ds, ut, us, att, rel, gain, lvl, fade, upG, downG;
			#dt, ds, ut, us, att, rel, gain = ottSpec[b];
			lvl  = Amplitude.ar(band, 0.0005, 0.02).max(-120.dbamp).ampdb;
			fade = ((lvl + 80) / 12).clip(0, 1);
			upG   = ((ut - lvl).max(0) * us).min(36) * fade;
			downG = (lvl - dt).max(0) * ds;
			band * (LagUD.ar(upG - downG, rel, att) + gain).dbamp
		}.sum * 11.dbamp;
		x = (dryAP * (1 - ott[c])) + (wet * ott[c]);

		// the clean sub joins here
		x = ((x * 0.85) + (subSig * sub[c] * 0.5)).softclip;
		x * env * levels[c]
	});
	// Identical UGens built once per channel or band become one (same output)
	OceanodeShare.mark;
}, description: "Modern reese bass with phase locked detuned saws with FM clean sub four moving notches two drive and filter stages and OTT", category: "Source/Special");
)
