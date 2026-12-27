#pragma once

#include "Family/Theme.h"
#include "Synsmith.h"
#include "SynsmithLayers.h"
#include "Library.h"
#include "Preview.h"
#include "Engine/Modulation.h"
#include "Engine/Layer.h"

namespace ts
{
class SynsmithEditor;

/** Synsmith's own controls: flat, quiet, all in one hand. Every control works on a Block's knob (a layer's, an
    effect's, a movement's or the Play page's), so undo, modulation and saving come with it. */
namespace ui
{
const juce::Colour wave { 0xff5AA9E6 }, model { 0xffF2A05A }, well { 0xff0C0E11 }, chip { 0xff252A32 }, chipOn { 0xff3A414B }, soft { 0xffA3ABB5 }, plain { 0xffC3C9D1 }, track { 0xff2F353E };
inline juce::Colour of (const rig::LayerBlock* b) { return b != nullptr && b->isModel() ? model : wave; }

void card (juce::Graphics&, juce::Rectangle<float>, float radius = 10.0f, juce::Colour = col::card);
void label (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float size, bool bold, juce::Colour, juce::Justification = juce::Justification::centredLeft);
float widthOf (const juce::String&, float size, bool bold);

/** Synsmith's mark: a wave standing on end, so it reads as an S; blue at the top (waves), orange at the foot (objects). */
void drawIcon (juce::Graphics&, juce::Rectangle<float>);
/** A level (a peak, 1 = full) as a meter shows it: 0..1 over 54 dB. */
inline float meterOf (float peak) { return juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (peak, -60.0f) / 54.0f); }
/** What a knob does, in a line, for its tooltip (empty if its name says it all). */
juce::String helpFor (const rig::Block&, int param);

/** A block's knob, named so it survives the block going away (looked up each time, never held). */
struct Knob
{
    rig::Block* block = nullptr;
    int param = -1;
    bool ok() const { return block != nullptr && juce::isPositiveAndBelow (param, block->numParams()); }
    bool movable() const { return ok() && ! spec().isChoice() && ! spec().toggle; }
    const rig::ParamSpec& spec() const { return block->getSpecs()[(size_t) param]; }
    float p() const { return spec().toProportion (block->getBase (param)); }
    float live() const { return spec().toProportion (block->get (param)); }
    juce::String text() const { return block->formatValue (param, block->getBase (param)); }
    void setP (float v) const { block->set (param, spec().fromProportion (juce::jlimit (0.0f, 1.0f, v))); block->touched(); }
    void set (float v) const { block->set (param, v); block->touched(); }
};

/** Dragging any knob: up / right turns it up, Shift for fine (without it, pitches land on whole semitones), double-click for its default, a right-click menu with
    modulation, typing a value in; drop a movement on it to have it moved. */
class KnobView : public juce::Component, public juce::DragAndDropTarget, public juce::TooltipClient
{
public:
    KnobView (SynsmithEditor& e, Knob k) : ed (e), knob (k) {}
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    bool isInterestedInDragSource (const SourceDetails& d) override { return knob.movable() && d.description.toString().startsWith ("modsrc:"); }
    void itemDragEnter (const SourceDetails&) override { over = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { over = false; repaint(); }
    void itemDropped (const SourceDetails&) override;
    juce::String getTooltip() override;
    /** Shows a box to type the value into. */
    void type();
    SynsmithEditor& ed;
    Knob knob;
    juce::String tip;
    std::function<void()> onChange;

protected:
    bool dragging = false, over = false;
    float start = 0, moved = 0;
    bool fine = false, loose = false;
    bool semitones() const { return knob.ok() && knob.spec().unit == "st" && knob.spec().max - knob.spec().min >= 12.0f; }
    juce::Point<float> last;
    std::unique_ptr<juce::TextEditor> box;
};

/** A round knob: its ring, the reach of whatever moves it (a thin outer ring in the movement's colour), name and value. */
class Dial : public KnobView
{
public:
    Dial (SynsmithEditor& e, Knob k, juce::String n, juce::Colour c, float size = 48.0f, bool value = true) : KnobView (e, k), name (std::move (n)), colour (c), dia (size), showValue (value) {}
    void paint (juce::Graphics&) override;
    juce::String name;
    juce::Colour colour;
    float dia;
    bool showValue;
};

/** A letter and a value: "A 2.4 s". */
class Cell : public KnobView
{
public:
    Cell (SynsmithEditor& e, Knob k, juce::String n, juce::Colour c) : KnobView (e, k), name (std::move (n)), colour (c) {}
    void paint (juce::Graphics&) override;
    juce::String name;
    juce::Colour colour;
};

/** A flat button; with a chevron it opens something. */
class Press : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Press (juce::String t = {}, bool drops = false) : text (std::move (t)), chevron (drops) {}
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    int wants() const { return juce::roundToInt (widthOf (text, 12.0f, true)) + 22 + (chevron ? 16 : 0) + (glyph.isEmpty() ? 0 : 18); }
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); if (auto* p = getParentComponent()) p->resized(); } }
    juce::String text;
    bool chevron = false, on = false, quiet = false, left = false;
    juce::Colour lit = wave;
    juce::Path glyph;
    std::function<void()> onClick;
};

/** One of a few, side by side. */
class Choose : public juce::Component, public juce::SettableTooltipClient
{
public:
    Choose (juce::StringArray o, juce::Colour c) : options (std::move (o)), colour (c) {}
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int wants (int pad = 20) const { int w = 4; for (auto& o : options) w += juce::roundToInt (widthOf (o, 12.0f, true)) + pad; return w; }
    juce::StringArray options;
    juce::Colour colour;
    std::function<int()> get;
    std::function<void (int)> set;
    bool even = false;      // all the same width

private:
    juce::Rectangle<float> cell (int) const;
};

/** Dice and lock: roll this part; or keep it from every dice. Where the dice is clicked is how far it goes: a nudge at its
    left edge, anything at its right. */
class Tools : public juce::Component, public juce::TooltipClient
{
public:
    Tools (SynsmithEditor& e, juce::String k, bool bare = false) : key (std::move (k)), ed (e), plainLook (bare) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    juce::String key;
    static juce::String wordFor (float amount) { return amount < 0.2f ? "a nudge" : amount < 0.42f ? "subtle" : amount < 0.68f ? "a new take" : amount < 0.88f ? "bold" : "wild"; }

private:
    float amountAt (float x) const { return juce::jlimit (0.0f, 1.0f, (x - 3.0f) / ((float) getWidth() * 0.5f - 6.0f)); }
    SynsmithEditor& ed;
    bool plainLook;
};

/** Match: a sound that belongs with another one. Left to right as on the dice: close to it, or a distant cousin. The
    arrow at its end says which. */
class MatchButton : public juce::Component, public juce::TooltipClient
{
public:
    explicit MatchButton (SynsmithEditor& e) : ed (e) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    /** What it matches now ("" if that has to be chosen first). */
    juce::String target() const;

private:
    static constexpr float arrow = 22.0f;
    void menu (float amount);
    void go (const juce::String& to, float amount);
    SynsmithEditor& ed;
};

//==============================================================================
/** The shelf: a browser with pictures - waves, objects, envelopes, filters. What you point at is tried on the layer
    straight away (hold a key to hear it); clicking keeps it, leaving puts back what was there. */
class Shelf : public juce::Component
{
public:
    struct Item { juce::String category, name; bool mine = false; };
    struct Kind
    {
        juce::String title, hint;
        std::vector<Item> items;
        juce::String current;
        juce::Colour colour = wave;
        int columns = 4; float tileH = 88.0f;
        std::function<void (juce::Graphics&, juce::Rectangle<float>, int item, juce::Colour)> draw;
        std::function<void (int item)> tryOn;       // put it on the layer
        std::function<void()> putBack;              // the layer as it was
        std::function<void (int item)> keep;        // chosen
        std::function<void (int item)> remove;      // one of the user's own
        std::vector<std::pair<juce::String, std::function<void()>>> actions;   // buttons across the top
        juce::String diceKey;
    };
    Shelf (SynsmithEditor&, Kind);
    ~Shelf() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override {}
    bool keyPressed (const juce::KeyPress&) override;
    void choose (int item);
    void step (int by);

private:
    struct Grid;
    void refill();
    SynsmithEditor& ed;
    Kind kind;
    juce::StringArray cats;
    juce::String cat;
    std::vector<int> shown;
    juce::TextEditor search;
    juce::Viewport view;
    std::unique_ptr<Grid> grid;
    juce::OwnedArray<Press> buttons, catButtons;
    std::unique_ptr<Tools> tools;
    bool kept = false;
    int tried = -1;
};

//==============================================================================
/** What a layer sounds like, for its pictures: rendered on a thread of its own a moment after anything changes. */
class Portrait : private juce::Timer
{
public:
    struct Look
    {
        double held = 1, total = 2;             // seconds: the key goes up at held
        std::vector<float> top, bottom;         // the waveform: one per column, -1..1
        juce::Image heat;                       // time across, 20 Hz (bottom) to 20 kHz (top)
        std::vector<float> spectrum;            // 74 bands while the key is held, 0..1
    };
    explicit Portrait (std::function<void()> changed) : onChange (std::move (changed)) {}
    ~Portrait() override { stopTimer(); ++*turn; pool.removeAllJobs (true, 4000); }
    void follow (const rig::LayerBlock*, juce::Colour);
    std::shared_ptr<const Look> look;
    /** The picture's span for a layer's envelopes (seconds held, seconds in all). */
    static std::pair<double, double> span (const rig::LayerBlock&);
    static constexpr int columns = 402, rows = 128;

private:
    void timerCallback() override;
    juce::ThreadPool pool { 1 };
    std::function<void()> onChange;
    juce::ValueTree wanted;
    std::pair<double, double> when;
    juce::Colour colour;
    juce::int64 hash = 0;
    std::shared_ptr<std::atomic<int>> turn = std::make_shared<std::atomic<int>> (0);
};

/** Draws one modelled object in a rectangle (its morph, size and how hard it rings). */
void drawObject (juce::Graphics&, juce::Rectangle<float>, const rig::ModelVoice::Settings&, juce::Colour, double time, float ringing, bool small);
/** Draws an ADSR as a thumbnail. */
void drawEnvelope (juce::Graphics&, juce::Rectangle<float>, const library::Envelope&, bool filter, juce::Colour);

//==============================================================================
class Page : public juce::Component
{
public:
    explicit Page (SynsmithEditor& e) : ed (e) {}
    virtual void build() = 0;                    // the sound changed: make the controls again
    virtual void tick() {}                       // 30 times a second while it is showing
    virtual void forget (rig::Node&) {}          // a block is going
    SynsmithEditor& ed;
};
std::unique_ptr<Page> makeSoundPage (SynsmithEditor&);
std::unique_ptr<Page> makePlayPage (SynsmithEditor&);
std::unique_ptr<Page> makeModulationPage (SynsmithEditor&);
std::unique_ptr<Page> makeEffectsPage (SynsmithEditor&);
std::unique_ptr<Page> makeBrowsePage (SynsmithEditor&);

/** "Layer 2, Bowed girder" and its colour, for a route's target. */
std::pair<juce::String, juce::Colour> placeName (rig::Engine&, const juce::String& target);
/** A layer's own name: its wave or object. */
juce::String layerName (const rig::LayerBlock&);
/** What a movement is called here, and what it does. */
juce::String nameOf (const rig::Modulator&);
juce::String aboutOf (const rig::Modulator&);
/** A wave's name without the library's filing ("Chainsaw Table" is Chainsaw). */
juce::String pretty (const juce::String&);
/** The shape of a movement, 0..1 across, -1..1 (or 0..1) up, for small pictures. */
void drawMovement (juce::Graphics&, juce::Rectangle<float>, const rig::Modulator&, juce::Colour, float thickness = 2.0f);
}
} // namespace ts
