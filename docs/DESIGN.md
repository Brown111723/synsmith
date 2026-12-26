# Synsmith: design

Synsmith is the Tracksmith family's synthesizer, formerly Keysmith. It runs as its own plug-in (VST3, standalone)
and is built into Tracksmith. It is made for dark, heavy, rhythmic music: game and film scores (Call of Duty, Dune,
Doom) and bands like Katatonia and Nine Inch Nails.

## Where the code lives

```
rigsmith  (effects, wavetable/sample banks, the original two-oscillator synth)
   ^            ^
synsmith     kitsmith      (each one pins a Rigsmith release, and builds alone as a plug-in)
   ^            ^
   tracksmith              (pins all three; when Synsmith or Kitsmith is built inside it, they use
                            Tracksmith's own Rigsmith, so there is only ever one copy)
```

Each repo builds a `<name>_core` list of sources that a parent project can add. Standalone it fetches Rigsmith
itself.

## The sound

A patch has up to **4 layers**. Each layer runs one **engine** and can switch to another without losing its
place: its key and velocity range, level, pan, tune and effects stay. The layers are mixed, then go through the
**master effects**.

The engines (sound synthesis types):

| Engine | What it is |
|---|---|
| Classic | the original Keysmith voice: two wavetable/sample oscillators, filter, two envelopes (every old patch is a one-layer Classic patch) |
| Virtual Analog | supersaw, sync, PWM, ladder filter |
| FM | 4 operators, algorithms, feedback, phase modulation |
| Phase Distortion | Casio CZ-style resonant and pulse waves |
| Additive | up to 64 partials: tilt, odd/even, stretch (inharmonicity), spectral motion |
| Wavefolder | West Coast: triangle core, folder, low-pass gate |
| Vector | four sources on an XY plane, morphed by a path |
| Granular | grain clouds over any sample in the banks |
| Physical: String | Karplus-Strong / digital waveguide string (plucked, bowed, struck) |
| Physical: Modal | banks of tuned resonators: bars, plates, bells, metal, glass, skins |
| Physical: Tube | blown waveguide: flutes, brass-like, drones |
| Formant | FOF-style voices, vowel morph, choirs |
| Noise / Spectral | filtered noise, resonator banks, spectral freeze |
| Ring / AM | carrier by modulator: ring, AM, feedback AM |
| Linear Arithmetic | a sampled attack (a hit, a clang, a breath) on a synthesised sustain |
| Wave Terrain | a path across a 2D surface: evolving, alien timbres |

Every layer has the same voice section after its engine: a filter (the Classic filter types), an amp envelope and
a mod envelope, so switching engines keeps the feel of the patch.

## Playing it

(Built in 1.1: the layers, the 15 engines below Classic except Granular, EASY / SYNTH / EFFECTS as described. A
layer is a path of a parallel split whose chain starts with its source; effects after the split are the master
chain - see `Source/SynsmithLayers.h`.)

- **EASY page**: the patch name and browser, a large **XY morph puck** (it crossfades and reshapes the four layers;
  the corners are the layers), **8 macros** (named per patch: Tone, Grit, Motion, Space, Bite, Width, Body, Chaos),
  and **dice** everywhere: whole patch, each layer, each effect chain.
- **ADVANCED page**: a tab per layer (engine, voice, its effect chain), the master chain and the modulation.
- **Effects**: each layer has its own chain, plus a master chain. Effects are listed on the left. Drag one onto a
  chain to add it, or onto an effect to replace it. Drag effects to reorder them. Right-click an effect to replace
  it, bypass it, dice it or remove it. Lock icons stop the dice touching a layer, an engine or a chain.
- **Motion**: the rhythmic, multi-module effect (step gate, delays, reverbs, rhythmic convolution, filters). It is
  in Synsmith, Rigsmith and Tracksmith.

## Library

- Categories and tags as in the Keysmith brief (instrument, character, mood, role, intensity, sound design,
  engines), favourites, and dice that follow the browser's filter.
- Sources: the existing banks, plus designed hits, clangs, metals, Foley-style textures, drones, risers and
  wavetables, rendered by scripts in `Tools/sounds` (CC0), plus CC0/CC-BY packs where the licence allows.
- Presets lean dark, heavy and rhythmic: industrial pulses, braams, metallic hits, distorted basses, tense drones,
  Reznor-style broken pianos and textures, Katatonia-style melancholic pads and clean leads.
