#!/bin/bash
# Compile every ProBoard 2.22 source file with GCC against the PB-X
# compatibility layer and summarise the errors.  Nothing is changed in
# the 2.22 sources.  Output: build/triage/<FILE>.log and a summary.
cd "$(dirname "$0")/.."
OUT=build/triage
rm -rf $OUT && mkdir -p $OUT/inc

# DOS names are case-insensitive: give every 2.22 header a lower-case alias
# (copies, so the mechanical fixes can be applied to them too)
for h in *.HPP *.H; do cp "$h" "$OUT/inc/$(echo $h | tr A-Z a-z)"; done
python3 tools/modernize_222.py $OUT/inc true

# Work on copies with the mechanical fixes applied (originals untouched)
mkdir -p $OUT/src
cp *.CPP proboard.cpp $OUT/src/

INC="-I$OUT/inc -Isrc/pb2 -Isrc/lib/tslib -Isrc/lib/msgapi/include -Isrc/compat -Isrc/compat/posix"
python3 tools/modernize_222.py $OUT/src g++ -std=gnu++17 -fsyntax-only -w -fpermissive -fmax-errors=200 $INC -I. -x c++

for f in *.CPP proboard.cpp; do
    g++ -std=gnu++17 -fsyntax-only -w -fpermissive -fmax-errors=200 $INC -I. -x c++ "$OUT/src/$f" > "$OUT/$f.log" 2>&1
    echo "$f $(grep -c 'error:' $OUT/$f.log)"
done | sort -k2 -n > $OUT/summary.txt
echo "files with 0 errors: $(awk '$2==0' $OUT/summary.txt | wc -l) of $(wc -l < $OUT/summary.txt)"
