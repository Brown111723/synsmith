#include "ObjectPanel.h"
#include "SynsmithEditor.h"
#include "Engine/Recording.h"

namespace ts::ui
{
using L = rig::LayerBlock; using O = rig::OwnObject;
ObjectPanel::ObjectPanel (SynsmithEditor& e) : ed (e), index (e.proc.selectedLayer)
{
    setSize (W, H); addAndMakeVisible (name); name.setFont (Fonts::ui (14)); name.setColour (juce::TextEditor::backgroundColourId, well); name.setColour (juce::TextEditor::textColourId, col::bright); name.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack); name.setColour (juce::TextEditor::focusedOutlineColourId, model); name.setIndents (10, 9); name.setTextToShowWhenEmpty ("Give it a name", soft); name.onReturnKey = [this] { keepIt(); };
    if (auto* b = layer(); b != nullptr && b->own() != nullptr) name.setText (b->own()->name, false); startTimerHz (20);
}
ObjectPanel::~ObjectPanel() { ed.proc.catcher.cancel(); }
L* ObjectPanel::layer() const { const auto v = layers::read (ed.proc.engine); return juce::isPositiveAndBelow (index, (int) v.layers.size()) ? v.layers[(size_t) index].source : nullptr; }
void ObjectPanel::tryIt() { if (auto* b = layer(); b != nullptr && b->own() != nullptr) ed.proc.tryOut ({ juce::jlimit (28, 72, b->own()->note()) }, 2.5); }

/** A strike wants no slow start, and the ring of the thing itself. */
static void struck (L& b) { b.set (L::pAAtk, 0.5f); b.set (L::pASus, 100); b.set (L::pARel, juce::jlimit (400.0f, 8000.0f, b.getBase (L::pRing) * 600.0f)); }

bool ObjectPanel::heard (const std::vector<float>& x, double rate, const juce::String& n)
{
    shape.clear(); seconds = (double) x.size() / rate; const int cols = 150; for (int i = 0; i < cols; ++i) { float pk = 0; for (size_t k = x.size() * (size_t) i / cols; k < x.size() * (size_t) (i + 1) / cols; ++k) pk = juce::jmax (pk, std::abs (x[k])); shape.push_back (pk); } const float most = shape.empty() ? 0.0f : *std::max_element (shape.begin(), shape.end()); if (most > 0) for (auto& v : shape) v /= most;
    const auto o = O::listen (x.data(), (int) x.size(), rate, n.isEmpty() ? juce::String ("My object") : n); if (o.count < 1) { said = "Nothing rings in that. Hit something that does: a gate, a glass, a pan, a pipe"; repaint(); return false; }
    auto* b = layer(); if (b == nullptr) return false; ed.engine().checkpoint(); b->useOwn (o.write()); struck (*b); ed.changed(); ed.rebuild(); name.setText (o.name, false); said.clear(); tryIt(); repaint(); return true;
}
bool ObjectPanel::use (const juce::File& f)
{
    juce::String err; const auto r = rig::Recording::find (f.getFullPathName(), err); if (r == nullptr) { said = err; repaint(); return false; }
    const auto& d = r->data; std::vector<float> x ((size_t) juce::jmin (d.getNumSamples(), (int) (r->rate * 12))); for (size_t i = 0; i < x.size(); ++i) x[i] = d.getNumChannels() > 1 ? 0.5f * (d.getSample (0, (int) i) + d.getSample (1, (int) i)) : d.getSample (0, (int) i); return heard (x, r->rate, f.getFileNameWithoutExtension());
}
void ObjectPanel::choose()
{
    chooser = std::make_unique<juce::FileChooser> ("A recording of something being hit", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [s = juce::Component::SafePointer<ObjectPanel> (this)] (const juce::FileChooser& f) { if (s != nullptr && f.getResult().existsAsFile()) s->use (f.getResult()); });
}
void ObjectPanel::catchOne()
{
    if (ed.proc.catcher.now() == Catcher::Waiting) { ed.proc.catcher.cancel(); repaint(); return; }
    juce::PopupMenu m; juce::Component::SafePointer<ObjectPanel> s (this); m.addSectionHeader ("Which track has the microphone?"); int n = 0; for (auto& h : rig::kin::audible (static_cast<rig::kin::Member*> (&ed.proc))) if (auto* k = rig::kin::find (h.id); k != nullptr && (k->kinPlaysOnly() || k->kinParts().contains ("Before the amp")) && h.part == (k->kinPlaysOnly() ? 0 : 1)) { m.addItem (h.name, [s, r = h.ref] { if (s != nullptr) { s->said.clear(); s->ed.proc.catcher.arm (r, static_cast<rig::kin::Member*> (&s->ed.proc)); } }); ++n; }
    if (n == 0) m.addItem ("Add an audio track for your microphone first, and arm it", false, false, [] {}); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (button (1).toNearestInt())));
}
void ObjectPanel::keepIt()
{
    auto* b = layer(); if (b == nullptr || b->own() == nullptr) return; const auto n = name.getText().trim(); if (n.isEmpty()) { said = "Give it a name first"; repaint(); return; }
    auto o = *b->own(); o.name = n; const float morph = b->getBase (L::pMorph), size = b->getBase (L::pSize), ring = b->getBase (L::pRing); juce::ignoreUnused (morph, size, ring); b->loadOwn (o.write()); said = O::keep (o) ? "On the shelf: Objects, Yours" : "It couldn't be saved"; ed.changed(); ed.rebuild(); repaint();
}
void ObjectPanel::timerCallback()
{
    const auto now = ed.proc.catcher.now(); if (now == Catcher::Done && was != Catcher::Done) { const auto x = ed.proc.catcher.taken(); const double r = ed.proc.catcher.rate(); ed.proc.catcher.cancel(); heard (x, r, "My object"); } was = now; repaint();
}

juce::Rectangle<float> ObjectPanel::shut() const { return { (float) W - 46, 16, 32, 32 }; }
juce::Rectangle<float> ObjectPanel::button (int i) const { return i == 0 ? juce::Rectangle<float> (264, 16, 150, 32) : juce::Rectangle<float> (422, 16, 150, 32); }
juce::Rectangle<float> ObjectPanel::pic (int i) const { const float w = ((float) W - 56) / 2; return { 22 + (float) i * (w + 12), 84, w, 148 }; }
juce::Rectangle<float> ObjectPanel::way (int i) const { const float w = ((float) W - 44 - 4 * 8) / 5; return { 22 + (float) i * (w + 8), 292, w, 34 }; }
juce::Rectangle<float> ObjectPanel::bar (int i) const { const float w = ((float) W - 44 - 2 * 28) / 3; return { 22 + (float) i * (w + 28), 374, w, 8 }; }
juce::Rectangle<float> ObjectPanel::keep() const { return { 300, 414, 150, 40 }; }
void ObjectPanel::resized() { name.setBounds (22, 414, 266, 40); }

void ObjectPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); const auto m = getMouseXYRelative().toFloat(); auto over = [&m, this] (juce::Rectangle<float> b) { return isMouseOver() && b.contains (m); }; auto* b = layer(); const auto* o = b != nullptr ? b->own() : nullptr; const auto state = ed.proc.catcher.now();
    g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r, 14); card (g, r.reduced (3), 12, col::panel); g.setColour (col::line2); g.drawRoundedRectangle (r.reduced (3.5f), 12, 1);
    g.setColour (col::bright); g.setFont (Fonts::wordmark (13.5f)); g.drawText ("YOUR OBJECT", 22, 16, 150, 32, juce::Justification::centredLeft); label (g, "Layer " + juce::String (index + 1), { 176, 16, 80, 32 }, 12, false, soft);
    static const char* const buttons[] { "Use a recording", "Catch a hit" }; for (int i = 0; i < 2; ++i) { const bool on = i == 1 && (state == Catcher::Waiting || state == Catcher::Catching); card (g, button (i), 7, on ? model : over (button (i)) ? chipOn : chip); label (g, on ? state == Catcher::Waiting ? "Hit it now..." : "Listening..." : buttons[i], button (i), 12.5f, true, on ? col::bg : col::text, juce::Justification::centred); }
    if (over (shut())) card (g, shut(), 7, chipOn); { const auto c = shut().getCentre(); g.setColour (soft); g.drawLine (c.x - 5, c.y - 5, c.x + 5, c.y + 5, 1.6f); g.drawLine (c.x - 5, c.y + 5, c.x + 5, c.y - 5, 1.6f); }
    label (g, "Your hit", pic (0).translated (0, -26).withHeight (24), 12, true, col::text); if (! shape.empty()) label (g, juce::String (seconds, 1) + " s", pic (0).translated (0, -26).withHeight (24), 11.5f, false, soft, juce::Justification::centredRight);
    label (g, "How it rings", pic (1).translated (0, -26).withHeight (24), 12, true, col::text); if (o != nullptr) label (g, juce::String (o->count) + (o->count == 1 ? " tone" : " tones"), pic (1).translated (0, -26).withHeight (24), 11.5f, false, soft, juce::Justification::centredRight);
    for (int i = 0; i < 2; ++i) { g.setColour (well); g.fillRoundedRectangle (pic (i), 8); }
    if (shape.empty()) { g.setColour (soft); g.setFont (Fonts::ui (12.5f)); g.drawFittedText (o != nullptr ? "Drop another recording here to start again" : "Drop a recording of something being hit:\na gate, a glass, a saucepan, a radiator.\nOr catch one from a microphone track", pic (0).reduced (16).toNearestInt(), juce::Justification::centred, 4); }
    else { const auto q = pic (0).reduced (10, 14); const float w = q.getWidth() / (float) shape.size(); g.setColour (model); for (size_t i = 0; i < shape.size(); ++i) { const float h = juce::jmax (1.0f, shape[i] * q.getHeight() * 0.5f); g.fillRect (q.getX() + w * (float) i, q.getCentreY() - h, w * 0.7f, h * 2); } }
    if (o != nullptr) drawObject (g, pic (1).reduced (8, 4), b->modelSettings(), model, juce::Time::getMillisecondCounterHiRes() * 0.001, 0.7f, false); else label (g, "Its tones show here", pic (1), 12.5f, false, soft, juce::Justification::centred);
    label (g, said.isNotEmpty() ? said : o != nullptr ? "Main note: " + o->noteText() + ". It rings for " + juce::String (o->ring, 1) + " s" : juce::String(), { 22, 236, (float) W - 44, 24 }, 12.5f, false, said.isNotEmpty() ? col::warn : col::text);

    const bool has = o != nullptr; label (g, "Play it by", { 22, 266, 200, 22 }, 12, true, has ? col::text : col::dim); static const char* const ways[] { "Striking", "Bowing", "Blowing", "Scraping", "A guitar" }; const int ex = b != nullptr ? b->getChoice (L::pExciter) : 0; const bool scrapes = b != nullptr && ex == rig::ModelVoice::Bow && b->getBase (L::pRough) > 70;
    for (int i = 0; i < 5; ++i) { const bool on = has && (i == 0 ? ex == rig::ModelVoice::Hammer || ex == rig::ModelVoice::Pick : i == 1 ? ex == rig::ModelVoice::Bow && ! scrapes : i == 2 ? ex == rig::ModelVoice::Breath : i == 3 ? scrapes : ex == rig::ModelVoice::Layer); card (g, way (i), 7, on ? model : has && over (way (i)) ? chipOn : chip); label (g, ways[i], way (i), 12.5f, true, on ? col::bg : has ? col::text : col::dim, juce::Justification::centred); }
    static const char* const names[] { "Size", "Ring", "In tune" }; const int ps[] { L::pSize, L::pRing, L::pMorph };
    for (int i = 0; i < 3; ++i)
    {
        const auto q = bar (i); const float v = has ? b->getSpecs()[(size_t) ps[i]].toProportion (b->getBase (ps[i])) : 0.5f, x = has ? b->getBase (ps[i]) : 50; label (g, names[i], q.translated (0, -28).withHeight (22), 12.5f, true, has ? col::text : col::dim);
        const auto t = i == 0 ? x < 20 ? "Tiny" : x < 42 ? "Smaller" : x < 58 ? "As it is" : x < 80 ? "Bigger" : "Enormous" : i == 1 ? "" : x < 8 ? "As it is" : x < 55 ? "A little" : x < 92 ? "Mostly" : "Completely"; if (has) label (g, i == 1 ? b->formatValue (L::pRing, x) : juce::String (t), q.translated (0, -28).withHeight (22), 12, false, soft, juce::Justification::centredRight);
        g.setColour (col::line2); g.fillRoundedRectangle (q, 4); if (has) { g.setColour (model); g.fillRoundedRectangle (i == 0 ? q.withX (q.getX() + q.getWidth() * juce::jmin (v, 0.5f)).withWidth (q.getWidth() * std::abs (v - 0.5f)) : q.withWidth (q.getWidth() * v), 4); g.setColour (col::bright); g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre ({ q.getX() + q.getWidth() * v, q.getCentreY() })); }
    }
    card (g, keep(), 8, has ? over (keep()) ? model.brighter (0.15f) : model : chip); label (g, "Keep on the shelf", keep(), 13, true, has ? col::bg : col::dim, juce::Justification::centred); label (g, "Kept objects are in every project", { 464, 414, 160, 40 }, 11, false, soft);
}
void ObjectPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto at = e.position; if (shut().contains (at)) { if (onClose) onClose(); return; } if (button (0).contains (at)) { choose(); return; } if (button (1).contains (at)) { catchOne(); return; }
    auto* b = layer(); if (b == nullptr || b->own() == nullptr) { if (pic (0).contains (at)) choose(); return; } if (keep().contains (at)) { keepIt(); return; }
    if (pic (1).contains (at)) { tryIt(); return; } for (int i = 0; i < 3; ++i) if (bar (i).expanded (10, 12).contains (at)) { ed.engine().checkpoint(); sliding = i; mouseDrag (e); return; }
    for (int i = 0; i < 5; ++i) if (way (i).contains (at))
    {
        ed.engine().checkpoint(); using M = rig::ModelVoice; b->set (L::pExciter, (float) (i == 0 ? M::Hammer : i == 1 || i == 3 ? M::Bow : i == 2 ? M::Breath : M::Layer)); b->set (L::pRough, i == 3 ? 88.0f : i == 1 ? 26.0f : 24.0f); b->set (L::pChaos, i == 3 ? 34.0f : 0.0f); if (i < 4 && b->getChoice (L::pModBy) > 4) { b->set (L::pModBy, 0); }
        if (i == 4) { b->set (L::pModBy, 5); b->set (L::pModAmt, 70); hearMenu (ed, this, 0, [s = juce::Component::SafePointer<ObjectPanel> (this)] { if (s != nullptr) s->repaint(); }); }
        if (i == 0) struck (*b); b->touched(); ed.changed(); ed.rebuild(); if (i < 4) tryIt(); return;
    }
}
void ObjectPanel::mouseDrag (const juce::MouseEvent& e) { auto* b = layer(); if (sliding < 0 || b == nullptr) return; const int ps[] { L::pSize, L::pRing, L::pMorph }; const auto q = bar (sliding); b->set (ps[sliding], b->getSpecs()[(size_t) ps[sliding]].fromProportion (juce::jlimit (0.0f, 1.0f, (e.position.x - q.getX()) / q.getWidth()))); b->touched(); ed.changed(); repaint(); }
void ObjectPanel::mouseUp (const juce::MouseEvent&) { if (sliding >= 0) { sliding = -1; tryIt(); } }
juce::String ObjectPanel::getTooltip()
{
    const auto m = getMouseXYRelative().toFloat(); if (button (0).contains (m)) return "A sound file of something being hit once. You can drop one here too"; if (button (1).contains (m)) return "Waits for one loud hit on a track with a microphone, and keeps four seconds of it"; if (pic (1).contains (m)) return "Click to hear it";
    static const char* const t[] { "Bigger: more of it sounds below the note you play", "How long its main note rings", "Pulls its tones towards ones that agree with each other, so that it can play chords" }; for (int i = 0; i < 3; ++i) if (bar (i).expanded (10, 12).contains (m)) return t[i]; if (way (4).contains (m)) return "Another track drives it: play guitar through your garden gate"; return {};
}
} // namespace ts::ui
