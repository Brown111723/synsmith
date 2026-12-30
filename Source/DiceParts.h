#pragma once

#include "SynsmithDice.h"
#include "SynsmithLayers.h"
#include "Library.h"

namespace ts::syndice
{
// What the dice and Match are both made of. (Inside; SynsmithDice.h and SynsmithMatch.h are the ways in.)
using L = rig::LayerBlock; using R = rig::RhythmIds; using M = rig::MasterBlock;

float somewhere (juce::Random&, float lo, float hi);
/** A little either way, in knob travel; choices and tuning stay, and what is off mostly stays off. */
void nudge (rig::Block&, int param, juce::Random&, float by);
/** How far a dice at this amount pushes what is there, and how likely it is to put something else there instead. */
inline float push (float amount) { return 0.05f + 0.3f * amount; }
inline float swap (float amount) { return juce::jlimit (0.0f, 1.0f, (amount - 0.25f) / 0.35f); }

/** A sound off the shelf, built to one side, to take parts from. */
struct Parent
{
    Parent (rig::Engine&, int patch);
    int patch;
    std::unique_ptr<rig::Chain> chain;
    std::vector<rig::LayerBlock*> layers;
    std::vector<std::vector<rig::Block*>> fx;       // each layer's own
    rig::MasterBlock* section = nullptr;
    std::vector<rig::Block*> master;                // on everything
};

/** Copies a block's settings into a new one with a name of its own. */
std::unique_ptr<rig::Node> copyOf (rig::Engine&, const rig::Block&);
float loudnessOf (const rig::LayerBlock&);
/** Brings a layer to a loudness (and if it came out silent, to where it can be heard). */
void settle (rig::LayerBlock&, float loudness);
/** Brings the whole sound to the loudness the shelf's are at, by playing it to one side (not when a layer is locked: its
    level is its own). */
void levelSound (SynsmithProcessor&, rig::judge::Traits* heard = nullptr);
/** A new sound of the kind the browser is showing: the shape of one of those sounds (its layers, what each is for, its
    rhythms), with parts from others of them, everything pushed a little. Locked parts stay. */
void breed (SynsmithProcessor&, juce::Random&, float amount);
/** What the browser's choice is called when there is one of it: "bass", "pad"... */
juce::String oneOf (const SynsmithProcessor&);
/** New movements for a layer that has become something else (locked ones stay). */
void newMoves (SynsmithProcessor&, int layer, juce::Random&);
/** Anything about this layer the dice may not touch. */
bool held (const SynsmithProcessor&, int layer);
} // namespace ts::syndice
