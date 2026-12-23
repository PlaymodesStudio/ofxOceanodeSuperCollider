// The output synth every server runs (scOutput, serverManager): 128 channels,
// optional stereo mix of the first `stereomixsize` channels, soft start.
// Older and alternative versions: WIP/Core/outputVariants.scd.
(
if(thisProcess.nowExecutingPath.notNil) {
    d = thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs";
} {
    d = Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs";
};
File.mkdir(d);

SynthDef.new(\output, {
    arg in = 0, out=0;
    var sig;
    var size = max(2, \stereomixsize.kr(2));
    var level = 1 * size.reciprocal.sqrt;
    var positions = Array.fill(128, { |i|
        Select.kr(
            i < size,
            [0, LinLin.kr(i, 0, size-1, -1, 1)]
        )
    });
    // Mask to keep channels >= size out of the stereo mix (they would land in
    // the centre). Multichannel mode passes all 128 channels untouched.
    var mask = Array.fill(128, { |i|
        Select.kr(i < size, [0, 1])
    });
    sig = In.ar(in, 128);
    sig = Select.ar(\stereomix.kr(0),
        [
            sig,
            (Pan2.ar(sig * mask, positions) * level).flop.collect(Mix(_));
        ]
    );
    sig = Sanitize.ar(sig);   // before LeakDC: a NaN reaching LeakDC stayed in its state until the synth was recreated
    sig = LeakDC.ar(sig);
    sig = DelayN.ar(sig, 5, \delay.kr(0));
    // soft start: the output synth is recreated with every graph rebuild (preset load).
    // An offline render sets softStart 0 in its score: there the graph is built at
    // time zero with the take, and the fade muted its first 0.35 s (2026-12-16).
    Out.ar(out, sig.tanh * \levels.kr(0, 0.05)
        * Select.kr(\softStart.kr(1) > 0.5, [DC.kr(1), EnvGen.kr(Env([0, 0, 1], [0.05, 0.3], [0, 2]))]));
}).writeDefFile(d);

// The same output for a narrower signal: output2, output4 ... output64.
// scOutput picks the smallest that holds what is cabled into it (and the
// stereo mix size), and \output when it cannot tell. Every channel costs a
// Sanitize, a LeakDC, a 5 s DelayN and a tanh whether or not anything plays
// on it: at 128 that was 3.5 % of a core and about 100 MB of delay lines per
// server (2026-12-23). Channel for channel these give the samples \output
// gives. With the stereo mix on, \output repeats left/right on every pair of
// its 128 channels; here the two are processed once and copied to the rest.
[2, 4, 8, 16, 32, 64].do { |n|
    SynthDef.new(("output" ++ n).asSymbol, {
        arg in = 0, out=0;
        var sig, pairs;
        var stereo = \stereomix.kr(0);
        var size = max(2, \stereomixsize.kr(2));
        var level = 1 * size.reciprocal.sqrt;
        var positions = Array.fill(n, { |i|
            Select.kr(
                i < size,
                [0, LinLin.kr(i, 0, size-1, -1, 1)]
            )
        });
        var mask = Array.fill(n, { |i|
            Select.kr(i < size, [0, 1])
        });
        sig = In.ar(in, n);
        sig = Select.ar(stereo,
            [
                sig,
                (Pan2.ar(sig * mask, positions) * level).flop.collect(Mix(_));
            ]
        );
        sig = Sanitize.ar(sig);
        sig = LeakDC.ar(sig);
        sig = DelayN.ar(sig, 5, \delay.kr(0));
        sig = sig.tanh * \levels.kr(0, 0.05)
            * Select.kr(\softStart.kr(1) > 0.5, [DC.kr(1), EnvGen.kr(Env([0, 0, 1], [0.05, 0.3], [0, 2]))]);
        Out.ar(out, sig);
        // The stereo mix on the channels past n, as \output has it
        pairs = sig.keep(2) * stereo;
        Out.ar(out + n, Array.fill(128 - n, { |i| pairs[(n + i) % 2] }));
    }).writeDefFile(d);
};
);
