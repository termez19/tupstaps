// The engine: owns the tt::Session and everything made from it.
//
// Inline: a command is done at once in the calling thread, with the full pass (room, thumbnails of the family)
// right after it. For tests and for the UI states of the review tool. One thread at a time may use such an engine.
//
// Threaded: one worker thread owns the session. Commands are queued; the worker takes all that wait, does them, makes
// the fast beat (no room) and publishes a snapshot; 160 ms after the last command it makes the full one and the
// thumbnails of the family (index.html:343-362). Reading a file and cutting it happen on the worker too. Create and
// destroy on the message thread.
#pragma once

#include <cstdint>
#include <memory>

#include "plugin/engine/EngineApi.h"

namespace tt::plugin
{

class Engine final : public EngineApi
{
public:
    enum class Mode { Inline, Threaded };

    // seed: the seed of the session's random stream; 0 = a new one every time.
    explicit Engine (Mode mode, uint32_t seed = 0);
    ~Engine() override;

    Mode mode() const noexcept;

    std::shared_ptr<const UiSnapshot> snapshot() const override;
    void post (Command command) override;
    void edit (Recalc recalc, bool undoStep, std::function<void (tt::Session&)> fn) override;
    void beginGesture() override;
    void endGesture() override;
    void cancelGesture() override;
    PlayView& playView() noexcept override;
    void addListener (Listener* listener) override;
    void removeListener (Listener* listener) override;
    std::vector<tt::ExportFile> exportFiles (ExportKind kind) override;
    std::vector<uint8_t> saveState() override;
    bool loadState (std::span<const uint8_t> blob) override;
    void setLoopSink (std::function<void (LoopData)> sink) override;
    void setShotSink (std::function<void (ShotData)> sink) override;
    bool waitUntilIdle (int timeoutMs) override;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;

    Engine (const Engine&) = delete;
    Engine& operator= (const Engine&) = delete;
};

} // namespace tt::plugin
