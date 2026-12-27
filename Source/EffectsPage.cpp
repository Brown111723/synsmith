#include "SynsmithEditor.h"
#include "UI/EffectPanel.h"
#include "UI/Inspector.h"

// The effects page: every effect there is, the layer's own chain, the master chain.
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
    or double-click to add it to the layer's chain. */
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
        return rig::builtInBlurb (rows[(size_t) i].type) + "\nDrag onto a chain (onto an effect: replace it). Double-click: add to the layer.";
    }
};
}

/** The effects: the selected layer's own chain; the master chain (every
    layer goes through it); the list of every effect on the right. Drag from the list to add (onto an effect: replace it), drag a panel's title to
    reorder or move it between the chains, right-click a panel for replace / bypass / dice / move / remove. */
class FxPage : public Page
{
public:
    explicit FxPage (SynsmithEditor& e) : Page (e), layerCol (*this, false), masterCol (*this, true)
    {
        browser.onAdd = [this] (rig::NodeType t) { addTo (false, t, -1); };
        addAndMakeVisible (browser);
        addAndMakeVisible (layerCol);
        addAndMakeVisible (masterCol);
    }

    struct Column : juce::Component, juce::DragAndDropTarget
    {
        Column (FxPage& o, bool m) : owner (o), master (m), tools (o.ed, m ? "fxchain" : "fxchain:0")
        {
            addBtn.onClick = [this]
            {
                juce::PopupMenu menu;
                addFxItems (menu, [safe = juce::Component::SafePointer<Column> (this)] (rig::NodeType t) { if (safe != nullptr) safe->owner.addTo (safe->master, t, -1); });
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn));
            };
            addBtn.setTooltip ("Add an effect at the end of this chain (or drag one from the list)");
            addAndMakeVisible (addBtn);
            addAndMakeVisible (tools);
            view.setViewedComponent (&inner, false);
            view.setScrollBarsShown (true, false);
            addAndMakeVisible (view);
        }
        FxPage& owner;
        const bool master;
        Tools tools;
        Press addBtn { "Add" };
        juce::Viewport view;
        juce::Component inner;
        juce::OwnedArray<rig::EffectPanel> panels;
        juce::String title, sub;
        int dropAt = -1, replaceAt = -1;

        bool isInterestedInDragSource (const SourceDetails& d) override
        {
            const auto s = d.description.toString();
            return s.startsWith ("ksfx:") || s.startsWith ("ksnew:");
        }
        void itemDragMove (const SourceDetails& d) override
        {
            const auto p = inner.getLocalPoint (this, d.localPosition);
            const bool isNew = d.description.toString().startsWith ("ksnew:");
            int at = panels.size(), rep = -1;
            for (int i = 0; i < panels.size(); ++i)
            {
                const auto b = panels[i]->getBounds();
                if (isNew && p.y > b.getY() + b.getHeight() / 4 && p.y < b.getBottom() - b.getHeight() / 4) { rep = i; at = -1; break; }
                if (p.y < b.getCentreY()) { at = i; break; }
            }
            if (at != dropAt || rep != replaceAt) { dropAt = at; replaceAt = rep; repaint(); }
        }
        void itemDragExit (const SourceDetails&) override { dropAt = replaceAt = -1; repaint(); }
        void itemDropped (const SourceDetails& d) override
        {
            const auto s = d.description.toString();
            const int at = dropAt, rep = replaceAt;
            dropAt = replaceAt = -1;
            repaint();
            if (s.startsWith ("ksnew:"))
            {
                const auto t = rig::nodeTypeFromString (s.fromFirstOccurrenceOf ("ksnew:", false, false));
                if (rep >= 0 && rep < panels.size()) owner.replaceWith (panels[rep]->getBlock().id, t);
                else owner.addTo (master, t, at);
            }
            else owner.moveTo (s.fromFirstOccurrenceOf ("ksfx:", false, false), master, at);
        }
        void paint (juce::Graphics& g) override
        {
            ui::card (g, getLocalBounds().toFloat()); label (g, title, getLocalBounds().toFloat().reduced (14, 8).removeFromTop (22), 14, true, master ? col::bright : of (owner.ed.layer()));
            g.setColour (soft);
            g.setFont (Fonts::ui (12.0f));
            g.drawText (sub, getLocalBounds().reduced (14, 8).removeFromTop (22).withTrimmedLeft (juce::GlyphArrangement::getStringWidthInt (Fonts::ui (14.0f, true), title) + 10).withTrimmedRight (140),
                        juce::Justification::centredLeft);
            if (panels.isEmpty())
            {
                g.setColour (col::muted);
                g.setFont (Fonts::ui (12.5f));
                g.drawFittedText (master ? "No master effects.\nDrag one here from the list: every layer goes through it."
                                         : "This layer has no effects of its own.\nDrag one here from the list (or roll the chain's dice).",
                                  view.getBounds().reduced (20), juce::Justification::centred, 3);
            }
        }
        void paintOverChildren (juce::Graphics& g) override
        {
            if (replaceAt >= 0 && replaceAt < panels.size())
            {
                auto r = getLocalArea (&inner, panels[replaceAt]->getBounds()).toFloat().getIntersection (view.getBounds().toFloat());
                g.setColour (wave.withAlpha (0.16f));
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (wave);
                g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
                g.setFont (Fonts::ui (13.0f, true));
                g.drawText ("REPLACE", r, juce::Justification::centred);
            }
            else if (dropAt >= 0)
            {
                int y = view.getY() + 2;
                if (dropAt < panels.size()) y = getLocalArea (&inner, panels[dropAt]->getBounds()).getY() - 4;
                else if (! panels.isEmpty()) y = getLocalArea (&inner, panels.getLast()->getBounds()).getBottom() + 4;
                y = juce::jlimit (view.getY(), view.getBottom() - 3, y);
                g.setColour (wave);
                g.fillRoundedRectangle ((float) view.getX() + 4.0f, (float) y - 1.5f, (float) view.getWidth() - 8.0f, 3.0f, 1.5f);
            }
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            auto h = r.removeFromTop (24);
            addBtn.setBounds (h.removeFromRight (64));
            h.removeFromRight (6);
            tools.setBounds (h.removeFromRight (52).withSizeKeepingCentre (52, 24));
            r.removeFromTop (6);
            view.setBounds (r);
            layout();
        }
        void layout()
        {
            const int gap = 8, w0 = view.getWidth();
            auto total = [&] (int w) { int t = 0; for (auto* p : panels) t += p->heightFor (w) + gap; return t; };
            const int w = w0 - (total (w0) > view.getHeight() ? 10 : 0);
            inner.setSize (w, juce::jmax (view.getHeight(), total (w)));
            int y = 0;
            for (auto* p : panels) { const int ph = p->heightFor (w); p->setBounds (0, y, w, ph); y += ph + gap; }
        }
    };

    FxBrowser browser;
    Column layerCol, masterCol;
    juce::Rectangle<int> hintR;

    int layerIndex()
    {
        const auto v = layers::read (ed.engine());
        return v.layers.empty() ? 0 : juce::jlimit (0, (int) v.layers.size() - 1, ed.proc.selectedLayer);
    }
    std::vector<rig::Block*> blocksFor (bool master)
    {
        const auto v = layers::read (ed.engine());
        if (v.layers.empty()) return master ? std::vector<rig::Block*>() : std::vector<rig::Block*>();
        if (master) return v.master;
        return v.isSplit() ? v.layers[(size_t) layerIndex()].fx : std::vector<rig::Block*>();
    }
    /** The chain to put an effect on (the layer's: the patch becomes layers if it isn't). */
    rig::Chain* chainFor (bool master)
    {
        auto& eng = ed.engine();
        if (master) return &eng.getRoot();
        if (layers::ensureLayered (eng) == nullptr) return nullptr;
        const auto v = layers::read (eng);
        return v.layers.empty() ? nullptr : v.layers[(size_t) layerIndex()].chain;
    }
    /** Where in the chain the effect at panel position `at` goes (past the end: after the last effect, or at
        the chain's end when it has none - never in front of the layer's source). */
    int indexFor (const std::vector<rig::Block*>& list, int at, const rig::Chain& chain)
    {
        auto& eng = ed.engine();
        if (at >= 0 && at < (int) list.size()) return eng.locate (list[(size_t) at]->id).index;
        if (! list.empty()) return eng.locate (list.back()->id).index + 1;
        return (int) chain.nodes.size();
    }

    void addTo (bool master, rig::NodeType t, int at)
    {
        juce::Component::SafePointer<FxPage> safe (this);
        juce::MessageManager::callAsync ([safe, master, t, at]
        {
            if (safe == nullptr) return;
            auto& eng = safe->ed.engine();
            rig::Engine::UndoGroup group (eng);
            auto* chain = safe->chainFor (master);
            if (chain == nullptr) return;
            const int idx = safe->indexFor (safe->blocksFor (master), at, *chain);
            eng.insert (eng.createNode (t), *chain, idx);
            eng.markDirty();
            safe->ed.rebuild();
        });
    }
    void replaceWith (const juce::String& id, rig::NodeType t)
    {
        juce::Component::SafePointer<FxPage> safe (this);
        juce::MessageManager::callAsync ([safe, id, t]
        {
            if (safe == nullptr) return;
            auto& eng = safe->ed.engine();
            eng.checkpoint();
            eng.replace (id, eng.createNode (t), false);
            eng.markDirty();
            safe->ed.rebuild();
        });
    }
    void moveTo (const juce::String& id, bool master, int at)
    {
        juce::Component::SafePointer<FxPage> safe (this);
        juce::MessageManager::callAsync ([safe, id, master, at]
        {
            if (safe == nullptr) return;
            auto& eng = safe->ed.engine();
            auto list = safe->blocksFor (master);
            int from = -1;
            for (int i = 0; i < (int) list.size(); ++i) if (juce::String (list[(size_t) i]->id) == id) from = i;
            if (from >= 0 && (at == from || at == from + 1 || (at < 0 && from == (int) list.size() - 1))) return;
            rig::Engine::UndoGroup group (eng);
            auto* chain = safe->chainFor (master);
            if (chain == nullptr) return;
            list = safe->blocksFor (master);
            eng.move (id, *chain, safe->indexFor (list, at, *chain));
            eng.markDirty();
            safe->ed.rebuild();
        });
    }
    void remove (const juce::String& id)
    {
        juce::Component::SafePointer<FxPage> safe (this);
        juce::MessageManager::callAsync ([safe, id]
        {
            if (safe == nullptr) return;
            safe->ed.engine().checkpoint();
            safe->ed.engine().remove (id);
            safe->ed.engine().markDirty();
            safe->ed.rebuild();
        });
    }
    void panelMenu (rig::Block& b, bool master)
    {
        const juce::String id (b.id);
        juce::Component::SafePointer<FxPage> safe (this);
        juce::PopupMenu m, rep;
        addFxItems (rep, [safe, id] (rig::NodeType t) { if (safe != nullptr) safe->replaceWith (id, t); }, b.getType());
        m.addSectionHeader (b.getName());
        m.addSubMenu ("Replace with", rep);
        m.addItem (b.bypassed.load() ? "Turn on" : "Bypass", [safe, id]
        {
            if (safe == nullptr) return;
            if (auto* blk = dynamic_cast<rig::Block*> (safe->ed.engine().findNode (id)))
            {
                safe->ed.engine().checkpoint();
                blk->bypassed = ! blk->bypassed.load();
                safe->ed.engine().markDirty();
                safe->repaint();
            }
        });
        const bool locked = ed.isLocked ("fx:" + id);
        m.addItem ("Roll the dice", ! locked, false, [safe, id] { if (safe != nullptr) safe->ed.roll ("fx:" + id); });
        m.addItem (locked ? "Unlock (the dice may change it)" : "Lock (the dice leave it alone)", [safe, id] { if (safe != nullptr) safe->ed.toggleLock ("fx:" + id); });
        m.addItem ("Duplicate", [safe, id] { if (safe == nullptr) return; safe->ed.engine().checkpoint(); safe->ed.engine().duplicate (id); safe->ed.engine().markDirty(); safe->ed.rebuild(); });
        m.addItem (master ? "Move to layer " + juce::String (layerIndex() + 1) : "Move to master", [safe, id, master] { if (safe != nullptr) safe->moveTo (id, ! master, -1); });
        m.addSeparator();
        m.addItem ("Remove", [safe, id] { if (safe != nullptr) safe->remove (id); });
        m.showMenuAsync (juce::PopupMenu::Options());
    }

    void forget (rig::Node& n) override
    {
        for (auto* c : { &layerCol, &masterCol })
            for (int i = c->panels.size(); --i >= 0;) if (&c->panels[i]->getBlock() == &n) c->panels.remove (i);
    }

    void build() override
    {
        const int li = layerIndex();
        const auto v = layers::read (ed.engine());
        layerCol.title = "Layer " + juce::String (li + 1);
        layerCol.sub = v.layers.empty() ? juce::String() : layerName (*v.layers[(size_t) li].source) + "  -  this layer only";
        layerCol.tools.key = "fxchain:" + juce::String (li);
        masterCol.title = "Master";
        masterCol.sub = v.layers.size() > 1 ? "every layer goes through it" : "after the sound";
        for (auto* c : { &layerCol, &masterCol })
        {
            c->panels.clear();
            for (auto* b : blocksFor (c->master))
            {
                const juce::String id (b->id);
                const bool master = c->master;
                rig::EffectPanel::Host h;
                h.engine = &ed.engine();
                h.roll = [this, id] { ed.roll ("fx:" + id); };
                h.isLocked = [this, id] { return ed.isLocked ("fx:" + id); };
                h.setLocked = [this, id] (bool) { ed.toggleLock ("fx:" + id); };
                h.beginEdit = [this] { ed.engine().checkpoint(); };
                h.edited = [this] { ed.engine().markDirty(); };
                h.paramMenu = [this, b] (int param, juce::Component* anchor) { rig::showKnobMenu (ed.engine(), *b, b->id, param, anchor, {}); };
                h.onRemove = [this, id] { remove (id); };
                h.panelMenu = [this, b, master] { panelMenu (*b, master); };
                h.dragDescription = "ksfx:" + id;
                h.relayout = [c] { c->layout(); };
                auto* p = c->panels.add (new rig::EffectPanel (*b, h, std::make_unique<rig::FxDisplay> (ed.engine(), *b)));
                c->inner.addAndMakeVisible (p);
            }
            c->layout();
            c->repaint();
        }
        resized();
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 0).withTrimmedBottom (14);
        hintR = r.removeFromBottom (22);
        r.removeFromBottom (4);
        browser.setBounds (r.removeFromRight (200));
        r.removeFromRight (10);
        const int w = (r.getWidth() - 10) / 2;
        layerCol.setBounds (r.removeFromLeft (w));
        r.removeFromLeft (10);
        masterCol.setBounds (r);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (soft);
        g.setFont (Fonts::ui (12.0f));
        g.drawText ("Drag an effect from the list: between effects to add it, onto one to replace it. Drag a title to reorder or move between chains. Right-click an effect for more.",
                    hintR, juce::Justification::centredLeft);
    }
    void tick() override { layerCol.tools.repaint(); masterCol.tools.repaint(); }
};
}
std::unique_ptr<Page> makeEffectsPage (SynsmithEditor& e) { return std::make_unique<FxPage> (e); }
} // namespace ts::ui
