// Global Pitch for a note control's audio cable (Oceanode values get it in
// C++, scGlobalPitch::applyInRange). The node sets \gtrbus to the block of
// buses it follows (scGlobalPitch.h: transpose, scale on, 12 pitch-class
// offsets, detune cents, wrap on, wrap base, split note, 12 low-scale
// offsets, low scale on); without one the cable passes untouched. The notes
// are worked out at control rate: a note changes per block, and a band bank's
// \pitcharray would cost too much at audio rate.
// A \pitcharray of more than 16 values (the 128..1080-band banks, spectral
// delays) takes its cable as it is: quantizing every band made those builds
// twice as large and ~50 times slower to compile (2026-12-13, user's choice).
// \pitch and small arrays (chords, voices) keep Global Pitch.
OceanodeGlobalPitch {
	*isNote {arg name; ^[\pitch, \pitcharray, \carp].includes(name.asSymbol) }

	*ar {arg cable, size, min, max;
		var gb = \gtrbus.kr(-1), gg = In.kr(gb.max(0), 31) * (gb >= 0);
		var p = A2K.kr(cable).asArray;
		var r = p.round, low = r < gg[17];
		var on = (low * gg[30]) + ((1 - low) * gg[1]);
		// the scale moves a note by its nearest semitone's offset; the note keeps its fraction
		var q = p + (on * Select.kr(r.mod(12) + (low * 12), gg[2..13] ++ gg[18..29]));
		var w = gg[16] + (((q - gg[16]) / 12).floor * 12);
		var t = q + gg[0] - (gg[15] * 12 * ((q + gg[0] - w) / 12).floor);
		var note = (t + (gg[14] * 0.01 * ({ Rand(-1, 1) } ! p.size))).clip(min, max);
		^Select.ar(gb >= 0, [cable, K2A.ar(note)])
	}

	*cable {arg name, cable, size, min, max;
		^if(this.isNote(name) and: { name.asSymbol != \pitcharray or: { size <= 16 } }) { this.ar(cable, size, min, max) } { cable }
	}
}

OceanodeParameter {
	*ar {arg name, default, size, min, max, units;
		^Select.ar(
			(name ++ "_sel").asSymbol.kr(0),
			[
				K2A.ar(name.asSymbol.kr(default!size, spec: ControlSpec(min, max, default: default, units: "a"++units))),
				OceanodeGlobalPitch.cable(name, (name ++ "_ar").asSymbol.ar(default!size), size, min, max);
			]
		)
	}

	*kr {arg name, default, size, min, max, units;
		^name.asSymbol.kr(default!size, spec: ControlSpec(min, max, default: default, units: units));
	}
}

OceanodeParameterLag {
	*ar {arg name, default, size, min, max, units, lagtime = 0, fixedLag = false;
		^Select.ar(
			(name ++ "_sel").asSymbol.kr(0),
			[
				K2A.ar(name.asSymbol.kr(default!size, lag: lagtime, fixedLag: fixedLag, spec: ControlSpec(min, max, default: default, units: "a"++units))),
				OceanodeGlobalPitch.cable(name, (name ++ "_ar").asSymbol.ar(default!size), size, min, max);
			]
		)
	}

	*kr {arg name, default, size, min, max, units, lagtime = 0, fixedLag = false;
		^name.asSymbol.kr(default!size, lag: lagtime, fixedLag: fixedLag, spec: ControlSpec(min, max, default: default, units: units));
	}
}

OceanodeParameterDropdown {
	*ar {arg name, default, size, options;
		^Select.ar(
			(name ++ "_sel").asSymbol.kr(0),
			[
				K2A.ar(name.asSymbol.kr(default!size, spec: ControlSpec(default: default, units: "ad:"++options))),
				(name ++ "_ar").asSymbol.ar(default!size);
			]
		)
	}
	*kr {arg name, default, size, options;
		^name.asSymbol.kr(default!size, spec: ControlSpec(default: default, units: "d:"++options));
	}
}

OceanodeParameterFloatDropdown {
	*ar {arg name, default, size, options;
		^Select.ar(
			(name ++ "_sel").asSymbol.kr(0),
			[
				K2A.ar(name.asSymbol.kr(default!size, spec: ControlSpec(default: default, units: "adf:"++options))),
				(name ++ "_ar").asSymbol.ar(default!size);
			]
		)
	}
	*kr {arg name, default, size, options;
		^name.asSymbol.kr(default!size, spec: ControlSpec(default: default, units: "df:"++options));
	}
}


OceanodeInput{
	*kr {arg name;
		^name.asSymbol.kr(0, spec: ControlSpec(units: "input"));
	}
}

OceanodeOutput{
	*kr {arg name;
		^name.asSymbol.kr(0, spec: ControlSpec(units: "output"));
	}
}

OceanodeBuffer{
  *kr {arg name, default = -1;
    ^name.asSymbol.kr(default, spec: ControlSpec(units: "buffer"));
  }
}

OceanodeInternalBuffer{
	*kr {arg name;
		^name.asSymbol.kr(0, spec: ControlSpec(units: "internalbuffer"));
	}
}

// A time control that can also be set in beats. It is OceanodeParameterLag
// with the same name, default, range, units and lag (so old presets load into
// the same control, in seconds or ms as before), plus two controls next to it:
//   \<name>_unit   dropdown Sec / Beats (Sec, the default, is the old control)
//   \<name>_beats  the time in beats, following the tempo
// and returns the time in the control's own units either way. `scale` is
// units per second: 1 for a seconds control, 1000 for a ms one. A time from
// beats is held inside the control's own range (a fixed DelayC length stays
// safe at slow tempos). The node sends the tempo to \tbpm (scSynthdef sees the
// "Sec:Beats" dropdown); the same control OceanodeTransport.bpm reads.
//     del = OceanodeTime.ar(\delay, 0.2, n, 0.01, 2, "vf", 1/30, true);
//     ms  = OceanodeTime.kr(\timems, 250, n, 1, 2000, "vf", scale: 1000);
OceanodeTime {
	// unitSize: a control of one value in a synth of n channels gives n here
	// (the node fills a dropdown for every channel; a one-value control would
	// spill into the controls after it), and the first one is used.
	*fromBeats {arg name, size, min, max, scale, beats, own, unitSize;
		var unit = OceanodeParameterDropdown.kr((name ++ "_unit").asSymbol, 0, unitSize ? size, "Sec:Beats");
		var bpm = \tbpm.kr(120).max(1).lag(0.05);
		var time = (beats * 60 / bpm * scale).clip(min, max);
		if(unitSize.notNil and: { unitSize != size }) { unit = unit.asArray[0] };
		^own + (unit * (time - own))
	}

	*ar {arg name, default, size, min, max, units = "vf", lagtime = 0, fixedLag = false,
			scale = 1, beatsDefault = 1, beatsMax = 16, unitSize;
		var own = OceanodeParameterLag.ar(name, default, size, min, max, units, lagtime, fixedLag);
		var beats = OceanodeParameterLag.ar((name ++ "_beats").asSymbol, beatsDefault, size, 0, beatsMax, units, lagtime, fixedLag);
		^this.fromBeats(name, size, min, max, scale, beats, own, unitSize)
	}

	*kr {arg name, default, size, min, max, units = "vf", lagtime = 0, fixedLag = false,
			scale = 1, beatsDefault = 1, beatsMax = 16, unitSize;
		var own = OceanodeParameterLag.kr(name, default, size, min, max, units, lagtime, fixedLag);
		var beats = OceanodeParameterLag.kr((name ++ "_beats").asSymbol, beatsDefault, size, 0, beatsMax, units, lagtime, fixedLag);
		^this.fromBeats(name, size, min, max, scale, beats, own, unitSize)
	}
}

// Void parameter: a bang button in Oceanode (connects from void outputs).
// Each bang sets the trigger control to 1 for one control block.
//     reset = OceanodeParameterVoid.kr(\reset);
// .ar gives the same pulse at the first sample of that block.
OceanodeParameterVoid {
	*kr {arg name;
		^name.asSymbol.tr(0, spec: ControlSpec(0, 1, default: 0, units: "v"));
	}
	*ar {arg name;
		^T2A.ar(this.kr(name));
	}
}

// Sync To Transport for ~synthCreator synths. A synth that calls any of these
// gets a "Sync To Transport" switch in its node's inspector (scSynthdef finds
// the \tsync control by its "transport" units); with it on, the node keeps the
// synth on the transport's beat with timetagged anchors (scTransportSync.h):
//   \tsync    1 = follow the transport, 0 = the synth's own free-running clock
//   \tanchor  counter: every change starts a new anchor
//   \thard    counter: changes on jumps (seek, stop, start, loop restart)
//   \tposhi   the anchor's beat, whole multiples of 1024 (exact in float32)
//   \tposlo   the rest of it, 0..1024
//   \trate    beats per second from the anchor on (0 while stopped)
//   \tbpm     tempo, also while stopped
// Off (the default) nothing changes: old patches sound the same.
//
//     var sync = OceanodeTransport.sync;                 // 0 / 1, control rate
//     var phase = OceanodeTransport.phase(beats);        // 0..1 every `beats`
//     sig = Select.ar(sync, [freeRunning, phase]);       // not K2A.ar(sync): it glides through the block of the switch
OceanodeTransport {
	*sync {
		^\tsync.kr(0, spec: ControlSpec(0, 1, default: 0, units: "transport"));
	}

	*bpm { ^\tbpm.kr(120).max(1) }

	// 1 for one sample when the transport jumped
	*jump { ^T2A.ar(Changed.kr(\thard.kr(0))) }

	// The whole 1024-beat blocks, and the beat inside the block (audio rate,
	// moving sample by sample between anchors)
	// (audio-rate controls: a control-rate one would glide across the block
	// of a jump when combined with an audio-rate signal)
	*hi { ^\tposhi.ar(0) }
	// Never backwards between jumps: an anchor lands on a block boundary, up
	// to a block early, so a drift correction can step back a millisecond.
	// Holding still instead keeps a step or a cycle from being crossed twice.
	*lo {
		^RunningMax.ar(
			\tposlo.ar(0) + Sweep.ar(T2A.ar(Changed.kr(\tanchor.kr(0))), \trate.ar(0)),
			this.jump);
	}

	// Phase 0..1 of a cycle of `beats` beats (a number, or one signal per channel)
	*phase {arg beats;
		var b = beats.max(0.0001);
		var phase = (((this.hi % b) + this.lo) / b).frac;
		^phase * (phase < 1);   // float rounding can give exactly 1 at a cycle start
	}

	// A cycle length worked out from two tempos (the transport's, and a Hz or
	// ms value the patch derived from the tempo, which arrives a little later
	// and rounded differently) is never exactly the musical length, and the
	// phase multiplies the difference by the whole beat count. Snapped to
	// 1/480 beat (halves, triplets and quintuplets stay exact) it is.
	*snapBeats {arg beats;
		^((beats * 480).round.max(1) / 480);   // k/480 exactly: 480/480 is 1
	}

	// The same for a clock set in Hz: at the transport's tempo that many
	// cycles per second, on the beat grid (a beat-hz conversion of 1 is one
	// cycle per beat).
	*beatsOfHz {arg hz;
		^this.snapBeats(this.bpm / 60 / hz.max(0.0001));
	}
	*phaseHz {arg hz;
		^this.phase(this.beatsOfHz(hz));
	}
	*trigHz {arg hz;
		var beats = this.beatsOfHz(hz);
		^this.cycleTrig(this.phase(beats), beats);
	}

	// The synth's own clock, or the transport's when Sync To Transport is on
	*select {arg free, synced;
		^Select.ar(this.sync, [free, synced]);
	}

	// One-sample trigger at every cycle start of `phase`. A jump onto a cycle
	// start (or a hair before it: rounding) fires too; a jump elsewhere does
	// not; a drift correction that steps back over a start it just crossed
	// does not fire it twice.
	*cycleTrig {arg phase, beats;
		var jump = this.jump;
		var held = Trig1.ar(jump, ControlDur.ir);              // the block of the jump
		var wrap = ((Delay1.ar(phase) - phase) > 0.5) * (1 - held);
		var cycleSec = (beats.max(0.0001) * 60 / this.bpm);
		var onStart = jump * (\trate.ar(0) > 0) * ((phase.min(1 - phase) * cycleSec) < (ControlDur.ir * 2));
		var gate = Trig1.ar(wrap + onStart, (cycleSec * 0.25).max(SampleDur.ir * 2));
		^(gate - Delay1.ar(gate)) > 0;
	}
}

// A gate or trigger read as a level: on while it is up, and how far up.
//
//     # on, level = OceanodeLevelGate.ar(gate);     (one channel)
//
// For a SynthDef that used to read its trigger as `trig > 0.5` and should
// take any level instead. An Oceanode value reaches the SynthDef as a ramp
// over one control block, and `> 0.5` saw a 0-to-1 trigger half way up it.
// This sees any ramp half way up: the ramp's first step tells where it is
// going. So a trigger of 1 starts and ends its note on the very samples it
// did before, and one of 0.3 plays too. `on` is 0 or 1; `level` is where the
// trigger went (exact once it has arrived). A trigger that jumps instead of
// ramping (an audio cable) is seen one sample after the jump.
OceanodeLevelGate {
	*ar {arg gate;
		var first = Impulse.ar(0);
		var prev = Delay1.ar(gate) * (1 - first);
		var up = gate > prev;
		// (or the synth's first sample: what came before it is not a rise to tell by)
		var begins = ((up * (1 - Delay1.ar(up))) + first) > 0;
		var arrives = Delay1.ar(up) * (1 - up);
		var from = Latch.ar(prev, begins);
		// (up when the synth is made: that is a jump for certain, seen at once)
		var guess = Latch.ar(Select.ar(first, [prev + ((gate - prev) * BlockSize.ir), gate]), begins);
		var arrived = SetResetFF.ar(arrives, begins);
		var level = Select.ar(arrived, [guess, Latch.ar(gate, arrives)]);
		// (a hair over half: a ramp sample that is exactly half way counts as below, as `> 0.5` had it)
		var on = gate > ((from + level) * 0.50005);
		^[on, level]
	}
}

// Voice Mode for a ~synthCreator SynthDef (synthdefs/README.md, "Voice
// SynthDefs"). One line in the source, anywhere after the gate:
//
//     OceanodeVoice.mark;
//
// gives the SynthDef's node a Voice Mode switch. Nothing else changes: the
// SynthDef has one build per channel count, and what plays its 1-channel
// build as voices is outside it (the node and Defaults/VoiceOut). The marks
// are controls of "voice" units that nothing reads; their defaults tell the
// node:
//   velocity  true (the default): the SynthDef only reads its gate as on /
//             off. As a voice it gets 0 or 1, and the level the gate rose to
//             is the note's velocity, applied after it. false: the SynthDef
//             uses the gate's level itself.
//   floor     how far under its loudest moment a note counts as over (0.001,
//             -60 dB). Higher for a SynthDef that keeps a noise under its
//             notes, or its voices never end. The node shows it as
//             "Voice End dB".
//   rest      the name of the control whose value the SynthDef puts out when
//             it is not sounding, if that is not 0 (Wavelet's \min).
//   envelope  true for a SynthDef with no gate, a continuous sound (Analog):
//             in Voice Mode the node gives it a Gate and Attack / Decay /
//             Sustain / Release, and each note is the SynthDef followed by an
//             envelope of its own (OceanodeVoiceEnv in Defaults/VoiceOut).
//             The gate's level is the note's velocity.
OceanodeVoice {
	*mark {arg velocity = true, floor = 0.001, rest, envelope = false;
		var answer = {|name, value|
			name.asSymbol.kr(value, spec: ControlSpec(0, 1, default: value, units: "voice"));
		};
		answer.(\voice, 0);
		answer.(\voicevelocity, velocity.binaryValue);
		answer.(\voicefloor, floor);
		if(rest.notNil) { answer.("voicerest_" ++ rest, 0) };
		if(envelope) { answer.(\voiceenvelope, 1) };
	}
}
