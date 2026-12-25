/* The drawing part for Direct3D 9 programs in Linux, see proto.h.  It runs in a thread of its own with a Direct3D 11 device of its own. */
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
    uint32_t *stream;           /* behind this structure */
    uint8_t *data;              /* data of the last command, lines without gaps */
} X3DBlock;

/* 1 if the graphics card can do it. Starts the thread at the first call. */
int x3dh_start(void);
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
    void *shared;               /* handle of a texture of Direct3D 11 */
    uint32_t serial;            /* another number: another texture behind the handle */
    uint32_t picture;           /* counts the pictures */
    int w, h;                   /* its size */
    float u0, v0, u1, v1;       /* the part of it to show */
    int x0, y0, x1, y1;         /* where on the screen of Linux */
    int full;                   /* covers everything: no key colour needed */
    uint32_t key;
} X3DPicture;
int x3dh_pictures(X3DPicture *p, int most);
/* Called by the drawing thread when there is something new to show */
extern void (*x3dh_ready)(void);
extern void (*x3dh_say)(const char *text);

#ifdef __cplusplus
}
#endif
#endif
