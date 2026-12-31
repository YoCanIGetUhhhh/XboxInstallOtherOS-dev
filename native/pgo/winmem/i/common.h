#define SCR 512
#define OUT 2048
#define SEEDS 4
#define BUF 3072                /* the buffer begins here in its two pages */
#define END (OUT + 648)
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long u64;
static inline __attribute__((always_inline)) void fill(u8 *b, u32 f, u32 s)
{
    u64 x = (f * 0x9e3779b97f4a7c15ul) ^ ((s + 1) * 0xd1342543de82ef95ul);
    for (int i = 0; i < 20; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; }
    for (int i = 0; i < SCR + 1024 + 128; i += 8) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; u64 v = x * 0x2545f4914f6cdd1dul; switch (x >> 60) { case 0: v = 0; break; case 1: v = (long)(v << 40) >> 52; break; case 2: v &= 0xffffffff; break; case 3: v = 0x3ff0000000000000ul + (v >> 20); break; case 4: v = 0x3f800000412c0000ul + (v & 0x00ffff0000ffff00ul); break; case 5: v = -1ul; break; } *(u64 *)(b + i) = v; }
    for (int i = OUT; i < OUT + 1024; i += 8) *(u64 *)(b + i) = 0;
    *(u32 *)(b + OUT + 1000) = 0x1f80; *(u32 *)(b + OUT + 1004) = 0x3f80; *(u32 *)(b + OUT + 1008) = 0x5f80; *(u32 *)(b + OUT + 1012) = 0x9fc0; *(u32 *)(b + OUT + 1016) = 0x3fa00000;
}
static inline __attribute__((always_inline)) u64 hash(const u8 *b, int from, int to)
{
    u64 h = 0xcbf29ce484222325ul; for (int i = from; i < to; i += 8) { h = (h ^ *(const u64 *)(b + i)) * 0x100000001b3ul; h ^= h >> 29; } return h;
}
