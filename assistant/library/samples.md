# Where sounds come from

- The user's sample library is ~/Documents/SAMPLES. The best one-shots are in SAMPLES/PERCUSSION/SPLICE: look there first for drums (kicks, snares, claps, hats, percussion). list_library("samples", "...") searches it by words in the path, Splice first, then the rest of SAMPLES, then the app's own Supercollider/Samples.
- File names carry most of what is known (kind, sometimes key or BPM, often "warm", "dusty", "tight"). Measurements (length, decay, brightness, pitch) come in a later version; say when a choice needs listening.
- Freesound is integrated (the SC Freesound node and the sample browser's Freesound tab): sounds can be searched with filters (one-shot or loop, MIDI note, BPM, licence such as CC0), auditioned as previews, and kept as originals when logged in, copied into Samples/Freesound with credits. Suggest it when the local library has nothing that fits.
- A sample is loaded onto a SampleBox pad (drop it on the pad's row in the SampleBox window, or the pad's Load).
