#include "Synsmith.h"
#include "SynsmithEditor.h"

// Synsmith on its own (standalone app and VST3): the same synth Tracksmith builds in.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    ts::SynsmithProcessor::editorFactory() = [] (ts::SynsmithProcessor& p) -> juce::AudioProcessorEditor* { return new ts::SynsmithEditor (p); };
    return new ts::SynsmithProcessor();
}
