(
~synthCreator.value("ChannelMapper", {|n|
	var input, mapping, gaincomp, output, targets, valids;

	// Input audio
	input = In.ar(OceanodeInput.kr(\in), n);

	// Mapping parameter - default to sequential 1,2,3,4...
	mapping = OceanodeParameter.ar(\mapping, (1..n), 1, 0, n, "vi").flat; // one n-sized vector (size n made it n*n)

	// Gain compensation on/off
	gaincomp = OceanodeParameter.ar(\gaincomp, 1, n, 0, 1, "vi");

	// Per input, once: the target output channel (1-based mapping to 0-based)
	// and whether the mapping is valid. Indexed directly: a Select.ar with a
	// constant index per pair carried all n channels, and the builds grew as
	// n^4 (ChannelMapper40 was 190 MB, all loaded into every server).
	targets = n.collect { |i| (mapping[i] - 1).max(0).min(n-1) };
	valids = n.collect { |i| (mapping[i] >= 1) * (mapping[i] <= n) };

	output = Array.fill(n, { |outputIndex|
		// Does each input route to this output?
		var routes = n.collect { |i| ((targets[i] - outputIndex).abs < 0.5) * valids[i] };
		var channelSum = Mix.fill(n, { |i| input[i] * routes[i] });
		// Gain compensation: the number of inputs mapped to this output
		var inputCount = Mix(routes).max(1);
		Select.ar(gaincomp[outputIndex], [
			channelSum,              // No gain compensation
			channelSum / inputCount  // With gain compensation
		]);
	});

	// Output the mapped channels
	Out.ar(OceanodeOutput.kr(\out), output);

}, description: "Routes input channels to output channels with configurable mapping", category: "Routing");
)
