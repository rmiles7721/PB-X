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
echo OK
