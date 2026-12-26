#pragma once

#include "PluginProcessor.h"   // Rigsmith

namespace ts
{
/** Synsmith: Rigsmith as an instrument. The same rig - splits, modulation, effects, scenes, dice - with
    MIDI in and Synth (wavetables) and Sampler (classic / stretch / granular) blocks in front instead of
    amps. Its "Sound" parameter picks a starting patch (Piano, Pad, Lead... as the tracks ask for). */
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
    /** Synsmith's own synth window when the app has installed one, else Rigsmith's rig view. */
    juce::AudioProcessorEditor* createEditor() override;
    static std::function<juce::AudioProcessorEditor* (SynsmithProcessor&)>& editorFactory();

    juce::AudioParameterChoice* sound = nullptr;
    /** The editor's locks: the parts the dice leave alone ("oscA", "filter", "fx:<id>"...). */
    juce::StringArray locks;
    /** The layer the editor (and the dice's panel keys) is on. */
    int selectedLayer = 0;
    /** Where the EASY page's morph puck is (0..1 each way). */
    float morphX = 0.5f, morphY = 0.5f;

    /** The browser's filter, which the dice follow: a category ("" = all), tags (any of a group's, all of the
        groups), an oscillator configuration, a name search, favourites only. */
    struct Filter
    {
        juce::String category, config, search;
        juce::StringArray tags;
        bool favourites = false;
        bool isEmpty() const { return category.isEmpty() && config.isEmpty() && search.isEmpty() && tags.isEmpty() && ! favourites; }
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

private:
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
