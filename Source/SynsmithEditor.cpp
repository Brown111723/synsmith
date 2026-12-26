#include "SynsmithEditor.h"
#include <numeric>
#include "SynsmithDice.h"
#include "SynsmithLayers.h"
#include "Engine/Engines.h"
#include "UI/EffectPanel.h"
#include "Family/Knobs.h"
#include "UI/Inspector.h"
#include "UI/ModPanel.h"
#include "Engine/Synth.h"
#include "Engine/Modulation.h"

namespace ts
{
namespace
{
const juce::Colour keyAccent { 0xff5AA9E6 };   // Synsmith's own: blue

void card (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title = {}, juce::Colour tc = col::text)
{
    g.setColour (col::card);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (col::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (tc);
        g.setFont (Fonts::ui (11.0f, true));
        g.drawText (title, r.reduced (12.0f, 8.0f).removeFromTop (16.0f), juce::Justification::centredLeft);
    }
}

/** A drop-down that opens our own (nested) menu instead of its items. */
/** Looks like a combo box, opens our own menu. (Overriding showPopup would leave the combo box thinking its
    menu is still open, so it would never open again: the click is taken here instead.) */
struct MenuCombo : juce::ComboBox
{
    std::function<void()> onShow;
    void mouseDown (const juce::MouseEvent&) override { if (isEnabled() && onShow) onShow(); }
    void mouseUp (const juce::MouseEvent&) override {}
    void mouseDrag (const juce::MouseEvent&) override {}
    bool keyPressed (const juce::KeyPress& k) override
    {
        if ((k == juce::KeyPress::returnKey || k == juce::KeyPress::spaceKey) && onShow) { onShow(); return true; }
        return false;
    }
};

void visitBlocks (rig::Chain& c, const std::function<void (rig::Node&)>& f)
{
    for (auto& n : c.nodes)
    {
        if (n == nullptr) continue;
        f (*n);
        if (auto* sp = dynamic_cast<rig::Split*> (n.get()))
            for (auto& b : sp->branches) if (b != nullptr && b->chain != nullptr) visitBlocks (*b->chain, f);
    }
}

bool playsNotes (const rig::Node& n) { return dynamic_cast<const rig::NoteBlock*> (&n) != nullptr; }

bool containsNotes (rig::Node& n)
{
    bool any = playsNotes (n);
    if (auto* sp = dynamic_cast<rig::Split*> (&n))
        for (auto& b : sp->branches) if (b != nullptr && b->chain != nullptr) for (auto& x : b->chain->nodes) if (x != nullptr) any = any || containsNotes (*x);
    return any;
}

int paramIndex (const rig::Block& b, const char* pid)
{
    const auto& s = b.getSpecs();
    for (int i = 0; i < (int) s.size(); ++i) if (s[(size_t) i].id == pid) return i;
    return -1;
}
}

//==============================================================================
/** A small source chip: drag it onto a knob to modulate that knob. */
class SynsmithEditor::SourceChip : public juce::Component
{
public:
    SourceChip (SynsmithEditor& e, int s) : ed (e), src (s) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        auto& m = ed.engine().mods.source (src);
        const auto c = m.getColour();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const bool sel = selected != nullptr && *selected == src;
        g.setColour (sel ? c.withAlpha (0.18f) : (isMouseOver() ? col::line2 : col::raised));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (sel ? c.withAlpha (0.7f) : col::line2);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        // its live value: a bar along the bottom
        const float v = m.value();
        auto bar = r.reduced (6.0f, 0.0f).removeFromBottom (3.0f).translated (0.0f, -3.0f);
        g.setColour (col::lane);
        g.fillRect (bar);
        g.setColour (c);
        if (m.isBipolar()) { const float w = bar.getWidth() * 0.5f * juce::jlimit (-1.0f, 1.0f, v); g.fillRect (w >= 0 ? bar.withX (bar.getCentreX()).withWidth (w) : bar.withX (bar.getCentreX() + w).withWidth (-w)); }
        else g.fillRect (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, v)));
        g.setColour (c);
        g.fillEllipse (r.getX() + 8.0f, r.getCentreY() - 5.0f, 6.0f, 6.0f);
        g.setColour (col::text);
        g.setFont (Fonts::ui (10.5f, true));
        g.drawText (m.getName(), r.withTrimmedLeft (20.0f).withTrimmedBottom (6.0f), juce::Justification::centredLeft);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() > 4 && ! ed.isDragAndDropActive())
            ed.startDragging ("modsrc:" + juce::String (src), this);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() < 4 && onClick) onClick (src); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    std::function<void (int)> onClick;
    const int* selected = nullptr;

private:
    SynsmithEditor& ed;
    const int src;
};

//==============================================================================
/** One knob of a block: a thin ring, the value, and a ring of colour for each modulation on it.
    Drag up / down (Shift: fine), double-click: back to its default. Drop a source chip on it to
    modulate it; Ctrl + drag sets the depth of its newest modulation. Choices show as a menu. */
class SynsmithEditor::Knob : public juce::Component, public juce::DragAndDropTarget
{
public:
    Knob (SynsmithEditor& e, rig::Block& b, int p, juce::String label = {}) : ed (e), block (&b), param (p), name (std::move (label))
    {
        if (name.isEmpty())
        {
            // short labels: "Position A" -> "Position", "Env 2 Attack" -> "Attack"
            name = b.getParamName (p);
            if (name.endsWith (" A") || name.endsWith (" B")) name = name.dropLastCharacters (2);
            if (name.startsWith ("Env 2 > ")) name = "> " + name.substring (8);
            else if (name.startsWith ("Env 2 ")) name = name.substring (6);
            if (name == "Pitch Spread") name = "P.Spread";
            if (name == "Env Amount") name = "Env Amt";
        }
        const auto& s = spec();
        {
            // faders where they read best (envelope stages, levels and sends), knobs for the rest
            const auto pid = juce::String (s.id).toLowerCase(), nm = name.toLowerCase();
            static const juce::StringArray faderIds { "attack", "decay", "sustain", "release", "matk", "mdec", "msus", "mrel", "hold" };
            fader = faderIds.contains (pid) || nm == "attack" || nm == "decay" || nm == "sustain" || nm == "release" || nm == "hold"
                    || nm == "level" || nm == "volume" || nm == "gain" || nm.endsWith (" level") || pid.endsWith ("level") || pid == "sub" || pid == "noise";
            // a Synth Engine's eight knobs are knobs, whatever an engine calls them
            if (pid.length() == 2 && pid[0] == 'e' && juce::CharacterFunctions::isDigit (pid[1])) fader = false;
        }
        if (s.toggle)
        {
            // on / off: a button that lights
            tog = std::make_unique<juce::TextButton> (name);
            tog->setClickingTogglesState (false);
            tog->setColour (juce::TextButton::buttonOnColourId, keyAccent.withAlpha (0.8f));
            tog->setToggleState (b.getBase (p) > 0.5f, juce::dontSendNotification);
            tog->onClick = [this] { ed.engine().checkpoint(); block->set (param, block->getBase (param) > 0.5f ? 0.0f : 1.0f); block->onChoiceChanged (param); block->touched(); ed.engine().markDirty(); sync(); };
            addAndMakeVisible (*tog);
        }
        else if (s.isChoice())
        {
            box = std::make_unique<juce::ComboBox>();
            box->addItemList (b.getChoiceNames (p), 1);
            box->onChange = [this] { if (! syncing) { ed.engine().checkpoint(); block->set (param, (float) (box->getSelectedId() - 1)); block->onChoiceChanged (param); block->touched(); ed.engine().markDirty(); } };
            addAndMakeVisible (*box);
        }
        setTooltip();
    }
    const rig::ParamSpec& spec() const { return block->getSpecs()[(size_t) param]; }
    void setTooltip()
    {
        auto t = name + ": " + block->formatValue (param, block->getBase (param));
        if (! spec().isChoice()) t << "\nDrag (Shift: fine), double-click: default. Drop a mod source here to modulate it; Ctrl+drag: its depth";
        juce::ignoreUnused (t);
    }
    bool isSwitch() const { return box != nullptr || tog != nullptr; }
    bool isFader() const { return fader && box == nullptr && tog == nullptr; }
    void sync()
    {
        if (tog != nullptr) tog->setToggleState (block->getBase (param) > 0.5f, juce::dontSendNotification);
        if (box == nullptr) return;
        syncing = true;
        box->setSelectedId (block->getChoice (param) + 1, juce::dontSendNotification);
        syncing = false;
    }
    void resized() override
    {
        if (box != nullptr) box->setBounds (getLocalBounds().withTrimmedTop (14).withSizeKeepingCentre (getWidth() - 4, 24));
        if (tog != nullptr) tog->setBounds (getLocalBounds().withTrimmedTop (14).withSizeKeepingCentre (getWidth() - 4, 24));
    }
    /** The fader's track (the fader style). */
    juce::Rectangle<float> faderTrack() const
    {
        auto r = getLocalBounds().toFloat().withTrimmedTop (30.0f).withTrimmedBottom (6.0f);
        return r.withSizeKeepingCentre (5.0f, r.getHeight());
    }
    void paintFader (juce::Graphics& g)
    {
        const auto& s = spec();
        auto r = getLocalBounds().toFloat().reduced (2.0f, 0.0f);
        g.setColour (hot || dragging ? col::raised.brighter (0.05f) : col::raised.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 5.0f);
        if (dropHover) { g.setColour (keyAccent.withAlpha (0.25f)); g.fillRoundedRectangle (r, 5.0f); }
        g.setColour (col::muted);
        g.setFont (Fonts::ui (8.5f, true));
        g.drawText (name.toUpperCase(), r.withHeight (14.0f).withTrimmedTop (2.0f), juce::Justification::centred, true);
        g.setColour (hot || dragging ? col::bright : col::text);
        g.setFont (Fonts::mono (9.5f));
        g.drawText (block->formatValue (param, block->getBase (param)), r.withTrimmedTop (14.0f).withHeight (13.0f), juce::Justification::centred, true);
        auto t = faderTrack();
        const float base = s.toProportion (block->getBase (param)), now = s.toProportion (block->get (param));
        const bool bip = s.min < 0.0f && s.max > 0.0f;
        const float from = bip ? s.toProportion (0.0f) : 0.0f;
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (t, 2.5f);
        auto yOf = [&t] (float p) { return t.getBottom() - t.getHeight() * juce::jlimit (0.0f, 1.0f, p); };
        g.setColour (hot ? keyAccent.brighter (0.2f) : keyAccent);
        g.fillRoundedRectangle (juce::Rectangle<float> (t.getX(), juce::jmin (yOf (from), yOf (base)), t.getWidth(), std::abs (yOf (from) - yOf (base))), 2.5f);
        // the modulation on it: a thin bar beside the track per route, in its source's colour
        int k = 0;
        for (auto& rt : ed.engine().mods.routes)
            if (rt.target == block->id && rt.param == param && k < 3)
            {
                const auto c = ed.engine().mods.source (rt.source).getColour();
                const bool bipSrc = ed.engine().mods.source (rt.source).isBipolar();
                const float lo = bipSrc ? base - std::abs (rt.amount) : base, hi = base + rt.amount;
                const float x = t.getRight() + 3.0f + 3.0f * (float) k++;
                g.setColour (c.withAlpha (0.9f));
                g.fillRect (juce::Rectangle<float> (x, juce::jmin (yOf (lo), yOf (hi)), 2.0f, juce::jmax (2.0f, std::abs (yOf (hi) - yOf (lo)))));
            }
        // the handle where it's set, a dot where the sound is now
        auto h = juce::Rectangle<float> (juce::jmin (22.0f, r.getWidth() - 10.0f), 8.0f).withCentre ({ t.getCentreX(), yOf (base) });
        g.setColour (juce::Colour (0xff3a3d45));
        g.fillRoundedRectangle (h, 2.5f);
        g.setColour (hot || dragging ? col::bright : col::muted);
        g.drawHorizontalLine ((int) h.getCentreY(), h.getX() + 4.0f, h.getRight() - 4.0f);
        if (std::abs (now - base) > 0.01f)
        {
            g.setColour (col::bright);
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ t.getX() - 5.0f, yOf (now) }));
        }
    }
    juce::Rectangle<float> ringArea() const
    {
        auto r = getLocalBounds().toFloat().withTrimmedBottom (26.0f);
        const float s = juce::jmin (r.getWidth(), r.getHeight(), 46.0f);
        return r.withSizeKeepingCentre (s, s).translated (0.0f, 2.0f);
    }
    void paint (juce::Graphics& g) override
    {
        const auto& s = spec();
        if (tog != nullptr)
        {
            g.setColour (col::muted);
            g.setFont (Fonts::ui (9.5f, true));
            return;
        }
        if (box == nullptr && fader) { paintFader (g); return; }
        if (box != nullptr)
        {
            g.setColour (col::muted);
            g.setFont (Fonts::ui (9.5f, true));
            g.drawText (name.toUpperCase(), getLocalBounds().removeFromTop (14), juce::Justification::centred);
            return;
        }
        auto r = ringArea();
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        const float base = s.toProportion (block->getBase (param)), now = s.toProportion (block->get (param));
        const bool bip = s.min < 0.0f && s.max > 0.0f;
        const float from = bip ? s.toProportion (0.0f) : 0.0f;
        auto arc = [&] (float rr, float p0, float p1, juce::Colour c, float w)
        {
            juce::Path p;
            p.addCentredArc (r.getCentreX(), r.getCentreY(), rr, rr, 0.0f, a0 + (a1 - a0) * juce::jmin (p0, p1), a0 + (a1 - a0) * juce::jmax (p0, p1), true);
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        const float rad = r.getWidth() * 0.5f - 4.0f;
        arc (rad, 0.0f, 1.0f, col::line2, 3.0f);
        arc (rad, from, base, hot ? keyAccent.brighter (0.2f) : keyAccent, 3.0f);
        // the modulation on it: one thin ring per route, in its source's colour (inside the main ring)
        int k = 0;
        for (auto& rt : ed.engine().mods.routes)
            if (rt.target == block->id && rt.param == param && k < 3)
            {
                const auto c = ed.engine().mods.source (rt.source).getColour();
                const float rr = rad - 5.0f - 3.5f * (float) k++;
                const bool bipSrc = ed.engine().mods.source (rt.source).isBipolar();
                const float lo = bipSrc ? base - std::abs (rt.amount) : base, hi = base + rt.amount;
                arc (rr, juce::jlimit (0.0f, 1.0f, lo), juce::jlimit (0.0f, 1.0f, hi), c.withAlpha (0.85f), 2.0f);
            }
        // the pointer, where the sound is now (modulation included)
        {
            const float ang = a0 + (a1 - a0) * now - juce::MathConstants<float>::halfPi;
            const float inner = rad * 0.35f, outer = rad - 6.0f;
            const auto c0 = r.getCentre();
            g.setColour (col::bright);
            g.drawLine (c0.x + std::cos (ang) * inner, c0.y + std::sin (ang) * inner, c0.x + std::cos (ang) * outer, c0.y + std::sin (ang) * outer, 2.0f);
        }
        if (dropHover)
        {
            g.setColour (keyAccent.withAlpha (0.25f));
            g.fillEllipse (r.reduced (2.0f));
        }
        auto txt = getLocalBounds().removeFromBottom (26);
        g.setColour (hot || dragging ? col::bright : col::muted);
        g.setFont (Fonts::ui (9.5f, true));
        g.drawText (hot || dragging ? block->formatValue (param, block->getBase (param)) : name.toUpperCase(), txt.removeFromTop (13), juce::Justification::centred, true);
    }
    void mouseEnter (const juce::MouseEvent&) override { hot = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hot = false; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (isSwitch()) return;
        if (e.mods.isPopupMenu()) { menu(); return; }
        dragging = true;
        startP = spec().toProportion (block->getBase (param));
        depthRoute = -1;
        if (e.mods.isCommandDown())
            for (int i = (int) ed.engine().mods.routes.size(); --i >= 0;)
                if (ed.engine().mods.routes[(size_t) i].target == block->id && ed.engine().mods.routes[(size_t) i].param == param) { depthRoute = i; startP = ed.engine().mods.routes[(size_t) i].amount; break; }
        ed.engine().checkpoint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float travel = fader ? juce::jmax (40.0f, faderTrack().getHeight()) : 180.0f;
        const float d = (float) -e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? travel * 4.5f : travel);
        if (depthRoute >= 0)
        {
            if (depthRoute < (int) ed.engine().mods.routes.size())
            {
                const float a = juce::jlimit (-1.0f, 1.0f, startP + d);
                ed.engine().mods.routes[(size_t) depthRoute].amount = a;
                ed.engine().mods.setAmount (depthRoute, a);
            }
        }
        else
        {
            block->set (param, spec().fromProportion (juce::jlimit (0.0f, 1.0f, startP + d)));
            block->touched();
        }
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging) ed.engine().markDirty(); dragging = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (isSwitch()) return;
        ed.engine().checkpoint();
        block->set (param, spec().def);
        block->touched();
        ed.engine().markDirty();
        repaint();
    }
    void menu()
    {
        juce::PopupMenu m, add;
        for (int s = 0; s < rig::ModMatrix::numSources; ++s) add.addColouredItem (100 + s, ed.engine().mods.source (s).getName(), ed.engine().mods.source (s).getColour());
        m.addSubMenu ("Modulate with", add);
        bool any = false;
        for (auto& rt : ed.engine().mods.routes) any = any || (rt.target == block->id && rt.param == param);
        m.addItem (2, "Remove its modulation", any);
        m.addSeparator();
        m.addItem (3, "Back to default (" + block->formatValue (param, spec().def) + ")");
        juce::Component::SafePointer<Knob> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto& k = *safe;
            if (r >= 100) { k.ed.engine().addModRoute (r - 100, k.block->id, k.param, 0.35f); k.ed.engine().markDirty(); }
            if (r == 2) { k.ed.engine().removeModRoutesTo (k.block->id, k.param); k.ed.engine().markDirty(); }
            if (r == 3) { k.ed.engine().checkpoint(); k.block->set (k.param, k.spec().def); k.block->touched(); k.ed.engine().markDirty(); }
            k.repaint();
        });
    }

    bool isInterestedInDragSource (const SourceDetails& d) override { return ! isSwitch() && d.description.toString().startsWith ("modsrc:"); }
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        dropHover = false;
        const int s = d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue();
        ed.engine().addModRoute (s, block->id, param, 0.35f);
        ed.engine().markDirty();
        repaint();
    }

    SynsmithEditor& ed;
    rig::Block* block;
    const int param;
    juce::String name;
    std::unique_ptr<juce::ComboBox> box;
    std::unique_ptr<juce::TextButton> tog;
    bool fader = true;   // a fader (the rotary ring when false)
    bool hot = false, dragging = false, syncing = false, dropHover = false;
    float startP = 0;
    int depthRoute = -1;
};

//==============================================================================
class SynsmithEditor::Page : public juce::Component
{
public:
    explicit Page (SynsmithEditor& e) : ed (e) {}
    virtual void build() = 0;
    virtual void tick() { for (auto* k : knobs) { k->sync(); k->repaint(); } }
    /** A block is about to go: drop anything that would still look at it (panels run their own timers). */
    virtual void forget (rig::Node& n) { for (int i = knobs.size(); --i >= 0;) if (knobs[i]->block == &n) knobs.remove (i); }
    Knob* knob (rig::Block& b, int p, const juce::String& label = {})
    {
        if (p < 0 || p >= (int) b.getSpecs().size()) return nullptr;
        auto* k = knobs.add (new Knob (ed, b, p, label));
        addAndMakeVisible (k);
        return k;
    }
    void clearKnobs() { knobs.clear(); }
    SynsmithEditor& ed;
    juce::OwnedArray<Knob> knobs;
};

//==============================================================================
/** A panel's dice and lock, top right: the dice rolls that part (pitch never), the lock keeps it from every dice. */
class SynsmithEditor::PanelTools : public juce::Component, public juce::TooltipClient
{
public:
    PanelTools (SynsmithEditor& e, juce::String k) : ed (e), key (std::move (k)) {}
    void paint (juce::Graphics& g) override
    {
        const auto mouse = getMouseXYRelative();
        const bool locked = ed.isLocked (key);
        auto d = diceR().toFloat(), l = lockR().toFloat();
        icons::drawGlyphButton (g, d.reduced (1.0f), icons::Dice, false, isMouseOver() && diceR().contains (mouse) && ! locked, false, col::warn, ! locked);
        icons::drawGlyphButton (g, l.reduced (1.0f), locked ? icons::LockClosed : icons::LockOpen, false, isMouseOver() && lockR().contains (mouse), false, col::warn);
        if (locked) { g.setColour (col::dim.withAlpha (0.5f)); g.drawLine (d.getX() + 4, d.getBottom() - 4, d.getRight() - 4, d.getY() + 4, 1.0f); }
    }
    juce::Rectangle<int> diceR() const { return getLocalBounds().removeFromLeft (getWidth() / 2); }
    juce::Rectangle<int> lockR() const { return getLocalBounds().removeFromRight (getWidth() / 2); }
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (lockR().contains (e.getPosition())) ed.toggleLock (key);
        else if (! ed.isLocked (key)) ed.rollPanel (key);
        repaint();
    }
    juce::String getTooltip() override
    {
        const auto mouse = getMouseXYRelative();
        if (lockR().contains (mouse)) return ed.isLocked (key) ? "Locked: the dice leave this alone (click to unlock)" : "Lock: the dice leave this alone";
        return "Roll this part (tuning never changes)";
    }
    SynsmithEditor& ed;
    juce::String key;
};

namespace
{
// the filter presets: a type and its settings, after the families Omnisphere offers
struct FilterPreset { const char* group; const char* name; const char* type; float cutoff, res, drive, key, env; };
const std::vector<FilterPreset>& filterPresets()
{
    static const std::vector<FilterPreset> p {
        { "Low Pass", "Warm Low Pass", "LP 12", 2400, 12, 0, 50, 15 },
        { "Low Pass", "Smooth 24", "LP 24", 1800, 8, 0, 50, 20 },
        { "Low Pass", "Dark Velvet", "LP 24", 600, 5, 0, 30, 10 },
        { "Low Pass", "Gentle 6 dB", "LP 6", 3500, 0, 0, 40, 0 },
        { "Low Pass", "Resonant Sweep", "LP 24", 900, 65, 0, 50, 55 },
        { "Low Pass", "Acid Squelch", "Ladder", 500, 78, 35, 40, 70 },
        { "Low Pass", "Ladder Classic", "Ladder", 1400, 45, 15, 60, 30 },
        { "Low Pass", "Fat Ladder", "Ladder", 800, 30, 60, 40, 40 },
        { "Low Pass", "Pluck Shaper", "LP 24", 700, 25, 0, 70, 80 },
        { "Low Pass", "Bass Tamer", "LP 12", 450, 15, 10, 20, 25 },
        { "Low Pass", "Brass Swell", "LP 24", 1100, 20, 10, 50, 60 },
        { "Low Pass", "Wah Peak", "LP 12", 1200, 85, 0, 50, 40 },
        { "High Pass", "Thin Out", "HP 12", 300, 5, 0, 30, 0 },
        { "High Pass", "Air Only", "HP 24", 2500, 10, 0, 40, 0 },
        { "High Pass", "Resonant High", "HP 24", 900, 60, 0, 50, 20 },
        { "High Pass", "Rising Hiss", "HP 12", 1500, 30, 0, 40, -40 },
        { "High Pass", "Clean Lows Out", "HP 12", 120, 0, 0, 0, 0 },
        { "Band & Peak", "Telephone", "Band 24", 1500, 30, 25, 0, 0 },
        { "Band & Peak", "Narrow Band", "Band", 1000, 70, 0, 60, 30 },
        { "Band & Peak", "Wide Band", "Band", 1200, 10, 0, 50, 10 },
        { "Band & Peak", "Radio", "Band 24", 2200, 45, 40, 0, 0 },
        { "Band & Peak", "Presence Peak", "Peak", 3000, 40, 0, 30, 0 },
        { "Band & Peak", "Honk", "Peak", 900, 70, 10, 40, 0 },
        { "Band & Peak", "Notch Sweep", "Notch", 1200, 40, 0, 50, 45 },
        { "Band & Peak", "Hollow Notch", "Notch", 700, 20, 0, 40, 0 },
        { "Vowel & Formant", "Talking A", "Vowel A", 1000, 40, 0, 0, 0 },
        { "Vowel & Formant", "Talking E", "Vowel E", 1000, 40, 0, 0, 0 },
        { "Vowel & Formant", "Talking I", "Vowel I", 1000, 40, 0, 0, 0 },
        { "Vowel & Formant", "Talking O", "Vowel O", 1000, 40, 0, 0, 0 },
        { "Vowel & Formant", "Talking U", "Vowel U", 1000, 40, 0, 0, 0 },
        { "Vowel & Formant", "Choir Throat", "Vowel O", 800, 55, 0, 30, 20 },
        { "Vowel & Formant", "Yoi Sweep", "Vowel A", 600, 50, 10, 0, 70 },
        { "Vowel & Formant", "Small Voice", "Vowel E", 1600, 35, 0, 40, 0 },
        { "Comb & Phaser", "Metal Comb", "Comb +", 600, 85, 0, 100, 0 },
        { "Comb & Phaser", "Flanged Tube", "Comb -", 1500, 75, 0, 100, 30 },
        { "Comb & Phaser", "Resonator", "Comb +", 220, 92, 0, 100, 0 },
        { "Comb & Phaser", "Hollow Comb", "Comb -", 400, 60, 10, 80, 0 },
        { "Comb & Phaser", "Phaser Swirl", "Phaser", 900, 50, 0, 40, 40 },
        { "Comb & Phaser", "Deep Phase", "Phaser", 400, 80, 0, 30, 60 },
        { "Character", "Driven Low", "LP 24", 1600, 25, 70, 50, 20 },
        { "Character", "Crunch Band", "Band", 1800, 35, 80, 40, 10 },
        { "Character", "Saturated Ladder", "Ladder", 1000, 55, 85, 50, 45 },
        { "Character", "Gritty High", "HP 24", 600, 30, 60, 40, 0 },
        { "Character", "Open (no filter)", "Off", 20000, 0, 0, 0, 0 },
    };
    return p;
}

void setByName (rig::Block& b, const char* id, const juce::String& name)
{
    const int i = paramIndex (b, id);
    if (i < 0) return;
    if (const int k = b.getSpecs()[(size_t) i].choices.indexOf (name); k >= 0) b.set (i, (float) k);
}
}

//==============================================================================
/** An envelope you can drag: a dot for the attack (left / right), the decay and sustain (both ways), the release. */
class SynsmithEditor::EnvGraph : public juce::Component
{
public:
    EnvGraph (SynsmithEditor& e, const char* a, const char* d, const char* s, const char* r, juce::Colour c) : ed (e), colour (c), ids { a, d, s, r } {}
    rig::Block* block() { return ed.source(); }
    float val (int k) { auto* b = block(); const int i = b != nullptr ? paramIndex (*b, ids[(size_t) k]) : -1; return i >= 0 ? b->getBase (i) : 0.0f; }
    void setVal (int k, float v)
    {
        auto* b = block();
        if (b == nullptr) return;
        const int i = paramIndex (*b, ids[(size_t) k]);
        if (i < 0) return;
        const auto& sp = b->getSpecs()[(size_t) i];
        b->set (i, juce::jlimit (sp.min, sp.max, v));
        b->touched();
    }
    static float tx (float ms) { return std::sqrt (juce::jmax (0.0f, ms)); }
    static float fromTx (float t) { return t * t; }
    juce::Rectangle<float> inner() const { return getLocalBounds().toFloat().reduced (10.0f, 10.0f); }
    std::array<juce::Point<float>, 4> points()
    {
        auto in = inner();
        const float A = tx (val (0)), D = tx (val (1)), S = val (2) * 0.01f, R = tx (val (3));
        const float k = in.getWidth() / (100.0f + 100.0f + 30.0f + 100.0f);   // each stage up to 10 s on its own share
        const float x0 = in.getX();
        const float ax = x0 + A * k, dx = ax + D * k, sx = dx + 30.0f * k * 3.0f, rx = sx + R * k;
        const float sy = in.getBottom() - in.getHeight() * S;
        return { juce::Point<float> (ax, in.getY()), { dx, sy }, { sx, sy }, { rx, in.getBottom() } };
    }
    void paint (juce::Graphics& g) override
    {
        auto d = getLocalBounds().toFloat();
        g.setColour (col::lane);
        g.fillRoundedRectangle (d, 4.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (d.reduced (0.5f), 4.0f, 1.0f);
        if (block() == nullptr) return;
        auto in = inner();
        const auto pts = points();
        juce::Path p;
        p.startNewSubPath (in.getX(), in.getBottom());
        p.lineTo (pts[0]);
        p.quadraticTo (pts[0].x + (pts[1].x - pts[0].x) * 0.25f, pts[1].y, pts[1].x, pts[1].y);
        p.lineTo (pts[2]);
        p.quadraticTo (pts[2].x + (pts[3].x - pts[2].x) * 0.25f, pts[3].y, pts[3].x, pts[3].y);
        auto fill = p;
        fill.lineTo (in.getX(), in.getBottom());
        fill.closeSubPath();
        g.setColour (colour.withAlpha (0.12f));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.8f));
        // the dots you drag
        for (int i = 0; i < 4; ++i)
        {
            if (i == 2) continue;   // the sustain is the decay dot's height
            const bool on = i == hot || i == dragging;
            g.setColour (col::bg);
            g.fillEllipse (juce::Rectangle<float> (on ? 12.0f : 9.0f, on ? 12.0f : 9.0f).withCentre (pts[(size_t) i]));
            g.setColour (on ? col::bright : colour);
            g.drawEllipse (juce::Rectangle<float> (on ? 12.0f : 9.0f, on ? 12.0f : 9.0f).withCentre (pts[(size_t) i]), 2.0f);
        }
        if (dragging >= 0 || hot >= 0)
        {
            const int i = dragging >= 0 ? dragging : hot;
            juce::String t = i == 0 ? "Attack " + juce::String (juce::roundToInt (val (0))) + " ms"
                           : i == 1 ? "Decay " + juce::String (juce::roundToInt (val (1))) + " ms  /  Sustain " + juce::String (juce::roundToInt (val (2))) + "%"
                                    : "Release " + juce::String (juce::roundToInt (val (3))) + " ms";
            g.setColour (col::bright);
            g.setFont (Fonts::mono (10.0f));
            g.drawText (t, getLocalBounds().reduced (8, 4), juce::Justification::topRight);
        }
    }
    int dotAt (juce::Point<float> p)
    {
        const auto pts = points();
        for (int i : { 3, 1, 0 }) if (pts[(size_t) i].getDistanceFrom (p) < 10.0f) return i;
        return -1;
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = dotAt (e.position); if (h != hot) { hot = h; repaint(); } setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
    void mouseExit (const juce::MouseEvent&) override { hot = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = dotAt (e.position);
        if (dragging >= 0) ed.engine().checkpoint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging < 0) return;
        auto in = inner();
        const float k = in.getWidth() / (100.0f + 100.0f + 30.0f + 100.0f);
        const auto pts = points();
        if (dragging == 0) setVal (0, fromTx (juce::jlimit (0.0f, 100.0f, (e.position.x - in.getX()) / k)));
        if (dragging == 1)
        {
            setVal (1, fromTx (juce::jlimit (0.0f, 100.0f, (e.position.x - pts[0].x) / k)));
            setVal (2, juce::jlimit (0.0f, 100.0f, (in.getBottom() - e.position.y) / in.getHeight() * 100.0f));
        }
        if (dragging == 3) setVal (3, fromTx (juce::jlimit (0.0f, 100.0f, (e.position.x - pts[2].x) / k)));
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging >= 0) ed.engine().markDirty(); dragging = -1; repaint(); }
    SynsmithEditor& ed;
    juce::Colour colour;
    std::array<const char*, 4> ids;
    int hot = -1, dragging = -1;
};

//==============================================================================
/** The filter's response: drag the dot - left / right for the cutoff, up / down for the resonance. */
class SynsmithEditor::FilterGraph : public juce::Component
{
public:
    explicit FilterGraph (SynsmithEditor& e) : ed (e) {}
    rig::Block* block() { return ed.source(); }
    static float xOfHz (float hz, juce::Rectangle<float> d) { return d.getX() + d.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }
    juce::Point<float> dot()
    {
        auto* b = block();
        auto d = getLocalBounds().toFloat().reduced (4.0f);
        if (b == nullptr) return d.getCentre();
        const float fc = b->getBase (paramIndex (*b, "cutoff")), res = b->getBase (paramIndex (*b, "res")) * 0.01f;
        return { xOfHz (fc, d), d.getBottom() - d.getHeight() * (0.15f + res * 0.75f) };
    }
    void paint (juce::Graphics& g) override
    {
        auto d = getLocalBounds().toFloat();
        g.setColour (col::lane);
        g.fillRoundedRectangle (d, 4.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (d.reduced (0.5f), 4.0f, 1.0f);
        auto* b = block();
        if (b == nullptr) return;
        // grid: 100 Hz, 1 kHz, 10 kHz
        g.setColour (col::line.withAlpha (0.7f));
        for (float hz : { 100.0f, 1000.0f, 10000.0f }) g.drawVerticalLine ((int) xOfHz (hz, d.reduced (4.0f)), d.getY() + 2, d.getBottom() - 2);
        const int type = b->getChoice (paramIndex (*b, "ftype"));
        const float fc = b->get (paramIndex (*b, "cutoff")), res = b->get (paramIndex (*b, "res")) / 100.0f;
        const auto in = d.reduced (4.0f);
        juce::Path p;
        static const float vowels[5][3] { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 300, 2300, 3000 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        for (int i = 0; i <= 200; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, (float) i / 200.0f);
            const float q = 0.5f + res * 6.0f;
            auto resp = [q] (float w, int mode)
            {
                const float den = std::sqrt ((1.0f - w * w) * (1.0f - w * w) + (w / q) * (w / q));
                switch (mode) { case 0: return 1.0f / den; case 1: return (w / q) / den; case 2: return (w * w) / den; default: return std::abs (1.0f - w * w) / den; }
            };
            const float w = f / juce::jmax (20.0f, fc);
            float mag = 1.0f;
            switch (type)
            {
                case 0: mag = resp (w, 0); break;
                case 1: case 10: mag = resp (w, 0) * resp (w, 0) / (1.0f + res * 2.0f) * (1.0f + res); break;
                case 2: mag = resp (w, 1); break;
                case 3: mag = resp (w, 2); break;
                case 4: mag = resp (w, 3); break;
                case 6: mag = 1.0f / std::sqrt (1.0f + w * w); break;
                case 7: mag = resp (w, 2) * resp (w, 2) / (1.0f + res * 2.0f) * (1.0f + res); break;
                case 8: mag = resp (w, 1) * resp (w, 1); break;
                case 9: mag = 1.0f + res * 3.0f * resp (w, 1); break;
                case 11: case 12: { const float ph = juce::MathConstants<float>::twoPi * f / fc; mag = std::abs (1.0f + (type == 11 ? 1.0f : -1.0f) * res * 0.95f * std::cos (ph)) * 0.7f; break; }
                case 13: case 14: case 15: case 16: case 17:
                {
                    mag = 0.0f;
                    for (int k = 0; k < 3; ++k) { const float wf = f / (vowels[type - 13][k] * fc / 1000.0f); mag += resp (wf, 1) * (k == 0 ? 1.0f : k == 1 ? 0.7f : 0.4f); }
                    break;
                }
                case 18: mag = 0.6f + 0.4f * std::cos (juce::MathConstants<float>::pi * juce::jlimit (0.0f, 4.0f, w)) * (0.5f + res * 0.5f); break;
                default: mag = 1.0f;
            }
            const float db = juce::jlimit (-36.0f, 18.0f, juce::Decibels::gainToDecibels (juce::jmax (1.0e-4f, mag)));
            const float x = in.getX() + in.getWidth() * (float) i / 200.0f, y = in.getY() + in.getHeight() * (1.0f - (db + 36.0f) / 54.0f);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        auto fill = p;
        fill.lineTo (in.getRight(), in.getBottom());
        fill.lineTo (in.getX(), in.getBottom());
        fill.closeSubPath();
        g.setColour (keyAccent.withAlpha (0.12f));
        g.fillPath (fill);
        g.setColour (keyAccent);
        g.strokePath (p, juce::PathStrokeType (1.8f));
        if (type != 5)
        {
            const auto c = dot();
            const bool on = hot || dragging;
            g.setColour (col::bg);
            g.fillEllipse (juce::Rectangle<float> (on ? 13.0f : 10.0f, on ? 13.0f : 10.0f).withCentre (c));
            g.setColour (on ? col::bright : keyAccent);
            g.drawEllipse (juce::Rectangle<float> (on ? 13.0f : 10.0f, on ? 13.0f : 10.0f).withCentre (c), 2.0f);
        }
        g.setColour (col::muted);
        g.setFont (Fonts::mono (9.5f));
        g.drawText (b->formatValue (paramIndex (*b, "cutoff"), b->getBase (paramIndex (*b, "cutoff"))) + "  /  res " + juce::String (juce::roundToInt (b->getBase (paramIndex (*b, "res")))) + "%",
                    getLocalBounds().reduced (8, 4), juce::Justification::bottomRight);
    }
    void mouseMove (const juce::MouseEvent& e) override { const bool h = dot().getDistanceFrom (e.position) < 12.0f; if (h != hot) { hot = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hot = false; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        // anywhere: the dot jumps there and follows
        dragging = true;
        ed.engine().checkpoint();
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* b = block();
        if (b == nullptr || ! dragging) return;
        auto d = getLocalBounds().toFloat().reduced (4.0f);
        const float hz = 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (e.position.x - d.getX()) / d.getWidth()));
        const float res = juce::jlimit (0.0f, 1.0f, ((d.getBottom() - e.position.y) / d.getHeight() - 0.15f) / 0.75f);
        b->set (paramIndex (*b, "cutoff"), juce::jlimit (20.0f, 20000.0f, hz));
        b->set (paramIndex (*b, "res"), res * 100.0f);
        b->touched();
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging) ed.engine().markDirty(); dragging = false; repaint(); }
    SynsmithEditor& ed;
    bool hot = false, dragging = false;
};

//==============================================================================
/** One oscillator: Wave or Sample, its source, the display, five pages of knobs, level and pan. */
class SynsmithEditor::OscPanel : public juce::Component
{
public:
    OscPanel (SynsmithEditor& e, int o) : ed (e), osc (o), tools (e, o == 0 ? "oscA" : "oscB")
    {
        for (auto* b : { &waveBtn, &sampleBtn })
        {
            b->setClickingTogglesState (false);
            b->getProperties().set ("flat", true);
            addAndMakeVisible (*b);
        }
        waveBtn.setTooltip ("A wavetable oscillator (harmonics, FM, waveshaping, sync)");
        sampleBtn.setTooltip ("A sample: an instrument from the banks, or your own sound");
        waveBtn.onClick = [this] { setType (0); };
        sampleBtn.onClick = [this] { setType (1); };
        srcBtn.onShow = [this] { if (auto* s = ed.synth(); s != nullptr && s->isSampleOsc (osc)) sampleMenu(); else tableMenu(); };
        srcBtn.setTooltip ("The oscillator's wavetable or sample");
        addAndMakeVisible (srcBtn);
        srcLock.key = (o == 0 ? "oscA" : "oscB") + juce::String (":src");
        addAndMakeVisible (srcLock);
        typeLock.key = (o == 0 ? "oscA" : "oscB") + juce::String (":type");
        typeLock.lockedTip = "Kind locked: the dice keep this oscillator a wavetable / a sample, and pick a new one of that kind (click to unlock)";
        typeLock.openTip = "Lock the kind: the dice keep this oscillator a wavetable or a sample (whichever it is now) and pick a new one of that kind";
        addAndMakeVisible (typeLock);
        addAndMakeVisible (tools);
        for (int i = 0; i < 5; ++i)
        {
            auto* t = tabBtns.add (new juce::TextButton());
            t->setClickingTogglesState (false);
            t->getProperties().set ("flat", true);
            t->onClick = [this, i] { tab = i; build(); };
            addAndMakeVisible (t);
        }
    }
    juce::StringArray pageNames() const
    {
        auto* s = ed.synth();
        return s != nullptr && s->isSampleOsc (osc) ? juce::StringArray { "SAMPLE", "PLAYBACK", "PITCH", "LOOP", "GRANULAR" } : juce::StringArray { "WAVE", "UNISON", "HARM", "FM", "WS" };
    }
    void setType (int t)
    {
        auto* s = ed.synth();
        if (s == nullptr) return;
        ed.engine().checkpoint();
        s->set (rig::SynthBlock::oscParam (osc, rig::SynthBlock::oType), (float) t);
        // a sample oscillator with nothing chosen yet: Synsmith's first sound
        s->touched();
        ed.engine().markDirty();
        tab = 0;
        build();
    }
    void build()
    {
        knobs.clear();
        auto* s = ed.synth();
        if (s == nullptr) return;
        const bool smp = s->isSampleOsc (osc);
        waveBtn.setToggleState (! smp, juce::dontSendNotification);
        sampleBtn.setToggleState (smp, juce::dontSendNotification);
        const auto names = pageNames();
        tab = juce::jlimit (0, 4, tab);
        for (int i = 0; i < 5; ++i)
        {
            tabBtns[i]->setButtonText (names[i]);
            tabBtns[i]->setToggleState (i == tab, juce::dontSendNotification);
        }
        for (int p : s->pageParams (osc, names[tab])) addKnob (*s, p);
        const int base = osc == 0 ? rig::SynthBlock::pTableA : rig::SynthBlock::pTableB;
        level = addKnob (*s, base + 6, "Level");
        pan = addKnob (*s, base + 7, "Pan");
        resized();
        repaint();
    }
    Knob* addKnob (rig::Block& b, int p, const juce::String& label = {})
    {
        auto* k = knobs.add (new Knob (ed, b, p, label));
        addAndMakeVisible (k);
        return k;
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 8);
        auto head = r.removeFromTop (24);
        head.removeFromLeft (70);
        waveBtn.setBounds (head.removeFromLeft (58)); head.removeFromLeft (2);
        sampleBtn.setBounds (head.removeFromLeft (64)); head.removeFromLeft (2);
        typeLock.setBounds (head.removeFromLeft (24)); head.removeFromLeft (8);
        tools.setBounds (head.removeFromRight (52));
        head.removeFromRight (8);
        srcBtn.setBounds (head.removeFromRight (juce::jmin (220, head.getWidth() - 26)));
        head.removeFromRight (2);
        srcLock.setBounds (head.removeFromRight (24));
        r.removeFromTop (6);
        auto knobsRow = r.removeFromBottom (84);
        auto tabsRow = r.removeFromBottom (26);
        r.removeFromBottom (6);
        display = r;
        const int tw = tabsRow.getWidth() / 5;
        for (auto* t : tabBtns) t->setBounds (tabsRow.removeFromLeft (tw).reduced (1, 1));
        // level and pan at the right of the knobs, the page's knobs before them
        auto lp = knobsRow.removeFromRight (120);
        if (level != nullptr) level->setBounds (lp.removeFromLeft (60));
        if (pan != nullptr) pan->setBounds (lp);
        knobsRow.removeFromRight (8);
        int count = 0;
        for (auto* k : knobs) if (k != level && k != pan) ++count;
        float units = 0;
        for (auto* k : knobs) if (k != level && k != pan) units += k->isSwitch() ? 1.4f : 1.0f;
        const float uw = (float) knobsRow.getWidth() / juce::jmax (1.0f, units);
        for (auto* k : knobs)
        {
            if (k == level || k == pan) continue;
            const int w = juce::roundToInt (uw * (k->isSwitch() ? 1.4f : 1.0f));
            auto cell = knobsRow.removeFromLeft (w);
            k->setBounds (k->isSwitch() ? cell.withSizeKeepingCentre (juce::jmin (w, 96), 46).translated (0, -6) : cell.withSizeKeepingCentre (juce::jmin (w, 96), cell.getHeight()));
        }
        juce::ignoreUnused (count);
    }
    void paint (juce::Graphics& g) override
    {
        card (g, getLocalBounds().toFloat());
        auto* s = ed.synth();
        if (s == nullptr) return;
        {
            // its light: on / off, like an effect's
            const bool onNow = s->getBase (rig::SynthBlock::oscOnParam (osc)) > 0.5f;
            const auto led = ledR().toFloat().withSizeKeepingCentre (9.0f, 9.0f);
            if (onNow) { g.setColour (keyAccent.withAlpha (0.3f)); g.fillEllipse (led.expanded (3.5f)); }
            g.setColour (onNow ? keyAccent.brighter (0.25f) : col::dim);
            g.fillEllipse (led);
            g.setColour (onNow ? keyAccent : col::muted);
            g.setFont (Fonts::ui (11.0f, true));
            g.drawText (osc == 0 ? "OSC A" : "OSC B", ledR().withX (ledR().getRight() + 4).withWidth (50), juce::Justification::centredLeft);
        }
        auto d = display.toFloat();
        g.setColour (col::lane);
        g.fillRoundedRectangle (d, 4.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (d.reduced (0.5f), 4.0f, 1.0f);
        g.saveState();
        g.reduceClipRegion (display.reduced (1));
        if (s->isSampleOsc (osc)) paintSample (g, d, *s); else paintTable (g, d, *s);
        g.restoreState();
        {
            const auto t = s->isSampleOsc (osc) ? (s->sampleFor (osc) != nullptr ? s->sampleFor (osc)->name : juce::String ("Choose a sound")) : s->tableName (osc);
            if (srcBtn.getText() != t) srcBtn.setText (t, juce::dontSendNotification);
        }
        // the knobs' area: a faint well under the tab's knobs
        if (s->get (osc == 0 ? rig::SynthBlock::pLevelA : rig::SynthBlock::pLevelB) < 0.5f)
        {
            g.setColour (col::muted);
            g.setFont (Fonts::ui (11.0f));
            g.drawText ("Level 0: this oscillator is silent", display.reduced (10, 6), juce::Justification::topLeft);
        }
    }
    juce::Rectangle<int> ledR() const { return { 12, 12, 14, 16 }; }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! juce::Rectangle<int> (8, 6, 64, 28).contains (e.getPosition())) return;
        if (auto* s = ed.synth())
        {
            ed.engine().checkpoint();
            const int p = rig::SynthBlock::oscOnParam (osc);
            s->set (p, s->getBase (p) > 0.5f ? 0.0f : 1.0f);
            s->touched();
            ed.engine().markDirty();
            repaint();
        }
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        auto* s = ed.synth();
        if (s != nullptr && s->getBase (rig::SynthBlock::oscOnParam (osc)) < 0.5f)
        {
            g.setColour (col::card.withAlpha (0.55f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().withTrimmedTop (34.0f).reduced (1.0f), 6.0f);
        }
    }
    void paintTable (juce::Graphics& g, juce::Rectangle<float> d, rig::SynthBlock& syn)
    {
        const auto* t = syn.tableFor (osc);
        if (t == nullptr) return;
        const float pos = syn.livePosition (osc);
        const int frames = t->frames;
        const int layers = juce::jmin (frames, 16);
        auto draw = [&] (int f, float depth, juce::Colour c, float w)
        {
            const float* x = t->frame (f);
            juce::Path p;
            const float ox = d.getX() + 10.0f + depth * 26.0f, oy = d.getCentreY() + 8.0f - depth * 22.0f;
            const float ww = d.getWidth() - 46.0f, hh = d.getHeight() * 0.32f;
            for (int i = 0; i <= 128; ++i)
            {
                const float v = x[(size_t) juce::jmin (rig::Wavetable::size - 1, i * rig::Wavetable::size / 128)];
                const float px = ox + ww * (float) i / 128.0f, py = oy - v * hh;
                if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
            }
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (w));
        };
        for (int l = layers - 1; l >= 0; --l)
            draw (frames <= 1 ? 0 : l * (frames - 1) / juce::jmax (1, layers - 1), (float) l / (float) juce::jmax (1, layers), col::muted.withAlpha (0.12f), 1.0f);
        const int cur = juce::jlimit (0, frames - 1, juce::roundToInt (pos * (float) (frames - 1)));
        draw (cur, pos * (float) (layers - 1) / (float) juce::jmax (1, layers), keyAccent, 2.0f);
        g.setColour (col::muted);
        g.setFont (Fonts::mono (9.5f));
        g.drawText (juce::String (cur + 1) + " / " + juce::String (frames), d.reduced (8.0f, 4.0f), juce::Justification::bottomRight);
    }
    void paintSample (juce::Graphics& g, juce::Rectangle<float> d, rig::SynthBlock& syn)
    {
        const auto* S = syn.sampleFor (osc);
        if (S == nullptr || S->peaks.empty())
        {
            g.setColour (col::muted);
            g.setFont (Fonts::ui (12.0f));
            g.drawText ("Choose a sound: the banks (strings, keys, brass, woodwinds...) or your own file", d.toNearestInt(), juce::Justification::centred);
            return;
        }
        auto P_ = [this, &syn] (int kk) { return syn.getBase (rig::SynthBlock::oscParam (osc, kk)); };
        const float a = P_ (rig::SynthBlock::oSStart) * 0.01f, b = juce::jmax (a + 0.001f, P_ (rig::SynthBlock::oSEnd) * 0.01f);
        const float la = a + (b - a) * P_ (rig::SynthBlock::oLStart) * 0.01f, lb = a + (b - a) * P_ (rig::SynthBlock::oLEnd) * 0.01f;
        const bool loops = juce::roundToInt (P_ (rig::SynthBlock::oSMode)) == 2 && P_ (rig::SynthBlock::oLoop) > 0.5f;
        const bool gran = P_ (rig::SynthBlock::oGran) > 0.5f;
        auto xAt = [&d] (float t) { return d.getX() + d.getWidth() * t; };
        // outside the start / end: dimmed
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (d.getX(), d.getY(), xAt (a) - d.getX(), d.getHeight()));
        g.fillRect (juce::Rectangle<float> (xAt (b), d.getY(), d.getRight() - xAt (b), d.getHeight()));
        if (loops)
        {
            g.setColour (col::warn.withAlpha (0.08f));
            g.fillRect (juce::Rectangle<float> (xAt (la), d.getY(), xAt (lb) - xAt (la), d.getHeight()));
        }
        const int n = (int) S->peaks.size();
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) n;
            const float x = xAt (t), h = d.getHeight() * 0.42f * S->peaks[(size_t) i];
            g.setColour ((t >= a && t <= b ? keyAccent : col::dim).withAlpha (0.8f));
            g.fillRect (x, d.getCentreY() - h, juce::jmax (1.0f, d.getWidth() / (float) n), h * 2.0f);
        }
        g.setColour (col::bright.withAlpha (0.7f));
        g.drawVerticalLine ((int) xAt (a), d.getY(), d.getBottom());
        g.drawVerticalLine ((int) xAt (b), d.getY(), d.getBottom());
        if (loops) { g.setColour (col::warn); g.drawVerticalLine ((int) xAt (la), d.getY(), d.getBottom()); g.drawVerticalLine ((int) xAt (lb), d.getY(), d.getBottom()); }
        if (gran)
        {
            const float gp = a + (b - a) * P_ (rig::SynthBlock::oGPos) * 0.01f, gr = (b - a) * P_ (rig::SynthBlock::oGPosRand) * 0.01f;
            g.setColour (col::claude.withAlpha (0.2f));
            g.fillRect (juce::Rectangle<float> (xAt (gp - gr * 0.5f), d.getY(), juce::jmax (2.0f, xAt (gp + gr * 0.5f) - xAt (gp - gr * 0.5f)), d.getHeight()));
            g.setColour (col::claude);
            g.drawVerticalLine ((int) xAt (gp), d.getY(), d.getBottom());
        }
        if (const float ph = syn.samplePlayhead (osc); ph >= 0.0f)
        {
            g.setColour (col::bright);
            g.drawVerticalLine ((int) xAt (ph), d.getY(), d.getBottom());
        }
        g.setColour (col::muted);
        g.setFont (Fonts::mono (9.5f));
        g.drawText ("root " + rig::keys::noteName (juce::roundToInt (P_ (rig::SynthBlock::oRoot))), d.reduced (8.0f, 4.0f), juce::Justification::bottomRight);
    }
    void tableMenu()
    {
        auto* syn = ed.synth();
        if (syn == nullptr) return;
        juce::PopupMenu m, factory;
        const auto names = rig::Wavetable::factoryNames();
        const int pTable = osc == 0 ? rig::SynthBlock::pTableA : rig::SynthBlock::pTableB;
        for (int i = 0; i < names.size(); ++i) factory.addItem (1 + i, names[i], true, syn->getChoice (pTable) == i);
        m.addSubMenu ("Synsmith tables", factory);
        std::map<juce::String, juce::PopupMenu> cats;
        std::vector<juce::String> refs;
        for (auto& e : rig::keys::banks())
            if (! e.sample) { refs.push_back (e.ref()); cats[e.category].addItem (1000 + (int) refs.size() - 1, e.name, true, syn->userRef (osc) == "bank:" + e.ref()); }
        for (auto& c : rig::keys::bankCategories (false)) m.addSubMenu (c, cats[c]);
        m.addSeparator();
        m.addItem (5000, "Load a wavetable file (.wav)...");
        juce::Component::SafePointer<OscPanel> safe (this);
        const int o = osc;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&srcBtn), [safe, o, refs, pTable] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto* s = safe->ed.synth();
            if (s == nullptr) return;
            safe->ed.engine().checkpoint();
            if (r < 1000) s->set (pTable, (float) (r - 1));
            else if (r < 5000) s->loadBankTable (refs[(size_t) (r - 1000)], o);
            else
            {
                auto fc = std::make_shared<juce::FileChooser> ("A wavetable", juce::File(), "*.wav");
                fc->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, fc, o] (const juce::FileChooser& f)
                {
                    if (safe == nullptr || f.getResult() == juce::File()) return;
                    juce::String err;
                    if (auto* s2 = safe->ed.synth()) s2->loadWavetable (f.getResult(), o, err);
                    safe->ed.engine().markDirty();
                });
                return;
            }
            s->touched();
            safe->ed.engine().markDirty();
            safe->repaint();
        });
    }
    void sampleMenu()
    {
        auto* syn = ed.synth();
        if (syn == nullptr) return;
        juce::PopupMenu m, factory;
        const auto names = rig::SamplerBlock::factoryNames();
        for (int i = 0; i < names.size(); ++i) factory.addItem (1 + i, names[i]);
        m.addSubMenu ("Synsmith sounds", factory);
        std::map<juce::String, juce::PopupMenu> cats;
        std::vector<juce::String> refs;
        for (auto& e : rig::keys::banks())
            if (e.sample) { refs.push_back (e.ref()); cats[e.category].addItem (1000 + (int) refs.size() - 1, e.name + "   (" + rig::keys::noteName (e.root) + ")", true, syn->sampleRef (osc) == "bank:" + e.ref()); }
        for (auto& c : rig::keys::bankCategories (true)) m.addSubMenu (c, cats[c]);
        m.addSeparator();
        {
            // Paulstretch: this sound, stretched (no change of pitch) into a texture or a pad
            juce::PopupMenu st;
            const float now = syn->sampleStretch (osc);
            static const float factors[] { 2.0f, 4.0f, 8.0f, 16.0f, 32.0f };
            static const char* smooth[] { "grainy", "smooth", "washed" };
            st.addItem (6000, "Off (the original)", now > 1.001f, now <= 1.001f);
            for (int f = 0; f < 5; ++f)
            {
                st.addSectionHeader (juce::String ((int) factors[f]) + "x longer");
                for (int w = 0; w < 3; ++w)
                    st.addItem (6001 + f * 3 + w, juce::String ((int) factors[f]) + "x, " + smooth[w], true, std::abs (now - factors[f]) < 0.01f);
            }
            m.addSubMenu ("Stretch (Paulstretch)" + (now > 1.001f ? juce::String (": ") + juce::String (now, 0) + "x" : juce::String()), st);
        }
        m.addItem (5000, "Load a sound file...");
        juce::Component::SafePointer<OscPanel> safe (this);
        const int o = osc;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&srcBtn), [safe, refs, o] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto* s = safe->ed.synth();
            if (s == nullptr) return;
            safe->ed.engine().checkpoint();
            if (r >= 6000)
            {
                static const float factors[] { 2.0f, 4.0f, 8.0f, 16.0f, 32.0f };
                static const float windows[] { 0.08f, 0.25f, 0.6f };
                juce::MouseCursor::showWaitCursor();
                const bool ok = r == 6000 ? s->stretchSample (o, 1.0f) : s->stretchSample (o, factors[(r - 6001) / 3], windows[(r - 6001) % 3]);
                juce::MouseCursor::hideWaitCursor();
                if (! ok) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "Stretch", "Couldn't stretch that sound (load a sample on this oscillator first).");
                s->touched();
                safe->ed.engine().markDirty();
                safe->repaint();
                return;
            }
            if (r < 1000) s->set (rig::SynthBlock::oscParam (o, rig::SynthBlock::oSrc), (float) (r - 1));
            else if (r < 5000) s->loadBankSample (refs[(size_t) (r - 1000)], o);
            else
            {
                auto fc = std::make_shared<juce::FileChooser> ("A sound", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
                fc->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, fc, o] (const juce::FileChooser& f)
                {
                    if (safe == nullptr || f.getResult() == juce::File()) return;
                    juce::String err;
                    if (auto* s2 = safe->ed.synth()) s2->loadSample (f.getResult(), o, err);
                    safe->ed.engine().markDirty();
                });
                return;
            }
            s->touched();
            safe->ed.engine().markDirty();
            safe->repaint();
        });
    }
    void tick()
    {
        for (auto* k : knobs) { k->sync(); k->repaint(); }
        repaint (display);
        tools.repaint();
        // the type changed elsewhere (a dice, a patch): new pages
        if (auto* s = ed.synth(); s != nullptr && s->isSampleOsc (osc) != sampleBtn.getToggleState()) build();
    }
    SynsmithEditor& ed;
    const int osc;
    int tab = 0;
    PanelTools tools;
    juce::TextButton waveBtn { "WAVE" }, sampleBtn { "SAMPLE" };
    MenuCombo srcBtn;
    /** Keeps this oscillator's wavetable or sample (and wave / sample) while the dice roll everything else in it. */
    struct SourceLock : juce::Component, juce::TooltipClient
    {
        explicit SourceLock (SynsmithEditor& e) : ed (e) {}
        SynsmithEditor& ed;
        juce::String key,
            lockedTip { "Sound locked: the dice keep this wavetable / sample and roll the rest of the oscillator (click to unlock)" },
            openTip { "Lock the sound: the dice keep this wavetable / sample and roll the rest of the oscillator" };
        void paint (juce::Graphics& g) override
        {
            const bool on = ed.isLocked (key);
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            icons::drawGlyphButton (g, r, on ? icons::LockClosed : icons::LockOpen, false, isMouseOver(), false, col::warn);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseDown (const juce::MouseEvent&) override { ed.toggleLock (key); repaint(); }
        juce::String getTooltip() override
        {
            return ed.isLocked (key) ? lockedTip : openTip;
        }
    } srcLock { ed }, typeLock { ed };
    juce::OwnedArray<juce::TextButton> tabBtns;
    juce::OwnedArray<Knob> knobs;
    Knob* level = nullptr;
    Knob* pan = nullptr;
    juce::Rectangle<int> display;
};

//==============================================================================
/** The synth's output, lying down at the foot of the master panel: its level as a meter, the fader's handle
    over it (drag sideways; double-click: -6 dB). */
class KeysOutputBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    KeysOutputBar (SynsmithEditor& e) : ed (e) { setTooltip ("Output: the synth's level (drag sideways, Shift: fine; double-click: its default). The bar shows what it plays."); }
    rig::Block* block = nullptr;
    int param = -1;
    void tick()
    {
        if (block == nullptr) return;
        const float pk = block->peakOut.exchange (0.0f);
        shown = juce::jmax (pk, shown * 0.82f);
        if (pk >= held) { held = pk; holdTicks = 30; } else if (--holdTicks <= 0) held *= 0.9f;
        repaint();
    }
    juce::Rectangle<float> track() const { return getLocalBounds().toFloat().withTrimmedLeft (58.0f).withTrimmedRight (62.0f).withSizeKeepingCentre (getWidth() - 120.0f, 10.0f); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::muted);
        g.setFont (Fonts::ui (9.5f, true));
        g.drawText ("OUTPUT", r.withWidth (56.0f), juce::Justification::centredLeft);
        if (block == nullptr || param < 0) return;
        const auto t = track();
        g.setColour (juce::Colour (0xff0B0D10));
        g.fillRoundedRectangle (t.expanded (0.0f, 3.0f), 4.0f);
        auto xOfDb = [&t] (float db) { return t.getX() + (juce::jlimit (-60.0f, 6.0f, db) + 60.0f) / 66.0f * t.getWidth(); };
        const float lvl = juce::Decibels::gainToDecibels (shown, -100.0f);
        if (lvl > -60.0f)
        {
            juce::ColourGradient grad (keyAccent.withMultipliedBrightness (0.7f), t.getX(), 0.0f, col::rec, xOfDb (0.0f), 0.0f, false);
            grad.addColour (0.85, keyAccent);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (t.withRight (xOfDb (lvl)).reduced (0.0f, 1.0f), 2.0f);
        }
        if (held > 1.0e-4f) { g.setColour (held >= 1.0f ? col::rec : col::text.withAlpha (0.7f)); g.fillRect (xOfDb (juce::Decibels::gainToDecibels (held)) - 0.75f, t.getY(), 1.5f, t.getHeight()); }
        g.setColour (col::line2);
        for (float db : { -48.0f, -36.0f, -24.0f, -12.0f, 0.0f }) g.fillRect (xOfDb (db), t.getBottom() + 3.0f, 1.0f, db == 0.0f ? 4.0f : 2.5f);
        // the fader's handle: where the Level sits on the same scale
        const float v = block->getBase (param);
        const float hx = xOfDb (v);
        g.setColour (isMouseOverOrDragging() ? col::bright : col::text);
        g.fillRoundedRectangle (hx - 3.0f, t.getY() - 6.0f, 6.0f, t.getHeight() + 12.0f, 2.0f);
        g.setColour (juce::Colour (0xff0B0D10));
        g.fillRect (hx - 0.5f, t.getY() - 3.0f, 1.0f, t.getHeight() + 6.0f);
        g.setColour (held >= 1.0f ? col::rec : col::text);
        g.setFont (Fonts::mono (10.0f));
        g.drawText (block->formatValue (param, v), r.withTrimmedLeft (r.getWidth() - 60.0f), juce::Justification::centredRight);
    }
    void mouseDown (const juce::MouseEvent&) override { if (block == nullptr) return; ed.engine().checkpoint(); startV = block->getBase (param); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (block == nullptr || param < 0) return;
        const auto& s = block->getSpecs()[(size_t) param];
        const float perPx = 66.0f / juce::jmax (40.0f, track().getWidth()) * (e.mods.isShiftDown() ? 0.2f : 1.0f);
        block->set (param, juce::jlimit (s.min, s.max, std::round ((startV + (float) e.getDistanceFromDragStartX() * perPx) * 10.0f) / 10.0f));
        block->touched();
        ed.engine().markDirty();
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (block == nullptr || param < 0) return;
        ed.engine().checkpoint();
        block->set (param, block->getSpecs()[(size_t) param].def);
        block->touched();
        ed.engine().markDirty();
        repaint();
    }
private:
    SynsmithEditor& ed;
    float shown = 0, held = 0, startV = 0;
    int holdTicks = 0;
};

//==============================================================================
/** The front page: oscillators A and B, then the filter, the two envelopes and the master; the modulation sources below. */
class SynsmithEditor::SynthPage : public SynsmithEditor::Page
{
public:
    explicit SynthPage (SynsmithEditor& e) : Page (e), oscA (e, 0), oscB (e, 1), filterG (e), ampG (e, "attack", "decay", "sustain", "release", keyAccent),
                                             envG (e, "matk", "mdec", "msus", "mrel", col::claude),
                                             filterTools (e, "filter"), ampTools (e, "amp"), envTools (e, "env2"), masterTools (e, "master")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &oscA, &oscB, &filterG, &ampG, &envG, &filterTools, &ampTools, &envTools, &masterTools, &ftype })
            addAndMakeVisible (c);
        ftype.addSectionHeading ("Type");
        ftype.addItemList (rig::keys::filterTypes(), 1);
        {
            // and the presets, by family, in the same drop-down
            auto* root = ftype.getRootMenu();
            root->addSectionHeader ("Presets");
            std::map<juce::String, juce::PopupMenu> groups;
            juce::StringArray order;
            const auto& list = filterPresets();
            for (int i = 0; i < (int) list.size(); ++i) { groups[list[(size_t) i].group].addItem (1000 + i, list[(size_t) i].name); order.addIfNotAlreadyThere (list[(size_t) i].group); }
            for (auto& gname : order) root->addSubMenu (gname, groups[gname]);
        }
        ftype.setTooltip ("The filter: its type, or a preset (type and settings together)");
        playSwitch.setTooltip ("How it plays: Poly (chords), Mono (one note, retriggered), Legato (one note, glides without retriggering)");
        playSwitch.onChange = [this] (int i)
        {
            auto* s = ed.source();
            if (s == nullptr || playParam < 0) return;
            ed.engine().checkpoint();
            s->set (playParam, (float) i);
            s->onChoiceChanged (playParam);
            s->touched();
            ed.engine().markDirty();
        };
        addChildComponent (playSwitch);
        addChildComponent (outBar);
        ftype.onChange = [this]
        {
            auto* s = ed.source();
            if (s == nullptr || syncing) return;
            const int id = ftype.getSelectedId();
            ed.engine().checkpoint();
            if (id >= 1000)
            {
                const auto& fp = filterPresets()[(size_t) (id - 1000)];
                setByName (*s, "ftype", fp.type);
                s->set (paramIndex (*s, "cutoff"), fp.cutoff);
                s->set (paramIndex (*s, "res"), fp.res);
                s->set (paramIndex (*s, "fdrive"), fp.drive);
                s->set (paramIndex (*s, "keytrack"), fp.key);
                s->set (paramIndex (*s, "fenv"), fp.env);
                lastPreset = fp.name;
            }
            else { s->set (paramIndex (*s, "ftype"), (float) (id - 1)); lastPreset.clear(); }
            s->touched();
            ed.engine().markDirty();
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SynthPage> (this)] { if (safe != nullptr) safe->syncFilter(); });
        };
    }
    void build() override
    {
        clearKnobs();
        chips.clear();
        legacy.clear();
        auto* src = ed.source();
        const bool full = ed.synth() != nullptr;
        for (auto* c : std::initializer_list<juce::Component*> { &oscA, &oscB, &filterG, &ampG, &envG, &filterTools, &ampTools, &envTools, &masterTools, &ftype, &outBar, &playSwitch })
            c->setVisible (full);
        if (full)
        {
            oscA.build();
            oscB.build();
            auto add = [this, src] (std::vector<Knob*>& list, std::initializer_list<const char*> ids, std::initializer_list<const char*> labels = {})
            {
                list.clear();
                auto lb = labels.begin();
                for (auto* id : ids)
                {
                    const juce::String label = lb != labels.end() ? juce::String (*lb++) : juce::String();
                    if (auto* k = knob (*src, paramIndex (*src, id), label)) list.push_back (k);
                }
            };
            // cutoff / resonance and the envelopes' times are their graphs' dots
            add (filterKnobs, { "fdrive", "keytrack", "fenv" }, { "Drive", "Key track", "Env amount" });
            add (ampKnobs, { "velocity" }, { "Velocity" });
            add (envKnobs, { "posenv" }, { "> Wave position" });
            add (masterKnobs, { "mpan", "mix", "transpose", "glide", "bend", "voices", "sub", "suboct", "noise" },
                 { "Pan", "Mix A/B", "Transp", "Glide", "Bend", "Voices", "Sub", "Sub Oct", "Noise" });
            outBar.block = src;
            outBar.param = paramIndex (*src, "level");
            playParam = paramIndex (*src, "vmode");
            playSwitch.setSelected (playParam >= 0 ? src->getChoice (playParam) : 0);
        }
        else if (src != nullptr)
        {
            // a Synth Engine or a Sampler: its knobs, in its own groups
            if (auto* en = dynamic_cast<rig::EngineBlock*> (src)) shownEngine = en->getChoice (rig::EngineBlock::pEngine);
            for (auto& [title, ps] : src->panelGroups())
            {
                Legacy l;
                l.title = title;
                for (int p : ps) if (auto* k = knob (*src, p)) l.knobs.push_back (k);
                legacy.push_back (l);
            }
        }
        for (int s = 0; s < 7; ++s)
        {
            auto* c = chips.add (new SourceChip (ed, s));
            c->onClick = [this] (int) { ed.showPage (2); };
            addAndMakeVisible (c);
        }
        syncFilter();
        resized();
    }
    void syncFilter()
    {
        if (auto* s = ed.source())
        {
            const juce::ScopedValueSetter<bool> sv (syncing, true);
            const auto typeName = rig::keys::filterTypes()[s->getChoice (paramIndex (*s, "ftype"))];
            const auto shown = lastPreset.isNotEmpty() ? typeName + "  -  " + lastPreset : typeName;
            if (ftype.getText() != shown) ftype.setText (shown, juce::dontSendNotification);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto strip = r.removeFromBottom (40);
        r.removeFromBottom (8);
        stripR = strip;
        {
            auto s = strip.reduced (12, 6).withTrimmedLeft (120);
            const int w = juce::jmin (120, chips.isEmpty() ? 0 : (s.getWidth() - 6 * (chips.size() - 1)) / juce::jmax (1, chips.size()));
            for (auto* c : chips) { c->setBounds (s.removeFromLeft (w)); s.removeFromLeft (6); }
        }
        auto layRow = [] (juce::Rectangle<int> row, std::vector<Knob*>& ks, int maxKnob)
        {
            // a selector takes more room, a fader less
            float units = 0;
            for (auto* k : ks) units += k->isSwitch() ? 1.8f : k->isFader() ? 0.8f : 1.0f;
            const float uw = (float) row.getWidth() / juce::jmax (1.0f, units);
            for (auto* k : ks)
            {
                const int w = juce::roundToInt (uw * (k->isSwitch() ? 1.8f : k->isFader() ? 0.8f : 1.0f));
                auto cell = row.removeFromLeft (w);
                if (k->isSwitch()) k->setBounds (cell.withSizeKeepingCentre (juce::jmin (w - 6, 170), 46));
                else k->setBounds (cell.withSizeKeepingCentre (juce::jmin (w, maxKnob), juce::jmin (cell.getHeight(), k->isFader() ? 150 : maxKnob + 26)));
            }
        };
        if (dynamic_cast<rig::EngineBlock*> (ed.source()) != nullptr && legacy.size() >= 4)
        {
            // a Synth Engine: the engine and the filter across the top, the envelopes, pitch and voice below
            auto find = [this] (const char* t) -> Legacy* { for (auto& l : legacy) if (l.title.equalsIgnoreCase (t)) return &l; return nullptr; };
            const int gap = 8;
            auto top = r.removeFromTop (r.getHeight() * 52 / 100);
            r.removeFromTop (gap);
            std::vector<Legacy*> topRow { find ("ENGINE"), find ("FILTER") }, bottom;
            for (auto& l : legacy) if (&l != topRow[0] && &l != topRow[1]) bottom.push_back (&l);
            if (topRow[0] != nullptr) { topRow[0]->r = top.removeFromLeft (top.getWidth() * 60 / 100); top.removeFromLeft (gap); }
            if (topRow[1] != nullptr) topRow[1]->r = top;
            const int bw = (r.getWidth() - gap * ((int) bottom.size() - 1)) / juce::jmax (1, (int) bottom.size());
            for (auto* l : bottom) { l->r = r.removeFromLeft (bw); r.removeFromLeft (gap); }
            for (auto& l : legacy)
            {
                auto in = l.r.reduced (12, 10).withTrimmedTop (24);
                if (&l == topRow[0] && ! l.knobs.empty() && l.knobs.front()->isSwitch())
                {
                    // the engine's name: a wide selector on its own line, then its eight knobs
                    l.knobs.front()->setBounds (in.removeFromTop (46).removeFromLeft (220));
                    std::vector<Knob*> rest (l.knobs.begin() + 1, l.knobs.end());
                    const int half = (int) rest.size() > 6 ? ((int) rest.size() + 1) / 2 : (int) rest.size();
                    std::vector<Knob*> a (rest.begin(), rest.begin() + half), b (rest.begin() + half, rest.end());
                    if (b.empty()) layRow (in, a, 84);
                    else { const int rh = in.getHeight() / 2; layRow (in.removeFromTop (rh), a, 74); layRow (in, b, 74); }
                }
                else if ((int) l.knobs.size() > 5 && l.r.getWidth() < 420)
                {
                    std::vector<Knob*> a (l.knobs.begin(), l.knobs.begin() + ((int) l.knobs.size() + 1) / 2), b (l.knobs.begin() + ((int) l.knobs.size() + 1) / 2, l.knobs.end());
                    const int rh = in.getHeight() / 2;
                    layRow (in.removeFromTop (rh), a, 62);
                    layRow (in, b, 62);
                }
                else layRow (in, l.knobs, 70);
            }
            return;
        }
        if (ed.synth() == nullptr)
        {
            // the older layout: groups in rows
            auto rows = r;
            const int perRow = 3, n = (int) legacy.size();
            const int rh = n > 0 ? (rows.getHeight() - 8 * ((n + perRow - 1) / perRow - 1)) / juce::jmax (1, (n + perRow - 1) / perRow) : 0;
            for (int i = 0; i < n; ++i)
            {
                auto& l = legacy[(size_t) i];
                const int w = (rows.getWidth() - 8 * (perRow - 1)) / perRow;
                l.r = { rows.getX() + (i % perRow) * (w + 8), rows.getY() + (i / perRow) * (rh + 8), w, rh };
                auto in = l.r.reduced (10, 8).withTrimmedTop (24);
                const int kw = in.getWidth() / juce::jmax (1, (int) l.knobs.size());
                for (auto* k : l.knobs) k->setBounds (in.removeFromLeft (kw).withSizeKeepingCentre (kw, juce::jmin (84, in.getHeight())));
            }
            return;
        }
        const int gap = 8;
        auto top = r.removeFromTop (r.getHeight() * 54 / 100);
        r.removeFromTop (gap);
        oscA.setBounds (top.removeFromLeft ((top.getWidth() - gap) / 2));
        top.removeFromLeft (gap);
        oscB.setBounds (top);
        auto bottom = r;
        const int w = (bottom.getWidth() - 3 * gap) / 4;
        filterR = bottom.removeFromLeft (w + 30); bottom.removeFromLeft (gap);
        ampR = bottom.removeFromLeft (w - 10); bottom.removeFromLeft (gap);
        envR = bottom.removeFromLeft (w - 10); bottom.removeFromLeft (gap);
        masterR = bottom;
        auto panel = [] (juce::Rectangle<int> a, PanelTools& t) { t.setBounds (a.reduced (10, 8).removeFromTop (20).removeFromRight (48)); return a.reduced (10, 8).withTrimmedTop (26); };
        auto layKnobs = [] (juce::Rectangle<int> row, std::vector<Knob*>& ks)
        {
            // a selector takes a little more room, and sits level with the knobs' centres
            float units = 0;
            for (auto* k : ks) units += k->isSwitch() ? 1.5f : 1.0f;
            const float uw = (float) row.getWidth() / juce::jmax (1.0f, units);
            for (auto* k : ks)
            {
                const int w = juce::roundToInt (uw * (k->isSwitch() ? 1.5f : 1.0f));
                auto cell = row.removeFromLeft (w);
                if (k->isSwitch()) k->setBounds (cell.withSizeKeepingCentre (juce::jmin (w, 96), 46).translated (0, -6));
                else k->setBounds (cell.withSizeKeepingCentre (juce::jmin (w, 64), juce::jmin (cell.getHeight(), 170)));
            }
        };
        {
            auto in = panel (filterR, filterTools);
            auto hr = filterR.reduced (10, 8).removeFromTop (20).withTrimmedLeft (60).withTrimmedRight (56);
            ftype.setBounds (hr);
            layKnobs (in.removeFromRight (156), filterKnobs);
            in.removeFromRight (8);
            filterG.setBounds (in);
        }
        {
            auto in = panel (ampR, ampTools);
            layKnobs (in.removeFromRight (58), ampKnobs);
            in.removeFromRight (8);
            ampG.setBounds (in);
        }
        {
            auto in = panel (envR, envTools);
            layKnobs (in.removeFromRight (58), envKnobs);
            in.removeFromRight (8);
            envG.setBounds (in);
        }
        {
            auto in = panel (masterR, masterTools);
            // Poly / Mono / Legato: three little buttons by the title; two rows of knobs; the output across the foot
            playSwitch.setBounds (masterR.reduced (10, 8).removeFromTop (20).withTrimmedLeft (64).withTrimmedRight (56).removeFromLeft (150));
            outBar.setBounds (in.removeFromBottom (26));
            in.removeFromBottom (4);
            const int half = juce::jmin (5, (int) masterKnobs.size());
            std::vector<Knob*> a (masterKnobs.begin(), masterKnobs.begin() + juce::jmin (half, (int) masterKnobs.size())), b (masterKnobs.begin() + juce::jmin (half, (int) masterKnobs.size()), masterKnobs.end());
            const int rh = in.getHeight() / 2;
            layKnobs (in.removeFromTop (rh), a);
            layKnobs (in, b);
        }
    }
    void paint (juce::Graphics& g) override
    {
        if (ed.source() == nullptr)
        {
            g.setColour (col::muted);
            g.setFont (Fonts::ui (14.0f));
            g.drawText ("This patch has no Synth. Pick a sound above.", getLocalBounds(), juce::Justification::centred);
            return;
        }
        if (ed.synth() == nullptr)
            for (auto& l : legacy) card (g, l.r.toFloat(), l.title, l.title.containsIgnoreCase ("engine") ? keyAccent : col::text);
        else
        {
            card (g, filterR.toFloat(), "FILTER");
            card (g, ampR.toFloat(), "AMP ENV");
            card (g, envR.toFloat(), "ENV 2", col::claude);
            card (g, masterR.toFloat(), "MASTER");
        }
        card (g, stripR.toFloat());
        g.setColour (col::muted);
        g.setFont (Fonts::ui (10.0f, true));
        g.drawText ("MODULATION", stripR.reduced (14, 0).removeFromLeft (110), juce::Justification::centredLeft);
        g.setFont (Fonts::ui (9.5f));
        g.setColour (col::dim);
        g.drawText ("drag onto a knob", stripR.reduced (14, 0), juce::Justification::centredRight);
    }
    void tick() override
    {
        Page::tick();
        // a Synth Engine layer: its knobs are named after the engine, so a new engine is a new page
        if (auto* en = dynamic_cast<rig::EngineBlock*> (ed.source()); en != nullptr && en->getChoice (rig::EngineBlock::pEngine) != shownEngine)
        {
            build();
            return;
        }
        if (ed.synth() != nullptr)
        {
            oscA.tick(); oscB.tick(); syncFilter(); filterG.repaint(); ampG.repaint(); envG.repaint(); outBar.tick();
            if (auto* s = ed.source(); s != nullptr && playParam >= 0 && s->getChoice (playParam) != playSwitch.getSelected()) playSwitch.setSelected (s->getChoice (playParam));
        }
        for (auto* c : chips) c->repaint();
    }
    OscPanel oscA, oscB;
    FilterGraph filterG;
    EnvGraph ampG, envG;
    PanelTools filterTools, ampTools, envTools, masterTools;
    juce::ComboBox ftype;
    juce::String lastPreset;
    bool syncing = false;
    std::vector<Knob*> filterKnobs, ampKnobs, envKnobs, masterKnobs;
    KeysOutputBar outBar { ed };
    SegmentedButtons playSwitch { { "Poly", "Mono", "Legato" }, keyAccent };
    int playParam = -1;
    int shownEngine = -1;
    juce::OwnedArray<SourceChip> chips;
    struct Legacy { juce::String title; std::vector<Knob*> knobs; juce::Rectangle<int> r; };
    std::vector<Legacy> legacy;
    juce::Rectangle<int> stripR, filterR, ampR, envR, masterR;
};

namespace
{
bool isFxType (rig::NodeType t)
{
    if (t == rig::NodeType::Tuner || t == rig::NodeType::Nam || t == rig::NodeType::Ir || t == rig::NodeType::Plugin
        || t == rig::NodeType::Send || t == rig::NodeType::Return) return false;
    const auto& src = rig::sourceTypes();
    return rig::categoryForBuiltIn (t) != rig::Category::Source && std::find (src.begin(), src.end(), t) == src.end();
}

const std::vector<std::pair<juce::String, std::vector<rig::NodeType>>>& fxGroups()
{
    static const auto groups = []
    {
        std::vector<std::pair<juce::String, std::vector<rig::NodeType>>> out;
        for (auto& [group, list] : rig::builtInGroups())
        {
            std::vector<rig::NodeType> keep;
            for (auto t : list) if (isFxType (t)) keep.push_back (t);
            if (! keep.empty()) out.push_back ({ group, keep });
        }
        return out;
    }();
    return groups;
}

void addFxItems (juce::PopupMenu& m, const std::function<void (rig::NodeType)>& pick, rig::NodeType ticked = rig::NodeType::Tuner)
{
    for (auto& [group, list] : fxGroups())
    {
        juce::PopupMenu sub;
        for (auto t : list) sub.addItem (rig::builtInMenuName (t), true, t == ticked, [pick, t] { pick (t); });
        m.addSubMenu (group, sub);
    }
}

/** Every effect by group, with a search: drag one onto a chain (between effects: add it; onto one: replace it),
    or double-click to add it to the layer's chain. */
class FxBrowser : public juce::Component, public juce::TooltipClient
{
public:
    FxBrowser()
    {
        search.setTextToShowWhenEmpty ("Search effects", col::dim);
        search.onTextChange = [this] { refilter(); };
        addAndMakeVisible (search);
        refilter();
    }
    std::function<void (rig::NodeType)> onAdd;
    struct Row { juce::String text; rig::NodeType type = rig::NodeType::Tuner; bool header = false; };
    std::vector<Row> rows;
    juce::TextEditor search;
    int scroll = 0, hover = -1;
    static constexpr int rowH = 22;

    void refilter()
    {
        rows.clear();
        const auto q = search.getText().trim();
        for (auto& [g, list] : fxGroups())
        {
            std::vector<Row> items;
            for (auto t : list)
            {
                const auto name = rig::builtInShortName (t);
                if (q.isEmpty() || name.containsIgnoreCase (q) || g.containsIgnoreCase (q) || rig::builtInBlurb (t).containsIgnoreCase (q))
                    items.push_back ({ name, t, false });
            }
            if (items.empty()) continue;
            rows.push_back ({ g.toUpperCase(), rig::NodeType::Tuner, true });
            rows.insert (rows.end(), items.begin(), items.end());
        }
        scroll = 0;
        repaint();
    }
    juce::Rectangle<int> listR() const { return getLocalBounds().reduced (6).withTrimmedTop (34); }
    int rowAt (juce::Point<int> p) const
    {
        if (! listR().contains (p)) return -1;
        const int i = (p.y - listR().getY() + scroll) / rowH;
        return i < (int) rows.size() ? i : -1;
    }
    void resized() override { search.setBounds (getLocalBounds().reduced (6).removeFromTop (28)); }
    void paint (juce::Graphics& g) override
    {
        card (g, getLocalBounds().toFloat());
        auto lr = listR();
        g.reduceClipRegion (lr);
        for (int i = scroll / rowH; i < (int) rows.size(); ++i)
        {
            const juce::Rectangle<int> r (lr.getX(), lr.getY() + i * rowH - scroll, lr.getWidth(), rowH);
            if (r.getY() > lr.getBottom()) break;
            auto& row = rows[(size_t) i];
            if (row.header)
            {
                g.setColour (col::dim);
                g.setFont (Fonts::ui (9.5f, true));
                g.drawText (row.text, r.withTrimmedLeft (4).withTrimmedTop (6), juce::Justification::centredLeft);
                continue;
            }
            if (i == hover) { g.setColour (col::line2); g.fillRoundedRectangle (r.toFloat().reduced (0.0f, 1.0f), 4.0f); }
            g.setColour (rig::categoryColour (rig::categoryForBuiltIn (row.type)));
            g.fillEllipse ((float) r.getX() + 8.0f, (float) r.getCentreY() - 3.0f, 6.0f, 6.0f);
            g.setColour (col::text);
            g.setFont (Fonts::ui (12.0f));
            g.drawText (row.text, r.withTrimmedLeft (22), juce::Justification::centredLeft);
        }
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        const int maxScroll = juce::jmax (0, (int) rows.size() * rowH - listR().getHeight());
        scroll = juce::jlimit (0, maxScroll, scroll - juce::roundToInt (w.deltaY * 160.0f));
        repaint();
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = rowAt (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int i = rowAt (e.getMouseDownPosition());
        if (i < 0 || rows[(size_t) i].header || e.getDistanceFromDragStart() < 5) return;
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c != nullptr && ! c->isDragAndDropActive())
        {
            // the drag carries a chip with the effect's name, not the whole list
            const auto& row = rows[(size_t) i];
            juce::Image img (juce::Image::ARGB, 150, 24, true);
            {
                juce::Graphics g (img);
                g.setColour (col::raised.withAlpha (0.95f));
                g.fillRoundedRectangle (0.5f, 0.5f, 149.0f, 23.0f, 5.0f);
                g.setColour (keyAccent);
                g.drawRoundedRectangle (0.5f, 0.5f, 149.0f, 23.0f, 5.0f, 1.0f);
                g.setColour (rig::categoryColour (rig::categoryForBuiltIn (row.type)));
                g.fillEllipse (8.0f, 9.0f, 6.0f, 6.0f);
                g.setColour (col::bright);
                g.setFont (Fonts::ui (12.0f, true));
                g.drawText (row.text, 20, 0, 126, 24, juce::Justification::centredLeft);
            }
            c->startDragging ("ksnew:" + rig::nodeTypeToString (row.type), this, juce::ScaledImage (img), false, nullptr);
        }
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int i = rowAt (e.getPosition());
        if (i >= 0 && ! rows[(size_t) i].header && onAdd) onAdd (rows[(size_t) i].type);
    }
    juce::String getTooltip() override
    {
        const int i = rowAt (getMouseXYRelative());
        if (i < 0 || rows[(size_t) i].header) return {};
        return rig::builtInBlurb (rows[(size_t) i].type) + "\nDrag onto a chain (onto an effect: replace it). Double-click: add to the layer.";
    }
};
}

//==============================================================================
/** The effects: the list of every effect on the left; the selected layer's own chain; the master chain (every
    layer goes through it). Drag from the list to add (onto an effect: replace it), drag a panel's title to
    reorder or move it between the chains, right-click a panel for replace / bypass / dice / move / remove. */
class SynsmithEditor::FxPage : public SynsmithEditor::Page
{
public:
    explicit FxPage (SynsmithEditor& e) : Page (e), layerCol (*this, false), masterCol (*this, true)
    {
        browser.onAdd = [this] (rig::NodeType t) { addTo (false, t, -1); };
        addAndMakeVisible (browser);
        addAndMakeVisible (layerCol);
        addAndMakeVisible (masterCol);
    }

    struct Column : juce::Component, juce::DragAndDropTarget
    {
        Column (FxPage& o, bool m) : owner (o), master (m), tools (o.ed, m ? "fxchain" : "fxchain:0")
        {
            addBtn.onClick = [this]
            {
                juce::PopupMenu menu;
                addFxItems (menu, [safe = juce::Component::SafePointer<Column> (this)] (rig::NodeType t) { if (safe != nullptr) safe->owner.addTo (safe->master, t, -1); });
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn));
            };
            addBtn.setTooltip ("Add an effect at the end of this chain (or drag one from the list)");
            addAndMakeVisible (addBtn);
            addAndMakeVisible (tools);
            view.setViewedComponent (&inner, false);
            view.setScrollBarsShown (true, false);
            addAndMakeVisible (view);
        }
        FxPage& owner;
        const bool master;
        PanelTools tools;
        juce::TextButton addBtn { "+ ADD" };
        juce::Viewport view;
        juce::Component inner;
        juce::OwnedArray<rig::EffectPanel> panels;
        juce::String title, sub;
        int dropAt = -1, replaceAt = -1;

        bool isInterestedInDragSource (const SourceDetails& d) override
        {
            const auto s = d.description.toString();
            return s.startsWith ("ksfx:") || s.startsWith ("ksnew:");
        }
        void itemDragMove (const SourceDetails& d) override
        {
            const auto p = inner.getLocalPoint (this, d.localPosition);
            const bool isNew = d.description.toString().startsWith ("ksnew:");
            int at = panels.size(), rep = -1;
            for (int i = 0; i < panels.size(); ++i)
            {
                const auto b = panels[i]->getBounds();
                if (isNew && p.y > b.getY() + b.getHeight() / 4 && p.y < b.getBottom() - b.getHeight() / 4) { rep = i; at = -1; break; }
                if (p.y < b.getCentreY()) { at = i; break; }
            }
            if (at != dropAt || rep != replaceAt) { dropAt = at; replaceAt = rep; repaint(); }
        }
        void itemDragExit (const SourceDetails&) override { dropAt = replaceAt = -1; repaint(); }
        void itemDropped (const SourceDetails& d) override
        {
            const auto s = d.description.toString();
            const int at = dropAt, rep = replaceAt;
            dropAt = replaceAt = -1;
            repaint();
            if (s.startsWith ("ksnew:"))
            {
                const auto t = rig::nodeTypeFromString (s.fromFirstOccurrenceOf ("ksnew:", false, false));
                if (rep >= 0 && rep < panels.size()) owner.replaceWith (panels[rep]->getBlock().id, t);
                else owner.addTo (master, t, at);
            }
            else owner.moveTo (s.fromFirstOccurrenceOf ("ksfx:", false, false), master, at);
        }
        void paint (juce::Graphics& g) override
        {
            card (g, getLocalBounds().toFloat(), title, master ? col::text : keyAccent);
            g.setColour (col::dim);
            g.setFont (Fonts::ui (10.0f));
            g.drawText (sub, getLocalBounds().reduced (12, 8).removeFromTop (16).withTrimmedLeft (juce::GlyphArrangement::getStringWidthInt (Fonts::ui (11.0f, true), title) + 10).withTrimmedRight (140),
                        juce::Justification::centredLeft);
            if (panels.isEmpty())
            {
                g.setColour (col::muted);
                g.setFont (Fonts::ui (12.5f));
                g.drawFittedText (master ? "No master effects.\nDrag one here from the list: every layer goes through it."
                                         : "This layer has no effects of its own.\nDrag one here from the list (or roll the chain's dice).",
                                  view.getBounds().reduced (20), juce::Justification::centred, 3);
            }
        }
        void paintOverChildren (juce::Graphics& g) override
        {
            if (replaceAt >= 0 && replaceAt < panels.size())
            {
                auto r = getLocalArea (&inner, panels[replaceAt]->getBounds()).toFloat().getIntersection (view.getBounds().toFloat());
                g.setColour (keyAccent.withAlpha (0.16f));
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (keyAccent);
                g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
                g.setFont (Fonts::ui (13.0f, true));
                g.drawText ("REPLACE", r, juce::Justification::centred);
            }
            else if (dropAt >= 0)
            {
                int y = view.getY() + 2;
                if (dropAt < panels.size()) y = getLocalArea (&inner, panels[dropAt]->getBounds()).getY() - 4;
                else if (! panels.isEmpty()) y = getLocalArea (&inner, panels.getLast()->getBounds()).getBottom() + 4;
                y = juce::jlimit (view.getY(), view.getBottom() - 3, y);
                g.setColour (keyAccent);
                g.fillRoundedRectangle ((float) view.getX() + 4.0f, (float) y - 1.5f, (float) view.getWidth() - 8.0f, 3.0f, 1.5f);
            }
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            auto h = r.removeFromTop (24);
            addBtn.setBounds (h.removeFromRight (64));
            h.removeFromRight (6);
            tools.setBounds (h.removeFromRight (52).withSizeKeepingCentre (52, 24));
            r.removeFromTop (6);
            view.setBounds (r);
            layout();
        }
        void layout()
        {
            const int gap = 8, w0 = view.getWidth();
            auto total = [&] (int w) { int t = 0; for (auto* p : panels) t += p->heightFor (w) + gap; return t; };
            const int w = w0 - (total (w0) > view.getHeight() ? 10 : 0);
            inner.setSize (w, juce::jmax (view.getHeight(), total (w)));
            int y = 0;
            for (auto* p : panels) { const int ph = p->heightFor (w); p->setBounds (0, y, w, ph); y += ph + gap; }
        }
    };

    FxBrowser browser;
    Column layerCol, masterCol;
    juce::Rectangle<int> hintR;

    int layerIndex()
    {
        const auto v = layers::read (ed.engine());
        return v.layers.empty() ? 0 : juce::jlimit (0, (int) v.layers.size() - 1, ed.proc.selectedLayer);
    }
    std::vector<rig::Block*> blocksFor (bool master)
    {
        const auto v = layers::read (ed.engine());
        if (v.layers.empty()) return master ? ed.effects() : std::vector<rig::Block*>();
        if (master) return v.master;
        return v.isSplit() ? v.layers[(size_t) layerIndex()].fx : std::vector<rig::Block*>();
    }
    /** The chain to put an effect on (the layer's: the patch becomes layers if it isn't). */
    rig::Chain* chainFor (bool master)
    {
        auto& eng = ed.engine();
        if (master) return &eng.getRoot();
        if (layers::ensureLayered (eng) == nullptr) return nullptr;
        const auto v = layers::read (eng);
        return v.layers.empty() ? nullptr : v.layers[(size_t) layerIndex()].chain;
    }
    /** Where in the chain the effect at panel position `at` goes (past the end: after the last effect, or at
        the chain's end when it has none - never in front of the layer's source). */
    int indexFor (const std::vector<rig::Block*>& list, int at, const rig::Chain& chain)
    {
        auto& eng = ed.engine();
        if (at >= 0 && at < (int) list.size()) return eng.locate (list[(size_t) at]->id).index;
        if (! list.empty()) return eng.locate (list.back()->id).index + 1;
        return (int) chain.nodes.size();
    }

    void addTo (bool master, rig::NodeType t, int at)
    {
        juce::Component::SafePointer<FxPage> safe (this);
        juce::MessageManager::callAsync ([safe, master, t, at]
        {
            if (safe == nullptr) return;
            auto& eng = safe->ed.engine();
            rig::Engine::UndoGroup group (eng);
            auto* chain = safe->chainFor (master);
            if (chain == nullptr) return;
            const int idx = safe->indexFor (safe->blocksFor (master), at, *chain);
            eng.insert (eng.createNode (t), *chain, idx);
            eng.markDirty();
            safe->ed.rebuild();
        });
    }
    void replaceWith (const juce::String& id, rig::NodeType t)
    {
        juce::Component::SafePointer<FxPage> safe (this);
        juce::MessageManager::callAsync ([safe, id, t]
        {
            if (safe == nullptr) return;
            auto& eng = safe->ed.engine();
            eng.checkpoint();
            eng.replace (id, eng.createNode (t), false);
            eng.markDirty();
            safe->ed.rebuild();
        });
    }
    void moveTo (const juce::String& id, bool master, int at)
    {
        juce::Component::SafePointer<FxPage> safe (this);
        juce::MessageManager::callAsync ([safe, id, master, at]
        {
            if (safe == nullptr) return;
            auto& eng = safe->ed.engine();
            auto list = safe->blocksFor (master);
            int from = -1;
            for (int i = 0; i < (int) list.size(); ++i) if (juce::String (list[(size_t) i]->id) == id) from = i;
            if (from >= 0 && (at == from || at == from + 1 || (at < 0 && from == (int) list.size() - 1))) return;
            rig::Engine::UndoGroup group (eng);
            auto* chain = safe->chainFor (master);
            if (chain == nullptr) return;
            list = safe->blocksFor (master);
            eng.move (id, *chain, safe->indexFor (list, at, *chain));
            eng.markDirty();
            safe->ed.rebuild();
        });
    }
    void remove (const juce::String& id)
    {
        juce::Component::SafePointer<FxPage> safe (this);
        juce::MessageManager::callAsync ([safe, id]
        {
            if (safe == nullptr) return;
            safe->ed.engine().checkpoint();
            safe->ed.engine().remove (id);
            safe->ed.engine().markDirty();
            safe->ed.rebuild();
        });
    }
    void panelMenu (rig::Block& b, bool master)
    {
        const juce::String id (b.id);
        juce::Component::SafePointer<FxPage> safe (this);
        juce::PopupMenu m, rep;
        addFxItems (rep, [safe, id] (rig::NodeType t) { if (safe != nullptr) safe->replaceWith (id, t); }, b.getType());
        m.addSectionHeader (b.getName());
        m.addSubMenu ("Replace with", rep);
        m.addItem (b.bypassed.load() ? "Turn on" : "Bypass", [safe, id]
        {
            if (safe == nullptr) return;
            if (auto* blk = dynamic_cast<rig::Block*> (safe->ed.engine().findNode (id)))
            {
                safe->ed.engine().checkpoint();
                blk->bypassed = ! blk->bypassed.load();
                safe->ed.engine().markDirty();
                safe->repaint();
            }
        });
        const bool locked = ed.isLocked ("fx:" + id);
        m.addItem ("Roll the dice", ! locked, false, [safe, id] { if (safe != nullptr) safe->ed.rollPanel ("fx:" + id); });
        m.addItem (locked ? "Unlock (the dice may change it)" : "Lock (the dice leave it alone)", [safe, id] { if (safe != nullptr) safe->ed.toggleLock ("fx:" + id); });
        m.addItem ("Duplicate", [safe, id] { if (safe == nullptr) return; safe->ed.engine().checkpoint(); safe->ed.engine().duplicate (id); safe->ed.engine().markDirty(); safe->ed.rebuild(); });
        m.addItem (master ? "Move to layer " + juce::String (layerIndex() + 1) : "Move to master", [safe, id, master] { if (safe != nullptr) safe->moveTo (id, ! master, -1); });
        m.addSeparator();
        m.addItem ("Remove", [safe, id] { if (safe != nullptr) safe->remove (id); });
        m.showMenuAsync (juce::PopupMenu::Options());
    }

    void forget (rig::Node& n) override
    {
        Page::forget (n);
        for (auto* c : { &layerCol, &masterCol })
            for (int i = c->panels.size(); --i >= 0;) if (&c->panels[i]->getBlock() == &n) c->panels.remove (i);
    }

    void build() override
    {
        clearKnobs();
        const int li = layerIndex();
        const auto v = layers::read (ed.engine());
        layerCol.title = "LAYER " + juce::String (li + 1);
        layerCol.sub = v.layers.empty() ? juce::String() : layers::sourceNameOf (v.layers[(size_t) li].source) + "  -  this layer only";
        layerCol.tools.key = "fxchain:" + juce::String (li);
        masterCol.title = "MASTER";
        masterCol.sub = v.layers.size() > 1 ? "every layer goes through it" : "after the sound";
        for (auto* c : { &layerCol, &masterCol })
        {
            c->panels.clear();
            for (auto* b : blocksFor (c->master))
            {
                const juce::String id (b->id);
                const bool master = c->master;
                rig::EffectPanel::Host h;
                h.engine = &ed.engine();
                h.roll = [this, id] { ed.rollPanel ("fx:" + id); };
                h.isLocked = [this, id] { return ed.isLocked ("fx:" + id); };
                h.setLocked = [this, id] (bool) { ed.toggleLock ("fx:" + id); };
                h.beginEdit = [this] { ed.engine().checkpoint(); };
                h.edited = [this] { ed.engine().markDirty(); };
                h.paramMenu = [this, b] (int param, juce::Component* anchor) { rig::showKnobMenu (ed.engine(), *b, b->id, param, anchor, {}); };
                h.onRemove = [this, id] { remove (id); };
                h.panelMenu = [this, b, master] { panelMenu (*b, master); };
                h.dragDescription = "ksfx:" + id;
                h.relayout = [c] { c->layout(); };
                auto* p = c->panels.add (new rig::EffectPanel (*b, h, std::make_unique<rig::FxDisplay> (ed.engine(), *b)));
                c->inner.addAndMakeVisible (p);
            }
            c->layout();
            c->repaint();
        }
        resized();
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        hintR = r.removeFromTop (20);
        r.removeFromTop (6);
        browser.setBounds (r.removeFromLeft (200));
        r.removeFromLeft (10);
        const int w = (r.getWidth() - 10) / 2;
        layerCol.setBounds (r.removeFromLeft (w));
        r.removeFromLeft (10);
        masterCol.setBounds (r);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim);
        g.setFont (Fonts::ui (11.0f));
        g.drawText ("Drag an effect from the list: between effects to add it, onto one to replace it. Drag a title to reorder or move between chains. Right-click an effect for more.",
                    hintR, juce::Justification::centredLeft);
    }
    void tick() override { Page::tick(); layerCol.tools.repaint(); masterCol.tools.repaint(); }
};

//==============================================================================
/** The layers, across the top of SYNTH, EFFECTS and EASY: up to four sounds side by side, each any kind of
    synthesis. Click one to edit it, drag along its foot for its level, right-click for its source, its dice,
    remove. "+" adds a layer (pick its engine). */
class SynsmithEditor::LayerBar : public juce::Component, public juce::TooltipClient
{
public:
    explicit LayerBar (SynsmithEditor& e) : ed (e) {}
    juce::Rectangle<int> slot (int i) const
    {
        auto r = getLocalBounds().reduced (10, 4).withTrimmedLeft (70);
        const int w = juce::jmin (230, (r.getWidth() - 3 * 8 - 46) / layers::maxLayers);
        return { r.getX() + i * (w + 8), r.getY(), w, r.getHeight() };
    }
    juce::Rectangle<int> plusR (int n) const { auto s = slot (n); return s.withWidth (38); }
    juce::Rectangle<int> levelR (int i) const { return slot (i).reduced (8, 0).removeFromBottom (9).translated (0, -4); }
    juce::Rectangle<int> diceR (int i) const { return slot (i).removeFromRight (26).withTrimmedBottom (14).reduced (2, 3); }
    int slotAt (juce::Point<int> p, int n) const { for (int i = 0; i < n; ++i) if (slot (i).contains (p)) return i; return -1; }

    void paint (juce::Graphics& g) override
    {
        const auto v = layers::read (ed.engine());
        const int n = (int) v.layers.size(), sel = juce::jlimit (0, juce::jmax (0, n - 1), ed.proc.selectedLayer);
        g.setColour (col::muted);
        g.setFont (Fonts::ui (10.0f, true));
        g.drawText ("LAYERS", getLocalBounds().reduced (14, 0).removeFromLeft (64), juce::Justification::centredLeft);
        const auto mouse = getMouseXYRelative();
        for (int i = 0; i < n; ++i)
        {
            auto r = slot (i).toFloat();
            const bool on = i == sel;
            g.setColour (on ? keyAccent.withAlpha (0.16f) : (isMouseOver() && slot (i).contains (mouse) ? col::line2 : col::raised));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (on ? keyAccent : col::line2);
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, on ? 1.5f : 1.0f);
            auto t = slot (i).reduced (8, 3).withTrimmedBottom (12);
            g.setColour (on ? keyAccent : col::muted);
            g.setFont (Fonts::ui (15.0f, true));
            g.drawText (juce::String (i + 1), t.removeFromLeft (16), juce::Justification::centredLeft);
            g.setColour (on ? col::bright : col::text);
            g.setFont (Fonts::ui (12.0f, true));
            g.drawFittedText (layers::sourceNameOf (v.layers[(size_t) i].source), t.withTrimmedRight (24), juce::Justification::centredLeft, 1);
            const bool locked = ed.isLocked ("layer:" + juce::String (i));
            icons::drawGlyphButton (g, diceR (i).toFloat(), icons::Dice, false, isMouseOver() && diceR (i).contains (mouse) && ! locked, false, col::warn, ! locked);
            // the level
            auto lr = levelR (i).toFloat();
            const float lv = layers::level (v.layers[(size_t) i]);
            g.setColour (col::lane);
            g.fillRoundedRectangle (lr, 2.0f);
            g.setColour (on ? keyAccent : keyAccent.withAlpha (0.6f));
            g.fillRoundedRectangle (lr.withWidth (lr.getWidth() * lv), 2.0f);
        }
        if (n < layers::maxLayers)
        {
            auto p = plusR (n).toFloat();
            g.setColour (isMouseOver() && plusR (n).contains (mouse) ? col::line2 : col::raised);
            g.fillRoundedRectangle (p, 5.0f);
            g.setColour (col::line2);
            g.drawRoundedRectangle (p.reduced (0.5f), 5.0f, 1.0f);
            g.setColour (col::text);
            g.setFont (Fonts::ui (18.0f, true));
            g.drawText ("+", p, juce::Justification::centred);
        }
    }
    void mouseMove (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        auto v = layers::read (ed.engine());
        const int n = (int) v.layers.size();
        dragLevel = -1;
        if (n < layers::maxLayers && plusR (n).contains (e.getPosition())) { addMenu (n); return; }
        const int i = slotAt (e.getPosition(), n);
        if (i < 0) return;
        if (e.mods.isPopupMenu()) { layerMenu (i, n); return; }
        if (diceR (i).contains (e.getPosition())) { if (! ed.isLocked ("layer:" + juce::String (i))) ed.rollLayer (i); return; }
        if (levelR (i).expanded (0, 5).contains (e.getPosition()) && v.isSplit())
        {
            ed.engine().checkpoint();
            dragLevel = i;
            mouseDrag (e);
        }
        if (i != ed.proc.selectedLayer) ed.selectLayer (i);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragLevel < 0) return;
        auto v = layers::read (ed.engine());
        if (! juce::isPositiveAndBelow (dragLevel, (int) v.layers.size())) return;
        const auto lr = levelR (dragLevel);
        layers::setLevel (v.layers[(size_t) dragLevel], (float) (e.x - lr.getX()) / (float) juce::jmax (1, lr.getWidth()));
        ed.engine().markDirty();
        repaint();
    }
    void addMenu (int n)
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Layer " + juce::String (n + 1) + ": its synthesis");
        juce::Component::SafePointer<LayerBar> safe (this);
        for (auto& name : layers::sourceNames())
            m.addItem (name, [safe, name]
            {
                if (safe == nullptr) return;
                rig::Engine::UndoGroup group (safe->ed.engine());
                const int at = layers::addLayer (safe->ed.engine(), name);
                safe->ed.engine().markDirty();
                if (at >= 0) safe->ed.selectLayer (at); else safe->ed.rebuild();
            });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (plusR (n))));
    }
    void layerMenu (int i, int n)
    {
        const auto v = layers::read (ed.engine());
        const auto current = layers::sourceNameOf (v.layers[(size_t) i].source);
        juce::Component::SafePointer<LayerBar> safe (this);
        juce::PopupMenu m, src;
        for (auto& name : layers::sourceNames())
            src.addItem (name, true, name == current, [safe, i, name]
            {
                if (safe == nullptr) return;
                safe->ed.engine().checkpoint();
                layers::setSource (safe->ed.engine(), i, name);
                safe->ed.engine().markDirty();
                safe->ed.selectLayer (i);
            });
        m.addSectionHeader ("Layer " + juce::String (i + 1));
        m.addSubMenu ("Synthesis", src);
        const juce::String key = "layer:" + juce::String (i);
        m.addItem ("Roll this layer", ! ed.isLocked (key), false, [safe, i] { if (safe != nullptr) safe->ed.rollLayer (i); });
        m.addItem (ed.isLocked (key) ? "Unlock (the dice may change it)" : "Lock (the dice leave it alone)", [safe, key] { if (safe != nullptr) { safe->ed.toggleLock (key); safe->repaint(); } });
        if (v.isSplit())
        {
            const float lv = layers::level (v.layers[(size_t) i]);
            m.addItem (lv > 0.001f ? "Mute" : "Unmute", [safe, i, lv]
            {
                if (safe == nullptr) return;
                auto v2 = layers::read (safe->ed.engine());
                if (! juce::isPositiveAndBelow (i, (int) v2.layers.size())) return;
                safe->ed.engine().checkpoint();
                if (lv > 0.001f) { safe->muted[(size_t) i] = lv; layers::setLevel (v2.layers[(size_t) i], 0.0f); }
                else layers::setLevel (v2.layers[(size_t) i], safe->muted[(size_t) i] > 0.0f ? safe->muted[(size_t) i] : 0.8f);
                safe->ed.engine().markDirty();
                safe->repaint();
            });
        }
        m.addSeparator();
        m.addItem ("Remove layer", n > 1, false, [safe, i]
        {
            if (safe == nullptr) return;
            safe->ed.engine().checkpoint();
            layers::removeLayer (safe->ed.engine(), i);
            safe->ed.engine().markDirty();
            safe->ed.selectLayer (juce::jmax (0, i - 1));
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (slot (i))));
    }
    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative();
        const int n = (int) layers::read (ed.engine()).layers.size();
        if (n < layers::maxLayers && plusR (n).contains (p)) return "Add a layer: any kind of synthesis, mixed with the others";
        const int i = slotAt (p, n);
        if (i < 0) return {};
        if (diceR (i).contains (p)) return "Roll this layer: its sound and its own effects (right-click: lock)";
        if (levelR (i).expanded (0, 5).contains (p)) return "This layer's level (drag)";
        return "Click: edit this layer. Right-click: its synthesis, dice, mute, remove";
    }
    SynsmithEditor& ed;
    int dragLevel = -1;
    std::array<float, layers::maxLayers> muted {};
};

//==============================================================================
namespace
{
/** A macro: relative, so it works on any patch. Turning it moves every target from where it was by the
    same share of its range (in knob terms); double-click puts it (and them) back. */
struct MacroDef
{
    const char* name;
    const char* tip;
    std::vector<std::pair<const char*, float>> sourceIds;   // on every layer's source
    std::vector<std::pair<const char*, float>> fxIds;       // on effects (any chain)
    int fxCategory = -1;                                    // only effects of this category (-1: any)
};

const std::array<MacroDef, 8>& macroDefs()
{
    static const std::array<MacroDef, 8> d { {
        { "BRIGHT", "Every layer's filter opens (and its envelope with it)", { { "cutoff", 0.55f }, { "fenv", 0.15f } }, {} },
        { "BITE", "Resonance on every layer's filter", { { "res", 0.6f } }, {} },
        { "ATTACK", "Slower or snappier onsets, every layer", { { "attack", 0.6f }, { "matk", 0.4f } }, {} },
        { "TAIL", "Longer or shorter releases, every layer", { { "release", 0.6f }, { "mrel", 0.4f }, { "decay", 0.3f } }, {} },
        { "DIRT", "Filter drive on every layer, and the drive of every distortion", { { "fdrive", 0.7f } }, { { "drive", 0.45f }, { "gain", 0.35f } } , (int) rig::Category::Drive },
        { "WIDTH", "Detune, unison spread and stereo width", { { "adet", 0.5f }, { "bdet", 0.5f }, { "detune", 0.5f }, { "awidth", 0.4f }, { "bwidth", 0.4f }, { "width", 0.4f }, { "spread", 0.4f } }, {} },
        { "SPACE", "The mix of every delay and reverb", {}, { { "mix", 0.5f }, { "decay", 0.3f }, { "feedback", 0.25f } }, -2 },
        { "MOTION", "Envelope 2 into the sound: wave position, engine knob 1, filter", { { "posenv", 0.5f }, { "envmorph", 0.5f }, { "fenv", 0.2f } }, { { "rate", 0.3f }, { "depth", 0.35f } }, (int) rig::Category::Modulation },
    } };
    return d;
}

struct MacroTarget { rig::Block* block; int param; float baseP; float depth; };

std::vector<MacroTarget> macroTargets (rig::Engine& eng, const MacroDef& m)
{
    std::vector<MacroTarget> out;
    auto add = [&out] (rig::Block& b, const char* id, float depth)
    {
        const int i = b.indexOf (id);
        if (i < 0) return;
        const auto& s = b.getSpecs()[(size_t) i];
        if (s.isChoice() || s.toggle) return;
        out.push_back ({ &b, i, s.toProportion (b.getBase (i)), depth });
    };
    visitBlocks (eng.getRoot(), [&] (rig::Node& n)
    {
        auto* b = dynamic_cast<rig::Block*> (&n);
        if (b == nullptr) return;
        if (dynamic_cast<rig::NoteBlock*> (b) != nullptr) { for (auto& [id, d] : m.sourceIds) add (*b, id, d); return; }
        if (m.fxIds.empty()) return;
        const auto cat = b->getCategory();
        const bool fits = m.fxCategory == -1 || (m.fxCategory == -2 ? (cat == rig::Category::Delay || cat == rig::Category::Reverb) : (int) cat == m.fxCategory);
        if (fits) for (auto& [id, d] : m.fxIds) add (*b, id, d);
    });
    return out;
}
}

/** EASY: the whole sound on one page. The morph pad mixes the layers (a corner each), eight macros move the
    patch as a whole, and the dice roll everything, the layers, the morph or the macros. */
class SynsmithEditor::EasyPage : public SynsmithEditor::Page, public juce::TooltipClient
{
public:
    explicit EasyPage (SynsmithEditor& e) : Page (e), macroTools (e, "macros")
    {
        for (auto* b : { &rollAll, &rollMorph, &rollMacros })
        {
            b->getProperties().set ("flat", true);
            addAndMakeVisible (*b);
        }
        rollAll.onClick = [this] { ed.rollAll(); };
        rollAll.setTooltip ("Roll everything that isn't locked (the BROWSE filter steers it)");
        rollMorph.onClick = [this] { juce::Random r; setPuck (r.nextFloat(), r.nextFloat()); };
        rollMorph.setTooltip ("A new place on the morph pad");
        rollMacros.onClick = [this] { rollTheMacros(); };
        rollMacros.setTooltip ("Turn every macro somewhere new");
        addAndMakeVisible (macroTools);
    }
    void build() override
    {
        clearKnobs();
        if (ed.proc.sound != lastSound) { lastSound = ed.proc.sound; values.fill (0.0f); }
        resized();
        repaint();
    }
    // the pad
    juce::Rectangle<int> padR, macroR, layerInfoR;
    std::array<juce::Rectangle<int>, 8> knobR;
    juce::TextButton rollAll { "ROLL EVERYTHING" }, rollMorph { "ROLL MORPH" }, rollMacros { "ROLL MACROS" };
    PanelTools macroTools;
    std::array<float, 8> values {};
    const void* lastSound = nullptr;
    int dragging = -1;           // a macro, or 8: the puck
    float grabValue = 0.0f;
    std::vector<MacroTarget> grabbed;

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto left = r.removeFromLeft (juce::jmin (r.getHeight(), r.getWidth() / 2));
        auto foot = left.removeFromBottom (34);
        rollMorph.setBounds (foot.removeFromLeft (120).reduced (0, 3));
        padR = left.reduced (0, 6);
        padR = padR.withSizeKeepingCentre (juce::jmin (padR.getWidth(), padR.getHeight()), juce::jmin (padR.getWidth(), padR.getHeight()));
        r.removeFromLeft (18);
        auto top = r.removeFromTop (40);
        rollAll.setBounds (top.removeFromRight (170).reduced (0, 4));
        macroR = r.removeFromTop (r.getHeight() * 64 / 100);
        layerInfoR = r.withTrimmedTop (10);
        auto mh = macroR.reduced (12, 10);
        auto head = mh.removeFromTop (22);
        macroTools.setBounds (head.removeFromRight (52).withSizeKeepingCentre (52, 24));
        head.removeFromRight (6);
        rollMacros.setBounds (head.removeFromRight (110));
        const int cw = mh.getWidth() / 4, rh = mh.getHeight() / 2;
        for (int i = 0; i < 8; ++i) knobR[(size_t) i] = { mh.getX() + (i % 4) * cw, mh.getY() + 4 + (i / 4) * rh, cw, rh - 4 };
    }

    juce::Point<float> puckPos() const { return { padR.getX() + ed.proc.morphX * padR.getWidth(), padR.getY() + ed.proc.morphY * padR.getHeight() }; }
    void setPuck (float x, float y)
    {
        auto v = layers::read (ed.engine());
        ed.proc.morphX = juce::jlimit (0.0f, 1.0f, x);
        ed.proc.morphY = juce::jlimit (0.0f, 1.0f, y);
        if (v.isSplit())
        {
            const auto lv = layers::morphLevels (ed.proc.morphX, ed.proc.morphY, (int) v.layers.size());
            for (int i = 0; i < (int) v.layers.size(); ++i) layers::setLevel (v.layers[(size_t) i], lv[(size_t) i]);
            ed.engine().markDirty();
        }
        repaint();
        ed.repaintLayers();
    }
    void applyMacro (int i, float to)
    {
        to = juce::jlimit (-1.0f, 1.0f, to);
        values[(size_t) i] = to;
        const float delta = to - grabValue;
        for (auto& t : grabbed)
        {
            const auto& s = t.block->getSpecs()[(size_t) t.param];
            t.block->set (t.param, s.fromProportion (juce::jlimit (0.0f, 1.0f, t.baseP + delta * t.depth)));
            t.block->touched();
        }
        ed.engine().markDirty();
        repaint();
    }
    void grab (int i)
    {
        ed.engine().checkpoint();
        grabbed = macroTargets (ed.engine(), macroDefs()[(size_t) i]);
        grabValue = values[(size_t) i];
    }
    void rollTheMacros()
    {
        if (ed.isLocked ("macros")) return;
        juce::Random r;
        rig::Engine::UndoGroup group (ed.engine());
        for (int i = 0; i < 8; ++i) { grab (i); applyMacro (i, r.nextFloat() * 1.4f - 0.7f); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = -1;
        if (padR.contains (e.getPosition())) { dragging = 8; ed.engine().checkpoint(); mouseDrag (e); return; }
        for (int i = 0; i < 8; ++i)
            if (knobR[(size_t) i].contains (e.getPosition()))
            {
                if (e.mods.isPopupMenu()) return;
                dragging = i;
                grab (i);
                return;
            }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging == 8) { setPuck ((float) (e.x - padR.getX()) / (float) padR.getWidth(), (float) (e.y - padR.getY()) / (float) padR.getHeight()); return; }
        if (dragging >= 0)
        {
            const float speed = e.mods.isShiftDown() ? 0.0015f : 0.006f;
            applyMacro (dragging, grabValue - (float) e.getDistanceFromDragStartY() * speed);
        }
    }
    void mouseUp (const juce::MouseEvent&) override { dragging = -1; grabbed.clear(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (padR.contains (e.getPosition())) { setPuck (0.5f, 0.5f); return; }
        for (int i = 0; i < 8; ++i)
            if (knobR[(size_t) i].contains (e.getPosition())) { grab (i); applyMacro (i, 0.0f); grabbed.clear(); }
    }
    juce::String getTooltip() override { return getTooltipFor (getMouseXYRelative()); }
    juce::String getTooltipFor (juce::Point<int> p) const
    {
        for (int i = 0; i < 8; ++i) if (knobR[(size_t) i].contains (p)) return juce::String (macroDefs()[(size_t) i].tip) + "\nDrag up / down (Shift: fine), double-click: back";
        return {};
    }

    void paint (juce::Graphics& g) override
    {
        const auto v = layers::read (ed.engine());
        const int n = (int) v.layers.size();
        // the pad
        card (g, padR.toFloat().expanded (6.0f));
        auto pf = padR.toFloat();
        g.setColour (col::lane);
        g.fillRoundedRectangle (pf, 6.0f);
        g.setColour (col::line2);
        for (int k = 1; k < 4; ++k)
        {
            g.drawHorizontalLine (juce::roundToInt (pf.getY() + pf.getHeight() * (float) k / 4.0f), pf.getX(), pf.getRight());
            g.drawVerticalLine (juce::roundToInt (pf.getX() + pf.getWidth() * (float) k / 4.0f), pf.getY(), pf.getBottom());
        }
        const juce::Point<float> corners[4] { pf.getTopLeft(), pf.getTopRight(), pf.getBottomLeft(), pf.getBottomRight() };
        const juce::Justification just[4] { juce::Justification::topLeft, juce::Justification::topRight, juce::Justification::bottomLeft, juce::Justification::bottomRight };
        if (n > 1)
        {
            const auto lv = layers::morphLevels (ed.proc.morphX, ed.proc.morphY, n);
            for (int c = 0; c < 4; ++c)
            {
                const int li = c % n;
                g.setColour (keyAccent.withAlpha (0.10f + 0.5f * lv[(size_t) li]));
                g.fillEllipse (juce::Rectangle<float> (26.0f, 26.0f).withCentre (corners[c]).reduced (4.0f));
                g.setColour (col::text);
                g.setFont (Fonts::ui (11.5f, true));
                g.drawText (juce::String (li + 1) + "  " + layers::sourceNameOf (v.layers[(size_t) li].source), pf.reduced (14.0f, 10.0f), just[c]);
            }
            const auto pp = puckPos();
            g.setColour (keyAccent.withAlpha (0.25f));
            g.fillEllipse (juce::Rectangle<float> (44.0f, 44.0f).withCentre (pp));
            g.setColour (keyAccent);
            g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (pp));
            g.setColour (col::bright);
            g.drawEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (pp), 1.5f);
        }
        else
        {
            g.setColour (col::muted);
            g.setFont (Fonts::ui (13.0f));
            g.drawFittedText ("THE MORPH PAD\n\nAdd a layer (the + above) and drag here to blend between them:\na corner each, every layer in the middle.",
                              padR.reduced (30), juce::Justification::centred, 6);
        }
        // the macros
        card (g, macroR.toFloat(), "MACROS", keyAccent);
        for (int i = 0; i < 8; ++i)
        {
            auto kr = knobR[(size_t) i];
            auto label = kr.removeFromBottom (18);
            const float ds = juce::jmin (96.0f, (float) kr.getWidth() - 10.0f, (float) kr.getHeight() - 10.0f);
            auto dial = kr.toFloat().withSizeKeepingCentre (ds, ds);
            const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f, mid = (a0 + a1) * 0.5f;
            const float at = mid + values[(size_t) i] * (a1 - a0) * 0.5f;
            juce::Path track; track.addCentredArc (dial.getCentreX(), dial.getCentreY(), dial.getWidth() * 0.5f, dial.getHeight() * 0.5f, 0.0f, a0, a1, true);
            g.setColour (col::line2);
            g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path val; val.addCentredArc (dial.getCentreX(), dial.getCentreY(), dial.getWidth() * 0.5f, dial.getHeight() * 0.5f, 0.0f, juce::jmin (mid, at), juce::jmax (mid, at), true);
            g.setColour (dragging == i ? keyAccent.brighter (0.25f) : keyAccent);
            g.strokePath (val, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const auto tip = dial.getCentre().getPointOnCircumference (dial.getWidth() * 0.5f - 8.0f, at);
            const auto tail = dial.getCentre().getPointOnCircumference (dial.getWidth() * 0.5f - 20.0f, at);
            g.setColour (col::bright);
            g.drawLine ({ tail, tip }, 2.5f);
            g.setColour (col::text);
            g.setFont (Fonts::ui (11.0f, true));
            g.drawText (macroDefs()[(size_t) i].name, label, juce::Justification::centred);
            if (std::abs (values[(size_t) i]) > 0.005f)
            {
                g.setColour (col::muted);
                g.setFont (Fonts::ui (10.0f));
                g.drawText ((values[(size_t) i] > 0 ? "+" : "") + juce::String (juce::roundToInt (values[(size_t) i] * 100.0f)), dial.toNearestInt(), juce::Justification::centred);
            }
        }
        // what's playing
        card (g, layerInfoR.toFloat(), "THE SOUND");
        auto in = layerInfoR.reduced (12, 8).withTrimmedTop (22);
        g.setFont (Fonts::ui (12.0f));
        for (int i = 0; i < n; ++i)
        {
            auto row = in.removeFromTop (20);
            g.setColour (i == ed.proc.selectedLayer ? keyAccent : col::text);
            juce::String fx;
            for (auto* b : v.layers[(size_t) i].fx) fx << (fx.isEmpty() ? "" : " > ") << b->getName();
            g.drawFittedText (juce::String (i + 1) + "   " + layers::sourceNameOf (v.layers[(size_t) i].source) + (fx.isNotEmpty() ? "   >  " + fx : juce::String()), row, juce::Justification::centredLeft, 1);
        }
        juce::String master;
        for (auto* b : v.master) master << (master.isEmpty() ? "" : " > ") << b->getName();
        g.setColour (col::muted);
        g.drawFittedText ("Master:  " + (master.isNotEmpty() ? master : juce::String ("(no effects)")), in.removeFromTop (20), juce::Justification::centredLeft, 1);
    }
    void tick() override { Page::tick(); macroTools.repaint(); }
};

//==============================================================================
/** Modulation, as Rigsmith draws it: the sources with live traces (drag one onto any control), the selected
    source's own picture and settings, and where it goes - every route with its depth and a live meter. */
class SynsmithEditor::ModPage : public SynsmithEditor::Page
{
public:
    explicit ModPage (SynsmithEditor& e) : Page (e), panel (e.engine())
    {
        panel.setCollapsed (false);
        panel.onCollapsedChanged = [this] (bool c) { if (c) panel.setCollapsed (false); };
        addAndMakeVisible (panel);
    }
    void build() override { clearKnobs(); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        hint = r.removeFromBottom (24);
        panel.setBounds (r);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (col::dim);
        g.setFont (Fonts::ui (11.0f));
        g.drawText ("Drag a source onto any control on the SYNTH page (or right-click a control: Modulate with...)", hint, juce::Justification::centredLeft);
    }
    rig::ModPanel panel;
    juce::Rectangle<int> hint;
};

//==============================================================================
/** The library: categories down the left, a search and the tags across the top, the patches in the middle,
    the one you're on described on the right. Clicking a patch plays it; the dice follow the filter set here. */
class SynsmithEditor::BrowsePage : public SynsmithEditor::Page, private juce::ListBoxModel
{
public:
    explicit BrowsePage (SynsmithEditor& e) : Page (e)
    {
        search.setTextToShowWhenEmpty ("Search names, descriptions and tags", col::dim);
        search.setFont (Fonts::ui (13.0f));
        search.onTextChange = [this] { filter().search = search.getText().trim(); refilter(); };
        search.onEscapeKey = [this] { search.clear(); filter().search.clear(); refilter(); };
        addAndMakeVisible (search);
        list.setModel (this);
        list.setRowHeight (36);
        list.setColour (juce::ListBox::backgroundColourId, col::card);
        list.setColour (juce::ListBox::outlineColourId, col::line);
        list.setOutlineThickness (1);
        addAndMakeVisible (list);
        refilter();
    }

    void build() override { syncSelection(); repaint(); }
    void tick() override {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        // categories
        card (g, cats.toFloat());
        hits.clear();
        auto c = cats.reduced (8, 10);
        g.setFont (Fonts::ui (10.5f, true));
        g.setColour (col::dim);
        g.drawText ("CATEGORY", c.removeFromTop (18).withTrimmedLeft (6), juce::Justification::centredLeft);
        const auto& all = rig::Engine::getKeysPresets();
        auto countIn = [&all] (const juce::String& cat) { int n = 0; for (auto& p : all) if (p.category == cat) ++n; return n; };
        auto row = [&] (const juce::String& label, int count, bool on, std::function<void()> click)
        {
            auto r = c.removeFromTop (25);
            if (on) { g.setColour (keyAccent.withAlpha (0.16f)); g.fillRoundedRectangle (r.toFloat(), 4.0f); }
            g.setColour (on ? col::bright : col::text);
            g.setFont (Fonts::ui (12.0f, on));
            g.drawText (label, r.reduced (8, 0), juce::Justification::centredLeft, true);
            g.setColour (col::dim);
            g.setFont (Fonts::ui (11.0f));
            g.drawText (juce::String (count), r.reduced (8, 0), juce::Justification::centredRight);
            hits.push_back ({ r, std::move (click) });
        };
        auto& f = filter();
        row ("All patches", (int) all.size(), f.category.isEmpty() && ! f.favourites, [this] { filter().category.clear(); filter().favourites = false; refilter(); });
        row (juce::String::fromUTF8 ("\xe2\x98\x85 Favourites"), SynsmithProcessor::favourites().size(), f.favourites,
             [this] { filter().favourites = ! filter().favourites; filter().category.clear(); refilter(); });
        c.removeFromTop (6);
        for (auto& cat : rig::Engine::getKeysCategories())
            row (cat, countIn (cat), f.category == cat, [this, cat] { filter().category = filter().category == cat ? juce::String() : cat; filter().favourites = false; refilter(); });

        // the filter bar: oscillator configurations, the dice switch, clear
        auto chipsAt = [&] (juce::Rectangle<int>& area, const juce::String& text, bool on, juce::Colour tint, std::function<void()> click)
        {
            const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (Fonts::ui (11.5f), text)) + 20;
            if (area.getWidth() < w) return false;
            auto r = area.removeFromLeft (w).withSizeKeepingCentre (w, 22);
            area.removeFromLeft (5);
            g.setColour (on ? tint.withAlpha (0.25f) : col::raised);
            g.fillRoundedRectangle (r.toFloat(), 11.0f);
            g.setColour (on ? tint : col::line2);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 11.0f, 1.0f);
            g.setColour (on ? col::bright : col::muted);
            g.setFont (Fonts::ui (11.5f, on));
            g.drawText (text, r, juce::Justification::centred);
            hits.push_back ({ r, std::move (click) });
            return true;
        };
        auto bar = configBar;
        g.setColour (col::dim); g.setFont (Fonts::ui (10.5f, true));
        g.drawText ("OSCILLATORS", bar.removeFromLeft (84), juce::Justification::centredLeft);
        for (auto& cfg : rig::Engine::getKeysTagGroups().back().second)
            chipsAt (bar, cfg, f.config == cfg, keyAccent, [this, cfg] { filter().config = filter().config == cfg ? juce::String() : cfg; refilter(); });
        auto dice = diceBar;
        chipsAt (dice, juce::String::fromUTF8 ("\xf0\x9f\x8e\xb2 Dice follow the filter"), ed.proc.diceFollowsFilter, col::ok,
                 [this] { ed.proc.diceFollowsFilter = ! ed.proc.diceFollowsFilter; repaint(); ed.repaint(); });
        if (! f.isEmpty())
            chipsAt (dice, "Clear filter", false, col::rec, [this] { ed.proc.filter = {}; search.clear(); refilter(); });

        // tags: a tab per group, its tags as chips; the chosen ones listed under
        auto tg = tagTabs;
        const auto& groups = rig::Engine::getKeysTagGroups();
        for (int gi = 0; gi < (int) groups.size() - 1; ++gi)
        {
            int chosen = 0;
            for (auto& t : groups[(size_t) gi].second) if (f.tags.contains (t)) ++chosen;
            const auto label = groups[(size_t) gi].first + (chosen > 0 ? " (" + juce::String (chosen) + ")" : juce::String());
            const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (Fonts::ui (11.5f, true), label)) + 22;
            auto r = tg.removeFromLeft (w);
            const bool on = gi == group;
            g.setColour (on ? col::bright : (chosen > 0 ? keyAccent : col::muted));
            g.setFont (Fonts::ui (11.5f, true));
            g.drawText (label, r, juce::Justification::centred);
            if (on) { g.setColour (keyAccent); g.fillRect (r.removeFromBottom (2).reduced (6, 0)); }
            hits.push_back ({ tagTabs.withX (r.getX()).withWidth (w), [this, gi] { group = gi; repaint(); } });
        }
        g.setColour (col::line); g.drawHorizontalLine (tagTabs.getBottom(), (float) tagTabs.getX(), (float) tagTabs.getRight());
        auto chips = tagArea.reduced (0, 4);
        auto line = chips.removeFromTop (26);
        for (auto& t : groups[(size_t) juce::jlimit (0, (int) groups.size() - 2, group)].second)
        {
            if (! chipsAt (line, t, f.tags.contains (t), keyAccent, [this, t] { auto& tags = filter().tags; if (tags.contains (t)) tags.removeString (t); else tags.add (t); refilter(); }))
            {
                if (chips.getHeight() < 26) break;
                line = chips.removeFromTop (26);
                chipsAt (line, t, f.tags.contains (t), keyAccent, [this, t] { auto& tags = filter().tags; if (tags.contains (t)) tags.removeString (t); else tags.add (t); refilter(); });
            }
        }
        // the count
        g.setColour (col::muted);
        g.setFont (Fonts::ui (11.5f));
        g.drawText (juce::String ((int) shown.size()) + " of " + juce::String ((int) all.size()) + " patches"
                        + (f.tags.isEmpty() ? juce::String() : "   tags: " + f.tags.joinIntoString (", ")),
                    countLine, juce::Justification::centredLeft, true);

        // the patch you're on
        paintDetail (g);
    }

    void paintDetail (juce::Graphics& g)
    {
        card (g, detail.toFloat());
        const int cur = current();
        const auto& all = rig::Engine::getKeysPresets();
        if (! juce::isPositiveAndBelow (cur, (int) all.size())) return;
        const auto& p = all[(size_t) cur];
        auto r = detail.reduced (16, 14);
        g.setColour (col::bright);
        g.setFont (Fonts::medium (19.0f));
        g.drawFittedText (p.name, r.removeFromTop (26), juce::Justification::centredLeft, 1);
        g.setColour (keyAccent);
        g.setFont (Fonts::ui (11.5f, true));
        g.drawText (p.category.toUpperCase() + "   " + p.id, r.removeFromTop (18), juce::Justification::centredLeft, true);
        r.removeFromTop (8);
        g.setColour (col::text);
        g.setFont (Fonts::ui (13.0f));
        juce::AttributedString desc;
        desc.append (p.description, Fonts::ui (13.0f), col::text);
        desc.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl;
        tl.createLayout (desc, (float) r.getWidth());
        tl.draw (g, r.removeFromTop ((int) tl.getHeight() + 2).toFloat());
        r.removeFromTop (12);
        auto kv = [&] (const juce::String& k, const juce::String& v)
        {
            if (v.isEmpty()) return;
            auto line = r.removeFromTop (19);
            g.setColour (col::dim); g.setFont (Fonts::ui (11.0f, true));
            g.drawText (k, line.removeFromLeft (92), juce::Justification::centredLeft);
            g.setColour (col::text); g.setFont (Fonts::ui (12.0f));
            g.drawText (v, line, juce::Justification::centredLeft, true);
        };
        kv ("OSC 1", p.oscA.isEmpty() ? "off" : p.oscA);
        kv ("OSC 2", p.oscB.isEmpty() ? "off" : p.oscB);
        kv ("CONFIG", p.config);
        kv ("CHARACTER", p.primaryCharacter());
        kv ("INTENSITY", p.intensity);
        r.removeFromTop (8);
        auto tagsLine = [&] (const juce::String& k, const juce::StringArray& v) { kv (k, v.joinIntoString (", ")); };
        tagsLine ("INSTRUMENT", p.instrument);
        tagsLine ("CHARACTER", p.character);
        tagsLine ("MOOD", p.mood);
        tagsLine ("ROLE", p.role);
        tagsLine ("DESIGN", p.design);
        r.removeFromTop (8);
        kv ("BY", p.author + "  v" + p.version);
        // favourite
        auto fav = detail.reduced (16, 14).removeFromBottom (30).removeFromLeft (150);
        const bool on = SynsmithProcessor::favourites().contains (p.name);
        g.setColour (on ? col::warn.withAlpha (0.2f) : col::raised);
        g.fillRoundedRectangle (fav.toFloat(), 6.0f);
        g.setColour (on ? col::warn : col::line2);
        g.drawRoundedRectangle (fav.toFloat().reduced (0.5f), 6.0f, 1.0f);
        g.setColour (on ? col::warn : col::text);
        g.setFont (Fonts::ui (12.0f, true));
        g.drawText (juce::String::fromUTF8 (on ? "\xe2\x98\x85 Favourite" : "\xe2\x98\x86 Add to favourites"), fav, juce::Justification::centred);
        const auto name = p.name;
        hits.push_back ({ fav, [this, name, on] { SynsmithProcessor::setFavourite (name, ! on); if (filter().favourites) refilter(); else repaint(); } });
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 14);
        cats = r.removeFromLeft (230);
        r.removeFromLeft (14);
        detail = r.removeFromRight (310);
        r.removeFromRight (14);
        auto top = r.removeFromTop (30);
        search.setBounds (top.removeFromLeft (juce::jmin (360, top.getWidth() / 2)));
        top.removeFromLeft (10);
        diceBar = top;
        r.removeFromTop (8);
        configBar = r.removeFromTop (26);
        r.removeFromTop (6);
        tagTabs = r.removeFromTop (26);
        tagArea = r.removeFromTop (62);
        countLine = r.removeFromTop (22);
        r.removeFromTop (4);
        list.setBounds (r);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        for (auto& [r, f] : hits)
            if (r.contains (e.getPosition())) { auto fn = f; fn(); return; }
    }

private:
    SynsmithProcessor::Filter& filter() { return ed.proc.filter; }
    int current() const { return ed.proc.sound != nullptr ? ed.proc.sound->getIndex() : 0; }

    void refilter()
    {
        shown = ed.proc.filtered();
        list.updateContent();
        syncSelection();
        repaint();
        ed.repaint();   // the header says what the dice follow
    }
    void syncSelection()
    {
        const auto it = std::find (shown.begin(), shown.end(), current());
        if (it != shown.end()) { list.selectRow ((int) (it - shown.begin()), true, true); }
        else list.deselectAllRows();
    }

    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
        const auto& p = rig::Engine::getKeysPresets()[(size_t) shown[(size_t) row]];
        auto r = juce::Rectangle<int> (0, 0, w, h);
        if (selected) { g.setColour (keyAccent.withAlpha (0.18f)); g.fillRect (r); g.setColour (keyAccent); g.fillRect (r.removeFromLeft (3)); }
        else if (row % 2) { g.setColour (col::raised.withAlpha (0.35f)); g.fillRect (r); }
        r = juce::Rectangle<int> (0, 0, w, h).reduced (12, 0);
        const bool fav = SynsmithProcessor::favourites().contains (p.name);
        g.setColour (fav ? col::warn : col::line2);
        g.setFont (Fonts::ui (13.0f));
        g.drawText (juce::String::fromUTF8 (fav ? "\xe2\x98\x85" : "\xe2\x98\x86"), r.removeFromLeft (20), juce::Justification::centredLeft);
        // intensity: six steps as bars
        static const juce::StringArray steps { "Subtle", "Soft", "Moderate", "Strong", "Heavy", "Extreme" };
        auto bars = r.removeFromRight (40).withSizeKeepingCentre (36, 14);
        const int lvl = steps.indexOf (p.intensity) + 1;
        for (int k = 0; k < 6; ++k)
        {
            const auto b = juce::Rectangle<float> ((float) bars.getX() + (float) k * 6.0f, (float) bars.getBottom() - 4.0f - (float) k * 2.0f, 4.0f, 4.0f + (float) k * 2.0f);
            g.setColour (k < lvl ? (lvl >= 5 ? col::rec : keyAccent).withAlpha (0.9f) : col::line2);
            g.fillRect (b);
        }
        r.removeFromRight (10);
        g.setColour (col::muted);
        g.setFont (Fonts::ui (11.0f));
        g.drawText (p.config, r.removeFromRight (110), juce::Justification::centredLeft, true);
        g.drawText (p.primaryCharacter(), r.removeFromRight (90), juce::Justification::centredLeft, true);
        auto top = r.removeFromTop (h / 2 + 2), bottom = r;
        g.setColour (selected ? col::bright : col::text);
        g.setFont (Fonts::ui (13.0f, true));
        g.drawText (p.name, top.withTrimmedTop (2), juce::Justification::bottomLeft, true);
        g.setColour (col::dim);
        g.setFont (Fonts::ui (11.0f));
        g.drawText (filter().category.isEmpty() ? p.category : p.role.joinIntoString (", "), bottom, juce::Justification::topLeft, true);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
        // the star toggles a favourite; anywhere else plays the patch
        if (e.x < 34) { const auto& n = rig::Engine::getKeysPresets()[(size_t) shown[(size_t) row]].name; SynsmithProcessor::setFavourite (n, ! SynsmithProcessor::favourites().contains (n)); list.repaintRow (row); repaint (detail); return; }
        load (shown[(size_t) row]);
    }
    void returnKeyPressed (int row) override { if (juce::isPositiveAndBelow (row, (int) shown.size())) load (shown[(size_t) row]); }
    void selectedRowsChanged (int row) override
    {
        // arrow keys audition as they move (a click loads in listBoxItemClicked)
        if (juce::isPositiveAndBelow (row, (int) shown.size()) && shown[(size_t) row] != current() && list.hasKeyboardFocus (true)) load (shown[(size_t) row]);
    }
    void load (int index)
    {
        ed.proc.loadSound (index);
        ed.rebuild();
        repaint();
    }

    juce::TextEditor search;
    juce::ListBox list;
    std::vector<int> shown;
    int group = 0;
    juce::Rectangle<int> cats, detail, configBar, diceBar, tagTabs, tagArea, countLine;
    std::vector<std::pair<juce::Rectangle<int>, std::function<void()>>> hits;
};

//==============================================================================
SynsmithEditor::SynsmithEditor (SynsmithProcessor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    {
        // the patches by category (the library's order inside each)
        const auto& all = rig::Engine::getKeysPresets();
        for (auto& cat : rig::Engine::getKeysCategories())
        {
            soundBox.addSectionHeading (cat);
            for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].category == cat) soundBox.addItem (all[(size_t) i].name, i + 1);
        }
    }
    soundBox.setSelectedId (proc.sound != nullptr ? proc.sound->getIndex() + 1 : 1, juce::dontSendNotification);
    soundBox.setTooltip ("The patch (BROWSE has the whole library, with tags and favourites)");
    soundBox.onChange = [this] { proc.loadSound (soundBox.getSelectedId() - 1); rebuild(); };
    addAndMakeVisible (soundBox);
    for (auto* b : { &prevBtn, &nextBtn })
    {
        b->getProperties().set ("flat", true);
        addAndMakeVisible (*b);
    }
    prevBtn.setTooltip ("The previous patch (in the browser's filter)");
    nextBtn.setTooltip ("The next patch (in the browser's filter)");
    prevBtn.onClick = [this] { step (-1); };
    nextBtn.onClick = [this] { step (1); };
    const char* names[] = { "SYNTH", "EFFECTS", "MOD", "BROWSE", "EASY" };
    for (int i = 0; i < numPages; ++i)
    {
        tabs[(size_t) i].setButtonText (names[i]);
        tabs[(size_t) i].setClickingTogglesState (false);
        tabs[(size_t) i].getProperties().set ("flat", true);
        tabs[(size_t) i].onClick = [this, i] { showPage (i); };
        addAndMakeVisible (tabs[(size_t) i]);
    }
    randomBtn.setTooltip ("Roll everything that isn't locked: oscillators, filter, envelopes, master, effects (tuning never changes). "
                          "With a filter set in BROWSE, the dice breed from the patches it lets through.");
    randomBtn.onClick = [this] { rollAll(); };
    randomBtn.glyph = icons::Dice;
    addAndMakeVisible (randomBtn);
    pages[0] = std::make_unique<SynthPage> (*this);
    pages[1] = std::make_unique<FxPage> (*this);
    pages[2] = std::make_unique<ModPage> (*this);
    pages[3] = std::make_unique<BrowsePage> (*this);
    pages[4] = std::make_unique<EasyPage> (*this);
    for (auto& pg : pages) addChildComponent (*pg);
    layerBar = std::make_unique<LayerBar> (*this);
    addChildComponent (*layerBar);
    engine().mods.watching = true;
    setSize (1180, 720);
    setResizable (true, true);
    setResizeLimits (980, 620, 2400, 1600);
    rebuild();
    showPage (4);
    engine().addListener (this);
    startTimerHz (30);
}

SynsmithEditor::~SynsmithEditor()
{
    engine().removeListener (this);
    engine().mods.watching = false;
}

rig::Block* SynsmithEditor::source()
{
    // the selected layer's
    if (const auto v = layers::read (engine()); ! v.layers.empty())
        return v.layers[(size_t) juce::jlimit (0, (int) v.layers.size() - 1, proc.selectedLayer)].source;
    rig::Block* syn = nullptr, *smp = nullptr;
    visitBlocks (engine().getRoot(), [&] (rig::Node& n)
    {
        if (syn == nullptr) if (auto* s = dynamic_cast<rig::SynthBlock*> (&n)) syn = s;
        if (smp == nullptr) if (auto* s = dynamic_cast<rig::SamplerBlock*> (&n)) smp = s;
    });
    return syn != nullptr ? syn : smp;
}

std::vector<rig::Block*> SynsmithEditor::effects()
{
    std::vector<rig::Block*> out;
    for (auto& n : engine().getRoot().nodes)
        if (n != nullptr && ! containsNotes (*n))
            if (auto* b = dynamic_cast<rig::Block*> (n.get())) out.push_back (b);
    return out;
}

juce::String SynsmithEditor::graphSignature()
{
    juce::String s;
    // the id and the address: a block remade under the same id (an undo, a patch) is a new block
    visitBlocks (engine().getRoot(), [&] (rig::Node& n) { s << n.id << ":" << juce::String::toHexString ((juce::pointer_sized_int) &n) << ";"; });
    s << (int) engine().mods.routes.size();
    return s;
}

void SynsmithEditor::rebuild()
{
    signature = graphSignature();
    proc.selectedLayer = juce::jlimit (0, juce::jmax (0, (int) layers::read (engine()).layers.size() - 1), proc.selectedLayer);
    if (layerBar != nullptr) layerBar->repaint();
    for (auto& pg : pages) pg->build();
    soundBox.setSelectedId (proc.sound != nullptr ? proc.sound->getIndex() + 1 : 1, juce::dontSendNotification);
    repaint();
}

void SynsmithEditor::step (int delta)
{
    auto list = proc.filtered();
    if (list.empty()) { list.resize (rig::Engine::getKeysPresets().size()); std::iota (list.begin(), list.end(), 0); }
    const int cur = proc.sound != nullptr ? proc.sound->getIndex() : 0;
    auto it = std::find (list.begin(), list.end(), cur);
    int at = it == list.end() ? (delta > 0 ? -1 : 0) : (int) (it - list.begin());
    at = (at + delta + (int) list.size()) % (int) list.size();
    proc.loadSound (list[(size_t) at]);
    rebuild();
}

void SynsmithEditor::showPage (int i)
{
    page = juce::jlimit (0, numPages - 1, i);
    for (int k = 0; k < numPages; ++k)
    {
        pages[k]->setVisible (k == page);
        tabs[(size_t) k].setToggleState (k == page, juce::dontSendNotification);
    }
    if (page == 2) pages[2]->build();
    resized();
}

void SynsmithEditor::nodeWillBeDeleted (rig::Node& n)
{
    // the pages hold the blocks' knobs and effect panels (with their own timers): drop what looks at this
    // block now, hide the rest (no painting, no clicks) and rebuild on the next tick
    stale = true;
    for (auto& pg : pages) { pg->forget (n); pg->setVisible (false); }
}

void SynsmithEditor::timerCallback()
{
    if (stale || graphSignature() != signature)
    {
        stale = false;
        rebuild();
        showPage (page);
    }
    pages[page]->tick();
    if (layerBar != nullptr && layerBar->isVisible() && ++barTicks % 3 == 0) layerBar->repaint();
}

void SynsmithEditor::selectLayer (int i)
{
    proc.selectedLayer = juce::jmax (0, i);
    rebuild();
}

void SynsmithEditor::repaintLayers() { if (layerBar != nullptr) layerBar->repaint(); }

void SynsmithEditor::rollLayerKeys (int i, juce::Random& rng)
{
    const auto v = layers::read (engine());
    if (! juce::isPositiveAndBelow (i, (int) v.layers.size())) return;
    proc.selectedLayer = i;
    auto* src = v.layers[(size_t) i].source;
    juce::StringArray keys;
    if (dynamic_cast<rig::SynthBlock*> (src) != nullptr) keys.addArray ({ "oscA", "oscB", "filter", "amp", "env2", "master" });
    else if (dynamic_cast<rig::EngineBlock*> (src) != nullptr) keys.addArray ({ "engine", "filter", "amp", "env2", "master" });
    else keys.add ("source");
    // its own effects: a new chain where it has one (now and then, one where it hasn't)
    if (v.isSplit() && (! v.layers[(size_t) i].fx.empty() || rng.nextFloat() < 0.3f)) keys.add ("fxchain:" + juce::String (i));
    for (auto& k : keys) if (! isLocked (k)) syndice::rollPanel (proc, k, rng);
}

void SynsmithEditor::rollLayer (int i)
{
    juce::Random rng;
    const int keep = proc.selectedLayer;
    {
        rig::Engine::UndoGroup group (engine());
        rollLayerKeys (i, rng);
    }
    proc.selectedLayer = keep;
    engine().markDirty();
    rebuild();
}

void SynsmithEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    g.setColour (col::header);
    g.fillRect (headerArea);
    g.setColour (col::line);
    g.drawHorizontalLine (headerArea.getBottom() - 1, 0.0f, (float) getWidth());
    // the wordmark: a key in Synsmith blue
    auto h = headerArea.reduced (16, 0);
    auto mark = h.removeFromLeft (28).toFloat().withSizeKeepingCentre (20.0f, 20.0f);
    g.setColour (keyAccent);
    g.drawRoundedRectangle (mark, 4.0f, 1.6f);
    for (int k = 1; k < 4; ++k) g.fillRect (mark.getX() + mark.getWidth() * (float) k / 4.0f - 1.5f, mark.getY() + 2.0f, 3.0f, mark.getHeight() * 0.55f);
    g.setColour (col::bright);
    g.setFont (Fonts::wordmark (15.0f));
    g.drawText ("SYNSMITH", h.removeFromLeft (130).withTrimmedLeft (8), juce::Justification::centredLeft);
    // what the dice will breed from
    if (! diceNote.isEmpty() && proc.diceFollowsFilter && ! proc.filter.isEmpty())
    {
        juce::StringArray what;
        if (proc.filter.category.isNotEmpty()) what.add (proc.filter.category);
        if (proc.filter.favourites) what.add ("Favourites");
        if (proc.filter.config.isNotEmpty()) what.add (proc.filter.config);
        what.addArray (proc.filter.tags);
        if (proc.filter.search.isNotEmpty()) what.add ("\"" + proc.filter.search + "\"");
        g.setColour (col::ok.withAlpha (0.85f));
        g.setFont (Fonts::ui (11.0f));
        g.drawFittedText ("Dice follow: " + what.joinIntoString (", "), diceNote, juce::Justification::centredRight, 2);
    }
}

void SynsmithEditor::resized()
{
    auto r = getLocalBounds();
    headerArea = r.removeFromTop (52);
    auto h = headerArea.reduced (16, 12);
    h.removeFromLeft (170);
    prevBtn.setBounds (h.removeFromLeft (26));
    soundBox.setBounds (h.removeFromLeft (230));
    nextBtn.setBounds (h.removeFromLeft (26));
    randomBtn.setBounds (h.removeFromRight (34).withSizeKeepingCentre (30, 28));
    h.removeFromRight (12);
    diceNote = h.removeFromRight (juce::jmin (220, juce::jmax (0, h.getWidth() - 450)));
    auto t = h.withSizeKeepingCentre (5 * 92, h.getHeight());
    // BROWSE first, then EASY, then the detail pages
    for (int k : { 3, 4, 0, 1, 2 }) tabs[(size_t) k].setBounds (t.removeFromLeft (92));
    const bool bar = page == 0 || page == 1 || page == 4;
    if (layerBar != nullptr)
    {
        layerBar->setVisible (bar);
        if (bar) layerBar->setBounds (r.removeFromTop (50).withTrimmedTop (6));
    }
    for (auto& pg : pages) pg->setBounds (r);
}

void SynsmithEditor::rollPanel (const juce::String& key)
{
    if (key == "macros") { if (auto* e = dynamic_cast<EasyPage*> (pages[4].get())) e->rollTheMacros(); return; }
    juce::Random rng;
    syndice::rollPanel (proc, key, rng);
    repaint();
}

void SynsmithEditor::rollAll()
{
    juce::Random rng;
    const auto v = layers::read (engine());
    if (v.layers.size() > 1)
    {
        // layers: each unlocked layer rolls (its sound, its effects), then the master chain
        const int keep = proc.selectedLayer;
        {
            rig::Engine::UndoGroup group (engine());
            for (int i = 0; i < (int) v.layers.size(); ++i) if (! isLocked ("layer:" + juce::String (i))) rollLayerKeys (i, rng);
            if (! isLocked ("fxchain")) syndice::rollPanel (proc, "fxchain", rng);
        }
        proc.selectedLayer = keep;
        engine().markDirty();
    }
    else syndice::rollAll (proc, rng);
    rebuild();
}

void installSynsmithEditor()
{
    SynsmithProcessor::editorFactory() = [] (SynsmithProcessor& k) -> juce::AudioProcessorEditor* { return new SynsmithEditor (k); };
}

} // namespace ts
