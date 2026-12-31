/* What the functions do on a real CPU: ref.S; with arguments F SEED: the buffer after it, one line for 64 bytes */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "common.h"
extern u64 fcount, ftab[]; extern char code_start[], code_end[];
int main(int n, char **a)
{
    u8 *b = mmap(0, 8192, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) + BUF;
    if (n > 2) { int f = atoi(a[1]), s = atoi(a[2]); fill(b, f, s); if (n < 4) { u32 m = 0x1f80; ((void (*)(u8 *))ftab[f])(b); asm volatile("ldmxcsr %0" :: "m"(m)); } for (int i = SCR; i < END; i += 64) { printf("%4d %016lx", i, hash(b, i, i + 64 < END ? i + 64 : END)); if (n > 3 || getenv("V")) for (int k = 0; k < 64; k += 8) printf(" %016lx", *(u64 *)(b + i + k)); printf("\n"); } return 0; }
    printf(".data\n.globl ref\n.p2align 3\nref:\n");
    for (u64 f = 0; f < fcount; f++) for (int s = 0; s < SEEDS; s++) { u32 m = 0x1f80; u64 h[2]; for (int k = 0; k < 2; k++) { fill(b, f, s); ((void (*)(u8 *))ftab[f])(b); asm volatile("ldmxcsr %0" :: "m"(m)); h[k] = hash(b, SCR, END); } if (h[0] != h[1]) fprintf(stderr, "function %lu is different each time\n", f); printf(".quad 0x%lx\n", h[0]); }
    printf(".section .note.GNU-stack,\"\",@progbits\n"); return 0;
}
