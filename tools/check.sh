#!/bin/sh
# One entry point for every check.
# Usage: sh tools/check.sh [auto|core|asan|golden|static|plugin-tests|ui|plugin|full]   (default: auto)
#   core    build-core (Release, no plugin): build, ctest, cli_smoke, static
#   asan    build-asan (RelWithDebInfo, no plugin, address + undefined sanitizers): build, ctest
#   golden  node ref/make-golden.mjs --out build-golden, then --check-lock (no compiler, no lock)
#   static  source checks only (no compiler, no lock)
#   plugin-tests  build (Release, with the plugin), target tupstaps_plugin_tests, run it
#   ui            target tupstaps_ui_tool, snap --out build/ui-snap, every state gets a non-empty PNG
#   plugin        plugin-tests + ui + VST3, CLAP, Standalone (arm64), pluginval, clap-validator, no install in ~/Library
#   full    core + asan (+ plugin when cmake/plugin.cmake exists)
#   auto    on the base branch (TT_BASE_BRANCH, default main) this is full; on any other branch the
#           mode follows the paths changed against the merge-base (plus uncommitted and new files).
# Output: PASS / FAIL / SKIP / WARN lines, then RESULT PASS or RESULT FAIL. Exit code 0 only on PASS.
# Logs: <build dir>/check-logs/. Compiling modes wait while the load average is over 20.
# Env: TT_BASE_BRANCH. Dependency sources: TUPSTAPS_DEPS_DIR (see tools/configure.sh).
#      Validators: TT_PLUGINVAL, TT_CLAP_VALIDATOR (a missing tool is SKIP, not FAIL).
set -u
SELF=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
cd "$(dirname "$0")/.." || exit 2
ROOT=$(pwd)
PATH=/opt/homebrew/bin:$PATH
export PATH

MODE="${1:-auto}"
case "$MODE" in
    auto|core|asan|golden|static|plugin-tests|ui|plugin|full) ;;
    *) echo "usage: sh tools/check.sh [auto|core|asan|golden|static|plugin-tests|ui|plugin|full]"; exit 2 ;;
esac

# ---- Which stages to run -------------------------------------------------------------------------------------
# Stages: core asan golden static plugin-tests ui plugin. Result in $STAGES (space separated).

full_stages() {
    if [ -f cmake/plugin.cmake ]; then echo "core asan plugin"; else echo "core asan"; fi
}

# Stages from the changed paths.
auto_stages() {
    base="${TT_BASE_BRANCH:-main}"
    cur=$(git rev-parse --abbrev-ref HEAD 2>/dev/null)
    if [ "$cur" = "$base" ]; then full_stages; return; fi
    mb=$(git merge-base HEAD "$base" 2>/dev/null)
    if [ -z "$mb" ]; then full_stages; return; fi
    files=$( { git diff --name-only "$mb" 2>/dev/null; git ls-files --others --exclude-standard 2>/dev/null; } | sort -u)
    s_full=0; s_ui=0; s_pt=0; s_core=0; s_golden=0
    for f in $files; do
        case "$f" in
            CMakeLists.txt|cmake/*|tools/check.sh|tools/configure.sh) s_full=1 ;;
            src/plugin/ui/*|tools/ui/*.cpp|assets/*) s_ui=1; s_pt=1 ;;
            src/plugin/*|tests/plugin/*) s_pt=1 ;;
            src/core/*|src/cli/*|tests/*|tools/gen-tables.mjs) s_core=1 ;;
            ref/*) s_golden=1 ;;
            *) ;;
        esac
    done
    if [ $s_full -eq 1 ]; then full_stages; return; fi
    out=""
    [ $s_core -eq 1 ] && out="$out core asan"
    [ $s_golden -eq 1 ] && [ $s_core -eq 0 ] && out="$out golden"
    [ $s_pt -eq 1 ] && out="$out plugin-tests"
    [ $s_ui -eq 1 ] && out="$out ui"
    [ -z "$out" ] && out=" static"
    echo "$out"
}

if [ -n "${TT_STAGES:-}" ]; then
    STAGES="$TT_STAGES"
else
    case "$MODE" in
        auto) STAGES=$(auto_stages) ;;
        full) STAGES=$(full_stages) ;;
        *) STAGES="$MODE" ;;
    esac
fi

# ---- Helpers --------------------------------------------------------------------------------------------------
SUMMARY=""
fail=0
# res <stage name> <exit code> [log file]: prints PASS or FAIL (with the log tail); returns the exit code.
res() {
    if [ "$2" -eq 0 ]; then
        line="PASS $1"
    else
        line="FAIL $1"; fail=1
    fi
    echo "$line"
    SUMMARY="$SUMMARY$line
"
    if [ "$2" -ne 0 ] && [ -n "${3:-}" ] && [ -f "$3" ]; then
        echo "---- tail of $3"; tail -25 "$3"; echo "----"
    fi
    return "$2"
}
skip() { echo "SKIP $*"; SUMMARY="$SUMMARY""SKIP $*
"; }
warn() { echo "WARN $*"; SUMMARY="$SUMMARY""WARN $*
"; }
# fail_msg <stage name> <message>: FAIL line with an explanation.
fail_msg() { echo "$2"; res "$1" 1; }

# Load average and disk, checked before compiling.
check_machine() {
    waited=0
    while :; do
        load=$(uptime | awk -F'load averages?: ' '{print $2}' | awk '{gsub(",", " "); print int($1)}')
        [ "${load:-0}" -le 20 ] && break
        if [ $waited -ge 900 ]; then
            fail_msg load "load average is $load (over 20) for 15 minutes"
            return 1
        fi
        [ $waited -eq 0 ] && echo "waiting: load average is $load (over 20)"
        sleep 30
        waited=$((waited + 30))
    done
    used=$(df -P /System/Volumes/Data 2>/dev/null | awk 'NR==2 {gsub("%", "", $5); print $5}')
    if [ "${used:-0}" -gt 95 ]; then
        fail_msg disk "disk /System/Volumes/Data is ${used}% full (over 95%)"
        return 1
    fi
    return 0
}

# build_dir <dir> <build type> <cmake args...>: configure when needed, then build everything.
build_dir() {
    d="$1"; t="$2"; shift 2
    L="$d/check-logs"
    mkdir -p "$L"
    if [ ! -f "$d/build.ninja" ]; then
        sh tools/configure.sh "$t" "$d" "$@" > "$L/configure.log" 2>&1
        res "configure $d" $? "$L/configure.log" || return 1
    fi
    if [ -n "${BUILD_TARGETS:-}" ]; then
        # shellcheck disable=SC2086
        cmake --build "$d" --target $BUILD_TARGETS > "$L/build.log" 2>&1
    else
        cmake --build "$d" > "$L/build.log" 2>&1
    fi
    res "build $d${BUILD_TARGETS:+ ($BUILD_TARGETS)}" $? "$L/build.log"
}

run_ctest() { # <dir> <name> [extra ctest args...]
    d="$1"; n="$2"; shift 2
    ctest --test-dir "$d" --no-tests=error --output-on-failure "$@" > "$d/check-logs/$n.log" 2>&1
    rc=$?
    # ctest does not count a skipped test as a failure. Without node the golden manifest is empty and every golden
    # test skips: that must not read as PASS.
    if [ $rc -eq 0 ] && grep -q '\*\*\*Skipped' "$d/check-logs/$n.log"; then
        echo "tests were skipped in $n (golden data missing?):"
        grep '\*\*\*Skipped' "$d/check-logs/$n.log" | head -5
        rc=1
    fi
    res "$n" $rc "$d/check-logs/$n.log"
}

# ---- Stages ---------------------------------------------------------------------------------------------------
stage_static() {
    LS=build-core/check-logs
    mkdir -p "$LS"
    a=0
    # JUCE use, not the word: an include or juce:: (a comment that says JUCE is fine).
    if grep -rniE '#[[:space:]]*include.*juce|juce::' src/core > "$LS/static-juce.log" 2>&1; then
        echo "JUCE used in src/core:"; head -10 "$LS/static-juce.log"; a=1
    fi
    # every compile command of core and tests (from a build, if there was one) carries -ffp-contract=off
    for cc in build-core/compile_commands.json build-asan/compile_commands.json; do
        [ -f "$cc" ] || continue
        total=$(jq -r --arg r "$ROOT" '[.[] | select(.file | startswith($r + "/src/core/") or startswith($r + "/tests/"))] | length' "$cc" 2>/dev/null)
        bad=$(jq -r --arg r "$ROOT" '.[] | select((.file | startswith($r + "/src/core/") or startswith($r + "/tests/")) and (.command | contains("-ffp-contract=off") | not)) | .file' "$cc" 2>&1 | head -5)
        if [ "${total:-0}" -eq 0 ]; then
            echo "no core/tests entries in $cc"; a=1
        fi
        if [ -n "$bad" ]; then
            echo "-ffp-contract=off missing in $cc when compiling:"; echo "$bad"; a=1
        fi
    done
    # A colour, font or other JUCE object at namespace scope is made from a literal only, never copied from another global
    # (accent::main, grey::t1, ...): in the LTO plugin build the copy can run before the global it reads and stays
    # transparent (the lit genre and style chips of the groove panel were invisible that way).
    if grep -rnE '^(static |inline )?const juce::[A-Za-z]+ [A-Za-z0-9_]+ *(=|\{|\() *[A-Za-z_]' src/plugin \
         | grep -vE 'juce::(Colour|Rectangle<[a-z]+>) [A-Za-z0-9_]+ *(\{|\() *0x|juce::String::fromUTF8 \(' > "$LS/static-globals.log"; then
        echo "a global copied from another global (static init order):"; head -10 "$LS/static-globals.log"; a=1
    fi
    if grep -rnE '^[[:space:]]*inline const juce::[A-Za-z]+ [A-Za-z0-9_]+ *(=|\{|\() *[^0[:space:]]' src/plugin >> "$LS/static-globals.log"; then
        echo "an inline global not made from a literal:"; tail -5 "$LS/static-globals.log"; a=1
    fi
    if git ls-files | grep -iE '\.(wav|aif|aiff|mp3|flac|ogg)$'; then
        echo "audio files tracked in git"; a=1
    fi
    # tables.h and tables_gen.cpp agree with ref/js/dsp.js (the generator compares in memory with the files on disk)
    if [ -f tools/gen-tables.mjs ]; then
        node tools/gen-tables.mjs --check > "$LS/gen-tables.log" 2>&1
        res gen-tables $? "$LS/gen-tables.log"
    fi
    # known differences from the reference: lines without # in tests/golden/known-diffs/*.txt (a warning, not a failure)
    kd=$(cat tests/golden/known-diffs/*.txt 2>/dev/null | grep -cvE '^[[:space:]]*(#|$)')
    warn "known-diffs ${kd:-0}"
    if [ -d ref/lock ] && [ -f build-golden/manifest.json ] && [ -f ref/make-golden.mjs ]; then
        node ref/make-golden.mjs --out build-golden --check-lock > "$LS/check-lock.log" 2>&1 || {
            echo "check-lock failed:"; tail -10 "$LS/check-lock.log"; a=1; }
    fi
    res static $a
}

stage_core() {
    check_machine || return 1
    build_dir build-core Release -DTUPSTAPS_BUILD_PLUGIN=OFF || return 1
    run_ctest build-core ctest-core -E '^cli_smoke$'
    run_ctest build-core cli_smoke -R '^cli_smoke$'
    stage_static
}

stage_asan() {
    check_machine || return 1
    build_dir build-asan RelWithDebInfo -DTUPSTAPS_BUILD_PLUGIN=OFF -DTUPSTAPS_SANITIZE=ON || return 1
    run_ctest build-asan ctest-asan
}

stage_golden() {
    if [ ! -f ref/make-golden.mjs ]; then skip golden "no ref/make-golden.mjs"; return 0; fi
    L=build-golden/check-logs
    mkdir -p "$L"
    node ref/make-golden.mjs --out build-golden > "$L/golden.log" 2>&1
    res "golden generate" $? "$L/golden.log" || return 1
    node ref/make-golden.mjs --out build-golden --check-lock > "$L/check-lock.log" 2>&1
    res "golden check-lock" $? "$L/check-lock.log"
}

# ---- Plugin stages (the build dir "build": Release, with the plugin) -----------------------------------------------
PLUGIN_BUILD=build
PLUGIN_LOGS=$PLUGIN_BUILD/check-logs
PLUGIN_TARGETS_ALL="tupstaps_plugin_tests tupstaps_ui_tool TupsTaps_VST3 TupsTaps_CLAP TupsTaps_Standalone"
ARTEFACTS=$PLUGIN_BUILD/TupsTaps_artefacts/Release
VST3=$ARTEFACTS/VST3/TupsTaps.vst3
CLAP=$ARTEFACTS/CLAP/TupsTaps.clap
APP=$ARTEFACTS/Standalone/TupsTaps.app
PLUGINVAL="${TT_PLUGINVAL:-/Applications/pluginval.app/Contents/MacOS/pluginval}"
CLAP_VALIDATOR="${TT_CLAP_VALIDATOR:-$(command -v clap-validator || echo clap-validator)}"

# plugin_build <targets>: configure (once) and build the given targets of the plugin build dir.
plugin_build() {
    check_machine || return 1
    BUILD_TARGETS="$1"
    build_dir "$PLUGIN_BUILD" Release
    rc=$?
    BUILD_TARGETS=""
    return $rc
}

plugin_tests_run() {
    "$PLUGIN_BUILD/bin/tupstaps_plugin_tests" > "$PLUGIN_LOGS/plugin-tests.log" 2>&1
    res plugin-tests $? "$PLUGIN_LOGS/plugin-tests.log"
}

# Every registered UI state gets a PNG that is not empty.
ui_run() {
    tool=$PLUGIN_BUILD/bin/tupstaps_ui_tool
    out=$PLUGIN_BUILD/ui-snap
    rm -rf "$out"
    a=0
    expect=$("$tool" list 2> "$PLUGIN_LOGS/ui-list.err" | head -1)
    case "$expect" in ''|*[!0-9]*) echo "ui_tool list gave no number: '$expect'"; a=1; expect=0 ;; esac
    "$tool" snap --out "$out" > "$PLUGIN_LOGS/ui-snap.log" 2>&1 || a=1
    n=$(find "$out" -maxdepth 1 -name '*.png' 2>/dev/null | wc -l | tr -d ' ')
    small=$(find "$out" -maxdepth 1 -name '*.png' -size -1025c 2>/dev/null | wc -l | tr -d ' ')
    echo "snapshots: $n (states: $expect), under 1 KB: $small"
    [ "$expect" -gt 0 ] && [ "$n" -ge "$expect" ] || a=1
    [ "$small" -eq 0 ] || a=1
    res "ui snapshots ($n PNG)" $a "$PLUGIN_LOGS/ui-snap.log"
}

stage_plugin_tests() {
    if [ ! -f cmake/plugin.cmake ]; then skip plugin-tests "no cmake/plugin.cmake"; return 0; fi
    plugin_build tupstaps_plugin_tests && plugin_tests_run
}

stage_ui() {
    if [ ! -f cmake/plugin.cmake ]; then skip ui "no cmake/plugin.cmake"; return 0; fi
    plugin_build tupstaps_ui_tool && ui_run
}

stage_plugin() {
    if [ ! -f cmake/plugin.cmake ]; then skip plugin "no cmake/plugin.cmake"; return 0; fi
    PLUGIN_STAMP=$(mktemp -t tt_plugin_stamp)   # a TupsTaps bundle in ~/Library/Audio/Plug-Ins newer than this = the build installed it
    plugin_build "$PLUGIN_TARGETS_ALL" || { rm -f "$PLUGIN_STAMP"; return 1; }
    plugin_tests_run
    ui_run
    # the three formats are built
    a=0
    [ -d "$VST3" ] || { echo "missing $VST3"; a=1; }
    [ -e "$CLAP" ] || { echo "missing $CLAP"; a=1; }
    [ -d "$APP" ] || { echo "missing $APP"; a=1; }
    if [ -d "$APP" ]; then
        exe=$(ls "$APP"/Contents/MacOS/* 2>/dev/null | head -1)
        archs=$(lipo -archs "$exe" 2>/dev/null)
        [ "$archs" = "arm64" ] || { echo "Standalone architectures: '$archs' (want arm64)"; a=1; }
    fi
    res "plugin formats (vst3, clap, standalone arm64)" $a
    # pluginval on the VST3 (strictness 5, in process)
    if [ ! -x "$PLUGINVAL" ]; then
        skip pluginval "no $PLUGINVAL (TT_PLUGINVAL)"
    elif [ -d "$VST3" ]; then
        "$PLUGINVAL" --strictness-level 5 --validate-in-process --validate "$VST3" > "$PLUGIN_LOGS/pluginval.log" 2>&1
        res pluginval $? "$PLUGIN_LOGS/pluginval.log"
    fi
    # clap-validator on the CLAP
    if [ ! -x "$CLAP_VALIDATOR" ]; then
        skip clap-validator "no $CLAP_VALIDATOR (TT_CLAP_VALIDATOR)"
    elif [ -e "$CLAP" ]; then
        "$CLAP_VALIDATOR" validate "$CLAP" > "$PLUGIN_LOGS/clap-validator.log" 2>&1
        rc=$?
        # The validator itself crashes in param-conversions on a plugin without parameters (divides by zero: "This is a
        # bug in the validator"). Then run again without that one test and say so.
        if [ $rc -ne 0 ] && grep -q "bug in the validator" "$PLUGIN_LOGS/clap-validator.log"; then
            warn "clap-validator: param-conversions skipped, the validator crashes on a plugin without parameters (its own bug)"
            "$CLAP_VALIDATOR" validate --exclude param-conversions "$CLAP" > "$PLUGIN_LOGS/clap-validator.log" 2>&1
            rc=$?
        fi
        res clap-validator $rc "$PLUGIN_LOGS/clap-validator.log"
    fi
    # The build installs nothing into the user's plugin folders: COPY_PLUGIN_AFTER_BUILD stays FALSE and no TupsTaps
    # bundle there changed during this stage. A copy installed by hand (older than the stage) is fine.
    inst=$(find "$HOME"/Library/Audio/Plug-Ins -maxdepth 4 -path '*TupsTaps*' -newer "$PLUGIN_STAMP" 2>/dev/null | head -3)
    if ! grep -q 'COPY_PLUGIN_AFTER_BUILD FALSE' "$ROOT/cmake/plugin.cmake"; then
        echo "cmake/plugin.cmake: COPY_PLUGIN_AFTER_BUILD is not FALSE"
        res "no install in ~/Library/Audio/Plug-Ins" 1
    elif [ -n "$inst" ]; then
        echo "TupsTaps changed in ~/Library/Audio/Plug-Ins during the build:"; echo "$inst"
        res "no install in ~/Library/Audio/Plug-Ins" 1
    else
        res "no install in ~/Library/Audio/Plug-Ins" 0
    fi
    rm -f "$PLUGIN_STAMP"
}

# ---- Run ------------------------------------------------------------------------------------------------------
echo "mode $MODE, stages:$STAGES"
for s in $STAGES; do
    case "$s" in
        core) stage_core ;;
        asan) stage_asan ;;
        golden) stage_golden ;;
        static) stage_static ;;
        plugin-tests) stage_plugin_tests ;;
        ui) stage_ui ;;
        plugin) stage_plugin ;;
    esac
done

echo
if [ "$fail" -eq 0 ]; then echo "RESULT PASS"; else echo "RESULT FAIL"; fi
exit $fail
