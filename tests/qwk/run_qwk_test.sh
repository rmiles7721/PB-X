#!/bin/sh
# pbxqwk: a hub (HUBBBS) and two nodes; NODEA by directory, NODEB by FTP
#   run_qwk_test.sh <pbxqwk> <smoke_news> <scratch dir>
set -e
Q=$1; SN=$2; D=$3; HERE=$(cd "$(dirname "$0")" && pwd)
rm -rf "$D"; mkdir -p "$D"; PORT=$((23000 + $$ % 20000))
fail() { echo "FAIL: $*"; cat "$D"/*.txt 2>/dev/null | tail -60; exit 1; }
for b in hub a b; do "$SN" setup "$D/$b"; done
mkdir -p "$D/xa" "$D/xb"
cat > "$D/hub/PBX.INI" <<I
[QWK]
BBSID = HUBBBS
[QWK Node 1]
ID = NODEA
Directory = $D/xa
Area = 1 2001
Area = 2 2002
[QWK Node 2]
ID = NODEB
Directory = $D/xb
Area = 1 2001
I
cat > "$D/a/PBX.INI" <<I
[QWK]
BBSID = NODEA
Tagline = node a tag
[QWK Hub 1]
ID = HUBBBS
Directory = $D/xa
Area = 1 2001
Area = 2 2002
I
cat > "$D/b/PBX.INI" <<I
[QWK]
BBSID = NODEB
[QWK Hub 1]
ID = HUBBBS
Host = 127.0.0.1:$PORT
User = NODEB
Password = secret
Area = 1 2001
I
python3 "$HERE/../ftn/mock_ftp.py" $PORT "$D/xb" NODEB secret & M=$!
trap 'kill $M 2>/dev/null' EXIT; sleep 1
run() { (cd "$D/$1" && "$Q" $2 >> "$D/$1.txt" 2>&1) || fail "$1 $2"; }
for b in hub a b; do "$SN" post "$D/$b" 1 "Old" "old $b" "old text" >/dev/null; run $b; done
# a posts, hub posts, with a subject longer than the 25 a packet header holds
"$SN" post "$D/a" 1 "Alice A" "A subject that is much longer than 25 characters" "Hello from A |PXRISK|"
"$SN" post "$D/hub" 1 "Hank Hub" "From the hub" "Hello from the hub"
run a; run hub; run a; run b
"$SN" dump "$D/b" 1 > "$D/b1"; "$SN" dump "$D/a" 1 > "$D/a1"; "$SN" dump "$D/hub" 1 > "$D/h1"
grep -q "from=\[Alice A\] to=\[All\] subj=\[A subject that is much longer than 25 characters\]" "$D/h1" || fail "hub has A's message"
grep -q "PB-X . node a tag" "$D/h1" || fail "tagline"
grep -q "Alice A" "$D/b1" || fail "B has A's message through the hub"
grep -q "Hank Hub" "$D/b1" || fail "B has the hub's"; grep -q "Hank Hub" "$D/a1" || fail "A has the hub's"
grep -q "old" "$D/b1" && [ "$(grep -c 'subj=\[old' "$D/b1")" = 1 ] || fail "old messages were sent"
# B answers A's message: link and way back
n=$(sed -n 's/^#\([0-9]*\) .*Alice A.*/\1/p' "$D/b1")
"$SN" reply "$D/b" 1 "$n" "Bob B" "Answer from B"
run b; run hub; run a; run hub; run a; run b
"$SN" dump "$D/a" 1 > "$D/a1"
grep -q "from=\[Bob B\] to=\[Alice A\].*prev=2" "$D/a1" || fail "B's answer linked at A"
[ "$(grep -c '^#' "$D/a1")" = 4 ] || fail "A: exactly 4 messages (no doubles)"
"$SN" dump "$D/b" 1 > "$D/b1"; [ "$(grep -c '^#' "$D/b1")" = 4 ] || fail "B: exactly 4"
"$SN" dump "$D/hub" 1 > "$D/h1"; [ "$(grep -c '^#' "$D/h1")" = 4 ] || fail "hub: exactly 4"
# a packet nobody fetched is made again, nothing is lost
"$SN" post "$D/hub" 1 "Hank Hub" "one" "one" ; run hub; "$SN" post "$D/hub" 1 "Hank Hub" "two" "two"; run hub; run a
"$SN" dump "$D/a" 1 | grep -c "subj=\[one\]\|subj=\[two\]" | grep -q 2 || fail "kept packet"
# Synchronet's HEADERS.DAT and a damaged packet
python3 - "$D/xa" <<'P'
import sys,zipfile
def msg(conf,to,fr,sj,txt):
    t=txt.encode('cp437').replace(b'\n',b'\xe3'); t+=b' '*(-len(t)%128)
    return (b' '+b'%-7d'%5+b'12-24-2604:30'+to.ljust(25).encode()+fr.ljust(25).encode()+sj.ljust(25).encode()+b' '*20+b'%-6d'%(len(t)//128+1)+b'\xe1'+bytes([conf&255,conf>>8])+b'\1\0*'+t)
d=b' '*128+msg(2001,'All','Short','Cut subj','@VIA: VERT\n@TZ: c168\nBody one\n')+msg(9999,'All','X','Unknown conf','no\n')+b'garbage'*40
z=zipfile.ZipFile(sys.argv[1]+'/hubbbs.qwk','w'); z.writestr('MESSAGES.DAT',d)
z.writestr('HEADERS.DAT','[80]\r\nUtf8 = true\r\nMessage-ID: <x1@vert>\r\nSender: Caf\u00e9 Owner\r\nSubject: A long subject from the headers file, whole\r\n'.encode()); z.close()
P
run a; "$SN" dump "$D/a" 1 > "$D/a1"
grep -aq "subj=\[A long subject from the headers file, whole\]" "$D/a1" || fail "HEADERS.DAT"
grep -q "@VIA\|@TZ" "$D/a1" && fail "network lines in the text"
grep -q "conference 9999" "$D/a.txt" || fail "unknown conference named"
grep -q secret "$D"/*.txt && fail "password in output"
echo "pbxqwk test passed"
