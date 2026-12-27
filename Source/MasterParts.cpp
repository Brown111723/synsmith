#include "MasterParts.h"
#include "Engine/Dirt.h"
#include "Engine/Master.h"

namespace ts::ui
{
using R = rig::RhythmIds; using L = rig::LayerBlock; using M = rig::MasterBlock;

void Light::paint (juce::Graphics& g)
{
    const auto l = juce::Rectangle<float> (10, 10).withCentre (getLocalBounds().toFloat().getCentre());
    if (isMouseOver()) { g.setColour (colour.withAlpha (0.28f)); g.fillEllipse (l.expanded (5)); }
    g.setColour (on() ? colour : soft); if (on()) g.fillEllipse (l); else g.drawEllipse (l.reduced (0.75f), 1.5f);
}
void Light::mouseUp (const juce::MouseEvent& e) { if (! knob.ok() || ! getLocalBounds().contains (e.getPosition())) return; ed.engine().checkpoint(); knob.set (on() ? 0.0f : 1.0f); ed.changed(); if (onChange) onChange(); repaint(); }

std::function<void()> putBackAs (SynsmithEditor& ed, rig::Block& b)
{
    return [&ed, id = juce::String (b.id), was = b.toState()] { if (auto* q = dynamic_cast<rig::Block*> (ed.engine().findNode (id))) { auto s = was.createCopy(); q->fromState (s); q->touched(); } };
}
juce::Rectangle<int> shelfAt (int x, int w) { return { juce::jlimit (18, SynsmithEditor::W - w - 18, x), 181, w, 640 }; }

//==============================================================================
void drawDirt (juce::Graphics& g, juce::Rectangle<float> r, int type, float drive, juce::Colour c)
{
    rig::Dirt d; juce::Path p, clean; const int n = 240; const float sr = 48000.0f, hz = 400.0f;
    for (int i = -4800; i <= n; ++i)
    {
        const float x = 0.75f * std::sin (juce::MathConstants<float>::twoPi * hz * (float) i / sr), y = d.process (type, x, drive, sr);
        if (i < 0) continue;
        const juce::Point<float> a (r.getX() + r.getWidth() * (float) i / (float) n, r.getCentreY() - juce::jlimit (-1.15f, 1.15f, y) * r.getHeight() * 0.42f), b (a.x, r.getCentreY() - x * r.getHeight() * 0.42f);
        if (i == 0) { p.startNewSubPath (a); clean.startNewSubPath (b); } else { p.lineTo (a); clean.lineTo (b); }
    }
    g.setColour (col::bright.withAlpha (0.13f)); g.strokePath (clean, juce::PathStrokeType (1.2f));
    g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
}

void DirtTile::paint (juce::Graphics& g)
{
    if (! type.ok()) return;
    auto r = getLocalBounds().toFloat();
    card (g, r, 6.0f, isMouseOver() ? col::raised : well);
    const int t = type.block->getChoice (type.param); const float d = drive.block->getBase (drive.param) * 0.01f;
    auto name = wide ? r.removeFromLeft (84).withTrimmedLeft (10) : r.removeFromBottom (21).withTrimmedLeft (8);
    label (g, rig::Dirt::names()[t], name, 12, true, col::text);
    { const auto m = juce::Point<float> (wide ? name.getRight() - 14 : name.getRight() - 12, name.getCentreY()); juce::Path p; p.startNewSubPath (m.x - 4, m.y - 2); p.lineTo (m.x, m.y + 2.5f); p.lineTo (m.x + 4, m.y - 2); g.setColour (col::text); g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
    drawDirt (g, r.reduced (7, wide ? 3.0f : 5.0f), t, d, d > 0.005f ? colour : soft.withAlpha (0.5f));
}
void DirtTile::mouseUp (const juce::MouseEvent& e)
{
    if (! type.ok() || ! getLocalBounds().contains (e.getPosition())) return;
    Shelf::Kind k; k.title = "Dirts"; k.colour = colour.getAlpha() < 255 ? wave : colour; k.columns = 2; k.tileH = 104; k.current = rig::Dirt::names()[type.block->getChoice (type.param)];
    k.hint = "Point at one to try it on the keys you're holding, click to keep it. If Drive is at nothing it comes up so you can hear.";
    for (int i = 0; i < rig::Dirt::numTypes; ++i) k.items.push_back ({ i < 3 ? "Round" : i < 6 ? "Broken" : "Wrong", rig::Dirt::names()[i] });
    k.putBack = putBackAs (ed, *type.block);
    auto put = [this, id = juce::String (type.block->id), tp = type.param, dp = drive.param] (int i) { if (auto* b = dynamic_cast<rig::Block*> (ed.engine().findNode (id))) { b->set (tp, (float) i); if (b->getBase (dp) < 3) b->set (dp, 35); if (auto* m = dynamic_cast<M*> (b)) m->set (M::pDirtOn, 1); b->touched(); } };
    k.tryOn = put; k.keep = [this, put] (int i) { put (i); if (onChange) onChange(); };
    k.diceKey = diceKey;
    k.draw = [] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour c) { drawDirt (g, r.withTrimmedBottom (15), i, 0.6f, c); label (g, rig::Dirt::about (i), r.removeFromBottom (14), 11, false, soft); };
    ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfAt (ed.getLocalPoint (this, juce::Point<int>()).x * SynsmithEditor::W / juce::jmax (1, ed.getWidth()) - 300, 640));
}

void drawFilter (juce::Graphics& g, juce::Rectangle<float> r, int type, float res, juce::Colour c)
{
    juce::Path p, f;
    for (int x = 0; x <= 100; ++x) { const float hz = 40 * std::pow (300.0f, (float) x / 100), db = 20 * std::log10 (juce::jmax (1.0e-3f, filterResponse (type, hz, 900, res))); const juce::Point<float> q (r.getX() + r.getWidth() * (float) x / 100, juce::jlimit (r.getY() + 1, r.getBottom(), r.getY() + r.getHeight() * 0.36f - db * r.getHeight() * 0.026f)); if (x == 0) p.startNewSubPath (q); else p.lineTo (q); }
    f = p; f.lineTo (r.getBottomRight()); f.lineTo (r.getBottomLeft()); f.closeSubPath(); g.setColour (c.withAlpha (0.18f)); g.fillPath (f); g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
}

void openFilterShelf (SynsmithEditor& ed, Knob type, juce::Colour c, int x, std::function<void()> done)
{
    if (! type.ok()) return;
    Shelf::Kind k; const auto names = rig::keys::filterTypes();
    static const std::pair<int, const char*> order[] { { 6, "Low pass" }, { 0, "Low pass" }, { 1, "Low pass" }, { 10, "Low pass" }, { 3, "High and band" }, { 7, "High and band" }, { 2, "High and band" }, { 8, "High and band" }, { 4, "High and band" }, { 9, "High and band" },
                                                       { 11, "Strange" }, { 12, "Strange" }, { 13, "Strange" }, { 14, "Strange" }, { 15, "Strange" }, { 16, "Strange" }, { 17, "Strange" }, { 18, "Strange" }, { 5, "None" } };
    k.title = "Filters"; k.hint = "Point at one to try it on the keys you're holding, click to keep it.";
    for (auto& [i, cat] : order) k.items.push_back ({ cat, names[i] });
    k.current = type.text(); k.colour = c.getAlpha() < 255 ? wave : c; k.columns = 4; k.tileH = 88; k.putBack = putBackAs (ed, *type.block);
    auto put = [&ed, id = juce::String (type.block->id), p = type.param] (int i) { if (auto* b = dynamic_cast<rig::Block*> (ed.engine().findNode (id))) { b->set (p, (float) order[i].first); if (auto* m = dynamic_cast<M*> (b)) m->set (M::pFilterOn, 1); b->touched(); } };
    k.tryOn = put; k.keep = [put, done] (int i) { put (i); if (done) done(); };
    k.draw = [] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour cc) { drawFilter (g, r, order[i].first, 0.55f, cc); };
    ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfAt (x, 780));
}

//==============================================================================
std::pair<rig::Block*, int> RhythmPanel::mine (SynsmithEditor& ed, bool master)
{
    if (master) return { layers::read (ed.engine()).section, M::pRhythm };
    return { ed.layer(), L::pRhythm };
}
std::pair<rig::Block*, int> RhythmPanel::played (SynsmithEditor& ed, bool master)
{
    const auto m = mine (ed, master);
    if (m.first == nullptr || master) return m;
    const int f = juce::roundToInt (m.first->getBase (m.second + R::From)); const auto v = layers::read (ed.engine());
    if (f == 5 && v.section != nullptr) return { v.section, M::pRhythm };
    if (f > 0 && f <= (int) v.layers.size() && v.layers[(size_t) f - 1].source != m.first) return { v.layers[(size_t) f - 1].source, L::pRhythm };
    return m;
}

void StepGrid::paint (juce::Graphics& g)
{
    const auto own = RhythmPanel::mine (ed, master), p = RhythmPanel::played (ed, master);
    if (p.first == nullptr) return;
    const bool follows = p.first != own.first, lit = own.first->getBase (own.second + R::On) > 0.5f || (master && [this] { for (int i = 0; i < ed.layerCount(); ++i) if (auto* b = ed.layer (i); b->getBase (L::pRhythm + R::On) > 0.5f && juce::roundToInt (b->getBase (L::pRhythm + R::From)) == 5) return true; return false; }());
    const auto c = follows ? (p.second == M::pRhythm && dynamic_cast<M*> (p.first) != nullptr ? plain : of (dynamic_cast<L*> (p.first))) : master ? wave : of (ed.layer());
    card (g, getLocalBounds().toFloat(), 6.0f, well);
    const int steps = juce::roundToInt (p.first->getBase (p.second + R::Steps));
    int now = -1; if (auto* l = dynamic_cast<L*> (own.first)) now = l->liveStep.load(); else if (auto* m = dynamic_cast<M*> (own.first)) now = m->liveStep.load();
    const float w = (float) getWidth() / 16.0f, h = barsH();
    for (int i = 0; i < 16; ++i)
    {
        const float x = w * (float) i; const bool in = i < steps; const float v = p.first->getBase (p.second + R::L1 + i); const int st = juce::roundToInt (p.first->getBase (p.second + R::P1 + i));
        if ((i / 4) % 2 == 0) { g.setColour (col::bright.withAlpha (0.025f)); g.fillRect (x, 0.0f, w, (float) getHeight()); }
        const juce::Rectangle<float> slot (x + 2, 4, w - 4, h - 6);
        if (in && i == now) { g.setColour (col::bright.withAlpha (0.12f)); g.fillRoundedRectangle (slot, 3); }
        if (in) { g.setColour (track.withAlpha (0.7f)); g.fillRoundedRectangle (slot.withTop (slot.getBottom() - 2), 1); }
        if (v > 0.01f) { g.setColour (in ? c.withAlpha (! lit ? 0.3f : i == now ? 1.0f : 0.45f + 0.4f * v) : track.withAlpha (0.45f)); g.fillRoundedRectangle (slot.withTop (slot.getBottom() - juce::jmax (3.0f, slot.getHeight() * v)), 3); }
        if (st != 0 || i == held) { g.setColour (in ? (lit ? col::text : soft) : track); g.setFont (Fonts::mono (w > 30 ? 11.0f : 10.0f)); g.drawText ((st > 0 ? "+" : "") + juce::String (st), juce::Rectangle<float> (x, h, w, 20), juce::Justification::centred, false); }
        else { g.setColour (in ? track : track.withAlpha (0.4f)); g.fillRoundedRectangle (x + w * 0.5f - 3, h + 9, 6, 2, 1); }
    }
    if (follows) { const auto t = "Playing " + juce::String (dynamic_cast<M*> (p.first) != nullptr ? "the master's pattern" : "layer " + juce::String (juce::roundToInt (own.first->getBase (own.second + R::From))) + "'s pattern"); const float tw = widthOf (t, 11, true) + 16; const auto b = juce::Rectangle<float> (tw, 20).withCentre ({ (float) getWidth() * 0.5f, 15 }); card (g, b, 5, chip.withAlpha (0.94f)); label (g, t, b, 11, true, col::text, juce::Justification::centred); }
}
void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    const auto p = RhythmPanel::mine (ed, master); if (p.first == nullptr || RhythmPanel::played (ed, master).first != p.first) return;
    ed.engine().checkpoint(); held = lastCol = column (e.position.x); pitch = e.position.y > barsH() - 2; from = p.first->getBase (p.second + R::P1 + held);
    if (e.mods.isPopupMenu()) { p.first->set (p.second + (pitch ? R::P1 : R::L1) + held, 0); p.first->touched(); ed.changed(); held = -1; repaint(); return; }
    lastV = -1; if (! pitch) mouseDrag (e);
}
void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    const auto p = RhythmPanel::mine (ed, master); if (p.first == nullptr || held < 0) return;
    if (pitch) { p.first->set (p.second + R::P1 + held, juce::jlimit (-24.0f, 24.0f, std::round (from - (float) e.getDistanceFromDragStartY() / 5.0f))); }
    else
    {
        float v = juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - 4) / (barsH() - 6)); if (v < 0.06f) v = 0; if (v > 0.96f) v = 1;
        const int c = column (e.position.x), a = juce::jmin (c, lastCol), b = juce::jmax (c, lastCol); if (lastV < 0) lastV = v;
        for (int i = a; i <= b; ++i) p.first->set (p.second + R::L1 + i, a == b ? v : c > lastCol ? lastV + (v - lastV) * (float) (i - a) / (float) (b - a) : v + (lastV - v) * (float) (i - a) / (float) (b - a));
        lastCol = c; lastV = v; held = c;
    }
    p.first->touched(); ed.changed(); if (onEdit) onEdit(); repaint();
}
void StepGrid::mouseDoubleClick (const juce::MouseEvent& e) { const auto p = RhythmPanel::mine (ed, master); if (p.first != nullptr && e.position.y > barsH() - 2) { p.first->set (p.second + R::P1 + column (e.position.x), 0); p.first->touched(); ed.changed(); repaint(); } }
juce::String StepGrid::getTooltip()
{
    if (RhythmPanel::played (ed, master).first != RhythmPanel::mine (ed, master).first) return "This layer is following another pattern. Choose \"Own pattern\" above to give it its own.";
    return getMouseXYRelative().y > (int) barsH() - 2 ? "This step's pitch, in semitones: drag up or down, double-click for none" : "Draw how hard each step is. Right-click a step to empty it.";
}

RhythmPanel::RhythmPanel (SynsmithEditor& e, bool m) : ed (e), master (m), light (e, m ? "On: the master chops the whole sound. Off: the pattern is still there for layers to follow" : "This layer's rhythm, on or off"), grid (e, m)
{
    light.onChange = [this] { words(); };
    grid.onEdit = [this] { if (! master && light.knob.ok() && ! light.on()) { light.knob.set (1); light.repaint(); } };
    mode.get = [this] { const auto p = mine (ed, master); return p.first == nullptr ? 0 : juce::roundToInt (p.first->getBase (p.second + R::Mode)); };
    mode.set = [this] (int i) { const auto p = mine (ed, master); if (p.first == nullptr) return; ed.engine().checkpoint(); p.first->set (p.second + R::Mode, (float) i); p.first->set (p.second + R::On, 1); p.first->touched(); ed.changed(); light.repaint(); };
    mode.setTooltip ("Gate chops the sound. Strike plays the keys you hold again on every step: one key is a beat");
    from.onClick = [this] { followMenu(); }; from.setTooltip ("Its own pattern, or in step with another layer or the master");
    rate.onClick = [this] { rateMenu(); }; rate.setTooltip ("How long a step is");
    patterns.onClick = [this] { shelf(); }; patterns.setTooltip ("Rhythms, with pictures");
    more.onClick = [this] { menu(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &light, &grid, &rate, &patterns, &more }) addAndMakeVisible (c);
    if (! master) { addAndMakeVisible (mode); addAndMakeVisible (from); }
    else for (int i = 0; i < 4; ++i)
    {
        auto* p = followers.add (new Press (juce::String (i + 1))); p->setTooltip ("Layer " + juce::String (i + 1) + " plays this pattern");
        p->onClick = [this, i] { if (i >= ed.layerCount()) return; auto* b = ed.layer (i); ed.engine().checkpoint(); const bool was = b->getBase (L::pRhythm + R::On) > 0.5f && juce::roundToInt (b->getBase (L::pRhythm + R::From)) == 5; b->set (L::pRhythm + R::On, was ? 0.0f : 1.0f); b->set (L::pRhythm + R::From, was ? 0.0f : 5.0f); b->touched(); ed.changed(); words(); };
        addAndMakeVisible (p);
    }
}
void RhythmPanel::build()
{
    dials.clear(); const auto p = mine (ed, master); if (p.first == nullptr) { light.knob = {}; return; }
    const auto c = master ? wave : of (ed.layer()); light.knob = { p.first, p.second + R::On }; light.colour = mode.colour = c;
    auto dial = [&] (int i, const char* n, const char* tip) { auto* d = dials.add (new Dial (ed, { p.first, p.second + i }, n, c, master ? 52.0f : 36.0f, master)); d->tip = tip; addAndMakeVisible (d); };
    dial (R::Steps, "Steps", "How many before it comes round. Layers with different numbers drift apart and meet again"); dial (R::Swing, "Swing", "The second of each pair comes late"); dial (R::Depth, "Depth", "How far down a gate goes between steps");
    dial (R::Length, "Length", "How much of each step sounds"); dial (R::Shape, "Shape", "From a square chop to a falling one"); dial (R::Chance, "Chance", "The quieter a step, the sooner it is left out");
    tools = std::make_unique<Tools> (ed, master ? juce::String ("mrhythm") : "rhythm:" + juce::String (ed.proc.selectedLayer)); addAndMakeVisible (*tools);
    words(); resized(); repaint();
}
void RhythmPanel::words()
{
    const auto p = mine (ed, master); if (p.first == nullptr) return;
    const int f = juce::roundToInt (p.first->getBase (p.second + R::From));
    from.setText (f == 0 ? "Own pattern" : f == 5 ? "Master's" : "Layer " + juce::String (f) + "'s");
    rate.setText (rig::rhythmRates()[juce::roundToInt (played (ed, master).first->getBase (played (ed, master).second + R::Rate))]);
    for (int i = 0; i < followers.size(); ++i) { auto* b = i < ed.layerCount() ? ed.layer (i) : nullptr; followers[i]->setVisible (b != nullptr); if (b == nullptr) continue; followers[i]->on = b->getBase (L::pRhythm + R::On) > 0.5f && juce::roundToInt (b->getBase (L::pRhythm + R::From)) == 5; followers[i]->lit = of (b); followers[i]->repaint(); }
}
void RhythmPanel::tick() { grid.repaint(); light.repaint(); mode.repaint(); words();
    // (the pattern's own numbers belong to whoever it is following)
    const bool follows = played (ed, master).first != mine (ed, master).first;
    for (int i = 0; i < dials.size(); ++i) { dials[i]->colour = follows && (i == 0 || i == 1 || i == 5) ? track.brighter (0.1f) : light.colour; dials[i]->repaint(); }
    if (tools != nullptr) tools->repaint(); }
void RhythmPanel::paint (juce::Graphics& g)
{
    label (g, master ? "Master rhythm" : "Rhythm", { 36, 11, 110, 28 }, 14, true, col::bright);
    if (master) label (g, "Layers in step", { 160, 11, 90, 28 }, 12, false, soft);
}
void RhythmPanel::resized()
{
    int r = getWidth() - 12; auto put = [&r] (juce::Component& c, int w) { c.setBounds (r - w, 11, w, 28); r -= w + 6; };
    light.setBounds (10, 12, 26, 26);
    if (tools != nullptr) put (*tools, 56);
    put (more, more.wants()); put (patterns, patterns.wants()); put (rate, rate.wants());
    if (! master) { put (from, from.wants()); mode.setBounds (98, 11, mode.wants (18), 28); }
    for (int i = 0; i < followers.size(); ++i) followers[i]->setBounds (248 + i * 34, 11, 30, 28);
    if (master)
    {
        grid.setBounds (14, 50, getWidth() - 28, getHeight() - 50 - 104); const int w = (getWidth() - 28) / 6;
        for (int i = 0; i < dials.size(); ++i) dials[i]->setBounds (14 + i * w, getHeight() - 92, w, 86);
    }
    else
    {
        const int w = 46, dw = w * dials.size(); grid.setBounds (14, 47, getWidth() - 28 - dw - 6, getHeight() - 58);
        for (int i = 0; i < dials.size(); ++i) dials[i]->setBounds (getWidth() - 10 - dw + i * w, 62, w, 58);
    }
}
void RhythmPanel::followMenu()
{
    juce::PopupMenu m; auto* b = ed.layer(); if (b == nullptr) return; const int now = juce::roundToInt (b->getBase (L::pRhythm + R::From));
    auto pick = [this] (int i) { return [this, i] { if (auto* q = ed.layer()) { ed.engine().checkpoint(); q->set (L::pRhythm + R::From, (float) i); q->set (L::pRhythm + R::On, 1); q->touched(); ed.changed(); tick(); } }; };
    m.addItem ("Its own pattern", true, now == 0, pick (0)); m.addItem ("In step with the master", true, now == 5, pick (5));
    for (int i = 0; i < ed.layerCount(); ++i) if (i != ed.proc.selectedLayer) m.addItem ("In step with layer " + juce::String (i + 1) + ", " + layerName (*ed.layer (i)), true, now == i + 1, pick (i + 1));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&from));
}
void RhythmPanel::rateMenu()
{
    juce::PopupMenu m; const auto p = mine (ed, master); if (p.first == nullptr) return; if (played (ed, master).first != p.first) { followMenu(); return; }
    for (int i = 0; i < rig::rhythmRates().size(); ++i) m.addItem (rig::rhythmRates()[i], true, juce::roundToInt (p.first->getBase (p.second + R::Rate)) == i, [this, i] { const auto q = mine (ed, master); if (q.first == nullptr) return; ed.engine().checkpoint(); q.first->set (q.second + R::Rate, (float) i); q.first->touched(); ed.changed(); words(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rate));
}
void RhythmPanel::menu()
{
    juce::PopupMenu m; const auto p = mine (ed, master); if (p.first == nullptr) return;
    auto each = [this] (std::function<void (L&, int)> f) { return [this, f] { ed.engine().checkpoint(); for (int i = 0; i < ed.layerCount(); ++i) { auto* b = ed.layer (i); f (*b, i); b->touched(); } ed.changed(); tick(); }; };
    if (master)
    {
        m.addItem ("Every layer in step with this", each ([] (L& b, int) { b.set (L::pRhythm + R::On, 1); b.set (L::pRhythm + R::From, 5); }));
        m.addItem ("Every layer back to its own", each ([] (L& b, int) { b.set (L::pRhythm + R::From, 0); }));
    }
    else
    {
        const int me = ed.proc.selectedLayer;
        m.addItem ("Every layer in step with this one", each ([me] (L& b, int i) { b.set (L::pRhythm + R::On, 1); b.set (L::pRhythm + R::From, i == me ? 0.0f : (float) (me + 1)); }));
        m.addItem ("Copy this rhythm to every layer", [this, me] { auto* a = ed.layer (me); ed.engine().checkpoint(); for (int i = 0; i < ed.layerCount(); ++i) if (i != me) { auto* b = ed.layer (i); for (int k = 0; k < R::count; ++k) b->set (L::pRhythm + k, a->getBase (L::pRhythm + k)); if (juce::roundToInt (b->getBase (L::pRhythm + R::From)) == i + 1) b->set (L::pRhythm + R::From, 0); b->touched(); } ed.changed(); });
    }
    m.addItem ("Every layer's rhythm on", each ([] (L& b, int) { b.set (L::pRhythm + R::On, 1); })); m.addItem ("Every layer's rhythm off", each ([] (L& b, int) { b.set (L::pRhythm + R::On, 0); }));
    m.addSeparator();
    auto set = [this] (std::function<void (rig::Block&, int)> f) { return [this, f] { const auto q = mine (ed, master); if (q.first == nullptr) return; ed.engine().checkpoint(); f (*q.first, q.second); q.first->touched(); ed.changed(); tick(); }; };
    const bool key = p.first->getBase (p.second + R::Start) > 0.5f;
    m.addItem ("Starts with the song's beat", true, ! key, set ([] (rig::Block& b, int o) { b.set (o + R::Start, 0); })); m.addItem ("Starts with the first key", true, key, set ([] (rig::Block& b, int o) { b.set (o + R::Start, 1); }));
    m.addSeparator();
    m.addItem ("No pitches", set ([] (rig::Block& b, int o) { for (int i = 0; i < 16; ++i) b.set (o + R::P1 + i, 0); })); m.addItem ("Empty every step", set ([] (rig::Block& b, int o) { for (int i = 0; i < 16; ++i) b.set (o + R::L1 + i, 0); }));
    m.addItem ("Keep this rhythm on the shelf", [this] { keepMine(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&more));
}
void RhythmPanel::keepMine()
{
    ed.closeShelf();
    auto* w = new juce::AlertWindow ("Keep this rhythm", "It goes on the shelf under Mine, in every project.", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("n", "My rhythm"); w->addButton ("Keep", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<RhythmPanel> (this), w] (int r) { const auto n = w->getTextEditorContents ("n").trim(); if (r == 1 && safe != nullptr && n.isNotEmpty()) if (const auto p = played (safe->ed, safe->master); p.first != nullptr) { auto x = library::readRhythm (*p.first, p.second); x.name = n; library::keep (x); safe->shelf(); } }), true);
}
void RhythmPanel::shelf()
{
    const auto p = mine (ed, master); if (p.first == nullptr) return;
    Shelf::Kind k; auto all = std::make_shared<std::vector<library::Rhythm>> (library::rhythms());
    k.title = "Rhythms"; k.colour = master ? wave : of (ed.layer()); k.columns = 4; k.tileH = 88;
    k.hint = "Point at one to try it on the keys you're holding, click to keep it. Pulses, Machines and Broken chop the sound; the rest strike it. Right-click one of yours to remove it.";
    for (auto& x : *all) k.items.push_back ({ x.category, x.name, x.mine });
    const auto now = library::readRhythm (*p.first, p.second);
    for (auto& x : *all) { L t; library::apply (t, L::pRhythm, x); const auto y = library::readRhythm (t, L::pRhythm); if (y.steps == now.steps && y.notes == now.notes && y.rate == now.rate && y.strike == now.strike) k.current = x.name; }
    k.putBack = putBackAs (ed, *p.first);
    auto put = [this, all] (int i) { if (const auto q = mine (ed, master); q.first != nullptr) { library::apply (*q.first, q.second, (*all)[(size_t) i]); q.first->touched(); } };
    k.tryOn = put; k.keep = put; k.diceKey = master ? juce::String ("mrhythm") : "rhythm:" + juce::String (ed.proc.selectedLayer);
    k.remove = [this, all] (int i) { library::forgetRhythm ((*all)[(size_t) i].name); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RhythmPanel> (this)] { if (safe != nullptr) { safe->ed.closeShelf(); safe->shelf(); } }); };
    k.draw = [all] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour c)
    {
        const auto& x = (*all)[(size_t) i]; const auto s = juce::StringArray::fromTokens (x.steps, " ", ""), n = juce::StringArray::fromTokens (x.notes, " ", "");
        const float w = r.getWidth() / 16.0f, len = juce::jlimit (0.25f, 0.9f, x.length * 0.01f);
        for (int q = 0; q < 16; ++q) { const float v = s[q % s.size()].getFloatValue(), lift = n.isEmpty() ? 0.0f : n[q % n.size()].getFloatValue() / 12.0f * r.getHeight() * 0.4f; g.setColour (c.withAlpha (q < s.size() ? 0.95f : 0.3f)); if (v < 0.02f) { g.setColour (track); g.fillRect (r.getX() + w * (float) q, r.getBottom() - 1.5f, w * 0.7f, 1.5f); continue; }
            if (n.isEmpty()) g.fillRoundedRectangle (r.getX() + w * (float) q, r.getBottom() - r.getHeight() * v, w * (x.strike ? 0.62f : 0.3f + 0.65f * len), r.getHeight() * v, 1.5f); else g.fillRoundedRectangle (r.getX() + w * (float) q, r.getBottom() - r.getHeight() * 0.36f - lift, w * 0.8f, 4 + 3 * v, 1.5f); }
    };
    k.actions = { { "Keep mine", [this] { keepMine(); } } };
    ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfAt (master ? 14 : 32, 820));
}
} // namespace ts::ui
