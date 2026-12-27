#include "SynsmithEditor.h"
#include "SynsmithMatch.h"
#include "SynsmithDice.h"
#include <juce_dsp/juce_dsp.h>

namespace ts::ui
{
void card (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour c) { g.setColour (c); g.fillRoundedRectangle (r, radius); }
void label (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, bool bold, juce::Colour c, juce::Justification j)
{
    g.setColour (c); g.setFont (Fonts::ui (size, bold)); g.drawText (t, r, j, true);
}
float widthOf (const juce::String& t, float size, bool bold) { return juce::GlyphArrangement::getStringWidth (Fonts::ui (size, bold), t); }

//==============================================================================
void KnobView::mouseDown (const juce::MouseEvent& e)
{
    if (! knob.ok()) return;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.addSectionHeader (knob.spec().name + ": " + knob.text());
        juce::Component::SafePointer<KnobView> safe (this);
        m.addItem ("Type a value", [safe] { if (safe != nullptr) safe->type(); });
        m.addItem ("Back to where it starts", [safe] { if (safe != nullptr) { safe->ed.engine().checkpoint(); safe->knob.set (safe->knob.spec().def); safe->ed.changed(); if (safe->onChange) safe->onChange(); safe->repaint(); } });
        if (knob.movable())
        {
            juce::PopupMenu by;
            auto& mods = ed.engine().mods;
            for (int s : { 9, 10, 11, 12, 0, 1, 2, 6, 3, 4, 5, 13, 14, 15, 16, 17 })
            {
                bool on = false;
                for (auto& r : mods.routes) on = on || (r.source == s && r.target == knob.block->id && r.param == knob.param);
                by.addItem (nameOf (mods.source (s)), true, on, [safe, s, on]
                {
                    if (safe == nullptr) return;
                    auto& en = safe->ed.engine();
                    if (on) { for (int i = (int) en.mods.routes.size(); --i >= 0;) if (auto& r = en.mods.routes[(size_t) i]; r.source == s && r.target == safe->knob.block->id && r.param == safe->knob.param) en.removeModRoute (i); }
                    else en.addModRoute (s, safe->knob.block->id, safe->knob.param, 0.3f);
                    safe->ed.rebuild();
                });
            }
            m.addSeparator();
            m.addSubMenu ("Moved by", by);
            for (int i = 0; i < (int) mods.routes.size(); ++i)
                if (auto& r = mods.routes[(size_t) i]; r.target == knob.block->id && r.param == knob.param)
                    m.addItem ("Open " + nameOf (mods.source (r.source)) + "  (" + juce::String (juce::roundToInt (r.amount * 100)) + "%)", [safe, s = r.source] { if (safe != nullptr) safe->ed.openMovement (s); });
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
        return;
    }
    ed.engine().checkpoint();
    dragging = true; moved = 0; start = knob.p(); last = e.position; fine = e.mods.isShiftDown(); loose = false;
    repaint();
}

void KnobView::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging || ! knob.ok()) return;
    // measured step by step, so Shift can come and go without a jump
    const float d = (e.position.x - last.x) - (e.position.y - last.y);
    last = e.position;
    if (e.mods.isShiftDown() != fine) { fine = ! fine; start = knob.p(); moved = 0; loose = ! fine; }
    if (semitones())
    {
        // whole semitones; with Shift, hundredths. (Letting go of Shift keeps the cents until the knob is really turned.)
        const auto& s = knob.spec(); const float range = s.max - s.min;
        moved += d * (fine ? 0.01f : 0.14f) / range;
        const float v = s.fromProportion (juce::jlimit (0.0f, 1.0f, start + moved));
        if (fine) knob.set (v); else if (! loose || std::abs (moved) * range > 0.8f) { loose = false; knob.set (std::round (v)); }
    }
    else
    {
        moved += d * (fine ? 0.0004f : 0.0045f);
        knob.setP (start + moved);
    }
    ed.changed();
    if (onChange) onChange();
    repaint();
}
void KnobView::mouseUp (const juce::MouseEvent&) { dragging = false; repaint(); }
void KnobView::mouseDoubleClick (const juce::MouseEvent& e) { if (knob.ok() && ! e.mods.isPopupMenu()) { knob.set (knob.spec().def); ed.changed(); if (onChange) onChange(); repaint(); } }
void KnobView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! knob.ok() || std::abs (w.deltaY) < 1.0e-4f) return;
    const auto& s = knob.spec();
    if (semitones()) { const float now = knob.block->getBase (knob.param), up = w.deltaY > 0 ? 1.0f : -1.0f; knob.set (juce::jlimit (s.min, s.max, e.mods.isShiftDown() ? now + 0.05f * up : up > 0 ? std::floor (now + 1.001f) : std::ceil (now - 1.001f))); }
    else if (s.isChoice() || s.decimals == 0 && s.max - s.min < 40) knob.set (juce::jlimit (s.min, s.max, knob.block->getBase (knob.param) + (w.deltaY > 0 ? 1.0f : -1.0f)));
    else knob.setP (knob.p() + w.deltaY * (e.mods.isShiftDown() ? 0.01f : 0.08f));
    ed.changed();
    if (onChange) onChange();
    repaint();
}
void KnobView::itemDropped (const SourceDetails& d)
{
    over = false;
    if (knob.ok()) { ed.engine().checkpoint(); ed.engine().addModRoute (d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue(), knob.block->id, knob.param, 0.3f); }
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SynsmithEditor> (&ed)] { if (safe != nullptr) safe->rebuild(); });
}
void drawIcon (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.addTransform (juce::AffineTransform::scale (r.getWidth() / 100.0f).translated (r.getX(), r.getY()));
    const bool small = r.getWidth() < 40.0f;
    const juce::Rectangle<float> box (3, 3, 94, 94);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff292e37), 0, 0, juce::Colour (0xff0b0d11), 0, 100, false)); g.fillRoundedRectangle (box, 23);
    g.setColour (juce::Colour (0xff454d59)); g.drawRoundedRectangle (box, 23, small ? 3.0f : 1.4f);
    auto stand = [small] (float dx, float k) { juce::Path p; for (int i = 0; i <= 80; ++i) { const float t = (float) i / 80.0f, x = 50 + dx + (small ? 26.0f : 22.0f) * k * std::cos (3 * juce::MathConstants<float>::pi * t), y = small ? 16 + 68 * t : 19 + 62 * t; if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); } return p; };
    auto fill = [&g] (float a) { juce::ColourGradient c (wave.withAlpha (a), 0, 16, model.withAlpha (a), 0, 84, false); c.addColour (0.42, wave.withAlpha (a)); c.addColour (0.62, model.withAlpha (a)); g.setGradientFill (c); };
    const auto cap = juce::PathStrokeType::rounded; const auto join = juce::PathStrokeType::curved;
    if (! small) for (float dx : { -13.0f, 13.0f }) { fill (0.3f); g.strokePath (stand (dx, 0.9f), { 2.6f, join, cap }); }
    fill (1.0f); g.strokePath (stand (0, 1), { small ? 16.0f : 10.5f, join, cap });
}

juce::String helpFor (const rig::Block& b, int param)
{
    static const std::map<juce::String, const char*> layer {
        { "pos", "Which shape of the wave's table you hear" }, { "bendw", "Pushes the wave's middle to one side" }, { "fold", "Folds the peaks back on themselves: more and more harmonics" }, { "harm", "Adds a harmonic to every one that is there" },
        { "unison", "How many copies play together" }, { "detune", "How far apart in pitch the copies are" }, { "spread", "How wide the copies sit" }, { "noise", "Breath and grit mixed into the wave" },
        { "size", "How big the object is: its pitch stays, its body changes" }, { "material", "From soft (flesh, wood) to hard (glass, steel)" }, { "stiff", "Stiffer objects ring further from a clean harmonic series" }, { "ring", "How long it rings after it is struck" },
        { "body", "How much of the hollow behind it you hear" }, { "force", "How hard it is hit, bowed or blown" }, { "rough", "The grain of the bow, the breath in the pipe, the rattle in the strike" }, { "chaos", "Loose parts and bad joints: it stops behaving" },
        { "level", "How loud this layer is" }, { "pan", "Left or right" }, { "width", "Down: the middle only. Up: wider than it was" }, { "velocity", "How much harder keys are louder" },
        { "cutoff", "Where the filter starts to cut" }, { "res", "Rings at the cutoff" }, { "low", "Nothing below this" }, { "high", "Nothing above this" }, { "modamt", "How strongly the other layer drives this one" } };
    static const std::map<juce::String, const char*> master {
        { "cutoff", "Where the filter starts to cut" }, { "res", "Rings at the cutoff" }, { "drive", "How hard everything is pushed" }, { "dirtmix", "Clean on the left, dirt on the right" }, { "dirtout", "How loud it comes out of the dirt" },
        { "squeeze", "Holds the loud parts down and brings the rest up" }, { "width", "Down: the middle only. Up: wider than it was" }, { "out", "The level after everything here" } };
    static const std::map<juce::String, const char*> envelope { { "attack", "How long it takes to arrive" }, { "decay", "How long it takes to fall to where it holds" }, { "sustain", "Where it holds while the key is down" }, { "release", "How long it lasts after the key" } };
    const auto& id = b.getSpecs()[(size_t) param].id;
    const auto& mine = b.getType() == rig::NodeType::Master ? master : layer;
    if (const auto it = mine.find (id); it != mine.end() && (b.getType() == rig::NodeType::Master || b.getType() == rig::NodeType::Layer)) return it->second;
    for (auto& [word, text] : envelope) if (b.getSpecs()[(size_t) param].name.containsIgnoreCase (word)) return text;
    return {};
}

juce::String KnobView::getTooltip()
{
    if (! knob.ok()) return {};
    juce::String t = knob.spec().name + ": " + knob.text();
    if (const auto help = tip.isNotEmpty() ? tip : helpFor (*knob.block, knob.param); help.isNotEmpty()) t << "\n" << help;
    for (auto& r : ed.engine().mods.routes)
        if (r.target == knob.block->id && r.param == knob.param) t << "\n" << nameOf (ed.engine().mods.source (r.source)) << " moves it " << (r.amount > 0 ? "+" : "") << juce::roundToInt (r.amount * 100) << "%";
    return t;
}
void KnobView::type()
{
    if (! knob.ok()) return;
    box = std::make_unique<juce::TextEditor>();
    addAndMakeVisible (*box);
    box->setBounds (getLocalBounds().withSizeKeepingCentre (juce::jmin (90, getWidth()), 26));
    box->setFont (Fonts::ui (13.0f)); box->setJustification (juce::Justification::centred);
    box->setText (knob.text(), false); box->selectAll(); box->grabKeyboardFocus();
    auto done = [this] (bool take)
    {
        if (box == nullptr) return;
        if (take)
        {
            const auto t = box->getText().trim().toLowerCase();
            float v = t.retainCharacters ("0123456789.-").getFloatValue();
            const auto& s = knob.spec();
            if (s.unit == "ms" && t.endsWith ("s") && ! t.endsWith ("ms")) v *= 1000.0f;
            if (s.unit == "Hz" && t.contains ("k")) v *= 1000.0f;
            if (s.id == "pan" && t.contains ("l")) v = -std::abs (v);
            if (t.containsAnyOf ("0123456789")) { ed.engine().checkpoint(); knob.set (v); ed.changed(); if (onChange) onChange(); }
        }
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<KnobView> (this)] { if (safe != nullptr) { safe->box.reset(); safe->repaint(); } });
    };
    box->onReturnKey = [done] { done (true); };
    box->onEscapeKey = [done] { done (false); };
    box->onFocusLost = [done] { done (true); };
}

//==============================================================================
static juce::Path arc (juce::Point<float> c, float r, float a, float b)
{
    juce::Path p;
    const float s = juce::MathConstants<float>::pi * 1.25f, w = juce::MathConstants<float>::pi * 1.5f;
    p.addCentredArc (c.x, c.y, r, r, 0, s + w * a - juce::MathConstants<float>::twoPi, s + w * b - juce::MathConstants<float>::twoPi, true);
    return p;
}

void Dial::paint (juce::Graphics& g)
{
    if (! knob.ok()) return;
    const float k = dia / 54.0f;
    const juce::Point<float> c ((float) getWidth() * 0.5f, dia * 0.5f + 1.0f);
    const auto& s = knob.spec();
    const float p = knob.p(), r = 21.0f * k;
    const juce::PathStrokeType st (4.5f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const bool hot = isMouseOver() || dragging || over;
    g.setColour (over ? colour.withAlpha (0.35f) : track.brighter (hot ? 0.12f : 0.0f));
    g.strokePath (arc (c, r, 0, 1), st);
    // two-way knobs fill from where zero is
    const bool two = s.min < 0 && s.max > 0 && s.unit != "dB";
    const float z = two ? s.toProportion (0.0f) : 0.0f;
    g.setColour (colour);
    g.strokePath (arc (c, r, juce::jmin (p, z) - (two ? 0.004f : 0.0f), juce::jmax (p, z) + 0.004f), st);
    // what moves it: its reach, and where it is now
    auto& mods = ed.engine().mods;
    float ring = 26.0f * k;
    for (auto& m : mods.routes)
        if (m.target == knob.block->id && m.param == knob.param)
        {
            const auto& src = mods.source (m.source);
            const float a = juce::jlimit (0.0f, 1.0f, p + (src.isBipolar() ? -std::abs (m.amount) : juce::jmin (0.0f, m.amount))), b = juce::jlimit (0.0f, 1.0f, p + (src.isBipolar() ? std::abs (m.amount) : juce::jmax (0.0f, m.amount)));
            g.setColour (src.getColour());
            g.strokePath (arc (c, ring, a, b), juce::PathStrokeType (2.0f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;
        }
    const float at = juce::MathConstants<float>::pi * (1.25f + 1.5f * knob.live());
    const juce::Point<float> dir (std::sin (at), -std::cos (at));
    g.setColour (col::bright);
    g.drawLine ({ c + dir * 8.0f * k, c + dir * 14.0f * k }, 2.4f * k);
    const float big = dia > 80 ? 14.0f : 12.0f;
    label (g, name, { 0, dia + 1.0f, (float) getWidth(), big + 4.0f }, big, false, hot ? col::bright : col::text, juce::Justification::centred);
    if (showValue) { g.setColour (soft); g.setFont (Fonts::mono (11.0f)); g.drawText (knob.text(), juce::Rectangle<float> (0, dia + big + 4.0f, (float) getWidth(), 15.0f), juce::Justification::centred, false); }
    else if (dragging) { g.setColour (col::card); g.fillRect (0.0f, dia + 1.0f, (float) getWidth(), big + 4.0f); g.setColour (soft); g.setFont (Fonts::mono (11.0f)); g.drawText (knob.text(), juce::Rectangle<float> (0, dia + 1.0f, (float) getWidth(), big + 4.0f), juce::Justification::centred, false); }
}

void Cell::paint (juce::Graphics& g)
{
    if (! knob.ok()) return;
    auto r = getLocalBounds().toFloat();
    card (g, r, 6.0f, over ? colour.withAlpha (0.35f) : isMouseOver() || dragging ? chipOn : chip);
    label (g, name, r.reduced (9, 0), 12.0f, true, colour);
    g.setColour (col::text); g.setFont (Fonts::mono (11.0f));
    g.drawText (knob.text(), r.reduced (9, 0), juce::Justification::centredRight, false);
}

void Press::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (! quiet || isMouseOver()) card (g, r, 7.0f, on ? lit : isMouseOver() ? chipOn : chip);
    r = r.reduced (chevron || ! glyph.isEmpty() ? 9.0f : 4.0f, 0);
    const auto c = on ? well : quiet ? soft : col::text;
    if (! glyph.isEmpty())
    {
        auto b = r.removeFromLeft (15).withSizeKeepingCentre (14, 14);
        g.setColour (c); g.fillPath (glyph, glyph.getTransformToScaleToFit (b, true)); r.removeFromLeft (4);
    }
    if (chevron)
    {
        auto b = r.removeFromRight (12); const auto m = b.getCentre();
        juce::Path p; p.startNewSubPath (m.x - 4, m.y - 2); p.lineTo (m.x, m.y + 2.5f); p.lineTo (m.x + 4, m.y - 2);
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    label (g, text, left ? r.withTrimmedLeft (7) : r, text.length() == 1 ? 17.0f : 12.0f, true, c, chevron || left ? juce::Justification::centredLeft : juce::Justification::centred);
}

juce::Rectangle<float> Choose::cell (int i) const
{
    auto r = getLocalBounds().toFloat().reduced (2);
    if (even) return r.withWidth (r.getWidth() / (float) options.size()).translated (r.getWidth() / (float) options.size() * (float) i, 0);
    float total = 0, x = r.getX();
    for (auto& o : options) total += widthOf (o, 12.0f, true) + 20.0f;
    const float k = r.getWidth() / total;
    for (int j = 0; j < i; ++j) x += (widthOf (options[j], 12.0f, true) + 20.0f) * k;
    return { x, r.getY(), (widthOf (options[i], 12.0f, true) + 20.0f) * k, r.getHeight() };
}
void Choose::paint (juce::Graphics& g)
{
    card (g, getLocalBounds().toFloat(), 8.0f, col::bg);
    const int now = get ? get() : 0;
    for (int i = 0; i < options.size(); ++i)
    {
        if (i == now) card (g, cell (i), 6.0f, colour);
        label (g, options[i], cell (i), 12.0f, true, i == now ? well : plain, juce::Justification::centred);
    }
}
void Choose::mouseUp (const juce::MouseEvent& e) { for (int i = 0; i < options.size(); ++i) if (cell (i).contains (e.position)) { if (set) set (i); repaint(); return; } }

void Tools::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (! plainLook) card (g, r, 7.0f, chip);
    const bool locked = ed.isLocked (key);
    const auto m = getMouseXYRelative().toFloat();
    auto d = r.removeFromLeft (r.getWidth() * 0.5f), l = r;
    const float s = juce::jmin (17.0f, d.getHeight() * 0.62f);
    const bool over = isMouseOver() && d.contains (m) && ! locked;
    if (over)
    {
        // filled up to the mouse: how far this click would go
        card (g, d.reduced (1), 6.0f, chipOn);
        const float a = amountAt (m.x); juce::Graphics::ScopedSaveState ss (g);
        juce::Path p; p.addRoundedRectangle (d.reduced (1), 6.0f); g.reduceClipRegion (p);
        g.setColour (wave.interpolatedWith (col::warn, a).withAlpha (0.55f)); g.fillRect (d.withWidth (3.0f + a * (d.getWidth() - 4.0f)));
    }
    if (isMouseOver() && l.contains (m)) card (g, l.reduced (1), 6.0f, chipOn);
    icons::drawDice (g, d.withSizeKeepingCentre (s, s), locked ? col::dim : col::text);
    icons::drawLock (g, l.withSizeKeepingCentre (s, s), locked ? col::warn : soft, locked);
}
void Tools::mouseDown (const juce::MouseEvent& e)
{
    if (e.x >= getWidth() / 2) ed.toggleLock (key);
    else if (! ed.isLocked (key)) ed.roll (key, amountAt (e.position.x));
    repaint();
}
juce::String Tools::getTooltip()
{
    if (getMouseXYRelative().x >= getWidth() / 2) return ed.isLocked (key) ? "Locked: the dice leave this alone. Click to unlock." : "Lock: keep the dice off this.";
    if (ed.isLocked (key)) return "Locked.";
    const auto how = wordFor (amountAt ((float) getMouseXYRelative().x));
    return (key == "all" ? "Roll everything that isn't locked: " : "Roll this: ") + how + ". Click further left for less, further right for more." + (key == "all" ? " It follows what you choose in Browse." : "");
}

//==============================================================================
void MatchButton::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); const auto main = r.withTrimmedRight (arrow), end = r.withLeft (r.getRight() - arrow);
    const auto m = getMouseXYRelative().toFloat(); const bool over = isMouseOver();
    card (g, r, 7.0f, chip);
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path p; p.addRoundedRectangle (r, 7.0f); g.reduceClipRegion (p);
    if (over && end.contains (m)) { g.setColour (chipOn); g.fillRect (end); }
    if (over && main.contains (m))
    {
        g.setColour (chipOn); g.fillRect (main);
        if (target().isNotEmpty()) { const float a = juce::jlimit (0.0f, 1.0f, (m.x - 4.0f) / (main.getWidth() - 8.0f)); g.setColour (wave.interpolatedWith (col::warn, a).withAlpha (0.55f)); g.fillRect (main.withWidth (m.x)); }
    }
    label (g, "Match", main.withTrimmedLeft (3), 12.0f, true, col::text, juce::Justification::centred);
    const auto c = end.getCentre(); juce::Path q; q.startNewSubPath (c.x - 5, c.y - 2); q.lineTo (c.x - 1, c.y + 2.5f); q.lineTo (c.x + 3, c.y - 2);
    g.setColour (soft); g.strokePath (q, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
juce::String MatchButton::target() const
{
    const auto to = ed.proc.matchTo;
    if (to.startsWith ("open:") && match::find (to.getTrailingIntValue()) != nullptr) return to;
    if (to == "self" && ed.proc.matchSelf.isValid()) return to;
    if (to.startsWith ("sound:") || (to.startsWith ("kept:") && match::kept().contains (to.substring (5)))) return to;
    const auto o = match::others (ed.proc);
    return o.size() == 1 ? "open:" + juce::String (o.front().id) : juce::String();
}
void MatchButton::mouseDown (const juce::MouseEvent& e)
{
    const float a = juce::jlimit (0.0f, 1.0f, (e.position.x - 4.0f) / ((float) getWidth() - arrow - 8.0f));
    if (e.position.x > (float) getWidth() - arrow || e.mods.isPopupMenu()) { menu (0.35f); return; }
    if (const auto t = target(); t.isNotEmpty()) go (t, a); else menu (a);
}
void MatchButton::go (const juce::String& to, float amount) { ed.proc.matchTo = to; ed.matchWith (to, amount); repaint(); }
void MatchButton::menu (float amount)
{
    juce::PopupMenu m; juce::Component::SafePointer<MatchButton> s (this); const auto now = target();
    auto item = [&] (juce::PopupMenu& to, const juce::String& name, const juce::String& what) { to.addItem (name, true, what == now, [s, what, amount] { if (s != nullptr) s->go (what, amount); }); };
    m.addSectionHeader ("Make a sound that belongs with");
    const auto o = match::others (ed.proc);
    for (auto& x : o) item (m, x.name, "open:" + juce::String (x.id));
    if (o.empty()) m.addItem ("(no other Synsmith is open)", false, false, [] {});
    const auto k = match::kept();
    if (! k.isEmpty()) { m.addSeparator(); for (auto& n : k) item (m, n, "kept:" + n); }
    m.addSeparator();
    if (ed.proc.matchSelf.isValid()) item (m, ed.matchName ("self") + " (as it was)", "self");
    m.addItem ("This sound", [s, amount] { if (s == nullptr) return; const auto now2 = match::of (s->ed.proc); s->ed.proc.matchSelf = now2.state; if (now2.ok()) { s->ed.proc.matchSelf.setProperty ("name", s->ed.proc.soundName(), nullptr); s->go ("self", amount); } });
    juce::PopupMenu lib; const auto& all = library::patches();
    for (auto& c : library::categories()) { juce::PopupMenu q; for (int i = 0; i < (int) all.size(); ++i) if (c == all[(size_t) i].category) item (q, all[(size_t) i].name, "sound:" + juce::String (i)); lib.addSubMenu (c, q); }
    m.addSubMenu ("A sound from the library", lib);
    m.addSeparator();
    m.addItem ("Keep this sound, to match later", [s] { if (s != nullptr) s->ed.keepForMatching(); });
    if (! k.isEmpty()) { juce::PopupMenu q; for (auto& n : k) q.addItem (n, [n] { match::forget (n); }); m.addSubMenu ("Forget a kept sound", q); }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (220));
}
juce::String MatchButton::getTooltip()
{
    if (getMouseXYRelative().x > getWidth() - (int) arrow) return "What to match";
    const auto& f = ed.proc.filter; const auto t = target();
    return "Make a sound that belongs with " + (t.isEmpty() ? juce::String ("another one") : ed.matchName (t)) + ". " + (f.isEmpty() ? "It keeps this one's shape: choose a kind in Browse first (bass, say) for something new." : "Its kind is what you chose in Browse. Left for close to it, right for a distant cousin.");
}

//==============================================================================
struct Shelf::Grid : juce::Component
{
    explicit Grid (Shelf& s) : sh (s) {}
    Shelf& sh;
    int hover = -1;
    juce::Rectangle<float> tile (int i) const
    {
        const int n = sh.kind.columns; const float gap = 8.0f, w = ((float) getWidth() - gap * (float) (n - 1)) / (float) n;
        return { (float) (i % n) * (w + gap), (float) (i / n) * (sh.kind.tileH + gap), w, sh.kind.tileH };
    }
    int at (juce::Point<float> p) const { for (int i = 0; i < (int) sh.shown.size(); ++i) if (tile (i).contains (p)) return i; return -1; }
    void paint (juce::Graphics& g) override
    {
        const auto clip = g.getClipBounds().toFloat();
        for (int i = 0; i < (int) sh.shown.size(); ++i)
        {
            const auto r = tile (i);
            if (! r.intersects (clip)) continue;
            const auto& it = sh.kind.items[(size_t) sh.shown[(size_t) i]];
            const bool cur = it.name == sh.kind.current, h = i == hover;
            card (g, r, 8.0f, h ? col::raised.brighter (0.05f) : col::bg);
            if (cur || h) { g.setColour (cur ? sh.kind.colour : col::line2.brighter (0.2f)); g.drawRoundedRectangle (r.reduced (0.75f), 8.0f, 1.5f); }
            {
                juce::Graphics::ScopedSaveState ss (g);
                auto pic = r.withTrimmedBottom (24).reduced (9, 6);
                g.reduceClipRegion (pic.expanded (4).toNearestInt());
                sh.kind.draw (g, pic, sh.shown[(size_t) i], sh.kind.colour);
            }
            label (g, it.name, r.withTop (r.getBottom() - 25).reduced (9, 0).withTrimmedBottom (4), 12.0f, true, cur ? col::bright : col::text);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int i = at (e.position);
        if (i == hover) return;
        hover = i;
        if (i >= 0) { sh.tried = sh.shown[(size_t) i]; sh.kind.tryOn (sh.tried); }
        repaint();
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; if (! sh.kept && sh.tried >= 0) { sh.kind.putBack(); sh.tried = -1; } repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = at (e.position);
        if (i < 0) return;
        const int item = sh.shown[(size_t) i];
        if (e.mods.isPopupMenu())
        {
            if (! sh.kind.items[(size_t) item].mine || ! sh.kind.remove) return;
            juce::PopupMenu m;
            m.addItem ("Remove \"" + sh.kind.items[(size_t) item].name + "\"", [safe = juce::Component::SafePointer<Shelf> (&sh), item] { if (safe != nullptr) safe->kind.remove (item); });
            m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
            return;
        }
        sh.choose (item);
    }
};

Shelf::Shelf (SynsmithEditor& e, Kind k) : ed (e), kind (std::move (k))
{
    cats.add ("Everything");
    for (auto& i : kind.items) cats.addIfNotAlreadyThere (i.category);
    cat = cats[0];
    search.setTextToShowWhenEmpty ("Search " + kind.title.toLowerCase(), soft);
    search.setFont (Fonts::ui (13.0f)); search.setIndents (11, 9);
    search.setColour (juce::TextEditor::backgroundColourId, col::bg); search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack); search.setColour (juce::TextEditor::focusedOutlineColourId, kind.colour.withAlpha (0.6f));
    search.onTextChange = [this] { refill(); };
    search.onEscapeKey = [this] { ed.closeShelf(); };
    addAndMakeVisible (search);
    for (auto& [t, f] : kind.actions) { auto* b = buttons.add (new Press (t)); b->onClick = f; addAndMakeVisible (b); }
    if (kind.diceKey.isNotEmpty()) { tools = std::make_unique<Tools> (ed, kind.diceKey); addAndMakeVisible (*tools); }
    for (auto& c : cats)
    {
        auto* b = catButtons.add (new Press (c));
        b->left = true; b->quiet = c != cat; b->onClick = [this, c] { cat = c; for (int i = 0; i < catButtons.size(); ++i) { catButtons[i]->quiet = cats[i] != cat; catButtons[i]->repaint(); } refill(); };
        addAndMakeVisible (b);
    }
    grid = std::make_unique<Grid> (*this);
    view.setViewedComponent (grid.get(), false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (8);
    addAndMakeVisible (view);
    setWantsKeyboardFocus (true);
    refill();
}
Shelf::~Shelf() { if (! kept && tried >= 0) kind.putBack(); }

void Shelf::refill()
{
    shown.clear();
    const auto q = search.getText().trim();
    for (int i = 0; i < (int) kind.items.size(); ++i)
    {
        const auto& it = kind.items[(size_t) i];
        if (cat != cats[0] && it.category != cat) continue;
        if (q.isNotEmpty() && ! (it.name + " " + it.category).containsIgnoreCase (q)) continue;
        shown.push_back (i);
    }
    resized();
    grid->repaint();
}
void Shelf::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 24, { 0, 10 }).drawForRectangle (g, getLocalBounds().reduced (18));
    r = r.reduced (18);
    card (g, r, 10.0f, col::raised);
    g.setColour (chipOn); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
    label (g, kind.hint, r.reduced (15, 10).removeFromBottom (18), 12.0f, false, soft);
}
void Shelf::resized()
{
    auto r = getLocalBounds().reduced (18).reduced (14);
    auto top = r.removeFromTop (34);
    if (tools != nullptr) { tools->setBounds (top.removeFromRight (62)); top.removeFromRight (8); }
    for (int i = buttons.size(); --i >= 0;) { buttons[i]->setBounds (top.removeFromRight (buttons[i]->wants())); top.removeFromRight (8); }
    search.setBounds (top);
    r.removeFromTop (12); r.removeFromBottom (26);
    auto left = r.removeFromLeft (142); r.removeFromLeft (14);
    const int h = juce::jmin (32, left.getHeight() / juce::jmax (1, catButtons.size()));
    for (auto* b : catButtons) b->setBounds (left.removeFromTop (h).reduced (0, 1));
    view.setBounds (r);
    const int rowsN = ((int) shown.size() + kind.columns - 1) / kind.columns;
    grid->setSize (r.getWidth() - 12, juce::jmax (r.getHeight(), (int) ((float) rowsN * (kind.tileH + 8.0f))));
}
bool Shelf::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { ed.closeShelf(); return true; }
    return false;
}
void Shelf::choose (int item)
{
    kind.putBack();
    ed.engine().checkpoint();
    kept = true;
    kind.keep (item);
    ed.changed();
    ed.closeShelf();
}
void Shelf::step (int) {}

//==============================================================================
std::pair<double, double> Portrait::span (const rig::LayerBlock& b)
{
    using L = rig::LayerBlock;
    auto s = [&] (int i) { return (double) b.getBase (i) * 0.001; };
    const double body = juce::jmax (s (L::pAAtk) + s (L::pADec) * (b.getBase (L::pASus) < 99 ? 1.5 : 0.4), s (L::pEAtk) + s (L::pEDec) * (std::abs (b.getBase (L::pFEnv)) > 2 ? 1.3 : 0.0));
    const double held = juce::jlimit (0.35, 16.0, body * 1.25 + 0.15);
    const double rel = juce::jlimit (0.15, 8.0, s (L::pARel) * 1.1);
    return { held, held + rel };
}

void Portrait::follow (const rig::LayerBlock* b, juce::Colour c)
{
    if (b == nullptr) return;
    auto s = b->toState();
    s.removeProperty ("id", nullptr);
    const auto h = s.toXmlString().hashCode64() ^ (juce::int64) c.getARGB();
    if (h == hash) return;
    hash = h; wanted = s; when = span (*b); colour = c;
    startTimer (isTimerRunning() ? 160 : 60);
}

void Portrait::timerCallback()
{
    stopTimer();
    const int mine = ++*turn;
    pool.addJob ([this, s = wanted, w = when, c = colour, mine, flag = turn]
    {
        if (flag->load() != mine) return;     // something newer is waiting
        const double rate = w.second < 5.0 ? 32000.0 : 24000.0;
        const auto p = Preview::render (s, 48, w.first, w.second, rate);
        if (flag->load() != mine) return;
        auto k = std::make_shared<Look>();
        k->held = w.first; k->total = w.second;
        const int n = (int) p.l.size();
        float pk = 0.02f;
        for (int i = 0; i < n; ++i) pk = juce::jmax (pk, std::abs (p.l[(size_t) i]), std::abs (p.r[(size_t) i]));
        for (int x = 0; x < columns; ++x)
        {
            float a = 0, z = 0;
            const int from = (int) ((juce::int64) n * x / columns), to = juce::jmax (from + 1, (int) ((juce::int64) n * (x + 1) / columns));
            for (int i = from; i < to && i < n; ++i) { a = juce::jmax (a, p.l[(size_t) i], p.r[(size_t) i]); z = juce::jmin (z, p.l[(size_t) i], p.r[(size_t) i]); }
            k->top.push_back (a / pk); k->bottom.push_back (z / pk);
        }
        // the frequencies, a slice for every two columns
        constexpr int order = 11, N = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> win ((size_t) N), buf ((size_t) N * 2);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (6.2832f * (float) i / N);
        const int slices = columns / 2;
        std::vector<float> mag ((size_t) (slices * rows)), avg ((size_t) N / 2, 0.0f); int averaged = 0;
        float loud = 1.0e-6f;
        for (int x = 0; x < slices; ++x)
        {
            const int mid = (int) ((juce::int64) n * x / slices);
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i) { const int q = mid - N / 2 + i; if (q >= 0 && q < n) buf[(size_t) i] = 0.5f * (p.l[(size_t) q] + p.r[(size_t) q]) * win[(size_t) i]; }
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            if ((double) mid / rate < w.first) { ++averaged; for (int i = 0; i < N / 2; ++i) avg[(size_t) i] += buf[(size_t) i]; }
            for (int y = 0; y < rows; ++y)
            {
                const double f0 = 20.0 * std::pow (1000.0, (double) y / rows), f1 = 20.0 * std::pow (1000.0, (double) (y + 1) / rows);
                const int i0 = juce::jmax (1, (int) (f0 / rate * N)), i1 = juce::jmax (i0 + 1, (int) (f1 / rate * N) + 1);
                float m = 0; for (int i = i0; i < i1 && i < N / 2; ++i) m = juce::jmax (m, buf[(size_t) i]);
                // highs are naturally quieter: lift them so they show
                m *= (float) std::pow (f0 / 200.0, 0.35);
                mag[(size_t) (x * rows + y)] = m; loud = juce::jmax (loud, m);
            }
        }
        k->heat = juce::Image (juce::Image::ARGB, slices, rows, true);
        {
            juce::Image::BitmapData d (k->heat, juce::Image::BitmapData::writeOnly);
            for (int x = 0; x < slices; ++x) for (int y = 0; y < rows; ++y)
            {
                const float db = 20.0f * std::log10 (mag[(size_t) (x * rows + y)] / loud + 1.0e-7f), v = juce::jlimit (0.0f, 1.0f, (db + 62.0f) / 62.0f);
                d.setPixelColour (x, rows - 1 - y, c.brighter (v > 0.8f ? (v - 0.8f) * 3.0f : 0.0f).withAlpha (std::pow (v, 1.5f)));
            }
        }
        float most = 1.0e-6f;
        for (int b = 0; b < 74; ++b)
        {
            const double f0 = 20.0 * std::pow (1000.0, b / 74.0), f1 = 20.0 * std::pow (1000.0, (b + 1) / 74.0);
            const int i0 = juce::jmax (1, (int) (f0 / rate * N)), i1 = juce::jmax (i0 + 1, (int) (f1 / rate * N) + 1);
            float m = 0; for (int i = i0; i < i1 && i < N / 2; ++i) m = juce::jmax (m, avg[(size_t) i]);
            m *= (float) std::pow (f0 / 200.0, 0.3); k->spectrum.push_back (m); most = juce::jmax (most, m);
        }
        for (auto& v : k->spectrum) v = juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (v / most + 1.0e-6f) + 60.0f) / 60.0f);
        juce::MessageManager::callAsync ([this, k, mine, flag] { if (flag->load() == mine) { look = k; onChange(); } });
    });
}

//==============================================================================
void drawEnvelope (juce::Graphics& g, juce::Rectangle<float> r, const library::Envelope& e, bool filter, juce::Colour c)
{
    // not to scale: long and short ones must both be readable, so time is squeezed
    auto t = [] (float ms) { return std::pow (juce::jmax (0.1f, ms) / 1000.0f, 0.42f); };
    const float a = t (e.a), d = e.s < 99 ? t (e.d) * 1.1f : 0.15f, h = 0.55f, rel = t (e.r), all = juce::jmax (2.6f, a + d + h + rel);
    const float s = e.s * 0.01f;
    auto level = [&] (float x) -> float
    {
        x *= all;
        if (x < a) { const float q = x / a; return e.curve >= 0 ? q + e.curve * 0.01f * (q * q * q - q) : q - e.curve * 0.01f * (q * (2 - q) - q); }
        x -= a; if (x < d) return s + (1 - s) * std::exp (-4.2f * x / d);
        x -= d; if (x < h) return s; x -= h;
        return s * std::exp (-4.6f * x / rel);
    };
    juce::Path line, fill;
    const int n = juce::jmax (40, (int) r.getWidth());
    const bool down = filter && e.amount < 0;
    const float depth = filter ? juce::jlimit (0.06f, 1.0f, std::abs (e.amount) * 0.01f) : 1.0f;
    for (int i = 0; i <= n; ++i)
    {
        const float x = (float) i / (float) n;
        float v = level (x) * depth;
        const float y = down ? r.getY() + 2 + v * (r.getHeight() - 4) : r.getBottom() - 1 - v * (r.getHeight() - 3);
        const float px = r.getX() + x * r.getWidth();
        if (i == 0) line.startNewSubPath (px, y); else line.lineTo (px, y);
    }
    fill = line; fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath();
    g.setColour (c.withAlpha (0.18f)); g.fillPath (fill);
    g.setColour (c); g.strokePath (line, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
}

void drawMovement (juce::Graphics& g, juce::Rectangle<float> r, const rig::Modulator& m, juce::Colour c, float th)
{
    juce::Path p;
    const int n = juce::jmax (30, (int) r.getWidth() / 2);
    const float mid = r.getCentreY(), h = r.getHeight() * 0.46f;
    using K = rig::ModKind;
    juce::Random q (m.getKind() == K::Chaos ? 9 : 4);
    float w1 = 0, v1 = 0;
    for (int i = 0; i <= n; ++i)
    {
        const float x = (float) i / (float) n; float y = 0;
        if (auto* pa = dynamic_cast<const rig::PathMod*> (&m)) y = pa->at (x);
        else if (auto* l = dynamic_cast<const rig::LfoMod*> (&m)) y = l->lfoShape (x * 3.0);
        else if (auto* s = dynamic_cast<const rig::SeqMod*> (&m)) { const int k = juce::jmin (s->numSteps() - 1, (int) (x * (float) s->numSteps())); y = s->getBase (rig::SeqMod::pStep1 + k) * 2 - 1; }
        else if (m.getKind() == K::Env) { const float a = 0.05f + 0.25f * m.getSpecs()[1].toProportion (m.getBase (1)), s1 = m.getBase (3) * 0.01f; y = (x < a ? x / a : x < 0.7f ? s1 + (1 - s1) * std::exp (-(x - a) * 9) : s1 * std::exp (-(x - 0.7f) * 9)) * 2 - 1; }
        else if (m.getKind() == K::Chaos) { v1 = v1 * 0.86f + (q.nextFloat() - 0.5f) * 0.2f - w1 * 0.03f; w1 = juce::jlimit (-1.0f, 1.0f, w1 + v1); y = w1; }
        else y = m.value() * (m.isBipolar() ? 1.0f : 2.0f) - (m.isBipolar() ? 0.0f : 1.0f);
        const float px = r.getX() + x * r.getWidth(), py = mid - juce::jlimit (-1.0f, 1.0f, y) * h;
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.setColour (c); g.strokePath (p, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::String pretty (const juce::String& n) { return n.replace (" Table", ""); }
juce::String layerName (const rig::LayerBlock& b) { return b.isModel() ? library::objectName (b) : pretty (b.waveName()); }
juce::String nameOf (const rig::Modulator& m)
{
    switch (m.getKind()) { case rig::ModKind::Env: return "Envelope " + juce::String (m.getNumber()); case rig::ModKind::Seq: return "Steps"; default: return m.getName(); }
}
juce::String aboutOf (const rig::Modulator& m)
{
    switch (m.getKind()) { case rig::ModKind::Env: return "Rises and falls with every note"; case rig::ModKind::Lfo: return "A steady wobble, free or in time"; case rig::ModKind::Seq: return "Up to sixteen steps, in time"; default: return m.describe(); }
}

std::pair<juce::String, juce::Colour> placeName (rig::Engine& e, const juce::String& target)
{
    if (target == "play") return { "Blend and macros", col::bright };
    if (auto* m = e.mods.sourceFromTarget (target)) return { nameOf (*m), m->getColour() };
    const auto v = layers::read (e);
    for (int i = 0; i < (int) v.layers.size(); ++i)
    {
        const juce::String n ("Layer " + juce::String (i + 1) + ", ");
        if (v.layers[(size_t) i].source->id == target) return { n + layerName (*v.layers[(size_t) i].source), of (v.layers[(size_t) i].source) };
        for (auto* f : v.layers[(size_t) i].fx) if (f->id == target) return { n + f->getName(), soft };
    }
    if (v.section != nullptr && v.section->id == target) return { "Master", col::bright };
    for (auto* f : v.master) if (f->id == target) return { "Master, " + f->getName(), soft };
    return { "(gone)", col::dim };
}

//==============================================================================
void drawObject (juce::Graphics& g, juce::Rectangle<float> r, const rig::ModelVoice::Settings& s, juce::Colour c, double time, float ringing, bool small)
{
    using M = rig::ModelVoice;
    const float th = small ? 1.1f : 1.6f, amp = (0.18f + 0.82f * juce::jmin (1.0f, ringing)) * r.getHeight() * (small ? 0.05f : 0.055f);
    const float wob = (float) std::sin (time * 9.0);
    auto line = [&] (const juce::Path& p, float a, float w) { g.setColour (c.withAlpha (a)); g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); };
    const float m = s.morph, big = 0.62f + 0.38f * s.size;
    const auto o = r.withSizeKeepingCentre (r.getWidth() * (0.7f + 0.3f * s.size), r.getHeight());
    const int ghosts = small ? 2 : 5;
    if (s.kind == M::Bar)
    {
        // an I-beam that flattens into a sheet
        auto pt = [&] (float t, float off, float ph) { const float sc = 1.12f - 0.35f * t; return juce::Point<float> (o.getX() + o.getWidth() * t, o.getCentreY() + o.getHeight() * (0.10f - 0.20f * t) + off * sc * o.getHeight() + ph * amp * std::sin (juce::MathConstants<float>::pi * (2.5f + 2.0f * s.stiff) * t)); };
        auto run = [&] (juce::Path& p, float off, float ph, bool back, bool start) { for (int i = 0; i <= 40; ++i) { const auto q = pt ((float) (back ? 40 - i : i) / 40.0f, off, ph); if (start && i == 0) p.startNewSubPath (q); else p.lineTo (q); } };
        const float half = juce::jmap (m, 0.17f, 0.30f) * big, lip = juce::jmap (m, 0.05f, 0.004f);
        for (int k = -ghosts; k <= ghosts; ++k) { juce::Path p; run (p, -half, (float) k / (float) ghosts * 1.5f, false, true); run (p, half, (float) k / (float) ghosts * 1.5f, false, true); line (p, 0.22f, 0.9f); }
        juce::Path body; run (body, -half, wob, false, true); run (body, half, wob, true, false); body.closeSubPath();
        g.setColour (c.withAlpha (0.13f)); g.fillPath (body); line (body, 0.9f, th);
        for (float side : { -1.0f, 1.0f }) { juce::Path p; run (p, side * half, wob, false, true); run (p, side * (half - lip * 2), wob, true, false); p.closeSubPath(); g.setColour (c.withAlpha (0.32f)); g.fillPath (p); line (p, 0.9f, th * 0.8f); }
        return;
    }
    if (s.kind == M::Bell)
    {
        // a bell from the side opening out into a gong face-on
        const float R = juce::jmin (o.getWidth() * 0.30f, o.getHeight() * 0.46f) * big, cx = o.getCentreX(), cy = o.getCentreY();
        const int rings = small ? 5 : 9; const float shake = amp * (small ? 0.12f : 0.45f);
        for (int k = 0; k < rings; ++k)
        {
            const float f = (float) (k + 1) / (float) rings;
            juce::Path p;
            for (int i = 0; i <= 72; ++i)
            {
                const float a = juce::MathConstants<float>::twoPi * (float) i / 72.0f;
                const float gx = std::cos (a) * R * f, gy = std::sin (a) * R * f;
                // the bell: rings stacked up its height, wider towards the lip
                const float w = R * (0.34f + 0.62f * std::pow (f, 2.6f)), yy = -R * 0.95f + 1.8f * R * f;
                const float bx = std::cos (a) * w, by = yy + std::sin (a) * w * 0.22f;
                const float q = shake * std::sin (a * 4.0f) * f * wob * (k % 2 ? 1.0f : -1.0f);
                const juce::Point<float> v (cx + bx + (gx - bx) * m, cy + by + (gy - by) * m + q);
                if (i == 0) p.startNewSubPath (v); else p.lineTo (v);
            }
            p.closeSubPath();
            if (k == rings - 1) { g.setColour (c.withAlpha (0.10f)); g.fillPath (p); }
            line (p, k == rings - 1 ? 0.95f : 0.18f + 0.4f * f, k == rings - 1 ? th * 1.2f : th * 0.7f);
        }
        // the bell's two sides, crown to lip, gone by the time it is a gong
        if (m < 0.7f)
            for (float side : { -1.0f, 1.0f })
            {
                juce::Path p;
                for (int i = 0; i <= 30; ++i) { const float f = (float) i / 30.0f, w = R * (0.34f + 0.62f * std::pow (f, 2.6f)); const juce::Point<float> v (cx + side * (w + (R * f - w) * m), cy + (-R * 0.95f + 1.8f * R * f) * (1.0f - m)); if (i == 0) p.startNewSubPath (v); else p.lineTo (v); }
                line (p, 0.95f * (0.7f - m) / 0.7f, th * 1.2f);
            }
        return;
    }
    if (s.kind == M::Wire)
    {
        const int strands = 1 + (int) (m * 6.0f);
        const float sag = o.getHeight() * 0.16f * m;
        for (int k = 0; k < strands; ++k)
            for (int gh = small ? 0 : -2; gh <= (small ? 0 : 2); ++gh)
            {
                juce::Path p; const float off = ((float) k - (float) (strands - 1) * 0.5f) * (small ? 3.0f : 6.0f);
                for (int i = 0; i <= 60; ++i)
                {
                    const float t = (float) i / 60.0f, e = std::sin (juce::MathConstants<float>::pi * t);
                    const float y = o.getCentreY() + off * (0.4f + 0.6f * std::sin (t * 9.0f + (float) k)) + sag * (e - 0.5f) + amp * 1.8f * e * std::sin (t * juce::MathConstants<float>::pi * 3.0f + (float) k * 0.5f) * (gh == 0 ? wob : (float) gh * 0.6f);
                    if (i == 0) p.startNewSubPath (o.getX(), y); else p.lineTo (o.getX() + o.getWidth() * t, y);
                }
                line (p, gh == 0 ? 0.95f : 0.2f, gh == 0 ? th * (1.0f + s.size) : 0.9f);
            }
        for (float x : { o.getX(), o.getRight() }) { g.setColour (c.withAlpha (0.5f)); g.fillRoundedRectangle (x - 2.5f, o.getCentreY() - o.getHeight() * 0.22f, 5.0f, o.getHeight() * 0.44f, 2.5f); }
        return;
    }
    if (s.kind == M::Skin)
    {
        const float rx = o.getWidth() * 0.42f * big, ry = o.getHeight() * juce::jmap (m, 0.20f, 0.26f) * big, cx = o.getCentreX(), cy = o.getCentreY() - (1 - m) * o.getHeight() * 0.13f;
        const int rings = small ? 5 : 11;
        for (int k = rings; k >= 1; --k)
        {
            const float f = (float) k / (float) rings; juce::Path p;
            for (int i = 0; i <= 64; ++i) { const float a = juce::MathConstants<float>::twoPi * (float) i / 64.0f; const float h = amp * 2.4f * std::cos (f * 5.0f) * (1 - f) * wob; const juce::Point<float> v (cx + std::cos (a) * rx * f, cy + std::sin (a) * ry * f - h); if (i == 0) p.startNewSubPath (v); else p.lineTo (v); }
            p.closeSubPath();
            if (k == rings) { g.setColour (c.withAlpha (0.12f)); g.fillPath (p); }
            line (p, k == rings ? 0.95f : 0.35f, k == rings ? th * 1.3f : 0.9f);
        }
        if (m < 0.75f)
        {
            // the shell under it
            const float d = o.getHeight() * 0.38f * (0.75f - m) / 0.75f; juce::Path p;
            p.startNewSubPath (cx - rx, cy); p.lineTo (cx - rx * 0.97f, cy + d); p.addCentredArc (cx, cy + d, rx * 0.97f, ry, 0, juce::MathConstants<float>::pi * 1.5f, juce::MathConstants<float>::halfPi, false); p.lineTo (cx + rx, cy);
            line (p, 0.6f, th);
        }
        return;
    }
    if (s.kind == M::Pipe)
    {
        // a bore, and the air standing in it; towards a throat the walls soften
        auto wall = [&] (float t, float side) { const float soften = m * (0.30f * std::sin (t * 7.0f + 0.6f) + 0.16f * std::sin (t * 15.0f)); return o.getCentreY() + side * o.getHeight() * (0.13f + 0.12f * big) * (1.0f + soften + 0.5f * t * t * (0.3f + m)); };
        juce::Path top, bot, in;
        for (int i = 0; i <= 60; ++i) { const float t = (float) i / 60.0f, x = o.getX() + o.getWidth() * t; if (i == 0) { top.startNewSubPath (x, wall (t, -1)); bot.startNewSubPath (x, wall (t, 1)); } else { top.lineTo (x, wall (t, -1)); bot.lineTo (x, wall (t, 1)); } }
        in = top; for (int i = 60; i >= 0; --i) { const float t = (float) i / 60.0f; in.lineTo (o.getX() + o.getWidth() * t, wall (t, 1)); } in.closeSubPath();
        g.setColour (c.withAlpha (0.12f)); g.fillPath (in); line (top, 0.95f, th * 1.2f); line (bot, 0.95f, th * 1.2f);
        for (int k = 0; k < (small ? 3 : 7); ++k)
        {
            juce::Path p; const float ph = (float) k * 0.42f + (float) time * 1.4f;
            for (int i = 0; i <= 60; ++i) { const float t = (float) i / 60.0f, y = o.getCentreY() + (wall (t, 1) - o.getCentreY()) * 0.8f * std::sin (t * juce::MathConstants<float>::pi * 2.5f) * std::sin (ph) * (0.35f + 0.65f * juce::jmin (1.0f, ringing + 0.3f)); const float x = o.getX() + o.getWidth() * t; if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
            line (p, 0.35f, 0.9f);
        }
        return;
    }
    // a spring, whose turns come apart into links
    const int turns = small ? 9 : 15;
    const float rr = o.getHeight() * 0.2f * big;
    if (m < 0.55f)
    {
        juce::Path p;
        for (int i = 0; i <= turns * 24; ++i)
        {
            const float t = (float) i / (float) (turns * 24), a = t * (float) turns * juce::MathConstants<float>::twoPi, sq = t + 0.018f * std::sin (t * 14.0f - (float) time * 5.0f) * (0.4f + ringing);
            const juce::Point<float> v (o.getX() + o.getWidth() * sq + std::cos (a) * rr * 0.32f, o.getCentreY() + std::sin (a) * rr * (1.0f + m * 0.5f * std::sin (t * 21.0f)));
            if (i == 0) p.startNewSubPath (v); else p.lineTo (v);
        }
        line (p, 0.9f, th * 1.3f);
        return;
    }
    const int links = small ? 6 : 9;
    for (int i = 0; i < links; ++i)
    {
        const float t = ((float) i + 0.5f) / (float) links, w = o.getWidth() / (float) links * 1.3f, h = rr * (i % 2 ? 0.42f : 1.05f);
        const float y = o.getCentreY() + o.getHeight() * 0.10f * std::sin (t * juce::MathConstants<float>::pi) + amp * 1.5f * std::sin (t * 11.0f + (float) time * 8.0f);
        juce::Path p; p.addRoundedRectangle (o.getX() + o.getWidth() * t - w * 0.5f, y - h * 0.5f, w, h, h * 0.5f);
        line (p, i % 2 ? 0.65f : 0.95f, th * (i % 2 ? 2.0f : 2.4f));
    }
}
} // namespace ts::ui
