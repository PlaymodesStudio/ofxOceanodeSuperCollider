(
~synthCreator.value("Delay", {|n|
	var input, output, delayms, delaytime, mix;
	
	// Parameters
	delayms = OceanodeTime.ar(\delayms, 0, n, 0, 1000, "vf", scale: 1000);
	mix = OceanodeParameter.ar(\mix, 0.5, n, 0, 1, "vf");
	
	// Convert milliseconds to seconds
	delaytime = delayms / 1000;
	
	// Input processing
	input = In.ar(OceanodeInput.kr(\in), n);
	
	// Apply delay
	output = DelayC.ar(input, 1, delaytime); // max = parameter max (1000 ms). 24 s per channel exhausted the server real-time memory
	
	// Mix dry and wet signals
	output = XFade2.ar(input, output, mix * 2 - 1);
	
	// Output
	Out.ar(OceanodeOutput.kr(\out), output);
}, description: "Simple delay effect with variable delay time", category: "Effect/Time/Delay", variables: [], variableDimensions: []);
)