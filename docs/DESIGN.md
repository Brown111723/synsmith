# Synsmith: how it is put together

## Rigsmith underneath

Rigsmith provides the engine (chains, splits, undo, effects, modulation). Three parts exist for Synsmith:

- `Engine/Model.*` - `ModelVoice`, one modelled object. Bars, bells, skins and springs are 48 resonances, each twice a
  hair apart; strings and pipes are waveguides. A bigger object has more of its tones below the note, and settles on
  whole ones so it stays in tune. Loud gongs push energy up into their high modes; loose things rattle and land twice.
- `Engine/Layer.*` - `LayerBlock`, one layer: a wave or a model, amplitude, filter, range, pulse, cloud. Layers leave
  their sound on `RigBuses::layers` for the ones they drive.
- `Engine/Modulation.*` - sources beyond the guitar rig's (paths, chaos, velocity, wheel, pressure, key, random), and
  `PlayBlock` (the pad and the macros). Macros add to what modulation does; they never move a knob.

## Synsmith

- `Library.*`, `Patches.cpp` - the sounds as text, envelopes, objects. `LibraryTrims.inc` is written by the tests.
- `SynsmithDice.*` - every dice, by key. A rolled layer is rendered before and after and brought back to its loudness.
- `Preview.*` - one note of one layer, offline: the pictures and the dice use it.
- `Ui.*` (controls, the shelf, the portrait), `SoundPage`, `MotionPages` (Play, Modulation), `EffectsPage`,
  `SynsmithEditor` (window, layer strip, Browse). Drawn at 1280 x 880 and scaled.

## Rules

- One oscillator per layer. If a sound needs two, it needs two layers.
- No recordings.
- The dice never touch tuning, range or voices.
- Quality over quantity: a sound earns its place by doing something the others don't.
