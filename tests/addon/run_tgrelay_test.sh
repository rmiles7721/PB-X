#!/bin/sh
# TGRELAY add-on test against mock_telegram.py (Linux; needs python3, curl)
#   run_tgrelay_test.sh <smoke_addon> <tgrelay.so> <scratch dir>
set -e
SMOKE=$1; SO=$2; D=$3
HERE=$(cd "$(dirname "$0")" && pwd)
rm -rf "$D"; mkdir -p "$D/ADDONS" "$D/mock"
cp "$SO" "$D/ADDONS/"
PORT=$((20000 + $$ % 20000))
cat > "$D/PBX.INI" <<INI
[Addons]
Load = TGRELAY
[Telegram]
Config = $D/telegram.cfg
ChatLog = $D/tgchat/chat.log
Relay = Yes
ApiBase = http://127.0.0.1:$PORT
INI
cat > "$D/telegram.cfg" <<CFG
# test settings (bbspost.cfg format)
telegram_enabled = yes
telegram_token = TESTTOKEN
telegram_chat = -100123
bbs_name = Test BBS
logon_text = {user} logged on to {bbs}
logoff_text = {user} logged off
skip_users = Skip Me, Hidden Handle
tags = #bbs
max_per_day = 4
CFG
# one old line (dropped by tidy), one new
mkdir -p "$D/tgchat"
NOW=$(date +%s)
echo "{\"t\": 1000, \"src\": \"tg\", \"name\": \"Old\", \"text\": \"old\"}" > "$D/tgchat/chat.log"
echo "{\"t\": $NOW.5, \"src\": \"bbs\", \"name\": \"Kept\", \"text\": \"kept\"}" >> "$D/tgchat/chat.log"
cat > "$D/mock/updates.json" <<UPD
[ {"update_id": 41, "message": {"chat": {"id": -100123}, "from": {"first_name": "Ann", "last_name": "B"}, "text": "hi \u00e9 \ud83d\ude00 \"q\""}},
  {"update_id": 42, "message": {"chat": {"id": 999}, "from": {"first_name": "Other"}, "text": "wrong group"}},
  {"update_id": 43, "message": {"chat": {"id": -100123}, "from": {"first_name": "Bot", "is_bot": true}, "text": "a bot"}},
  {"update_id": 44, "message": {"chat": {"id": -100123}, "from": {"username": "cee"}, "photo": [{}], "caption": "look"}},
  {"update_id": 45, "message": {"chat": {"id": -100123}, "sender_chat": {"title": "The Group"}, "sticker": {"emoji": "x"}}} ]
UPD
python3 "$HERE/mock_telegram.py" $PORT "$D/mock" &
MOCK=$!
trap 'kill $MOCK 2>/dev/null' EXIT
sleep 1
fail() { echo "FAIL: $*"; exit 1; }

# pbxd: relay runs 4 s, must stop quickly (long poll cancelled)
"$SMOKE" "$D" start 4 > "$D/start.out" || { cat "$D/start.out"; fail "start/stop"; }
cat "$D/start.out"
grep -q '"name": "Ann B", "text": "hi é 😀 \\"q\\""' "$D/tgchat/chat.log" || fail "Ann's message"
grep -q '"name": "cee", "text": "\[photo\] look"' "$D/tgchat/chat.log" || fail "photo caption"
grep -q '"name": "The Group", "text": "\[sticker x\]"' "$D/tgchat/chat.log" || fail "sticker"
grep -q "wrong group\|a bot" "$D/tgchat/chat.log" && fail "other group / bot copied"
grep -q '"Old"' "$D/tgchat/chat.log" && fail "old line not tidied"
grep -q '"Kept"' "$D/tgchat/chat.log" || fail "new line lost"
[ "$(cat "$D/TGRELAY.OFF")" = 46 ] || fail "offset $(cat "$D/TGRELAY.OFF")"

# node: logon / logoff by handle / no handle / skipped name and handle / CP437 name / text / daily limit
printf 'Jos\202 Test' > "$D/name.txt"
"$SMOKE" "$D" event logon "Real Name" "$(cat "$D/name.txt")" >/dev/null
"$SMOKE" "$D" event logoff "Real Name" "Claude Test" >/dev/null
"$SMOKE" "$D" event logon "Real Name" >/dev/null
"$SMOKE" "$D" event logon "Skip Me" "Some Handle" >/dev/null
"$SMOKE" "$D" event logon "Real Name" "Hidden Handle" >/dev/null
"$SMOKE" "$D" run tgrelay TEXT hello there >/dev/null
"$SMOKE" "$D" run tgrelay SAY hi from me >/dev/null || fail "SAY"
grep -q '^-100123|\[BBS\] .*: hi from me$' "$D/mock/sent.txt" || fail "the caller's line, without the tags"
grep -q '"src": "bbs", "name": ".*", "text": "hi from me"' "$D/tgchat/chat.log" || fail "the caller's line in the chat log"
"$SMOKE" "$D" event logoff "Real Name" "Over Limit" >/dev/null
cat "$D/mock/sent.txt"
grep -qx -- '-100123|José Test logged on to Test BBS #bbs' "$D/mock/sent.txt" || fail "logon post"
grep -qx -- '-100123|Claude Test logged off #bbs' "$D/mock/sent.txt" || fail "logoff post"
grep -qx -- '-100123|A caller logged on to Test BBS #bbs' "$D/mock/sent.txt" || fail "no handle"
grep -q "Real Name" "$D/mock/sent.txt" "$D/TGRELAY.LOG" && fail "a real name went out"
grep -qx -- '-100123|hello there #bbs' "$D/mock/sent.txt" || fail "text post"
grep -q "Skip Me\|Some Handle\|Hidden Handle\|Over Limit" "$D/mock/sent.txt" && fail "skip / limit"
grep -q "daily limit reached" "$D/TGRELAY.LOG" || fail "limit not logged"
grep -q TESTTOKEN "$D/TGRELAY.LOG" "$D/start.out" && fail "token in a log"
echo "TGRELAY test passed"
