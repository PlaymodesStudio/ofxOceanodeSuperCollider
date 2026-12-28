// Render Audio's check that a VST instrument sounded (serverManager:
// writeNRTScore adds one after every VST synth that is sent notes, renderNRT
// reads them back from scsynth's log). A plugin can open without an error and
// stay silent for the whole render (SWAM does, about one instance in ten):
// the render is then made again. It prints "nrtprobe: <id * 2 + heard>" every
// two seconds, heard 1 once anything above -120 dB came through its bus.
(
if(thisProcess.nowExecutingPath.notNil) {
    d = thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs";
} {
    d = Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs";
};
File.mkdir(d);

SynthDef(\OceanodeNRTProbe, {
    var bus = \bus.kr(0);
    var left = In.ar(bus, 1).asArray[0];
    var right = In.ar(bus + 1, 1).asArray[0] * \stereo.kr(1);
    var heard = A2K.kr(RunningMax.ar(left.abs + right.abs)) > 0.000001;
    Poll.kr(Impulse.kr(0.5), (\id.kr(0) * 2) + heard, "nrtprobe");
}).writeDefFile(d);
// The live counterpart (scVST's watchdog): the peak of a VST synth's output
// four times a second, as /vst_watch <node> -1 <peak>. An instance that stays
// at exactly zero while it is sent notes is opened again (SWAM opens dead now
// and then, and stays so in that process; a sandboxed reopen brings it back).
SynthDef(\OceanodeVSTWatch, {
    var bus = \bus.kr(0);
    var left = In.ar(bus, 1).asArray[0];
    var right = In.ar(bus + 1, 1).asArray[0] * \stereo.kr(1);
    var tick = Impulse.ar(4);
    var peak = Peak.ar(left.abs + right.abs, Delay1.ar(tick));
    SendReply.ar(tick, '/vst_watch', peak);
}).writeDefFile(d);
)
