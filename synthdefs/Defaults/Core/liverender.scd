// Render Audio's live sources (a radio station, anything that plays what
// only exists in real time): before the offline capture the timeline plays
// once in real time and OceanodeLiveRec<n> writes the source's own bus to a
// file; in the offline score OceanodeLivePlay<n> is added right after the
// source and replaces what it writes with that file (serverManager:
// writeNRTScore). <n> is the source's channel count, 1 to 8.
(
if(thisProcess.nowExecutingPath.notNil) {
    d = thisProcess.nowExecutingPath.dirname +/+ "CompiledSynthdefs";
} {
    d = Platform.userAppSupportDir +/+ "SuperCollider/CompiledSynthdefs";
};
File.mkdir(d);

(1..8).do { |n|
    // \buf: a buffer opened for writing with /b_write ... leaveOpen 1
    SynthDef(("OceanodeLiveRec" ++ n).asSymbol, {
        DiskOut.ar(\buf.kr(0), In.ar(\bus.kr(0), n));
    }).writeDefFile(d);
    // \buf: the recording, read whole (/b_allocRead). \delay: seconds of
    // the score before the recording's start (the transport's lead).
    SynthDef(("OceanodeLivePlay" ++ n).asSymbol, {
        var buf = \buf.kr(0);
        var sig = PlayBuf.ar(n, buf, BufRateScale.kr(buf));
        ReplaceOut.ar(\out.kr(0), DelayN.ar(sig, 0.5, \delay.kr(0).clip(0, 0.5)));
    }).writeDefFile(d);
};
)
