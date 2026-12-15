(
// Multiband distortion with as many bands as its Bands variable says (1..32,
// 3 unless set). The bands lie between lowfreq and highfreq, evenly in
// pitch: with 3 they are below lowfreq, between the two, above highfreq. With
// 3 bands of one curve it gives the same samples as MultibandDistortion
// (Tanh) and MultibandHardClip (Hard clip). It does not match
// MultibandSineShaper (which, for one, has no DC filter on its input).
//   type   per band: 0 Tanh, 1 Hard clip (at clip), 2 Sine
//   drive, clip, gain   one value per band, lowest band first
// The other controls are per channel. A band's value is the same on every
// channel (the three-band synths have named controls per channel instead).
~synthCreator.value("MultibandDistortionBank", {|n, variables|
	var numBands = variables[0];
	var lowFreq, highFreq, types, drives, clips, gains, dryWet, masterLevel;
	var signals, drySignal, rest, bands, mixedSignal, finalSignal, crossovers;

	lowFreq = OceanodeParameter.ar(\lowfreq, 300, n, 20, 2000, "vf");
	highFreq = OceanodeParameter.ar(\highfreq, 3200, n, 1000, 10000, "vf");
	types = OceanodeParameter.kr(\type, 0, numBands, 0, 2, "vi").asArray;
	drives = OceanodeParameter.ar(\drive, 1, numBands, 0, 10, "vf").asArray;
	clips = OceanodeParameter.ar(\clip, 0.8, numBands, 0.01, 1, "vf").asArray;
	gains = OceanodeParameter.ar(\gain, 1, numBands, 0, 2, "vf").asArray;
	dryWet = OceanodeParameter.ar(\mix, 0.5, n, 0, 1, "vf");
	masterLevel = OceanodeParameter.ar(\level, 1, n, 0, 1, "vf").lincurve(0, 1, 0, 1, 4);

	signals = In.ar(OceanodeInput.kr(\in), n);
	signals = LeakDC.ar(signals);
	drySignal = signals;

	// Bands - 1 crossovers from lowfreq to highfreq (2 bands: lowfreq alone)
	crossovers = (numBands - 1).collect { |k|
		if(numBands <= 2) { lowFreq } {
			if(k == 0) { lowFreq } {
				if(k == (numBands - 2)) { highFreq } { lowFreq * ((highFreq / lowFreq) ** (k / (numBands - 2))) }
			}
		}
	};

	// Each band is what a 4-pole low-pass takes from what the bands below left
	rest = signals;
	bands = (numBands - 1).collect { |k|
		var band = LPF.ar(LPF.ar(rest, crossovers[k]), crossovers[k]);
		rest = rest - band;
		band
	};
	bands = bands.add(rest);

	bands = bands.collect { |band, b|
		var driven = band * drives[b];
		Select.ar(K2A.ar(types[b]), [driven.tanh, driven.clip2(clips[b]), driven.sin]) * gains[b]
	};
	mixedSignal = Mix.new(bands);

	finalSignal = XFade2.ar(drySignal, mixedSignal, dryWet * 2 - 1);
	finalSignal = finalSignal * masterLevel;
	Out.ar(OceanodeOutput.kr(\out), finalSignal);
}, description: "Multiband distortion with any number of bands and a curve drive and gain per band", category: "Effect/Distortion", variables: ["Bands"], variableDimensions: [32], variableDefaults: [3]);
)
