// ExportService: makes the files of the export tiles (the beat, the stems, the kit, the midi) in ~/Music/TupsTaps/Exports,
// so the window can drag them to a DAW, and the bytes of the one file a click saves. Prototype: proto/index.html:969-1038.
//
// The files come from EngineApi::exportFiles (full quality, 24 bit, the exact length of the loop, the names of core/export_bundle.h).
// Every prepare() makes a new subfolder named by the time (<parent>/Exports/2026-12-12 07-55-03/). Nothing is ever removed:
// a DAW that does not copy a dragged file into its project keeps finding it. The user cleans the folder by hand.
// Nothing is written inside the repository or ~/Library.
// Message thread only (exportFiles waits for the engine).
#pragma once

#include <functional>
#include <optional>

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/engine/EngineApi.h"

namespace tt::plugin
{

// A drag out of the window gives the separate files (the stems and the kit loose); true makes it one .zip each instead
// (index.html:1019 says the plugin drags separate files, plan 4.5).
inline constexpr bool kDragAsZip = false;

class ExportService
{
public:
    enum class Packing
    {
        files,   // beat: one wav; stems: a wav per lane; kit: a wav per hit and the .mid; midi: the .mid
        zip      // stems and kit: one .zip of those files (a zip of the kit holds the .mid too); wav and midi: as they are
    };

    struct Prepared
    {
        juce::Array<juce::File> files;   // empty = nothing to give (no source, or no lane plays)
        juce::String error;
        bool ok() const noexcept { return ! files.isEmpty(); }
    };

    using DragOutFn = std::function<bool (const juce::StringArray&, bool canMove, juce::Component* source)>;

    explicit ExportService (EngineApi&);                         // files go to ~/Music/TupsTaps/Exports
    ExportService (EngineApi&, const juce::File& parent);       // files go to <parent>/Exports (the tests)

    // The files of a tile in a fresh subfolder of folder(); earlier subfolders stay.
    Prepared prepare (ExportKind, Packing = Packing::files);
    Prepared prepareForDrag (ExportKind kind) { return prepare (kind, kDragAsZip ? Packing::zip : Packing::files); }

    // The one file a click saves: the wav, the .zip of the stems, the .zip of the kit with its .mid, the .mid. Empty without a source.
    std::optional<tt::ExportFile> singleFile (ExportKind);
    // singleFile() written to `target` (an existing file is replaced). false: error says why.
    bool saveTo (ExportKind, const juce::File& target, juce::String& error);
    // Bytes of one file written to `target` (an existing file is replaced). false: error says why.
    static bool write (const tt::ExportFile&, const juce::File& target, juce::String& error);

    // The Exports folder (made by the first prepare that has files) and the subfolder of the last prepare.
    juce::File folder() const;
    juce::File lastFolder() const { return last_; }

    // A drag of files out of the window (DragAndDropContainer::performExternalDragDropOfFiles, copy). false: it did not start.
    // done (may be empty) is called when the drag has ended, on the message thread; the test hook never calls it.
    static bool dragOut (const juce::StringArray& paths, juce::Component* source, std::function<void()> done = nullptr);
    // Tests and the UI tool, where no real drag can start. An empty function puts the real call back.
    static void setDragOutForTest (DragOutFn);
    // Tests and the UI tool: the parent of Exports for services made with the one-argument constructor, so a test run
    // never writes to ~/Music. An empty File puts ~/Music/TupsTaps back.
    static void setDefaultParentForTest (const juce::File&);

private:
    std::vector<tt::ExportFile> collect (ExportKind, Packing, juce::String& error);

    EngineApi& engine_;
    juce::File parent_;   // empty: ~/Music/TupsTaps (or the test override)
    juce::File last_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ExportService)
};

} // namespace tt::plugin
