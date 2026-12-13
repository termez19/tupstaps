#include "plugin/ExportService.h"

#include <utility>

namespace tt::plugin
{

namespace
{
ExportService::DragOutFn& dragHook()
{
    static ExportService::DragOutFn fn;
    return fn;
}

// The names come from core and are plain; a ':' or a slash would still break a path, so the page's replacement (:1035) goes for all.
juce::String safeName (const std::string& name)
{
    return juce::String::fromUTF8 (name.c_str()).replaceCharacters (":/\\", "---");
}

tt::ZipDate zipDateNow()
{
    const auto t = juce::Time::getCurrentTime();
    tt::ZipDate d;
    d.year = t.getYear();
    d.month = t.getMonth() + 1;
    d.day = t.getDayOfMonth();
    d.hour = t.getHours();
    d.minute = t.getMinutes();
    d.second = t.getSeconds();
    return d;
}

juce::File& defaultParentForTest()
{
    static juce::File f;
    return f;
}

bool writeBytes (const juce::File& f, const std::vector<uint8_t>& bytes)
{
    return f.replaceWithData (bytes.data(), bytes.size());
}
} // namespace

ExportService::ExportService (EngineApi& e) : engine_ (e) {}

ExportService::ExportService (EngineApi& e, const juce::File& parent) : engine_ (e), parent_ (parent) {}

juce::File ExportService::folder() const
{
    // Resolved on every call, so the test override set after the editor was made still counts.
    if (parent_ != juce::File())
        return parent_.getChildFile ("Exports");
    if (defaultParentForTest() != juce::File())
        return defaultParentForTest().getChildFile ("Exports");
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("TupsTaps").getChildFile ("Exports");
}

std::vector<tt::ExportFile> ExportService::collect (ExportKind kind, Packing packing, juce::String& error)
{
    auto files = engine_.exportFiles (kind);
    if (files.empty())
        return files;
    if (packing == Packing::zip && (kind == ExportKind::stems || kind == ExportKind::kit))
    {
        const auto snap = engine_.snapshot();
        if (snap->exportPlan == nullptr)
        {
            error = "no export plan";
            return {};
        }
        std::vector<tt::ZipFile> zf;
        zf.reserve (files.size());
        for (auto& f : files)
            zf.push_back ({ f.name, std::move (f.bytes) });
        tt::ExportFile z;
        z.name = kind == ExportKind::stems ? snap->exportPlan->stemsZipName : snap->exportPlan->kitZipName;   // index.html:993
        z.bytes = tt::zipStore (zf, zipDateNow());
        std::vector<tt::ExportFile> out;
        out.push_back (std::move (z));
        return out;
    }
    return files;
}

ExportService::Prepared ExportService::prepare (ExportKind kind, Packing packing)
{
    Prepared r;
    auto files = collect (kind, packing, r.error);
    if (files.empty())
        return r;

    // A new folder per export, named by the time ("2026-12-12 07-55-03", then "... (2)" within the same second). Old ones are
    // never removed: a DAW that did not copy a dragged file into its project still finds it.
    const auto root = folder();
    if (! root.createDirectory())
    {
        r.error = "could not make " + root.getFullPathName();
        return r;
    }
    const auto dir = root.getNonexistentChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"), {}, true);
    if (! dir.createDirectory())
    {
        r.error = "could not make " + dir.getFullPathName();
        return r;
    }
    last_ = dir;
    for (const auto& f : files)
    {
        const auto file = dir.getChildFile (safeName (f.name));
        if (! writeBytes (file, f.bytes))
        {
            r.files.clear();
            r.error = "could not write " + file.getFileName();
            return r;
        }
        r.files.add (file);
    }
    return r;
}

std::optional<tt::ExportFile> ExportService::singleFile (ExportKind kind)
{
    juce::String error;
    auto files = collect (kind, Packing::zip, error);
    if (files.empty())
        return std::nullopt;
    return std::move (files.front());
}

bool ExportService::saveTo (ExportKind kind, const juce::File& target, juce::String& error)
{
    auto f = singleFile (kind);
    if (! f)
    {
        error = "nothing to save";
        return false;
    }
    return write (*f, target, error);
}

bool ExportService::write (const tt::ExportFile& f, const juce::File& target, juce::String& error)
{
    if (! writeBytes (target, f.bytes))
    {
        error = "could not write " + target.getFileName();
        return false;
    }
    return true;
}

bool ExportService::dragOut (const juce::StringArray& paths, juce::Component* source, std::function<void()> done)
{
    if (paths.isEmpty())
        return false;
    if (dragHook())
        return dragHook() (paths, false, source);
    return juce::DragAndDropContainer::performExternalDragDropOfFiles (paths, false, source, std::move (done));
}

void ExportService::setDragOutForTest (DragOutFn fn)
{
    dragHook() = std::move (fn);
}

void ExportService::setDefaultParentForTest (const juce::File& parent)
{
    defaultParentForTest() = parent;
}

} // namespace tt::plugin
