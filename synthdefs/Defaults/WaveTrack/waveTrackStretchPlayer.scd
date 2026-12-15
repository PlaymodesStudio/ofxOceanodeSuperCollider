var d, waveTrackDir;

if(thisProcess.nowExecutingPath.notNil) {
    d = thisProcess.nowExecutingPath.dirname +/+ "/CompiledSynthdefs";
} {
    d = Platform.userAppSupportDir +/+ "/SuperCollider/CompiledSynthdefs";
};

// The timestretching twin of waveTrackPlayer: the same read head, clip mapping,
// gates and controls, but the buffer is read by overlapping grains (GrainBuf), so
// the speed the head moves at no longer changes the pitch. It also plays the
// clips that are transposed: the pitch moves, the speed of the head does not.
waveTrackDir = d +/+ "/waveTrackStretchPlayer";
File.mkdir(d);
File.mkdir(waveTrackDir);

(1..16).do({|numChannels|
    var synthName = ("waveTrackStretchPlayer" ++ numChannels).asSymbol;

    SynthDef(synthName, {
        arg out=0, gain=1, play=0, jump=0;
        // Buffer args: one per channel
        var bufArgs = Array.fill(numChannels, {|i| ("buf" ++ i).asSymbol });
        var bufs = bufArgs.collect({|name| NamedControl.kr(name, 0) });

        // Transport args
        var bpm = \bpm.kr(120).max(1);
        var beatTransport = \beatTransport.kr(0);
        var clipStartBeat = \clipStartBeat.kr(0);
        var clipLenBeats = \clipLenBeats.kr(4).max(1 / 1024);
        var sourceStartBeat = \sourceStartBeat.kr(0).max(0);
        var sourceFileDurationBeats = \sourceFileDurationBeats.kr(4).max(1 / 1024);
        var playbackRate = \playbackRate.kr(1).max(0);
        var reverse = \reverse.kr(0);
        // A clip that repeats its slice: the source beats the whole clip
        // plays, every pass counted (0: the slice once), and where in the
        // slice the first pass starts. beatTransport then runs on through
        // the passes, from 0 to playedBeats.
        var playedBeats = \playedBeats.kr(0);
        var loopOffsetBeats = \loopOffsetBeats.kr(0);
        // The track's filter: 0 off, 1 low-pass, 2 high-pass, 3 band-pass;
        // its cutoff in Hz and its resonance (0..1).
        var filterType = \filterType.kr(0);
        var filterFreqIn = \filterFreq.kr(20000);
        var filterRes = \filterRes.kr(0);
        // Grains: their length in seconds and how many overlap. Their pitch is
        // pitchRate times the file's own (keepPitch 1: a timestretched clip,
        // whatever the speed of the read head) or times the pitch that speed
        // gives, as waveTrackPlayer plays it (keepPitch 0: a clip at tape
        // speed that is only transposed).
        var grainSize = \grainSize.kr(0.08).clip(0.01, 1);
        var pitchRate = \pitchRate.kr(1);
        var keepPitch = \keepPitch.kr(1);
        var jitterMax = \grainJitter.kr(0.015).clip(0, 0.1);
        var overlaps = 8;

        var clipDurSec, phaseRate, correctPhase, resetTrig, startPhase, phase;
        var sourcePhase, bufferPhase, inRange, playEnv, endFade, sig, gainSmooth;
        var looping, totalPhase, loopPhase, slicePhase;
        var filterFreq, filterRq;
        var tapePitch, grainPitch, grainTrig, jitterAmount, jitterSec, grainGain;

        // Seconds needed to traverse the whole clip content at rate 1.
        // clipLenBeats, sourceStartBeat and sourceFileDurationBeats are all
        // in the same source-beat domain; playbackRate converts that source
        // span to timeline time (contentDuration / visibleDuration for a
        // stretched Wave clip) and is applied exactly once, here.
        clipDurSec = clipLenBeats * 60 / bpm;
        phaseRate = playbackRate / clipDurSec;   // normalised phase per second

        // Transport phase, used ONLY as the value latched at a reset.
        // The phase counts slices: 1 is the end of a clip that plays its
        // slice once, totalPhase the end of one that repeats it.
        looping = playedBeats > 0;
        totalPhase = Select.kr(looping, [1, playedBeats / clipLenBeats]);
        correctPhase = ((beatTransport - clipStartBeat) / clipLenBeats).clip(0, totalPhase);

        // `jump` is a reset request. Any change of its value (a C++ counter,
        // or the legacy 0 -> 1 flag) fires exactly one reset in the control
        // block in which the new value and its matching beatTransport arrive.
        resetTrig = Changed.kr(jump);

        // Latch.kr takes the value of THIS block. (The previous version fed
        // resetPos through K2A, which ramps from the previous block's value,
        // so a reset landed on the stale phase of the previous GUI frame.)
        startPhase = Latch.kr(correctPhase, resetTrig);

        // Audio-rate, non-wrapping read head. Sweep integrates phaseRate per
        // sample and never wraps, so when the head reaches the end of the
        // slice it stays past 1 instead of jumping back to the slice start
        // (Phasor(end: 1) wrapped and replayed the beginning of the slice
        // until the C++ gate caught up on the next GUI frame).
        phase = startPhase + Sweep.ar(K2A.ar(resetTrig), phaseRate);

        // A repeating clip reads its slice with a head of its own that wraps
        // at the slice end: it is reset with the other one and moves at the
        // same rate, but stays in 0..1, so its precision does not fall off
        // with the number of passes played.
        loopPhase = Phasor.ar(K2A.ar(resetTrig), phaseRate * SampleDur.ir, 0, 1,
            (startPhase + (loopOffsetBeats / clipLenBeats)).wrap(0, 1));
        slicePhase = Select.ar(looping, [phase.clip(0, 1), loopPhase]);
        sourcePhase = Select.ar(reverse > 0, [slicePhase, 1 - slicePhase]);
        bufferPhase = ((sourceStartBeat + (sourcePhase * clipLenBeats)) /
            sourceFileDurationBeats).clip(0, 1);

        // Legacy standalone-node gate. The timeline node always sends a
        // clip-relative transport inside [0, clipLenBeats), or inside
        // [0, playedBeats) for a clip that repeats.
        inRange = (beatTransport >= clipStartBeat) *
            (beatTransport < (clipStartBeat + (clipLenBeats * totalPhase)));
        // Keep the first sample intact: even a 2 ms attack removes much of a
        // kick transient. Retain a short release for stops and seeks.
        playEnv = EnvGen.ar(Env.asr(0, 1, 0.003), gate: play * inRange);

        // The clip ends when the AUDIO read head reaches its end, not when a
        // GUI frame notices the playhead left the clip. The fade is computed
        // from the remaining audio time so it finishes exactly at its last phase and
        // stays closed afterwards; no sample after the slice end is heard.
        endFade = ((totalPhase - phase) * clipDurSec / playbackRate.max(1e-6) / 0.003).clip(0, 1);

        // Grains at a regular pace, the same ones for every channel (one
        // trigger, one place in the file), so the channels of a file stay in
        // phase with each other. tapePitch is the speed of the read head, in
        // the file's seconds per second: the pitch waveTrackPlayer gives it.
        tapePitch = playbackRate * BufDur.kr(bufs[0]) * bpm / (60 * sourceFileDurationBeats);
        grainPitch = pitchRate * Select.kr(keepPitch > 0, [tapePitch, 1]);
        grainTrig = Impulse.ar(overlaps / grainSize);
        // Grains whose pitch is not the head's speed, each started exactly
        // where the head is, cancel each other at most frequencies (a comb,
        // and the pitch does not move). So each starts a random few
        // milliseconds off instead, the further the more the two differ:
        // none when they agree, where the grains add back up to the file.
        jitterAmount = ((tapePitch - grainPitch).abs * 0.5 / jitterMax.max(0.0001)).clip(0, 1);
        jitterSec = jitterAmount * jitterMax * TRand.ar(-1, 1, grainTrig);
        // Grains out of step add up to less than grains in step (about 7 dB
        // less, of 8): part of it is given back, not all, as they also peak
        // higher than the file does.
        grainGain = (2 / overlaps) * (1 + (0.6 * jitterAmount));

        sig = bufs.collect({|buf|
            // Each grain plays from the head's place in the file (0..1) at
            // grainPitch, backwards for a reversed clip. Hanning grains
            // overlapping N times sum to N / 2, taken back out by grainGain.
            var pos = (bufferPhase + (jitterSec / BufDur.kr(buf).max(0.001))).clip(0, 1);
            GrainBuf.ar(1, grainTrig, grainSize, buf, grainPitch * Select.kr(reverse > 0, [1, -1]),
                pos, 4, 0, -1, 64) * grainGain;
        });

        // gain arrives once per GUI frame (clip gain, track volume, fades and
        // crossfades): smoothed so those steps become ramps. For the first
        // moments after a reset (a clip starting, a seek, a loop wrap) it is
        // taken as sent, so an attack is never faded in from a stale value.
        gainSmooth = Select.kr(Trig1.kr(resetTrig, 0.04), [Lag.kr(gain, 0.03), gain]);

        // The filter, before the gain and the gates (they still close on
        // silence). Its cutoff and resonance arrive once per GUI frame, like
        // the gain, and are smoothed the same way.
        filterFreq = Select.kr(Trig1.kr(resetTrig, 0.04), [Lag.kr(filterFreqIn, 0.03), filterFreqIn]).clip(20, 20000);
        filterRq = (1 - Lag.kr(filterRes, 0.03).clip(0, 0.97)).max(0.03);
        sig = sig.collect({|chan|
            Select.ar(filterType.round.clip(0, 3), [
                chan,
                RLPF.ar(chan, filterFreq, filterRq),
                RHPF.ar(chan, filterFreq, filterRq),
                BPF.ar(chan, filterFreq, filterRq)
            ]);
        });

        sig = sig * gainSmooth * playEnv * endFade;

        Out.ar(out, sig);
    }).writeDefFile(waveTrackDir);

    ("Created: " ++ synthName).postln;
});

"WaveTrackStretchPlayer SynthDefs created (1-16 channels)".postln;
