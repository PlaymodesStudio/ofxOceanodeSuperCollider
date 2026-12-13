(
~synthCreator.value("MiPlaits", {|n|
	var pitch, engine, harm, timbre, morph, gate, on, vel, lpgMode, decay, colour;
	var fmMod, timbMod, morphMod, aux, amp, sig;

	pitch = OceanodeParameterLag.ar(\pitch, 60, n, 0, 127, "vf", 1/30, true);
	engine = OceanodeParameterDropdown.ar(\engine, 0, n,
		"VirtualAnalog:Waveshaping:FM:Grain:Additive:Wavetable:Chord:Speech:Swarm:Noise:Particle:String:Modal:BassDrum:SnareDrum:HiHat");
	harm = OceanodeParameterLag.ar(\harm, 0.3, n, 0, 1, "vf", 1/30, true);
	timbre = OceanodeParameterLag.ar(\timbre, 0.5, n, 0, 1, "vf", 1/30, true);
	morph = OceanodeParameterLag.ar(\morph, 0.5, n, 0, 1, "vf", 1/30, true);
	// The gate is a level: how loud the note is
	gate = OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf").asArray.collect { |g| OceanodeLevelGate.ar(g) }.flop;
	on = gate[0];
	vel = gate[1];
	// Plaits' own LPG strike only works with its Level input unpatched, which a
	// SynthDef control never is: the envelope that opens the LPG is made here.
	// Strike: decays on every note. Gate: open while the gate is. Drone: always open.
	lpgMode = OceanodeParameterDropdown.kr(\lpgmode, 0, n, "Strike:Gate:Drone");
	decay = OceanodeParameterLag.ar(\decay, 0.5, n, 0, 1, "vf", 1/30, true);
	colour = OceanodeParameterLag.ar(\lpgcolour, 0.5, n, 0, 1, "vf", 1/30, true);
	fmMod = OceanodeParameterLag.ar(\fmmod, 0, n, -1, 1, "vf", 1/30, true);
	timbMod = OceanodeParameterLag.ar(\timbmod, 0, n, -1, 1, "vf", 1/30, true);
	morphMod = OceanodeParameterLag.ar(\morphmod, 0, n, -1, 1, "vf", 1/30, true);
	// 0 = the main output, 1 = the aux output (a variant of the main one)
	aux = OceanodeParameterLag.ar(\aux, 0, n, 0, 1, "vf", 1/30, true);
	amp = OceanodeParameterLag.ar(\amp, 0.5, n, 0, 1, "vf", 1/30, true);

	sig = n.collect { |c|
		var time = A2K.kr(decay[c]).linexp(0, 1, 0.05, 8);
		var strike = EnvGen.ar(Env.perc(0.002, time, curve: -6), on[c]);
		var held = EnvGen.ar(Env.asr(0.002, 1, time, -6), on[c]);
		var level = Select.ar(lpgMode[c], [strike * vel[c], held * vel[c], DC.ar(1)]);
		var o = MiPlaits.ar(pitch[c], engine[c], harm[c], timbre[c], morph[c],
			trigger: on[c], level: level, fm_mod: fmMod[c], timb_mod: timbMod[c],
			morph_mod: morphMod[c], decay: decay[c], lpg_colour: colour[c]);
		(o[0] * (1 - aux[c])) + (o[1] * aux[c])
	};
	sig = sig * amp.lincurve(0, 1, 0, 1, 4);

	OceanodeVoice.mark(velocity: false);   // it takes the gate's level itself
	Out.ar(OceanodeOutput.kr(\out), sig);
}, description: "Mutable Instruments Plaits macro oscillator: 16 engines, low-pass gate struck, held or open", category: "Source/Mutable");
)
