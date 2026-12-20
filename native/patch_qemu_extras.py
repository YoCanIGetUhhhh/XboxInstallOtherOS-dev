"""Build #49 engine extras, applied to qemu-src after the other patches:
   1. Shader cache: ANGLE's compiled shaders/programs are kept in files (EGL_ANDROID_blob_cache), so the slow
      translation to Direct3D happens once instead of on every Linux start. Folder comes from UWP_SHADER_CACHE.
   2. CPU pinning: each emulated CPU thread can be kept on its own Xbox core (UWP_PIN_CPUS=1, see uwp_jit.c)."""
import sys

def patch(path, old, new, what):
    s = open(path).read()
    if s.count(old) != 1:
        raise SystemExit("patch_qemu_extras: could not find %s in %s (found %d)" % (what, path, s.count(old)))
    open(path, "w").write(s.replace(old, new, 1))
    print("patch_qemu_extras: %s OK" % what)

BLOB = r'''
/* ---- UWP: shader cache (EGL_ANDROID_blob_cache) --------------------------------------------------------
   ANGLE hands us compiled shaders/programs as key -> value blobs; we keep each in one small file. */
static char uwp_bc_dir[512];
static volatile long uwp_bc_hits, uwp_bc_misses, uwp_bc_stores, uwp_bc_tmp;

static unsigned long long uwp_bc_hash(const void *key, ptrdiff_t n)
{
    const unsigned char *p = key;
    unsigned long long h = 1469598103934665603ULL;
    for (ptrdiff_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

static void uwp_bc_path(char *out, size_t cap, const void *key, ptrdiff_t n)
{
    snprintf(out, cap, "%s/%016llx_%lld.bin", uwp_bc_dir, uwp_bc_hash(key, n), (long long)n);
}

static void uwp_bc_set(const void *key, ptrdiff_t ks, const void *val, ptrdiff_t vs)
{
    char p[640], t[680];
    long long k64 = ks, v64 = vs;
    FILE *f;
    if (ks <= 0 || vs <= 0) return;
    uwp_bc_path(p, sizeof p, key, ks);
    snprintf(t, sizeof t, "%s.tmp%ld", p, __sync_add_and_fetch(&uwp_bc_tmp, 1));
    f = fopen(t, "wb");
    if (!f) return;
    if (fwrite(&k64, 8, 1, f) != 1 || fwrite(key, 1, ks, f) != (size_t)ks ||
        fwrite(&v64, 8, 1, f) != 1 || fwrite(val, 1, vs, f) != (size_t)vs) {
        fclose(f); remove(t); return;
    }
    fclose(f);
    remove(p);
    if (rename(t, p) != 0) { remove(t); return; }
    long n = __sync_add_and_fetch(&uwp_bc_stores, 1);
    if (n == 1 || n % 100 == 0) fprintf(stderr, "egl: shader cache: %ld new shaders saved this run\n", n);
}

static ptrdiff_t uwp_bc_get(const void *key, ptrdiff_t ks, void *val, ptrdiff_t vs)
{
    char p[640];
    long long k64 = 0, v64 = 0;
    unsigned char *kb;
    FILE *f;
    if (ks <= 0) return 0;
    uwp_bc_path(p, sizeof p, key, ks);
    f = fopen(p, "rb");
    if (!f) { __sync_add_and_fetch(&uwp_bc_misses, 1); return 0; }
    kb = malloc(ks);
    if (!kb || fread(&k64, 8, 1, f) != 1 || k64 != ks || fread(kb, 1, ks, f) != (size_t)ks ||
        memcmp(kb, key, ks) != 0 || fread(&v64, 8, 1, f) != 1 || v64 <= 0) {
        free(kb); fclose(f); __sync_add_and_fetch(&uwp_bc_misses, 1); return 0;
    }
    free(kb);
    if (val && vs >= v64) {
        if (fread(val, 1, v64, f) != (size_t)v64) { fclose(f); return 0; }
        long n = __sync_add_and_fetch(&uwp_bc_hits, 1);
        if (n == 1 || n % 100 == 0) fprintf(stderr, "egl: shader cache: %ld shaders reused this run\n", n);
    }
    fclose(f);
    return (ptrdiff_t)v64;
}

int uwp_env(const char *name, char *out, int cap);
static void uwp_egl_blob_cache(EGLDisplay d)
{
    static char dirbuf[512];
    const char *dir = uwp_env("UWP_SHADER_CACHE", dirbuf, sizeof dirbuf) ? dirbuf : NULL;
    const char *ext;
    void (*setfuncs)(EGLDisplay, void *, void *);
    if (!dir || !*dir) { fprintf(stderr, "egl: shader cache off\n"); return; }
    ext = eglQueryString(d, EGL_EXTENSIONS);
    if (!ext || !strstr(ext, "EGL_ANDROID_blob_cache")) {
        fprintf(stderr, "egl: shader cache not supported by this ANGLE\n");
        return;
    }
    setfuncs = (void (*)(EGLDisplay, void *, void *))eglGetProcAddress("eglSetBlobCacheFuncsANDROID");
    if (!setfuncs) { fprintf(stderr, "egl: shader cache: eglSetBlobCacheFuncsANDROID missing\n"); return; }
    snprintf(uwp_bc_dir, sizeof uwp_bc_dir, "%s", dir);
    setfuncs(d, (void *)uwp_bc_set, (void *)uwp_bc_get);
    fprintf(stderr, "egl: shader cache on (%s)\n", dir);
}

static int qemu_egl_init_dpy('''

patch("qemu-src/ui/egl-helpers.c", "\nstatic int qemu_egl_init_dpy(", BLOB, "shader cache functions")
patch("qemu-src/ui/egl-helpers.c",
      '''        error_report("egl: eglInitialize failed: %s", qemu_egl_get_error_string());
        return -1;
    }
''',
      '''        error_report("egl: eglInitialize failed: %s", qemu_egl_get_error_string());
        return -1;
    }
    uwp_egl_blob_cache(qemu_egl_display);
''', "shader cache hook after eglInitialize")

patch("qemu-src/accel/tcg/tcg-accel-ops-mttcg.c",
      "static void *mttcg_cpu_thread_fn(void *arg)\n{",
      "void uwp_pin_vcpu(int index);\nstatic void *mttcg_cpu_thread_fn(void *arg)\n{", "pinning declaration")
patch("qemu-src/accel/tcg/tcg-accel-ops-mttcg.c",
      "    rcu_register_thread();\n    force_rcu.notifier.notify = mttcg_force_rcu;",
      "    rcu_register_thread();\n    uwp_pin_vcpu(cpu->cpu_index);\n    force_rcu.notifier.notify = mttcg_force_rcu;", "pinning call in the vCPU thread")

# 3. util/oslib-win32.c uses mingw's __try1/__except1, an inline-asm block with a fixed label (.l_endw). The PGO
#    rebuild may copy that block (tail duplication), which defines the label twice and fails the build. Move it
#    into its own small function that the optimiser is told not to copy or inline.
patch("qemu-src/util/oslib-win32.c",
      '''    __try1(win32_close_exception_handler) {
        /*
         * close() returns EBADF since we PROTECT_FROM_CLOSE the underlying
         * handle, but the FD is actually freed
         */
        if (close(fd) < 0 && errno != EBADF) {
            return -1;
        }
    }
    __except1 {
    }
''',
      '''    if (uwp_protected_close(fd) < 0) {
        return -1;
    }
''', "protected close moved out (PGO-safe)")
patch("qemu-src/util/oslib-win32.c",
      "\nint qemu_close_socket_osfhandle(int fd)\n",
      '''
static int __attribute__((noinline, noclone, optimize("no-tracer", "no-unroll-loops", "no-peel-loops", "no-reorder-blocks-and-partition")))
uwp_protected_close(int fd)
{
    int r = 0;
    __try1(win32_close_exception_handler) {
        /* close() returns EBADF since we PROTECT_FROM_CLOSE the underlying handle, but the FD is actually freed */
        if (close(fd) < 0 && errno != EBADF) {
            r = -1;
        }
    }
    __except1 {
    }
    return r;
}

int qemu_close_socket_osfhandle(int fd)
''', "protected close helper")
