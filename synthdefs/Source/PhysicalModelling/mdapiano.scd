(
// MDA Piano (MdaPiano, sc3-plugins).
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
// MdaPiano reads pitch, velocity and the touch settings once, when its gate
// rises. The gate reaches it late, so that values sent at the same instant as
// the gate, in any order, are the note's. The pitch is not smoothed: a
// smoothed pitch would still be near the previous note.
//
// MdaPiano must see a gate above 0 when it is made. It sets up its place in
// the piano samples only when a gate rises, and reads the samples from the
// first sample on: made with its gate at 0 it reads from wherever the memory
// it was given points, and that takes scsynth down. So every MdaPiano here
// starts with a note of velocity 0 (silent) that lasts its first block, and
// the real gate comes two blocks late: one for the silent note, one of gate 0
// so that the real note is a rise.
~synthCreator.value("MDAPiano", {|numChannels, variables|
	var voices = variables[0] >= 2, linear = variables[0] == 3;
	var n = if(voices) { 1 } { numChannels };   // a voice is one note
	var pitch, gate, decay, release, random;
	var sustain, hard, velhard, muffle, velmuff;
	var velcurve, tune, levels, signals, done, trig, begun, prime, audible;
	var voicefree = \voicefree.kr(0, spec: ControlSpec(0, 1, default: 0, units: "voice"));
	var pan = \voicepan.kr(0), width = \voicewidth.kr(2);

	// Main parameters
	pitch = OceanodeParameter.kr(\pitch, 36, n, 0, 127, "vf").asArray;
	gate = OceanodeParameter.kr(\gate, 0, n, 0, 1, "vf").asArray;
	levels = OceanodeParameterLag.kr(\levels, 0.1, n, 0, 1, "vf", 1/30, true).asArray;

	// Decay and release parameters
	decay = OceanodeParameter.kr(\decay, 0.8, n, 0.1, 1, "vf").asArray;
	release = OceanodeParameter.kr(\release, 0.8, n, 0.1, 1, "vf").asArray;

	// Sustain mode
	sustain = OceanodeParameter.kr(\sustain, 0, n, 0, 1, "vf").asArray;

	// Tone parameters
	random = OceanodeParameter.kr(\random, 0.1, n, 0, 1, "vf").asArray;
	tune = OceanodeParameter.kr(\tune, 0.5, n, 0, 1, "vf").asArray;

	// Touch response parameters
	hard = OceanodeParameter.kr(\hard, 0.8, n, 0, 1, "vf").asArray;
	velhard = OceanodeParameter.kr(\velhard, 0.8, n, 0, 1, "vf").asArray;
	muffle = OceanodeParameter.kr(\muffle, 0.8, n, 0, 1, "vf").asArray;
	velmuff = OceanodeParameter.kr(\velmuff, 0.8, n, 0, 1, "vf").asArray;
	velcurve = OceanodeParameter.kr(\velcurve, 0.8, n, 0, 1, "vf").asArray;

	// The silent first note: its gate is above 0 while the synth is made and
	// in its first block, and 0 in the second. What a UGen puts out while the
	// synth is made differs between UGens and between versions of scsynth
	// (Line.kr(1, 0, ControlDur.ir) is 1 there in 3.14 and 0 in the 3.13
	// OceanAudio ships; a trigger control is 0), so this leans on a constant:
	//   trig     a trigger control: 1 in the first block, 0 after it
	//   begun    0 until trig has been seen, then 1 for good
	//   prime    1 - begun, plus trig: above 0 while made, whatever trig is then
	//   audible  0 for the silent note, 1 from the second block on
	trig = \prime.tr(1);
	begun = Integrator.kr(trig, 1) > 0;
	prime = (1 - begun) + trig;
	audible = begun * (1 - trig);

	done = Array.newClear(n);
	signals = n.collect({ |chan|
		var late = DelayN.kr(gate[chan], 0.1, ControlDur.ir * 2);
		var on = late > 0;
		var level = Latch.kr(late, on);        // the gate's level when it rose
		var sig = MdaPiano.ar(
			pitch[chan].midicps,
			(on + prime) > 0,
			vel: (level * 127).clip(1, 127) * audible,
			hard: hard[chan],
			muffle: muffle[chan],
			velhard: velhard[chan],
			velmuff: velmuff[chan],
			velcurve: velcurve[chan],
			stereo: 0,  // mono output per channel
			tune: tune[chan],
			random: random[chan],
			sustain: sustain[chan],
			decay: decay[chan],
			release: release[chan]
		);
		// a stolen voice: out in 20 ms
		var stolen = if(voices) { EnvGen.ar(Env([1, 1, 0], [0, 0.02]), late < 0) } { 1 };
		// Sanitize to prevent NaN/inf from corrupting the server audio thread
		sig = LeakDC.ar(sig.asArray.first.sanitize) * stolen;
		// over: died away (held or let go), or stolen
		// (not Done.kr: an envelope that has not started yet counts as done)
		if(voices) { done[chan] = ((A2K.kr(stolen) <= 0) + DetectSilence.ar(sig, 0.00001, 0.3)) > 0 };
		sig * levels[chan]
	});

	if(voices) {
		FreeSelf.kr(done[0]);
		// pan 0 is the first speaker for both: PanAz's own 0 is between two
		signals = if(numChannels > 1) {
			if(linear) { PanX.ar(numChannels, signals[0], pan, 1, width) }
			{ PanAz.ar(numChannels, signals[0], pan * 2, 1, width, 0) }
		} { signals };
	};
	Out.ar(OceanodeOutput.kr(\out), signals);

}, description: "MDA Piano model with adjustable touch response and tuning, as fixed slots or one voice per gate", category: "Source/PhysicalModelling", variables: ["Voice"], variableDimensions: [3]);
)
