// Synsmith's checks: every sound builds as written, plays, sits level with the others, and dies away; the dice, the
// locks, undo, saving. Also: --trim (rewrites Source/LibraryTrims.inc), --list, --render <dir> [names...], --rolls <dir> <n>.
#include "../Source/Library.h"
#include "../Source/Preview.h"
#include "../Source/Synsmith.h"
#include "../Source/SynsmithDice.h"
#include "../Source/DiceParts.h"
#include "../Source/Ui.h"
#include "../Source/SynsmithMatch.h"
#include "../Source/SynsmithLayers.h"
#include <chrono>
#include <iostream>
#include <map>

using namespace ts;
static int bad = 0, good = 0;
static void check (bool ok, const juce::String& what) { if (ok) ++good; else ++bad; std::cout << (ok ? "ok:   " : "FAIL: ") << what << std::endl; }

struct Take { std::vector<float> l, r; float peak = 0, loud = -200, tail = -200; bool finite = true; double cpu = 0; };

static Take play (rig::Engine& e, std::vector<int> notes, double held, double total, int vel = 100, int block = 256)
{
    juce::ScopedNoDenormals quick;
    Take t;
    const int blocks = (int) (total * 48000.0 / block), off = (int) (held * 48000.0 / block);
    const auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < blocks; ++k)
    {
        juce::AudioBuffer<float> buf (2, block); buf.clear();
        juce::MidiBuffer m;
        if (k == 0) for (int n : notes) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) vel), 0);
        if (k == off) for (int n : notes) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
        e.process (buf, m);
        t.l.insert (t.l.end(), buf.getReadPointer (0), buf.getReadPointer (0) + block);
        t.r.insert (t.r.end(), buf.getReadPointer (1), buf.getReadPointer (1) + block);
    }
    t.cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / total * 100.0;
    const int win = 48000 / 2;
    double sum = 0, best = 0;
    for (size_t i = 0; i < t.l.size(); ++i)
    {
        if (! std::isfinite (t.l[i]) || ! std::isfinite (t.r[i])) t.finite = false;
        t.peak = juce::jmax (t.peak, std::abs (t.l[i]), std::abs (t.r[i]));
        sum += 0.5 * (t.l[i] * t.l[i] + t.r[i] * t.r[i]);
        if ((int) i >= win) sum -= 0.5 * (t.l[i - (size_t) win] * t.l[i - (size_t) win] + t.r[i - (size_t) win] * t.r[i - (size_t) win]);
        best = juce::jmax (best, sum / win);
    }
    double end = 0;
    for (size_t i = t.l.size() - 9600; i < t.l.size(); ++i) end += t.l[i] * t.l[i];
    t.loud = (float) (10 * std::log10 (best + 1e-20)); t.tail = (float) (10 * std::log10 (end / 9600 + 1e-20));
    return t;
}

/** Unison, octaves, width: on every kind of layer, and from the master. */
static void biggerChecks()
{
    using L = rig::LayerBlock; using M = rig::MasterBlock;
    auto at = [] (const std::vector<float>& x, double hz) { double a = 0, b = 0; const size_t n0 = 24000, n1 = juce::jmin (x.size(), (size_t) 72000); for (size_t i = n0; i < n1; ++i) { const double p = juce::MathConstants<double>::twoPi * hz * (double) i / 48000.0; a += x[i] * std::cos (p); b += x[i] * std::sin (p); } return 20 * std::log10 (std::sqrt (a * a + b * b) / (double) (n1 - n0) + 1e-9); };
    auto wide = [] (const Take& t) { double m = 1e-12, s = 0; for (size_t i = 24000; i < t.l.size(); ++i) { m += juce::square (t.l[i] + t.r[i]); s += juce::square (t.l[i] - t.r[i]); } return 10 * std::log10 (s / m + 1e-9); };
    SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.engine.limiterOn = false; p.loadSound (0);
    { const auto v = layers::read (p.engine); for (int i = (int) v.layers.size(); --i > 0;) { v.layers[(size_t) i].source->set (L::pVLevel, -48); } for (auto* f : v.master) f->bypassed = true; for (auto& l : v.layers) for (auto* f : l.fx) f->bypassed = true; for (int i = 0; i < M::numMasterParams; ++i) if (v.section->getSpecs()[(size_t) i].toggle) v.section->set (i, 0); for (int i = (int) p.engine.mods.routes.size(); --i >= 0;) p.engine.removeModRoute (i); }
    auto* l = layers::read (p.engine).layers[0].source; auto* m = layers::read (p.engine).section; juce::String err;
    auto plain = [&] (int source) { l->set (L::pSource, (float) source); if (source == 0) { l->loadWave ("Basic shapes/Basic Shapes", err); l->set (L::pPos, 0); l->set (L::pUni, 1); } for (int q : { (int) L::pTune, (int) L::pDrift, (int) L::pOctDown, (int) L::pOctUp, (int) L::pNoise, (int) L::pFold, (int) L::pBendW, (int) L::pHarm, (int) L::pPathB, (int) L::pPathC, (int) L::pPathD, (int) L::pFEnv, (int) L::pPunch, (int) L::pRhythm, (int) L::pDirt, (int) L::pFDrive, (int) L::pModBy }) l->set (q, 0); l->set (L::pVLevel, -6); l->set (L::pFType, 5); l->set (L::pLow, 20); l->set (L::pHigh, 20000); l->set (L::pAAtk, 3); l->set (L::pASus, 100); l->set (L::pUni, 1); l->set (L::pWidth, 100); l->set (L::pPan, 0);
        if (source == 1) { l->set (L::pKind, 0); l->set (L::pMorph, 0); l->set (L::pExciter, 2); l->set (L::pChaos, 0); l->set (L::pSize, 0); l->set (L::pRing, 8); } };
    const double c4 = 261.626;
    for (int source : { 0, 1 })
    {
        const juce::String kind (source == 0 ? "a wave" : "an object"); plain (source); const auto dry = play (p.engine, { 60 }, 1.6, 1.6); play (p.engine, {}, 0, 6);
        l->set (L::pOctDown, 80); const auto down = play (p.engine, { 60 }, 1.6, 1.6); play (p.engine, {}, 0, 6); l->set (L::pOctDown, 0);
        check (at (down.l, c4 / 2) > at (dry.l, c4 / 2) + 15, kind + ": the octave below is there (" + juce::String (at (dry.l, c4 / 2), 1) + " to " + juce::String (at (down.l, c4 / 2), 1) + " dB)");
        m->set (M::pThickOn, 1); m->set (M::pUnison, 1); m->set (M::pOctDown, 80); const auto all = play (p.engine, { 60 }, 1.6, 1.6); play (p.engine, {}, 0, 6); check (at (all.l, c4 / 2) > at (dry.l, c4 / 2) + 15, kind + ": and from the master"); m->set (M::pOctDown, 0); m->set (M::pThickOn, 0);
        l->set (L::pUni, 5); l->set (L::pDet, 30); l->set (L::pSpread, 100); const auto many = play (p.engine, { 60 }, 1.6, 1.6); play (p.engine, {}, 0, 6); l->set (L::pUni, 1);
        check (many.finite && wide (many) > wide (dry) + 1.5 && std::abs (many.loud - dry.loud) < 5, kind + ": unison spreads it (" + juce::String (wide (dry), 1) + " to " + juce::String (wide (many), 1) + " dB of side) and keeps its level (" + juce::String (many.loud - dry.loud, 1) + " dB)");
    }
    {
        rig::Widener w; w.prepare (48000.0); juce::Random q (2); double side = 0, mid = 0, off = 0;
        for (int k = 0; k < 400; ++k) { float x[64], a[64], b[64]; for (int i = 0; i < 64; ++i) x[i] = a[i] = b[i] = 0.3f * (q.nextFloat() - 0.5f); w.process (a, b, 64, 1.0f, 0.4f, 0.4f, 120.0f); for (int i = 0; i < 64; ++i) { side += juce::square (a[i] - b[i]); mid += juce::square (a[i] + b[i]); off += juce::square (a[i] + b[i] - 2 * x[i]); } }
        check (side > 0.4 * mid, "Dimension makes a mono sound wide (" + juce::String (10 * std::log10 (side / mid), 1) + " dB of side)"); check (off < 1e-6 * mid, "and in mono it is as it was");
    }
    m->set (M::pWideOn, 1); m->set (M::pDim, 100); m->set (M::pMono, 20); check (wide (play (p.engine, { 60 }, 1.6, 1.6)) > -12, "and it works on the Master page");
    p.engine.outputGainDb = -9.0f; p.loadSound (5); check (std::abs (p.engine.outputGainDb.load() + 9.0f) < 0.01f, "the output stays as set when the sound changes"); juce::Random rng (3); syndice::rollAll (p, rng, 1.0f); check (std::abs (p.engine.outputGainDb.load() + 9.0f) < 0.01f, "and when it is rolled");
    juce::MemoryBlock mb; p.getStateInformation (mb); SynsmithProcessor q; q.prepareToPlay (48000.0, 256); q.setStateInformation (mb.getData(), (int) mb.getSize()); check (std::abs (q.engine.outputGainDb.load() + 9.0f) < 0.01f, "and it is saved with the song");
}

static std::vector<int> chordFor (const library::Patch& p)
{
    const juce::String c (p.category);
    if (c.startsWith ("Bass") || c.startsWith ("Rhythmic") || c.startsWith ("Impacts") || c.startsWith ("Loops")) return { 40 };
    if (c.startsWith ("Leads")) return { 57 };
    return { 40, 47, 55 };
}

static void fresh (rig::Engine& e) { e.setKeys (true); e.limiterOn = false; e.mods.notesDrive = true; e.prepare (48000.0, 256); }

static void wav (const Take& t, const juce::File& f)
{
    f.deleteFile();
    juce::AudioBuffer<float> b (2, (int) t.l.size());
    b.copyFrom (0, 0, t.l.data(), b.getNumSamples()); b.copyFrom (1, 0, t.r.data(), b.getNumSamples());
    juce::WavAudioFormat w;
    std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
    if (auto wr = w.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (24))) wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static float third (const Take& t, double lo, double hi)
{
    // energy in a band, roughly: two one-pole filters
    float a = 0, b = 0; double s = 0; const float ka = (float) (1 - std::exp (-6.283 * lo / 48000)), kb = (float) (1 - std::exp (-6.283 * hi / 48000));
    for (float x : t.l) { a += ka * (x - a); b += kb * (x - b); const float y = b - a; s += y * y; }
    return (float) (10 * std::log10 (s / (double) t.l.size() + 1e-20));
}

/** How far apart two sounds are, as text: every knob of every layer, in knob travel, on average. */
static double apart (const juce::ValueTree& a, rig::Engine& e)
{
    double d = 0; int n = 0, i = 0; const auto v = layers::read (e);
    for (const auto& c : a) { if (i >= (int) v.layers.size()) break; rig::LayerBlock b; b.fromState (c); auto* q = v.layers[(size_t) i++].source; for (int k = 0; k < rig::LayerBlock::pRhythm; ++k) { const auto& s = b.getSpecs()[(size_t) k]; d += std::abs (s.toProportion (b.getBase (k)) - s.toProportion (q->getBase (k))); ++n; } if (b.waveRef() != q->waveRef()) d += 3; }
    return d / juce::jmax (1, n);
}
static juce::ValueTree layersOf (rig::Engine& e) { juce::ValueTree v ("V"); for (auto& l : layers::read (e).layers) v.appendChild (l.source->toState().createCopy(), nullptr); return v; }
static double levelIn (const Take& t, double a, double b) { double s = 0; const int x = (int) (a * 48000), y = juce::jmin ((int) t.l.size(), (int) (b * 48000)); for (int i = x; i < y; ++i) s += t.l[(size_t) i] * t.l[(size_t) i] + t.r[(size_t) i] * t.r[(size_t) i]; return 10 * std::log10 (s / juce::jmax (1, y - x) + 1e-20); }

/** The browser's words, what they ask of the effects, and the user's own sounds. */
/** Many made on other threads, the best few offered. */
static void bestChecks()
{
    SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.filter.category = "Dark pads"; if (p.filtered().empty()) p.filter.category = library::categories()[0]; p.locks.add ("layer:0"); const auto kept = layers::read (p.engine).layers[0].source->toState().toXmlString(), was = p.engine.getState (false).toXmlString(); const auto members = rig::kin::all().size();
    rig::judge::Contest::threads() = 3; const double t0 = juce::Time::getMillisecondCounterHiRes(); auto c = syndice::contest (p, 0.75f, 12, 600.0); size_t most = 0; while (! c->finished()) { most = juce::jmax (most, rig::kin::all().size()); juce::Thread::sleep (5); } rig::judge::Contest::threads() = 0;
    const auto best = c->best (3); std::cout << "      " << c->made() << " in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) * 0.001, 1) << " s:"; for (auto& e : best) std::cout << " " << juce::String (e.score, 0); std::cout << " " << ui::BestOf::describe (best).joinIntoString (" / ") << std::endl;
    check (best.size() == 3 && most == members && p.engine.getState (false).toXmlString() == was, "the dice make many to one side, out of sight, and leave the sound alone meanwhile");
    bool fine = true; for (auto& e : best) { syndice::put (p, e); const auto t = play (p.engine, { 40, 47, 55 }, 3.0, 4.0); fine = fine && t.finite && t.peak < 2 && t.loud > -40 && layers::read (p.engine).layers[0].source->toState().toXmlString() == kept; } for (int i = 0; i < 3; ++i) p.engine.undo(); check (fine, "each of the best three plays, and what is locked stays"); check (layers::read (p.engine).layers.size() > 0 && p.engine.presetName != best[0].name, "undo goes back to before them");
    // the ears: squashed, hissy and dull score under what is none of those
    using T = rig::judge::Traits; auto t = [] (const char* s) { return rig::judge::score (T::read (s), rig::judge::Job::Beat); }; const float good = t ("-10 16 4 9 -3 -5 -13 -18 -30 1 -9"), flat = t ("-10 6 0.1 2 -3 -5 -13 -18 -30 1 -9"), hiss = t ("-10 16 4 9 -9 -9 -9 -6 -3 1 -9"), dull = t ("-10 16 4 9 -1 -14 -40 -70 -80 0.1 -9"); check (good > 75 && flat < good - 20 && hiss < good - 20 && dull < good - 20, "squashed, hissy and dull are heard for what they are");
    rig::judge::Taste::home() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("taste-test.txt"); auto& taste = rig::judge::Taste::get(); taste.forget(); const auto x = T::read ("-15 12 1 4 -12 -2 -6 -25 -40 0.3 -4"); const float before = taste.lean (x, rig::judge::Job::Held); taste.add (x, rig::judge::Job::Held, true, "x"); const float after = taste.lean (x, rig::judge::Job::Held); taste.add (x, rig::judge::Job::Held, false, "x"); const float against = taste.lean (x, rig::judge::Job::Held); check (after > before + 2 && against < before - 2 && taste.count() == 1, "Like and Not for me lean the dice"); taste.forget();
}
static void wordChecks (int rolls)
{
    using T = rig::NodeType; juce::Random rng (21); juce::StringArray thin; int none = 0;
    for (auto& g : library::tagGroups()) for (auto& t : g.tags) { int n = 0; for (int i = 0; i < (int) library::patches().size(); ++i) n += library::tagsOf (i).contains (t); if (n < 5 && t != "samples") thin.add (t + " " + juce::String (n)); }
    for (int i = 0; i < (int) library::patches().size(); ++i) if (library::tagLine (i).isEmpty() && i != library::initSound()) ++none;
    check (thin.isEmpty() && none < 12, "every word in the browser finds sounds, and nearly every sound has one (" + thin.joinIntoString (", ") + "; " + juce::String (none) + " without)");
    auto rolled = [&] (const juce::StringArray& tags, std::function<bool (const layers::View&)> ok) { int right = 0; for (int k = 0; k < rolls; ++k) { SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.filter.tags = tags; syndice::rollAll (p, rng, 0.6f + 0.4f * rng.nextFloat()); right += ok (layers::read (p.engine)); } return right; };
    auto on = [] (const layers::View& v, std::function<bool (rig::Block*)> f) { int n = 0; for (auto& l : v.layers) { bool a = false; for (auto* b : l.fx) a = a || f (b); n += a; } return n; };
    const int d = rolled ({ "distorted" }, [&] (const layers::View& v) { return on (v, [] (rig::Block* b) { return b->getCategory() == rig::Category::Drive; }) >= juce::jmin (2, (int) v.layers.size()); });
    const int r = rolled ({ "rhythmic" }, [&] (const layers::View& v) { return on (v, [] (rig::Block* b) { return b->getType() == T::Motion; }) >= 1; });
    const int both = rolled ({ "rhythmic", "distorted" }, [&] (const layers::View& v) { return on (v, [] (rig::Block* b) { return b->getType() == T::Motion || b->getCategory() == rig::Category::Drive; }) >= 1; });
    check (d == rolls && r >= rolls - 1 && both == rolls, "distorted puts dirt on two layers, rhythmic puts Motion on one (" + juce::String (d) + ", " + juce::String (r) + ", " + juce::String (both) + " of " + juce::String (rolls) + ")");
    { SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.loadSound (0); p.filter.tags = { "distorted" }; p.locks = { "fxchain:0", "layer:1" }; syndice::rollAll (p, rng, 0.9f); const auto v = layers::read (p.engine); check (v.layers[0].fx.empty() && v.layers[1].fx.empty(), "but nothing on what is locked"); p.locks.clear(); syndice::roll (p, "fxchain:0", rng, 0.9f); const auto w = layers::read (p.engine); check (! w.layers[0].fx.empty() && w.layers[0].fx[0]->getCategory() == rig::Category::Drive, "a layer's own dice go by the words too"); }

    // a folder of the user's own
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("synsmith sounds"); dir.deleteRecursively(); dir.createDirectory();
    auto make = [&] (const char* name, double secs, std::function<float (double)> f) { Take t; for (int i = 0; i < (int) (secs * 48000); ++i) { const float x = f (i / 48000.0); t.l.push_back (x); t.r.push_back (x); } wav (t, dir.getChildFile (name)); };
    make ("Beat_120bpm.wav", 4.0, [] (double t) { const double u = std::fmod (t, 0.5); return (float) (std::sin (340 * u) * std::exp (-u * 14)); }); make ("Slam.wav", 2.0, [&] (double t) { return (rng.nextFloat() - 0.5f) * (float) std::exp (-t * 5); }); make ("Bowed.wav", 4.0, [] (double t) { return 0.4f * (float) (std::sin (6.2832 * 110 * t) + 0.5 * std::sin (6.2832 * 220 * t)); });
    rig::SoundFolder::home() = dir.getChildFile ("list.json"); auto& f = rig::SoundFolder::get(); f.choose (dir); f.wait (30000);
    int broken = 0; const int s = [&] { int right = 0; for (int k = 0; k < rolls; ++k) { SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.filter.tags = { "samples" }; if (k % 2) p.filter.category = "Dark pads"; syndice::rollAll (p, rng, 0.8f); bool any = false; for (auto& l : layers::read (p.engine).layers) any = any || (l.source->isSample() && l.source->recording() != nullptr); right += any; const auto t = play (p.engine, { 45 }, 2.0, 2.2); if (! t.finite || t.loud < -40) ++broken; } return right; }();
    check (f.count() == 3 && s == rolls && broken == 0, "asked for samples, the dice use the user's own (" + juce::String (s) + " of " + juce::String (rolls) + ", " + juce::String (broken) + " broken)");
    { SynsmithProcessor p, q; p.prepareToPlay (48000.0, 256); q.prepareToPlay (48000.0, 256); p.loadSound (0); juce::String err; auto* b = syndice::source (p.engine, 0); b->useSample (dir.getChildFile ("Bowed.wav").getFullPathName(), err); juce::MemoryBlock m; p.getStateInformation (m); q.setStateInformation (m.getData(), (int) m.getSize()); auto* c = syndice::source (q.engine, 0); check (c->isSample() && c->recording() != nullptr && c->samplePath() == b->samplePath(), "a project keeps a layer's sample"); }
    f.choose (juce::File()); dir.deleteRecursively();
}

/** The dice's reach, the dice following the browser, and Match. */
static void diceChecks (int rolls)
{
    using LB = rig::LayerBlock; using RI = rig::RhythmIds;
    juce::Random rng (11);
    {
        // a little to the left is a little; further is further
        double d[5] {}; int swapped = 0, tries = 0; SynsmithProcessor p; p.prepareToPlay (48000.0, 256);
        const float at[] { 0.0f, 0.2f, 0.45f, 0.7f, 1.0f };
        for (int k = 0; k < rolls; ++k)
        {
            const int patch = rng.nextInt ((int) library::patches().size());
            for (int a = 0; a < 5; ++a)
            {
                p.loadSound (patch); const auto was = layersOf (p.engine); const auto fx = layers::read (p.engine).master.size();
                syndice::rollAll (p, rng, at[a]); d[a] += apart (was, p.engine) / rolls;
                if (a < 2) { ++tries; int i = 0; bool same = fx == layers::read (p.engine).master.size(); for (const auto& c : was) { LB b; b.fromState (c); auto* q = layers::read (p.engine).layers[(size_t) i++].source; same = same && b.waveRef() == q->waveRef() && b.isModel() == q->isModel(); } if (! same) ++swapped; }
            }
        }
        std::cout << "      how far: "; for (double x : d) std::cout << juce::String (x, 4) << " "; std::cout << std::endl;
        check (swapped == 0, "at the left of the dice every part is still itself (" + juce::String (tries) + " rolls)");
        check (d[0] > 0.002 && d[0] < d[1] && d[1] < d[2] && d[2] < d[3] && d[3] < d[4] * 1.1 && d[4] > d[0] * 4, "and each step to the right goes further");
    }
    {
        // following: a new sound of the kind chosen
        struct Kind { const char* name; int note; }; const Kind kinds[] { { "Loops and beats", 40 }, { "Rhythmic machines", 40 }, { "Dark pads", 52 }, { "Drones and soundscapes", 40 }, { "Impacts and hits", 40 }, { "Bass and weight", 40 }, { "Strings", 52 }, { "Keys and plucks", 52 } };
        juce::StringArray wrong; int broken = 0, quiet = 0, total = 0; double most = -100, least = 100;
        for (auto& kind : kinds)
        {
            // what the shelf's own are like, and what the dice make: beating? held? low?
            double beat[2] {}, hold[2] {}, low[2] {}; juce::StringArray louds;
            for (int side = 0; side < 2; ++side) for (int k = 0; k < rolls; ++k)
            {
                SynsmithProcessor p; p.prepareToPlay (48000.0, 256);
                p.filter.category = kind.name; const auto pool = p.filtered();
                if (side == 0) p.loadSound (pool[(size_t) rng.nextInt ((int) pool.size())]);
                else { p.loadSound (rng.nextInt ((int) library::patches().size())); syndice::rollAll (p, rng, 0.6f + 0.4f * rng.nextFloat()); }
                p.engine.limiterOn = false;
                const auto v = layers::read (p.engine); bool any = false; for (auto& l : v.layers) any = any || l.source->getBase (LB::pRhythm) > 0.5f;
                const auto t = play (p.engine, { kind.note }, 4.0, 4.2);
                if (side == 1) { ++total; if (! t.finite || t.peak > 3.0f) ++broken; if (t.loud < -40) ++quiet; most = juce::jmax (most, (double) t.loud); least = juce::jmin (least, (double) t.loud); louds.add (juce::String (juce::roundToInt (t.loud))); }
                beat[side] += any ? 1.0 / rolls : 0.0; if (levelIn (t, 3.4, 3.95) > levelIn (t, 0.0, 0.8) - 14) hold[side] += 1.0 / rolls; if (third (t, 25, 160) > third (t, 300, 3000)) low[side] += 1.0 / rolls;
            }
            std::cout << "      " << juce::String (kind.name).paddedRight (' ', 24); for (auto* x : { beat, hold, low }) std::cout << (x == beat ? "beats " : x == hold ? "  holds " : "  low ") << juce::String (x[0], 2) << " > " << juce::String (x[1], 2); std::cout << "   loud " << louds.joinIntoString (" ") << std::endl;
            for (auto* x : { beat, hold, low }) if (std::abs (x[0] - x[1]) > 0.25 + 1.0 / std::sqrt ((double) rolls)) wrong.addIfNotAlreadyThere (kind.name);
        }
        check (wrong.isEmpty(), "following the browser, the dice make sounds of the kind chosen " + wrong.joinIntoString (", "));
        check (broken == 0 && quiet <= total / 40, "none of those breaks, hardly any is silent (" + juce::String (broken) + ", " + juce::String (quiet) + " of " + juce::String (total) + ")");
        { SynsmithProcessor q; q.filter.category = "Bass and weight"; q.filter.tags = { "sacred", "rhythmic", "bowed" }; const auto near = syndice::pool (q); bool all = ! near.empty() && q.filtered().empty() && near.size() < 45; for (int i : near) all = all && juce::String (library::patches()[(size_t) i].category) == "Bass and weight"; check (all, "when nothing has everything chosen, they go by what comes nearest (" + juce::String ((int) near.size()) + ")"); }
        SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.filter.category = "Bass and weight"; p.locks = { "layer:1", "amp:0" };
        p.loadSound (library::names().indexOf ("Below The Floor")); auto say = [&] (int i, bool amp) { juce::String s; auto* b = syndice::source (p.engine, i); for (int k = 0; k < LB::numLayerParams; ++k) if (! amp || (k >= LB::pAAtk && k <= LB::pARel)) s << b->getBase (k) << ","; return amp ? s : s + b->waveRef(); };
        const auto a = say (0, true), b = say (1, false); bool kept = true; for (int k = 0; k < rolls; ++k) { syndice::rollAll (p, rng, 1.0f); kept = kept && layers::read (p.engine).layers.size() >= 2 && say (0, true) == a && say (1, false) == b; }
        check (kept, "and what is locked still stays");
    }
    {
        // a wave cut from a sound has that sound's harmonics, and a project keeps it
        SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.loadSound (library::names().indexOf ("Viva Emptiness"));
        const auto src = match::of (p); const auto m = rig::kin::moments (src.state); const auto ref = match::cut (src); juce::String err; LB b; const bool loads = b.loadWave (ref, err);
        double same = 0; if (loads && ! m.empty()) { juce::ValueTree v ("SOUND"); b.set (LB::pUni, 1); b.set (LB::pFType, 5); b.set (LB::pPos, 0); b.set (LB::pTune, -24); auto s = b.toState(); s.setProperty ("part", "layer", nullptr); float low = 0; for (auto& l : layers::read (p.engine).layers) low = juce::jmin (low, l.source->getBase (LB::pTune)); b.set (LB::pTune, juce::jmax (-24.0f, std::floor (low / 12 + 0.01f) * 12)); s = b.toState(); s.setProperty ("part", "layer", nullptr); v.appendChild (s, nullptr);
            const auto n = rig::kin::moments (v); double x = 0, y = 0, z = 0; for (size_t h = 0; h < 64; ++h) { const double q = std::sqrt (m[0][h]), w = std::sqrt (n[0][h]); x += q * w; y += q * q; z += w * w; } same = x / std::sqrt (y * z); }
        LB c; c.fromState (b.toState()); check (loads && same > 0.93 && c.waveRef() == ref && c.wave()->frames == 24 && ref.length() < 6000, "a wave cut from a pad has its harmonics (" + juce::String (same, 3) + "), and a project keeps it (" + juce::String (ref.length()) + " letters)");
    }
    {
        // Match: another Synsmith's pad into a bass
        SynsmithProcessor one, two; for (auto* p : { &one, &two }) p->prepareToPlay (48000.0, 256);
        juce::AudioProcessor::TrackProperties tp; tp.name = juce::String ("Dark pad"); one.updateTrackProperties (tp); one.loadSound (library::names().indexOf ("Viva Emptiness"));
        const auto found = match::others (two); check (found.size() == 1 && found[0].name == "Dark pad: Viva Emptiness" && rig::kin::find (found[0].id) == &one, "one Synsmith finds the other by its track");
        const auto pads = library::names(); int ok = 0, broken = 0, uses = 0, sub = 0, n = 0; double t0 = juce::Time::getMillisecondCounterHiRes(), slowest = 0; juce::StringArray louds;
        for (int k = 0; k < rolls * 3; ++k)
        {
            const char* wants[] { "Bass and weight", "Impacts and hits", "Dark pads", "Rhythmic machines" };
            one.loadSound (rng.nextInt ((int) library::patches().size())); two.filter = {}; two.filter.category = wants[k % 4]; two.engine.limiterOn = false;
            const double t1 = juce::Time::getMillisecondCounterHiRes(); const bool made = match::make (two, match::of (one), rng, rng.nextFloat()); slowest = juce::jmax (slowest, juce::Time::getMillisecondCounterHiRes() - t1); ok += made; ++n;
            bool u = false, s = false; for (auto& l : layers::read (two.engine).layers) { u = u || l.source->waveRef().startsWith ("cut:"); s = s || (l.source->getBase (LB::pTune) <= -11); }
            uses += u; if (k % 4 == 0) sub += s; const auto t = play (two.engine, { 40 }, 2.5, 2.6); if (! t.finite || t.peak > 3.0f || t.loud < -42) { ++broken; std::cout << "      " << wants[k % 4] << " from " << one.kinName() << ": peak " << t.peak << " loud " << t.loud << std::endl; } louds.add (juce::String (juce::roundToInt (t.loud)));
        }
        std::cout << "      made of it: " << uses << " of " << n << ", slowest " << juce::roundToInt (slowest) << " ms, loud " << louds.joinIntoString (" ") << std::endl; juce::ignoreUnused (t0, pads);
        check (ok == n && broken <= n / 20 && uses > n * 6 / 10 && sub * 4 >= n - 3, "Match makes basses, hits, pads and machines out of anything");
        // one undo; locks; nothing there
        two.locks = { "layer:0" }; const auto was = layersOf (two.engine).toXmlString(); const auto first = layersOf (two.engine).getChild (0).toXmlString();
        match::make (two, match::of (one), rng, 0.5f); const bool held = layersOf (two.engine).getChild (0).toXmlString() == first; two.engine.undo(); check (held && layersOf (two.engine).toXmlString() == was, "Match leaves what is locked, and is one step to undo");
        two.locks = {}; two.filter = {}; const auto size = layers::read (two.engine).layers.size(); check (match::make (two, match::of (two), rng, 0.2f) && layers::read (two.engine).layers.size() == size && ! match::make (two, {}, rng, 0.2f), "with nothing chosen it keeps the shape that is there");
        rig::kin::keep (match::of (one).state, "Test: kept / one"); const auto k = rig::kin::kept(); bool back = false; for (auto& q : k) if (q.startsWith ("Test")) { back = match::ofKept (q).state.toXmlString() == match::of (one).state.toXmlString() || match::cut (match::ofKept (q)).length() > 100; rig::kin::forget (q); } check (back && match::ofSound (two.engine, 5).ok(), "a sound can be kept to match later");
    }
}

void handTests (std::function<void (bool, const juce::String&)>);
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::StringArray args (argv + 1, argc - 1);
    const auto& all = library::patches();

    if (args.contains ("--new")) { handTests (check); std::cout << good << " passed, " << bad << " failed" << std::endl; return bad ? 1 : 0; }
    if (args.contains ("--trim"))
    {
        juce::String inc ("struct Trim { const char* name; float db; };\n// from SynsmithTests --trim: each sound's loudest half second at -17 dB\nstatic const Trim libraryTrims[] = {\n");
        for (int i = 0; i < (int) all.size(); ++i)
        {
            rig::Engine e; fresh (e);
            library::load (e, i);
            play (e, {}, 0, 0.5);         // (the blend settles)
            const double held = juce::String (all[(size_t) i].name) .startsWith ("Riser") ? 8.2 : 9.0;
            const auto t = play (e, chordFor (all[(size_t) i]), held, held + 0.5);
            const float was = library::trim (all[(size_t) i].name);
            const float next = juce::jlimit (-24.0f, 20.0f, was + juce::jmin (-17.0f - t.loud, -2.5f - juce::Decibels::gainToDecibels (t.peak)));
            std::cout << juce::String (all[(size_t) i].name).paddedRight (' ', 30) << " peak " << juce::String (juce::Decibels::gainToDecibels (t.peak), 1) << "  loud " << juce::String (t.loud, 1) << "  trim " << juce::String (was, 1) << " -> " << juce::String (next, 1)
                      << "  low/mid/high " << juce::roundToInt (third (t, 25, 160)) << "/" << juce::roundToInt (third (t, 300, 2000)) << "/" << juce::roundToInt (third (t, 3000, 12000)) << "  cpu " << juce::String (t.cpu, 1) << "%" << std::endl;
            inc << "    { \"" << all[(size_t) i].name << "\", " << juce::String (next, 1) << "f },\n";
        }
        inc << "};\n";
        juce::File (SYNSMITH_SOURCE_DIR).getChildFile ("Source/LibraryTrims.inc").replaceWithText (inc);
        return 0;
    }
    if (args.contains ("--render"))
    {
        const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (args[args.indexOf ("--render") + 1]);
        dir.createDirectory();
        for (int i = 0; i < (int) all.size(); ++i)
        {
            if (args.size() > 2 && ! args.contains (all[(size_t) i].name)) continue;
            rig::Engine e; fresh (e); e.limiterOn = true;
            library::load (e, i);
            play (e, {}, 0, 0.5);
            wav (play (e, chordFor (all[(size_t) i]), 16.0, 22.0), dir.getChildFile (juce::String (all[(size_t) i].name) + ".wav"));
        }
        return 0;
    }

    if (args.contains ("--read"))
    {
        juce::StringArray pr; for (int i = 0; i < (int) all.size(); ++i) { rig::Engine e; fresh (e); library::build (e, i, &pr); library::load (e, i); library::applyMoves (e, i, &pr); }
        std::cout << all.size() << " sounds\n" << pr.joinIntoString ("\n") << std::endl; return pr.isEmpty() ? 0 : 1;
    }
    if (args.contains ("--tags")) { for (auto& t : library::tags()) { int n = 0; for (int i = 0; i < (int) all.size(); ++i) n += library::tagsOf (i).contains (t); std::cout << t << ":" << n << " "; } std::cout << std::endl; return 0; }
    if (args.contains ("--mine"))
    {
        // the dice with a folder of sounds: --mine <folder> <out> <n> <kind> [words...]
        const int a = args.indexOf ("--mine"); rig::SoundFolder::home() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mine.json"); auto& f = rig::SoundFolder::get(); f.choose (juce::File (args[a + 1])); f.wait (600000);
        const juce::File out (args[a + 2]); out.createDirectory(); juce::Random rng (args[a + 3].getIntValue() * 77 + args[a + 4].hashCode()); int broken = 0, quiet = 0, with = 0; double slowest = 0;
        for (int k = 0; k < args[a + 3].getIntValue(); ++k)
        {
            SynsmithProcessor p; p.prepareToPlay (48000.0, 256); if (args[a + 4] != "any") p.filter.category = args[a + 4]; for (int i = a + 5; i < args.size(); ++i) p.filter.tags.add (args[i]);
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); syndice::rollAll (p, rng, 0.75f); slowest = juce::jmax (slowest, juce::Time::getMillisecondCounterHiRes() - t0);
            const auto t = play (p.engine, { 40 }, 6.0, 7.5); if (! t.finite || t.peak > 2.0f) ++broken; if (t.loud < -40) ++quiet; bool any = false; juce::StringArray what;
            for (auto& l : layers::read (p.engine).layers) { any = any || l.source->isSample(); juce::String s = l.source->isSample() ? l.source->sampleName() + " (" + l.source->formatValue (rig::LayerBlock::pSMode, l.source->getBase (rig::LayerBlock::pSMode)) + ")" : l.source->isModel() ? library::objectName (*l.source) : l.source->waveName(); for (auto* x : l.fx) s << " > " << x->getName(); what.add (s); }
            with += any; std::cout << juce::String (t.loud, 0) << " dB, cpu " << juce::String (t.cpu, 0) << "%: " << what.joinIntoString (" | ") << std::endl; wav (t, out.getChildFile (juce::String (k + 1) + ".wav"));
        }
        std::cout << with << " with samples, broken " << broken << ", quiet " << quiet << ", slowest roll " << juce::roundToInt (slowest) << " ms" << std::endl; return broken + quiet;
    }
    if (args.contains ("--threads")) rig::judge::Contest::threads() = args[args.indexOf ("--threads") + 1].getIntValue();
    if (args.contains ("--briefs"))
    {
        // --briefs <folder> <list> <out>: a line each, "number|kind|words, words": the best of a few for it, played, and kept so what was in it can be looked up
        const int a = args.indexOf ("--briefs"); rig::SoundFolder::home() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mine.json"); auto& f = rig::SoundFolder::get(); f.choose (juce::File (args[a + 1])); f.wait (600000);
        rig::judge::Taste::home() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("taste-test.txt"); const juce::File out (args[a + 3]); out.createDirectory(); juce::StringArray lines; juce::File (args[a + 2]).readLines (lines); rig::judge::Contest::threads() = 2;
        for (auto& line : lines)
        {
            const auto w = juce::StringArray::fromTokens (line, "|", ""); if (w.size() < 3) continue; SynsmithProcessor p; p.prepareToPlay (48000.0, 256); if (w[1] != "any") p.filter.category = w[1]; p.filter.tags = juce::StringArray::fromTokens (w[2], ",", ""); p.filter.tags.trim(); p.filter.tags.removeEmptyStrings();
            if (p.filtered().empty()) std::cout << w[0] << " NOTHING on the shelf for it" << std::endl;
            auto c = syndice::contest (p, 0.7f, 24, 600.0); while (! c->finished()) juce::Thread::sleep (10); const auto best = c->best (1); if (best.empty()) continue; const auto& e = best[0]; syndice::put (p, e);
            juce::StringArray what; for (auto& l : layers::read (p.engine).layers) { auto n = l.source->isSample() ? "[" + l.source->sampleName() + "]" : l.source->isModel() ? library::objectName (*l.source) : l.source->waveName(); for (auto* x : l.fx) n << "+" << x->getName(); what.add (n); }
            const auto t = play (p.engine, syndice::keysFor (p), 6.0, 7.5); wav (t, out.getChildFile (w[0] + ".wav")); out.getChildFile (w[0] + ".xml").replaceWithText (e.state.toXmlString());
            std::cout << w[0] << "|" << juce::String (e.score, 0) << "|" << e.traits.text() << "|off " << juce::String (e.against, 0) << "|" << what.joinIntoString (" / ") << (t.finite && t.peak < 2 && t.loud > -40 ? "" : "  BROKEN") << std::endl;
        }
        return 0;
    }
    if (args.contains ("--best"))
    {
        // --best <folder or -> <out> <how many times> <kind or any> [words...]: the best three of forty each time, and what was left out
        const int a = args.indexOf ("--best"); rig::SoundFolder::home() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mine.json"); if (args[a + 1] != "-") { auto& f = rig::SoundFolder::get(); f.choose (juce::File (args[a + 1])); f.wait (600000); }
        rig::judge::Taste::home() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("taste-test.txt"); const juce::File out (args[a + 2]); out.createDirectory();
        for (int k = 0; k < args[a + 3].getIntValue(); ++k)
        {
            SynsmithProcessor p; p.prepareToPlay (48000.0, 256); if (args[a + 4] != "any") p.filter.category = args[a + 4]; for (int i = a + 5; i < args.size(); ++i) p.filter.tags.add (args[i]);
            const auto t0 = juce::Time::getMillisecondCounterHiRes(); auto c = syndice::contest (p, 0.75f, 40, 600.0); while (! c->finished()) juce::Thread::sleep (10); const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            auto every = c->best (100); std::vector<float> sc; for (auto& e : every) sc.push_back (e.score); std::sort (sc.begin(), sc.end()); const auto best = c->best (3); const auto words = ui::BestOf::describe (best);
            std::cout << every.size() << " made in " << juce::String (took * 0.001, 1) << " s, scores " << juce::String (sc.front(), 0) << " / " << juce::String (sc[sc.size() / 2], 0) << " / " << juce::String (sc.back(), 0) << std::endl; int n = 0;
            for (auto& e : best) { syndice::put (p, e); juce::StringArray what; for (auto& l : layers::read (p.engine).layers) what.add (l.source->isSample() ? "[" + l.source->sampleName() + ", " + l.source->formatValue (rig::LayerBlock::pSMode, l.source->getBase (rig::LayerBlock::pSMode)) + "]" : l.source->isModel() ? library::objectName (*l.source) : l.source->waveName()); const auto t = play (p.engine, syndice::keysFor (p), 6.0, 7.5); ++n; std::cout << "  " << n << " " << words[n - 1] << ", " << juce::String (e.score, 0) << " (" << e.traits.text() << "): " << what.joinIntoString (" | ") << (t.finite && t.peak < 2 && t.loud > -40 ? "" : "  BROKEN") << std::endl; wav (t, out.getChildFile (juce::String (k + 1) + "-" + juce::String (n) + ".wav")); }
        }
        return 0;
    }
    if (args.contains ("--stats"))
    {
        auto look = [] (SynsmithProcessor& p, double* t) { const auto v = layers::read (p.engine); bool dirt = false, delay = false, move = false, any = false; for (auto& l : v.layers) { ++t[0]; t[1] += ! l.fx.empty(); any = any || ! l.fx.empty(); dirt = dirt || l.source->getBase (rig::LayerBlock::pFDrive) > 1.0f; for (auto* f : l.fx) { dirt = dirt || f->getCategory() == rig::Category::Drive; delay = delay || f->getType() == rig::NodeType::Delay; move = move || f->getType() == rig::NodeType::Motion; } } if (v.section != nullptr) dirt = dirt || v.section->getBase (rig::MasterBlock::pDirtOn) > 0.5f; for (auto* f : v.master) { dirt = dirt || f->getCategory() == rig::Category::Drive; delay = delay || f->getType() == rig::NodeType::Delay; move = move || f->getType() == rig::NodeType::Motion; } ++t[2]; t[3] += any; t[4] += dirt; t[5] += delay; t[6] += move; t[7] += (double) v.master.size(); };
        auto say = [] (const juce::String& n, double* t) { std::cout << n << ": layers with own effects " << juce::String (100 * t[1] / t[0], 1) << "%, sounds with any layer effect " << juce::String (100 * t[3] / t[2], 1) << "%, dirt somewhere " << juce::String (100 * t[4] / t[2], 1) << "%, delay " << juce::String (100 * t[5] / t[2], 1) << "%, Motion " << juce::String (100 * t[6] / t[2], 1) << "%, master effects " << juce::String (t[7] / t[2], 2) << std::endl; };
        SynsmithProcessor p; p.prepareToPlay (48000.0, 256); { double t[8] {}; for (int i = 0; i < (int) library::patches().size(); ++i) { p.loadSound (i); look (p, t); } say ("shelf", t); }
        juce::Random rng (5); for (const char* tag : { "", "distorted", "rhythmic", "aggressive" }) for (float a : { 0.6f, 1.0f }) { double t[8] {}; p.filter = {}; if (*tag) p.filter.tags.add (tag); for (int i = 0; i < 80; ++i) { p.loadSound (rng.nextInt ((int) library::patches().size())); if (*tag) p.filter.tags = { tag }; syndice::rollAll (p, rng, a); look (p, t); } say (juce::String ("dice ") + tag + " " + juce::String (a, 1), t); }
        return 0;
    }
    if (args.contains ("--cpu"))
    {
        // what a sound costs, and which parts of it: share of one core, three keys held
        const int want = juce::jmax (4, args[args.indexOf ("--cpu") + 1].getIntValue()); std::map<juce::String, std::pair<double, int>> each; std::vector<std::pair<double, juce::String>> sums; juce::Random rng (11);
        auto cost = [] (rig::Engine& e) { play (e, { 40, 47, 55 }, 1.0, 1.0); return play (e, { 40, 47, 55 }, 1.5, 1.5).cpu; };
        for (int k = 0; k < want; ++k)
        {
            SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.loadSound (rng.nextInt ((int) all.size())); syndice::rollAll (p, rng, 0.9f); juce::Thread::sleep (150);
            const double whole = cost (p.engine); juce::String what; const auto v = layers::read (p.engine);
            auto one = [&] (rig::Block& b, const juce::String& n) { const bool was = b.bypassed.load(); b.bypassed = true; const double d = whole - cost (p.engine); b.bypassed = was; auto& x = each[n]; x.first += d; ++x.second; what << "  " << n << " " << juce::String (d, 1); };
            for (auto& l : v.layers) { one (*l.source, l.source->isModel() ? "Model" : l.source->isSample() ? "Sample" : "Wave"); for (auto* f : l.fx) one (*f, f->getName()); }
            for (auto* f : v.master) one (*f, "Master " + f->getName()); if (v.section != nullptr) one (*v.section, "Master section");
            sums.push_back ({ whole, what });
        }
        std::sort (sums.begin(), sums.end(), [] (auto& a, auto& b) { return a.first > b.first; }); double t = 0; for (auto& x : sums) t += x.first;
        for (auto& x : sums) std::cout << juce::String (x.first, 1) << "%:" << x.second << "\n"; std::cout << "average " << juce::String (t / want, 2) << "%\n";
        for (auto& [n, x] : each) std::cout << n << ": " << juce::String (x.first / x.second, 2) << "% each (" << x.second << ")\n"; return 0;
    }
    if (args.contains ("--blocks"))
    {
        // each effect by itself, rolled a few times: share of one core
        juce::ScopedNoDenormals quick; juce::Random rng (3); std::vector<std::pair<double, juce::String>> out;
        for (auto& [group, types] : rig::builtInGroups()) for (auto t : types)
        {
            if (rig::categoryForBuiltIn (t) == rig::Category::Amp || rig::categoryForBuiltIn (t) == rig::Category::Cab) continue; double sum = 0, top = 0;
            for (int k = 0; k < 6; ++k)
            {
                auto n = rig::Engine::makeNode (t); auto* b = dynamic_cast<rig::Block*> (n.get()); if (b == nullptr) continue; n->prepare (48000.0, 256); b->randomise (rng, 1.0f); if (t == rig::NodeType::Motion) { b->set (rig::MotionBlock::pIrMix, 40); b->set (rig::MotionBlock::pIr, (float) (k * 4 + 1)); b->set (rig::MotionBlock::pFilter, 60); }
                juce::AudioBuffer<float> x (2, 256); auto go = [&] (int blocks) { for (int i = 0; i < blocks; ++i) { for (int c = 0; c < 2; ++c) for (int j = 0; j < 256; ++j) x.setSample (c, j, 0.2f * (rng.nextFloat() - 0.5f)); n->process (x, 256); } };
                go (20); juce::Thread::sleep (250); go (300); const auto a = std::chrono::steady_clock::now(); go (560); const double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count() / (560 * 256 / 48000.0) * 100 - 0.05; sum += c; top = juce::jmax (top, c);
            }
            out.push_back ({ sum / 6, rig::builtInShortName (t) + ": " + juce::String (sum / 6, 2) + "%, at most " + juce::String (top, 2) + "%" });
        }
        std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.first > b.first; }); for (auto& x : out) std::cout << x.second << "\n"; return 0;
    }
    if (args.contains ("--bigger")) { biggerChecks(); std::cout << good << " passed, " << bad << " failed" << std::endl; return bad; }
    if (args.contains ("--hits"))
    {
        juce::Random rng (3); for (int k = 0; k < 40; ++k) { SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.engine.limiterOn = false; p.filter.category = "Impacts and hits"; syndice::rollAll (p, rng, 0.9f); const auto a = play (p.engine, { 40 }, 2.0, 2.1), b = play (p.engine, { 40 }, 4.0, 4.1);
            std::cout << juce::roundToInt (a.loud) << " " << juce::roundToInt (b.loud); if (a.loud < -22) for (auto& l : layers::read (p.engine).layers) std::cout << " | " << (l.source->isModel() ? library::objectName (*l.source) : l.source->waveName()) << " lev " << l.source->getBase (rig::LayerBlock::pVLevel) << " atk " << l.source->getBase (rig::LayerBlock::pAAtk) << " alone " << syndice::loudnessOf (*l.source); std::cout << std::endl; }
        return 0;
    }
    if (args.contains ("--choose")) { bestChecks(); std::cout << good << " passed, " << bad << " failed" << std::endl; return bad; }
    if (args.contains ("--words")) { wordChecks (24); std::cout << good << " passed, " << bad << " failed" << std::endl; return bad; }
    if (args.contains ("--dice")) { diceChecks (args[args.indexOf ("--dice") + 1].getIntValue() > 0 ? args[args.indexOf ("--dice") + 1].getIntValue() : 8); std::cout << good << " passed, " << bad << " failed" << std::endl; return bad; }
    std::cout << all.size() << " sounds" << std::endl;
    juce::StringArray problems, silent, wild, off, hang, heavy, seen;
    double worst = 0; juce::String worstName;
    for (int i = args.contains ("--quick") ? (int) all.size() : 0; i < (int) all.size(); ++i)
    {
        const juce::String name (all[(size_t) i].name);
        if (seen.contains (name)) problems.add (name + " twice");
        seen.add (name);
        rig::Engine e; fresh (e);
        auto c = library::build (e, i, &problems);
        juce::StringArray more;
        library::load (e, i);
        library::applyMoves (e, i, &more);
        problems.addArray (more);
        play (e, {}, 0, 0.5);
        const auto t = play (e, chordFor (all[(size_t) i]), 9.0, 9.5);
        if (! t.finite) wild.add (name + " (broken)");
        if (t.peak > 1.12f) wild.add (name + " (peak " + juce::String (t.peak, 2) + ")");
        if (t.loud < -45) silent.add (name); else if (std::abs (t.loud + 17.0f) > 4.0f && juce::Decibels::gainToDecibels (t.peak) < -8.0f) off.add (name + " " + juce::String (t.loud, 1));
        if (t.cpu > worst) { worst = t.cpu; worstName = name; }
        // everything lets go in the end
        const auto rest = play (e, {}, 0, 45.0);
        if (rest.tail > -50) hang.add (name + " " + juce::String (rest.tail, 0));
    }
    check (problems.isEmpty(), "every sound reads as written" + (problems.isEmpty() ? juce::String() : ": " + problems.joinIntoString ("; ")));
    check (silent.isEmpty(), "none is silent " + silent.joinIntoString (", "));
    check (wild.isEmpty(), "none breaks or clips " + wild.joinIntoString (", "));
    check (off.isEmpty(), "they sit level with each other " + off.joinIntoString (", "));
    check (hang.isEmpty(), "each dies away after the keys are up " + hang.joinIntoString (", "));
    std::cout << "      heaviest: " << worstName << ", " << juce::String (worst, 1) << "% of one core for its chord" << std::endl;

    {
        // tuning: waves, and the objects that have a pitch of their own, play the note they're asked for
        juce::StringArray sharp;
        for (auto* what : { "wave", "Bass wire", "Bowed cable", "Iron flue", "Bowed girder", "Choir of pipes" })
            for (int note : { 40, 52, 64 })
            {
                rig::LayerBlock b;
                if (juce::String (what) != "wave") library::applyObject (b, what);
                b.set (rig::LayerBlock::pDrift, 0); b.set (rig::LayerBlock::pChaos, 0); b.set (rig::LayerBlock::pFType, 5); b.set (rig::LayerBlock::pMorph, juce::jmin (20.0f, b.getBase (rig::LayerBlock::pMorph)));
                const auto p = Preview::render (b.toState(), note, 3.0, 3.0, 48000.0);
                const double period = 48000.0 / (440.0 * std::exp2 ((note - 69) / 12.0));
                double best = -1, at = 0;
                for (double c = -60; c <= 60; c += 2)
                {
                    const double q = period * std::exp2 (c / 1200) * 4; const int k = (int) q; const double f = q - k; double x = 0, y = 0;
                    for (int i = 60000; i < 80000; ++i) { const double z = p.l[(size_t) (i + k)] * (1 - f) + p.l[(size_t) (i + k + 1)] * f; x += p.l[(size_t) i] * z; y += z * z; }
                    x /= std::sqrt (y + 1e-12); if (x > best) { best = x; at = -c; }
                }
                if (std::abs (at) > 14) sharp.add (juce::String (what) + " " + juce::String (note) + ": " + juce::String (at, 0) + " cents");
            }
        check (sharp.isEmpty(), "in tune " + sharp.joinIntoString (", "));
    }
    {
        // a 0.1 ms attack is one
        rig::LayerBlock b; b.set (rig::LayerBlock::pAAtk, 0.1f); b.set (rig::LayerBlock::pFType, 5);
        const auto p = Preview::render (b.toState(), 81, 0.5, 0.5, 48000.0);
        float early = 0; for (int i = 0; i < 96; ++i) early = juce::jmax (early, std::abs (p.l[(size_t) i]));
        check (early > 0.05f && b.formatValue (rig::LayerBlock::pAAtk, 0.1f) == "0.1 ms", "attack goes down to 0.1 ms");
    }
    {
        SynsmithProcessor p;
        p.prepareToPlay (48000.0, 256);
        check (layers::read (p.engine).layers.size() >= 2, "starts on a layered sound");
        juce::Random rng (5);
        // dice: 60 rolls of everything stay sane
        int quiet = 0, broken = 0;
        for (int k = 0; k < 60; ++k)
        {
            if (k % 12 == 0) p.loadSound (rng.nextInt ((int) all.size()));
            syndice::rollAll (p, rng);
            p.engine.limiterOn = false;
            const auto t = play (p.engine, { 40, 52 }, 5.0, 5.2);
            if (! t.finite || t.peak > 4.0f)
            {
                ++broken; std::cout << "      roll " << k << (t.finite ? " peaks at " : " is not finite, ") << t.peak << ":";
                for (auto* f : layers::read (p.engine).master) { f->bypassed = true; std::cout << " without " << f->getName() << " " << play (p.engine, { 40, 52 }, 5.0, 5.2).peak; }
                for (auto& l : layers::read (p.engine).layers) { layers::setMuted (l, true); std::cout << " less " << (l.source->isModel() ? library::objectName (*l.source) : l.source->waveName()) << " filter " << l.source->getBase (rig::LayerBlock::pFType) << "/" << l.source->getBase (rig::LayerBlock::pFRes) << " dirt " << l.source->getBase (rig::LayerBlock::pDirt) << " " << play (p.engine, { 40, 52 }, 5.0, 5.2).peak; for (auto* f : l.fx) std::cout << " (" << f->getName() << ")"; }
                std::cout << std::endl;
                for (auto& l : layers::read (p.engine).layers) layers::setMuted (l, false);
            }
            if (t.loud < -50)
            {
                ++quiet; std::cout << "      roll " << k << " is quiet, " << t.loud << ":";
                for (auto& l : layers::read (p.engine).layers) { using LB = rig::LayerBlock; auto g = [&] (int i) { return l.source->getBase (i); }; std::cout << " [" << (l.source->isModel() ? library::objectName (*l.source) : l.source->waveName()) << " " << g (LB::pVLevel) << "dB a" << g (LB::pAAtk) << " d" << g (LB::pADec) << " s" << g (LB::pASus) << " f" << g (LB::pFType) << "/" << g (LB::pFCut) << " e" << g (LB::pFEnv) << " r" << g (LB::pRhythm) << g (LB::pRhythm + 1) << g (LB::pRhythm + 2) << " len" << g (LB::pRhythm + rig::RhythmIds::Length) << " x" << g (LB::pExciter) << " by" << g (LB::pModBy) << " " << g (LB::pLow) << "-" << g (LB::pHigh); for (auto* f : l.fx) std::cout << " " << f->getName(); std::cout << "]"; }
                for (auto* f : layers::read (p.engine).master) { f->bypassed = true; std::cout << " without " << f->getName() << " " << play (p.engine, { 40, 52 }, 5.0, 5.2).loud; }
                auto* m = layers::read (p.engine).section; for (int i : { (int) rig::MasterBlock::pDirtOn, (int) rig::MasterBlock::pFilterOn, (int) rig::MasterBlock::pTapeOn, (int) rig::MasterBlock::pGlueOn, (int) rig::MasterBlock::pRhythm }) { if (m->getBase (i) < 0.5f) continue; m->set (i, 0); std::cout << " without master " << m->getSpecs()[(size_t) i].name << " " << play (p.engine, { 40, 52 }, 5.0, 5.2).loud; }
                std::cout << std::endl;
            }
        }
        check (broken == 0, "sixty rolls of everything: none breaks (" + juce::String (broken) + ")");
        check (quiet <= 2, "and hardly any comes out silent (" + juce::String (quiet) + ")");
        // locks
        p.locks = { "timbre:0", "layer:1", "fxchain" };
        auto text = [&] (int i, std::vector<int> ps) { juce::String s; auto* b = syndice::source (p.engine, i); for (int q : ps) s << b->getBase (q) << ","; return s + b->waveRef(); };
        const auto a0 = text (0, { rig::LayerBlock::pPos, rig::LayerBlock::pMorph, rig::LayerBlock::pSource, rig::LayerBlock::pUni }), a1 = text (1, { rig::LayerBlock::pAAtk, rig::LayerBlock::pFCut, rig::LayerBlock::pMat, rig::LayerBlock::pVLevel });
        const auto t0 = syndice::source (p.engine, 0)->getBase (rig::LayerBlock::pTune);
        const auto m0 = layers::read (p.engine).master.size();
        for (int k = 0; k < 8; ++k) syndice::rollAll (p, rng);
        check (a0 == text (0, { rig::LayerBlock::pPos, rig::LayerBlock::pMorph, rig::LayerBlock::pSource, rig::LayerBlock::pUni }) && a1 == text (1, { rig::LayerBlock::pAAtk, rig::LayerBlock::pFCut, rig::LayerBlock::pMat, rig::LayerBlock::pVLevel })
                   && m0 == layers::read (p.engine).master.size(), "what is locked stays");
        check (juce::exactlyEqual (t0, syndice::source (p.engine, 0)->getBase (rig::LayerBlock::pTune)), "tuning never rolls");
        // saving
        p.engine.mods.play.set (rig::PlayBlock::pMacro1, 33.0f);
        juce::MemoryBlock m; p.getStateInformation (m);
        SynsmithProcessor q; q.prepareToPlay (48000.0, 256);
        q.setStateInformation (m.getData(), (int) m.getSize());
        const auto va = layers::read (p.engine), vb = layers::read (q.engine);
        bool same = va.layers.size() == vb.layers.size() && va.master.size() == vb.master.size();
        for (size_t i = 0; same && i < va.layers.size(); ++i)
        {
            same = va.layers[i].source->waveRef() == vb.layers[i].source->waveRef();
            for (int k = 0; same && k < rig::LayerBlock::numLayerParams; ++k) same = std::abs (va.layers[i].source->getBase (k) - vb.layers[i].source->getBase (k)) < 1.0e-3f * juce::jmax (1.0f, std::abs (va.layers[i].source->getBase (k)));
        }
        check (same && p.engine.mods.routes.size() == q.engine.mods.routes.size() && std::abs (q.engine.mods.play.getBase (rig::PlayBlock::pMacro1) - 33.0f) < 0.01f, "a project comes back as it was: layers, waves, movements, the Play page");
    }
    {
        // the pad and the macros
        rig::Engine e; fresh (e);
        library::load (e, library::names().indexOf ("Below The Floor"));
        auto* one = layers::read (e).layers[0].source;
        e.mods.play.set (rig::PlayBlock::pX, 1.0f); e.mods.play.set (rig::PlayBlock::pY, 0.0f);
        play (e, { 40 }, 0.2, 0.3);
        check (one->blend.load() < 0.05f, "the pad turns a far layer down");
        e.mods.play.set (rig::PlayBlock::pMacro1 + rig::PlayBlock::Bright, 80.0f);
        play (e, { 40 }, 0.2, 0.3);
        check (one->get (rig::LayerBlock::pFCut) > one->getBase (rig::LayerBlock::pFCut) * 1.5f && std::abs (one->getBase (rig::LayerBlock::pFCut) - 400.0f) < 1.0f, "a macro leans on the knobs without moving them");
        e.mods.play.set (rig::PlayBlock::pMacro1, 0.0f);
        play (e, { 40 }, 0.2, 0.3);
        check (std::abs (one->get (rig::LayerBlock::pFCut) - 400.0f) < 2.0f, "and lets go");
        e.addModRoute (0, "play", rig::PlayBlock::pX, 0.5f);
        e.mods.play.set (rig::PlayBlock::pX, 0.5f);
        float lo = 1, hi = 0;
        for (int k = 0; k < 40; ++k) { play (e, {}, 0, 0.05); lo = juce::jmin (lo, e.mods.play.liveX.load()); hi = juce::jmax (hi, e.mods.play.liveX.load()); }
        check (hi - lo > 0.4f, "an LFO moves the pad");
    }
    {
        // a layer turned off is silent, and stays off in a saved project
        SynsmithProcessor p; p.prepareToPlay (48000.0, 256);
        p.loadSound (library::names().indexOf ("Below The Floor"));
        auto v = layers::read (p.engine); for (auto& l : v.layers) layers::setMuted (l, true);
        play (p.engine, {}, 0, 0.5);
        const auto t = play (p.engine, { 40 }, 0.8, 1.0);
        juce::MemoryBlock m; p.getStateInformation (m); SynsmithProcessor q; q.setStateInformation (m.getData(), (int) m.getSize());
        check (t.loud < -80 && layers::muted (layers::read (q.engine).layers[0]), "layers turn off, and a project remembers it");
        for (auto& l : v.layers) layers::setMuted (l, false);
        layers::setSoloed (v.layers.back(), true); play (p.engine, {}, 0, 0.3); const auto one = play (p.engine, { 40 }, 0.8, 1.0);
        for (auto& l : v.layers) layers::setSoloed (l, false); layers::setMuted (v.layers.back(), true); play (p.engine, {}, 0, 0.3); const auto rest = play (p.engine, { 40 }, 0.8, 1.0);
        layers::setMuted (v.layers.back(), false); layers::setSoloed (v.layers[0], true); p.getStateInformation (m); q.setStateInformation (m.getData(), (int) m.getSize());
        const auto w = layers::read (q.engine); double apart = 0; for (size_t i = 0; i < one.l.size(); ++i) apart += std::abs (one.l[i] - rest.l[i]);
        check (one.loud > -60 && apart > 1.0 && layers::soloed (w.layers[0]) && layers::heard (w, 0) && ! layers::heard (w, 1), "solo leaves one layer, and a project remembers that too");
        p.setTempo (87); p.loadSound (3); check (std::abs (p.tempo() - 87.0) < 0.01, "a new sound comes in at the tempo you set");
        p.loadSound (library::initSound()); play (p.engine, {}, 0, 0.5); const auto saw = play (p.engine, { 57 }, 1.0, 1.0);
        // a plain saw at 220 Hz: harmonics fall as 1/n
        auto part = [&] (double f) { double a = 0, b = 0; for (int i = 24000; i < 24000 + 21818; ++i) { a += saw.l[(size_t) i] * std::cos (2 * 3.14159265358979 * f * i / 48000); b += saw.l[(size_t) i] * std::sin (2 * 3.14159265358979 * f * i / 48000); } return std::sqrt (a * a + b * b); };
        const double h1 = part (220), h2 = part (440) / h1, h3 = part (660) / h1, h5 = part (1100) / h1; const auto iv = layers::read (p.engine);
        std::cout << "      init: harmonics " << h2 << " " << h3 << " " << h5 << std::endl;
        check (iv.layers.size() == 1 && iv.master.empty() && std::abs (h2 - 0.5) < 0.06 && std::abs (h3 - 0.333) < 0.05 && std::abs (h5 - 0.2) < 0.04, "Init is one plain saw with nothing on it");
    }
    {
        const auto c = library::envelopes (false), f = library::envelopes (true);
        rig::LayerBlock b;
        library::apply (b, c[4], false); library::apply (b, f[6], true);
        const auto x = library::read (b, false), y = library::read (b, true);
        check (std::abs (x.d - c[4].d) < 1 && std::abs (y.a - f[6].a) < 1 && std::abs (y.amount - f[6].amount) < 0.5f, "envelopes go on and read back (" + juce::String ((int) c.size()) + " for loudness, " + juce::String ((int) f.size()) + " for the filter)");
        juce::StringArray wrong;
        for (auto& o : library::objects()) { rig::LayerBlock t; juce::StringArray pr; library::applyObject (t, o.name, &pr); wrong.addArray (pr); if (library::objectName (t) != o.name) wrong.add (juce::String (o.name) + " reads as " + library::objectName (t)); }
        check (wrong.isEmpty(), juce::String ((int) library::objects().size()) + " objects on the shelf, each itself " + wrong.joinIntoString ("; "));
        juce::String err; std::vector<float> d; for (int i = 0; i < 300; ++i) d.push_back (std::sin ((float) i / 300.0f * 6.283f) > 0.3f ? 0.9f : -0.4f);
        check (b.loadWave (rig::LayerBlock::drawnRef (d), err) && b.wave()->frames == 9, "a drawn wave becomes a table");
    }
    {
        // rhythm: a layer in step with the master beats as the master says; a sound from before the master section gets one
        SynsmithProcessor p; p.prepareToPlay (48000.0, 256); p.loadSound (library::names().indexOf ("Below The Floor"));
        auto v = layers::read (p.engine);
        const bool there = v.section != nullptr && std::find (v.master.begin(), v.master.end(), (rig::Block*) v.section) == v.master.end();
        using R = rig::RhythmIds; using LB = rig::LayerBlock;
        for (auto& l : v.layers) { l.source->set (LB::pRhythm + R::On, 1); l.source->set (LB::pRhythm + R::Mode, 1); l.source->set (LB::pRhythm + R::From, 5); l.source->set (LB::pAAtk, 1); l.source->set (LB::pADec, 60); l.source->set (LB::pASus, 0); l.source->set (LB::pARel, 20); }
        for (auto& x : library::rhythms()) if (x.name == "Four to the floor") library::apply (*v.section, rig::MasterBlock::pRhythm, x);
        play (p.engine, {}, 0, 0.3);
        const auto t = play (p.engine, { 40 }, 2.0, 2.1);
        auto part = [&] (double a, double b) { double s = 0; for (int i = (int) (a * 48000); i < (int) (b * 48000); ++i) s += t.l[(size_t) i] * t.l[(size_t) i]; return std::sqrt (s / ((b - a) * 48000)); };
        const double bpm = p.engine.mods.bpm.load(), beat = 60.0 / bpm;
        const bool beats = part (0, 0.1) > 0.01 && part (beat, beat + 0.1) > 0.3 * part (0, 0.1) && part (beat * 0.7, beat * 0.95) < 0.1 * part (0, 0.1);
        rig::Engine old; fresh (old); auto c = library::build (old, 0); for (size_t i = 0; i < c->nodes.size(); ++i) if (auto* b = dynamic_cast<rig::Block*> (c->nodes[i].get()); b != nullptr && b->getType() == rig::NodeType::Master) { c->nodes.erase (c->nodes.begin() + (int) i); break; }
        old.installRig (std::move (c), "old", [] {}); const bool without = layers::read (old).section == nullptr; layers::ensureMaster (old);
        check (there && beats && without && layers::read (old).section != nullptr, "layers beat in step with the master, and an older sound gets a master section");
        juce::StringArray wrong; for (auto& x : library::rhythms()) { LB b; library::apply (b, LB::pRhythm, x); const auto y = library::readRhythm (b, LB::pRhythm); if (y.rate != x.rate || y.strike != x.strike || juce::StringArray::fromTokens (y.steps, " ", "").size() != juce::StringArray::fromTokens (x.steps, " ", "").size()) wrong.add (x.name); }
        check (wrong.isEmpty(), juce::String ((int) library::rhythms().size()) + " rhythms on the shelf, each reads back " + wrong.joinIntoString (", "));
    }
    wordChecks (12);
    bestChecks();
    diceChecks (8);
    handTests (check);
    std::cout << good << " passed, " << bad << " failed" << std::endl;
    return bad == 0 ? 0 : 1;
}
