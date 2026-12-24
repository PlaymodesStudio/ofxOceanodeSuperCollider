(
var d="/private/tmp/claude-501/s/082639364471/scratchpad/prism/scdefs";
SynthDef(\prPlay1,{|out=0,buf=0,amp=1| var s=PlayBuf.ar(1,buf,BufRateScale.kr(buf),doneAction:2)*amp; Out.ar(out,[s,s]) }).writeDefFile(d);
SynthDef(\prPlayM,{|out=0,buf=0,amp=1| Out.ar(out,PlayBuf.ar(1,buf,BufRateScale.kr(buf),doneAction:2)*amp) }).writeDefFile(d);
SynthDef(\prSeed,{|seed=1234| RandSeed.ir(1,seed); FreeSelf.kr(Impulse.kr(0)) }).writeDefFile(d);
"DONE".postln; 0.exit;
)
