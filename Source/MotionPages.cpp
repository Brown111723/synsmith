#include "MasterParts.h"
#include "Engine/Master.h"

// Two pages: Master (the pad, the macros, the master section) and Modulation (everything that moves by itself).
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
            const bool right = c % 2 == 1, low = c >= 2; auto t = r.reduced (12, 9); t = low ? t.removeFromBottom (20) : t.removeFromTop (20);
            label (g, juce::String (c % n + 1) + " " + layerName (*ed.layer (c % n)), right ? t.removeFromRight (r.getWidth() * 0.46f) : t.removeFromLeft (r.getWidth() * 0.46f), 12, true, col::bright, right ? juce::Justification::centredRight : juce::Justification::centredLeft);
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
    juce::String getTooltip() override { return drawing ? "" : "Each corner is a layer: drag towards the one you want more of. Double-click for the middle"; }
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
        for (int s : { 9, 10, 11, 12, 0, 1, 2, 6, 14, 15, 18, 19 }) m.addItem (nameOf (ed.engine().mods.source (s)), true, src == s, [this, s] { auto& e = ed.engine(); e.checkpoint(); float a = 0.3f; if (const int r = route(); r >= 0) { a = e.mods.routes[(size_t) r].amount; e.removeModRoute (r); } e.addModRoute (s, "play", param, a); words(); repaint(); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pick));
    }
    SynsmithEditor& ed; int param; juce::String name; Press pick { "", true };
};

using S = rig::MasterBlock;

/** The master filter: its curve, how far its envelope takes it, where it is now. Drag it. */
class MasterFilter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MasterFilter (SynsmithEditor& e) : ed (e) { setTooltip ("Drag left and right for the cutoff, up and down for the resonance"); }
    SynsmithEditor& ed; juce::Point<float> last; std::function<void()> onEdit;
    float x (float hz) const { return (float) getWidth() * std::log (juce::jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat(); card (g, r, 6, well); auto* m = layers::read (ed.engine()).section; if (m == nullptr) return;
        const bool on = m->getBase (S::pFilterOn) > 0.5f; const auto c = on ? wave : soft.withAlpha (0.5f); const int type = m->getChoice (S::pFType); const float res = m->getBase (S::pFRes) * 0.01f, cut = m->getBase (S::pFCut), top = cut * std::exp2 (m->getBase (S::pFEnv) * 0.06f);
        const float a = juce::jmin (x (cut), x (top)), b = juce::jmax (x (cut), x (top)); g.setGradientFill (juce::ColourGradient (c.withAlpha (cut < top ? 0.05f : 0.2f), a, 0, c.withAlpha (cut < top ? 0.2f : 0.05f), b, 0, false)); g.fillRect (a, 1.0f, b - a, r.getHeight() - 2);
        auto curve = [&] (float fc) { juce::Path p; for (int i = 0; i <= 200; ++i) { const float f = 20 * std::pow (1000.0f, (float) i / 200), db = 20 * std::log10 (juce::jmax (1.0e-4f, filterResponse (type, f, fc, res))), y = juce::jlimit (4.0f, r.getBottom(), r.getHeight() * 0.38f - db * r.getHeight() * 0.017f), px = r.getWidth() * (float) i / 200; if (i == 0) p.startNewSubPath (px, y); else p.lineTo (px, y); } return p; };
        for (float f : { 100.0f, 1000.0f, 10000.0f }) { g.setColour (col::bright.withAlpha (0.06f)); g.fillRect (x (f), 0.0f, 1.0f, r.getHeight()); label (g, f < 1000 ? "100" : f < 5000 ? "1k" : "10k", { x (f) + 4, r.getBottom() - 17, 40, 14 }, 11, false, soft); }
        juce::Graphics::ScopedSaveState ss (g); juce::Path clip; clip.addRoundedRectangle (r, 6); g.reduceClipRegion (clip);
        if (on) { const auto live = curve (m->liveCut.load() > 20 ? m->liveCut.load() : cut); auto f = live; f.lineTo (r.getBottomRight()); f.lineTo (r.getBottomLeft()); f.closeSubPath(); g.setColour (c.withAlpha (0.16f)); g.fillPath (f); g.setColour (c); g.strokePath (live, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved)); }
        g.setColour (on ? col::bright.withAlpha (0.8f) : c); g.strokePath (curve (cut), juce::PathStrokeType (on ? 1.4f : 2.0f, juce::PathStrokeType::curved));
    }
    void mouseDown (const juce::MouseEvent& e) override { ed.engine().checkpoint(); last = e.position; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* m = layers::read (ed.engine()).section; if (m == nullptr) return; const float k = e.mods.isShiftDown() ? 0.15f : 1.0f; const auto d = (e.position - last) * k; last = e.position;
        m->set (S::pFCut, m->getBase (S::pFCut) * std::pow (1000.0f, d.x / (float) getWidth())); m->set (S::pFRes, m->getBase (S::pFRes) - d.y * 0.6f); m->touched(); if (onEdit) onEdit(); ed.changed(); repaint();
    }
};

/** One part of the master section: a light, a name, a picture of what it is doing, its knobs. */
class Part : public juce::Component
{
public:
    enum Kind { Dirt, Tape, Glue, Playing, Thick, Wide };
    Part (SynsmithEditor& e, Kind k) : ed (e), kind (k), tools (e, k == Dirt ? "mdirt" : k == Tape ? "mtape" : k == Glue ? "mglue" : k == Thick ? "mthick" : k == Wide ? "mwide" : "mplay"), light (e, k == Dirt ? "Dirt on the whole sound" : k == Tape ? "The whole sound through a worn tape machine" : k == Glue ? "Squeezes the layers into one thing" : k == Thick ? "Bigger: more of every layer, and its octaves" : k == Wide ? "How wide the whole sound is" : "On: these hold for every layer"), dirt (e)
    {
        addAndMakeVisible (tools); addAndMakeVisible (light);
        light.onChange = [this] { colours(); };
        if (kind == Dirt) { addAndMakeVisible (dirt); dirt.wide = true; dirt.diceKey = "mdirt"; dirt.setTooltip ("Which kind of dirt. Here it works on everything at once, so notes grind against each other"); }
        if (kind == Tape) { addAndMakeVisible (stop); stop.lit = col::warn; stop.setTooltip ("Stop the reels; click again to start them. It can be automated too"); stop.onClick = [this] { if (auto* m = section()) { ed.engine().checkpoint(); m->set (S::pTapeOn, 1); m->set (S::pStop, m->getBase (S::pStop) > 0.5f ? 0.0f : 1.0f); m->touched(); ed.changed(); colours(); } }; }
        if (kind == Playing) { addAndMakeVisible (by); by.lit = juce::Colour (0xff3DDC97); by.setTooltip ("Play this Synsmith with a guitar (or a bass, or a voice) on another track"); by.onClick = [this] { ed.showHand (ed.handPanel == nullptr); }; addAndMakeVisible (voices); voices.get = [this] { auto* m = section(); return m == nullptr ? 0 : m->getChoice (S::pVMode); }; voices.set = [this] (int i) { if (auto* m = section()) { ed.engine().checkpoint(); m->set (S::pVMode, (float) i); m->set (S::pPlayOn, 1); m->touched(); ed.changed(); colours(); } }; voices.setTooltip ("As each layer says, or every layer the same"); }
    }
    S* section() { return layers::read (ed.engine()).section; }
    int onParam() const { return kind == Dirt ? S::pDirtOn : kind == Tape ? S::pTapeOn : kind == Glue ? S::pGlueOn : kind == Thick ? S::pThickOn : kind == Wide ? S::pWideOn : S::pPlayOn; }
    void build()
    {
        dials.clear(); auto* m = section(); if (m == nullptr) { light.knob = {}; dirt.type = dirt.drive = {}; return; }
        light.knob = { m, onParam() };
        auto dial = [&] (int p, const char* n, const char* tip) { auto* d = dials.add (new Dial (ed, { m, p }, n, wave, 40.0f)); d->tip = tip; d->onChange = [this] { if (light.knob.ok() && ! light.on()) light.knob.set (1); colours(); }; addAndMakeVisible (d); };
        if (kind == Dirt) { dirt.set ({ m, S::pDirtType }, { m, S::pDrive }, wave); dial (S::pDrive, "Drive", ""); dial (S::pTone, "Tone", "Down: darker"); dial (S::pDirtMix, "Mix", ""); dial (S::pDirtOut, "Level", ""); }
        if (kind == Tape) { dial (S::pWarble, "Warble", "Slow, uneven speed"); dial (S::pFlutter, "Flutter", "Fast, uneven speed"); dial (S::pAge, "Age", "Duller, thinner, more pushed"); dial (S::pHiss, "Hiss", "Only while something plays"); dial (S::pDrops, "Drops", "Dropouts: where the tape has lost its coat"); }
        if (kind == Glue) { dial (S::pSqueeze, "Squeeze", ""); dial (S::pWeight, "Weight", "Thickens the bottom"); dial (S::pOut, "Level", ""); }
        if (kind == Thick) { dial (S::pUnison, "Unison", "Every layer has at least this many voices to a note"); dial (S::pDetune, "Detune", "How far out of tune they are"); dial (S::pOctDown, "Octave -", "Weight: every layer an octave below too, in the middle"); dial (S::pOctUp, "Octave +", "Every layer an octave above too"); }
        if (kind == Wide) { dial (S::pDim, "Dimension", "Wide and thick with no reverb: played in mono, the sound is as it was"); dial (S::pDimSize, "Size", "How big Dimension is"); dial (S::pWidth, "Width", "100% is as it is, 200% as wide as it goes"); dial (S::pMono, "Mono", "Everything below this sits in the middle"); }
        if (kind == Playing) { dial (S::pGlide, "Glide", "At nothing, each layer keeps its own"); dial (S::pAnalog, "Analog", "Added to every layer: voices drift apart in tuning, filter and timing"); dial (S::pTune, "Tune", "The whole sound, in semitones. Hold Shift for hundredths"); }
        colours(); resized();
    }
    void colours() { const auto c = light.on() ? wave : soft.withAlpha (0.45f); for (auto* d : dials) { d->colour = c; d->repaint(); } dirt.colour = voices.colour = c; if (auto* m = section()) stop.on = m->getBase (S::pStop) > 0.5f; repaint(); }
    void tick() { colours(); light.repaint(); tools.repaint(); dirt.repaint(); stop.repaint(); if (const bool on2 = ed.proc.hand.ear.set(); on2 != by.on) by.on = on2; by.repaint(); voices.repaint(); }
    void forget() { dials.clear(); light.knob = {}; dirt.type = dirt.drive = {}; }
    juce::Rectangle<int> strip() const { return { 12, 42, getWidth() - 24, 30 }; }
    void paint (juce::Graphics& g) override
    {
        static const char* names[] { "Dirt", "Tape", "Glue", "Playing", "Thicker", "Wide" };
        card (g, getLocalBounds().toFloat()); label (g, names[kind], { 36, 9, 80, 28 }, 14, true, col::bright);
        auto* m = section(); if (m == nullptr || kind == Dirt || kind == Playing) return;
        const auto r = strip().toFloat(); card (g, r, 6, well); const auto c = light.on() ? wave : soft.withAlpha (0.45f); const auto q = r.reduced (8, 5);
        if (kind == Tape)
        {
            const float w = m->getBase (S::pWarble) * 0.01f, f = m->getBase (S::pFlutter) * 0.01f; const double t = light.on() && ! stop.on ? juce::Time::getMillisecondCounterHiRes() * 0.001 : 0; juce::Path p;
            for (int i = 0; i <= 120; ++i) { const double u = t - (120 - i) * 0.02; const float y = q.getCentreY() - q.getHeight() * 0.5f * juce::jlimit (-1.0f, 1.0f, w * (float) (std::sin (u * 3.4) * 0.6 + std::sin (u * 1.27) * 0.4) + f * 0.3f * (float) std::sin (u * 46)); const float px = q.getX() + q.getWidth() * (float) i / 120; if (i == 0) p.startNewSubPath (px, y); else p.lineTo (px, y); }
            g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
        }
        else if (kind == Thick)
        {
            // the voices of a note, with the octaves under and over them
            const int u = juce::roundToInt (m->getBase (S::pUnison)); const float d = 0.25f + 0.75f * m->getBase (S::pDetune) * 0.01f, dn = m->getBase (S::pOctDown) * 0.01f, up = m->getBase (S::pOctUp) * 0.01f;
            auto line = [&] (float y, float a) { g.setColour (c.withMultipliedAlpha (a)); g.fillRoundedRectangle (q.getX(), y - 0.75f, q.getWidth(), 1.5f, 0.75f); };
            for (int k = 0; k < u; ++k) line (q.getCentreY() + (u < 2 ? 0.0f : ((float) k / (float) (u - 1) - 0.5f) * 9.0f * d), 0.9f);
            if (dn > 0.01f) { g.setColour (c.withMultipliedAlpha (0.25f + 0.7f * dn)); g.fillRoundedRectangle (q.getX(), q.getBottom() - 3, q.getWidth(), 3, 1.5f); } if (up > 0.01f) line (q.getY(), 0.2f + 0.7f * up);
        }
        else if (kind == Wide)
        {
            const float w = juce::jlimit (0.0f, 1.0f, m->getBase (S::pWidth) * 0.005f), dim = m->getBase (S::pDim) * 0.01f, x = q.getCentreX(), half = q.getWidth() * 0.5f;
            g.setColour (track); g.fillRoundedRectangle (q.withSizeKeepingCentre (q.getWidth(), 6), 3); g.setColour (c.withMultipliedAlpha (0.3f + 0.3f * dim)); const float full = juce::jlimit (0.03f, 1.0f, w + 0.5f * dim * (1.0f - w)); g.fillRoundedRectangle (x - half * full, q.getCentreY() - 7, 2 * half * full, 14, 4);
            g.setColour (c); g.fillRoundedRectangle (x - half * juce::jmax (0.03f, w), q.getCentreY() - 3, 2 * half * juce::jmax (0.03f, w), 6, 3);
        }
        else
        {
            const float gr = light.on() ? m->liveSqueeze.load() : 0; const auto b = q.withSizeKeepingCentre (q.getWidth(), 8).withTrimmedRight (52); g.setColour (track); g.fillRoundedRectangle (b, 4); g.setColour (c); g.fillRoundedRectangle (b.withLeft (b.getRight() - b.getWidth() * juce::jlimit (0.0f, 1.0f, gr / 18.0f)), 4);
            g.setColour (soft); g.setFont (Fonts::mono (11)); g.drawText ((gr > 0.05f ? "-" : "") + juce::String (gr, 1) + " dB", q, juce::Justification::centredRight);
        }
    }
    void resized() override
    {
        light.setBounds (10, 10, 26, 26); tools.setBounds (getWidth() - 68, 9, 56, 28); stop.setBounds (getWidth() - 74 - stop.wants(), 9, stop.wants(), 28); by.setBounds (getWidth() - 74 - by.wants(), 9, by.wants(), 28); dirt.setBounds (strip()); voices.setBounds (strip());
        const int n = juce::jmax (1, dials.size()), w = (getWidth() - 12) / n; for (int i = 0; i < dials.size(); ++i) dials[i]->setBounds (6 + i * w, 80, w, 74);
    }
private:
    SynsmithEditor& ed; Kind kind; Tools tools; Light light; DirtTile dirt; Press stop { "Stop" }, by { "Guitar" }; Choose voices { { "Own", "Poly", "Mono", "Legato" }, wave }; juce::OwnedArray<Dial> dials;
};

/** The four layers side by side: level (with what each is putting out), pan, mute and solo. At their right, the volume of
    the whole Synsmith: yours, so it stays where it is whatever sound you choose or roll. */
class Mixer : public juce::Component, public juce::TooltipClient
{
public:
    explicit Mixer (SynsmithEditor& e) : ed (e) {}
    void build() { pans.clear(); for (int i = 0; i < ed.layerCount(); ++i) { auto* b = ed.layer (i); auto* d = pans.add (new Dial (ed, { b, L::pPan }, "Pan", of (b), 32.0f, false)); addAndMakeVisible (d); } resized(); }
    void forget() { pans.clear(); }
    static constexpr int out = 54;
    float w() const { return (float) (getWidth() - out) / 4.0f; }
    juce::Rectangle<float> master() const { return { (float) getWidth() - 36, 24, 18, (float) getHeight() - 44 }; }
    std::atomic<float>& volume() { return ed.engine().outputGainDb; }
    static float place (float db) { return db <= -47.9f ? 0.0f : std::pow (juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 54.0f), 1.9f); }
    static float dbAt (float p) { return p <= 0.001f ? -48.0f : -48.0f + 54.0f * std::pow (juce::jlimit (0.0f, 1.0f, p), 1.0f / 1.9f); }
    juce::Rectangle<float> fader (int i) const { return { w() * (float) i + 12, 24, 18, (float) getHeight() - 44 }; }
    juce::Rectangle<float> button (int i, bool solo) const { return { w() * (float) i + (solo ? 57.0f : 36.0f), (float) getHeight() - 41, 19, 19 }; }
    void resized() override { for (int i = 0; i < pans.size(); ++i) pans[i]->setBounds (juce::roundToInt (w() * (float) i) + 32, 22, 46, 52); }
    void paint (juce::Graphics& g) override
    {
        paintMaster (g); const auto v = layers::read (ed.engine());
        for (int i = 0; i < 4; ++i)
        {
            const float x = w() * (float) i; if (i > 0) { g.setColour (col::line2); g.fillRect (x, 6.0f, 1.0f, (float) getHeight() - 12); }
            if (i >= (int) v.layers.size()) { label (g, juce::String (i + 1) + "  -", { x + 10, 2, w() - 14, 18 }, 11, true, track); continue; }
            const auto& ly = v.layers[(size_t) i]; auto* b = ly.source; const bool heard = layers::heard (v, i), mute = layers::muted (ly), solo = layers::soloed (ly); const auto c = heard ? of (b) : col::dim; const Knob k { b, L::pVLevel };
            { juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (juce::Rectangle<float> (x + 10, 0, w() - 14, 20).toNearestInt()); label (g, juce::String (i + 1) + " " + layerName (*b), { x + 10, 2, 200, 18 }, 11, true, i == ed.proc.selectedLayer ? col::bright : col::text); }
            const auto f = fader (i); g.setColour (well); g.fillRoundedRectangle (f, 5); const float y = f.getBottom() - f.getHeight() * k.p();
            g.setColour (c.withAlpha (0.3f)); g.fillRoundedRectangle (f.withTop (y), 5);
            auto& pk = held[(size_t) i]; const float out = heard ? meterOf (b->liveOut.load()) : 0.0f; pk = juce::jmax (out, pk - 0.012f);
            if (out > 0.01f) { g.setColour (c.brighter (0.45f)); g.fillRoundedRectangle (f.withTop (f.getBottom() - f.getHeight() * out).reduced (4, 0), 3); }
            if (pk > 0.02f) { g.setColour (juce::Colours::white); g.fillRect (f.getX() + 4, f.getBottom() - f.getHeight() * pk, f.getWidth() - 8, 1.5f); }
            g.setColour (col::bright); g.fillRoundedRectangle (f.getX() - 3, juce::jlimit (f.getY(), f.getBottom() - 6, y - 3), f.getWidth() + 6, 6, 3);
            g.setColour (soft); g.setFont (Fonts::mono (10)); g.drawText (k.text(), juce::Rectangle<float> (x + 4, (float) getHeight() - 17, w() - 6, 14), juce::Justification::centredLeft, false);
            for (bool s : { false, true }) { const auto q = button (i, s); const bool lit = s ? solo : mute; card (g, q, 5, lit ? (s ? col::warn : juce::Colour (0xffE06C6C)) : chip); label (g, s ? "S" : "M", q, 11, true, lit ? juce::Colour (0xff14161A) : soft, juce::Justification::centred); }
        }
    }
    void paintMaster (juce::Graphics& g)
    {
        const auto f = master(); const float x = (float) (getWidth() - out); g.setColour (chip); g.fillRoundedRectangle (x + 3, 0, (float) out - 3, (float) getHeight(), 7);
        label (g, "Out", { x + 3, 2, (float) out - 3, 18 }, 11, true, col::bright, juce::Justification::centred);
        const float db = volume().load(), y = f.getBottom() - f.getHeight() * place (db), sounds = meterOf (juce::jmax (ed.engine().outMeter.peakL.load(), ed.engine().outMeter.peakR.load())); held[4] = juce::jmax (sounds, held[4] - 0.012f);
        g.setColour (well); g.fillRoundedRectangle (f, 5); g.setColour (plain.withAlpha (0.25f)); g.fillRoundedRectangle (f.withTop (y), 5);
        if (sounds > 0.01f) { g.setColour (col::accent); g.fillRoundedRectangle (f.withTop (f.getBottom() - f.getHeight() * sounds).reduced (4, 0), 3); }
        if (held[4] > 0.02f) { g.setColour (juce::Colours::white); g.fillRect (f.getX() + 4, f.getBottom() - f.getHeight() * held[4], f.getWidth() - 8, 1.5f); }
        g.setColour (col::bright); g.fillRoundedRectangle (f.getX() - 4, juce::jlimit (f.getY(), f.getBottom() - 6, y - 3), f.getWidth() + 8, 6, 3);
        g.setColour (soft); g.setFont (Fonts::mono (10)); g.drawText (db <= -47.9f ? juce::String ("Off") : (db > 0.05f ? "+" : "") + juce::String (db, 1), juce::Rectangle<float> (x + 3, (float) getHeight() - 17, (float) out - 3, 14), juce::Justification::centred, false);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.position.x >= (float) (getWidth() - out)) { drag = -1; if (master().expanded (8, 5).contains (e.position)) { ed.engine().checkpoint(); drag = 4; last = e.position.y; if (! e.mods.isShiftDown()) mouseDrag (e); } return; }
        const int i = (int) (e.position.x / w()); drag = -1; auto v = layers::read (ed.engine()); if (! juce::isPositiveAndBelow (i, (int) v.layers.size())) return; auto& ly = v.layers[(size_t) i];
        if (button (i, false).contains (e.position)) { ed.engine().checkpoint(); layers::setMuted (ly, ! layers::muted (ly)); ed.changed(); repaint(); return; }
        if (button (i, true).contains (e.position)) { ed.engine().checkpoint(); const bool on = ! layers::soloed (ly); if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) for (auto& l : v.layers) layers::setSoloed (l, false); layers::setSoloed (ly, on); ed.changed(); repaint(); return; }
        if (fader (i).expanded (6, 4).contains (e.position)) { ed.engine().checkpoint(); drag = i; last = e.position.y; if (! e.mods.isShiftDown()) mouseDrag (e); }
        else if (e.position.y < 20) ed.selectLayer (i);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag == 4) { const auto f = master(); const float p = e.mods.isShiftDown() ? place (volume().load()) - (e.position.y - last) / f.getHeight() * 0.15f : (f.getBottom() - e.position.y) / f.getHeight(); volume() = dbAt (juce::jlimit (0.0f, 1.0f, p)); last = e.position.y; ed.changed(); repaint(); return; }
        if (drag < 0 || drag >= ed.layerCount()) return; const Knob k { ed.layer (drag), L::pVLevel }; const auto f = fader (drag); k.setP (e.mods.isShiftDown() ? k.p() - (e.position.y - last) / f.getHeight() * 0.15f : (f.getBottom() - e.position.y) / f.getHeight()); last = e.position.y; ed.changed(); repaint(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (master().expanded (8, 5).contains (e.position)) { volume() = 0.0f; ed.changed(); repaint(); return; } const int i = (int) (e.position.x / w()); if (i < ed.layerCount() && fader (i).expanded (6, 4).contains (e.position)) { const Knob k { ed.layer (i), L::pVLevel }; k.set (0.0f); ed.changed(); repaint(); } }
    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative().toFloat(); if (p.x >= (float) (getWidth() - out)) return "Synsmith's volume. It stays as you set it when you change or roll the sound. Shift for fine, double-click for 0 dB"; const int i = (int) (p.x / w()); if (i >= ed.layerCount()) return {};
        return button (i, false).contains (p) ? "Mute" : button (i, true).contains (p) ? "Solo: hear it alone. Shift-click to solo more than one" : fader (i).expanded (6, 4).contains (p) ? "Level. Shift for fine, double-click for 0 dB" : p.y < 20 ? "Click to work on this layer" : "";
    }
private:
    SynsmithEditor& ed; juce::OwnedArray<Dial> pans; std::array<float, 5> held {}; int drag = -1; float last = 0;
};

/** Everything that belongs to the whole sound, on one page. */
class PlayPage : public Page
{
public:
    explicit PlayPage (SynsmithEditor& e) : Page (e), pad (e), mixer (e), across (e, P::pX, "Left, right"), up (e, P::pY, "Up, down"), blend (e, "blend"), macros (e, "macros"), filterTools (e, "mfilter"), filterLight (e, "A filter on the whole sound, with its own envelope"), filter (e), rhythm (e, true),
        parts { std::make_unique<Part> (e, Part::Dirt), std::make_unique<Part> (e, Part::Tape), std::make_unique<Part> (e, Part::Glue), std::make_unique<Part> (e, Part::Playing), std::make_unique<Part> (e, Part::Thick), std::make_unique<Part> (e, Part::Wide) }
    {
        auto& p = ed.engine().mods.play;
        follow.get = [&p] { return p.getChoice (P::pFollow); };
        follow.set = [this, &p] (int i) { ed.engine().checkpoint(); if (i == 1 && p.getBase (P::pCount) < 2) { pad.drawing = true; pad.repaint(); return; } p.set (P::pFollow, (float) i); ed.changed(); };
        follow.setTooltip ("Move the puck by hand, or let it follow a path you draw");
        draw.glyph = icons::pencil(); draw.onClick = [this] { pad.drawing = ! pad.drawing; pad.stroke.clear(); pad.repaint(); }; draw.setTooltip ("Draw the path the puck takes. Join it up and it goes round; leave it open and it goes there and back.");
        pad.onDrawn = [this] { draw.on = false; };
        filterLight.onChange = [this] { shades(); }; filter.onEdit = [this] { wake(); };
        type.setTooltip ("Which filter"); type.onClick = [this] { if (auto* m = section()) openFilterShelf (ed, { m, S::pFType }, wave, 470, [this] { shades(); }); };
        shape.setTooltip ("Filter envelopes, with pictures"); shape.onClick = [this] { envelopeShelf(); };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &pad, &across, &up, &blend, &macros, &follow, &draw, &filterTools, &filterLight, &filter, &type, &shape, &rhythm, &mixer }) addAndMakeVisible (c);
        for (auto& q : parts) addAndMakeVisible (*q);
    }
    S* section() { return layers::read (ed.engine()).section; }
    void wake() { if (filterLight.knob.ok() && ! filterLight.on()) filterLight.knob.set (1); shades(); }
    void shades() { for (auto* d : filterDials) { d->colour = filterLight.on() ? wave : soft.withAlpha (0.45f); d->repaint(); } filterLight.repaint(); if (auto* m = section()) type.setText (m->formatValue (S::pFType, m->getBase (S::pFType))); }
    void build() override
    {
        dials.clear(); filterDials.clear(); cells.clear();
        auto& p = ed.engine().mods.play;
        static const char* names[] { "Bright", "Bite", "Attack", "Tail", "Dirt", "Width", "Space", "Motion" };
        for (int i = 0; i < P::numMacros; ++i) { auto* d = dials.add (new Dial (ed, { &p, P::pMacro1 + i }, names[i], plain, 42, false)); d->tip = P::macroTip (i); addAndMakeVisible (d); }
        time = std::make_unique<Cell> (ed, Knob { &p, P::pTime }, "", plain); time->tip = "How long once round takes"; addAndMakeVisible (*time);
        if (auto* m = section())
        {
            filterLight.knob = { m, S::pFilterOn };
            for (auto& [q, n, tip] : std::initializer_list<std::tuple<int, const char*, const char*>> { { S::pFCut, "Cutoff", "" }, { S::pFRes, "Resonance", "" }, { S::pFEnv, "Envelope", "How far its envelope moves it. It starts again with every key" }, { S::pFKey, "Key follow", "The filter follows the last key you played" } }) { auto* d = filterDials.add (new Dial (ed, { m, q }, n, wave, 48)); d->tip = tip; d->onChange = [this] { wake(); }; addAndMakeVisible (d); }
            for (auto& [q, n] : std::initializer_list<std::pair<int, const char*>> { { S::pEAtk, "A" }, { S::pEDec, "D" }, { S::pESus, "S" }, { S::pERel, "R" } }) { auto* c = cells.add (new Cell (ed, { m, q }, n, wave.brighter (0.25f))); c->onChange = [this] { wake(); }; addAndMakeVisible (c); }
        }
        else filterLight.knob = {};
        mixer.build(); rhythm.build(); for (auto& q : parts) q->build();
        shades(); resized(); repaint();
    }
    void forget (rig::Node&) override { filterDials.clear(); cells.clear(); filterLight.knob = {}; mixer.forget(); rhythm.forget(); for (auto& q : parts) q->forget(); }
    void tick() override
    {
        pad.repaint(); mixer.repaint(); draw.on = pad.drawing; filter.repaint();
        if (++t % 2 == 0) { rhythm.tick(); for (auto& q : parts) q->repaint(); }
        if (t % 4 == 0) { across.words(); up.words(); across.repaint(); up.repaint(); follow.repaint(); draw.repaint(); if (time != nullptr) time->repaint(); for (auto* d : dials) d->repaint(); for (auto* c : cells) c->repaint(); shades(); for (auto& q : parts) q->tick(); }
    }
    juce::Rectangle<int> blendR() const { return { 14, 0, 372, 372 }; }
    juce::Rectangle<int> macroR() const { return { 396, 0, 372, 180 }; }
    juce::Rectangle<int> mixerR() const { return { 396, 190, 372, 182 }; }
    juce::Rectangle<int> filterR() const { return { 778, 0, 488, 372 }; }
    void paint (juce::Graphics& g) override
    {
        for (auto& r : { blendR(), macroR(), mixerR(), filterR(), juce::Rectangle<int> (14, 382, 560, 332) }) card (g, r.toFloat());
        label (g, "Blend", { 28, 11, 60, 32 }, 14, true, col::bright); label (g, "Macros", { 410, 11, 100, 32 }, 14, true, col::bright); label (g, "Filter", { 816, 11, 80, 32 }, 14, true, col::bright);
    }
    void resized() override
    {
        int r = 374; auto put = [&r] (juce::Component& c, int w) { c.setBounds (r - w, 11, w, 32); r -= w + 6; };
        put (blend, 56); if (time != nullptr) put (*time, 62); draw.text.clear(); put (draw, 34); put (follow, follow.wants (16));
        pad.setBounds (28, 52, 344, 232); across.setBounds (28, 292, 344, 32); up.setBounds (28, 328, 344, 32);
        r = 756; put (macros, 56); for (int i = 0; i < dials.size(); ++i) dials[i]->setBounds (402 + (i % 4) * 90, 44 + (i / 4) * 66, 90, 64); mixer.setBounds (400, 196, 364, 172);
        r = 1254; put (filterTools, 56); put (shape, shape.wants()); put (type, type.wants()); filterLight.setBounds (788, 14, 26, 26);
        filter.setBounds (792, 52, 460, 184);
        for (int i = 0; i < cells.size(); ++i) cells[i]->setBounds (792 + i * 116, 244, 112, 30);
        for (int i = 0; i < filterDials.size(); ++i) filterDials[i]->setBounds (792 + i * 116, 284, 112, 84);
        rhythm.setBounds (14, 382, 560, 332);
        for (int i = 0; i < 6; ++i) parts[i]->setBounds (584 + (i % 3) * 231, 382 + (i / 3) * 171, 220, 161);
    }
private:
    void envelopeShelf()
    {
        auto* m = section(); if (m == nullptr) return; Shelf::Kind k; auto all = std::make_shared<std::vector<library::Envelope>> (library::envelopes (true));
        k.title = "Filter envelopes"; k.hint = "Point at one to try it on the keys you're holding, click to keep it. Downward ones close the filter."; k.colour = wave; k.columns = 4; k.tileH = 100; k.putBack = putBackAs (ed, *m); k.diceKey = "mfilter";
        for (auto& e : *all) k.items.push_back ({ e.category, e.name, e.mine });
        auto put = [this, all] (int i) { if (auto* q = section()) { const auto& e = (*all)[(size_t) i]; q->set (S::pEAtk, e.a); q->set (S::pEDec, e.d); q->set (S::pESus, e.s); q->set (S::pERel, e.r); q->set (S::pFEnv, e.amount); q->set (S::pFilterOn, 1); q->touched(); } };
        k.tryOn = put; k.keep = [this, put] (int i) { put (i); shades(); }; k.draw = [all] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour c) { drawEnvelope (g, r, (*all)[(size_t) i], true, c); };
        ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfAt (470, 780));
    }
    Pad pad; Mixer mixer; Axis across, up; Tools blend, macros, filterTools; Light filterLight; MasterFilter filter; RhythmPanel rhythm; std::unique_ptr<Part> parts[6]; Choose follow { { "Hand", "Path" }, juce::Colour (0xffc79bf2) }; Press draw { "Draw" }, type { "", true }, shape { "Shape", true };
    std::unique_ptr<Cell> time; juce::OwnedArray<Dial> dials, filterDials; juce::OwnedArray<Cell> cells; int t = 0;
};

//==============================================================================
class ModulationPage : public Page
{
public:
    explicit ModulationPage (SynsmithEditor& e) : Page (e), all (e, "moves"), one (e, "mod:9"), big (*this)
    {
        for (int s : { 9, 10, 11, 12, 0, 1, 2, 6, 3, 4, 5 }) addAndMakeVisible (rows.add (new Row (*this, s, false)));
        for (int s : { 13, 14, 15, 16, 17, 18, 19 }) addAndMakeVisible (rows.add (new Row (*this, s, true)));
        add.onClick = [this] { targetMenu(); }; add.setTooltip ("Choose something for this to move (or drag it onto a knob on the Sound page)");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &all, &one, &big, &add }) addAndMakeVisible (c);
        view.setViewedComponent (&list, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (8); addAndMakeVisible (view);
        room.setTooltip ("Everything here dips this far each time Track A plays: a pad making room for a kick. It belongs to the track, so it stays when you change or roll the sound");
        back.setTooltip ("How long it takes to come back up"); addChildComponent (room); addChildComponent (back);
    }
    rig::Modulator& mod() { return ed.engine().mods.source (ed.selectedSource); }
    /** 0 Track A, 1 Track B, -1 something else. */
    int trackNow() const { return ed.selectedSource - M::firstTrack; }

    /** "Make room 12 dB": the whole sound dipping while Track A plays. Drag it. */
    struct Room : juce::Component, juce::SettableTooltipClient
    {
        Room (SynsmithEditor& e, juce::String n, std::atomic<float>& v, float lo, float hi, float mid, juce::String u) : ed (e), name (std::move (n)), value (v), range (lo, hi), unit (std::move (u)) { range.setSkewForCentre (mid); setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor); }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat(); card (g, r, 7, isMouseOver() ? chipOn : chip); const float v = value.load(); const auto c = ed.engine().mods.source (M::firstTrack).getColour();
            { juce::Graphics::ScopedSaveState ss (g); juce::Path p; p.addRoundedRectangle (r, 7); g.reduceClipRegion (p); g.setColour (c.withAlpha (0.22f)); g.fillRect (r.withWidth (r.getWidth() * range.convertTo0to1 (juce::jlimit (range.start, range.end, v)))); }
            label (g, name, r.reduced (12, 0), 12, true, col::text); label (g, v < 0.05f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " " + unit, r.reduced (12, 0), 12, false, soft, juce::Justification::centredRight);
        }
        void mouseDown (const juce::MouseEvent&) override { from = range.convertTo0to1 (juce::jlimit (range.start, range.end, value.load())); }
        void mouseDrag (const juce::MouseEvent& e) override { value = range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, from + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * (e.mods.isShiftDown() ? 0.0008f : 0.005f))); repaint(); }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); }
        SynsmithEditor& ed; juce::String name; std::atomic<float>& value; juce::NormalisableRange<float> range; juce::String unit; float from = 0;
    };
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
            g.setColour (col::text); g.setFont (Fonts::mono (11)); g.drawText ((r.amount > 0 ? "+" : "") + (std::abs (r.amount) < 0.1f ? juce::String (r.amount * 100, 1) : juce::String (juce::roundToInt (r.amount * 100))) + "%", juce::Rectangle<float> (t.getRight() + 6, 0, 56, (float) getHeight()), juce::Justification::centredRight);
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
        const int track = trackNow(); room.setVisible (track == 0); back.setVisible (track == 0);
        if (track >= 0) { auto* p = menus.add (new Press (hearsText (ed, track), true)); p->setTooltip ("Which track it listens to"); p->onClick = [this, p, track] { hearMenu (ed, p, track, [this] { build(); }); }; addAndMakeVisible (p); }
        for (int i = 0; i < m.numParams(); ++i)
        {
            const auto& s = m.getSpecs()[(size_t) i]; if ((s.id.startsWith ("s") || s.id.startsWith ("y")) && s.id.substring (1).containsOnly ("0123456789") && s.id.length() > 1) continue;
            if (s.id == "threshold" || s.id == "depth" || s.id == "polarity") continue;
            if (s.isChoice()) { auto* p = menus.add (new Press (word (i), true)); p->setTooltip (s.name); p->onClick = [this, i, p] { juce::PopupMenu menu; auto& q = mod(); const auto names = q.getChoiceNames (i); for (int k = 0; k < names.size(); ++k) menu.addItem (names[k], true, q.getChoice (i) == k, [this, i, k, p] { ed.engine().checkpoint(); mod().set (i, (float) k); mod().touched(); ed.changed(); p->text = word (i); resized(); repaint(); }); menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (p)); }; addAndMakeVisible (p); }
            else if (! s.toggle) { auto* c = knobs.add (new Cell (ed, { &m, i }, s.name, m.getColour())); addAndMakeVisible (c); }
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
        label (g, "Movements", { 28, 12, 200, 32 }, 14, true, col::bright); label (g, "From your playing", { 28, 532, 260, 20 }, 13, true, col::bright); label (g, "From other tracks", { 28, 634, 260, 20 }, 13, true, col::bright); label (g, "Drag any of these onto a knob.", { 28, 692, 280, 16 }, 12, false, soft);
        label (g, nameOf (mod()), { 338, 10, 120, 32 }, 14, true, mod().getColour()); label (g, nameOf (mod()) + " moves", { 338, 388, 300, 34 }, 14, true, col::bright);
        if (targets.isEmpty()) label (g, "Nothing yet. Add a target, or drag it onto a knob on the Sound page.", { 338, 440, 914, 60 }, 12, false, soft);
    }
    void resized() override
    {
        all.setBounds (242, 12, 58, 32); int y = 54, k = 0;
        for (auto* r : rows) { if (! r->compact) { r->setBounds (28, y, 272, 39); y += 43; } }
        int x = 28; y = 556; for (auto* r : rows) if (r->compact) { if (r->src == M::firstTrack) { x = 28; y = 656; } const int w = juce::roundToInt (widthOf (mod2 (r->src), 12, true)) + 24; if (x + w > 300) { x = 28; y += 36; } r->setBounds (x, y, w, 32); x += w + 6; ++k; }
        back.setBounds (1252 - add.wants() - 176, 389, 170, 32); room.setBounds (back.getX() - 196, 389, 190, 32);
        int r = 1252; one.setBounds (r - 58, 10, 58, 32); r -= 64;
        for (int i = menus.size(); --i >= 0;) { const int w = menus[i]->wants(); if (i == 0 && trackNow() >= 0) { menus[0]->setBounds (400, 10, w, 32); continue; } menus[i]->setBounds (r - w, 10, w, 32); r -= w + 6; }
        for (int i = knobs.size(); --i >= 0;) { const int w = juce::roundToInt (widthOf (knobs[i]->name, 12, true)) + 74; if (r - w < (trackNow() >= 0 ? menus[0]->getRight() + 8 : 440)) { knobs[i]->setVisible (false); continue; } knobs[i]->setVisible (true); knobs[i]->setBounds (r - w, 10, w, 32); r -= w + 6; }
        big.setBounds (324, 52, 942, 326); add.setBounds (1252 - add.wants(), 389, add.wants(), 32);
        view.setBounds (338, 430, 914, 272); list.setSize (view.getWidth() - 10, juce::jmax (view.getHeight(), targets.size() * 38)); for (int i = 0; i < targets.size(); ++i) targets[i]->setBounds (0, i * 38, list.getWidth(), 38);
    }
    juce::String mod2 (int s) { return nameOf (ed.engine().mods.source (s)); }
    void targetMenu()
    {
        juce::PopupMenu m; auto& e = ed.engine(); const auto v = layers::read (e);
        auto sub = [this] (rig::Block& b, const juce::String& id, const std::vector<std::pair<juce::String, std::vector<int>>>& groups) { juce::PopupMenu s; for (auto& [n, list2] : groups) { if (groups.size() > 1) s.addSectionHeader (n); for (int i : list2) if (Knob k { &b, i }; k.movable()) s.addItem (k.spec().name, [this, id, i] { ed.engine().checkpoint(); ed.engine().addModRoute (ed.selectedSource, id, i, 0.3f); ed.rebuild(); }); } return s; };
        for (int i = 0; i < (int) v.layers.size(); ++i) { auto* b = v.layers[(size_t) i].source; m.addSubMenu ("Layer " + juce::String (i + 1) + ", " + layerName (*b), sub (*b, b->id, b->panelGroups())); }
        { std::vector<int> p { P::pX, P::pY }; for (int i = 0; i < P::numMacros; ++i) p.push_back (P::pMacro1 + i); m.addSubMenu ("Blend and macros", sub (e.mods.play, "play", { { "", p } })); }
        if (v.section != nullptr) m.addSubMenu ("Master section", sub (*v.section, v.section->id, v.section->panelGroups()));
        auto effect = [&] (rig::Block* b, const juce::String& where) { std::vector<int> a; for (int i = 0; i < b->numParams(); ++i) a.push_back (i); m.addSubMenu (where + b->getName(), sub (*b, b->id, { { "", a } })); };
        for (int i = 0; i < (int) v.layers.size(); ++i) for (auto* f : v.layers[(size_t) i].fx) effect (f, "Layer " + juce::String (i + 1) + ", "); for (auto* f : v.master) effect (f, "Master, ");
        { juce::PopupMenu o; for (int s = 0; s < M::numSources; ++s) if (s != ed.selectedSource && s != 7 && s != 8) { auto& q = e.mods.source (s); std::vector<int> a; for (int i = 0; i < q.numParams(); ++i) if (! q.getSpecs()[(size_t) i].name.startsWith ("Point") && ! q.getSpecs()[(size_t) i].name.startsWith ("Step ")) a.push_back (i); o.addSubMenu (nameOf (q), sub (q, q.id, { { "", a } })); } m.addSubMenu ("Another movement", o); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&add));
    }
private:
    Room room { ed, "Make room", ed.engine().duckDb, 0.0f, 36.0f, 10.0f, "dB" }, back { ed, "Comes back", ed.engine().duckReleaseMs, 20.0f, 2000.0f, 200.0f, "ms" };
    Tools all, one; Big big; Press add { "Add a target", true }; juce::OwnedArray<Row> rows; juce::OwnedArray<Cell> knobs; juce::OwnedArray<Press> menus; juce::OwnedArray<Target> targets; juce::Viewport view; juce::Component list; int t = 0;
};
}
std::unique_ptr<Page> makePlayPage (SynsmithEditor& e) { return std::make_unique<PlayPage> (e); }
std::unique_ptr<Page> makeModulationPage (SynsmithEditor& e) { return std::make_unique<ModulationPage> (e); }
} // namespace ts::ui
