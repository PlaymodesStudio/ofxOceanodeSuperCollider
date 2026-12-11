// SuperSaw — seven detuned saws (JP-8000 detune and mix curves).
// Start phase: by default every saw starts at a random phase and runs free, as it always did.
//  * \reset      when it rises from 0 (a value or an audio cable, e.g. the note's gate at any
//                level) the seven saws restart on that sample.
//  * \phasemode  Random: each restart draws new phases, so every note begins differently.
//                Fixed: each restart begins at the same phases, so every note is identical
//                (the attack and the beating repeat exactly: what a reese bass needs).
//  * \phasespread  Fixed mode only: 1 = the seven saws start spread around the cycle (no peak),
//                0 = all start together (one hard edge at the note's start).
// The saws are Phasors reset by the trigger plus a start offset; with \reset untouched the
// output is LFSaw's, to rounding (tools/reesebass/supersaw_test.py).
~synthCreator.value("SuperSaw", {|n|
    // Parameters with OceanodeParameter system
    var pitch = OceanodeParameterLag.ar(\pitch, 36, n, 0, 127, "vf", 1/30, true),
        mix = OceanodeParameterLag.kr(\mix, 0.75, n, 0, 1, "vf", 1/30, true),
        detune = OceanodeParameterLag.kr(\detune, 0.75, n, 0, 1, "vf", 1/30, true),
        levels = OceanodeParameterLag.ar(\levels, 0, n, 0, 1, "vf", 1/30, true),
        fmin = OceanodeParameterLag.ar(\fm_in, 0, n, -1, 1, "vf", 1/30, true),
        // Additional modulation parameters
        tremRate = OceanodeParameterLag.kr(\tremf, 0, n, 0, 8, "vf", 1/30, true),
        tremAmount = OceanodeParameterLag.kr(\trema, 0, n, 0, 1, "vf", 1/30, true),
        vibRate = OceanodeParameterLag.kr(\vibf, 0, n, 0, 8, "vf", 1/30, true),
        vibAmount = OceanodeParameterLag.kr(\viba, 0, n, 0, 1, "vf", 1/30, true),
        // Start phase
        reset = OceanodeParameter.ar(\reset, 0, n, 0, 1, "vf").asArray,
        phaseMode = OceanodeParameterDropdown.kr(\phasemode, 0, n, "Random:Fixed").asArray,
        phaseSpread = OceanodeParameter.kr(\phasespread, 1, n, 0, 1, "vf").asArray,
        // Processing variables
        trem, vib, freq, signals, detuneFactor, center,
        freqs1, freqs2, freqs3, freqs4, freqs5, freqs6, side, sig;
    var detuneCurve, centerGain, sideGain;
    var rst, saw, fixedPhases = [0, 0.618, 1.236, 1.854, 0.472, 1.09, 1.708];   // golden-ratio steps of the 0..2 cycle

    // Apply vibrato and tremolo
    trem = 1 - ((SinOsc.ar(tremRate, 0, 1, 1) / 2) * tremAmount);
    vib = SinOsc.ar(vibRate, 0, vibAmount, 0);
    freq = (pitch + vib).midicps + fmin;

    // Detune curve function
    detuneCurve = { |x|
        (10028.7312891634*x.pow(11)) -
        (50818.8652045924*x.pow(10)) +
        (111363.4808729368*x.pow(9)) -
        (138150.6761080548*x.pow(8)) +
        (106649.6679158292*x.pow(7)) -
        (53046.9642751875*x.pow(6)) +
        (17019.9518580080*x.pow(5)) -
        (3425.0836591318*x.pow(4)) +
        (404.2703938388*x.pow(3)) -
        (24.1878824391*x.pow(2)) +
        (0.6717417634*x) +
        0.0030115596
    };

    // Gain functions
    centerGain = { |x| (-0.55366 * x) + 0.99785 };
    sideGain = { |x| (-0.73764 * x.pow(2)) + (1.2841 * x) + 0.044372 };

    // Calculate detuning
    detuneFactor = freq * detuneCurve.(detune);

    // One saw per channel: a Phasor the trigger resets, plus its start phase (0..2, as LFSaw's).
    // The start phase is a control-rate value: it only matters on the sample of a reset.
    rst = reset > 0.001;
    saw = { |freqs, k|
        freqs = freqs.asArray;
        n.collect { |c|
            var random = TRand.kr(0, 2, T2K.kr(rst[c]));   // drawn at start and at each reset
            var fixed = fixedPhases[k] * phaseSpread[c];
            var start = (random * (1 - phaseMode[c])) + (fixed * phaseMode[c]);
            (Phasor.ar(rst[c], freqs[c] * (2 * SampleDur.ir), 0, 2, 0) + start).wrap(-1, 1)
        }
    };

    center = saw.(freq, 0);

    // Calculate detuned frequencies
    freqs1 = freq - (detuneFactor * 0.11002313);
    freqs2 = freq - (detuneFactor * 0.06288439);
    freqs3 = freq - (detuneFactor * 0.01952356);
    freqs4 = freq + (detuneFactor * 0.01991221);
    freqs5 = freq + (detuneFactor * 0.06216538);
    freqs6 = freq + (detuneFactor * 0.10745242);

    side = saw.(freqs1, 1) + saw.(freqs2, 2) + saw.(freqs3, 3) + saw.(freqs4, 4) + saw.(freqs5, 5) + saw.(freqs6, 6);

    sig = (center * centerGain.(mix)) + (side * sideGain.(mix));
    signals = HPF.ar(sig, freq);
    signals = signals * levels * trem;

    // Output the signals
    // A continuous sound: in Voice Mode the node gives each note a gate and
    // an envelope of its own
    OceanodeVoice.mark(envelope: true);
    Out.ar(OceanodeOutput.kr(\out), signals);
},
description: "Rich detuned supersaw with vibrato and tremolo modulation; a Reset trigger restarts the saws at random or fixed phases",
category: "Source/Analog"
);