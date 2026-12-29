#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
void uwp_d3d_trim(void); int uwp_heaps_text(char *s, int cap); void uwp_heaps_trim_test(void); void *uwp_panel;
int main(void) { char s[160]; int i, k; HANDLE own = HeapCreate(0, 0, 0), bad = HeapCreate(HEAP_NO_SERIALIZE, 0, 0); static void *p[60000]; HeapAlloc(own, 0, 100); HeapAlloc(bad, 0, 100);
  for (k = 0; k < 3; k++) { for (i = 0; i < 60000; i++) p[i] = malloc(100 + i % 5000); uwp_heaps_text(s, sizeof s); puts(s); for (i = 0; i < 60000; i++) if (i % 100) free(p[i]); uwp_heaps_text(s, sizeof s); puts(s); uwp_heaps_trim_test(); uwp_heaps_text(s, sizeof s); puts(s); } return 0; }
