(
// VSTPlugin host SynthDefs for the offline rig (nrtlib.IDX: the VSTPlugin UGen is UGen 1 in each)
var d="/private/tmp/claude-501/s/082639364471/scratchpad/prism/nrt/defs";
SynthDef(\sgdI2,{|out=0| Out.ar(out, VSTPlugin.ar(nil,2)) }).writeDefFile(d);
"DONE".postln;
0.exit;
)
