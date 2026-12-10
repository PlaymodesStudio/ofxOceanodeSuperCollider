// MidiFilePlayer — plays the notes the MidiFile Player node
// (scMidiFilePlayer.h) writes into its buffer, sample accurately.
//
// Buffer: 64 channels = 16 voices x [level, duration, pitch, offset]; level 0:
// no note. One frame per tick (48 per beat), 4 chunks of 8 beats (1536 frames):
// the node writes the chunks around the playhead.
//
// The clock is MetroBox's (scTransportSync anchors, positions in ticks, \base
// from C++): the node anchors it to the transport, or to its own beat count
// when a Play trigger starts the file.
//
// A note starts `offset` ticks after its frame (a MIDI file's ticks are finer
// than the player's: a strummed chord keeps its strum), then its gate stays
// high for `duration` ticks at its level (the note's velocity: a gate rising to
// 0.6 plays at 0.6); a voice retriggered while high goes low for 3 ms first
// (envelopes restart). Pitch (MIDI, + \transpose) is held from each note's start.
// \flush and \jump (counters): every change of either releases the notes
// sounding; notes starting at that very sample play. \flush is set at once (a
// stop, a file changed at once); \jump travels with the anchors, timetagged (a
// seek, a loop restart). Two controls: an anchor already queued for later must
// not carry an old \flush back.
//
// Outputs, 16 channels each: \trigout (a one-sample pulse at each note's start:
// 1, or the note's level with \trigAmp), \gateout, \pitchout.

(
var d, defDir;
var voices = 16, ch = 4, clocked = 4 * 384;
if(thisProcess.nowExecutingPath.notNil) {
    d = thisProcess.nowExecutingPath.dirname +/+ "/CompiledSynthdefs";
} {
    d = Platform.userAppSupportDir +/+ "/SuperCollider/CompiledSynthdefs";
};
defDir = d +/+ "/MidiFilePlayer";
File.mkdir(d);
File.mkdir(defDir);

SynthDef(\MidiFilePlayer, {
    var buf = \buf.kr(-1), trigAmp = \trigAmp.kr(0), transpose = \transpose.kr(0);
    var anchorId = \anchorId.kr(0), anchorHard = \anchorHard.kr(0);
    var anchorPos = \anchorPos.ar(0), anchorFire = \anchorFire.ar(0), run = \run.ar(0), bpm = \bpm.kr(120), base = \base.ar(0);
    var tps = bpm / 60 * 48;
    var rate = tps * run;
    var anchorTrig = T2A.ar(Changed.kr(anchorId)), hardTrig = T2A.ar(Changed.kr(anchorHard));
    var pos = anchorPos + Sweep.ar(anchorTrig, rate);
    var idx = pos.floor;
    var reset = (hardTrig + (anchorTrig * (idx < (Delay1.ar(idx) - 2)))) > 0;
    var top = RunningMax.ar(idx, reset);
    var fire = ((idx > Delay1.ar(top)) * (1 - reset)) + (hardTrig * anchorFire);
    var frame = (base + idx - anchorPos.floor) % clocked;
    var running = run > 0;
    // how many flushes so far: a note lives while the count it started at stands
    var flushes = PulseCount.ar(T2A.ar((Changed.kr(\flush.kr(0)) + Changed.kr(\jump.kr(0))) > 0));
    var data = BufRd.ar(voices * ch, buf, frame, 0, 1);
    var outs = voices.collect { |j|
        var amp = data[j * ch], dur = data[j * ch + 1], pitch = data[j * ch + 2], off = data[j * ch + 3];
        var hit = fire * (amp > 0);
        var aL = Latch.ar(amp, hit), dL = Latch.ar(dur, hit), pL = Latch.ar(pitch, hit), oL = Latch.ar(off, hit);
        // the note starts `offset` after its frame
        var sw = Sweep.ar(hit, rate);
        var prev = Select.ar(hit, [Delay1.ar(sw), DC.ar(-1)]);
        var start = (sw >= oL) * (prev < oL) * (aL > 0) * (Latch.ar(flushes, hit) >= flushes);
        var since = Sweep.ar(start, rate);
        var nd = Latch.ar(dL, start), na = Latch.ar(aL, start), np = Latch.ar(pL, start);
        var alive = Latch.ar(flushes, start) >= flushes;
        var raw = (since < nd) * (nd > 0) * running * alive;
        var dip = Latch.ar(Delay1.ar(raw), start) * (Sweep.ar(start, 1) < 0.003);
        [start * (1 + (trigAmp * (na - 1))), raw * (1 - dip) * na, np + transpose]
    };
    Out.ar(OceanodeOutput.kr(\trigout), outs.collect(_[0]));
    Out.ar(OceanodeOutput.kr(\gateout), outs.collect(_[1]));
    Out.ar(OceanodeOutput.kr(\pitchout), outs.collect(_[2]));
}).writeDefFile(defDir);
"MidiFilePlayer compiled".postln;
)
