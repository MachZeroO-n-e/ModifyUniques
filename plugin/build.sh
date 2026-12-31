#!/bin/sh
# Builds ModifyUniques.asi and runs its tests (Git Bash). Nothing is installed.
set -e
cd "$(dirname "$0")"; Z=$(ls ../tools/zig/*/zig.exe | head -1); mkdir -p out
# The compiler's cache and debug files hold paths with your Windows user name: the cache stays out of this folder, -s leaves the rest out.
C="$(cygpath -w "$LOCALAPPDATA/Temp/ModifyUniques-build-cache")"; export ZIG_GLOBAL_CACHE_DIR="$C" ZIG_LOCAL_CACHE_DIR="$C"
F="-s -target x86_64-windows-gnu -std=c++20 -O2 -fms-extensions -Wall -Wextra -Wno-missing-field-initializers -Isdk"
rm -f out/ModifyUniques.asi out/test-plugin.dll out/test.exe
$Z c++ $F -shared src/plugin.cpp -o out/ModifyUniques.asi &
$Z c++ $F -DMODIFYUNIQUES_TEST -shared src/plugin.cpp -o out/test-plugin.dll &
$Z c++ $F -municode test/test.cpp -o out/test.exe &
wait
for f in ModifyUniques.asi test-plugin.dll test.exe; do [ -f out/$f ] || { echo "$f wasn't built"; exit 1; }; done
# The six parts of the tests at once, each with its own copy of the plugin, which writes files beside itself.
for k in 1 2 3 4 5 6; do
  mkdir -p out/t$k; cp out/test-plugin.dll out/t$k/
  { ./out/test.exe out/t$k/test-plugin.dll $k > out/t$k/log.txt 2>&1; echo "exit $?" >> out/t$k/log.txt; } &
done
wait
bad=0
for k in 1 2 3 4 5 6; do cat out/t$k/log.txt; tail -1 out/t$k/log.txt | grep -qx "exit 0" || bad=1; done
[ $bad = 0 ] && echo "ALL SIX PARTS PASSED" || { echo "TESTS FAILED"; exit 1; }
