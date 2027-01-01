#include <numeric>
#include "Engine/Hold.h"
#include "SynsmithEditor.h"
#include "SynsmithDice.h"
#include "SynsmithMatch.h"

namespace ts
{
using namespace ui;
using L = rig::LayerBlock;

//==============================================================================
/** The four layers: name, what it is, dice and lock, level, and the range of frequencies it keeps. */
struct SynsmithEditor::Strip : juce::Component, juce::TooltipClient, juce::DragAndDropTarget, juce::FileDragAndDropTarget
{
    explicit Strip (SynsmithEditor& e) : ed (e) { for (int i = 0; i < 4; ++i) { auto* t = tools.add (new Tools (ed, "layer:" + juce::String (i), true)); addChildComponent (t); } }
    SynsmithEditor& ed;
    juce::OwnedArray<Tools> tools;
    std::array<float, 4> held {};
    int card0 = -1, part = 0; float lastX = 0;      // 1 level, 2 low, 3 high
    juce::Rectangle<float> slot (int i) const { return { 14.0f + (float) i * 315.5f, 10.0f, 305.5f, 79.0f }; }
    juce::Rectangle<float> bar (int i, bool range) const { const auto r = slot (i); return { r.getX() + 57, r.getY() + (range ? 53.0f : 35.0f), 152, range ? 14.0f : 8.0f }; }
    juce::Rectangle<float> led (int i) const { return juce::Rectangle<float> (26, 26).withCentre ({ slot (i).getX() + 18.5f, slot (i).getY() + 18.0f }); }
    /** Mute and solo. */
    juce::Rectangle<float> small (int i, bool solo) const { const auto r = slot (i); return { r.getRight() - (solo ? 82.0f : 105.0f), r.getY() + 8.0f, 20, 20 }; }
    int overLed = -1;
    void solo (int i, bool only) { auto v = layers::read (ed.engine()); if (! juce::isPositiveAndBelow (i, (int) v.layers.size())) return; ed.engine().checkpoint(); const bool on = ! layers::soloed (v.layers[(size_t) i]); if (only) for (auto& l : v.layers) layers::setSoloed (l, false); layers::setSoloed (v.layers[(size_t) i], on); ed.changed(); repaint(); }
    void toggle (int i) { auto v = layers::read (ed.engine()); if (! juce::isPositiveAndBelow (i, (int) v.layers.size())) return; ed.engine().checkpoint(); layers::setMuted (v.layers[(size_t) i], ! layers::muted (v.layers[(size_t) i])); ed.changed(); repaint(); }
    void mouseMove (const juce::MouseEvent& e) override { int o = -1; for (int i = 0; i < ed.layerCount(); ++i) if (led (i).contains (e.position) || small (i, false).contains (e.position) || small (i, true).contains (e.position)) o = led (i).contains (e.position) ? i : 10 + i; if (o != overLed) { overLed = o; setMouseCursor (o >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { overLed = -1; repaint(); }
    static float hzToP (float hz) { return std::log (juce::jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f); }
    static juce::String hz (float v) { return v >= 1000 ? juce::String (v / 1000, v < 10000 && std::abs (v / 1000 - std::round (v / 1000)) > 0.05f ? 1 : 0) + "k" : juce::String (juce::roundToInt (v)); }
    void refresh() { const int n = ed.layerCount(); for (int i = 0; i < 4; ++i) { tools[i]->setVisible (i < n); tools[i]->setBounds (slot (i).toNearestInt().withTrimmedLeft (305 - 56).withSize (52, 26).translated (0, 5)); } repaint(); }
    void paint (juce::Graphics& g) override
    {
        const auto v = layers::read (ed.engine()); const int n = (int) v.layers.size();
        for (int i = 0; i < n; ++i)
        {
            const auto& ly = v.layers[(size_t) i]; auto* b = ly.source; const bool on = i == ed.proc.selectedLayer, mute = layers::muted (ly), quiet = ! layers::heard (v, i), alone = layers::soloed (ly); const auto r = slot (i); const auto c = quiet ? col::dim : of (b);
            card (g, r, 10, on ? juce::Colour (0xff20262E) : col::card); g.setColour (on ? c : col::line2); g.drawRoundedRectangle (r.reduced (0.75f), 10, 1.5f);
            auto top = r.reduced (14, 8).removeFromTop (20).withTrimmedRight (94); {
                // the light: lit when the layer sounds, an empty ring when it is off. Click it.
                const auto l = juce::Rectangle<float> (9, 9).withCentre (led (i).getCentre());
                if (overLed == i) { g.setColour (of (b).withAlpha (0.28f)); g.fillEllipse (l.expanded (5)); }
                g.setColour (mute ? soft : quiet ? of (b).withAlpha (0.45f) : c); if (mute) g.drawEllipse (l.reduced (0.75f), 1.5f); else g.fillEllipse (l);
            } top.removeFromLeft (17);
            const auto name = juce::String (i + 1) + "  " + layerName (*b); label (g, name, top, 13, true, col::bright); top.removeFromLeft (juce::jmin (top.getWidth(), widthOf (name, 13, true) + 8)); if (top.getWidth() > 34) label (g, mute ? "Off" : b->isModel() ? "Model" : b->isSample() ? "Sample" : "Wave", top, 11, true, c);
            for (bool s : { false, true }) { const auto q = small (i, s); const bool lit = s ? alone : mute; card (g, q, 5, lit ? (s ? col::warn : juce::Colour (0xffE06C6C)) : chip); label (g, s ? "S" : "M", q, 11, true, lit ? juce::Colour (0xff14161A) : soft, juce::Justification::centred); }
            auto a = bar (i, false); label (g, "Level", { r.getX() + 14, a.getCentreY() - 8, 40, 16 }, 11, false, soft); g.setColour (well); g.fillRoundedRectangle (a, 4);
            // the slider, and over it what the layer is putting out, bright, with its peak held a moment
            const Knob lv { b, L::pVLevel }; g.setColour (c.withAlpha (0.38f)); g.fillRoundedRectangle (a.withWidth (juce::jmax (4.0f, a.getWidth() * lv.p())), 4);
            auto& pk = held[(size_t) i]; const float out = quiet ? 0.0f : meterOf (b->liveOut.load()); pk = juce::jmax (out, pk - 0.012f);
            if (out > 0.01f) { g.setColour (c.brighter (0.55f)); g.fillRoundedRectangle (a.withWidth (juce::jmax (3.0f, a.getWidth() * out)), 4); }
            if (pk > 0.02f) { g.setColour (juce::Colours::white); g.fillRect (a.getX() + a.getWidth() * pk - 2.0f, a.getY(), 2.0f, a.getHeight()); }
            g.setColour (col::bright); g.fillRoundedRectangle (a.getX() + juce::jlimit (0.0f, a.getWidth() - 4.0f, a.getWidth() * lv.p() - 2.0f), a.getY() - 3, 4, a.getHeight() + 6, 2);
            a = bar (i, true); label (g, "Range", { r.getX() + 14, a.getCentreY() - 8, 40, 16 }, 11, false, soft); g.setColour (well); g.fillRoundedRectangle (a, 4);
            const float lo = b->getBase (L::pLow), hi = b->getBase (L::pHigh), x0 = a.getX() + a.getWidth() * hzToP (lo), x1 = a.getX() + a.getWidth() * hzToP (hi); g.setColour (c.withAlpha (0.42f)); g.fillRect (x0, a.getY() + 3, x1 - x0, a.getHeight() - 6); g.setColour (col::bright); g.fillRoundedRectangle (x0, a.getY(), 4, a.getHeight(), 2); g.fillRoundedRectangle (x1 - 4, a.getY(), 4, a.getHeight(), 2);
            g.setColour (plain); g.setFont (Fonts::mono (11)); g.drawText (lv.text(), juce::Rectangle<float> (r.getRight() - 98, bar (i, false).getCentreY() - 8, 85, 16), juce::Justification::centredRight); g.drawText (lo < 21 && hi > 19900 ? "Full" : hz (lo) + "-" + hz (hi) + (hi < 1000 ? " Hz" : "Hz"), juce::Rectangle<float> (r.getRight() - 98, a.getCentreY() - 8, 85, 16), juce::Justification::centredRight);
        }
        if (n < 4) { const auto r = slot (n); const float dashes[] { 5, 5 }; juce::Path p, d; p.addRoundedRectangle (r.reduced (1), 10); juce::PathStrokeType (1.2f).createDashedStroke (d, p, dashes, 2); g.setColour (chipOn); g.fillPath (d); label (g, "Add a layer", r, 13, true, soft, juce::Justification::centred); }
    }
    // a sound dropped on a layer goes on it; on the empty place, it is a layer of its own
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("kssample:"); }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() > 0 && juce::File (f[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    int dropOn = -1; void over (int i) { if (i != dropOn) { dropOn = i <= ed.layerCount() ? i : -1; repaint(); } }
    void itemDragMove (const SourceDetails& d) override { over (at (d.localPosition.toFloat())); } void itemDragExit (const SourceDetails&) override { over (-1); }
    void fileDragMove (const juce::StringArray&, int x, int y) override { over (at ({ (float) x, (float) y })); } void fileDragExit (const juce::StringArray&) override { over (-1); }
    void itemDropped (const SourceDetails& d) override { drop (d.description.toString().fromFirstOccurrenceOf (":", false, false)); }
    void filesDropped (const juce::StringArray& f, int x, int y) override { over (at ({ (float) x, (float) y })); drop (f[0]); }
    void drop (const juce::String& path) { const int i = dropOn; over (-1); if (i < 0) return; juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SynsmithEditor> (&ed), i, path] { if (safe == nullptr) return; int k = i; if (k == safe->layerCount()) { safe->engine().checkpoint(); k = layers::addLayer (safe->engine()); } if (k >= 0) { safe->useSample (k, path); safe->selectLayer (k); } }); }
    void paintOverChildren (juce::Graphics& g) override { if (dropOn < 0 || dropOn > 3) return; const auto r = slot (dropOn); g.setColour (taped.withAlpha (0.16f)); g.fillRoundedRectangle (r, 10); g.setColour (taped); g.drawRoundedRectangle (r.reduced (1), 10, 2); }
    int at (juce::Point<float> p) const { for (int i = 0; i < 4; ++i) if (slot (i).contains (p)) return i; return -1; }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.position), n = ed.layerCount(); card0 = -1; part = 0; if (i < 0 || i > n) return;
        if (i == n) { ed.engine().checkpoint(); const int k = layers::addLayer (ed.engine()); ed.changed(); if (k >= 0) ed.selectLayer (k); return; }
        if (e.mods.isPopupMenu()) { menu (i); return; }
        if (led (i).contains (e.position) || small (i, false).expanded (1).contains (e.position)) { toggle (i); return; }
        if (small (i, true).expanded (1).contains (e.position)) { solo (i, ! e.mods.isShiftDown() && ! e.mods.isCommandDown()); return; }
        card0 = i; lastX = e.position.x; auto* b = ed.layer (i);
        if (bar (i, false).expanded (4, 5).contains (e.position)) { part = 1; ed.engine().checkpoint(); mouseDrag (e); }
        else if (const auto a = bar (i, true); a.expanded (6, 4).contains (e.position)) { const float p = (e.position.x - a.getX()) / a.getWidth(); part = std::abs (p - hzToP (b->getBase (L::pLow))) < std::abs (p - hzToP (b->getBase (L::pHigh))) ? 2 : 3; ed.engine().checkpoint(); }
        if (i != ed.proc.selectedLayer) ed.selectLayer (i);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (card0 < 0 || part == 0) return; auto* b = ed.layer (card0); if (b == nullptr) return;
        const auto a = bar (card0, part > 1); const float d = (e.position.x - lastX) / a.getWidth() * (e.mods.isShiftDown() ? 0.15f : 1.0f); lastX = e.position.x;
        if (part == 1) { const Knob k { b, L::pVLevel }; k.setP (e.mods.isShiftDown() ? k.p() + d : (e.position.x - a.getX()) / a.getWidth()); }
        else { const int p = part == 2 ? L::pLow : L::pHigh; b->set (p, b->getBase (p) * std::pow (1000.0f, d)); if (b->getBase (L::pLow) > b->getBase (L::pHigh) * 0.8f) b->set (p, part == 2 ? b->getBase (L::pHigh) * 0.8f : b->getBase (L::pLow) * 1.25f); b->touched(); }
        ed.changed(); repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int i = at (e.position); auto* b = i >= 0 && i < ed.layerCount() ? ed.layer (i) : nullptr; if (b == nullptr) return;
        if (led (i).contains (e.position) || small (i, false).expanded (1).contains (e.position) || small (i, true).expanded (1).contains (e.position)) return;
        if (bar (i, true).expanded (6, 4).contains (e.position)) { b->set (L::pLow, 20); b->set (L::pHigh, 20000); b->touched(); } else if (! bar (i, false).expanded (4, 5).contains (e.position)) ed.showPage (Sound); ed.changed(); repaint();
    }
    void menu (int i)
    {
        juce::PopupMenu m; auto v = layers::read (ed.engine()); auto& ly = v.layers[(size_t) i]; const bool mute = layers::muted (ly); juce::Component::SafePointer<SynsmithEditor> s (&ed);
        m.addItem (mute ? "Turn on" : "Turn off", [s, i, mute] { if (s != nullptr) { auto w = layers::read (s->engine()); if (i < (int) w.layers.size()) { s->engine().checkpoint(); layers::setMuted (w.layers[(size_t) i], ! mute); s->changed(); } } });
        m.addItem ("Copy", [s, i] { if (s != nullptr) if (auto* b = s->layer (i)) copied() = b->toState(); });
        m.addItem ("Paste over this", copied().isValid(), false, [s, i] { if (s != nullptr) if (auto* b = s->layer (i)) { s->engine().checkpoint(); auto c = copied().createCopy(); c.setProperty ("id", juce::String (b->id), nullptr); b->fromState (c); b->touched(); s->changed(); s->rebuild(); } });
        m.addSeparator(); m.addItem ("Remove this layer", v.layers.size() > 1, false, [s, i] { if (s != nullptr) { s->engine().checkpoint(); layers::removeLayer (s->engine(), i); s->changed(); s->selectLayer (juce::jmax (0, i - 1)); } });
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }
    static juce::ValueTree& copied() { static juce::ValueTree v; return v; }
    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative().toFloat(); const int i = at (p); if (i < 0) return {}; if (i >= ed.layerCount()) return i == ed.layerCount() ? "Another layer: up to four" : "";
        if (led (i).contains (p)) return layers::muted (layers::read (ed.engine()).layers[(size_t) i]) ? "This layer is off. Click to turn it on." : "Click to turn this layer off.";
        if (small (i, false).contains (p)) return "Mute this layer"; if (small (i, true).contains (p)) return "Solo: hear this layer alone. Shift-click to solo more than one";
        return bar (i, false).expanded (4, 5).contains (p) ? "How loud this layer is. The bright bar is what it is putting out" : bar (i, true).expanded (6, 4).contains (p) ? "The range of frequencies this layer keeps. Drag either end; double-click for all of it." : "Click to work on it, double-click to open it, right-click for copy, remove";
    }
};

//==============================================================================
SynsmithEditor::SynsmithEditor (SynsmithProcessor& p) : AudioProcessorEditor (p), proc (p), content (*this)
{
    static LookAndFeel look; setLookAndFeel (&look);
    addAndMakeVisible (content); content.setBounds (0, 0, W, H);
    for (auto* b : { &prev, &next, &name }) content.addAndMakeVisible (*b);
    prev.quiet = next.quiet = true; name.quiet = false;
    prev.onClick = [this] { step (-1); }; next.onClick = [this] { step (1); }; prev.setTooltip ("The sound before"); next.setTooltip ("The next sound"); name.setTooltip ("All the sounds, by kind"); 
    name.onClick = [this]
    {
        juce::PopupMenu m; const auto& all = library::patches();
        m.addItem ("Init: a plain saw, everything else at nothing", [this] { load (library::initSound()); }); m.addSeparator();
        for (auto& c : library::categories()) { juce::PopupMenu s; for (int i = 0; i < (int) all.size(); ++i) if (c == all[(size_t) i].category) s.addItem (all[(size_t) i].name, true, proc.sound->getIndex() == i, [this, i] { load (i); }); m.addSubMenu (c, s); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&name).withMinimumWidth (240));
    };
    static const char* names[] { "Browse", "Master", "Sound", "Modulation", "Effects" };
    for (int i = 0; i < numPages; ++i) { auto* t = tabs.add (new Tab (names[i])); t->onClick = [this, i] { showPage (i); }; content.addAndMakeVisible (t); }
    for (juce::Component* c : std::initializer_list<juce::Component*> { &tempo, &tap, &helpBtn }) content.addAndMakeVisible (*c);
    tap.setTooltip ("Tap the tempo, four times or more"); tap.onClick = [this]
    {
        const double now = juce::Time::getMillisecondCounterHiRes(); if (! taps.empty() && now - taps.back() > 2000.0) taps.clear(); taps.push_back (now); if (taps.size() > 8) taps.erase (taps.begin());
        if (taps.size() > 2 && ! proc.hasHostTempo()) { proc.setTempo (std::round (60000.0 * (double) (taps.size() - 1) / (taps.back() - taps.front()))); tempo.repaint(); }
    };
    helpBtn.lit = wave; helpBtn.on = SynsmithProcessor::tipsOn(); helpBtn.setTooltip ("Help like this when the mouse rests on something: on or off"); helpBtn.onClick = [this] { SynsmithProcessor::setTips (! SynsmithProcessor::tipsOn()); helpBtn.on = SynsmithProcessor::tipsOn(); helpBtn.repaint(); };
    everything = std::make_unique<Tools> (*this, "all"); content.addAndMakeVisible (*everything); content.addAndMakeVisible (matcher);
    content.addChildComponent (bestOf); bestOf.setTopLeftPosition (W - 10 - ui::BestOf::W, 50);
    bestOf.start = [this] (float a) { bestOf.job = syndice::jobOf (proc); return syndice::contest (proc, a); };
    bestOf.use = [this] (const rig::judge::Entry& e) { closeShelf(); syndice::put (proc, e); rebuild(); }; bestOf.hear = [this] { proc.tryOut (syndice::keysFor (proc), bestOf.job == rig::judge::Job::Hit ? 1.5 : 4.0); };
    strip = std::make_unique<Strip> (*this); content.addAndMakeVisible (*strip);
    pages[Browse] = makeBrowsePage (*this); pages[Play] = makePlayPage (*this); pages[Sound] = makeSoundPage (*this); pages[Modulation] = makeModulationPage (*this); pages[Effects] = makeEffectsPage (*this);
    for (auto& pg : pages) content.addChildComponent (*pg);
    content.addChildComponent (veil); veil.onClick = [this] { closeShelf(); };
    engine().mods.watching = true;
    setResizable (true, true);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / H);
    setResizeLimits (W * 6 / 10, H * 6 / 10, W * 2, H * 2);
    // as large as the screen comfortably takes
    float k = 0.9f;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) k = juce::jlimit (0.6f, 1.0f, juce::jmin ((float) d->userArea.getWidth() * 0.94f / W, (float) (d->userArea.getHeight() - 60) * 0.94f / H));
    setSize ((int) (W * k), (int) (H * k));
    setWantsKeyboardFocus (true);
    layers::ensureMaster (engine());
    rebuild(); showPage (Play);
    engine().addListener (this);
    startTimerHz (30);
}
SynsmithEditor::~SynsmithEditor() { shelf.reset(); engine().removeListener (this); engine().mods.watching = false; setLookAndFeel (nullptr); }

rig::LayerBlock* SynsmithEditor::layer (int i) { const auto v = layers::read (engine()); if (v.layers.empty()) return nullptr; return v.layers[(size_t) juce::jlimit (0, (int) v.layers.size() - 1, i < 0 ? proc.selectedLayer : i)].source; }
int SynsmithEditor::layerCount() { return (int) layers::read (engine()).layers.size(); }
void SynsmithEditor::selectLayer (int i) { closeShelf(); proc.selectedLayer = juce::jmax (0, i); rebuild(); }

juce::String SynsmithEditor::signature() const
{
    juce::String s; const auto v = layers::read (proc.engine);
    auto add = [&s] (const rig::Node* n) { s << n->id << ":" << juce::String::toHexString ((juce::pointer_sized_int) n) << ";"; };
    for (auto& l : v.layers) { add (l.source); s << (l.source->isModel() ? "m" : l.source->isSample() ? "s" : "w"); for (auto* f : l.fx) add (f); }
    for (auto* f : v.master) add (f);
    if (v.section != nullptr) add (v.section);
    for (auto& r : proc.engine.mods.routes) s << r.source << ">" << r.target << "." << r.param << ";";
    return s;
}
void SynsmithEditor::rebuild()
{
    sig = signature(); proc.selectedLayer = juce::jlimit (0, juce::jmax (0, layerCount() - 1), proc.selectedLayer);
    for (auto& pg : pages) pg->build();
    strip->refresh(); name.setText (proc.soundName()); content.repaint();
}
void SynsmithEditor::showPage (int i)
{
    closeShelf(); page = juce::jlimit (0, (int) numPages - 1, i);
    for (int k = 0; k < numPages; ++k) { pages[k]->setVisible (k == page); tabs[k]->quiet = k != page; tabs[k]->repaint(); }
    strip->setVisible (page != Browse); resized(); content.repaint();
    if (isShowing()) grabKeyboardFocus();
}
void SynsmithEditor::nodeWillBeDeleted (rig::Node& n) { stale = true; shelf.reset(); veil.setVisible (false); for (auto& pg : pages) { pg->forget (n); pg->setVisible (false); } }
void SynsmithEditor::timerCallback()
{
    if (stale || signature() != sig) { stale = false; rebuild(); for (int k = 0; k < numPages; ++k) pages[k]->setVisible (k == page); }
    if (std::abs (tempo.shown - proc.tempo()) > 0.01) tempo.repaint();
    pages[page]->tick(); if (strip->isVisible()) strip->repaint();
}

void SynsmithEditor::useSample (int i, const juce::String& path)
{
    auto* b = layer (i); if (b == nullptr) return; juce::String err;
    engine().checkpoint(); if (! b->useSample (path, err)) { b->touched(); juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Synsmith", err); }
    changed(); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SynsmithEditor> (this)] { if (safe != nullptr) safe->rebuild(); });
}
void SynsmithEditor::roll (const juce::String& key, float amount) { if (key == "all") { rollAll (amount); return; } juce::Random r; closeShelf(); syndice::roll (proc, key, r, amount); if (signature() != sig) rebuild(); repaint(); content.repaint(); }
void SynsmithEditor::rollAll (float amount) { if (isLocked ("all")) return; juce::Random r; closeShelf();
    // from the middle on it is a new sound: many are made, and the best few offered
    if (amount >= 0.45f && ui::BestOf::wanted()) { bestOf.go (amount); return; }
    syndice::rollAll (proc, r, amount); rebuild();
}
juce::String SynsmithEditor::matchName (const juce::String& to) const
{
    if (to == "self") return proc.matchSelf.getProperty ("name").toString();
    if (to.startsWith ("open:")) { if (auto* o = rig::kin::find (to.getTrailingIntValue())) return o->kinName(); return {}; }
    if (to.startsWith ("sound:")) return library::names()[to.getTrailingIntValue()];
    return to.fromFirstOccurrenceOf (":", false, false);
}
void SynsmithEditor::matchWith (const juce::String& to, float amount)
{
    match::Source s;
    if (to == "self") s = { matchName (to), proc.matchSelf };
    else if (to.startsWith ("open:")) { if (auto* o = rig::kin::find (to.getTrailingIntValue())) s = match::of (*o); }
    else if (to.startsWith ("sound:")) s = match::ofSound (engine(), to.getTrailingIntValue());
    else s = match::ofKept (to.fromFirstOccurrenceOf (":", false, false));
    juce::Random r; closeShelf();
    if (! match::make (proc, s, r, amount)) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Match", s.ok() ? "There is nothing to change here: every layer is locked, or the other sound is silent." : "That sound isn't there any more. Choose another from the arrow beside Match.");
    rebuild();
}
void SynsmithEditor::closePanels()
{
    closeShelf(); auto shut = [] (juce::Component* c) { if (c != nullptr) { c->setVisible (false); juce::MessageManager::callAsync ([c] { delete c; }); } }; shut (familyPanel.release()); shut (handPanel.release()); shut (objectPanel.release());
}
void SynsmithEditor::showHand (bool on) { closePanels(); if (! on) return; handPanel = std::make_unique<ui::HandPanel> (*this); handPanel->onClose = [this] { showHand (false); }; content.addAndMakeVisible (*handPanel); handPanel->setTopLeftPosition ((W - ui::HandPanel::W) / 2, 190); handPanel->toFront (false); }
void SynsmithEditor::showObject (bool on) { closePanels(); if (! on) return; objectPanel = std::make_unique<ui::ObjectPanel> (*this); objectPanel->onClose = [this] { showObject (false); }; content.addAndMakeVisible (*objectPanel); objectPanel->setTopLeftPosition (20, 190); objectPanel->toFront (false); }
void SynsmithEditor::showFamily (bool on)
{
    closePanels(); if (! on) return;
    familyPanel = std::make_unique<ui::FamilyPanel> (static_cast<rig::kin::Member&> (proc)); familyPanel->onClose = [this] { showFamily (false); }; familyPanel->onThisSound = [this] { showFamily (false); matcher.open(); };
    content.addAndMakeVisible (*familyPanel); familyPanel->setTopLeftPosition (1280 - 12 - ui::FamilyPanel::W, 52); familyPanel->toFront (false);
}
void SynsmithEditor::keepForMatching()
{
    auto* w = new juce::AlertWindow ("Keep this sound", "Any Synsmith can match it, in any project.", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.soundName()); w->addButton ("Keep", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<SynsmithEditor> s (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, s] (int k) { if (k == 1 && s != nullptr) rig::kin::keep (match::of (s->proc).state, w->getTextEditorContents ("name")); }), true);
}
void SynsmithEditor::load (int i) { closeShelf(); proc.loadSound (i); rebuild(); }
void SynsmithEditor::step (int d)
{
    auto list = proc.filtered(); if (list.empty()) { list.resize (library::patches().size()); std::iota (list.begin(), list.end(), 0); }
    const auto it = std::find (list.begin(), list.end(), proc.sound->getIndex()); int at = it == list.end() ? (d > 0 ? -1 : 0) : (int) (it - list.begin());
    load (list[(size_t) ((at + d + (int) list.size()) % (int) list.size())]);
}
bool SynsmithEditor::keyPressed (const juce::KeyPress& k)
{
    if (familyPanel != nullptr && k.getModifiers().isCommandDown()) return false;    // (a family is the song's to take back)
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { engine().undo(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0) || k == juce::KeyPress ('y', juce::ModifierKeys::commandModifier, 0)) { engine().redo(); return true; }
    if (k == juce::KeyPress ('h', 0, 0) || k == juce::KeyPress ('H', 0, 0)) return rig::HoldBlock::pressAll (engine().getRoot()) > 0;
    return false;
}

void SynsmithEditor::openShelf (std::unique_ptr<Shelf> s, juce::Rectangle<int> area) { closeShelf(); shelf = std::move (s); veil.setBounds (content.getLocalBounds()); veil.setVisible (true); veil.toFront (false); content.addAndMakeVisible (*shelf); shelf->setBounds (area.expanded (18)); shelf->toFront (true); }
void SynsmithEditor::closeShelf() { veil.setVisible (false); if (shelf != nullptr) { auto* s = shelf.release(); s->setVisible (false); juce::MessageManager::callAsync ([s] { delete s; }); } }

void SynsmithEditor::Content::paint (juce::Graphics& g)
{
    g.fillAll (col::bg); g.setColour (col::header); g.fillRect (0, 0, W, 54); g.setColour (col::line2); g.fillRect (0, 53, W, 1);
    g.setColour (col::bright); g.setFont (Fonts::wordmark (13.5f)); drawIcon (g, { 12, 13, 28, 28 }); g.setColour (col::bright); g.drawText ("SYNSMITH", 47, 0, 112, 53, juce::Justification::centredLeft);
    card (g, { 160, 9, 300, 36 }, 8, col::raised);
    // what the dice (and Match) go by
    const auto& f = ed.proc.filter; juce::String note ("Everything"), over ("Dice");
    if (ed.proc.diceFollowsFilter && ! f.isEmpty()) { juce::StringArray w; if (f.category.isNotEmpty()) w.add (f.category); w.addArray (f.tags); if (f.favourites) w.add ("favourites"); if (f.search.isNotEmpty()) w.add (f.search); note = w.joinIntoString (", "); }
    const float x = ed.tap.isVisible() ? 1006.0f : 966.0f, w = 1098.0f - x;
    label (g, over, { x, 12, w, 14 }, 10, true, soft, juce::Justification::centredRight); label (g, note, { x, 26, w, 16 }, 12, false, ed.proc.diceFollowsFilter && ! f.isEmpty() ? wave : col::text, juce::Justification::centredRight);
}
void SynsmithEditor::paint (juce::Graphics& g) { g.fillAll (col::bg); }
void SynsmithEditor::Tempo::paint (juce::Graphics& g)
{
    shown = ed.proc.tempo(); const bool host = ed.proc.hasHostTempo(); const auto r = getLocalBounds().toFloat();
    card (g, r, 6, isMouseOver() && ! host ? col::raised : well);
    g.setColour (host ? soft : col::bright); g.setFont (Fonts::mono (13)); g.drawText (juce::String (shown, std::abs (shown - std::round (shown)) < 0.05 ? 0 : 1), r.withTrimmedRight (34).withTrimmedLeft (6), juce::Justification::centredRight, false);
    label (g, "BPM", r.withTrimmedLeft (r.getWidth() - 30), 10, true, soft);
    setTooltip (host ? "The song's tempo" : "Tempo: drag up or down, or double-click and type. Rhythms, echoes and movements follow it");
    if (ed.tap.isVisible() == host) juce::MessageManager::callAsync ([s = juce::Component::SafePointer<SynsmithEditor> (&ed)] { if (s != nullptr) { s->resized(); s->content.repaint(); } });
}
void SynsmithEditor::Tempo::mouseDrag (const juce::MouseEvent& e) { if (ed.proc.hasHostTempo()) return; ed.proc.setTempo (e.mods.isShiftDown() ? start - e.getDistanceFromDragStartY() * 0.05 : std::round (start - e.getDistanceFromDragStartY() * 0.5)); repaint(); }
void SynsmithEditor::Tempo::mouseDoubleClick (const juce::MouseEvent&)
{
    if (ed.proc.hasHostTempo()) return;
    box = std::make_unique<juce::TextEditor>(); addAndMakeVisible (*box); box->setBounds (getLocalBounds()); box->setFont (Fonts::mono (13)); box->setJustification (juce::Justification::centred); box->setInputRestrictions (6, "0123456789."); box->setText (juce::String (ed.proc.tempo(), 1), false); box->selectAll(); box->grabKeyboardFocus();
    auto done = [this] (bool take) { if (box == nullptr) return; if (const double v = box->getText().getDoubleValue(); take && v > 0) ed.proc.setTempo (v); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Tempo> (this)] { if (safe != nullptr) { safe->box.reset(); safe->repaint(); } }); };
    box->onReturnKey = [done] { done (true); }; box->onEscapeKey = [done] { done (false); }; box->onFocusLost = [done] { done (true); };
}
void SynsmithEditor::parentHierarchyChanged()
{
    // the app on its own: our mark in the window's corner and on the taskbar
    if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
    {
        juce::Image im (juce::Image::ARGB, 64, 64, true); { juce::Graphics g (im); drawIcon (g, { 0, 0, 64, 64 }); }
        w->setIcon (im); if (auto* p = w->getPeer()) p->setIcon (im);
    }
}
void SynsmithEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H));
    const bool own = ! proc.hasHostTempo();
    prev.setBounds (162, 11, 32, 32); name.setBounds (196, 11, 228, 32); next.setBounds (426, 11, 32, 32);
    int w = 0; for (auto* t : tabs) w += t->wants() + 14; int x = 470; for (auto* t : tabs) { t->setBounds (x, 9, t->wants() + 10, 36); x += t->wants() + 14; }
    tempo.setBounds (850, 11, 80, 32); tap.setBounds (934, 11, 38, 32); helpBtn.setBounds (own ? 976 : 934, 13, 26, 28); matcher.setBounds (1106, 9, 84, 36);
    tap.setVisible (own);
    everything->setBounds (1194, 9, 72, 36);
    strip->setBounds (0, 54, W, 99);
    for (int k = 0; k < numPages; ++k) pages[k]->setBounds (0, k == Browse ? 54 : 153, W, k == Browse ? H - 54 : H - 153);
}

//==============================================================================
namespace ui
{
namespace
{
/** The sounds: kinds down the left, tags across the top, the sounds as cards, the one you're on to the right. */
class BrowsePage : public Page
{
public:
    explicit BrowsePage (SynsmithEditor& e) : Page (e), cards (*this)
    {
        search.setTextToShowWhenEmpty ("Search names, words, tags", soft); search.setFont (Fonts::ui (13)); search.setIndents (11, 9); search.setColour (juce::TextEditor::backgroundColourId, col::card); search.setColour (juce::TextEditor::outlineColourId, col::line2); search.setColour (juce::TextEditor::focusedOutlineColourId, wave);
        search.onTextChange = [this] { ed.proc.filter.search = search.getText().trim(); refill(); }; search.onEscapeKey = [this] { search.clear(); }; addAndMakeVisible (search);
        follow.onClick = [this] { ed.proc.diceFollowsFilter = ! ed.proc.diceFollowsFilter; refill(); }; follow.setTooltip ("On: every dice takes its parts from the sounds shown here, and the big one makes a new sound of this kind"); addAndMakeVisible (follow);
        clear.onClick = [this] { ed.proc.filter = {}; search.setText ({}, false); refill(); }; addAndMakeVisible (clear);
        blank.onClick = [this] { ed.load (library::initSound()); ed.showPage (SynsmithEditor::Sound); }; blank.setTooltip ("A plain saw wave with everything else at nothing"); addAndMakeVisible (blank);
        star.onClick = [this] { const juce::String n (ed.proc.sound->getCurrentChoiceName()); const bool on = ! SynsmithProcessor::favourites().contains (n); SynsmithProcessor::setFavourite (n, on); if (on) rig::judge::Taste::get().add (syndice::hear (ed.proc), syndice::jobOf (ed.proc), true, n); refill(); }; addAndMakeVisible (star);
        roll.on = true; roll.lit = wave; roll.setTooltip ("A new sound of this kind. The dice at the top right does the same, or less of it"); roll.onClick = [this] { ed.rollAll (0.75f); }; addAndMakeVisible (roll);
        view.setViewedComponent (&cards, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (8); addAndMakeVisible (view);
        refill();
    }
    void build() override { refill(); }
    void refill()
    {
        shown = ed.proc.filtered(); auto& f = ed.proc.filter; kinds.clear(); tagChips.clear();
        auto kind = [&] (const juce::String& t, int n, bool on, std::function<void()> fn) { auto* p = kinds.add (new Press (t + "   " + juce::String (n))); p->left = true; p->quiet = ! on; p->onClick = [this, fn] { fn(); later(); }; addAndMakeVisible (p); };
        kind ("All sounds", (int) library::patches().size(), f.category.isEmpty() && ! f.favourites, [this] { ed.proc.filter.category.clear(); ed.proc.filter.favourites = false; });
        kind ("Favourites", SynsmithProcessor::favourites().size(), f.favourites, [this] { ed.proc.filter.favourites = ! ed.proc.filter.favourites; ed.proc.filter.category.clear(); });
        for (auto& c : library::categories()) { int n = 0; for (auto& p : library::patches()) if (c == p.category) ++n; kind (c, n, f.category == c, [this, c] { ed.proc.filter.category = ed.proc.filter.category == c ? juce::String() : c; ed.proc.filter.favourites = false; }); }
        const auto was = f; static const juce::Colour lit[] { col::warn, juce::Colour (0xffF07F73), juce::Colour (0xff8FB4FF), taped, juce::Colour (0xffC9A0F0) }; int gi = 0;
        for (auto& grp : library::tagGroups())
        {
            for (auto& t : grp.tags)
            {
                auto* p = tagChips.add (new Press (t.substring (0, 1).toUpperCase() + t.substring (1))); p->on = f.tags.contains (t); p->lit = lit[gi % 5]; p->getProperties().set ("group", gi);
                // (what would leave nothing is dimmed: it can still be asked of the dice)
                bool any = p->on || t == "samples"; if (! any) { auto g = was; g.tags.add (t); for (int i = 0; i < (int) library::patches().size() && ! any; ++i) any = SynsmithProcessor::matches (i, g); } p->setAlpha (any ? 1.0f : 0.42f);
                if (t == "samples") p->setTooltip (rig::SoundFolder::get().count() > 0 ? "The dice puts your own sounds in at least one layer" : "The dice can use your own sounds: choose the folder they are in on the Sound page (Sample)"); else if (! any) p->setTooltip ("Nothing on the shelf has all of that. The dice can still try");
                p->onClick = [this, t] { auto& g = ed.proc.filter.tags; if (g.contains (t)) g.removeString (t); else g.add (t); later(); }; addAndMakeVisible (p);
            }
            ++gi;
        }
        follow.on = ed.proc.diceFollowsFilter; follow.lit = wave; clear.setVisible (! f.isEmpty());
        const bool fav = ed.proc.sound != nullptr && SynsmithProcessor::favourites().contains (ed.proc.sound->getCurrentChoiceName()); star.text = fav ? "A favourite" : "Make a favourite"; star.on = fav; star.lit = col::warn;
        resized(); repaint(); cards.repaint(); if (auto* p = getParentComponent()) p->repaint();
    }
    void later() { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<BrowsePage> (this)] { if (safe != nullptr) safe->refill(); }); }
    struct Cards : juce::Component
    {
        explicit Cards (BrowsePage& p) : page (p) {} BrowsePage& page; int hover = -1;
        juce::Rectangle<float> at (int i) const { const float w = ((float) getWidth() - 8) / 2; return { (float) (i % 2) * (w + 8), (float) (i / 2) * 70.0f, w, 62 }; }
        void paint (juce::Graphics& g) override
        {
            for (int i = 0; i < (int) page.shown.size(); ++i)
            {
                const auto r = at (i); if (! r.toNearestInt().intersects (g.getClipBounds())) continue; const int n = page.shown[(size_t) i]; const auto& p = library::patches()[(size_t) n]; const bool on = page.ed.proc.sound->getIndex() == n;
                card (g, r, 9, on ? juce::Colour (0xff20262E) : i == hover ? col::raised : col::card); if (on) { g.setColour (wave); g.drawRoundedRectangle (r.reduced (0.75f), 9, 1.5f); }
                auto q = r.reduced (14, 10); if (SynsmithProcessor::favourites().contains (p.name)) { g.setColour (col::warn); g.fillEllipse (q.getRight() - 7, q.getY() + 5, 7, 7); }
                label (g, p.name, q.removeFromTop (20), 14, true, col::bright); label (g, page.ed.proc.filter.category.isEmpty() && page.ed.proc.filter.tags.isEmpty() ? juce::String (p.category) : library::tagLine (n), q, 12, false, soft);
            }
            if (page.shown.empty()) label (g, "Nothing has all of that. Take a word off, or roll the dice: it works from what comes nearest.", getLocalBounds().toFloat().removeFromTop (120), 13, false, soft, juce::Justification::centred);
        }
        int hit (juce::Point<float> p) const { for (int i = 0; i < (int) page.shown.size(); ++i) if (at (i).contains (p)) return i; return -1; }
        void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; repaint(); } } void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override { if (const int h = hit (e.position); h >= 0) { const int n = page.shown[(size_t) h]; juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SynsmithEditor> (&page.ed), n] { if (safe != nullptr) safe->load (n); }); } }
        void mouseDoubleClick (const juce::MouseEvent&) override { page.ed.showPage (SynsmithEditor::Play); }
    };
    void paint (juce::Graphics& g) override
    {
        card (g, { 14, 12, 236, 800 }); card (g, { 930, 12, 336, 800 }); card (g, { 264, 56, 652, (float) tagsEnd - 56 });
        { int k = 0; for (auto& grp : library::tagGroups()) if (k < (int) rowAt.size()) label (g, grp.name, { 278, (float) rowAt[(size_t) k++], 74, 28 }, 12, true, col::bright); }
        const int i = ed.proc.sound != nullptr ? ed.proc.sound->getIndex() : 0; const auto& p = library::patches()[(size_t) i]; const bool made = ed.proc.soundName() != p.name; auto r = juce::Rectangle<float> (930, 12, 336, 800).reduced (20, 20);
        g.setColour (col::bright); g.setFont (Fonts::medium (21)); g.drawFittedText (made ? ed.proc.soundName() : juce::String (p.name), r.removeFromTop (30).toNearestInt(), juce::Justification::centredLeft, 1); label (g, made ? "New" : p.category, r.removeFromTop (22), 12, true, wave); r.removeFromTop (12);
        juce::AttributedString s; s.append (made ? "Made here, starting from " + juce::String (p.name) + "." : juce::String (p.description), Fonts::ui (14), col::text); s.setLineSpacing (4); juce::TextLayout t; t.createLayout (s, r.getWidth()); t.draw (g, r.removeFromTop (t.getHeight() + 4)); r.removeFromTop (18);
        for (int k = 0; k < ed.layerCount(); ++k) { auto* b = ed.layer (k); auto row = r.removeFromTop (58); const auto c = of (b); auto pic = row.removeFromLeft (104).reduced (0, 5); card (g, pic, 7, well);
            { juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (pic.toNearestInt()); if (b->isModel()) drawObject (g, pic.reduced (12, 9), b->modelSettings(), c, 0.17, 0.7f, true); else if (b->isSample()) { if (auto* t = b->recording()) { const int n = (int) t->top.size(); g.setColour (c.withAlpha (0.8f)); for (int x = 0; x < (int) pic.getWidth() - 16; ++x) { const auto k = (size_t) (x * n / juce::jmax (1, (int) pic.getWidth() - 16)); const float hh = juce::jmax (1.0f, (t->top[k] - t->bottom[k]) * pic.getHeight() * 0.42f); g.fillRect (pic.getX() + 8 + (float) x, pic.getCentreY() - hh / 2, 1.0f, hh); } } } else if (auto* w = b->wave()) for (int z = 0; z < 4; ++z) { const float* d = w->frame ((w->frames - 1) * z / 3); juce::Path q; for (int x = 0; x <= 50; ++x) { const juce::Point<float> v (pic.getX() + 9 + (float) z * 5 + (pic.getWidth() - 36) * (float) x / 50, pic.getBottom() - 14 - (float) z * 6 - (0.5f + 0.42f * d[juce::jmin (2047, x * 2048 / 50)]) * 24); if (x == 0) q.startNewSubPath (v); else q.lineTo (v); } g.setColour (c.withAlpha (0.95f - 0.2f * (float) z)); g.strokePath (q, juce::PathStrokeType (1.4f)); } }
            row.removeFromLeft (14); label (g, layerName (*b), row.removeFromTop (30).withTrimmedTop (10), 13, true, col::bright); label (g, b->isModel() ? "Model, " + b->formatValue (L::pExciter, b->getBase (L::pExciter)).toLowerCase() : b->isSample() ? "Sample" + (b->recording() != nullptr ? ", " + b->recording()->facts.about() : juce::String()) : juce::String ("Wave"), row.removeFromTop (18), 12, false, soft); }
        // what the words chosen ask of the dice
        r.removeFromTop (14); g.setColour (col::line2); g.fillRect (r.removeFromTop (1)); r.removeFromTop (14); label (g, "What the dice will do", r.removeFromTop (22), 14, true, col::bright); r.removeFromTop (6);
        auto say = [&] (const juce::String& head, const juce::String& text, juce::Colour c) { if (r.getBottom() > 690 && r.getY() > 640) return; if (head.isNotEmpty()) label (g, head, r.removeFromTop (18), 12, true, c); juce::AttributedString q; q.append (text, Fonts::ui (12), plain); q.setLineSpacing (3); t.createLayout (q, r.getWidth()); t.draw (g, r.removeFromTop (t.getHeight() + 9)); };
        const auto& f = ed.proc.filter; const auto plan = syndice::plan (ed.proc);
        if (! ed.proc.diceFollowsFilter) say ({}, "Anything at all: it isn't following your choices here.", soft);
        else { if (f.isEmpty()) say ({}, "Anything. Choose a kind or some words and it goes by them, each layer's effects too.", soft); else if (plan.empty()) say ({}, "A new sound made from parts of the ones shown here.", soft); for (auto& [word, does] : plan) say (word.substring (0, 1).toUpperCase() + word.substring (1), does, wave); if (f.tags.contains ("samples")) say ("Samples", rig::SoundFolder::get().count() > 0 ? "One of your own sounds in at least one layer." : "Your own sounds, once you choose their folder on the Sound page.", taped); }
    }
    void resized() override
    {
        int y = 24; for (auto* k : kinds) { k->setBounds (24, y, 216, 34); y += 38; }
        clear.setBounds (24, 764, 216, 34);
        search.setBounds (264, 12, 440, 36); follow.setBounds (714, 12, 202, 36);
        int x = 356, group = -1; y = 30; rowAt.clear();
        for (auto* c : tagChips) { const int w = c->wants() - 6, of = c->getProperties()["group"]; if (of != group) { group = of; x = 348; y += 34; rowAt.push_back (y); } else if (x + w > 910) { x = 348; y += 32; } c->setBounds (x, y, w, 28); x += w + 4; }
        tagsEnd = y + 36; view.setBounds (264, tagsEnd + 10, 652, 802 - tagsEnd); roll.setBounds (950, 716, 298, 34); cards.setSize (640, juce::jmax (view.getHeight(), ((int) shown.size() + 1) / 2 * 70)); star.setBounds (950, 758, 146, 34); blank.setBounds (1104, 758, 144, 34);
    }
private:
    juce::TextEditor search; Press follow { "Dice follow this" }, clear { "Clear the filter" }, blank { "Start from nothing" }, star, roll { "Roll a new one" }; juce::OwnedArray<Press> kinds, tagChips; std::vector<int> rowAt; int tagsEnd = 56; Cards cards; juce::Viewport view; std::vector<int> shown;
};
}
std::unique_ptr<Page> makeBrowsePage (SynsmithEditor& e) { return std::make_unique<BrowsePage> (e); }
}

void installSynsmithEditor() { SynsmithProcessor::editorFactory() = [] (SynsmithProcessor& k) -> juce::AudioProcessorEditor* { return new SynsmithEditor (k); }; }
} // namespace ts
