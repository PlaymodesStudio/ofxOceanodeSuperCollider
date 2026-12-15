(
// Order (1..6, 4 unless set) sets the number of delay lines, 2^Order: 4 is the
// 16 lines it always had, 5 and 6 are denser (32, 64), 1..3 lighter.
~synthCreator.value("FDNReverb", {|n, variables|
    var src, monoSrc, sig, delrd, localout, deltimesSec, decayCoef;
    var wetL, wetR, sigout;
    var m, dtimes, nlines;

    // Shared FDN parameters (single-value regardless of n)
    var rt           = OceanodeParameterLag.kr(\rt,           3.0,    n, 0.1,   30.0,   "vf", 1/30, true).asArray[0];
    var ff           = OceanodeParameterLag.kr(\abspitch,   102.23,   n, 0.0,   130.0,  "vf", 1/30, true).midicps.asArray[0];
    var fq           = OceanodeParameterLag.kr(\absslope,     1.0,    n, 0.1,   4.0,    "vf", 1/30, true).asArray[0];
    var fdb          = OceanodeParameterLag.kr(\absdb,       -1.0,    n, -12.0, 0.0,    "vf", 1/30, true).asArray[0];
    var predelay     = OceanodeParameterLag.kr(\predelay,     0.0,    n, 0.0,   0.1,    "vf", 1/30, true).asArray[0];
    var wetHPPitch   = OceanodeParameterLag.kr(\hpf,   0.0,    n, 0.0,   130.0,  "vf", 1/30, true).midicps.asArray[0];
    var wetLPPitch   = OceanodeParameterLag.kr(\lpf, 120.0,    n, 0.0,   130.0,  "vf", 1/30, true).midicps.asArray[0];
    var mix          = OceanodeParameterLag.kr(\mix,          0.5,    n, 0.0,   1.0,    "vf", 1/30, true).asArray[0];

    // Prime delay times (samples @ 44100 Hz); the first 2^Order are used.
    // The first 16 sum to about 1.35 s: enough modal density for a smooth
    // decay at any RT. (The 48 after them were added for Order 5 and 6.)
    dtimes = [2791, 1327, 5443, 2957, 5077, 5417, 1601, 3541,
              1697, 3989, 5861, 4177, 2351, 3271, 1361, 3733,
              4349, 5323, 5437, 3671, 4831, 3187, 5101, 1367,
              4787, 3463, 3299, 3137, 1423, 3769, 3823, 4111,
              2441, 3889, 1487, 3119, 3407, 1481, 2551, 1531,
              5279, 5197, 3167, 3461, 4889, 2003, 4231, 5557,
              4919, 5743, 2699, 3739, 1657, 3643, 1993, 1373,
              5807, 4457, 3253, 5507, 2557, 3881, 3847, 3931];
    nlines = (2 ** variables[0]).asInteger;
    dtimes = dtimes.keep(nlines);

    // Hadamard mixing matrix (Sylvester's: the sign of entry i, j is the
    // parity of the bits i and j share), scaled by 1/sqrt(lines)
    // Ensures energy-preserving feedback and maximum diffusion
    m = Array.fill(nlines, {|i|
        Array.fill(nlines, {|j| if((i bitAnd: j).asBinaryDigits(8).sum.even) { 1 } { -1 } })
    }) * nlines.sqrt.reciprocal;

    // Input: sum to mono, apply predelay, fan into all the lines
    src     = In.ar(OceanodeInput.kr(\in), n);
    monoSrc = src.asArray.mean;
    monoSrc = DelayN.ar(monoSrc, 0.1, predelay);
    sig     = monoSrc.dup(nlines) / nlines;

    // FDN feedback loop
    delrd = LocalIn.ar(nlines);
    sig   = sig + delrd;

    // Hadamard matrix mixing: distributes energy across all delay lines
    sig = m.collect({|row i| row.collect({|coef j| coef * sig[j]}).sum});

    // Per-line RT60 decay: g_i = 0.001^(dt_i / RT)
    // = exp(ln(0.001) * dt_i / RT)
    deltimesSec = dtimes / SampleRate.ir;
    decayCoef   = deltimesSec.collect({|dt| (log(0.001) * dt / rt).exp});

    // Delay + high-shelf absorption + decay coefficient per line
    // HighShelf inside loop models frequency-dependent air absorption
    localout = nlines.collect({|i|
        var d = DelayN.ar(sig[i], deltimesSec[i], deltimesSec[i] - ControlDur.ir);
        HighShelf.ar(d, ff, fq, fdb) * decayCoef[i];
    });

    LocalOut.ar(localout);

    // Stereo output: even-indexed lines → L, odd-indexed → R
    // Hadamard matrix already ensures strong L/R decorrelation
    wetL = localout.select({|it i| i.even}).sum;
    wetR = localout.select({|it i| i.odd}).sum;

    // Compensate the shelving coloration at the output (Jot 1992)
    // The absorption EQ only accumulates inside the loop, not on the dry signal
    sigout = HighShelf.ar([wetL, wetR], ff, fq, fdb.neg);

    // Normalize loudness vs RT: longer reverb accumulates more energy
    sigout = sigout * sqrt(rt).reciprocal;

    // Final wet-tail filtering happens before mixing the dry source back in
    sigout = LeakDC.ar(sigout);
    sigout = HPF.ar(sigout, wetHPPitch);
    sigout = LPF.ar(sigout, wetLPPitch);

    // XFade2: mix=0 → 100% dry (original per-channel), mix=1 → 100% wet
    sigout = Array.fill(n, {|i|
        XFade2.ar(src.asArray[i], sigout[i % 2], mix * 2 - 1)
    });

    Out.ar(OceanodeOutput.kr(\out), sigout);

	// Identical UGens built once per channel or band become one (same output)
	OceanodeShare.mark;
}, description: "Jot FDN reverb — 2^Order delay lines (16 unless set), Hadamard mixing, RT60 decay, frequency-dependent absorption", category: "Effect/Time/Reverb", variables: ["Order"], variableDimensions: [6], variableDefaults: [4]);
)
