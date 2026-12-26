# Synsmith

Synsmith is the Tracksmith family's synthesizer (it used to be called Keysmith). It runs on its own, as a
standalone app and a VST3 instrument, and it's built into [Tracksmith](https://github.com/brown111723/tracksmith).

It's built for dark, heavy, rhythmic music: game and film scores, industrial, metal, and melancholic rock.

- **Up to four layers**, each any kind of synthesis, mixed freely in one patch: Classic (two wavetable / sample
  oscillators), Sampler, or one of 15 engines - Virtual Analog, FM, Phase Distortion, Additive, Wavefolder,
  String, Modal, Tube, Formant, Noise / Resonator, Ring / AM, Linear Arithmetic, Wave Terrain, Scanned, Vector
- **EASY page**: an XY morph pad (a corner per layer), eight macros that move the whole patch (Bright, Bite,
  Attack, Tail, Dirt, Width, Space, Motion) and dice for everything, the layers, the morph and the macros
- **SYNTH page** for the layer you pick: its oscillators or engine, filter, envelopes and voice
- **EFFECTS page**: every effect in a list on the left. Drag one between effects to add it, or onto an effect to
  replace it. Each layer has its own chain, then a master chain. Drag titles to reorder or move effects between
  chains; right-click for replace, bypass, dice, lock, duplicate, move, remove.
- **458 patches in 13 categories** (Industrial & Mechanical, Cinematic & Hybrid, Metal & Heavy Rock, Dark &
  Atmospheric, Bass, Leads, Pads, Keys, Plucks & Sequences, Guitars & Organic, Sound Effects, Strings, Choirs /
  Brass / Winds), 27 of them multi-engine, each with a description and tags
- **200 designed sources made in code** beside the recorded banks: 100 wavetables (Dark, Metal, Vocal,
  Aggressive, Digital) and 100 sounds (Metals, Clangs, Impacts, Foley, Drones, Risers & FX, Industrial, Dark
  Instruments), with 129 patches built on them
- A **browser** by category, name, tags (instrument, character, mood, role, intensity, sound design), oscillator
  configuration and favourites, and **dice that follow it**: filter to Metal + Distorted and every roll breeds a
  new sound from those patches. Locked parts stay put.
- Your favourites and saved patches are shared between Synsmith on its own and inside Tracksmith

- **Motion**, a VAST-style rhythm machine: a 16-step gate with pump, a moving filter, two synced echoes, and a
  convolution space with 22 impulse responses (rooms, tempo-locked rhythmic IRs, metal / rust / grain textures),
  in any of eight orders

Where it's going (see [docs/DESIGN.md](docs/DESIGN.md)): granular and spectral engines, and a much bigger library
of designed sources and presets.

## Building

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Synsmith_Standalone Synsmith_VST3
```

Synsmith builds on [Rigsmith](https://github.com/brown111723/rigsmith), pinned in `CMakeLists.txt`. Local
checkouts skip downloads: `-DSYNSMITH_JUCE_DIR`, `-DSYNSMITH_RIGSMITH_DIR`, `-DSYNSMITH_NAM_DIR`,
`-DSYNSMITH_EIGEN_DIR`. Projects that build Synsmith in include `cmake/SynsmithSources.cmake`.

## Licence

AGPL-3.0, like Rigsmith and Tracksmith. The sound banks are CC0: see Rigsmith's `Resources/keys`.
