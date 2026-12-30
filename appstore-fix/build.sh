#!/bin/bash
# Usage: BEARSSL=/path/to/BearSSL CACERT=/path/to/cacert.pem ./build.sh   Linux/WSL with Theos; afterwards: python pack.py appstore-fix
# Builds build/appstore-fix/AppStoreFix.dylib.
set -euo pipefail; cd "$(dirname "$0")"; T=${THEOS:-/opt/theos}; B=$T/toolchain/linux/iphone/bin; SDK=${SDK:-$T/sdks/iPhoneOS9.3.sdk}; O=$PWD/../build/appstore-fix; W=${WORK:-$O}; mkdir -p "$W/arm" "$O"
[ -x "$BEARSSL/build/brssl" ] || make -s -C "$BEARSSL" -j"$(nproc)" tools </dev/null
[ -s "$W/cacerts.h" ] || "$BEARSSL/build/brssl" ta "$CACERT" > "$W/cacerts.h"
A="-target armv6-apple-ios2.0 -marm -Os -w -fno-builtin -fno-stack-protector"; F="$A -mcpu=arm1176jzf-s -isysroot $SDK -D_FORTIFY_SOURCE=0 -I$BEARSSL/inc -I$BEARSSL/src -I$W"; export B F W
arm() { o=$W/arm/$(basename "$1" .c).o; [ "$o" -nt "$1" ] || "$B/clang" $F -c "$1" -o "$o" </dev/null; }; export -f arm
find "$BEARSSL/src" -name '*.c' | xargs -P "$(nproc)" -I{} bash -c 'arm {}'
"$B/clang" $A -c src/hook.c -o "$W/as_hook.obj"; "$B/clang" $F -c src/fetch.c -o "$W/as_fetch.obj"; "$B/clang" $A -c ../src/rt.c -o "$W/as_rt.obj"; "$B/clang" -target armv6-apple-ios2.0 -c ../src/dylib1.s -o "$W/as_d.obj"
"$B/ld" -arch armv6 -ios_version_min 2.0 -dylib -dead_strip -install_name /Library/MobileSubstrate/DynamicLibraries/AppStoreFix.dylib -o "$O/AppStoreFix.dylib" "$W"/as_{hook,fetch,rt,d}.obj \
  $(cd "$BEARSSL/src" && find . -name '*.c' -printf '%f\n' | sed "s|\(.*\)\.c$|$W/arm/\1.o|") src/libobjc.tbd src/libSystem.tbd
python3 -c 'import sys; f=open(sys.argv[1],"r+b"); f.seek(24); v=f.read(1)[0]; f.seek(24); f.write(bytes([v|8]))' "$O/AppStoreFix.dylib"   # MH_BINDATLOAD
"$B/ldid" -Hsha1 -S "$O/AppStoreFix.dylib"
