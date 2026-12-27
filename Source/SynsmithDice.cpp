#include <numeric>
#include "SynsmithDice.h"
#include "SynsmithLayers.h"
#include "Library.h"
#include "Preview.h"

namespace ts::syndice
{
namespace
{
using L = rig::LayerBlock;
const std::vector<int> timbreKnobs { L::pSource, L::pPos, L::pBendW, L::pFold, L::pHarm, L::pUni, L::pDet, L::pSpread, L::pNoise, L::pPathA, L::pPathB, L::pPathC, L::pPathD, L::pPathTime, L::pPathMode,
                                     L::pKind, L::pMorph, L::pSize, L::pMat, L::pStiff, L::pRing, L::pBody, L::pForce, L::pRough, L::pChaos, L::pExciter, L::pPlace, L::pEarL, L::pEarR };
const std::vector<int> ampKnobs { L::pAAtk, L::pADec, L::pASus, L::pARel, L::pPan, L::pWidth, L::pPunch, L::pCurve };
const std::vector<int> freqKnobs { L::pFType, L::pFCut, L::pFRes, L::pFDrive, L::pDirt, L::pFEnv, L::pFKey, L::pEAtk, L::pEDec, L::pESus, L::pERel, L::pDrift };
using R = rig::RhythmIds; using M = rig::MasterBlock;
const std::vector<int> rhythmKnobs = [] { std::vector<int> v; for (int i = 0; i < R::count; ++i) v.push_back (L::pRhythm + i); return v; }();

/** A little either way, in knob travel; choices and tuning stay. */
void nudge (rig::Block& b, int i, juce::Random& rng, float by)
{
    const auto& s = b.getSpecs()[(size_t) i];
    if (s.isChoice() || s.toggle || s.noRand) return;
    const float p = s.toProportion (b.getBase (i));
    if (p <= 0.001f && rng.nextFloat() < 0.75f) return;    // what is off mostly stays off
    b.set (i, s.fromProportion (juce::jlimit (0.0f, 1.0f, p + by * (rng.nextFloat() + rng.nextFloat() - 1.0f))));
}

float somewhere (juce::Random& r, float lo, float hi) { return lo + (hi - lo) * r.nextFloat(); }

/** A layer from another sound in the pool (built off to one side). */
struct Donor
{
    std::unique_ptr<rig::Chain> chain;
    rig::LayerBlock* layer = nullptr;
    Donor (SynsmithProcessor& p, juce::Random& rng)
    {
        const auto from = pool (p);
        if (from.empty()) return;
        chain = library::build (p.engine, from[(size_t) rng.nextInt ((int) from.size())]);
        std::vector<rig::LayerBlock*> all;
        for (auto& n : chain->nodes) if (auto* sp = dynamic_cast<rig::Split*> (n.get())) for (auto& b : sp->branches) if (auto* l = dynamic_cast<rig::LayerBlock*> (b->chain->nodes.front().get())) all.push_back (l);
        if (! all.empty()) layer = all[(size_t) rng.nextInt ((int) all.size())];
    }
};

void take (rig::LayerBlock& to, const rig::LayerBlock& from, const std::vector<int>& knobs, juce::Random& rng, float by)
{
    for (int i : knobs) { to.set (i, from.getBase (i)); nudge (to, i, rng, by); }
}

void rollTimbre (SynsmithProcessor& p, rig::LayerBlock& b, juce::Random& rng)
{
    juce::String err;
    if (rng.nextFloat() < 0.5f)
    {
        Donor d (p, rng);
        if (d.layer != nullptr)
        {
            take (b, *d.layer, timbreKnobs, rng, 0.16f);
            if (! d.layer->isModel()) b.loadWave (d.layer->waveRef(), err);
            else if (b.getChoice (L::pExciter) == rig::ModelVoice::Layer && b.getChoice (L::pModBy) == 0) b.set (L::pExciter, (float) rng.nextInt (4));
            return;
        }
    }
    if (rng.nextFloat() < 0.55f)
    {
        const auto& o = library::objects();
        library::applyObject (b, o[(size_t) rng.nextInt ((int) o.size())].name);
        for (int i : timbreKnobs) nudge (b, i, rng, 0.3f);
        if (rng.nextFloat() < 0.35f) b.set (L::pExciter, (float) rng.nextInt (4));     // the wrong tool for the job
        if (rng.nextFloat() < 0.25f) b.set (L::pMat, rng.nextFloat() * 100.0f);
        return;
    }
    // a wave, mostly from the shelves made for this
    b.set (L::pSource, 0.0f);
    const auto& w = L::waves();
    static const juce::StringArray good { "Metal", "Vocal", "Dark", "Aggressive", "Digital" };
    for (int tries = 0; tries < 40; ++tries)
    {
        const auto& x = w[(size_t) rng.nextInt ((int) w.size())];
        if (good.contains (x.category) || rng.nextFloat() < 0.12f) { b.loadWave (x.ref, err); break; }
    }
    b.set (L::pPos, somewhere (rng, 0, 70)); b.set (L::pUni, (float) (1 + rng.nextInt (7))); b.set (L::pDet, somewhere (rng, 8, 34)); b.set (L::pSpread, somewhere (rng, 40, 100));
    b.set (L::pBendW, rng.nextFloat() < 0.35f ? somewhere (rng, -45, 45) : 0.0f);
    b.set (L::pFold, rng.nextFloat() < 0.35f ? somewhere (rng, 5, 50) : 0.0f);
    b.set (L::pHarm, rng.nextFloat() < 0.25f ? somewhere (rng, 5, 50) : 0.0f);
    b.set (L::pNoise, rng.nextFloat() < 0.2f ? somewhere (rng, 8, 35) : 0.0f);
    const bool goes = rng.nextFloat() < 0.75f;
    for (int i : { (int) L::pPathA, (int) L::pPathB, (int) L::pPathC, (int) L::pPathD }) b.set (i, goes && i != L::pPathA ? somewhere (rng, -40, 70) : 0.0f);
    b.set (L::pPathTime, std::exp (somewhere (rng, std::log (0.5f), std::log (40.0f))));
    b.set (L::pPathMode, (float) rng.nextInt (3));
}

void rollEnvelope (rig::LayerBlock& b, bool filter, juce::Random& rng)
{
    const auto all = library::envelopes (filter);
    library::apply (b, all[(size_t) rng.nextInt ((int) all.size())], filter);
    for (int i : filter ? std::vector<int> { L::pEAtk, L::pEDec, L::pESus, L::pERel, L::pFEnv } : std::vector<int> { L::pAAtk, L::pADec, L::pASus, L::pARel, L::pCurve, L::pPunch }) nudge (b, i, rng, 0.16f);
}

void rollRhythm (rig::Block& b, int base, juce::Random& rng)
{
    const auto all = library::rhythms();
    library::apply (b, base, all[(size_t) rng.nextInt ((int) all.size())]);
    const int steps = juce::roundToInt (b.getBase (base + R::Steps));
    // move a step or two, sometimes lose or gain one at the end
    for (int k = rng.nextInt (4); --k >= 0;) { const int i = rng.nextInt (steps); b.set (base + R::L1 + i, b.getBase (base + R::L1 + i) < 0.1f ? somewhere (rng, 0.3f, 1.0f) : rng.nextFloat() < 0.5f ? 0.0f : somewhere (rng, 0.2f, 1.0f)); }
    if (rng.nextFloat() < 0.2f && steps > 3) b.set (base + R::Steps, (float) juce::jlimit (3, 16, steps + (rng.nextBool() ? 1 : -1)));
    for (int i : { (int) R::Swing, (int) R::Length, (int) R::Shape, (int) R::Chance }) nudge (b, base + i, rng, 0.14f);
    float most = 0; for (int i = 0; i < juce::roundToInt (b.getBase (base + R::Steps)); ++i) most = juce::jmax (most, b.getBase (base + R::L1 + i));
    if (most < 0.7f) b.set (base + R::L1, 1.0f);
}

/** One part of the master section. */
void rollMaster (rig::MasterBlock& m, const juce::String& part, juce::Random& rng)
{
    auto roll = [&] (std::initializer_list<int> knobs) { for (int i : knobs) { const auto& s = m.getSpecs()[(size_t) i]; if (s.isChoice()) m.set (i, (float) rng.nextInt (s.choices.size())); else m.set (i, s.fromProportion (somewhere (rng, s.toProportion (s.randMin), s.toProportion (s.randMax)))); } };
    if (part == "mdirt") { roll ({ M::pDirtType, M::pDrive, M::pTone, M::pDirtMix }); m.set (M::pDirtOn, 1); }
    if (part == "mfilter")
    {
        static const int types[] { 1, 1, 10, 10, 0, 2, 9, 11, 13, 15, 16, 18 };
        roll ({ M::pFCut, M::pFRes, M::pFKey }); m.set (M::pFType, (float) types[rng.nextInt ((int) std::size (types))]);
        const auto all = library::envelopes (true); const auto& e = all[(size_t) rng.nextInt ((int) all.size())];
        m.set (M::pEAtk, e.a); m.set (M::pEDec, e.d); m.set (M::pESus, e.s); m.set (M::pERel, e.r); m.set (M::pFEnv, e.amount * somewhere (rng, 0.3f, 0.9f)); m.set (M::pFilterOn, 1);
    }
    if (part == "mtape") { roll ({ M::pWarble, M::pFlutter, M::pAge, M::pHiss, M::pDrops }); if (rng.nextFloat() < 0.6f) m.set (M::pDrops, 0); m.set (M::pTapeOn, 1); }
    if (part == "mglue") { roll ({ M::pSqueeze, M::pWeight, M::pMono, M::pWidth }); m.set (M::pGlueOn, 1); }
    if (part == "mplay") { roll ({ M::pAnalog }); m.set (M::pPlayOn, 1); }
    if (part == "mrhythm") rollRhythm (m, M::pRhythm, rng);
    m.touched();
}

/** How much of a low, dull note gets through an effect set like this one, as a gain. */
double lets (rig::Engine& e, const rig::Block& b)
{
    const juce::ScopedNoDenormals quick;
    auto node = e.createNode (b.getType());
    auto* t = dynamic_cast<rig::Block*> (node.get()); if (t == nullptr) return 1.0;
    t->fromState (b.toState()); t->prepare (48000.0, 256);
    juce::AudioBuffer<float> buf (2, 256); double in = 0, out = 0, ph = 0; float lp = 0;
    for (int k = 0; k < 280; ++k)
    {
        for (int i = 0; i < 256; ++i) { ph += 98.0 / 48000.0; ph -= std::floor (ph); lp += 0.06f * ((float) (2.0 * ph - 1.0) * 0.4f - lp); for (int c = 0; c < 2; ++c) buf.setSample (c, i, lp); in += 2.0 * lp * lp; }
        t->process (buf, 256);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) out += buf.getSample (c, i) * buf.getSample (c, i);
    }
    return std::sqrt (out / in);
}

void rollEffect (rig::Engine& e, rig::Block& b, juce::Random& rng)
{
    const int mix = b.indexOf ("mix");
    const auto c = b.getCategory();
    // (some settings swallow the sound whole: those are thrown again)
    for (int tries = 0; tries < 8; ++tries)
    {
        b.randomise (rng, 1.0f);
        if (mix >= 0 && (c == rig::Category::Delay || c == rig::Category::Reverb)) b.set (mix, somewhere (rng, 12, 38));
        if (b.getType() == rig::NodeType::Delay) { static const int notes[] { 3, 5, 6, 7, 8, 8, 9, 10, 10, 11, 13 }; b.set (b.indexOf ("note"), (float) notes[rng.nextInt ((int) std::size (notes))]); }
        // (a flanger or phaser near runaway rings like a siren on whichever note it finds)
        if (const int fb = b.indexOf ("feedback"); fb >= 0 && c == rig::Category::Modulation) b.set (fb, juce::jlimit (-65.0f, 65.0f, b.getBase (fb)));
        if (const double g = lets (e, b); g > 0.12 && g < 1.8) break;
    }
    b.touched();
}

/** Where a movement may go in a layer, and how far it is sensible to push it. */
struct Spot { int param; float most; };
const Spot spots[] { { L::pFCut, 0.35f }, { L::pPos, 0.5f }, { L::pFold, 0.4f }, { L::pBendW, 0.2f }, { L::pHarm, 0.3f }, { L::pFRes, 0.25f }, { L::pPan, 0.35f }, { L::pRhythm + R::Length, 0.35f }, { L::pRhythm + R::Depth, -0.5f } };
const Spot modelSpots[] { { L::pFCut, 0.3f }, { L::pMorph, 0.5f }, { L::pForce, 0.3f }, { L::pPlace, 0.35f }, { L::pStiff, 0.3f }, { L::pRough, 0.35f }, { L::pChaos, 0.4f }, { L::pMat, 0.25f }, { L::pSize, 0.07f }, { L::pEarL, 0.3f }, { L::pPan, 0.35f } };

void rollMoves (SynsmithProcessor& p, rig::LayerBlock& b, juce::Random& rng)
{
    auto& e = p.engine;
    for (int i = (int) e.mods.routes.size(); --i >= 0;) if (auto& r = e.mods.routes[(size_t) i]; r.target == b.id && ! p.locks.contains ("route:" + r.target + ":" + juce::String (r.param))) e.removeModRoute (i);
    // slow things mostly
    static const int from[] { 9, 9, 10, 10, 11, 12, 12, 0, 1, 2, 6, 13, 17 };
    const int n = 2 + rng.nextInt (3);
    juce::StringArray used;
    for (int k = 0; k < n; ++k)
    {
        const auto s = b.isModel() ? modelSpots[rng.nextInt ((int) std::size (modelSpots))] : spots[rng.nextInt ((int) std::size (spots))];
        const auto key = juce::String (s.param);
        if (s.param >= L::pRhythm && b.getBase (L::pRhythm) < 0.5f) continue;   // nothing there to move
        if (used.contains (key)) continue;
        used.add (key);
        e.addModRoute (from[rng.nextInt ((int) std::size (from))], b.id, s.param, s.most * somewhere (rng, 0.3f, 1.0f) * (rng.nextFloat() < 0.35f ? -1.0f : 1.0f));
    }
}

void rollSource (SynsmithProcessor& p, int index, juce::Random& rng)
{
    auto& m = p.engine.mods.source (index);
    if (m.getKind() == rig::ModKind::Path)
    {
        // a wandering line, back where it began
        float y = rng.nextFloat(), v = 0; const float rough = somewhere (rng, 0.05f, 0.3f);
        std::vector<float> pts;
        for (int i = 0; i < rig::PathMod::points; ++i) { v = v * 0.6f + rough * (rng.nextFloat() * 2.0f - 1.0f); y = juce::jlimit (0.0f, 1.0f, y + v); if (y <= 0.0f || y >= 1.0f) v = -v; pts.push_back (y); }
        for (int i = 0; i < 5; ++i) { const float f = (float) (i + 1) / 5.0f; auto& q = pts[(size_t) (rig::PathMod::points - 5 + i)]; q += (pts[0] - q) * f; }
        for (int i = 0; i < rig::PathMod::points; ++i) m.set (rig::PathMod::pPoint1 + i, pts[(size_t) i]);
        m.set (rig::PathMod::pTime, std::exp (somewhere (rng, std::log (4.0f), std::log (110.0f))));
        return;
    }
    for (int i = 0; i < m.numParams(); ++i)
    {
        const auto& s = m.getSpecs()[(size_t) i];
        if (s.noRand || s.id == "depth" || s.id == "polarity" || s.id == "retrig") continue;
        if (s.isChoice()) m.set (i, (float) rng.nextInt (s.choices.size()));
        else m.set (i, s.hasRand ? s.fromProportion (somewhere (rng, s.toProportion (s.randMin), s.toProportion (s.randMax))) : s.fromProportion (rng.nextFloat()));
    }
}
}

rig::LayerBlock* source (rig::Engine& e, int i)
{
    const auto v = layers::read (e);
    return v.layers.empty() ? nullptr : v.layers[(size_t) juce::jlimit (0, (int) v.layers.size() - 1, i)].source;
}

std::vector<int> pool (const SynsmithProcessor& p)
{
    if (p.diceFollowsFilter && ! p.filter.isEmpty()) if (auto f = p.filtered(); ! f.empty()) return f;
    std::vector<int> all ((size_t) library::patches().size());
    std::iota (all.begin(), all.end(), 0);
    return all;
}

void roll (SynsmithProcessor& p, const juce::String& key, juce::Random& rng)
{
    auto locked = [&p] (const juce::String& k) { return p.locks.contains (k); };
    if (locked (key)) return;
    auto& e = p.engine;
    const auto part = key.upToFirstOccurrenceOf (":", false, false);
    const int n = key.contains (":") ? key.getTrailingIntValue() : 0;
    const juce::String tail (":" + juce::String (n));
    rig::Engine::UndoGroup group (e);
    if (part == "timbre" || part == "amp" || part == "freq" || part == "rhythm" || part == "moves" || part == "layer")
    {
        if (part == "moves" && ! key.contains (":"))
        {
            const auto v = layers::read (e);
            for (int i = 0; i < 3; ++i) if (! locked ("mod:" + juce::String (rig::ModMatrix::firstPath + i))) rollSource (p, rig::ModMatrix::firstPath + i, rng);
            for (int i : { 0, 1, 2, 6, 12 }) if (! locked ("mod:" + juce::String (i))) rollSource (p, i, rng);
            for (int i = 0; i < (int) v.layers.size(); ++i) if (! locked ("moves:" + juce::String (i)) && ! locked ("layer:" + juce::String (i))) rollMoves (p, *v.layers[(size_t) i].source, rng);
            e.markDirty();
            return;
        }
        auto* b = source (e, n);
        if (b == nullptr || locked ("layer" + tail)) return;
        const bool all = part == "layer";
        auto go = [&] (const char* what) { return (all || part == what) && ! locked (what + tail); };
        const bool sounds = part != "moves";
        const float was = sounds ? Preview::render (b->toState(), 48, 1.6, 1.8, 16000.0).loudness() : 0.0f;
        if (go ("timbre")) rollTimbre (p, *b, rng);
        if (go ("amp"))
        {
            Donor d (p, rng);
            if (d.layer != nullptr && rng.nextFloat() < 0.5f) take (*b, *d.layer, ampKnobs, rng, 0.12f);
            else { rollEnvelope (*b, false, rng); b->set (L::pPan, rng.nextFloat() < 0.4f ? somewhere (rng, -40, 40) : 0.0f); b->set (L::pWidth, somewhere (rng, 80, 160)); }
        }
        if (go ("freq"))
        {
            Donor d (p, rng);
            if (d.layer != nullptr && rng.nextFloat() < 0.55f) take (*b, *d.layer, freqKnobs, rng, 0.14f);
            else
            {
                rollEnvelope (*b, true, rng);
                static const int types[] { 1, 1, 1, 10, 10, 10, 0, 2, 8, 3, 9, 11, 13, 15, 16, 18 };
                b->set (L::pFType, (float) types[rng.nextInt ((int) std::size (types))]);
                b->set (L::pFCut, std::exp (somewhere (rng, std::log (260.0f), std::log (6500.0f))));
                b->set (L::pFRes, somewhere (rng, 0, 55)); b->set (L::pFDrive, rng.nextFloat() < 0.5f ? somewhere (rng, 5, 60) : 0.0f); b->set (L::pDrift, somewhere (rng, 5, 40)); b->set (L::pDirt, rng.nextFloat() < 0.5f ? (float) rng.nextInt (rig::Dirt::numTypes) : 0.0f);
            }
        }
        if (go ("rhythm"))
        {
            // on its own dice always something; with the whole layer, now and then
            if (! all || rng.nextFloat() < 0.35f) rollRhythm (*b, L::pRhythm, rng);
            else b->set (L::pRhythm, 0.0f);
            if (all && n > 0 && rng.nextFloat() < 0.25f) { b->set (L::pRhythm, 1.0f); b->set (L::pRhythm + R::From, (float) (1 + rng.nextInt (n))); }
            // something slow to start can't be struck again every step: chop it instead
            if (b->getBase (L::pAAtk) > 60.0f || (b->isModel() && b->getChoice (L::pExciter) != rig::ModelVoice::Hammer && b->getChoice (L::pExciter) != rig::ModelVoice::Pick)) b->set (L::pRhythm + R::Mode, 0.0f);
        }
        if (go ("moves")) rollMoves (p, *b, rng);
        if (sounds)
        {
            // as loud as it was (and if it came out silent, not silent)
            for (int tries = 0; tries < 3; ++tries)
            {
                const float now = Preview::render (b->toState(), 48, 1.6, 1.8, 16000.0).loudness();
                if (now < -55.0f) { b->set (L::pFCut, juce::jmax (1500.0f, b->getBase (L::pFCut))); b->set (L::pFType, 1.0f); b->set (L::pAAtk, juce::jmin (900.0f, b->getBase (L::pAAtk))); b->set (L::pASus, juce::jmax (60.0f, b->getBase (L::pASus))); if (tries < 2) continue; }
                b->set (L::pVLevel, juce::jlimit (-40.0f, 3.0f, b->getBase (L::pVLevel) + juce::jlimit (-18.0f, 12.0f, juce::jmax (-34.0f, was) - now)));
                break;
            }
        }
        b->touched();
    }
    else if (juce::StringArray { "mdirt", "mfilter", "mtape", "mglue", "mplay", "mrhythm" }.contains (part)) { if (auto* m = layers::read (e).section) rollMaster (*m, part, rng); }
    else if (part == "mod") rollSource (p, n, rng);
    else if (part == "route")
    {
        // how far one movement pushes one thing
        for (int i = 0; i < (int) e.mods.routes.size(); ++i)
            if (auto& r = e.mods.routes[(size_t) i]; "route:" + r.target + ":" + juce::String (r.param) == key) e.mods.setAmount (i, somewhere (rng, 0.06f, 0.6f) * (rng.nextBool() ? 1.0f : -1.0f));
    }
    else if (part == "macros") for (int i = 0; i < rig::PlayBlock::numMacros; ++i) e.mods.play.set (rig::PlayBlock::pMacro1 + i, std::round (somewhere (rng, -65, 65)));
    else if (part == "blend")
    {
        auto& pl = e.mods.play;
        const int count = 5 + rng.nextInt (5);
        double a = rng.nextDouble() * 6.283;
        for (int i = 0; i < count; ++i)
        {
            a += 6.283 / count * somewhere (rng, 0.4f, 1.9f);
            const float rad = somewhere (rng, 0.12f, 0.46f);
            pl.set (rig::PlayBlock::pPathX1 + i, juce::jlimit (0.04f, 0.96f, 0.5f + rad * (float) std::cos (a)));
            pl.set (rig::PlayBlock::pPathY1 + i, juce::jlimit (0.04f, 0.96f, 0.5f + rad * (float) std::sin (a)));
        }
        pl.set (rig::PlayBlock::pCount, (float) count); pl.set (rig::PlayBlock::pFollow, 1.0f);
        pl.set (rig::PlayBlock::pTime, std::round (std::exp (somewhere (rng, std::log (8.0f), std::log (110.0f)))));
    }
    else if (part == "fx") { if (auto* b = dynamic_cast<rig::Block*> (e.findNode (key.fromFirstOccurrenceOf (":", false, false)))) rollEffect (e, *b, rng); }
    else if (part == "fxchain")
    {
        // the locked effects stay where they are, the rest go, one to four new ones come in
        const bool master = ! key.contains (":");
        const auto v = layers::read (e);
        if (! master && ! juce::isPositiveAndBelow (n, (int) v.layers.size())) return;
        auto* target = master ? &e.getRoot() : v.layers[(size_t) n].chain;
        juce::StringArray gone;
        for (auto* b : master ? v.master : v.layers[(size_t) n].fx) if (! locked ("fx:" + juce::String (b->id))) gone.add (b->id);
        for (auto& g : gone) e.remove (g);
        using T = rig::NodeType;
        static const T kinds[] { T::Chorus, T::Phaser, T::Flanger, T::Tremolo, T::Delay, T::Delay, T::Reverb, T::Reverb, T::Reverb, T::Overdrive, T::Crusher, T::Vibe, T::Punish, T::Punish, T::Motion, T::Distortion };
        std::vector<T> pick;
        for (int i = (master ? 2 : 1) + rng.nextInt (3); --i >= 0;) pick.push_back (kinds[rng.nextInt ((int) std::size (kinds))]);
        auto rank = [] (T t) { const auto c = rig::categoryForBuiltIn (t); return c == rig::Category::Drive ? 1 : c == rig::Category::Modulation ? 2 : c == rig::Category::Delay ? 3 : 4; };
        std::sort (pick.begin(), pick.end(), [&] (T a, T b) { return rank (a) != rank (b) ? rank (a) < rank (b) : (int) a < (int) b; });
        pick.erase (std::unique (pick.begin(), pick.end()), pick.end());
        for (auto t : pick) if (auto node = e.createNode (t)) { if (auto* b = dynamic_cast<rig::Block*> (node.get())) rollEffect (e, *b, rng); e.insert (std::move (node), *target, -1); }
        e.notifyGraphChanged();
    }
    e.markDirty();
}

void rollAll (SynsmithProcessor& p, juce::Random& rng)
{
    auto locked = [&p] (const juce::String& k) { return p.locks.contains (k); };
    rig::Engine::UndoGroup group (p.engine);
    const auto count = layers::read (p.engine).layers.size();
    for (size_t i = 0; i < count; ++i)
    {
        roll (p, "layer:" + juce::String ((int) i), rng);
        if (! locked ("layer:" + juce::String ((int) i)) && ! locked ("fxchain:" + juce::String ((int) i)) && ! layers::read (p.engine).layers[i].fx.empty()) roll (p, "fxchain:" + juce::String ((int) i), rng);
    }
    if (! locked ("moves")) for (int i = 0; i < 3; ++i) roll (p, "mod:" + juce::String (rig::ModMatrix::firstPath + i), rng);
    roll (p, "blend", rng);
    roll (p, "fxchain", rng);
    // the master section: a little of it, and not always
    if (auto* m = layers::read (p.engine).section)
    {
        auto sometimes = [&] (const char* key, int on, float often) { if (locked (key)) return; m->set (on, 0.0f); if (rng.nextFloat() < often) roll (p, key, rng); };
        sometimes ("mdirt", M::pDirtOn, 0.2f); sometimes ("mfilter", M::pFilterOn, 0.15f); sometimes ("mtape", M::pTapeOn, 0.3f); sometimes ("mglue", M::pGlueOn, 0.35f); sometimes ("mrhythm", M::pRhythm, 0.4f);
        if (! locked ("mrhythm") && rng.nextFloat() < 0.8f) m->set (M::pRhythm, 0.0f);     // (mostly for the layers to follow)
        m->set (M::pStop, 0.0f); m->touched();
    }
    p.engine.markDirty();
}
} // namespace ts::syndice
