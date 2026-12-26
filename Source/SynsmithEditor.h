#pragma once

#include "Family/Theme.h"
#include "Synsmith.h"

namespace ts
{
/** Synsmith's own window: a synth, not a pedalboard. Up to four layers, each any kind of synthesis (the bar
    across SYNTH / EFFECTS / EASY picks the one you're editing). Five pages -
      EASY:    the morph pad (a corner per layer), eight macros, dice for everything;
      BROWSE:  the library (categories, search, tags, oscillator configurations, favourites); the dice follow it;
      SYNTH:   two wavetable oscillators (or the sampler), sub / noise, the filter, two envelopes and the
               voice, every knob showing the modulation on it (drag a source from the strip onto a knob);
      EFFECTS: the rig's effects as rack units (the same Rigsmith effects underneath);
      MOD:     every modulation in one list, and each source's own settings.
    Every panel and effect has a dice (roll just that) and a lock (the dice leave it alone); the dice in
    the header rolls everything unlocked. Tuning is never rolled. */
class SynsmithEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer, private rig::Engine::Listener
{
public:
    explicit SynsmithEditor (SynsmithProcessor&);
    ~SynsmithEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    SynsmithProcessor& proc;
    rig::Engine& engine() { return proc.engine; }
    /** The block that plays the notes: the selected layer's (a Synth, a Synth Engine or a Sampler). */
    rig::Block* source();
    rig::SynthBlock* synth() { return dynamic_cast<rig::SynthBlock*> (source()); }
    rig::SamplerBlock* sampler() { return dynamic_cast<rig::SamplerBlock*> (source()); }
    /** The rig's effects, in order (everything on the main chain that doesn't play notes). */
    std::vector<rig::Block*> effects();
    void rebuild();          // the graph changed: new knobs
    void showPage (int);
    /** The dice: one panel ("oscA", "oscB", "filter", "amp", "env2", "master", "fx:<id>"), or everything unlocked. */
    void rollPanel (const juce::String& key);
    void rollAll();
    bool isLocked (const juce::String& key) const { return proc.locks.contains (key); }
    void toggleLock (const juce::String& key) { if (isLocked (key)) proc.locks.removeString (key); else proc.locks.add (key); repaint(); }

    class Knob;
    class Page;
    class SynthPage;
    class FxPage;
    class ModPage;
    class SourceChip;
    class PanelTools;
    class EnvGraph;
    class FilterGraph;
    class OscPanel;
    class BrowsePage;
    class EasyPage;
    class LayerBar;
    static constexpr int numPages = 5;   // SYNTH, EFFECTS, MOD, BROWSE, EASY
    /** Edit layer i (SYNTH and the layer's effects follow it). */
    void selectLayer (int);
    /** Roll one layer: its sound and its own effects (its locks kept). */
    void rollLayer (int);
    void repaintLayers();
    /** The next or previous patch in the browser's filter (or the whole library). */
    void step (int delta);

private:
    void timerCallback() override;
    int page = 0;
    juce::String signature;
    bool stale = false;   // a block is going: every page is hidden until it is rebuilt
    void nodeWillBeDeleted (rig::Node&) override;
    void graphChanged() override { stale = true; }
    juce::ComboBox soundBox;
    std::array<juce::TextButton, numPages> tabs;
    juce::TextButton prevBtn { juce::String::fromUTF8 ("\xe2\x80\xb9") }, nextBtn { juce::String::fromUTF8 ("\xe2\x80\xba") };
    juce::Rectangle<int> diceNote;
    IconButton randomBtn { "Roll", icons::dice() };
    std::unique_ptr<Page> pages[numPages];
    std::unique_ptr<LayerBar> layerBar;
    int barTicks = 0;
    void rollLayerKeys (int layer, juce::Random&);
    juce::Rectangle<int> headerArea;
    juce::String graphSignature();
};

/** Picks the editor for a SynsmithProcessor (the app installs it; the engine tests have none). */
void installSynsmithEditor();

} // namespace ts
