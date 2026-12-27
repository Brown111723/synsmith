#include "SynsmithLayers.h"

namespace ts::layers
{
static rig::LayerBlock* firstSource (rig::Chain& c)
{
    for (auto& n : c.nodes) if (auto* s = dynamic_cast<rig::LayerBlock*> (n.get())) return s;
    return nullptr;
}

View read (rig::Engine& eng)
{
    View v;
    auto& root = eng.getRoot();
    for (size_t i = 0; i < root.nodes.size(); ++i)
    {
        auto* sp = dynamic_cast<rig::Split*> (root.nodes[i].get());
        if (sp == nullptr) continue;
        bool hasSource = false;
        for (auto& b : sp->branches) hasSource = hasSource || firstSource (*b->chain) != nullptr;
        if (! hasSource) continue;
        v.split = sp;
        for (int bi = 0; bi < (int) sp->branches.size(); ++bi)
        {
            Layer l;
            l.split = sp;
            l.branch = bi;
            l.chain = sp->branches[(size_t) bi]->chain.get();
            l.source = firstSource (*l.chain);
            bool after = false;
            for (auto& n : l.chain->nodes)
            {
                if (n.get() == l.source) { after = true; continue; }
                if (auto* b = dynamic_cast<rig::Block*> (n.get()); b != nullptr && after) l.fx.push_back (b);
            }
            v.layers.push_back (l);
        }
        for (size_t j = i + 1; j < root.nodes.size(); ++j)
            if (auto* b = dynamic_cast<rig::Block*> (root.nodes[j].get())) { if (auto* m = dynamic_cast<rig::MasterBlock*> (b); m != nullptr && v.section == nullptr) v.section = m; else v.master.push_back (b); }
        return v;
    }
    // a lone source: one layer, everything after it is master
    Layer l;
    l.chain = &root;
    l.source = firstSource (root);
    bool after = false;
    for (auto& n : root.nodes)
    {
        if (n.get() == l.source) { after = true; continue; }
        if (auto* b = dynamic_cast<rig::Block*> (n.get()); b != nullptr && after) { if (auto* m = dynamic_cast<rig::MasterBlock*> (b); m != nullptr && v.section == nullptr) v.section = m; else v.master.push_back (b); }
    }
    if (l.source != nullptr) v.layers.push_back (l);
    return v;
}

rig::Split* ensureLayered (rig::Engine& eng)
{
    auto v = read (eng);
    if (v.split != nullptr) return v.split;
    if (v.layers.empty()) return nullptr;
    auto* sp = eng.wrapInSplit (v.layers[0].source->id, 1);
    if (sp == nullptr) return nullptr;
    sp->setMode (rig::SplitMode::Parallel);
    sp->autoGainSum = false;
    sp->setLevel (0, 1.0f, true);
    return sp;
}

void ensureMaster (rig::Engine& eng)
{
    ensureLayered (eng);
    const auto v = read (eng);
    if (v.section != nullptr || v.split == nullptr) return;
    eng.insert (eng.createNode (rig::NodeType::Master), eng.getRoot(), eng.locate (v.split->id).index + 1);
}

int addLayer (rig::Engine& eng)
{
    auto* sp = ensureLayered (eng);
    if (sp == nullptr || (int) sp->branches.size() >= maxLayers) return -1;
    eng.addBranch (*sp);
    const int bi = (int) sp->branches.size() - 1;
    sp->setLevel (bi, 1.0f, true);
    auto src = eng.createNode (rig::NodeType::Layer);
    dynamic_cast<rig::LayerBlock*> (src.get())->set (rig::LayerBlock::pVLevel, -12.0f);   // a new layer comes in under the others
    eng.insert (std::move (src), *sp->branches[(size_t) bi]->chain, 0);
    return bi;
}

void removeLayer (rig::Engine& eng, int index)
{
    auto v = read (eng);
    if (v.split == nullptr || (int) v.layers.size() <= 1 || ! juce::isPositiveAndBelow (index, (int) v.layers.size())) return;
    eng.removeBranch (*v.split, index);
}

bool muted (const Layer& l) { return l.split != nullptr && juce::isPositiveAndBelow (l.branch, (int) l.split->branches.size()) && l.split->branches[(size_t) l.branch]->mute.load(); }
void setMuted (Layer& l, bool m) { if (l.split != nullptr && juce::isPositiveAndBelow (l.branch, (int) l.split->branches.size())) l.split->branches[(size_t) l.branch]->mute = m; }
bool soloed (const Layer& l) { return l.split != nullptr && juce::isPositiveAndBelow (l.branch, (int) l.split->branches.size()) && l.split->branches[(size_t) l.branch]->solo.load(); }
void setSoloed (Layer& l, bool on) { if (l.split != nullptr && juce::isPositiveAndBelow (l.branch, (int) l.split->branches.size())) l.split->branches[(size_t) l.branch]->solo = on; }
bool heard (const View& v, int i)
{
    if (! juce::isPositiveAndBelow (i, (int) v.layers.size()) || muted (v.layers[(size_t) i])) return false;
    for (auto& l : v.layers) if (soloed (l)) return soloed (v.layers[(size_t) i]);
    return true;
}
} // namespace ts::layers
