#pragma once

#include "PluginProcessor.h"   // Rigsmith
#include "Engine/Kin.h"
#include "Hand.h"

namespace ts
{
/** Synsmith: up to four layers, each one wave or one modelled object, then effects. Rigsmith's engine underneath
    (splits, modulation, effects, undo) with MIDI in. Its "Sound" parameter picks from the library (Library.h). */
class SynsmithProcessor : public RigsmithProcessor
{
public:
    SynsmithProcessor();
    ~SynsmithProcessor() override;

    /** The patches, by name (the Sound parameter's choices). */
    static juce::StringArray sounds();
    /** The patch that suits a track ("pad" -> Pad, "bass" -> Bass, "lead" -> Lead...). */
    static int soundFor (const juce::String& hint);
    /** Loads a patch by index (message thread). */
    void loadSound (int index);

    void setStateInformation (const void*, int) override;
    void prepareToPlay (double, int) override;
    void saveMore (juce::ValueTree&) override; void loadMore (const juce::ValueTree&) override;
    /** Played by a guitar (Hand.h). */
    Hand hand;
    /** For an object of your own: a hit, caught from another track. */
    Catcher catcher;
    /** "Keep as a clip": what the hands played, onto the track, if the program can. */
    static std::function<bool (SynsmithProcessor&, const std::vector<Hand::Kept>&)>& onKeepClip();
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using RigsmithProcessor::processBlock;
    /** Holds some keys for a while, so a new sound is heard (not over a song that is playing). */
    void tryOut (const std::vector<int>& keys, double seconds);
    /** Synsmith's own synth window when the app has installed one, else Rigsmith's rig view. */
    juce::AudioProcessorEditor* createEditor() override;
    static std::function<juce::AudioProcessorEditor* (SynsmithProcessor&)>& editorFactory();

    /** The track's name, when the host says, and the sound it is on. */
    juce::String kinName() const override { return (getTrack().isNotEmpty() ? getTrack() : "Synsmith " + juce::String (kinId)) + ": " + soundName(); }
    juce::ValueTree kinSound() override;
    juce::String kinGuess() const override;
    bool kinCanBe (const juce::String& role) const override { return role == "Pad" || role == "Bass" || role == "Machine"; }
    bool kinGrow (const juce::ValueTree& from, const juce::String& name, const juce::String& role, float amount) override;
    /** The sound's name: the shelf's, or what the dice or Match made ("New bass", "Bass from Viva Emptiness"). */
    juce::String soundName() const;
    /** What Match matches: "" nothing yet, "open:<id>", "sound:<patch>", "kept:<name>", or "self": this sound as it was when
        that was chosen (so another go starts from the same place). */
    juce::ValueTree matchSelf;

    juce::AudioParameterChoice* sound = nullptr;
    /** The editor's locks: the parts the dice leave alone ("timbre:0", "layer:2", "fx:<id>"...). */
    juce::StringArray locks;
    /** The layer the editor (and the dice's panel keys) is on. */
    int selectedLayer = 0;

    /** The browser's filter, which the dice follow: a category ("" = all), tags (all of them), a search, favourites only. */
    struct Filter
    {
        juce::String category, search;
        juce::StringArray tags;
        bool favourites = false;
        bool isEmpty() const { return category.isEmpty() && search.isEmpty() && tags.isEmpty() && ! favourites; }
    };
    Filter filter;
    /** The dice breed from the patches the filter lets through (true), or roll anything (false). */
    bool diceFollowsFilter = true;
    /** The patches the filter lets through, in library order. */
    std::vector<int> filtered() const;
    static bool matches (int patch, const Filter&);

    /** Favourite patches (by name), kept for every project in the app's settings folder. */
    static juce::StringArray& favourites();
    static void setFavourite (const juce::String& name, bool on);
    /** The tempo when no song gives one (the app on its own); sounds don't change it. */
    double tempo() const { const double h = engine.mods.hostBpm.load(); return h > 0.0 ? h : (double) engine.mods.bpm.load(); }
    bool hasHostTempo() const { return engine.mods.hostBpm.load() > 0.0; }
    void setTempo (double bpm) { engine.mods.bpm = (float) juce::jlimit (30.0, 300.0, bpm); engine.markDirty(); }
    /** Whether help shows when the mouse rests on something (kept for every project). */
    static bool tipsOn();
    static void setTips (bool);

private:
    std::array<std::atomic<int>, 4> tryKeys {}; std::array<int, 4> trying {}; std::atomic<bool> tryNow { false }; std::atomic<double> trySeconds { 3 }; int tryLeft = 0;
    struct SoundListener : juce::AudioProcessorParameter::Listener
    {
        explicit SoundListener (SynsmithProcessor& k) : owner (k) {}
        void parameterValueChanged (int, float) override { owner.soundChanged(); }
        void parameterGestureChanged (int, bool) override {}
        SynsmithProcessor& owner;
    } soundListener { *this };
    void soundChanged();
    bool loading = false;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};

} // namespace ts
