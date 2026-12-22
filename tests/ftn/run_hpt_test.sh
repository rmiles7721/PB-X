#!/bin/sh
# Interoperability test: PB-X's pbxtoss <-> Husky hpt (the reference tosser)
#   run_hpt_test.sh <pbxtoss> <smoke_news> <husky bin dir> <scratch dir>
# PB-X is 2:250/1, hpt is 2:250/5; both carry TEST.ECHO.  Mail goes both ways
# as ZIP bundles; hpt's pktinfo checks PB-X's packets.
set -e
TOSS=$1; SN=$2; HB=$3; D=$4
fail() { echo "FAIL: $*"; [ -d "$D/hpt/log" ] && tail -n 40 "$D/hpt/log/"* ; exit 1; }
rm -rf "$D"; mkdir -p "$D"
"$SN" setup "$D/pb"
H="$D/hpt"
mkdir -p "$H/in" "$H/insec" "$H/localin" "$H/out" "$H/tmpin" "$H/tmpout" "$H/log" "$H/dupe" "$H/msg"
cat > "$H/config" <<CFG
Address 2:250/5
Sysop Hpt Sysop
Inbound $H/insec
ProtInbound $H/in
LocalInbound $H/localin
Outbound $H/out
TempInbound $H/tmpin
TempOutbound $H/tmpout
LogFileDir $H/log
DupeHistoryDir $H/dupe
MsgBaseDir $H/msg
LogLevels 1-9
EchoTossLog $H/log/echotoss.log
Pack zip zip -9 -j -q \$a \$f
Unpack "unzip -j -Loqq \$a \$f -d \$p" 0 504b0304
NetmailArea NetmailArea $H/msg/netmail -b msg
BadArea BadArea $H/msg/bad -b msg
DupeArea DupeArea $H/msg/dupe -b msg
Link PB-X
Aka 2:250/1
OurAka 2:250/5
Packer zip
EchoMailFlavour normal
EchoArea TEST.ECHO $H/msg/testecho -b jam -dupeCheck move 2:250/1
CFG
export FIDOCONFIG="$H/config"
cd "$D/pb"
cat > FTN.INI <<INI
[FTN]
SysopName = Joe Sysop
BBSName = Test BBS
NetmailArea = 1
[Domains]
Domain = fidonet 2
[Link 2:250/5]
Name = hpt
INI
printf 'Test BBS ! Joe Sysop\r\n#2 TEST.ECHO 2:250/5\r\n' > AREAS.BBS
# 1. PB-X -> hpt
"$SN" post "$D/pb" 2 "Joe Sysop" "From PB-X" "Written on PB-X, read by hpt"
"$TOSS" scan > ../scan.txt 2>&1 || { cat ../scan.txt; fail "scan"; }
B=$(sed 's/^\^//' FTN/OUT/fidonet/00fa0005.flo | head -1)
[ -f "$B" ] || fail "no bundle for hpt"
mkdir -p ../unz && (cd ../unz && unzip -qo "$B") || fail "PB-X's bundle doesn't unzip with Info-ZIP"
"$HB/pktinfo" ../unz/*.pkt > ../pktinfo.txt 2>&1 || { cat ../pktinfo.txt; fail "pktinfo rejects PB-X's packet"; }
cat ../pktinfo.txt
cp "$B" "$H/in/"
"$HB/hpt" toss > ../hpt1.txt 2>&1 || { cat ../hpt1.txt; fail "hpt toss"; }
cat ../hpt1.txt
ls "$H/msg/" ; [ -f "$H/msg/testecho.jhr" ] || fail "hpt made no TEST.ECHO base"
grep -aq "From PB-X" "$H/msg/testecho.jhr" || fail "hpt didn't toss PB-X's echomail"
ls "$H/msg/bad"* >/dev/null 2>&1 && grep -aq "From PB-X" "$H/msg/bad"* && fail "hpt put PB-X's mail in bad"
grep -q "bad: *[1-9]\|dupe: *[1-9]\|saved: *0" "$H/log/hpt.log" && fail "hpt counted PB-X's mail as bad/dupe" || true
grep -q "saved: *1" "$H/log/hpt.log" || fail "hpt saved nothing"
# 2. hpt -> PB-X: a message hpt writes (txt2pkt into its local inbound), tossed and sent on by hpt
printf 'Written with hpt.\r' > ../msg.txt
"$HB/txt2pkt" -nf "Hpt Sysop" -nt "All" -s "From hpt" -e TEST.ECHO -xf 2:250/5 -xt 2:250/5 -af 2:250/5 -at 2:250/5 -d "$H/localin" ../msg.txt > ../t2p.txt 2>&1 || { cat ../t2p.txt; fail "txt2pkt"; }
"$HB/hpt" toss > ../hpt2.txt 2>&1 || true
"$HB/hpt" pack > ../hpt3.txt 2>&1 || true
cat ../hpt2.txt ../hpt3.txt
find "$H/out" -type f | head
for f in $(find "$H/out" -type f -name '*.[mtwfs][ouehra][0-9a-z]'); do cp "$f" FTN/IN/; done
for f in $(find "$H/out" -type f -name '*.?lo'); do sed 's/^[#^~]//' "$f" | while read x; do [ -f "$x" ] && cp "$x" FTN/IN/; done; done
ls FTN/IN
"$TOSS" toss > ../toss.txt 2>&1 || { cat ../toss.txt; fail "pbxtoss toss of hpt's mail"; }
cat ../toss.txt
grep -q "1 echomail" ../toss.txt || fail "hpt's echomail not tossed"
"$SN" dump "$D/pb" 2 | grep -q "subj=\[From hpt\]" || fail "hpt's message not in the area"
"$SN" dump "$D/pb" 2 | grep -q "Written with hpt" || fail "hpt's text"
echo "hpt interop test passed"
