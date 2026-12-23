#!/bin/sh
# pbxnews test against mock_nntp.py (Linux)
#   run_news_test.sh <pbxnews> <smoke_news> <scratch dir>
set -e
NEWS=$1; SN=$2; D=$3
HERE=$(cd "$(dirname "$0")" && pwd)
rm -rf "$D"; mkdir -p "$D/mock"
"$SN" setup "$D/pb"
PORT=$((21000 + $$ % 20000))
cat > "$D/pb/PBX.INI" <<INI
[News]
Server = 127.0.0.1
Port = $PORT
User = test
Password = secret
Hostname = test.bbs
Area = 1 alt.test.local
Area = 2 alt.test.echo g
Area = 1 alt.binaries.test b
INI
python3 "$HERE/make_groups.py" "$D/mock"
python3 "$HERE/mock_nntp.py" $PORT "$D/mock" &
MOCK=$!
trap 'kill $MOCK 2>/dev/null' EXIT
sleep 1
fail() { echo "FAIL: $*"; exit 1; }
cd "$D/pb"
"$SN" post "$D/pb" 1 "Joe Sysop" "Local hello" "Written on the BBS before the first run"
# first run: nothing old is exported; articles imported
"$NEWS" > "$D/run1.txt" 2>&1 || { cat "$D/run1.txt"; fail "run 1"; }
cat "$D/run1.txt"
"$SN" dump "$D/pb" 1 > "$D/area1.txt"; "$SN" dump "$D/pb" 2 > "$D/area2.txt"
cat "$D/area1.txt" "$D/area2.txt"
grep -q "from=\[Ann Example\] to=\[All\] subj=\[Hello caf.\]" "$D/area1.txt" || fail "Ann's article"
grep -q "From Newsgroup: alt.test.local" "$D/area1.txt" || fail "From Newsgroup line"
grep -q "^\.dot line" "$D/area1.txt" || fail "dot line"
grep -q "Quoted .t. softbreak joined." "$D/area1.txt" || fail "quoted-printable"
grep -q "Base64 part .ber" "$D/area1.txt" || fail "multipart base64"
grep -q "attachments, not shown" "$D/area1.txt" || fail "attachment note"
grep -q "BUY NOW\|looped back\|cmsg cancel" "$D/area1.txt" && fail "spam/loop/control imported"
grep -q "file.bin\|hello.txt" "$D/area1.txt" && fail "binary article imported as text"
grep -q "subj=\[Re: Hello\] prev=2" "$D/area1.txt" || fail "reply link"
grep -q "attr=00000000 from=\[Bob Q\]" "$D/area1.txt" || fail "Bob (not local)"
cmp "$D/pb/DATA/NEWS/ATTACH/A1/file.bin" "$D/mock/payload.bin" 2>/dev/null || cmp "$D/pb/NEWS/ATTACH/A1/file.bin" "$D/mock/payload.bin" || fail "yEnc file"
grep -q "Gate me to FTN" "$D/area2.txt" || fail "echo import"
grep -q "+ Origin: fake origin" "$D/area2.txt" || fail "foreign origin defused"
grep -q "SEEN-BY;" "$D/area2.txt" || fail "foreign SEEN-BY defused"
grep -q " \* Origin: PB-X test origin (2:250/1)" "$D/area2.txt" || fail "our origin"
grep -q "attr=00200040" "$D/area2.txt" || fail "gated echo = local+echomail, unsent"
grep -q "TEST.ECHO" ECHOTOSS.LOG || fail "ECHOTOSS.LOG"
grep -q "RFCID: <e1@example.com>" JAM/ECHO.JHR || fail "RFCID kludge in JAM subfields"
grep -aq "2:250/1 [0-9a-f]\{8\}" JAM/ECHO.JHR || fail "MSGID subfield in JAM"
grep -q "$(printf '\001')" "$D/area2.txt" && fail "kludge in JAM text"
grep -q "Local hello" "$D/mock/posted.txt" 2>/dev/null && fail "old local message exported on the first run"
# second run: a new local message and a local reply to Ann are exported
"$SN" post "$D/pb" 1 "Joe Sysop" "New local post" "Second paragraph is a very long line that goes on and on past the seventy nine column limit so that it has to be wrapped at a space somewhere."
"$SN" reply "$D/pb" 1 2 "Joe Sysop" "Replying to Ann, caf$(printf '\202')."
"$SN" post "$D/pb" 2 "Joe Sysop" "Echo local" "local in the echo area"
"$NEWS" > "$D/run2.txt" 2>&1 || { cat "$D/run2.txt"; fail "run 2"; }
cat "$D/run2.txt"; cat "$D/mock/posted.txt"
grep -q "^Subject: New local post" "$D/mock/posted.txt" || fail "export"
grep -q "^Newsgroups: alt.test.local" "$D/mock/posted.txt" || fail "newsgroups"
grep -q "^Newsgroups: alt.binaries.test" "$D/mock/posted.txt" && fail "exported through a second link"
grep -q "^From: \"Joe Sysop\" <joe.sysop@test.bbs>" "$D/mock/posted.txt" || fail "From"
grep -q "^References: <a1@example.com> <a2@example.org>" "$D/mock/posted.txt" || fail "References"
grep -q "Replying to Ann, café." "$D/mock/posted.txt" || fail "CP437 -> UTF-8"
grep -q "^Content-Type: text/plain; charset=UTF-8" "$D/mock/posted.txt" || fail "charset"
grep -q "^--- PB-X NewsLink" "$D/mock/posted.txt" || fail "tear line"
grep -q "Echo local" "$D/mock/posted.txt" || fail "echo-area local post"
[ "$(grep -c '^Subject:' "$D/mock/posted.txt")" = 3 ] || fail "exactly 3 exported (no imported ones echoed back)"
awk 'length > 79 && !/^(Subject|From|References|X-|Message-ID|Path|Organization|Content|User-Agent|Newsgroups|Date|MIME)/ { bad=1 } END { exit bad }' "$D/mock/posted.txt" || fail "long line not wrapped"
# third run: nothing new either way
"$NEWS" > "$D/run3.txt" 2>&1
grep -q "done: 0 exported, 0 imported" "$D/run3.txt" || { cat "$D/run3.txt"; fail "run 3 should do nothing"; }
grep -q "AUTHINFO PASS \*\*\*\*" "$D/mock/session.txt" || fail "auth"
grep -q secret "$D/run1.txt" "$D/run2.txt" && fail "password in output"
# list (server 1 -> GROUPS1.TXT)
"$NEWS" list > "$D/list.txt" 2>&1
grep -q "alt.test.echo" DATA/NEWS/GROUPS1.TXT 2>/dev/null || grep -q "alt.test.echo" NEWS/GROUPS1.TXT || fail "list"
# test (log in and say whether the server settings work)
"$NEWS" test > "$D/test.txt" 2>&1 || { cat "$D/test.txt"; fail "test ok"; }
grep -q "TEST OK: server 1" "$D/test.txt" || fail "test ok text"
# two servers: the new layout, [News Server 1] and [News Server 2]
mkdir -p "$D/mock2"
python3 - "$D/mock2" <<'PY'
import json, sys
a = 'From: "Two Poster" <two@example.net>\nNewsgroups: alt.test.two\nSubject: From server two\nMessage-ID: <s2a@example.net>\nDate: Tue, 22 Dec 2026 10:00:00 -0500\n\nHello from the second server\n'
json.dump({'alt.test.two': [a]}, open(sys.argv[1] + '/groups.json', 'w'))
PY
PORT2=$((PORT + 1))
python3 "$HERE/mock_nntp.py" $PORT2 "$D/mock2" &
MOCK2=$!
trap 'kill $MOCK $MOCK2 2>/dev/null' EXIT
sleep 1
cat > "$D/pb/PBX.INI" <<INI
[News]
Hostname = test.bbs
[News Server 1]
Name = First
Server = 127.0.0.1
Port = $PORT
User = test
Password = secret
Area = 1 alt.test.local
Area = 2 alt.test.echo g
Area = 1 alt.binaries.test b
[News Server 2]
Name = Second
Server = 127.0.0.1
Port = $PORT2
User = test
Password = secret
Area = 1 alt.test.two
INI
"$NEWS" > "$D/run4.txt" 2>&1 || { cat "$D/run4.txt"; fail "run 4 (two servers)"; }
cat "$D/run4.txt"
grep -q "server Second" "$D/run4.txt" || fail "second server used"
grep -q "done: 0 exported, 1 imported" "$D/run4.txt" || fail "one article from server 2 only"
"$SN" dump "$D/pb" 1 > "$D/area1b.txt"
grep -q "subj=\[From server two\]" "$D/area1b.txt" || fail "server 2 article in area 1"
"$NEWS" -s 2 test > "$D/test2.txt" 2>&1 || { cat "$D/test2.txt"; fail "test server 2"; }
grep -q "TEST OK: server 2 (Second)" "$D/test2.txt" || fail "test server 2 text"
sed -i "s/^Port = $PORT2/Port = 1/" "$D/pb/PBX.INI"
"$NEWS" -s 2 test > "$D/test3.txt" 2>&1 && fail "test of a dead server said OK"
grep -q "TEST FAILED: server 2" "$D/test3.txt" || { cat "$D/test3.txt"; fail "test failed text"; }
# IgnoreBinaries: a post with a uuencoded file isn't imported at all
mkdir -p "$D/mock3"
python3 - "$D/mock3" <<'PY'
import binascii, json, sys
uu = binascii.b2a_uu(b'hello uuencode\n').decode().rstrip('\n')
t = 'From: a@b.c\nNewsgroups: alt.test.bin\nSubject: Plain text\nMessage-ID: <b1@b.c>\n\nJust text\n'
b = 'From: a@b.c\nNewsgroups: alt.test.bin\nSubject: Has a file\nMessage-ID: <b2@b.c>\n\nbegin 644 hello.txt\n' + uu + '\n`\nend\n'
json.dump({'alt.test.bin': [t, b]}, open(sys.argv[1] + '/groups.json', 'w'))
PY
PORT3=$((PORT + 2))
python3 "$HERE/mock_nntp.py" $PORT3 "$D/mock3" &
MOCK3=$!
trap 'kill $MOCK $MOCK2 $MOCK3 2>/dev/null' EXIT
sleep 1
cat > "$D/pb/PBX.INI" <<INI
[News]
Hostname = test.bbs
IgnoreBinaries = Yes
[News Server 1]
Server = 127.0.0.1
Port = $PORT3
User = test
Password = secret
Area = 1 alt.test.bin b
INI
"$NEWS" > "$D/run5.txt" 2>&1 || { cat "$D/run5.txt"; fail "run 5 (IgnoreBinaries)"; }
cat "$D/run5.txt"
grep -q "binary post - not imported (IgnoreBinaries)" "$D/run5.txt" || fail "binary post skipped"
grep -q "done: 0 exported, 1 imported" "$D/run5.txt" || fail "only the text post imported"
grep -q "attachments saved" "$D/run5.txt" && fail "IgnoreBinaries but a file was saved"
echo "pbxnews test passed"
