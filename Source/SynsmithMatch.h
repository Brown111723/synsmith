#pragma once

#include "Synsmith.h"

namespace ts
{
/** Match: a sound that belongs with another one. The kind of sound (its layers, envelopes, rhythm, register) comes from
    what the browser is showing, or from the sound that is there; what it is made of comes from the other. */
namespace match
{
/** What a sound is made of, enough to make another from: its layers' settings, its master section, its effects, what
    speeds it moves at. It is only text and numbers, so it can be kept. */
struct Source { juce::String name; juce::ValueTree state; bool ok() const { return state.isValid(); } };
Source of (SynsmithProcessor&);
Source ofSound (rig::Engine&, int patch);
/** Kept for later, or for a host that keeps its plug-ins apart: every project sees them. */
juce::StringArray kept();
Source ofKept (const juce::String& name);
bool keep (const Source&, const juce::String& name);
void forget (const juce::String& name);

/** The other Synsmiths open now, as "Track name: Sound". Message thread. */
struct Other { int id; juce::String name; };
std::vector<Other> others (const SynsmithProcessor&);
SynsmithProcessor* find (int id);

/** Some moments of a sound, before its effects, as the strengths of its harmonics over its lowest layer's note. */
std::vector<std::vector<float>> moments (const Source&, int howMany = 24, int harmonics = 128);
/** The same as a wave a layer can load ("" if there is nothing to hear). */
juce::String cut (const Source&);

/** Makes it, as one undo step. amount: 0 as close as the job allows, 1 a distant cousin. Locked parts stay. */
bool make (SynsmithProcessor&, const Source&, juce::Random&, float amount);
}
} // namespace ts
