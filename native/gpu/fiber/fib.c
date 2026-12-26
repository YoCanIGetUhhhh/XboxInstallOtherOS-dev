#include <winsock2.h>
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
static void WINAPI fn(void *p){ for(;;) SwitchToFiber(p); }
static double mb(void){ PROCESS_MEMORY_COUNTERS_EX c={sizeof c}; GetProcessMemoryInfo(GetCurrentProcess(),(void*)&c,sizeof c); return c.PrivateUsage/1048576.0; }
static size_t committed(void){ size_t s=0; char*p=0; MEMORY_BASIC_INFORMATION m; while(VirtualQuery(p,&m,sizeof m)==sizeof m){ if(m.State==MEM_COMMIT&&m.Type==MEM_PRIVATE)s+=m.RegionSize; p=(char*)m.BaseAddress+m.RegionSize;} return s>>20;}
int main(void){ void*me=ConvertThreadToFiber(0); SIZE_T st=1<<20; size_t a=committed(); for(int i=0;i<400;i++){void*f=CreateFiberEx(st,st,0,fn,me);SwitchToFiber(f);} size_t b=committed(); for(int i=0;i<400;i++){void*f=CreateFiberEx(65536,st,0,fn,me);SwitchToFiber(f);} size_t c=committed(); printf("now: %zu MB for 400, fixed: %zu MB for 400 (private %.0f)\n",b-a,c-b,mb()); 
 WSADATA w; WSAStartup(0x202,&w); LARGE_INTEGER q,t0,t1; QueryPerformanceFrequency(&q);
 for(int n=1;n<=60;n+=(n==1?9:25)){ SOCKET v[64]; fd_set r0,x0; FD_ZERO(&r0); for(int i=0;i<n;i++){v[i]=socket(AF_INET,SOCK_DGRAM,0); struct sockaddr_in a={0}; a.sin_family=AF_INET; a.sin_addr.s_addr=htonl(INADDR_LOOPBACK); bind(v[i],(void*)&a,sizeof a); FD_SET(v[i],&r0);}
  struct timeval z={0,0}; QueryPerformanceCounter(&t0); for(int i=0;i<20000;i++){fd_set r=r0; x0=r0; select(0,&r,NULL,&x0,&z);} QueryPerformanceCounter(&t1);
  printf("asking %d connections for news: %.1f microseconds\n",n,(t1.QuadPart-t0.QuadPart)*1e6/q.QuadPart/20000); for(int i=0;i<n;i++)closesocket(v[i]); }
}
