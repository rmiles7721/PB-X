#!/bin/sh
# pbxtoss toss test (Linux):  run_toss_test.sh <pbxtoss> <smoke_news> <scratch dir>
set -e
TOSS=$1; SN=$2; D=$3
HERE=$(cd "$(dirname "$0")" && pwd)
P="python3 $HERE/pkt.py"
fail() { echo "FAIL: $*"; exit 1; }
rm -rf "$D"; mkdir -p "$D"
"$SN" setup "$D/pb"                      # area 1 local JAM, area 2 echo TEST.ECHO, AKA 2:250/1
cd "$D/pb"
cat > FTN.INI <<INI
[FTN]
SysopName = Joe Sysop
BBSName = Test BBS
NetmailArea = 1
[Domains]
Domain = fidonet 2
[Link 2:250/2]
Name = Uplink
PacketPassword = PW
Uplink = Yes
[Link 2:250/3]
Name = Downlink zip
Route = 2:*
[Link 2:250/4]
Name = Downlink filebox
Packer = None
FileBox = Hold
INI
printf 'Test BBS ! Joe Sysop\r\n#2 TEST.ECHO 2:250/2 3 4\r\n' > AREAS.BBS
mkdir -p FTN/IN
$P make FTN/IN/00000001.pkt 2:250/2 2:250/1 pw echo:TEST.ECHO:aaaa0001:First echo:NOSUCH.ECHO:aaaa0002:Unknown "net:2:250/1:For us" net:2:999/9.3:Transit
"$TOSS" toss > ../run1.txt 2>&1 || true
cat ../run1.txt
grep -q "2 echomail\|1 echomail" ../run1.txt || fail "summary"
grep -q "1 echomail, 1 netmail tossed; 2 forwarded, 1 routed, 0 dupe(s), 1 bad" ../run1.txt || fail "counts run 1"
[ ! -e FTN/IN/00000001.pkt ] || fail "packet not removed"
"$SN" dump "$D/pb" 2 > ../area2.txt; "$SN" dump "$D/pb" 1 > ../area1.txt
cat ../area2.txt ../area1.txt
grep -q "subj=\[First\]" ../area2.txt || fail "echo tossed"
grep -q "Hello from 2:250/2" ../area2.txt || fail "echo text"
grep -q "subj=\[For us\]" ../area1.txt || fail "netmail tossed"
grep -q "subj=\[Transit\]" ../area1.txt && fail "transit netmail tossed locally"
grep -aq "250/1 2 3 4" JAM/ECHO.JHR || fail "SEEN-BY subfield"
grep -aq "250/2 1" JAM/ECHO.JHR || fail "PATH subfield"
# the zip downlink: BSO fidonet/00fa0003.flo -> bundle
[ -f FTN/OUT/fidonet/00fa0003.flo ] || fail "flow file"
B=$(sed 's/^\^//' FTN/OUT/fidonet/00fa0003.flo | head -1)
[ -f "$B" ] || fail "bundle $B"
$P read "$B" > ../bundle.txt; cat ../bundle.txt
grep -q "HEADER 2:250/1.0 -> 2:250/3.0 pw= cw=0001/0100" ../bundle.txt || fail "bundle packet header"
grep -q "MSG 250/1 -> 250/3 attr=0000 .*subj=\[First\]" ../bundle.txt || fail "forwarded echo"
grep -q "  SEEN-BY: 250/1 2 3 4" ../bundle.txt || fail "forwarded SEEN-BY"
grep -q "  ^APATH: 250/2 1" ../bundle.txt || fail "forwarded PATH"
grep -q "subj=\[Transit\]" ../bundle.txt || fail "routed netmail"
grep -q "^APath\|  ^AVia 2:250/1 @" ../bundle.txt || fail "Via line"
grep -q "  ^ATOPT 3" ../bundle.txt || fail "TOPT kept"
# the filebox downlink: a bare packet in its filebox
F=$(ls FTN/FILEBOX/fidonet_z2n250n4/*.pkt)
$P read $F > ../box.txt; cat ../box.txt
grep -q "subj=\[First\]" ../box.txt || fail "filebox echo"
grep -q "Transit" ../box.txt && fail "netmail went to the filebox link"
# again: dupe; wrong password: bad packet
$P make FTN/IN/00000002.pkt 2:250/2 2:250/1 PW echo:TEST.ECHO:aaaa0001:First
$P make FTN/IN/00000003.pkt 2:250/2 2:250/1 WRONG echo:TEST.ECHO:aaaa0009:Pw
"$TOSS" toss > ../run2.txt 2>&1 || true
cat ../run2.txt
grep -q "1 dupe(s)" ../run2.txt || fail "dupe"
grep -q "wrong packet password" ../run2.txt || fail "password"
[ -f FTN/IN/00000003.bad ] || fail ".bad"
[ $(grep -c "subj=\[First\]" ../area2.txt) = 1 ] || fail "dupe written"
echo "pbxtoss toss test passed"
