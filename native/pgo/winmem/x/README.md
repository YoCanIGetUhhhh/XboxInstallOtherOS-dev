Small programs for Linux, each of them is the only program (`/init`) of a test system:

- `xs.c`: random contents of the x87, SSE and AVX registers through XSAVE, XRSTOR and FNSTENV. The sum at the end has to be the same as on a real CPU
  (`./init 1000000 5000 0` on the computer, the same numbers after `--` on the command line of the kernel in the engine).
- `ft.c`: pages of programs that come and go, change their rights and move, children, code that is changed: everything read is compared. With 32 and
  64 bits, and with `UWP_TLB_BITS=6`, so that nearly all pages are used without an entry in the TLB (`native/tcg/far.py`).
- `pp.c`: what a question from one program to another costs, and single calls of the system.

    gcc -O1 -static -mavx2 -mxsave -mno-avx512f -o init xs.c; echo init | cpio -o -H newc | gzip > xs.cpio.gz
    gcc -O2 -static -o init pp.c -lpthread
    gcc -O2 -static -pthread -w [-m32] -o init ft.c      # after `--`: seconds, processes, seed
