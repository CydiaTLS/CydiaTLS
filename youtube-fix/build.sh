#!/bin/bash
# Usage: BEARSSL=/path/to/BearSSL CACERT=/path/to/cacert.pem ./build.sh [log]   Linux/WSL with Theos; afterwards: python pack.py youtube-fix
# Builds build/youtube-fix/YouTubeFix.dylib; "log" builds log.dylib, which writes /tmp/ytfix.log on the phone.
set -euo pipefail; cd "$(dirname "$0")"; T=${THEOS:-/opt/theos}; B=$T/toolchain/linux/iphone/bin; SDK=${SDK:-$T/sdks/iPhoneOS9.3.sdk}; W=${WORK:-$PWD/../build/youtube-fix}; mkdir -p "$W/arm"
[ -x "$BEARSSL/build/brssl" ] || make -s -C "$BEARSSL" -j"$(nproc)" tools </dev/null
[ -s "$W/cacerts.h" ] || "$BEARSSL/build/brssl" ta "$CACERT" > "$W/cacerts.h"
F="-target armv6-apple-ios2.0 -mcpu=arm1176jzf-s -isysroot $SDK -marm -w -fno-stack-protector -D_FORTIFY_SOURCE=0 -fno-builtin-memset -I$BEARSSL/inc -I$BEARSSL/src -I$W"; export B F W
arm() { o=$W/arm/$(basename "$1" .c).o; [ "$o" -nt "$1" ] || "$B/clang" $F -Os -fno-builtin -c "$1" -o "$o" </dev/null; }; export -f arm
find "$BEARSSL/src" -name '*.c' | xargs -P "$(nproc)" -I{} bash -c 'arm {}'
N=YouTubeFix; X=; [ "${1:-}" = log ] && { N=log; X=-DLOG; }
"$B/clang" $F $X -O2 -c src/hook.c -o "$W/hook.obj"; "$B/clang" $F -O2 -fno-builtin -c ../src/rt.c -o "$W/rt.obj"; "$B/clang" -target armv6-apple-ios2.0 -c ../src/dylib1.s -o "$W/d.obj"
"$B/ld" -arch armv6 -ios_version_min 2.0 -dylib -dead_strip -install_name /Library/MobileSubstrate/DynamicLibraries/YouTubeFix.dylib -o "$W/$N.dylib" "$W"/{hook,rt,d}.obj \
  $(cd "$BEARSSL/src" && find . -name '*.c' -printf '%f\n' | sed "s|\(.*\)\.c$|$W/arm/\1.o|") src/libobjc.tbd src/libSystem.tbd
python3 -c 'import sys; f=open(sys.argv[1],"r+b"); f.seek(24); v=f.read(1)[0]; f.seek(24); f.write(bytes([v|8]))' "$W/$N.dylib"   # MH_BINDATLOAD
"$B/ldid" -Hsha1 -S "$W/$N.dylib"
# iOS 1 has no MobileSubstrate: this small program makes the YouTube app load the dylib (see src/patch.c).
sed 's/_lseek, //; s/_listen,/_listen, _lseek,/' ../src/libSystem.tbd > "$W/sys1.tbd"
"$B/clang" $F -O2 -fno-builtin -c src/patch.c -o "$W/patch.obj"; "$B/clang" -target armv6-apple-ios2.0 -c ../src/start.s -o "$W/start.obj"
"$B/ld" -arch armv6 -ios_version_min 2.0 -e start -no_pie -dead_strip -o "$W/ytfix-ios1" "$W"/{start,patch,rt}.obj "$W/sys1.tbd"
python3 -c 'import sys; f=open(sys.argv[1],"r+b"); f.seek(24); v=f.read(1)[0]; f.seek(24); f.write(bytes([v|8]))' "$W/ytfix-ios1"; "$B/ldid" -Hsha1 -S "$W/ytfix-ios1"
