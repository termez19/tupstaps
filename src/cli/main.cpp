// tupstaps-cli: makes a beat from a WAV file or a demo without the plugin, and prints the analysis of a source. No JUCE.
//   tupstaps-cli --version
//   tupstaps-cli rng --seed N --n K                    K numbers of the generator, one per line, %.17g
//   tupstaps-cli analyze SOURCE [--sens S]             JSON: the slices with classes and features, the rhythm of the source
//   tupstaps-cli beat SOURCE [--seed N] [--style NAME] [--bpm B] [--bars 1|2|4] [--out DIR]
//                                                      a finished beat as the plugin makes it; DIR gets the wav, the stems,
//                                                      the kit, the mid, summary.json and session.json; summary.json goes to stdout
//   tupstaps-cli render-state --state FILE [SOURCE] [--seed N] [--out DIR]
//                                                      the beat of a saved session JSON (or of a TTP1 project blob)
// SOURCE is one of: --in FILE.wav | --demo NAME | --raw-f32 FILE (mono float32 little endian at 48000, taken as it is).
// --no-quantize skips the 24 bit grid of the source (the plugin always puts a source on it, decision D19); the two
// service flags --raw-f32 and --no-quantize exist to compare with the prototype.
// Exit codes: 0 ok, 1 the output could not be written, 2 bad arguments, 3 bad input data.

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "core/analysis/analysis.h"
#include "core/demo.h"
#include "core/export_bundle.h"
#include "core/json.h"
#include "core/products.h"
#include "core/project_blob.h"
#include "core/rhythm.h"
#include "core/rng.h"
#include "core/session.h"
#include "core/source_prep.h"
#include "core/state.h"
#include "core/state_json.h"
#include "core/tables.h"
#include "wav_read.h"

namespace
{

constexpr int kExitOk = 0;
constexpr int kExitOutput = 1;
constexpr int kExitArgs = 2;
constexpr int kExitInput = 3;
constexpr double kRate = 48000.0;   // the rate of the engine (the plugin: kEngineRate)

void usage (std::FILE* f)
{
    std::fprintf (f,
        "tupstaps-cli 0.1.0\n"
        "usage:\n"
        "  tupstaps-cli --version\n"
        "  tupstaps-cli rng --seed N --n K\n"
        "  tupstaps-cli analyze SOURCE [--sens S] [--no-quantize]\n"
        "  tupstaps-cli beat SOURCE [--seed N] [--style NAME] [--bpm B] [--bars 1|2|4] [--out DIR] [--no-quantize]\n"
        "  tupstaps-cli render-state --state FILE [SOURCE] [--seed N] [--out DIR] [--no-quantize]\n"
        "SOURCE: --in FILE.wav | --demo kitchen|\"junk drawer\" | --raw-f32 FILE\n"
        "--style: one of the styles of the plugin or \"the source itself\"\n"
        "exit codes: 0 ok, 1 output error, 2 bad arguments, 3 bad input data\n");
}

int badArgs (const std::string& msg)
{
    std::fprintf (stderr, "tupstaps-cli: %s\n", msg.c_str());
    usage (stderr);
    return kExitArgs;
}

int badInput (const std::string& msg)
{
    std::fprintf (stderr, "tupstaps-cli: %s\n", msg.c_str());
    return kExitInput;
}

int badOutput (const std::string& msg)
{
    std::fprintf (stderr, "tupstaps-cli: %s\n", msg.c_str());
    return kExitOutput;
}

struct Args
{
    std::string in, demo, rawF32, out, style, state;
    bool haveIn = false, haveDemo = false, haveRaw = false;
    std::optional<uint32_t> seed;
    std::optional<double> sens, bpm;
    std::optional<int> bars;
    std::optional<long> n;
    bool noQuantize = false;
};

bool parseUnsigned (const char* s, unsigned long long hi, unsigned long long& v)
{
    if (*s == '\0' || *s == '-' || *s == '+') return false;
    char* end = nullptr;
    errno = 0;
    const unsigned long long x = std::strtoull (s, &end, 10);
    if (end == s || *end != '\0' || errno != 0 || x > hi) return false;
    v = x;
    return true;
}

bool parseNumber (const char* s, double lo, double hi, double& v)
{
    char* end = nullptr;
    errno = 0;
    const double x = std::strtod (s, &end);
    if (end == s || *end != '\0' || errno != 0 || ! std::isfinite (x) || x < lo || x > hi) return false;
    v = x;
    return true;
}

// Returns an empty string on success, else the error text. `allowed` lists the flags of the command.
std::string parseArgs (int argc, char** argv, int first, const std::vector<std::string>& allowed, Args& a)
{
    for (int i = first; i < argc; ++i)
    {
        const std::string s = argv[i];
        bool ok = false;
        for (const std::string& f : allowed) ok = ok || f == s;
        if (! ok) return "unknown or unexpected argument " + s;
        if (s == "--no-quantize")
        {
            a.noQuantize = true;
            continue;
        }
        if (i + 1 >= argc) return "option " + s + " needs a value";
        const char* v = argv[++i];
        unsigned long long u = 0;
        double d = 0;
        if (s == "--in") { a.in = v; a.haveIn = true; }
        else if (s == "--demo") { a.demo = v; a.haveDemo = true; }
        else if (s == "--raw-f32") { a.rawF32 = v; a.haveRaw = true; }
        else if (s == "--out") a.out = v;
        else if (s == "--style") a.style = v;
        else if (s == "--state") a.state = v;
        else if (s == "--seed")
        {
            if (! parseUnsigned (v, 4294967295ull, u)) return "--seed wants a whole number from 0 to 4294967295";
            a.seed = static_cast<uint32_t> (u);
        }
        else if (s == "--n")
        {
            if (! parseUnsigned (v, 1000000ull, u)) return "--n wants a whole number from 0 to 1000000";
            a.n = static_cast<long> (u);
        }
        else if (s == "--sens")
        {
            if (! parseNumber (v, 0.0, 1.0, d)) return "--sens wants a number from 0 to 1";
            a.sens = d;
        }
        else if (s == "--bpm")
        {
            if (! parseNumber (v, 20.0, 400.0, d)) return "--bpm wants a number from 20 to 400";
            a.bpm = d;
        }
        else if (s == "--bars")
        {
            if (! parseUnsigned (v, 4, u) || (u != 1 && u != 2 && u != 4)) return "--bars wants 1, 2 or 4";
            a.bars = static_cast<int> (u);
        }
    }
    return {};
}

int sourceCount (const Args& a) { return int (a.haveIn) + int (a.haveDemo) + int (a.haveRaw); }

bool readFile (const std::string& path, std::vector<uint8_t>& bytes)
{
    std::ifstream f (path, std::ios::binary);
    if (! f) return false;
    bytes.assign (std::istreambuf_iterator<char> (f), std::istreambuf_iterator<char>());
    return true;
}

bool writeFile (const std::filesystem::path& path, const std::vector<uint8_t>& bytes)
{
    std::ofstream f (path, std::ios::binary | std::ios::trunc);
    if (! f) return false;
    f.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
    return bool (f);
}

struct Source
{
    std::vector<float> x;
    std::string name;
};

// The source as the plugin takes it (decision D19): a file through prepareSource at 48000, a demo through demoSource,
// then always quantize24 (unless --no-quantize). A raw file is taken as it is. Returns 0 or an exit code.
int loadSource (const Args& a, Source& src)
{
    if (a.haveRaw)
    {
        std::vector<uint8_t> bytes;
        if (! readFile (a.rawF32, bytes)) return badInput ("could not open " + a.rawF32);
        if (bytes.empty() || bytes.size() % 4 != 0) return badInput ("the raw float32 file is empty or its size is not a multiple of 4");
        src.x.resize (bytes.size() / 4);
        std::memcpy (src.x.data(), bytes.data(), bytes.size());
        src.name = "raw";
    }
    else if (a.haveDemo)
    {
        tt::DemoSource d = tt::demoSource (a.demo, kRate);
        if (d.x.empty()) return badArgs ("there is no demo called " + a.demo);
        src.x = std::move (d.x);
        src.name = a.demo + " demo";                            // index.html:1515
    }
    else
    {
        ttcli::WavData wav;
        std::string err;
        if (! ttcli::readWavFile (a.in, wav, err)) return badInput (a.in + ": " + err);
        tt::PreparedSource prep = tt::prepareSource (wav.channels, wav.sampleRate, kRate);
        if (prep.x.empty()) return badInput (a.in + ": there is no sound in it");
        if (prep.cut) std::fprintf (stderr, "tupstaps-cli: only the first 90 s are used\n");
        src.x = std::move (prep.x);
        const std::string file = std::filesystem::path (a.in).filename().string();
        src.name = tt::sourceName (file);
    }
    if (! a.noQuantize) tt::quantize24 (src.x);
    return 0;
}

void printJson (const tt::json::Value& v, std::FILE* f)
{
    std::string text;
    if (! tt::json::tryWrite (v, text)) text = "null";
    std::fprintf (f, "%s\n", text.c_str());
}

tt::json::Value kitJson (const tt::State& S)
{
    using tt::json::Value;
    Value kit = Value::array();
    for (const auto& lane : S.kit)
    {
        Value l = Value::array();
        for (int id : lane) l.push (Value (id));
        kit.push (std::move (l));
    }
    return kit;
}

// ---------- rng ----------
int cmdRng (int argc, char** argv)
{
    Args a;
    if (const std::string e = parseArgs (argc, argv, 2, { "--seed", "--n" }, a); ! e.empty()) return badArgs (e);
    if (! a.seed) return badArgs ("rng needs --seed");
    if (! a.n) return badArgs ("rng needs --n");
    tt::Rng r (*a.seed);
    for (long i = 0; i < *a.n; ++i) std::printf ("%.17g\n", r());
    return kExitOk;
}

// ---------- analyze ----------
int cmdAnalyze (int argc, char** argv)
{
    Args a;
    if (const std::string e = parseArgs (argc, argv, 2, { "--in", "--demo", "--raw-f32", "--sens", "--no-quantize" }, a); ! e.empty())
        return badArgs (e);
    if (sourceCount (a) != 1) return badArgs ("analyze needs exactly one of --in, --demo, --raw-f32");
    Source src;
    if (const int rc = loadSource (a, src); rc != 0) return rc;

    const double sens = a.sens ? *a.sens : tt::defaultState().sens;
    const std::vector<tt::Slice> slices = tt::analyze (src.x, kRate, sens);   // what Session::cut does
    const std::optional<tt::Rhythm> rhythm = tt::sourceRhythm (slices, kRate);

    using tt::json::Value;
    Value o = Value::object();
    o.set ("source", Value (src.name));
    o.set ("sr", Value (kRate));
    o.set ("length", Value (static_cast<double> (src.x.size())));
    o.set ("sens", Value (sens));
    Value sl = Value::array();
    for (const tt::Slice& s : slices) sl.push (tt::toJson (s));
    o.set ("slices", std::move (sl));
    o.set ("rhythm", rhythm ? tt::toJson (*rhythm) : Value());
    printJson (o, stdout);
    return kExitOk;
}

// ---------- beat ----------
// Makes the products of the session, writes the files when `out` is given and prints summary.json.
int finishBeat (tt::Session& session, const std::string& out)
{
    namespace fs = std::filesystem;
    using tt::json::Value;
    if (session.slices().empty()) return badInput ("no hits were found in the source, there is nothing to make a beat from");

    const tt::State& S = session.state();
    const tt::Products P = tt::computeProducts (S, session.rset(), session.slices(), session.rhythm(), kRate, false);
    const std::string& name = session.sourceName();

    std::size_t hits = 0;
    Value byLane = Value::object();
    for (std::size_t l = 0; l < tt::kLanes; ++l)
    {
        const std::size_t n = P.pat.lanes[l].hits.size();
        hits += n;
        byLane.set (tt::kLaneNames[l], Value (static_cast<double> (n)));
    }

    Value summary = Value::object();
    summary.set ("source", Value (name));
    summary.set ("slices", Value (static_cast<double> (session.slices().size())));
    summary.set ("style", Value (S.style));
    summary.set ("bpm", Value (S.bpm));
    summary.set ("bars", Value (S.bars));
    summary.set ("swing", Value (S.swing));
    summary.set ("kit", kitJson (S));
    summary.set ("kitSeed", Value (static_cast<double> (session.kitSeed())));
    summary.set ("randCalls", Value (static_cast<double> (session.randCalls())));
    if (const tt::Rhythm* r = session.rhythm())
    {
        Value rj = Value::object();
        rj.set ("bpm", Value (r->bpm));
        rj.set ("fit", Value (r->fit));
        summary.set ("rhythm", std::move (rj));
    }
    else
        summary.set ("rhythm", Value());
    summary.set ("hits", Value (static_cast<double> (hits)));
    summary.set ("hitsByLane", std::move (byLane));
    summary.set ("loopSamples", Value (static_cast<double> (P.mix ? P.mix->size() : 0)));

    if (! out.empty())
    {
        std::error_code ec;
        fs::create_directories (fs::path (out) / "stems", ec);
        fs::create_directories (fs::path (out) / "kit", ec);
        if (ec) return badOutput ("could not make the folder " + out + ": " + ec.message());
        const fs::path dir (out);
        Value files = Value::array();
        auto put = [&] (const fs::path& sub, const tt::ExportFile& f) {
            const fs::path rel = sub.empty() ? fs::path (f.name) : sub / f.name;
            files.push (Value (rel.generic_string()));
            return writeFile (dir / rel, f.bytes);
        };
        bool ok = put ({}, tt::beatWav (name, S, P, kRate)) && put ({}, tt::midiBytes (name, S, P));
        for (const tt::ExportFile& f : tt::stemFiles (name, S, P, kRate)) ok = ok && put ("stems", f);
        for (const tt::ExportFile& f : tt::kitFiles (name, S, P, session.slices(), kRate)) ok = ok && put ("kit", f);
        summary.set ("files", std::move (files));
        std::string sj, ss;
        tt::json::tryWrite (summary, sj);
        tt::json::tryWrite (session.toJson(), ss);
        sj += "\n";
        ss += "\n";
        ok = ok && writeFile (dir / "summary.json", std::vector<uint8_t> (sj.begin(), sj.end()));
        ok = ok && writeFile (dir / "session.json", std::vector<uint8_t> (ss.begin(), ss.end()));
        if (! ok) return badOutput ("could not write the files into " + out);
    }
    printJson (summary, stdout);
    return kExitOk;
}

int cmdBeat (int argc, char** argv)
{
    Args a;
    if (const std::string e = parseArgs (argc, argv, 2,
            { "--in", "--demo", "--raw-f32", "--seed", "--style", "--bpm", "--bars", "--out", "--no-quantize" }, a); ! e.empty())
        return badArgs (e);
    if (sourceCount (a) != 1) return badArgs ("beat needs exactly one of --in, --demo, --raw-f32");
    if (! a.style.empty() && a.style != tt::kSource && tt::findStyle (a.style) == nullptr)
    {
        std::string names;
        for (const tt::StyleDef& s : tt::styles()) names += (names.empty() ? "" : ", ") + s.name;
        return badArgs ("there is no style called " + a.style + " (styles: " + names + ", " + std::string (tt::kSource) + ")");
    }
    Source src;
    if (const int rc = loadSource (a, src); rc != 0) return rc;

    tt::Session session (a.seed ? *a.seed : 1u, kRate);
    session.setSource (std::move (src.x), src.name);
    if (! a.style.empty() && ! session.setStyle (a.style))
        return badInput ("the source has no rhythm of its own to make the style " + a.style + " from");
    if (a.bpm || a.bars)
    {
        session.before();
        if (a.bpm) session.state().bpm = *a.bpm;
        if (a.bars) session.state().bars = *a.bars;
        session.dirtyP();
    }
    return finishBeat (session, a.out);
}

// ---------- render-state ----------
int cmdRenderState (int argc, char** argv)
{
    Args a;
    if (const std::string e = parseArgs (argc, argv, 2,
            { "--state", "--in", "--demo", "--raw-f32", "--seed", "--out", "--no-quantize" }, a); ! e.empty())
        return badArgs (e);
    if (a.state.empty()) return badArgs ("render-state needs --state");
    if (sourceCount (a) > 1) return badArgs ("give at most one of --in, --demo, --raw-f32");

    std::vector<uint8_t> bytes;
    if (! readFile (a.state, bytes)) return badInput ("could not open " + a.state);

    std::string jsonText, blobName;
    std::vector<float> blobSource;
    const bool blob = bytes.size() >= 4 && std::memcmp (bytes.data(), "TTP1", 4) == 0;
    if (blob)
    {
        const tt::UnpackResult u = tt::unpackProject (bytes);
        if (! u.ok) return badInput (a.state + ": " + u.error);
        jsonText = u.project.json;
        blobName = u.project.name;
        // as the plugin loads a project: the source is already on the grid, only another rate is brought to 48000
        blobSource = u.project.source;
        if (! blobSource.empty() && u.project.sr != kRate)
        {
            blobSource = tt::prepareSource (std::vector<std::vector<float>> { std::move (blobSource) }, u.project.sr, kRate).x;
            tt::quantize24 (blobSource);
        }
    }
    else
        jsonText.assign (bytes.begin(), bytes.end());

    std::string err;
    const tt::json::Value v = tt::json::parse (jsonText, err);
    if (! err.empty()) return badInput (a.state + ": " + err);

    Source src;
    if (sourceCount (a) == 1)
    {
        if (const int rc = loadSource (a, src); rc != 0) return rc;
    }
    else if (blob && ! blobSource.empty())
    {
        src.x = std::move (blobSource);
        src.name = blobName;
    }
    else
        return badArgs ("render-state needs a source: --in, --demo or --raw-f32 (or a TTP1 project as --state)");

    tt::Session session (a.seed ? *a.seed : 1u, kRate);
    if (! session.fromJson (v, err)) return badInput (a.state + ": " + err);
    // the source of a saved project comes back without any dice (no random call)
    session.restoreSource (std::move (src.x), session.sourceName().empty() ? src.name : session.sourceName());
    return finishBeat (session, a.out);
}

} // namespace

int main (int argc, char** argv)
{
    if (argc == 2 && std::strcmp (argv[1], "--version") == 0)
    {
        std::puts ("tupstaps-cli 0.1.0");
        return kExitOk;
    }
    if (argc >= 2)
    {
        const std::string cmd = argv[1];
        if (cmd == "rng") return cmdRng (argc, argv);
        if (cmd == "analyze") return cmdAnalyze (argc, argv);
        if (cmd == "beat") return cmdBeat (argc, argv);
        if (cmd == "render-state") return cmdRenderState (argc, argv);
    }
    return badArgs (argc >= 2 ? std::string ("unknown command ") + argv[1] : "no command");
}
