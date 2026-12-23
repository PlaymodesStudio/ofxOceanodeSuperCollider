SynthDef.new(\outputNoPan, {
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
    
    sig = Sanitize.ar(sig);   // before LeakDC: a NaN reaching LeakDC stayed in its state until the synth was recreated
    sig = LeakDC.ar(sig);
    sig = DelayN.ar(sig, 5, \delay.kr(0));
    // soft start: the output synth is recreated with every graph rebuild (preset load).
    // An offline render sets softStart 0 in its score: there the graph is built at
    // time zero with the take, and the fade muted its first 0.35 s (2026-12-16).
    Out.ar(out, sig.tanh * \levels.kr(0, 0.05)
        * Select.kr(\softStart.kr(1) > 0.5, [DC.kr(1), EnvGen.kr(Env([0, 0, 1], [0.05, 0.3], [0, 2]))]));
}).writeDefFile("/private/tmp/claude-501/s/945455454851/scratchpad/variants/out");
SynthDef.new(\outputTwo, {
    arg in = 0, out=0;
    var sig;
    var size = max(2, \stereomixsize.kr(2));
    var level = 1 * size.reciprocal.sqrt;
    var positions = Array.fill(2, { |i|
        Select.kr(
            i < size,
            [0, LinLin.kr(i, 0, size-1, -1, 1)]
        )
    });
    // Mask to keep channels >= size out of the stereo mix (they would land in
    // the centre). Multichannel mode passes all 2 channels untouched.
    var mask = Array.fill(2, { |i|
        Select.kr(i < size, [0, 1])
    });
    sig = In.ar(in, 2);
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
}).writeDefFile("/private/tmp/claude-501/s/945455454851/scratchpad/variants/out");
SynthDef.new(\outputNoDelay, {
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
    
    // soft start: the output synth is recreated with every graph rebuild (preset load).
    // An offline render sets softStart 0 in its score: there the graph is built at
    // time zero with the take, and the fade muted its first 0.35 s (2026-12-16).
    Out.ar(out, sig.tanh * \levels.kr(0, 0.05)
        * Select.kr(\softStart.kr(1) > 0.5, [DC.kr(1), EnvGen.kr(Env([0, 0, 1], [0.05, 0.3], [0, 2]))]));
}).writeDefFile("/private/tmp/claude-501/s/945455454851/scratchpad/variants/out");
"OUTPUTS_OK".postln; 0.exit;
