(
// MDA Piano (MdaPiano, sc3-plugins).
//
// One build per channel count serves both ways of playing it (the node,
// scSynthdefVoices): N Chan fixed slots, where a gate plays its own channel
// and cuts that channel's last note, or Voice Mode, where the 1-channel build
// is played once for every gate that rises and what follows it
// (Defaults/VoiceOut) places the note and ends it. Nothing of the voices is
// in here: OceanodeVoice.mark only says the node may offer Voice Mode.
//   \gate   a level: the note's velocity. 0 releases the note.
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
~synthCreator.value("MDAPiano", {|n|
	var pitch, gate, decay, release, random;
	var sustain, hard, velhard, muffle, velmuff;
	var velcurve, tune, levels, signals, trig, begun, prime, audible;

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
		// Sanitize to prevent NaN/inf from corrupting the server audio thread
		sig = LeakDC.ar(sig.asArray.first.sanitize);
		sig * levels[chan]
	});

	OceanodeVoice.mark(velocity: false);   // it latches the gate's level itself
	Out.ar(OceanodeOutput.kr(\out), signals);

}, description: "MDA Piano model with adjustable touch response and tuning", category: "Source/PhysicalModelling");
)
