#!/bin/sh
# pbxmail test (Linux):  run_mail_test.sh <pbxmail> <smoke_news> <scratch dir>
set -e
MAIL=$1; SN=$2; D=$3
HERE=$(cd "$(dirname "$0")" && pwd)
fail() { echo "FAIL: $*"; [ -f "$D/pb/MAIL/PBXMAIL.LOG" ] && cat "$D/pb/MAIL/PBXMAIL.LOG"; cat "$D/server.txt" 2>/dev/null; exit 1; }
rm -rf "$D"; mkdir -p "$D/relay"
"$SN" setup "$D/pb"
"$SN" adduser "$D/pb" "Joe Sysop" secret 100
"$SN" adduser "$D/pb" "Captain Obvious" pw2 30
"$SN" adduser "$D/pb" "Low Level" pw3 5
SP=$((22000 + $$ % 3000)); PP=$((SP + 1)); RP=$((SP + 2))
cd "$D"
openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 2 -subj "/CN=test.bbs" > /dev/null 2>&1
cat > pb/PBX.INI <<INI
[Email]
Domain = test.bbs
MailArea = 1
MinLevel = 25
SmtpPort = $SP
Pop3Port = $PP
Listen = 127.0.0.1
CertFile = $D/cert.pem
KeyFile = $D/key.pem
Relay = 127.0.0.1:$RP
RelayTLS = No
RelayUser = relay
RelayPassword = rp
RetryMinutes = 1
INI
python3 "$HERE/mock_relay.py" $RP "$D/relay" & RELAY=$!
"$MAIL" -D"$D/pb" server > "$D/server.txt" 2>&1 & SRV=$!
trap 'kill $RELAY $SRV 2>/dev/null || true' EXIT
sleep 1
C="python3 $HERE/mail_client.py"
$C inbound $SP $PP || fail inbound
"$SN" dump "$D/pb" 1 > area.txt; cat area.txt
grep -q "from=\[Ann Example\] to=\[Captain Obvious\] subj=\[Hello Captain\]" area.txt || fail "delivered to the area"
grep -q "caf. time" area.txt || fail "text"
grep -aq "REPLYADDR: ann@example.com" pb/JAM/LOCAL.JHR || fail "REPLYADDR kludge"
$C pop $SP $PP || fail pop
$C submit $SP $PP || fail submit
sleep 2
ls relay
grep -q "X-Env-From: <captain.obvious@test.bbs>" relay/relay-1.eml || fail "relayed envelope"
grep -q "X-Env-To: <friend@example.com>" relay/relay-1.eml || fail "relayed to"
grep -q "^Subject: Out we go" relay/relay-1.eml || fail "relayed subject"
grep -q "Sent from a mail program" relay/relay-1.eml || fail "relayed body"
"$SN" dump "$D/pb" 1 > area2.txt
grep -q "to=\[Joe Sysop\] subj=\[Local one\]" area2.txt || fail "local submission"
# a reply written on the BBS to an Internet message goes back to its REPLYADDR
$C inbound $SP $PP > /dev/null || fail inbound2
N=$("$SN" dump "$D/pb" 1 | grep "subj=\[Hello Captain\]" | tail -1 | sed 's/^#\([0-9]*\).*/\1/')
"$SN" reply "$D/pb" 1 $N "Captain Obvious" "Thanks Ann!"
"$MAIL" -D"$D/pb" send > send.txt 2>&1 || { cat send.txt; fail "send"; }
cat send.txt
R=$(ls relay | sort | tail -1)
grep -q "X-Env-To: <ann@example.com>" relay/$R || fail "reply to REPLYADDR"
grep -q "^In-Reply-To: <t-Hello-Captain@example.com>" relay/$R || fail "In-Reply-To"
grep -q "Thanks Ann" relay/$R || fail "reply text"
# a permanent failure bounces back to the writer
"$SN" netmail "$D/pb" 1 "bounce@example.com" 0:0/0 "Will bounce" "x" > /dev/null
"$MAIL" -D"$D/pb" send > send2.txt 2>&1 || true
"$SN" dump "$D/pb" 1 | grep -q "from=\[Mail system\] to=\[Joe Sysop\] subj=\[Not delivered: Will bounce\]" || { cat send2.txt; fail "bounce"; }
$C tls $SP $PP "$D/cert.pem" || fail tls
echo "pbxmail test passed"
