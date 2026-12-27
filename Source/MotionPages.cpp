#include "SynsmithEditor.h"

// The two pages about movement: Play (the pad, the macros) and Modulation (everything that moves by itself).
namespace ts::ui
{
namespace
{
using L = rig::LayerBlock; using P = rig::PlayBlock; using M = rig::ModMatrix;

//==============================================================================
class Pad : public juce::Component, public juce::TooltipClient
{
public:
    explicit Pad (SynsmithEditor& e) : ed (e) {}
    SynsmithEditor& ed;
    bool drawing = false;
    std::vector<juce::Point<float>> stroke;
    std::function<void()> onDrawn;
    P& play() { return ed.engine().mods.play; }
    juce::Point<float> to (juce::Point<float> u) const { return { u.x * (float) getWidth(), u.y * (float) getHeight() }; }
    juce::Point<float> from (juce::Point<float> p) const { return { juce::jlimit (0.0f, 1.0f, p.x / (float) getWidth()), juce::jlimit (0.0f, 1.0f, p.y / (float) getHeight()) }; }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat(); juce::Path clip; clip.addRoundedRectangle (r, 10); g.reduceClipRegion (clip);
        g.fillAll (well);
        const int n = ed.layerCount();
        const juce::Point<float> corner[] { r.getTopLeft(), r.getTopRight(), r.getBottomLeft(), r.getBottomRight() };
        const auto share = P::shares (play().liveX.load(), play().liveY.load(), n);
        for (int c = 0; c < 4 && n > 0; ++c)
        {
            auto* b = ed.layer (c % n); const float glow = 0.16f + 0.26f * share[(size_t) (c % n)] + juce::jmin (0.2f, b->liveOut.load() * 0.6f);
            g.setGradientFill (juce::ColourGradient (of (b).withAlpha (glow), corner[c], of (b).withAlpha (0.0f), corner[c] + (r.getCentre() - corner[c]) * 1.06f, true)); g.fillRect (r);
        }
        g.setColour (col::bright.withAlpha (0.06f)); for (int i = 1; i < 8; ++i) { g.drawVerticalLine (getWidth() * i / 8, 0, r.getBottom()); g.drawHorizontalLine (getHeight() * i / 8, 0, r.getRight()); }
        for (int c = 0; c < 4 && n > 0; ++c)
        {
            const bool right = c % 2 == 1, low = c >= 2; auto t = r.reduced (18, 14); t = low ? t.removeFromBottom (20) : t.removeFromTop (20);
            label (g, juce::String (c % n + 1) + " " + layerName (*ed.layer (c % n)), t, 14, true, col::bright, right ? juce::Justification::centredRight : juce::Justification::centredLeft);
        }
        const auto violet = ed.engine().mods.source (M::firstPath).getColour();
        const int count = juce::roundToInt (play().getBase (P::pCount)); const bool follows = play().getChoice (P::pFollow) == 1 && count > 1;
        if (drawing && ! stroke.empty()) { juce::Path p; for (size_t i = 0; i < stroke.size(); ++i) { if (i == 0) p.startNewSubPath (to (stroke[i])); else p.lineTo (to (stroke[i])); } g.setColour (violet); g.strokePath (p, juce::PathStrokeType (3, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
        else if (count > 1)
        {
            const float at = play().livePath.load(); juce::Path done, all;
            for (int i = 0; i <= 200; ++i) { const auto q = to (play().pathPoint (i / 200.0)); if (i == 0) { all.startNewSubPath (q); done.startNewSubPath (q); } else { all.lineTo (q); if (i / 200.0f <= at) done.lineTo (q); } }
            juce::Path d; const float dashes[] { 2.0f, 8.0f }; juce::PathStrokeType (3, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createDashedStroke (d, all, dashes, 2);
            g.setColour (violet.withAlpha (follows ? 0.85f : 0.3f)); g.fillPath (d); if (follows) g.strokePath (done, juce::PathStrokeType (3, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const auto k = to ({ play().liveX.load(), play().liveY.load() });
        g.setColour (col::bright.withAlpha (0.14f)); g.fillEllipse (juce::Rectangle<float> (52, 52).withCentre (k)); g.setColour (col::bright); g.fillEllipse (juce::Rectangle<float> (26, 26).withCentre (k));
        if (drawing && stroke.empty()) label (g, "Draw the path the puck should take, in one go", r.withSizeKeepingCentre (400, 30).translated (0, -60), 14, true, col::bright, juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent& e) override { ed.engine().checkpoint(); if (drawing) { stroke = { from (e.position) }; return; } if (play().getChoice (P::pFollow) == 1) play().set (P::pFollow, 0); mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto u = from (e.position);
        if (drawing) { if (stroke.empty() || stroke.back().getDistanceFrom (u) > 0.006f) stroke.push_back (u); repaint(); return; }
        play().set (P::pX, u.x); play().set (P::pY, u.y); ed.changed(); repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (! drawing) return;
        drawing = false;
        if (stroke.size() > 4)
        {
            // evenly spaced along what was drawn
            std::vector<float> len { 0 }; for (size_t i = 1; i < stroke.size(); ++i) len.push_back (len.back() + stroke[i].getDistanceFrom (stroke[i - 1]));
            const int n = juce::jlimit (5, P::maxPath, (int) (len.back() * 14)); const bool closed = stroke.front().getDistanceFrom (stroke.back()) < 0.12f; play().set (P::pMode, closed ? 0.0f : 1.0f);
            for (int i = 0; i < n; ++i)
            {
                const float w = len.back() * (float) i / (float) (closed ? n : n - 1); size_t k = 1; while (k + 1 < len.size() && len[k] < w) ++k;
                const float f = len[k] > len[k - 1] ? (w - len[k - 1]) / (len[k] - len[k - 1]) : 0; const auto q = stroke[k - 1] + (stroke[k] - stroke[k - 1]) * juce::jlimit (0.0f, 1.0f, f);
                play().set (P::pPathX1 + i, q.x); play().set (P::pPathY1 + i, q.y);
            }
            play().set (P::pCount, (float) n); play().set (P::pFollow, 1); ed.changed();
        }
        stroke.clear(); if (onDrawn) onDrawn(); repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { play().set (P::pX, 0.5f); play().set (P::pY, 0.5f); play().set (P::pFollow, 0); ed.changed(); }
    juce::String getTooltip() override { return {}; }
};

/** "Add to left, right: Chaos, 20%": the movement on one axis of the pad. */
class Axis : public juce::Component, public juce::SettableTooltipClient
{
public:
    Axis (SynsmithEditor& e, int p, juce::String n) : ed (e), param (p), name (std::move (n)) { pick.onClick = [this] { menu(); }; addAndMakeVisible (pick); setTooltip ("Something to lean the puck off its path. Drag the bar for how far."); }
    int route() { auto& r = ed.engine().mods.routes; for (int i = 0; i < (int) r.size(); ++i) if (r[(size_t) i].target == "play" && r[(size_t) i].param == param) return i; return -1; }
    juce::Rectangle<float> bar() const { return getLocalBounds().toFloat().withTrimmedLeft ((float) pick.getRight() + 8).withTrimmedRight (38).withSizeKeepingCentre ((float) getWidth() - (float) pick.getRight() - 46, 6); }
    void paint (juce::Graphics& g) override
    {
        label (g, name, getLocalBounds().toFloat(), 12, false, soft);
        const int r = route(); auto b = bar(); g.setColour (well); g.fillRoundedRectangle (b, 3);
        if (r >= 0) { const auto& rt = ed.engine().mods.routes[(size_t) r]; g.setColour (ed.engine().mods.source (rt.source).getColour()); g.fillRoundedRectangle (b.withWidth (juce::jmax (4.0f, b.getWidth() * std::abs (rt.amount))), 3); g.setColour (soft); g.setFont (Fonts::mono (11)); g.drawText (juce::String (juce::roundToInt (std::abs (rt.amount) * 100)) + "%", getLocalBounds().removeFromRight (34), juce::Justification::centredRight); }
    }
    void resized() override { pick.setBounds (juce::roundToInt (widthOf (name, 12, false)) + 8, (getHeight() - 32) / 2, 92, 32); words(); }
    void words() { const int r = route(); const auto t = r < 0 ? juce::String ("Nothing") : nameOf (ed.engine().mods.source (ed.engine().mods.routes[(size_t) r].source)); if (pick.text != t) { pick.text = t; pick.repaint(); } }
    void mouseDown (const juce::MouseEvent& e) override { ed.engine().checkpoint(); mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override { const int r = route(); if (r >= 0) { ed.engine().mods.setAmount (r, juce::jlimit (0.02f, 1.0f, (e.position.x - bar().getX()) / juce::jmax (1.0f, bar().getWidth()))); ed.changed(); repaint(); } }
    void menu()
    {
        juce::PopupMenu m; const int cur = route(); const int src = cur >= 0 ? ed.engine().mods.routes[(size_t) cur].source : -1;
        m.addItem ("Nothing", true, src < 0, [this] { ed.engine().checkpoint(); if (const int r = route(); r >= 0) ed.engine().removeModRoute (r); words(); repaint(); });
        for (int s : { 9, 10, 11, 12, 0, 1, 2, 6, 14, 15 }) m.addItem (nameOf (ed.engine().mods.source (s)), true, src == s, [this, s] { auto& e = ed.engine(); e.checkpoint(); float a = 0.3f; if (const int r = route(); r >= 0) { a = e.mods.routes[(size_t) r].amount; e.removeModRoute (r); } e.addModRoute (s, "play", param, a); words(); repaint(); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pick));
    }
    SynsmithEditor& ed; int param; juce::String name; Press pick { "", true };
};

class PlayPage : public Page
{
public:
    explicit PlayPage (SynsmithEditor& e) : Page (e), pad (e), across (e, P::pX, "Add to left, right"), up (e, P::pY, "Add to up, down"), blend (e, "blend"), macros (e, "macros")
    {
        auto& p = ed.engine().mods.play;
        follow.get = [&p] { return p.getChoice (P::pFollow); };
        follow.set = [this, &p] (int i) { ed.engine().checkpoint(); if (i == 1 && p.getBase (P::pCount) < 2) { pad.drawing = true; pad.repaint(); return; } p.set (P::pFollow, (float) i); ed.changed(); };
        draw.glyph = icons::pencil(); draw.onClick = [this] { pad.drawing = ! pad.drawing; pad.stroke.clear(); pad.repaint(); }; draw.setTooltip ("Draw the path the puck takes. Join it up and it goes round; leave it open and it goes there and back.");
        pad.onDrawn = [this] { draw.on = false; };
        open.onClick = [this] { ed.showPage (SynsmithEditor::Modulation); };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &pad, &across, &up, &blend, &macros, &follow, &draw, &open }) addAndMakeVisible (c);
    }
    void build() override
    {
        dials.clear();
        auto& p = ed.engine().mods.play;
        static const char* names[] { "Bright", "Bite", "Attack", "Tail", "Dirt", "Width", "Space", "Motion" };
        for (int i = 0; i < P::numMacros; ++i) { auto* d = dials.add (new Dial (ed, { &p, P::pMacro1 + i }, names[i], plain, 118)); d->tip = P::macroTip (i); addAndMakeVisible (d); }
        time = std::make_unique<Cell> (ed, Knob { &p, P::pTime }, "", plain); time->tip = "How long once round takes"; addAndMakeVisible (*time);
        resized(); repaint();
    }
    void tick() override
    {
        pad.repaint(); draw.on = pad.drawing; if (++t % 4 == 0) { across.words(); up.words(); across.repaint(); up.repaint(); follow.repaint(); draw.repaint(); if (time != nullptr) time->repaint(); repaint (moving()); for (auto* d : dials) d->repaint(); }
    }
    juce::Rectangle<int> left() const { return { 14, 0, 588, 714 }; }
    juce::Rectangle<int> right() const { return { 612, 0, 654, 548 }; }
    juce::Rectangle<int> moving() const { return { 612, 558, 654, 156 }; }
    void paint (juce::Graphics& g) override
    {
        card (g, left().toFloat()); card (g, right().toFloat()); card (g, moving().toFloat());
        label (g, "Blend", { 28, 12, 100, 32 }, 14, true, col::bright); label (g, "Whole sound", { 630, 12, 200, 32 }, 14, true, col::bright);
        auto m = moving().toFloat().reduced (18, 10); label (g, "Moving now", m.removeFromTop (32), 14, true, col::bright); m.removeFromTop (4);
        auto& mods = ed.engine().mods; int shown = 0;
        for (int s : { 9, 10, 11, 12, 0, 1, 2, 6, 3, 4, 5, 13, 14, 15, 16, 17 })
        {
            juce::StringArray what; for (auto& r : mods.routes) if (r.source == s) if (auto* b = ed.engine().findModTarget (r.target); b != nullptr && juce::isPositiveAndBelow (r.param, b->numParams())) what.add ((r.target == "play" ? juce::String() : placeName (ed.engine(), r.target).first.fromFirstOccurrenceOf (", ", false, false) + " ") + b->getSpecs()[(size_t) r.param].name.toLowerCase());
            if (what.isEmpty() || shown == 3) continue;
            auto row = m.removeFromTop (33); g.setColour (col::line2); g.fillRect (row.removeFromTop (1)); ++shown;
            drawMovement (g, row.removeFromLeft (90).reduced (0, 6), mods.source (s), mods.source (s).getColour()); row.removeFromLeft (12);
            label (g, nameOf (mods.source (s)), row.removeFromLeft (76), 12, true, mods.source (s).getColour()); label (g, what.joinIntoString (", "), row, 12, false, col::text);
        }
        if (shown == 0) label (g, "Nothing. The Modulation page is where that starts.", m, 12, false, soft);
    }
    void resized() override
    {
        int r = 588; auto put = [&r] (juce::Component& c, int w) { c.setBounds (r - w, 12, w, 32); r -= w + 6; };
        put (blend, 58); if (time != nullptr) put (*time, 72); put (draw, draw.wants()); put (follow, follow.wants());
        pad.setBounds (28, 54, 560, 560);
        across.setBounds (28, 640, 276, 44); up.setBounds (318, 640, 270, 44);
        macros.setBounds (1190, 12, 58, 32); open.setBounds (1248 - open.wants(), 568, open.wants(), 32);
        for (int i = 0; i < dials.size(); ++i) dials[i]->setBounds (630 + (i % 4) * 154, 86 + (i / 4) * 226, 154, 160);
    }
private:
    Pad pad; Axis across, up; Tools blend, macros; Choose follow { { "By hand", "Follow a path" }, juce::Colour (0xffc79bf2) }; Press draw { "Draw" }, open { "Open Modulation" };
    std::unique_ptr<Cell> time; juce::OwnedArray<Dial> dials; int t = 0;
};

//==============================================================================
class ModulationPage : public Page
{
public:
    explicit ModulationPage (SynsmithEditor& e) : Page (e), all (e, "moves"), one (e, "mod:9"), big (*this)
    {
        for (int s : { 9, 10, 11, 12, 0, 1, 2, 6, 3, 4, 5 }) addAndMakeVisible (rows.add (new Row (*this, s, false)));
        for (int s : { 13, 14, 15, 16, 17 }) addAndMakeVisible (rows.add (new Row (*this, s, true)));
        add.onClick = [this] { targetMenu(); }; add.setTooltip ("Choose something for this to move (or drag it onto a knob on the Sound page)");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &all, &one, &big, &add }) addAndMakeVisible (c);
        view.setViewedComponent (&list, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (8); addAndMakeVisible (view);
    }
    rig::Modulator& mod() { return ed.engine().mods.source (ed.selectedSource); }
    void select (int s) { ed.selectedSource = s; build(); }

    struct Row : juce::Component, juce::SettableTooltipClient
    {
        Row (ModulationPage& p, int s, bool c) : page (p), src (s), compact (c) { setTooltip (aboutOf (p.ed.engine().mods.source (s)) + ". Drag it onto any knob."); }
        void paint (juce::Graphics& g) override
        {
            auto& m = page.ed.engine().mods.source (src); const auto c = m.getColour(); const bool on = page.ed.selectedSource == src; auto r = getLocalBounds().toFloat();
            card (g, r, compact ? 7.0f : 8.0f, on ? juce::Colour (0xff20262E) : isMouseOver() ? col::raised : compact ? chip : col::header);
            if (on || ! compact) { g.setColour (on ? c : col::line2); g.drawRoundedRectangle (r.reduced (0.75f), compact ? 7.0f : 8.0f, on ? 1.5f : 1.0f); }
            int n = 0; for (auto& q : page.ed.engine().mods.routes) if (q.source == src) ++n;
            if (compact) { label (g, nameOf (m), r, 12, true, n > 0 ? c.brighter (0.2f) : col::text, juce::Justification::centred); return; }
            drawMovement (g, r.removeFromLeft (100).reduced (12, 9), m, c.withAlpha (n > 0 || on ? 1.0f : 0.5f));
            label (g, nameOf (m), r, 13, true, n > 0 || on ? col::bright : soft); if (n > 0) label (g, "moves " + juce::String (n), r.reduced (12, 0), 11, false, soft, juce::Justification::centredRight);
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() > 5 && ! page.ed.isDragAndDropActive()) page.ed.startDragging ("modsrc:" + juce::String (src), this); }
        void mouseUp (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() < 5) page.select (src); }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); }
        ModulationPage& page; int src; bool compact;
    };

    /** The movement, large: a path to draw, steps to set, or what it is doing now. */
    struct Big : juce::Component, juce::SettableTooltipClient
    {
        explicit Big (ModulationPage& p) : page (p) {}
        ModulationPage& page; int held = -1, hover = -1; juce::Point<float> last;
        rig::PathMod* path() { return dynamic_cast<rig::PathMod*> (&page.mod()); }
        rig::SeqMod* steps() { return dynamic_cast<rig::SeqMod*> (&page.mod()); }
        float y (float v) const { return 14 + (1 - v) * ((float) getHeight() - 44); }
        float v (float yy) const { return juce::jlimit (0.0f, 1.0f, 1 - (yy - 14) / ((float) getHeight() - 44)); }
        juce::Point<float> pt (int i) { return { (float) getWidth() * (float) i / (float) (rig::PathMod::points - 1), y (path()->getBase (rig::PathMod::pPoint1 + i)) }; }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (well); auto& m = page.mod(); const auto c = m.getColour(); const float w = (float) getWidth(), h = (float) getHeight();
            g.setColour (col::line2); for (int i = 1; i < 8; ++i) g.drawVerticalLine ((int) (w * (float) i / 8), 0, h); g.drawHorizontalLine ((int) y (0.5f), 0, w);
            if (auto* p = path())
            {
                juce::Path line; for (int i = 0; i <= 480; ++i) { const juce::Point<float> q (w * (float) i / 480, y (0.5f + 0.5f * p->at (i / 480.0))); if (i == 0) line.startNewSubPath (q); else line.lineTo (q); }
                auto fill = line; fill.lineTo (w, h); fill.lineTo (0, h); fill.closeSubPath(); g.setColour (c.withAlpha (0.12f)); g.fillPath (fill); g.setColour (c); g.strokePath (line, juce::PathStrokeType (3, juce::PathStrokeType::curved));
                for (int i = 0; i < rig::PathMod::points; ++i) { const auto q = pt (i); g.setColour (i == hover || i == held ? col::bright : col::bright.withAlpha (0.75f)); g.fillEllipse (juce::Rectangle<float> (i == hover ? 13.0f : 8.0f, i == hover ? 13.0f : 8.0f).withCentre (q)); }
                const float at = p->livePos.load() * w, py = y (0.5f + 0.5f * p->at (p->livePos.load())); g.setColour (col::bright.withAlpha (0.7f)); g.fillRect (at - 0.6f, 0.0f, 1.2f, h); g.setColour (c); g.fillEllipse (juce::Rectangle<float> (16, 16).withCentre ({ at, py })); g.setColour (col::bright); g.drawEllipse (juce::Rectangle<float> (16, 16).withCentre ({ at, py }), 2);
                const int sync = p->getChoice (rig::PathMod::pSync); const double len = sync > 0 ? rig::PathMod::syncBeats (sync) : (double) p->getBase (rig::PathMod::pTime);
                for (int i = 0; i < 8; ++i) label (g, sync > 0 ? "beat " + juce::String (len * i / 8 + 1, len < 8 ? 1 : 0) : len * i / 8 >= 100 ? juce::String ((int) (len * i / 8) / 60) + ":" + juce::String ((int) (len * i / 8) % 60).paddedLeft ('0', 2) : juce::String (len * i / 8, len < 16 ? 1 : 0) + " s", { w * (float) i / 8 + 7, h - 20, 80, 14 }, 11, false, soft);
            }
            else if (auto* s = steps())
            {
                const int n = s->numSteps(); const float sw = w / (float) n; const int now = s->liveStage.load();
                for (int i = 0; i < n; ++i) { const float val = s->getBase (rig::SeqMod::pStep1 + i); g.setColour (c.withAlpha (i == now ? 1.0f : i == hover ? 0.75f : 0.5f)); g.fillRoundedRectangle (sw * (float) i + 3, y (val), sw - 6, juce::jmax (3.0f, y (0) - y (val)), 4); label (g, juce::String (i + 1), { sw * (float) i, h - 22, sw, 14 }, 11, false, soft, juce::Justification::centred); }
            }
            else if (m.getKind() == rig::ModKind::Lfo || (m.getKind() == rig::ModKind::Env))
            {
                drawMovement (g, { 0, 14, w, h - 44 }, m, c, 3.0f); label (g, aboutOf (m), getLocalBounds().toFloat().reduced (16, 10).removeFromTop (18), 12, false, soft);
                if (m.getKind() == rig::ModKind::Lfo) { const float at = m.livePos.load() * w / 3; g.setColour (col::bright.withAlpha (0.6f)); g.fillRect (at, 0.0f, 1.2f, h); }
                else { g.setColour (col::bright.withAlpha (0.6f)); g.fillRect (w - 6, y (m.livePos.load()), 6.0f, y (0) - y (m.livePos.load())); }
            }
            else
            {
                // the last few seconds of it
                std::vector<float> hist; m.readHistory (hist); juce::Path p; const int n = (int) hist.size(); for (int i = 0; i < n; ++i) { const float val = m.isBipolar() ? 0.5f + 0.5f * hist[(size_t) i] : hist[(size_t) i]; const juce::Point<float> q (w * (float) i / (float) (n - 1), y (juce::jlimit (0.0f, 1.0f, val))); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
                g.setColour (c); g.strokePath (p, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved)); label (g, aboutOf (m), getLocalBounds().toFloat().reduced (16, 10).removeFromTop (18), 12, false, soft); label (g, "now", { w - 44, h - 20, 34, 14 }, 11, false, soft, juce::Justification::centredRight);
            }
        }
        int at (juce::Point<float> p) { if (path() != nullptr) return juce::jlimit (0, rig::PathMod::points - 1, juce::roundToInt (p.x / (float) getWidth() * (float) (rig::PathMod::points - 1))); if (auto* s = steps()) return juce::jlimit (0, s->numSteps() - 1, (int) (p.x / (float) getWidth() * (float) s->numSteps())); return -1; }
        void put (juce::Point<float> p)
        {
            // drawing across fills in everything passed over
            const int a = at (last), b = at (p); if (b < 0) return; auto& m = page.mod(); const int base = path() != nullptr ? (int) rig::PathMod::pPoint1 : (int) rig::SeqMod::pStep1;
            for (int i = juce::jmin (a, b); i <= juce::jmax (a, b); ++i) m.set (base + i, a == b ? v (p.y) : v (last.y + (p.y - last.y) * (float) (i - a) / (float) (b - a)));
            last = p; held = b; m.touched(); page.ed.changed(); repaint();
        }
        void mouseMove (const juce::MouseEvent& e) override { hover = at (e.position); }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; }
        void mouseDown (const juce::MouseEvent& e) override { if (path() == nullptr && steps() == nullptr) return; page.ed.engine().checkpoint(); last = e.position; put (e.position); }
        void mouseDrag (const juce::MouseEvent& e) override { if (held >= 0) put (e.position); }
        void mouseUp (const juce::MouseEvent&) override { held = -1; }
    };

    /** One thing it moves: where, how far (drag the bar), dice, lock, gone. */
    struct Target : juce::Component, juce::SettableTooltipClient
    {
        Target (ModulationPage& p, int r) : page (p), route (r), tools (p.ed, "route:" + p.ed.engine().mods.routes[(size_t) r].target + ":" + juce::String (p.ed.engine().mods.routes[(size_t) r].param)) { gone.onClick = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ModulationPage> (&page), r = route] { if (safe != nullptr) { safe->ed.engine().checkpoint(); safe->ed.engine().removeModRoute (r); safe->ed.rebuild(); } }); }; gone.quiet = true; gone.setTooltip ("Stop moving this"); addAndMakeVisible (gone); addAndMakeVisible (tools); setTooltip ("Drag the bar: right moves it up with the movement, left moves it against. Shift for fine."); }
        juce::Rectangle<float> bar() const { return { 410, (float) getHeight() * 0.5f - 4, (float) getWidth() - 410 - 168, 8 }; }
        void paint (juce::Graphics& g) override
        {
            auto& e = page.ed.engine(); if (! juce::isPositiveAndBelow (route, (int) e.mods.routes.size())) return; const auto& r = e.mods.routes[(size_t) route]; auto* b = e.findModTarget (r.target); if (b == nullptr) return;
            const auto [where, c] = placeName (e, r.target); g.setColour (col::line2); g.fillRect (0, 0, getWidth(), 1);
            g.setColour (c); g.fillEllipse (0, (float) getHeight() * 0.5f - 4.5f, 9, 9); label (g, where, { 18, 0, 210, (float) getHeight() }, 12, false, col::text); label (g, b->getSpecs()[(size_t) juce::jlimit (0, b->numParams() - 1, r.param)].name, { 232, 0, 170, (float) getHeight() }, 12, true, col::bright);
            const auto t = bar(); g.setColour (well); g.fillRoundedRectangle (t, 4); const float w = t.getWidth() * 0.5f * std::abs (r.amount); g.setColour (page.mod().getColour()); g.fillRoundedRectangle (r.amount >= 0 ? t.withX (t.getCentreX()).withWidth (w) : t.withX (t.getCentreX() - w).withWidth (w), 4); g.setColour (soft); g.fillRect (t.getCentreX() - 1, t.getY() - 3, 2.0f, 14.0f);
            g.setColour (col::text); g.setFont (Fonts::mono (11)); g.drawText ((r.amount > 0 ? "+" : "") + juce::String (r.amount * 100, std::abs (r.amount) < 0.1f ? 1 : 0) + "%", juce::Rectangle<float> (t.getRight() + 6, 0, 56, (float) getHeight()), juce::Justification::centredRight);
        }
        void resized() override { gone.setBounds (getWidth() - 34, (getHeight() - 28) / 2, 32, 28); tools.setBounds (getWidth() - 94, (getHeight() - 28) / 2, 56, 28); }
        void mouseDown (const juce::MouseEvent& e) override { page.ed.engine().checkpoint(); lastX = e.position.x; if (bar().expanded (0, 12).contains (e.position)) { page.ed.engine().mods.setAmount (route, juce::jlimit (-1.0f, 1.0f, (e.position.x - bar().getCentreX()) / (bar().getWidth() * 0.5f))); page.ed.changed(); repaint(); } }
        void mouseDrag (const juce::MouseEvent& e) override { auto& m = page.ed.engine().mods; if (! juce::isPositiveAndBelow (route, (int) m.routes.size())) return; m.setAmount (route, m.routes[(size_t) route].amount + (e.position.x - lastX) / (bar().getWidth() * 0.5f) * (e.mods.isShiftDown() ? 0.08f : 1.0f)); lastX = e.position.x; page.ed.changed(); repaint(); }
        ModulationPage& page; int route; float lastX = 0; Tools tools; Press gone { juce::String::fromUTF8 ("\xc3\x97") };
    };

    void build() override
    {
        knobs.clear(); menus.clear(); targets.clear();
        auto& m = mod(); one.key = "mod:" + juce::String (ed.selectedSource);
        for (int i = 0; i < m.numParams(); ++i)
        {
            const auto& s = m.getSpecs()[(size_t) i]; if ((s.id.startsWith ("s") || s.id.startsWith ("y")) && s.id.substring (1).containsOnly ("0123456789") && s.id.length() > 1) continue;
            if (s.id == "threshold" || s.id == "depth" || s.id == "polarity") continue;
            if (s.isChoice()) { auto* p = menus.add (new Press (word (i), true)); p->setTooltip (s.name); p->onClick = [this, i, p] { juce::PopupMenu menu; auto& q = mod(); const auto names = q.getChoiceNames (i); for (int k = 0; k < names.size(); ++k) menu.addItem (names[k], true, q.getChoice (i) == k, [this, i, k, p] { ed.engine().checkpoint(); mod().set (i, (float) k); mod().touched(); ed.changed(); p->text = word (i); resized(); repaint(); }); menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (p)); }; addAndMakeVisible (p); }
            else { auto* c = knobs.add (new Cell (ed, { &m, i }, s.name, m.getColour())); addAndMakeVisible (c); }
        }
        for (int i = 0; i < (int) ed.engine().mods.routes.size(); ++i) if (ed.engine().mods.routes[(size_t) i].source == ed.selectedSource && ed.engine().findModTarget (ed.engine().mods.routes[(size_t) i].target) != nullptr) list.addAndMakeVisible (targets.add (new Target (*this, i)));
        for (auto* r : rows) r->repaint();
        resized(); repaint();
    }
    juce::String word (int i) { return mod().formatValue (i, mod().getBase (i)); }
    void tick() override { big.repaint(); if (++t % 6 == 0) for (auto* r : rows) r->repaint(); }
    void forget (rig::Node&) override { targets.clear(); }
    void paint (juce::Graphics& g) override
    {
        card (g, { 14, 0, 300, 714 }); card (g, { 324, 0, 942, 714 });
        label (g, "Movements", { 28, 12, 200, 32 }, 14, true, col::bright); label (g, "From your playing", { 28, 576, 260, 20 }, 13, true, col::bright); label (g, "Drag any of these onto a knob.", { 28, 684, 280, 18 }, 12, false, soft);
        label (g, nameOf (mod()), { 338, 10, 120, 32 }, 14, true, mod().getColour()); label (g, nameOf (mod()) + " moves", { 338, 388, 300, 34 }, 14, true, col::bright);
        if (targets.isEmpty()) label (g, "Nothing yet. Add a target, or drag it onto a knob on the Sound page.", { 338, 440, 914, 60 }, 12, false, soft);
    }
    void resized() override
    {
        all.setBounds (242, 12, 58, 32); int y = 54, k = 0;
        for (auto* r : rows) { if (! r->compact) { r->setBounds (28, y, 272, 42); y += 47; } }
        int x = 28; y = 602; for (auto* r : rows) if (r->compact) { const int w = juce::roundToInt (widthOf (mod2 (r->src), 12, true)) + 24; if (x + w > 300) { x = 28; y += 38; } r->setBounds (x, y, w, 32); x += w + 6; ++k; }
        int r = 1252; one.setBounds (r - 58, 10, 58, 32); r -= 64;
        for (int i = menus.size(); --i >= 0;) { const int w = menus[i]->wants(); menus[i]->setBounds (r - w, 10, w, 32); r -= w + 6; }
        for (int i = knobs.size(); --i >= 0;) { const int w = juce::roundToInt (widthOf (knobs[i]->name, 12, true)) + 74; if (r - w < 440) { knobs[i]->setVisible (false); continue; } knobs[i]->setVisible (true); knobs[i]->setBounds (r - w, 10, w, 32); r -= w + 6; }
        big.setBounds (324, 52, 942, 326); add.setBounds (1252 - add.wants(), 389, add.wants(), 32);
        view.setBounds (338, 430, 914, 272); list.setSize (view.getWidth() - 10, juce::jmax (view.getHeight(), targets.size() * 38)); for (int i = 0; i < targets.size(); ++i) targets[i]->setBounds (0, i * 38, list.getWidth(), 38);
    }
    juce::String mod2 (int s) { return nameOf (ed.engine().mods.source (s)); }
    void targetMenu()
    {
        juce::PopupMenu m; auto& e = ed.engine(); const auto v = layers::read (e);
        auto sub = [this] (rig::Block& b, const juce::String& id, const std::vector<std::pair<juce::String, std::vector<int>>>& groups) { juce::PopupMenu s; for (auto& [n, list2] : groups) { if (groups.size() > 1) s.addSectionHeader (n); for (int i : list2) if (Knob k { &b, i }; k.movable()) s.addItem (k.spec().name, [this, id, i] { ed.engine().checkpoint(); ed.engine().addModRoute (ed.selectedSource, id, i, 0.3f); ed.rebuild(); }); } return s; };
        for (int i = 0; i < (int) v.layers.size(); ++i) { auto* b = v.layers[(size_t) i].source; m.addSubMenu ("Layer " + juce::String (i + 1) + ", " + layerName (*b), sub (*b, b->id, b->panelGroups())); }
        { std::vector<int> p { P::pX, P::pY }; for (int i = 0; i < P::numMacros; ++i) p.push_back (P::pMacro1 + i); m.addSubMenu ("Play page", sub (e.mods.play, "play", { { "", p } })); }
        auto effect = [&] (rig::Block* b, const juce::String& where) { std::vector<int> a; for (int i = 0; i < b->numParams(); ++i) a.push_back (i); m.addSubMenu (where + b->getName(), sub (*b, b->id, { { "", a } })); };
        for (int i = 0; i < (int) v.layers.size(); ++i) for (auto* f : v.layers[(size_t) i].fx) effect (f, "Layer " + juce::String (i + 1) + ", "); for (auto* f : v.master) effect (f, "Master, ");
        { juce::PopupMenu o; for (int s = 0; s < M::numSources; ++s) if (s != ed.selectedSource && s != 7 && s != 8) { auto& q = e.mods.source (s); std::vector<int> a; for (int i = 0; i < q.numParams(); ++i) if (! q.getSpecs()[(size_t) i].name.startsWith ("Point") && ! q.getSpecs()[(size_t) i].name.startsWith ("Step ")) a.push_back (i); o.addSubMenu (nameOf (q), sub (q, q.id, { { "", a } })); } m.addSubMenu ("Another movement", o); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&add));
    }
private:
    Tools all, one; Big big; Press add { "Add a target", true }; juce::OwnedArray<Row> rows; juce::OwnedArray<Cell> knobs; juce::OwnedArray<Press> menus; juce::OwnedArray<Target> targets; juce::Viewport view; juce::Component list; int t = 0;
};
}
std::unique_ptr<Page> makePlayPage (SynsmithEditor& e) { return std::make_unique<PlayPage> (e); }
std::unique_ptr<Page> makeModulationPage (SynsmithEditor& e) { return std::make_unique<ModulationPage> (e); }
} // namespace ts::ui
