(
// Rebuilt on 2026-12-10 from the builds installed since March 2025 (the
// source that made them was lost; the file that stood here was a later,
// cut-down version: no noise attack control, a shorter pitch sweep, the noise
// twice as loud, and a snare that came out as a short blip). It compiles to
// those builds UGen for UGen.
~synthCreator.value("Snare", {|numChannels, variables|
	var voice = OceanodeVoice(numChannels, variables), n = voice.n;
	var pop, popAmp, popFreq, noise, noiseAmp, snd;
	var gate, hif, hirel, hiatt, poprel, poplevel, noiselevel, poppitch, pophi, amp;

	gate = voice.gate(OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf"), true);
	hif = OceanodeParameter.ar(\hifreq, 2810, n, 1000, 5000, "vf");
	hirel = OceanodeParameter.ar(\hirel, 0.725, n, 0.1, 2, "vf");
	hiatt = OceanodeParameter.ar(\hiatt, 0.01, n, 0.0001, 2, "vf");

	// the snares: filtered noise
	noiseAmp = EnvGen.ar(Env.perc(hiatt, hirel), gate);

	// the pop: a sine that falls from pophi to the drum's pitch
	poprel = OceanodeParameter.ar(\poprel, 0.11, n, 0.01, 1, "vf");
	popAmp = EnvGen.ar(Env.perc(0.001, poprel), gate) * OceanodeParameter.ar(\poplevel, 0.7, n, 0, 1, "vf");
	noiselevel = OceanodeParameter.ar(\noiselevel, 1, n, 0, 2, "vf");
	poppitch = OceanodeParameter.ar(\poppitch, 58, n, 24, 96, "vf").midicps;
	pophi = OceanodeParameter.ar(\pophi, 3261, n, 1000, 5000, "vf");
	popFreq = EnvGen.ar(Env([pophi, 410, poppitch, poppitch], [0.005, 0.01, poprel], [\exp, \exp, \lin]), gate);
	pop = SinOsc.ar(popFreq) * popAmp;

	amp = OceanodeParameter.ar(\amp, 1, n, 0, 1, "vf").lincurve(0, 1, 0, 1, 4);

	noise = BPF.ar(WhiteNoise.ar * 0.5, hif, 1.6) * noiseAmp;
	noise = noise * noiselevel;

	snd = (pop + noise) * amp;

	Out.ar(OceanodeOutput.kr(\out), voice.out(snd));
}, description: "Snare drum with pop transient and filtered noise", category: "Source/Percussion", variables: ["Voice"], variableDimensions: [3]);
)
