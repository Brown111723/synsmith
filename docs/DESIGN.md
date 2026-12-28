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
- The dice never touch tuning, range or voices, but for the big one following a filter (a bass needs a bass's tuning).
- Quality over quantity: a sound earns its place by doing something the others don't.

## Match, and dice that follow

- A dice's amount decides, part by part, whether what is there is nudged or replaced (`swap`, `push` in `DiceParts.h`).
- With a filter, everything at once past the middle is `breed`: one sound of that kind gives the shape (layers, tuning,
  rhythms, what moves), up to three more give parts to layers that do the same job (`unlike`), all of it pushed a little.
  If nothing has everything chosen, the nearest do, the kind before the words.
- `levelSound` plays the result to one side and brings it to the loudness the shelf's sounds are at.
- `SynsmithMatch.*`: the other sound is rendered layer by layer, before its effects and with no rhythm; 24 moments of it
  become harmonic strengths over its lowest note, and those a wave written into the project itself (`LayerBlock::cutRef`,
  about 4 KB). Then `breed` for the job, and the wave, materials, dirt, room, tape and path times go in.
- The instruments find each other through `rig::kin` (Rigsmith, `Engine/Kin.h`): a `Member` has a name, its track and its
  sound as a tree, the same for a Synsmith, a Kitsmith and a Rigsmith. The same program only. A host that keeps plug-ins apart
  needs a kept sound (`Kept/*.xml` in the settings folder).

## Hearing other tracks

- `rig::kin::Wire` (Rigsmith, `Engine/Wire.h`): each instrument leaves its sound on a ring, one per part, written only while
  someone listens. An `Ear` reads it without locks: this block if the other has played already, else the last one.
- What an ear hears is saved as id, track and part, so renaming or copying a track doesn't lose it. It belongs to the
  project, not to the sound: loading or rolling a sound leaves it alone, and so does Make room (`Engine::duckDb`).
- `TrackMod` is the modulation source; `RigBuses::heard` carries the same audio to a layer's "Modulated by" and to
  Rigsmith's Resonator.
- A guitar rig has no layers: its SOUND carries a wave cut from what was played last, run again through a copy of the rig, or
  from a pluck if nothing was (`Engine/RigMatch.h`).
