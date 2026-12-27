#include "Library.h"
#include "Engine/PatchKit.h"

namespace ts::library
{
namespace kit = rig::patchkit;
#include "LibraryTrims.inc"

const std::vector<Object>& objects()
{
    // kinds: 0 bars and plates, 1 bells and gongs, 2 strings and cables, 3 skins, 4 pipes and throats, 5 springs and chains
    static const std::vector<Object> o {
        { "Bowed girder", 0, "morph=12;size=78;material=86;stiff=54;ring=14;body=30;force=66;rough=42;chaos=30;exciter=Bow;place=13;earl=31;earr=77" },
        { "Struck girder", 0, "morph=8;size=82;material=86;stiff=50;ring=18;body=36;force=74;rough=30;chaos=14;exciter=Hammer;place=11;earl=28;earr=80" },
        { "Thunder sheet", 0, "morph=100;size=88;material=84;stiff=38;ring=11;body=10;force=88;rough=55;chaos=48;exciter=Hammer;place=30;earl=22;earr=71" },
        { "Bone marimba", 0, "morph=0;size=22;material=30;stiff=46;ring=5;body=46;force=52;rough=18;chaos=2;exciter=Hammer;place=46;earl=34;earr=68" },
        { "Glass plate", 0, "morph=72;size=30;material=57;stiff=56;ring=7;body=6;force=40;rough=8;chaos=6;exciter=Pick;place=24;earl=27;earr=79" },
        { "Breathing hull", 0, "morph=64;size=96;material=78;stiff=42;ring=20;body=72;force=44;rough=38;chaos=26;exciter=Breath;place=20;earl=24;earr=83" },

        { "Cathedral bell", 1, "morph=6;size=70;material=72;stiff=50;ring=26;body=24;force=58;rough=12;chaos=4;exciter=Hammer;place=15;earl=30;earr=74" },
        { "Tam-tam", 1, "morph=96;size=76;material=73;stiff=44;ring=24;body=12;force=72;rough=26;chaos=12;exciter=Hammer;place=33;earl=26;earr=77" },
        { "Bowed gong", 1, "morph=80;size=72;material=74;stiff=46;ring=30;body=18;force=58;rough=30;chaos=22;exciter=Bow;place=21;earl=22;earr=81" },
        { "Glass lung", 1, "morph=48;size=34;material=58;stiff=52;ring=9;body=8;force=52;rough=22;chaos=34;exciter=Breath;place=17;earl=24;earr=76" },
        { "Cracked bell", 1, "morph=30;size=56;material=66;stiff=62;ring=9;body=20;force=76;rough=46;chaos=62;exciter=Hammer;place=12;earl=33;earr=72" },
        { "Ice bowls", 1, "morph=22;size=16;material=55;stiff=58;ring=12;body=4;force=30;rough=6;chaos=8;exciter=Pick;place=27;earl=29;earr=81" },

        { "Bass wire", 2, "morph=18;size=58;material=84;stiff=40;ring=9;body=34;force=72;rough=22;chaos=10;exciter=Pick;place=14;earl=21;earr=36" },
        { "Bridge cable", 2, "morph=92;size=86;material=86;stiff=62;ring=22;body=38;force=70;rough=30;chaos=24;exciter=Hammer;place=9;earl=17;earr=43" },
        { "Loose string on steel", 2, "morph=26;size=60;material=82;stiff=42;ring=8;body=26;force=82;rough=48;chaos=74;exciter=Pick;place=16;earl=20;earr=39" },
        { "Bowed cable", 2, "morph=60;size=70;material=86;stiff=55;ring=16;body=48;force=64;rough=46;chaos=32;exciter=Bow;place=11;earl=19;earr=41" },
        { "Gut and bone", 2, "morph=4;size=36;material=22;stiff=34;ring=7;body=60;force=56;rough=24;chaos=12;exciter=Pick;place=24;earl=28;earr=45" },

        { "War drum", 3, "morph=22;size=72;material=30;stiff=46;ring=6;body=66;force=90;rough=34;chaos=6;exciter=Hammer;place=24;earl=31;earr=70" },
        { "Room-sized membrane", 3, "morph=100;size=98;material=46;stiff=40;ring=14;body=58;force=82;rough=30;chaos=10;exciter=Hammer;place=19;earl=24;earr=78" },
        { "Blown skin", 3, "morph=76;size=66;material=36;stiff=44;ring=10;body=52;force=48;rough=52;chaos=36;exciter=Breath;place=28;earl=26;earr=75" },
        { "Tin skin", 3, "morph=54;size=20;material=84;stiff=66;ring=3.5;body=16;force=70;rough=40;chaos=30;exciter=Pick;place=22;earl=30;earr=72" },

        { "Iron flue", 4, "morph=0;size=62;material=80;stiff=48;ring=2;body=24;force=58;rough=26;chaos=18;exciter=Breath;place=20;earl=22;earr=64" },
        { "Bone flute", 4, "morph=8;size=18;material=30;stiff=56;ring=1;body=10;force=44;rough=44;chaos=24;exciter=Breath;place=20;earl=30;earr=58" },
        { "Giant's throat", 4, "morph=100;size=78;material=24;stiff=34;ring=1.4;body=46;force=66;rough=52;chaos=44;exciter=Breath;place=20;earl=26;earr=60" },
        { "Choir of pipes", 4, "morph=62;size=40;material=48;stiff=52;ring=1.8;body=20;force=46;rough=16;chaos=20;exciter=Breath;place=20;earl=24;earr=66" },
        { "Struck pipe", 4, "morph=0;size=54;material=88;stiff=50;ring=5;body=30;force=76;rough=30;chaos=0;exciter=Hammer;place=20;earl=20;earr=70" },

        { "Garage spring", 5, "morph=6;size=58;material=86;stiff=44;ring=9;body=22;force=66;rough=20;chaos=14;exciter=Hammer;place=12;earl=25;earr=74" },
        { "Anchor chain", 5, "morph=100;size=80;material=80;stiff=50;ring=4;body=44;force=78;rough=58;chaos=52;exciter=Hammer;place=21;earl=22;earr=79" },
        { "Bowed spring", 5, "morph=20;size=50;material=84;stiff=58;ring=12;body=28;force=54;rough=34;chaos=40;exciter=Bow;place=16;earl=27;earr=76" },
        { "Rattling links", 5, "morph=84;size=24;material=83;stiff=60;ring=2.2;body=12;force=60;rough=62;chaos=70;exciter=Pick;place=25;earl=20;earr=82" } };
    return o;
}

static const char* const objectKnobs[] { "kind", "morph", "size", "material", "stiff", "ring", "body", "force", "rough", "chaos", "exciter", "place", "earl", "earr" };

bool applyObject (rig::LayerBlock& b, const juce::String& name, juce::StringArray* problems)
{
    for (auto& o : objects())
        if (name.equalsIgnoreCase (o.name))
        {
            b.set (rig::LayerBlock::pSource, 1.0f);
            b.set (rig::LayerBlock::pKind, (float) o.kind);
            for (auto& [id, v] : kit::list (o.settings, ";")) kit::set (b, id, v, problems, o.name);
            return true;
        }
    if (problems != nullptr) problems->add ("no object called '" + name + "'");
    return false;
}

juce::String objectName (const rig::LayerBlock& b)
{
    using L = rig::LayerBlock;
    struct Mark { int param; float value, weight; bool choice; };
    // read once: the strip asks this for every layer it draws
    static const std::vector<std::vector<Mark>> marks = []
    {
        std::vector<std::vector<Mark>> all;
        L t;
        for (auto& o : objects())
        {
            applyObject (t, o.name);
            std::vector<Mark> m;
            for (auto& [id, v] : kit::list (o.settings, ";"))
                if (const int i = t.indexOf (id); i >= 0)
                {
                    const auto& s = t.getSpecs()[(size_t) i];
                    m.push_back ({ i, s.isChoice() ? t.getBase (i) : s.toProportion (t.getBase (i)), id == "morph" || id == "material" ? 1.4f : 0.6f, s.isChoice() });
                }
            all.push_back (std::move (m));
        }
        return all;
    }();
    float best = 1.0e9f; juce::String name;
    const int kind = juce::roundToInt (b.getBase (L::pKind));
    for (size_t k = 0; k < marks.size(); ++k)
    {
        if (objects()[k].kind != kind) continue;
        float d = 0;
        for (auto& m : marks[k])
        {
            if (m.choice) { d += std::abs (b.getBase (m.param) - m.value) < 0.5f ? 0.0f : 0.5f; continue; }
            const float x = b.getSpecs()[(size_t) m.param].toProportion (b.getBase (m.param)) - m.value;
            d += m.weight * x * x;
        }
        if (d < best) { best = d; name = objects()[k].name; }
    }
    return name;
}

//==============================================================================
static juce::File minesFile (bool filter)
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Synsmith").getChildFile (filter ? "Filter envelopes.txt" : "Loudness envelopes.txt");
}

static std::vector<Envelope> mine (bool filter)
{
    std::vector<Envelope> out;
    juce::StringArray lines; lines.addLines (minesFile (filter).loadFileAsString());
    for (auto& l : lines)
    {
        const auto t = juce::StringArray::fromTokens (l, "\t", "");
        if (t.size() < 10) continue;
        Envelope e; e.category = "Mine"; e.name = t[0]; e.mine = true;
        e.a = t[1].getFloatValue(); e.d = t[2].getFloatValue(); e.s = t[3].getFloatValue(); e.r = t[4].getFloatValue();
        e.curve = t[5].getFloatValue(); e.punch = t[6].getFloatValue(); e.amount = t[9].getFloatValue();
        out.push_back (e);
    }
    return out;
}

static void writeMine (const std::vector<Envelope>& v, bool filter)
{
    juce::String s;
    for (auto& e : v)
        s << e.name.replaceCharacter ('\t', ' ') << "\t" << e.a << "\t" << e.d << "\t" << e.s << "\t" << e.r << "\t" << e.curve << "\t" << e.punch << "\t0\t5\t" << e.amount << "\n";
    minesFile (filter).getParentDirectory().createDirectory();
    minesFile (filter).replaceWithText (s);
}

void keep (Envelope e, bool filter)
{
    auto v = mine (filter);
    v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& x) { return x.name.equalsIgnoreCase (e.name); }), v.end());
    v.push_back (e);
    writeMine (v, filter);
}
void forget (const juce::String& name, bool filter)
{
    auto v = mine (filter);
    v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& x) { return x.name.equalsIgnoreCase (name); }), v.end());
    writeMine (v, filter);
}

std::vector<Envelope> envelopes (bool filter)
{
    static const std::vector<Envelope> loud {
        { "Struck", "Needle", 0.1f, 90, 0, 60, 0, 60 }, { "Struck", "Hammer", 0.1f, 420, 0, 260, 0, 45 }, { "Struck", "Anvil", 0.5f, 1400, 0, 900, 0, 70 }, { "Struck", "Door slam", 1, 240, 12, 500, 0, 85 },
        { "Struck", "Long ring", 0.5f, 9000, 0, 6000, 0, 20 }, { "Struck", "Detonation", 0.1f, 3200, 8, 3800, 0, 100 },
        { "Held", "Organ", 4, 100, 100, 90 }, { "Held", "Slab", 1, 600, 78, 180, 0, 40 }, { "Held", "Bowed", 180, 500, 88, 420, -30 }, { "Held", "Brass weight", 60, 380, 72, 240, 30, 25 },
        { "Held", "Tight bass", 0.8f, 340, 82, 60, 0, 30 }, { "Held", "Let it hang", 8, 1200, 85, 5200 },
        { "Swells", "Slow tide", 3800, 2400, 86, 6500, 40 }, { "Swells", "Dawn", 9000, 4000, 90, 12000, 55 }, { "Swells", "Reverse", 1400, 120, 0, 90, 100 }, { "Swells", "Riser", 7800, 200, 100, 140, 100 },
        { "Swells", "Inhale", 1900, 1500, 30, 2600, 20 }, { "Swells", "Fog bank", 6000, 9000, 60, 16000, 10 },
        { "Struck", "Click", 0.1f, 28, 0, 20, 0, 80 }, { "Struck", "Thud", 0.3f, 180, 0, 140, 0, 60 }, { "Struck", "Slab drop", 0.1f, 2200, 0, 2400, 0, 90 }, { "Struck", "Reverb tail", 0.5f, 5200, 0, 5200, 0, 40 },
        { "Held", "Machine", 2, 400, 100, 170, 0, 30 }, { "Held", "Stab", 1, 260, 40, 180, 0, 60 }, { "Held", "Tremolando", 90, 700, 82, 700, 10 } };
    static const std::vector<Envelope> filt {
        { "Bites", "Snap", 0.1f, 130, 0, 90, 0, 0, 70 }, { "Bites", "Pluck", 0.5f, 420, 0, 260, 0, 0, 60 }, { "Bites", "Acid bite", 0.5f, 240, 12, 120, 0, 0, 85 }, { "Bites", "Bark", 14, 300, 28, 200, 0, 0, 65 },
        { "Bites", "Chew", 60, 180, 10, 220, 0, 0, 75 }, { "Bites", "Knock", 0.1f, 40, 0, 40, 0, 0, 100 },
        { "Opens", "Curtain", 2600, 1800, 80, 2400, 0, 0, 60 }, { "Opens", "Sunrise", 9000, 4000, 90, 9000, 0, 0, 70 }, { "Opens", "Yawn", 900, 1600, 35, 1800, 0, 0, 60 }, { "Opens", "Furnace door", 340, 2600, 45, 900, 0, 0, 80 },
        { "Opens", "Late bloom", 5200, 900, 100, 3000, 0, 0, 50 }, { "Opens", "Riser", 7800, 300, 100, 200, 0, 0, 95 },
        { "Closes", "Sinking", 1, 5200, 0, 4000, 0, 0, 60 }, { "Closes", "Dying light", 40, 12000, 6, 9000, 0, 0, 75 }, { "Closes", "Shut", 1, 700, 0, 300, 0, 0, -70 }, { "Closes", "Undertow", 2200, 5000, 20, 6000, 0, 0, -55 },
        { "Closes", "Duck", 0.5f, 380, 0, 200, 0, 0, -90 },
        { "Still", "Flat", 1, 100, 100, 300, 0, 0, 0 }, { "Still", "Lift", 1, 100, 100, 400, 0, 0, 30 }, { "Still", "After the key", 1, 100, 50, 6000, 0, 0, 45 } };
    auto v = filter ? filt : loud;
    for (auto& e : mine (filter)) v.push_back (e);
    return v;
}

juce::StringArray envelopeCategories (bool filter)
{
    juce::StringArray c;
    for (auto& e : envelopes (filter)) c.addIfNotAlreadyThere (e.category);
    c.addIfNotAlreadyThere ("Mine");
    return c;
}

void apply (rig::LayerBlock& b, const Envelope& e, bool filter)
{
    using L = rig::LayerBlock;
    if (filter) { b.set (L::pEAtk, e.a); b.set (L::pEDec, e.d); b.set (L::pESus, e.s); b.set (L::pERel, e.r); b.set (L::pFEnv, e.amount); return; }
    b.set (L::pAAtk, e.a); b.set (L::pADec, e.d); b.set (L::pASus, e.s); b.set (L::pARel, e.r);
    b.set (L::pCurve, e.curve); b.set (L::pPunch, e.punch);
}

Envelope read (const rig::LayerBlock& b, bool filter)
{
    using L = rig::LayerBlock;
    Envelope e;
    e.category = "Mine"; e.mine = true;
    if (filter) { e.a = b.getBase (L::pEAtk); e.d = b.getBase (L::pEDec); e.s = b.getBase (L::pESus); e.r = b.getBase (L::pERel); e.amount = b.getBase (L::pFEnv); return e; }
    e.a = b.getBase (L::pAAtk); e.d = b.getBase (L::pADec); e.s = b.getBase (L::pASus); e.r = b.getBase (L::pARel);
    e.curve = b.getBase (L::pCurve); e.punch = b.getBase (L::pPunch);
    return e;
}

//==============================================================================
static juce::File rhythmsFile() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Synsmith").getChildFile ("Rhythms.txt"); }
static std::vector<Rhythm> myRhythms()
{
    std::vector<Rhythm> out;
    juce::StringArray lines; lines.addLines (rhythmsFile().loadFileAsString());
    for (auto& l : lines)
    {
        const auto t = juce::StringArray::fromTokens (l, "\t", "");
        if (t.size() < 10) continue;
        out.push_back ({ "Mine", t[0], t[1], t[2], t[3], t[4].getIntValue() == 1, t[5].getFloatValue(), t[6].getFloatValue(), t[7].getFloatValue(), t[8].getFloatValue(), t[9].getFloatValue(), true });
    }
    return out;
}
static void writeRhythms (const std::vector<Rhythm>& v)
{
    juce::String s;
    for (auto& x : v) s << x.name.replaceCharacter ('\t', ' ') << "\t" << x.steps << "\t" << x.notes << "\t" << x.rate << "\t" << (x.strike ? 1 : 0) << "\t" << x.swing << "\t" << x.length << "\t" << x.shape << "\t" << x.chance << "\t" << x.depth << "\n";
    rhythmsFile().getParentDirectory().createDirectory(); rhythmsFile().replaceWithText (s);
}
void keep (const Rhythm& x) { auto v = myRhythms(); v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& y) { return y.name.equalsIgnoreCase (x.name); }), v.end()); v.push_back (x); writeRhythms (v); }
void forgetRhythm (const juce::String& n) { auto v = myRhythms(); v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& y) { return y.name.equalsIgnoreCase (n); }), v.end()); writeRhythms (v); }

std::vector<Rhythm> rhythms()
{
    static const std::vector<Rhythm> shelf {
        // chopped: the sound goes on underneath
        { "Pulses", "Engine", "1 .7 .85 .7", "", "1/16", false, 0, 80, 60 }, { "Pulses", "Tank tread", "1 .8", "", "1/8", false, 0, 78, 55 }, { "Pulses", "Heartbeat", "1 .7 0 0 0 0 0 0", "", "1/8", false, 20, 90, 60 },
        { "Pulses", "Triplet gate", "1 .6 .8", "", "1/8T", false, 0, 62, 30 }, { "Pulses", "Slow breath", "1", "", "1/1", false, 0, 100, 88, 100, 70 }, { "Pulses", "Flutter", "1 .6", "", "1/32", false, 0, 70, 45, 100, 85 }, { "Pulses", "Sidechain", "0 .5 .85 1", "", "1/16", false, 0, 100, 0 },
        { "Machines", "Press room", "1 0 0 .6 0 .3 1 0 0 .6 0 0 1 .4 .4 0", "", "1/16", false, 0, 70, 30 }, { "Machines", "Conveyor", "1 .2 .5 .2 .7 .2 .5 .2", "", "1/16", false, 0, 60, 20 }, { "Machines", "Rail yard", "1 1 0 1 1 0 .6 0", "", "1/16", false, 0, 55, 40 },
        { "Machines", "Turbine", ".1 .2 .3 .4 .5 .6 .7 .8 .9 1 .8 .6 .4 .3 .2 .1", "", "1/16", false, 0, 100, 0 }, { "Machines", "Slammed door", "1 0 0 0 0 0 0 0 0 0 .7 0 0 0 0 0", "", "1/16", false, 0, 100, 80 }, { "Machines", "Relay", "1 1 1 0 1 1 0 1 1 1 0 0 1 0 1 0", "", "1/32", false, 0, 50, 0 },
        { "Broken", "Limp", "1 0 .6 0 .9 0 0", "", "1/16", false, 0, 80, 35 }, { "Broken", "Five legs", "1 .3 .8 .3 0", "", "1/16", false, 0, 70, 30 }, { "Broken", "Stumble", "1 0 0 .8 0 0 .9 0 .5 .5 0", "", "1/16", false, 0, 75, 30 },
        { "Broken", "Bad wiring", "1 .4 .6 .2 .7 .5 .3 .6 .9 .3 .5 .2 .8 .6 .4 .7", "", "1/16", false, 0, 45, 10, 35 }, { "Broken", "Distress call", "1 0 1 0 1 0 0 1 1 1 0 0 1 0 1 0", "", "1/16", false, 0, 90, 0 }, { "Broken", "Skipping record", "1 1 1 1 0 0 0 .5", "", "1/32", false, 0, 70, 0 },
        // struck: the held keys are played again on every step
        { "Beats", "Four to the floor", "1 0 0 0", "", "1/16", true, 0, 90 }, { "Beats", "Off beat", "0 0 1 0", "", "1/16", true, 0, 60 }, { "Beats", "Back beat", "0 0 0 0 1 0 0 0", "", "1/16", true, 0, 90 },
        { "Beats", "Half time", "1 0 0 0 0 0 0 0 0 0 .5 0 0 0 0 0", "", "1/16", true, 0, 100 }, { "Beats", "Doom", "1 0 0 .7 0 0 1 0 0 0 1 0 0 .6 0 0", "", "1/16", true, 0, 100 }, { "Beats", "March", "1 0 .4 .4 .8 0 .4 0", "", "1/16", true, 0, 80 },
        { "Beats", "Hats", ".9 .3 .6 .3", "", "1/16", true, 12, 40 }, { "Beats", "Loose hats", "1 .4 .7 .5 .9 .3 .8 .6 1 .4 .6 .5 .9 .5 .7 .8", "", "1/16", true, 22, 40, 30, 60 }, { "Beats", "Double time", "1 .5 .7 .5", "", "1/32", true, 0, 60 }, { "Beats", "Tresillo", "1 0 0 .8 0 0 .9 0", "", "1/16", true, 0, 80 },
        { "War drums", "Gallop", "1 0 .6 .7", "", "1/16", true, 0, 80 }, { "War drums", "Trailer", "1 0 0 0 .5 0 .6 0 1 0 0 .7 .4 .5 .7 .9", "", "1/16", true, 0, 90 }, { "War drums", "Six feet", "1 0 .4 .7 .4 .4", "", "1/8", true, 0, 90 }, { "War drums", "Taiko line", "1 .3 .3 .8 .3 .3 .9 .3 1 .3 .3 .8 .5 .6 .8 1", "", "1/16", true, 0, 80 },
        { "War drums", "Seven eight", "1 0 .5 0 .9 0 .4 .6 0 .9 0 .5 .4 .6", "", "1/16", true, 0, 80 }, { "War drums", "Ratchet", "1 .8 .6 .5 .4 .3 .2 0 0 0 0 0 1 .7 .9 0", "", "1/32", true, 0, 60 }, { "War drums", "Roll in", ".1 .15 .2 .25 .3 .35 .4 .45 .5 .55 .6 .7 .75 .8 .9 1", "", "1/16", true, 0, 70 }, { "War drums", "Quintuplet walk", "1 .4 .7 .4 .5", "", "1/8", true, 0, 80 },
        // with notes: one key plays the line
        { "Lines", "Doom riff", "1 0 .8 0 1 0 0 .8 0 .9 0 .8 1 0 .7 0", "0 0 0 0 1 0 0 0 0 -2 0 0 3 0 1 0", "1/8", true, 0, 85 }, { "Lines", "Octaves", "1 .6 .8 .6", "0 12 0 12", "1/16", true, 0, 55 }, { "Lines", "Crawl", "1 .5 .7 .5 .9 .5 .7 .5", "0 0 1 0 0 3 1 0", "1/16", true, 0, 60 },
        { "Lines", "Descent", "1 .7 .8 .7 .9 .7 .8 .7", "12 11 8 7 5 3 1 0", "1/8", true, 0, 80 }, { "Lines", "Fifth wheel", "1 .6 .6 .9 .6 .6 .8 .6", "0 7 12 0 7 12 0 7", "1/16", true, 0, 60 }, { "Lines", "Drop tune", "1 1 0 1 1 0 1 0 1 1 0 1 0 1 1 0", "0 0 0 0 0 0 1 0 0 0 0 -2 0 -2 1 0", "1/16", true, 0, 55 }, { "Lines", "Toms down", "1 0 .9 0 .9 0 1 .8", "12 0 7 0 3 0 0 0", "1/16", true, 0, 90 } };
    auto v = shelf;
    for (auto& x : myRhythms()) v.push_back (x);
    return v;
}

void apply (rig::Block& b, int base, const Rhythm& x)
{
    using R = rig::RhythmIds;
    const auto s = juce::StringArray::fromTokens (x.steps, " ", ""), n = juce::StringArray::fromTokens (x.notes, " ", "");
    if (dynamic_cast<rig::LayerBlock*> (&b) != nullptr) { b.set (base + R::On, 1); b.set (base + R::From, 0); }
    b.set (base + R::Mode, x.strike ? 1.0f : 0.0f); b.set (base + R::Rate, (float) juce::jmax (0, rig::rhythmRates().indexOf (x.rate))); b.set (base + R::Steps, (float) juce::jlimit (1, 16, s.size()));
    b.set (base + R::Swing, x.swing); b.set (base + R::Depth, x.depth); b.set (base + R::Length, x.length); b.set (base + R::Shape, x.shape); b.set (base + R::Chance, x.chance);
    // past its end a pattern goes on as it began, for when the Steps knob makes it longer
    for (int i = 0; i < 16; ++i) { b.set (base + R::L1 + i, s[i % juce::jmax (1, s.size())].getFloatValue()); b.set (base + R::P1 + i, n.isEmpty() ? 0.0f : n[i % n.size()].getFloatValue()); }
}

Rhythm readRhythm (const rig::Block& b, int base)
{
    using R = rig::RhythmIds;
    Rhythm x; x.category = "Mine"; x.mine = true;
    juce::StringArray s, n; bool any = false;
    const int steps = juce::jlimit (1, 16, juce::roundToInt (b.getBase (base + R::Steps)));
    for (int i = 0; i < steps; ++i) { s.add (juce::String (b.getBase (base + R::L1 + i), 2)); const int p = juce::roundToInt (b.getBase (base + R::P1 + i)); any = any || p != 0; n.add (juce::String (p)); }
    x.steps = s.joinIntoString (" "); if (any) x.notes = n.joinIntoString (" ");
    x.rate = rig::rhythmRates()[juce::roundToInt (b.getBase (base + R::Rate))]; x.strike = b.getBase (base + R::Mode) > 0.5f;
    x.swing = b.getBase (base + R::Swing); x.length = b.getBase (base + R::Length); x.shape = b.getBase (base + R::Shape); x.chance = b.getBase (base + R::Chance); x.depth = b.getBase (base + R::Depth);
    return x;
}

/** "beat", "steps", "notes" and "follow" in a patch: true if it was one of those. */
static bool rhythmWord (rig::Block& b, int base, const juce::String& id, const juce::String& v, juce::StringArray* problems, const juce::String& at)
{
    using R = rig::RhythmIds;
    const auto t = juce::StringArray::fromTokens (v, " ", "");
    if (id == "beat")
    {
        for (auto& x : rhythms()) if (! x.mine && x.name.equalsIgnoreCase (v)) { apply (b, base, x); return true; }
        if (problems != nullptr) problems->add (at + ": no rhythm '" + v + "'");
        return true;
    }
    if (id == "steps") { b.set (base + R::Steps, (float) t.size()); for (int i = 0; i < 16; ++i) b.set (base + R::L1 + i, t[i % t.size()].getFloatValue()); return true; }
    if (id == "notes") { for (int i = 0; i < 16; ++i) b.set (base + R::P1 + i, t[i % t.size()].getFloatValue()); return true; }
    if (id == "follow") { b.set (base + R::On, 1); kit::set (b, "rfrom", v, problems, at); return true; }
    return false;
}

/** The knobs of a section of the master are named, so it is on. */
static const char* sectionOf (const juce::String& id)
{
    static const std::map<juce::String, const char*> m { { "dirt", "dirton" }, { "drive", "dirton" }, { "tone", "dirton" }, { "dirtmix", "dirton" }, { "ftype", "filteron" }, { "cutoff", "filteron" }, { "res", "filteron" }, { "fenv", "filteron" },
        { "warble", "tapeon" }, { "flutter", "tapeon" }, { "age", "tapeon" }, { "hiss", "tapeon" }, { "drops", "tapeon" }, { "squeeze", "glueon" }, { "weight", "glueon" }, { "mono", "glueon" }, { "width", "glueon" },
        { "vmode", "playon" }, { "glide", "playon" }, { "analog", "playon" }, { "tune", "playon" } };
    const auto it = m.find (id); return it == m.end() ? nullptr : it->second;
}

//==============================================================================
int initSound() { static const int i = juce::jmax (0, names().indexOf ("Init")); return i; }
const juce::StringArray& names() { static const juce::StringArray n = [] { juce::StringArray s; for (auto& p : patches()) s.add (p.name); return s; }(); return n; }
const juce::StringArray& categories() { static const juce::StringArray n = [] { juce::StringArray s; for (auto& p : patches()) s.addIfNotAlreadyThere (p.category); return s; }(); return n; }
juce::StringArray tagsOf (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) patches().size())) return {};
    auto t = juce::StringArray::fromTokens (patches()[(size_t) i].tags, ",", "");
    t.trim(); t.removeEmptyStrings();
    return t;
}
const juce::StringArray& tags()
{
    static const juce::StringArray all = []
    {
        std::map<juce::String, int> n;
        for (int i = 0; i < (int) patches().size(); ++i) for (auto& t : tagsOf (i)) ++n[t];
        std::vector<std::pair<int, juce::String>> v;
        for (auto& [t, c] : n) v.push_back ({ -c, t });
        std::sort (v.begin(), v.end());
        juce::StringArray s; for (auto& [c, t] : v) s.add (t);
        return s;
    }();
    return all;
}

float trim (const juce::String& name) { for (auto& t : libraryTrims) if (name == t.name) return t.db; return 0.0f; }

std::unique_ptr<rig::Chain> build (rig::Engine& e, int index, juce::StringArray* problems)
{
    const auto& p = patches()[(size_t) juce::jlimit (0, (int) patches().size() - 1, index)];
    auto c = std::make_unique<rig::Chain>();
    auto split = std::make_unique<rig::Split>();
    split->setMode (rig::SplitMode::Parallel);
    split->autoGainSum = false;
    int li = 0;
    for (auto* text : p.layers)
    {
        const juce::String t (text), at = juce::String (p.name) + " > layer " + juce::String (++li);
        auto branch = std::make_unique<rig::Split::Branch>();
        branch->chain = std::make_unique<rig::Chain>();
        branch->level = 1.0f;
        auto node = e.createNode (rig::NodeType::Layer);
        auto& b = *dynamic_cast<rig::LayerBlock*> (node.get());
        branch->chain->nodes.push_back (std::move (node));
        const auto kv = kit::list (t.upToFirstOccurrenceOf ("~", false, false), ";");
        for (auto& [id, v] : kv)
        {
            juce::String err;
            if (id == "wave") { if (! b.loadWave (v, err) && problems != nullptr) problems->add (at + ": " + err); }
            else if (id == "object") { if (! applyObject (b, v, problems) && problems != nullptr) problems->add (at); }
            else if (id == "env" || id == "fenvelope")
            {
                bool ok = false;
                for (auto& x : envelopes (id != "env")) if (! x.mine && x.name.equalsIgnoreCase (v)) { apply (b, x, id != "env"); ok = true; break; }
                if (! ok && problems != nullptr) problems->add (at + ": no envelope '" + v + "'");
            }
        }
        for (auto& [id, v] : kv) if (id != "wave" && id != "object" && id != "env" && id != "fenvelope" && ! rhythmWord (b, rig::LayerBlock::pRhythm, id, v, problems, at)) kit::set (b, id, v, problems, at);
        kit::effects (*branch->chain, e, t.fromFirstOccurrenceOf ("~", false, false), problems, at);
        split->branches.push_back (std::move (branch));
    }
    auto* sp = split.get();
    c->nodes.push_back (std::move (split));
    {
        auto node = e.createNode (rig::NodeType::Master);
        auto& m = *dynamic_cast<rig::MasterBlock*> (node.get());
        for (auto& [id, v] : kit::list (p.master, ";"))
        {
            if (const auto* on = sectionOf (id)) m.set (m.indexOf (on), 1);
            if (id == "fenvelope") { for (auto& x : envelopes (true)) if (! x.mine && x.name.equalsIgnoreCase (v)) { m.set (rig::MasterBlock::pEAtk, x.a); m.set (rig::MasterBlock::pEDec, x.d); m.set (rig::MasterBlock::pESus, x.s); m.set (rig::MasterBlock::pERel, x.r); m.set (rig::MasterBlock::pFEnv, x.amount); } continue; }
            if (! rhythmWord (m, rig::MasterBlock::pRhythm, id, v, problems, juce::String (p.name) + " > master")) kit::set (m, id, v, problems, juce::String (p.name) + " > master");
        }
        c->nodes.push_back (std::move (node));
    }
    kit::effects (*c, e, p.fx, problems, p.name);
    // the level: on the last drive after the layers if there is one (what goes into it changes its sound), else on them
    if (const float db = trim (p.name); std::abs (db) > 0.01f)
    {
        rig::Block* out = nullptr; int param = -1;
        for (auto& n : c->nodes)
            if (auto* b = dynamic_cast<rig::Block*> (n.get()); b != nullptr && b->getType() != rig::NodeType::Master && b->getCategory() == rig::Category::Drive)
                for (auto* id : { "out", "level" }) if (const int i = b->indexOf (id); i >= 0) { out = b; param = i; break; }
        float left = db;
        if (out != nullptr) { const float was = out->getBase (param); out->set (param, was + db); left -= out->getBase (param) - was; }
        if (std::abs (left) > 0.05f) for (auto& br : sp->branches)
            if (auto* l = dynamic_cast<rig::LayerBlock*> (br->chain->nodes.front().get())) l->set (rig::LayerBlock::pVLevel, l->getBase (rig::LayerBlock::pVLevel) + left);
    }
    return c;
}

void applyMoves (rig::Engine& e, int index, juce::StringArray* problems)
{
    const auto& p = patches()[(size_t) juce::jlimit (0, (int) patches().size() - 1, index)];
    const juce::String where (p.name);
    auto complain = [&] (const juce::String& s) { if (problems != nullptr) problems->add (where + ": " + s); };
    std::vector<rig::LayerBlock*> layers; std::vector<rig::Block*> fx; std::vector<rig::Chain*> chains; rig::Block* section = nullptr;
    for (auto& n : e.getRoot().nodes)
    {
        if (auto* sp = dynamic_cast<rig::Split*> (n.get())) { for (auto& b : sp->branches) if (! b->chain->nodes.empty()) if (auto* l = dynamic_cast<rig::LayerBlock*> (b->chain->nodes.front().get())) { layers.push_back (l); chains.push_back (b->chain.get()); } }
        else if (auto* b = dynamic_cast<rig::Block*> (n.get())) { if (b->getType() == rig::NodeType::Master) section = b; else fx.push_back (b); }
    }
    {
        const juce::ScopedLock sl (e.getLock());
        e.mods.resetToDefaults();
    }
    auto& play = e.mods.play;
    for (auto& [id, v] : kit::list (p.play, ";"))
    {
        if (id == "path")
        {
            const auto t = juce::StringArray::fromTokens (v, " ", "");
            const int n = juce::jmin (rig::PlayBlock::maxPath, t.size() / 2);
            for (int i = 0; i < n; ++i) { play.set (rig::PlayBlock::pPathX1 + i, t[i * 2].getFloatValue()); play.set (rig::PlayBlock::pPathY1 + i, t[i * 2 + 1].getFloatValue()); }
            play.set (rig::PlayBlock::pCount, (float) n);
            play.set (rig::PlayBlock::pFollow, 1.0f);
        }
        else kit::set (play, id, v, problems, where + " > play");
    }
    for (auto& unit : juce::StringArray::fromTokens (p.moves, "|", ""))
    {
        const auto head = unit.upToFirstOccurrenceOf (":", false, false).trim(), rest = unit.fromFirstOccurrenceOf (":", false, false);
        if (head.isEmpty()) continue;
        static const std::map<juce::String, int> ids { { "lfo1", 0 }, { "lfo2", 1 }, { "lfo3", 2 }, { "env1", 3 }, { "env2", 4 }, { "env3", 5 }, { "steps", 6 }, { "path1", 9 }, { "path2", 10 }, { "path3", 11 },
                                                       { "chaos", 12 }, { "velocity", 13 }, { "wheel", 14 }, { "pressure", 15 }, { "key", 16 }, { "random", 17 } };
        const auto it = ids.find (head);
        if (it == ids.end()) { complain ("no movement '" + head + "'"); continue; }
        auto& m = e.mods.source (it->second);
        for (auto& [id, v] : kit::list (rest.upToFirstOccurrenceOf (">", false, false), ","))
        {
            if (id == "points" || id == "values")
            {
                const auto t = juce::StringArray::fromTokens (v, " ", "");
                if (id == "values") { m.set (rig::SeqMod::pSteps, (float) t.size()); for (int i = 0; i < juce::jmin (16, t.size()); ++i) m.set (rig::SeqMod::pStep1 + i, t[i].getFloatValue()); }
                else for (int i = 0; i < rig::PathMod::points; ++i)
                {
                    // any number of points, spread over the seventeen
                    const float x = (float) i / (float) (rig::PathMod::points - 1) * (float) juce::jmax (0, t.size() - 1);
                    const int k = juce::jmin ((int) x, juce::jmax (0, t.size() - 2)); const float f = x - (float) k;
                    m.set (rig::PathMod::pPoint1 + i, t[k].getFloatValue() * (1.0f - f) + t[juce::jmin (k + 1, t.size() - 1)].getFloatValue() * f);
                }
            }
            else kit::set (m, id, v, problems, where + " > " + head);
        }
        for (auto& [target, amount] : kit::list (rest.fromFirstOccurrenceOf (">", false, false), ","))
        {
            const auto a = target.upToFirstOccurrenceOf (".", false, false); auto pid = target.fromFirstOccurrenceOf (".", false, false);
            rig::Block* b = nullptr;
            if (a == "play") b = &play;
            else if (a == "master") b = section;
            else if (a.startsWith ("L") && juce::isPositiveAndBelow (a.substring (1).getIntValue() - 1, (int) layers.size())) 
            {
                const auto k = (size_t) (a.substring (1).getIntValue() - 1);
                b = layers[k];
                // "L1.cloud.size": an effect on the layer
                if (pid.contains ("."))
                {
                    b = nullptr; const auto kind = pid.upToFirstOccurrenceOf (".", false, false); pid = pid.fromFirstOccurrenceOf (".", false, false);
                    for (auto& n : chains[k]->nodes) if (auto* f = dynamic_cast<rig::Block*> (n.get()); f != nullptr && b == nullptr && rig::nodeTypeToString (f->getType()) == kind) b = f;
                }
            }
            else if (a.startsWith ("fx") && juce::isPositiveAndBelow (a.substring (2).getIntValue() - 1, (int) fx.size())) b = fx[(size_t) (a.substring (2).getIntValue() - 1)];
            else if (ids.count (a) > 0) b = &e.mods.source (ids.at (a));
            const int i = b != nullptr ? b->indexOf (pid) : -1;
            if (i < 0) { complain ("nothing to move at '" + target + "'"); continue; }
            e.addModRoute (it->second, b->id, i, amount.getFloatValue());
        }
    }
}

void load (rig::Engine& e, int index)
{
    index = juce::jlimit (0, (int) patches().size() - 1, index);
    e.installRig (build (e, index), patches()[(size_t) index].name, [&e, index] { applyMoves (e, index); });
}
} // namespace ts::library
