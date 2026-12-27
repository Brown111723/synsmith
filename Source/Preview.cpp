#include "Preview.h"

namespace ts
{
Preview Preview::render (const juce::ValueTree& state, int note, double held, double total, double rate)
{
    juce::ScopedNoDenormals quick;
    Preview p;
    p.rate = rate;
    rig::LayerBlock b;
    b.fromState (state);
    b.prepare (rate, 64);
    b.slot = 0;
    const int n = (int) (total * rate) / 64 * 64, off = (int) (held * rate) / 64 * 64;
    p.l.resize ((size_t) n); p.r.resize ((size_t) n);
    rig::RigBuses buses;
    buses.prepare (64);
    if (b.getChoice (rig::LayerBlock::pModBy) == 1) b.slot = 1;    // it must not hear itself
    double ph = 0;
    const double inc = 440.0 * std::exp2 ((note + b.get (rig::LayerBlock::pTune) - 69) / 12.0) / rate;
    juce::AudioBuffer<float> buf (2, 64);
    // (whatever is playing on this thread keeps its own)
    auto* const wasEvents = rig::RigMidi::events; auto* const wasBuses = rig::RigBuses::current;
    const auto wasOffset = rig::RigIo::offset; const auto wasBpm = rig::RigIo::bpm, wasPpq = rig::RigIo::ppq;
    rig::RigIo::offset = 0; rig::RigIo::bpm = 120.0; rig::RigIo::ppq = -1.0;
    rig::RigBuses::current = &buses;
    for (int at = 0; at < n; at += 64)
    {
        juce::MidiBuffer m;
        if (at == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
        if (at == off) m.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        rig::RigMidi::events = &m;
        for (int i = 0; i < 64; ++i)
        {
            ph += inc; ph -= std::floor (ph);
            const float x = at < off ? (float) (0.45 * (2.0 * ph - 1.0)) : 0.0f;
            for (int k = 0; k < 4; ++k) if (k != b.slot.load()) buses.layers[(size_t) k][(size_t) i] = x;
        }
        buf.clear();
        b.process (buf, 64);
        std::copy_n (buf.getReadPointer (0), 64, p.l.begin() + at);
        std::copy_n (buf.getReadPointer (1), 64, p.r.begin() + at);
    }
    rig::RigMidi::events = wasEvents; rig::RigBuses::current = wasBuses;
    rig::RigIo::offset = wasOffset; rig::RigIo::bpm = wasBpm; rig::RigIo::ppq = wasPpq;
    return p;
}

float Preview::loudness() const
{
    const int win = (int) (rate * 0.3), hop = win / 3;
    double best = 0;
    for (int a = 0; a + win <= (int) l.size(); a += hop)
    {
        double s = 0;
        for (int i = a; i < a + win; ++i) s += 0.5 * ((double) l[(size_t) i] * l[(size_t) i] + (double) r[(size_t) i] * r[(size_t) i]);
        best = juce::jmax (best, s / win);
    }
    return (float) (10.0 * std::log10 (best + 1.0e-12));
}
} // namespace ts
