#pragma once

#include "Synsmith.h"

namespace ts
{
/** Synsmith's dice, away from its window (so the app, Claude and the tests roll the same way).
    Keys: "oscA" "oscB" "engine" "filter" "amp" "env2" "master" "source" "fxchain" (master) "fxchain:<layer>" "fx:<id>". A locked key is left
    alone; "oscA:src" / "oscB:src" keep that oscillator's sample or wavetable while the rest of it rolls.
    Message thread. */
namespace syndice
{
/** The selected layer's source (layer -1: the first source anywhere). */
rig::Block* source (rig::Engine&, int layer = -1);
std::vector<rig::Block*> effects (rig::Engine&);
void rollPanel (SynsmithProcessor&, const juce::String& key, juce::Random&);
/** Everything that isn't locked, as one undo step. When the browser's filter is set (and the dice follow it),
    the roll breeds from the patches it lets through: one patch is the base, parts come from another, and
    everything is nudged a little - so a roll stays in the character the tags ask for. */
void rollAll (SynsmithProcessor&, juce::Random&);
/** The patches the dice breed from: the filter's, or none when it's empty or the dice don't follow it. */
std::vector<int> pool (const SynsmithProcessor&);
/** One part from a patch ("oscA", "oscB", "filter", "amp", "env2", "master", "fxchain"), nudged by `nudge` (0..1). */
void takeFrom (SynsmithProcessor&, int patch, const juce::String& key, juce::Random&, float nudge);
}
} // namespace ts
