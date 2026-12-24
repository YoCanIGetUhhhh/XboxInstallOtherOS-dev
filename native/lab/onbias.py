"""EXPERIMENT (after onward.py): a block goes on only at jumps that are in the file UWP_BIAS"""
import sys
R=sys.argv[1].rstrip("/")+"/"; p=R+"target/i386/tcg/emit.c.inc"; s=open(p).read()
a="""static bool gen_side_exit(DisasContext *s, int cond, int diff)
{
"""
assert s.count(a)==1
s=s.replace(a,"""static uint32_t *bias_keys;
static size_t nb_bias;

static bool bias_known(DisasContext *s)
{
    const uint8_t *g = s->base.host_addr[0];
    int size = s->pc - s->bias_first, n = MIN(size, 16);
    uint8_t b[16] = { 0 };
    uint64_t h = (s->pc & 4095) | n << 12;
    size_t lo = 0, hi;

    if (!bias_keys) {
        FILE *f = getenv("UWP_BIAS") ? fopen(getenv("UWP_BIAS"), "rb") : NULL;

        bias_keys = g_new0(uint32_t, 1 << 20);
        nb_bias = f ? fread(bias_keys, 4, 1 << 20, f) : 0;
        fprintf(stderr, "bias: %zu\\n", nb_bias);
    }
    if (!g || size <= 0) {
        return false;
    }
    memcpy(b, g + (s->pc - s->base.pc_first) - n, n);
    for (int i = 0; i < 16; i += 8) {
        uint64_t w;

        memcpy(&w, b + i, 8);
        h = (h ^ w) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 32;
    }
    hi = nb_bias;
    while (lo < hi) {
        size_t m = (lo + hi) / 2;

        if (bias_keys[m] < (uint32_t)h) {
            lo = m + 1;
        } else {
            hi = m;
        }
    }
    return lo < nb_bias && bias_keys[lo] == (uint32_t)h;
}

"""+a)
b="""        !translator_use_goto_tb(&s->base, target) || !flags_dead_at(s, target)) {
        return false;
    }
"""
assert s.count(b)==1
s=s.replace(b,"""        !translator_use_goto_tb(&s->base, target) || !bias_known(s) || !flags_dead_at(s, target)) {
        return false;
    }
    s->bias_first = s->pc;
""")
open(p,"w").write(s)
p=R+"target/i386/tcg/translate.c"; s=open(p).read()
for a,b in (("    int nb_side;\n","    int nb_side;\n    target_ulong bias_first;\n"),("    dc->nb_side = 0;\n","    dc->nb_side = 0;\n    dc->bias_first = dc->base.pc_first;\n")):
    assert s.count(a)==1; s=s.replace(a,b)
open(p,"w").write(s)
