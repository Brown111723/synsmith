# Synsmith: how it is put together

## Rigsmith underneath

Rigsmith provides the engine (chains, splits, undo, effects, modulation). Three parts exist for Synsmith:

- `Engine/Model.*` - `ModelVoice`, one modelled object. Bars, bells, skins and springs are 48 resonances, each twice a
  hair apart; strings and pipes are waveguides. A bigger object has more of its tones below the note, and settles on
  whole ones so it stays in tune. Loud gongs push energy up into their high modes; loose things rattle and land twice.
- `Engine/Layer.*` - `LayerBlock`, one layer: a wave or a model, amplitude, dirt (`Dirt.h`), filter, range, rhythm. Layers
  leave their sound on `RigBuses::layers` for the ones they drive.
- `Engine/Rhythm.*` - `RhythmPlayer`: sixteen steps that gate the sound or strike the held keys again. Every chunk each
  layer, and the master, leaves its *own* pattern on `RigBuses::patterns`; a follower reads its target's own pattern, so
  two layers that follow each other can't chase their tails.
- `Engine/Master.*` - `MasterBlock`, after the layers' split and before the effects (dirt, filter, tape, glue, rhythm; and
  how the layers are played, which goes to them over `RigBuses::playing`), and `CloudBlock`, the grain cloud as an effect.
- `Engine/Modulation.*` - sources beyond the guitar rig's (paths, chaos, velocity, wheel, pressure, key, random), and
  `PlayBlock` (the pad and the macros). Macros add to what modulation does; they never move a knob.

## Synsmith

- `Library.*`, `Patches.cpp`, `Patches2.cpp`, `Patches3.cpp` - the sounds as text, envelopes, rhythms, objects. `LibraryTrims.inc` is written by the tests.
- `SynsmithDice.*` - every dice, by key. A rolled layer is rendered before and after and brought back to its loudness.
- `Preview.*` - one note of one layer, offline: the pictures and the dice use it.
- `Ui.*` (controls, the shelf, the portrait), `SoundPage`, `MotionPages` (Master, Modulation), `MasterParts` (rhythm panel,
  dirt and filter shelves, lights), `EffectsPage`,
  `SynsmithEditor` (window, layer strip, Browse). Drawn at 1280 x 880 and scaled.

## Rules

- One oscillator per layer. If a sound needs two, it needs two layers.
- No recordings.
- The dice never touch tuning, range or voices.
- Quality over quantity: a sound earns its place by doing something the others don't.

## Next (agreed ideas, not built yet)

- **Dice, subtle to wild.** Where a dice is clicked sets how far it goes: left edge a nudge, right edge anything goes. It lights from left to right under the mouse. Every dice.
- **Match**, a button beside the dice. Makes a sound that belongs with another one: pick the kind wanted in Browse (say bass, pulsing, dark), pick which Synsmith to match, press.
  - The other sound comes from any Synsmith open in the same process (a shared list of instances, by track name when the host gives one); where the host keeps plug-ins apart, from a saved sound.
  - Made from: a wave cut from the other sound rendered before its effects, its materials, dirt and movement speeds, and a donor preset from the Browse filter for the job (envelope, rhythm, register). A clean low layer is made separately for basses.
  - Sound only. Notes, key and making room in the mix are Tracksmith's part, later.
- **Dice follow the Browse filter in full** (proposed, awaiting a yes): rhythm, movement, effects, master and number of layers too, with rules for each category.
