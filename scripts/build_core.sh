#!/bin/bash
# Übersetzt den Rechenkern zu statischen Bibliotheken je Architektur (parallel) und die Kommandozeilen-Version.
#   scripts/build_core.sh [arm64] [x86_64]     → .build/core/<arch>/libbenchly.a und .build/core/<arch>/benchly-cli
set -e
cd "$(dirname "$0")/.."
MIN="${MIN_MACOS:-12.0}"
[ $# -gt 0 ] || set -- "$(uname -m)"
pids=()
for arch in "$@"; do
  O=".build/core/$arch"; mkdir -p "$O"
  for f in core/src/*.cpp core/cli/main.cpp; do
    o="$O/$(basename "${f%.cpp}").o"
    if [ "$o" -nt "$f" ] && [ "$o" -nt core/src/job.h ] && [ "$o" -nt core/include/benchly_core.h ]; then continue; fi
    clang++ -std=c++17 -O3 -ffast-math -Wall -Wextra -Werror -target "$arch-apple-macos$MIN" -Icore/include -Icore/src -c "$f" -o "$o" & pids+=($!)
  done
done
for p in ${pids[@]+"${pids[@]}"}; do wait "$p"; done
for arch in "$@"; do
  O=".build/core/$arch"
  if [ -f "$O/benchly-cli" ] && [ -z "$(find "$O" -name '*.o' -newer "$O/benchly-cli")" ]; then continue; fi
  rm -f "$O/libbenchly.a"
  libtool -static -o "$O/libbenchly.a" "$O"/job.o "$O"/kernels_*.o
  clang++ -target "$arch-apple-macos$MIN" "$O/main.o" "$O/libbenchly.a" -o "$O/benchly-cli"
done
