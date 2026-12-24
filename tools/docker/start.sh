#!/bin/sh
# the container's start: the board in /pb.  "docker run ... pbxcfg" runs another PB-X program instead
D=/pb
found() { find "$D" -maxdepth 2 -iname "$1" 2>/dev/null | head -1; }
if [ -z "$(found CONFIG.PRO)" ]; then
  echo "There is no board in /pb (no CONFIG.PRO)."
  echo "Mount a copy of your ProBoard / PB-X folder there:  -v /path/to/PB:/pb"
  exit 2
fi
if [ ! -w "$D" ]; then echo "/pb can't be written by user $(id -u). On the host: chown -R $(id -u) <folder>"; exit 2; fi
case "$1" in
  "")      exec /opt/pbx/pbxd -q -D"$D" ;;
  pbx*)    p="$1"; shift; exec "/opt/pbx/$p" -D"$D" "$@" ;;
  *)       exec "$@" ;;
esac
