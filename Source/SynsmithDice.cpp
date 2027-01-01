#include <numeric>
#include <optional>
#include "DiceParts.h"
#include "Preview.h"
#include "Engine/Backstage.h"

namespace ts::syndice
{
namespace
{
const std::vector<int> timbreKnobs { L::pSource, L::pPos, L::pBendW, L::pFold, L::pHarm, L::pUni, L::pDet, L::pSpread, L::pOctDown, L::pOctUp, L::pNoise, L::pPathA, L::pPathB, L::pPathC, L::pPathD, L::pPathTime, L::pPathMode,
                                     L::pKind, L::pMorph, L::pSize, L::pMat, L::pStiff, L::pRing, L::pBody, L::pForce, L::pRough, L::pChaos, L::pExciter, L::pPlace, L::pEarL, L::pEarR,
                                     L::pSMode, L::pSStart, L::pSEnd, L::pSPos, L::pSGrain, L::pSScatter, L::pSDensity, L::pSSpeed, L::pSRev, L::pSWave, L::pSKeys };
const std::vector<int> ampKnobs { L::pAAtk, L::pADec, L::pASus, L::pARel, L::pPan, L::pWidth, L::pPunch, L::pCurve };
const std::vector<int> freqKnobs { L::pFType, L::pFCut, L::pFRes, L::pFDrive, L::pDirt, L::pFEnv, L::pFKey, L::pEAtk, L::pEDec, L::pESus, L::pERel, L::pDrift };
const std::vector<int> rhythmKnobs = [] { std::vector<int> v; for (int i = 0; i < R::count; ++i) v.push_back (L::pRhythm + i); return v; }();

}

void nudge (rig::Block& b, int i, juce::Random& rng, float by)
{
    const auto& s = b.getSpecs()[(size_t) i];
    if (s.isChoice() || s.toggle || s.noRand) return;
    const float p = s.toProportion (b.getBase (i));
    if (p <= 0.001f && rng.nextFloat() < 0.75f) return;    // what is off mostly stays off
    b.set (i, s.fromProportion (juce::jlimit (0.0f, 1.0f, p + by * (rng.nextFloat() + rng.nextFloat() - 1.0f))));
}

float somewhere (juce::Random& r, float lo, float hi) { return lo + (hi - lo) * r.nextFloat(); }

//==============================================================================
Parent::Parent (rig::Engine& e, int p) : patch (p), chain (library::build (e, p))
{
    for (auto& n : chain->nodes)
    {
        if (auto* sp = dynamic_cast<rig::Split*> (n.get()))
        {
            for (auto& b : sp->branches)
            {
                auto* l = dynamic_cast<L*> (b->chain->nodes.front().get());
                if (l == nullptr) continue;
                layers.push_back (l); fx.emplace_back();
                for (auto& x : b->chain->nodes) if (auto* f = dynamic_cast<rig::Block*> (x.get()); f != nullptr && f != l) fx.back().push_back (f);
            }
        }
        else if (auto* m = dynamic_cast<M*> (n.get())) section = m;
        else if (auto* b = dynamic_cast<rig::Block*> (n.get())) master.push_back (b);
    }
}

std::unique_ptr<rig::Node> copyOf (rig::Engine& e, const rig::Block& b)
{
    auto node = e.createNode (b.getType());
    auto v = b.toState().createCopy();
    v.setProperty ("id", juce::String (node->id), nullptr);
    if (auto* t = dynamic_cast<rig::Block*> (node.get())) t->fromState (v);
    return node;
}

float loudnessOf (const L& b) { return Preview::render (b.toState(), 48, 1.6, 1.8, 16000.0).loudness(); }

void settle (L& b, float was)
{
    for (int tries = 0; tries < 3; ++tries)
    {
        const float now = loudnessOf (b);
        if (now < -55.0f)
        {
            b.set (L::pFCut, juce::jmax (1500.0f, b.getBase (L::pFCut))); b.set (L::pFType, 1.0f); b.set (L::pAAtk, juce::jmin (900.0f, b.getBase (L::pAAtk))); b.set (L::pASus, juce::jmax (60.0f, b.getBase (L::pASus)));
            if (tries < 2) continue;
        }
        b.set (L::pVLevel, juce::jlimit (-40.0f, 3.0f, b.getBase (L::pVLevel) + juce::jlimit (-18.0f, 12.0f, juce::jmax (-34.0f, was) - now)));
        break;
    }
}

rig::judge::Job jobOf (const SynsmithProcessor& p)
{
    using J = rig::judge::Job; if (! p.diceFollowsFilter) return J::Any;
    const auto& k = p.filter.category; auto starts = [&k] (std::initializer_list<const char*> any) { for (auto* x : any) if (k.startsWith (x)) return true; return false; };
    if (starts ({ "Bass" })) return J::Low; if (starts ({ "Loops", "Rhythmic" })) return J::Beat; if (starts ({ "Impacts" })) return J::Hit;
    // (a rhythmic pad is a pad that moves in time, not a beat: chopped to pieces, nobody liked it)
    if (starts ({ "Dark", "Drones", "Evolving", "Strings" })) return J::Held;
    if (p.filter.tags.contains ("rhythmic")) return J::Beat;
    if (starts ({ "Dark", "Drones", "Evolving", "Strings" }) || p.filter.tags.contains ("ambient") || p.filter.tags.contains ("still")) return J::Held;
    return J::Any;
}
std::vector<int> keysFor (const SynsmithProcessor& p)
{
    const auto& k = p.filter.category; for (auto* x : { "Bass", "Rhythmic", "Impacts", "Loops", "Leads" }) if (k.startsWith (x)) return { 40 };
    return { 40, 47, 55 };
}

/** A few seconds of it, played to one side. */
static juce::AudioBuffer<float> listen (SynsmithProcessor& p)
{
    float slow = 0; for (auto& l : layers::read (p.engine).layers) if (l.source != nullptr) slow = juce::jmax (slow, l.source->getBase (L::pAAtk));
    const juce::ScopedNoDenormals quick; const juce::ScopedValueSetter<bool> hidden (rig::backstage, true);
    rig::Engine e; e.setKeys (true); e.limiterOn = false; e.mods.notesDrive = true; e.prepare (48000.0, 512);
    e.setState (p.engine.getState (false), false);
    const int blocks = (int) (juce::jlimit (2.5, 4.5, 2.5 + slow * 0.0012) * 48000.0 / 512.0); const auto keys = keysFor (p);
    juce::AudioBuffer<float> out (2, blocks * 512), buf (2, 512);
    for (int k = -20; k < blocks; ++k)
    {
        buf.clear(); juce::MidiBuffer m; if (k == 0) for (int n : keys) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
        e.process (buf, m); if (k >= 0) for (int c = 0; c < 2; ++c) out.copyFrom (c, k * 512, buf, c, 0, 512);
    }
    return out;
}
rig::judge::Traits hear (SynsmithProcessor& p) { const auto a = listen (p); return rig::judge::Traits::of (a.getReadPointer (0), a.getReadPointer (1), a.getNumSamples(), 48000.0); }

void levelSound (SynsmithProcessor& p, rig::judge::Traits* heard)
{
    const auto v = layers::read (p.engine); bool leave = false;
    for (int i = 0; i < (int) v.layers.size(); ++i) leave = leave || v.layers[(size_t) i].source == nullptr || p.locks.contains ("layer:" + juce::String (i)) || p.locks.contains ("amp:" + juce::String (i));
    if (leave) { if (heard != nullptr) *heard = hear (p); return; }
    const auto a = listen (p); if (heard != nullptr) *heard = rig::judge::Traits::of (a.getReadPointer (0), a.getReadPointer (1), a.getNumSamples(), 48000.0);
    double best = 0, sum = 0; constexpr int win = 47; std::vector<double> power;       // half a second
    for (int at = 0; at + 512 <= a.getNumSamples(); at += 512) { double s = 0; for (int c = 0; c < 2; ++c) { const float* x = a.getReadPointer (c, at); for (int i = 0; i < 512; ++i) s += 0.5 * x[i] * x[i]; } power.push_back (s / 512); }
    for (size_t i = 0; i < power.size(); ++i) { sum += power[i]; if (i >= win) sum -= power[i - win]; best = juce::jmax (best, sum / win); }
    if (! std::isfinite (best) || best < 1.0e-9) return;
    float left = juce::jlimit (-24.0f, 14.0f, -17.0f - (float) (10.0 * std::log10 (best)));
    if (heard != nullptr) heard->v[rig::judge::Traits::Loud] += left;
    // (on the last drive after the layers if there is one: what goes into it changes its sound)
    rig::Block* out = nullptr; int param = -1;
    for (auto* b : v.master) if (b->getCategory() == rig::Category::Drive && ! p.locks.contains ("fx:" + juce::String (b->id)) && ! p.locks.contains ("fxchain")) for (auto* id : { "out", "level" }) if (const int i = b->indexOf (id); i >= 0) { out = b; param = i; break; }
    if (out != nullptr) { const float was = out->getBase (param); out->set (param, was + left); left -= out->getBase (param) - was; out->touched(); }
    if (std::abs (left) > 0.2f) for (auto& l : v.layers) { l.source->set (L::pVLevel, l.source->getBase (L::pVLevel) + left); l.source->touched(); }
}

namespace
{
/** How much dirt a drive puts on, about 0..1, and the knobs that do it. */
float gritOf (const rig::Block& b)
{
    using N = rig::NodeType; auto k = [&b] (const char* id, float lo, float hi) { const int i = b.indexOf (id); return i < 0 ? 1.0f : juce::jlimit (0.0f, 1.0f, (b.getBase (i) - lo) / (hi - lo)); };
    if (rig::categoryForBuiltIn (b.getType()) != rig::Category::Drive && b.getType() != N::Crusher) return 0;
    if (b.getType() == N::Punish) return k ("amount", 0, 100) * (0.35f + 0.65f * k ("drive", 0, 140));
    if (b.getType() == N::Crusher) return k ("mix", 0, 100) * juce::jlimit (0.1f, 1.0f, 0.5f * k ("bits", 13, 5) + 0.5f * k ("down", 1, 10));
    if (b.getType() == N::Fuzz) return 0.4f + 0.6f * k ("fuzz", 0, 10);
    return 0.15f + 0.75f * k ("drive", 0, 10);
}
bool asked (const SynsmithProcessor& p, std::initializer_list<const char*> any) { if (! p.diceFollowsFilter) return false; for (auto* w : any) if (p.filter.tags.contains (w)) return true; return false; }
/** How much of it a sound can have: a word for dirt asks for more, but none of them for a wall of it. */
float gritFor (const SynsmithProcessor& p) { return asked (p, { "distorted", "noisy" }) ? 1.1f : asked (p, { "aggressive", "industrial", "doom", "glitching" }) ? 0.75f : 0.5f; }
float grit (SynsmithProcessor& p)
{
    float g = 0; const auto v = layers::read (p.engine); for (auto& l : v.layers) { for (auto* f : l.fx) g += gritOf (*f); if (l.source != nullptr) g += 0.2f * juce::jmax (0.0f, l.source->getBase (L::pFDrive) * 0.01f - 0.3f); }
    for (auto* b : v.master) g += 1.4f * gritOf (*b); if (v.section != nullptr && v.section->getBase (M::pDirtOn) > 0.5f) g += 0.3f; return g;
}
/** What chops, scatters and crushes, counted. */
float shards (SynsmithProcessor& p)
{
    float g = 0; const auto v = layers::read (p.engine); auto fx = [&g] (rig::Block* f) { if (f->getType() == rig::NodeType::Motion || f->getType() == rig::NodeType::Cloud) g += 0.6f; else if (f->getType() == rig::NodeType::Crusher) g += 0.7f; };
    for (auto& l : v.layers) { for (auto* f : l.fx) fx (f); if (l.source != nullptr && l.source->isSample() && l.source->getBase (L::pSMode) >= 3.0f) g += 0.4f + 0.012f * l.source->getBase (L::pSScatter); } for (auto* f : v.master) fx (f);
    return g;
}
/** Too much dirt is turned down, all of it together, and loose pieces of a sample are gathered in. */
void easeOff (SynsmithProcessor& p)
{
    const auto v = layers::read (p.engine); const float have = grit (p), most = gritFor (p); auto locked = [&p] (const juce::String& k) { return p.locks.contains (k); };
    auto down = [] (rig::Block& b, float by)
    {
        auto less = [&] (const char* id, float to) { if (const int i = b.indexOf (id); i >= 0) b.set (i, to + (b.getBase (i) - to) * by); };
        if (gritOf (b) <= 0) return; if (b.getType() == rig::NodeType::Crusher) { less ("mix", 0); less ("bits", 12); less ("down", 1); } else if (b.getType() == rig::NodeType::Punish) { less ("amount", 0); less ("drive", 0); } else { less ("fuzz", 0); less ("drive", 0); } b.touched();
    };
    if (have > most)
    {
        const float by = std::sqrt (most / have);
        for (size_t i = 0; i < v.layers.size(); ++i) { const juce::String at (":" + juce::String ((int) i)); if (locked ("layer" + at) || locked ("fxchain" + at)) continue; for (auto* f : v.layers[i].fx) if (! locked ("fx:" + juce::String (f->id))) down (*f, by); }
        if (! locked ("fxchain")) for (auto* f : v.master) if (! locked ("fx:" + juce::String (f->id))) down (*f, by);
    }
    if (! asked (p, { "glitching" })) for (size_t i = 0; i < v.layers.size(); ++i) if (auto* l = v.layers[i].source; l != nullptr && l->isSample() && ! locked ("layer:" + juce::String ((int) i)) && l->getBase (L::pSMode) >= 3.0f && l->getBase (L::pSScatter) > 25.0f) { l->set (L::pSScatter, 25.0f + 0.3f * (l->getBase (L::pSScatter) - 25.0f)); l->touched(); }
}
}

namespace
{
/** Rhythms in parts that fit: something low, something in the middle, something high and one more. */
struct Groove { int rate, steps; float swing; const char* part[4]; };
const std::vector<Groove>& grooves()
{
    static const std::vector<Groove> g {
        { 8, 16, 0, { "X.....X.X.......", "....X.......X...", "x.o.x.o.x.o.x.oo", "..............x." } }, { 8, 16, 0, { "X..X..X...X.....", "....X.......X..o", "o.x.o.x.o.x.o.x.", "x..............." } },
        { 8, 16, 0, { "X...X...X...X...", "..x...x...x...x.", "oooooooooooooooo", "....X.......X..." } }, { 8, 16, 0, { "X.......X.x.....", "........X.......", "x..x..x.x..x..x.", "....o.......o.o." } },
        { 8, 16, 0, { "X..x..x.X..x..x.", "....X.......X...", ".oo.oo.o.oo.oo.o", "X..............." } }, { 8, 16, 0, { "X.X...X..X......", "....X..o....X...", "xoooxoooxoooxooo", "..........x....." } },
        { 8, 16, 0, { "X.........X.....", "....X..o.o..X...", "x.x.x.x.x.x.x.x.", "......o.......x." } }, { 8, 16, 0, { "XX..X.X.XX..X.X.", "....X.......X...", "..o...o...o...o.", "X..............." } },
        { 8, 16, 18, { "X......xX.......", "....X.......X...", "x.xox.x.x.xox.xo", "..........o....." } }, { 8, 16, 14, { "X..o..X...X..o..", "....X.......X.o.", "x.o.x.o.x.o.x.o.", "..x.......x....." } },
        { 6, 12, 0, { "X.xX.xX.xX.x", "...X.....X..", "o.oo.oo.oo.o", "X..........." } }, { 6, 12, 0, { "X.....X..x..", "...X.....X..", "x.ox.ox.ox.o", "........x..." } },
        { 8, 14, 0, { "X..x..X....x..", "....X.....X...", "x.x.x.xx.x.x.x", "............o." } }, { 5, 16, 0, { "X.....X.X...X...", "....X.......X...", "x.o.x.o.x.o.x.o.", "X..............." } } };
    return g;
}
bool deep (const L&);
/** A pad or strings in time: one layer breathes on the beat, never all the way down, and the rest hold. */
void onePulse (SynsmithProcessor& p, juce::Random& rng)
{
    static const std::pair<int, const char*> beats[] { { 5, "XoxoXoxoXoxoXoxo" }, { 5, "X.xoX.xoX.xoX.xo" }, { 8, "X..x..x.X..x..x." }, { 8, "X.xoX.xoX.xoX.xo" }, { 5, "XxoxXxoxXxoxXxox" }, { 8, "X..o..x...o.x..." } };
    const auto v = layers::read (p.engine); std::vector<int> can; for (int i = 0; i < (int) v.layers.size(); ++i) if (v.layers[(size_t) i].source != nullptr && ! deep (*v.layers[(size_t) i].source)) can.push_back (i);
    // (the loudest of them, or it would pulse where nobody hears it)
    int one = can.empty() ? 0 : can[0]; for (int i : can) if (v.layers[(size_t) i].source->getBase (L::pVLevel) > v.layers[(size_t) one].source->getBase (L::pVLevel)) one = i; const auto& [rate, steps] = beats[rng.nextInt ((int) std::size (beats))];
    for (int i = 0; i < (int) v.layers.size(); ++i) if (auto* q = v.layers[(size_t) i].source)
    {
        const juce::String at (":" + juce::String (i)); if (p.locks.contains ("layer" + at) || p.locks.contains ("rhythm" + at)) continue; auto& l = *q; const int b = L::pRhythm;
        if (i != one) { l.set (b + R::On, 0); l.touched(); continue; }
        l.set (b + R::On, 1); l.set (b + R::From, 0); l.set (b + R::Mode, 0); l.set (b + R::Rate, (float) rate); l.set (b + R::Steps, 16); l.set (b + R::Swing, 0); l.set (b + R::Chance, 100); l.set (b + R::Start, 0);
        l.set (b + R::Depth, somewhere (rng, 60, 88)); l.set (b + R::Length, somewhere (rng, 70, 95)); l.set (b + R::Shape, somewhere (rng, 35, 80));
        for (int k = 0; k < 16; ++k) { const auto c = steps[k]; l.set (b + R::L1 + k, c == 'X' ? 1.0f : c == 'x' ? 0.72f : c == 'o' ? 0.42f : 0.12f); l.set (b + R::P1 + k, 0); }
        l.touched();
    }
    if (v.section != nullptr && ! p.locks.contains ("mrhythm")) { v.section->set (M::pRhythm + R::On, 0); v.section->touched(); }
}
/** A beat's layers all play the one rhythm, a part each. A loop keeps the rhythm it came with, and there is only one of those. */
void oneGroove (SynsmithProcessor& p, juce::Random& rng)
{
    if (jobOf (p) == rig::judge::Job::Held && p.filter.tags.contains ("rhythmic")) { onePulse (p, rng); return; }
    if (jobOf (p) != rig::judge::Job::Beat) return;
    const auto v = layers::read (p.engine); bool loops = false; for (auto& l : v.layers) if (l.source != nullptr && l.source->isSample()) if (auto* t = l.source->recording()) loops = loops || t->facts.bpm > 0;
    // (nearly every loop is in fours: nothing in threes or sevens over one)
    int pick = rng.nextInt ((int) grooves().size()); while (loops && (grooves()[(size_t) pick].rate == 6 || grooves()[(size_t) pick].steps != 16)) pick = rng.nextInt ((int) grooves().size());
    const auto& g = grooves()[(size_t) pick]; std::vector<std::pair<float, int>> order; bool loop = false;
    for (int i = 0; i < (int) v.layers.size(); ++i) if (auto* l = v.layers[(size_t) i].source)
    {
        float h = l->getBase (L::pTune) + 7.0f * std::log2 (juce::jmax (60.0f, l->getBase (L::pLow)) / 60.0f) - 7.0f * std::log2 (20000.0f / juce::jmax (100.0f, juce::jmin (l->getBase (L::pHigh), l->getBase (L::pFType) < 1.5f ? l->getBase (L::pFCut) : 20000.0f)));
        if (l->isSample()) if (auto* r = l->recording()) h += 8.0f * std::log2 (juce::jmax (80.0f, r->facts.bright) / 900.0f);
        order.push_back ({ h, i });
    }
    std::sort (order.begin(), order.end()); int part = 0;
    for (auto& [h, i] : order)
    {
        const juce::String at (":" + juce::String (i)); auto& l = *v.layers[(size_t) i].source; const bool held = p.locks.contains ("layer" + at) || p.locks.contains ("rhythm" + at);
        const auto* r = l.isSample() ? l.recording() : nullptr; const bool timed = r != nullptr && r->facts.bpm > 0;
        if (held) { ++part; continue; }
        if (timed && ! loop) { loop = true; l.set (L::pSMode, (float) L::Stretched); l.set (L::pRhythm, 0.0f); l.set (L::pASus, juce::jmax (80.0f, l.getBase (L::pASus))); l.set (L::pAAtk, juce::jmin (5.0f, l.getBase (L::pAAtk)));
            // in time with the song: as it is, or half or twice as fast
            const float sp = l.getBase (L::pSSpeed); l.set (L::pSSpeed, sp < 60.0f ? 50.0f : sp > 170.0f ? 200.0f : 100.0f); l.set (L::pSScatter, 0.0f); l.touched(); continue; }
        if (l.isSample()) { l.set (L::pSMode, timed || (r != nullptr && r->facts.kind == rig::RecordingFacts::Hit) ? (float) L::Whole : (float) L::Looped); l.set (L::pSScatter, 0.0f); }
        const int b = L::pRhythm; const juce::String steps (g.part[juce::jmin (3, part++)]); const bool rings = l.isModel() && l.getChoice (L::pExciter) != rig::ModelVoice::Hammer && l.getChoice (L::pExciter) != rig::ModelVoice::Pick, strike = ! rings && ! (r != nullptr && ! timed && r->facts.kind != rig::RecordingFacts::Hit);
        l.set (b + R::On, 1); l.set (b + R::From, 0); l.set (b + R::Rate, (float) g.rate); l.set (b + R::Steps, (float) g.steps); l.set (b + R::Swing, g.swing); l.set (b + R::Chance, 100); l.set (b + R::Depth, 100); l.set (b + R::Start, 0); l.set (b + R::Mode, strike ? 1.0f : 0.0f);
        for (int k = 0; k < g.steps; ++k) { const auto c = steps[k]; l.set (b + R::L1 + k, c == 'X' ? 1.0f : c == 'x' ? 0.72f + 0.1f * rng.nextFloat() : c == 'o' ? 0.36f + 0.14f * rng.nextFloat() : 0.0f); }
        l.set (b + R::Length, juce::jlimit (30.0f, 80.0f, l.getBase (b + R::Length)));
        // (short enough to leave room for the next one)
        l.set (L::pAAtk, juce::jmin (6.0f, l.getBase (L::pAAtk))); if (strike) { l.set (L::pADec, juce::jlimit (60.0f, part == 1 ? 600.0f : 380.0f, l.getBase (L::pADec))); l.set (L::pASus, 0.0f); }
        l.touched();
    }
    // echoes that fall on the beat
    auto straight = [&rng] (rig::Block* f) { if (f->getType() != rig::NodeType::Delay) return; const int n = f->indexOf ("note"); if (n < 0) return; const auto now = f->formatValue (n, f->getBase (n)); if (now.containsIgnoreCase ("T")) { const float was = f->getBase (n); f->set (n, was + 1); if (f->formatValue (n, f->getBase (n)).containsIgnoreCase ("T")) f->set (n, was - 1); f->touched(); } juce::ignoreUnused (rng); };
    if (g.rate == 8) { for (int i = 0; i < (int) v.layers.size(); ++i) if (! p.locks.contains ("layer:" + juce::String (i)) && ! p.locks.contains ("fxchain:" + juce::String (i))) for (auto* f : v.layers[(size_t) i].fx) if (! p.locks.contains ("fx:" + juce::String (f->id))) straight (f); if (! p.locks.contains ("fxchain")) for (auto* f : v.master) if (! p.locks.contains ("fx:" + juce::String (f->id))) straight (f); }
}
}

float roughness (SynsmithProcessor& p)
{
    float crowd = 0;
    if (jobOf (p) == rig::judge::Job::Beat)
    {
        // what the ratings of the beats had in common: four recordings at once, and drums in long rooms, were never liked
        const auto v = layers::read (p.engine); int tapes = 0; for (auto& l : v.layers) { if (l.source != nullptr && l.source->isSample()) ++tapes; for (auto* f : l.fx) if (f->getType() == rig::NodeType::Reverb) crowd += 4.0f; }
        crowd += 7.0f * (float) juce::jmax (0, tapes - 2);
    }
    return juce::jmin (18.0f, crowd) + juce::jmin (30.0f, 22.0f * juce::jmax (0.0f, grit (p) - gritFor (p))) + (asked (p, { "glitching" }) ? 0.0f : juce::jmin (30.0f, 14.0f * juce::jmax (0.0f, shards (p) - 1.0f)));
}

std::unique_ptr<rig::judge::Contest> contest (SynsmithProcessor& p, float amount, int howMany, double seconds)
{
    // each thread has a Synsmith of its own, which starts every time from what is here
    struct Here { juce::ValueTree state; juce::StringArray locks; SynsmithProcessor::Filter filter; bool follows; };
    auto here = std::make_shared<Here>(); here->state = p.engine.getState (false); here->locks = p.locks; here->filter = p.filter; here->follows = p.diceFollowsFilter;
    SynsmithProcessor::favourites();       // (read before the threads want it)
    const auto seed = juce::Random::getSystemRandom().nextInt64();
    return std::make_unique<rig::judge::Contest> ([here, amount, seed]
    {
        auto q = std::make_shared<SynsmithProcessor>(); q->locks = here->locks; q->filter = here->filter; q->diceFollowsFilter = here->follows; q->engine.prepare (48000.0, 512);
        return [q, here, amount, seed] (int index, rig::judge::Entry& e)
        {
            juce::Random rng (seed + index * 7919); juce::ValueTree mine; { mine = here->state.createCopy(); }
            q->engine.setState (mine, false); rollAll (*q, rng, amount, &e.traits); e.against = roughness (*q); e.state = q->engine.getState (false); e.name = q->engine.presetName; return true;
        };
    }, jobOf (p), howMany, seconds);
}
void put (SynsmithProcessor& p, const rig::judge::Entry& e) { rig::Engine::UndoGroup group (p.engine); p.engine.setState (e.state.createCopy(), false); p.engine.markDirty(); }

namespace
{
bool following (const SynsmithProcessor& p) { return p.diceFollowsFilter && ! p.filter.isEmpty() && pool (p).size() < library::patches().size(); }

/** How unlike two layers' jobs are: where they sit, how they start, whether they beat. */
float unlike (const L& a, const L& b)
{
    auto lg = [] (float x) { return std::log2 (juce::jmax (0.1f, x)); };
    float d = std::abs (a.getBase (L::pTune) - b.getBase (L::pTune)) / 9.0f + std::abs (lg (a.getBase (L::pAAtk)) - lg (b.getBase (L::pAAtk))) / 4.0f + std::abs (lg (a.getBase (L::pHigh)) - lg (b.getBase (L::pHigh))) / 3.0f;
    d += std::abs (a.getBase (L::pASus) - b.getBase (L::pASus)) / 80.0f + std::abs (lg (a.getBase (L::pADec)) - lg (b.getBase (L::pADec))) / 6.0f;
    auto top = [&] (const L& x) { return x.getChoice (L::pFType) <= 1 || x.getChoice (L::pFType) == 10 ? juce::jmin (x.getBase (L::pFCut), 8000.0f) : 8000.0f; };
    d += std::abs (lg (top (a)) - lg (top (b))) / 4.0f;
    if ((a.getBase (L::pRhythm) > 0.5f) != (b.getBase (L::pRhythm) > 0.5f)) d += 0.7f;
    return d;
}

/** A layer from another sound in the pool (built off to one side). When the dice follow a filter it is one that does
    much the same job there as this one does here. */
struct Donor
{
    std::unique_ptr<rig::Chain> chain;
    rig::LayerBlock* layer = nullptr;
    Donor (SynsmithProcessor& p, juce::Random& rng, const rig::LayerBlock& like)
    {
        const auto from = pool (p);
        if (from.empty()) return;
        chain = library::build (p.engine, from[(size_t) rng.nextInt ((int) from.size())]);
        std::vector<rig::LayerBlock*> all;
        for (auto& n : chain->nodes) if (auto* sp = dynamic_cast<rig::Split*> (n.get())) for (auto& b : sp->branches) if (auto* l = dynamic_cast<rig::LayerBlock*> (b->chain->nodes.front().get())) all.push_back (l);
        if (all.empty()) return;
        layer = all[(size_t) rng.nextInt ((int) all.size())];
        if (following (p)) for (auto* l : all) if (unlike (*l, like) < unlike (*layer, like)) layer = l;
    }
};

void take (rig::LayerBlock& to, const rig::LayerBlock& from, const std::vector<int>& knobs, juce::Random& rng, float by)
{
    for (int i : knobs) { to.set (i, from.getBase (i)); nudge (to, i, rng, by); }
}

/** How likely a part is to be made up on the spot, and not taken from a sound on the shelf. */
float fresh (const SynsmithProcessor& p, float amount) { return following (p) ? 0.3f * juce::jlimit (0.0f, 1.0f, (amount - 0.75f) / 0.25f) : 0.5f * juce::jlimit (0.0f, 1.0f, (amount - 0.3f) / 0.4f); }

void pushAll (rig::Block& b, const std::vector<int>& knobs, juce::Random& rng, float amount) { for (int i : knobs) nudge (b, i, rng, push (amount)); }

bool deep (const L&);
/** One of the user's own sounds, suited to the job this layer does, played in one of the ways that suits it. False: there are none. */
bool rollTape (SynsmithProcessor& p, L& b, juce::Random& rng)
{
    using F = rig::RecordingFacts;
    const auto all = rig::SoundFolder::get().all(); if (all.empty()) return false;
    const juce::String kind (p.diceFollowsFilter ? p.filter.category : juce::String()); auto starts = [&kind] (std::initializer_list<const char*> any) { for (auto* k : any) if (kind.startsWith (k)) return true; return false; };
    const bool low = deep (b) || b.getBase (L::pTune) <= -11.0f || starts ({ "Bass" }), held = b.getBase (L::pASus) > 40.0f, slow = b.getBase (L::pAAtk) > 150.0f;
    const bool beats = jobOf (p) == rig::judge::Job::Beat, hit = starts ({ "Impacts" }), air = starts ({ "Dark", "Drones", "Evolving", "Strings" });
    // a few at random, and the one that suits best
    const rig::SoundFolder::Entry* best = nullptr; float most = -100;
    for (int k = 0; k < juce::jmin (12, 3 + (int) all.size() / 4); ++k)
    {
        const auto& e = all[(size_t) rng.nextInt ((int) all.size())]; const auto& f = e.facts; float v = 1.2f * rng.nextFloat();
        const bool timed = f.kind == F::Loop || f.kind == F::Pulse;
        if (beats && timed) v += f.kind == F::Loop ? 1.6f : 1.4f; if (hit && (f.kind == F::Hit || timed)) v += f.kind == F::Hit ? 1.6f : 0.4f; if (! held && f.kind == F::Hit) v += 0.6f;
        // a held sound is made of things that hold: a drum loop only now and then, a pulse a little oftener
        if (! beats && ! hit) v += f.kind == F::Tone ? (air || slow ? 1.6f : 1.0f) : f.kind == F::Noise ? (air ? 1.0f : 0.3f) : f.kind == F::Pulse ? (air ? -0.5f : 0.1f) : f.kind == F::Loop ? (air || low ? -1.3f : -0.7f) : 0.0f;
        if (low && f.root >= 0) v += 0.5f;
        if (low) v += f.bright < 260 ? 0.8f : f.bright > 1200 ? -0.8f : 0.0f;
        if (e.path == b.samplePath() && all.size() > 1) v -= 3;
        // two layers don't play the same recording
        for (auto& l : layers::read (p.engine).layers) if (l.source != &b && l.source->isSample() && l.source->samplePath() == e.path) v -= 2;
        if (v > most) { most = v; best = &e; }
    }
    juce::String err; if (best == nullptr || ! b.useSample (best->path, err)) return false;
    const auto& f = b.recording()->facts; const bool timed = f.bpm > 0; const float r = rng.nextFloat(); int mode = b.getChoice (L::pSMode);
    if (timed) mode = air || slow ? (r < 0.6f ? L::Grains : L::Stretched) : hit ? (r < 0.6f ? L::Whole : L::Stretched) : r < 0.7f ? L::Stretched : r < 0.85f ? L::Slices : L::Grains;
    else if (f.kind == F::Hit) mode = held && slow ? L::Grains : r < 0.75f ? L::Whole : L::Grains; else mode = r < 0.4f ? L::Looped : r < 0.75f ? L::Grains : L::Stretched;
    b.set (L::pSMode, (float) mode);
    auto now = [&rng] (float often) { return rng.nextFloat() < often; };
    if (mode == L::Grains) { b.set (L::pSPos, somewhere (rng, 0, 85)); b.set (L::pSGrain, std::exp (somewhere (rng, std::log (40.0f), std::log (420.0f)))); b.set (L::pSScatter, somewhere (rng, 4, 45)); b.set (L::pSDensity, somewhere (rng, 5, 14)); b.set (L::pSSpeed, now (0.4f) ? 0.0f : somewhere (rng, 3, 45)); b.set (L::pSpread, somewhere (rng, 40, 100)); if (now (0.35f)) b.set (L::pSRev, somewhere (rng, 15, 70)); }
    if (mode == L::Stretched) { b.set (L::pSGrain, somewhere (rng, 60, 130)); if (! timed) b.set (L::pSSpeed, somewhere (rng, 15, 90)); else if (now (0.18f)) b.set (L::pSSpeed, 50); if (now (0.12f)) b.set (L::pSRev, somewhere (rng, 10, 40)); }
    if (mode == L::Slices) { b.set (L::pSPos, somewhere (rng, 0, 90)); b.set (L::pSScatter, somewhere (rng, 0, 35)); if (now (0.2f)) b.set (L::pSRev, somewhere (rng, 10, 45)); }
    if (mode == L::Whole && now (0.15f)) b.set (L::pSRev, 100);
    if (f.root >= 0 && now (air ? 0.4f : 0.18f)) b.set (L::pSWave, somewhere (rng, 15, 55));
    b.set (L::pNoise, 0.0f);
    // its own attack should be heard, unless this layer is one that swells
    if (! air && ! slow) b.set (L::pAAtk, juce::jmin (8.0f, b.getBase (L::pAAtk)));
    if (timed && (mode == L::Stretched)) { b.set (L::pASus, juce::jmax (75.0f, b.getBase (L::pASus))); if (b.getBase (L::pRhythm) > 0.5f && now (0.7f)) b.set (L::pRhythm, 0.0f); }      // (it has a rhythm of its own)
    if (b.getChoice (L::pFType) <= 1 || b.getChoice (L::pFType) == 10) b.set (L::pFCut, juce::jmax (low ? 350.0f : 1200.0f, b.getBase (L::pFCut)));
    b.touched();
    return true;
}
/** Whether a layer that is being made again should be one of those. */
bool wantsTape (const SynsmithProcessor& p, const L& b, juce::Random& rng)
{
    if (rig::SoundFolder::get().count() == 0) return false;
    if (p.diceFollowsFilter) { if (p.filter.tags.contains ("samples")) return rng.nextFloat() < 0.6f; if (p.filter.tags.contains ("models") || p.filter.tags.contains ("waves")) return false; }
    return rng.nextFloat() < (b.isSample() ? 0.8f : 0.2f);
}
/** Samples were asked for: there is at least one. */
void needTape (SynsmithProcessor& p, juce::Random& rng)
{
    if (! p.diceFollowsFilter || ! p.filter.tags.contains ("samples") || rig::SoundFolder::get().count() == 0) return;
    const auto v = layers::read (p.engine); std::vector<int> can;
    for (int i = 0; i < (int) v.layers.size(); ++i) { if (v.layers[(size_t) i].source->isSample()) return; if (! p.locks.contains ("layer:" + juce::String (i)) && ! p.locks.contains ("timbre:" + juce::String (i))) can.push_back (i); }
    if (can.empty()) return; auto* b = v.layers[(size_t) can[(size_t) rng.nextInt ((int) can.size())]].source;
    const float was = loudnessOf (*b); if (rollTape (p, *b, rng)) settle (*b, was);
}

void rollTimbre (SynsmithProcessor& p, rig::LayerBlock& b, juce::Random& rng, float amount)
{
    juce::String err;
    if (rng.nextFloat() >= swap (amount)) { pushAll (b, timbreKnobs, rng, amount); return; }
    if (wantsTape (p, b, rng) && rollTape (p, b, rng)) return;
    if (rng.nextFloat() >= fresh (p, amount))
    {
        Donor d (p, rng, b);
        if (d.layer != nullptr)
        {
            take (b, *d.layer, timbreKnobs, rng, 0.16f);
            b.loadOwn (d.layer->ownRef());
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
    b.set (L::pOctDown, rng.nextFloat() < 0.18f ? somewhere (rng, 12, 50) : 0.0f); b.set (L::pOctUp, rng.nextFloat() < 0.1f ? somewhere (rng, 8, 35) : 0.0f);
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

/** The same rhythm, played a little differently. */
void varyRhythm (rig::Block& b, int base, juce::Random& rng, float amount)
{
    const int steps = juce::jmax (1, juce::roundToInt (b.getBase (base + R::Steps)));
    for (int i = 0; i < steps; ++i)
    {
        const float l = b.getBase (base + R::L1 + i);
        if (l > 0.05f) b.set (base + R::L1 + i, juce::jlimit (0.1f, 1.0f, l + push (amount) * (rng.nextFloat() * 2.0f - 1.0f)));
        // (a step more or less, but never the first)
        if (i > 0 && rng.nextFloat() < 0.22f * amount) b.set (base + R::L1 + i, l > 0.05f ? 0.0f : somewhere (rng, 0.25f, 0.8f));
    }
    for (int i : { (int) R::Swing, (int) R::Length, (int) R::Shape, (int) R::Chance }) nudge (b, base + i, rng, push (amount));
}

/** The knobs of each part of the master section, and its switch. */
struct Part { const char* key; std::vector<int> knobs; int on; };
const std::vector<Part> parts = []
{
    auto run = [] (int from, int to) { std::vector<int> v; for (int i = from; i <= to; ++i) v.push_back (i); return v; };
    return std::vector<Part> { { "mdirt", run (M::pDirtOn, M::pDirtOut), M::pDirtOn }, { "mfilter", run (M::pFilterOn, M::pERel), M::pFilterOn }, { "mtape", run (M::pTapeOn, M::pDrops), M::pTapeOn }, { "mglue", { M::pGlueOn, M::pSqueeze, M::pWeight, M::pOut }, M::pGlueOn },
                               { "mplay", run (M::pPlayOn, M::pAnalog), M::pPlayOn }, { "mthick", run (M::pThickOn, M::pOctUp), M::pThickOn }, { "mwide", { M::pWideOn, M::pWidth, M::pMono, M::pDim, M::pDimSize }, M::pWideOn }, { "mrhythm", run (M::pRhythm, M::pRhythm + R::count - 1), M::pRhythm } };
}();
const Part* partFor (const juce::String& key) { for (auto& p : parts) if (key == p.key) return &p; return nullptr; }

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
    if (part == "mglue") { roll ({ M::pSqueeze, M::pWeight }); m.set (M::pGlueOn, 1); }
    if (part == "mthick") { roll ({ M::pUnison, M::pDetune }); m.set (M::pOctDown, rng.nextFloat() < 0.5f ? somewhere (rng, 10, 45) : 0.0f); m.set (M::pOctUp, rng.nextFloat() < 0.3f ? somewhere (rng, 8, 30) : 0.0f); m.set (M::pThickOn, 1); }
    if (part == "mwide") { roll ({ M::pMono, M::pWidth, M::pDim, M::pDimSize }); m.set (M::pWideOn, 1); }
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

/** The same effect, set a little differently. */
void varyEffect (rig::Engine& e, rig::Block& b, juce::Random& rng, float amount)
{
    const auto was = b.toState().createCopy(); const double before = lets (e, b);
    for (int tries = 0; tries < 4; ++tries)
    {
        for (int i = 0; i < b.numParams(); ++i) nudge (b, i, rng, push (amount) * 0.8f);
        if (const double g = lets (e, b); g > juce::jmin (0.12, before * 0.7) && g < juce::jmax (1.8, before * 1.3)) { b.touched(); return; }
        b.fromState (was);
    }
    b.touched();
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
        // (steps short enough to be a rhythm: 1/16 and 1/8, straight or in threes)
        if (b.getType() == rig::NodeType::Motion) { static const int steps[] { 2, 2, 2, 1, 3, 4, 4, 5 }; b.set (b.indexOf ("rate"), (float) steps[rng.nextInt ((int) std::size (steps))]); if (const int d = b.indexOf ("depth"); d >= 0) b.set (d, juce::jmax (60.0f, b.getBase (d))); }
        // (a flanger or phaser near runaway rings like a siren on whichever note it finds)
        if (const int fb = b.indexOf ("feedback"); fb >= 0 && c == rig::Category::Modulation) b.set (fb, juce::jlimit (-65.0f, 65.0f, b.getBase (fb)));
        if (const double g = lets (e, b); g > 0.12 && g < 1.8) break;
    }
    b.touched();
}

//------------------------------------------------------------------------------
// Which effects belong to what was asked for. The browser's words each ask for something of their own; a kind (bass, pads,
// beats) for what suits it; nothing chosen, a little of anything.
using T = rig::NodeType;
bool isDrive (T t) { return rig::categoryForBuiltIn (t) == rig::Category::Drive; }
struct Wish
{
    const char* word; std::vector<T> from;
    int layers;             // on at least this many layers (never more than there are)
    const char* says;
};
const std::vector<Wish>& wishes()
{
    static const std::vector<Wish> w {
        { "distorted", { T::Fuzz, T::Punish, T::Distortion, T::Crusher, T::Overdrive }, 2, "Fuzz, Punish, distortion or crusher on two layers, a different one on each." },
        { "rhythmic", { T::Motion, T::Delay }, 2, "Motion on one layer, and a delay or more Motion on another, in time with the song." },
        { "aggressive", { T::Punish, T::Distortion, T::Fuzz }, 1, "Punish, distortion or fuzz on at least one layer." },
        { "industrial", { T::Punish, T::Object, T::Crusher, T::Motion }, 1, "Punish, a crusher, Motion or a ringing metal body." },
        { "glitching", { T::Crusher, T::Motion, T::Cloud }, 1, "A crusher, chopped Motion or scattered grains." },
        { "lo-fi", { T::Crusher, T::Vibe }, 1, "A crusher or an old, wavering Vibe." },
        { "metallic", { T::Object, T::Flanger }, 1, "A layer rung through metal, or flanged." },
        { "glassy", { T::Object, T::Chorus, T::Dimension, T::Delay }, 1, "Chorus, echoes or a ringing body." },
        { "evolving", { T::Cloud, T::Phaser, T::Chorus, T::Flanger }, 1, "Something that drifts: a grain cloud, phaser or chorus." },
        { "ambient", { T::Reverb, T::Cloud, T::Delay }, 2, "Reverb, grain clouds and echoes on two layers." },
        { "cinematic", { T::Reverb, T::Delay, T::Cloud, T::Dimension }, 1, "Its own room, echo or cloud on a layer." },
        { "trailer", { T::Punish, T::Reverb }, 1, "Punish or a big room on a layer." },
        { "doom", { T::Fuzz, T::Distortion, T::Reverb }, 1, "Fuzz, distortion or a dark room." },
        { "horror", { T::Cloud, T::Flanger, T::Object, T::Reverb }, 1, "Clouds, a flanger or a strange body to ring through." },
        { "sacred", { T::Reverb, T::Chorus }, 1, "A large room or chorus." },
        { "electronic", { T::Delay, T::Chorus, T::Crusher, T::Motion }, 1, "Delay, chorus, a crusher or Motion." },
        { "tribal", { T::Reverb, T::Delay, T::Overdrive }, 1, "A room, an echo or a little overdrive." },
        { "tense", { T::Tremolo, T::Phaser, T::Motion }, 1, "A tremble: tremolo, phaser or Motion." },
        { "eerie", { T::Cloud, T::Vibe, T::Reverb }, 1, "Clouds, a Vibe or a room." },
        { "huge", { T::Dimension, T::Reverb, T::Punish }, 1, "Wider and bigger: Dimension, a room or Punish." },
        { "cold", { T::Chorus, T::Delay, T::Reverb }, 1, "Chorus, echo or a room." },
        { "lonely", { T::Delay, T::Reverb }, 1, "A long echo or a room." },
        { "melancholy", { T::Reverb, T::Chorus, T::Delay }, 1, "A room, chorus or echo." },
        { "warm", { T::Overdrive, T::Vibe, T::Chorus }, 1, "Light overdrive, Vibe or chorus." },
        { "underwater", { T::Chorus, T::Vibe, T::Phaser }, 1, "Slow chorus, Vibe or phaser." },
        { "breathy", { T::Reverb, T::Cloud }, 1, "A room or a cloud." },
        { "noisy", { T::Crusher, T::Distortion }, 1, "A crusher or distortion." },
        { "organic", { T::Object, T::Overdrive, T::Reverb }, 1, "A body to ring through, or a room." } };
    return w;
}
const std::vector<T>& suits (const juce::String& kind)
{
    static const std::vector<T> low { T::Overdrive, T::Punish, T::Distortion, T::Fuzz, T::Crusher }, beat { T::Motion, T::Delay, T::Punish, T::Crusher, T::Object, T::Distortion }, hit { T::Punish, T::Reverb, T::Distortion, T::Object, T::Delay },
        air { T::Chorus, T::Dimension, T::Phaser, T::Reverb, T::Cloud, T::Delay, T::Vibe, T::Flanger }, any { T::Chorus, T::Dimension, T::Phaser, T::Flanger, T::Tremolo, T::Delay, T::Reverb, T::Cloud, T::Overdrive, T::Crusher, T::Vibe, T::Punish, T::Motion, T::Distortion, T::Fuzz, T::Object };
    if (kind.startsWith ("Bass")) return low;
    if (kind.startsWith ("Loops") || kind.startsWith ("Rhythmic")) return beat;
    if (kind.startsWith ("Impacts")) return hit;
    for (auto* k : { "Dark", "Drones", "Evolving", "Strings", "Keys" }) if (kind.startsWith (k)) return air;
    return any;
}
/** The lowest layers keep their weight: dirt only, no rooms or echoes. */
bool deep (const L& b) { return b.getBase (L::pHigh) < 400.0f || (b.getBase (L::pTune) <= -20.0f && b.getBase (L::pFCut) < 700.0f); }

void putEffect (rig::Engine& e, rig::Chain& chain, T type, juce::Random& rng)
{
    auto node = e.createNode (type); auto* b = dynamic_cast<rig::Block*> (node.get()); if (b == nullptr) return;
    rollEffect (e, *b, rng);
    // in the order these go: dirt, what rings, what moves, echoes, rooms
    auto rank = [] (T t) { return isDrive (t) ? 1 : t == T::Object ? 2 : t == T::Delay ? 4 : t == T::Cloud ? 5 : t == T::Reverb ? 6 : 3; };
    int at = 1; for (int i = 0; i < (int) chain.nodes.size(); ++i) if (auto* x = dynamic_cast<rig::Block*> (chain.nodes[(size_t) i].get()); x != nullptr && (dynamic_cast<L*> (x) != nullptr || rank (x->getType()) <= rank (type))) at = i + 1;
    e.insert (std::move (node), chain, at);
}
bool has (const layers::Layer& l, const std::vector<T>& any) { for (auto* f : l.fx) if (std::find (any.begin(), any.end(), f->getType()) != any.end()) return true; return false; }

/** Each layer's own effects, from what was asked for. only: one layer, whose dice was clicked (it always gets something). */
void dress (SynsmithProcessor& p, juce::Random& rng, int only = -1)
{
    auto& e = p.engine;
    auto free = [&] (int i) { const juce::String at (":" + juce::String (i)); return (only < 0 || only == i) && ! p.locks.contains ("layer" + at) && ! p.locks.contains ("fxchain" + at); };
    auto read = [&] { return layers::read (e).layers; };
    const int n = (int) read().size(); std::vector<int> open; for (int i = 0; i < n; ++i) if (free (i)) open.push_back (i);
    if (open.empty()) return;
    std::vector<T> used;
    auto pick = [&] (const std::vector<T>& from, int layer) -> std::optional<T>
    {
        const auto ly = read()[(size_t) layer]; std::vector<T> can, fresher;
        for (auto t : from) if (! has (ly, { t }) && (! deep (*ly.source) || isDrive (t))) { can.push_back (t); if (std::find (used.begin(), used.end(), t) == used.end()) fresher.push_back (t); }
        const auto& c = fresher.empty() ? can : fresher; if (c.empty()) return {};
        return c[(size_t) rng.nextInt ((int) c.size())];
    };
    const bool goesBy = p.diceFollowsFilter;
    if (goesBy) for (auto& w : wishes())
    {
        if (! p.filter.tags.contains (w.word)) continue;
        const juce::String word (w.word); if (word == "rhythmic" && jobOf (p) == rig::judge::Job::Held) continue;      // (onePulse does it)
        int left = only >= 0 ? 1 : w.layers; for (int i : open) if (has (read()[(size_t) i], w.from)) --left;
        auto order = open; for (int i = (int) order.size(); --i > 0;) std::swap (order[(size_t) i], order[(size_t) rng.nextInt (i + 1)]);
        // (the least dressed first)
        std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return read()[(size_t) a].fx.size() < read()[(size_t) b].fx.size(); });
        bool moves = false; for (int i : open) moves = moves || has (read()[(size_t) i], { T::Motion });
        for (int i : order)
        {
            if (left <= 0) break;
            const auto ly = read()[(size_t) i]; if (ly.fx.size() >= 3 || has (ly, w.from)) continue;
            auto t = pick (word == "rhythmic" && ! moves ? std::vector<T> { T::Motion } : w.from, i); if (! t) continue;
            if (*t == T::Motion) moves = true;
            putEffect (e, *ly.chain, *t, rng); used.push_back (*t); --left;
        }
    }
    // and now and then one more that suits the kind
    const auto& some = suits (goesBy ? p.filter.category : juce::String());
    for (int i : open)
    {
        const auto ly = read()[(size_t) i]; const float often = only >= 0 && ly.fx.empty() ? 1.0f : ly.fx.empty() ? 0.45f : ly.fx.size() == 1 ? 0.15f : 0.0f;
        if (rng.nextFloat() < often) if (auto t = pick (some, i)) { putEffect (e, *ly.chain, *t, rng); used.push_back (*t); }
    }
}

/** Where a movement may go in a layer, and how far it is sensible to push it. */
struct Spot { int param; float most; };
const Spot spots[] { { L::pFCut, 0.35f }, { L::pPos, 0.5f }, { L::pFold, 0.4f }, { L::pBendW, 0.2f }, { L::pHarm, 0.3f }, { L::pFRes, 0.25f }, { L::pPan, 0.35f }, { L::pRhythm + R::Length, 0.35f }, { L::pRhythm + R::Depth, -0.5f } };
const Spot tapeSpots[] { { L::pFCut, 0.35f }, { L::pSPos, 0.35f }, { L::pSScatter, 0.3f }, { L::pSGrain, 0.25f }, { L::pSWave, 0.35f }, { L::pFRes, 0.25f }, { L::pPan, 0.35f }, { L::pFDrive, 0.3f } };
const Spot modelSpots[] { { L::pFCut, 0.3f }, { L::pMorph, 0.5f }, { L::pForce, 0.3f }, { L::pPlace, 0.35f }, { L::pStiff, 0.3f }, { L::pRough, 0.35f }, { L::pChaos, 0.4f }, { L::pMat, 0.25f }, { L::pSize, 0.07f }, { L::pEarL, 0.3f }, { L::pPan, 0.35f } };

void rollMoves (SynsmithProcessor& p, rig::LayerBlock& b, juce::Random& rng, float amount)
{
    auto& e = p.engine;
    if (rng.nextFloat() >= swap (amount))
    {
        // what moves it goes on moving it, a little more or less
        bool any = false;
        for (int i = 0; i < (int) e.mods.routes.size(); ++i)
            if (auto& r = e.mods.routes[(size_t) i]; r.target == b.id) { any = true; if (! p.locks.contains ("route:" + r.target + ":" + juce::String (r.param))) e.mods.setAmount (i, juce::jlimit (-1.0f, 1.0f, r.amount * (1.0f + 2.0f * push (amount) * (rng.nextFloat() * 2.0f - 1.0f)))); }
        if (any) return;
    }
    for (int i = (int) e.mods.routes.size(); --i >= 0;) if (auto& r = e.mods.routes[(size_t) i]; r.target == b.id && ! p.locks.contains ("route:" + r.target + ":" + juce::String (r.param))) e.removeModRoute (i);
    // slow things mostly
    static const int from[] { 9, 9, 10, 10, 11, 12, 12, 0, 1, 2, 6, 13, 17 };
    const int n = 2 + rng.nextInt (3);
    juce::StringArray used;
    for (int k = 0; k < n; ++k)
    {
        const auto s = b.isModel() ? modelSpots[rng.nextInt ((int) std::size (modelSpots))] : b.isSample() ? tapeSpots[rng.nextInt ((int) std::size (tapeSpots))] : spots[rng.nextInt ((int) std::size (spots))];
        const auto key = juce::String (s.param);
        if (s.param >= L::pRhythm && b.getBase (L::pRhythm) < 0.5f) continue;   // nothing there to move
        if (used.contains (key)) continue;
        used.add (key);
        e.addModRoute (from[rng.nextInt ((int) std::size (from))], b.id, s.param, s.most * somewhere (rng, 0.3f, 1.0f) * (rng.nextFloat() < 0.35f ? -1.0f : 1.0f));
    }
}

void rollSource (SynsmithProcessor& p, int index, juce::Random& rng, float amount)
{
    auto& m = p.engine.mods.source (index);
    if (rng.nextFloat() >= swap (amount))
    {
        for (int i = 0; i < m.numParams(); ++i) if (const auto& s = m.getSpecs()[(size_t) i]; s.id != "depth" && s.id != "polarity" && s.id != "retrig") nudge (m, i, rng, push (amount) * 0.7f);
        return;
    }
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

std::vector<std::pair<juce::String, juce::String>> plan (const SynsmithProcessor& p)
{
    std::vector<std::pair<juce::String, juce::String>> out;
    if (! p.diceFollowsFilter) return out;
    for (auto& t : p.filter.tags) for (auto& w : wishes()) if (t == w.word) out.push_back ({ t, w.says });
    return out;
}

std::vector<int> pool (const SynsmithProcessor& p)
{
    if (p.diceFollowsFilter && ! p.filter.isEmpty())
    {
        if (auto f = p.filtered(); ! f.empty()) return f;
        // nothing has all of it: the ones with the most of it, the kind before the words
        std::vector<int> best; int most = 1;
        for (int i = 0; i < (int) library::patches().size(); ++i)
        {
            int n = p.filter.category.isNotEmpty() && p.filter.category == library::patches()[(size_t) i].category ? 100 : 0;
            const auto t = library::tagsOf (i); for (auto& x : p.filter.tags) if (t.contains (x)) ++n;
            if (n > most) { most = n; best.clear(); }
            if (n == most) best.push_back (i);
        }
        if (! best.empty()) return best;
    }
    std::vector<int> all ((size_t) library::patches().size());
    std::iota (all.begin(), all.end(), 0);
    return all;
}

void roll (SynsmithProcessor& p, const juce::String& key, juce::Random& rng, float amount)
{
    amount = juce::jlimit (0.0f, 1.0f, amount);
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
            for (int i = 0; i < 3; ++i) if (! locked ("mod:" + juce::String (rig::ModMatrix::firstPath + i))) rollSource (p, rig::ModMatrix::firstPath + i, rng, amount);
            for (int i : { 0, 1, 2, 6, 12 }) if (! locked ("mod:" + juce::String (i))) rollSource (p, i, rng, amount);
            for (int i = 0; i < (int) v.layers.size(); ++i) if (! locked ("moves:" + juce::String (i)) && ! locked ("layer:" + juce::String (i))) rollMoves (p, *v.layers[(size_t) i].source, rng, amount);
            e.markDirty();
            return;
        }
        auto* b = source (e, n);
        if (b == nullptr || locked ("layer" + tail)) return;
        const bool all = part == "layer";
        auto go = [&] (const char* what) { return (all || part == what) && ! locked (what + tail); };
        const bool sounds = part != "moves";
        const float was = sounds ? loudnessOf (*b) : 0.0f;
        const bool follows = following (p);
        if (go ("timbre")) rollTimbre (p, *b, rng, amount);
        if (go ("amp"))
        {
            Donor d (p, rng, *b);
            if (rng.nextFloat() >= swap (amount)) pushAll (*b, ampKnobs, rng, amount);
            else if (d.layer != nullptr && (follows || rng.nextFloat() >= fresh (p, amount))) take (*b, *d.layer, ampKnobs, rng, 0.12f);
            else { rollEnvelope (*b, false, rng); b->set (L::pPan, rng.nextFloat() < 0.4f ? somewhere (rng, -40, 40) : 0.0f); b->set (L::pWidth, somewhere (rng, 80, 160)); }
        }
        if (go ("freq"))
        {
            Donor d (p, rng, *b);
            if (rng.nextFloat() >= swap (amount)) pushAll (*b, freqKnobs, rng, amount);
            else if (d.layer != nullptr && rng.nextFloat() >= fresh (p, amount)) take (*b, *d.layer, freqKnobs, rng, 0.14f);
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
            const bool beats = b->getBase (L::pRhythm) > 0.5f;
            if (rng.nextFloat() >= swap (amount) && (beats || all)) { if (beats) varyRhythm (*b, L::pRhythm, rng, amount); }
            else
            {
                bool got = false;
                if (follows)
                {
                    // the rhythm of a sound of that kind: with the whole layer, or none if it has none
                    for (int tries = 0; tries < (all ? 1 : 6) && ! got; ++tries)
                    {
                        Donor d (p, rng, *b);
                        if (d.layer == nullptr || (! all && d.layer->getBase (L::pRhythm) < 0.5f)) continue;
                        for (int i : rhythmKnobs) b->set (i, d.layer->getBase (i));
                        if (juce::roundToInt (b->getBase (L::pRhythm + R::From)) != 0) library::apply (*b, L::pRhythm, library::rhythms()[(size_t) rng.nextInt ((int) library::rhythms().size())]);     // (it followed a layer that isn't here)
                        if (b->getBase (L::pRhythm) > 0.5f) varyRhythm (*b, L::pRhythm, rng, amount * 0.6f);
                        got = true;
                    }
                }
                if (! got)
                {
                    // on its own dice always something; with the whole layer, now and then
                    if (! all || rng.nextFloat() < 0.35f) rollRhythm (*b, L::pRhythm, rng);
                    else b->set (L::pRhythm, 0.0f);
                    if (all && n > 0 && rng.nextFloat() < 0.25f) { b->set (L::pRhythm, 1.0f); b->set (L::pRhythm + R::From, (float) (1 + rng.nextInt (n))); }
                }
                // something slow to start can't be struck again every step: chop it instead
                if (b->getBase (L::pAAtk) > 60.0f || (b->isModel() && b->getChoice (L::pExciter) != rig::ModelVoice::Hammer && b->getChoice (L::pExciter) != rig::ModelVoice::Pick)) b->set (L::pRhythm + R::Mode, 0.0f);
            }
        }
        if (all && b->isSample() && b->getChoice (L::pSMode) == L::Stretched && b->recording() != nullptr && b->recording()->facts.bpm > 0) b->set (L::pASus, juce::jmax (70.0f, b->getBase (L::pASus)));
        if (go ("moves")) rollMoves (p, *b, rng, amount);
        if (sounds) settle (*b, was);      // as loud as it was
        b->touched();
    }
    else if (auto* mp = partFor (part))
    {
        auto* m = layers::read (e).section; if (m == nullptr) return;
        bool done = false;
        if (rng.nextFloat() >= swap (amount))
        {
            if (part == "mrhythm") varyRhythm (*m, M::pRhythm, rng, amount); else for (int i : mp->knobs) if (i != M::pDirtOut && i != M::pOut) nudge (*m, i, rng, push (amount));
            m->set (mp->on, 1); done = true;
        }
        else if (following (p) && rng.nextFloat() >= fresh (p, amount))
        {
            // from a sound of that kind that uses it
            const auto from = pool (p);
            for (int tries = 0; tries < 8 && ! done; ++tries)
            {
                Parent d (e, from[(size_t) rng.nextInt ((int) from.size())]);
                if (d.section == nullptr || d.section->getBase (mp->on) < 0.5f) continue;
                for (int i : mp->knobs) { m->set (i, d.section->getBase (i)); if (part != "mrhythm" && i != M::pDirtOut && i != M::pOut) nudge (*m, i, rng, 0.12f); }
                done = true;
            }
        }
        if (! done) rollMaster (*m, part, rng);
        m->touched();
    }
    else if (part == "mod") rollSource (p, n, rng, amount);
    else if (part == "route")
    {
        // how far one movement pushes one thing
        for (int i = 0; i < (int) e.mods.routes.size(); ++i)
            if (auto& r = e.mods.routes[(size_t) i]; "route:" + r.target + ":" + juce::String (r.param) == key) e.mods.setAmount (i, amount < 0.5f ? juce::jlimit (-1.0f, 1.0f, r.amount + push (amount) * (rng.nextFloat() - 0.5f)) : somewhere (rng, 0.06f, 0.6f) * (rng.nextBool() ? 1.0f : -1.0f));
    }
    else if (part == "macros") for (int i = 0; i < rig::PlayBlock::numMacros; ++i) e.mods.play.set (rig::PlayBlock::pMacro1 + i, std::round (juce::jlimit (-100.0f, 100.0f, e.mods.play.getBase (rig::PlayBlock::pMacro1 + i) * (1.0f - amount) + somewhere (rng, -65, 65) * (0.12f + 0.88f * amount))));
    else if (part == "blend")
    {
        auto& pl = e.mods.play;
        if (const int have = juce::roundToInt (pl.getBase (rig::PlayBlock::pCount)); have > 2 && rng.nextFloat() >= swap (amount))
        {
            for (int i = 0; i < have; ++i) for (int q : { rig::PlayBlock::pPathX1 + i, rig::PlayBlock::pPathY1 + i }) pl.set (q, juce::jlimit (0.04f, 0.96f, pl.getBase (q) + 0.5f * push (amount) * (rng.nextFloat() * 2.0f - 1.0f)));
            nudge (pl, rig::PlayBlock::pTime, rng, push (amount) * 0.5f);
            e.markDirty(); return;
        }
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
    else if (part == "fx") { if (auto* b = dynamic_cast<rig::Block*> (e.findNode (key.fromFirstOccurrenceOf (":", false, false)))) { if (rng.nextFloat() >= swap (amount)) varyEffect (e, *b, rng, amount); else rollEffect (e, *b, rng); } }
    else if (part == "fxchain")
    {
        // the locked effects stay where they are, the rest go, one to four new ones come in
        const bool master = ! key.contains (":");
        const auto v = layers::read (e);
        if (! master && ! juce::isPositiveAndBelow (n, (int) v.layers.size())) return;
        auto* target = master ? &e.getRoot() : v.layers[(size_t) n].chain;
        const auto& now = master ? v.master : v.layers[(size_t) n].fx;
        if (! now.empty() && rng.nextFloat() >= swap (amount)) { for (auto* b : now) if (! locked ("fx:" + juce::String (b->id))) varyEffect (e, *b, rng, amount); e.markDirty(); return; }
        juce::StringArray gone;
        for (auto* b : master ? v.master : v.layers[(size_t) n].fx) if (! locked ("fx:" + juce::String (b->id))) gone.add (b->id);
        for (auto& g : gone) e.remove (g);
        if (! master) { dress (p, rng, n); e.notifyGraphChanged(); e.markDirty(); return; }
        if (following (p) && rng.nextFloat() >= fresh (p, amount))
        {
            // the effects of a sound of that kind
            const auto from = pool (p);
            for (int tries = 0; tries < 6; ++tries)
            {
                Parent d (e, from[(size_t) rng.nextInt ((int) from.size())]);
                const auto* chain = &d.master;
                if (! master) for (auto& f : d.fx) if (! f.empty()) { chain = &f; break; }
                if (chain->empty() || (! master && chain == &d.master)) continue;
                for (auto* f : *chain) { auto node = copyOf (e, *f); if (auto* b = dynamic_cast<rig::Block*> (node.get())) varyEffect (e, *b, rng, amount * 0.6f); e.insert (std::move (node), *target, -1); }
                e.notifyGraphChanged(); e.markDirty();
                return;
            }
        }
        static const T kinds[] { T::Chorus, T::Dimension, T::Phaser, T::Flanger, T::Tremolo, T::Delay, T::Delay, T::Reverb, T::Reverb, T::Reverb, T::Overdrive, T::Crusher, T::Vibe, T::Punish, T::Punish, T::Motion, T::Distortion };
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

void newMoves (SynsmithProcessor& p, int i, juce::Random& rng)
{
    for (auto& k : { juce::String ("moves"), "moves:" + juce::String (i), "layer:" + juce::String (i) }) if (p.locks.contains (k)) return;
    if (auto* b = source (p.engine, i)) rollMoves (p, *b, rng, 1.0f);
}

/** Movements left pushing something the layer hasn't got any more (a wave's fold, once it is a recording) go, and it gets others. */
static void tidyMoves (SynsmithProcessor& p, juce::Random& rng)
{
    auto& e = p.engine; const auto v = layers::read (e);
    for (int i = 0; i < (int) v.layers.size(); ++i)
    {
        auto* b = v.layers[(size_t) i].source; const int is = b->getChoice (L::pSource); bool lost = false, left = false;
        auto fits = [is] (int k) { if (k >= L::pKind && k <= L::pEarR) return is == 1; if (k >= L::pSMode && k <= L::pSKeys) return is == 2; if ((k >= L::pPos && k <= L::pDet) || (k >= L::pPathA && k <= L::pPathMode)) return is == 0; return true; };
        for (int r = (int) e.mods.routes.size(); --r >= 0;) if (auto& m = e.mods.routes[(size_t) r]; m.target == b->id) { if (fits (m.param) || p.locks.contains ("route:" + m.target + ":" + juce::String (m.param))) left = true; else { e.removeModRoute (r); lost = true; } }
        if (lost && ! left) newMoves (p, i, rng);
    }
}

juce::String oneOf (const SynsmithProcessor& p)
{
    static const std::pair<const char*, const char*> names[] { { "Bass", "bass" }, { "Loops", "beat" }, { "Rhythmic", "machine" }, { "Impacts", "hit" }, { "Dark", "pad" }, { "Drones", "drone" }, { "Evolving", "texture" }, { "Strings", "strings" }, { "Leads", "lead" }, { "Keys", "keys" }, { "Impossible", "instrument" } };
    for (auto& [c, n] : names) if (p.filter.category.startsWith (c)) return n;
    return p.filter.tags.isEmpty() ? juce::String ("sound") : p.filter.tags.joinIntoString (" ") + " sound";
}

bool held (const SynsmithProcessor& p, int i)
{
    for (auto* what : { "layer:", "timbre:", "amp:", "freq:", "rhythm:", "moves:", "fxchain:" }) if (p.locks.contains (what + juce::String (i))) return true;
    const auto v = layers::read (const_cast<rig::Engine&> (p.engine));
    if (! juce::isPositiveAndBelow (i, (int) v.layers.size())) return false;
    for (auto* f : v.layers[(size_t) i].fx) if (p.locks.contains ("fx:" + juce::String (f->id))) return true;
    for (auto& k : p.locks) if (k.startsWith ("route:" + juce::String (v.layers[(size_t) i].source->id) + ":")) return true;
    return false;
}

void breed (SynsmithProcessor& p, juce::Random& rng, float amount)
{
    auto locked = [&p] (const juce::String& k) { return p.locks.contains (k); };
    auto& e = p.engine;
    rig::Engine::UndoGroup group (e);
    const auto from = pool (p);
    const int first = from[(size_t) rng.nextInt ((int) from.size())];
    // the one it is shaped like, and up to three more to take parts from (more of the same kind, if so few match)
    std::vector<std::unique_ptr<Parent>> family;
    family.push_back (std::make_unique<Parent> (e, first));
    std::vector<int> others;
    for (int i : from) if (i != first) others.push_back (i);
    if (others.size() < 3) for (int i = 0; i < (int) library::patches().size(); ++i) if (i != first && juce::String (library::patches()[(size_t) i].category) == library::patches()[(size_t) first].category && std::find (others.begin(), others.end(), i) == others.end()) others.push_back (i);
    for (int k = 0; k < 3 && ! others.empty(); ++k) { const int i = rng.nextInt ((int) others.size()); family.push_back (std::make_unique<Parent> (e, others[(size_t) i])); others.erase (others.begin() + i); }
    auto& shape = *family[0];
    std::vector<L*> relatives;
    for (size_t k = 1; k < family.size(); ++k) for (auto* l : family[k]->layers) relatives.push_back (l);
    const float cross = juce::jlimit (0.0f, 1.0f, (amount - 0.3f) * 1.4f);
    /** A layer that does the same job in one of the others, or the shape's own. */
    auto relative = [&] (L& own, float often) -> L&
    {
        if (relatives.empty() || rng.nextFloat() >= often) return own;
        L* best = nullptr;
        for (int k = 0; k < 4; ++k) if (auto* l = relatives[(size_t) rng.nextInt ((int) relatives.size())]; best == nullptr || unlike (*l, own) < unlike (*best, own)) best = l;
        return unlike (*best, own) < 2.4f ? *best : own;
    };

    // as many layers as it has (a layer with something locked is never taken away)
    int least = 1;
    { const int n = (int) layers::read (e).layers.size(); for (int i = 0; i < n; ++i) if (held (p, i)) least = i + 1; }
    const int want = juce::jmax (least, juce::jmin ((int) shape.layers.size(), layers::maxLayers));
    while ((int) layers::read (e).layers.size() > want) { const auto was = layers::read (e).layers.size(); layers::removeLayer (e, (int) was - 1); if (layers::read (e).layers.size() == was) break; }
    while ((int) layers::read (e).layers.size() < want) if (layers::addLayer (e) < 0) break;

    const int count = juce::jmin ((int) layers::read (e).layers.size(), (int) shape.layers.size());
    std::vector<bool> other ((size_t) count, false);         // layers that became another sort of thing than the shape's
    for (int i = 0; i < count; ++i)
    {
        const juce::String at (":" + juce::String (i));
        if (locked ("layer" + at)) continue;
        auto ly = layers::read (e).layers[(size_t) i]; auto* b = ly.source; auto& own = *shape.layers[(size_t) i];
        if (b == nullptr) continue;
        const bool whole = ! held (p, i);
        if (whole) { layers::setMuted (ly, false); layers::setSoloed (ly, false); for (int q : { (int) L::pTune, (int) L::pLow, (int) L::pHigh, (int) L::pModBy, (int) L::pModAmt, (int) L::pVVoices, (int) L::pVMode, (int) L::pVGlide, (int) L::pVBend, (int) L::pVLevel }) b->set (q, own.getBase (q)); }
        if (! locked ("timbre" + at))
        {
            auto& t = relative (own, 0.25f + 0.65f * cross); juce::String err;
            take (*b, t, timbreKnobs, rng, push (amount) * 0.7f);
            b->loadOwn (t.ownRef());
            if (! t.isModel()) b->loadWave (t.waveRef(), err);
            else if (b->getChoice (L::pExciter) == rig::ModelVoice::Layer && b->getChoice (L::pModBy) == 0) b->set (L::pExciter, (float) rng.nextInt (4));
            if (wantsTape (p, *b, rng)) rollTape (p, *b, rng); else if (rng.nextFloat() < fresh (p, amount)) rollTimbre (p, *b, rng, 1.0f);
            other[(size_t) i] = b->getChoice (L::pSource) != own.getChoice (L::pSource);
        }
        if (! locked ("amp" + at)) take (*b, relative (own, 0.5f * cross), ampKnobs, rng, push (amount) * 0.5f);
        if (! locked ("freq" + at)) take (*b, relative (own, 0.7f * cross), freqKnobs, rng, push (amount) * 0.6f);
        if (! locked ("rhythm" + at))
        {
            // the layers' rhythms fit each other as they are: mostly kept together
            auto& r = relative (own, 0.25f * cross); const bool borrowed = &r != &own && r.getBase (L::pRhythm) > 0.5f && juce::roundToInt (r.getBase (L::pRhythm + R::From)) == 0 && own.getBase (L::pRhythm) > 0.5f;
            for (int q : rhythmKnobs) b->set (q, (borrowed ? r : own).getBase (q));
            if (b->getBase (L::pRhythm) > 0.5f) varyRhythm (*b, L::pRhythm, rng, amount * 0.7f);
        }
        if (whole) settle (*b, loudnessOf (own));
        if (! locked ("fxchain" + at))
        {
            juce::StringArray gone; for (auto* f : ly.fx) if (! locked ("fx:" + juce::String (f->id))) gone.add (f->id);
            for (auto& g : gone) e.remove (g);
            for (auto* f : shape.fx[(size_t) i]) { auto node = copyOf (e, *f); if (auto* x = dynamic_cast<rig::Block*> (node.get())) varyEffect (e, *x, rng, amount * 0.6f); e.insert (std::move (node), *layers::read (e).layers[(size_t) i].chain, -1); }
        }
        b->touched();
    }
    // the effects on everything
    if (! locked ("fxchain"))
    {
        auto* chain = &shape.master;
        if (family.size() > 1 && rng.nextFloat() < 0.6f * cross) if (auto& c = family[(size_t) (1 + rng.nextInt ((int) family.size() - 1))]->master; ! c.empty()) chain = &c;
        juce::StringArray gone; for (auto* f : layers::read (e).master) if (! locked ("fx:" + juce::String (f->id))) gone.add (f->id);
        for (auto& g : gone) e.remove (g);
        for (auto* f : *chain) { auto node = copyOf (e, *f); if (auto* x = dynamic_cast<rig::Block*> (node.get())) varyEffect (e, *x, rng, amount * 0.6f); e.insert (std::move (node), e.getRoot(), -1); }
    }
    needTape (p, rng); dress (p, rng);
    e.notifyGraphChanged();
    // the master section, a part at a time
    if (auto* m = layers::read (e).section)
    {
        for (auto& part : parts)
        {
            if (locked (part.key)) continue;
            const auto* s = shape.section;
            if (family.size() > 1 && juce::String (part.key) != "mrhythm" && rng.nextFloat() < 0.5f * cross) s = family[(size_t) (1 + rng.nextInt ((int) family.size() - 1))]->section;
            if (s == nullptr) continue;
            for (int i : part.knobs) { m->set (i, s->getBase (i)); if (juce::String (part.key) != "mrhythm" && i != M::pDirtOut && i != M::pOut) nudge (*m, i, rng, push (amount) * 0.5f); }
        }
        m->set (M::pStop, 0.0f); m->touched();
    }
    // what moves: as in the sound it is shaped like, if nothing about that is locked
    bool any = false;
    for (auto& k : p.locks) any = any || k.startsWith ("mod:") || k.startsWith ("moves") || k.startsWith ("route:") || k.startsWith ("layer:") || k == "blend" || k == "macros";
    if (! any)
    {
        library::applyMoves (e, first);
        for (int i : { 0, 1, 2, 9, 10, 11, 12 }) rollSource (p, i, rng, 0.2f * amount);      // (small enough to be the same shape)
        for (int i = 0; i < count; ++i)
        {
            // something else is there now, and what moved the old thing may have nothing to hold: give it its own
            auto* b = layers::read (e).layers[(size_t) i].source;
            if (other[(size_t) i]) rollMoves (p, *b, rng, 1.0f); else rollMoves (p, *b, rng, 0.2f * amount);
        }
    }
    else
    {
        if (! locked ("moves")) for (int i = 0; i < 3; ++i) if (const auto k = "mod:" + juce::String (rig::ModMatrix::firstPath + i); ! locked (k)) rollSource (p, rig::ModMatrix::firstPath + i, rng, amount);
        for (int i = 0; i < count; ++i) if (! locked ("moves") && ! locked ("moves:" + juce::String (i)) && ! locked ("layer:" + juce::String (i))) rollMoves (p, *layers::read (e).layers[(size_t) i].source, rng, 1.0f);
    }
    e.markDirty();
}

void rollAll (SynsmithProcessor& p, juce::Random& rng, float amount, rig::judge::Traits* heard)
{
    amount = juce::jlimit (0.0f, 1.0f, amount);
    auto locked = [&p] (const juce::String& k) { return p.locks.contains (k); };
    if (following (p) && amount >= 0.45f) { rig::Engine::UndoGroup group (p.engine); breed (p, rng, amount); tidyMoves (p, rng); oneGroove (p, rng); easeOff (p); levelSound (p, heard); p.engine.presetName = "New " + oneOf (p); return; }
    rig::Engine::UndoGroup group (p.engine);
    const auto count = layers::read (p.engine).layers.size();
    for (size_t i = 0; i < count; ++i)
    {
        roll (p, "layer:" + juce::String ((int) i), rng, amount);
const juce::String at (":" + juce::String ((int) i));
        if (locked ("layer" + at) || locked ("fxchain" + at)) continue;
        if (rng.nextFloat() >= swap (amount)) { if (! layers::read (p.engine).layers[i].fx.empty()) roll (p, "fxchain" + at, rng, juce::jmin (0.25f, amount)); continue; }
        juce::StringArray gone; const auto on = layers::read (p.engine).layers[i].fx; for (auto* f : on) if (! locked ("fx:" + juce::String (f->id))) gone.add (f->id);
        for (auto& g : gone) p.engine.remove (g);
    }
    if (amount >= 0.45f) { needTape (p, rng); dress (p, rng); p.engine.notifyGraphChanged(); }
    if (! locked ("moves")) for (int i = 0; i < 3; ++i) roll (p, "mod:" + juce::String (rig::ModMatrix::firstPath + i), rng, amount);
    roll (p, "blend", rng, amount);
    if (swap (amount) > 0.0f || ! layers::read (p.engine).master.empty()) roll (p, "fxchain", rng, amount);
    if (auto* m = layers::read (p.engine).section)
    {
        // the master section: what is on is pushed; further right, it is a little of it, and not always
        auto sometimes = [&] (const char* key, int on, float often)
        {
            if (locked (key)) return;
            if (rng.nextFloat() >= swap (amount)) { if (m->getBase (on) > 0.5f) roll (p, key, rng, juce::jmin (0.25f, amount)); return; }
            m->set (on, 0.0f); if (rng.nextFloat() < often) roll (p, key, rng, amount);
            if (on == M::pRhythm && rng.nextFloat() < 0.8f) m->set (on, 0.0f);     // (mostly for the layers to follow)
        };
        sometimes ("mdirt", M::pDirtOn, 0.2f); sometimes ("mfilter", M::pFilterOn, 0.15f); sometimes ("mtape", M::pTapeOn, 0.3f); sometimes ("mglue", M::pGlueOn, 0.35f); sometimes ("mwide", M::pWideOn, 0.4f); sometimes ("mthick", M::pThickOn, 0.1f); sometimes ("mrhythm", M::pRhythm, 0.4f);
        m->set (M::pStop, 0.0f); m->touched();
    }
    if (amount >= 0.45f) { tidyMoves (p, rng); oneGroove (p, rng); easeOff (p); levelSound (p, heard); p.engine.presetName = "New " + oneOf (p); }
    else if (heard != nullptr) *heard = hear (p);
    p.engine.markDirty();
}
} // namespace ts::syndice
