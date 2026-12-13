// The tempo of the host on its way to the engine. The audio thread writes what it saw in its last block, a timer of
// the message thread asks tick() what to tell the engine. A new tempo makes the engine render the loop again, so a
// tempo that still moves (a ramp in the host, a knob being turned) is held back until it rests; meanwhile the player
// plays the old loop faster or slower. No JUCE, no threads of its own: one thread calls tick().
#pragma once

#include <cmath>
#include <optional>

namespace tt::plugin::audio
{

class TempoWatch
{
public:
    static constexpr int kRestTicks = 3;     // the tempo is sent when it was the same for this many ticks in a row
    static constexpr int kMaxTicks = 10;     // and a tempo that never rests is sent anyway this often
    static constexpr double kSame = 1.0e-6;  // bpm: a difference below this is no change

    // What the audio thread writes: nothing yet, there is no host tempo, or the tempo itself (above 0).
    static constexpr double kNotYet = -1.0;
    static constexpr double kNoHost = 0.0;

    // One tick of the timer with what the audio thread saw. An empty result: nothing to send. Else the value for
    // cmd::SetHostTempo: the tempo, or nullopt = there is no host tempo. The very first value is sent at once.
    std::optional<std::optional<double>> tick (double seen) noexcept
    {
        if (! (seen >= 0.0) || ! std::isfinite (seen)) return std::nullopt;
        if (sent_ >= 0.0 && same (seen, sent_))
        {
            rest_ = 0;
            waited_ = 0;
            return std::nullopt;
        }
        ++waited_;
        if (rest_ > 0 && same (seen, candidate_))
            ++rest_;
        else
        {
            candidate_ = seen;
            rest_ = 1;
        }
        if (sent_ >= 0.0 && rest_ < kRestTicks && waited_ < kMaxTicks) return std::nullopt;

        sent_ = seen;
        rest_ = 0;
        waited_ = 0;
        return seen > 0.0 ? std::optional<std::optional<double>> (std::optional<double> (seen))
                          : std::optional<std::optional<double>> (std::optional<double>());
    }

private:
    static bool same (double a, double b) noexcept { return std::fabs (a - b) <= kSame; }

    double sent_ = kNotYet;
    double candidate_ = kNotYet;
    int rest_ = 0;
    int waited_ = 0;
};

} // namespace tt::plugin::audio
