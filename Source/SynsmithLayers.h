#pragma once

#include "Engine/Engine.h"
#include "Engine/Engines.h"

namespace ts::layers
{
/** A Synsmith patch as layers: up to four sound sources side by side (the paths of a split), each with its own
    effects after it, then the master effects. A patch with one source and no split is one layer whose effects
    are all master effects; it becomes a split the first time a layer is added or given effects of its own. */
struct Layer
{
    rig::Chain* chain = nullptr;        // the path (or the main chain, for a lone source)
    rig::Split* split = nullptr;
    int branch = -1;
    rig::NoteBlock* source = nullptr;
    std::vector<rig::Block*> fx;        // after the source, on this layer only
};

struct View
{
    std::vector<Layer> layers;
    std::vector<rig::Block*> master;    // after the layers, on everything
    rig::Split* split = nullptr;
    bool isSplit() const { return split != nullptr; }
};

constexpr int maxLayers = 4;

View read (rig::Engine&);
/** Makes the patch a split of layers if it isn't one (its source becomes layer 1); returns the split. */
rig::Split* ensureLayered (rig::Engine&);
/** A new layer at the end, playing an engine ("Virtual Analog"... or "Classic" / "Sampler"). Returns its index. */
int addLayer (rig::Engine&, const juce::String& sourceName);
void removeLayer (rig::Engine&, int index);
/** Swaps a layer's source for another kind, keeping its filter, envelopes, voice and level settings. */
void setSource (rig::Engine&, int index, const juce::String& sourceName);

/** The source kinds a layer can be: "Classic" (two wavetable / sample oscillators), "Sampler", then the engines. */
const juce::StringArray& sourceNames();
juce::String sourceNameOf (const rig::Block*);

/** A layer's level (0..1) and mute, on its split path. */
float level (const Layer&);
void setLevel (Layer&, float);

/** The XY morph: the puck between four corners (one per layer; fewer layers share the corners), as levels. */
std::array<float, maxLayers> morphLevels (float x, float y, int numLayers);
} // namespace ts::layers
