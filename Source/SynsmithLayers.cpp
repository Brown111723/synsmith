#include "SynsmithLayers.h"

namespace ts::layers
{
namespace
{
rig::NoteBlock* firstSource (rig::Chain& c)
{
    for (auto& n : c.nodes) if (auto* s = dynamic_cast<rig::NoteBlock*> (n.get())) return s;
    return nullptr;
}

// what a source shares with any other: filter, envelopes, voice, level
const char* const sharedIds[] { "ftype", "cutoff", "res", "fdrive", "keytrack", "fenv", "attack", "decay", "sustain", "release",
                                "velocity", "matk", "mdec", "msus", "mrel", "voices", "vmode", "glide", "bend", "level" };

std::unique_ptr<rig::Node> makeSource (rig::Engine& eng, const juce::String& name)
{
    if (name == "Classic") return eng.createNode (rig::NodeType::Synth);
    if (name == "Sampler") return eng.createNode (rig::NodeType::Sampler);
    auto n = eng.createNode (rig::NodeType::Engine);
    if (auto* e = dynamic_cast<rig::EngineBlock*> (n.get()))
    {
        const int k = rig::EngineBlock::engineNames().indexOf (name);
        e->set (rig::EngineBlock::pEngine, (float) juce::jmax (0, k));
        e->onChoiceChanged (rig::EngineBlock::pEngine);
    }
    return n;
}
}

const juce::StringArray& sourceNames()
{
    static const juce::StringArray n = [] { juce::StringArray a { "Classic", "Sampler" }; a.addArray (rig::EngineBlock::engineNames()); return a; }();
    return n;
}

juce::String sourceNameOf (const rig::Block* b)
{
    if (auto* e = dynamic_cast<const rig::EngineBlock*> (b)) return rig::EngineBlock::engineNames()[e->getChoice (rig::EngineBlock::pEngine)];
    if (dynamic_cast<const rig::SamplerBlock*> (b) != nullptr) return "Sampler";
    if (dynamic_cast<const rig::SynthBlock*> (b) != nullptr) return "Classic";
    return {};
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
            if (auto* b = dynamic_cast<rig::Block*> (root.nodes[j].get())) v.master.push_back (b);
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
        if (auto* b = dynamic_cast<rig::Block*> (n.get()); b != nullptr && after) v.master.push_back (b);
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
    sp->setLevel (0, 1.0f, true);
    return sp;
}

int addLayer (rig::Engine& eng, const juce::String& sourceName)
{
    auto* sp = ensureLayered (eng);
    if (sp == nullptr || (int) sp->branches.size() >= maxLayers) return -1;
    eng.addBranch (*sp);
    const int bi = (int) sp->branches.size() - 1;
    sp->setLevel (bi, 0.8f, true);
    auto src = makeSource (eng, sourceName);
    if (auto* b = dynamic_cast<rig::Block*> (src.get()))
        if (const int li = b->indexOf ("level"); li >= 0) b->set (li, -9.0f);   // a new layer comes in under the others
    eng.insert (std::move (src), *sp->branches[(size_t) bi]->chain, 0);
    return bi;
}

void removeLayer (rig::Engine& eng, int index)
{
    auto v = read (eng);
    if (v.split == nullptr || (int) v.layers.size() <= 1 || ! juce::isPositiveAndBelow (index, (int) v.layers.size())) return;
    eng.removeBranch (*v.split, index);
}

void setSource (rig::Engine& eng, int index, const juce::String& sourceName)
{
    auto v = read (eng);
    if (! juce::isPositiveAndBelow (index, (int) v.layers.size())) return;
    auto* old = v.layers[(size_t) index].source;
    if (old == nullptr || sourceNameOf (old) == sourceName) return;
    auto fresh = makeSource (eng, sourceName);
    if (auto* nb = dynamic_cast<rig::Block*> (fresh.get()))
        for (auto* id : sharedIds)
        {
            const int a = old->indexOf (id), b = nb->indexOf (id);
            if (a >= 0 && b >= 0) nb->set (b, old->getBase (a));
        }
    eng.replace (old->id, std::move (fresh), false);
}

float level (const Layer& l)
{
    if (l.split == nullptr || ! juce::isPositiveAndBelow (l.branch, (int) l.split->branches.size())) return 1.0f;
    return l.split->branches[(size_t) l.branch]->level.load();
}

void setLevel (Layer& l, float v)
{
    if (l.split != nullptr && juce::isPositiveAndBelow (l.branch, (int) l.split->branches.size()))
        l.split->setLevel (l.branch, juce::jlimit (0.0f, 1.0f, v), true);
}

std::array<float, maxLayers> morphLevels (float x, float y, int n)
{
    // corners: layer 1 top-left, 2 top-right, 3 bottom-left, 4 bottom-right; with fewer layers, they repeat
    x = juce::jlimit (0.0f, 1.0f, x); y = juce::jlimit (0.0f, 1.0f, y);
    const float w[4] { (1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y };
    std::array<float, maxLayers> out {};
    n = juce::jlimit (1, maxLayers, n);
    for (int c = 0; c < 4; ++c) out[(size_t) (c % n)] += w[c];
    // equal power-ish: the centre is all of them, a corner is one of them full
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) { out[(size_t) i] = std::sqrt (out[(size_t) i]); peak = juce::jmax (peak, out[(size_t) i]); }
    if (peak > 0.0f) for (int i = 0; i < n; ++i) out[(size_t) i] /= peak;
    return out;
}
} // namespace ts::layers
