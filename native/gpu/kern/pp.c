// pp n : a byte goes to and fro between two processes on different CPUs; how long does it take
#define _GNU_SOURCE
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
static void pin(int c){ cpu_set_t s; CPU_ZERO(&s); CPU_SET(c,&s); sched_setaffinity(0,sizeof s,&s); }
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e6+t.tv_nsec/1e3; }
static int cmp(const void*a,const void*b){ double x=*(double*)a,y=*(double*)b; return x<y?-1:x>y; }
int main(int c,char**v){ int n=atoi(v[1]),a[2],b[2],i; char x=0; double *t=malloc(n*sizeof*t),s,s0; pipe(a); pipe(b);
 if(!fork()){ close(a[1]); close(b[0]); pin(1); while(read(a[0],&x,1)==1) write(b[1],&x,1); _exit(0);} close(a[0]); pin(0); usleep(20000);
 s0=now(); for(i=0;i<n;i++){ s=now(); write(a[1],&x,1); read(b[0],&x,1); t[i]=now()-s; } s0=now()-s0; qsort(t,n,sizeof*t,cmp);
 printf("two CPUs: average %.1f us, 10%% %.1f, half %.1f, 90%% %.1f, 99%% %.1f, longest %.1f\n",s0/n,t[n/10],t[n/2],t[n*9/10],t[n*99/100],t[n-1]); return 0; }
