// The engine as the UI and the processor see it. The session lives inside; nobody outside touches it directly.
//
// Threads:
//   - post(), edit(), the gestures, snapshot(), saveState(), loadState(), exportFiles(), the sinks: any thread but
//     the audio thread (they lock and allocate). The UI calls them on the message thread.
//   - listeners: added, removed and called on the message thread.
//   - playView(): any thread, the audio thread too (atomics only).
//   - the sinks are called on the engine's thread (Threaded) or inside the call that made the loop (Inline), and once
//     from inside setLoopSink() itself. They must not call back into the engine.
// Nothing here runs an analysis or a render on the audio thread, and in the Threaded mode nothing but saveState(),
// loadState() and exportFiles() waits for one.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

#include "plugin/engine/EngineTypes.h"

namespace tt::plugin
{

class EngineApi
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        // A new snapshot is there. On the message thread.
        virtual void engineChanged() = 0;
    };

    virtual ~EngineApi() = default;

    // The last published snapshot. Never null.
    virtual std::shared_ptr<const UiSnapshot> snapshot() const = 0;

    // One action of the user. Threaded: queued, commands of the same control that wait in a row are merged.
    virtual void post (Command command) = 0;

    // The way out for the UI when there is no command: any change of the session, done where the commands are done.
    // undoStep: session.before() is called first (not inside a gesture: the gesture has made its step). The function
    // must capture values only and must not call the engine.
    virtual void edit (Recalc recalc, bool undoStep, std::function<void (tt::Session&)> fn) = 0;

    // beginGesture makes one undo step; until endGesture the commands of the sliders and of the curves, and edit(),
    // make none. cancelGesture ends the gesture and takes its changes back (the Escape of a stroke, index.html:1620);
    // unlike the page, the cancelled state can be reached with redo.
    virtual void beginGesture() = 0;
    virtual void endGesture() = 0;
    virtual void cancelGesture() = 0;

    virtual PlayView& playView() noexcept = 0;

    virtual void addListener (Listener* listener) = 0;
    virtual void removeListener (Listener* listener) = 0;

    // The files of one tile in full quality (with the room). Waits for the engine. Empty without a source.
    virtual std::vector<tt::ExportFile> exportFiles (ExportKind kind) = 0;

    // The project as bytes (core/project_blob.h): the session and the source. Waits for the engine, so every command
    // posted before is in it.
    virtual std::vector<uint8_t> saveState() = 0;
    // false: the bytes are not a project; the engine keeps what it had and the snapshot gets a message.
    virtual bool loadState (std::span<const uint8_t> blob) = 0;

    // Where the loops go. The sink gets the current loop at once (if there is one), then every new one.
    virtual void setLoopSink (std::function<void (LoopData)> sink) = 0;
    virtual void setShotSink (std::function<void (ShotData)> sink) = 0;

    // Waits until every posted command is done and the full pass after them has run. false: the time ran out.
    virtual bool waitUntilIdle (int timeoutMs) = 0;
};

} // namespace tt::plugin
