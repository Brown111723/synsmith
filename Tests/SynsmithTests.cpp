// Synsmith's checks: every sound builds as written, plays, sits level with the others, and dies away; the dice, the
// locks, undo, saving. Also: --trim (rewrites Source/LibraryTrims.inc), --list, --render <dir> [names...], --rolls <dir> <n>.
#include "../Source/Library.h"
#include "../Source/Preview.h"
#include "../Source/Synsmith.h"
#include "../Source/SynsmithDice.h"
#include "../Source/SynsmithLayers.h"
#include <chrono>
#include <iostream>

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

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::StringArray args (argv + 1, argc - 1);
    const auto& all = library::patches();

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
    std::cout << good << " passed, " << bad << " failed" << std::endl;
    return bad == 0 ? 0 : 1;
}
