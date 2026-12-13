(
~synthCreator.value("MiBraids", {|n|
	var pitch, model, timbre, color, gate, on, vel, envMode, attack, decay;
	var decim, bits, shaper, amp, sig;

	pitch = OceanodeParameterLag.ar(\pitch, 60, n, 0, 127, "vf", 1/30, true);
	model = OceanodeParameterDropdown.ar(\model, 0, n,
		"CSaw:Morph:SawSquare:SineTriangle:Buzz:SquareSub:SawSub:SquareSync:SawSync:TripleSaw:TripleSquare:TripleTriangle:TripleSine:TripleRingMod:SawSwarm:SawComb:Toy:FilterLP:FilterPK:FilterBP:FilterHP:Vosim:Vowel:VowelFof:Harmonics:FM:FeedbackFM:ChaoticFM:Plucked:Bowed:Blown:Fluted:StruckBell:StruckDrum:Kick:Cymbal:Snare:Wavetables:WaveMap:WaveLine:WaveParaphonic:FilteredNoise:TwinPeaksNoise:ClockedNoise:GranularCloud:ParticleNoise:DigitalModulation:QuestionMark");
	timbre = OceanodeParameterLag.ar(\timbre, 0.5, n, 0, 1, "vf", 1/30, true);
	color = OceanodeParameterLag.ar(\color, 0.5, n, 0, 1, "vf", 1/30, true);
	// The gate is a level: how loud the note is. A rise also excites the
	// physical models (Plucked, Bowed, StruckBell, Kick...) and resets the oscillators.
	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf").asArray.collect { |g| OceanodeLevelGate.ar(g) }.flop;
	on = gate[0];
	vel = gate[1];
	// Braids has no envelope of its own. Strike: decays on every note.
	// Gate: open while the gate is. Drone: always open.
	envMode = OceanodeParameterDropdown.kr(\envmode, 0, n, "Strike:Gate:Drone");
	attack = OceanodeParameterLag.kr(\attack, 0.002, n, 0.001, 4, "vf", 1/30, true);
	decay = OceanodeParameterLag.kr(\decay, 0.5, n, 0.01, 10, "vf", 1/30, true);
	// Lo-fi: sample-rate decimation (1 = none) and bit reduction
	decim = OceanodeParameter.ar(\decim, 1, n, 1, 32, "vi");
	bits = OceanodeParameterDropdown.ar(\bits, 0, n, "16bit:12bit:8bit:5bit:4bit:3bit:2bit");
	shaper = OceanodeParameterLag.ar(\shaper, 0, n, 0, 1, "vf", 1/30, true);
	amp = OceanodeParameterLag.ar(\amp, 0.5, n, 0, 1, "vf", 1/30, true);

	sig = n.collect { |c|
		var strike = EnvGen.ar(Env.perc(attack[c], decay[c], curve: -4), on[c]);
		var held = EnvGen.ar(Env.asr(attack[c], 1, decay[c], -4), on[c]);
		var env = Select.ar(envMode[c], [strike * vel[c], held * vel[c], DC.ar(1)]);
		// resamp 2: runs at the server's rate with decimation, bit reduction and waveshaping active
		MiBraids.ar(pitch[c], timbre[c], color[c], model[c], on[c],
			resamp: 2, decim: decim[c], bits: bits[c], ws: shaper[c]) * env
	};
	sig = sig * amp.lincurve(0, 1, 0, 1, 4) * 0.5;

	OceanodeVoice.mark(velocity: false);   // it takes the gate's level itself
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments Braids macro oscillator: 48 models, with an envelope and lo-fi controls", category: "Source/Mutable");
)
