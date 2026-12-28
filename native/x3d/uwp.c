/* uwp.c : what the compiler's thread library asks Windows for and an Xbox app may not use. This program part needs one group of processors only. */
typedef void *PV;
int __stdcall GetProcessGroupAffinity(PV proc, unsigned short *count, unsigned short *groups) { (void)proc; if (!count) return 0; if (*count < 1 || !groups) { *count = 1; return 0; } *count = 1; groups[0] = 0; return 1; }
PV __imp_GetProcessGroupAffinity = (PV)GetProcessGroupAffinity;
