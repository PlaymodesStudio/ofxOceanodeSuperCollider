(
// Physically modelled piano string (OteyPianoStrings, sc3-plugins with our
// patch: ugens/patches/sc3-plugins-oteypiano.patch). The UGen reads pitch,
// velocity and every string and hammer setting when the gate rises, and
// builds the note from them: a synth is never freed between notes.
//
// The UGen and the envelope get control-rate copies of the parameters. An
// audio-rate EnvGen fed audio-rate times and levels reads them again in the
// middle of a block, after its own output may have been written into the same
// buffer: every note after the first then faded out and came back up to half
// a second late.
~synthCreator.value("OteyPiano", {|n|
	var amp, gate, vel, pitch, sigmlen, sig;
	var att, dec, sus, rel, curve;
	var rmin, rmax, rampl, rampr, rcore, lmin, lmax;
	var rho, e, zb, zh, mh, k, alpha, p, hpos, loss, detune, htype;
	var ctl = {|x| A2K.kr(x).asArray };

	// Main parameters
	amp = OceanodeParameterLag.ar(\levels, 1, n, 0, 1, "vf", 1/30, true).asArray;
	gate = ctl.(OceanodeParameter.ar(\gate, 0, n, 0, 1, "vi"));
	vel = ctl.(OceanodeParameter.ar(\vel, 0.5, n, 0, 1, "vf"));
	pitch = ctl.(OceanodeParameter.ar(\pitch, 60, n, 0, 127, "vf"));

	// String length parameter
	sigmlen = ctl.(OceanodeParameter.ar(\sigmlen, 8, n, 0, 20, "vf"));

	// Envelope parameters: silent for att, up to sus in dec, down to nothing in rel
	att = ctl.(OceanodeParameter.ar(\att, 0.001, n, 0, 2, "vf"));
	dec = ctl.(OceanodeParameter.ar(\dec, 0.001, n, 0, 2, "vf"));
	sus = ctl.(OceanodeParameter.ar(\sus, 0.5, n, 0, 1, "vf"));
	rel = ctl.(OceanodeParameter.ar(\rel, 5.5, n, 0, 10, "vf"));
	curve = ctl.(OceanodeParameter.ar(\curve, -4, n, -10, 10, "vf"));

	// Right side string parameters
	rmin = ctl.(OceanodeParameter.ar(\rmin, 0.35, n, 0, 1, "vf"));
	rmax = ctl.(OceanodeParameter.ar(\rmax, 1, n, 0, 2, "vf"));
	rampl = ctl.(OceanodeParameter.ar(\rampl, 4, n, 0, 10, "vf"));
	rampr = ctl.(OceanodeParameter.ar(\rampr, 8, n, 0, 20, "vf"));
	rcore = ctl.(OceanodeParameter.ar(\rcore, 1, n, 0, 2, "vf"));

	// Left side string parameters
	lmin = ctl.(OceanodeParameter.ar(\lmin, 0.07, n, 0, 1, "vf"));
	lmax = ctl.(OceanodeParameter.ar(\lmax, 0.9, n, 0, 2, "vf"));

	// Physical model parameters
	rho = ctl.(OceanodeParameter.ar(\rho, 0.1, n, 0, 1, "vf"));
	e = ctl.(OceanodeParameter.ar(\ee, 1, n, 0, 2, "vf"));
	zb = ctl.(OceanodeParameter.ar(\zb, 0.3, n, 0, 1, "vf"));
	zh = ctl.(OceanodeParameter.ar(\zh, 0, n, 0, 1, "vf"));
	mh = ctl.(OceanodeParameter.ar(\mh, 1, n, 0, 2, "vf"));
	k = ctl.(OceanodeParameter.ar(\kk, 0.05, n, 0, 0.5, "vf"));
	alpha = ctl.(OceanodeParameter.ar(\alpha, 2, n, 0, 5, "vf"));
	p = ctl.(OceanodeParameter.ar(\pp, 0.2, n, 0, 1, "vf"));
	hpos = ctl.(OceanodeParameter.ar(\hpos, 0.3142, n, 0, 1, "vf"));
	loss = ctl.(OceanodeParameter.ar(\loss, 10.1, n, 0, 20, "vf"));
	detune = ctl.(OceanodeParameter.ar(\detune, 0.00003, n, 0, 0.1, "vf"));
	htype = ctl.(OceanodeParameter.ar(\htype, 1, n, 0, 2, "vf"));

	sig = n.collect({ |chan|
		var pianoSig = OteyPianoStrings.ar(
			pitch[chan].min(116).midicps,   // above this the strings blow up
			vel[chan],
			gate[chan],
			rmin: rmin[chan],
			rmax: rmax[chan],
			rampl: rampl[chan],
			rampr: rampr[chan],
			rcore: rcore[chan],
			lmin: lmin[chan],
			lmax: lmax[chan],
			lampl: sigmlen[chan].neg,
			lampr: sigmlen[chan],
			rho: rho[chan],
			e: e[chan],
			zb: zb[chan],
			zh: zh[chan],
			mh: mh[chan],
			k: k[chan],
			alpha: alpha[chan],
			p: p[chan],
			hpos: hpos[chan],
			loss: loss[chan],
			detune: detune[chan],
			hammer_type: htype[chan]
		);

		var env = EnvGen.ar(
			Env([0, 0, sus[chan], 0], [att[chan], dec[chan], rel[chan]], curve[chan]),
			gate[chan]
		);

		// DC filtering and limiting
		var out = Limiter.ar(LeakDC.ar(pianoSig * env), 0.9);

		// Replace NaN values with silence; the limiter lets a sudden burst through
		Select.ar(CheckBadValues.ar(out, 0, 0) > 0, [out, DC.ar(0)]).clip2(1) * amp[chan]
	});

	Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "Physically modeled piano with adjustable string and hammer parameters", category: "Source/PhysicalModelling");
)
