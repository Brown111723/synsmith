#pragma once

#include "Ui.h"

namespace ts::ui
{
/** "New object": hit a real thing (caught from another track, or a recording), see how it rings, and play it as an object on a
    layer: struck, bowed, blown, scraped or by a guitar; bigger, longer, in tune; kept under a name. */
class ObjectPanel : public juce::Component, public juce::TooltipClient, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit ObjectPanel (SynsmithEditor&);
    ~ObjectPanel() override;
    std::function<void()> onClose;
    static constexpr int W = 640, H = 480;
    /** Makes it from a recording. False if nothing in it rings (the panel says so). */
    bool use (const juce::File&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    juce::String getTooltip() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& f, int, int) override { if (f.size() > 0) use (juce::File (f[0])); }

private:
    void timerCallback() override;
    bool heard (const std::vector<float>&, double rate, const juce::String& name);
    void tryIt(); void choose(); void catchOne(); void keepIt();
    rig::LayerBlock* layer() const;
    juce::Rectangle<float> shut() const, button (int) const, pic (int) const, way (int) const, bar (int) const, keep() const;
    SynsmithEditor& ed; int index; juce::TextEditor name; std::vector<float> shape; double seconds = 0; juce::String said; int sliding = -1; std::unique_ptr<juce::FileChooser> chooser; Catcher::State was = Catcher::Idle;
};
} // namespace ts::ui
