# Video decoding on the host's processor for virglrenderer: puts uwp_video.c in the place of virgl_video.c (VA-API).
# Usage: python patch_video.py <virgl-src> <folder with uwp_video.c, uwp_vdec.h, uwp_av1.h and uwp_colours.c.inc>
import re, shutil, sys
src, own = sys.argv[1], sys.argv[2]


def edit(path, *subs):
    p = src + "/" + path
    t = open(p, encoding="utf-8", errors="replace").read()
    for pattern, new, what in subs:
        t, n = re.subn(pattern, new, t, flags=re.S)
        if n != 1:
            sys.exit("PATCH FAILED: video, %s, %s: expected 1 match, found %d" % (path, what, n))
    open(p, "w", encoding="utf-8", newline="\n").write(t)


for f in ("uwp_video.c", "uwp_vdec.h", "uwp_av1.h", "uwp_colours.c.inc"):
    shutil.copy(own + "/" + f, src + "/src/vrend/" + f)
edit("meson.build",
     (r"  libva_dep = dependency\('libva'\)\n  libvadrm_dep = dependency\('libva-drm'\)\n", "", "libva"),
     (r"required: with_drm_renderers or get_option\('video'\)", "required: with_drm_renderers", "libdrm"))
edit("src/meson.build",
     (r"'vrend/virgl_video\.c'", "'vrend/uwp_video.c'", "source"),
     (r"\n  virgl_depends \+= \[libva_dep, libvadrm_dep\]", "", "dependencies"))

# ---- Pictures in memory, decoded in the background ----
edit("src/vrend/virgl_video.h",
     (r"(struct virgl_video_dma_buf_plane \{\n)",
      r"\1        const void *data;       /* the plane in memory, from uwp_video.c */\n        uint32_t w, h;          /* its size */\n        int values, bytes;      /* values for a dot, bytes for a value */\n", "plane"),
     (r"(\n#endif /\* VIRGL_VIDEO_H \*/)", r"""
/* uwp_video.c */
extern unsigned uwp_video_seen;         /* pictures of videos that Linux has looked at */
extern unsigned uwp_video_drawn;        /* and has drawn, since the last decoder was opened */
int64_t uwp_video_now(void);            /* in microseconds */
void uwp_video_open(struct virgl_video_codec *c, const void *data, size_t size);
struct virgl_video_buffer *uwp_video_goal(struct virgl_video_codec *c, struct virgl_video_buffer *target);
int uwp_video_end_frame(struct virgl_video_codec *c, struct virgl_video_buffer *target, struct virgl_video_buffer *goal);
const void *uwp_video_ctx(struct virgl_video_codec *c, struct virgl_video_buffer *b);           /* in vrend_video.c */
const struct virgl_video_codec *uwp_video_codec(const struct virgl_video_buffer *b);
bool uwp_video_full(const struct virgl_video_codec *c);
int uwp_video_colours(const struct virgl_video_buffer *b);                                      /* number of the matrix, as in the standards; 0: not known */
const struct virgl_video_dma_buf *uwp_video_take(struct virgl_video_buffer *b, bool wait);
void uwp_video_done(struct virgl_video_buffer *b);
\1""", "declaration"))
edit("src/vrend/vrend_renderer.h",
     (r"(\nstruct vrend_resource \{\n   struct pipe_resource base;\n)",
      r"\1   bool uwp_saved;            /* ptr has what was in the memory of the guest before it was taken away */\n   void *uwp_pending;         /* the video buffer whose picture is still being decoded for this texture */\n   bool uwp_new;              /* a picture of a video that nothing has read yet */\n   uint32_t uwp_w, uwp_h;     /* how much of the texture is picture */\n   int uwp_colours;           /* uwp_video_colours() */\n", "resource"),
     (r"(\n#define VIRGL_TEXTURE_NEED_SWIZZLE )", r"""
#ifdef ENABLE_VIDEO
/* vrend_video.c: before something reads or writes a texture, the picture that is decoded for it must be there */
extern int uwp_video_pending, uwp_video_new;
void uwp_video_need(struct vrend_resource *res);
void uwp_video_gone(struct vrend_resource *res);
void uwp_video_poll(void);
void uwp_video_pass(struct vrend_resource *from, struct vrend_resource *res);
void uwp_look_poll(void);
#define UWP_VIDEO_COPY(src, dst) do { bool new_ = (src)->uwp_new; UWP_VIDEO_NEED(src); UWP_VIDEO_NEED(dst); if (new_ && (src) != (dst)) uwp_video_pass(src, dst); } while (0)
#define UWP_VIDEO_NEED(res) do { if ((uwp_video_pending || uwp_video_new) && ((res)->uwp_pending || (res)->uwp_new)) uwp_video_need(res); } while (0)
#else
#define UWP_VIDEO_NEED(res) do { } while (0)
#define UWP_VIDEO_COPY(src, dst) do { } while (0)
#endif
\1""", "declaration"))
edit("src/vrend/vrend_video.c",
     # The numbers of the profiles differ between versions of Mesa: accept all, and look at the data before the parameters are used.
     (r"\s*profile >= PIPE_VIDEO_PROFILE_MAX\)", " profile >= 64)", "numbers"),
     (r"(\n    modify_picture_desc\(cdc, tgt, &desc\);)", r"\n    if (num_bs) uwp_video_open(cdc->codec, bs_buffers[0], bs_sizes[0]);\1", "open"),
     (r"(\nstruct vrend_video_plane \{\n)", r"\1    struct vrend_resource *pending;     /* texture that waits for the picture */\n", "plane"),
     # Framebuffers belong to one OpenGL context. When a program ended, those of its video buffers were deleted while the context
     # of the screen was in use: the numbers met the framebuffers of the screen, and the picture stood still. Nothing here needs them.
     (r"\n        glGenFramebuffers\(1, &plane->framebuffer\);", "", "no framebuffer, 1"),
     (r"\n        glDeleteFramebuffers\(1, &plane->framebuffer\);", "", "no framebuffer, 2"),
     (r"(\nstruct vrend_video_buffer \{\n)", r"\1    struct list_head pending;           /* in uwp_list, while is_pending */\n    bool is_pending;\n", "buffer"),
     (r"(\nstatic struct vrend_video_codec \*vrend_video_codec\()", r"""
/* ---- Pictures that are decoded in the background (uwp_video.c) ---- */
int uwp_video_pending;                  /* how many are not in their textures yet */
int uwp_video_new;                      /* how many are there, but nothing has read them */
static struct list_head uwp_list;       /* their buffers, the oldest first */

/* Puts the picture into the textures of the buffer when it is ready (wait: when it is). Whatever OpenGL context is in use. */
static void uwp_put(struct vrend_video_buffer *buf, bool wait)
{
    const struct virgl_video_dma_buf *d = uwp_video_take(buf->buffer, wait);
    GLint tex = 0, pbo = 0;
    unsigned i;
    if (!d) return;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
    if (pbo) glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (i = 0; i < buf->num_planes; i++) {
        struct vrend_resource *res = buf->planes[i].pending;
        const struct virgl_video_dma_buf_plane *p = &d->planes[i];
        buf->planes[i].pending = NULL;
        if (!res) continue;
        res->uwp_pending = NULL;
        if (i >= d->num_planes) continue;       /* could not be decoded: the old picture stays */
        glBindTexture(GL_TEXTURE_2D, res->gl_id);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, p->pitch / (p->values * p->bytes));
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, MIN2(p->w, res->base.width0), MIN2(p->h, res->base.height0),
                        p->values == 2 ? GL_RG : GL_RED, p->bytes == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE, p->data);
        res->uwp_w = MIN2(p->w, res->base.width0);
        res->uwp_h = MIN2(p->h, res->base.height0);
        res->uwp_colours = uwp_video_colours(buf->buffer);
        if (!i && !res->uwp_new) {
            res->uwp_new = true;
            uwp_video_new++;
        }
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, tex);
    if (pbo) glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);
    uwp_video_done(buf->buffer);
    list_del(&buf->pending);
    buf->is_pending = false;
    uwp_video_pending--;
}

void uwp_video_need(struct vrend_resource *res)
{
    if (res->uwp_pending) uwp_put(res->uwp_pending, true);
    if (res->uwp_new) {
        res->uwp_new = false;
        uwp_video_new--;
        uwp_video_seen++;       /* for the log: does Linux show the pictures? */
    }
}

/* The picture was only copied, to this texture. */
void uwp_video_pass(struct vrend_resource *from, struct vrend_resource *res)
{
    res->uwp_w = from->uwp_w;
    res->uwp_h = from->uwp_h;
    res->uwp_colours = from->uwp_colours;
    if (!res->uwp_new) {
        res->uwp_new = true;
        uwp_video_new++;
        uwp_video_seen--;
    }
}

/* The texture is deleted */
void uwp_video_gone(struct vrend_resource *res)
{
    struct vrend_video_buffer *buf = res->uwp_pending;
    unsigned i;
    for (i = 0; buf && i < ARRAY_SIZE(buf->planes); i++)
        if (buf->planes[i].pending == res) buf->planes[i].pending = NULL;
    res->uwp_pending = NULL;
    if (res->uwp_new) {
        res->uwp_new = false;
        uwp_video_new--;
    }
}

/* Now and then: what is ready */
void uwp_video_poll(void)
{
    int n = 0;
    list_for_each_entry_safe(struct vrend_video_buffer, buf, &uwp_list, pending) {
        uwp_put(buf, false);
        if (buf->is_pending || ++n == 2) break;
    }
}

static struct vrend_video_codec *vrend_video_codec(struct virgl_video_codec *codec);
static struct vrend_video_buffer *vrend_video_buffer(struct virgl_video_buffer *buffer);

/* The program that a decoder or a buffer belongs to */
const void *uwp_video_ctx(struct virgl_video_codec *c, struct virgl_video_buffer *b)
{
    return c ? vrend_video_codec(c)->ctx : vrend_video_buffer(b)->ctx;
}

/* All pictures of one decoder */
static void uwp_finish(const struct virgl_video_codec *codec)
{
    if (!uwp_video_pending) return;
    list_for_each_entry_safe(struct vrend_video_buffer, buf, &uwp_list, pending)
        if (uwp_video_codec(buf->buffer) == codec) uwp_put(buf, true);
}
\1""", "background"),
     (r"(\nstatic void destroy_video_codec\(struct vrend_video_codec \*cdc\)\n\{\n    if \(cdc\) \{\n)", r"\1        uwp_finish(cdc->codec);\n", "destroy codec"),
     (r"(\nstatic void destroy_video_buffer\(struct vrend_video_buffer \*buf\).*?    if \(!buf\)\n        return;\n)", r"\1\n    if (buf->is_pending)\n        uwp_put(buf, true);\n", "destroy buffer"),
     (r"(int vrend_video_end_frame\(.*?    if \(!cdc \|\| !tgt\)\n        return -1;\n)\n    return virgl_video_end_frame\(cdc->codec, tgt->buffer\);\n", r"""\1
    struct vrend_video_buffer *goal = vrend_video_buffer(uwp_video_goal(cdc->codec, tgt->buffer));
    unsigned i;
    int err;

    if (!uwp_list.next)
        list_inithead(&uwp_list);
    if (goal->is_pending)
        uwp_put(goal, true);
    while (uwp_video_full(cdc->codec) && uwp_video_pending)
        uwp_put(list_first_entry(&uwp_list, struct vrend_video_buffer, pending), true);
    err = uwp_video_end_frame(cdc->codec, tgt->buffer, goal->buffer);
    if (err)
        return err;
    for (i = 0; i < goal->num_planes; i++) {
        struct vrend_resource *res = vrend_renderer_ctx_res_lookup(goal->ctx->ctx, goal->planes[i].res_handle);
        if (res && res->uwp_pending)            /* a texture can be in two video buffers */
            uwp_put(res->uwp_pending, true);
        goal->planes[i].pending = res;
        if (res)
            res->uwp_pending = goal;
    }
    list_addtail(&goal->pending, &uwp_list);
    goal->is_pending = true;
    uwp_video_pending++;
    return 0;
""", "end"))
edit("src/vrend/vrend_renderer.c",
     (r"if \(vrend_clicbs->get_drm_fd\)\s*vrend_video_init\(vrend_clicbs->get_drm_fd\(\)\);\s*else\s*virgl_\w+\([^;]*\);", "vrend_video_init(0);", "start"),
     # Mesa 25.2 and 25.3 clear new video buffers through a surface with the number 0 (their mistake). That is an error for
     # virglrenderer, and after an error it ignores everything else that the program sends.
     (r"(\nvoid vrend_clear_surface\(struct vrend_context \*ctx, uint32_t surf_handle,[^{]*\{\n.*?)(\n   surf = vrend_object_lookup\(.*?      return;\n   \}\n)",
      r"\1\n   if (!surf_handle)\n      return;\n\2\n   UWP_VIDEO_NEED(surf->texture);\n", "surface 0"),
     # When the memory of a new buffer is attached, virglrenderer copies its own (still empty) copy into the memory of the
     # guest. The guest does not wait for that: it may have put the first compressed picture there already, and it was gone.
     # Only copy something back that was saved before.
     (r"(\n   if \()(has_bit\(res->storage_bits, VREND_STORAGE_HOST_SYSTEM_MEMORY\)\) \{\s*vrend_write_to_iovec\(res->iov, res->num_iovs, 0,\s*res->ptr, res->base\.width0\);)",
      r"\1res->uwp_saved && \2", "attach"),
     (r"(\n   if \(has_bit\(res->storage_bits, VREND_STORAGE_HOST_SYSTEM_MEMORY\)\) \{\n)(\s*vrend_read_from_iovec\(res->iov, res->num_iovs, 0,\s*res->ptr, res->base\.width0\);)",
      r"\1      res->uwp_saved = true;\n\2", "detach"),
     # Where textures are used
     (r"(\nint vrend_draw_vbo\(struct vrend_context \*ctx,.*?\n   if \(ctx->in_error\)\n      return \w+;\n)", r"\1\n#ifdef ENABLE_VIDEO\n   if (uwp_look.state == 1)\n      uwp_look_after();\n   if (uwp_video_pending || uwp_video_new)\n      uwp_need_for_draw(ctx->sub);\n#endif\n", "draw"),
     (r"(\nint vrend_draw_vbo\(struct vrend_context \*ctx,)", r"""
#ifdef ENABLE_VIDEO
/*
 * For the log: is the picture of a video really on the screen?  Of the 40th, 400th and 4000th picture that is drawn, the
 * textures are looked at, then the place where it is drawn, before and after, and a moment later the whole screen.
 */
#include "virgl_video.h"
static struct {
   int state;                                           /* 1: after this draw, 2: the screen */
   struct vrend_resource *screen;                       /* what is shown: vrend_renderer_resource_get_info() */
   GLuint gl_id;
   int level, w, h;
   uint8_t *before;
   int64_t at;
} uwp_look;

static uint8_t *uwp_look_read(GLuint tex, int level, int w, int h)
{
   GLint fb = 0, pbo = 0;
   GLuint my = 0;
   uint8_t *p = calloc((size_t)w * h, 4);

   if (!p)
      return NULL;
   glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &fb);
   glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pbo);
   if (pbo)
      glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
   glGenFramebuffers(1, &my);
   glBindFramebuffer(GL_READ_FRAMEBUFFER, my);
   glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, level);
   for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++)
      ;
   if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
      glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p);
   else
      w = 0;
   if (!w || glGetError() != GL_NO_ERROR) {
      free(p);
      p = NULL;
   }
   glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
   glDeleteFramebuffers(1, &my);
   if (pbo)
      glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo);
   for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++)
      ;
   return p;
}

/* The average color of a part */
static void uwp_look_mean(const uint8_t *p, int w, int x0, int y0, int x1, int y1, int c[4])
{
   uint64_t sum[4] = { 0 }, n = (uint64_t)(x1 - x0) * (y1 - y0);

   for (int y = y0; y < y1; y++)
      for (int x = x0; x < x1; x++)
         for (int k = 0; k < 4; k++)
            sum[k] += p[((size_t)y * w + x) * 4 + k];
   for (int k = 0; k < 4; k++)
      c[k] = n ? (int)(sum[k] / n) : -1;
}

static void uwp_look_before(struct vrend_sub_context *sub_ctx, unsigned n)
{
   struct vrend_surface *to = sub_ctx->nr_cbufs ? sub_ctx->surf[0] : NULL;
   char text[400];
   int pos = 0;

   for (int i = 0; i < sub_ctx->views[PIPE_SHADER_FRAGMENT].max_num_views && i < 6; i++) {
      struct vrend_sampler_view *v = sub_ctx->views[PIPE_SHADER_FRAGMENT].views[i];
      struct vrend_resource *t = v ? v->texture : NULL;
      uint8_t *p;
      int c[4];

      if (!t || t->target != GL_TEXTURE_2D || !(p = uwp_look_read(t->gl_id, 0, t->base.width0, t->base.height0)))
         continue;
      uwp_look_mean(p, t->base.width0, 0, 0, t->base.width0, t->base.height0, c);
      pos += snprintf(text + pos, sizeof(text) - pos, "%s %s %ux%u has %d %d %d %d", pos ? "," : "", util_format_name(t->base.format),
                      t->base.width0, t->base.height0, c[0], c[1], c[2], c[3]);
      free(p);
   }
   virgl_error("video: look at picture %u: texture%s\\n", n, pos ? text : "s cannot be read");
   if (!to || !to->texture || to->texture->target != GL_TEXTURE_2D || to->nr_samples > 1 || uwp_look.state)
      return;
   uwp_look.gl_id = to->gl_id;
   uwp_look.level = to->level;
   uwp_look.w = u_minify(to->texture->base.width0, to->level);
   uwp_look.h = u_minify(to->texture->base.height0, to->level);
   uwp_look.before = uwp_look_read(uwp_look.gl_id, uwp_look.level, uwp_look.w, uwp_look.h);
   if (uwp_look.before)
      uwp_look.state = 1;
}

/* For tests (UWP_LOOK_PROGRAM=1): the program that has just drawn, as it came and as Direct3D gets it */
static void uwp_look_text(const char *what, char *text)
{
   for (char *line = strtok(text, "\\n"); line; line = strtok(NULL, "\\n"))
      virgl_error("%s| %s\\n", what, line);
}

static void uwp_look_program(void)
{
   void (EPOXY_CALLSPEC *translated)(GLuint, GLsizei, GLsizei *, GLchar *) =
      (void (EPOXY_CALLSPEC *)(GLuint, GLsizei, GLsizei *, GLchar *))eglGetProcAddress("glGetTranslatedShaderSourceANGLE");
   GLint prog = 0;
   GLuint shader[8];
   GLsizei n = 0;

   glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
   if (prog)
      glGetAttachedShaders(prog, 8, &n, shader);
   virgl_error("PROGRAM %d with %d shaders\\n", prog, n);
   for (int i = 0; i < n; i++) {
      GLint kind = 0, len = 0;
      char *text;

      glGetShaderiv(shader[i], GL_SHADER_TYPE, &kind);
      glGetShaderiv(shader[i], GL_SHADER_SOURCE_LENGTH, &len);
      text = calloc(len + 1, 1);
      glGetShaderSource(shader[i], len + 1, NULL, text);
      uwp_look_text(kind == GL_VERTEX_SHADER ? "GLSLV" : "GLSLF", text);
      free(text);
      len = 0;
      glGetShaderiv(shader[i], 0x93A0 /* GL_TRANSLATED_SHADER_SOURCE_LENGTH_ANGLE */, &len);
      if (translated && len > 1) {
         text = calloc(len + 1, 1);
         translated(shader[i], len + 1, NULL, text);
         uwp_look_text(kind == GL_VERTEX_SHADER ? "HLSLV" : "HLSLF", text);
         free(text);
      }
   }
   while (glGetError() != GL_NO_ERROR)
      ;
}

/* Before the next draw: what did it change? */
static void uwp_look_after(void)
{
   int w = uwp_look.w, h = uwp_look.h, x0 = w, y0 = h, x1 = 0, y1 = 0, a[4], b[4];
   GLint view[4] = { 0 }, cut[4] = { 0 }, src = 0, dst = 0;
   GLboolean mask[4] = { 0 };
   uint8_t *p = uwp_look_read(uwp_look.gl_id, uwp_look.level, w, h);
   uint64_t n = 0;

   if (getenv("UWP_LOOK_PROGRAM"))
      uwp_look_program();
   for (int y = 0; p && y < h; y++)
      for (int x = 0; x < w; x++)
         if (memcmp(p + ((size_t)y * w + x) * 4, uwp_look.before + ((size_t)y * w + x) * 4, 4)) {
            n++;
            x0 = MIN2(x0, x);
            x1 = MAX2(x1, x + 1);
            y0 = MIN2(y0, y);
            y1 = MAX2(y1, y + 1);
         }
   glGetIntegerv(GL_VIEWPORT, view);
   glGetIntegerv(GL_SCISSOR_BOX, cut);
   glGetIntegerv(GL_BLEND_SRC_RGB, &src);
   glGetIntegerv(GL_BLEND_DST_RGB, &dst);
   glGetBooleanv(GL_COLOR_WRITEMASK, mask);
   if (!n)
      x0 = y0 = 0, x1 = w, y1 = h;
   if (p) {
      uwp_look_mean(uwp_look.before, w, x0, y0, x1, y1, b);
      uwp_look_mean(p, w, x0, y0, x1, y1, a);
      virgl_error("video: drawn into %dx%d: %u%% of %dx%d at %d,%d changed, from %d %d %d %d to %d %d %d %d (view %d,%d %dx%d, cut %d: %d,%d %dx%d, "
                  "blend %d: %x %x, depth %d, mask %d%d%d%d)\\n", w, h, (unsigned)(100 * n / ((uint64_t)(x1 - x0) * (y1 - y0))), x1 - x0, y1 - y0,
                  x0, y0, b[0], b[1], b[2], b[3], a[0], a[1], a[2], a[3], view[0], view[1], view[2], view[3], glIsEnabled(GL_SCISSOR_TEST),
                  cut[0], cut[1], cut[2], cut[3], glIsEnabled(GL_BLEND), src, dst, glIsEnabled(GL_DEPTH_TEST), mask[0], mask[1], mask[2], mask[3]);
   }
   free(p);
   free(uwp_look.before);
   uwp_look.before = NULL;
   uwp_look.state = 2;
   uwp_look.at = uwp_video_now() + 150000;
}

/* The screen in 16 lines of 40 digits, 0 is dark and 9 bright */
static void uwp_look_screen(void)
{
   struct vrend_resource *s = uwp_look.screen;
   uint8_t *p = s ? uwp_look_read(s->gl_id, 0, s->base.width0, s->base.height0) : NULL;

   uwp_look.state = 0;
   if (p) {
      int w = s->base.width0, h = s->base.height0;
      char text[16 * 41 + 1], *t = text;

      for (int y = 0; y < 16; y++) {
         for (int x = 0; x < 40; x++) {
            int c[4];

            uwp_look_mean(p, w, x * w / 40, y * h / 16, (x + 1) * w / 40, (y + 1) * h / 16, c);
            *t++ = '0' + (c[0] * 3 + c[1] * 6 + c[2]) / 256;
         }
         *t++ = y < 15 ? '/' : 0;
      }
      virgl_error("video: the screen then, %dx%d: %s\\n", w, h, text);
      free(p);
   }
}

void uwp_look_poll(void)
{
   if (uwp_look.state == 1)
      uwp_look_after();
   else if (uwp_look.state == 2 && uwp_video_now() > uwp_look.at)
      uwp_look_screen();
}

static void uwp_need_for_draw(struct vrend_sub_context *sub_ctx)
{
   unsigned seen = uwp_video_seen;

   for (int s = 0; s < PIPE_SHADER_TYPES; s++)
      for (int i = 0; i < sub_ctx->views[s].max_num_views; i++) {
         struct vrend_sampler_view *v = sub_ctx->views[s].views[i];
         if (v && v->texture)
            UWP_VIDEO_NEED(v->texture);
      }
   for (unsigned i = 0; i < sub_ctx->nr_cbufs; i++)
      if (sub_ctx->surf[i])
         UWP_VIDEO_NEED(sub_ctx->surf[i]->texture);
   if (uwp_video_seen != seen) {
      seen = ++uwp_video_drawn;
      if (seen == 40 || seen == 400 || seen == 4000)
         uwp_look_before(sub_ctx, seen);
   }
}
#include "uwp_colours.c.inc"
#endif
\1""", "draw, function"),
     (r"(\n   bool reads_drawid;\n)", r"\1#ifdef ENABLE_VIDEO\n   struct uwp_own *uwp_own;             /* see uwp_colours.c.inc */\n   bool uwp_own_no;\n#endif\n", "own colours, program"),
     (r"(\nstatic void vrend_destroy_program\(struct vrend_linked_shader_program \*ent\);\n)", r"\1#ifdef ENABLE_VIDEO\nstatic void uwp_own_free(struct vrend_linked_shader_program *prog);\n#endif\n", "own colours, declaration"),
     (r"(\nstatic void vrend_destroy_program\(struct vrend_linked_shader_program \*ent\)\n\{\n   int i;\n)", r"\1#ifdef ENABLE_VIDEO\n   uwp_own_free(ent);\n#endif\n", "own colours, end"),
     (r"(\n   /\* set the vertex state up now on a delay \*/\n)(   if \(!info->indexed\) \{)", r"\1#ifdef ENABLE_VIDEO\n   if (!sub_ctx->prog->uwp_own_no && !indirect_handle && !cso && uwp_own_draw(sub_ctx, info)) {\n      /* a video, with own colours */\n   } else\n#endif\n\2", "own colours, draw"),
     (r"(\nvoid vrend_renderer_resource_get_info\(struct pipe_resource \*pres,.*?\n   int elsize;\n)", r"\1\n#ifdef ENABLE_VIDEO\n   uwp_look.screen = res;\n#endif\n", "screen"),
     (r"(\nvoid vrend_renderer_blit\(struct vrend_context \*ctx,.*?\n   if \(ctx->in_error\)\n      return;\n)", r"\1\n   UWP_VIDEO_COPY(src_res, dst_res);\n", "blit"),
     (r"(\nvoid vrend_renderer_resource_copy_region\(struct vrend_context \*ctx,.*?)(\n   if \(!resource_contains_box\(src_res, src_box, src_level\)\) \{)", r"\1\n   UWP_VIDEO_COPY(src_res, dst_res);\n\2", "copy"),
     (r"(\nstatic int vrend_renderer_transfer_internal\(struct vrend_context \*ctx,.*?)(\n   switch \(transfer_mode\) \{)", r"\1\n   UWP_VIDEO_NEED(res);\n\2", "transfer"),
     (r"(\nint vrend_renderer_copy_transfer3d\(struct vrend_context \*ctx,[^{]*\{\n)", r"\1   UWP_VIDEO_NEED(dst_res);\n", "copy transfer"),
     (r"(\nint vrend_renderer_copy_transfer3d_from_host\(struct vrend_context \*ctx,[^{]*\{\n)", r"\1   UWP_VIDEO_NEED(src_res);\n", "copy transfer from host"),
     (r"(\nvoid vrend_renderer_resource_destroy\(struct vrend_resource \*res\)\n\{\n)", r"\1#ifdef ENABLE_VIDEO\n   if (res->uwp_pending || res->uwp_new)\n      uwp_video_gone(res);\n   if (uwp_look.screen == res)\n      uwp_look.screen = NULL;\n#endif\n", "destroy"))
edit("src/vrend/vrend_decode.c",
     (r"(\nstatic int vrend_decode_ctx_submit_cmd\([^{]*\{\n.*?)(\n   (?:bret|ret) = vrend_hw_switch_context\(|\n   if \(!vrend_hw_switch_context\()", r"\1\n#ifdef ENABLE_VIDEO\n   if (uwp_video_pending)\n      uwp_video_poll();\n   uwp_look_poll();\n#endif\n\2", "poll"))
print("video: decoders of the host's processor")
