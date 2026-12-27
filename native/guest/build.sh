#!/bin/bash
# build.sh : d3d64.bin and d3d32.bin, the two libraries that the app hands to Linux (Assets/guest)
cd "$(dirname "$0")"; mkdir -p ../../Assets/guest
for t in "x86_64 64 DllMain" "i686 32 _DllMain@12"; do set -- $t
  $1-w64-mingw32-gcc -Os -s -Wall -Wno-unused-parameter -ffreestanding -fno-asynchronous-unwind-tables -fno-stack-protector -fno-ident -shared -nostdlib -Wl,-e,$3 -Wl,--file-alignment,512 -Wl,--no-insert-timestamp \
    $([ $2 = 32 ] && echo -Wl,--enable-stdcall-fixup) -o ../../Assets/guest/d3d$2.bin d3d.c d3d.def -lkernel32 || exit 1
done; ls -l ../../Assets/guest
