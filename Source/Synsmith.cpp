#include "Synsmith.h"

namespace ts
{
SynsmithProcessor::SynsmithProcessor() : RigsmithProcessor (true)
{
    addParameter (sound = new juce::AudioParameterChoice (juce::ParameterID { "sound", 1 }, "Sound", sounds(), 0));
    sound->addListener (&soundListener);
}

SynsmithProcessor::~SynsmithProcessor()
{
    alive->store (false);
    sound->removeListener (&soundListener);
}

juce::StringArray SynsmithProcessor::sounds() { return rig::Engine::getKeysPatchNames(); }

int SynsmithProcessor::soundFor (const juce::String& hint)
{
    const auto h = hint.toLowerCase();
    auto idx = [] (const char* name) { return juce::jmax (0, sounds().indexOf (name)); };
    if (h.contains ("sub")) return idx ("Cinematic Sub");
    if (h.contains ("bass")) return idx ("Bass");
    if (h.contains ("choir") || h.contains ("vox")) return idx ("Ethereal Choir");
    if (h.contains ("atmos") || h.contains ("texture") || h.contains ("ambient")) return idx ("Glass Grains");
    if (h.contains ("pad")) return idx ("Pad");
    if (h.contains ("string")) return idx ("Cinematic Strings");
    if (h.contains ("brass") || h.contains ("horn")) return idx ("Cinematic Brass");
    if (h.contains ("guitar")) return idx ("Clean Electric Guitar");
    if (h.contains ("lead") || h.contains ("synth")) return idx ("Lead");
    if (h.contains ("pluck") || h.contains ("arp")) return idx ("Pluck");
    if (h.contains ("bell")) return idx ("Bell Layers");
    if (h.contains ("organ")) return idx ("Organ");
    if (h.contains ("rhodes") || h.contains ("electric piano") || h.contains ("ep")) return idx ("Electric Piano");
    if (h.contains ("impact") || h.contains ("hit")) return idx ("Massive Impact");
    return idx ("Piano");
}

void SynsmithProcessor::loadSound (int index)
{
    index = juce::jlimit (0, sounds().size() - 1, index);
    engine.loadKeysPatch (index);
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
    // a project from before Synsmith 2: its sound, as the patch of the same name
    if (auto x = getXmlFromBinary (data, size); x != nullptr && x->hasTagName ("KEYSMITH"))
    {
        static const juce::StringArray old { "Piano", "Electric Piano", "Organ", "Pad", "Strings", "Lead", "Pluck", "Bass" };
        const int was = juce::roundToInt (x->getDoubleAttribute ("sound", 0.0) * (old.size() - 1));
        loadSound (juce::jmax (0, sounds().indexOf (old[juce::jlimit (0, old.size() - 1, was)])));
        return;
    }
    RigsmithProcessor::setStateInformation (data, size);
}

bool SynsmithProcessor::matches (int patch, const Filter& f)
{
    const auto& all = rig::Engine::getKeysPresets();
    if (! juce::isPositiveAndBelow (patch, (int) all.size())) return false;
    const auto& p = all[(size_t) patch];
    if (f.category.isNotEmpty() && p.category != f.category) return false;
    if (f.config.isNotEmpty() && p.config != f.config) return false;
    if (f.favourites && ! favourites().contains (p.name)) return false;
    if (f.search.isNotEmpty())
    {
        bool hit = p.name.containsIgnoreCase (f.search) || p.description.containsIgnoreCase (f.search);
        for (auto& t : p.allTags()) hit = hit || t.equalsIgnoreCase (f.search);
        if (! hit) return false;
    }
    // tags: any of a group's, all of the groups chosen
    if (! f.tags.isEmpty())
    {
        const auto mine = p.allTags();
        for (auto& [group, tags] : rig::Engine::getKeysTagGroups())
        {
            bool asked = false, hit = false;
            for (auto& t : tags)
                if (f.tags.contains (t)) { asked = true; hit = hit || mine.contains (t); }
            if (asked && ! hit) return false;
        }
    }
    return true;
}

std::vector<int> SynsmithProcessor::filtered() const
{
    std::vector<int> out;
    const int n = (int) rig::Engine::getKeysPresets().size();
    for (int i = 0; i < n; ++i) if (matches (i, filter)) out.push_back (i);
    return out;
}

static juce::File favouritesFile()
{
    // one list for Synsmith on its own and inside Tracksmith; Keysmith's list, if there is one, carries over
    const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    const auto f = data.getChildFile ("Synsmith").getChildFile ("Favourites.txt");
    if (! f.existsAsFile())
        if (const auto old = data.getChildFile ("Tracksmith").getChildFile ("Keysmith Favourites.txt"); old.existsAsFile())
        {
            f.getParentDirectory().createDirectory();
            old.copyFileTo (f);
        }
    return f;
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
