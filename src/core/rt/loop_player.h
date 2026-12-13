// LoopPlayer: plays a rendered loop on the audio thread, locked to the position of the host, and takes a new loop
// from another thread without locks and without clicks. Pure C++, no JUCE.
//
// Threads:
//  - audio thread (one): process(). Wait-free: atomics and fixed loops only, no allocation, lock, syscall or IO.
//  - any other thread: setLoop, triggerShot, setFreeRun, collect, the getters. setLoop, triggerShot and collect
//    allocate and free memory and take a mutex that the audio thread never touches.
//  - prepare() and the destructor: only while process() is not running.
//
// Position (host plays): the loop is bars * 4 quarter notes long, phase = (ppq mod length) / length. With H = the
// number of output samples per loop cycle at the tempo of the host and N = the length of the buffer:
//  - |N - H| within a few tens of microseconds (a loop rendered for this tempo): whole mode. The read position is
//    an integer and moves exactly 1 sample per sample, so the output is a copy of the buffer. N is an integer and H
//    usually is not: the difference is taken up where the loop wraps, by dropping or holding one of the last
//    samples, so the position stays within 0.75 sample of the host for any length of time.
//  - else (the tempo changed and the new render has not come yet): the buffer is read at N / H samples per sample
//    with linear interpolation, and a small correction keeps it on the position of the host.
//  A transport jump, a host cycle or any difference over 2 ms: the old position fades out and the right one fades in
//  (5 ms); onto the start of the loop that crossfade is only 1 ms, so the first hit keeps its attack (a crossfade, not
//  the start at full level on top of the old position: the two would add up over 1). A jump by a whole number of loops
//  is no jump at all.
//
// A new loop (setLoop) replaces the playing one at the same phase with a 15 ms linear crossfade, at most once in
// 70 ms (swapAudio, index.html:379-415). While nothing plays it is taken at once.
//
// Free run (the host is stopped or there is none): setFreeRun (true) starts at phase 0 at full level (no fade in,
// unlike the prototype's 15 ms at index.html:390, so the first kick keeps its attack) and plays the buffer 1 : 1;
// switching it off and on again while it sounds restarts from phase 0 with a 1 ms crossfade (keeps the attack too);
// setFreeRun (false) fades out in 5 ms. A playing host
// wins: it clears the free run request, so the sound stops when the host stops.
//
// Only one crossfade runs at a time: a change that needs one (jump, new loop, stop) waits until the running one is
// over, at most 15 ms.
//
// Memory: setLoop and triggerShot wrap the shared_ptr in a heap node and hand the node over through an atomic
// pointer. The audio thread never frees: nodes it is done with go to a ring, and collect() deletes them (with the
// last reference to the buffer) on the calling thread. setLoop and triggerShot call collect() themselves; call it
// from a timer too, so that the last replaced buffer does not stay until the next setLoop. If nobody collects, the
// audio thread stops taking new nodes when the ring could overflow and keeps playing what it has.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace tt
{

struct LoopBuffer
{
    std::vector<float> mono;    // the mix, already at the playback sample rate; empty = silence
    int bars = 0;               // the buffer is bars * 4 quarter notes long
    double bpm = 0.0;           // the tempo it was rendered for. For the caller: the player takes the speed from
                                // the length of the buffer, which is the same thing and has no rounding of its own
    uint64_t generation = 0;
};

struct Transport
{
    bool hasHost = false;   // false: standalone, only free run
    bool playing = false;
    double ppq = 0.0;       // position of the first sample of the block, in quarter notes
    double bpm = 120.0;
};

class LoopPlayer
{
public:
    static constexpr double kSwapFadeSec = 0.015;     // new loop (index.html:382)
    static constexpr double kSwapGapSec = 0.070;      // at most one swap in this time (index.html:411)
    static constexpr double kResyncFadeSec = 0.005;   // jump, host start off the loop start, stop
    static constexpr double kAttackFadeSec = 0.001;   // onto the loop start while another position still sounds
    static constexpr double kResyncErrorSec = 0.002;  // a difference over this is a jump
    static constexpr double kShotFadeSec = 0.003;     // a new shot cuts the old one
    static constexpr double kWholeSlackSec = 25e-6;   // |N - H| up to this (at least 1 sample): whole mode

    LoopPlayer();
    ~LoopPlayer();

    LoopPlayer (const LoopPlayer&) = delete;
    LoopPlayer& operator= (const LoopPlayer&) = delete;

    // Sets the sample rate and stops everything that sounds (the current loop stays). Not while process() runs.
    void prepare (double sampleRate);

    // --- any thread but the audio thread ---
    // The loop to play from now on. nullptr or an empty buffer: silence. Only the latest one counts.
    void setLoop (std::shared_ptr<const LoopBuffer> loop);
    // A one shot voice on top of the loop (audition): data is mono at the playback sample rate. A new shot cuts
    // the playing one with a 3 ms fade. nullptr or empty data only cuts.
    void triggerShot (std::shared_ptr<const std::vector<float>> data, float gain);
    // Frees what the audio thread is done with.
    void collect();

    // --- any thread ---
    // true: play from phase 0 while the host does not play (does nothing if already on). false: stop.
    void setFreeRun (bool on) noexcept;
    bool freeRun() const noexcept { return freeRun_.load (std::memory_order_relaxed); }

    // --- audio thread ---
    // Writes numSamples of the mono output to left and right (either may be nullptr). Replaces their content.
    void process (float* left, float* right, int numSamples, const Transport& transport) noexcept;

    // --- for the UI (any thread), as of the end of the last block ---
    bool isPlaying() const noexcept { return playing_.load (std::memory_order_relaxed); }
    float phase() const noexcept { return phase_.load (std::memory_order_relaxed); }             // 0..1
    uint64_t generation() const noexcept { return gen_.load (std::memory_order_relaxed); }       // 0 = no loop
    // The playing loop is not at the tempo of the host and is played faster or slower.
    bool stretched() const noexcept { return stretched_.load (std::memory_order_relaxed); }

private:
    struct Item;

    struct Layer
    {
        Item* item = nullptr;
        double pos = 0.0;        // read position, samples of the item
        double step = 1.0;       // samples of the item per output sample (not whole)
        bool whole = true;       // integer position, step 1, no interpolation
        bool tracked = false;    // whole, host: err and cycle drive where the loop wraps
        double err = 0.0;        // pos minus the position of the host, samples
        double cycle = 0.0;      // output samples per loop cycle of the host
        float gain = 0.0f;
        float gainStep = 0.0f;   // per sample; above 0 fades in to 1, below 0 fades out and frees the layer
    };

    struct Shot
    {
        Item* item = nullptr;
        int pos = 0;
        float env = 1.0f;
        float envStep = 0.0f;    // below 0: fades out and frees the voice
    };

    struct HostTarget
    {
        bool whole = true;
        double frac = 0.0;       // phase 0..1
        double cycle = 0.0;      // output samples per loop cycle
        double rate = 1.0;       // samples of the item per output sample
    };

    enum class Mode { stopped, host, free };

    static constexpr uint32_t kRing = 16;   // power of two

    Item* adopt (std::atomic<Item*>& slot) noexcept;
    void retain (Item* item) noexcept;
    void release (Item* item) noexcept;
    void freeLayer (Layer& layer) noexcept;
    void mainToTail (float fadeStep) noexcept;
    void startAttack() noexcept;   // the gain of a new main layer on the loop start

    HostTarget hostTarget (const Item& item, const Transport& t, bool wasWhole) const noexcept;
    Layer hostLayer (Item* item, const HostTarget& h) const noexcept;
    // Points the main layer at the host; returns the difference from the host in output samples.
    double trackHost (Layer& layer, const HostTarget& h, int numSamples) const noexcept;
    int wrapPoint (const Layer& layer) const noexcept;
    void renderLayer (Layer& layer, float* out, int numSamples) noexcept;
    void renderShot (Shot& shot, float* out, int numSamples) noexcept;
    void deleteAll() noexcept;

    // Handover to the audio thread.
    std::atomic<Item*> pendingLoop_ { nullptr };
    std::atomic<Item*> pendingShot_ { nullptr };
    std::atomic<bool> freeRun_ { false };
    std::atomic<uint32_t> freeStart_ { 0 };   // counts the off -> on edges of the free run

    // Garbage ring: the audio thread writes, collect() reads.
    std::array<Item*, kRing> ring_ {};
    std::atomic<uint32_t> ringHead_ { 0 };
    std::atomic<uint32_t> ringTail_ { 0 };
    std::mutex collectMu_;                    // readers of the ring; never the audio thread

    // For the UI.
    std::atomic<bool> playing_ { false };
    std::atomic<bool> stretched_ { false };
    std::atomic<float> phase_ { 0.0f };
    std::atomic<uint64_t> gen_ { 0 };

    // Audio thread only.
    double sr_ = 48000.0;
    float swapStep_ = 0.0f;       // gain per sample of the fades
    float resyncStep_ = 0.0f;
    float attackStep_ = 0.0f;
    float shotStep_ = 0.0f;
    double resyncError_ = 0.0;    // output samples
    double slack_ = 1.0;          // samples
    int maxSlip_ = 1;             // samples dropped or held at one wrap
    int64_t swapGap_ = 0;         // samples
    int64_t sinceSwap_ = 0;
    Item* cur_ = nullptr;         // the loop to play
    Layer main_;                  // follows the host or runs free
    Layer tail_;                  // fades out
    Shot shot_;
    Shot shotTail_;
    uint32_t seenFreeStart_ = 0;
    bool restartFree_ = false;
    int live_ = 0;                // items held by the audio thread
};

}   // namespace tt
