/* The kind of fault that stops Steam with "free(): chunks in smallbin corrupted": a program writes to memory that it has
   given back already.  Older versions of the C library do not notice it, 2.43 ends the program. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(void)
{
    enum { N = 80 }; char *p[N], *keep[N];
    for (int i = 0; i < N; i++) { p[i] = malloc(500); keep[i] = malloc(24); memset(p[i], i, 500); keep[i][0] = i; }
    for (int i = 0; i < 40; i++) free(p[i]);
    for (int i = 0; i < 40; i++) memset(p[i] + 8, 0x55, 8);
    write(1, "heap: written after free\n", 25);
    for (int i = 40; i < N; i++) free(p[i]);
    write(1, "heap: goes on\n", 14); _exit(0);
}
