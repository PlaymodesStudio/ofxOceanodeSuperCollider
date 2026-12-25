# OceanodePrimitives

Small reusable DSP kernels; no complete instrument or preset lives here.
Build universal macOS extensions with `bash build.sh [SuperCollider source]`.
Install the `.sc` and `.scx` together. Requires no third-party runtime.

- `CompensatedSVF`: input, Hz, resonance 0..1, type HP/BP/LP. Two integrators
  with frequency/damping compensation and FIR input correction.
- `ZdfSVF`: input, Hz, Q, type LP/BP/HP/notch (note: not CompensatedSVF's order).
  Linear trapezoidal SVF (Simper), double state; BP is 0 dB at its centre, the
  notch is input minus that BP. Safe under audio-rate frequency and Q changes.
- `FilteredFeedbackDelay`: input, milliseconds, signed feedback, filter Hz,
  resonance, HP/BP/LP, wet fraction. Four-point interpolation and one-sample
  filtered feedback. Allocates a two-second buffer at creation, never in `next`.
- `EventADSRKernel`: separate retrigger and held gate, attack/decay/release in
  milliseconds, sustain and peak. Linear attack; exponential decay/release
  time constants. On retrigger, starts from the current envelope level.
- `AsymmetricFollower`: rise/fall times in seconds, first-order Euler follower
  with half-time convention. Used for audio-rate dB dynamics.
- `CongruentialRandomKernel`: explicit wrapping 32-bit recurrence
  `state = state * 1103515245 + 12345`, signed bipolar output. Triggered mode
  advances on positive edges; sample mode advances every sample; seeded sample
  mode rewrites the integer seed before every sample. Seed changes and reset
  edges reset state. Continuously connecting an audio seed therefore has a
  different result from seeding once and generating white noise.

- `RegisterNoise`: Reaktor's Noise module, binary noise from the 32-bit shift
  register `b[n] = b[n-19] ^ b[n-27] ^ b[n-32]` (+1 for a set bit, -1 for a
  clear one) whose state is a function of a position in samples,
  `p = (position + fine) * scale` (summed in double). It starts at `round(p)`,
  jumps there on a rising edge of `resync`, and on a rising edge of `check` only
  if it is more than `tolerance` samples away; between jumps one step per sample.
  Jumps are GF(2) matrix powers (tables built at plugin load), never a loop over
  `p`. Position 0 is the register Reaktor starts from (state 0x4154ABEB, the
  next 32 bits, first on top). Used by the `RegisterNoise` SynthDef with the
  transport's position; tests in `tools/sandglassdust/extras/`.

The SVF, interpolation, parabolic crossfade, envelope stages and follower were
reconstructed from the local Reaktor graph/DSP. Their public interfaces use
physical units and describe their behavior. Provenance is retained here for
maintenance; the library/browser names are independent of any ensemble.

`tools/organism_microdel/check_random.py BUILD_DIR` checks known integer vectors,
held triggers and continuous seeding in scsynth with block sizes 1 and 64.
