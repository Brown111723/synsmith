#pragma once

#include "Engine/Engine.h"
#include "Engine/Layer.h"
#include "Engine/Master.h"

namespace ts
{
/** Synsmith's own sounds: each a few lines of text - its layers, its effects, what moves - built into a rig. And
    the shelves its browsers show: envelopes for loudness and for the filter, and modelled objects. */
namespace library
{
struct Patch
{
    const char* name; const char* category; const char* description; const char* tags;
    std::vector<const char*> layers;   // "wave=Metal/Tam Tam Swell; pos=20; ... ~ effects" or "object=Bowed girder; size=80; ..."
    const char* fx;                    // the master chain: "reverb:type=Hall,mix=30|punish:amount=40"
    const char* moves;                 // "path1:time=48,points=.3 .5 ...>L1.pos=.4,play.bright=.2 | lfo1:shape=Sine,sync=1/4>L2.cutoff=.3"
    const char* play;                  // the Play page: "padx=.4;path=.2 .3 .8 .4 .6 .9;padtime=40;space=20"
    const char* master = "";           // the master section: "dirt=Tube;drive=30;cutoff=900;warble=20;beat=Tresillo" (a part is on if it is mentioned)
};
const std::vector<Patch>& patches();
const juce::StringArray& names();
const juce::StringArray& categories();
/** Every tag in use, most used first. */
const juce::StringArray& tags();
juce::StringArray tagsOf (int patch);

/** The rig of a patch (its layers always on a split). Problems: anything that doesn't read. */
std::unique_ptr<rig::Chain> build (rig::Engine&, int index, juce::StringArray* problems = nullptr);
/** Its movements and Play page, once the rig is in place. */
void applyMoves (rig::Engine&, int index, juce::StringArray* problems = nullptr);
void load (rig::Engine&, int index);
/** The level trim (LibraryTrims.inc, from SynsmithTests --trim). */
float trim (const juce::String& name);

//------------------------------------------------------------------------------
/** An envelope off the shelf. Loudness ones set the curve and punch too; filter ones how far they open it. */
struct Envelope
{
    juce::String category, name;
    float a = 1, d = 500, s = 80, r = 300;     // ms, ms, %, ms
    float curve = 0, punch = 0;
    float amount = 60;                          // filter only
    bool mine = false;
};
/** forFilter: the filter's shelf, else loudness; the user's own at the end, under "Mine". */
std::vector<Envelope> envelopes (bool forFilter);
juce::StringArray envelopeCategories (bool forFilter);
void apply (rig::LayerBlock&, const Envelope&, bool toFilter);
Envelope read (const rig::LayerBlock&, bool fromFilter);
/** Keeps one under a name (every project sees it). */
void keep (Envelope, bool forFilter);
void forget (const juce::String& name, bool forFilter);

/** A rhythm off the shelf. */
struct Rhythm
{
    juce::String category, name;
    juce::String steps, notes;                  // "1 0 .6 0", "0 0 7 0"
    juce::String rate = "1/16"; bool strike = false;
    float swing = 0, length = 60, shape = 30, chance = 100, depth = 100;
    bool mine = false;
};
std::vector<Rhythm> rhythms();
/** The sound with nothing on it: one plain saw. */
int initSound();
/** Puts one on a layer's or the master's rhythm (its knobs start at base) and switches it on (a master's own gate is
    left as it is). */
void apply (rig::Block&, int base, const Rhythm&);
Rhythm readRhythm (const rig::Block&, int base);
void keep (const Rhythm&);
void forgetRhythm (const juce::String& name);

/** A modelled object off the shelf: its settings as text. */
struct Object { const char* name; int kind; const char* settings; };
const std::vector<Object>& objects();
bool applyObject (rig::LayerBlock&, const juce::String& name, juce::StringArray* problems = nullptr);
/** The shelf object nearest to what a layer is now. */
juce::String objectName (const rig::LayerBlock&);
}
} // namespace ts
