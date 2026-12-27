#!/bin/bash
# localdebug.sh : local_debug.dll, like local_64.dll, but tells what Direct3D complains about
cd "$(dirname "$0")"; ./localbuild.sh; C="x86_64-w64-mingw32-g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti"
$C -fpermissive -DNDEBUG -DX3D_OWN_DEVICE -DX3D_DEBUG -Iconv -Iconv/compat -Iconv/Inc -c -o o/hostdebug.o host.cpp 2>&1 | grep -E "error" | head -20
$C -shared -o local_debug.dll o/guest.o o/local.o o/hostdebug.o libconv.a d3d9.def -static -luser32 -lgdi32 -luuid -ld3d11 -ldxgi -ldxguid 2>&1 | grep -E "error|undefined" | head -20; ls -la local_debug.dll
