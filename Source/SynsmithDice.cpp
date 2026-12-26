#include "SynsmithDice.h"
#include "UI/EffectPanel.h"
#include "Engine/Synth.h"
#include "SynsmithLayers.h"
#include "Engine/Engines.h"

namespace ts
{
namespace
{
void visitBlocks (rig::Chain& c, const std::function<void (rig::Node&)>& f)
{
    for (auto& n : c.nodes)
    {
        if (n == nullptr) continue;
        f (*n);
        if (auto* sp = dynamic_cast<rig::Split*> (n.get()))
            for (auto& b : sp->branches) if (b != nullptr && b->chain != nullptr) visitBlocks (*b->chain, f);
    }
}
bool containsNotes (rig::Node& n)
{
    bool any = dynamic_cast<const rig::NoteBlock*> (&n) != nullptr;
    if (auto* sp = dynamic_cast<rig::Split*> (&n))
        for (auto& b : sp->branches) if (b != nullptr && b->chain != nullptr) for (auto& x : b->chain->nodes) if (x != nullptr) any = any || containsNotes (*x);
    return any;
}
int paramIndex (const rig::Block& b, const char* pid)
{
    const auto& s = b.getSpecs();
    for (int i = 0; i < (int) s.size(); ++i) if (s[(size_t) i].id == pid) return i;
    return -1;
}
}

namespace syndice
{
rig::Block* source (rig::Engine& e, int layer)
{
    // the layer's own source (a patch of layers), else the first that plays notes
    if (layer >= 0)
    {
        const auto v = layers::read (e);
        if (! v.layers.empty()) return v.layers[(size_t) juce::jlimit (0, (int) v.layers.size() - 1, layer)].source;
    }
    rig::Block* syn = nullptr, *smp = nullptr;
    visitBlocks (e.getRoot(), [&] (rig::Node& n)
    {
        if (syn == nullptr) if (auto* s = dynamic_cast<rig::SynthBlock*> (&n)) syn = s;
        if (smp == nullptr) if (auto* s = dynamic_cast<rig::SamplerBlock*> (&n)) smp = s;
    });
    return syn != nullptr ? syn : smp;
}

std::vector<rig::Block*> effects (rig::Engine& e)
{
    std::vector<rig::Block*> out;
    for (auto& n : e.getRoot().nodes)
        if (n != nullptr && ! containsNotes (*n))
            if (auto* b = dynamic_cast<rig::Block*> (n.get())) out.push_back (b);
    return out;
}

// a knob, rolled in its musical range; tuning (and anything marked fixed) never
void rollParam (rig::Block& b, int i, juce::Random& rng)
{
    if (i < 0 || i >= (int) b.getSpecs().size()) return;
    const auto& s = b.getSpecs()[(size_t) i];
    if (s.noRand || rig::SynthBlock::isTuning (s.id)) return;
    if (s.toggle) { b.set (i, rng.nextBool() ? 1.0f : 0.0f); return; }
    if (s.isChoice()) { b.set (i, (float) rng.nextInt (s.choices.size())); return; }
    const float lo = s.toProportion (s.hasRand ? s.randMin : s.min), hi = s.toProportion (s.hasRand ? s.randMax : s.max);
    b.set (i, s.fromProportion (lo + (hi - lo) * rng.nextFloat()));
}
bool pitchLike (const juce::String& id)
{
    const auto l = id.toLowerCase();
    return rig::SynthBlock::isTuning (id) || l.contains ("semi") || l.contains ("pitch") || l.contains ("tune") || l.contains ("fine")
        || l.contains ("interval") || l.contains ("octave") || l.contains ("transpose") || l.contains ("key") || l.contains ("scale") || l.contains ("harmony");
}
// an effect, rolled by its own rules: a model now and then, its settings, anything pitch-like put back
void rollEffect (rig::Block& b, juce::Random& rng)
{
    const int mp = b.getModelParam() >= 0 ? b.getModelParam() : b.indexOf ("model");
    if (mp >= 0 && b.getSpecs()[(size_t) mp].isChoice() && rng.nextFloat() < 0.6f)
    {
        b.set (mp, (float) rng.nextInt (b.getChoiceNames (mp).size()));
        b.onChoiceChanged (mp);
        if (b.hasModels()) b.applyModelStock();
    }
    rig::rollKeepingPitch (b, rng, 0.7f);
    b.touched();
}

std::vector<int> pool (const SynsmithProcessor& proc)
{
    if (! proc.diceFollowsFilter || proc.filter.isEmpty()) return {};
    return proc.filtered();
}

namespace
{
const juce::StringArray& partKeys() { static const juce::StringArray k { "oscA", "oscB", "filter", "amp", "env2", "master" }; return k; }

std::vector<int> partParams (rig::SynthBlock& sy, const juce::String& key)
{
    std::vector<int> out;
    auto ids = [&] (std::initializer_list<const char*> list) { for (auto* pid : list) if (const int i = paramIndex (sy, pid); i >= 0) out.push_back (i); };
    if (key == "oscA" || key == "oscB")
    {
        const int o = key == "oscA" ? 0 : 1;
        const int base = o == 0 ? rig::SynthBlock::pTableA : rig::SynthBlock::pTableB;
        for (int k = 0; k < 8; ++k) out.push_back (base + k);
        for (int k = 0; k < rig::SynthBlock::numOscParams; ++k) out.push_back (rig::SynthBlock::oscParam (o, k));
        out.push_back (rig::SynthBlock::oscOnParam (o));
    }
    else if (key == "filter") ids ({ "ftype", "cutoff", "res", "fdrive", "keytrack", "fenv" });
    else if (key == "amp") ids ({ "attack", "decay", "sustain", "release", "velocity" });
    else if (key == "env2") ids ({ "matk", "mdec", "msus", "mrel", "posenv" });
    else if (key == "master") ids ({ "mpan", "mix", "glide", "vmode", "sub", "suboct", "noise" });
    return out;
}

// a knob moved a little from where it is, in its musical range (never the tuning, a choice or a switch)
void nudgeParam (rig::Block& b, int i, juce::Random& rng, float amount)
{
    const auto& s = b.getSpecs()[(size_t) i];
    if (amount <= 0.0f || s.noRand || s.toggle || s.isChoice() || rig::SynthBlock::isTuning (s.id)) return;
    const float p = s.toProportion (b.getBase (i)) + (rng.nextFloat() + rng.nextFloat() - 1.0f) * amount;
    b.set (i, s.fromProportion (juce::jlimit (0.0f, 1.0f, p)));
}

rig::SynthBlock* synthIn (rig::Chain& c)
{
    for (auto& n : c.nodes) if (auto* s = dynamic_cast<rig::SynthBlock*> (n.get())) return s;
    return nullptr;
}
}

void takeFrom (SynsmithProcessor& proc, int patch, const juce::String& key, juce::Random& rng, float nudge)
{
    auto& eng = proc.engine;
    auto donor = eng.buildKeysPatch (patch);
    if (donor == nullptr) return;
    auto* from = synthIn (*donor);
    if (key == "fxchain")
    {
        // the donor's effects replace the ones that aren't locked (which stay, in front)
        juce::StringArray gone;
        for (auto* b : effects (eng)) if (! proc.locks.contains ("fx:" + juce::String (b->id))) gone.add (b->id);
        for (auto& g : gone) eng.remove (g);
        for (auto& n : donor->nodes)
        {
            if (n == nullptr || containsNotes (*n)) continue;
            if (auto* b = dynamic_cast<rig::Block*> (n.get()))
            {
                for (int i = 0; i < b->numParams(); ++i) nudgeParam (*b, i, rng, nudge);
                b->touched();
            }
            eng.insert (std::move (n), eng.getRoot(), -1);
        }
        eng.notifyGraphChanged();
        return;
    }
    auto* sy = dynamic_cast<rig::SynthBlock*> (source (eng, proc.selectedLayer));
    if (sy == nullptr || from == nullptr) return;
    auto params = partParams (*sy, key);
    if (key == "oscA" || key == "oscB")
    {
        const int o = key == "oscA" ? 0 : 1;
        if (proc.locks.contains (key + ":src") || proc.locks.contains (key + ":type"))
        {
            // the sound itself is locked: only its settings come across
            const int keep[] { o == 0 ? (int) rig::SynthBlock::pTableA : (int) rig::SynthBlock::pTableB, rig::SynthBlock::oscParam (o, rig::SynthBlock::oType),
                               rig::SynthBlock::oscParam (o, rig::SynthBlock::oSrc), rig::SynthBlock::oscParam (o, rig::SynthBlock::oRoot) };
            params.erase (std::remove_if (params.begin(), params.end(), [&keep] (int i) { return std::find (std::begin (keep), std::end (keep), i) != std::end (keep); }), params.end());
        }
        // the donor's sound itself: its bank sample or table
        else if (from->isSampleOsc (o)) { if (rig::keys::findBank (from->sampleRef (o)) != nullptr) sy->loadBankSample (from->sampleRef (o), o); }
        else if (rig::keys::findBank (from->userRef (o)) != nullptr) sy->loadBankTable (from->userRef (o), o);
    }
    for (int i : params) sy->set (i, from->getBase (i));
    for (int i : params) nudgeParam (*sy, i, rng, nudge);
    sy->touched();
}

void rollPanel (SynsmithProcessor& proc, const juce::String& key, juce::Random& rng)
{
    auto isLocked = [&proc] (const juce::String& k) { return proc.locks.contains (k); };
    if (isLocked (key)) return;
    // following the browser: the part comes from a patch it lets through, nudged
    if (const auto from = pool (proc); ! from.empty() && (partKeys().contains (key) || key == "fxchain")
                                       && dynamic_cast<rig::SynthBlock*> (source (proc.engine, proc.selectedLayer)) != nullptr)
    {
        proc.engine.checkpoint();
        takeFrom (proc, from[(size_t) rng.nextInt ((int) from.size())], key, rng, 0.08f);
        proc.engine.markDirty();
        return;
    }
    auto& eng = proc.engine;
    auto* src = source (eng, proc.selectedLayer);
    // a layer's chain ("fxchain:2"), or the master chain ("fxchain")
    rig::Chain* target = &eng.getRoot();
    int layerChain = -1;
    if (key.startsWith ("fxchain:"))
    {
        layerChain = key.getTrailingIntValue();
        layers::ensureLayered (eng);
        const auto v = layers::read (eng);
        if (! juce::isPositiveAndBelow (layerChain, (int) v.layers.size())) return;
        target = v.layers[(size_t) layerChain].chain;
    }
    auto effects = [&eng, layerChain]
    {
        if (layerChain < 0) return syndice::effects (eng);
        const auto v = layers::read (eng);
        return juce::isPositiveAndBelow (layerChain, (int) v.layers.size()) ? v.layers[(size_t) layerChain].fx : std::vector<rig::Block*>();
    };
    auto synth = [src] { return dynamic_cast<rig::SynthBlock*> (src); };
    eng.checkpoint();
    auto ids = [&] (std::initializer_list<const char*> list) { if (src != nullptr) for (auto* pid : list) rollParam (*src, paramIndex (*src, pid), rng); };
    if (key == "fxchain" || key.startsWith ("fxchain:"))
    {
        // a new chain: the locked effects stay where they are, the rest go, two to four new ones come in
        // (a layer's chain: one to three)
        static const rig::NodeType kinds[] { rig::NodeType::Chorus, rig::NodeType::Phaser, rig::NodeType::Flanger, rig::NodeType::Tremolo,
                                             rig::NodeType::Delay, rig::NodeType::Delay, rig::NodeType::Reverb, rig::NodeType::Reverb,
                                             rig::NodeType::Comp, rig::NodeType::Overdrive, rig::NodeType::Crusher, rig::NodeType::Rotary, rig::NodeType::Vibe,
                                             rig::NodeType::Punish, rig::NodeType::Motion, rig::NodeType::Distortion };
        juce::StringArray gone;
        for (auto* b : effects()) if (! isLocked ("fx:" + juce::String (b->id))) gone.add (b->id);
        for (auto& g : gone) eng.remove (g);
        const int n = layerChain >= 0 ? 1 + rng.nextInt (3) : 2 + rng.nextInt (3);
        std::vector<rig::NodeType> pick;
        for (int i = 0; i < n; ++i) pick.push_back (kinds[rng.nextInt ((int) std::size (kinds))]);
        // in a sensible order: dynamics and drive first, modulation, then time
        auto rank = [] (rig::NodeType t) { const auto c = rig::categoryForBuiltIn (t); return c == rig::Category::Dynamics ? 0 : c == rig::Category::Drive ? 1 : c == rig::Category::Modulation ? 2 : c == rig::Category::Delay ? 3 : 4; };
        std::stable_sort (pick.begin(), pick.end(), [&] (auto a, auto b) { return rank (a) < rank (b); });
        pick.erase (std::unique (pick.begin(), pick.end()), pick.end());
        for (auto t : pick)
            if (auto node = eng.createNode (t))
            {
                if (auto* blk = dynamic_cast<rig::Block*> (node.get())) rollEffect (*blk, rng);
                eng.insert (std::move (node), *target, -1);
            }
        eng.notifyGraphChanged();
    }
    else if (key.startsWith ("fx:"))
    {
        // any chain's effect
        rig::Block* fxb = dynamic_cast<rig::Block*> (eng.findNode (key.substring (3)));
        if (fxb != nullptr) rollEffect (*fxb, rng);
    }
    else if (key == "engine")
    {
        // a Synth Engine layer: now and then another engine (unless its kind is locked), then its knobs
        if (auto* en = dynamic_cast<rig::EngineBlock*> (src))
        {
            if (! isLocked ("engine:type") && rng.nextFloat() < 0.3f)
            {
                en->set (rig::EngineBlock::pEngine, (float) rng.nextInt (rig::EngineBlock::numEngines));
                en->onChoiceChanged (rig::EngineBlock::pEngine);
            }
            for (int i = rig::EngineBlock::pE1; i <= rig::EngineBlock::pE8; ++i) rollParam (*en, i, rng);
            for (int i : { (int) rig::EngineBlock::pUnison, (int) rig::EngineBlock::pDetune, (int) rig::EngineBlock::pWidth, (int) rig::EngineBlock::pEnvMorph })
                rollParam (*en, i, rng);
            en->touched();
        }
    }
    else if (key == "oscA" || key == "oscB")
    {
        const int o = key == "oscA" ? 0 : 1;
        if (auto* sy = synth())
        {
            const int base = o == 0 ? rig::SynthBlock::pTableA : rig::SynthBlock::pTableB;
            // the sound itself (wave or sample, and which) stays when its lock is on: everything else rolls
            const bool keepSource = isLocked (key + ":src");
            const bool keepKind = keepSource || isLocked (key + ":type");
            // a wavetable or a sample, now and then the other (unless the kind is locked)
            if (! keepKind && rng.nextFloat() < 0.35f)
            {
                const int tp = rig::SynthBlock::oscParam (o, rig::SynthBlock::oType);
                sy->set (tp, sy->isSampleOsc (o) ? 0.0f : 1.0f);
            }
            if (! keepSource && sy->isSampleOsc (o) && (keepKind || rng.nextFloat() < 0.7f))
            {
                std::vector<juce::String> refs;
                for (auto& e : rig::keys::banks()) if (e.sample) refs.push_back (e.ref());
                if (! refs.empty() && rng.nextBool()) sy->loadBankSample (refs[(size_t) rng.nextInt ((int) refs.size())], o);
                else
                {
                    const int sp = rig::SynthBlock::oscParam (o, rig::SynthBlock::oSrc);
                    const auto& spec = sy->getSpecs()[(size_t) sp];
                    if (spec.isChoice()) sy->set (sp, (float) rng.nextInt (spec.choices.size()));
                }
            }
            for (int k = 1; k < 8; ++k) rollParam (*sy, base + k, rng);   // position, unison, detune, level, pan (semi / fine are tuning)
            for (int k = 0; k < rig::SynthBlock::numOscParams; ++k)
                if (k != rig::SynthBlock::oType && k != rig::SynthBlock::oSrc && k != rig::SynthBlock::oRoot)
                    rollParam (*sy, rig::SynthBlock::oscParam (o, k), rng);
            // the level never all the way down: a rolled oscillator still sounds
            const auto& ls = sy->getSpecs()[(size_t) (base + 6)];
            sy->set (base + 6, juce::jmax (sy->getBase (base + 6), ls.min + (ls.max - ls.min) * 0.45f));
            if (! keepSource && ! sy->isSampleOsc (o))
            {
                if (rng.nextFloat() < 0.4f) sy->set (base, (float) rng.nextInt ((int) rig::Wavetable::factory().size()));
                else
                {
                    std::vector<juce::String> refs;
                    for (auto& e : rig::keys::banks()) if (! e.sample) refs.push_back (e.ref());
                    if (! refs.empty()) sy->loadBankTable (refs[(size_t) rng.nextInt ((int) refs.size())], o);
                }
            }
        }
    }
    else if (key == "filter") ids ({ "ftype", "cutoff", "res", "fdrive", "keytrack", "fenv" });
    else if (key == "amp") ids ({ "attack", "decay", "sustain", "release" });
    else if (key == "env2") ids ({ "matk", "mdec", "msus", "mrel", "posenv" });
    else if (key == "master") ids ({ "mpan", "mix", "glide", "vmode", "sub", "suboct", "noise" });
    else if (key == "source" && src != nullptr)
        for (int i = 0; i < (int) src->getSpecs().size(); ++i) rollParam (*src, i, rng);
    if (src != nullptr) src->touched();
    eng.markDirty();
}

void rollAll (SynsmithProcessor& proc, juce::Random& rng)
{
    auto isLocked = [&proc] (const juce::String& k) { return proc.locks.contains (k); };
    if (const auto from = pool (proc); ! from.empty())
    {
        // breeding: a base patch from the filter, and each unlocked part from it or (now and then) another
        const int base = from[(size_t) rng.nextInt ((int) from.size())];
        const int other = from[(size_t) rng.nextInt ((int) from.size())];
        rig::Engine::UndoGroup group (proc.engine);
        const bool anyLocked = ! proc.locks.isEmpty();
        if (! anyLocked || dynamic_cast<rig::SynthBlock*> (source (proc.engine, proc.selectedLayer)) == nullptr)
        {
            proc.loadSound (base);   // the whole patch, its modulation too
            for (auto& k : partKeys()) if (rng.nextFloat() < 0.3f) takeFrom (proc, other, k, rng, 0.08f);
            if (auto* sy = dynamic_cast<rig::SynthBlock*> (source (proc.engine, proc.selectedLayer)))
                for (auto& k : partKeys()) for (int i : partParams (*sy, k)) nudgeParam (*sy, i, rng, 0.05f);
        }
        else
        {
            for (auto& k : partKeys()) if (! isLocked (k)) takeFrom (proc, rng.nextFloat() < 0.7f ? base : other, k, rng, 0.08f);
            if (! isLocked ("fxchain")) takeFrom (proc, rng.nextFloat() < 0.7f ? base : other, "fxchain", rng, 0.08f);
        }
        proc.engine.markDirty();
        return;
    }
    auto& eng = proc.engine;
    auto synth = [&eng, &proc] { return dynamic_cast<rig::SynthBlock*> (source (eng, proc.selectedLayer)); };
    auto effects = [&eng] { return syndice::effects (eng); };
    juce::StringArray keys;
    if (synth() != nullptr) keys.addArray ({ "oscA", "oscB", "filter", "amp", "env2", "master" });
    else if (dynamic_cast<rig::EngineBlock*> (source (eng, proc.selectedLayer)) != nullptr) keys.addArray ({ "engine", "filter", "amp", "env2", "master" });
    else keys.add ("source");
    // each layer's own chain, where it has one
    {
        const auto v = layers::read (eng);
        if (v.isSplit())
            for (int i = 0; i < (int) v.layers.size(); ++i)
                if (! v.layers[(size_t) i].fx.empty() && ! isLocked ("fxchain:" + juce::String (i))) keys.add ("fxchain:" + juce::String (i));
    }
    // the chain: a new one unless it's locked; then each effect that isn't locked
    if (! isLocked ("fxchain")) keys.add ("fxchain");
    else for (auto* b : effects()) keys.add ("fx:" + juce::String (b->id));
    rig::Engine::UndoGroup group (eng);   // one undo step for the lot
    for (auto& k : keys) if (! isLocked (k)) rollPanel (proc, k, rng);
}

} // namespace syndice
} // namespace ts
