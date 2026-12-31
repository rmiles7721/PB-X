#!/bin/sh
# new areas from a link ([New Areas]) and the bad area tossed again
#   run_autoarea_test.sh <pbxtoss> <smoke_news> <scratch dir>
set -e
TOSS=$1; SN=$2; D=$3
HERE=$(cd "$(dirname "$0")" && pwd)
P="python3 $HERE/pkt.py"
fail() { echo "FAIL: $*"; exit 1; }
rm -rf "$D"; mkdir -p "$D"
"$SN" setup "$D/pb"                      # area 1 local JAM, area 2 echo TEST.ECHO, AKA 2:250/1
cd "$D/pb"
ini() {
cat > FTN.INI <<INI
[FTN]
SysopName = Joe Sysop
BBSName = Test BBS
BadArea = 1
[Domains]
Domain = fidonet 2
$1
[Link 2:250/2]
Name = Uplink
PacketPassword = PW
Uplink = Yes
$2
[Link 2:250/3]
Name = Another
INI
}
printf 'Test BBS ! Joe Sysop\r\n#2 TEST.ECHO 2:250/2\r\n' > AREAS.BBS
mkdir -p FTN/IN
ini "" ""
$P make FTN/IN/00000001.pkt 2:250/2 2:250/1 pw echo:NEW.ECHO:aaaa0001:Early echo:OTHER.ECHO:aaaa0002:EarlyToo echo:TEST.ECHO:aaaa0003:Known
"$TOSS" toss > ../run1.txt 2>&1 || true; cat ../run1.txt
grep -q "1 echomail, 0 netmail; .* 2 bad" ../run1.txt || fail "without CreateAreas"
grep -q "NEW.ECHO" AREAS.BBS && fail "made an area without being allowed"
# allowed now, with the link's own group; the level and limit from [New Areas]
ini "[New Areas]
CreateAreas = Yes
ReadLevel = 25
WriteLevel = 30
SysopLevel = 255
Names = Handle
MsgGroup = Wrong" "MsgGroup = My Net"
$P make FTN/IN/00000002.pkt 2:250/2 2:250/1 pw echo:new.echo:aaaa0004:Later
"$TOSS" toss > ../run2.txt 2>&1 || true; cat ../run2.txt
grep -q "2 message(s) of the bad area tossed again" ../run2.txt || fail "tossed again"
grep -q " 0 bad, 0 AreaFix" ../run2.txt || fail "nothing bad left"
grep -Eq "^#3 +NEW.ECHO +2:250/2" AREAS.BBS || fail "AREAS.BBS"
grep -Eq "^#4 +OTHER.ECHO +2:250/2" AREAS.BBS || fail "AREAS.BBS 2"
"$SN" dump "$D/pb" 3 > ../area3.txt; "$SN" dump "$D/pb" 1 > ../area1.txt; cat ../area3.txt
grep -q "subj=\[Early\]" ../area3.txt || fail "the early message"
grep -q "subj=\[Later\]" ../area3.txt || fail "the later message"
grep -q "pbxtoss:\|AREA:" ../area3.txt && fail "the note is still in the text"
grep -q "subj=\[Early" ../area1.txt && fail "still in the bad area"
[ "$(strings MGROUPS.PB | grep -c 'My Net')" = 1 ] || fail "the group"
strings MGROUPS.PB | grep -q Wrong && fail "the link's own setting must win"
python3 - <<'PY' || fail "the area record"
import struct
r = open('MESSAGES.PB','rb').read()[1000:1500]
g = 2+2+81+1+1+1+81+1+30+62+8+36+2+61+13
assert struct.unpack_from('<H', r, 0)[0] == 3 and r[85] == 2 and r[86] == 2 and r[87] == 3
assert [struct.unpack_from('<H', r, 170+k*10)[0] for k in range(3)] == [25, 30, 255], [struct.unpack_from('<H', r, 170+k*10)[0] for k in range(3)]
assert r[169] == 3, 'Names'
assert r[g] == open('MGROUPS.PB','rb').read()[:].find(b'My Net')//100 + 1 and r[g+4] == 0
PY
"$TOSS" toss > ../run3.txt 2>&1 || true
grep -q "tossed again\|new message area" ../run3.txt && fail "the third run did something"
# more than one group: names, numbers, the network's own
n=0
new_area() {          # new_area <[New Areas] MsgGroup and FileGroup> <the link's> <groups wanted, first is the area's own>
   n=$((n+1))
   ini "[New Areas]
CreateAreas = Yes
CreateFileAreas = Yes
MsgGroup = $1
FileGroup = $1" "$(printf '%b' "$2")"
   $P make FTN/IN/000001$(printf %02d $n).pkt 2:250/2 2:250/1 pw echo:GRP.$n:bbbb00$(printf %02d $n):Hello
   echo data > FTN/IN/GRP$n.TXT
   printf 'Area GRPF.%s\nOrigin 2:250/2\nFrom 2:250/2\nFile GRP%s.TXT\nDesc x\nSize 5\nCrc %s\n' $n $n "$(python3 -c 'import zlib; print("%08X" % zlib.crc32(b"data\n"))')" > FTN/IN/grp$n.tic
   "$TOSS" toss > ../grp$n.txt 2>&1 || true
   python3 - "$n" "$3" <<'PY' || { cat ../grp$n.txt; fail "groups of '$1' '$2'"; }
import re, sys
g = 382; n, want = sys.argv[1], [w for w in sys.argv[2].split('|') if w]
def groups(f): d = open(f, 'rb').read(); return [''] + [d[i:i+80].split(b'\0')[0].decode() for i in range(0, len(d), 100)]
d = open('MESSAGES.PB', 'rb').read(); m = [d[i:i+500] for i in range(0, len(d), 500)]
d = open('FILECFG.PRO', 'rb').read(); size = 266; f = [d[i:i+size] for i in range(0, len(d), size)]
r = [x for x in m if x[4:85].split(b'\0')[0].decode() == 'GRP.' + n][0]
q = [x for x in f if x[160:240].split(b'\0')[0].decode().rstrip('\\').endswith('GRPF.' + n)][0]
for name, got, every in (('MGROUPS.PB', r[g:g+4], r[g+4]), ('FGROUPS.PB', q[253:257], q[257])):
    names = groups(name); got = [names[g] for g in got if g]
    assert got == want and not every, (name, got, want, every)
    assert len({x.lower() for x in names if x}) == len([x for x in names if x]), names
PY
}
python3 - <<'PY'
import struct
for f in ('MGROUPS.PB', 'FGROUPS.PB'):
    open(f, 'wb').write(b''.join(struct.pack('<80sHII10x', x, 0, 0, 0) for x in (b'My Net', b'', b'All Bases', b'Games, old', b'Fido', b'Five', b'2048')))
PY
new_area "" "" "fidonet"
new_area "Fido" "" "Fido"
new_area "3,5" "" "Fido|All Bases"
new_area "3 5" "" "Fido|All Bases"
new_area "all bases , FIDO, 5" "" "Fido|All Bases"
new_area "(network), All Bases" "" "fidonet|All Bases"
new_area "Fido" "MsgGroup = Games, old, New One\nFileGroup = Games, old, New One" "Games, old|New One"
new_area "2048" "" "2048"
new_area "98,99,1" "" "My Net"
grep -q "group 98 of a new area" ../grp9.txt && grep -q "group 99 of a new area" ../grp9.txt || fail "a number without a group is told"
new_area "77" "" "fidonet"
echo OK
