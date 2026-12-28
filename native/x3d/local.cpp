/* Both halves in one library: to test the drawing part without the virtual machine */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "proto.h"
#include "host.h"
extern "C" void x3d_local(unsigned fn, X3DCall *c)
{
    switch (fn) {
    case X3D_HELLO: c->result[0] = x3dh_start(NULL) ? X3D_ANSWER : 0; c->result[1] = X3D_VERSION; if (!c->id) c->result[2] = x3dh_new_device(); break;
    case X3D_SUBMIT: {
        uint32_t size = c->data ? c->row * c->rows * c->slices : 0; X3DBlock *b = x3dh_block(c->device, c->words, size); if (!b) break; memcpy(b->stream, (void *)(uintptr_t)c->stream, c->words * 4);
        uint8_t *o = b->data; const char *s = (const char *)(uintptr_t)c->data; if (size) for (unsigned z = 0; z < c->slices; z++) for (unsigned y = 0; y < c->rows; y++, o += c->row) memcpy(o, s + (size_t)z * c->slice_pitch + (size_t)y * c->pitch, c->row);
        x3dh_push(b); x3dh_waiting(c->device, &c->result[0], &c->result[1]); break; }
    case X3D_READ: { uint32_t row, lines; const uint8_t *p = x3dh_read(c->device, c->id, &row, &lines); c->result[0] = p != NULL; if (!p) break; if (row == c->row) for (unsigned z = 0, k = 0; z < c->slices; z++) for (unsigned y = 0; y < c->rows && k < lines; y++, k++) memcpy((char *)(uintptr_t)c->data + (size_t)z * c->slice_pitch + (size_t)y * c->pitch, p + k * row, row); x3dh_read_done(c->device, c->id); break; }
    case X3D_QUERY: { uint64_t v = 0; c->result[0] = x3dh_query(c->device, c->id, &v); c->result[1] = (uint32_t)v; c->result[2] = v >> 32; break; }
    case X3D_STATE: x3dh_waiting(c->device, &c->result[0], &c->result[1]); break;
    }
}
