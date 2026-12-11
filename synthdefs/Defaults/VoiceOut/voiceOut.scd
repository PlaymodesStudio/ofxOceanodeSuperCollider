// VoiceOut: the synth that follows every voice of a SynthDef node in Voice
// Mode (src/nodes/synthdefs/scSynthdefVoices.h). The instrument itself is the
// SynthDef's plain 1-channel build, with nothing of the voices in it: one
// build of it serves fixed slots and voices alike.
//
// For each note the node makes a group: the instrument, playing into a
// private audio bus, then one of these. It
//   - feeds the instrument's gate, through a control bus the instrument's
//     gate is mapped to, one control block after the note is made: the gate
//     rises inside the instrument, as a fixed slot's does (an instrument made
//     with its gate already up has no rise to take its strike from);
//   - lets nothing of the instrument through before that (a SynthDef can
//     sound by itself when it is made);
//   - places the note on the node's outputs;
//   - frees the note's group once the note has stayed `floor` under its own
//     loudest moment for `hold` seconds (a note that never sounds too), or 20
//     ms after its gate goes below 0 (a stolen voice).
//
// OceanodeVoiceOutAz<n>   PanAz over n outputs, a ring (pan 1 is the first again)
// OceanodeVoiceOutX<n>    PanX over n outputs, a line (pan 1 is the last)
// OceanodeVoiceOutNone    no panner: the note on output channel \chan (its lane)
//
//   \in        the instrument's private audio bus
//   \voiceout  the node's output bus (its own name: the node sets it on its
//              whole group, and the instruments' \out is their private bus)
//   \gatebus   the control bus the instrument's gate is mapped to
//   \gate      the note's gate: a level, 0 lets the note go, below 0 ends it
//   \velocity  1: the instrument gets 0 / 1 and the level the gate rose to
//              scales the note here; 0: the instrument reads the level itself
//   \pan, \width   0..1 across the outputs, and how many of them it spreads over
//   \floor, \hold  when the note counts as over
//   \rest      what the instrument puts out when it is not sounding, if not 0
//
// OceanodeVoiceEnv   the envelope of a note of a SynthDef that has no gate (a
// continuous sound, marked `envelope: true`). It sits between the instrument
// and VoiceOut, on the instrument's private bus, and takes the instrument's
// place as the reader of the gate bus: its gate rises a block after the note
// is made, exactly where VoiceOut opens. VoiceOut then sees a note that ends,
// and frees the group as for any other.
//   \bus       the instrument's private audio bus (read and written in place)
//   \gate      mapped to the note's gate bus: 0 / 1
//   \attack, \decay, \sustain, \release   seconds, level, seconds
(
var compiledDir, destination, make;
compiledDir = if(thisProcess.nowExecutingPath.notNil) {
	thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs";
} { Platform.userAppSupportDir +/+ "CompiledSynthdefs" };
destination = compiledDir +/+ "VoiceOut";
File.mkdir(compiledDir);
File.mkdir(destination);

make = {|name, place|
	SynthDef(name, {
		var gate = \gate.kr(0);
		var up = gate > 0;
		var velocity = \velocity.kr(0);
		var level = Select.kr(velocity, [DC.kr(1), Latch.kr(gate, up)]);
		// the instrument reads the bus a block after it is written
		var fed = DelayN.kr(Select.kr(velocity, [gate, up]), 0.1, ControlDur.ir);
		// its gate rises at the start of the second block after the note is made: open there, to the sample
		var open = DelayN.ar(RunningMax.ar(K2A.ar(up)) > 0, 0.1, ControlDur.ir * 2);
		var stolen = EnvGen.ar(Env([1, 1, 0], [0, 0.02]), gate < 0);
		var mono = In.ar(\in.kr(0), 1) * open * stolen * level;
		// against the note's own loudest moment: a quiet SynthDef keeps its tail.
		// The impulse starts the silence count of a note that never sounds
		var moving = mono - (\rest.kr(0) * level * open);
		var peak = RunningMax.ar(moving.abs).max(0.000000001);
		var over = (A2K.kr(stolen) <= 0) + DetectSilence.ar((moving / peak) + Impulse.ar(0), \floor.kr(0.001), \hold.kr(0.5));
		Out.kr(\gatebus.kr(0), fed);
		// the note's whole group: an envelope held while the note is not over
		// (one started by "over" would count as finished before it began)
		EnvGen.kr(Env([1, 1, 0], [0, 0.001], \lin, 1), 1 - (over > 0), doneAction: 14);
		place.(mono);
	}).writeDefFile(destination);
};

(1..128).do {|n|
	make.(("OceanodeVoiceOutAz" ++ n).asSymbol, {|mono|
		// pan 0 is the first output for both panners: PanAz's own 0 is between two
		Out.ar(\voiceout.kr(0), if(n > 1) { PanAz.ar(n, mono, \pan.kr(0) * 2, 1, \width.kr(2), 0) } { [mono] });
	});
	make.(("OceanodeVoiceOutX" ++ n).asSymbol, {|mono|
		Out.ar(\voiceout.kr(0), if(n > 1) { PanX.ar(n, mono, \pan.kr(0), 1, \width.kr(2)) } { [mono] });
	});
};
SynthDef(\OceanodeVoiceEnv, {
	var bus = \bus.kr(0);
	var env = EnvGen.ar(
		Env.adsr(\attack.kr(0.01), \decay.kr(0.1), \sustain.kr(1), \release.kr(0.3), 1, -4),
		\gate.kr(0));
	ReplaceOut.ar(bus, In.ar(bus, 1) * env);
}).writeDefFile(destination);

make.(\OceanodeVoiceOutNone, {|mono| Out.ar(\voiceout.kr(0) + \chan.kr(0), mono) });
)
