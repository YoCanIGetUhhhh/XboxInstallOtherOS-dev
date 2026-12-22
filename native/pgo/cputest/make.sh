#!/bin/bash
# Builds cputest.cpio.gz (needs a real x86-64 CPU with AVX2 and FMA, gcc and root for the device node)
set -e
cd "$(dirname "$0")"
gcc -O2 -static -s -w -o cputest cputest.c
./cputest gen > /dev/null
d=$(mktemp -d); mkdir -p $d/dev $d/proc; cp cputest $d/init; mv int.ref simd.ref $d/; mknod $d/dev/console c 5 1
(cd $d; find . | cpio -o -H newc --quiet) | gzip -9n > cputest.cpio.gz
rm -rf $d cputest; ls -l cputest.cpio.gz
