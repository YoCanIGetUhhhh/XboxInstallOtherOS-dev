"""Let virglrenderer start on ANGLE (OpenGL ES 3.0 on Direct3D 11).

virglrenderer refuses to start unless the EGL display offers EGL_KHR_surfaceless_context and
EGL_KHR_create_context. The ANGLE library inside the app (from 2016) has neither. But with QEMU the
graphics contexts are made by QEMU itself (on a small off-screen surface), so virglrenderer does not
actually need those two. This removes the check. Run from the folder that contains virgl-src.

It also writes virgl-patch.txt (what it found and changed) so the build can show it as a readable note.
"""
import glob
import os
import sys

MSG = "Missing EGL_KHR_surfaceless_context or EGL_KHR_create_context"
report = []
changed = 0

for path in glob.glob("virgl-src/src/**/*.c", recursive=True):
    text = open(path, encoding="utf-8", errors="replace").read()
    if MSG not in text:
        continue
    pos = 0
    while True:
        idx = text.find(MSG, pos)
        if idx < 0:
            break
        start = text.rfind("if (", 0, idx)
        brace = text.find("{", start)
        report.append("--- %s (message at char %d)" % (path, idx))
        if start < 0 or brace < 0 or brace > idx or "EGL_KHR" not in text[start:brace]:
            report.append("COULD NOT FIND A SIMPLE if(...) {  BEFORE THE MESSAGE. Context:")
            report.append(text[max(0, idx - 700): idx + 200])
            pos = idx + len(MSG)
            continue
        report.append("old condition: " + " ".join(text[start:brace].split()))
        text = text[:start] + "if (0) " + text[brace:]
        changed += 1
        pos = start + 10
    open(path, "w", encoding="utf-8", newline="\n").write(text)

# Context for the next step, in case something else in the start-up needs changing.
for path in ("virgl-src/src/virglrenderer.c", "virgl-src/src/vrend/vrend_winsys.c"):
    if not os.path.exists(path):
        continue
    lines = open(path, encoding="utf-8", errors="replace").read().split("\n")
    for i, l in enumerate(lines):
        if "get_egl_display" in l or "virgl_egl_init" in l or "vrend_winsys_init" in l:
            report.append("%s:%d: %s" % (path, i + 1, l.strip()))

# ---- (debug) always-on object messages: OFF for normal builds. Set UWP_VIRGL_DEBUG=1 when building to turn them on. ----
import re as _re

# The one-time host feature list (GLES version, GLSL level) is always printed: it is short and tells which
# OpenGL version the graphics library gave us. The per-object messages stay off unless UWP_VIRGL_DEBUG=1.
feat = 0
for path in glob.glob("virgl-src/src/vrend/*.c"):
    text = open(path, encoding="utf-8", errors="replace").read()
    new_text, n = _re.subn(r"VREND_DEBUG\(\s*dbg_features\s*,\s*[A-Za-z_0-9>\-\.\(\)]+\s*,\s*", "virgl_error(", text)
    if n:
        open(path, "w", encoding="utf-8", newline="\n").write(new_text)
        feat += n
report.append("feature messages turned on: %d" % feat)

if os.environ.get("UWP_VIRGL_DEBUG") == "1":
    prints = 0
    for path in glob.glob("virgl-src/src/vrend/*.c"):
        text = open(path, encoding="utf-8", errors="replace").read()
        new_text, n = _re.subn(r"VREND_DEBUG\(\s*dbg_(object|features)\s*,\s*[A-Za-z_0-9>\-\.\(\)]+\s*,\s*", "virgl_error(", text)
        if n:
            open(path, "w", encoding="utf-8", newline="\n").write(new_text)
            prints += n
    report.append("debug messages turned on: %d" % prints)
else:
    report.append("debug messages: off")

# ---- ANGLE / OpenGL ES 3.0 fixes for sampler states (the GPU said "invalid enum" on them) ----
rp = "virgl-src/src/vrend/vrend_renderer.c"
rt = open(rp, encoding="utf-8", errors="replace").read()
fn = "int vrend_create_sampler_state("
a = rt.find(fn)
b = rt.find("ret_handle = vrend_renderer_object_insert", a)
if a < 0 or b < 0:
    sys.exit("PATCH FAILED: sampler state function not found")
body = rt[a:b]
# 1. OpenGL ES 3.0 only knows repeat / clamp-to-edge / mirrored-repeat
body, n1 = _re.subn(r"convert_wrap\(ctx, (templ->wrap_[str])\)", r"uwp_es_wrap(convert_wrap(ctx, \1))", body)
# 2. border colours do not exist on OpenGL ES 3.0
body, n2 = _re.subn(r"(\n\s*)(apply_sampler_border_color\([^;]*;)", r"\1if (!vrend_state.use_gles) \2", body)
# 3. filters are enum values: set them with the integer call
body, n3 = _re.subn(r"glSamplerParameterf\((state->ids\[i\], GL_TEXTURE_M(?:IN|AG)_FILTER)", r"glSamplerParameteri(\1", body)
# 4. after every sampler call, print the GL error and which setting caused it
out = []
for line in body.split("\n"):
    out.append(line)
    m = _re.match(r"\s*glSamplerParameter[if]\(state->ids\[i\], (GL_[A-Z_]+)", line)
    if m and line.rstrip().endswith(";"):
        out.append('         { GLenum e_ = glGetError(); if (e_) virgl_error("UWP sampler call failed: error 0x%x on %s\\n", e_, "' + m.group(1) + '"); }')
body = "\n".join(out)
body = body.replace("glGenSamplers(2, state->ids);", "glGenSamplers(2, state->ids); { GLenum e0_ = glGetError(); if (e0_) virgl_error(\"UWP sampler: error 0x%x was already pending\\n\", e0_); }", 1)
helper = (
    "static GLint uwp_es_wrap(GLint w)\n{\n"
    "   return (w == GL_REPEAT || w == GL_CLAMP_TO_EDGE || w == GL_MIRRORED_REPEAT) ? w : GL_CLAMP_TO_EDGE;\n}\n\n"
)
rt = rt[:a] + helper + body + rt[b:]
open(rp, "w", encoding="utf-8", newline="\n").write(rt)
report.append("sampler patch: wrap %d, border %d, filter %d" % (n1, n2, n3))
if n1 != 3 or n2 != 1 or n3 != 2:
    sys.exit("PATCH FAILED: sampler patch matched %d/%d/%d (expected 3/1/2)" % (n1, n2, n3))

report.insert(0, "virglrenderer patch: %d check(s) removed" % changed)
# The GL blitter writes its shaders as GLSL ES 3.10 ("#version 310 es"), but ANGLE on Direct3D 11 only has
# OpenGL ES 3.0 / GLSL ES 3.00, so every blit through it failed ("unsupported shader version 310") and the
# picture stayed black (seen with Wine games, 1.2.66 log). The plain blit shaders only use ES 3.00 features.
blit_n = 0
for path in glob.glob("virgl-src/src/**/*blitter*.[ch]", recursive=True):
    text = open(path, encoding="utf-8", errors="replace").read()
    n = text.count("#version 310 es")
    if n:
        open(path, "w", encoding="utf-8", newline="\n").write(text.replace("#version 310 es", "#version 300 es"))
        blit_n += n
        report.append("blitter GLSL ES 3.10 -> 3.00: %d in %s" % (n, path))
if blit_n == 0:
    report.append("blitter: no '#version 310 es' found; places that mention 310 es:")
    for path in glob.glob("virgl-src/src/**/*.[ch]", recursive=True):
        for i, l in enumerate(open(path, encoding="utf-8", errors="replace").read().split("\n")):
            if "310 es" in l:
                report.append("%s:%d: %s" % (path, i + 1, l.strip()))

# ---- Whole numbers in shaders ----
# The shaders of the guest arrive in a form where every register is a float, and whole numbers are kept in them with
# uintBitsToFloat(). The compiler of Direct3D (fxc) knows that the bits of a small whole number are a "denormal" float,
# and that Direct3D treats those as zero: so it replaces x & 255 by 0, and with it everything that depends on it.
# Firefox's hardware mode (WebRender) finds all its data with such numbers, so it drew nothing: a white window.
#   1. The conversions go through a small function which first does an XOR with a uniform that is always zero. Now the
#      compiler cannot know the value any more, and the bits stay as they are.
#   2. The same for constants which would be written as denormal floats (2.80259693e-45 is the number 2).
#   3. Vertex data that are whole numbers get inputs of that type ("use_integer"), a mix of both is undefined in OpenGL ES.
sp = "virgl-src/src/vrend/vrend_shader.c"
st = open(sp, encoding="utf-8", errors="replace").read()


def int_sub(text, old, new, what, count=1):
    n = text.count(old)
    if n != count:
        sys.exit("PATCH FAILED: whole numbers, %s: expected %d match(es), found %d" % (what, count, n))
    return text.replace(old, new)


st = int_sub(st, '{UINT_BITS_TO_FLOAT, "uintBitsToFloat"}', '{UINT_BITS_TO_FLOAT, "uwp_float"}', "name 1")
st = int_sub(st, '{INT_BITS_TO_FLOAT, "intBitsToFloat"}', '{INT_BITS_TO_FLOAT, "uwp_float"}', "name 2")
st = int_sub(st, '"intBitsToFloat")', '"uwp_float")', "name 3")
n_conv = st.count("uintBitsToFloat(") + len(_re.findall(r"(?<!u)intBitsToFloat\(", st))
st = st.replace("uintBitsToFloat(", "uwp_float(").replace("intBitsToFloat(", "uwp_float(")
if n_conv < 9:
    sys.exit("PATCH FAILED: whole numbers: only %d conversions found" % n_conv)
st, n = _re.subn(r"if \(isinf\((imd->val\[idx\]\.f)\) \|\| isnan\(imd->val\[idx\]\.f\)\)",
                 r"if (isinf(\1) || isnan(\1) || fpclassify(\1) == FP_SUBNORMAL)", st)
if n != 1:
    sys.exit("PATCH FAILED: whole numbers, constants: expected 1 match, found %d" % n)
funcs = ["uniform uint uwp_zero;"]
for size in ("", "2", "3", "4"):
    f = "vec" + size if size else "float"
    u = "uvec" + size if size else "uint"
    i = "ivec" + size if size else "int"
    funcs.append("%s uwp_float(%s x) { return uintBitsToFloat(x ^ uwp_zero); }" % (f, u))
    funcs.append("%s uwp_float(%s x) { return intBitsToFloat(x ^ int(uwp_zero)); }" % (f, i))
st = int_sub(st, '      emit_hdr(glsl_strbufs, "precision highp int;\\n");\n',
             '      emit_hdr(glsl_strbufs, "precision highp int;\\n");\n'
             + "".join('      emit_hdr(glsl_strbufs, "%s\\n");\n' % x for x in funcs), "header")
if "#include <math.h>" not in st:
    st = "#include <math.h>\n" + st
open(sp, "w", encoding="utf-8", newline="\n").write(st)
rt = open(rp, encoding="utf-8", errors="replace").read()
rt = int_sub(rt, '   if (getenv("VIRGL_USE_INTEGER"))\n      return true;\n', "   return true;\n", "vertex data")
open(rp, "w", encoding="utf-8", newline="\n").write(rt)
report.append("whole numbers in shaders: %d conversions" % n_conv)

# ---- The switch "OpenGL 3 for Linux" of the app (UWP_GUEST_GL3=0 is off): for the two sections below ----
rt = open(rp, encoding="utf-8", errors="replace").read()
rt = int_sub(rt, "\nstatic void vrend_renderer_fill_caps_v1(int gl_ver, int gles_ver, union virgl_caps *caps)\n{\n", """
#ifdef _WIN32
int uwp_env(const char *name, char *out, int cap);      /* native/uwp_jit.c */
#endif
bool uwp_gl3(void);
bool uwp_gl3(void)
{
   char b[8] = "";
   if (!vrend_state.use_gles)
      return false;
#ifdef _WIN32
   if (!uwp_env("UWP_GUEST_GL3", b, sizeof(b)))
      return true;
#else
   snprintf(b, sizeof(b), "%s", getenv("UWP_GUEST_GL3") ? getenv("UWP_GUEST_GL3") : "");
#endif
   return b[0] != '0';
}

static void vrend_renderer_fill_caps_v1(int gl_ver, int gles_ver, union virgl_caps *caps)
{
""", "switch")
open(rp, "w", encoding="utf-8", newline="\n").write(rt)

# ---- OpenGL ES 3.0 for the guest ----
# Mesa in the guest offers OpenGL ES 3.0 only when a shader can use 12 uniform blocks. ANGLE on Direct3D 11 has exactly 12,
# and virglrenderer keeps one of them back for itself: 11 were left, so the guest got OpenGL ES 2.0 only and no uniform
# blocks at all. Browsers then draw with the processor. No normal program uses 12 blocks in one shader, so offer the 12.
rt = open(rp, encoding="utf-8", errors="replace").read()
rt, n = _re.subn(r"caps->v1\.max_uniform_blocks = max \+ 1( - 1)?;", "caps->v1.max_uniform_blocks = uwp_gl3() && max < 13 ? max + 1 : max;", rt)
if n != 1:
    sys.exit("PATCH FAILED: uniform blocks: expected 1 match, found %d" % n)
open(rp, "w", encoding="utf-8", newline="\n").write(rt)
report.append("uniform blocks: all of them are offered to the guest")

# ---- OpenGL 3.0 for the guest ----
# Many programs look at the version of the normal OpenGL and draw with the processor when it is below 3.0; Firefox does
# (it then really uses OpenGL ES 3.0, see above). The guest was at 2.1, because OpenGL ES 3.0 on the host lacks three things:
#   1. Conditional drawing ("draw this only if the query saw something"). Always drawing is allowed, it only saves less work.
#   2. Switching the sRGB conversion off for a picture that is sRGB. ANGLE always converts, as it did before.
#   3. Pictures with 4 samples per dot (smoother edges). They become normal pictures: no smoothing, everything else works.
def sub1(text, pattern, new, what, count=1):
    text, n = _re.subn(pattern, new, text)
    if n != count:
        sys.exit("PATCH FAILED: OpenGL 3.0, %s: expected %d match(es), found %d" % (what, count, n))
    return text


rt = open(rp, encoding="utf-8", errors="replace").read()
rt = sub1(rt, r"(\n   if \(has_feature\(feat_nv_conditional_render\) \|\|\s*has_feature\(feat_gl_conditional_render\))\)(\s*caps->v1\.bset\.conditional_render = 1;)",
          r"\1 || uwp_gl3())\2", "conditional drawing")
rt = sub1(rt, r"if \(has_feature\(feat_srgb_write_control\)\)(\s*caps->v2\.capability_bits \|= VIRGL_CAP_SRGB_WRITE_CONTROL;)",
          r"if (has_feature(feat_srgb_write_control) || uwp_gl3())\1", "sRGB")
rt = sub1(rt, r"(\n   set_format_bit\(&caps->v2\.supported_multisample_formats, VIRGL_FORMAT_NONE\);\n)",
          r"""\1
   if (uwp_gl3() && !has_feature(feat_texture_multisample)) {
      memset(&caps->v2.supported_multisample_formats, 0xff, sizeof(caps->v2.supported_multisample_formats));
      caps->v1.bset.texture_multisample = 1;
      caps->v1.max_samples = 4;
      caps->v2.sample_locations[0] = 0x44cc;
      caps->v2.sample_locations[1] = 0xae2ae662;
   }
""", "samples 1")
rt = sub1(rt, r"(\nvrend_resource_create\(const struct vrend_renderer_resource_create_args \*)args\)\n\{\n",
          r"""\1uwp_args)
{
   struct vrend_renderer_resource_create_args uwp_copy = *uwp_args;
   const struct vrend_renderer_resource_create_args *args = &uwp_copy;
   if (uwp_copy.nr_samples > 1 && vrend_state.use_gles && !has_feature(feat_texture_multisample))
      uwp_copy.nr_samples = 0;

""", "samples 2")
open(rp, "w", encoding="utf-8", newline="\n").write(rt)
st = open(sp, encoding="utf-8", errors="replace").read()
st = sub1(st, r"(\nstruct dump_ctx \{\n\s*struct tgsi_iterate_context iter;\n)", r"\1   bool uwp_ms; /* the instruction reads a picture with several samples, which is a normal one here */\n", "samples 3")
st = sub1(st, r"(\nstatic bool\s+iter_declaration\()", r"""
static unsigned uwp_ms_target(const struct vrend_shader_cfg *cfg, unsigned t)
{
   if (!cfg->use_gles || cfg->glsl_version >= 310)
      return t;
   return t == TGSI_TEXTURE_2D_MSAA ? TGSI_TEXTURE_2D : t == TGSI_TEXTURE_2D_ARRAY_MSAA ? TGSI_TEXTURE_2D_ARRAY : t;
}
\1""", "samples 4")
st = sub1(st, r"(add_samplers\(ctx, decl->Range\.First, decl->Range\.Last, )decl->SamplerView\.Resource,",
          r"\1uwp_ms_target(ctx->cfg, decl->SamplerView.Resource),", "samples 5")
head = st.index("\niter_instruction(struct tgsi_iterate_context *iter,")
mark = "   unsigned instno = ctx->instno++;\n"
at = st.index(mark, head) + len(mark)
if st.index("\n}\n", head) < at:
    sys.exit("PATCH FAILED: OpenGL 3.0, samples 6")
st = (st[:at] + "   const unsigned uwp_t = uwp_ms_target(ctx->cfg, inst->Texture.Texture);\n"
      + "   ctx->uwp_ms = uwp_t != inst->Texture.Texture;\n   inst->Texture.Texture = uwp_t;\n" + st[at:])
st = sub1(st, r"""(inst->Texture\.Texture == TGSI_TEXTURE_2D_ARRAY\)\s*)strbuf_appendf\(&bias_buf, ", int\(%s\.w\)", srcs\[0\]\);""",
          r"""\1{ if (ctx->uwp_ms) strbuf_append(&bias_buf, ", 0"); else strbuf_appendf(&bias_buf, ", int(%s.w)", srcs[0]); }""", "samples 7")
open(sp, "w", encoding="utf-8", newline="\n").write(st)
report.append("OpenGL 3.0 for the guest: conditional drawing, sRGB switch, pictures with 4 samples")

# ---- Compressed textures (DXT, also called S3TC): nearly all games since about 2000 use them ----
# ANGLE on Direct3D 11 has them, under other names than the ones that virglrenderer looks for, so Linux was told that this
# graphics card cannot do it.  Direct3D 11 wants a multiple of 4 pixels for the width and the height of such a picture (not
# for the smaller copies of it).  Others get a little larger here; the data that belongs to it is the same, because it
# always consists of blocks of 4 x 4 pixels.
fp = "virgl-src/src/vrend/vrend_formats.c"
ft = open(fp, encoding="utf-8", errors="replace").read()
ft = sub1(ft, r"""epoxy_has_gl_extension\("GL_ANGLE_texture_compression_dxt"\)\) \{""",
          r"""epoxy_has_gl_extension("GL_ANGLE_texture_compression_dxt") ||
      (epoxy_has_gl_extension("GL_EXT_texture_compression_dxt1") &&
       epoxy_has_gl_extension("GL_ANGLE_texture_compression_dxt3") &&
       epoxy_has_gl_extension("GL_ANGLE_texture_compression_dxt5") && uwp_gl3())) {""", "DXT 1")
ft = sub1(ft, r"""\n     add_compressed_formats\(dxtn_srgb_formats\);""",
          r"""
     if (epoxy_is_desktop_gl() || epoxy_has_gl_extension("GL_EXT_texture_compression_s3tc_srgb"))
        add_compressed_formats(dxtn_srgb_formats);""", "DXT 2")
ft = sub1(ft, r"(\nvoid vrend_build_format_list_common\(void\)\n\{\n)", r"""
bool uwp_gl3(void);
\1""", "DXT 3")
open(fp, "w", encoding="utf-8", newline="\n").write(ft)

rt = open(rp, encoding="utf-8", errors="replace").read()
rt = sub1(rt, r"(\nstatic int vrend_resource_alloc_texture\(struct vrend_resource \*gr,)", r"""
/* Compressed textures of Direct3D have a multiple of 4 pixels */
static unsigned uwp_block_size(enum virgl_formats format, unsigned n)
{
   enum util_format_layout l = util_format_description(format)->layout;

   if (!vrend_state.use_gles || (l != UTIL_FORMAT_LAYOUT_S3TC && l != UTIL_FORMAT_LAYOUT_RGTC && l != UTIL_FORMAT_LAYOUT_BPTC))
      return n;
   return (n + 3) & ~3u;
}

/* The width or height @n of a part at @at of such a texture, whose size is @size0 */
static unsigned uwp_block_part(enum virgl_formats format, unsigned size0, unsigned level, unsigned at, unsigned n)
{
   unsigned up = uwp_block_size(format, n), all;

   if (up == n)
      return n;
   all = u_minify(uwp_block_size(format, size0), level);
   return at + up > all ? all - at : up;
}

/* OpenGL ES cannot copy between compressed textures without GL_EXT_copy_image, which ANGLE on Direct3D 11 does not have.
   So the copy in the memory of the guest is kept as it is in the texture, and read then. */
static void uwp_guest_blocks(const struct vrend_resource *res, unsigned level, unsigned x, unsigned y, unsigned z,
                             unsigned width, unsigned height, unsigned depth, char *data, bool write)
{
   const enum virgl_formats f = res->base.format;
   const size_t bs = util_format_get_blocksize(f), row = util_format_get_stride(f, width);
   size_t at = 0, stride, layer;

   /* where the level is: virgl_resource_layout() in Mesa */
   for (unsigned l = 0;; l++) {
      stride = util_format_get_stride(f, u_minify(res->base.width0, l));
      layer = stride * util_format_get_nblocksy(f, u_minify(res->base.height0, l));
      if (l == level)
         break;
      at += layer * (res->base.target == PIPE_TEXTURE_CUBE ? 6 : res->base.target == PIPE_TEXTURE_3D ?
                     u_minify(res->base.depth0, l) : res->base.array_size);
   }
   at += x / util_format_get_blockwidth(f) * bs + y / util_format_get_blockheight(f) * stride;
   for (unsigned k = 0; k < depth; k++) {
      for (unsigned j = 0; j < util_format_get_nblocksy(f, height); j++, data += row) {
         size_t from = at + (z + k) * layer + j * stride;

         if (write)
            vrend_write_to_iovec(res->iov, res->num_iovs, from, data, row);
         else
            vrend_read_from_iovec(res->iov, res->num_iovs, from, data, row);
      }
   }
}

static bool uwp_copy_compressed(struct vrend_resource *src, struct vrend_resource *dst, unsigned dst_level,
                                unsigned x, unsigned y, unsigned z, unsigned src_level, const struct pipe_box *box)
{
   const enum virgl_formats f = dst->base.format;
   const GLenum glformat = tex_conv_table[f].internalformat;
   size_t slice;
   char *data;

   if (!vrend_state.use_gles || !util_format_is_compressed(f) || !util_format_is_compressed(src->base.format) ||
       util_format_get_blocksize(f) != util_format_get_blocksize(src->base.format) || !src->iov)
      return false;
   slice = util_format_get_nblocks(f, box->width, box->height) * util_format_get_blocksize(f);
   data = calloc(box->depth, slice);
   if (!data)
      return false;
   uwp_guest_blocks(src, src_level, box->x, box->y, box->z, box->width, box->height, box->depth, data, false);
   if (dst->iov)
      uwp_guest_blocks(dst, dst_level, x, y, z, box->width, box->height, box->depth, data, true);
   glBindTexture(dst->target, dst->gl_id);
   for (int k = 0; k < box->depth; k++) {
      const unsigned w = uwp_block_part(f, dst->base.width0, dst_level, x, box->width);
      const unsigned h = uwp_block_part(f, dst->base.height0, dst_level, y, box->height);

      if (dst->target == GL_TEXTURE_3D || dst->target == GL_TEXTURE_2D_ARRAY || dst->target == GL_TEXTURE_CUBE_MAP_ARRAY)
         glCompressedTexSubImage3D(dst->target, dst_level, x, y, z + k, w, h, 1, glformat, slice, data + k * slice);
      else
         glCompressedTexSubImage2D(dst->target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + z + k : dst->target,
                                   dst_level, x, y, w, h, glformat, slice, data + k * slice);
   }
   glBindTexture(dst->target, 0);
   free(data);
   return true;
}
\1""", "DXT 4")
rt = sub1(rt, r"glTexStorage2D\(GL_TEXTURE_CUBE_MAP, pr->last_level \+ 1, internalformat, pr->width0, pr->height0\);",
          r"glTexStorage2D(GL_TEXTURE_CUBE_MAP, pr->last_level + 1, internalformat, uwp_block_size(format, pr->width0), uwp_block_size(format, pr->height0));", "DXT 5")
rt = sub1(rt, r"glTexStorage3D\(gr->target, pr->last_level \+ 1, internalformat, pr->width0, pr->height0, depth_param\);",
          r"glTexStorage3D(gr->target, pr->last_level + 1, internalformat, uwp_block_size(format, pr->width0), uwp_block_size(format, pr->height0), depth_param);", "DXT 6")
rt = sub1(rt, r"glTexStorage2D\(gr->target, pr->last_level \+ 1, internalformat, pr->width0,(\s+gr->target == GL_TEXTURE_1D_ARRAY \? pr->array_size : )pr->height0\);",
          r"glTexStorage2D(gr->target, pr->last_level + 1, internalformat, uwp_block_size(format, pr->width0),\1uwp_block_size(format, pr->height0));", "DXT 7")
part = r"uwp_block_part(res->base.format, res->base.width0, info->level, x, info->box->width), uwp_block_part(res->base.format, res->base.height0, info->level, y, info->box->height)"
rt = sub1(rt, r"(glCompressedTexSubImage2D\(ctarget, info->level, x, y,\s*)info->box->width, info->box->height", r"\1" + part, "DXT 8")
rt = sub1(rt, r"(glCompressedTexSubImage3D\(res->target, info->level, x, y, info->box->z,\s*)info->box->width, info->box->height, info->box->depth,\s*glformat, comp_size, data\);",
          r"\1" + part + r", info->box->depth, glformat, comp_size * info->box->depth, data);", "DXT 9")
rt = sub1(rt, r"(glCompressedTexSubImage2D\(ctarget, dst_level, dstx, dsty,\s*)src_box->width, src_box->height,",
          r"\1uwp_block_part(dst_res->base.format, dst_res->base.width0, dst_level, dstx, src_box->width), "
          r"uwp_block_part(dst_res->base.format, dst_res->base.height0, dst_level, dsty, src_box->height),", "DXT 11")
rt = sub1(rt, r"(glCompressedTexSubImage2D\(res->target, info->level, x, res->target == GL_TEXTURE_1D_ARRAY \? info->box->z : y,\s*)info->box->width, info->box->height", r"\1" + part, "DXT 10")
at = rt.index("\nvrend_copy_sub_image(")
end = rt.index("\n}\n", at)
rt = rt[:at] + sub1(rt[at:end], r"src_box->width,\s*src_box->height,",
                    "uwp_block_part(src_res->base.format, src_res->base.width0, src_level, src_box->x, src_box->width), "
                    "uwp_block_part(src_res->base.format, src_res->base.height0, src_level, src_box->y, src_box->height),", "DXT 12") + rt[end:]
at = rt.index("\nvoid vrend_renderer_resource_copy_region(")
end = rt.index("\n}\n", at)
rt = rt[:at] + sub1(rt[at:end], r"\n   if \(!vrend_format_can_render\(src_res->base\.format\) \|\|", r"""
   if (uwp_copy_compressed(src_res, dst_res, dst_level, dstx, dsty, dstz, src_level, src_box))
      return;
\g<0>""", "DXT 13") + rt[end:]
rt = sub1(rt, r"         if \(res->target == GL_TEXTURE_CUBE_MAP\) \{\n            GLenum ctarget = GL_TEXTURE_CUBE_MAP_POSITIVE_X \+ info->box->z;\n            if \(compressed\) \{\n",
          r"""         if (compressed && vrend_state.use_gles && res->iov && iov != res->iov)
            uwp_guest_blocks(res, info->level, info->box->x, info->box->y, info->box->z, info->box->width, info->box->height,
                             res->target == GL_TEXTURE_2D || res->target == GL_TEXTURE_CUBE_MAP ? 1 : info->box->depth, data, true);
\g<0>""", "DXT 14")
# this check was true for every copy of a whole picture, so nothing was copied
rt = sub1(rt, r"if \(slice_offset \+ src_box->width \* src_box->height \+ cube_slice \* slice_size > total_size\) \{",
          r"if ((uint64_t)(src_box->z + src_box->depth) * slice_size > total_size) {", "DXT 15")
open(rp, "w", encoding="utf-8", newline="\n").write(rt)
report.append("compressed textures (DXT) with the names of ANGLE")

open("virgl-patch.txt", "w").write("\n".join(report) + "\n")
print("\n".join(report))
if changed == 0:
    sys.exit("PATCH FAILED: could not find or change the EGL extension check in virglrenderer")
