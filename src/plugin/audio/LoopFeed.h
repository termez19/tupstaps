// What the engine makes on its way to the player. The engine gives a loop and the one-off sounds at 48 kHz; here
// they are made again at the rate of the host (if it is another one) and handed to the LoopPlayer. This runs on the
// thread that calls: the engine's thread for loop() and shot(), the thread of prepareToPlay for setRate(). Never
// the audio thread: all of it locks and allocates.
#pragma once

#include <memory>
#include <mutex>
#include <optional>

#include "core/rt/loop_player.h"
#include "plugin/engine/EngineTypes.h"

namespace tt::plugin::audio
{

class LoopFeed
{
public:
    explicit LoopFeed (tt::LoopPlayer& player) noexcept : player_ (player) {}

    // The rate of the host. Prepares the player (so: only while its process() does not run) and, if the rate is a
    // new one, makes the current loop again at it.
    void setRate (double sampleRate);

    void loop (LoopData d);   // the sink of the engine's loops
    void shot (ShotData s);   // the sink of the engine's one-off sounds

    // The loop as the player gets it at this rate: at 48 kHz the mix as it is, else round (bars * 240 / bpm * rate)
    // samples. Never null; no sound in d: an empty buffer (silence) with the generation of d.
    static std::shared_ptr<const tt::LoopBuffer> makeBuffer (const LoopData& d, double sampleRate);

private:
    std::mutex m_;
    tt::LoopPlayer& player_;
    double rate_ = kEngineRate;
    std::optional<LoopData> last_;
};

} // namespace tt::plugin::audio
