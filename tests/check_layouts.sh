#!/bin/sh
# Check that every data-file structure has the same size on Win32, Win64
# and Linux.  Win32 (i686 MinGW) is the reference: it lays structures out
# the way Visual C++ 6 did for ProBoard 3.0.
#
# Needs: g++, i686-w64-mingw32-g++, x86_64-w64-mingw32-g++, nm, python3
set -e
cd "$(dirname "$0")/.."
OUT=${TMPDIR:-/tmp}/pbx-layouts
mkdir -p "$OUT"
INC="-Isrc/compat -Isrc/lib/tslib -Isrc/lib/pblib -Isrc/lib/huskylib -Isrc/lib/huskylib/huskylib -Isrc/lib/smapi/smapi"

build() { # target c++ c extra-flags
    $2 -std=c++17 $INC $4 -c tests/layout_sizes.cpp    -o "$OUT/$1.o"
    $3            $INC $4 -c tests/layout_sizes_sq.c   -o "$OUT/$1-sq.o"
}
build linux64 g++                    gcc                    -Isrc/compat/posix
build win32   i686-w64-mingw32-g++   i686-w64-mingw32-gcc
build win64   x86_64-w64-mingw32-g++ x86_64-w64-mingw32-gcc

python3 - "$OUT" <<'PY'
import re, subprocess, sys
out = sys.argv[1]
targets = ["win32", "win64", "linux64"]
sizes = {}
for t in targets:
    nmout = subprocess.check_output(["nm", "-C", "-u", f"{out}/{t}.o"], text=True)
    for m in re.finditer(r"pbx_size_of_(\w+)<(\d+)>", nmout):
        sizes.setdefault(m.group(1), {})[t] = int(m.group(2))
bad = 0
print(f"{'structure':<16}" + "".join(f"{t:>9}" for t in targets))
for name in sorted(sizes):
    row = [sizes[name].get(t, -1) for t in targets]
    same = len(set(row)) == 1
    bad += not same
    print(f"{name:<16}" + "".join(f"{v:>9}" for v in row) + ("" if same else "   <-- DIFFERENT"))
print("\nSquish structures: checked at compile time (layout_sizes_sq.c).")
print("All PBLIB layouts match." if not bad else f"\n{bad} structure(s) differ.")
sys.exit(1 if bad else 0)
PY
