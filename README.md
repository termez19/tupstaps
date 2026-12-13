<p align="center">
  <img src="assets/icon/tupstaps-icon-1024.png" width="128" alt="TupsTaps icon">
</p>

<h1 align="center">TupsTaps</h1>

<p align="center">
  <b>Any sound in, a beat out.</b><br>
  Drop a recording: TupsTaps cuts it into hits, sorts them into five lanes and builds a beat from them. Then draw the groove.
</p>

<p align="center">
  <img alt="macOS 12+" src="https://img.shields.io/badge/macOS-12%2B-black?logo=apple">
  <img alt="Apple silicon" src="https://img.shields.io/badge/Apple%20silicon-arm64-black">
  <img alt="VST3 · CLAP · Standalone" src="https://img.shields.io/badge/VST3%20%C2%B7%20CLAP%20%C2%B7%20Standalone-7dff00">
  <a href="LICENSE"><img alt="License: AGPL v3" src="https://img.shields.io/badge/license-AGPL--3.0-blue"></a>
</p>

<p align="center">
  <img src="docs/screenshots/main.png" width="880" alt="TupsTaps: the stage with the beat and the density curve, the step grid of five lanes, the groove panel and the mix">
</p>

## What it does

Drop any sound on the window: a kitchen, a walk, a drum loop, your voice. TupsTaps finds where something starts, cuts
the recording into hits and gives each hit a kind: **tups** (kick), **taps** (snare, clap), **percs** (hat, perc),
**tones** (tonal) and **texture** (noise, fx). Then it builds a loop of 1, 2 or 4 bars from them. The stage shows exactly
what you hear; the grid under it shows every hit on its step.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/curves.png" alt="drawing the offbeat curve on the stage"></td>
    <td width="50%"><img src="docs/screenshots/groove.png" alt="the groove panel with the list of trap styles open"></td>
  </tr>
  <tr>
    <td><b>Draw the groove.</b> Three curves run over the loop: <i>density</i> (how many hits), <i>offbeat</i> (how far
    off the grid) and <i>repeat</i> (how much each bar echoes the last). Drag on the stage to draw one, snap the dots to
    bars, beats or 16ths. Click a step in the grid to force it on or off.</td>
    <td><b>Styles by genre.</b> 32 styles in trap (phonk, memphis, rage, plugg, drill, detroit...), boom bap (golden era,
    lo-fi, jazzy...), hip hop (g-funk, crunk, bounce, old school...), edm and reggaeton (dembow dominicano, lento,
    dancehall...), each with its kick and snare skeleton, hat figures and rolls into the snare. Or <i>the source
    itself</i>: the rhythm of your own recording.</td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/kit.png" alt="the kit panel"></td>
    <td><img src="docs/screenshots/sound.png" alt="the sound panel"></td>
  </tr>
  <tr>
    <td><b>The kit.</b> Up to 8 hits, the clearest ones that differ, each drawn as its wave. Hear one, mark a
    favourite, skip one, or move it to another lane.</td>
    <td><b>Sound per lane.</b> Pitch, decay, tone and space for each lane, a tape section (reverse, stutter, pitch
    spread) and a dirt panel.</td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/family.png" alt="the family of eight children"></td>
    <td><img src="docs/screenshots/source.png" alt="the source panel"></td>
  </tr>
  <tr>
    <td><b>Dice and family.</b> Roll a whole new beat from the same sound, or only the kit, the groove or the sound.
    Lock a lane to keep it. The family shows eight children of the current groove: hold one to hear it in time,
    double-click to take it.</td>
    <td><b>The source.</b> Your recording with its cuts, coloured by kind. One slider sets how sensitive the cutting
    is. Two built-in demos to start with.</td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/export.png" alt="the export menu"></td>
    <td><img src="docs/screenshots/help.png" alt="the help overlay"></td>
  </tr>
  <tr>
    <td><b>Out.</b> Press the logo for the beat as .wav, stems (a .wav per lane), the kit (every hit as a .wav plus the
    .mid) or MIDI. Drag any of them straight into your DAW. Dragging the logo itself drops the beat.</td>
    <td><b>Help on one screen.</b> The <code>?</code> explains every gesture and key. Every gesture is one undo step.
    Everything stays on your Mac: nothing is uploaded.</td>
  </tr>
</table>

In a host the loop follows the host tempo and position; in the standalone app it has its own tempo. The project is
saved with the host session, the source recording included.

### Keys

| Key | What |
|---|---|
| Space | play / stop |
| D | dice: a whole new beat |
| K, G, S | dice only the kit, the groove or the sound |
| N | nudge: change about one step in eight |
| 1-6 | open a panel |
| O | out: the export menu |
| Cmd-Z, Shift-Cmd-Z | undo, redo |
| Esc | close |

## Requirements

- A Mac with Apple silicon (M1 or later). Intel Macs are not supported (the build is arm64 only).
- macOS 12 or newer.
- A host that loads VST3 or CLAP: Ableton Live, Reaper, Bitwig, FL Studio, Cubase, Studio One and others.
  Logic Pro and GarageBand need Audio Units, which TupsTaps does not build.

## Installing a downloaded build

### 1. Download

Get `TupsTaps-<version>-macos-arm64.zip` from [Releases](https://github.com/termez19/tupstaps/releases/latest) and
double-click it. The `TupsTaps` folder inside has three things:

| File | What it is | Where it goes |
|---|---|---|
| `TupsTaps.vst3` | the plugin for most hosts | `~/Library/Audio/Plug-Ins/VST3` |
| `TupsTaps.clap` | the same plugin in CLAP format (Bitwig, Reaper) | `~/Library/Audio/Plug-Ins/CLAP` |
| `TupsTaps.app` | a standalone app, no host needed | `/Applications` |

You only need the ones you will use.

### 2. Copy

In Finder press Cmd+Shift+G, paste the folder path from the table and drag the file there. If the `VST3` or `CLAP`
folder does not exist, create it. `~/Library` is the Library folder in your home folder, not the one at the disk root.

### 3. Remove the quarantine flag

TupsTaps is signed ad hoc and not notarized by Apple, so macOS marks a downloaded copy as quarantined and refuses to
load it: the host skips the plugin, or macOS says the file "is damaged" or "cannot be opened". The file is fine; the
flag has to go. Open Terminal and run the lines for what you installed:

    xattr -cr ~/Library/Audio/Plug-Ins/VST3/TupsTaps.vst3
    xattr -cr ~/Library/Audio/Plug-Ins/CLAP/TupsTaps.clap
    xattr -cr /Applications/TupsTaps.app

No output means it worked.

### 4. Load it

Restart the host or rescan plugins (in Ableton Live: Settings, Plug-Ins, Rescan). TupsTaps is an instrument: put it on
a MIDI track, open its window, drop a sound on it (or load a demo in the source panel) and press play in the host or
Space in the window. The standalone app opens like any other app.

### If it still does not load

- Check the Mac: Apple menu, About This Mac. TupsTaps runs only on Apple silicon (M1 or later) with macOS 12 or newer.
- Re-sign the copy, then repeat step 3 and rescan:

      codesign --force --deep -s - ~/Library/Audio/Plug-Ins/VST3/TupsTaps.vst3

- Logic Pro and GarageBand cannot load it: they need Audio Units, which TupsTaps does not build.

### Uninstall

Delete the files you copied. Files you dragged out of the plugin are kept in `~/Music/TupsTaps/Exports`, a folder per
export, so a DAW that did not copy them into its project still finds them. Delete that folder when you no longer need
them.

## Building from source

Needs CMake 3.28+, Ninja, Xcode command line tools (Apple clang, C++20), Node.js 22+ (it generates the golden test data
from the JavaScript reference in `ref/`) and `jq` (for `tools/check.sh`). JUCE, clap-juce-extensions and Catch2 are
downloaded by CMake.

    sh tools/configure.sh Release build
    cmake --build build
    sh tools/install.sh          # copies VST3, CLAP and the app, signs each copy ad hoc

Outputs: `build/TupsTaps_artefacts/Release/{VST3/TupsTaps.vst3,CLAP/TupsTaps.clap,Standalone/TupsTaps.app}`.
`tools/install.sh --dry-run` only prints; `TUPSTAPS_PLUGINS_DIR` and `TUPSTAPS_APPS_DIR` change the target folders. To
use dependency sources you already have instead of downloading them, set `TUPSTAPS_DEPS_DIR` (see the top of
`tools/configure.sh`).

Layout: `src/core` is the engine (analysis, rhythm, pattern, render, export, session; pure C++20, no JUCE), `src/plugin`
is the JUCE plugin, its engine thread, the loop player and the editor (`src/plugin/ui`), `src/cli` is the command-line
version, `ref/` is the JavaScript reference that produces the golden test data, `tests/` are the Catch2 tests, `tools/`
are the scripts. `tupstaps_ui_tool` (`tools/ui/`) draws the editor without a host: `snap --out DIR` writes every UI
state as PNG, `icon --out FILE.png` draws the app icon.

TupsTaps started as a browser prototype; the C++ engine is a literal port of it, checked number for number against
the golden data. Comments like `dsp.js:NNN` and `index.html:NNN` point at lines of that prototype. Its engine is in
`ref/js/dsp.js`; the page itself is not part of this repository.

### Command line

`tupstaps-cli` (built by `sh tools/check.sh core` into `build-core/bin/`) does the same without a window:

    tupstaps-cli analyze --demo kitchen
    tupstaps-cli analyze --in loop.wav --sens 0.6
    tupstaps-cli beat --in loop.wav --style trap --bpm 140 --bars 2 --out out
    tupstaps-cli render-state --state out/session.json --demo kitchen --out out2

`analyze` prints JSON: the hits with their kinds and features, the rhythm of the source. `beat` builds a beat as the
plugin does and writes the wav, stems, kit, mid, `summary.json` and `session.json` into the folder. `tupstaps-cli`
without arguments prints the full usage.

## Tests

    sh tools/check.sh

Prints PASS, FAIL, SKIP or WARN per stage, then `RESULT PASS` or `RESULT FAIL`; exit code 0 only on PASS. Logs are in
`<build dir>/check-logs/`.

| mode | what |
|---|---|
| `core` | `build-core` (Release, no plugin): build, ctest (unit tests, golden tests against the JS reference), `cli_smoke`, static checks |
| `asan` | `build-asan`: the same ctest with the address and undefined behaviour sanitizers |
| `golden` | regenerate the golden data with Node.js and check it against the hashes in `ref/lock` (no compiler) |
| `static` | source checks: no JUCE in `src/core`, `-ffp-contract=off` on core and tests, no audio files in git, generated tables up to date |
| `plugin-tests` | the plugin tests (`build`, Release, with the plugin) |
| `ui` | `tupstaps_ui_tool snap`: every UI state gets a PNG |
| `plugin` | plugin-tests, ui, the VST3, CLAP and Standalone builds, [pluginval](https://github.com/Tracktion/pluginval) and [clap-validator](https://github.com/free-audio/clap-validator) |
| `full` | core, asan and plugin |

With no argument on `main` it runs `full`; on another branch it picks the stages from the changed files. pluginval is
expected at `/Applications/pluginval.app` (or `TT_PLUGINVAL`), clap-validator in `PATH` (or `TT_CLAP_VALIDATOR`); a
missing validator is SKIP, not FAIL.

## Known limits

- The engine runs at 48 kHz; the loop is converted to the host rate.
- The time signature is 4/4; a loop is 1, 2 or 4 bars.
- A source is cut to its first 90 seconds. The project keeps the source inside (24 bit mono, 48 kHz).
- TupsTaps has no host parameters, so nothing can be automated from the host. MIDI input is ignored.
- The family of eight is not saved with the project: a loaded project starts a new one.
- Hosts may keep keys for themselves: Space and the letter keys reach the plugin only while its window has the focus.
  The mouse never depends on a key.

## License

TupsTaps is free software under the GNU Affero General Public License v3.0, see [LICENSE](LICENSE).

Third-party code, downloaded at build time or kept in the repository:

- [JUCE](https://github.com/juce-framework/JUCE), AGPLv3 (or a commercial JUCE licence).
- [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) and [CLAP](https://github.com/free-audio/clap), MIT.
- The VST3 SDK, as shipped inside JUCE, under its own licence.
- [Catch2](https://github.com/catchorg/Catch2) (tests only), Boost Software License 1.0.
- `third_party/v8_ieee754`: math functions from [V8](https://github.com/v8/v8) (BSD 3-clause), based on fdlibm by Sun
  Microsystems; both licences are next to the code.
- [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) font in `assets/fonts`, SIL Open Font License 1.1 (the
  licence file is next to it).

VST is a registered trademark of Steinberg Media Technologies GmbH.
