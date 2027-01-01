#include "SynsmithEditor.h"
#include "UI/EffectPanel.h"
#include "UI/Inspector.h"
#include "UI/RangeStrip.h"
#include "Engine/Motion.h"

// The effects page: every layer's chain and the master's side by side, the one you are on open below, every effect there is.
namespace ts::ui
{
namespace
{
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
    or double-click to add it beside the one that is open. */
class FxBrowser : public juce::Component, public juce::TooltipClient
{
public:
    FxBrowser()
    {
        search.setTextToShowWhenEmpty ("Search effects", soft); search.setColour (juce::TextEditor::backgroundColourId, col::bg); search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack); search.setColour (juce::TextEditor::focusedOutlineColourId, wave); search.setIndents (9, 7);
        search.onTextChange = [this] { refilter(); };
        addAndMakeVisible (search);
        refilter();
    }
    std::function<void (rig::NodeType)> onAdd;
    struct Row { juce::String text; rig::NodeType type = rig::NodeType::Tuner; bool header = false; };
    std::vector<Row> rows;
    juce::TextEditor search;
    int scroll = 0, hover = -1;
    static constexpr int rowH = 25;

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
            rows.push_back ({ g, rig::NodeType::Tuner, true });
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
                g.setColour (wave);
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
        return rig::builtInBlurb (rows[(size_t) i].type) + "\nDrag onto a chain (onto an effect: replace it). Double-click: add it to the column you are on.";
    }
};
}

/** A small picture of what an effect does, from its own knobs: 0..1 up, x 0..1 across. */
float shapeOf (const rig::Block& b, float x)
{
    using T = rig::NodeType; const auto t = b.getType(); const float turn = juce::MathConstants<float>::twoPi;
    auto knob = [&b] (std::initializer_list<const char*> ids, float other) { for (auto* id : ids) if (const int i = b.indexOf (id); i >= 0) return b.getSpecs()[(size_t) i].toProportion (b.getBase (i)); return other; };
    if (auto* m = dynamic_cast<const rig::MotionBlock*> (&b))
    {
        const int n = m->stepCount(); const float at = x * (float) n, u = at - std::floor (at); const auto* lv = m->patternSteps();
        return 0.08f + 0.86f * lv[juce::jlimit (0, 15, (int) at)] * (1.0f - 0.65f * u);
    }
    if (t == T::Delay) { const float fb = 0.35f + 0.5f * knob ({ "feedback", "repeats" }, 0.5f), at = x * 7.0f, u = at - std::floor (at); return u < 0.14f ? 0.94f * std::pow (fb, std::floor (at) * 0.6f) : 0.05f; }
    if (t == T::Reverb || t == T::Cloud) { const float len = 0.15f + knob ({ "decay", "size", "time" }, 0.5f); const float e = x < 0.05f ? x * 20.0f : std::exp (-(x - 0.05f) * 1.7f / len); return t == T::Reverb ? 0.05f + 0.88f * e : 0.1f + 0.8f * std::abs (std::sin (x * 37.0f) * std::sin (x * 11.0f + 1.0f)); }
    if (t == T::Object) { float v = 0; int i = 0; for (float c : { 0.1f, 0.26f, 0.43f, 0.6f, 0.82f }) v = juce::jmax (v, std::exp (-std::pow ((x - c) * 60.0f, 2.0f)) * (1.0f - 0.16f * (float) i++)); return 0.06f + 0.88f * v; }
    if (b.getCategory() == rig::Category::Drive)
    {
        const float d = 1.0f + 7.0f * knob ({ "drive", "gain", "fuzz", "amount", "crush" }, 0.5f), y = std::sin (x * turn * 2.0f);
        if (t == T::Crusher) { const float q = 5.0f - 3.0f * (d - 1.0f) / 7.0f; return 0.5f + 0.42f * std::round (y * q) / q; }
        if (t == T::Punish) return 0.5f + 0.42f * std::sin (d * 0.45f * y);
        return 0.5f + 0.42f * std::tanh (d * y) / std::tanh (d);
    }
    if (b.getCategory() == rig::Category::Modulation) { const float r = 1.0f + 4.0f * knob ({ "rate", "speed" }, 0.3f), d = 0.15f + 0.3f * knob ({ "depth", "intensity" }, 0.6f); return 0.5f + d * std::sin (x * turn * r) + (t == T::Tremolo ? 0.0f : 0.08f * std::sin (x * turn * r * 2.3f)); }
    if (b.getVisual() == rig::Visual::Response) return juce::jlimit (0.04f, 0.96f, 0.5f + b.responseDb (20.0 * std::pow (1000.0, (double) x)) / 40.0f);
    const float k = 0.75f - 0.45f * knob ({ "ratio", "amount", "squeeze" }, 0.5f); return x < 0.5f ? 0.08f + x * 1.2f : 0.68f + (x - 0.5f) * k;
}

/** The effects: a column for each layer and one for the whole sound, side by side, each effect a tile; the one you click
    is open below. Drag from the list to add (onto a tile: replace it), drag a tile to reorder it or take it to another
    column, right-click one for replace / bypass / dice / move / remove. */
class FxPage : public Page
{
public:
    static constexpr int numColumns = layers::maxLayers + 1, masterAt = layers::maxLayers;
    explicit FxPage (SynsmithEditor& e) : Page (e)
    {
        browser.onAdd = [this] (rig::NodeType t) { addTo (chosen(), t, -1); };
        addAndMakeVisible (browser);
        for (int i = 0; i < numColumns; ++i) addAndMakeVisible (columns.add (new Column (*this, i)));
    }

    struct Column;
    struct Tile : juce::Component, juce::SettableTooltipClient
    {
        Tile (Column& c, rig::Block& b) : column (c), block (b), id (b.id) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip (rig::builtInBlurb (b.getType()) + "\nClick to open it below. Drag it to reorder, or to another column. Right-click for more"); }
        Column& column; rig::Block& block; const juce::String id;
        juce::Rectangle<float> light() const { return juce::Rectangle<float> (22, 22).withCentre ({ 15.0f, 15.0f }); }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat(); const bool open = column.owner.open == id, off = block.bypassed.load(); const auto c = rig::categoryColour (block.getCategory());
            card (g, r, 8, open ? juce::Colour (0xff28303B) : isMouseOver() ? col::raised : well); if (open) { g.setColour (c); g.drawRoundedRectangle (r.reduced (0.75f), 8, 1.5f); }
            const auto l = juce::Rectangle<float> (8, 8).withCentre (light().getCentre()); g.setColour (off ? soft : c); if (off) g.drawEllipse (l, 1.4f); else g.fillEllipse (l);
            auto top = r.reduced (0, 5).removeFromTop (20).withTrimmedLeft (27).withTrimmedRight (10); const auto n = rig::builtInShortName (block.getType());
            label (g, n, top, 12.5f, true, off ? soft : col::bright);
            if (const bool lk = column.owner.ed.isLocked ("fx:" + id); lk) label (g, "Locked", top, 11, false, col::warn, juce::Justification::centredRight);
            else { top.removeFromLeft (widthOf (n, 12.5f, true) + 8); if (top.getWidth() > 26) label (g, off ? "Off" : detail(), top, 11, false, soft, juce::Justification::centredRight); }
            const auto pic = r.reduced (11, 0).withTrimmedTop (27).withTrimmedBottom (8); if (pic.getHeight() < 8) return;
            rig::drawRangeMark (g, { r.getX() + 11, r.getBottom() - 6, r.getWidth() - 22, 3 }, block.rangeOn.load(), block.rangeLo.load(), block.rangeHi.load(), block.rangePart.load(), c.withAlpha (off ? 0.4f : 0.9f));
            juce::Path p; for (int i = 0; i <= 120; ++i) { const float x = (float) i / 120.0f; const juce::Point<float> q (pic.getX() + pic.getWidth() * x, pic.getBottom() - pic.getHeight() * juce::jlimit (0.0f, 1.0f, shapeOf (block, x))); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
            g.setColour (c.withAlpha (off ? 0.3f : 0.95f)); g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        }
        juce::String detail() const { auto d = block.getDetail(); if (d.isEmpty() || d.length() > 20) { const auto k = block.cardParams(); d = k.empty() ? juce::String() : block.formatValue (k[0], block.getBase (k[0])); } return d; }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) column.owner.panelMenu (block, column.index); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu() || e.mouseWasDraggedSinceMouseDown()) return;
            if (light().contains (e.position)) { column.owner.ed.engine().checkpoint(); block.bypassed = ! block.bypassed.load(); column.owner.ed.changed(); repaint(); return; }
            column.owner.show (id);
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() > 5 && ! e.mods.isPopupMenu()) if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c != nullptr && ! c->isDragAndDropActive()) c->startDragging ("ksfx:" + id, this); }
    };

    struct Column : juce::Component, juce::DragAndDropTarget
    {
        Column (FxPage& o, int i) : owner (o), index (i), master (i == masterAt), tools (o.ed, master ? juce::String ("fxchain") : "fxchain:" + juce::String (i))
        {
            addBtn.quiet = true;
            addBtn.onClick = [this]
            {
                juce::PopupMenu menu;
                addFxItems (menu, [safe = juce::Component::SafePointer<Column> (this)] (rig::NodeType t) { if (safe != nullptr) safe->owner.addTo (safe->index, t, -1); });
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn));
            };
            addBtn.setTooltip ("Add an effect at the end (or drag one from the list below)");
            view.setViewedComponent (&inner, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (7);
            inner.addAndMakeVisible (addBtn); addAndMakeVisible (tools); addAndMakeVisible (view);
        }
        FxPage& owner;
        const int index; const bool master;
        Tools tools;
        Press addBtn { "Add an effect" };
        juce::Viewport view;
        juce::Component inner;
        juce::OwnedArray<Tile> tiles;
        juce::String title; juce::Colour colour;
        bool there = false;
        int dropAt = -1, replaceAt = -1;

        bool isInterestedInDragSource (const SourceDetails& d) override { const auto s = d.description.toString(); return there && (s.startsWith ("ksfx:") || s.startsWith ("ksnew:")); }
        void itemDragMove (const SourceDetails& d) override
        {
            const auto p = inner.getLocalPoint (this, d.localPosition); const bool isNew = d.description.toString().startsWith ("ksnew:");
            int at = tiles.size(), rep = -1;
            for (int i = 0; i < tiles.size(); ++i)
            {
                const auto b = tiles[i]->getBounds();
                if (isNew && p.y > b.getY() + b.getHeight() / 4 && p.y < b.getBottom() - b.getHeight() / 4) { rep = i; at = -1; break; }
                if (p.y < b.getCentreY()) { at = i; break; }
            }
            if (at != dropAt || rep != replaceAt) { dropAt = at; replaceAt = rep; repaint(); }
        }
        void itemDragExit (const SourceDetails&) override { dropAt = replaceAt = -1; repaint(); }
        void itemDropped (const SourceDetails& d) override
        {
            const auto s = d.description.toString(); const int at = dropAt, rep = replaceAt;
            dropAt = replaceAt = -1; repaint();
            if (s.startsWith ("ksnew:"))
            {
                const auto t = rig::nodeTypeFromString (s.fromFirstOccurrenceOf ("ksnew:", false, false));
                if (rep >= 0 && rep < tiles.size()) owner.replaceWith (tiles[rep]->id, t); else owner.addTo (index, t, at);
            }
            else owner.moveTo (s.fromFirstOccurrenceOf ("ksfx:", false, false), index, at);
        }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            if (! there) { const float dashes[] { 5, 5 }; juce::Path p, d; p.addRoundedRectangle (r.reduced (1), 10); juce::PathStrokeType (1.0f).createDashedStroke (d, p, dashes, 2); g.setColour (col::line2); g.fillPath (d); label (g, "No layer " + juce::String (index + 1), r, 12, false, soft, juce::Justification::centred); return; }
            card (g, r); if (! master && index == owner.layerIndex()) { g.setColour (colour.withAlpha (0.55f)); g.drawRoundedRectangle (r.reduced (0.5f), 10, 1.0f); }
            g.setColour (colour); g.fillEllipse (13, 18, 8, 8);
            label (g, title, { 28, 11, r.getWidth() - 96, 22 }, 13, true, col::bright);
        }
        void paintOverChildren (juce::Graphics& g) override
        {
            if (replaceAt >= 0 && replaceAt < tiles.size())
            {
                const auto r = getLocalArea (&inner, tiles[replaceAt]->getBounds()).toFloat();
                g.setColour (wave.withAlpha (0.2f)); g.fillRoundedRectangle (r, 8); g.setColour (wave); g.drawRoundedRectangle (r.reduced (1), 8, 2); label (g, "Replace", r, 12, true, col::bright, juce::Justification::centred);
            }
            else if (dropAt >= 0)
            {
                int y = view.getY() + 1;
                if (dropAt < tiles.size()) y = getLocalArea (&inner, tiles[dropAt]->getBounds()).getY() - 3; else if (! tiles.isEmpty()) y = getLocalArea (&inner, tiles.getLast()->getBounds()).getBottom() + 3;
                g.setColour (wave); g.fillRoundedRectangle ((float) view.getX(), (float) juce::jlimit (view.getY(), view.getBottom() - 3, y) - 1.5f, (float) view.getWidth(), 3, 1.5f);
            }
        }
        void mouseDown (const juce::MouseEvent&) override { if (there && ! master && index != owner.layerIndex()) owner.ed.selectLayer (index); }
        void resized() override { tools.setBounds (getWidth() - 62, 8, 54, 28); view.setBounds (8, 42, getWidth() - 16, getHeight() - 50); layout(); }
        void layout()
        {
            const int n = tiles.size(), gap = 6, room = view.getHeight() - 32, h = n == 0 ? 0 : juce::jlimit (48, 68, room / n - gap), total = n * (h + gap) + 32, w = view.getWidth() - (total > view.getHeight() ? 9 : 0);
            inner.setSize (w, juce::jmax (view.getHeight(), total)); int y = 0;
            for (auto* t : tiles) { t->setBounds (0, y, w, h); y += h + gap; }
            addBtn.setBounds (0, y, w, 30);
        }
    };

    FxBrowser browser;
    juce::OwnedArray<Column> columns;
    std::unique_ptr<rig::EffectPanel> panel;
    juce::String open;                   // the effect shown below
    juce::Rectangle<int> below;

    int layerIndex() const { const int n = ed.layerCount(); return juce::jlimit (0, juce::jmax (0, n - 1), ed.proc.selectedLayer); }
    /** The column a double-click in the list adds to: the open effect's, else the selected layer's. */
    int chosen() const { for (auto* c : columns) for (auto* t : c->tiles) if (t->id == open) return c->index; return layerIndex(); }
    std::vector<rig::Block*> blocksFor (int column)
    {
        const auto v = layers::read (ed.engine());
        if (column == masterAt) return v.layers.empty() ? std::vector<rig::Block*>() : v.master;
        return v.isSplit() && column < (int) v.layers.size() ? v.layers[(size_t) column].fx : std::vector<rig::Block*>();
    }
    /** The chain to put an effect on (a layer's: the patch becomes layers if it isn't). */
    rig::Chain* chainFor (int column)
    {
        auto& eng = ed.engine();
        if (column == masterAt) return &eng.getRoot();
        if (layers::ensureLayered (eng) == nullptr) return nullptr;
        const auto v = layers::read (eng);
        return column < (int) v.layers.size() ? v.layers[(size_t) column].chain : nullptr;
    }
    /** Where in the chain the effect at position `at` goes (past the end: after the last effect, or at
        the chain's end when it has none - never in front of the layer's source). */
    int indexFor (const std::vector<rig::Block*>& list, int at, const rig::Chain& chain)
    {
        auto& eng = ed.engine();
        if (at >= 0 && at < (int) list.size()) return eng.locate (list[(size_t) at]->id).index;
        if (! list.empty()) return eng.locate (list.back()->id).index + 1;
        return (int) chain.nodes.size();
    }
    void later (std::function<void (FxPage&)> f) { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<FxPage> (this), f] { if (safe != nullptr) f (*safe); }); }

    void addTo (int column, rig::NodeType t, int at)
    {
        later ([column, t, at] (FxPage& p)
        {
            auto& eng = p.ed.engine(); rig::Engine::UndoGroup group (eng);
            auto* chain = p.chainFor (column); if (chain == nullptr) return;
            const int idx = p.indexFor (p.blocksFor (column), at, *chain);
            auto node = eng.createNode (t); p.open = node->id;
            eng.insert (std::move (node), *chain, idx); eng.markDirty(); p.ed.rebuild();
        });
    }
    void replaceWith (const juce::String& id, rig::NodeType t)
    {
        later ([id, t] (FxPage& p) { auto& eng = p.ed.engine(); eng.checkpoint(); auto node = eng.createNode (t); p.open = node->id; eng.replace (id, std::move (node), false); eng.markDirty(); p.ed.rebuild(); });
    }
    void moveTo (const juce::String& id, int column, int at)
    {
        later ([id, column, at] (FxPage& p)
        {
            auto& eng = p.ed.engine(); auto list = p.blocksFor (column); int from = -1;
            for (int i = 0; i < (int) list.size(); ++i) if (juce::String (list[(size_t) i]->id) == id) from = i;
            if (from >= 0 && (at == from || at == from + 1 || (at < 0 && from == (int) list.size() - 1))) return;
            rig::Engine::UndoGroup group (eng);
            auto* chain = p.chainFor (column); if (chain == nullptr) return;
            list = p.blocksFor (column);
            eng.move (id, *chain, p.indexFor (list, at, *chain)); eng.markDirty(); p.ed.rebuild();
        });
    }
    void remove (const juce::String& id) { later ([id] (FxPage& p) { p.ed.engine().checkpoint(); p.ed.engine().remove (id); p.ed.engine().markDirty(); p.ed.rebuild(); }); }
    void panelMenu (rig::Block& b, int column)
    {
        const juce::String id (b.id); juce::Component::SafePointer<FxPage> safe (this); juce::PopupMenu m, rep, to;
        addFxItems (rep, [safe, id] (rig::NodeType t) { if (safe != nullptr) safe->replaceWith (id, t); }, b.getType());
        m.addSectionHeader (b.getName()); m.addSubMenu ("Replace with", rep);
        m.addItem (b.bypassed.load() ? "Turn on" : "Bypass", [safe, id] { if (safe != nullptr) if (auto* blk = dynamic_cast<rig::Block*> (safe->ed.engine().findNode (id))) { safe->ed.engine().checkpoint(); blk->bypassed = ! blk->bypassed.load(); safe->ed.engine().markDirty(); safe->repaint(); } });
        const bool locked = ed.isLocked ("fx:" + id);
        m.addItem ("Roll the dice", ! locked, false, [safe, id] { if (safe != nullptr) safe->ed.roll ("fx:" + id); });
        m.addItem (locked ? "Unlock (the dice may change it)" : "Lock (the dice leave it alone)", [safe, id] { if (safe != nullptr) { safe->ed.toggleLock ("fx:" + id); safe->repaint(); } });
        m.addItem ("Duplicate", [safe, id] { if (safe == nullptr) return; safe->ed.engine().checkpoint(); safe->ed.engine().duplicate (id); safe->ed.engine().markDirty(); safe->ed.rebuild(); });
        for (int i = 0; i < numColumns; ++i) if (i != column && columns[i]->there) to.addItem (i == masterAt ? juce::String ("Master") : columns[i]->title, [safe, id, i] { if (safe != nullptr) safe->moveTo (id, i, -1); });
        m.addSubMenu ("Move to", to); m.addSeparator();
        m.addItem ("Remove", [safe, id] { if (safe != nullptr) safe->remove (id); });
        m.showMenuAsync (juce::PopupMenu::Options());
    }

    void forget (rig::Node& n) override
    {
        if (panel != nullptr && &panel->getBlock() == &n) panel.reset();
        for (auto* c : columns) for (int i = c->tiles.size(); --i >= 0;) if (&c->tiles[i]->block == &n) c->tiles.remove (i);
    }
    /** Opens one below. */
    void show (const juce::String& id)
    {
        open = id; panel.reset(); rig::Block* b = nullptr; int column = -1;
        for (auto* c : columns) for (auto* t : c->tiles) if (t->id == open) { b = &t->block; column = c->index; }
        if (b == nullptr) { open.clear(); for (int i : { layerIndex(), 0, 1, 2, 3, (int) masterAt }) if (b == nullptr && ! columns[i]->tiles.isEmpty()) { b = &columns[i]->tiles[0]->block; open = b->id; column = i; } }
        if (b != nullptr)
        {
            const juce::String at (b->id); rig::EffectPanel::Host h; h.engine = &ed.engine();
            h.roll = [this, at] { ed.roll ("fx:" + at); };
            h.isLocked = [this, at] { return ed.isLocked ("fx:" + at); };
            h.setLocked = [this, at] (bool) { ed.toggleLock ("fx:" + at); repaint(); };
            h.beginEdit = [this] { ed.engine().checkpoint(); };
            h.edited = [this] { ed.engine().markDirty(); repaint(); };
            h.paramMenu = [this, b] (int param, juce::Component* anchor) { rig::showKnobMenu (ed.engine(), *b, b->id, param, anchor, {}); };
            h.onRemove = [this, at] { remove (at); };
            h.panelMenu = [this, b, column] { panelMenu (*b, column); };
            h.relayout = [this] { resized(); };
            panel = std::make_unique<rig::EffectPanel> (*b, h, std::make_unique<rig::FxDisplay> (ed.engine(), *b)); addAndMakeVisible (*panel);
        }
        resized(); repaint(); for (auto* c : columns) c->repaint();
    }

    void build() override
    {
        const auto v = layers::read (ed.engine()); const int n = (int) v.layers.size();
        for (auto* c : columns)
        {
            c->tiles.clear(); c->there = c->master || c->index < n; c->view.setVisible (c->there); c->tools.setVisible (c->there);
            c->title = c->master ? juce::String ("Master") : c->there ? juce::String (c->index + 1) + "  " + layerName (*v.layers[(size_t) c->index].source) : juce::String();
            c->colour = c->master ? col::bright : c->there ? of (v.layers[(size_t) c->index].source) : soft;
            if (c->there) for (auto* b : blocksFor (c->index)) c->inner.addAndMakeVisible (c->tiles.add (new Tile (*c, *b)));
            c->layout(); c->repaint();
        }
        show (open);
    }
    void resized() override
    {
        const int w = (1252 - 4 * 10) / 5; for (auto* c : columns) c->setBounds (14 + c->index * (w + 10), 0, w, 300);
        below = { 14, 310, 1252, 403 }; browser.setBounds (below.withTrimmedLeft (below.getWidth() - 212));
        if (panel != nullptr) { auto r = below.withTrimmedRight (222); panel->setBounds (r.withHeight (juce::jmin (r.getHeight(), juce::jmax (r.getHeight(), panel->heightFor (r.getWidth()))))); }
    }
    void paint (juce::Graphics& g) override
    {
        if (panel != nullptr) return;
        const auto r = below.withTrimmedRight (222).toFloat(); card (g, r);
        label (g, "No effects yet. Drag one up from the list, or click a column's dice.", r, 13, false, soft, juce::Justification::centred);
    }
    int ticks = 0;
    void tick() override { if (++ticks % 6 != 0) return; for (auto* c : columns) { c->tools.repaint(); for (auto* t : c->tiles) t->repaint(); } }
};
}
std::unique_ptr<Page> makeEffectsPage (SynsmithEditor& e) { return std::make_unique<FxPage> (e); }
} // namespace ts::ui
