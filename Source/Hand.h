#pragma once

#include "Engine/Kin.h"
#include "Engine/Voice.h"

namespace ts
{
/** Synsmith played by another track: a guitar (or a bass, a voice) is listened to, and what the hands do becomes notes, and
    how they do it becomes the sound: harder is brighter, a palm mute shorter and darker, a bend bends, and a note left to ring
    opens the room. Single notes are followed; or only the rhythm is, over the keys that are held (or one note). */
class Hand
{
public:
    rig::kin::Ear ear;
    enum Listen { Notes, Rhythm };
    std::atomic<int> listen { Notes }, octave { 0 }, root { 38 };                        // root: what a rhythm plays when no keys are held
    std::atomic<float> bite { 70 }, mute { 60 }, bend { 100 }, ring { 35 }, blend { 0 };  // %

    void prepare (double rate, int block);
    /** Audio thread, before the sound is made: adds the notes. False when nobody is listened to. */
    bool before (juce::MidiBuffer&, int n, double ppq, double bpm) noexcept;
    /** And after it: the light and the room. */
    void after (juce::AudioBuffer<float>&, int n) noexcept;
    float bendNow() const noexcept { return bending; }

    /** Message thread. */
    void listenTo (const juce::String& ref) { ear.listenTo (ref); ear.look (me); }
    void look() { ear.look (me); }
    const void* me = nullptr;
    void save (juce::ValueTree&) const; void load (const juce::ValueTree&);

    /** What was played since the song last started, in beats. */
    struct Kept { double on = 0, off = 0; int note = 0, vel = 0; };
    std::vector<Kept> kept() const;
    void forget() { const juce::SpinLock::ScopedLockType sl (lock); keptCount = 0; }

    /** For the picture: the last few seconds, oldest first. */
    static constexpr int columns = 220;
    struct Column { float level = 0; int note = -1; float vel = 0; };
    void picture (std::array<Column, columns>&) const;
    std::atomic<int> noteNow { -1 }; std::atomic<float> strength { 0 }, open { 0 };
    std::atomic<bool> muted { false };

private:
    void start (juce::MidiBuffer&, int at, double beat, float note) noexcept;
    void stop (juce::MidiBuffer&, int at, double beat) noexcept;
    double sr = 48000; std::vector<float> in; rig::PitchTracker pitch;
    float fast = 0, slow = 0, air = 0, air2 = 0, air3 = 0, pickFast = 0, pickSlow = 0, body = 0, loudest = 0, peak = 0, bending = 0, bendTo = 0, lastPitch = 0, vel = 0, guess = -99; int fresh = 0, age = 0;
    int since = 1 << 28, quietFor = 0, steady = 0, away = 0; bool pending = false; std::array<int, 8> on {}; int numOn = 0; float base = 0; std::array<bool, 128> held {};
    float cut = 20000, z[2][2] {}, room = 0, shut = 1; juce::Reverb verb; std::vector<float> wl, wr; int tail = 0;
    std::array<Kept, 4096> keep {}; int keptCount = 0; std::array<int, 8> openKept {}; double lastBeat = -1; mutable juce::SpinLock lock;
    std::array<std::atomic<float>, columns> colLevel {}, colVel {}; std::array<std::atomic<int>, columns> colNote {}; std::atomic<int> col { 0 }; float colPeak = 0; int colCount = 0;
};

/** Catches one hit from another track (a microphone on it, say): armed, it waits for something loud and keeps a few seconds. */
class Catcher
{
public:
    enum State { Idle, Waiting, Catching, Done };
    rig::kin::Ear ear;
    void prepare (double rate, int block) { sr = rate; in.assign ((size_t) juce::jmax (16, block), 0.0f); take.assign ((size_t) (rate * 4.0), 0.0f); state = Idle; }
    /** Message thread. */
    void arm (const juce::String& ref, const void* me) { state = Idle; ear.listenTo (ref); ear.look (me); at = 0; floor = 0; heard = 0; state = Waiting; }
    void cancel() { state = Idle; ear.listenTo ({}); }
    State now() const { return (State) state.load(); }
    std::vector<float> taken() const { return take; } double rate() const { return sr; }
    std::atomic<float> level { 0 };
    void process (int n) noexcept;
private:
    std::atomic<int> state { Idle }; double sr = 48000; std::vector<float> in, take; int at = 0, heard = 0; float floor = 0;
};
} // namespace ts
