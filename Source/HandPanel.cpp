#include "HandPanel.h"
#include "SynsmithEditor.h"

namespace ts::ui
{
static juce::String noteName (int n) { return n < 0 ? juce::String() : juce::MidiMessage::getMidiNoteName (n, true, true, 4); }

HandPanel::HandPanel (SynsmithEditor& e) : ed (e), hand (e.proc.hand) { setSize (W, H); startTimerHz (24); }
std::atomic<float>& HandPanel::value (int i) const { switch (i) { case 0: return hand.bite; case 1: return hand.mute; case 2: return hand.bend; case 3: return hand.ring; default: return hand.blend; } }

void HandPanel::chooseTrack (SynsmithEditor& ed, juce::Component& at, juce::Rectangle<int> area, std::function<void()> then)
{
    juce::PopupMenu m; juce::Component::SafePointer<SynsmithEditor> s (&ed); const auto now = ed.proc.hand.ear.hears(); auto pick = [s, then] (const juce::String& ref) { if (s == nullptr) return; s->proc.hand.listenTo (ref); s->proc.hand.look(); s->changed(); if (then) then(); };
    m.addItem ("Nobody: keys and clips", true, now.isEmpty(), [pick] { pick ({}); }); m.addSectionHeader ("Tracks"); const auto all = rig::kin::audible (static_cast<rig::kin::Member*> (&ed.proc)); int n = 0;
    // (a rig's guitar is clearer before its amp: that first)
    for (auto& h : all) if (auto* k = rig::kin::find (h.id); k != nullptr && k->kinParts().contains ("Before the amp")) { if (h.part == 1) { m.addItem (h.name, true, h.ref == now, [pick, r = h.ref] { pick (r); }); ++n; } }
        else if (h.part == 0) { m.addItem (h.name, true, h.ref == now, [pick, r = h.ref] { pick (r); }); ++n; }
    if (n == 0) m.addItem ("(no other track with sound here)", false, false, [] {});
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&at).withTargetScreenArea (at.localAreaToGlobal (area)).withMinimumWidth (240));
}

juce::Rectangle<float> HandPanel::shut() const { return { (float) W - 46, 16, 32, 32 }; }
juce::Rectangle<float> HandPanel::who() const { return { 138, 15, 230, 34 }; }
juce::Rectangle<float> HandPanel::lane (int i) const { return i == 0 ? juce::Rectangle<float> (22, 82, (float) W - 44, 62) : juce::Rectangle<float> (22, 174, (float) W - 44, 84); }
juce::Rectangle<float> HandPanel::row (int i) const { return { 22, 292 + (float) i * 34, 340, 30 }; }
juce::Rectangle<float> HandPanel::bar (int i) const { return i < 4 ? row (i).withTrimmedLeft (226).withSizeKeepingCentre (114, 8) : juce::Rectangle<float> (392, 396, 206, 8); }
juce::Rectangle<float> HandPanel::mode (int i) const { return { 392 + (float) i * 105, 292, 101, 32 }; }
juce::Rectangle<float> HandPanel::oct (int i) const { return { i == 0 ? 470.0f : 566.0f, 334, 32, 28 }; }
juce::Rectangle<float> HandPanel::keep() const { return { 392, 424, 206, 36 }; }

void HandPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); const auto m = getMouseXYRelative().toFloat(); auto over = [&m, this] (juce::Rectangle<float> b) { return isMouseOver() && b.contains (m); }; const bool on = hand.ear.set(), there = hand.ear.found(); const auto strings = juce::Colour (0xff3DDC97);
    g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r, 14); card (g, r.reduced (3), 12, col::panel); g.setColour (col::line2); g.drawRoundedRectangle (r.reduced (3.5f), 12, 1);
    g.setColour (col::bright); g.setFont (Fonts::wordmark (13.5f)); g.drawText ("PLAYED BY", 22, 16, 120, 32, juce::Justification::centredLeft);
    card (g, who(), 7, over (who()) ? chipOn : chip); label (g, on ? rig::kin::earName (hand.ear.hears()) : juce::String ("Keys and clips"), who().reduced (12, 0).withTrimmedRight (16), 13, true, on ? col::bright : col::text); drawDropChevron (g, who().removeFromRight (30).withSizeKeepingCentre (20, 20), soft);
    if (over (shut())) card (g, shut(), 7, chipOn); { const auto c = shut().getCentre(); g.setColour (soft); g.drawLine (c.x - 5, c.y - 5, c.x + 5, c.y + 5, 1.6f); g.drawLine (c.x - 5, c.y + 5, c.x + 5, c.y - 5, 1.6f); }
    const int n = hand.noteNow.load(); const auto state = ! on ? juce::String ("Choose a guitar, a bass or a voice") : ! there ? juce::String ("That track isn't here") : n >= 0 ? "Playing " + noteName (n) + (hand.muted.load() ? ", muted" : "") : juce::String ("Listening");
    label (g, state, { 380, 16, 184, 32 }, 12, false, n >= 0 ? strings : soft);

    std::array<Hand::Column, Hand::columns> pic; hand.picture (pic); const auto a = lane (0), b = lane (1);
    label (g, "What it hears", a.translated (0, -24).withHeight (22), 12, true, col::text); label (g, "picked hard or soft", a.translated (0, -24).withHeight (22), 11.5f, false, soft, juce::Justification::centredRight); label (g, "What Synsmith plays", b.translated (0, -24).withHeight (22), 12, true, col::text); label (g, "brighter is harder", b.translated (0, -24).withHeight (22), 11.5f, false, soft, juce::Justification::centredRight);
    for (auto& q : { a, b }) { g.setColour (well); g.fillRoundedRectangle (q, 6); }
    const float step = a.getWidth() / (float) Hand::columns; int lo = 127, hi = 0; for (auto& c : pic) if (c.note >= 0) { lo = juce::jmin (lo, c.note); hi = juce::jmax (hi, c.note); } if (hi < lo) { lo = 36; hi = 48; } while (hi - lo < 11) { if (lo > 0) --lo; ++hi; } const float line = (b.getHeight() - 10) / (float) (hi - lo + 1);
    for (int i = 0; i < Hand::columns; ++i)
    {
        const auto& c = pic[(size_t) i]; const float x = a.getX() + step * (float) i; if (c.level > 0.01f && on) { const float h = juce::jmax (1.0f, c.level * (a.getHeight() - 8) * 0.5f); g.setColour (strings.withAlpha (0.35f + 0.6f * c.level)); g.fillRect (x, a.getCentreY() - h, step + 0.5f, h * 2); }
        if (c.note >= 0 && on) { g.setColour (wave.interpolatedWith (juce::Colours::white, 0.45f * c.vel).withAlpha (0.45f + 0.55f * c.vel)); g.fillRect (x, b.getBottom() - 5 - line * (float) (c.note - lo + 1), step + 0.5f, juce::jmax (2.5f, line - 1)); }
    }
    label (g, "Your hands move", { 22, 266, 200, 22 }, 12, true, col::text); static const char* const from[] { "Pick harder", "Palm mute", "Bend", "Let it ring" }, * const to[] { "more bite", "shorter, darker", "bends with you", "opens the room" };
    auto slide = [&] (int i) { const auto q = bar (i); const float v = value (i).load() * 0.01f; g.setColour (col::line2); g.fillRoundedRectangle (q, 4); g.setColour (wave); g.fillRoundedRectangle (q.withWidth (q.getWidth() * v), 4); g.setColour (col::bright); g.fillEllipse (juce::Rectangle<float> (16, 16).withCentre ({ q.getX() + q.getWidth() * v, q.getCentreY() })); };
    for (int i = 0; i < 4; ++i)
    {
        const auto q = row (i); const float live = ! on ? 0.0f : i == 0 ? (n >= 0 ? hand.strength.load() : 0) : i == 1 ? (hand.muted.load() ? 1.0f : 0) : i == 2 ? juce::jmin (1.0f, std::abs (hand.bendNow()) * 0.6f) : hand.open.load();
        label (g, from[i], q.withWidth (88), 12.5f, true, strings.interpolatedWith (col::text, 1 - live)); label (g, juce::String::fromUTF8 ("\xe2\x86\x92"), q.withTrimmedLeft (88).withWidth (18), 12, false, soft); label (g, to[i], q.withTrimmedLeft (110).withWidth (112), 12.5f, false, col::text); slide (i);
    }
    label (g, "Listen for", { 392, 266, 200, 22 }, 12, true, col::text); static const char* const modes[] { "Single notes", "Just rhythm" }; for (int i = 0; i < 2; ++i) { const bool now = hand.listen.load() == i; card (g, mode (i), 7, now ? wave : over (mode (i)) ? chipOn : chip); label (g, modes[i], mode (i), 12, true, now ? col::bg : col::text, juce::Justification::centred); }
    const bool rhythm = hand.listen.load() == Hand::Rhythm; label (g, rhythm ? "No keys held" : "Octave", { 392, 334, 90, 28 }, 12, false, col::text); for (int i = 0; i < 2; ++i) { card (g, oct (i), 6, over (oct (i)) ? chipOn : chip); label (g, i == 0 ? "-" : "+", oct (i), 14, true, col::text, juce::Justification::centred); }
    g.setColour (col::bright); g.setFont (Fonts::mono (12)); const int o = hand.octave.load(); g.drawText (rhythm ? noteName (hand.root.load()) : o == 0 ? juce::String ("0") : (o > 0 ? "+" : "") + juce::String (o), juce::Rectangle<float> (502, 334, 64, 28), juce::Justification::centred, false);
    label (g, "The guitar itself in it", { 392, 370, 160, 20 }, 12, false, col::text); label (g, juce::String (juce::roundToInt (hand.blend.load())) + " %", { 538, 370, 60, 20 }, 11.5f, false, soft, juce::Justification::centredRight); slide (4);
    const bool can = SynsmithProcessor::onKeepClip() != nullptr && ! hand.kept().empty(); card (g, keep(), 8, can && over (keep()) ? chipOn : chip); label (g, said.isNotEmpty() ? said : juce::String ("Keep as a MIDI clip"), keep(), 12.5f, true, can || said.isNotEmpty() ? col::bright : col::dim, juce::Justification::centred);
}
void HandPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto at = e.position; if (shut().contains (at)) { if (onClose) onClose(); return; } if (who().contains (at)) { chooseTrack (ed, *this, who().toNearestInt(), [s = juce::Component::SafePointer<HandPanel> (this)] { if (s != nullptr) s->repaint(); }); return; }
    for (int i = 0; i < 5; ++i) if (bar (i).expanded (10, 11).contains (at)) { sliding = i; mouseDrag (e); return; }
    for (int i = 0; i < 2; ++i) if (mode (i).contains (at)) { hand.listen = i; ed.changed(); repaint(); return; }
    for (int i = 0; i < 2; ++i) if (oct (i).contains (at)) { const int d = i == 0 ? -1 : 1; if (hand.listen.load() == Hand::Rhythm) hand.root = juce::jlimit (12, 84, hand.root.load() + d); else hand.octave = juce::jlimit (-3, 3, hand.octave.load() + d); ed.changed(); repaint(); return; }
    if (keep().contains (at))
    {
        const auto k = hand.kept(); if (SynsmithProcessor::onKeepClip() == nullptr || k.empty()) return; said = SynsmithProcessor::onKeepClip() (ed.proc, k) ? "Kept: the clip plays it now" : "It couldn't be kept"; repaint();
        juce::Timer::callAfterDelay (3500, [s = juce::Component::SafePointer<HandPanel> (this)] { if (s != nullptr) s->said.clear(); });
    }
}
void HandPanel::mouseDrag (const juce::MouseEvent& e) { if (sliding < 0) return; const auto q = bar (sliding); value (sliding) = 100.0f * juce::jlimit (0.0f, 1.0f, (e.position.x - q.getX()) / q.getWidth()); ed.changed(); repaint(); }
void HandPanel::mouseDoubleClick (const juce::MouseEvent& e) { static const float def[] { 70, 60, 100, 35, 0 }; for (int i = 0; i < 5; ++i) if (bar (i).expanded (10, 11).contains (e.position)) { value (i) = def[i]; ed.changed(); repaint(); } }
juce::String HandPanel::getTooltip()
{
    const auto m = getMouseXYRelative().toFloat(); if (who().contains (m)) return "The track whose playing plays this Synsmith: a guitar on its own string, a bass, a voice. A guitar rig is heard before its amp";
    static const char* const t[] { "Hard picking opens the sound up, soft picking leaves it dull", "A palm-muted note is cut short and darkened", "How far a bent string bends the sound", "A note left ringing goes out into a big room", "The guitar's own sound, mixed in" }; for (int i = 0; i < 5; ++i) if (bar (i).expanded (10, 11).contains (m) || (i < 4 && row (i).contains (m))) return t[i];
    if (mode (0).contains (m)) return "Follows the notes, one at a time. Play one string at a time, down to about a low C"; if (mode (1).contains (m)) return "Takes only when you strike: the keys that are held (or a clip's chords) are struck in your rhythm"; if (keep().contains (m)) return "Puts what was played since the song started onto this track as notes, and lets go of the guitar"; return {};
}
} // namespace ts::ui
