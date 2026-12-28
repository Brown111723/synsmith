#include "SynsmithMatch.h"
#include "DiceParts.h"
#include "Preview.h"

namespace ts::match
{
using namespace syndice;
using P = rig::PathMod;

//==============================================================================
static void addSpeeds (juce::ValueTree& v, const rig::ModMatrix& mods)
{
    // the paths that move something: how long each takes
    juce::StringArray t;
    for (int i = 0; i < 3; ++i)
    {
        const auto& m = mods.source (rig::ModMatrix::firstPath + i);
        if (std::none_of (mods.routes.begin(), mods.routes.end(), [i] (auto& r) { return r.source == rig::ModMatrix::firstPath + i; })) continue;
        t.add (juce::String (m.getBase (P::pTime), 2) + "/" + juce::String (juce::roundToInt (m.getBase (P::pSync))));
    }
    v.setProperty ("speeds", t.joinIntoString (" "), nullptr);
}

Source of (SynsmithProcessor& p)
{
    const auto v = layers::read (p.engine);
    std::vector<L*> heard;
    for (int i = 0; i < (int) v.layers.size(); ++i) if (v.layers[(size_t) i].source != nullptr && layers::heard (v, i)) heard.push_back (v.layers[(size_t) i].source);
    if (heard.empty()) return {};
    Source s { p.kinName(), rig::kin::describe (heard, v.section, v.master) };
    addSpeeds (s.state, p.engine.mods);
    return s;
}
Source of (rig::kin::Member& m) { return { m.kinName(), m.kinSound() }; }

Source ofSound (rig::Engine& e, int patch)
{
    if (! juce::isPositiveAndBelow (patch, (int) library::patches().size())) return {};
    Parent d (e, patch);
    return { library::patches()[(size_t) patch].name, rig::kin::describe (d.layers, d.section, d.master) };
}

std::vector<Other> others (const SynsmithProcessor& me)
{
    std::vector<Other> v;
    for (auto* m : rig::kin::all()) if (m != &me && ! m->kinPlaysOnly()) v.push_back ({ m->kinId, m->kinName() });
    return v;
}
using rig::kin::partsOf; using rig::kin::plainName;

//==============================================================================
/** Low, and only there to be low. */
static bool isSub (const L& b) { return b.getBase (L::pTune) <= -11.0f && (b.getBase (L::pHigh) < 320.0f || (b.getBase (L::pFCut) < 260.0f && b.getChoice (L::pFType) <= 1)); }

bool make (SynsmithProcessor& p, const Source& from, juce::Random& rng, float amount)
{
    amount = juce::jlimit (0.0f, 1.0f, amount);
    if (! from.ok()) return false;
    const auto wave = cut (from);
    const auto kin = partsOf (from.state, "layer"), section = partsOf (from.state, "section"), spaces = partsOf (from.state, "space");
    if (wave.isEmpty()) return false;
    auto locked = [&p] (const juce::String& k) { return p.locks.contains (k); };
    auto& e = p.engine;
    rig::Engine::UndoGroup group (e);

    // the job: a new sound of the kind the browser is showing, or the one that is here
    if (const juce::ScopedValueSetter<bool> follow (p.diceFollowsFilter, true); pool (p).size() < library::patches().size()) { breed (p, rng, 0.5f + 0.3f * amount); }

    // its materials, its dirts
    std::vector<std::unique_ptr<L>> models; std::vector<float> dirts, filters;
    for (auto& t : kin)
    {
        auto b = std::make_unique<L>(); b->fromState (t);
        if (b->getBase (L::pFDrive) > 1.0f) dirts.push_back (b->getBase (L::pDirt));
        filters.push_back (b->getBase (L::pFType));
        if (b->isModel()) models.push_back (std::move (b));
    }
    M theirs; const bool hasSection = ! section.empty(); if (hasSection) theirs.fromState (section.front());
    for (auto& d : juce::StringArray::fromTokens (from.state["dirts"].toString(), " ", "")) dirts.push_back (d.getFloatValue());   // (a guitar rig's)
    if (hasSection && theirs.getBase (M::pDirtOn) > 0.5f) dirts.push_back (theirs.getBase (M::pDirtType));

    const juce::String kind (p.filter.category);
    const bool hits = kind.startsWith ("Impacts") || kind.startsWith ("Loops"), bass = kind.startsWith ("Bass");
    auto view = layers::read (e);
    // the layers that may change, the loudest first: that one always gets something of the other sound
    std::vector<int> order;
    for (int i = 0; i < (int) view.layers.size(); ++i) if (view.layers[(size_t) i].source != nullptr && ! locked ("layer:" + juce::String (i)) && ! locked ("timbre:" + juce::String (i)) && ! (bass && isSub (*view.layers[(size_t) i].source))) order.push_back (i);
    std::vector<float> loud (view.layers.size(), -60.0f);
    for (int i : order) loud[(size_t) i] = loudnessOf (*view.layers[(size_t) i].source);
    std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return loud[(size_t) a] > loud[(size_t) b]; });
    bool any = false, waved = false;
    for (size_t k = 0; k < order.size(); ++k)
    {
        const int i = order[k]; auto& b = *view.layers[(size_t) i].source;
        if (any && rng.nextFloat() > 1.0f - 0.55f * amount) continue;
        juce::String err;
        // a struck thing stays a struck thing if there is a material to give it; otherwise it plays the other sound
        const bool quick = b.getBase (L::pASus) < 15.0f && b.getBase (L::pADec) < 2500.0f;
        const bool stays = b.isModel() && ! models.empty() && (quick ? (hits ? 0.75f : 0.45f) : 0.35f) > rng.nextFloat() && (waved || k + 1 < order.size() || hits);
        if (stays)
        {
            const auto& m = *models[(size_t) rng.nextInt ((int) models.size())];
            const float near = 1.0f - 0.55f * amount;
            for (int q : { (int) L::pMat, (int) L::pRough, (int) L::pStiff, (int) L::pChaos, (int) L::pMorph, (int) L::pBody }) b.set (q, b.getBase (q) + (m.getBase (q) - b.getBase (q)) * near);
        }
        else
        {
            const bool was = b.isModel();
            b.set (L::pSource, 0.0f);
            if (! b.loadWave (wave, err)) return false;
            // through some of its moments while the note lasts
            b.set (L::pPos, waved ? somewhere (rng, 0, 90) : somewhere (rng, 0, 45));
            const float reach = 25.0f + 50.0f * amount;
            b.set (L::pPathA, 0.0f); for (int q : { (int) L::pPathB, (int) L::pPathC, (int) L::pPathD }) b.set (q, somewhere (rng, -0.3f * reach, reach));
            b.set (L::pPathTime, quick ? somewhere (rng, 0.3f, 2.0f) : somewhere (rng, 4.0f, 24.0f));
            // (plainer than it might have been: what it is made of should be heard)
            for (int q : { (int) L::pBendW, (int) L::pFold, (int) L::pHarm }) b.set (q, was ? 0.0f : b.getBase (q) * 0.6f * amount);
            if (was) { b.set (L::pUni, (float) (1 + 2 * rng.nextInt (3))); b.set (L::pDet, somewhere (rng, 6, 18)); b.set (L::pSpread, somewhere (rng, 40, 90)); b.set (L::pNoise, 0.0f); newMoves (p, i, rng); }
            waved = true;
        }
        if (! locked ("freq:" + juce::String (i)))
        {
            if (! dirts.empty() && b.getBase (L::pFDrive) > 1.0f && rng.nextFloat() > 0.5f * amount) b.set (L::pDirt, dirts[(size_t) rng.nextInt ((int) dirts.size())]);
            if (! filters.empty() && rng.nextFloat() < 0.4f * (1.0f - amount)) b.set (L::pFType, filters[(size_t) rng.nextInt ((int) filters.size())]);
        }
        settle (b, loud[(size_t) i]);
        b.touched(); any = true;
    }
    if (! any) return false;

    // a bass stands on something plain
    if (bass)
    {
        bool sub = false; float lowest = 0; int lead = order.front();
        for (auto& l : view.layers) { sub = sub || isSub (*l.source); lowest = juce::jmin (lowest, l.source->getBase (L::pTune)); }
        if (! sub) if (const int k = layers::addLayer (e); k >= 0)
        {
            view = layers::read (e);
            auto& b = *view.layers[(size_t) k].source; const auto& top = *view.layers[(size_t) lead].source; juce::String err;
            for (int q = 0; q < L::numLayerParams; ++q) if (q >= L::pAAtk && q <= L::pCurve) b.set (q, top.getBase (q));
            b.set (L::pSource, 0); b.loadWave ("Basic shapes/Basic Shapes", err); b.set (L::pPos, 0); b.set (L::pUni, 1); b.set (L::pPan, 0); b.set (L::pWidth, 0);
            b.set (L::pTune, juce::jmin (-12.0f, juce::jmax (-24.0f, std::round (lowest / 12.0f) * 12.0f))); b.set (L::pHigh, 160); b.set (L::pFType, 1); b.set (L::pFCut, 400); b.set (L::pFRes, 0); b.set (L::pFEnv, 0); b.set (L::pDrift, 0);
            for (int q : { (int) L::pVVoices, (int) L::pVMode, (int) L::pVGlide, (int) L::pVBend }) b.set (q, top.getBase (q));
            if (top.getBase (L::pRhythm) > 0.5f) for (int q = 0; q < R::count; ++q) b.set (L::pRhythm + q, top.getBase (L::pRhythm + q));
            settle (b, loud[(size_t) lead] - 2.0f);
            b.touched();
        }
    }

    // it moves at a speed that fits: the same, or two or four times quicker
    const auto speeds = juce::StringArray::fromTokens (from.state.getProperty ("speeds").toString(), " ", "");
    if (! speeds.isEmpty() && ! locked ("moves")) for (int i = 0; i < 3; ++i)
    {
        if (locked ("mod:" + juce::String (rig::ModMatrix::firstPath + i))) continue;
        auto& m = e.mods.source (rig::ModMatrix::firstPath + i);
        const auto& s = speeds[rng.nextInt (speeds.size())];
        if (s.isEmpty() || m.getBase (P::pSync) > 0.5f) continue;
        if (const int sync = s.fromFirstOccurrenceOf ("/", false, false).getIntValue(); sync > 0) m.set (P::pSync, (float) sync);
        else { static const float times[] { 1.0f, 0.5f, 0.25f }; m.set (P::pTime, s.getFloatValue() * times[rng.nextInt (3)]); }
    }

    // the same room, and the same machine at the end
    view = layers::read (e);
    for (auto& s : spaces)
    {
        if (locked ("fxchain") || rng.nextFloat() < 0.6f * amount) continue;
        for (auto* b : view.master)
        {
            if (rig::nodeTypeToString (b->getType()) != s.getType().toString() && rig::nodeTypeToString (b->getType()) != s.getProperty ("type").toString()) continue;
            if (locked ("fx:" + juce::String (b->id))) continue;
            const int mix = b->indexOf ("mix"); const float amountIn = mix >= 0 ? b->getBase (mix) : 0.0f;
            auto v = s.createCopy(); v.setProperty ("id", juce::String (b->id), nullptr);
            b->fromState (v); if (mix >= 0) b->set (mix, juce::jmin (amountIn, bass ? 25.0f : 100.0f));
            b->touched();
        }
    }
    if (auto* m = view.section; m != nullptr && hasSection)
    {
        auto same = [&] (const char* key, int on, std::initializer_list<int> knobs) { if (locked (key) || theirs.getBase (on) < 0.5f || rng.nextFloat() < 0.6f * amount) return; m->set (on, 1); for (int q : knobs) m->set (q, theirs.getBase (q)); };
        same ("mtape", M::pTapeOn, { M::pWarble, M::pFlutter, M::pAge, M::pHiss });
        if (m->getBase (M::pDirtOn) > 0.5f) same ("mdirt", M::pDirtOn, { M::pDirtType, M::pTone });
        m->touched();
    }
    levelSound (p);
    { const auto it = p.filter.isEmpty() ? plainName (p.soundName()) : oneOf (p); e.presetName = it.substring (0, 1).toUpperCase() + it.substring (1) + " from " + plainName (from.name); }
    e.notifyGraphChanged(); e.markDirty();
    return true;
}
} // namespace ts::match
