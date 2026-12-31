/* The drawing part for Direct3D 9 programs in Linux, see proto.h.  It draws with the Direct3D 11 device of the graphics library, in the same thread. */
#ifndef X3D_HOST_H
#define X3D_HOST_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct X3DBlock {       /* a piece of the stream, copied out of the memory of Linux */
    struct X3DBlock *next;
    uint32_t device, words, data_size, pictures;
    uint32_t own;               /* 1: not from the heap, so that nothing of it is left behind */
    uint32_t *stream;           /* behind this structure */
    uint8_t *data;              /* data of the last command, lines without gaps */
} X3DBlock;

/* 1 if the graphics card can do it. device: the ID3D11Device to draw with. Tests without the engine: NULL, then there is a thread with a device of its own. */
int x3dh_start(void *device);
uint32_t x3dh_new_device(void);
/* The caller fills stream and data and gives it back with x3dh_push(), or with x3dh_drop() if Linux took the memory away meanwhile. */
X3DBlock *x3dh_block(uint32_t device, uint32_t words, uint32_t data_size);
void x3dh_push(X3DBlock *b);
void x3dh_drop(X3DBlock *b);
/* Pictures and pieces that this device still has to draw */
void x3dh_waiting(uint32_t device, uint32_t *pictures, uint32_t *blocks);
/* An answer: NULL while it is not there. It stays until x3dh_read_done(). */
const uint8_t *x3dh_read(uint32_t device, uint32_t id, uint32_t *row, uint32_t *lines);
void x3dh_read_done(uint32_t device, uint32_t id);
int x3dh_query(uint32_t device, uint32_t id, uint64_t *value);

/* For the thread that shows the screen: the newest picture of each program. */
typedef struct X3DPicture {
    void *texture;              /* ID3D11Texture2D */
    uint32_t serial;            /* another number: another texture */
    uint32_t picture;           /* counts the pictures */
    int w, h;                   /* its size */
    float u0, v0, u1, v1;       /* the part of it to show */
    int x0, y0, x1, y1;         /* where on the screen of Linux */
    int full;                   /* covers everything: no key colour needed */
    uint32_t key;
} X3DPicture;
int x3dh_pictures(X3DPicture *p, int most);
/* All of it as a table, because the engine loads the library only when the first program asks for it */
#define X3D_MOST_WORDS (1u << 22)
#define X3D_MOST_DATA  (1u << 28)
#define X3D_NOTHING    0xffffffffu
#define X3D_MANY       401                  /* a program that hears of more than 400 pieces waits before it sends more */
#define X3D_MOST_WAITING (48u << 20)        /* and so it does if they have more bytes than this */
typedef struct X3DCounts {      /* since the beginning, for the log */
    uint32_t pictures, draws, pieces, reads, programs;
    uint64_t bytes;
    double ms, longest, programs_ms;        /* longest: since the last time that somebody asked */
    uint32_t textures, buffers, kept;       /* what there is now; kept: programs of the graphics card */
    int64_t texture_bytes, buffer_bytes;
    uint32_t way, way_ms;                   /* how many times and how long it waited until the graphics card had got the data */
#define X3D_PARTS 5
    float parts[X3D_PARTS];                 /* the longest piece, in ms: draws, new programs, new textures and buffers, their data, copies and pictures */
    uint32_t buffers_real;                  /* so many buffers of the graphics card hold them, see Share in host.cpp */
} X3DCounts;
typedef struct X3DHost {
    uint32_t size;
    int (*start)(void *device);
    int (*run)(int ms, int *something_new);                     /* in the thread of the graphics library: draws, returns when it wants to be called again (ms, -1: when there is something) */
    uint32_t (*new_device)(void);
    X3DBlock *(*block)(uint32_t device, uint32_t words, uint32_t data_size);
    void (*push)(X3DBlock *b);
    void (*drop)(X3DBlock *b);
    void (*waiting)(uint32_t device, uint32_t *pictures, uint32_t *blocks);
    const uint8_t *(*read)(uint32_t device, uint32_t id, uint32_t *row, uint32_t *lines);
    void (*read_done)(uint32_t device, uint32_t id);
    int (*query)(uint32_t device, uint32_t id, uint64_t *value);
    void (*alive)(uint32_t device, int64_t ms);                 /* a program has called, at this time of the clock of Linux */
    void (*forget)(uint32_t device);                            /* 0: all of them */
    int (*devices)(void);
    int (*pictures)(X3DPicture *p, int most, int64_t ms);       /* also forgets programs that have not called for a long time */
    void (*hooks)(void (*ready)(void), void (*say)(const char *text), int (*room)(uint32_t mb));
    const char *(*file)(uint32_t number, uint32_t *size);        /* the libraries for Linux, X3D_F_... */
    void (*counts)(X3DCounts *c);
    void (*tidy)(void);                                         /* no program is left: gives back what was kept for the next one. In the thread of the graphics library */
} X3DHost;
typedef const X3DHost *(*X3DTableFn)(void);                     /* the only export of x3d.dll: x3dh_table */
/* Tests: called when there is something new to show. Engine: call run() soon. */
extern void (*x3dh_ready)(void);
extern void (*x3dh_say)(const char *text);
/* Is there memory for so many MB more?  Can wait for it.  0: no, do without. */
extern int (*x3dh_room)(uint32_t mb);

#ifdef __cplusplus
}
#endif
#endif
