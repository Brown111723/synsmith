#pragma once

#include "Synsmith.h"

namespace ts
{
/** Synsmith's dice, away from its window (so the app and the tests roll the same way). Keys:
      "timbre:<layer>" "amp:<layer>" "freq:<layer>" "rhythm:<layer>" "moves:<layer>" (what moves in it), "layer:<layer>" (all of those), "mdirt" "mfilter" "mtape" "mglue" "mplay" "mrhythm" (the master section),
      "mod:<source>" (a movement's shape), "moves" (every movement and what it moves), "blend" (the pad's path), "macros",
      "route:<block>:<knob>" (how far one is pushed), "fxchain" (master) "fxchain:<layer>" "fx:<id>".
    A locked key is left alone, by itself and as part of anything bigger. Tuning, range and voices never roll, and a rolled layer comes back as loud
    as it was. Message thread. */
namespace syndice
{
rig::LayerBlock* source (rig::Engine&, int layer);
void roll (SynsmithProcessor&, const juce::String& key, juce::Random&);
/** Everything that isn't locked, as one undo step. */
void rollAll (SynsmithProcessor&, juce::Random&);
/** The sounds the dice breed from: the browser's filter's, or all of them. */
std::vector<int> pool (const SynsmithProcessor&);
}
} // namespace ts
