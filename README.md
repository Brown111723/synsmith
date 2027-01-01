# Synsmith

Synsmith is a synthesizer for sounds that haven't been heard before: steel beams bowed until they turn into gongs,
glass that breathes, cables singing in the wind, waves that take two minutes to come round. It is made for dark,
heavy, slowly moving music - game and film scores, industrial, metal. It runs as a VST3 instrument and a standalone
app.

**Version 0 is a fresh start.** Projects and presets from Synsmith 1.x don't carry over.

## Four layers, each one thing

A sound is up to four layers. Each is one **wave**, one **modelled object** or one **sample** of your own, seen in three columns:

- **Timbre** - a wavetable drawn as a landscape, with the path a note takes across it; or the object itself, with
  where it is struck and where you are listening from
- **Amplitude** - the note's real waveform with its ADSR drawn over it (attack down to 0.1 ms; Shift for fine)
- **Frequency** - the note's real frequencies over time, with the filter's own ADSR as the edge between bright and
  dark, and the range the layer keeps. Or the same as a spectrum

Under them, what belongs to the whole layer: its **rhythm**, what moves in it, and another layer to drive it. **Dirt**
comes in eight kinds and works on each note by itself, so a chord stays a chord however hard it is driven. **Analog**
makes every voice a little different: its tuning, its filter, its timing.

**Browsers with pictures** for waves, objects, rhythms, dirts, loudness envelopes, filter envelopes and filters. Point at one to try
it on the keys you're holding, click to keep it. Draw your own wave, load a file, keep your own envelopes.

## Rhythm

Every layer has up to sixteen steps, each with a level and a pitch. **Gate** chops the sound. **Strike** plays the keys
you hold again on every step, so one key is a beat, and four layers are a drummer. Give the layers different numbers of
steps and they drift apart and meet again.

A layer can have its own pattern, or be in step with another layer or with the master's. Turn any of them off with its
light, or all of them at once from the panel's menu. Patterns lock to the song's beat, or start with the key.

## The objects

Worked out as they sound, no recordings. Each kind slides between two objects, in any material from flesh to steel,
from five centimetres to fifty metres, and every knob can move while it rings:

| Kind | From | To |
|---|---|---|
| Bars and plates | girder | sheet |
| Bells and gongs | bell | gong |
| Strings and cables | string | bridge cable |
| Skins | drum | room-sized membrane |
| Pipes and throats | pipe | throat |
| Springs and chains | spring | chain |

Hammer them, pick them, bow them, blow them, or let another layer set them ringing.

## Your own sounds

Choose **Sample** on a layer and point Synsmith at the folder your loops, hits and sounds are in. It listens to each one and
sorts them: hits, loops, pulses, tones and noise, each with its tempo and its note. Click one to put it on the layer, or drag
it onto any of them. They stay where they are, on your computer; nothing is copied or sent.

A sample plays **Whole**, as a **Loop**, **Stretched** (in time with the song, at any pitch), as a cloud of **Grains**, or cut into
**Slices**, a hit on every key from C1. **Into a wave** turns a moment of it into a tone you can play. After that it is a layer like
any other. The dice use them too: choose *Samples* in Browse and at least one layer is yours.

## The dice

From the middle of the big dice on, it makes up to forty sounds, listens to each to one side, leaves out what is squashed, hissy, dull or
silent, and offers the best three. Like and Not for me teach it what you are after. Right-click the dice for the first one that comes
instead. Your own sounds go to the jobs they suit: held notes and textures into pads and drones, loops into beats, a drum loop under a pad
only now and then.

## The pages

- **Browse** - 399 sounds, and **Init**: one plain saw to start from, by kind and by tag. The dice can follow what you've filtered
- **Master** - everything that belongs to the whole sound: a pad that blends the layers, by hand or along a path you
  draw; eight macros that lean it without moving any knob; a filter with its own envelope and key tracking; a rhythm for
  the layers to follow; dirt; tape (warble, flutter, age, dropouts, stop); glue; how every layer is played (glide,
  mono, analog, tune); **Thicker** (unison and octaves for every layer at once); **Wide** (Dimension, width, mono below); and a
  mixer for the four layers with Synsmith's own volume at its right, which stays put when the sound changes. Each part has its own light
- **Sound** - the selected layer. Waves, objects and your samples alike have unison (up to eight voices, detune, spread) and an octave
  below and above for weight
- **Modulation** - three paths you draw (up to ten minutes long), chaos, three LFOs, steps, three envelopes, and what
  your hands do. Drag one over a page's tab and onto any knob there
- **Effects** (each on all of the sound, a range of it, or only its hits or what rings) - every layer's own chain and the master's side by side. Click an effect to open it below; drag them about,
  from one layer to another too

Every part has a **dice** (roll just that) and a **lock** (no dice touches it). Where you click the dice is how far it
goes: a nudge at its left edge, anything at its right. A rolled layer comes back as loud as it was. The words chosen in Browse decide the
effects as well: *distorted* puts dirt on two layers, *rhythmic* puts Motion on one and an echo on another.

Choose a kind of sound in Browse and the dice follow it: parts come from sounds like that, and the big dice, past its
middle, makes a new sound of that kind, with its own number of layers and their tuning. Otherwise tuning never rolls.

**Match** makes a sound that belongs with another one. Put a pad on one track, open Synsmith on the next, choose Bass in
Browse and press Match: a wave is cut out of the pad and played by the bass, with the pad's materials, dirt, room and
speeds, and a plain low layer under it. It matches any other Synsmith, Kitsmith or Rigsmith open in the same program
(in Tracksmith, by its track's name), this sound itself, any
sound in the library, or one you kept earlier. Left to right, again, is close to distant.

**Whole song** (at the top of Match's menu): a pad, a bass, a machine and drums that grow from one sound, each with its dice and its lock, from close
family to distant cousins. In Tracksmith the tracks that are missing are added, and one Ctrl+Z takes it all back.

## Your own objects

Hit something real: a gate, a glass, a radiator. **Make your own** in the object browser listens to a recording of it (or catches a hit from a
microphone on another track), finds the tones it rings with and how long each lasts, and it is an object like any other: strike it, bow
it, blow it, scrape it or play guitar through it; bigger, longer, pulled into tune. Keep it, and it is on the shelf in every project.

## Played by a guitar

**Guitar**, in Playing on the Master page: choose a track, and its playing plays Synsmith. Single notes are followed, down to about a low C;
picking harder opens the sound, a palm mute shortens and darkens it, a bend bends it, a note left to ring opens a room. Or **Just
rhythm**: the keys you hold, or a clip's chords, struck in your rhythm. **Keep as a MIDI clip** (in Tracksmith) turns it into notes.

## Other tracks, live

**Track A** and **Track B** on the Modulation page listen to another track while it plays: a kick can shut the filter, a
guitar can open it, a snare can throw a macro. From a Kitsmith, choose one drum by itself. **Make room** dips the whole
sound while Track A plays, and stays with the track when you change the sound. A layer can be modulated by another track too:
set a modelled object's strike to Layer and a guitar rings it. (In Tracksmith, or any host that runs them in one program.)

## Building

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Synsmith_Standalone Synsmith_VST3
```

Synsmith builds on [Rigsmith](https://github.com/brown111723/rigsmith), pinned in `CMakeLists.txt`. Local checkouts
skip downloads: `-DSYNSMITH_JUCE_DIR`, `-DSYNSMITH_RIGSMITH_DIR`, `-DSYNSMITH_NAM_DIR`, `-DSYNSMITH_EIGEN_DIR`.
`-DSYNSMITH_TESTS=ON` adds `SynsmithTests` (every sound builds, plays, sits level and dies away; dice, locks, saving);
`SynsmithTests --trim` levels the library, `--render <folder>` writes it out as audio.

## Licence

AGPL-3.0, like Rigsmith. The wave banks are CC0: see Rigsmith's `Resources/keys`.
