# MicroSpace and Box reverbs

`microSpace.scd` and all Box reverbs share `OceanodeMicroSpace`, in
`synthdefs/Oceanode/oceanodeMicroSpace.sc`. The standalone MicroSpace keeps
its native six controls and original DSP behavior.

Since 2026-11-30 no Box uses it as its reverb stage: the Boxes and MixerPro's
strips use SpaceMaster (`mixerProRvb<N>`), and SampleBox has the same tank inside
its in-place `SampleBoxReverb_N`. `boxMicroSpace<N>` is still compiled by
`Defaults/MixerPro/mixerpro.scd` for the tests here. PhysicalBox's additional
Space stage, its WIP prototype and SynthPercBox still use the core.

Existing parameter names and preset data remain usable. The adapter maps Size
0–60 to MicroSpace 0–100, retains the separate Decay RT60 override and the
external Predelay/Spread/Lowpass controls, maps damping to MicroSpace's negative
Lo/Hi shelves (limited to 12 dB), and maps Mod Rate × (Spin + Wander) × 2 to
MicroSpace Mod (limited to 0–1). Position and Mix use MicroSpace's parabolic
crossfades. Bypass gates excitation and restores dry while the tail rings out.
GrainBox and AdditiveBox now send scalar reverb controls; EQ/Echo remain vectors.

PhysicalBox Space maps Time 0–1.2 to Size 0–100, Diffusion to Mod, Damp and Low
Cut to negative Hi and Lo shelves. Freeze stops excitation, removes feedback
shelf damping, and sets tank feedback gain to unity. Speaker pairs process
independently; an odd final channel uses its own pair and keeps the left output.

Recompile MixerPro, SampleBox, PhysicalBox and MicroSpace after installing the
updated Oceanode class library, then reload SynthDefs in the application.

Validation:

```sh
python3 tools/microspace/model_test.py
python3 tools/microspace/box_test.py
```
