/* nettest.exe FILE : how quick is the network of the small Windows?  Names, a page of Microsoft that Windows itself asks for to see whether there is internet, and big files from the test machine (10.0.2.2:8000) */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
static FILE *out; static double freq;
static double now(void) { LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart / freq; }
static void say(const char *f, ...) { va_list a; char s[600]; va_start(a, f); vsnprintf(s, sizeof s, f, a); va_end(a); printf("%s", s); fprintf(out, "%s", s); fflush(out); }
static int name(const char *h, struct sockaddr_in *to)
{
    struct addrinfo *a = 0, *p, hint; char s[80]; double t = now(); memset(&hint, 0, sizeof hint); hint.ai_socktype = SOCK_STREAM; int r = getaddrinfo(h, "80", &hint, &a), ok = 0; t = now() - t; say("net: name %-28s %8.1f ms %s", h, t * 1e3, r ? gai_strerrorA(r) : "");
    for (p = a; p; p = p->ai_next) { getnameinfo(p->ai_addr, p->ai_addrlen, s, sizeof s, 0, 0, NI_NUMERICHOST); say(" %s", s); if (p->ai_family == AF_INET && to) { *to = *(struct sockaddr_in *)p->ai_addr; ok = 1; } } say("\n"); if (a) freeaddrinfo(a); return ok;
}
static void page(const char *h, struct sockaddr_in to, const char *path, int show)
{
    static char b[1 << 16]; SOCKET s = socket(AF_INET, SOCK_STREAM, 0); double t = now(), t1, t2; long long n = 0; int r; DWORD w = 30000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&w, sizeof w); char first[200] = "";
    if (connect(s, (struct sockaddr *)&to, sizeof to)) { say("net: connect %s: error %d after %.1f ms\n", h, WSAGetLastError(), (now() - t) * 1e3); closesocket(s); return; }
    t1 = now(); int l = snprintf(b, sizeof b, "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", path, h); send(s, b, l, 0); t2 = 0;
    while ((r = recv(s, b, sizeof b, 0)) > 0) { if (!t2) { t2 = now(); l = r < 199 ? r : 199; memcpy(first, b, l); first[l] = 0; } n += r; }
    double e = now(); for (char *c = first; *c; c++) if (*c == '\r' || *c == '\n') *c = ' '; if (!show) first[15] = 0;
    say("net: page %s%s: connect %.1f ms, first answer %.1f ms, %lld bytes in %.2f s (%.1f MB/s)%s %s\n", h, path, (t1 - t) * 1e3, (t2 ? t2 - t1 : 0) * 1e3, n, e - t, n / 1048576.0 / (e - t), r < 0 ? ", ended with an error" : "", first); closesocket(s);
}
int main(int argc, char **argv)
{
    LARGE_INTEGER q; WSADATA d; struct sockaddr_in to, host; QueryPerformanceFrequency(&q); freq = q.QuadPart; out = fopen(argc > 1 ? argv[1] : "net.txt", "a"); WSAStartup(0x202, &d); say("net: %.0f s after the start\n", GetTickCount64() / 1e3);
    memset(&host, 0, sizeof host); host.sin_family = AF_INET; host.sin_port = htons(8000); host.sin_addr.s_addr = inet_addr("10.0.2.2");
    static const char *n[] = { "www.msftconnecttest.com", "dns.msftncsi.com", "www.microsoft.com", "ctldl.windowsupdate.com", "www.msftconnecttest.com" };
    for (int i = 0; i < 5; i++) if (name(n[i], &to) && !i) page(n[0], to, "/connecttest.txt", 1);
    page("10.0.2.2", host, "/small.bin", 0); page("10.0.2.2", host, "/big.bin", 0); page("10.0.2.2", host, "/big.bin", 0);
    { double t = now(); int k; for (k = 0; k < 50; k++) { SOCKET s = socket(AF_INET, SOCK_STREAM, 0); if (connect(s, (struct sockaddr *)&host, sizeof host)) { closesocket(s); break; } closesocket(s); } say("net: %d connections to the host: %.2f ms each\n", k, k ? (now() - t) * 1e3 / k : 0); }
    say("net: end\n"); fclose(out); return 0;
}
