#!/usr/bin/env python3
"""Option A prototype: polycombbetabox.scd turned into ONE voice per synth (PCBVoice<n>: \\vi = which of the 24 voices
it is), plus PCBOut<n> (the outputs' high-pass, once). N voice synths write to a private bus, PCBOut reads it.

What crosses voices in the 24-voice def and how it is handled here (see REPORT.md):
  * voice index arrays (\\pgeo, \\ext notes, 1.7 detune table column, modulation channel, first voice lower): Select by \\vi
  * per-voice Level / Amp modulation: the def divides by the largest factor and multiplies Amp by it again: the
    product is the voice's own factor, so a voice applies its own factor and nothing is shared
  * Pitch / Comb Pitch modulation: gp holds the first channel, the voice adds (own - first)
  * the ONE random octave / key / transpose for all voices (TRand once per note in the 24-voice def): here a hash of
    the draw count and \\cseed, the same number in every voice synth (any per-node seed gives one shared draw)
  * amp envelope x Level x Mono-LFO Amp x Output Gain: linear after the sum, so applied per voice (every voice computes
    the same envelope: deterministic); the 8 Hz high-pass after the sum is the only shared audio stage (PCBOut)
  * SubOSC (follows the summed output's peak): NOT in this prototype (needs the sum: would go to PCBOut)
Everything else per voice is what it was; the random draws (Rand / TRand per voice) come in another order, so the
renders compare by statistics, not sample for sample.
"""
import h

def voice_source():
    s = h.SRC.read_text()
    subs = [
        ('~synthCreator.value("PolycombBetaBox", {|n|\n\tvar nv = 24;', '~synthCreator.value("PCBVoice", {|n|\n\tvar nv = 1;\n\tvar vi = \\vi.kr(1);'),
        ('var vnum = (1 .. nv);', 'var vnum = [vi];'),
        ('voices = f.(\\voices, 24, 1, 24);', 'voices = f.(\\voices, 24, 1, 24);'),
        # modulation channel of this voice
        ('var each = modon > 1.5, count = voices.round.clip(1, nv), own = modon > 2.5;\n\t\tvnum.collect { |v, i| Select.kr(own, [(i * nv / count).floor.min(nv - 1) * each, i]) }',
         'var each = modon > 1.5, count = voices.round.clip(1, 24), own = modon > 2.5;\n\t\tvnum.collect { |v, i| Select.kr(own, [((v - 1) * 24 / count).floor.min(23) * each, v - 1]) }'),
        ('nvoices = voices.round.clip(1, nv);', 'nvoices = voices.round.clip(1, 24);'),
        # Pitch / Comb Pitch modulation relative to the first channel (in gp / combAdd)
        ('modPitch = vnum.collect { |v, i| if(i == 0) { 0 } { (mPitch[i] - mPitch[0]) + ((vibaV[i] - vibaV[0]) * vibSin) } };',
         'modPitch = vnum.collect { |v, i| mPitch[i] - mOne.(\\mpitch) };'),
        ('modComb = vnum.collect { |v, i| if(i == 0) { 0 } { mComb[i] - mComb[0] } };', 'modComb = vnum.collect { |v, i| mComb[i] - mOne.(\\mcombpitch) };'),
        # the voice's place
        ('pgeo[0 .. 23]', '[Select.kr(vi - 1, pgeo[0 .. 23])]'),
        ('pgeo[24 .. 47]', '[Select.kr(vi - 1, pgeo[24 .. 47])]'),
        ('ext[16 + i]', 'Select.kr(vi - 1, ext[16 .. 39])'),
        ('Index.kr(draws17, t + i)', 'Index.kr(draws17, t + vi - 1)'),
        ('var oc = if(i == 0) { octs[i] - (12 * sub) } { octs[i] };', 'var oc = octs[i] - (12 * sub * (vi < 1.5));'),
        ('(60 ! nv)', '(60 ! 24)'),
        ('var base = b + (k * nv);', 'var base = b + (k * 24);'),      # (the node's target blocks are 24 channels each)
        # the shared draws: one value for all voices -> the same hash in every voice synth
        ('var common = Select.kr(has, [frozen, draw.value]);', 'var common = Select.kr(has, [frozen, hrand.(rnd.neg, rnd, trig, 1.17).round.abs]);'),
        ('combKey = Select.kr(SetResetFF.kr(t, 0), [cs.(18), TRand.kr(cs.(17).neg, cs.(17), t).round]);',
         'combKey = Select.kr(SetResetFF.kr(t, 0), [cs.(18), hrand.(cs.(17).neg, cs.(17), t, 2.31).round]);'),
        ('oscKey = TRand.kr(os.(17).neg, os.(17), t).round * SetResetFF.kr(t, 0);', 'oscKey = hrand.(os.(17).neg, os.(17), t, 3.71).round * SetResetFF.kr(t, 0);'),
        ('oscTr = TRand.kr(os.(20).neg, os.(20), t).round(os.(21)) * SetResetFF.kr(t, 0);', 'oscTr = hrand.(os.(20).neg, os.(20), t, 4.13).round(os.(21)) * SetResetFF.kr(t, 0);'),
        ('\t\ttabs = [\n', '\t\thrand = { |lo, hi, trig, salt| var c = PulseCount.kr(trig); lo + ((hi - lo) * ((((c * 1.618034) + salt + \\cseed.kr(0)).sin * 43758.5453).frac)) };\n\t\ttabs = [\n'),
        ('var oscLegSeq, combLegSeq, osc5, comb5, noteRaw, noteDrawO, noteDrawC, tab17;', 'var oscLegSeq, combLegSeq, osc5, comb5, noteRaw, noteDrawO, noteDrawC, tab17, hrand;'),
        # Level / Amp modulation: the voice's own factor (the def's x / top * top)
        ('''	modGain = [mLevel.collect { |m| (1 + m).max(0) }, mAmp.collect { |m| (1 + m).clip(0, 2) }].collect { |g|
		var top = g.collect { |x, i| if(i == 0) { x } { x * (vnum[i] <= nvoices) } }.reduce(\\max);
		[top, g.collect { |x| Select.kr(top > 0, [1, x / top.max(1e-9)]) }]
	};
	modLvl = vnum.collect { |v, i| modGain[0][1][i] * modGain[1][1][i] };''',
         '''	modLvl = vnum.collect { |v, i| (1 + mLevel[i]).max(0) * (1 + mAmp[i]).clip(0, 2) };'''),
    ]
    s = h.variant(subs, s)
    # the end: no SubOSC, the envelope per voice, out to the private bus; the high-pass in PCBOut
    a = s.index('\tsubSine = SinOsc.ar(')
    b = s.index('\tOut.ar(OceanodeOutput.kr(\\out), outs.asArray);')
    s = s[:a] + '''	env = (adsr.(attack, decay, sustain, release) * vel * (level + monoAmp).max(0)).pow(ampcurve);
	outs = outs.asArray * (env * outgain.dbamp);
''' + s[b:].replace('Out.ar(OceanodeOutput.kr(\\out), outs.asArray);', 'Out.ar(\\vbus.kr(16), outs);', 1)
    s = s.replace('description: "The Reaktor PolyComb 10', 'description: "PROTOTYPE one voice of the Reaktor PolyComb 10', 1)
    s = s.rstrip().rstrip(')') + '''
~synthCreator.value("PCBOut", {|n|
	var x = In.ar(\\vbus.kr(16), n);
	var box = \\panlaw.kr(0) > 2.5;
	x = (x - OnePole.ar(x, Select.kr(box, [exp(-2pi * 8.18 * SampleDur.ir), 0.995]))) * Select.kr(box, [1, 1 / 0.995]);
	Out.ar(OceanodeOutput.kr(\\out), x);
}, description: "PROTOTYPE", category: "Source/Special");
)
'''
    return s


def build(name='optA', extra_subs=()):
    d = h.HERE / 'v' / name
    if not (d / 'PCBVoice' / 'PCBVoice2.scsyndef').exists():
        s = voice_source()
        if extra_subs: s = h.variant(extra_subs, s)
        t, _ = h.build(s, d, (2,))
        (d / 'build_seconds').write_text('%.2f' % t)
    return d / 'PCBVoice' / 'PCBVoice2.scsyndef', d / 'PCBOut' / 'PCBOut2.scsyndef'


if __name__ == '__main__':
    v, o = build()
    for f in (v, o):
        i = h.parse_def(f); print(f.name, i['ugens'], 'UGens', i['bytes'], 'B')
