(
// PhaserPro — an analog-style phaser: a chain of allpass stages swept by an LFO (and the input's
// own level), with feedback. Channel c is processed on its own; the channels' LFOs are offset
// (\spread), so two channels used as left / right sweep against each other.
//
//   in -> PhaserStages (OceanodeAnalog: zero-delay allpasses, one-sample feedback) -> + dry -> out
//
//  \stages   2..16 allpasses (each pair is one notch: 4 = the Phase 90, 12 = the big swooshes).
//  \center   MIDI note of the sweep's middle; \depth octaves of the whole sweep; \rate LFO Hz;
//            \lfoshape Sine, Triangle, Random (a smooth wander), Saw (a rising sweep).
//  \feedback -0.95..0.95: positive sharpens the peaks between the notches (resonant), negative
//            moves them (hollow). Soft clipped in the loop: it rings, never runs away.
//  \notchspread octaves between the lowest and highest stage: 0 = evenly spaced notches, more
//            spreads them unevenly (vocal, less 'jet').
//  \envamt   octaves the sweep moves with the input level (\envspeed s): positive opens on loud notes.
//  \spread   0..1: LFO offset between channels (1: two channels opposite).
//  \mix      0 dry .. 1 wet; 0.5 = the deepest notches. \send input gain.
~synthCreator.value("PhaserPro", {|n|
	var send, mix, stages, center, depth, rate, lfoShape, feedback, notchSpread, envAmt, envSpeed, spread;
	var source;

	send        = OceanodeParameterLag.ar(\send, 1, n, 0, 1, "vf", 1/30, true).asArray;
	mix         = OceanodeParameterLag.ar(\mix, 0.5, n, 0, 1, "vf", 1/30, true).asArray;
	stages      = OceanodeParameter.kr(\stages, 6, n, 2, 16, "vi").asArray;
	center      = OceanodeParameterLag.ar(\center, 76, n, 30, 120, "vf", 1/30, true).asArray;
	depth       = OceanodeParameterLag.kr(\depth, 3, n, 0, 8, "vf", 1/30, true).asArray;
	rate        = OceanodeParameterLag.kr(\rate, 0.3, n, 0.01, 20, "vf", 1/30, true).asArray;
	lfoShape    = OceanodeParameterDropdown.kr(\lfoshape, 0, n, "Sine:Triangle:Random:Saw").asArray;
	feedback    = OceanodeParameterLag.kr(\feedback, 0.5, n, -0.95, 0.95, "vf", 1/30, true).asArray;
	notchSpread = OceanodeParameterLag.kr(\notchspread, 0, n, 0, 4, "vf", 1/30, true).asArray;
	envAmt      = OceanodeParameterLag.kr(\envamt, 0, n, -4, 4, "vf", 1/30, true).asArray;
	envSpeed    = OceanodeParameter.kr(\envspeed, 0.15, n, 0.01, 2, "vf").asArray;
	spread      = OceanodeParameterLag.kr(\spread, 0.5, n, 0, 1, "vf", 1/30, true).asArray;

	source = In.ar(OceanodeInput.kr(\in), n).asArray;

	Out.ar(OceanodeOutput.kr(\out), n.collect { |c|
		var dry = source[c] * send[c];
		var ph = (Phasor.ar(0, rate[c] * SampleDur.ir, 0, 1, 0) + (c / n.max(2) * spread[c])).wrap(0, 1);
		var lfo = Select.ar(lfoShape[c], [
			(ph * 2pi).sin,
			1 - (4 * ((ph + 0.25).wrap(0, 1) - 0.5).abs),
			LFDNoise3.ar(rate[c] * 2),
			(ph * 2) - 1
		]);
		var env = ((Amplitude.ar(dry, 0.005, envSpeed[c]).max(-90.dbamp).ampdb + 50) / 50).clip(0, 1);
		var note = center[c] + (lfo * depth[c] * 6) + (env * envAmt[c] * 12);
		var wet = PhaserStages.ar(dry, note.clip(10, 135).midicps, stages[c], feedback[c], notchSpread[c]);
		// the loop's gain: keep the level where the feedback raises it
		wet = wet * (1 - (feedback[c].abs * 0.45));
		(source[c] * (1 - mix[c])) + (wet * mix[c])
	});
}, description: "Analog style phaser with 2 to 16 allpass stages feedback LFO shapes envelope sweep notch spread and stereo spread", category: "Effect/Time/Phase");
)
