"""Reaktor's fader quantization for the PolyComb 10 ensemble (osc_filters spec, section 0.1; verified on Reaktor).

A fader does not use the value its position stands for: it snaps it to its step, in one of two ways, by a flag in
its module record (fader_quant.json: lo, hi, step, grid, flag for every fader of the ensemble):
    flag 10 (the newer faders): round to the step
    flag 0  (the older ones):   snap the 0..1 position to its grid (127, 128 ...), then FLOOR to the step
`fader(reader, path)` gives the value Reaktor plays for a preset (neutral rule included, through the Reader).
"""
import json, math, os

HERE = os.path.dirname(os.path.abspath(__file__))
_Q = None


def table():
    global _Q
    if _Q is None:
        _Q = json.load(open(os.path.join(HERE, 'fader_quant.json')))
    return _Q


def quantize(props, norm):
    lo, hi, step = props['lo'], props['hi'], props['step']
    v = lo + norm * (hi - lo)
    if not step:
        return v
    if props.get('flag') == 0 and props.get('grid'):
        g = lo + round(norm * props['grid']) / props['grid'] * (hi - lo)
        v = lo + math.floor((g - lo) / step + 1e-6) * step
    else:
        v = lo + math.floor((v - lo) / step + 0.5) * step
    return round(v, 6)


def fader(reader, path, default=None):
    """The fader's value as Reaktor plays it (its own units), or `default` if the preset has no such control."""
    props = table().get(path)
    if props is None:
        v = reader.value(path, default)
        return default if v is None else v
    v = reader.value(path)
    if v is None:
        return default
    lo, hi = props['lo'], props['hi']
    if hi == lo:
        return v
    return quantize(props, min(1.0, max(0.0, (v - lo) / (hi - lo))))
