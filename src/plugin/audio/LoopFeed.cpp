#include "plugin/audio/LoopFeed.h"

#include <cmath>
#include <utility>
#include <vector>

#include "plugin/audio/Resample.h"

namespace tt::plugin::audio
{

namespace
{

double cleanRate (double sampleRate) noexcept
{
    return (std::isfinite (sampleRate) && sampleRate >= 1.0) ? sampleRate : kEngineRate;
}

} // namespace

std::shared_ptr<const tt::LoopBuffer> LoopFeed::makeBuffer (const LoopData& d, double sampleRate)
{
    auto b = std::make_shared<tt::LoopBuffer>();
    b->generation = d.generation;
    if (d.mix == nullptr || d.mix->empty() || d.bars <= 0 || ! std::isfinite (d.bpm) || ! (d.bpm > 0.0)) return b;

    b->bars = d.bars;
    b->bpm = d.bpm;
    const double rate = cleanRate (sampleRate);
    if (rate == kEngineRate)
    {
        b->mono = *d.mix;
        return b;
    }
    const double len = std::floor (d.bars * 240.0 / d.bpm * rate + 0.5);
    if (len >= 1.0) b->mono = resampleLoop (*d.mix, static_cast<std::size_t> (len));
    if (b->mono.empty()) b->bars = 0;
    return b;
}

void LoopFeed::setRate (double sampleRate)
{
    const std::lock_guard<std::mutex> lock (m_);
    const double rate = cleanRate (sampleRate);
    player_.prepare (rate);
    if (rate == rate_) return;
    rate_ = rate;
    if (last_) player_.setLoop (makeBuffer (*last_, rate_));
}

void LoopFeed::loop (LoopData d)
{
    const std::lock_guard<std::mutex> lock (m_);
    player_.setLoop (makeBuffer (d, rate_));
    last_ = std::move (d);
}

void LoopFeed::shot (ShotData s)
{
    const std::lock_guard<std::mutex> lock (m_);
    if (s.data == nullptr || s.data->empty()) return;
    if (rate_ == kEngineRate)
    {
        player_.triggerShot (std::move (s.data), s.gain);
        return;
    }
    auto made = std::make_shared<std::vector<float>> (resampleShot (*s.data, kEngineRate, rate_));
    if (! made->empty()) player_.triggerShot (std::move (made), s.gain);
}

} // namespace tt::plugin::audio
