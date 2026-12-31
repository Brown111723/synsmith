#pragma once

#include "Synsmith.h"
#include "Engine/Judge.h"

namespace ts
{
/** Synsmith's dice, away from its window (so the app and the tests roll the same way). Keys:
      "timbre:<layer>" "amp:<layer>" "freq:<layer>" "rhythm:<layer>" "moves:<layer>" (what moves in it), "layer:<layer>" (all of those), "mdirt" "mfilter" "mtape" "mglue" "mplay" "mthick" "mwide" "mrhythm" (the master section),
      "mod:<source>" (a movement's shape), "moves" (every movement and what it moves), "blend" (the pad's path), "macros",
      "route:<block>:<knob>" (how far one is pushed), "fxchain" (master) "fxchain:<layer>" "fx:<id>".
    A locked key is left alone, by itself and as part of anything bigger. A rolled layer comes back as loud
    as it was. Message thread.

    How far: amount 0 nudges what is there, 1 puts anything there (from about a quarter on, parts begin to be replaced).
    When the dice follow the browser's filter, what replaces a part comes from the sounds it shows - and everything at once,
    past the middle, is a new sound of that kind, with its number of layers and their tuning. Nothing else rolls tuning, range or voices. */
namespace syndice
{
rig::LayerBlock* source (rig::Engine&, int layer);
void roll (SynsmithProcessor&, const juce::String& key, juce::Random&, float amount = 1.0f);
/** Everything that isn't locked, as one undo step. */
void rollAll (SynsmithProcessor&, juce::Random&, float amount = 1.0f, rig::judge::Traits* heard = nullptr);
/** Many rolls of everything, made and listened to on other threads (Judge.h), and one of them put in place (one undo step). */
std::unique_ptr<rig::judge::Contest> contest (SynsmithProcessor&, float amount, int howMany = 40, double seconds = 6.0);
void put (SynsmithProcessor&, const rig::judge::Entry&);
/** What there is to hear in the sound as it is, what it is for, and the keys it is tried with. */
rig::judge::Traits hear (SynsmithProcessor&);
/** Points off for more dirt, or more chopping and scattering, than was asked for. */
float roughness (SynsmithProcessor&);
rig::judge::Job jobOf (const SynsmithProcessor&);
std::vector<int> keysFor (const SynsmithProcessor&);
/** The sounds the dice breed from: the browser's filter's, or all of them. */
std::vector<int> pool (const SynsmithProcessor&);
/** What the words chosen in the browser ask of the layers' effects: the word, and that in a sentence. */
std::vector<std::pair<juce::String, juce::String>> plan (const SynsmithProcessor&);
}
} // namespace ts
