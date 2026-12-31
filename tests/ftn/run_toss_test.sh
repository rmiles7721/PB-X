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
TicPassword = TICPW
Uplink = Yes
[Link 2:250/3]
Name = Downlink zip
Route = 2:*
AreaFixPassword = AFPW
[Link 2:250/4]
Name = Downlink filebox
Packer = None
FileBox = Hold
INI
printf 'Test BBS ! Joe Sysop\r\n#2 TEST.ECHO 2:250/2 3 4\r\n#0 OTHER.ECHO 2:250/2\r\n' > AREAS.BBS
mkdir -p FTN/IN
$P make FTN/IN/00000001.pkt 2:250/2 2:250/1 pw echo:TEST.ECHO:aaaa0001:First echo:NOSUCH.ECHO:aaaa0002:Unknown "net:2:250/1:For us" net:2:999/9.3:Transit
"$TOSS" toss > ../run1.txt 2>&1 || true
cat ../run1.txt
grep -q "1 echomail, 1 netmail; 2 forwarded, 1 routed, 0 dupe(s), 1 bad" ../run1.txt || fail "counts run 1"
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
# scan: a local echo post and a local netmail go out
rm -f FTN/OUT/fidonet/*.flo FTN/OUT/fidonet/*.tu* FTN/OUT/fidonet/*.mo* FTN/OUT/fidonet/*.we* FTN/OUT/fidonet/*.th* FTN/OUT/fidonet/*.fr* FTN/OUT/fidonet/*.sa* FTN/OUT/fidonet/*.su* FTN/FILEBOX/*/*
"$SN" post "$D/pb" 2 "Joe Sysop" "Local echo" "Written on the BBS"
"$SN" netmail "$D/pb" 1 "Far Sysop" 2:999/5.7 "Local netmail" "Netmail from the BBS"
grep -q "TEST.ECHO" ECHOTOSS.LOG || fail "ECHOTOSS.LOG"
"$TOSS" scan > ../run3.txt 2>&1 || { cat ../run3.txt; fail "scan"; }
cat ../run3.txt
grep -q "scanned: 1 echomail, 1 netmail" ../run3.txt || fail "scan counts"
[ ! -e ECHOTOSS.LOG ] || fail "ECHOTOSS.LOG not removed"
B=$(sed 's/^\^//' FTN/OUT/fidonet/00fa0003.flo | head -1)
$P read "$B" > ../scan3.txt; cat ../scan3.txt
grep -q "subj=\[Local echo\]" ../scan3.txt || fail "local echo to link 3"
grep -q "  ^AMSGID: 2:250/1 [0-9a-f]\{8\}" ../scan3.txt || fail "MSGID added"
grep -q "  ^ACHRS: CP437 2" ../scan3.txt || fail "CHRS"
grep -q "  ^ATZUTC: -\?[0-9]\{4\}" ../scan3.txt || fail "TZUTC"
grep -q " \* Origin: PB-X test origin (2:250/1)" ../scan3.txt || fail "origin"
grep -q "  SEEN-BY: 250/1 2 3 4" ../scan3.txt || fail "scan SEEN-BY"
grep -q "  ^APATH: 250/1" ../scan3.txt || fail "scan PATH"
grep -q "subj=\[Local netmail\]" ../scan3.txt || fail "netmail routed to link 3 (Route 2:*)"
grep -q "  ^AINTL 2:999/5 2:250/1" ../scan3.txt || fail "INTL"
grep -q "  ^ATOPT 7" ../scan3.txt || fail "TOPT"
grep -q "  ^AVia 2:250/1 @" ../scan3.txt || fail "Via"
U=$(ls FTN/OUT/fidonet/00fa0002.flo) || fail "uplink flow file"
ls FTN/FILEBOX/fidonet_z2n250n4/*.pkt >/dev/null || fail "filebox link"
"$SN" dump "$D/pb" 2 | grep "subj=\[Local echo\]" | grep -q "attr=0020024" || fail "echo marked sent"
"$TOSS" scan -all > ../run4.txt 2>&1
grep -q "scanned: 0 echomail, 0 netmail" ../run4.txt || fail "sent twice"
# AreaFix (FSC-0057)
rm -f FTN/OUT/fidonet/* FTN/FILEBOX/*/*
$P make FTN/IN/00000004.pkt 2:250/3 2:250/1 "" "areafix:2:250/1:afpw -Q:+OTHER.ECHO|-TEST.ECHO|BOGUS.*|%LIST"
$P make FTN/IN/00000005.pkt 2:250/4 2:250/1 "" "areafix:2:250/1:wrong:+OTHER.ECHO"
"$TOSS" toss > ../run5.txt 2>&1 || true
cat ../run5.txt AREAS.BBS
grep -q "2 AreaFix" ../run5.txt || fail "areafix count"
grep -q "^#2 *TEST.ECHO *2:250/2 2:250/4" AREAS.BBS || fail "unsubscribed"
grep -q "^#0 *OTHER.ECHO *2:250/2 2:250/3" AREAS.BBS || fail "subscribed"
[ -f AREAS.BBS.bak ] || fail "backup"
B=$(sed 's/^\^//' FTN/OUT/fidonet/00fa0003.flo | head -1)
$P read "$B" > ../af.txt; cat ../af.txt
grep -q "from=\[AreaFix\] to=\[Down Sysop\] subj=\[AreaFix reply\]" ../af.txt || fail "reply"
grep -q "  OTHER.ECHO: subscribed" ../af.txt || fail "reply text"
grep -q "  TEST.ECHO: unsubscribed" ../af.txt || fail "reply unsub"
grep -q "  BOGUS.\*: no such echo here" ../af.txt || fail "reply unknown"
grep -q "  \* OTHER.ECHO" ../af.txt || fail "list"
grep -q "  ^AREPLY: 2:250/3 00000002" ../af.txt || fail "REPLY kludge"
grep -q "refused" ../run5.txt || fail "wrong password refused"
ls FTN/FILEBOX/fidonet_z2n250n4/*.pkt > /dev/null || fail "reply to 250/4 goes direct (its filebox)"
"$SN" dump "$D/pb" 1 | grep -q "afpw" && fail "AreaFix password kept in the netmail area"
# TIC file echoes (FTS-5006): area 1 = FILES\, echo TEST.FILES linked to 2, 3, 4
rm -f FTN/OUT/fidonet/* FTN/FILEBOX/*/*
mkdir -p FILES
python3 - <<'PY'
import struct
r = b'Files'.ljust(80, b'\0') + b'\0'*80 + b'C:\\PB\\FILES\\'.ljust(80, b'\0') + struct.pack('<H', 0)
open('FILECFG.PRO', 'wb').write(r.ljust(266, b'\0'))
import zlib
data = b'hello from a file echo\r\n'
open('FTN/IN/HELLO.TXT', 'wb').write(data)
crc = '%08X' % (zlib.crc32(data) & 0xffffffff)
open('FTN/IN/a1b2c3d4.tic', 'w').write('Area TEST.FILES\nOrigin 2:250/9\nFrom 2:250/2\nFile HELLO.TXT\nDesc A greeting\nLDesc A greeting\nLDesc second line\nSize %d\nCrc %s\nPath 2:250/9 1 x\nSeenby 2:250/9\nSeenby 2:250/2\nPw ticpw\n' % (len(data), crc))
open('FTN/IN/BAD.TXT', 'wb').write(b'damaged')
open('FTN/IN/a1b2c3d5.tic', 'w').write('Area TEST.FILES\nFrom 2:250/2\nFile BAD.TXT\nCrc 12345678\nPw TICPW\n')
PY
printf 'B ! S\r\n#1 TEST.FILES 2:250/2 3 4\r\n' > FILEECHO.BBS
"$TOSS" toss > ../run6.txt 2>&1 || true
cat ../run6.txt
grep -q "1 TIC file(s), 1 bad" ../run6.txt || fail "tic counts"
cmp FILES/HELLO.TXT /dev/stdin <<X || fail "file in the area"
hello from a file echo
X
grep -q '^HELLO.TXT  [0-9-]*  24 \[0\] A greeting' FILES/FILES.BBS || fail "file list"
grep -q '| second line' FILES/FILES.BBS || fail "file list 2nd line"
grep -aq "HELLO.TXT" FILESIDX.PB || fail "index"
[ -f FTN/IN/a1b2c3d5.bad ] || fail "bad crc tic"
grep -q "^.*FILES/HELLO.TXT$" FTN/OUT/fidonet/00fa0003.flo || fail "file attached for 3 (not deleted)"
T=$(grep "\.tic$" FTN/OUT/fidonet/00fa0003.flo | sed 's/^\^//')
cat "$T"
grep -q "^From 2:250/1" "$T" && grep -q "^Seenby 2:250/3" "$T" && grep -q "^Path 2:250/1 " "$T" && grep -q "^Origin 2:250/9" "$T" || fail "forwarded TIC"
grep -q "^Pw" "$T" && fail "Pw for a link without a TIC password"
ls FTN/FILEBOX/fidonet_z2n250n4/HELLO.TXT FTN/FILEBOX/fidonet_z2n250n4/*.tic > /dev/null || fail "filebox tic"
[ ! -e FTN/OUT/fidonet/00fa0002.flo ] || fail "sent back to the sender"
# hatch
echo "new release" > ../NEWFILE.ZIP
rm -f FTN/OUT/fidonet/*
"$TOSS" hatch TEST.FILES ../NEWFILE.ZIP "Our new file" > ../run7.txt 2>&1 || { cat ../run7.txt; fail "hatch"; }
cat ../run7.txt
[ -f FILES/NEWFILE.ZIP ] || fail "hatched file in the area"
grep -c "NEWFILE.ZIP" FTN/OUT/fidonet/00fa0002.flo FTN/OUT/fidonet/00fa0003.flo | grep -q ":1" || fail "hatched to links"
# a TIC that says nothing about its file: what the archive says
python3 - <<'PY'
import zipfile
with zipfile.ZipFile('FTN/IN/TOOL.ZIP', 'w') as z: z.writestr('README.TXT', 'Tool 1.0\r\nfor sysops\r\n')
open('FTN/IN/a1b2c3d6.tic', 'w').write('Area TEST.FILES\nFrom 2:250/2\nFile TOOL.ZIP\nPw TICPW\n')
PY
"$TOSS" toss > ../run8.txt 2>&1 || true
tail -2 FILES/FILES.BBS
grep -q '^TOOL.ZIP .* \[0\] Tool 1.0' FILES/FILES.BBS && grep -q '| for sysops' FILES/FILES.BBS || { cat ../run8.txt; fail "description from the archive"; }
echo "pbxtoss toss/scan/areafix/tic test passed"
