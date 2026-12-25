(
var dir = "/private/tmp/claude-501/s/082639364471/scratchpad/p25r/defs";
SynthDef(\p25I8, { |out=0| Out.ar(out, VSTPlugin.ar(nil, 8)) }).writeDefFile(dir);
SynthDef(\p25I2, { |out=0| Out.ar(out, VSTPlugin.ar(nil, 2)) }).writeDefFile(dir);
"DONE".postln; 0.exit;
)
