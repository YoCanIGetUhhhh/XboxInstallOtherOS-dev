/* Windows programs that draw straight with the graphics card of the console, see ui/uwp-x3d.c */
#ifndef UWP_X3D_H
#define UWP_X3D_H
int uwp_x3d_count(void);
void uwp_x3d_line(void);
void uwp_x3d_over(egl_fb *out, egl_fb *desk, bool flip);
int uwp_x3d_work(bool *news);
void gpu_thread_x3d(int ms);        /* any thread: there is work for the graphics thread, after this time (-1: no) */
void egl_x3d_step(void);            /* ui/egl-headless.c: this work */
#endif
