#!/bin/sh
# makepex.sh NAME.C [more.c ...]  - build NAME.PEX with Open Watcom
#   needs WATCOM set (e.g. /opt/ow) and pb_sdk.h (ProBoard SDK) next to the source
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$1; shift
name=$(basename "$src" | sed 's/\.[cC]$//')
out=$(dirname "$src")
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
tmp=$(mktemp -d)
python3 "$here/genpexsdk.py" "$tmp/pexsdk.asm" >/dev/null
wasm -q -0 -ml "$tmp/pexsdk.asm" -fo="$tmp/pexsdk.o"
opts="-q -ml -0 -s -zl -zu -ecc -zp1 -i=$out"
wcc $opts -fo="$tmp/pexrt.obj" "$here/pexrt.c"
objs="$tmp/pexsdk.o,$tmp/pexrt.obj"
for c in "$src" "$@"; do
   o="$tmp/$(basename "$c" .c).obj"
   wcc $opts -Dmain=pex_main -fo="$o" "$c"
   objs="$objs,$o"
done
wlink option quiet format dos name "$out/$name.PEX" file "$objs" 2>&1 | grep -v W1014 || true
rm -rf "$tmp"
echo "$out/$name.PEX"
