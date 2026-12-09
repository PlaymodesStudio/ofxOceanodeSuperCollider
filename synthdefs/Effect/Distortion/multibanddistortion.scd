(
~synthCreator.value("MultibandDistortion", {|n|
	var highFreq, lowFreq, masterLevel, dryWet, signals, drySignal, low, mid, high;
	var distortedLow, distortedMid, distortedHigh, mixedSignal, finalSignal;
	var lowDrive, midDrive, highDrive, lowGain, midGain, highGain;

	// Parameters
	lowFreq = OceanodeParameter.ar(\lowfreq, 300, n, 20, 2000, "vf");
	highFreq = OceanodeParameter.ar(\highfreq, 3200, n, 1000, 10000, "vf");
	
	// Drive controls
	lowDrive = OceanodeParameter.ar(\lowdrive, 1, n, 0, 10, "vf");
	midDrive = OceanodeParameter.ar(\middrive, 1, n, 0, 10, "vf");
	highDrive = OceanodeParameter.ar(\highdrive, 1, n, 0, 10, "vf");
	
	// Gain controls
	lowGain = OceanodeParameter.ar(\lowgain, 1, n, 0, 2, "vf");
	midGain = OceanodeParameter.ar(\midgain, 1, n, 0, 2, "vf");
	highGain = OceanodeParameter.ar(\highgain, 1, n, 0, 2, "vf");
	
	// Mix and level
	dryWet = OceanodeParameter.ar(\mix, 0.5, n, 0, 1, "vf");
	masterLevel = OceanodeParameter.ar(\level, 1, n, 0, 1, "vf").lincurve(0, 1, 0, 1, 4);

	// Input signal
	signals = In.ar(OceanodeInput.kr(\in), n);
	signals = LeakDC.ar(signals);
	drySignal = signals;

	// Splitting the signal into three bands
	low = LPF.ar(LPF.ar(signals, lowFreq), lowFreq);
	signals = signals - low;  // Remove the low frequencies
	mid = LPF.ar(LPF.ar(signals, highFreq), highFreq);
	high = signals - mid;  // What remains are the high frequencies

	// Drive each band into the tanh. (Until 2026-12-09 the drive multiplied the band AFTER the
	// tanh: it was a second gain and nothing distorted more. Quiet bands sound as before, since
	// tanh(x * drive) = x * drive for small x; loud ones now saturate at 1 instead of at drive.)
	distortedLow = (low * lowDrive).tanh;
	distortedMid = (mid * midDrive).tanh;
	distortedHigh = (high * highDrive).tanh;

	// Apply gain correction to each band
	distortedLow = distortedLow * lowGain;
	distortedMid = distortedMid * midGain;
	distortedHigh = distortedHigh * highGain;

	// Mix all distorted signals
	mixedSignal = Mix.new([distortedLow, distortedMid, distortedHigh]);

	// Dry/Wet Mix using XFade2
	finalSignal = XFade2.ar(drySignal, mixedSignal, dryWet * 2 - 1);

	// Apply master level
	finalSignal = finalSignal * masterLevel;

	// Output
	Out.ar(OceanodeOutput.kr(\out), finalSignal);
}, description: "Multiband distortion effect with tanh algorithm", category: "Effect/Distortion");
)