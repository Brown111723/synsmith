# Synsmith

Synsmith is the Tracksmith family's synthesizer (it used to be called Keysmith). It runs on its own, as a
standalone app and a VST3 instrument, and it's built into [Tracksmith](https://github.com/brown111723/tracksmith).

It's built for dark, heavy, rhythmic music: game and film scores, industrial, metal, and melancholic rock.

- **302 patches in 13 categories** (Industrial & Mechanical, Cinematic & Hybrid, Metal & Heavy Rock, Dark &
  Atmospheric, Bass, Leads, Pads, Keys, Plucks & Sequences, Guitars & Organic, Sound Effects, Strings, Choirs /
  Brass / Winds), each with a description and tags
- A **browser** by category, name, tags (instrument, character, mood, role, intensity, sound design), oscillator
  configuration and favourites, and **dice that follow it**: filter to Metal + Distorted and every roll breeds a
  new sound from those patches. Locked parts stay put.
- Two oscillators, each a wavetable or a sample (classic, time-stretch or granular); filters, envelopes,
  modulation, up to four layers on a split, and Rigsmith's effects
- Your favourites and saved patches are shared between Synsmith on its own and inside Tracksmith

Where it's going (see [docs/DESIGN.md](docs/DESIGN.md)): four layers of interchangeable synthesis engines (FM,
additive, physical modelling, granular, formant, wavefolding and more), an EASY page with an XY morph puck and
macros, an ADVANCED page, a chain of effects per layer plus a master chain, and a much bigger library.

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
