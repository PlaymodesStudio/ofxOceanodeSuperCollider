# OceanodeGraph: compiled control-rate graphs as one UGen

`ugens/OceanodeGraph` is a server plugin that runs a compiled SynthDef's
control-rate graph as a program, computing only what its outputs need. It plays the
original's samples exactly: every op is SuperCollider 3.13.0's own control-rate code
(the server's UGen set), constructor included, and the random draws happen in the
original order. Used for the shared Box LFOs (`ModLfoX<n>`, `ModLfoXE<n>`), where it
costs about half the original with one LFO model selected (2026-12-26).

- `convert.py IN OUT`: rewrites a compiled def (same name, controls, outputs); exit 2
  when the def uses an op the UGen does not implement (listed in `OPS`).
- `nulltest.py ORIGINAL CONVERTED [--quick]`: renders both with the app's
  `scsynth -N` over the LFO settings and compares every sample; prints instructions
  retired (CPU independent of machine load). Exit 0 when all cases are identical.
- `../../ugens/OceanodeGraph/build.sh`: builds the plugin. It must be built without
  fused multiply-add (`-ffp-contract=off`), as the official 3.13.0 UGens are.

Install: the `.scx` into the app's `data/Supercollider/Extensions/OceanodeGraph/`
(and `~/Library/Application Support/SuperCollider/Extensions/OceanodeGraph/` for
tools using /Applications' scsynth). Replace it by writing a new file and renaming it
over the old one: overwriting a loaded plugin in place gets processes killed by macOS
code signing. Without the plugin, scsynth refuses a converted def ("UGen
'OceanodeGraph' not installed").

Not in the build pipeline yet: a Sync or "Compile everything again" rebuilds the
plain defs from source (same sound, without the saving); run `convert.py` again after.
