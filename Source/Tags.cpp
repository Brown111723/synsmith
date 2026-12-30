#include "Library.h"

// The words the sounds are found by, sorted: a few groups of plain words the browser shows. The sounds are tagged with a great
// many more (kept: a search finds them), so each word here also stands for the ones that mean much the same.
namespace ts::library
{
namespace
{
struct Word { const char* name; const char* also; };       // also: the sounds' own tags it stands for; "a+b" needs both
struct Group { const char* name; std::vector<Word> words; };

const std::vector<Group>& sorted()
{
    static const std::vector<Group> g {
        { "Genre", {
            { "industrial", "mechanical engine robotic grinding machine" }, { "cinematic", "orchestral epic noir" }, { "trailer", "cinematic+huge cinematic+impact cinematic+transition riser epic sting build whoosh" },
            { "doom", "slow+heavy slow+distorted heavy+low dread" }, { "horror", "eerie ghostly dread uneasy creak creaking scream screaming" }, { "ambient", "drone+soft pad+soft pad+slow airy space spacious cloud vapour distant" },
            { "electronic", "synth digital techno acid dance analog fm breakbeat" }, { "tribal", "ritual war medieval folk exotic military march" }, { "sacred", "choir organ" } } },
        { "Feel", {
            { "dark", "doom dread noir deep horror" }, { "aggressive", "screaming scream growl harsh hard punk wild fire" }, { "tense", "tension uneasy restless dissonant alarm pressure unstable" }, { "melancholy", "sad emotional nostalgic beautiful minor lonely" },
            { "lonely", "isolated distant desert sparse" }, { "huge", "vast big epic thick wide+heavy" }, { "eerie", "ghostly horror strange creaking creak" }, { "cold", "glass frozen grey" }, { "warm", "mellow round smooth hot" }, { "gentle", "soft delicate quiet fragile calm subtle light" } } },
        { "Movement", {
            { "rhythmic", "beat sequence pulse groove driving polyrhythm gated march swing" }, { "evolving", "morphing moving restless" }, { "glitching", "glitch stutter broken scatter flicker" }, { "slow", "long halftime" }, { "fast", "sharp rolling" },
            { "rising", "riser build building swell" }, { "falling", "sinking descending drop sliding slide" }, { "still", "drone sustained frozen hypnotic hum" } } },
        { "Texture", {
            { "distorted", "fuzz dirty dirt crushed gritty harsh overdriven" }, { "metallic", "metal clang rust bell ringing gong" }, { "organic", "wood stone tribal earth clay foley desert" }, { "glassy", "glass shimmer bright+cold" }, { "lo-fi", "lofi vintage tape old radio dust" },
            { "underwater", "sea water liquid muffled bubbling" }, { "breathy", "breath breathing wind airy air vocal" }, { "noisy", "noise buzzing rattling swarm static" }, { "clean", "pure simple dry+minimal sine" } } },
        { "Made of", { { "models", "" }, { "waves", "" }, { "mixed", "" }, { "samples", "" } } } };
    return g;
}

juce::StringArray raw (int i)
{
    auto t = juce::StringArray::fromTokens (patches()[(size_t) i].tags, ",", "");
    t.trim(); t.removeEmptyStrings();
    return t;
}
}

const std::vector<TagGroup>& tagGroups()
{
    static const std::vector<TagGroup> all = [] { std::vector<TagGroup> v; for (auto& g : sorted()) { TagGroup t; t.name = g.name; for (auto& w : g.words) t.tags.add (w.name); v.push_back (t); } return v; }();
    return all;
}

juce::StringArray tagsOf (int i)
{
    // the groups' words first, then the sound's own
    static const std::vector<juce::StringArray> all = []
    {
        std::vector<juce::StringArray> v;
        for (int k = 0; k < (int) patches().size(); ++k)
        {
            const auto own = raw (k); juce::StringArray out;
            for (auto& g : sorted()) for (auto& w : g.words)
            {
                bool is = own.contains (w.name);
                for (auto& s : juce::StringArray::fromTokens (w.also, " ", "")) { bool every = s.isNotEmpty(); for (auto& part : juce::StringArray::fromTokens (s, "+", "")) every = every && own.contains (part); is = is || every; }
                if (is) out.addIfNotAlreadyThere (w.name);
            }
            bool wave = false, object = false; for (auto* l : patches()[(size_t) k].layers) { const juce::String s (l); (s.contains ("object=") ? object : wave) = true; }
            out.add (wave && object ? "mixed" : object ? "models" : "waves");
            for (auto& t : own) out.addIfNotAlreadyThere (t);
            v.push_back (out);
        }
        return v;
    }();
    return juce::isPositiveAndBelow (i, (int) all.size()) ? all[(size_t) i] : juce::StringArray();
}

juce::String tagLine (int i)
{
    juce::StringArray s; const auto mine = tagsOf (i);
    for (auto& g : sorted()) if (juce::String (g.name) != "Made of") for (auto& w : g.words) if (mine.contains (w.name) && s.size() < 5) s.add (w.name);
    return s.joinIntoString (", ");
}
} // namespace ts::library
