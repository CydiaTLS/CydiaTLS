#!/bin/bash
# Builds build/appstore-fix/AppStoreFix.dylib. Linux/WSL with Theos; afterwards: python pack.py appstore-fix
set -euo pipefail; cd "$(dirname "$0")"; B=${THEOS:-/opt/theos}/toolchain/linux/iphone/bin; W=$PWD/../build/appstore-fix; mkdir -p "$W"; F="-target armv6-apple-ios2.0 -marm -Os -w -fno-builtin -fno-stack-protector"
"$B/clang" $F -c src/hook.c -o "$W/hook.o"; "$B/clang" -target armv6-apple-ios2.0 -marm -Os -w -fno-builtin -c ../src/rt.c -o "$W/rt.o"; "$B/clang" -target armv6-apple-ios2.0 -c ../src/dylib1.s -o "$W/d.o"
"$B/ld" -arch armv6 -ios_version_min 2.0 -dylib -install_name /Library/MobileSubstrate/DynamicLibraries/AppStoreFix.dylib -o "$W/AppStoreFix.dylib" "$W"/{hook,rt,d}.o src/libobjc.tbd src/libSystem.tbd
python3 -c 'import sys; f=open(sys.argv[1],"r+b"); f.seek(24); v=f.read(1)[0]; f.seek(24); f.write(bytes([v|8]))' "$W/AppStoreFix.dylib"   # MH_BINDATLOAD
"$B/ldid" -Hsha1 -S "$W/AppStoreFix.dylib"
