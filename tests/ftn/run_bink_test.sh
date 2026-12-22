#!/bin/sh
# pbxbink end-to-end test (Linux): two PB-X systems exchange mail over binkp
#   run_bink_test.sh <pbxtoss> <pbxbink> <pbxbinkd> <smoke_news> <scratch dir>
set -e
TOSS=$1; BINK=$2; BINKD=$3; SN=$4; D=$5
HERE=$(cd "$(dirname "$0")" && pwd)
fail() { echo "FAIL: $*"; [ -f "$D/a/FTN/BINKD.LOG" ] && tail -30 "$D/a/FTN/BINKD.LOG"; [ -f "$D/b/FTN/BINKD.LOG" ] && tail -30 "$D/b/FTN/BINKD.LOG"; exit 1; }
rm -rf "$D"; mkdir -p "$D/bin"
cp "$TOSS" "$BINK" "$BINKD" "$D/bin/"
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
printf 'B ! Sysop B\r\n#2 TEST.ECHO 2:250/1\r\n' > "$D/b/AREAS.BBS"
# B answers
(cd "$D/b" && "$BINK" server > "$D/b-server.txt" 2>&1) &
SRV=$!
trap 'kill $SRV 2>/dev/null || true; pkill -f "$D/b/FTN/BINKD.CFG" 2>/dev/null || true' EXIT
sleep 1
grep -q "^node 2:250/1@fidonet 127.0.0.1:$PA Secret1 h" "$D/b/FTN/BINKD.CFG" || fail "B's node line"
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
# a wrong password is refused
sed -i 's/SessionPassword = Secret1/SessionPassword = Wrong/' "$D/a/FTN.INI"
"$SN" netmail "$D/a" 1 "Sysop B" 2:250/2 "Should not arrive" "x"
(cd "$D/a" && "$TOSS" scan) >/dev/null
(cd "$D/a" && "$BINK" poll 2:250/2) > "$D/a-poll3.txt" 2>&1 || true
sleep 1
ls "$D/a/FTN/OUT/fidonet/" | grep -q "flo" || fail "mail left A with a wrong password"
grep -qi "password\|incorrect\|security" "$D/b/FTN/BINKD.LOG" || fail "B logged no password error"
echo "pbxbink test passed"
