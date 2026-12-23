"""PolyComb 10 -> PolycombBetaBox, the modulators: POLY LFO 1 / 2 (rate, phase and its spread over the voices, wave,
shaping, smoothing, the Gated macro of LFO 1) and MONO LFO 1 / 2 (wave, rate, Width, Q, Easing, gate, Amount, "send to").

    convert(reader) -> {SynthDef control name: value}

Laws: ens/spec/mod.md (checked on Reaktor); fader values go through Reaktor's quantization (quant.py), which is what
floors BPM* (2.654 plays as 2) and snaps Width / Amount / Frndm to their steps.
Not here: where POLY LFO 1 / 2 go (the "LFO 1" / "LFO 2" amounts of the oscillator, filters, tremolos, resonator and FM
are in conv_audio, those of the two pitch sets in conv_pitch); the Amp and POST-CUT envelopes (conv_audio).

Left out (mod.md): Voice Shift (one preset per LFO), the "slowrand" / "jumps" waves (no preset), the Gated macro of
LFO 2 (bypassed in every preset) and its Attack / Sustain on LFO 1 (0 in every preset). The "send to" entries ringmod,
LFO1 AM ph, LFO2 AM ph and subosc vol reach nothing in today's ensemble: they convert to Off.
"""
from quant import fader

P1 = '/Instrument#5/POLY LFO1 (oscillators amp)#4929'
P2 = '/Instrument#5/POLY LFO2 (oscillators freq)#4962'
M1, M2 = '/Instrument#5/MONO LFO1#22707', '/Instrument#5/MONO LFO2#24529'

# One POLY LFO: the module of each panel control inside the LFO's macro
POLY = {
    'lfo1': dict(wave=P1 + '/LFO#6093/List#6795', div=P1 + '/LFO#6093/Fader#6909', mul=P1 + '/LFO#6093/Fader#6907',
                 rnd=P1 + '/LFO#6093/Fader#122831', length=P1 + '/LFO#6093/freq ctrl#6193/Length#6195',
                 phrand=P1 + '/v-1#6041/Fader#10148', symm=P1 + '/v-1#6041/Fader#8588', wrap=P1 + '/v-1#6041/Fader#8579',
                 inv=P1 + '/v-1#6041/Button#6920', phase=P1 + '/LFO#6093/Fader#7969', sync=P1 + '/LFO#6093/Switch#7222',
                 pow=P1 + '/LFO#6093/Fader#6208', width=P1 + '/LFO#6093/Fader#6978', q=P1 + '/LFO#6093/Fader#6210',
                 scale=P1 + '/LFO#6093/Fader#6212', offset=P1 + '/LFO#6093/Fader#6214', ease=P1 + '/LFO#6093/Fader#76161'),
    'lfo2': dict(wave=P2 + '/LFO#7012/List#7056', div=P2 + '/LFO#7012/Fader#7064', mul=P2 + '/LFO#7012/Fader#7062',
                 rnd=P2 + '/LFO#7012/Fader#122853', length=P2 + '/LFO#7012/freq ctrl#7024/Length#7026',
                 phrand=P2 + '/v-1#7001/Fader#10458', symm=P2 + '/v-1#7001/Fader#9025', wrap=P2 + '/v-1#7001/Fader#9023',
                 inv=P2 + '/v-1#7001/Button#7009', phase=P2 + '/LFO#7012/Fader#7968', sync=P2 + '/LFO#7012/Switch#7227',
                 pow=P2 + '/LFO#7012/Fader#7039', width=P2 + '/LFO#7012/Fader#7069', q=P2 + '/LFO#7012/Fader#7041',
                 scale=P2 + '/LFO#7012/Fader#7043', offset=P2 + '/LFO#7012/Fader#7045', ease=P2 + '/LFO#7012/Fader#78393'),
}
GATED = dict(switch=P1 + '/Gated#96672/Switch#96712', thresh=P1 + '/Gated#96672/Fader#96677',
             decay=P1 + '/Gated#96672/Fader#96681', release=P1 + '/Gated#96672/Fader#96683')
MONO = {
    'mono1': dict(wave=M1 + '/List#22712', div=M1 + '/Fader#24474', mul=M1 + '/Fader#24472', width=M1 + '/Fader#22709',
                  q=M1 + '/Fader#22741', ease=M1 + '/Fader#22781', gate=M1 + '/Button#22732', amount=M1 + '/Fader#22726',
                  dest=M1 + '/List#23570'),
    'mono2': dict(wave=M2 + '/List#24533', div=M2 + '/Fader#24608', mul=M2 + '/Fader#24606', width=M2 + '/Fader#24530',
                  q=M2 + '/Fader#24561', ease=M2 + '/Fader#24584', gate=M2 + '/Button#24552', amount=M2 + '/Fader#24547',
                  dest=M2 + '/List#24602'),
}

# Wave Lists (poly and mono): entry id -> the SynthDef's wave (Saw, Saw Down, Pulse, Triangle, Sine, Random, Brown).
# 12 "slowrand" (poly) and 11 "jumps" (mono) are used by no preset: Brown, the nearest.
WAVES = {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 10: 6, 11: 6, 12: 6}
# "send to" Lists: entry id -> the SynthDef's destination
# (Off, Post Cut, FM, Reso Mix, Transpose, Interval, Pitch, PWM, Pre Cut, Amp).
# 8 ringmod, 10 / 11 LFO AM ph, 13 subosc vol: Sends that no Receive of today's ensemble selects.
DESTS = {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 7: 6, 8: 0, 9: 7, 10: 0, 11: 0, 12: 8, 13: 0, 14: 9}


def entry(reader, path, default):
    v = reader.value(path, default)
    return default if v is None else int(round(v))


def on(reader, path):
    """A Button: stored as 0.5 (or 1) when on."""
    return 1 if (reader.value(path, 0) or 0) > 0 else 0


def seconds(knob):
    """The ensemble's ADSR time knobs (0..80): 1 ms * 10^(x / 20)."""
    return round(0.001 * 10 ** (knob / 20.0), 6)


def beats(reader, div, mul):
    """Cycle length in beats: BPM/ over BPM* (both whole numbers once the faders have quantized them)."""
    d = max(1.0, round(fader(reader, div, 1.0)))
    m = max(1.0, float(int(fader(reader, mul, 1.0) + 1e-6)))
    return round(d / m, 6)


def spread(length):
    """The "Length" fader L (-1..1) -> cycles of phase across the voices: L + 1 up to 0, then round(1 + 15 L)."""
    return round(length + 1.0, 6) if length <= 0 else float(int(1.0 + 15.0 * length + 0.5))


def convert(reader):
    f = lambda path, default=0.0: fader(reader, path, default)
    out = {}
    for name, c in POLY.items():
        out[name + 'wave'] = WAVES.get(entry(reader, c['wave'], 5), 4)
        out[name + 'beats'] = beats(reader, c['div'], c['mul'])
        out[name + 'rnd'] = f(c['rnd'])
        out[name + 'phase'] = f(c['phase'])
        out[name + 'sync'] = 1 if entry(reader, c['sync'], -1) == 1 else 0      # Switch: 1 = Gate, -1 = off
        out[name + 'spread'] = spread(f(c['length']))
        out[name + 'phrand'] = f(c['phrand'])
        out[name + 'symm'] = max(1.0, f(c['symm'], 80.0))
        if name == 'lfo2':            # LFO 1's "%" is never below the number of voices in any preset: not in the SynthDef
            out[name + 'wrap'] = max(1.0, f(c['wrap'], 80.0))
        out[name + 'inv'] = on(reader, c['inv'])
        out[name + 'width'] = f(c['width'])
        out[name + 'scale'] = f(c['scale'], 1.0)
        out[name + 'offset'] = f(c['offset'])
        out[name + 'smooth'] = round(f(c['ease'], 5.0) / 1000.0, 6)             # ease ms: low-pass at 1000 / ease Hz
    # Pow: LFO 1 through its Scanner (0, 1, 100), LFO 2 as it is
    p = f(POLY['lfo1']['pow'], 1.0)
    out['lfo1exp'] = round(p if p <= 1 else 1.0 + 99.0 * (p - 1.0), 6)
    out['lfo2exp'] = f(POLY['lfo2']['pow'], 1.0)
    # Q: LFO 1's fader is the step (0.0625 -> 16 steps), LFO 2's the number of steps
    q = f(POLY['lfo1']['q'])
    out['lfo1steps'] = round(1.0 / q, 6) if q > 0 else 0.0
    out['lfo2steps'] = f(POLY['lfo2']['q'])
    # Gated (LFO 1): Switch entry 1 = gated, 2 = the LFO passes
    out['lfo1gated'] = 1 if entry(reader, GATED['switch'], 2) == 1 else 0
    out['lfo1gthresh'] = f(GATED['thresh'], 0.01)
    out['lfo1gdec'] = seconds(f(GATED['decay'], 49.0))
    out['lfo1grel'] = seconds(f(GATED['release'], 41.0))
    for name, c in MONO.items():
        out[name + 'wave'] = WAVES.get(entry(reader, c['wave'], 5), 4)
        out[name + 'beats'] = beats(reader, c['div'], c['mul'])
        out[name + 'width'] = f(c['width'])
        out[name + 'steps'] = f(c['q'])
        out[name + 'ease'] = f(c['ease'])
        out[name + 'gate'] = on(reader, c['gate'])
        out[name + 'amt'] = f(c['amount'])
        out[name + 'dest'] = DESTS.get(entry(reader, c['dest'], 1), 0)
    if out['mono2dest'] == 9:
        out['mono2dest'] = 0          # MONO LFO 2 has no "amp" entry
    return {k: (v + 0.0 if isinstance(v, float) else v) for k, v in out.items()}      # (no -0.0)
