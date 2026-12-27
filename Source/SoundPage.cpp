#include "SynsmithEditor.h"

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
        label (g, en.first, { 12, y - 9, 60, 18 }, 12, true, col::bright, juce::Justification::centredRight);
        label (g, en.second, { picW - 82, y - 9, 74, 18 }, 12, true, col::bright);
        g.setColour (track); g.fillRoundedRectangle (84, y - 3, picW - 176, 6, 3);
        g.setColour (model); g.fillRoundedRectangle (84, y - 3, h[3].x - 84, 6, 3);
        g.setColour (col::bright); g.fillEllipse (juce::Rectangle<float> (hover == 3 || held == 3 ? 20.0f : 18.0f, hover == 3 || held == 3 ? 20.0f : 18.0f).withCentre (h[3]));
        bubble (g, held >= 0 ? h[(size_t) held] : juce::Point<float>());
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
    static float response (int type, float f, float fc, float res)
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

/** The grains, as they fall: how far back each reaches (across), pitch (up). */
class CloudPicture : public juce::Component
{
public:
    explicit CloudPicture (SynsmithEditor& e) : ed (e) { setInterceptsMouseClicks (false, false); }
    SynsmithEditor& ed;
    void paint (juce::Graphics& g) override
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        card (g, getLocalBounds().toFloat(), 6.0f, well);
        const float amt = b->getBase (L::pCloud) * 0.01f, sc = b->getBase (L::pCScatter) * 0.01f, size = Knob { b, L::pCSize }.p();
        const bool frozen = b->getBase (L::pFreeze) > 0.5f;
        const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const int n = juce::roundToInt (6 + 54 * amt);
        for (int i = 0; i < n; ++i)
        {
            const double life = t * (frozen ? 0.0 : 0.35) + i * 0.618; juce::Random r ((int) std::floor (life) * 977 + i * 31); const float age = (float) (life - std::floor (life));
            const float x = 5 + (float) (getWidth() - 10) * (0.5f + (r.nextFloat() - 0.5f) * (0.2f + 0.8f * sc)), y = (float) getHeight() * (0.5f + (r.nextFloat() - 0.5f) * (0.15f + 0.75f * sc) - b->getBase (L::pCPitch) / 24.0f * 0.12f), w = 1.5f + 11 * size * (0.5f + r.nextFloat());
            g.setColour ((i % 9 == 0 ? col::bright : of (b)).withAlpha ((amt > 0.01f ? 1.0f : 0.25f) * (frozen ? 0.9f : std::sin (age * 3.1416f)))); g.fillRoundedRectangle (x - w * 0.5f, y - 1.5f, w, 3, 1.5f);
        }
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
class SoundPage : public Page
{
public:
    explicit SoundPage (SynsmithEditor& e) : Page (e), waves (e), object (e), loud (e), filter (e), cloudPic (e),
        portrait ([this] { loud.look = filter.look = portrait.look; loud.repaint(); filter.repaint(); })
    {
        for (juce::Component* c : { (juce::Component*) &waves, (juce::Component*) &object, (juce::Component*) &loud, (juce::Component*) &filter, (juce::Component*) &cloudPic }) addAndMakeVisible (c);
        kindSwitch.get = [this] { auto* b = ed.layer(); return b != nullptr && b->isModel() ? 1 : 0; };
        kindSwitch.set = [this] (int i) { if (auto* b = ed.layer(); b != nullptr && (i == 1) != b->isModel()) { ed.engine().checkpoint(); b->set (L::pSource, (float) i); b->touched(); ed.changed(); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SynsmithEditor> (&ed)] { if (safe != nullptr) safe->rebuild(); }); } };
        view.get = [this] { return filter.spectrum ? 1 : 0; }; view.set = [this] (int i) { filter.spectrum = i == 1; filter.repaint(); };
        strike.get = [this] { auto* b = ed.layer(); return b != nullptr ? b->getChoice (L::pExciter) : 0; };
        strike.set = [this] (int i) { if (auto* b = ed.layer()) { ed.engine().checkpoint(); b->set (L::pExciter, (float) i); if (i == rig::ModelVoice::Layer && b->getChoice (L::pModBy) == 0) b->set (L::pModBy, (float) (ed.proc.selectedLayer == 0 ? 2 : 1)); b->touched(); ed.changed(); repaint(); ed.repaint(); } };
        strike.setTooltip ("What sets it ringing. Layer: another layer's sound does (choose which at the bottom right)");
        source.onClick = [this] { if (auto* b = ed.layer()) { if (b->isModel()) objectShelf(); else waveShelf(); } };
        source.setTooltip ("Choose from everything there is, with pictures");
        ampShape.onClick = [this] { envelopeShelf (false); }; ampShape.setTooltip ("Loudness envelopes, with pictures");
        filterShape.onClick = [this] { envelopeShelf (true); }; filterShape.setTooltip ("Filter envelopes, with pictures");
        type.onClick = [this] { filterShelf(); }; type.setTooltip ("Which filter");
        then.onClick = [this] { if (auto* b = ed.layer()) { ed.engine().checkpoint(); b->set (L::pPathMode, (float) ((b->getChoice (L::pPathMode) + 1) % 3)); b->touched(); ed.changed(); then.setText (thenText()); } };
        then.setTooltip ("What the note does at the end of its path: hold there, go round again, or turn back");
        freeze.onClick = [this] { if (auto* b = ed.layer()) { b->set (L::pFreeze, b->getBase (L::pFreeze) > 0.5f ? 0.0f : 1.0f); if (b->getBase (L::pCloud) < 5) b->set (L::pCloud, 60); b->touched(); ed.changed(); } };
        freeze.setTooltip ("Hold the last second and a half for as long as keys are down");
        open.onClick = [this] { ed.showPage (SynsmithEditor::Modulation); };
        by.onClick = [this] { byMenu(); }; by.setTooltip ("Another layer bends this one: it shifts a wave's phase, or shakes a model");
        play.onClick = [this] { voiceMenu(); }; play.setTooltip ("How many notes at once");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &kindSwitch, &view, &strike, &source, &ampShape, &filterShape, &type, &then, &freeze, &open, &by, &play }) addAndMakeVisible (c);
    }
    juce::String thenText() { auto* b = ed.layer(); return b == nullptr ? juce::String() : "Then  " + b->formatValue (L::pPathMode, b->getBase (L::pPathMode)); }

    void build() override
    {
        dials.clear(); cells.clear(); lanes.clear(); tools.clear();
        auto* b = ed.layer();
        if (b == nullptr) return;
        const int li = ed.proc.selectedLayer; const juce::String at (":" + juce::String (li));
        const auto c = of (b); const auto letter = c.brighter (0.25f);
        const bool m = b->isModel();
        waves.setVisible (! m); object.setVisible (m); strike.setVisible (m); then.setVisible (! m);
        kindSwitch.colour = view.colour = strike.colour = freeze.lit = c;
        auto dial = [&] (int p, const char* n, const char* tip = "") { auto* d = dials.add (new Dial (ed, { b, p }, n, c)); d->tip = tip; addAndMakeVisible (d); };
        auto cell = [&] (int p, const char* n) { addAndMakeVisible (cells.add (new Cell (ed, { b, p }, n, letter))); };
        if (m)
        {
            dial (L::pSize, "Size", "How big it is. Bigger things have more of themselves below the note"); dial (L::pMat, "Material", "Flesh, wood, bone, stone, glass, bronze, steel, and something that never damps"); dial (L::pStiff, "Stiffness", "Pulls its tones together or pushes them apart"); dial (L::pRing, "Ring", "How long it rings");
            dial (L::pBody, "Body", "What it stands on"); dial (L::pForce, "Force", "How hard it is struck, bowed or blown"); dial (L::pRough, "Roughness", "Grit in the strike, hair in the bow"); dial (L::pChaos, "Chaos", "Things come loose: they rattle, land twice, lose their place");
        }
        else
        {
            dial (L::pPos, "Position", "Where in the wave a note starts"); dial (L::pBendW, "Bend", "Leans the wave one way or the other"); dial (L::pFold, "Fold", "Folds the peaks back on themselves"); dial (L::pHarm, "Harmonics", "Climbs the harmonic series");
            dial (L::pUni, "Unison"); dial (L::pDet, "Detune"); dial (L::pSpread, "Spread"); dial (L::pNoise, "Noise");
        }
        dial (L::pVLevel, "Level"); dial (L::pPan, "Pan"); dial (L::pWidth, "Width"); dial (L::pAVel, "Velocity", "How much playing harder matters");
        dial (L::pPunch, "Punch", "The first moments lean forward"); dial (L::pCurve, "Curve", "The attack's shape: quick to start, or slow"); dial (L::pPulse, "Pulse", "Beats in time with the song"); dial (L::pPulseRate, "Pulse rate");
        dial (L::pFCut, "Cutoff"); dial (L::pFRes, "Resonance"); dial (L::pFDrive, "Drive"); dial (L::pFEnv, "Envelope", "How far the envelope opens (or closes) the filter");
        dial (L::pFKey, "Key follow", "The filter follows the keyboard"); dial (L::pTune, "Tune", "In semitones; Shift for cents"); dial (L::pVGlide, "Glide"); dial (L::pDrift, "Drift", "Never quite still: pitch and voices wander");
        for (auto& [p, n] : std::initializer_list<std::pair<int, const char*>> { { L::pCloud, "Amount" }, { L::pCSize, "Size" }, { L::pCScatter, "Scatter" }, { L::pCPitch, "Pitch" } }) { auto* d = dials.add (new Dial (ed, { b, p }, n, c, 42, false)); addAndMakeVisible (d); }
        { auto* d = dials.add (new Dial (ed, { b, L::pModAmt }, "Amount", c, 38, false)); addAndMakeVisible (d); }
        cell (L::pAAtk, "A"); cell (L::pADec, "D"); cell (L::pASus, "S"); cell (L::pARel, "R"); cell (L::pEAtk, "A"); cell (L::pEDec, "D"); cell (L::pESus, "S"); cell (L::pERel, "R");
        if (! m) { cell (L::pPathTime, "Path"); cell (L::pPathD, "End"); }
        for (auto* k : { "timbre", "amp", "freq", "cloud", "moves" }) addAndMakeVisible (tools.add (new Tools (ed, k + at)));
        // what moves in it (the first three)
        for (auto& r : ed.engine().mods.routes)
            if (r.target == b->id && lanes.size() < 3 && juce::isPositiveAndBelow (r.param, b->numParams())) addAndMakeVisible (lanes.add (new Lane (ed, r.source, b->getSpecs()[(size_t) r.param].name.toLowerCase().replaceFirstOccurrenceOf (b->getSpecs()[(size_t) r.param].name.substring (0, 1).toLowerCase(), b->getSpecs()[(size_t) r.param].name.substring (0, 1)))));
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
        by.setText (from == 0 ? "Nothing" : "Layer " + juce::String (from));
        const int md = b->getChoice (L::pVMode);
        play.setText (md == 0 ? juce::String (juce::roundToInt (b->getBase (L::pVVoices))) + ", poly" : md == 1 ? "Mono" : "Legato");
        then.setText (thenText());
        freeze.on = b->getBase (L::pFreeze) > 0.5f;
        ampShape.setText ("Shape"); filterShape.setText ("Shape");
    }
    void tick() override
    {
        auto* b = ed.layer(); if (b == nullptr) return;
        if (++ticks % 3 == 0) { words(); freeze.repaint(); }
        loud.settle(); filter.settle();
        portrait.follow (b, of (b));
        const bool sounding = b->liveTime.load() >= 0;
        if (waves.isVisible() && (sounding || was || ticks % 5 == 0)) waves.repaint();
        if (object.isVisible()) object.repaint();
        if (sounding || was || ticks % 5 == 0) { loud.repaint(); filter.repaint(); }
        was = sounding;
        for (auto* d : dials) if (d->knob.ok() && (d->knob.block->isModulated (d->knob.param) || ticks % 6 == 0)) d->repaint();
        if (ticks % 6 == 0) for (auto* c : cells) c->repaint();
        for (auto* l : lanes) l->repaint();
        cloudPic.repaint();
    }
    void forget (rig::Node&) override { dials.clear(); cells.clear(); lanes.clear(); }

    juce::Rectangle<int> column (int i) const { return { 14 + i * 417, 0, i == 2 ? 418 : 407, 558 }; }
    void paint (juce::Graphics& g) override
    {
        const char* names[] { "Timbre", "Amplitude", "Frequency" };
        for (int i = 0; i < 3; ++i) { card (g, column (i).toFloat()); label (g, names[i], column (i).toFloat().removeFromTop (50).withTrimmedLeft (14), 14, true, col::bright); }
        const auto m = bottom().toFloat(); card (g, m);
        g.setColour (col::line2); g.fillRect (m.getX() + 407, m.getY(), 1.0f, m.getHeight()); g.fillRect (m.getRight() - 252, m.getY(), 1.0f, m.getHeight());
        label (g, "Cloud", { m.getX() + 14, m.getY() + 11, 80, 28 }, 14, true, col::bright);
        label (g, "Moving in this layer", { m.getX() + 421, m.getY() + 11, 200, 28 }, 14, true, col::bright);
        label (g, "Layer", { m.getRight() - 238, m.getY() + 11, 100, 28 }, 14, true, col::bright);
        label (g, "Driven by", { m.getRight() - 238, m.getY() + 58, 90, 20 }, 12, false, soft); label (g, "Voices", { m.getRight() - 238, m.getY() + 102, 90, 20 }, 12, false, soft);
        if (lanes.isEmpty()) label (g, "Nothing yet. Drag a movement onto any knob, or roll the dice.", { m.getX() + 421, m.getY() + 46, 560, 88 }, 12, false, soft, juce::Justification::centred);
    }
    juce::Rectangle<int> bottom() const { return { 14, 568, 1252, 146 }; }
    void resized() override
    {
        auto put = [] (juce::Component& c, int right, int y, int w, int h) { c.setBounds (right - w, y, w, h); return right - w - 6; };
        for (int i = 0; i < 3; ++i)
        {
            const auto c = column (i);
            juce::Rectangle<int> pic (c.getX() + (c.getWidth() - 402) / 2, 50, 402, 274);
            if (i == 0) { waves.setBounds (pic); object.setBounds (pic); } else if (i == 1) loud.setBounds (pic); else filter.setBounds (pic);
            if (tools.size() < 5) continue;
            int r = put (*tools[i], c.getRight() - 10, 9, 58, 32);
            if (i == 0) { r = put (source, r, 9, juce::jmin (150, source.wants()), 32); put (kindSwitch, r, 9, kindSwitch.wants (20), 32); }
            if (i == 1) put (ampShape, r, 9, ampShape.wants(), 32);
            if (i == 2) { r = put (view, r, 9, view.wants (14), 32); r = put (filterShape, r, 9, filterShape.wants(), 32); put (type, r, 9, juce::jmin (82, type.wants()), 32); }
            // the cells under the picture, then two rows of knobs
            const int x0 = c.getX() + 12, w = c.getWidth() - 24;
            for (int k = 0; k < 8 && i * 8 + k < dials.size(); ++k) dials[i * 8 + k]->setBounds (x0 + (k % 4) * w / 4, 380 + (k / 4) * 88, w / 4, 84);
            const int cw = (w - 18) / 4;
            if (i > 0) for (int k = 0; k < 4 && (i - 1) * 4 + k < cells.size(); ++k) cells[(i - 1) * 4 + k]->setBounds (x0 + k * (cw + 6), 334, cw, 34);
            else
            {
                strike.even = false; strike.setBounds (x0, 334, w, 34);
                if (cells.size() > 9) { cells[8]->setBounds (x0, 334, cw + 24, 34); cells[9]->setBounds (x0 + cw + 30, 334, cw + 24, 34); then.setBounds (x0 + 2 * cw + 60, 334, w - 2 * cw - 60, 34); }
            }
        }
        const auto m = bottom();
        if (tools.size() >= 5)
        {
            int r = put (*tools[3], m.getX() + 397, m.getY() + 11, 56, 28); put (freeze, r, m.getY() + 11, freeze.wants(), 28);
            r = put (*tools[4], m.getRight() - 262, m.getY() + 11, 56, 28); put (open, r, m.getY() + 11, open.wants(), 28);
        }
        cloudPic.setBounds (m.getX() + 14, m.getY() + 47, 164, 88);
        for (int k = 0; k < 4 && 24 + k < dials.size(); ++k) dials[24 + k]->setBounds (m.getX() + 184 + k * 53, m.getY() + 56, 53, 66);
        const int lw = (m.getWidth() - 407 - 252 - 28 - 16) / 3;
        for (int k = 0; k < lanes.size(); ++k) lanes[k]->setBounds (m.getX() + 421 + k * (lw + 8), m.getY() + 47, lw, 88);
        const int right = m.getRight() - 14;
        by.setBounds (right - 134, m.getY() + 51, 90, 34);
        if (dials.size() > 28) dials[28]->setBounds (right - 42, m.getY() + 42, 48, 58);
        play.setBounds (right - 90, m.getY() + 98, 90, 32);
    }

private:
    WavePicture waves; ObjectPicture object; LoudPicture loud; FilterPicture filter; CloudPicture cloudPic;
    Choose kindSwitch { { "Wave", "Model" }, wave }, view { { "Time", "Spectrum" }, wave }, strike { rig::ModelVoice::exciterNames(), model };
    Press source { "", true }, ampShape { "Shape", true }, filterShape { "Shape", true }, type { "", true }, then, freeze { "Freeze" }, open { "Open Modulation" }, by { "", true }, play { "", true };
    juce::OwnedArray<Dial> dials; juce::OwnedArray<Cell> cells; juce::OwnedArray<Tools> tools; juce::OwnedArray<Lane> lanes;
    int ticks = 0; bool was = false;
    std::unique_ptr<juce::FileChooser> chooser; std::unique_ptr<DrawPad> pad;
    Portrait portrait;

    void byMenu()
    {
        juce::PopupMenu m; auto* b = ed.layer(); if (b == nullptr) return;
        for (int i = 0; i <= ed.layerCount(); ++i)
        {
            if (i == ed.proc.selectedLayer + 1) continue;
            m.addItem (i == 0 ? juce::String ("Nothing") : "Layer " + juce::String (i) + ", " + layerName (*ed.layer (i - 1)), true, b->getChoice (L::pModBy) == i, [this, i] { if (auto* q = ed.layer()) { ed.engine().checkpoint(); q->set (L::pModBy, (float) i); q->touched(); ed.changed(); words(); } });
        }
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
        k.title = "Objects"; k.hint = "Point at one to try it on the keys you're holding, click to keep it. Then make it bigger, softer, or something else entirely.";
        for (auto& o : all) k.items.push_back ({ rig::ModelVoice::kindNames()[o.kind], o.name });
        k.current = library::objectName (*b); k.colour = model; k.columns = 4; k.tileH = 104; k.putBack = putBack();
        auto put = [this] (int i) { if (auto* q = ed.layer()) { library::applyObject (*q, library::objects()[(size_t) i].name); q->touched(); } };
        k.tryOn = put; k.keep = put; k.diceKey = "timbre:" + juce::String (ed.proc.selectedLayer);
        auto shapes = std::make_shared<std::vector<rig::ModelVoice::Settings>>();
        for (auto& o : all) { L t; library::applyObject (t, o.name); shapes->push_back (t.modelSettings()); }
        k.draw = [shapes] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour c) { drawObject (g, r, (*shapes)[(size_t) i], c, 0.17, 0.8f, true); };
        ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfArea (0, 900));
    }
    void envelopeShelf (bool forFilter)
    {
        auto* b = ed.layer(); Shelf::Kind k; auto all = std::make_shared<std::vector<library::Envelope>> (library::envelopes (forFilter));
        k.title = forFilter ? "Filter envelopes" : "Loudness envelopes";
        k.hint = juce::String (forFilter ? "Point at one to try it on the keys you're holding, click to keep it. Downward ones close the filter." : "Point at one to try it on the keys you're holding, click to keep it. The rhythmic ones beat with the song.") + " Right-click one of yours to remove it.";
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
    void filterShelf()
    {
        auto* b = ed.layer(); Shelf::Kind k; const auto names = rig::keys::filterTypes();
        static const std::pair<int, const char*> order[] { { 6, "Low pass" }, { 0, "Low pass" }, { 1, "Low pass" }, { 10, "Low pass" }, { 3, "High and band" }, { 7, "High and band" }, { 2, "High and band" }, { 8, "High and band" }, { 4, "High and band" }, { 9, "High and band" },
                                                           { 11, "Strange" }, { 12, "Strange" }, { 13, "Strange" }, { 14, "Strange" }, { 15, "Strange" }, { 16, "Strange" }, { 17, "Strange" }, { 18, "Strange" }, { 5, "None" } };
        k.title = "Filters"; k.hint = "Point at one to try it on the keys you're holding, click to keep it.";
        for (auto& [i, c] : order) k.items.push_back ({ c, names[i] });
        k.current = b->formatValue (L::pFType, b->getBase (L::pFType)); k.colour = of (b); k.columns = 4; k.tileH = 88; k.putBack = putBack();
        auto put = [this] (int i) { if (auto* q = ed.layer()) { q->set (L::pFType, (float) order[i].first); q->touched(); } };
        k.tryOn = put; k.keep = put;
        k.draw = [] (juce::Graphics& g, juce::Rectangle<float> r, int i, juce::Colour c)
        {
            juce::Path p, f; for (int x = 0; x <= 100; ++x) { const float hz = 40 * std::pow (300.0f, (float) x / 100), db = 20 * std::log10 (juce::jmax (1.0e-3f, FilterPicture::response (order[i].first, hz, 900, 0.55f))); const juce::Point<float> q (r.getX() + r.getWidth() * (float) x / 100, juce::jlimit (r.getY() + 1, r.getBottom(), r.getY() + r.getHeight() * 0.36f - db * r.getHeight() * 0.026f)); if (x == 0) p.startNewSubPath (q); else p.lineTo (q); }
            f = p; f.lineTo (r.getBottomRight()); f.lineTo (r.getBottomLeft()); f.closeSubPath(); g.setColour (c.withAlpha (0.18f)); g.fillPath (f); g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
        };
        ed.openShelf (std::make_unique<Shelf> (ed, std::move (k)), shelfArea (2, 780));
    }
};
}
std::unique_ptr<Page> makeSoundPage (SynsmithEditor& e) { return std::make_unique<SoundPage> (e); }
} // namespace ts::ui
