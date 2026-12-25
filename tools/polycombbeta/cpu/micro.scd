(
var dir = d +/+ "m";
SynthDef(\mkr, { var x = \a.kr(0.5); 5000.do { |i| x = (x * 0.999) + (\b.kr(0.001) * (i % 3)) }; Out.kr(100, x) }).writeDefFile(dir);
SynthDef(\mkrsel, { var x = \a.kr(0.5); 2500.do { |i| x = Select.kr(x > 0.3, [x * 0.999, x + \b.kr(0.001)]) }; Out.kr(100, x) }).writeDefFile(dir);
SynthDef(\mar, { var x = SinOsc.ar(\f.kr(100)) * 0.1; 1000.do { |i| x = x * \g.kr(1.0001) }; Out.ar(0, x) }).writeDefFile(dir);
SynthDef(\marsel, { var x = SinOsc.ar(\f.kr(100)) * 0.1; 500.do { |i| x = Select.ar(\s.kr(0), [x, x * 0.5]) }; Out.ar(0, x) }).writeDefFile(dir);
SynthDef(\monepole, { var x = SinOsc.ar(\f.kr(100)) * 0.1; 500.do { |i| x = OnePole.ar(x, 0.3) }; Out.ar(0, x) }).writeDefFile(dir);
SynthDef(\mnull, { Out.ar(0, DC.ar(0)) }).writeDefFile(dir);
)
