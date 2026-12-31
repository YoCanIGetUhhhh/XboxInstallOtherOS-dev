Two small programs for Linux, each one is the only program (`/init`) of a test system:

- `xs.c`: random contents of the x87, SSE and AVX registers through XSAVE, XRSTOR and FNSTENV. The sum at the end has to be the same as on a real CPU
  (`./init 1000000 5000 0` on the computer, the same numbers after `--` on the command line of the kernel in the engine).
- `pp.c`: what a question from one program to another costs, and single calls of the system.

    gcc -O1 -static -mavx2 -mxsave -mno-avx512f -o init xs.c; echo init | cpio -o -H newc | gzip > xs.cpio.gz
    gcc -O2 -static -o init pp.c -lpthread
