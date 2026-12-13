#!/bin/sh
# Usage: sh tools/configure.sh [Release|Debug|RelWithDebInfo] [build dir] [extra cmake args...]
# TUPSTAPS_DEPS_DIR (optional) holds dependency sources you already have, so they are not downloaded:
#   $TUPSTAPS_DEPS_DIR/juce-src, clap_juce_extensions-src, catch2-src
# A missing folder: that dependency is downloaded by CMake (FetchContent). Nothing is written to that folder.
set -e
BT="${1:-Release}"
DIR="${2:-build}"
[ $# -ge 2 ] && shift 2 || shift $#
set -- -S . -B "$DIR" -G Ninja -DCMAKE_BUILD_TYPE="$BT" "$@"
DEPS="${TUPSTAPS_DEPS_DIR:-}"
[ -n "$DEPS" ] && [ -d "$DEPS/juce-src" ] &&
  set -- "$@" "-DFETCHCONTENT_SOURCE_DIR_JUCE=$DEPS/juce-src"
[ -n "$DEPS" ] && [ -d "$DEPS/clap_juce_extensions-src" ] &&
  set -- "$@" "-DFETCHCONTENT_SOURCE_DIR_CLAP_JUCE_EXTENSIONS=$DEPS/clap_juce_extensions-src"
[ -n "$DEPS" ] && [ -d "$DEPS/catch2-src" ] &&
  set -- "$@" "-DFETCHCONTENT_SOURCE_DIR_CATCH2=$DEPS/catch2-src"
cmake "$@"
