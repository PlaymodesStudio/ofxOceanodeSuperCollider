(
// Physically modelled piano string (OteyPianoStrings, sc3-plugins with our
// patch: ugens/patches/sc3-plugins-oteypiano.patch).
//
// Three builds, chosen by the node's Voice Mode and Panner switches (the
// "Voice" variable). Each is its own graph: nothing of the voices runs in
// the fixed slots, and a voice carries one panner, not both.
//   1  fixed slots: one synth, N Chan notes; a gate plays its own channel and
//      cuts that channel's last note (how an app built before voices runs it)
//   2  voices, PanAz: the node (scSynthdefVoices) starts one synth for every
//      gate that rises, on whatever lane of the Gate vector, and the synth
//      frees itself when its note is over. A new note never cuts the one
//      before it, and the Gate / Pitch vectors can be any size. The note is
//      placed among the N Chan outputs, a ring (1 is the first speaker again):
//        \voicepan     0..1 across the speakers, taken when the note starts
//        \voicewidth   how many speakers it spreads over (2: the usual pair)
//   3  voices, PanX: the same, on a line (1 is the last speaker)
//   \gate       a level: the note's velocity. 0 releases the note; below 0
//               ends it at once (a stolen voice)
//   \voicefree  its "voice" units are what gives the node its Voice Mode
//
// The UGen reads pitch, velocity and every string and hammer setting once,
// when its gate rises. The gate reaches it one control block late, so that
// values sent at the same instant as the gate, in any order, are the note's.
~synthCreator.value("OteyPiano", {|numChannels, variables|
	var voices = variables[0] >= 2, linear = variables[0] == 3;
	var n = if(voices) { 1 } { numChannels };   // a voice is one note
	var amp, gate, pitch, sigmlen, sig, done;
	var att, dec, sus, rel, curve;
	var rmin, rmax, rampl, rampr, rcore, lmin, lmax;
	var rho, e, zb, zh, mh, k, alpha, p, hpos, loss, detune, htype;
	var voicefree = \voicefree.kr(0, spec: ControlSpec(0, 1, default: 0, units: "voice"));
	var pan = \voicepan.kr(0), width = \voicewidth.kr(2);

	// Main parameters
	amp = OceanodeParameterLag.kr(\levels, 1, n, 0, 1, "vf", 1/30, true).asArray;
	gate = OceanodeParameter.kr(\gate, 0, n, 0, 1, "vf").asArray;
	pitch = OceanodeParameter.kr(\pitch, 60, n, 0, 127, "vf").asArray;

	// String length parameter
	sigmlen = OceanodeParameter.kr(\sigmlen, 8, n, 0, 20, "vf").asArray;

	// Envelope: up in att, down to sus in dec while the key is held, out in rel when it is let go
	att = OceanodeParameter.kr(\att, 0.001, n, 0, 2, "vf").asArray;
	dec = OceanodeParameter.kr(\dec, 0.001, n, 0, 2, "vf").asArray;
	sus = OceanodeParameter.kr(\sus, 0.5, n, 0, 1, "vf").asArray;
	rel = OceanodeParameter.kr(\rel, 5.5, n, 0, 10, "vf").asArray;
	curve = OceanodeParameter.kr(\curve, -4, n, -10, 10, "vf").asArray;

	// Right side string parameters
	rmin = OceanodeParameter.kr(\rmin, 0.35, n, 0, 1, "vf").asArray;
	rmax = OceanodeParameter.kr(\rmax, 1, n, 0, 2, "vf").asArray;
	rampl = OceanodeParameter.kr(\rampl, 4, n, 0, 10, "vf").asArray;
	rampr = OceanodeParameter.kr(\rampr, 8, n, 0, 20, "vf").asArray;
	rcore = OceanodeParameter.kr(\rcore, 1, n, 0, 2, "vf").asArray;

	// Left side string parameters
	lmin = OceanodeParameter.kr(\lmin, 0.07, n, 0, 1, "vf").asArray;
	lmax = OceanodeParameter.kr(\lmax, 0.9, n, 0, 2, "vf").asArray;

	// Physical model parameters
	rho = OceanodeParameter.kr(\rho, 0.1, n, 0, 1, "vf").asArray;
	e = OceanodeParameter.kr(\ee, 1, n, 0, 2, "vf").asArray;
	zb = OceanodeParameter.kr(\zb, 0.3, n, 0, 1, "vf").asArray;
	zh = OceanodeParameter.kr(\zh, 0, n, 0, 1, "vf").asArray;
	mh = OceanodeParameter.kr(\mh, 1, n, 0, 2, "vf").asArray;
	k = OceanodeParameter.kr(\kk, 0.05, n, 0, 0.5, "vf").asArray;
	alpha = OceanodeParameter.kr(\alpha, 2, n, 0, 5, "vf").asArray;
	p = OceanodeParameter.kr(\pp, 0.2, n, 0, 1, "vf").asArray;
	hpos = OceanodeParameter.kr(\hpos, 0.3142, n, 0, 1, "vf").asArray;
	loss = OceanodeParameter.kr(\loss, 10.1, n, 0, 20, "vf").asArray;
	detune = OceanodeParameter.kr(\detune, 0.00003, n, 0, 0.1, "vf").asArray;
	htype = OceanodeParameter.kr(\htype, 1, n, 0, 2, "vf").asArray;

	done = Array.newClear(n);
	sig = n.collect({ |chan|
		var late = DelayN.kr(gate[chan], 0.1, ControlDur.ir);
		var on = late > 0;
		var level = Latch.kr(late, on);        // the gate's level when it rose
		var pianoSig = OteyPianoStrings.ar(
			pitch[chan].min(116).midicps,   // above this the strings blow up
			level,
			on,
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
			Env([0, 1, sus[chan], 0], [att[chan], dec[chan], rel[chan]], curve[chan], 2),
			on
		);
		// a stolen voice: out in 20 ms
		var stolen = if(voices) { EnvGen.ar(Env([1, 1, 0], [0, 0.02]), late < 0) } { 1 };

		// DC filtering and limiting
		var out = Limiter.ar(LeakDC.ar(pianoSig * env * stolen), 0.9);

		// Replace NaN values with silence; the limiter lets a sudden burst through
		out = Select.ar(CheckBadValues.ar(out, 0, 0) > 0, [out, DC.ar(0)]).clip2(1);

		// over: let go and faded out, stolen, or rung out while still held
		// (not Done.kr: an envelope that has not started yet counts as done)
		if(voices) {
			done[chan] = (((PulseCount.kr(on) > 0) * (1 - on) * (A2K.kr(env) <= 0))
				+ (A2K.kr(stolen) <= 0) + DetectSilence.ar(out, 0.00003, 0.3)) > 0;
		};
		out * amp[chan]
	});

	if(voices) {
		FreeSelf.kr(done[0]);
		// pan 0 is the first speaker for both: PanAz's own 0 is between two
		sig = if(numChannels > 1) {
			if(linear) { PanX.ar(numChannels, sig[0], pan, 1, width) }
			{ PanAz.ar(numChannels, sig[0], pan * 2, 1, width, 0) }
		} { sig };
	};
	Out.ar(OceanodeOutput.kr(\out), sig);

}, description: "Physically modeled piano with adjustable string and hammer parameters, as fixed slots or one voice per gate", category: "Source/PhysicalModelling", variables: ["Voice"], variableDimensions: [3]);
)
