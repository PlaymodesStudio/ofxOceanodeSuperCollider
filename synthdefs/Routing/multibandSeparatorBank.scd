(
// Splits the input into as many frequency bands as its Bands variable says
// (1..32, 3 unless set), all on one output: the channels of band 1 (the
// lowest), then those of band 2, and so on (Bands x N Chan channels, the
// first 128 of them; pick them apart with a channel router). The bands lie between lowfreq and
// highfreq, evenly in pitch. With 3 bands they are MultibandSeparator's low,
// mid and high (the same samples); `level` has one value per band.
~synthCreator.value("MultibandSeparatorBank", {|n, variables|
	var numBands = variables[0];
	var input, lowFreq, highFreq, levels, crossovers, bands;

	input = In.ar(OceanodeInput.kr(\in), n);
	input = LeakDC.ar(input);

	lowFreq = OceanodeParameterLag.ar(\lowfreq, 300, n, 20, 1000, "vf", 1/30, true);
	highFreq = OceanodeParameterLag.ar(\highfreq, 3200, n, 1000, 8000, "vf", 1/30, true);
	levels = OceanodeParameterLag.ar(\level, 1, numBands, 0, 1, "vf", 1/30, true).asArray;

	crossovers = (numBands - 1).collect { |k|
		if(numBands <= 2) { lowFreq } {
			if(k == 0) { lowFreq } {
				if(k == (numBands - 2)) { highFreq } { lowFreq * ((highFreq / lowFreq) ** (k / (numBands - 2))) }
			}
		}
	};

	// Each band: 4-pole high-pass at the crossover below it, 4-pole low-pass at the one above
	bands = numBands.collect { |b|
		var band = input;
		if(b > 0) { band = HPF.ar(HPF.ar(band, crossovers[b - 1]), crossovers[b - 1]) };
		if(b < (numBands - 1)) { band = LPF.ar(LPF.ar(band, crossovers[b]), crossovers[b]) };
		band.asArray * levels[b]
	};

	// An output port carries 128 channels at most: what is past that is left out
	Out.ar(OceanodeOutput.kr(\out), bands.flat.keep(128));
}, description: "Separates audio into any number of frequency bands on one output", category: "Routing", variables: ["Bands"], variableDimensions: [32], variableDefaults: [3]);
)
