#pragma once

#include "Ui.h"
#include "Family/FamilyPanel.h"
#include "HandPanel.h"
#include "ObjectPanel.h"

namespace ts
{
/** Synsmith's window, drawn at 1280 x 880 and scaled to fit. The four layers run across the top of every page but
    BROWSE; under them:
      Master      the pad that blends the layers (by hand or along a drawn path), eight macros, and the master
                  section: filter, rhythm, dirt, tape, glue, and how every layer is played;
      Sound       the selected layer in three columns - timbre, amplitude, frequency - and what belongs to it all;
      Modulation  everything that moves by itself, and what it moves;
      Effects     the layer's own chain and the master chain.
    Every part has a dice (roll just that) and a lock (no dice touches it). */
class SynsmithEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer, private rig::Engine::Listener
{
public:
    explicit SynsmithEditor (SynsmithProcessor&);
    ~SynsmithEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    SynsmithProcessor& proc;
    rig::Engine& engine() { return proc.engine; }
    rig::LayerBlock* layer (int i = -1);          // the selected one
    int layerCount();
    void selectLayer (int);

    void changed() { engine().markDirty(); }
    void rebuild();
    enum PageId { Browse = 0, Play, Sound, Modulation, Effects, numPages };
    void showPage (int);
    int selectedSource = 9;                       // the movement the Modulation page is on
    void openMovement (int source) { selectedSource = source; showPage (Modulation); rebuild(); }

    /** amount: 0 a nudge, 1 anything (SynsmithDice.h). */
    /** Puts a recording on a layer (message thread), and says so if it can't be read. */
    void useSample (int layer, const juce::String& path);
    void roll (const juce::String& key, float amount = 1.0f);
    void rollAll (float amount = 1.0f);
    /** Match (SynsmithMatch.h): to "open:<id>", "sound:<patch>" or "kept:<name>". */
    void matchWith (const juce::String& to, float amount);
    juce::String matchName (const juce::String& to) const;
    void keepForMatching();
    /** Match for a whole song. */
    void showFamily (bool);
    std::unique_ptr<ui::FamilyPanel> familyPanel;
    /** Played by a guitar; an object of your own. One of the three at a time. */
    void showHand (bool); void showObject (bool); void closePanels();
    std::unique_ptr<ui::HandPanel> handPanel; std::unique_ptr<ui::ObjectPanel> objectPanel;
    bool isLocked (const juce::String& key) const { return proc.locks.contains (key); }
    void toggleLock (const juce::String& key) { if (isLocked (key)) proc.locks.removeString (key); else proc.locks.add (key); repaint(); content.repaint(); }

    void openShelf (std::unique_ptr<ui::Shelf>, juce::Rectangle<int> area);
    void closeShelf();
    bool shelfOpen() const { return shelf != nullptr; }
    void step (int delta);
    void load (int patch);
    static constexpr int W = 1280, H = 880;

private:
    struct Content : juce::Component { explicit Content (SynsmithEditor& e) : ed (e) {} void paint (juce::Graphics&) override; SynsmithEditor& ed; } content;
    struct Strip;
    struct Veil : juce::Component { std::function<void()> onClick; void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); } } veil;
    void timerCallback() override;
    void nodeWillBeDeleted (rig::Node&) override;
    void graphChanged() override { stale = true; }
    juce::String signature() const;
    int page = Play;
    bool stale = false;
    juce::String sig;
    std::unique_ptr<ui::Page> pages[numPages];
    std::unique_ptr<Strip> strip;
    ui::Press prev { juce::String::fromUTF8 ("\xe2\x80\xb9") }, next { juce::String::fromUTF8 ("\xe2\x80\xba") }, name { "", true };
    /** A page's tab. Hold a dragged movement over it and the page comes up, so it can be dropped on a knob there. */
    struct Tab : ui::Press, juce::DragAndDropTarget, private juce::Timer
    {
        using ui::Press::Press;
        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("modsrc:"); }
        void itemDragEnter (const SourceDetails&) override { startTimer (260); }
        void itemDragExit (const SourceDetails&) override { stopTimer(); }
        void itemDropped (const SourceDetails&) override { stopTimer(); }
        void timerCallback() override { stopTimer(); if (onClick) onClick(); }
    };
    juce::OwnedArray<Tab> tabs;
    std::unique_ptr<ui::Tools> everything;
    ui::MatchButton matcher { *this };
    ui::BestOf bestOf;
    std::unique_ptr<ui::Shelf> shelf;
    /** Help, when it is on. */
    struct Tips : juce::TooltipWindow { using juce::TooltipWindow::TooltipWindow; juce::String getTipFor (juce::Component& c) override { return SynsmithProcessor::tipsOn() ? juce::TooltipWindow::getTipFor (c) : juce::String(); } } tips { this, 600 };
    /** The tempo: drag it, or double-click and type. In a song it is the song's. */
    struct Tempo : juce::Component, juce::SettableTooltipClient
    {
        explicit Tempo (SynsmithEditor& e) : ed (e) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
        SynsmithEditor& ed; double start = 120, shown = 0; std::unique_ptr<juce::TextEditor> box;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override { start = ed.proc.tempo(); }
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { if (! ed.proc.hasHostTempo()) ed.proc.setTempo (std::round (ed.proc.tempo()) + (w.deltaY > 0 ? 1 : -1)); repaint(); }
    } tempo { *this };
    ui::Press tap { "Tap" }, helpBtn { "?" };
    std::vector<double> taps;
    void parentHierarchyChanged() override;
};

/** Picks the editor for a SynsmithProcessor (the app installs it; the engine tests have none). */
void installSynsmithEditor();
} // namespace ts
