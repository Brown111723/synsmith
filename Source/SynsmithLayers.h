#pragma once

#include "Engine/Engine.h"
#include "Engine/Layer.h"
#include "Engine/Master.h"

namespace ts::layers
{
/** A Synsmith sound as layers: up to four, side by side on a split, each a LayerBlock with its own effects after
    it, then the master effects. */
struct Layer
{
    rig::Chain* chain = nullptr;
    rig::Split* split = nullptr;
    int branch = -1;
    rig::LayerBlock* source = nullptr;
    std::vector<rig::Block*> fx;        // after the source, on this layer only
};
struct View
{
    std::vector<Layer> layers;
    std::vector<rig::Block*> master;    // after the layers, on everything
    rig::Split* split = nullptr;
    rig::MasterBlock* section = nullptr;    // the master section, right after the layers
    bool isSplit() const { return split != nullptr; }
};
constexpr int maxLayers = 4;

View read (rig::Engine&);
rig::Split* ensureLayered (rig::Engine&);
/** A new layer at the end. Returns its index (-1: four already). */
/** Makes sure there is a master section after the layers (a project from before it had one hasn't). */
void ensureMaster (rig::Engine&);
int addLayer (rig::Engine&);
void removeLayer (rig::Engine&, int index);
bool muted (const Layer&);
void setMuted (Layer&, bool);
/** Solo: when any layer has it, only those that do are heard. */
bool soloed (const Layer&);
void setSoloed (Layer&, bool);
/** Whether layer i is heard now (on, and not shut out by another's solo). */
bool heard (const View&, int i);
} // namespace ts::layers
