#!/bin/sh
# Usage: sh tools/install.sh [--dry-run]
# Copies TupsTaps.vst3 and TupsTaps.clap (Release build) to ~/Library/Audio/Plug-Ins/{VST3,CLAP} and TupsTaps.app (Standalone)
# to /Applications, replacing old copies, each copy signed again ad hoc (codesign -s -). Override: TUPSTAPS_PLUGINS_DIR, TUPSTAPS_APPS_DIR.
# --dry-run only prints what it would do. Build first: cmake --build build --target TupsTaps_VST3 TupsTaps_CLAP TupsTaps_Standalone.
set -eu
cd "$(dirname "$0")/.."
dry=0
case "${1:-}" in
    "") ;;
    --dry-run) dry=1 ;;
    *) echo "usage: sh tools/install.sh [--dry-run]" >&2; exit 2 ;;
esac
SRC=build/TupsTaps_artefacts/Release
DEST="${TUPSTAPS_PLUGINS_DIR:-$HOME/Library/Audio/Plug-Ins}"
APPS_DIR="${TUPSTAPS_APPS_DIR:-/Applications}"

# install_one <source bundle> <destination folder>
install_one() {
    src="$1"; dir="$2"
    name=$(basename "$src")
    if [ ! -e "$src" ]; then
        echo "missing $src (build it first)" >&2
        return 1
    fi
    if [ "$dry" -eq 1 ]; then
        echo "would copy $src -> $dir/$name"
        return 0
    fi
    mkdir -p "$dir" || return 1
    # copy next to the target under a temp name, then swap: the old copy stays until the new one is complete
    tmp="${dir:?}/.$name.new.$$"
    rm -rf "$tmp" || return 1
    if ! cp -R "$src" "$tmp"; then
        rm -rf "$tmp"
        return 1
    fi
    # re-sign ad hoc: the build signs before the bundle is complete (icon, plist), so the resource seal is broken and
    # codesign --verify fails; a fresh signature of the copy makes it pass (and on other Macs after xattr -cr)
    if ! codesign --force --deep -s - "$tmp" >/dev/null 2>&1 || ! codesign --verify --deep --strict "$tmp"; then
        echo "cannot sign $tmp" >&2
        rm -rf "$tmp"
        return 1
    fi
    rm -rf "${dir:?}/$name" || { rm -rf "$tmp"; return 1; }
    mv "$tmp" "$dir/$name" || { rm -rf "$tmp"; return 1; }
    # a new date and a new registration, so Finder and the Dock show the new icon instead of a cached one
    touch "$dir/$name"
    lsregister=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
    [ -x "$lsregister" ] && "$lsregister" -f "$dir/$name" >/dev/null 2>&1
    echo "installed $dir/$name"
}

rc=0
install_one "$SRC/VST3/TupsTaps.vst3" "$DEST/VST3" || rc=1
install_one "$SRC/CLAP/TupsTaps.clap" "$DEST/CLAP" || rc=1
# The app is optional: if it is not built, say so and keep the plugins result.
if [ -e "$SRC/Standalone/TupsTaps.app" ]; then
    install_one "$SRC/Standalone/TupsTaps.app" "$APPS_DIR" || rc=1
else
    echo "skip Standalone: $SRC/Standalone/TupsTaps.app not built (cmake --build build --target TupsTaps_Standalone)"
fi
exit $rc
