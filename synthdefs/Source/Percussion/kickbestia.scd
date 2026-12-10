(
~synthCreator.value("KickBestia", {|numChannels, variables|
	var voice = OceanodeVoice(numChannels, variables), n = voice.n;
	var body, bodyfreq, bodyamp, gate, pitch, curvp, curva, pdec, adec, tune, harm, amp;
	
	// Parameters with appropriate ranges
	gate = voice.gate(OceanodeParameter.ar(\gate, 0, n, 0, 1, "vf"), true);
	pitch = OceanodeParameterLag.ar(\pitch, 36, n, 24, 60, "vf", 1/30, true).midicps;
	curvp = OceanodeParameter.kr(\pitchcurve, -4, n, -20, 0, "vf");
	curva = OceanodeParameter.kr(\ampcurve, -4, n, -20, 0, "vf");
	pdec = OceanodeParameter.ar(\pitchdecay, 4, n, 0.1, 8, "vf");
	adec = OceanodeParameter.ar(\ampdecay, 4, n, 0.1, 8, "vf");
	tune = OceanodeParameter.kr(\hitune, 300, n, 100, 5000, "vf");
	harm = OceanodeParameter.ar(\harmonics, 40, n, 1, 100, "vf");
	amp = OceanodeParameter.ar(\amp, 1, n, 0, 1, "vf").lincurve(0, 1, 0, 1, 4);
	
	// Frequency and amplitude envelopes - using multichannel expansion
	// The two envelopes get control-rate copies of the decay times. Given the
	// audio-rate ones they read them again after their own output had been
	// written over them: the first hit after the synth was made was silent
	// and every later one a short blip, whatever the decays said. Every build
	// did that until 2026-12-10 (the user chose to put it right in the fixed
	// slots too, so old presets now play the kick their settings describe).
	pdec = A2K.kr(pdec); adec = A2K.kr(adec);
	bodyfreq = EnvGen.ar(Env([0, tune, pitch], [0, pdec], curve: curvp), gate);
	bodyamp = EnvGen.ar(Env([0, 1, 0], [0, adec], curve: curva), gate);
	
	// Sound generation with multichannel expansion
	body = LFTri.ar(bodyfreq) * harm * bodyamp;
	body = body.tanh * amp;
	
	// Output directly - no need for wrapExtend as multichannel expansion handles this
	Out.ar(OceanodeOutput.kr(\out), voice.out(body));
}, description: "Kick drum with triangle oscillator and harmonic control", category: "Source/Percussion", variables: ["Voice"], variableDimensions: [3]);
)