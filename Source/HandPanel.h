#pragma once

#include "Ui.h"

namespace ts::ui
{
/** "Played by": which track's hands play this Synsmith, what they are doing, and what each of them moves (Hand.h). */
class HandPanel : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    explicit HandPanel (SynsmithEditor&);
    std::function<void()> onClose;
    static constexpr int W = 620, H = 476;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { sliding = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override;
    /** The tracks there are, to choose from. */
    static void chooseTrack (SynsmithEditor&, juce::Component& at, juce::Rectangle<int> area, std::function<void()> then);

private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<float> shut() const, who() const, lane (int) const, row (int) const, bar (int) const, mode (int) const, oct (int) const, keep() const;
    std::atomic<float>& value (int) const;
    SynsmithEditor& ed; Hand& hand; int sliding = -1; juce::String said;
};
} // namespace ts::ui
