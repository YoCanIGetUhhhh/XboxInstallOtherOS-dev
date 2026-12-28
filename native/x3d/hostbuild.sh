#!/bin/bash
# hostbuild.sh : x3d.dll, the drawing half for the app. First build.sh (the libraries for Linux) and conv.sh (the converter). CROSS: prefix of the compiler
cd "$(dirname "$0")"; C="${CROSS-x86_64-w64-mingw32-}"; mkdir -p o
${C}g++ -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti -fpermissive -DNDEBUG -Iconv -Iconv/compat -Iconv/Inc -c -o o/engine.o host.cpp && ${C}gcc -c -o o/files.o files.S && ${C}gcc -O2 -c -o o/uwp.o uwp.c &&
  ${C}g++ -s -shared -o x3d.dll o/engine.o o/files.o o/uwp.o libconv.a -static -ldxguid -luuid $LIBS && ls -l x3d.dll && ${C}objdump -p x3d.dll | grep "DLL Name"
