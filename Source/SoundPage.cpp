#include "MasterParts.h"

namespace ts::ui
{
namespace
{
using L = rig::LayerBlock;
constexpr float picH = 274.0f, picW = 402.0f;

float hzToY (float hz, float h) { return h - 10 - (h - 20) * std::log (juce::jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f); }
float yToHz (float y, float h) { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (h - 10 - y) / (h - 20))); }
float hzToX (float hz, float w) { return 10 + (w - 20) * std::log (juce::jlimit (20.0f, 20000.0f, hz) / 20.0f) / std::log (1000.0f); }
float xToHz (float x, float w) { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - 10) / (w - 20))); }

void dot (juce::Graphics& g, juce::Point<float> p, bool hot) { if (hot) { g.setColour (col::bright.withAlpha (0.22f)); g.fillEllipse (juce::Rectangle<float> (22, 22).withCentre (p)); } g.setColour (col::bright); g.fillEllipse (juce::Rectangle<float> (11, 11).withCentre (p)); }

/** A picture you can take hold of. */
class Picture : public juce::Component, public juce::TooltipClient
{
public:
    explicit Picture (SynsmithEditor& e) : ed (e) {}
    SynsmithEditor& ed;
    std::shared_ptr<const Portrait::Look> look;
    int held = -1, hover = -1;
    juce::String says;                       // what is being dragged, as a bubble
    juce::Point<float> last, grabbed;
    float moved = 0;

    virtual std::vector<juce::Point<float>> handles() = 0;
    virtual void drag (int handle, float dx, float dy, juce::Point<float> at) = 0;
    virtual juce::String reading (int handle) = 0;
    virtual juce::String help (int) { return {}; }

    int at (juce::Point<float> p)
    {
        int best = -1; float d = 15.0f; const auto h = handles();
        for (int i = 0; i < (int) h.size(); ++i) if (const float q = h[(size_t) i].getDistanceFrom (p); q < d) { d = q; best = i; }
        return best;
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.position); if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        held = at (e.position); last = grabbed = e.position; moved = 0;
        if (held >= 0) { ed.engine().checkpoint(); says = reading (held); }
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (held < 0) return;
        const float k = e.mods.isShiftDown() ? 0.1f : 1.0f;
        const auto d = (e.position - last) * k; last = e.position;
        drag (held, d.x, d.y, e.position);
        ed.changed();
        says = reading (held);
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { held = -1; says.clear(); repaint(); }
    juce::String getTooltip() override { return hover >= 0 ? help (hover) : juce::String(); }
    void bubble (juce::Graphics& g, juce::Point<float> p)
    {
        if (held < 0 || says.isEmpty()) return;
        const float w = widthOf (says, 12.0f, true) + widthOf ("Shift: fine", 12.0f, false) + 34;
        auto r = juce::Rectangle<float> (w, 27).withPosition (p.x + 16, p.y - 34).constrainedWithin (getLocalBounds().toFloat().reduced (4));
        card (g, r, 7.0f, chipOn);
        label (g, says, r.reduced (10, 0), 12.0f, true, col::bright);
        label (g, "Shift: fine", r.reduced (10, 0), 12.0f, false, plain, juce::Justification::centredRight);
    }
    /** Knob travel, a little at a time: long and short times are equally easy to reach. */
    static void nudge (L& b, int param, float by) { const Knob k { &b, param }; k.setP (k.p() + by); }
};

//------------------------------------------------------------------------------
class WavePicture : public Picture
{
public:
    using Picture::Picture;
    static constexpr int rowsN = 22;
    juce::Path terrain; const rig::Wavetable* drawn = nullptr;
    juce::Point<float> place (float frame, float t, float h) const { return { 14 + frame * 62 + (318 - frame * 34) * t, 222 - frame * 122 - h * (24 + 6 * frame) }; }
    void row (juce::Path& p, const rig::Wavetable& w, float f) const
    {
        const int fr = juce::roundToInt (f * (float) (w.frames - 1)); const float* d = w.frame (fr);
        for (int i = 0; i <= 160; ++i) { const auto q = place (f, (float) i / 160.0f, juce::jlimit (-1.4f, 1.4f, d[juce::jmin (2047, i * 2048 / 160)]) * std::pow (std::sin (3.1416f * juce::jlimit (0.004f, 0.996f, (float) i / 160.0f)), 0.25f)); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
    }
    static float tAt (int k) { return 0.09f + 0.27f * (float) k; }
    float frameOf (const L& b, int k) const { return juce::jlimit (0.0f, 1.0f, (b.getBase (L::pPos) + b.getBase (L::pPathA + k)) * 0.01f); }
    std::vector<juce::Point<float>> handles() override { std::vector<juce::Point<float>> h; if (auto* b = ed.layer()) for (int k = 0; k < 4; ++k) h.push_back (place (frameOf (*b, k), tAt (k), 0)); return h; }
    void drag (int k, float, float dy, juce::Point<float>) override
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        const float by = -dy / 122.0f * 100.0f;
        if (k == 0)
        {
            // the first dot is where every note begins: the position itself; the rest of the path stays put
            const float now = juce::jlimit (0.0f, 100.0f, b->getBase (L::pPos) + b->getBase (L::pPathA) + by);
            const float shift = now - b->getBase (L::pPos);
            for (int i = 1; i < 4; ++i) b->set (L::pPathA + i, b->getBase (L::pPathA + i) - shift);
            b->set (L::pPathA, 0); b->set (L::pPos, now);
        }
        else b->set (L::pPathA + k, juce::jlimit (-b->getBase (L::pPos), 100.0f - b->getBase (L::pPos), b->getBase (L::pPathA + k) + by));
        b->touched();
    }
    juce::String reading (int k) override { auto* b = ed.layer(); return b == nullptr ? juce::String() : (k == 0 ? "Starts at " : k == 3 ? "Ends at " : "Passes ") + juce::String (juce::roundToInt (frameOf (*b, k) * 100)) + "%"; }
    juce::String help (int) override { return "The path a note takes across the wave. Drag any dot up or down."; }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (well);
        auto* b = ed.layer(); if (b == nullptr) return;
        const auto* w = b->wave(); if (w == nullptr) return;
        if (w != drawn) { terrain.clear(); for (int i = 0; i < rowsN; ++i) row (terrain, *w, (float) i / (float) (rowsN - 1)); drawn = w; }
        g.setColour (wave.withAlpha (0.34f)); g.strokePath (terrain, juce::PathStrokeType (0.9f));
        const float now = b->liveTime.load() >= 0 ? b->livePos.load() : frameOf (*b, 0);
        juce::Path cur; row (cur, *w, now); g.setColour (wave.brighter (0.5f)); g.strokePath (cur, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved));
        const auto h = handles();
        juce::Path p; p.startNewSubPath (h[0]);
        for (int i = 0; i < 3; ++i)
        {
            const auto a = h[(size_t) juce::jmax (0, i - 1)], c = h[(size_t) i], d = h[(size_t) i + 1], e = h[(size_t) juce::jmin (3, i + 2)];
            p.cubicTo (c + (d - a) / 6.0f, d - (e - c) / 6.0f, d);
        }
        g.setColour (col::bright); g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved));
        for (int i = 0; i < 4; ++i) dot (g, h[(size_t) i], i == hover || i == held);
        label (g, "Note starts", { h[0].x - 26, juce::jmin (picH - 20.0f, h[0].y + 9), 80, 16 }, 11, false, soft);
        label (g, "Ends", { h[3].x - 20, h[3].y - 24, 40, 16 }, 11, false, soft, juce::Justification::centred);
        bubble (g, held >= 0 ? h[(size_t) held] : juce::Point<float>());
    }
};

class ObjectPicture : public Picture
{
public:
    using Picture::Picture;
    juce::Rectangle<float> body() const { return getLocalBounds().toFloat().withTrimmedBottom (62).withTrimmedTop (34).reduced (24, 0); }
    float x (float p) const { const auto b = body(); return b.getX() + b.getWidth() * p; }
    std::vector<juce::Point<float>> handles() override
    {
        auto* b = ed.layer(); if (b == nullptr) return {};
        const auto s = b->modelSettings();
        return { { x (b->getBase (L::pPlace) * 0.01f), body().getY() - 6 }, { x (b->getBase (L::pEarL) * 0.01f), body().getY() - 4 }, { x (b->getBase (L::pEarR) * 0.01f), body().getY() - 4 }, { 84 + (picW - 176) * b->getBase (L::pMorph) * 0.01f, picH - 28 } };
    }
    void drag (int k, float dx, float, juce::Point<float>) override
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        const int p[] { L::pPlace, L::pEarL, L::pEarR, L::pMorph };
        const float w = k == 3 ? picW - 176 : body().getWidth();
        b->set (p[k], b->getBase (p[k]) + dx / w * 100.0f); b->touched();
    }
    juce::String reading (int k) override
    {
        auto* b = ed.layer(); if (b == nullptr) return {};
        const int p[] { L::pPlace, L::pEarL, L::pEarR, L::pMorph };
        const auto v = juce::String (juce::roundToInt (b->getBase (p[k]))) + "%";
        return k == 0 ? b->formatValue (L::pExciter, b->getBase (L::pExciter)) + " at " + v : k == 1 ? "Left ear at " + v : k == 2 ? "Right ear at " + v : juce::String (rig::ModelVoice::ends (b->getChoice (L::pKind)).first) + " to " + rig::ModelVoice::ends (b->getChoice (L::pKind)).second + ", " + v;
    }
    juce::String help (int k) override { return k == 0 ? "Where it is struck, bowed or blown" : k == 3 ? "Between two objects: anywhere in the middle is neither" : "Where you are listening from"; }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (well);
        auto* b = ed.layer(); if (b == nullptr) return;
        auto s = b->modelSettings();
        const float ringing = juce::jmin (1.0f, b->liveOut.load() * 3.0f);
        drawObject (g, body(), s, model, juce::Time::getMillisecondCounterHiRes() * 0.001, ringing, false);
        const auto h = handles();
        // the tool
        const auto t = h[0]; const float bottom = body().getBottom() - 8;
        g.setColour (col::bright);
        switch (s.exciter)
        {
            case rig::ModelVoice::Bow: g.drawLine (t.x - 9, t.y, t.x + 17, bottom, 2.4f); g.drawLine (t.x + 1, t.y - 3, t.x + 27, bottom - 3, 2.4f); break;
            case rig::ModelVoice::Hammer: g.drawLine (t.x, t.y + 6, t.x + 22, t.y - 16, 2.4f); break;
            case rig::ModelVoice::Pick: { juce::Path p; p.addTriangle (t.x - 7, t.y - 2, t.x + 7, t.y - 2, t.x, t.y + 16); g.fillPath (p); break; }
            case rig::ModelVoice::Breath: for (int i = -1; i <= 1; ++i) { juce::Path p; p.startNewSubPath (t.x - 26, t.y + 12 + (float) i * 8); p.quadraticTo (t.x - 12, t.y + 4 + (float) i * 8, t.x + 4, t.y + 12 + (float) i * 8); g.strokePath (p, juce::PathStrokeType (2.0f)); } break;
            default: { juce::Path p; for (int i = 0; i <= 24; ++i) { const float a = (float) i / 24.0f; const juce::Point<float> q (t.x - 26 + 30 * a, t.y + 10 + 7 * std::sin (a * 19)); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } g.strokePath (p, juce::PathStrokeType (2.0f)); break; }
        }
        dot (g, t, hover == 0 || held == 0);
        label (g, b->formatValue (L::pExciter, b->getBase (L::pExciter)), h[1].x > t.x && h[1].x - t.x < 78 ? juce::Rectangle<float> (t.x - 62, t.y - 7, 50, 14) : juce::Rectangle<float> (t.x + 10, t.y - 14, 60, 14), 11, true, col::bright, h[1].x > t.x && h[1].x - t.x < 78 ? juce::Justification::centredRight : juce::Justification::centredLeft);
        for (int k = 1; k < 3; ++k)
        {
            const auto e = h[(size_t) k];
            g.setColour (well); g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre (e)); g.setColour (col::bright); g.drawEllipse (juce::Rectangle<float> (12, 12).withCentre (e), hover == k || held == k ? 3.4f : 2.4f);
            const float dashes[] { 3.0f, 4.0f }; g.drawDashedLine ({ e.x, e.y + 7, e.x, body().getCentreY() - 20 }, dashes, 2, 1.4f);
            label (g, k == 1 ? "Left ear" : "Right ear", { e.x - 40, e.y - 24, 80, 14 }, 11, true, col::bright, juce::Justification::centred);
        }
        const auto en = rig::ModelVoice::ends (b->getChoice (L::pKind));
        const float y = picH - 28;
        const bool own = b->own() != nullptr; label (g, own ? "As it is" : en.first, { 12, y - 9, 60, 18 }, 12, true, col::bright, juce::Justification::centredRight);
        label (g, own ? "In tune" : en.second, { picW - 82, y - 9, 74, 18 }, 12, true, col::bright);
        g.setColour (track); g.fillRoundedRectangle (84, y - 3, picW - 176, 6, 3);
        g.setColour (model); g.fillRoundedRectangle (84, y - 3, h[3].x - 84, 6, 3);
        g.setColour (col::bright); g.fillEllipse (juce::Rectangle<float> (hover == 3 || held == 3 ? 20.0f : 18.0f, hover == 3 || held == 3 ? 20.0f : 18.0f).withCentre (h[3]));
        bubble (g, held >= 0 ? h[(size_t) held] : juce::Point<float>());
    }
};

/** The recording: its shape, the part of it that plays, where notes begin in it, and its hits when it is cut into slices. */
class TapePicture : public Picture
{
public:
    using Picture::Picture;
    static constexpr float mid = 138, tall = 104;
    std::vector<juce::Point<float>> handles() override
    {
        auto* b = ed.layer(); if (b == nullptr || b->recording() == nullptr) return {};
        const auto [a, z] = b->region(); return { { picW * a, 14 }, { picW * z, 14 }, { picW * (a + (z - a) * b->getBase (L::pSPos) * 0.01f), picH - 14 } };
    }
    void drag (int k, float dx, float, juce::Point<float>) override
    {
        auto* b = ed.layer(); if (b == nullptr) return; const float by = dx / picW * 100.0f; const auto [a, z] = b->region();
        if (k == 0) b->set (L::pSStart, juce::jmin (b->getBase (L::pSEnd) - 0.3f, b->getBase (L::pSStart) + by));
        if (k == 1) b->set (L::pSEnd, juce::jmax (b->getBase (L::pSStart) + 0.3f, b->getBase (L::pSEnd) + by));
        if (k == 2) b->set (L::pSPos, b->getBase (L::pSPos) + by / juce::jmax (0.01f, z - a));
        b->touched();
    }
    juce::String reading (int k) override { auto* b = ed.layer(); if (b == nullptr || b->recording() == nullptr) return {}; const double s = b->recording()->facts.seconds, at = s * b->getBase (k == 0 ? L::pSStart : L::pSEnd) * 0.01; return k == 2 ? "Position " + juce::String (juce::roundToInt (b->getBase (L::pSPos))) + "%" : (k == 0 ? "Starts at " : "Ends at ") + juce::String (at, 2) + " s"; }
    juce::String help (int k) override { return k == 0 ? "Where the part that plays begins" : k == 1 ? "Where it ends" : "Where in it a note begins"; }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (well); auto* b = ed.layer(); if (b == nullptr) return; const auto* t = b->recording(); const auto all = getLocalBounds().toFloat();
        if (t == nullptr)
        {
            const bool lost = b->samplePath().isNotEmpty(); auto r = all.withTrimmedTop (104);
            label (g, lost ? "Can't find " + b->sampleName() : "No sample yet", r.removeFromTop (24), 15, true, lost ? col::warn : col::bright, juce::Justification::centred);
            label (g, lost ? "It has moved or its drive isn't connected." : "Choose one of your sounds below,", r.removeFromTop (20), 12, false, soft, juce::Justification::centred); label (g, lost ? "Choose the folder it is in below and it comes back." : "or drop a sound file here.", r.removeFromTop (20), 12, false, soft, juce::Justification::centred);
            return;
        }
        const auto h = handles(); const int mode = b->getChoice (L::pSMode); const int n = (int) t->top.size();
        juce::Path p; for (int i = 0; i < n; ++i) { const juce::Point<float> q (picW * (float) i / (float) (n - 1), mid - tall * t->top[(size_t) i]); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } for (int i = n; --i >= 0;) p.lineTo (picW * (float) i / (float) (n - 1), mid - tall * t->bottom[(size_t) i]); p.closeSubPath();
        g.setColour (taped.withAlpha (0.16f)); g.fillPath (p);
        const auto in = juce::Rectangle<float> (h[0].x, 0, h[1].x - h[0].x, picH);
        { juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (in.getSmallestIntegerContainer()); g.setColour (taped.withAlpha (0.045f)); g.fillRect (in); g.setColour (taped.withAlpha (0.42f)); g.fillPath (p); g.setColour (taped); g.strokePath (p, juce::PathStrokeType (0.8f)); }
        const double total = t->data.getNumSamples();
        if (mode == L::Slices) for (int s : t->facts.slices) { const float x = picW * (float) (s / total); if (x < in.getX() - 1 || x > in.getRight()) continue; g.setColour (col::bright.withAlpha (0.5f)); g.fillRect (x, 30.0f, 1.0f, picH - 60); }
        const juce::Colour grain (0xffC9A0F0);
        if (mode == L::Grains || mode == L::Stretched)
        {
            // where the grains come from now
            const bool on = b->liveTime.load() >= 0; const float at = on ? b->livePos.load() * picW : h[2].x, w = juce::jmax (3.0f, picW * (float) (b->getBase (L::pSGrain) * 0.001 / t->facts.seconds)) + (mode == L::Grains ? in.getWidth() * 0.7f * b->getBase (L::pSScatter) * 0.01f : 0.0f);
            g.setColour (grain.withAlpha (0.2f)); g.fillRect (juce::Rectangle<float> (w, picH).withCentre ({ at, picH / 2 }).getIntersection (all)); g.setColour (grain); g.fillRect (at - 0.75f, 0.0f, 1.5f, picH);
        }
        else if (b->liveTime.load() >= 0) { g.setColour (col::bright.withAlpha (0.7f)); g.fillRect (b->livePos.load() * picW - 0.6f, 0.0f, 1.2f, picH); }
        g.setColour (col::bright); for (int k : { 0, 1 }) { g.fillRect (h[(size_t) k].x - 1.0f, 0.0f, 2.0f, picH); g.fillRoundedRectangle (juce::Rectangle<float> (hover == k || held == k ? 12.0f : 9.0f, 24).withCentre (h[(size_t) k]), 3); }
        { juce::Path q; const auto a = h[2]; const float z = hover == 2 || held == 2 ? 8.0f : 6.5f; q.addTriangle (a.x - z, a.y + z, a.x + z, a.y + z, a.x, a.y - z); g.setColour (grain); g.fillPath (q); }
        const auto about = t->facts.about() + (mode == L::Slices ? ", " + juce::String ((int) t->facts.slices.size()) + " slices from C1" : juce::String()); const float w = widthOf (about, 11, false) + 14; const bool right = h[2].x < picW / 2;
        const auto a = juce::Rectangle<float> (w, 20).withPosition (right ? picW - w - 8 : 8, picH - 26); card (g, a, 5, well.withAlpha (0.8f)); label (g, about, a, 11, false, plain, juce::Justification::centred);
        bubble (g, held >= 0 ? h[(size_t) held] : juce::Point<float>());
    }
};

/** Your sounds, along the bottom: by kind, with a search; click one to put it on the layer, or drag it onto any of them. */
class SoundsStrip : public juce::Component
{
public:
    explicit SoundsStrip (SynsmithEditor& e) : ed (e), cards (*this)
    {
        search.setTextToShowWhenEmpty ("Search", soft); search.setFont (Fonts::ui (12.5f)); search.setIndents (9, 7); search.setColour (juce::TextEditor::backgroundColourId, well); search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack); search.setColour (juce::TextEditor::focusedOutlineColourId, taped);
        search.onTextChange = [this] { refill(); }; search.onEscapeKey = [this] { search.clear(); }; addAndMakeVisible (search);
        for (int i = 0; i < rig::RecordingFacts::numKinds; ++i) { auto* k = kinds.add (new Press (rig::RecordingFacts::kindNames()[i])); k->lit = taped; k->onClick = [this, i] { kind() = kind() == i ? -1 : i; refill(); }; addAndMakeVisible (k); }
        suits.lit = taped; suits.setTooltip ("Only those whose note is in this layer's neighbourhood: its own, a fourth or a fifth away, or with no note at all"); suits.onClick = [this] { suits.on = ! suits.on; refill(); }; addAndMakeVisible (suits);
        choose.onClick = [this] { pickFolder(); }; choose.setTooltip ("The folder your sounds are in, with everything inside it. They stay where they are, on this computer"); addAndMakeVisible (choose);
        view.setViewedComponent (&cards, false); view.setScrollBarsShown (false, true); view.setScrollBarThickness (7); addAndMakeVisible (view);
        rig::SoundFolder::get().rescan(); refill();
    }
    SynsmithEditor& ed;
    static int& kind() { static int k = -1; return k; }
    std::vector<rig::SoundFolder::Entry> all, shown;
    int turn = -1;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextEditor search; juce::OwnedArray<Press> kinds; Press suits { "Fits this" }, choose { "Choose a folder" };

    struct Cards : juce::Component, juce::SettableTooltipClient
    {
        explicit Cards (SoundsStrip& s) : strip (s) {} SoundsStrip& strip; int hover = -1; static constexpr float w = 152;
        juce::Rectangle<float> at (int i) const { return { (float) i * (w + 7), 0, w, 84 }; }
        void paint (juce::Graphics& g) override
        {
            const auto clip = g.getClipBounds().toFloat(); auto* b = strip.ed.layer(); const auto now = b != nullptr && b->isSample() ? b->samplePath() : juce::String();
            for (int i = juce::jmax (0, (int) (clip.getX() / (w + 7))); i < (int) strip.shown.size() && at (i).getX() < clip.getRight(); ++i)
            {
                const auto r = at (i); const auto& e = strip.shown[(size_t) i]; const bool on = e.path == now; card (g, r, 8, i == hover ? col::raised : well); if (on) { g.setColour (taped); g.drawRoundedRectangle (r.reduced (0.75f), 8, 1.5f); }
                const auto pic = r.reduced (9, 0).withTrimmedTop (7).withHeight (34); const int n = (int) e.facts.peaks.size(); g.setColour (taped.withAlpha (on ? 1.0f : 0.7f));
                for (int k = 0; k < n; ++k) { const float h = juce::jmax (1.0f, pic.getHeight() * e.facts.peaks[(size_t) k]); g.fillRect (pic.getX() + pic.getWidth() * (float) k / (float) n, pic.getCentreY() - h / 2, juce::jmax (1.0f, pic.getWidth() / (float) n - 0.35f), h); }
                g.setColour (on ? col::bright : col::text); g.setFont (Fonts::ui (11.5f, true)); g.drawText (e.name, juce::Rectangle<float> (r.getX() + 9, r.getY() + 45, w - 18, 16), juce::Justification::centredLeft, true); label (g, e.facts.about(), { r.getX() + 9, r.getY() + 62, w - 18, 14 }, 11, false, soft);
            }
        }
        int hit (juce::Point<float> p) const { const int i = (int) (p.x / (w + 7)); return i >= 0 && i < (int) strip.shown.size() && at (i).contains (p) ? i : -1; }
        void mouseMove (const juce::MouseEvent& e) override { if (const int h = hit (e.position); h != hover) { hover = h; setTooltip (h >= 0 ? strip.shown[(size_t) h].name + "\nClick to put it on this layer, or drag it onto another" : juce::String()); repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasDraggedSinceMouseDown()) return; if (const int h = hit (e.position); h >= 0) strip.ed.useSample (strip.ed.proc.selectedLayer, strip.shown[(size_t) h].path); }
        void mouseDrag (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() < 6 || strip.ed.isDragAndDropActive()) return; const int h = hit (e.getMouseDownPosition().toFloat()); if (h < 0) return; strip.ed.startDragging ("kssample:" + strip.shown[(size_t) h].path, this, juce::ScaledImage (createComponentSnapshot (at (h).toNearestInt())), false); }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w2) override { if (auto* v = findParentComponentOfClass<juce::Viewport>()) v->setViewPosition (juce::jmax (0, v->getViewPositionX() - juce::roundToInt ((std::abs (w2.deltaX) > std::abs (w2.deltaY) ? w2.deltaX : w2.deltaY) * 420)), 0); juce::ignoreUnused (e); }
    } cards;
    juce::Viewport view;

    void pickFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("The folder your sounds are in", rig::SoundFolder::get().folder());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe = juce::Component::SafePointer<SoundsStrip> (this)] (const juce::FileChooser& f) { if (safe != nullptr && f.getResult().isDirectory()) { rig::SoundFolder::get().choose (f.getResult()); safe->turn = -1; } });
    }
    void refill()
    {
        auto& f = rig::SoundFolder::get(); if (turn != f.turn()) { turn = f.turn(); all = f.all(); }
        shown.clear(); const auto q = search.getText().trim(); auto* b = ed.layer(); const float mine = b != nullptr && b->recording() != nullptr ? b->recording()->facts.root : -1.0f;
        for (auto& e : all)
        {
            if (kind() >= 0 && e.facts.kind != kind()) continue;
            bool ok = true; for (auto& w : juce::StringArray::fromTokens (q, " ", "")) if (w.isNotEmpty() && ! (e.name + " " + e.facts.about()).containsIgnoreCase (w)) ok = false;
            if (suits.on && mine >= 0 && e.facts.root >= 0) { const int d = (((juce::roundToInt (e.facts.root) - juce::roundToInt (mine)) % 12) + 12) % 12; if (d != 0 && d != 5 && d != 7) ok = false; }
            if (ok) shown.push_back (e);
        }
        for (int i = 0; i < kinds.size(); ++i) { kinds[i]->on = kind() == i; kinds[i]->setVisible (! all.empty()); kinds[i]->repaint(); }
        search.setVisible (! all.empty()); suits.setVisible (! all.empty()); view.setVisible (! all.empty()); choose.text = f.folder() == juce::File() ? "Choose a folder" : "Folder";
        cards.setSize (juce::jmax (view.getWidth(), (int) ((float) shown.size() * (Cards::w + 7))), 84); resized(); repaint(); cards.repaint();
    }
    void tick() { auto& f = rig::SoundFolder::get(); if (turn != f.turn()) refill(); if (f.busy()) repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto& f = rig::SoundFolder::get(); g.setColour (taped); g.fillEllipse (18, 21, 8, 8); label (g, "Your sounds", { 34, 11, 100, 28 }, 14, true, col::bright);
        if (f.busy()) { const juce::Rectangle<float> r (34, 38, 80, 3); g.setColour (well); g.fillRoundedRectangle (r, 1.5f); g.setColour (taped); g.fillRoundedRectangle (r.withWidth (juce::jmax (3.0f, 80 * f.progress())), 1.5f); }
        if (all.empty()) { const juce::Rectangle<float> r (0, 56, (float) getWidth(), 20); label (g, f.busy() ? "Listening to them..." : f.folder() == juce::File() ? "Choose the folder your loops, hits and sounds are in. Synsmith listens to each one and sorts them by kind, tempo and key." : "No sounds in that folder.", r, 13, false, col::text, juce::Justification::centred); label (g, "They stay where they are, on this computer. Nothing is copied or sent.", r.translated (0, 22), 12, false, soft, juce::Justification::centred); }
        else if (shown.empty()) label (g, "None of those.", { 0, 66, (float) getWidth(), 20 }, 13, false, soft, juce::Justification::centred);
    }
    void resized() override
    {
        int x = getWidth() - 14; auto put = [&] (juce::Component& c, int w) { x -= w; c.setBounds (x, 11, w, 28); x -= 6; };
        put (choose, choose.wants()); put (suits, suits.wants()); for (int i = kinds.size(); --i >= 0;) put (*kinds[i], kinds[i]->wants());
        search.setBounds (juce::jmax (136, x - 190), 11, juce::jmin (190, x - 136), 28); view.setBounds (14, 47, getWidth() - 28, 92);
    }
};

//------------------------------------------------------------------------------
/** What both envelope pictures share: time across, the key coming up, a playhead. */
class TimePicture : public Picture
{
public:
    using Picture::Picture;
    std::pair<double, double> when { 1.0, 2.0 };
    void settle() { if (held < 0) if (auto* b = ed.layer()) when = Portrait::span (*b); }   // the scale holds still while you drag
    float x (double t) const { return (float) (t / when.second) * picW; }
    void mouseUp (const juce::MouseEvent& e) override { Picture::mouseUp (e); settle(); }
    static double stage (double t, double a, double d, double s, double r, double off)
    {
        auto on = [&] (double q) { return q < a ? q / juce::jmax (1.0e-4, a) : s + (1 - s) * std::exp (-4.6 * (q - a) / juce::jmax (1.0e-4, d)); };
        return t < off ? on (t) : on (off) * std::exp (-4.6 * (t - off) / juce::jmax (1.0e-4, r));
    }
    void keyUp (juce::Graphics& g)
    {
        const float dashes[] { 3.0f, 4.0f }; g.setColour (col::bright.withAlpha (0.28f)); g.drawDashedLine ({ x (when.first), 0, x (when.first), picH }, dashes, 2, 1.0f);
        label (g, "Key up", { x (when.first) + 6, 4, 60, 15 }, 11, false, soft);
    }
    void playhead (juce::Graphics& g)
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        const float t = b->liveTime.load(), rel = b->liveRelease.load();
        if (t < 0) return;
        const double at = rel < 0 ? juce::jmin ((double) t, when.first) : when.first + (t - rel);
        if (at <= when.second) { g.setColour (col::bright.withAlpha (0.45f)); g.fillRect (x (at) - 0.5f, 0.0f, 1.2f, picH); }
    }
    static void letters (juce::Graphics& g, const std::vector<juce::Point<float>>& h, int hov, int held, const char* names, int from = 0)
    {
        for (int i = from; i < (int) h.size() && names[i - from] != 0; ++i)
        {
            dot (g, h[(size_t) i], i == hov || i == held);
            const bool first = i - from == 0;
            label (g, juce::String::charToString (names[i - from]), { h[(size_t) i].x + (first ? 8.0f : -10.0f), h[(size_t) i].y + (h[(size_t) i].y < 44 ? 9.0f : first ? -20.0f : -26.0f), 20, 16 }, 12, true, col::bright, first ? juce::Justification::centredLeft : juce::Justification::centred);
        }
    }
};

class LoudPicture : public TimePicture
{
public:
    using TimePicture::TimePicture;
    static constexpr float mid = 150, tall = 106;
    struct E { double a, d, s, r; };
    E env (const L& b) const { return { b.getBase (L::pAAtk) * 0.001, b.getBase (L::pADec) * 0.001, b.getBase (L::pASus) * 0.01, b.getBase (L::pARel) * 0.001 }; }
    float y (double v) const { return mid - tall * (float) v; }
    std::vector<juce::Point<float>> handles() override
    {
        auto* b = ed.layer(); if (b == nullptr) return {};
        const auto e = env (*b); const double off = when.first, d = juce::jmin (off - 0.02 * when.second, e.a + e.d * 0.7);
        return { { juce::jmin (picW - 8, x (e.a) + 3.0f), y (1) }, { juce::jmax (x (e.a) + 31, x (d)), y (stage (d, e.a, e.d, e.s, e.r, off)) }, { x (off), y (stage (off, e.a, e.d, e.s, e.r, off)) }, { juce::jmin (picW - 9, x (off + e.r * 0.9)), y (0) } };
    }
    void drag (int k, float dx, float dy, juce::Point<float>) override
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        if (k == 0) nudge (*b, L::pAAtk, dx / 330.0f);
        if (k == 1) { nudge (*b, L::pADec, dx / 330.0f); b->set (L::pASus, b->getBase (L::pASus) - dy / tall * 100.0f); }
        if (k == 2) b->set (L::pASus, b->getBase (L::pASus) - dy / tall * 100.0f);
        if (k == 3) nudge (*b, L::pARel, dx / 330.0f);
        b->touched();
    }
    juce::String reading (int k) override
    {
        auto* b = ed.layer(); if (b == nullptr) return {};
        auto t = [&] (int p) { return b->formatValue (p, b->getBase (p)); };
        return k == 0 ? "Attack " + t (L::pAAtk) : k == 1 ? "Decay " + t (L::pADec) + ", to " + t (L::pASus) : k == 2 ? "Sustain " + t (L::pASus) : "Release " + t (L::pARel);
    }
    juce::String help (int k) override { static const char* t[] { "Attack: drag left and right, down to 0.1 ms", "Decay left and right, sustain up and down", "Sustain: up and down", "Release: left and right" }; return t[k]; }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (well);
        auto* b = ed.layer(); if (b == nullptr) return;
        const auto c = of (b); const auto e = env (*b);
        if (look != nullptr)
        {
            // drawn to its own span, laid over this one
            juce::Path p; const float k = (float) (look->total / when.second);
            const int n = (int) look->top.size();
            for (int i = 0; i < n; ++i) { const juce::Point<float> q ((float) i / (float) n * picW * k, mid - look->top[(size_t) i] * tall * 0.94f); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
            for (int i = n; --i >= 0;) p.lineTo ((float) i / (float) n * picW * k, mid - look->bottom[(size_t) i] * tall * 0.94f);
            p.closeSubPath();
            g.setColour (c.withAlpha (0.42f)); g.fillPath (p); g.setColour (c.withAlpha (0.7f)); g.strokePath (p, juce::PathStrokeType (0.8f));
        }
        keyUp (g); playhead (g);
        juce::Path line;
        for (int i = 0; i <= 402; ++i) { const double t = i / 402.0 * when.second; const float v = y (stage (t, e.a, e.d, e.s, e.r, when.first)); if (i == 0) line.startNewSubPath (0, y (0)); line.lineTo ((float) i, v); }
        g.setColour (well.withAlpha (0.6f)); g.strokePath (line, juce::PathStrokeType (5.0f)); g.setColour (col::bright); g.strokePath (line, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved));
        const auto h = handles(); letters (g, h, hover, held, "ADSR");
        bubble (g, held >= 0 ? h[(size_t) held] : juce::Point<float>());
    }
};

class FilterPicture : public TimePicture
{
public:
    explicit FilterPicture (SynsmithEditor& e) : TimePicture (e) {}
    bool spectrum = false;
    float tuned (const L& b) const { return b.getBase (L::pFCut) * std::exp2 (b.getBase (L::pFKey) * 0.01f * (48.0f - 60.0f) / 12.0f); }   // as it is on the note the picture plays
    float at (const L& b, double level) const { return juce::jlimit (20.0f, 20000.0f, tuned (b) * std::exp2 (b.getBase (L::pFEnv) * 0.01f * (float) level * 6.0f)); }
    LoudPicture::E env (const L& b) const { return { b.getBase (L::pEAtk) * 0.001, b.getBase (L::pEDec) * 0.001, b.getBase (L::pESus) * 0.01, b.getBase (L::pERel) * 0.001 }; }
    // handles: 0 the range's low end, 1 its high end, then A D S R, then the cutoff itself
    std::vector<juce::Point<float>> handles() override
    {
        auto* b = ed.layer(); if (b == nullptr) return {};
        const float lo = b->getBase (L::pLow), hi = b->getBase (L::pHigh);
        if (spectrum)
        {
            const auto e = env (*b);
            return { { hzToX (lo, picW), picH - 48 }, { hzToX (hi, picW), picH - 48 }, { hzToX (at (*b, 1), picW), 40 }, { -99, -99 }, { hzToX (at (*b, e.s), picW), 40 }, { -99, -99 }, { hzToX (at (*b, 0), picW), 40 } };
        }
        const auto e = env (*b); const double off = when.first, d = juce::jmin (off - 0.02 * when.second, e.a + e.d * 0.7);
        auto y = [&] (double t) { return hzToY (at (*b, stage (t, e.a, e.d, e.s, e.r, off)), picH); };
        return { { picW - 18, hzToY (lo, picH) }, { picW - 18, hzToY (hi, picH) }, { juce::jmin (picW - 50, juce::jmax (24.0f, x (e.a))), y (e.a) }, { juce::jmax (juce::jmax (24.0f, x (e.a)) + 28, x (d)), y (d) }, { x (off), y (off) }, { juce::jmin (picW - 46, x (off + e.r * 0.9)), y (off + e.r * 0.9) }, { 7, hzToY (at (*b, 0), picH) } };
    }
    void drag (int k, float dx, float dy, juce::Point<float>) override
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        const float oct = spectrum ? dx / (picW - 20) * 9.966f : -dy / (picH - 20) * 9.966f;       // octaves the pointer moved
        auto shift = [&] (int p) { b->set (p, b->getBase (p) * std::exp2 (oct)); };
        const float amount = b->getBase (L::pFEnv);
        auto sus = [&] { if (std::abs (amount) > 3) b->set (L::pESus, b->getBase (L::pESus) + oct / (amount * 0.06f) * 100.0f); else shift (L::pFCut); };
        switch (k)
        {
            case 0: shift (L::pLow); if (b->getBase (L::pLow) > b->getBase (L::pHigh) * 0.8f) b->set (L::pLow, b->getBase (L::pHigh) * 0.8f); break;
            case 1: shift (L::pHigh); if (b->getBase (L::pHigh) < b->getBase (L::pLow) * 1.25f) b->set (L::pHigh, b->getBase (L::pLow) * 1.25f); break;
            case 2: b->set (L::pFEnv, amount + oct / 6.0f * 100.0f); if (! spectrum) nudge (*b, L::pEAtk, dx / 330.0f); break;
            case 3: nudge (*b, L::pEDec, dx / 330.0f); sus(); break;
            case 4: sus(); break;
            case 5: nudge (*b, L::pERel, dx / 330.0f); break;
            case 6: shift (L::pFCut); break;
            default: break;
        }
        b->touched();
    }
    juce::String reading (int k) override
    {
        auto* b = ed.layer(); if (b == nullptr) return {};
        auto t = [&] (int p) { return b->formatValue (p, b->getBase (p)); };
        switch (k) { case 0: return "Nothing below " + t (L::pLow); case 1: return "Nothing above " + t (L::pHigh); case 2: return spectrum ? "Envelope " + t (L::pFEnv) : "Attack " + t (L::pEAtk) + ", opens " + t (L::pFEnv); case 3: return "Decay " + t (L::pEDec) + ", to " + t (L::pESus); case 4: return "Sustain " + t (L::pESus); case 5: return "Release " + t (L::pERel); default: return "Cutoff " + t (L::pFCut); }
    }
    juce::String help (int k) override
    {
        static const char* t[] { "The layer keeps nothing below this", "The layer keeps nothing above this", "Attack left and right; up and down, how far the envelope moves the filter", "Decay left and right, sustain up and down", "Sustain: up and down", "Release: left and right", "Cutoff: where the filter starts from" };
        return t[k];
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (well);
        auto* b = ed.layer(); if (b == nullptr) return;
        const auto c = of (b); const auto h = handles();
        const float lo = b->getBase (L::pLow), hi = b->getBase (L::pHigh);
        if (spectrum) { paintSpectrum (g, *b, c, h); bubble (g, held >= 0 ? h[(size_t) held] : juce::Point<float>()); return; }
        const auto e = env (*b);
        if (look != nullptr && look->heat.isValid())
        {
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            g.drawImage (look->heat, { 0, 10, picW * (float) (look->total / when.second), picH - 20 });
        }
        for (float hz : { lo, hi })
        {
            const float y = hzToY (hz, picH); const bool isHi = hz == hi && hi != lo;
            if ((isHi && hi > 19900) || (! isHi && lo < 20.5f)) { g.setColour (c.withAlpha (0.35f)); g.drawHorizontalLine ((int) y, 0, picW); }
            else { g.setColour (c); g.fillRect (0.0f, y - 0.75f, picW, 1.5f); }
            g.setColour (c); g.fillRoundedRectangle (picW - 30, y - 4, 24, 8, 4);
            label (g, isHi ? (hi > 19900 ? "Range to the top" : "Range high " + b->formatValue (L::pHigh, hi)) : (lo < 20.5f ? "Range to the bottom" : "Range low " + b->formatValue (L::pLow, lo)), { picW - 206, isHi ? (y < 24 ? y + 5 : y - 20) : (y > picH - 24 ? y - 20 : y + 4), 170, 15 }, 11, true, col::bright, juce::Justification::centredRight);
        }
        keyUp (g); playhead (g);
        if (b->getChoice (L::pFType) != 5)
        {
            juce::Path line;
            for (int i = 0; i <= 402; ++i) { const float y = hzToY (at (*b, stage (i / 402.0 * when.second, e.a, e.d, e.s, e.r, when.first)), picH); if (i == 0) line.startNewSubPath (0, y); else line.lineTo ((float) i, y); }
            g.setColour (well.withAlpha (0.7f)); g.strokePath (line, juce::PathStrokeType (6.0f)); g.setColour (col::bright); g.strokePath (line, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved));
            letters (g, { h.begin() + 2, h.begin() + 6 }, hover - 2, held - 2, "ADSR");
            g.setColour (col::bright); g.fillRoundedRectangle (h[6].x - 3, h[6].y - 8, 6, 16, 3);
            if (hover == 6 || held == 6) label (g, "Cutoff", { 16, h[6].y - 8, 60, 16 }, 11, true, col::bright);
        }
        else label (g, "Filter off", { 12, 6, 100, 16 }, 11, true, soft);
        bubble (g, held >= 0 ? h[(size_t) held] : juce::Point<float>());
    }
    static float response (int type, float f, float fc, float res) { return filterResponse (type, f, fc, res); }
    void paintSpectrum (juce::Graphics& g, L& b, juce::Colour c, const std::vector<juce::Point<float>>& h)
    {
        const float base = picH - 24;
        if (look != nullptr) for (int i = 0; i < (int) look->spectrum.size(); ++i) { const float bx = 10 + (picW - 20) * ((float) i + 0.5f) / 74.0f, v = look->spectrum[(size_t) i] * (base - 74); g.setColour (c.withAlpha (0.55f)); g.fillRect (bx - 1.7f, base - v, 3.4f, v); }
        const float lx = h[0].x, hx = h[1].x;
        g.setColour (well.withAlpha (0.66f)); g.fillRect (0.0f, 0.0f, lx, base); g.fillRect (hx, 0.0f, picW - hx, base);
        g.setColour (c); for (float q : { lx, hx }) { g.fillRect (q - 0.75f, 0.0f, 1.5f, base); g.fillRoundedRectangle (q - 4, picH - 61, 8, 26, 4); }
        const int type = b.getChoice (L::pFType); const float res = b.getBase (L::pFRes) * 0.01f;
        auto curve = [&] (float fc) { juce::Path p; for (int i = 0; i <= 200; ++i) { const float f = 20 * std::pow (1000.0f, (float) i / 200), db = 20 * std::log10 (juce::jmax (1.0e-4f, response (type, f, fc, res))), y = juce::jlimit (52.0f, base, 96 - db * 3.4f), px = 10 + (picW - 20) * (float) i / 200; if (i == 0) p.startNewSubPath (px, y); else p.lineTo (px, y); } return p; };
        if (type != 5)
        {
            if (std::abs (b.getBase (L::pFEnv)) > 1)
            {
                const float dashes[] { 4.0f, 4.0f };
                for (double v : { 0.0, 1.0 }) { juce::Path d; juce::PathStrokeType (1.4f).createDashedStroke (d, curve (at (b, v)), dashes, 2); g.setColour (col::bright.withAlpha (0.45f)); g.fillPath (d); }
                g.setColour (col::bright.withAlpha (0.5f)); g.drawLine (h[6].x, 40, h[2].x, 40, 1.4f);
            }
            g.setColour (col::bright); g.strokePath (curve (at (b, env (b).s)), juce::PathStrokeType (2.4f, juce::PathStrokeType::curved));
            const std::pair<int, const char*> marks[] { { 6, "Start" }, { 2, "A" }, { 4, "S" } };
            for (auto& [i, n] : marks) { dot (g, h[(size_t) i], hover == i || held == i); label (g, n, { h[(size_t) i].x - 20, 14, 40, 16 }, 12, true, col::bright, juce::Justification::centred); }
        }
        for (auto& [f, n] : std::initializer_list<std::pair<float, const char*>> { { 50, "50" }, { 200, "200" }, { 1000, "1k" }, { 5000, "5k" }, { 15000, "15k" } }) label (g, n, { hzToX (f, picW) - 20, picH - 19, 40, 14 }, 11, false, soft, juce::Justification::centred);
    }
};

/** One movement on this layer: "Path 1 moves Cutoff". Click it to open it. */
class Lane : public juce::Component, public juce::SettableTooltipClient
{
public:
    Lane (SynsmithEditor& e, int s, juce::String w) : ed (e), source (s), what (std::move (w)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Open this movement"); }
    void paint (juce::Graphics& g) override
    {
        card (g, getLocalBounds().toFloat(), 6.0f, isMouseOver() ? col::raised : well);
        auto& m = ed.engine().mods.source (source); const auto c = m.getColour();
        auto r = getLocalBounds().toFloat().reduced (9, 5); auto top = r.removeFromTop (17);
        const auto n = nameOf (m); label (g, n, top, 11, true, c); top.removeFromLeft (widthOf (n, 11, true) + 4); label (g, "moves", top, 11, false, soft); top.removeFromLeft (widthOf ("moves", 11, false) + 4); label (g, what, top, 11, true, col::text);
        drawMovement (g, r.reduced (0, 6), m, c);
        const float live = m.getKind() == rig::ModKind::Path || m.getKind() == rig::ModKind::Lfo ? m.livePos.load() : -1; if (live >= 0) { g.setColour (col::bright.withAlpha (0.55f)); const float x = r.getX() + r.getWidth() * (m.getKind() == rig::ModKind::Lfo ? live / 3 : live); g.fillRect (x, r.getY(), 1.0f, r.getHeight()); }
    }
    void mouseUp (const juce::MouseEvent&) override { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SynsmithEditor> (&ed), s = source] { if (safe != nullptr) safe->openMovement (s); }); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    SynsmithEditor& ed; int source; juce::String what;
};

/** A box to draw one cycle in. */
class DrawPad : public juce::Component
{
public:
    std::vector<float> cycle = std::vector<float> (256, 0.0f); int lastI = -1; float lastV = 0;
    std::function<void()> onDone;
    DrawPad() { for (int i = 0; i < 256; ++i) cycle[(size_t) i] = 0.8f * std::sin (6.2832f * (float) i / 256.0f); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat(); card (g, r, 10, well); g.setColour (chipOn); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1); g.setColour (col::line2); g.drawHorizontalLine (getHeight() / 2, 1, r.getRight() - 1);
        juce::Path p; for (int i = 0; i < 256; ++i) { const juce::Point<float> q (r.getWidth() * (float) i / 255.0f, r.getCentreY() - cycle[(size_t) i] * r.getHeight() * 0.44f); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
        g.setColour (wave); g.strokePath (p, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved)); label (g, "Draw one cycle. Let go to hear it.", r.reduced (14, 10).removeFromTop (18), 12, false, soft);
    }
    void put (juce::Point<float> p) { const int i = juce::jlimit (0, 255, (int) (p.x / (float) getWidth() * 256)); const float v = juce::jlimit (-1.0f, 1.0f, ((float) getHeight() * 0.5f - p.y) / ((float) getHeight() * 0.44f)); if (lastI < 0) { lastI = i; lastV = v; } const int a = juce::jmin (i, lastI), b = juce::jmax (i, lastI); for (int k = a; k <= b; ++k) cycle[(size_t) k] = a == b ? v : (i > lastI ? lastV + (v - lastV) * (float) (k - a) / (float) (b - a) : v + (lastV - v) * (float) (k - a) / (float) (b - a)); lastI = i; lastV = v; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { lastI = -1; put (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { put (e.position); }
    void mouseUp (const juce::MouseEvent&) override { if (onDone) onDone(); }
};

//==============================================================================
class SoundPage : public Page, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget
{
public:
    explicit SoundPage (SynsmithEditor& e) : Page (e), waves (e), object (e), tape (e), loud (e), filter (e), rhythm (e, false), dirt (e), sounds (e),
        portrait ([this] { loud.look = filter.look = portrait.look; loud.repaint(); filter.repaint(); })
    {
        for (juce::Component* c : { (juce::Component*) &waves, (juce::Component*) &object, (juce::Component*) &tape, (juce::Component*) &sounds, (juce::Component*) &loud, (juce::Component*) &filter, (juce::Component*) &rhythm, (juce::Component*) &dirt }) addAndMakeVisible (c);
        kindSwitch.get = [this] { auto* b = ed.layer(); return b != nullptr ? b->getChoice (L::pSource) : 0; };
        kindSwitch.set = [this] (int i) { if (auto* b = ed.layer(); b != nullptr && i != b->getChoice (L::pSource)) { ed.engine().checkpoint(); b->set (L::pSource, (float) i); b->touched(); ed.changed(); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SynsmithEditor> (&ed)] { if (safe != nullptr) safe->rebuild(); }); } };
        view.get = [this] { return filter.spectrum ? 1 : 0; }; view.set = [this] (int i) { filter.spectrum = i == 1; filter.repaint(); };
        strike.get = [this] { auto* b = ed.layer(); return b != nullptr ? b->getChoice (L::pExciter) : 0; };
        strike.set = [this] (int i) { if (auto* b = ed.layer()) { ed.engine().checkpoint(); b->set (L::pExciter, (float) i); if (i == rig::ModelVoice::Layer && b->getChoice (L::pModBy) == 0) b->set (L::pModBy, (float) (ed.proc.selectedLayer == 0 ? 2 : 1)); b->touched(); ed.changed(); repaint(); ed.repaint(); } };
        strike.setTooltip ("What sets it ringing. Layer: another layer's sound does (choose which at the bottom right)");
        source.onClick = [this] { if (auto* b = ed.layer()) { if (b->isModel()) objectShelf(); else if (b->isSample()) loadSampleFile(); else waveShelf(); } };
        plays.get = [this] { auto* b = ed.layer(); return b != nullptr ? b->getChoice (L::pSMode) : 0; }; plays.setTooltip ("Whole: once through. Loop: round and round. Stretch: in time with the song, at any pitch. Grains: a cloud of tiny pieces. Slices: every key a hit of its own, from C1");
        plays.set = [this] (int i) { if (auto* b = ed.layer()) { ed.engine().checkpoint(); b->set (L::pSMode, (float) i); b->touched(); ed.changed(); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SoundPage> (this)] { if (safe != nullptr) safe->build(); }); } };
        flip.onClick = [this] { showSounds() = ! showSounds(); build(); }; flip.setTooltip ("The strip along the bottom: your sounds, or this layer's rhythm and movements");
        source.setTooltip ("Choose from everything there is, with pictures");
        ampShape.onClick = [this] { envelopeShelf (false); }; ampShape.setTooltip ("Loudness envelopes, with pictures");
        filterShape.onClick = [this] { envelopeShelf (true); }; filterShape.setTooltip ("Filter envelopes, with pictures");
        type.onClick = [this] { filterShelf(); }; type.setTooltip ("Which filter");
        then.onClick = [this] { if (auto* b = ed.layer()) { ed.engine().checkpoint(); b->set (L::pPathMode, (float) ((b->getChoice (L::pPathMode) + 1) % 3)); b->touched(); ed.changed(); then.setText (thenText()); } };
        then.setTooltip ("What the note does at the end of its path: hold there, go round again, or turn back");
        open.onClick = [this] { ed.showPage (SynsmithEditor::Modulation); };
        by.onClick = [this] { byMenu(); }; by.setTooltip ("Another layer bends this one: it shifts a wave's phase, or shakes a model");
        play.onClick = [this] { voiceMenu(); }; play.setTooltip ("How many notes at once");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &kindSwitch, &view, &strike, &plays, &flip, &source, &ampShape, &filterShape, &type, &then, &open, &by, &play }) addAndMakeVisible (c);
    }
    juce::String thenText() { auto* b = ed.layer(); return b == nullptr ? juce::String() : "Then  " + b->formatValue (L::pPathMode, b->getBase (L::pPathMode)); }

    void build() override
    {
        dials.clear(); cells.clear(); lanes.clear(); tools.clear();
        auto* b = ed.layer();
        if (b == nullptr) return;
        const int li = ed.proc.selectedLayer; const juce::String at (":" + juce::String (li));
        const auto c = of (b); const auto letter = c.brighter (0.25f);
        const bool m = b->isModel(), s = b->isSample(), strip = s && showSounds();
        waves.setVisible (! m && ! s); object.setVisible (m); tape.setVisible (s); strike.setVisible (m); plays.setVisible (s); then.setVisible (! m && ! s);
        flip.setVisible (s); flip.text = strip ? "Rhythm" : "Your sounds"; sounds.setVisible (strip); rhythm.setVisible (! strip); open.setVisible (! strip);
        kindSwitch.colour = view.colour = strike.colour = plays.colour = c;
        auto dial = [&] (int p, const char* n, const char* tip = "") { auto* d = dials.add (new Dial (ed, { b, p }, n, c)); d->tip = tip; addAndMakeVisible (d); };
        auto cell = [&] (int p, const char* n) { addAndMakeVisible (cells.add (new Cell (ed, { b, p }, n, letter))); };
        if (m)
        {
            dial (L::pSize, "Size", "How big it is. Bigger things have more of themselves below the note"); dial (L::pMat, "Material", "Flesh, wood, bone, stone, glass, bronze, steel, and something that never damps"); dial (L::pStiff, "Stiffness", "Pulls its tones together or pushes them apart"); dial (L::pRing, "Ring", "How long it rings");
            dial (L::pBody, "Body", "What it stands on"); dial (L::pForce, "Force", "How hard it is struck, bowed or blown"); dial (L::pRough, "Roughness", "Grit in the strike, hair in the bow"); dial (L::pChaos, "Chaos", "Things come loose: they rattle, land twice, lose their place");
        }
        else if (s)
        {
            const int mode = b->getChoice (L::pSMode); const bool grains = mode == L::Grains, stretch = mode == L::Stretched;
            dial (L::pSPos, mode == L::Slices ? "First slice" : "Position", mode == L::Slices ? "Which slice C1 plays" : "Where in it a note begins");
            if (grains || stretch) { dial (L::pSSpeed, "Speed", stretch ? "How fast it goes through, without changing its pitch. A loop at 100% keeps the song's time; at 0 it stands still" : "How fast the cloud moves through the sound: at 0 it stands still"); dial (L::pSGrain, "Grain size", "Short is rough and buzzing, long is smooth"); }
            else { dial (L::pSStart, "Start"); dial (L::pSEnd, "End"); }
            dial (L::pSScatter, "Scatter", grains ? "How far around the position the grains come from" : mode == L::Slices ? "How often a key plays some other slice" : "No two notes begin in quite the same place");
            if (grains) dial (L::pSDensity, "Density", "How many grains sound at once"); else dial (L::pNoise, "Noise");
            dial (L::pSRev, "Reverse", grains || stretch ? "How many of the grains play backwards" : "How often a note plays backwards"); dial (L::pSWave, "Into a wave", "The same moment of it as a pure tone you can play: between, both"); dial (L::pSKeys, "Keys", "How much the keys change its pitch: none, and every key plays it as it is");
        }
        else
        {
            dial (L::pPos, "Position", "Where in the wave a note starts"); dial (L::pBendW, "Bend", "Leans the wave one way or the other"); dial (L::pFold, "Fold", "Folds the peaks back on themselves"); dial (L::pHarm, "Harmonics", "Climbs the harmonic series");
            dial (L::pNoise, "Noise");
        }
        // what makes it bigger, the same for all three kinds
        dial (L::pUni, "Unison", "More of the same note, each a little out of tune and to one side"); dial (L::pDet, "Detune", "How far out of tune they are"); dial (L::pSpread, "Spread", "How far to the sides they sit"); dial (L::pOctDown, "Octave -", "Weight: the same note an octave below, in the middle"); dial (L::pOctUp, "Octave +", "The same note an octave above");
        ofTimbre = dials.size();
        dial (L::pVLevel, "Level"); dial (L::pPan, "Pan"); dial (L::pWidth, "Width"); dial (L::pAVel, "Velocity", "How much playing harder matters");
        dial (L::pPunch, "Punch", "The first moments lean forward"); dial (L::pCurve, "Curve", "The attack's shape: quick to start, or slow"); dial (L::pVGlide, "Glide", "How long it takes to slide from one note to the next"); dial (L::pDrift, "Analog", "Like an old circuit: every voice its own tuning, filter and timing, wandering, and a little thicker");
        dial (L::pFCut, "Cutoff"); dial (L::pFRes, "Resonance"); dial (L::pFEnv, "Envelope", "How far the envelope opens (or closes) the filter"); dial (L::pFKey, "Key follow", "The filter follows the keyboard");
        dial (L::pFDrive, "Drive", "Dirt on each note by itself, before the filter. Choose which kind beside it"); dial (L::pTune, "Tune", "In semitones. Hold Shift for hundredths"); dial (L::pVBend, "Bend range", "How far the pitch wheel reaches");
        dirt.set ({ b, L::pDirt }, { b, L::pFDrive }, c); dirt.diceKey = "freq:" + juce::String (li);
        { auto* d = dials.add (new Dial (ed, { b, L::pModAmt }, "Amount", c, 38, false)); addAndMakeVisible (d); }
        cell (L::pAAtk, "A"); cell (L::pADec, "D"); cell (L::pASus, "S"); cell (L::pARel, "R"); cell (L::pEAtk, "A"); cell (L::pEDec, "D"); cell (L::pESus, "S"); cell (L::pERel, "R");
        if (! m && ! s) { cell (L::pPathTime, "Path"); cell (L::pPathD, "End"); }
        for (auto* k : { "timbre", "amp", "freq", "moves" }) addAndMakeVisible (tools.add (new Tools (ed, k + at)));
        tools[3]->setVisible (! strip);
        // what moves in it (the first three)
        for (auto& r : ed.engine().mods.routes)
            if (! strip && r.target == b->id && lanes.size() < 2 && juce::isPositiveAndBelow (r.param, b->numParams())) addAndMakeVisible (lanes.add (new Lane (ed, r.source, b->getSpecs()[(size_t) r.param].name.toLowerCase().replaceFirstOccurrenceOf (b->getSpecs()[(size_t) r.param].name.substring (0, 1).toLowerCase(), b->getSpecs()[(size_t) r.param].name.substring (0, 1)))));
        rhythm.build(); sounds.refill();
        words();
        loud.settle(); filter.settle();
        portrait.follow (b, c);
        resized(); repaint();
    }
    void words()
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        source.setText (layerName (*b));
        type.setText (b->formatValue (L::pFType, b->getBase (L::pFType)));
        const auto from = b->getChoice (L::pModBy);
        by.setText (from == 0 ? "Nothing" : from > 4 ? hearsText (ed, from - 5) : "Layer " + juce::String (from));
        const int md = b->getChoice (L::pVMode);
        play.setText (md == 0 ? juce::String (juce::roundToInt (b->getBase (L::pVVoices))) + ", poly" : md == 1 ? "Mono" : "Legato");
        then.setText (thenText());
        ampShape.setText ("Shape"); filterShape.setText ("Shape");
    }
    void tick() override
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        if (++ticks % 3 == 0) { words(); dirt.repaint(); }
        loud.settle(); filter.settle();
        portrait.follow (b, of (b));
        const bool sounding = b->liveTime.load() >= 0;
        if (waves.isVisible() && (sounding || was || ticks % 5 == 0)) waves.repaint();
        if (object.isVisible()) object.repaint();
        if (tape.isVisible() && (sounding || was || ticks % 5 == 0)) tape.repaint(); if (sounds.isVisible()) sounds.tick();
        if (sounding || was || ticks % 5 == 0) { loud.repaint(); filter.repaint(); }
        was = sounding;
        for (auto* d : dials) if (d->knob.ok() && (d->knob.block->isModulated (d->knob.param) || ticks % 6 == 0)) d->repaint();
        if (ticks % 6 == 0) for (auto* c : cells) c->repaint();
        for (auto* l : lanes) l->repaint();
        rhythm.tick();
    }
    void forget (rig::Node&) override { dials.clear(); cells.clear(); lanes.clear(); rhythm.forget(); dirt.type = dirt.drive = {}; }

    juce::Rectangle<int> column (int i) const { return { 14 + i * 417, 0, i == 2 ? 418 : 407, 558 }; }
    void paint (juce::Graphics& g) override
    {
        const char* names[] { "Timbre", "Amplitude", "Frequency" };
        for (int i = 0; i < 3; ++i) { card (g, column (i).toFloat()); label (g, names[i], column (i).toFloat().removeFromTop (50).withTrimmedLeft (14), 14, true, col::bright); }
        const auto m = bottom().toFloat(); card (g, m);
        const bool strip = sounds.isVisible(); g.setColour (col::line2); if (! strip) g.fillRect (m.getX() + (float) split, m.getY(), 1.0f, m.getHeight()); g.fillRect (m.getRight() - 252, m.getY(), 1.0f, m.getHeight());
        if (! strip) label (g, "Moving here", { m.getX() + (float) split + 14, m.getY() + 11, 160, 28 }, 14, true, col::bright);
        label (g, "Layer", { m.getRight() - 238, m.getY() + 11, 100, 28 }, 14, true, col::bright);
        label (g, "Driven by", { m.getRight() - 238, m.getY() + 58, 90, 20 }, 12, false, soft); label (g, "Voices", { m.getRight() - 238, m.getY() + 102, 90, 20 }, 12, false, soft);
        if (lanes.isEmpty() && ! strip)
        {
            const juce::Rectangle<float> r (m.getX() + (float) split + 14, m.getY() + 64, m.getWidth() - (float) split - 280, 20);
            label (g, "Nothing yet. Drag a movement onto", r, 12, false, soft, juce::Justification::centred); label (g, "any knob, or roll the dice.", r.translated (0, 19), 12, false, soft, juce::Justification::centred);
        }
    }
    static constexpr int split = 690;
    juce::Rectangle<int> bottom() const { return { 14, 568, 1252, 146 }; }
    void resized() override
    {
        auto put = [] (juce::Component& c, int right, int y, int w, int h) { c.setBounds (right - w, y, w, h); return right - w - 6; };
        for (int i = 0; i < 3; ++i)
        {
            const auto c = column (i);
            juce::Rectangle<int> pic (c.getX() + (c.getWidth() - 402) / 2, 50, 402, 274);
            if (i == 0) { waves.setBounds (pic); object.setBounds (pic.withHeight (212)); tape.setBounds (pic.withHeight (212)); } else if (i == 1) loud.setBounds (pic); else filter.setBounds (pic);
            if (tools.size() < 4) continue;
            int r = put (*tools[i], c.getRight() - 10, 9, 58, 32);
            if (i == 0) { r = put (source, r, 9, juce::jmin (102, source.wants()), 32); put (kindSwitch, r, 9, kindSwitch.wants (17), 32); }
            if (i == 1) put (ampShape, r, 9, ampShape.wants(), 32);
            if (i == 2) { r = put (view, r, 9, view.wants (14), 32); r = put (filterShape, r, 9, filterShape.wants(), 32); put (type, r, 9, juce::jmin (82, type.wants()), 32); }
            // the cells under the picture, then two rows of knobs
            const int x0 = c.getX() + 12, w = c.getWidth() - 24;
            // (the dirt has a picture in place of a knob, beside Drive)
            if (i == 0) for (int k = 0; k < ofTimbre && k < dials.size(); ++k)
            {
                // a wave: five and five. An object or a recording: four, four, and the five that make it bigger
                const bool last = k >= ofTimbre - 5; const int many = last || ofTimbre == 10 ? 5 : 4, at = last ? k - (ofTimbre - 5) : k % many, row = last ? 2 : k / many;
                const int y = ofTimbre == 10 ? (last ? 468 : 380) : 310 + row * 82; dials[k]->setBounds (x0 + at * w / many, y, w / many, ofTimbre == 10 ? 84 : 80);
            }
            else for (int k = 0; k < (i == 2 ? 7 : 8) && ofTimbre + (i - 1) * 8 + k < dials.size(); ++k) { const int at = i == 2 && k > 4 ? k + 1 : k; dials[ofTimbre + (i - 1) * 8 + k]->setBounds (x0 + (at % 4) * w / 4, 380 + (at / 4) * 88, w / 4, 84); }
            if (i == 2) dirt.setBounds (x0 + w / 4 + 2, 470, w / 4 - 4, 74);
            const int cw = (w - 18) / 4;
            if (i > 0) for (int k = 0; k < 4 && (i - 1) * 4 + k < cells.size(); ++k) cells[(i - 1) * 4 + k]->setBounds (x0 + k * (cw + 6), 334, cw, 34);
            else
            {
                strike.even = false; strike.setBounds (x0, 270, w, 34); plays.even = true; plays.setBounds (x0, 270, w, 34);
                if (cells.size() > 9) { cells[8]->setBounds (x0, 334, cw + 24, 34); cells[9]->setBounds (x0 + cw + 30, 334, cw + 24, 34); then.setBounds (x0 + 2 * cw + 60, 334, w - 2 * cw - 60, 34); }
            }
        }
        const auto m = bottom();
        if (tools.size() >= 4)
        {
            const int r = put (*tools[3], m.getRight() - 262, m.getY() + 11, 56, 28); put (open, r, m.getY() + 11, open.wants(), 28);
        }
        rhythm.setBounds (m.withWidth (split)); sounds.setBounds (m.withTrimmedRight (252)); flip.setBounds (m.getRight() - 14 - flip.wants(), m.getY() + 11, flip.wants(), 28);
        const int lw = (m.getWidth() - split - 252 - 28 - 8) / 2;
        for (int k = 0; k < lanes.size(); ++k) lanes[k]->setBounds (m.getX() + split + 14 + k * (lw + 8), m.getY() + 47, lw, 88);
        const int right = m.getRight() - 14;
        by.setBounds (right - 134, m.getY() + 51, 90, 34);
        if (dials.size() > ofTimbre + 15) dials[ofTimbre + 15]->setBounds (right - 42, m.getY() + 42, 48, 58);
        play.setBounds (right - 90, m.getY() + 98, 90, 32);
    }

private:
    WavePicture waves; ObjectPicture object; TapePicture tape; LoudPicture loud; FilterPicture filter; RhythmPanel rhythm; DirtTile dirt; SoundsStrip sounds;
    static bool& showSounds() { static bool on = true; return on; }
    Choose kindSwitch { { "Wave", "Model", "Sample" }, wave }, plays { { "Whole", "Loop", "Stretch", "Grains", "Slices" }, taped }, view { { "Time", "Spectrum" }, wave }, strike { rig::ModelVoice::exciterNames(), model };
    Press source { "", true }, ampShape { "Shape", true }, filterShape { "Shape", true }, type { "", true }, then, open { "Open" }, flip { "Rhythm" }, by { "", true }, play { "", true };
    juce::OwnedArray<Dial> dials; juce::OwnedArray<Cell> cells; juce::OwnedArray<Tools> tools; juce::OwnedArray<Lane> lanes;
    int ticks = 0, ofTimbre = 13; bool was = false;
    std::unique_ptr<juce::FileChooser> chooser; std::unique_ptr<DrawPad> pad;
    Portrait portrait;

    // a sound file from the desktop, or one of the strip's
    static bool playable (const juce::String& f) { return juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() > 0 && playable (f[0]); }
    void filesDropped (const juce::StringArray& f, int, int) override { ed.useSample (ed.proc.selectedLayer, f[0]); }
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("kssample:"); }
    void itemDropped (const SourceDetails& d) override { ed.useSample (ed.proc.selectedLayer, d.description.toString().fromFirstOccurrenceOf (":", false, false)); }
    void loadSampleFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("A sound", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<SoundPage> (this)] (const juce::FileChooser& f) { if (safe != nullptr && f.getResult().existsAsFile()) safe->ed.useSample (safe->ed.proc.selectedLayer, f.getResult().getFullPathName()); });
    }
    void byMenu()
    {
        juce::PopupMenu m; auto* b = ed.layer(); if (b == nullptr) return;
        for (int i = 0; i <= ed.layerCount(); ++i)
        {
            if (i == ed.proc.selectedLayer + 1) continue;
            m.addItem (i == 0 ? juce::String ("Nothing") : "Layer " + juce::String (i) + ", " + layerName (*ed.layer (i - 1)), true, b->getChoice (L::pModBy) == i, [this, i] { if (auto* q = ed.layer()) { ed.engine().checkpoint(); q->set (L::pModBy, (float) i); q->touched(); ed.changed(); words(); } });
        }
        // or something playing on another track
        m.addSeparator(); m.addSectionHeader ("Another track, live"); const auto heard = rig::kin::audible (ed.engine().kinMe); const int from = b->getChoice (L::pModBy);
        if (heard.empty()) m.addItem ("(nothing else is open)", false, false, [] {});
        for (auto& h : heard) m.addItem (h.name, true, from > 4 && rig::kin::earName (ed.engine().mods.track (from - 5).ear.hears()) == h.name, [this, h] { if (auto* q = ed.layer()) { ed.engine().checkpoint(); q->set (L::pModBy, (float) (5 + whoHears (ed, h.ref))); q->touched(); ed.changed(); words(); } });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&by));
    }
    void voiceMenu()
    {
        juce::PopupMenu m; auto* b = ed.layer(); if (b == nullptr) return;
        auto pick = [this] (int mode, int n) { return [this, mode, n] { if (auto* q = ed.layer()) { ed.engine().checkpoint(); q->set (L::pVMode, (float) mode); if (n > 0) q->set (L::pVVoices, (float) n); q->touched(); ed.changed(); words(); } }; };
        for (int n : { 2, 4, 6, 8, 12, 16 }) m.addItem (juce::String (n) + " voices", true, b->getChoice (L::pVMode) == 0 && juce::roundToInt (b->getBase (L::pVVoices)) == n, pick (0, n));
        m.addSeparator(); m.addItem ("Mono", true, b->getChoice (L::pVMode) == 1, pick (1, 0)); m.addItem ("Legato (slides, keeps its envelopes)", true, b->getChoice (L::pVMode) == 2, pick (2, 0));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&play));
    }

    /** What every shelf does with the layer: keeps it as it was, to put back. */
    std::function<void()> putBack()
    {
        auto* b = ed.layer();
        return [this, id = juce::String (b->id), was = b->toState()] { if (auto* q = dynamic_cast<L*> (ed.engine().findNode (id))) { auto s = was.createCopy(); q->fromState (s); q->touched(); } };
    }
    void waveShelf()
    {
        auto* b = ed.layer(); Shelf::Kind k; const auto& all = L::waves();
        k.title = "Waves"; k.hint = "Point at one to try it on the keys you're holding, click to keep it. Every wave is a table, so Position always has somewhere to go.";
        // the shelves made for this first, the single-cycle collections after
        juce::StringArray first { "Metal", "Aggressive", "Dark", "Vocal", "Digital", "Basic shapes" }; std::vector<int> order;
        for (auto& c : first) for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].category == c) order.push_back (i);
        for (int i = 0; i < (int) all.size(); ++i) if (! first.contains (all[(size_t) i].category)) order.push_back (i);
        for (int i : order) k.items.push_back ({ all[(size_t) i].category, pretty (all[(size_t) i].name) });
        k.current = pretty (b->waveName()); k.colour = wave; k.columns = 5; k.tileH = 88; k.putBack = putBack();
        auto put = [this, order] (int i) { juce::String err; if (auto* q = ed.layer()) q->loadWave (L::waves()[(size_t) order[(size_t) i]].ref, err); };
        k.tryOn = put; k.keep = put; k.diceKey = "timbre:" + juce::String (ed.proc.selectedLayer);
        k.draw = [order] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour c)
        {
            juce::String err; const auto t = L::findWave (L::waves()[(size_t) order[(size_t) i]].ref, err); if (t == nullptr) return;
            for (int z = 0; z < 4; ++z)
            {
                const float* d = t->frame ((t->frames - 1) * z / 3); juce::Path p; const float w = r.getWidth() - 16, h = r.getHeight() - 18;
                for (int x = 0; x <= 60; ++x) { const juce::Point<float> q (r.getX() + (float) z * 5 + w * (float) x / 60, r.getBottom() - (float) z * 6 - h * 0.5f - juce::jlimit (-1.2f, 1.2f, d[juce::jmin (2047, x * 2048 / 60)]) * h * 0.42f); if (x == 0) p.startNewSubPath (q); else p.lineTo (q); }
                g.setColour (c.withAlpha (0.95f - 0.22f * (float) z)); g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved));
            }
        };
        k.actions = { { "Load a file", [this] { loadFile(); } }, { "Draw one", [this] { drawOne(); } } };
        ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfArea (0, 900));
    }
    juce::Rectangle<int> shelfArea (int columnIndex, int w) { const int x = juce::jlimit (0, 1280 - w, column (columnIndex).getX() - 14 + (columnIndex == 2 ? 440 - w : 0)); return { x, getY() + 28, w, 640 }; }
    void loadFile()
    {
        ed.closeShelf();
        chooser = std::make_unique<juce::FileChooser> ("A wavetable or a short sound", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& f)
        {
            if (f.getResult() == juce::File()) return;
            juce::String err; ed.engine().checkpoint();
            if (auto* b = ed.layer()) { if (! b->loadWave (f.getResult().getFullPathName(), err)) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Synsmith", err); ed.changed(); }
        });
    }
    void drawOne()
    {
        ed.closeShelf(); ed.engine().checkpoint();
        pad = std::make_unique<DrawPad>(); addAndMakeVisible (*pad); pad->setBounds (waves.getBounds());
        pad->onDone = [this] { juce::String err; if (auto* b = ed.layer()) { b->loadWave (L::drawnRef (pad->cycle), err); ed.changed(); } juce::Timer::callAfterDelay (900, [safe = juce::Component::SafePointer<SoundPage> (this)] { if (safe != nullptr && safe->pad != nullptr && ! safe->pad->isMouseButtonDown()) safe->pad.reset(); }); };
    }
    void objectShelf()
    {
        auto* b = ed.layer(); Shelf::Kind k; const auto& all = library::objects();
        const auto mine = rig::OwnObject::kept(); k.title = "Objects"; k.hint = "Point at one to try it on the keys you're holding, click to keep it. Then make it bigger, softer, or something else entirely.";
        for (auto& o : all) k.items.push_back ({ rig::ModelVoice::kindNames()[o.kind], o.name });
        for (auto& n : mine) k.items.push_back ({ "Yours", n, true });
        k.actions = { { "Make your own...", [this] { ed.showObject (true); } } }; k.remove = [this, mine] (int i) { if (const int q = i - (int) library::objects().size(); q >= 0) rig::OwnObject::forget (mine[q]); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SoundPage> (this)] { if (safe != nullptr) { safe->ed.closeShelf(); safe->objectShelf(); } }); };
        k.current = library::objectName (*b); k.colour = model; k.columns = 4; k.tileH = 104; k.putBack = putBack();
        auto put = [this, mine] (int i) { if (auto* q = ed.layer()) { const int n = (int) library::objects().size(); library::applyObject (*q, i < n ? juce::String (library::objects()[(size_t) i].name) : mine[i - n]); q->touched(); } };
        k.tryOn = put; k.keep = put; k.diceKey = "timbre:" + juce::String (ed.proc.selectedLayer);
        auto shapes = std::make_shared<std::vector<rig::ModelVoice::Settings>>();
        for (auto& o : all) { L t; library::applyObject (t, o.name); shapes->push_back (t.modelSettings()); } for (auto& n : mine) { L t; library::applyObject (t, n); shapes->push_back (t.modelSettings()); }
        k.draw = [shapes] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour c) { drawObject (g, r, (*shapes)[(size_t) i], c, 0.17, 0.8f, true); };
        ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfArea (0, 900));
    }
    void envelopeShelf (bool forFilter)
    {
        auto* b = ed.layer(); Shelf::Kind k; auto all = std::make_shared<std::vector<library::Envelope>> (library::envelopes (forFilter));
        k.title = forFilter ? "Filter envelopes" : "Loudness envelopes";
        k.hint = juce::String (forFilter ? "Point at one to try it on the keys you're holding, click to keep it. Downward ones close the filter." : "Point at one to try it on the keys you're holding, click to keep it.") + " Right-click one of yours to remove it.";
        for (auto& e : *all) k.items.push_back ({ e.category, e.name, e.mine });
        const auto now = library::read (*b, forFilter);
        for (auto& e : *all) if (std::abs (e.a - now.a) < e.a * 0.02f + 0.06f && std::abs (e.d - now.d) < e.d * 0.02f + 1 && std::abs (e.s - now.s) < 0.6f && std::abs (e.r - now.r) < e.r * 0.02f + 1) k.current = e.name;
        k.colour = of (b); k.columns = 4; k.tileH = 100; k.putBack = putBack();
        auto put = [this, all, forFilter] (int i) { if (auto* q = ed.layer()) { library::apply (*q, (*all)[(size_t) i], forFilter); q->touched(); } };
        k.tryOn = put; k.keep = put; k.diceKey = (forFilter ? "freq:" : "amp:") + juce::String (ed.proc.selectedLayer);
        k.remove = [this, all, forFilter] (int i) { library::forget ((*all)[(size_t) i].name, forFilter); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SoundPage> (this), forFilter] { if (safe != nullptr) { safe->ed.closeShelf(); safe->envelopeShelf (forFilter); } }); };
        k.draw = [all, forFilter] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour c) { drawEnvelope (g, r, (*all)[(size_t) i], forFilter, c); };
        k.actions = { { "Keep mine", [this, forFilter] { keepMine (forFilter); } } };
        ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfArea (forFilter ? 2 : 1, 780));
    }
    void keepMine (bool forFilter)
    {
        ed.closeShelf();
        auto* w = new juce::AlertWindow ("Keep this envelope", "It goes on the shelf under Mine, in every project.", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("n", "My envelope"); w->addButton ("Keep", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SoundPage> (this), w, forFilter] (int r) { const auto n = w->getTextEditorContents ("n").trim(); if (r == 1 && safe != nullptr && n.isNotEmpty()) if (auto* b = safe->ed.layer()) { auto e = library::read (*b, forFilter); e.name = n; library::keep (e, forFilter); safe->envelopeShelf (forFilter); } }), true);
    }
    void filterShelf() { if (auto* b = ed.layer()) openFilterShelf (ed, { b, L::pFType }, of (b), column (2).getX() - 300); }
};
}
float filterResponse (int type, float f, float fc, float res)
{
    const float w = f / fc, k = 2.0f - 1.96f * res; const float den = std::sqrt ((1 - w * w) * (1 - w * w) + k * k * w * w);
    const float lp = 1 / den, hp = w * w / den, bp = k * w / den;
    switch (type)
    {
        case 0: return lp; case 1: case 10: return lp / std::sqrt ((1 - w * w) * (1 - w * w) + 2 * w * w) ; case 2: return bp; case 8: return bp * bp; case 3: return hp; case 7: return hp * hp * den / std::sqrt ((1 - w * w) * (1 - w * w) + 2 * w * w);
        case 4: return std::abs (1 - w * w) / den; case 6: return 1 / std::sqrt (1 + w * w); case 9: return 1 + res * 3 * w * 0.7f / std::sqrt ((1 - w * w) * (1 - w * w) + 0.49f * w * w);
        case 11: case 12: { const float s = type == 11 ? 1.0f : -1.0f, q = res * 0.95f * s, cs = std::cos (6.2832f * w); return std::sqrt ((2 + 2 * cs) / 4) / std::sqrt (juce::jmax (0.02f, 1 + q * q - 2 * q * cs)); }
        case 18: return 0.15f + std::abs (std::cos (2 * std::atan (w) * 2)) * 0.85f;
        case 5: return 1;
        default: { static const float v[5][3] { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 300, 2300, 3000 }, { 450, 800, 2830 }, { 325, 700, 2530 } }; float s = 0; for (int i = 0; i < 3; ++i) { const float c0 = v[juce::jlimit (0, 4, type - 13)][i] * fc / 1000, u = f / c0, q = 0.18f - 0.12f * res; s += (i == 0 ? 1.0f : i == 1 ? 0.7f : 0.4f) * q * u / std::sqrt ((1 - u * u) * (1 - u * u) + q * q * u * u); } return s * 1.6f; }
    }
}
std::unique_ptr<Page> makeSoundPage (SynsmithEditor& e) { return std::make_unique<SoundPage> (e); }
} // namespace ts::ui
