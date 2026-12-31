#!/bin/sh
# pbxbink end-to-end test (Linux): two PB-X systems exchange mail over binkp
#   run_bink_test.sh <pbxtoss> <pbxbink> <pbxbinkd> <smoke_news> <pbxfreq> <scratch dir>
set -e
TOSS=$1; BINK=$2; BINKD=$3; SN=$4; FREQ=$5; D=$6
HERE=$(cd "$(dirname "$0")" && pwd)
fail() { echo "FAIL: $*"; [ -f "$D/a/FTN/BINKD.LOG" ] && tail -30 "$D/a/FTN/BINKD.LOG"; [ -f "$D/b/FTN/BINKD.LOG" ] && tail -30 "$D/b/FTN/BINKD.LOG"; exit 1; }
rm -rf "$D"; mkdir -p "$D/bin"
cp "$TOSS" "$BINK" "$BINKD" "$FREQ" "$D/bin/"
TOSS="$D/bin/$(basename $TOSS)"; BINK="$D/bin/$(basename $BINK)"
PA=$((24600 + $$ % 2000)); PB=$((PA + 1))
"$SN" setup "$D/a"; "$SN" setup "$D/b"
python3 -c "import struct;open('$D/b/AKA.PRO','wb').write(struct.pack('<4h',2,250,2,0))"
cat > "$D/a/FTN.INI" <<INI
[FTN]
SysopName = Sysop A
BBSName = System A
NetmailArea = 1
[Domains]
Domain = fidonet 2
[Mailer]
Port = $PA
Listen = 127.0.0.1
[Link 2:250/2]
Name = System B
Host = 127.0.0.1:$PB
SessionPassword = Secret1
INI
cat > "$D/b/FTN.INI" <<INI
[FTN]
SysopName = Sysop B
BBSName = System B
NetmailArea = 1
[Domains]
Domain = fidonet 2
[Mailer]
Port = $PB
Listen = 127.0.0.1
[Link 2:250/1]
Name = System A
Host = 127.0.0.1:$PA
SessionPassword = Secret1
FileBox = Hold
INI
printf 'A ! Sysop A\r\n#2 TEST.ECHO 2:250/2\r\n' > "$D/a/AREAS.BBS"
# B has a file area (1, level 0) with HELLO.TXT and SECRET.TXT (level 500 area 2), and a magic name
mkdir -p "$D/b/FILES" "$D/b/SECRET"
echo "hello file" > "$D/b/FILES/HELLO.TXT"; echo "secret" > "$D/b/SECRET/SECRET.TXT"; echo "list of files" > "$D/b/ALLFILES.TXT"
python3 - "$D/b" <<'PY'
import struct, sys
d = sys.argv[1]
def area(name, path, level):
    r = name.encode().ljust(80, b'\0') + b'\0'*80 + path.encode().ljust(80, b'\0') + struct.pack('<H', level)
    return r.ljust(266, b'\0')
open(d + '/FILECFG.PRO', 'wb').write(area('Files', 'C:\\PB\\FILES\\', 0) + area('Secret', 'C:\\PB\\SECRET\\', 500))
open(d + '/FILESIDX.PB', 'wb').write(b'HELLO.TXT'.ljust(13, b'\0') + struct.pack('<H', 1) + b'SECRET.TXT'.ljust(13, b'\0') + struct.pack('<H', 2))
PY
printf '[FileRequest]\nMagic = FILES C:\\PB\\ALLFILES.TXT\n' >> "$D/b/FTN.INI"
printf 'B ! Sysop B\r\n#2 TEST.ECHO 2:250/1\r\n' > "$D/b/AREAS.BBS"
# old versions wrote the binkd configs in FTN\ : pbxbink's own copies go, others stay
mkdir -p "$D/b/FTN"
printf '# BINKD.CFG - written by pbxbink from FTN.INI; changes here are replaced.\n' > "$D/b/FTN/BINKD.CFG"
printf '# BINKDPOL.CFG - written by pbxbink from FTN.INI; changes here are replaced.\n' > "$D/b/FTN/BINKDPOL.CFG"
printf '# my own file\n' > "$D/b/FTN/BINKDONE.CFG"
# B answers
(cd "$D/b" && "$BINK" server > "$D/b-server.txt" 2>&1) &
SRV=$!
trap 'kill $SRV 2>/dev/null || true; pkill -f "$D/b/BINKD.CFG" 2>/dev/null || true' EXIT
sleep 1
grep -q "^node 2:250/1@fidonet 127.0.0.1:$PA Secret1 h" "$D/b/BINKD.CFG" || fail "B's node line"
[ -f "$D/b/FTN/BINKD.CFG" ] && fail "old FTN\\BINKD.CFG not removed"
[ -f "$D/b/FTN/BINKDPOL.CFG" ] && fail "old FTN\\BINKDPOL.CFG not removed"
[ -f "$D/b/FTN/BINKDONE.CFG" ] || fail "a BINKDONE.CFG pbxbink didn't write was removed"
# A writes and sends
"$SN" post "$D/a" 2 "Sysop A" "Over binkp" "Echomail that travelled by binkp"
"$SN" netmail "$D/a" 1 "Sysop B" 2:250/2 "Netmail by binkp" "Hello B"
(cd "$D/a" && "$TOSS" scan) || fail "A scan"
ls "$D/a/FTN/OUT/fidonet/"*.flo > /dev/null || fail "A has no outbound"
(cd "$D/a" && "$BINK" poll 2:250/2) > "$D/a-poll.txt" 2>&1 || { cat "$D/a-poll.txt"; fail "poll"; }
sleep 1
ls "$D/b/FTN/IN/" ; ls "$D/a/FTN/OUT/fidonet/"
ls "$D/b/FTN/IN/" | grep -q "\.tu\|\.mo\|\.we\|\.th\|\.fr\|\.sa\|\.su" || fail "nothing arrived at B"
ls "$D/a/FTN/OUT/fidonet/" | grep -q "flo\|\.tu\|\.mo\|\.we\|\.th\|\.fr\|\.sa\|\.su" && fail "A's outbound not emptied"
grep -q "CRAM-MD5\|MD5" "$D/a/FTN/BINKD.LOG" || fail "CRAM-MD5 not used"
(cd "$D/b" && "$TOSS" toss) > "$D/b-toss.txt" 2>&1 || { cat "$D/b-toss.txt"; fail "B toss"; }
cat "$D/b-toss.txt"
"$SN" dump "$D/b" 2 | grep -q "subj=\[Over binkp\]" || fail "echo at B"
"$SN" dump "$D/b" 1 | grep -q "subj=\[Netmail by binkp\]" || fail "netmail at B"
# B answers by netmail; A is Hold with a filebox at B: A picks it up when it calls
"$SN" netmail "$D/b" 1 "Sysop A" 2:250/1 "Reply by filebox" "Hello A"
(cd "$D/b" && "$TOSS" scan) || fail "B scan"
ls "$D/b/FTN/FILEBOX/fidonet_z2n250n1/" | grep -q . || fail "B's filebox for A is empty"
(cd "$D/a" && "$BINK" poll 2:250/2) > "$D/a-poll2.txt" 2>&1 || fail "poll 2"
sleep 1
(cd "$D/a" && "$TOSS" toss) > "$D/a-toss.txt" 2>&1 || { cat "$D/a-toss.txt"; fail "A toss"; }
cat "$D/a-toss.txt"
"$SN" dump "$D/a" 1 | grep -q "subj=\[Reply by filebox\]" || fail "filebox mail at A"
[ -z "$(ls "$D/b/FTN/FILEBOX/fidonet_z2n250n1/")" ] || fail "B's filebox not emptied"
# file requests: A asks B for HELLO.TXT, SECRET.TXT (level too high) and the magic name FILES
(cd "$D/a" && "$BINK" freq 2:250/2 HELLO.TXT SECRET.TXT FILES) > "$D/a-freq.txt" 2>&1 || { cat "$D/a-freq.txt"; fail "freq"; }
sleep 1
cat "$D/b/FTN/PBXFTN.LOG" | grep pbxfreq || true
cmp "$D/a/FTN/IN/HELLO.TXT" "$D/b/FILES/HELLO.TXT" || fail "HELLO.TXT not received"
cmp "$D/a/FTN/IN/ALLFILES.TXT" "$D/b/ALLFILES.TXT" || fail "magic name FILES not received"
[ ! -e "$D/a/FTN/IN/SECRET.TXT" ] || fail "a file above the request level was sent"
[ -f "$D/b/FILES/HELLO.TXT" ] || fail "B's file was deleted"
grep -q "SECRET.TXT: not found" "$D/b/FTN/PBXFTN.LOG" || fail "SECRET.TXT not refused"
# a wrong password is refused
sed -i 's/SessionPassword = Secret1/SessionPassword = Wrong/' "$D/a/FTN.INI"
"$SN" netmail "$D/a" 1 "Sysop B" 2:250/2 "Should not arrive" "x"
(cd "$D/a" && "$TOSS" scan) >/dev/null
(cd "$D/a" && "$BINK" poll 2:250/2) > "$D/a-poll3.txt" 2>&1 || true
sleep 1
ls "$D/a/FTN/OUT/fidonet/" | grep -q "flo" || fail "mail left A with a wrong password"
grep -qi "password\|incorrect\|security" "$D/b/FTN/BINKD.LOG" || fail "B logged no password error"
echo "pbxbink test passed"

# ---- FTN 10: Mystic's link options ----
cat >> "$D/a/FTN.INI" <<INI
[Link 2:250/3]
Name = Dir link
Session = Directory
DirIn = $D/dirlink/in
DirOut = $D/dirlink/out
[Link 2:250/4]
Name = FTP link
Session = FTP
FtpHost = 127.0.0.1:$((PA + 2))
FtpUser = ftpuser
FtpPassword = ftppw
FtpInDir = /toa
FtpOutDir = /fromа
[Link 2:250/5]
Name = Options
Host = 127.0.0.1:9
HideAkas = Yes
Timeout = 45
BlockSize = 8192
UploadLimitKB = 64
DownloadLimitKB = 0
CrashLimitKB = 1
INI
sed -i 's|/fromа|/froma|' "$D/a/FTN.INI"
sed -i 's/SessionPassword = Wrong/SessionPassword = Secret1/' "$D/a/FTN.INI"
python3 -c "import struct;open('$D/a/AKA.PRO','wb').write(struct.pack('<8h',2,250,1,0,2,251,1,0))"
(cd "$D/a" && "$TOSS" config) > "$D/a-config.txt" 2>&1 || { cat "$D/a-config.txt"; fail "config with the new options"; }
grep -q "session Directory in $D/dirlink/in out $D/dirlink/out" "$D/a-config.txt" || fail "config: directory"
grep -q "session FTP 127.0.0.1:$((PA + 2)) (ftp password set)" "$D/a-config.txt" || fail "config: ftp"
grep -q "hide AKAs, timeout 45s, block 8192, limits up 64 / down 0 KB/s, crash limit 1 KB" "$D/a-config.txt" || fail "config: options"
(cd "$D/a" && "$BINK" config) > /dev/null || fail "bink config"
C="$D/a/BINKD.CFG"
grep -q "^node 2:250/3@fidonet - " "$C" || fail "a directory link isn't called by binkp"
grep -q "^node 2:250/5@fidonet -bw 64k/0 127.0.0.1:9 " "$C" || fail "bandwidth limit: $(grep 250/5 $C)"
grep -q "^hide-aka 2:251/1@fidonet 2:250/5@fidonet" "$C" || fail "hide-aka"
grep -q "^hide-aka 2:250/1@fidonet" "$C" && fail "hid the link's own aka"
# directory session: our netmail goes out, theirs comes in
mkdir -p "$D/dirlink/in"; echo "from the dir link" > "$D/dirlink/in/0000abcd.pkt"
"$SN" netmail "$D/a" 1 "Dir Sysop" 2:250/3 "To the dir link" "x"
(cd "$D/a" && "$TOSS" scan) > /dev/null
# ftp session: the same over FTP
mkdir -p "$D/ftp/toa" "$D/ftp/froma"; echo "from the ftp link" > "$D/ftp/toa/0000ef01.pkt"
python3 "$HERE/mock_ftp.py" $((PA + 2)) "$D/ftp" ftpuser ftppw & FTPS=$!
trap 'kill $SRV $FTPS 2>/dev/null || true; pkill -f "$D/b/BINKD.CFG" 2>/dev/null || true' EXIT
"$SN" netmail "$D/a" 1 "Ftp Sysop" 2:250/4 "To the ftp link" "x"
(cd "$D/a" && "$TOSS" scan) > /dev/null
# crash limiter: a 3 KB file for 2:250/5 (limit 1 KB) waits on hold
head -c 3000 /dev/zero > "$D/big.bin"; echo "^$D/big.bin" > "$D/a/FTN/OUT/fidonet/00fa0005.clo"
sleep 1
(cd "$D/a" && "$BINK" poll) > "$D/a-poll4.txt" 2>&1 || true
cat "$D/a-poll4.txt"
ls "$D/dirlink/out/" | grep -q . || fail "nothing copied to the dir link"
[ -f "$D/a/FTN/IN/0000abcd.pkt" ] && [ ! -e "$D/dirlink/in/0000abcd.pkt" ] || fail "dir link's mail not brought in"
ls "$D/ftp/froma/" | grep -q . || fail "nothing uploaded to the ftp link"
[ -f "$D/a/FTN/IN/0000ef01.pkt" ] && [ ! -e "$D/ftp/toa/0000ef01.pkt" ] || fail "ftp link's mail not fetched (or not removed there)"
grep -q "2:250/3 (directory): 1 sent, 1 received" "$D/a-poll4.txt" || fail "dir log"
grep -q "2:250/4 (FTP 127.0.0.1:$((PA + 2))): 1 sent, 1 received" "$D/a-poll4.txt" || fail "ftp log"
grep -q "crash limiter: $D/big.bin" "$D/a-poll4.txt" || fail "crash limiter log"
[ ! -e "$D/a/FTN/OUT/fidonet/00fa0005.clo" ] && grep -q "big.bin" "$D/a/FTN/OUT/fidonet/00fa0005.hlo" || fail "crash limiter: not moved to hold"
grep -q "^timeout 45" "$D/a/BINKDONE.CFG" 2>/dev/null && fail "a hold-only link got its own call"
# the same link with a filebox: what waits there makes a plain poll call it
sed -i 's/^Name = Options$/Name = Options\nFileBox = Crash/' "$D/a/FTN.INI"
mkdir -p "$D/a/FTN/FILEBOX/fidonet_z2n250n5"; echo x > "$D/a/FTN/FILEBOX/fidonet_z2n250n5/waiting.txt"
(cd "$D/a" && "$BINK" poll) > /dev/null 2>&1 || true
grep -q "^timeout 45" "$D/a/BINKDONE.CFG" 2>/dev/null || fail "mail in a filebox started no call"
rm -f "$D/a/BINKDONE.CFG" "$D/a/FTN/FILEBOX/fidonet_z2n250n5/waiting.txt"; sed -i '/^FileBox = Crash$/d' "$D/a/FTN.INI"
(cd "$D/a" && "$BINK" poll 2:250/5) > /dev/null 2>&1 || true
grep -q "^timeout 45" "$D/a/BINKDONE.CFG" && grep -q "^oblksize 8192" "$D/a/BINKDONE.CFG" || fail "own run: timeout / block size"
grep -q "^node 2:250/2@fidonet -" "$D/a/BINKDONE.CFG" || true
grep "^node 2:250/2" "$D/a/BINKDONE.CFG" | grep -q "127.0.0.1" && fail "own run would call other links"
echo "pbxbink link options test passed"
