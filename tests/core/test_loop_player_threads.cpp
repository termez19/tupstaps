#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <set>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "core/rt/loop_player.h"

namespace
{

using tt::LoopBuffer;
using tt::LoopPlayer;
using tt::Transport;

thread_local bool onAudioThread = false;

struct Counters
{
    std::atomic<int> live { 0 };            // loops and shots that are not freed yet
    std::atomic<int> freedOnAudio { 0 };    // freed by the audio thread: must stay 0
};

std::shared_ptr<const LoopBuffer> makeLoop (Counters& c, int i)
{
    auto* raw = new LoopBuffer;
    const int n = 2400 + (i % 7) * 480;
    raw->mono.resize (static_cast<size_t> (n));
    for (int k = 0; k < n; ++k)
        raw->mono[static_cast<size_t> (k)] = 0.5f * static_cast<float> (std::sin (6.283185307179586 * 8.0 * k / n));
    raw->bars = 1 + i % 2;
    raw->bpm = 100.0 + i % 60;
    raw->generation = static_cast<uint64_t> (i);
    c.live.fetch_add (1);
    return std::shared_ptr<const LoopBuffer> (raw, [&c] (const LoopBuffer* p)
    {
        if (onAudioThread)
            c.freedOnAudio.fetch_add (1);
        c.live.fetch_sub (1);
        delete p;
    });
}

std::shared_ptr<const std::vector<float>> makeShot (Counters& c, int i)
{
    auto* raw = new std::vector<float> (static_cast<size_t> (100 + (i % 5) * 300), 0.25f);
    c.live.fetch_add (1);
    return std::shared_ptr<const std::vector<float>> (raw, [&c] (const std::vector<float>* p)
    {
        if (onAudioThread)
            c.freedOnAudio.fetch_add (1);
        c.live.fetch_sub (1);
        delete p;
    });
}

}   // namespace

TEST_CASE ("loop_player: a thousand loops and shots from another thread while the audio thread plays", "[loop_player][threads]")
{
    Counters counters;
    auto player = std::make_unique<LoopPlayer>();
    player->prepare (48000.0);

    std::atomic<bool> stop { false };
    std::atomic<long> blocks { 0 };
    std::atomic<long> badSamples { 0 };

    std::thread audio ([&]
    {
        onAudioThread = true;
        std::vector<float> left (1024), right (1024);
        const int sizes[] = { 64, 480, 1024, 7 };
        double ppq = 0.0;
        long k = 0;
        while (! stop.load (std::memory_order_acquire))
        {
            const int n = sizes[k % 4];
            Transport t;
            t.hasHost = true;
            t.playing = (k / 300) % 5 != 4;          // the host stops now and then
            t.bpm = 100.0 + static_cast<double> ((k / 200) % 60);
            t.ppq = ppq;
            player->process (left.data(), right.data(), n, t);

            long bad = 0;
            for (int i = 0; i < n; ++i)
                if (! (std::fabs (left[static_cast<size_t> (i)]) <= 2.0f) || left[static_cast<size_t> (i)] != right[static_cast<size_t> (i)])
                    ++bad;
            if (bad != 0)
                badSamples.fetch_add (bad);

            ppq += n * t.bpm / (60.0 * 48000.0);
            if (k % 997 == 996)
                ppq += 3.3;                           // a jump
            ++k;
            blocks.store (k, std::memory_order_release);
        }
    });

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (120);
    const auto waitBlocks = [&] (long count)
    {
        const long from = blocks.load (std::memory_order_acquire);
        while (blocks.load (std::memory_order_acquire) < from + count && std::chrono::steady_clock::now() < deadline)
            std::this_thread::yield();
    };

    std::set<uint64_t> seen;
    for (int i = 1; i <= 1000; ++i)
    {
        if (i % 97 == 0)
            player->setLoop (nullptr);
        player->setLoop (makeLoop (counters, i));
        player->triggerShot (makeShot (counters, i), 1.0f);
        if (i % 3 == 0)
            player->collect();
        if (i % 50 == 0)
            player->setFreeRun (i % 100 == 0);
        if (i % 4 != 0)
            waitBlocks (1 + i % 3);                   // else the next loop replaces this one before it is taken
        seen.insert (player->generation());
    }

    // The last loop gets through whatever happened before.
    while (player->generation() != 1000 && std::chrono::steady_clock::now() < deadline)
        waitBlocks (1);
    CHECK (player->generation() == 1000);
    waitBlocks (20);

    stop.store (true, std::memory_order_release);
    audio.join();

    INFO ("blocks " << blocks.load() << ", generations seen " << seen.size());
    CHECK (badSamples.load() == 0);
    CHECK (seen.size() >= 20);

    // What is left alive: the current loop and at most a shot or two that still sound.
    player->collect();
    CHECK (counters.live.load() >= 1);
    CHECK (counters.live.load() <= 4);

    player.reset();
    CHECK (counters.live.load() == 0);
    CHECK (counters.freedOnAudio.load() == 0);
}

TEST_CASE ("loop_player: a replaced loop is freed by collect, not by the audio thread", "[loop_player][threads]")
{
    Counters counters;
    {
        LoopPlayer player;
        player.prepare (48000.0);
        std::vector<float> left (480), right (480);
        const Transport stopped {};

        player.setLoop (makeLoop (counters, 1));
        player.process (left.data(), right.data(), 480, stopped);
        CHECK (player.generation() == 1);

        std::weak_ptr<const LoopBuffer> second;
        {
            auto loop = makeLoop (counters, 2);
            second = loop;
            player.setLoop (loop);
        }
        onAudioThread = true;    // this thread plays the audio thread for one block
        player.process (left.data(), right.data(), 480, stopped);
        onAudioThread = false;
        CHECK (player.generation() == 2);
        CHECK (counters.live.load() == 2);        // loop 1 is garbage but alive, loop 2 is the current one

        player.collect();
        CHECK (counters.live.load() == 1);
        CHECK_FALSE (second.expired());
        CHECK (counters.freedOnAudio.load() == 0);
    }
    CHECK (counters.live.load() == 0);
    CHECK (counters.freedOnAudio.load() == 0);
}
