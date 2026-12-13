#include "core/rt/loop_player.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tt
{

static_assert (std::atomic<void*>::is_always_lock_free);
static_assert (std::atomic<uint32_t>::is_always_lock_free);
static_assert (std::atomic<uint64_t>::is_always_lock_free);
static_assert (std::atomic<float>::is_always_lock_free);
static_assert (std::atomic<bool>::is_always_lock_free);

namespace
{

constexpr size_t kMaxSamples = size_t { 1 } << 30;
constexpr double kMinBpm = 1.0;       // only to keep the numbers finite: the range of the tempo is the caller's
constexpr double kMaxBpm = 4000.0;
constexpr double kSlipDeadband = 0.75;   // samples: a smaller difference from the host is left alone

}   // namespace

// What goes to the audio thread and comes back as garbage: a loop or a shot, with the reference that keeps it alive.
struct LoopPlayer::Item
{
    std::shared_ptr<const LoopBuffer> loop;
    std::shared_ptr<const std::vector<float>> shot;
    const float* data = nullptr;
    int n = 0;             // samples; 0 = nothing to play
    int bars = 0;
    uint64_t gen = 0;
    float gain = 1.0f;     // shot
    int users = 0;         // audio thread only: the layers, voices and cur_ that point here
};

LoopPlayer::LoopPlayer()
{
    prepare (48000.0);
}

LoopPlayer::~LoopPlayer()
{
    deleteAll();
}

void LoopPlayer::prepare (double sampleRate)
{
    sr_ = (std::isfinite (sampleRate) && sampleRate >= 1.0) ? sampleRate : 48000.0;

    const auto fadeStep = [this] (double seconds)
    {
        return static_cast<float> (1.0 / std::max (1.0, std::floor (seconds * sr_ + 0.5)));
    };
    swapStep_ = fadeStep (kSwapFadeSec);
    resyncStep_ = fadeStep (kResyncFadeSec);
    attackStep_ = fadeStep (kAttackFadeSec);
    shotStep_ = fadeStep (kShotFadeSec);
    resyncError_ = kResyncErrorSec * sr_;
    slack_ = std::max (1.0, kWholeSlackSec * sr_);
    maxSlip_ = static_cast<int> (std::ceil (1.5 * slack_)) + 1;
    swapGap_ = static_cast<int64_t> (kSwapGapSec * sr_ + 0.5);
    sinceSwap_ = swapGap_;

    freeLayer (main_);
    freeLayer (tail_);
    release (shot_.item);
    release (shotTail_.item);
    shot_ = Shot {};
    shotTail_ = Shot {};
    restartFree_ = false;

    playing_.store (false, std::memory_order_relaxed);
    stretched_.store (false, std::memory_order_relaxed);
    phase_.store (0.0f, std::memory_order_relaxed);
    collect();
}

// ---- other threads ---------------------------------------------------------------------------------------------

void LoopPlayer::setLoop (std::shared_ptr<const LoopBuffer> loop)
{
    auto* item = new Item;
    if (loop != nullptr)
    {
        item->gen = loop->generation;
        if (loop->bars > 0 && ! loop->mono.empty())
        {
            item->data = loop->mono.data();
            item->n = static_cast<int> (std::min (loop->mono.size(), kMaxSamples));
            item->bars = loop->bars;
        }
    }
    item->loop = std::move (loop);

    // The one that waited was never seen by the audio thread: whoever gets it out of the slot owns it.
    delete pendingLoop_.exchange (item, std::memory_order_acq_rel);
    collect();
}

void LoopPlayer::triggerShot (std::shared_ptr<const std::vector<float>> data, float gain)
{
    auto* item = new Item;
    if (data != nullptr && ! data->empty())
    {
        item->data = data->data();
        item->n = static_cast<int> (std::min (data->size(), kMaxSamples));
    }
    item->gain = std::isfinite (gain) ? gain : 0.0f;
    item->shot = std::move (data);

    delete pendingShot_.exchange (item, std::memory_order_acq_rel);
    collect();
}

void LoopPlayer::setFreeRun (bool on) noexcept
{
    if (! on)
        freeRun_.store (false, std::memory_order_release);
    else if (! freeRun_.exchange (true, std::memory_order_acq_rel))
        freeStart_.fetch_add (1, std::memory_order_release);
}

void LoopPlayer::collect()
{
    const std::lock_guard<std::mutex> lock (collectMu_);
    uint32_t tail = ringTail_.load (std::memory_order_relaxed);
    const uint32_t head = ringHead_.load (std::memory_order_acquire);
    while (tail != head)
    {
        Item* item = ring_[tail & (kRing - 1)];
        ++tail;
        ringTail_.store (tail, std::memory_order_release);
        delete item;
    }
}

void LoopPlayer::deleteAll() noexcept
{
    delete pendingLoop_.exchange (nullptr, std::memory_order_acq_rel);
    delete pendingShot_.exchange (nullptr, std::memory_order_acq_rel);

    // No audio thread any more: drop every reference of the audio side, then all the items are in the ring.
    freeLayer (main_);
    freeLayer (tail_);
    release (shot_.item);
    release (shotTail_.item);
    release (cur_);
    shot_ = Shot {};
    shotTail_ = Shot {};
    cur_ = nullptr;
    collect();
}

// ---- audio thread: items ---------------------------------------------------------------------------------------

// Takes the item out of the slot, unless the ring could not take back everything the audio thread would then hold
// (nobody collects). Holding live_ <= free places of the ring at all times means release() never finds it full.
LoopPlayer::Item* LoopPlayer::adopt (std::atomic<Item*>& slot) noexcept
{
    if (slot.load (std::memory_order_acquire) == nullptr)
        return nullptr;

    const uint32_t used = ringHead_.load (std::memory_order_relaxed) - ringTail_.load (std::memory_order_acquire);
    if (static_cast<int> (kRing - used) < live_ + 1)
        return nullptr;

    Item* item = slot.exchange (nullptr, std::memory_order_acq_rel);
    if (item != nullptr)
        ++live_;
    return item;
}

void LoopPlayer::retain (Item* item) noexcept
{
    ++item->users;
}

void LoopPlayer::release (Item* item) noexcept
{
    if (item == nullptr || --item->users > 0)
        return;

    const uint32_t head = ringHead_.load (std::memory_order_relaxed);
    ring_[head & (kRing - 1)] = item;
    ringHead_.store (head + 1, std::memory_order_release);
    --live_;
}

void LoopPlayer::freeLayer (Layer& layer) noexcept
{
    release (layer.item);
    layer = Layer {};
}

// A start on the loop start keeps the attack of the first hit: from silence at full level at once; while the tail still
// fades out (a stop a moment ago) a 1 ms crossfade, with the tail sped up to it, so the two never add up over 1.
void LoopPlayer::startAttack() noexcept
{
    if (tail_.item == nullptr)
    {
        main_.gain = 1.0f;
        main_.gainStep = 0.0f;
        return;
    }
    tail_.gainStep = std::min (tail_.gainStep, -attackStep_);
    main_.gain = 0.0f;
    main_.gainStep = attackStep_;
}

// The main layer goes on as it is and fades out; the tail must be free.
void LoopPlayer::mainToTail (float fadeStep) noexcept
{
    tail_ = main_;
    tail_.tracked = false;
    tail_.gainStep = -fadeStep;
    main_ = Layer {};
}

// ---- audio thread: position ------------------------------------------------------------------------------------

LoopPlayer::HostTarget LoopPlayer::hostTarget (const Item& item, const Transport& t, bool wasWhole) const noexcept
{
    HostTarget h;
    const double quarters = 4.0 * item.bars;
    const double bpm = std::clamp (t.bpm, kMinBpm, kMaxBpm);
    h.cycle = std::max (1.0, quarters * 60.0 / bpm * sr_);

    double q = std::fmod (t.ppq, quarters);
    if (q < 0.0)
        q += quarters;
    h.frac = q / quarters;
    if (! (h.frac >= 0.0 && h.frac < 1.0))
        h.frac = 0.0;

    h.rate = item.n / h.cycle;
    // A layer that is whole stays whole a little longer, so that a tempo on the border does not flip it every block.
    h.whole = std::fabs (item.n - h.cycle) <= (wasWhole ? 1.5 * slack_ : slack_);
    return h;
}

// A new layer on the position of the host. The caller sets the gain and retains the item.
LoopPlayer::Layer LoopPlayer::hostLayer (Item* item, const HostTarget& h) const noexcept
{
    Layer l;
    l.item = item;
    l.cycle = h.cycle;
    if (h.whole)
    {
        const double c = h.frac * h.cycle;
        l.pos = std::floor (c + 0.5);   // may be N or above: then the first sample wraps
        l.err = l.pos - c;
        l.tracked = true;
    }
    else
    {
        l.pos = h.frac * item->n;
        if (! (l.pos < item->n))
            l.pos = 0.0;
        l.whole = false;
        l.step = h.rate;
    }
    return l;
}

double LoopPlayer::trackHost (Layer& l, const HostTarget& h, int numSamples) const noexcept
{
    const double n = l.item->n;
    l.cycle = h.cycle;

    if (h.whole)
    {
        if (! l.whole)
            l.pos = std::floor (l.pos + 0.5);

        double e = l.pos - h.frac * h.cycle;
        e -= h.cycle * std::floor (e / h.cycle + 0.5);
        l.whole = true;
        l.tracked = true;
        l.step = 1.0;
        l.err = e;
        return e;
    }

    if (! (l.pos >= 0.0 && l.pos < n))   // a whole layer that held the last sample
        l.pos = 0.0;

    double e = l.pos - h.frac * n;
    e -= n * std::floor (e / n + 0.5);
    const double diff = e / h.rate;

    l.whole = false;
    l.tracked = false;
    l.err = 0.0;
    // Takes the difference out over 256 samples or the block, whichever is longer (and never faster than half a step: the step stays positive at any rate): never overshoots, and at a
    // steady tempo it is only the rounding error of the block before. A difference that waits for a crossfade is
    // left alone.
    l.step = h.rate;
    if (std::fabs (diff) <= resyncError_)
        l.step -= e / std::max ({ 256.0, static_cast<double> (numSamples), 2.0 * std::fabs (e) / h.rate });   // step >= rate / 2
    return diff;
}

// The position at which a whole layer goes back to 0. Wrapping at N leaves the difference d from the host: within
// the deadband it stays, else the wrap moves by the nearest whole number of samples (the last ones are dropped, or
// the last one is held).
int LoopPlayer::wrapPoint (const Layer& l) const noexcept
{
    const int n = l.item->n;
    if (! l.tracked)
        return n;

    const double d = l.err + l.cycle - n;
    if (std::fabs (d) <= kSlipDeadband)
        return n;

    const double slip = std::clamp (std::floor (d + 0.5), static_cast<double> (-maxSlip_), static_cast<double> (maxSlip_));
    return std::max (1, n + static_cast<int> (slip));
}

// ---- audio thread: sound ---------------------------------------------------------------------------------------

void LoopPlayer::renderLayer (Layer& l, float* out, int numSamples) noexcept
{
    if (l.item == nullptr)
        return;

    const float* x = l.item->data;
    const int n = l.item->n;
    float gain = l.gain;
    float gainStep = l.gainStep;
    bool done = false;

    if (l.whole)
    {
        int pos = static_cast<int> (l.pos);
        int wrapAt = wrapPoint (l);
        for (int i = 0; i < numSamples; ++i)
        {
            if (gainStep != 0.0f)
            {
                gain += gainStep;
                if (gainStep > 0.0f && gain >= 1.0f)
                {
                    gain = 1.0f;
                    gainStep = 0.0f;
                }
                else if (gainStep < 0.0f && gain <= 0.0f)
                {
                    done = true;
                    break;
                }
            }

            if (pos >= wrapAt)
            {
                if (l.tracked)
                    l.err += l.cycle - pos;
                pos = 0;
                wrapAt = wrapPoint (l);
            }

            out[i] += x[pos < n ? pos : n - 1] * gain;
            ++pos;
        }
        l.pos = pos;
    }
    else
    {
        const double len = n;
        const double step = l.step;
        double pos = (l.pos >= 0.0 && l.pos < len) ? l.pos : 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            if (gainStep != 0.0f)
            {
                gain += gainStep;
                if (gainStep > 0.0f && gain >= 1.0f)
                {
                    gain = 1.0f;
                    gainStep = 0.0f;
                }
                else if (gainStep < 0.0f && gain <= 0.0f)
                {
                    done = true;
                    break;
                }
            }

            const int i0 = static_cast<int> (pos);
            const int i1 = i0 + 1 < n ? i0 + 1 : 0;
            const float f = static_cast<float> (pos - i0);
            out[i] += (x[i0] + (x[i1] - x[i0]) * f) * gain;

            pos += step;
            if (pos >= len)
            {
                pos -= len;
                if (! (pos < len))
                    pos = std::fmod (pos, len);
            }
            else if (pos < 0.0)   // a step below zero must not read before the buffer
            {
                pos += len;
                if (! (pos >= 0.0 && pos < len))
                    pos = 0.0;
            }
        }
        l.pos = pos;
    }

    l.gain = gain;
    l.gainStep = gainStep;
    if (done)
        freeLayer (l);
}

void LoopPlayer::renderShot (Shot& s, float* out, int numSamples) noexcept
{
    if (s.item == nullptr)
        return;

    const float* x = s.item->data;
    const int n = s.item->n;
    const float gain = s.item->gain;
    bool done = false;

    for (int i = 0; i < numSamples; ++i)
    {
        if (s.pos >= n)
        {
            done = true;
            break;
        }
        if (s.envStep != 0.0f)
        {
            s.env += s.envStep;
            if (s.env <= 0.0f)
            {
                done = true;
                break;
            }
        }
        out[i] += x[s.pos] * gain * s.env;
        ++s.pos;
    }

    if (done || s.pos >= n)
    {
        release (s.item);
        s = Shot {};
    }
}

void LoopPlayer::process (float* left, float* right, int numSamples, const Transport& t) noexcept
{
    float* out = left != nullptr ? left : right;
    if (numSamples <= 0 || out == nullptr)
        return;
    std::fill (out, out + numSamples, 0.0f);

    // 1. What should play. A playing host wins over the free run and switches it off.
    const bool hostPlays = t.hasHost && t.playing && std::isfinite (t.ppq) && std::isfinite (t.bpm) && t.bpm > 0.0;
    const uint32_t freeStart = freeStart_.load (std::memory_order_acquire);
    const bool freeEdge = freeStart != seenFreeStart_;
    seenFreeStart_ = freeStart;
    if (hostPlays && freeRun_.load (std::memory_order_relaxed))
        freeRun_.store (false, std::memory_order_relaxed);
    const Mode want = hostPlays ? Mode::host : (freeRun_.load (std::memory_order_acquire) ? Mode::free : Mode::stopped);

    // 2. A new loop: at once while nothing plays, else when no crossfade runs and the last swap is 70 ms back.
    if (main_.item == nullptr || (tail_.item == nullptr && sinceSwap_ >= swapGap_))
    {
        if (Item* item = adopt (pendingLoop_))
        {
            retain (item);
            release (cur_);
            cur_ = item;
            if (main_.item != nullptr)
                sinceSwap_ = 0;
        }
    }

    // 3. Starts, stops and crossfades. Each needs the tail free (but a start: it has nothing to fade out).
    const bool playable = cur_ != nullptr && cur_->n > 0;
    const bool tailFree = tail_.item == nullptr;

    if (want == Mode::stopped || ! playable)
    {
        if (main_.item != nullptr && tailFree)
            mainToTail (resyncStep_);
        restartFree_ = false;
    }
    else if (main_.item == nullptr)
    {
        if (want == Mode::host)
        {
            // On the very start of the loop the first hit keeps its attack (see startAttack).
            const HostTarget h = hostTarget (*cur_, t, true);
            const bool atStart = h.frac * h.cycle < 1.0;
            main_ = hostLayer (cur_, h);
            if (atStart)
                startAttack();
            else
                main_.gainStep = resyncStep_;
        }
        else
        {
            // Phase 0, the first hit keeps its attack (the prototype faded in over 15 ms here, index.html:390, and
            // that made the first kick short and soft).
            main_ = Layer {};
            main_.item = cur_;
            main_.cycle = cur_->n;
            startAttack();
        }
        retain (cur_);
        restartFree_ = false;
    }
    else if (main_.item != cur_)
    {
        if (tailFree)
        {
            // The new loop at the same phase (swapAudio, index.html:408-415).
            Layer next;
            if (want == Mode::host)
            {
                next = hostLayer (cur_, hostTarget (*cur_, t, true));
            }
            else
            {
                const double frac = main_.pos / main_.item->n;
                next.item = cur_;
                next.cycle = cur_->n;
                next.pos = std::floor (frac * cur_->n + 0.5);
                if (! (next.pos >= 0.0 && next.pos < cur_->n))
                    next.pos = 0.0;
            }
            next.gain = 0.0f;
            next.gainStep = swapStep_;
            mainToTail (swapStep_);
            main_ = next;
            retain (cur_);
        }
        else if (want == Mode::host)
        {
            trackHost (main_, hostTarget (*main_.item, t, main_.whole), numSamples);
        }
    }
    else if (want == Mode::host)
    {
        const HostTarget h = hostTarget (*cur_, t, main_.whole);
        const double diff = trackHost (main_, h, numSamples);
        if (std::fabs (diff) > resyncError_ && tailFree)
        {
            // A jump or a host cycle back to the start of the loop: a 1 ms crossfade, so the first hit keeps its attack
            // and the two positions never add up. Anywhere else the 5 ms one.
            Layer next = hostLayer (cur_, h);
            const bool atStart = h.frac * h.cycle < 1.0;
            const float step = atStart ? attackStep_ : resyncStep_;
            next.gain = 0.0f;
            next.gainStep = step;
            mainToTail (step);
            main_ = next;
            retain (cur_);
        }
        restartFree_ = false;
    }
    else
    {
        // The free run goes on. It was switched off and on between two blocks: again from phase 0.
        if (freeEdge)
            restartFree_ = true;

        if (! main_.whole)
            main_.pos = std::floor (main_.pos + 0.5);
        main_.whole = true;
        main_.tracked = false;
        main_.step = 1.0;
        main_.err = 0.0;
        main_.cycle = cur_->n;

        if (restartFree_ && tailFree)
        {
            // Phase 0 again with a 1 ms crossfade: the first hit keeps its attack, the two positions never add up.
            mainToTail (attackStep_);
            main_.item = cur_;
            main_.cycle = cur_->n;
            main_.gainStep = attackStep_;
            retain (cur_);
            restartFree_ = false;
        }
    }

    // 4. A new shot cuts the playing one.
    if (shotTail_.item == nullptr)
    {
        if (Item* item = adopt (pendingShot_))
        {
            if (shot_.item != nullptr)
            {
                shotTail_ = shot_;
                shotTail_.envStep = -shotStep_;
                shot_ = Shot {};
            }
            retain (item);
            if (item->n > 0)
                shot_.item = item;
            else
                release (item);
        }
    }

    // 5. Sound.
    renderLayer (tail_, out, numSamples);
    renderLayer (main_, out, numSamples);
    renderShot (shotTail_, out, numSamples);
    renderShot (shot_, out, numSamples);
    if (left != nullptr && right != nullptr && left != right)
        std::memcpy (right, left, static_cast<size_t> (numSamples) * sizeof (float));

    // 6. For the UI.
    sinceSwap_ = std::min (sinceSwap_ + numSamples, swapGap_);
    const bool playing = want != Mode::stopped && main_.item != nullptr;
    double phase = 0.0;
    if (playing)
    {
        phase = main_.pos / (main_.tracked ? main_.cycle : static_cast<double> (main_.item->n));
        if (! (phase >= 0.0 && phase < 1.0))
            phase = 0.0;
    }
    playing_.store (playing, std::memory_order_relaxed);
    stretched_.store (playing && want == Mode::host && ! main_.whole, std::memory_order_relaxed);
    phase_.store (std::min (static_cast<float> (phase), 0.99999994f), std::memory_order_relaxed);
    gen_.store (cur_ != nullptr ? cur_->gen : 0, std::memory_order_relaxed);
}

}   // namespace tt
