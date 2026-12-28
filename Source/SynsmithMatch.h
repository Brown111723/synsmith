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
/** Another of the family (a Kitsmith, say). */
Source of (rig::kin::Member&);
Source ofSound (rig::Engine&, int patch);
inline Source ofKept (const juce::String& name) { return { name, rig::kin::ofKept (name) }; }

/** The other instruments open now that can be matched, as "Track name: Sound". Message thread. */
struct Other { int id; juce::String name; };
std::vector<Other> others (const SynsmithProcessor&);

/** The sound as a wave a layer can load. */
inline juce::String cut (const Source& s) { return rig::kin::cut (s.state, s.name); }

/** Makes it, as one undo step. amount: 0 as close as the job allows, 1 a distant cousin. Locked parts stay. */
bool make (SynsmithProcessor&, const Source&, juce::Random&, float amount);
}
} // namespace ts
