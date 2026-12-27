#pragma once

#include "SynsmithEditor.h"

// Pieces the Sound page and the Master page share: rhythms, dirts, filters, and the light that turns a part on.
namespace ts::ui
{
/** A small round light: lit when its part is on. Click it. */
class Light : public juce::Component, public juce::SettableTooltipClient
{
public:
    Light (SynsmithEditor& e, juce::String what) : ed (e) { setTooltip (what); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    bool on() const { return knob.ok() && knob.block->getBase (knob.param) > 0.5f; }
    SynsmithEditor& ed;
    Knob knob;
    juce::Colour colour = wave;
    std::function<void()> onChange;
};

/** Sixteen steps: a bar for how hard, a number under it for its pitch. */
class StepGrid : public juce::Component, public juce::TooltipClient
{
public:
    StepGrid (SynsmithEditor& e, bool m) : ed (e), master (m) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { held = -1; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    SynsmithEditor& ed;
    bool master;
    std::function<void()> onEdit;

private:
    float barsH() const { return (float) getHeight() - 24.0f; }
    int column (float x) const { return juce::jlimit (0, 15, (int) (x / ((float) getWidth() / 16.0f))); }
    int held = -1, lastCol = -1; float lastV = 0, from = 0; bool pitch = false;
};

/** A layer's rhythm, or the master's. */
class RhythmPanel : public juce::Component
{
public:
    RhythmPanel (SynsmithEditor&, bool master);
    void build();
    void tick();
    void forget() { dials.clear(); light.knob = {}; }
    void paint (juce::Graphics&) override;
    void resized() override;
    /** The block the knobs are on, and where they start. */
    static std::pair<rig::Block*, int> mine (SynsmithEditor&, bool master);
    /** The block whose pattern is being played (itself, unless it follows another). */
    static std::pair<rig::Block*, int> played (SynsmithEditor&, bool master);

private:
    void words();
    void shelf();
    void menu();
    void followMenu();
    void rateMenu();
    void keepMine();
    SynsmithEditor& ed;
    bool master;
    Light light;
    StepGrid grid;
    Choose mode { { "Gate", "Strike" }, wave };
    Press from { "", true }, rate { "", true }, patterns { "Patterns", true }, more { "More", true };
    juce::OwnedArray<Press> followers;
    std::unique_ptr<Tools> tools;
    juce::OwnedArray<Dial> dials;
};

/** What a dirt does to a plain wave; click it for all of them. */
class DirtTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DirtTile (SynsmithEditor& e) : ed (e) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Which kind of dirt. On a layer it works on each note by itself, so chords stay clear"); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void set (Knob t, Knob d, juce::Colour c) { type = t; drive = d; colour = c; repaint(); }
    SynsmithEditor& ed;
    Knob type, drive;
    juce::Colour colour = wave;
    bool wide = false;
    juce::String diceKey;
    std::function<void()> onChange;
};

void drawDirt (juce::Graphics&, juce::Rectangle<float>, int type, float drive, juce::Colour);
void drawFilter (juce::Graphics&, juce::Rectangle<float>, int type, float resonance, juce::Colour);
/** How much a filter lets through at f, as a gain. */
float filterResponse (int type, float f, float cutoff, float res);
/** Puts a block back as it was when this was called. */
std::function<void()> putBackAs (SynsmithEditor&, rig::Block&);
/** A shelf over the page, near x. */
juce::Rectangle<int> shelfAt (int x, int width);
/** The shelf of filters, for a block's filter type. */
void openFilterShelf (SynsmithEditor&, Knob type, juce::Colour, int x, std::function<void()> done = {});
}
