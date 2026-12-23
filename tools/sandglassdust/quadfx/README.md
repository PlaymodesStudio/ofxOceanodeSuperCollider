# quad_fx.ens as regular SynthDefs

The Reaktor effect after PolyComb A / B (tracks 13, 14) and on the QuadFX track (10), rebuilt from existing SynthDefs
(`gen.py`: `quadfx_params`, `quadfx_graph`; preset 206 with `SGD_NATIVE=1`).

Ensemble: 4 inputs -> Compressor (NI Core compressor with saturation, one cell per channel: Link off) -> QuadDelay
(per channel: delay of DT sixteenths, low pass SVF after the delay, feedback from the filtered signal with gain
10^(-3 T / RT60), equal power dry / wet x 1.414) -> Micro Space (one cell per stereo pair) -> 4 outputs.

| stage | SynthDef graph | against Reaktor (test signal, stage alone) |
|---|---|---|
| compressor | per channel: ChannelMapper (that channel only) -> SaturatingCompressor; AudioMerge | residual -53 dB or lower |
| delay | dry + (CompensatedSVF -> FilteredFeedbackDelay, Mix 1 -> LinearGain wet/dry); AudioMerge; the dry gain rides on the compressor's makeup | residual -57 dB or lower (tail -37 dB) |
| reverb | MicroSpace, 4 channels (two pairs) | same level (within 0.3 dB) and decay; taps equal except one early reflection of the left side one sample apart at Size 71 (840.54 samples: Reaktor plays 840), so no null |

Facts measured:
- Reaktor's (older) faders play the position's value FLOORED to the fader's step: Size 71.65 -> 71, Thr -44.5 -> -45,
  Ratio 0.6917 -> 0.69, Gain 9.6 -> 9.5, Knee 15.5 -> 15, Lo 9.73 -> 9.5, Mix 0.173 -> 0.17 (`QSTEP` in gen.py).
- Switch values in the live state are 1-based positions: compressor "On" switches (ids 34-41) 1 = on, 2 = bypass;
  Link (30-33, 42-45) 2 = unlinked; reverb (19-22) 1 = on; delay filter outputs (1, 9, 10) 3 = low pass; delay button (id 2) > 0 = delay on.
- Tracks 13 / 14: all three stages on. Track 10: compressor and delay off, only the first pair's reverb reaches the
  track (plugin outputs 1 / 2 -> channels 1+2 / 3+4), and the track's own audio passes beside it.

Scripts (run from the scratch project folder with the render rig; paths inside are the session's):
`qsig.py` test signal, `qrun.py` Reaktor render with a state, `qpatch.py` state with controls changed (stage bypass),
`qsc.py` the SynthDef chain offline (`QOFF=comp,delay,rev`), `qan.py` / `qcmp.py` analysis and residuals.
