"""Proton gets the libraries of the app for Direct3D 8 and 9 (see uwp_files.c), applied to qemu-src (all engines)."""
import os, shutil

def patch(path, old, new, what):
    s = open(path).read()
    if s.count(old) != 1:
        raise SystemExit("patch_qemu_files: could not find %s in %s (found %d)" % (what, path, s.count(old)))
    open(path, "w").write(s.replace(old, new, 1))
    print("patch_qemu_files: %s OK" % what)

T = "qemu-src/target/i386/tcg/"
for name in ("uwp_files.c", "uwp_progs.c"):
    shutil.copyfile(os.path.join(os.path.dirname(os.path.abspath(__file__)), name), T + "system/" + name)
patch(T + "system/meson.build", "  'seg_helper.c',\n", "  'seg_helper.c',\n  'uwp_files.c',\n  'uwp_progs.c',\n", "the list of files")
patch(T + "system/seg_helper.c", """void helper_syscall(CPUX86State *env, int next_eip_addend)
{
    int selector;
""", """void uwp_files_call(CPUX86State *env, uint64_t next, uintptr_t ra);
extern int uwp_progs_young;
void uwp_progs_call(CPUX86State *env, int way, uintptr_t ra);

void helper_syscall(CPUX86State *env, int next_eip_addend)
{
    int selector;

#ifdef TARGET_X86_64
    /* open and openat of Linux, see native/uwp_files.c */
    if (unlikely(env->regs[R_EAX] == 257 || env->regs[R_EAX] == 2) && (env->hflags & HF_CS64_MASK) && (env->hflags & HF_CPL_MASK) == 3) {
        uwp_files_call(env, env->eip + next_eip_addend, GETPC());
    }
    /* prctl, exit_group, brk; stat, lstat, open, openat, newfstatat, statx: see native/uwp_progs.c */
    if ((env->hflags & HF_CPL_MASK) == 3) {
        uint32_t n = env->regs[R_EAX];

        if (env->hflags & HF_CS64_MASK) {
            if (unlikely(n == 157 || n == 231 || n == 12) ||
                (unlikely(qatomic_read(&uwp_progs_young)) && (n == 4 || n == 6 || n == 2 || n == 257 || n == 262 || n == 332))) {
                uwp_progs_call(env, 0, GETPC());
            }
        } else if (unlikely(n == 172 || n == 252 || n == 45) ||
                   (unlikely(qatomic_read(&uwp_progs_young)) && (n == 5 || n == 195 || n == 196 || n == 295 || n == 300 || n == 383))) {
            uwp_progs_call(env, 1, GETPC());
        }
    }
#endif
""", "the call")
patch(T + "seg_helper.c", """    selector = (env->star >> 48) & 0xffff;
#ifdef TARGET_X86_64
    if (env->hflags & HF_LMA_MASK) {
""", """    selector = (env->star >> 48) & 0xffff;
#if defined(TARGET_X86_64) && !defined(CONFIG_USER_ONLY)
    if (unlikely(uwp_files_open) && dflag == 2) {
        uwp_files_done(env);
    }
    if (unlikely(qatomic_read(&uwp_progs_young))) {
        uwp_progs_done(env);
    }
#endif
#ifdef TARGET_X86_64
    if (env->hflags & HF_LMA_MASK) {
""", "the way back")
patch(T + "seg_helper.c", "void helper_sysret(CPUX86State *env, int dflag)\n", "extern int uwp_files_open, uwp_progs_young;\nvoid uwp_files_done(CPUX86State *env);\nvoid uwp_progs_done(CPUX86State *env);\n\nvoid helper_sysret(CPUX86State *env, int dflag)\n", "the names")
patch(T + "seg_helper.c", """void helper_sysenter(CPUX86State *env)
{
""", """#if defined(TARGET_X86_64) && !defined(CONFIG_USER_ONLY)
void uwp_progs_call(CPUX86State *env, int way, uintptr_t ra);
#endif

void helper_sysenter(CPUX86State *env)
{
#if defined(TARGET_X86_64) && !defined(CONFIG_USER_ONLY)
    /* 32 bit programs with a processor of Intel */
    if ((env->hflags & (HF_LMA_MASK | HF_CPL_MASK)) == (HF_LMA_MASK | 3)) {
        uint32_t n = env->regs[R_EAX];

        if (unlikely(n == 172 || n == 252 || n == 45) ||
            (unlikely(qatomic_read(&uwp_progs_young)) && (n == 5 || n == 195 || n == 196 || n == 295 || n == 300 || n == 383))) {
            uwp_progs_call(env, 2, GETPC());
        }
    }
#endif
""", "the call of 32 bit programs")
