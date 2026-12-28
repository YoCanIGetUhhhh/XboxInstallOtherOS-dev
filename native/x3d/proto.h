/* What the Direct3D 9 library inside Linux (guest/d3d9.cpp) tells the app (host/).
   The library writes commands into a piece of its own memory. The instruction CPUID with a number of our own hands the piece over: the
   engine sees the instruction, copies the memory and goes on. No driver and nothing else of Linux is needed for that. */
#ifndef X3D_PROTO_H
#define X3D_PROTO_H
#include <stdint.h>

#define X3D_LEAF     0x58334439u    /* CPUID: eax = this, ecx = one of the calls below, edx = address of struct X3DCall */
#define X3D_ANSWER   0x39443358u    /* the answer to X3D_HELLO */
#define X3D_VERSION  1

enum {                      /* calls */
    X3D_HELLO,              /* result: [0] X3D_ANSWER, [1] version, [2] a number for a new device (not if id is 1: then it is only a question) */
    X3D_SUBMIT,             /* commands; result: [0] pictures that wait, [1] pieces that wait */
    X3D_READ,               /* the answer to X3D_C_READ number id: into data (row bytes per line, pitch, rows, slices); result: [0] 1 done, 0 not yet */
    X3D_QUERY,              /* the answer to X3D_C_QUERY_END number id; result: [0] 1 done, 0 not yet, [1], [2] the number */
    X3D_STATE,              /* result: [0] pictures that wait, [1] pieces that wait */
    X3D_FILE,               /* a file for Linux: id its number (X3D_F_...), row where to begin, rows how many bytes at most, data where to; result: [0] the size of the file (0: there is none), [1] bytes that were copied */
    X3D_NOTE,               /* a line for the log of the app: row bytes of text at data */
    X3D_OWN,                /* the next time that Wine opens its own d3d9.dll it really gets that one, see native/uwp_files.c */
};

typedef struct X3DCall {    /* the same in 32 and 64 bit programs */
    uint32_t device, words; /* words of 32 bits in the stream */
    uint64_t stream;
    uint64_t data;          /* data for the last command of the stream (X3D_FAR), or where an answer goes */
    uint32_t row, rows, slices, pitch, slice_pitch, id;
    uint32_t result[4];
} X3DCall;

/* A command is a word: number | words that follow << 8.  X3D_FAR as size: the data of this last command is at X3DCall.data. */
enum {
    X3D_C_NOP,
    X3D_C_RS,               /* state, value */
    X3D_C_SS,               /* sampler, type, value */
    X3D_C_TSS,              /* stage, type, value */
    X3D_C_TEXTURE,          /* sampler, handle */
    X3D_C_STREAM,           /* number, handle, offset, stride */
    X3D_C_FREQ,             /* number, value */
    X3D_C_INDICES,          /* handle */
    X3D_C_DECL,             /* handle */
    X3D_C_VS,               /* handle */
    X3D_C_PS,               /* handle */
    X3D_C_VSF, X3D_C_VSI, X3D_C_VSB, X3D_C_PSF, X3D_C_PSI, X3D_C_PSB,      /* first, values */
    X3D_C_TRANSFORM,        /* number (0 view, 1 projection, 2..9 texture, 10.. world), 16 floats */
    X3D_C_LIGHT,            /* index, D3DLIGHT9 */
    X3D_C_LIGHT_ON,         /* index, on */
    X3D_C_MATERIAL,         /* D3DMATERIAL9 */
    X3D_C_CLIP,             /* index, 4 floats */
    X3D_C_VIEWPORT,         /* D3DVIEWPORT9 */
    X3D_C_SCISSOR,          /* RECT */
    X3D_C_RT,               /* number, handle, part (level + face * 16) */
    X3D_C_DS,               /* handle, part */
    X3D_C_CLEAR,            /* flags, colour, z, stencil, RECTs */
    X3D_C_DRAW,             /* type, start, count */
    X3D_C_DRAW_INDEXED,     /* type, base, min, vertices, start, count */
    X3D_C_DRAW_UP,          /* type, count, stride, bytes of vertices, bytes of indices, size of an index (0: none), min; vertices, indices */
    X3D_C_NEW_TEXTURE,      /* handle, kind (0 2D, 1 cube, 2 volume, 3 surface), width, height, depth, levels, usage, format, samples */
    X3D_C_NEW_BUFFER,       /* handle, kind (0 vertices, 1 indices), bytes, usage, size of an index */
    X3D_C_NEW_DECL,         /* handle, D3DVERTEXELEMENT9s without the end */
    X3D_C_NEW_SHADER,       /* handle, kind (0 vertex, 1 pixel), words of the program */
    X3D_C_NEW_QUERY,        /* handle, type */
    X3D_C_FREE,             /* handle */
    X3D_C_LOD,              /* handle, the largest level that may be used */
    X3D_C_PUT_TEXTURE,      /* handle, part, x, y, z, width, height, depth, bytes per line; lines without gaps */
    X3D_C_PUT_BUFFER,       /* handle, offset, bytes, 1: the rest of the buffer is not needed any more; data */
    X3D_C_STRETCH,          /* handle, part, RECT, handle, part, RECT, filter */
    X3D_C_FILL,             /* handle, part, RECT, colour */
    X3D_C_MIPS,             /* handle */
    X3D_C_QUERY_BEGIN, X3D_C_QUERY_END,     /* handle, number of the question */
    X3D_C_PRESENT,          /* handle, RECT of the picture, RECT on the screen, flags (1 shown, 2 full screen), interval, key colour */
    X3D_C_READ,             /* handle, part, x, y, z, width, height, depth, number of the question */
    X3D_C_RESET,            /* the device is as new, but its objects stay */
    X3D_C_END,              /* the device goes away with everything */
    X3D_C_COUNT
};
enum { X3D_F_D3D9_64 = 1, X3D_F_D3D9_32 = 2 };
#define X3D_FAR      0xffffffu
#define X3D_KEY      0x00f8047cu    /* the window is filled with this colour, and the app puts the picture where it sees it */
#define X3D_SHOWN    1u
#define X3D_FULL     2u
#endif
