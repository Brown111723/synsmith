#include "Synsmith.h"
#include "Library.h"
#include "SynsmithLayers.h"
#include "SynsmithMatch.h"
#include "Engine/Motion.h"
#include "Engine/Judge.h"
#include "SynsmithDice.h"

namespace ts
{
SynsmithProcessor::SynsmithProcessor() : RigsmithProcessor (true)
{
    engine.mods.notesDrive = true;
    hand.me = static_cast<rig::kin::Member*> (this); engine.onLook = [this] { hand.look(); catcher.ear.look (hand.me); };
    rig::MotionBlock::layersAround = true;
    addParameter (sound = new juce::AudioParameterChoice (juce::ParameterID { "sound", 1 }, "Sound", sounds(), 0));
    sound->addListener (&soundListener);
    loadSound (0);
}

void SynsmithProcessor::tryOut (const std::vector<int>& keys, double seconds)
{
    for (size_t i = 0; i < 4; ++i) tryKeys[i] = i < keys.size() ? keys[i] : 0;
    trySeconds = seconds; tryNow = true;
}
void SynsmithProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)
{
    // (tryLeft: samples until the keys are let go; they were put down at the start of a block)
    const bool fresh = tryNow.exchange (false);
    if (fresh || (tryLeft > 0 && (tryLeft -= b.getNumSamples()) <= 0))
    {
        for (auto& k : trying) if (k > 0) { m.addEvent (juce::MidiMessage::noteOff (1, k), 0); k = 0; }
        tryLeft = 0;
    }
    if (fresh)
    {
        bool song = false; if (auto* h = getPlayHead()) if (const auto at = h->getPosition()) song = at->getIsPlaying();
        if (! song) { for (size_t i = 0; i < 4; ++i) if ((trying[i] = tryKeys[i].load()) > 0) m.addEvent (juce::MidiMessage::noteOn (1, trying[i], (juce::uint8) 100), 1); tryLeft = (int) (trySeconds.load() * getSampleRate()); }
    }
    const int n = b.getNumSamples(); double ppq = -1, bpm = tempo(); if (auto* h = getPlayHead()) if (const auto at = h->getPosition(); at && at->getIsPlaying()) { ppq = at->getPpqPosition().orFallback (-1.0); bpm = at->getBpm().orFallback (bpm); }
    catcher.process (n); const bool played = hand.before (m, n, ppq, bpm); engine.handBend.store (hand.bendNow(), std::memory_order_relaxed);
    RigsmithProcessor::processBlock (b, m);
    if (played) hand.after (b, n);
}
void SynsmithProcessor::prepareToPlay (double sr, int block) { RigsmithProcessor::prepareToPlay (sr, block); hand.prepare (sr, block); catcher.prepare (sr, block); }
void SynsmithProcessor::saveMore (juce::ValueTree& v) { hand.save (v); }
void SynsmithProcessor::loadMore (const juce::ValueTree& v) { hand.load (v); }
std::function<bool (SynsmithProcessor&, const std::vector<Hand::Kept>&)>& SynsmithProcessor::onKeepClip() { static std::function<bool (SynsmithProcessor&, const std::vector<Hand::Kept>&)> f; return f; }

juce::ValueTree SynsmithProcessor::kinSound() { return match::of (*this).state; }
juce::String SynsmithProcessor::kinGuess() const
{
    auto c = filter.category; if (c.isEmpty()) if (const int i = sounds().indexOf (soundName()); i >= 0) c = library::patches()[(size_t) i].category;
    if (c.isEmpty()) c = soundName().toLowerCase().contains ("bass") ? "Bass" : "Dark";
    return c.startsWith ("Bass") ? "Bass" : c.startsWith ("Loops") || c.startsWith ("Rhythmic") ? "Machine" : "Pad";
}
bool SynsmithProcessor::kinGrow (const juce::ValueTree& from, const juce::String& name, const juce::String& role, float amount)
{
    // the kind that plays that part, made of the other; a few, and the best of them
    const juce::ScopedValueSetter<Filter> kind (filter, { role == "Bass" ? "Bass and weight" : role == "Machine" ? "Rhythmic machines" : "Dark pads", {}, {}, false }); const juce::ScopedValueSetter<bool> follow (diceFollowsFilter, true);
    rig::Engine::UndoGroup group (engine); auto& rng = juce::Random::getSystemRandom(); juce::ValueTree best; float top = -1.0e9f;
    for (int go = 0; go < 2; ++go)
    {
        if (! match::make (*this, { name, from }, rng, amount)) break;
        const float s = rig::judge::score (syndice::hear (*this), syndice::jobOf (*this)); if (s > top) { top = s; best = engine.getState (false); }
    }
    if (! best.isValid()) return false;
    engine.setState (best, false); engine.presetName = (role == "Machine" ? juce::String ("Machine") : role) + " from " + rig::kin::plainName (name); engine.notifyGraphChanged(); engine.markDirty(); return true;
}
juce::String SynsmithProcessor::soundName() const { return engine.presetName.isNotEmpty() ? engine.presetName : sound->getCurrentChoiceName(); }

SynsmithProcessor::~SynsmithProcessor()
{
    alive->store (false);
    sound->removeListener (&soundListener);
}

juce::StringArray SynsmithProcessor::sounds() { return library::names(); }

int SynsmithProcessor::soundFor (const juce::String& hint)
{
    const auto h = hint.toLowerCase();
    static const std::pair<const char*, const char*> guide[] {
        { "sub", "Below The Floor" }, { "bass", "Downward Pull" }, { "choir", "Frozen Choir" }, { "vox", "Cathedral Mouth" }, { "voice", "Cathedral Mouth" }, { "atmos", "Ash Field" },
        { "texture", "Rust Blooming" }, { "ambient", "Ash Field" }, { "drone", "Reactor Floor" }, { "pad", "Viva Emptiness" }, { "string", "Ghost Of A String Section" }, { "organ", "Hell Priest Organ" },
        { "lead", "Siren Of Rust" }, { "synth", "Fear The Sequence" }, { "pluck", "Pluck Of The Deep" }, { "arp", "Pluck Of The Deep" }, { "bell", "Bell That Forgets" }, { "key", "Piano Left Outside" },
        { "piano", "Piano Left Outside" }, { "impact", "The Door Of The Vault" }, { "hit", "The Door Of The Vault" }, { "riser", "Riser To Nowhere" }, { "seq", "Fear The Sequence" } };
    for (auto& [word, name] : guide) if (h.contains (word)) return juce::jmax (0, sounds().indexOf (name));
    return 0;
}

void SynsmithProcessor::loadSound (int index)
{
    index = juce::jlimit (0, sounds().size() - 1, index);
    const float bpm = engine.mods.bpm.load();      // (a sound comes in at the tempo you are at)
    library::load (engine, index);
    engine.mods.bpm = bpm;
    const juce::ScopedValueSetter<bool> guard (loading, true);
    if (sound->getIndex() != index) *sound = index;
}

void SynsmithProcessor::soundChanged()
{
    if (loading) return;
    const int index = sound->getIndex();
    if (juce::MessageManager::getInstance()->isThisTheMessageThread()) { loadSound (index); return; }
    juce::MessageManager::callAsync ([this, flag = alive, index] { if (flag->load()) loadSound (index); });
}

void SynsmithProcessor::setStateInformation (const void* data, int size)
{
    RigsmithProcessor::setStateInformation (data, size);
    // a project from the old engine has no layers to show: start it on a sound that does
    if (layers::read (engine).layers.empty()) loadSound (0);
    layers::ensureMaster (engine);
    // the host's Sound knob shows the one it brought back, if it is on the shelf
    if (const int i = sounds().indexOf (engine.presetName); i >= 0) { const juce::ScopedValueSetter<bool> guard (loading, true); if (sound->getIndex() != i) *sound = i; }
}

bool SynsmithProcessor::matches (int patch, const Filter& f)
{
    const auto& all = library::patches();
    if (! juce::isPositiveAndBelow (patch, (int) all.size())) return false;
    const auto& p = all[(size_t) patch];
    if (f.category.isNotEmpty() && f.category != p.category) return false;
    if (f.favourites && ! favourites().contains (p.name)) return false;
    const auto mine = library::tagsOf (patch);
    if (f.search.isNotEmpty())
        for (auto& word : juce::StringArray::fromTokens (f.search, " ", ""))
            if (word.isNotEmpty() && ! (juce::String (p.name) + " " + p.description + " " + p.category + " " + mine.joinIntoString (" ")).containsIgnoreCase (word)) return false;
    for (auto& t : f.tags) if (t != "samples" && ! mine.contains (t)) return false;
    return true;
}

std::vector<int> SynsmithProcessor::filtered() const
{
    std::vector<int> out;
    const int n = (int) library::patches().size();
    for (int i = 0; i < n; ++i) if (matches (i, filter)) out.push_back (i);
    return out;
}

static juce::File tipsFile() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Synsmith").getChildFile ("NoTips.txt"); }
static int tipsState = -1;
bool SynsmithProcessor::tipsOn() { if (tipsState < 0) tipsState = tipsFile().existsAsFile() ? 0 : 1; return tipsState == 1; }
void SynsmithProcessor::setTips (bool on) { tipsState = on ? 1 : 0; if (on) tipsFile().deleteFile(); else { tipsFile().getParentDirectory().createDirectory(); tipsFile().replaceWithText ("Help is off."); } }

static juce::File favouritesFile()
{
    const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    return data.getChildFile ("Synsmith").getChildFile ("Favourites.txt");
}

juce::StringArray& SynsmithProcessor::favourites()
{
    static juce::StringArray f = [] { juce::StringArray s; s.addLines (favouritesFile().loadFileAsString()); s.removeEmptyStrings(); return s; }();
    return f;
}

void SynsmithProcessor::setFavourite (const juce::String& name, bool on)
{
    auto& f = favourites();
    if (on) f.addIfNotAlreadyThere (name); else f.removeString (name);
    favouritesFile().getParentDirectory().createDirectory();
    favouritesFile().replaceWithText (f.joinIntoString ("\n"));
}

std::function<juce::AudioProcessorEditor* (SynsmithProcessor&)>& SynsmithProcessor::editorFactory()
{
    static std::function<juce::AudioProcessorEditor* (SynsmithProcessor&)> f;
    return f;
}

juce::AudioProcessorEditor* SynsmithProcessor::createEditor()
{
    if (auto& f = editorFactory()) if (auto* e = f (*this)) return e;
    return RigsmithProcessor::createEditor();
}

} // namespace ts
