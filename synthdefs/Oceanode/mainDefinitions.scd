//Make shure you have OceanodeParameter pseudo-Ugen in user extensions folder
Platform.userExtensionDir;
//You should have a class containing the file oceanodeParameter.sc with the following contents:

/*
OceanodeParameter {
	*ar {arg name, default, size, min, max, units;
		^Select.ar(
			(name ++ "_sel").asSymbol.kr(0),
			[
				K2A.ar(name.asSymbol.kr(default!size, spec: ControlSpec(min, max, default: default, units: "a"++units))),
				(name ++ "_ar").asSymbol.ar(default!size);
			]
		)
	}

	*kr {arg name, default, size, min, max, units;
		^name.asSymbol.kr(default!size, spec: ControlSpec(min, max, default: default, units: units));
	}
}

OceanodeParameterLag {
	*ar {arg name, default, size, min, max, units, lagtime = 0, fixedLag = false;
		^Select.ar(
			(name ++ "_sel").asSymbol.kr(0),
			[
				K2A.ar(name.asSymbol.kr(default!size, lag: lagtime, fixedLag: fixedLag, spec: ControlSpec(min, max, default: default, units: "a"++units))),
				(name ++ "_ar").asSymbol.ar(default!size);
			]
		)
	}

	*kr {arg name, default, size, min, max, units, lagtime = 0, fixedLag = false;
		^name.asSymbol.kr(default!size, lag: lagtime, fixedLag: fixedLag, spec: ControlSpec(min, max, default: default, units: units));
	}
}

OceanodeParameterDropdown {
	*ar {arg name, default, size, options;
		^Select.ar(
			(name ++ "_sel").asSymbol.kr(0),
			[
				K2A.ar(name.asSymbol.kr(default!size, spec: ControlSpec(default: default, units: "ad:"++options))),
				(name ++ "_ar").asSymbol.ar(default!size);
			]
		)
	}
	*kr {arg name, default, size, options;
		^name.asSymbol.kr(default!size, spec: ControlSpec(default: default, units: "d:"++options));
	}
}

OceanodeParameterFloatDropdown {
	*ar {arg name, default, size, options;
		^Select.ar(
			(name ++ "_sel").asSymbol.kr(0),
			[
				K2A.ar(name.asSymbol.kr(default!size, spec: ControlSpec(default: default, units: "adf:"++options))),
				(name ++ "_ar").asSymbol.ar(default!size);
			]
		)
	}
	*kr {arg name, default, size, options;
		^name.asSymbol.kr(default!size, spec: ControlSpec(default: default, units: "df:"++options));
	}
}


OceanodeInput{
	*kr {arg name;
		^name.asSymbol.kr(0, spec: ControlSpec(units: "input"));
	}
}

OceanodeOutput{
	*kr {arg name;
		^name.asSymbol.kr(0, spec: ControlSpec(units: "output"));
	}
}

OceanodeBuffer{
  *kr {arg name, default = -1;
    ^name.asSymbol.kr(default, spec: ControlSpec(units: "buffer"));
  }
}

OceanodeInternalBuffer{
	*kr {arg name;
		^name.asSymbol.kr(0, spec: ControlSpec(units: "internalbuffer"));
	}
}
*/

//Default params
d = thisProcess.nowExecutingPath.dirname +/+ "/CompiledSynthdefs";
~maxVoices = 16;

//Helper funtion to create at once a number of synths from 1 to maxVoices
(
// A variable can name the value a new node starts with (variableDefaults:
// [64]); without one it starts at 1. Stored in the metadata as "64:8", ""
// when no variable has a default. Oceanode reads it for the node's parameter,
// so a preset saved before the synth had the variable opens at that value.
~variableDefaultsString = {|variables, variableDefaults|
	if((variables ? []).size == 0 or: { (variableDefaults ? []).size == 0 }) { "" } {
		(variables ? []).collect { |v, i| ((variableDefaults ? [])[i] ? 1).asInteger.asString }.join(":")
	}
};

// The values a new node starts its variables with: the defaults, inside 1..dimension
~variableStartValues = {|variables, variableDimensions, variableDefaults|
	(variables ? []).collect { |v, i|
		((variableDefaults ? [])[i] ? 1).asInteger.clip(1, ((variableDimensions ? [])[i] ? 1).asInteger.max(1))
	}
};

~synthCreator = {|name, func, description = "", category = "", variables, variableDimensions, variableDefaults|
	var createSynths, variableNames, variableDimensionString, placeholderArgs;
	("Writing Synth " ++ name ++ " --------------------------").postln;
	File.mkdir(d ++ "/" ++ name);
	description = description.replace(" ", "_");
	description = description.replace(",", "|");
	if(variables.size == 0){
		variableNames = "";
		variableDimensionString = "";
	}{
		variableNames = variables.join(":");
		variableDimensionString = variableDimensions.collect(_.asString).join(":");
	};
	//Create first synth for metadata.
	placeholderArgs = ~variableStartValues.(variables, variableDimensions, variableDefaults);
	SynthDef.new(name, {
			var sig = SynthDef.wrap(func, prependArgs: [1, placeholderArgs]);
	}, metadata: (name: name, type: "source", description: description, category: category, variables: variableNames, variableDimensions: variableDimensionString, variableDefaults: ~variableDefaultsString.(variables, variableDefaults))).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d ++ "/" ++ name);

	 // Recursive function to handle variable number of variables
    createSynths = { |n, vars, varDim, args|
		var synthdefName = name ++ (n).asSymbol;
        if (args.size == vars.size) {
            // Base case: No more variables to process
			if(args.size > 0){
				(1..args.size).do{|a|
					synthdefName = synthdefName ++ "_" ++ (args[a-1]).asSymbol;
				};
			}{};
		    synthdefName.postln;
            SynthDef.new(synthdefName, {
                var sig = SynthDef.wrap(func, prependArgs: [n, args]);
            }).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d ++ "/" ++ name, mdPlugin: AbstractMDPlugin); //AbstractMDPlugin to disable metadata
			args = [];
		}{
            // Recursive case: Process current variable and call next
			args = args.add(1);
			(1..varDim[args.size-1]).do { |varValue|
                // Recurse to handle the next variable
				args[args.size-1] = varValue;
				createSynths.(n, vars, varDim, args);
            };
			args = args.removeAt(args.size-1);
        };
    };

    // Create synths for each voice number
    (1..~maxVoices).do { |n|
        createSynths.(n, variables, variableDimensions);
    };
	"Writing finished".postln;
};
);

////////////////////////////////////////////////////////////////////

~maxVoices = 1;
// Helper function to create a single synth with maxVoices
(
~synthCreator = {|name, func, description = "", category = "", variables, variableDimensions, variableDefaults|
    var createSynth, variableNames, variableDimensionString, placeholderArgs;

    ("Writing Single Synth " ++ name ++ " with " ++ ~maxVoices ++ " voices --------------------------").postln;
    File.mkdir(d ++ "/" ++ name);

    description = description.replace(" ", "_");
    description = description.replace(",", "|");

    if(variables.size == 0){
        variableNames = "";
        variableDimensionString = "";
    }{
        variableNames = variables.join(":");
        variableDimensionString = variableDimensions.collect(_.asString).join(":");
    };

    // Create placeholder args for metadata
    placeholderArgs = ~variableStartValues.(variables, variableDimensions, variableDefaults);

    // Create metadata synth
    SynthDef.new(name, {
        var sig = SynthDef.wrap(func, prependArgs: [~maxVoices, placeholderArgs]);
    }, metadata: (
        name: name,
        type: "source",
        description: description,
        category: category,
        variables: variableNames,
        variableDimensions: variableDimensionString,
        variableDefaults: ~variableDefaultsString.(variables, variableDefaults)
    )).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d ++ "/" ++ name);

    // Function to create a single synth with variable combinations
    createSynth = { |n, vars, varDim, args|
        var synthdefName = name ++ (n).asSymbol;

        if (args.size == vars.size) {
            // Base case: No more variables to process
            if(args.size > 0){
                (1..args.size).do{|a|
                    synthdefName = synthdefName ++ "_" ++ (args[a-1]).asSymbol;
                };
            };

            synthdefName.postln;
            SynthDef.new(synthdefName, {
                var sig = SynthDef.wrap(func, prependArgs: [n, args]);
            }).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d ++ "/" ++ name, mdPlugin: AbstractMDPlugin); // AbstractMDPlugin to disable metadata
            args = [];
        }{
            // Recursive case: Process current variable and call next
            args = args.add(1);
            (1..varDim[args.size-1]).do { |varValue|
                // Recurse to handle the next variable
                args[args.size-1] = varValue;
                createSynth.(n, vars, varDim, args);
            };
            args = args.removeAt(args.size-1);
        };
    };

    // Create only one synth with the specified number of voices from global maxVoices
    createSynth.(~maxVoices, variables, variableDimensions);

    "Writing finished".postln;
};
);




//////////////////////////////////////


~numChans = [1, 2, 4, 6, 21, 126];
~numChans = [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,20,21,24,25,30,32,40];

(
~synthCreator = {|name, func, description = "", category = "", variables, variableDimensions, variableDefaults|
    var createSynths, variableNames, variableDimensionString, placeholderArgs, channelsToCreate;


    channelsToCreate = ~numChans;


    ("Writing Synth " ++ name ++ " for channels: " ++ channelsToCreate ++ " --------------------------").postln;
    File.mkdir(d ++ "/" ++ name);
    description = description.replace(" ", "_");
    description = description.replace(",", "|");
    if(variables.size == 0){
        variableNames = "";
        variableDimensionString = "";
    }{
        variableNames = variables.join(":");
        variableDimensionString = variableDimensions.collect(_.asString).join(":");
    };
    //Create first synth for metadata.
    placeholderArgs = ~variableStartValues.(variables, variableDimensions, variableDefaults);
    SynthDef.new(name, {
            var sig = SynthDef.wrap(func, prependArgs: [1, placeholderArgs]);
    }, metadata: (name: name, type: "source", description: description, category: category, variables: variableNames, variableDimensions: variableDimensionString, variableDefaults: ~variableDefaultsString.(variables, variableDefaults))).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d ++ "/" ++ name);

     // Recursive function to handle variable number of variables
    createSynths = { |n, vars, varDim, args|
        var synthdefName = name ++ (n).asSymbol;
        if (args.size == vars.size) {
            // Base case: No more variables to process
            if(args.size > 0){
                (1..args.size).do{|a|
                    synthdefName = synthdefName ++ "_" ++ (args[a-1]).asSymbol;
                };
            }{};
            synthdefName.postln;
            SynthDef.new(synthdefName, {
                var sig = SynthDef.wrap(func, prependArgs: [n, args]);
            }).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d ++ "/" ++ name, mdPlugin: AbstractMDPlugin); //AbstractMDPlugin to disable metadata
            args = [];
        }{
            // Recursive case: Process current variable and call next
            args = args.add(1);
            (1..varDim[args.size-1]).do { |varValue|
                // Recurse to handle the next variable
                args[args.size-1] = varValue;
                createSynths.(n, vars, varDim, args);
            };
            args = args.removeAt(args.size-1);
        };
    };

    // Create synths for each specified channel number
    channelsToCreate.do { |n|
        createSynths.(n, variables, variableDimensions);
    };
    "Writing finished".postln;
};
);

///////
// Modified synthCreator that preserves metadata
(
~synthCreatorWithMetadata = {|name, func, description = "", category = "", variables, variableDimensions, variableDefaults|
    var createSynths, variableNames, variableDimensionString, placeholderArgs;
    ("Writing Synth " ++ name ++ " --------------------------").postln;
    File.mkdir(d ++ "/" ++ name);
    description = description.replace(" ", "_");
    description = description.replace(",", "|");
    if(variables.size == 0){
        variableNames = "";
        variableDimensionString = "";
    }{
        variableNames = variables.join(":");
        variableDimensionString = variableDimensions.collect(_.asString).join(":");
    };
    //Create first synth for metadata.
    placeholderArgs = ~variableStartValues.(variables, variableDimensions, variableDefaults);
    SynthDef.new(name, {
        var sig = SynthDef.wrap(func, prependArgs: [1, placeholderArgs]);
    }, metadata: (name: name, type: "source", description: description, category: category, variables: variableNames, variableDimensions: variableDimensionString, variableDefaults: ~variableDefaultsString.(variables, variableDefaults))).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d ++ "/" ++ name);

    // Recursive function to handle variable number of variables
    createSynths = { |n, vars, varDim, args|
        var synthdefName = name ++ (n).asSymbol;
        if (args.size == vars.size) {
            // Base case: No more variables to process
            if(args.size > 0){
                (1..args.size).do{|a|
                    synthdefName = synthdefName ++ "_" ++ (args[a-1]).asSymbol;
                };
            }{};
            synthdefName.postln;
            SynthDef.new(synthdefName, {
                var sig = SynthDef.wrap(func, prependArgs: [n, args]);
            }).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d ++ "/" ++ name); // REMOVED mdPlugin: AbstractMDPlugin
            args = [];
        }{
            // Recursive case: Process current variable and call next
            args = args.add(1);
            (1..varDim[args.size-1]).do { |varValue|
                // Recurse to handle the next variable
                args[args.size-1] = varValue;
                createSynths.(n, vars, varDim, args);
            };
            args = args.removeAt(args.size-1);
        };
    };

    // Create synths for each voice number
    (1..~maxVoices).do { |n|
        createSynths.(n, variables, variableDimensions);
    };
    "Writing finished".postln;
};
);


////////////////////////////////////////////////////////////////////

// Helper to create one exact channel-count / variable combination.
//
// Example:
//     ~useExactSynthCreator.(78, [6]);
//     "/path/to/panaz.scd".load;
//
// This writes only PanAz78_6.scsyndef. It deliberately does not write the
// unnumbered metadata SynthDef, so existing model metadata is left untouched.
(
~synthCreatorExact = {|name, func, description = "", category = "", variables, variableDimensions, variableDefaults|
    var variableNames = variables ? [];
    var dimensions = variableDimensions ? [];
    var args = ~exactVariableValues ? [];
    var synthdefName;

    if(~exactNumChannels.isNil || { ~exactNumChannels.asInteger < 1 }) {
        Error("~exactNumChannels must be an integer greater than zero").throw;
    };

    if(dimensions.size != variableNames.size) {
        Error(
            "SynthDef % declares % variables but % variable dimensions"
            .format(name, variableNames.size, dimensions.size)
        ).throw;
    };

    if(args.size != variableNames.size) {
        Error(
            "SynthDef % expects % variable values but received %"
            .format(name, variableNames.size, args.size)
        ).throw;
    };

    args.do { |value, index|
        if((value.asInteger < 1) || { value.asInteger > dimensions[index].asInteger }) {
            Error(
                "SynthDef % variable % value % is outside 1..%"
                .format(name, variableNames[index], value, dimensions[index])
            ).throw;
        };
    };

    synthdefName = name ++ (~exactNumChannels.asInteger).asSymbol;
    args.do { |value|
        synthdefName = synthdefName ++ "_" ++ (value.asInteger).asSymbol;
    };
    // A single-type build (OceanodeTypeBuild): "@type3"
    synthdefName = synthdefName ++ (~exactNameSuffix ? "");

    File.mkdir(d +/+ name);
    ("Writing exact SynthDef " ++ synthdefName).postln;

    SynthDef.new(synthdefName, {
        var sig = SynthDef.wrap(
            func,
            prependArgs: [~exactNumChannels.asInteger, args.collect(_.asInteger)]
        );
    }).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d +/+ name, mdPlugin: AbstractMDPlugin);

    ("Writing exact SynthDef finished").postln;
};

// Helper used by Oceanode's "Sync with SynthDefs Git": the metadata SynthDef
// plus the given builds, each a channel count and its variable values (empty:
// every variable at its default, what a new node asks for). Other builds are
// compiled on demand. The metadata SynthDef is built with the same values, so
// the ranges and defaults of its controls are those of a new node.
//
//     ~useSyncSynthCreator.([[1, []], [2, []]]);
//     "/path/to/lpf.scd".load;       // LPF, LPF1, LPF2
~synthCreatorSync = {|name, func, description = "", category = "", variables, variableDimensions, variableDefaults|
    var variableNames = variables ? [];
    // what a new node asks for: each variable at its default (1 if it has none)
    var defaultArgs = ~variableStartValues.(variableNames, variableDimensions, variableDefaults);
    var placeholderArgs = defaultArgs;
    File.mkdir(d +/+ name);
    description = description.replace(" ", "_");
    description = description.replace(",", "|");
    SynthDef.new(name, {
        var sig = SynthDef.wrap(func, prependArgs: [1, placeholderArgs]);
    }, metadata: (
        name: name,
        type: "source",
        description: description,
        category: category,
        variables: variableNames.join(":"),
        variableDimensions: (variableDimensions ? []).collect(_.asString).join(":"),
        variableDefaults: ~variableDefaultsString.(variableNames, variableDefaults)
    )).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d +/+ name);
    ~syncBuilds.do { |build|
        var n = build[0].asInteger;
        var values = if(build[1].size == variableNames.size) { build[1].collect(_.asInteger) } { defaultArgs };
        var synthdefName = name ++ n.asSymbol;
        values.do { |value| synthdefName = synthdefName ++ "_" ++ value.asSymbol };
        SynthDef.new(synthdefName, {
            var sig = SynthDef.wrap(func, prependArgs: [n, values]);
        }).perform(if(SynthDef.findRespondingMethodFor(\oceanodeShare).notNil) { \oceanodeShare } { \yourself }).writeDefFile(d +/+ name, mdPlugin: AbstractMDPlugin);
    };
    ~syncBuilt = (~syncBuilt ? 0) + 1;
};

~useSyncSynthCreator = {|builds|
    ~syncBuilds = builds;
    ~synthCreator = ~synthCreatorSync;
};

~useExactSynthCreator = {|numChannels, variableValues = #[]|
    if(numChannels.asInteger < 1) {
        Error("Exact SynthDef channel count must be greater than zero").throw;
    };

    ~exactNumChannels = numChannels.asInteger;
    ~exactVariableValues = variableValues.collect(_.asInteger);
    ~synthCreator = ~synthCreatorExact;
};
);
