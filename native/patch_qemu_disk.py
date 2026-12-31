"""Disk files on Windows, applied to qemu-src after patch_qemu_extras.py (all engines).

- Space that Linux gives back (fstrim, deleted files, mkfs) is free on the Xbox again.  The disk files are sparse, and
  FSCTL_SET_ZERO_DATA takes a part out of such a file.  A disk from an old version, which has its full size, becomes sparse
  when it is opened.  Needs discard=unmap on the drive.
- "Write zeros" (mkfs and ext4 do that for a few hundred MB) goes the same way, so it takes no space either.
- When the storage of the app is full, the virtual machine pauses (that is what QEMU does with ENOSPC) and can go on when
  there is space again.  Before, Linux got a write error and made its disk read-only.  Windows takes writes to a sparse
  file into its cache even if there is no space for them and loses them later, so the free space is counted here: the last
  64 MB are never used.
- One call of Windows for one request.  Linux reads into pages that lie anywhere in its memory, and each of these pieces of
  4 KB was a call of its own.  And they all went by a handle that does one thing at a time, so a flush or a slow read held
  up everything else.  See raw_co_rw().
"""

def patch(path, old, new, what):
    s = open(path).read()
    if s.count(old) != 1:
        raise SystemExit("patch_qemu_disk: could not find %s in %s (found %d)" % (what, path, s.count(old)))
    open(path, "w").write(s.replace(old, new, 1))
    print("patch_qemu_disk: %s OK" % what)

p = "qemu-src/block/file-win32.c"
patch(p, """    case QEMU_AIO_WRITE:
        count = handle_aiocb_rw(aiocb);
        if (count == aiocb->aio_nbytes) {
            ret = 0;
        } else {
            ret = -EINVAL;
        }
        break;
""", """    case QEMU_AIO_WRITE:
        if (!raw_room(aiocb->bs, aiocb->aio_offset, aiocb->aio_nbytes)) {
            ret = -ENOSPC;
            break;
        }
        count = handle_aiocb_rw(aiocb);
        raw_wrote(aiocb->bs, aiocb->aio_offset, aiocb->aio_nbytes);
        if (count == aiocb->aio_nbytes) {
            ret = 0;
        } else {
            DWORD e = GetLastError();

            ret = e == ERROR_DISK_FULL || e == ERROR_HANDLE_DISK_FULL ? -ENOSPC : -EIO;
        }
        break;
""", "a full storage")
patch(p, """    case QEMU_AIO_FLUSH:
        if (!FlushFileBuffers(aiocb->hfile)) {
            return -EIO;
        }
        break;
""", """    case QEMU_AIO_FLUSH: {
        int64_t start = get_clock();

        if (!FlushFileBuffers(aiocb->hfile)) {
            DWORD e = GetLastError();

            ret = e == ERROR_DISK_FULL || e == ERROR_HANDLE_DISK_FULL ? -ENOSPC : -EIO;
        } else {
            raw_flushed(aiocb->bs);
        }
        raw_count(2, 0, true, start);
        break;
    }
""", "flush")
patch(p, """static int aio_worker(void *arg)
{
    RawWin32AIOData *aiocb = arg;
""", """/* What the disks did since the last line in the log: reads, writes, flushes */
static struct {
    unsigned n, waited, longest;        /* us */
    uint64_t bytes, us;
} raw_did[3];

static void raw_count(int what, int64_t bytes, bool waited, int64_t start)
{
    int64_t us = (get_clock() - start) / 1000;

    qatomic_inc(&raw_did[what].n);
    qatomic_add(&raw_did[what].bytes, bytes);
    if (waited) {
        qatomic_inc(&raw_did[what].waited);
        qatomic_add(&raw_did[what].us, us);
        if (us > qatomic_read(&raw_did[what].longest)) {
            qatomic_set(&raw_did[what].longest, us);
        }
    }
}

#define RAW_ROOM_KEEP (64 * MiB)

/* A sparse file grows in pieces of 64 KB. */
static int64_t raw_cost(int64_t offset, int64_t bytes)
{
    return QEMU_ALIGN_UP(offset + bytes, 64 * KiB) - QEMU_ALIGN_DOWN(offset, 64 * KiB);
}

/*
 * UWP: is there room for this write?  Writes to a sparse file are accepted by the cache of Windows even if the storage is
 * full.  s->room is what may be written before somebody looks at the free space again, s->writing what other threads are
 * writing at the moment.
 */
static bool raw_room(BlockDriverState *bs, int64_t offset, int64_t bytes)
{
    BDRVRawState *s = bs->opaque;
    bool ok = true;
    int64_t others;

    if (!s->sparse) {
        return true;
    }
    bytes = raw_cost(offset, bytes);
    others = qatomic_fetch_add(&s->writing, bytes);
    if (qatomic_fetch_sub(&s->room, bytes) >= bytes) {
        return true;
    }
    qemu_mutex_lock(&s->room_lock);
    if (qatomic_read(&s->room) < bytes) {
        ULARGE_INTEGER avail;
        int64_t left = INT64_MAX;

        for (int i = 0; i < 2; i++) {
            if (!GetDiskFreeSpaceExW(s->dir, &avail, NULL, NULL)) {
                left = INT64_MAX;
                break;
            }
            /* what is in the cache of Windows or on its way has no place yet */
            left = MIN(avail.QuadPart, INT64_MAX) - (i ? 0 : s->unflushed) - others;
            if (left > 1 * GiB) {
                break;
            }
            if (!i) {
                FlushFileBuffers(s->hfile);
                s->unflushed = 0;
            }
        }
        if (left < RAW_ROOM_KEEP + bytes) {
            ok = false;
        } else {
            int64_t give = MIN(MAX(left - RAW_ROOM_KEEP, 16 * MiB), 256 * MiB) + bytes;

            s->unflushed += give;
            qatomic_set(&s->room, give - bytes);
        }
    }
    qemu_mutex_unlock(&s->room_lock);
    if (!ok) {
        qatomic_sub(&s->writing, bytes);
    }
    return ok;
}

static void raw_wrote(BlockDriverState *bs, int64_t offset, int64_t bytes)
{
    BDRVRawState *s = bs->opaque;

    if (s->sparse) {
        qatomic_sub(&s->writing, raw_cost(offset, bytes));
    }
}

static void raw_flushed(BlockDriverState *bs)
{
    BDRVRawState *s = bs->opaque;

    if (s->sparse) {
        qemu_mutex_lock(&s->room_lock);
        s->unflushed = MAX(qatomic_read(&s->room), 0);
        qemu_mutex_unlock(&s->room_lock);
    }
}

static int aio_worker(void *arg)
{
    RawWin32AIOData *aiocb = arg;
""", "counting the free space")
patch(p, """BlockDriver bdrv_file = {
""", """/* UWP: takes a part out of a sparse file, see native/patch_qemu_disk.py */
typedef struct RawWin32Zero {
    HANDLE hfile;
    int64_t offset, bytes;
} RawWin32Zero;

static int raw_zero_worker(void *opaque)
{
    RawWin32Zero *z = opaque;
    FILE_ZERO_DATA_INFORMATION info;
    DWORD n = 0;

    info.FileOffset.QuadPart = z->offset;
    info.BeyondFinalZero.QuadPart = z->offset + z->bytes;
    if (DeviceIoControl(z->hfile, FSCTL_SET_ZERO_DATA, &info, sizeof(info), NULL, 0, &n, NULL)) {
        return 0;
    }
    switch (GetLastError()) {
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL:
        return -ENOSPC;
    default:
        return -ENOTSUP;
    }
}

static int coroutine_fn raw_co_zero(BlockDriverState *bs, int64_t offset, int64_t bytes)
{
    BDRVRawState *s = bs->opaque;
    RawWin32Zero z = { .hfile = s->hfile, .offset = offset, .bytes = bytes };

    return s->sparse ? thread_pool_submit_co(raw_zero_worker, &z) : -ENOTSUP;
}

static int coroutine_fn raw_co_pdiscard(BlockDriverState *bs, int64_t offset, int64_t bytes)
{
    return raw_co_zero(bs, offset, bytes);
}

static int coroutine_fn raw_co_pwrite_zeroes(BlockDriverState *bs, int64_t offset, int64_t bytes,
                                             BdrvRequestFlags flags)
{
    return raw_co_zero(bs, offset, bytes);
}

BlockDriver bdrv_file = {
""", "functions")
patch(p, """    .bdrv_aio_flush     = raw_aio_flush,

    .bdrv_co_truncate   = raw_co_truncate,
    .bdrv_co_getlength  = raw_co_getlength,
    .bdrv_co_get_allocated_file_size
                        = raw_co_get_allocated_file_size,

    .create_opts        = &raw_create_opts,
""", """    .bdrv_aio_flush     = raw_aio_flush,
    .bdrv_co_pdiscard   = raw_co_pdiscard,
    .bdrv_co_pwrite_zeroes = raw_co_pwrite_zeroes,

    .bdrv_co_truncate   = raw_co_truncate,
    .bdrv_co_getlength  = raw_co_getlength,
    .bdrv_co_get_allocated_file_size
                        = raw_co_get_allocated_file_size,

    .create_opts        = &raw_create_opts,
""", "table")
patch(p, """    QEMUWin32AIOState *aio;
} BDRVRawState;
""", """    QEMUWin32AIOState *aio;
    /* UWP: see raw_room() */
    bool sparse;
    QemuMutex room_lock;
    int64_t room, writing, unflushed;
    wchar_t *dir;
} BDRVRawState;
""", "field")
patch(p, """    if (use_aio) {
        s->aio = win32_aio_init();
        if (s->aio == NULL) {
            CloseHandle(s->hfile);
            error_setg(errp, "Could not initialize AIO");
""", """    if (!use_aio && (flags & BDRV_O_RDWR) && (flags & BDRV_O_UNMAP)) {
        DWORD n = 0;

        s->sparse = DeviceIoControl(s->hfile, FSCTL_SET_SPARSE, NULL, 0, NULL, 0, &n, NULL);
        if (s->sparse) {
            g_autofree char *dir = g_path_get_dirname(filename);

            bs->supported_zero_flags = BDRV_REQ_MAY_UNMAP | BDRV_REQ_NO_FALLBACK;
            s->dir = g_utf8_to_utf16(dir, -1, NULL, NULL, NULL);
            qemu_mutex_init(&s->room_lock);
        }
        info_report("disk file %s: space that Linux frees goes back to the Xbox: %s", filename,
                    s->sparse ? "yes" : "no");
    }

    if (use_aio) {
        s->aio = win32_aio_init();
        if (s->aio == NULL) {
            CloseHandle(s->hfile);
            error_setg(errp, "Could not initialize AIO");
""", "sparse")
patch(p, """    CloseHandle(s->hfile);
    if (bs->open_flags & BDRV_O_TEMPORARY) {
        unlink(bs->filename);
    }
""", """    CloseHandle(s->hfile);
    if (s->sparse) {
        qemu_mutex_destroy(&s->room_lock);
        g_free(s->dir);
    }
    if (bs->open_flags & BDRV_O_TEMPORARY) {
        unlink(bs->filename);
    }
""", "close")
patch(p, """#include "qemu/iov.h"
#include "qobject/qdict.h"
""", """#include "qemu/iov.h"
#include "qemu/error-report.h"
#include "qemu/memalign.h"
#include "qemu/timer.h"
#include "qemu/units.h"
#include "qobject/qdict.h"
""", "header")

# ---- one call for one request
patch(p, """/* UWP: takes a part out of a sparse file, see native/patch_qemu_disk.py */
""", """/*
 * UWP: reads and writes.  A request goes through a buffer in one piece, by a handle for overlapped work.  What is in the cache of
 * Windows is there at once, without another thread; for the rest a thread of the pool waits, and the next requests can already
 * be on their way.
 */
#define RAW_PIECE   (256 * KiB)
#define RAW_SPARE   8

typedef struct RawWork {
    OVERLAPPED ov;
    HANDLE h, event;
    DWORD done, error;
    uint8_t *data;
} RawWork;

static RawWork *raw_spare[RAW_SPARE];

/* Once a minute, from the thread that writes the times into the log */
void uwp_disk_line(void);
void uwp_disk_line(void)
{
    static const char *const name[3] = { "reads", "writes", "flushes" };
    char text[400] = "";
    int pos = 0;

    for (int i = 0; i < 3; i++) {
        unsigned n = qatomic_xchg(&raw_did[i].n, 0), waited = qatomic_xchg(&raw_did[i].waited, 0);
        unsigned longest = qatomic_xchg(&raw_did[i].longest, 0);
        uint64_t bytes = qatomic_xchg(&raw_did[i].bytes, 0), us = qatomic_xchg(&raw_did[i].us, 0);

        if (!n) {
            continue;
        }
        pos += snprintf(text + pos, sizeof(text) - pos, "%s%u %s", pos ? "; " : "", n, name[i]);
        if (i < 2) {
            pos += snprintf(text + pos, sizeof(text) - pos, " with %.1f MB, %u at once", bytes / 1048576.0, n - waited);
        }
        if (waited) {
            pos += snprintf(text + pos, sizeof(text) - pos, ", %s%.2f ms each, longest %.0f ms", i < 2 ? "the others " : "",
                            us / 1000.0 / waited, longest / 1000.0);
        }
    }
    if (pos) {
        fprintf(stderr, "disk: %s\\n", text);
    }
}

static RawWork *raw_work_get(void)
{
    RawWork *w;

    for (int i = 0; i < RAW_SPARE; i++) {
        if (qatomic_read(&raw_spare[i]) && (w = qatomic_xchg(&raw_spare[i], NULL))) {
            return w;
        }
    }
    w = g_new0(RawWork, 1);
    w->event = CreateEvent(NULL, TRUE, FALSE, NULL);
    w->data = qemu_memalign(4096, RAW_PIECE);
    return w;
}

static void raw_work_put(RawWork *w)
{
    for (int i = 0; i < RAW_SPARE; i++) {
        if (!qatomic_cmpxchg(&raw_spare[i], NULL, w)) {
            return;
        }
    }
    CloseHandle(w->event);
    qemu_vfree(w->data);
    g_free(w);
}

static int raw_wait_worker(void *opaque)
{
    RawWork *w = opaque;

    w->error = GetOverlappedResult(w->h, &w->ov, &w->done, TRUE) ? 0 : GetLastError();
    return 0;
}

/* w->done and w->error say what has happened.  True if it had to wait. */
static bool coroutine_fn raw_co_piece(RawWork *w, void *p, DWORD len, int64_t at, bool write)
{
    memset(&w->ov, 0, sizeof(w->ov));
    w->ov.hEvent = w->event;
    w->ov.Offset = at;
    w->ov.OffsetHigh = at >> 32;
    w->done = 0;
    w->error = 0;
    if (write ? WriteFile(w->h, p, len, NULL, &w->ov) : ReadFile(w->h, p, len, NULL, &w->ov)) {
        raw_wait_worker(w);
        return false;
    }
    w->error = GetLastError();
    if (w->error != ERROR_IO_PENDING) {
        return false;
    }
    thread_pool_submit_co(raw_wait_worker, w);
    return true;
}

static int coroutine_fn raw_co_rw(BlockDriverState *bs, int64_t offset, int64_t bytes, QEMUIOVector *qiov, bool write)
{
    BDRVRawState *s = bs->opaque;
    const bool single = qiov->niov == 1;
    int64_t start = get_clock(), done = 0;
    bool waited = false;
    RawWork *w;
    int ret = 0;

    if (write && !raw_room(bs, offset, bytes)) {
        return -ENOSPC;
    }
    w = raw_work_get();
    w->h = s->hio;
    while (done < bytes) {
        DWORD n = MIN(bytes - done, single ? 16 * MiB : RAW_PIECE);
        void *p = single ? qiov->iov[0].iov_base + done : w->data;

        if (write && !single) {
            qemu_iovec_to_buf(qiov, done, p, n);
        }
        waited |= raw_co_piece(w, p, n, offset + done, write);
        if (!write && !single) {
            qemu_iovec_from_buf(qiov, done, p, w->done);
        }
        done += w->done;
        if (w->done == n) {
            continue;
        }
        if (write) {
            ret = w->error == ERROR_DISK_FULL || w->error == ERROR_HANDLE_DISK_FULL ? -ENOSPC : -EIO;
        } else if (w->error && w->error != ERROR_HANDLE_EOF) {
            ret = -EIO;
        } else {
            /* behind the end of the file */
            qemu_iovec_memset(qiov, done, 0, bytes - done);
        }
        break;
    }
    raw_work_put(w);
    if (write) {
        raw_wrote(bs, offset, bytes);
    }
    raw_count(write, bytes, waited, start);
    return ret;
}

static int coroutine_fn raw_co_preadv(BlockDriverState *bs, int64_t offset, int64_t bytes, QEMUIOVector *qiov,
                                      BdrvRequestFlags flags)
{
    return raw_co_rw(bs, offset, bytes, qiov, false);
}

static int coroutine_fn raw_co_pwritev(BlockDriverState *bs, int64_t offset, int64_t bytes, QEMUIOVector *qiov,
                                       BdrvRequestFlags flags)
{
    return raw_co_rw(bs, offset, bytes, qiov, true);
}

/* UWP: takes a part out of a sparse file, see native/patch_qemu_disk.py */
""", "one call for one request")
patch(p, """    .bdrv_aio_preadv    = raw_aio_preadv,
    .bdrv_aio_pwritev   = raw_aio_pwritev,
    .bdrv_aio_flush     = raw_aio_flush,
    .bdrv_co_pdiscard   = raw_co_pdiscard,
""", """    .bdrv_co_preadv     = raw_co_preadv,
    .bdrv_co_pwritev    = raw_co_pwritev,
    .bdrv_aio_flush     = raw_aio_flush,
    .bdrv_co_pdiscard   = raw_co_pdiscard,
""", "one call for one request, table")
patch(p, """typedef struct BDRVRawState {
    HANDLE hfile;
""", """typedef struct BDRVRawState {
    HANDLE hfile;
    HANDLE hio;             /* UWP: for reads and writes, see raw_co_rw() */
""", "one call for one request, field")
patch(p, """typedef struct BDRVRawReopenState {
    HANDLE hfile;
""", """typedef struct BDRVRawReopenState {
    HANDLE hfile, hio;
""", "one call for one request, field 2")
patch(p, """    if (!use_aio && (flags & BDRV_O_RDWR) && (flags & BDRV_O_UNMAP)) {
        DWORD n = 0;
""", """    s->hio = use_aio ? INVALID_HANDLE_VALUE : CreateFile(filename, access_flags, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                                         OPEN_EXISTING, overlapped | FILE_FLAG_OVERLAPPED, NULL);
    if (s->hio == INVALID_HANDLE_VALUE) {
        error_setg_win32(errp, use_aio ? ERROR_NOT_SUPPORTED : GetLastError(), "Could not open '%s' for overlapped work", filename);
        CloseHandle(s->hfile);
        ret = -EINVAL;
        goto fail;
    }

    if (!use_aio && (flags & BDRV_O_RDWR) && (flags & BDRV_O_UNMAP)) {
        DWORD n = 0;
""", "one call for one request, open")
patch(p, """    CloseHandle(s->hfile);
    if (s->sparse) {
""", """    CloseHandle(s->hfile);
    CloseHandle(s->hio);
    if (s->sparse) {
""", "one call for one request, close")
patch(p, """    if (s->aio) {
        ret = win32_aio_attach(s->aio, rs->hfile);
""", """    rs->hio = CreateFile(state->bs->filename, access_flags, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                         OPEN_EXISTING, overlapped | FILE_FLAG_OVERLAPPED, NULL);
    if (rs->hio == INVALID_HANDLE_VALUE) {
        error_setg_win32(errp, GetLastError(), "Could not reopen '%s' for overlapped work", state->bs->filename);
        CloseHandle(rs->hfile);
        ret = -EINVAL;
        goto fail;
    }

    if (s->aio) {
        ret = win32_aio_attach(s->aio, rs->hfile);
""", "one call for one request, open again")
patch(p, """    CloseHandle(s->hfile);
    s->hfile = rs->hfile;
""", """    CloseHandle(s->hfile);
    s->hfile = rs->hfile;
    CloseHandle(s->hio);
    s->hio = rs->hio;
""", "one call for one request, opened again")
patch(p, """        CloseHandle(rs->hfile);
    }

    g_free(rs);
""", """        CloseHandle(rs->hfile);
        CloseHandle(rs->hio);
    }

    g_free(rs);
""", "one call for one request, not opened again")
