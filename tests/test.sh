#!/bin/bash
# Host-side test: the same bridge.c built for Linux, driven with curl.
# Usage: BEARSSL=... WORK=... tests/test.sh
cd "$(dirname "$0")/.."; W=${WORK:-$PWD/build}
gcc -O1 -Wall -Wextra -I"$BEARSSL/inc" -I"$W" src/bridge.c "$BEARSSL/build/libbearssl.a" -o "$W/host/bridge" || exit 1
"$W/host/bridge" & D=$!; trap 'kill $D' EXIT; sleep 0.5
B=http://127.0.0.1:8124; T=$(mktemp -d)
t() { # name, expected status, curl args...
  local n=$1 e=$2; shift 2; local c; c=$(curl -s -m 25 -o "$T/$n" -w '%{http_code}' "$@")
  [ "$c" = "$e" ] && echo "ok   $n $c" || echo "FAIL $n got $c want $e: $(head -c 150 "$T/$n" | tr -d '\0')"; }
t home 200 $B/ &
t convert 200 "$B/?u=https%3A%2F%2Frepo.example.com%2F" &
t head 200 -I $B/repo.chariz.com/Packages.bz2 &
t head_missing 404 -I $B/github.com/no-such-owner-xyz/no-such-repo &
t havoc 200 $B/havoc.app/Release &
t redirect 200 $B/github.com/theos/theos/raw/master/README.md &
t range 206 -H 'Range: bytes=0-9' $B/raw.githubusercontent.com/theos/theos/master/README.md &
t expired 502 $B/expired.badssl.com/ &
t wronghost 502 $B/wrong.host.badssl.com/ &
t selfsigned 502 $B/self-signed.badssl.com/ &
t untrusted 502 $B/untrusted-root.badssl.com/ &
t ip 404 $B/127.0.0.1/ &
t localhost 404 $B/localhost/ &
t post 405 -d x $B/github.com/ &
t rebind 403 -H 'Host: evil.example' $B/github.com/ &
t traversal 404 "$B/bad_host.com/" &
(curl -s -m 25 -o "$T/a" $B/repo.chariz.com/Packages.bz2; curl -s -m 25 -o "$T/b" https://repo.chariz.com/Packages.bz2
 [ -s "$T/a" ] && cmp "$T/a" "$T/b" && bzip2 -t "$T/a" && echo "ok   same bytes as direct download ($(stat -c %s "$T/a"))" || echo "FAIL packages compare") &
wait $(jobs -p | grep -v "^$D$")
grep -o '<b>.*</b>' "$T/convert"; cat "$T"/{expired,wronghost,selfsigned,untrusted}; echo "range length: $(stat -c %s "$T/range")"
rm -r "$T"
