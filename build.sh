#!/bin/bash
# Usage: BEARSSL=/path/to/BearSSL CACERT=/path/to/cacert.pem ./build.sh   (Linux/WSL with Theos)
set -euo pipefail
cd "$(dirname "$0")"
THEOS=${THEOS:-/opt/theos}; B=$THEOS/toolchain/linux/iphone/bin
SDK=${SDK:-$THEOS/sdks/iPhoneOS9.3.sdk}   # headers only; nothing is linked from it
W=${WORK:-$PWD/build}; J=$(nproc); mkdir -p "$W/host" "$W/arm"
[ -x "$BEARSSL/build/brssl" ] || make -s -C "$BEARSSL" -j"$J" tools </dev/null
[ -s "$W/cacerts.h" ] || "$BEARSSL/build/brssl" ta "$CACERT" > "$W/cacerts.h"
export B SDK W BEARSSL
arm() { o="$W/arm/$(basename "$1" .c).o"; [ "$o" -nt "$1" ] || "$B/clang" -target armv6-apple-ios2.0 -isysroot "$SDK" -marm -Os -w \
  -fno-stack-protector -D_FORTIFY_SOURCE=0 -fno-builtin -I"$BEARSSL/inc" -I"$BEARSSL/src" -I"$W" -c "$1" -o "$o" </dev/null; }
export -f arm
{ find "$BEARSSL/src" -name '*.c'; ls "$PWD"/src/*.c; } | xargs -P "$J" -I{} bash -c 'arm {}'
for s in start dylib1; do "$B/clang" -target armv6-apple-ios2.0 -c src/$s.s -o "$W/arm/$s.o" </dev/null; done
"$B/ld" -arch armv6 -ios_version_min 2.0 -e start -no_pie -dead_strip -o "$W/cydiatls" \
  "$W"/arm/{start,bridge,rt}.o $(cd "$BEARSSL/src" && find . -name "*.c" -printf "%f\n" | sed "s|\(.*\)\.c$|$W/arm/\1.o|") src/libSystem.tbd </dev/null
"$B/ld" -arch armv6 -ios_version_min 2.0 -dylib -install_name /Library/MobileSubstrate/DynamicLibraries/CydiaTLS.dylib \
  -o "$W/CydiaTLS.dylib" "$W"/arm/{hook,dylib1}.o src/libobjc.tbd src/libSystem.tbd </dev/null
for f in cydiatls CydiaTLS.dylib; do
  # Set MH_BINDATLOAD (this ld ignores the option): resolve imports at launch, not lazily.
  python3 -c 'import sys; f = open(sys.argv[1], "r+b"); f.seek(24); v = f.read(1)[0]; f.seek(24); f.write(bytes([v | 8]))' "$W/$f"
  "$B/ldid" -Hsha1 -S "$W/$f" </dev/null
done
for a in iphoneos-arm darwin-arm; do   # iOS 1.x Cydia uses darwin-arm
  R=$W/pkg-$a; rm -rf "$R"; cp -r layout "$R"; mkdir -p "$R/usr/libexec"
  cp "$W/cydiatls" "$R/usr/libexec/"; cp "$W/CydiaTLS.dylib" "$R/Library/MobileSubstrate/DynamicLibraries/"
  sed -i "s/@ARCH@/$a/" "$R/DEBIAN/control"
  find "$R" -type d -exec chmod 755 {} +; find "$R" -type f -exec chmod 644 {} +
  chmod 755 "$R"/DEBIAN/{postinst,prerm} "$R/usr/libexec/cydiatls"
  mkdir -p dist; dpkg-deb -Zgzip --uniform-compression --root-owner-group -b "$R" "dist/cydiatls_$(sed -n "s/^Version: //p" layout/DEBIAN/control)_$a.deb"
done
