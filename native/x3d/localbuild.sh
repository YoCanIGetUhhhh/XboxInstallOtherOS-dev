#!/bin/bash
# localbuild.sh : local_64.dll, a d3d9.dll with both halves, for tests in Wine or Windows
cd "$(dirname "$0")"; C="x86_64-w64-mingw32-g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti"
[ o/host.o -nt host.cpp -a o/host.o -nt fixed.h -a o/host.o -nt dxbc.h -a o/host.o -nt proto.h ] || $C -fpermissive -DNDEBUG -DX3D_OWN_DEVICE -DDecl=HDecl -DProgram=HProgram -DTex=HTex -DBuf=HBuf -DMode=HMode -DState=HState -Iconv -Iconv/compat -Iconv/Inc -c -o o/host.o host.cpp 2>&1 | grep -E "error" | head -20
$C -c -o o/local.o local.cpp && $C -DX3D_LOCAL -fno-threadsafe-statics -c -o o/guest.o d3d9.cpp && $C -shared -o local_64.dll o/guest.o o/local.o o/host.o libconv.a d3d9.def -static -luser32 -lgdi32 -luuid -ld3d11 -ldxgi -ldxguid 2>&1 | grep -E "error|undefined" | head -20; ls -la local_64.dll
