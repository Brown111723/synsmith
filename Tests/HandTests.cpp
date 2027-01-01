// Synsmith played by a guitar, and families of sounds that grow from one.
#include "../Source/Synsmith.h"
#include "../Source/Library.h"
#include "../Source/SynsmithLayers.h"
#include "../Source/SynsmithMatch.h"
#include <iostream>

using namespace ts;

namespace
{
struct Guitar : rig::kin::Member
{
    Guitar() : Member ({ "Everything", "Before the amp" }) { setTrack ("Guitar"); }
    juce::String kinName() const override { return "Guitar: clean"; } juce::ValueTree kinSound() override { return {}; } bool kinPlaysOnly() const override { return true; }
    void play (const float* x, int n) { publish (0, x, x, n); publish (1, x, x, n); }
};
/** Plucks: a string with a pick at the front of it. bendTo in semitones, from 0.25 s to 0.5 s after the strike. */
struct Pluck { double at; float midi, hard, ring; float bendTo = 0; };
std::vector<float> strum (const std::vector<Pluck>& p, double seconds)
{
    std::vector<float> v ((size_t) (48000 * seconds), 0.0f); juce::Random r (5);
    for (size_t k = 0; k < p.size(); ++k)
    {
        const auto& n = p[k]; const size_t a = (size_t) (n.at * 48000), z = k + 1 < p.size() ? (size_t) (p[k + 1].at * 48000) : v.size(); double ph = 0;
        for (size_t i = a; i < z; ++i)
        {
            const float t = (float) (i - a) / 48000.0f, b = n.bendTo * juce::jlimit (0.0f, 1.0f, (t - 0.25f) / 0.25f); ph += 440.0 * std::exp2 ((n.midi + b - 69.0) / 12.0) / 48000.0; float y = 0;
            for (int h = 1; h < 12; ++h) y += std::sin (6.2831853f * (float) (ph * h) + (float) h) / (float) h * std::exp (-t * (float) h * (0.35f + 0.5f / n.ring)) * std::sin (0.55f * (float) h);
            y += (r.nextFloat() - 0.5f) * 0.9f * std::exp (-t / 0.004f); v[i] += y * 0.45f * n.hard * std::exp (-t / n.ring) * juce::jmin (1.0f, t / 0.0008f) * juce::jmin (1.0f, (float) (z - i) / 200.0f);
        }
    }
    return v;
}
struct Head : juce::AudioPlayHead { PositionInfo info; juce::Optional<PositionInfo> getPosition() const override { return info; } };
}

void handTests (std::function<void (bool, const juce::String&)> check)
{
    const std::vector<Pluck> riff { { 0.5, 38, 1.0f, 1.2f }, { 1.6, 38, 0.35f, 0.035f }, { 1.85, 38, 0.35f, 0.035f }, { 2.1, 41, 0.9f, 0.8f }, { 2.9, 57, 0.8f, 1.5f, 2.0f }, { 4.1, 50, 0.25f, 0.9f }, { 4.9, 45, 1.0f, 1.0f } };
    Guitar g; const auto x = strum (riff, 7.0);
    {
        Hand h; h.prepare (48000, 256); h.listenTo (g.kinRef (1)); struct Ev { double at; int note, vel; bool on; }; std::vector<Ev> ev; float most = 0, mutedBend = 0; bool mute1 = false, mute0 = false; juce::AudioBuffer<float> b (2, 256); double took = 0;
        for (size_t at = 0; at + 256 <= x.size(); at += 256)
        {
            g.play (x.data() + at, 256); juce::MidiBuffer m; b.clear(); const double t = (double) at / 48000; const auto t0 = juce::Time::getMillisecondCounterHiRes(); h.before (m, 256, t * 2, 120); h.after (b, 256); took += juce::Time::getMillisecondCounterHiRes() - t0;
            for (const auto e : m) { const auto q = e.getMessage(); ev.push_back ({ t + e.samplePosition / 48000.0, q.getNoteNumber(), q.getVelocity(), q.isNoteOn() }); }
            if (t > 3.45 && t < 4.0) most = juce::jmax (most, h.bendNow()); if (t > 0.6 && t < 1.5) mutedBend = juce::jmax (mutedBend, std::abs (h.bendNow())); if (t > 1.75 && t < 1.84) mute1 = mute1 || h.muted.load(); if (t > 0.6 && t < 1.5) mute0 = mute0 || h.muted.load();
        }
        std::vector<Ev> ons; for (auto& e : ev) if (e.on) ons.push_back (e); juce::String said; bool right = ons.size() == riff.size(); double latest = 0; for (size_t i = 0; i < ons.size(); ++i) { said << ons[i].note << "/" << ons[i].vel << "@" << juce::String (ons[i].at, 2) << " "; if (i < riff.size()) { right = right && ons[i].note == (int) riff[i].midi; latest = juce::jmax (latest, ons[i].at - riff[i].at); } }
        check (right && latest < 0.06, "hand: every note of a riff in drop D, once each, at the right pitch, " + juce::String (latest * 1000, 0) + " ms late at most (" + said.trim() + ")");
        check (ons.size() == riff.size() && ons[0].vel > 110 && ons[1].vel < 95 && ons[5].vel < ons[6].vel - 25, "hand: harder is louder");
        double on1 = 0, off1 = 9; for (auto& e : ev) { if (e.on && std::abs (e.at - 1.6) < 0.1) on1 = e.at; if (! e.on && on1 > 0 && e.at > on1 + 0.002 && off1 == 9) off1 = e.at; } check (mute1 && ! mute0 && off1 - on1 < 0.2 && off1 - on1 > 0.04, "hand: a palm mute is short (" + juce::String ((off1 - on1) * 1000, 0) + " ms), a ringing note isn't taken for one");
        check (most > 1.8f && most < 2.2f && mutedBend < 0.3f, "hand: a whole-tone bend bends it " + juce::String (most, 2) + " semitones, and a straight note stays straight");
        const auto kept = h.kept(); check (kept.size() == riff.size() && std::abs (kept[3].on - 4.2) < 0.2 && kept[0].off > 2.5 && kept[0].off < 3.4, "hand: what was played is kept, in beats (" + juce::String ((int) kept.size()) + " notes)"); std::cout << "      hand: " << juce::String (took / 70.0, 2) << " % of a core" << std::endl;
        // only the rhythm, over held keys
        h.prepare (48000, 256); h.listen = Hand::Rhythm; juce::StringArray chord; juce::String when; int strikes = 0; for (size_t at = 0; at + 256 <= x.size(); at += 256) { g.play (x.data() + at, 256); juce::MidiBuffer m; if (at == 0) for (int k : { 50, 53, 57 }) m.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) 90), 0); h.before (m, 256, -1, 120); int n = 0; for (const auto e : m) if (e.getMessage().isNoteOn()) { ++n; chord.addIfNotAlreadyThere (juce::String (e.getMessage().getNoteNumber())); } strikes += n == 3; if (n == 3) when << juce::String ((double) at / 48000, 2) << " "; }
        check (strikes == (int) riff.size() && chord.size() == 3, "hand: only the rhythm: " + juce::String (strikes) + " strikes of the chord that is held (" + when + ")");
    }
    {
        // the whole instrument: it sounds, saves, and is silent when nobody plays
        SynsmithProcessor p; p.loadSound (juce::jmax (0, SynsmithProcessor::sounds().indexOf ("Downward Pull"))); p.hand.listenTo (g.kinRef (1)); p.hand.octave = 1; Head head; head.info.setIsPlaying (true); head.info.setBpm (120.0); p.setPlayHead (&head); p.setPlayConfigDetails (0, 2, 48000, 256); p.prepareToPlay (48000, 256); juce::AudioBuffer<float> b (2, 256); double quiet = 0, loud = 0; bool finite = true;
        for (size_t at = 0; at + 256 <= x.size(); at += 256) { g.play (x.data() + at, 256); b.clear(); juce::MidiBuffer m; head.info.setPpqPosition ((double) at / 24000); p.processBlock (b, m); const float k = b.getMagnitude (0, 256); finite = finite && std::isfinite (k); if (at < 20000) quiet = juce::jmax (quiet, (double) k); else loud = juce::jmax (loud, (double) k); }
        juce::MemoryBlock mb; p.getStateInformation (mb); SynsmithProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize()); check (finite && quiet < 0.001 && loud > 0.02 && loud < 2, "hand: a guitar plays Synsmith (" + juce::String (juce::Decibels::gainToDecibels (loud), 1) + " dB)"); check (q.hand.ear.hears() == g.kinRef (1) && q.hand.octave.load() == 1, "hand: who plays it is saved with it"); p.setPlayHead (nullptr);
    }
    {
        // a family
        using namespace rig::kin; SynsmithProcessor pad, bass, machine; pad.setTrack ("Pad"); bass.setTrack ("Bass"); machine.setTrack ("Synth 3"); machine.setRole ("Machine"); pad.loadSound (juce::jmax (0, SynsmithProcessor::sounds().indexOf ("Viva Emptiness"))); bass.loadSound (20); machine.loadSound (30);
        check (roleOf (pad) == "Pad" && roleOf (bass) == "Bass" && roleOf (machine) == "Machine" && inRole ("Bass", &pad) == &bass && inRole ("Drums", &pad) == nullptr, "family: who plays what");
        const auto before = bass.soundName(), padWas = pad.soundName(); juce::String problem; const auto t0 = juce::Time::getMillisecondCounterHiRes(); auto made = grow (pad, {}, 0.3f, &problem); const double took = (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001;
        check (made.size() == 2 && bass.soundName() == "Bass from Viva Emptiness" && machine.soundName().endsWith ("from Viva Emptiness") && pad.soundName() == padWas && problem.contains ("drums"), "family: a bass and a machine grow from a pad, in " + juce::String (took, 1) + " s (" + made.joinIntoString (", ") + "; " + problem + ")");
        bass.familyLock = true; const auto was = bass.engine.getState (false).toXmlString(); grow (pad, {}, 0.8f); check (bass.engine.getState (false).toXmlString() == was, "family: a locked one stays"); juce::MemoryBlock mb; bass.getStateInformation (mb); SynsmithProcessor c; c.setStateInformation (mb.getData(), (int) mb.getSize()); check (c.familyLock.load() && c.role() == "Bass", "family: lock and part are saved");
        // a program that can add tracks
        std::unique_ptr<SynsmithProcessor> extra; int steps = 0; stage().begin = [&] (const juce::String&) { ++steps; }; stage().end = [&] { ++steps; }; stage().add = [&] (const juce::String& r) -> Member* { if (r == "Drums") return nullptr; extra = std::make_unique<SynsmithProcessor>(); extra->setTrack (r); return extra.get(); }; { SynsmithProcessor only; only.setTrack ("Keys"); only.setRole ("Bass"); pad.setRole ("Bass"); machine.setRole ("Bass"); c.setRole ("Bass"); made = grow (only, { "Machine" }, 0.5f); } stage() = {}; check (made.size() == 1 && extra != nullptr && steps == 2, "family: a track that is missing is added (" + made.joinIntoString (", ") + ")");
    }
}
