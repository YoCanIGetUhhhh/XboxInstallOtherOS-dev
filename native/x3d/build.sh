#!/bin/bash
# build.sh : d3d9_64.dll and d3d9_32.dll for programs in Wine
cd "$(dirname "$0")"
for t in "x86_64 64" "i686 32"; do set -- $t
  $1-w64-mingw32-g++ -std=gnu++17 -O2 -s $([ $2 = 32 ] && echo -msse2 -mstackrealign -Wl,--enable-stdcall-fixup) -fno-exceptions -fno-rtti -fno-threadsafe-statics -w -shared -o d3d9_$2.dll d3d9.cpp d3d9.def -static -nostdlib++ -luser32 -lgdi32 -luuid 2>&1 | grep -E "error|undefined|warning" | head -40
done; ls -la *.dll
