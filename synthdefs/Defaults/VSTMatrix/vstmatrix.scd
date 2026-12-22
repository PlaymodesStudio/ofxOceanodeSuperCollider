// SC VST, Matrix Mode: one plugin instance on a bus of any width.
//
// vstMatrix<N>_<P>s   N bus channels, P plugin channels as P/2 stereo buses
// vstMatrix<N>_<P>w   N bus channels, P plugin channels as one wide bus
// (N = 1..16, P = 2, 4 ... 16, the same count into the plugin and out of it)
//
// Three maps do what a DAW's pin connector does, row by row:
//   inMap   P x N   plugin input p  <- the bus channels
//   outMap  N x P   bus channel c   <- the plugin's outputs
//   thruMap N x N   bus channel c   <- the input bus channels (dry)
//
// scVST addresses the VSTPlugin UGen by its index in the SynthDef, which
// depends on N and P: this script also writes index.json (name -> index),
// installed beside the SynthDefs and read by scVST.
(
var dir, subDir, index = (), lines;
if(thisProcess.nowExecutingPath.notNil) {
    dir = thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs";
} {
    dir = Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs";
};
subDir = dir +/+ "vstmatrix";
File.mkdir(dir); File.mkdir(subDir);

(~vstMatrixBusChannels ? (1..16)).do { |n|
    (~vstMatrixPluginChannels ? (2, 4 .. 16)).do { |p|
        [\s, \w].do { |layout|
            var name = ("vstMatrix" ++ n ++ "_" ++ p ++ layout).asSymbol;
            var def = SynthDef(name, {
                arg in = 0, out = 0, mix = 1.0;
                var x = In.ar(in, n).asArray;
                var im = \inMap.kr(Array.fill(p * n, { |i| if(i.div(n) == (i % n)) { 1 } { 0 } })).asArray;
                var om = \outMap.kr(Array.fill(n * p, { |i| if(i.div(p) == (i % p)) { 1 } { 0 } })).asArray;
                var tm = \thruMap.kr(0 ! (n * n)).asArray;
                var pin = p.collect { |k| Mix(n.collect { |c| x[c] * im[(k * n) + c] }) };
                var plug = if(layout == \s) {
                    VSTPlugin.ar(Ref(pin.clump(2)), Ref(2 ! p.div(2)))
                } {
                    VSTPlugin.ar(Ref([pin]), Ref([p]))
                };
                var y;
                plug = plug.asArray.flat;
                y = n.collect { |c|
                    Mix(p.collect { |k| plug[k] * om[(c * p) + k] * mix }) +
                    Mix(n.collect { |k| x[k] * tm[(c * n) + k] })
                };
                Out.ar(out, y);
            });
            def.writeDefFile(subDir);
            index[name] = def.children.detectIndex { |u| u.isKindOf(VSTPlugin) };
        };
    };
};
lines = index.keys.asArray.sort.collect { |k| "  \"" ++ k ++ "\": " ++ index[k] };
File.use(subDir +/+ "index.json", "w", { |f| f.write("{\n" ++ lines.join(",\n") ++ "\n}\n") });
("VSTMATRIX_DONE " ++ index.size).postln;
)
