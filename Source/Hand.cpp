#include "Hand.h"
#include <algorithm>

namespace ts
{
void Hand::prepare (double rate, int block)
{
    sr = rate; in.assign ((size_t) juce::jmax (16, block), 0.0f); wl = in; wr = in; pitch.prepare (sr); fast = slow = body = loudest = peak = bending = bendTo = lastPitch = vel = 0; air = air2 = air3 = pickFast = pickSlow = 0; since = 1 << 28; quietFor = steady = away = tail = 0; pending = false; numOn = 0; held.fill (false); cut = 20000; z[0][0] = z[0][1] = z[1][0] = z[1][1] = room = 0; shut = 1;
    verb.setSampleRate (sr); verb.reset(); juce::Reverb::Parameters p; p.roomSize = 0.88f; p.damping = 0.55f; p.wetLevel = 0.42f; p.dryLevel = 0; p.width = 1; verb.setParameters (p);
}

void Hand::start (juce::MidiBuffer& m, int at, double beat, float note) noexcept
{
    stop (m, at, beat); const int shift = octave.load (std::memory_order_relaxed) * 12; base = std::round (note); const int v = juce::jlimit (1, 127, juce::roundToInt (22 + 105 * vel));
    auto put = [&] (int k)
    {
        k = juce::jlimit (0, 127, k + shift); if (numOn >= (int) on.size()) return; m.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) v), at); on[(size_t) numOn] = k; openKept[(size_t) numOn] = -1;
        if (const juce::SpinLock::ScopedTryLockType sl (lock); beat >= 0 && sl.isLocked() && keptCount < (int) keep.size()) { keep[(size_t) keptCount] = { beat, beat + 0.25, k, v }; openKept[(size_t) numOn] = keptCount++; }
        ++numOn;
    };
    if (listen.load (std::memory_order_relaxed) == Rhythm) { bool any = false; for (int k = 0; k < 128; ++k) if (held[(size_t) k]) { any = true; put (k); } if (! any) put (root.load (std::memory_order_relaxed)); }
    else put ((int) base);
    noteNow.store (numOn > 0 ? on[0] : -1); pending = false; away = 0; age = 0;
}
void Hand::stop (juce::MidiBuffer& m, int at, double beat) noexcept
{
    for (int i = 0; i < numOn; ++i)
    {
        m.addEvent (juce::MidiMessage::noteOff (1, on[(size_t) i]), at);
        if (const int k = openKept[(size_t) i]; k >= 0) if (const juce::SpinLock::ScopedTryLockType sl (lock); sl.isLocked() && k < keptCount && beat > keep[(size_t) k].on) keep[(size_t) k].off = beat;
    }
    numOn = 0; noteNow.store (-1);
}

bool Hand::before (juce::MidiBuffer& m, int n, double ppq, double bpm) noexcept
{
    if (! ear.set()) { if (numOn > 0) stop (m, 0, -1); bending = 0; return false; }
    if ((int) in.size() < n) return false;
    ear.begin (n); ear.read (in.data(), n); const float fsr = (float) sr;
    // the song began again: what is kept begins again
    if (ppq >= 0 && (lastBeat < 0 || ppq < lastBeat - 0.01)) if (const juce::SpinLock::ScopedTryLockType sl (lock); sl.isLocked()) { keptCount = 0; openKept.fill (-1); }
    lastBeat = ppq;
    const int how = listen.load (std::memory_order_relaxed);
    if (how == Rhythm)
    {
        // the keys wait for the hands
        juce::MidiBuffer rest; for (const auto e : m) { const auto x = e.getMessage(); if (x.isNoteOn()) held[(size_t) x.getNoteNumber()] = true; else if (x.isNoteOff()) held[(size_t) x.getNoteNumber()] = false; else { if (x.isAllNotesOff() || x.isAllSoundOff()) held.fill (false); rest.addEvent (x, e.samplePosition); } } m.swapWith (rest);
    }
    const float fu = 1 - std::exp (-1 / (0.0008f * fsr)), fd = 1 - std::exp (-1 / (0.020f * fsr)), su = 1 - std::exp (-1 / (0.018f * fsr)), sd = 1 - std::exp (-1 / (0.16f * fsr)), bu = 1 - std::exp (-1 / (0.004f * fsr)), bd = 1 - std::exp (-1 / (0.05f * fsr)), fall = std::exp (-1 / (12.0f * fsr)); const float airA = 1 - std::exp (-6.2831853f * 2600 / fsr); const double perSample = bpm / 60.0 / sr;
    for (int i = 0; i < n; ++i)
    {
        const float x = in[(size_t) i], a = std::abs (x); const double beat = ppq >= 0 ? ppq + i * perSample : -1.0; fast += (a - fast) * (a > fast ? fu : fd); slow += (fast - slow) * (fast > slow ? su : sd); body += (a - body) * (a > body ? bu : bd); loudest = juce::jmax (a, loudest * fall, 0.02f); ++since; ++age;
        // (the pick itself, too: a muted note under one that rings is hardly louder, but it is brighter)
        air += (x - air) * airA; const float up1 = x - air; air2 += (up1 - air2) * airA; const float up2 = up1 - air2; air3 += (up2 - air3) * airA; const float hi = std::abs (up2 - air3); pickFast += (hi - pickFast) * (hi > pickFast ? fu : fd); pickSlow += (pickFast - pickSlow) * (pickFast > pickSlow ? su : sd);
        const float gate = juce::jmax (0.0016f, loudest * 0.012f);
        // a strike
        if ((fast > slow * 1.6f + gate || pickFast > pickSlow * 2.6f + juce::jmax (gate, loudest * 0.014f)) && since > (int) (0.055f * fsr)) { since = 0; peak = 0; pending = true; steady = 0; muted.store (false, std::memory_order_relaxed); }
        if (since < (int) (0.012f * fsr)) { peak = juce::jmax (peak, a); vel = juce::jlimit (0.0f, 1.0f, 1.0f + 20.0f * std::log10 (juce::jmax (1.0e-5f, peak / loudest)) / 26.0f); }
        if (since == (int) (0.012f * fsr)) { strength.store (vel, std::memory_order_relaxed); if (how == Rhythm) start (m, i, beat, (float) root.load (std::memory_order_relaxed)); }
        // a palm mute: gone again at once
        if (since > (int) (0.05f * fsr) && since < (int) (0.19f * fsr) && body < peak * 0.24f) muted.store (true, std::memory_order_relaxed);
        if (pitch.push (x))
        {
            if (how == Notes && pending && since > (int) (0.022f * fsr) && since < (int) (0.075f * fsr) && body > gate)
            {
                // just struck: from the new part alone, when two looks at it agree
                float sure = 0; const float q = pitch.quick ((float) since / fsr - 0.002f, sure); const float note = q > 0 ? 69.0f + 12.0f * std::log2 (q / 440.0f) : 0;
                if (sure > 0.9f && std::abs (note - guess) < 0.5f) { start (m, i, beat, note); lastPitch = note; guess = -99; steady = 0; fresh = 6; continue; } guess = sure > 0.9f ? note : -99;
            }
            // (too short or too dull to tell: a chug is most likely the note before it again)
            if (how == Notes && pending && since > (int) (0.042f * fsr) && base > 0 && peak > gate * 4) { start (m, i, beat, base); guess = -99; steady = 0; fresh = 6; continue; }
            if (fresh > 0) --fresh;
            const float p = pitch.hz > 0 ? 69.0f + 12.0f * std::log2 (pitch.hz / 440.0f) : 0; const bool sure = p > 0 && pitch.confidence > 0.86f;
            if (how == Notes && sure)
            {
                steady = std::abs (p - lastPitch) < 0.45f ? steady + 1 : 0;
                if (pending && steady >= 1 && since > (int) (0.014f * fsr) && body > gate) start (m, i, beat, p);
                else if (numOn > 0 && ! pending && fresh == 0)
                {
                    // on the same string: a little way is a bend, a jump is another note
                    const float d = p - base; const bool jumped = std::abs (p - lastPitch) > 0.8f; if (jumped) away = 1; else if (away > 0) ++away;
                    if (std::abs (d) > 0.7f && ((away >= 3 && std::abs (d - std::round (d)) < 0.3f) || std::abs (d) > 2.6f) && steady >= 2) { start (m, i, beat, p); bendTo = 0; }
                    else if (away == 0) bendTo = std::abs (d) < 0.12f ? 0.0f : juce::jlimit (-2.6f, 2.6f, d);
                    if (away > 6) away = 0;
                }
                else if (numOn == 0 && ! pending && body > gate * 3 && steady >= 3) start (m, i, beat, p);    // (swelled in, with no strike)
                lastPitch = p;
            }
        }
        // the end of it
        const bool down = body < gate || (muted.load (std::memory_order_relaxed) && body < peak * 0.16f); quietFor = down ? quietFor + 1 : 0; if (numOn > 0 && age > (int) (0.055f * fsr) && quietFor > (int) (0.02f * fsr)) { stop (m, i, beat); bendTo = 0; }
        if (pending && since > (int) (0.25f * fsr)) pending = false;
        // the picture
        colPeak = juce::jmax (colPeak, a); if (++colCount >= (int) (fsr * 4.0f / (float) columns)) { const auto c = (size_t) col.load (std::memory_order_relaxed); colLevel[c].store (colPeak / loudest * (loudest > 0.021f ? 1.0f : 0.0f), std::memory_order_relaxed); colNote[c].store (noteNow.load(), std::memory_order_relaxed); colVel[c].store (vel, std::memory_order_relaxed); col.store (((int) c + 1) % columns, std::memory_order_relaxed); colPeak = 0; colCount = 0; }
    }
    bending += (bendTo * bend.load (std::memory_order_relaxed) * 0.01f - bending) * (1.0f - std::exp (-(float) n / (0.012f * fsr)));
    return true;
}

void Hand::after (juce::AudioBuffer<float>& b, int n) noexcept
{
    const float fsr = (float) sr, want = bite.load (std::memory_order_relaxed) * 0.01f, m = muted.load (std::memory_order_relaxed) ? mute.load (std::memory_order_relaxed) * 0.01f : 0.0f; auto* l = b.getWritePointer (0); auto* r = b.getWritePointer (juce::jmin (1, b.getNumChannels() - 1));
    // harder is brighter; muted is darker still, and closes
    const float top = 20000.0f * std::pow (0.028f, want * (1.0f - vel)) * std::pow (0.12f, m), up = 1 - std::exp (-1 / (0.004f * fsr)), down = 1 - std::exp (-1 / (0.05f * fsr)), close = 1 - std::exp (-1 / (0.045f * fsr));
    // left to ring, the room opens
    const float rings = numOn > 0 && m <= 0 ? juce::jlimit (0.0f, 1.0f, ((float) since / fsr - 0.45f) / 2.0f) : 0.0f, wet = ring.load (std::memory_order_relaxed) * 0.01f, slowly = 1 - std::exp (-1 / (0.25f * fsr)), g = blend.load (std::memory_order_relaxed) * 0.01f; open.store (room, std::memory_order_relaxed);
    float pk = 0; for (int at = 0; at < n; at += 16)
    {
        const int e = juce::jmin (n, at + 16); cut += (top - cut) * (1 - std::pow (1 - (top > cut ? up : down), 16.0f)); const bool dark = cut < 17000; const float w = std::tan (juce::MathConstants<float>::pi * juce::jmin (cut, fsr * 0.45f) / fsr), a1 = 1 / (1 + w * (w + 1.25f)), a2 = w * a1, a3 = w * a2;
        for (int i = at; i < e; ++i)
        {
            shut += ((m > 0 && numOn == 0 ? 1 - m : 1.0f) - shut) * close; room += (rings - room) * slowly;
            for (int c = 0; c < 2; ++c) { float& x = c == 0 ? l[i] : r[i]; if (c == 1 && r == l) break; const float v3 = x - z[c][1], v1 = a1 * z[c][0] + a2 * v3, v2 = z[c][1] + a2 * z[c][0] + a3 * v3; z[c][0] = 2 * v1 - z[c][0]; z[c][1] = 2 * v2 - z[c][1]; if (dark) x = v2; x *= shut; }
            wl[(size_t) i] = l[i] * room * wet; wr[(size_t) i] = r[i] * room * wet; pk = juce::jmax (pk, std::abs (wl[(size_t) i]));
        }
    }
    tail = pk > 1.0e-5f ? (int) (6 * sr) : juce::jmax (0, tail - n);
    if (tail > 0) { verb.processStereo (wl.data(), wr.data(), n); for (int i = 0; i < n; ++i) { l[i] += wl[(size_t) i]; if (r != l) r[i] += wr[(size_t) i]; } }
    if (g > 0) for (int i = 0; i < n; ++i) { l[i] += in[(size_t) i] * g; if (r != l) r[i] += in[(size_t) i] * g; }
}

void Catcher::process (int n) noexcept
{
    const int s = state.load (std::memory_order_acquire); if ((s != Waiting && s != Catching) || (int) in.size() < n) return; ear.begin (n); ear.read (in.data(), n); const int size = (int) take.size(), before = (int) (0.05 * sr);
    for (int i = 0; i < n; ++i)
    {
        const float x = in[(size_t) i], a = std::abs (x); if (state.load (std::memory_order_relaxed) == Waiting)
        {
            // (a little of what came before is kept: the last moments go round at the front of it)
            take[(size_t) (at % before)] = x; ++at; floor += (a - floor) * 0.0002f; ++heard; level.store (a, std::memory_order_relaxed);
            if (heard > (int) (0.15 * sr) && a > 0.02f && a > floor * 8.0f) { const int k = at % before; std::rotate (take.begin(), take.begin() + k, take.begin() + before); at = before; state.store (Catching, std::memory_order_relaxed); }
        }
        else { take[(size_t) at++] = x; if (at >= size) { state.store (Done, std::memory_order_release); return; } }
    }
}

std::vector<Hand::Kept> Hand::kept() const { const juce::SpinLock::ScopedLockType sl (lock); return { keep.begin(), keep.begin() + keptCount }; }
void Hand::picture (std::array<Column, columns>& out) const { const int c = col.load(); for (int i = 0; i < columns; ++i) { const auto k = (size_t) ((c + i) % columns); out[(size_t) i] = { colLevel[k].load(), colNote[k].load(), colVel[k].load() }; } }
void Hand::save (juce::ValueTree& v) const
{
    if (ear.hears().isEmpty()) return; juce::ValueTree h ("HAND"); h.setProperty ("by", ear.hears(), nullptr); h.setProperty ("listen", listen.load(), nullptr); h.setProperty ("octave", octave.load(), nullptr); h.setProperty ("root", root.load(), nullptr);
    h.setProperty ("bite", bite.load(), nullptr); h.setProperty ("mute", mute.load(), nullptr); h.setProperty ("bend", bend.load(), nullptr); h.setProperty ("ring", ring.load(), nullptr); h.setProperty ("blend", blend.load(), nullptr); v.addChild (h, -1, nullptr);
}
void Hand::load (const juce::ValueTree& v)
{
    const auto h = v.getChildWithName ("HAND"); listen = (int) h.getProperty ("listen", 0); octave = juce::jlimit (-3, 3, (int) h.getProperty ("octave", 0)); root = juce::jlimit (0, 127, (int) h.getProperty ("root", 38));
    auto f = [&h] (std::atomic<float>& a, const char* k, float def) { a = juce::jlimit (0.0f, 100.0f, (float) h.getProperty (k, def)); }; f (bite, "bite", 70); f (mute, "mute", 60); f (bend, "bend", 100); f (ring, "ring", 35); f (blend, "blend", 0); listenTo (h["by"].toString());
}
} // namespace ts
