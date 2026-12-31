/*
 * The colours of videos, part of vrend_renderer.c.
 *
 * A picture of a video is two or three textures: how bright each dot is, and its colour in half the size.  Firefox has one
 * program that makes red, green and blue of them, with numbers that it calculates at the corners (matrix and offsets).  On
 * the graphics chip of the Xbox everything comes out white with it, while Windows' own Direct3D in software draws it right.
 *
 * So when such a program draws for the first time, it first draws a test picture into a texture of our own.  If that has one
 * colour only, the program gets a copy with an own end: it reads the textures at the same places, but the numbers come from
 * here.  The copy draws from then on.  What the dots got from the corners is written to the log once, as raw bits.
 *
 * If that comes out in one colour, too, there is a slow way: the processor makes a texture with red, green and blue of each
 * picture, like the textures that everything else in Firefox is drawn from.  (Only for pictures of two textures.  With three,
 * the ones for the colours are parts of a larger texture, and only the program knows which.)
 */
#include <ctype.h>

struct uwp_own {
   GLuint program;                      /* the copy, 0: not made yet */
   unsigned draws;                      /* before that */
   bool later;                          /* there was too little to see */
   bool slow;                           /* the processor makes the colours */
   bool two;                            /* only for pictures of two textures */
   GLuint rgb;                          /* ... in this texture of that size */
   int rgb_w, rgb_h;
   GLint unit;                          /* where the program looks for the first texture */
   GLint matrix, zeros, inside, all, three, size[3], consts[2];
};

static const char *uwp_own_kind[2] = { "vs", "fs" };

/* All parts of a shader's text in one piece */
static char *uwp_own_text(const struct vrend_shader *s)
{
   size_t n = 1;
   char *text;

   for (int i = 0; i < s->glsl_strings.num_strings; i++)
      n += strlen(s->glsl_strings.strings[i].buf);
   text = calloc(n, 1);
   for (int i = 0; text && i < s->glsl_strings.num_strings; i++)
      strcat(text, s->glsl_strings.strings[i].buf);
   return text;
}

/* Is it a value from the corners that is different for each dot? */
static bool uwp_own_smooth(const char *text, const char *name)
{
   char want[80];
   const char *p, *line;

   snprintf(want, sizeof(want), " %s;", name);
   for (p = strstr(text, want); p; p = strstr(p + 1, want)) {
      for (line = p; line > text && line[-1] != '\n'; line--)
         ;
      if (strncmp(p - 4, "vec4", 4))
         continue;
      snprintf(want, sizeof(want), "%.*s", (int)MIN2(p - line, 70), line);
      return strstr(want, " in ") && !strstr(want, "flat");
   }
   return false;
}

/* Where the program reads a texture: "vso_g0.zw".  Before it reads there, it only keeps the place inside of the picture. */
static bool uwp_own_place(const char *text, int sampler, char *place, size_t size)
{
   char want[40], name[40];
   const char *p, *end, *q, *last;

   snprintf(want, sizeof(want), "texture(fssamp%d,", sampler);
   p = strstr(text, want);
   for (int depth = 0; p && depth < 8; depth++) {
      p += strlen(want);
      end = strchr(p, '\n');
      if (!end)
         return false;
      for (q = strstr(p, "vso_"); q && q < end; q = strstr(q + 4, "vso_")) {
         int n = 0;

         while (n < (int)sizeof(name) - 1 && (isalnum((unsigned char)q[n]) || q[n] == '_')) {
            name[n] = q[n];
            n++;
         }
         name[n] = 0;
         if (q[n] == '.' && strchr("xyzw", q[n + 1]) && strchr("xyzw", q[n + 2]) && uwp_own_smooth(text, name)) {
            snprintf(place, size, "%s.%c%c", name, q[n + 1], q[n + 2]);
            return true;
         }
      }
      q = strstr(p, "temp");
      if (!q || q > end)
         return false;
      snprintf(want, sizeof(want), "temp%d.xy = ", atoi(q + 4));
      last = NULL;
      for (q = strstr(text, want); q && q < p; q = strstr(q + 1, want))
         last = q;
      p = last;
   }
   return false;
}

/* Is the picture never transparent?  Then nothing of the program's own end is needed, and no value that is the same for all dots */
static bool uwp_own_solid(const char *text)
{
   static const char one[] = "fsout_c0.w = float((uwp_float(uvec4(1065353216U,";
   const char *p = strstr(text, "fsout_c0.w = ");

   return p && !strncmp(p, one, strlen(one)) && !strstr(p + 1, "fsout_c0.w = ") && !strstr(text, "fsout_c0 = vec4");
}

/*
 * How far a corner is in the picture, from 0 to 1, as the program calculates it: "temp15.xy", and the end of the line where it
 * is used.  @place: "vso_g0.xy", where this becomes the place in the first texture.
 */
static const char *uwp_own_part(const char *text, const char *place, char *part, size_t size)
{
   char want[80];
   const char *p, *q, *end, *last = NULL;

   snprintf(want, sizeof(want), "%s = ", place);
   p = strstr(text, want);
   q = p ? strstr(p, "temp") : NULL;
   end = p ? strchr(p, '\n') : NULL;
   if (!q || !end || q > end)
      return NULL;
   snprintf(want, sizeof(want), "temp%d.xy = mix(", atoi(q + 4));
   p = strstr(text, want);
   end = p ? strchr(p, '\n') : NULL;
   if (!end)
      return NULL;
   for (q = strstr(p + strlen(want), "temp"); q && q < end; q = strstr(q + 4, "temp"))
      last = q;
   q = last ? strchr(last, '.') : NULL;
   if (!q || q > end || !strchr("xyzw", q[1]) || !strchr("xyzw", q[2]))
      return NULL;
   snprintf(part, size, "temp%d.%c%c", atoi(last + 4), q[1], q[2]);
   return end;
}

/*
 * The part for the corners, with a little more.  textureSize(vssamp0, ...) -> uwp_size0: also the size of the textures comes
 * from here.  And uwp_place is the place in the picture from 0 to 1, if @place is known.
 */
static char *uwp_own_corners(const char *text, const char *place, bool *known)
{
   static const char first[] = "precision highp int;\n", add[] = "uniform highp ivec2 uwp_size0, uwp_size1, uwp_size2;\n";
   const char *p = strstr(text, first), *at;
   char *out, *q, *end, part[40];

   if (!p || !(out = calloc(strlen(text) + 400, 1)))
      return NULL;
   p += strlen(first);
   memcpy(out, text, p - text);
   strcat(out, add);
   at = uwp_own_part(text, place, part, sizeof(part));
   *known = at && at > p;
   if (*known) {
      strcat(out, "smooth out highp vec2 uwp_place;\n");
      strncat(out, p, at - p);
      sprintf(out + strlen(out), "\n uwp_place = %s;", part);
      p = at;
   }
   strcat(out, p);
   for (q = strstr(out, "textureSize(vssamp"); q; q = strstr(q, "textureSize(vssamp")) {
      int depth = 0;
      char n = q[18];

      for (end = q + 11; *end; end++) {
         depth += *end == '(' ? 1 : *end == ')' ? -1 : 0;
         if (!depth)
            break;
      }
      if (!*end || n < '0' || n > '2') {
         free(out);
         return NULL;
      }
      memcpy(q, "uwp_size", 8);
      q[8] = n;
      memmove(q + 9, end + 1, strlen(end + 1) + 1);
   }
   return out;
}

/* A program like this one, with other texts */
static GLuint uwp_own_link(const struct vrend_linked_shader_program *prog, const char *vs, const char *fs)
{
   const GLuint guest = prog->id.program, p = glCreateProgram();
   const char *text[2] = { vs, fs };
   char name[80], *info;
   GLint ok = 0, n = 0;

   for (int i = 0; i < 2; i++) {
      GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);

      glShaderSource(s, 1, &text[i], NULL);
      glCompileShader(s);
      glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
      if (!ok && (info = calloc(2000, 1))) {
         glGetShaderInfoLog(s, 2000, NULL, info);
         virgl_error("video: own colours: part %d cannot be translated: %s\n", i, info);
         free(info);
      }
      glAttachShader(p, s);
      glDeleteShader(s);
   }
   for (int i = 0; prog->attrib_locs && i < (int)prog->ss[PIPE_SHADER_VERTEX]->sel->sinfo.num_inputs; i++)
      if ((GLint)prog->attrib_locs[i] >= 0) {
         snprintf(name, sizeof(name), "in_%d", i);
         glBindAttribLocation(p, prog->attrib_locs[i], name);
      }
   glLinkProgram(p);
   glGetProgramiv(p, GL_LINK_STATUS, &ok);
   if (!ok) {
      if ((info = calloc(2000, 1))) {
         glGetProgramInfoLog(p, 2000, NULL, info);
         virgl_error("video: own colours: %s\n", info);
         free(info);
      }
      glDeleteProgram(p);
      return 0;
   }
   /* the same textures and blocks */
   glUseProgram(p);
   glGetProgramiv(p, GL_ACTIVE_UNIFORMS, &n);
   for (GLint i = 0; i < n; i++) {
      GLint count = 0, from, unit = 0;
      GLenum type = 0;

      glGetActiveUniform(p, i, sizeof(name), NULL, &count, &type, name);
      if (type == GL_SAMPLER_2D && (from = glGetUniformLocation(guest, name)) >= 0) {
         glGetUniformiv(guest, from, &unit);
         glUniform1i(glGetUniformLocation(p, name), unit);
      }
   }
   n = 0;
   glGetProgramiv(p, GL_ACTIVE_UNIFORM_BLOCKS, &n);
   for (GLint i = 0; i < n; i++) {
      GLint bind = 0;
      GLuint from;

      glGetActiveUniformBlockName(p, i, sizeof(name), NULL, name);
      from = glGetUniformBlockIndex(guest, name);
      if (from != GL_INVALID_INDEX) {
         glGetActiveUniformBlockiv(guest, from, GL_UNIFORM_BLOCK_BINDING, &bind);
         glUniformBlockBinding(p, i, bind);
      }
   }
   glUseProgram(guest);
   return p;
}

/* The draw that the guest asked for, as in vrend_draw_vbo() */
static bool uwp_own_issue(const struct vrend_sub_context *sub, const struct pipe_draw_info *info)
{
   const GLenum type = sub->ib.index_size == 1 ? GL_UNSIGNED_BYTE : sub->ib.index_size == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
   const void *at = (const void *)(uintptr_t)sub->ib.offset;
   const GLenum mode = info->mode;

   if (mode > PIPE_PRIM_TRIANGLE_STRIP)
      return false;
   if (!info->indexed) {
      if (info->instance_count && info->start_instance)
         glDrawArraysInstancedBaseInstance(mode, info->start, info->count, info->instance_count, info->start_instance);
      else if (info->instance_count)
         glDrawArraysInstancedARB(mode, info->start, info->count, info->instance_count);
      else
         glDrawArrays(mode, info->start, info->count);
   } else if (info->index_bias) {
      if (info->instance_count && info->start_instance)
         glDrawElementsInstancedBaseVertexBaseInstance(mode, info->count, type, at, info->instance_count, info->index_bias, info->start_instance);
      else if (info->instance_count)
         glDrawElementsInstancedBaseVertex(mode, info->count, type, at, info->instance_count, info->index_bias);
      else
         glDrawElementsBaseVertex(mode, info->count, type, at, info->index_bias);
   } else if (info->instance_count && info->start_instance) {
      glDrawElementsInstancedBaseInstance(mode, info->count, type, at, info->instance_count, info->start_instance);
   } else if (info->instance_count) {
      glDrawElementsInstancedARB(mode, info->count, type, at, info->instance_count);
   } else {
      glDrawElements(mode, info->count, type, at);
   }
   return true;
}

/* The textures of a picture that this draw uses; two: the third one is NULL */
static bool uwp_own_planes(const struct vrend_sub_context *sub, struct vrend_resource *t[3])
{
   const struct vrend_shader_view *views = &sub->views[PIPE_SHADER_FRAGMENT];
   int one[3];

   for (int i = 0; i < 3; i++) {
      const struct vrend_sampler_view *v = i < views->max_num_views ? views->views[i] : NULL;

      t[i] = v && v->texture && v->texture->target == GL_TEXTURE_2D ? v->texture : NULL;
      one[i] = !t[i] ? 0 : t[i]->base.format == PIPE_FORMAT_R8_UNORM || t[i]->base.format == PIPE_FORMAT_R16_UNORM ? 1 :
               t[i]->base.format == PIPE_FORMAT_R8G8_UNORM || t[i]->base.format == PIPE_FORMAT_R16G16_UNORM ? 2 : 0;
   }
   if (one[0] == 1 && one[1] == 2) {
      t[2] = NULL;
      return true;
   }
   return one[0] == 1 && one[1] == 1 && one[2] == 1;
}

/* From the numbers in the textures (0 to 1) to red, green and blue: matrix * (number - zeros) */
static void uwp_own_numbers(const struct vrend_resource *t, float matrix[9], float zeros[3])
{
   /* one step of 256: textures with 16 bits hold 10 or 12 bits in their upper part */
   const float step = t->base.format == PIPE_FORMAT_R16_UNORM ? 256.f / 65535 : 1.f / 255;
   /* not told: as Firefox does it, small films have the colours of old television */
   const int code = t->uwp_colours == 2 && t->uwp_h < 720 ? 6 : t->uwp_colours;
   const float kr = code == 5 || code == 6 ? .299f : code == 9 || code == 10 ? .2627f : .2126f;
   const float kb = code == 5 || code == 6 ? .114f : code == 9 || code == 10 ? .0593f : .0722f;
   const float kg = 1 - kr - kb, y = 1 / (219 * step), c = 1 / (224 * step);

   memcpy(matrix, (float[9]) { y, y, y, 0, -2 * kb * (1 - kb) / kg * c, 2 * (1 - kb) * c, 2 * (1 - kr) * c, -2 * kr * (1 - kr) / kg * c, 0 },
          9 * sizeof(float));
   memcpy(zeros, (float[3]) { 16 * step, 128 * step, 128 * step }, 3 * sizeof(float));
}

/* The slow way: all colours of a picture by the processor */
static bool uwp_own_convert(struct uwp_own *own, struct vrend_resource *t[3], const GLuint id[3])
{
   const int w = t[0]->base.width0, h = t[0]->base.height0, cw = t[1]->base.width0, ch = t[1]->base.height0;
   uint8_t *y = uwp_look_read(id[0], 0, w, h), *u = uwp_look_read(id[1], 0, cw, ch);
   const bool ok = y && u, half = cw < w && cw * 2 >= w;
   GLint bound = 0, pbo = 0;
   float m[9], zeros[3];
   int k[9];

   uwp_own_numbers(t[0], m, zeros);
   for (int i = 0; i < 9; i++)
      k[i] = (int)lroundf(m[i] * 256);
   for (int j = 0; ok && j < h; j++) {
      uint8_t *d = y + (size_t)j * w * 4;
      const uint8_t *a = u + (size_t)(j * ch / h) * cw * 4;

      for (int i = 0; i < w; i++, d += 4) {
         const int at = (half ? i >> 1 : i * cw / w) * 4, p = d[0] - 16, q = a[at] - 128, r = a[at + 1] - 128;

         d[0] = CLAMP((k[0] * p + k[3] * q + k[6] * r + 128) >> 8, 0, 255);
         d[1] = CLAMP((k[1] * p + k[4] * q + k[7] * r + 128) >> 8, 0, 255);
         d[2] = CLAMP((k[2] * p + k[5] * q + k[8] * r + 128) >> 8, 0, 255);
         d[3] = 255;
      }
   }
   if (ok) {
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
      glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
      if (pbo)
         glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
      if (own->rgb_w != w || own->rgb_h != h) {
         glDeleteTextures(1, &own->rgb);
         glGenTextures(1, &own->rgb);
         glBindTexture(GL_TEXTURE_2D, own->rgb);
         glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
         glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
         own->rgb_w = w;
         own->rgb_h = h;
      }
      glBindTexture(GL_TEXTURE_2D, own->rgb);
      glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, y);
      glBindTexture(GL_TEXTURE_2D, bound);
      if (pbo)
         glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);
   }
   free(y);
   free(u);
   return ok;
}

static uint8_t *uwp_own_try(const struct vrend_sub_context *sub, const struct pipe_draw_info *info, int w, int h);

/* Draws with the copy.  @id: the textures; @seen: only to look at it */
static bool uwp_own_use(const struct vrend_sub_context *sub, const struct pipe_draw_info *info, struct uwp_own *own, struct vrend_resource *t[3],
                        const GLuint id[3], uint8_t **seen, int seen_w, int seen_h)
{
   static const enum pipe_shader_type stage[2] = { PIPE_SHADER_VERTEX, PIPE_SHADER_FRAGMENT };
   const float w = t[0]->base.width0, h = t[0]->base.height0, cw = t[1]->base.width0, ch = t[1]->base.height0;
   const float all_w = t[0]->uwp_w ? t[0]->uwp_w : w, all_h = t[0]->uwp_h ? t[0]->uwp_h : h;
   const float all_cw = ceilf(all_w * cw / w), all_ch = ceilf(all_h * ch / h);
   const float inside[8] = { .5f / w, .5f / h, (all_w - .5f) / w, (all_h - .5f) / h,
                             .5f / cw, .5f / ch, (all_cw - .5f) / cw, (all_ch - .5f) / ch };
   GLint active = 0, bound = 0;
   float matrix[9], zeros[3];
   bool done;

   if (own->slow) {
      if (!uwp_own_convert(own, t, id))
         return false;
      glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
      glActiveTexture(GL_TEXTURE0 + own->unit);
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
      glBindTexture(GL_TEXTURE_2D, own->rgb);
   }
   glUseProgram(own->program);
   for (int i = 0; i < 2; i++)
      if (own->consts[i] >= 0 && sub->consts[stage[i]].consts && sub->shaders[stage[i]])
         glUniform4uiv(own->consts[i], sub->shaders[stage[i]]->sinfo.num_consts, sub->consts[stage[i]].consts);
   for (int i = 0; i < 3; i++)
      if (own->size[i] >= 0)
         glUniform2i(own->size[i], t[i] ? t[i]->base.width0 : 1, t[i] ? t[i]->base.height0 : 1);
   uwp_own_numbers(t[0], matrix, zeros);
   glUniformMatrix3fv(own->matrix, 1, GL_FALSE, matrix);
   glUniform3fv(own->zeros, 1, zeros);
   glUniform4fv(own->inside, 2, inside);
   glUniform2f(own->all, all_w / w, all_h / h);
   glUniform1i(own->three, t[2] != NULL);
   if (seen) {
      free(*seen);
      *seen = uwp_own_try(sub, info, seen_w, seen_h);
      done = *seen != NULL;
   } else {
      done = uwp_own_issue(sub, info);
   }
   glUseProgram(sub->prog->id.program);
   if (own->slow) {
      glBindTexture(GL_TEXTURE_2D, bound);
      glActiveTexture(active);
   }
   return done;
}

/* Draws into a texture of our own and reads it: what the program (that is in use) makes of the picture */
static uint8_t *uwp_own_try(const struct vrend_sub_context *sub, const struct pipe_draw_info *info, int w, int h)
{
   static const GLenum what[4] = { GL_SCISSOR_TEST, GL_BLEND, GL_DEPTH_TEST, GL_STENCIL_TEST };
   GLint fb = 0, bound = 0;
   GLfloat clear[4] = { 0 };
   GLboolean mask[4] = { 1, 1, 1, 1 }, on[4];
   GLuint my = 0, tex = 0;
   uint8_t *p = NULL;

   glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
   glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
   glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
   glGetBooleanv(GL_COLOR_WRITEMASK, mask);
   glGenTextures(1, &tex);
   glBindTexture(GL_TEXTURE_2D, tex);
   glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
   glBindTexture(GL_TEXTURE_2D, bound);
   glGenFramebuffers(1, &my);
   glBindFramebuffer(GL_DRAW_FRAMEBUFFER, my);
   glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
   for (int i = 0; i < 4; i++) {
      on[i] = glIsEnabled(what[i]);
      glDisable(what[i]);
   }
   glColorMask(1, 1, 1, 1);
   glClearColor(0, 0, 0, 0);
   if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
      glClear(GL_COLOR_BUFFER_BIT);
      if (uwp_own_issue(sub, info))
         p = uwp_look_read(tex, 0, w, h);
   }
   for (int i = 0; i < 4; i++)
      if (on[i])
         glEnable(what[i]);
   glColorMask(mask[0], mask[1], mask[2], mask[3]);
   glClearColor(clear[0], clear[1], clear[2], clear[3]);
   glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb);
   glDeleteFramebuffers(1, &my);
   glDeleteTextures(1, &tex);
   return p;
}

struct uwp_seen {
   unsigned dots;                       /* where something was drawn */
   int x0, y0, x1, y1, mean[3], differ; /* the place, the average colour, and how far the dots are from it */
};

static struct uwp_seen uwp_own_look(const uint8_t *p, int w, int h)
{
   struct uwp_seen s = { .x0 = w, .y0 = h };
   uint64_t sum[3] = { 0 }, away = 0;

   for (int y = 0; p && y < h; y++)
      for (int x = 0; x < w; x++) {
         const uint8_t *c = p + ((size_t)y * w + x) * 4;

         if (!c[3])
            continue;
         s.dots++;
         s.x0 = MIN2(s.x0, x);
         s.x1 = MAX2(s.x1, x + 1);
         s.y0 = MIN2(s.y0, y);
         s.y1 = MAX2(s.y1, y + 1);
         for (int k = 0; k < 3; k++)
            sum[k] += c[k];
      }
   if (!s.dots)
      return s;
   for (int k = 0; k < 3; k++)
      s.mean[k] = (int)(sum[k] / s.dots);
   for (int y = s.y0; y < s.y1; y++)
      for (int x = s.x0; x < s.x1; x++) {
         const uint8_t *c = p + ((size_t)y * w + x) * 4;

         for (int k = 0; c[3] && k < 3; k++)
            away += abs(c[k] - s.mean[k]);
      }
   s.differ = (int)(away / s.dots / 3);
   return s;
}

/* The test picture: @plane 0: brighter to the right; 1: more blue downwards; 2: less red to the right */
static inline int uwp_own_test(int plane, float x, float y)
{
   return (int)(!plane ? 40 + 160 * x : plane == 1 ? 64 + 128 * y : 192 - 128 * x);
}

/* How far a drawn test picture is from what it has to be, on average, when all of it can be seen; upside down is right, too */
static int uwp_own_error(const uint8_t *p, int w, const struct uwp_seen *s, struct vrend_resource *t[3])
{
   const float all_w = (t[0]->uwp_w ? t[0]->uwp_w : t[0]->base.width0) / (float)t[0]->base.width0;
   const float all_h = (t[0]->uwp_h ? t[0]->uwp_h : t[0]->base.height0) / (float)t[0]->base.height0;
   float m[9], zeros[3], step;
   uint64_t away[2] = { 0 };

   if (!p || !s->dots)
      return 255;
   uwp_own_numbers(t[0], m, zeros);
   step = zeros[0] / 16;
   for (int y = s->y0; y < s->y1; y++)
      for (int x = s->x0; x < s->x1; x++) {
         const uint8_t *c = p + ((size_t)y * w + x) * 4;
         const float fx = (x - s->x0 + .5f) / (s->x1 - s->x0) * all_w, fy = (y - s->y0 + .5f) / (s->y1 - s->y0);

         for (int turned = 0; c[3] && turned < 2; turned++) {
            const float a = (uwp_own_test(0, fx, 0) - 16) * step, b = (uwp_own_test(1, 0, (turned ? 1 - fy : fy) * all_h) - 128) * step;
            const float d = (uwp_own_test(2, fx, 0) - 128) * step;

            for (int k = 0; k < 3; k++)
               away[turned] += abs(c[k] - (int)(CLAMP(m[k] * a + m[k + 3] * b + m[k + 6] * d, 0, 1) * 255));
         }
      }
   return (int)(MIN2(away[0], away[1]) / s->dots / 3);
}

/* For the log, once: what the guest gave for this piece */
static void uwp_own_given(const struct vrend_sub_context *sub, const struct pipe_draw_info *info)
{
   char text[700] = "";
   int pos = 0;

   for (unsigned i = 0; sub->ve && i < sub->ve->count && pos < (int)sizeof(text) - 80; i++) {
      const struct vrend_vertex_element *e = &sub->ve->elements[i];
      const struct vrend_vertex_buffer *v = &sub->vbo[e->base.vertex_buffer_index];
      const struct vrend_resource *res = (const struct vrend_resource *)v->base.buffer;
      const float *f;

      if (!res || !e->base.instance_divisor || e->type != GL_FLOAT)
         continue;
      glBindBuffer(GL_COPY_READ_BUFFER, res->gl_id);
      f = glMapBufferRange(GL_COPY_READ_BUFFER, v->base.buffer_offset + e->base.src_offset + (size_t)v->base.stride * info->start_instance,
                           e->nr_chan * sizeof(float), GL_MAP_READ_BIT);
      if (!f)
         continue;
      pos += snprintf(text + pos, sizeof(text) - pos, "%s%u:", pos ? ", " : "", i);
      for (unsigned k = 0; k < e->nr_chan; k++)
         pos += snprintf(text + pos, sizeof(text) - pos, " %g", f[k]);
      glUnmapBuffer(GL_COPY_READ_BUFFER);
   }
   glBindBuffer(GL_COPY_READ_BUFFER, 0);
   virgl_error("video: numbers of this piece: %s\n", text);
}

/* For the log, once: what the dots get from the corners, what the textures hold there and what the program makes of it */
static void uwp_own_values(struct vrend_sub_context *sub, const struct pipe_draw_info *info, const char *vs, const char *renamed,
                           char place[3][64], const struct uwp_seen *s, int w, int h, const char *when)
{
   static const char start[] = "\nuniform highp int uwp_from;\nvoid main(void)\n{\n   uwp_main();\n   int k = int(gl_FragCoord.x) - uwp_from, c = k & 3;\n"
      "   vec4 made = fsout_c0;\n   uvec4 v = uvec4(0U);\n   k = k >> 2;\n";
   char *fs = calloc(strlen(renamed) + 4096, 1), names[12][40], text[700];
   const int from = s->x0 + 8, y = (s->y0 + s->y1) / 2;
   int n = 0, pos = 0;
   uint8_t *p = NULL;
   GLuint prog = 0;

   if (!fs || s->x1 - s->x0 < 80 || s->y1 - s->y0 < 8)
      goto out;
   strcat(strcpy(fs, renamed), start);
   for (const char *l = strstr(renamed, " in  vec4 "); l && n < 10; l = strstr(l + 1, " in  vec4 "))
      if (sscanf(l, " in vec4 %39[A-Za-z0-9_];", names[n]) == 1) {
         sprintf(fs + strlen(fs), "   if (k == %d) v = floatBitsToUint(%s);\n", n, names[n]);
         n++;
      }
   sprintf(fs + strlen(fs), "   if (k == %d) v = floatBitsToUint(vec4(texture(fssamp0, %s).x, texture(fssamp1, %s).xy, 0.0));\n"
           "   if (k == %d) v = floatBitsToUint(made);\n"
           "   uint u = c == 0 ? v.x : c == 1 ? v.y : c == 2 ? v.z : v.w;\n"
           "   fsout_c0 = vec4(uvec4(u >> 24, (u >> 16) & 255U, (u >> 8) & 255U, u & 255U)) / 255.0;\n}\n", n, place[0], place[1], n + 1);
   strcpy(names[n], "textures");
   strcpy(names[n + 1], "result");
   if (!(prog = uwp_own_link(sub->prog, vs, fs)))
      goto out;
   glUseProgram(prog);
   for (int i = 0; i < 2; i++) {
      const enum pipe_shader_type stage = i ? PIPE_SHADER_FRAGMENT : PIPE_SHADER_VERTEX;
      char name[16];
      GLint loc;

      snprintf(name, sizeof(name), "%sconst0", uwp_own_kind[i]);
      loc = glGetUniformLocation(prog, name);
      if (loc >= 0 && sub->consts[stage].consts && sub->shaders[stage])
         glUniform4uiv(loc, sub->shaders[stage]->sinfo.num_consts, sub->consts[stage].consts);
   }
   glUniform1i(glGetUniformLocation(prog, "uwp_from"), from);
   p = uwp_own_try(sub, info, w, h);
   glUseProgram(sub->prog->id.program);
   for (int i = 0; p && i < n + 2; i++) {
      const uint8_t *c = p + ((size_t)y * w + from + i * 4) * 4;

      pos += snprintf(text + pos, sizeof(text) - pos, "%s%s", i ? ", " : "", names[i]);
      for (int k = 0; k < 4 && pos < (int)sizeof(text) - 64; k++, c += 4)
         pos += snprintf(text + pos, sizeof(text) - pos, " %02x%02x%02x%02x", c[0], c[1], c[2], c[3]);
   }
   if (p)
      virgl_error("video: values for the dots, %s: %s\n", when, text);
out:
   if (prog)
      glDeleteProgram(prog);
   free(p);
   free(fs);
}

static void uwp_colour_corner(bool first);

/* The first draw of such a program: is its picture one colour only, and does our own one work? */
static bool uwp_own_check(struct vrend_sub_context *sub, const struct pipe_draw_info *info, struct uwp_own *own, struct vrend_resource *t[3])
{
   const struct vrend_linked_shader_program *prog = sub->prog;
   const struct vrend_surface *to = sub->nr_cbufs ? sub->surf[0] : NULL;
   const char *env = getenv("UWP_OWN_COLOURS");                         /* for tests: 1 as if the guest's program was wrong, 2 our own one, too */
   const int pretend = env ? atoi(env) : 0;
   GLuint test[3] = { 0 };
   GLint unit[3] = { 0 }, bound[3] = { 0 }, active = 0, pbo = 0;
   uint8_t *theirs = NULL, *ours = NULL;
   struct uwp_seen a = { 0 }, b = { 0 };
   struct uwp_own best = { 0 };
   char *vs = NULL, *fs = NULL, *vs2 = NULL, *fs2 = NULL, *m, place[3][64] = { "" };
   const char *zyxw;
   int w, h, error, least = 256;
   bool part = false;

   if (!to || !to->texture || to->texture->target != GL_TEXTURE_2D)
      return false;
   for (int i = 0; i < 3 && t[i]; i++) {
      char name[16];
      GLint loc;

      snprintf(name, sizeof(name), "fssamp%d", i);
      loc = glGetUniformLocation(prog->id.program, name);
      if (loc < 0)
         return false;
      glGetUniformiv(prog->id.program, loc, &unit[i]);
   }
   w = u_minify(to->texture->base.width0, to->level);
   h = u_minify(to->texture->base.height0, to->level);
   for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++)
      ;
   glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
   glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
   if (pbo)
      glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
   glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
   glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
   for (int i = 0; i < 3 && t[i]; i++) {
      const int tw = t[i]->base.width0, th = t[i]->base.height0, n = i == 1 && !t[2] ? 2 : 1;
      uint8_t *data = malloc((size_t)tw * th * n), *d = data;

      for (int y = 0; data && y < th; y++)
         for (int x = 0; x < tw; x++)
            for (int k = 0; k < n; k++)
               *d++ = uwp_own_test(i + k, (float)x / tw, (float)y / th);
      glActiveTexture(GL_TEXTURE0 + unit[i]);
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound[i]);
      glGenTextures(1, &test[i]);
      glBindTexture(GL_TEXTURE_2D, test[i]);
      glTexStorage2D(GL_TEXTURE_2D, 1, n == 2 ? GL_RG8 : GL_R8, tw, th);
      if (data)
         glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tw, th, n == 2 ? GL_RG : GL_RED, GL_UNSIGNED_BYTE, data);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      free(data);
   }
   glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
   if (pbo)
      glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);

   theirs = uwp_own_try(sub, info, w, h);
   a = uwp_own_look(theirs, w, h);
   virgl_error("video: test picture with the program's colours: %u dots, on average %d %d %d, they differ by %d, error %d%s (%d corners, %d pieces from %d on)\n",
               a.dots, a.mean[0], a.mean[1], a.mean[2], a.differ, uwp_own_error(theirs, w, &a, t), a.dots && a.differ < 3 ? ": WRONG" : "",
               info->count, info->instance_count, info->start_instance);
   own->later = a.dots < 256;
   if (own->later || (a.differ >= 3 && !pretend))
      goto out;

   vs = uwp_own_text(prog->ss[PIPE_SHADER_VERTEX]);
   fs = uwp_own_text(prog->ss[PIPE_SHADER_FRAGMENT]);
   if (!vs || !fs || !(m = strstr(fs, "void main(void)")) || !uwp_own_place(fs, 0, place[0], sizeof(place[0])) ||
       !uwp_own_place(fs, 1, place[1], sizeof(place[1])) || !(fs2 = calloc(strlen(fs) + 4096, 1))) {
      virgl_error("video: own colours are not possible: the program is unknown (%s, %s)\n", place[0], place[1]);
      goto out;
   }
   if (!uwp_own_place(fs, 2, place[2], sizeof(place[2])))
      place[2][0] = 0;
   zyxw = strstr(fs, "fsout_c0.zyxw") ? ".zyxw" : "";
   memcpy(fs2, fs, m - fs);
   strcat(strcat(fs2, "void uwp_main(void)"), m + strlen("void main(void)"));
   uwp_own_given(sub, info);
   uwp_own_values(sub, info, vs, fs2, place, &a, w, h, "last corner");
   uwp_colour_corner(true);
   uwp_own_values(sub, info, vs, fs2, place, &a, w, h, "first corner");
   free(ours);
   ours = uwp_own_try(sub, info, w, h);
   b = uwp_own_look(ours, w, h);
   virgl_error("video: with the first corner: on average %d %d %d, they differ by %d, error %d\n", b.mean[0], b.mean[1], b.mean[2], b.differ,
               uwp_own_error(ours, w, &b, t));
   uwp_colour_corner(sub->hw_rs_state.flatshade_first);

   vs2 = uwp_own_corners(vs, place[0], &part);
   if (uwp_own_solid(fs))
      fs2[m - fs] = 0;
   m = fs2 + strlen(fs2);
   own->unit = unit[0];
   /*
    * The colours from our own program at the places of the guest's one, then at our own ones; then both with colours from the
    * processor.  The first one without fault is taken, else the best.
    */
   for (int way = 0; vs2 && way < (t[2] ? 1 : 4) && least > 12; way++) {
      static const char mine[] = "uwp_place * uwp_all";
      const bool slow = way > 1, ours_place = way & 1;

      if ((ours_place && !part) || pretend > 1 + way)
         continue;
      sprintf(m, "\nuniform highp mat3 uwp_matrix;\nuniform highp vec3 uwp_zeros;\nuniform highp vec4 uwp_inside[2];\nuniform highp vec2 uwp_all;\n"
              "uniform highp int uwp_three;\n%svoid main(void)\n{\n%s   vec3 c = texture(fssamp0, clamp(%s, uwp_inside[0].xy, uwp_inside[0].zw)).xyz;\n",
              part ? "smooth in highp vec2 uwp_place;\n" : "",
              uwp_own_solid(fs) ? "   float a = 1.0;\n" : "   uwp_main();\n   float a = clamp(fsout_c0.w, 0.0, 1.0);\n", ours_place ? mine : place[0]);
      if (!slow) {
         sprintf(m + strlen(m), "   c.yz = texture(fssamp1, clamp(%s, uwp_inside[1].xy, uwp_inside[1].zw)).xy;\n", ours_place ? mine : place[1]);
         if (place[2][0] && !ours_place)
            sprintf(m + strlen(m), "   if (uwp_three != 0)\n"
                    "      c.z = texture(fssamp2, clamp(%s, uwp_inside[1].xy, uwp_inside[1].zw)).x;\n", place[2]);
         strcat(m, "   c = clamp(uwp_matrix * (c - uwp_zeros), 0.0, 1.0);\n");
      }
      sprintf(m + strlen(m), "   fsout_c0 = vec4(c * a, a)%s;\n}\n", zyxw);
      own->slow = slow;
      own->two = ours_place || slow;
      if (!(own->program = uwp_own_link(prog, vs2, fs2)))
         continue;
      own->matrix = glGetUniformLocation(own->program, "uwp_matrix");
      own->zeros = glGetUniformLocation(own->program, "uwp_zeros");
      own->inside = glGetUniformLocation(own->program, "uwp_inside");
      own->all = glGetUniformLocation(own->program, "uwp_all");
      own->three = glGetUniformLocation(own->program, "uwp_three");
      for (int i = 0; i < 3; i++) {
         char name[16];

         snprintf(name, sizeof(name), "uwp_size%d", i);
         own->size[i] = glGetUniformLocation(own->program, name);
      }
      for (int i = 0; i < 2; i++) {
         char name[16];

         snprintf(name, sizeof(name), "%sconst0", uwp_own_kind[i]);
         own->consts[i] = glGetUniformLocation(own->program, name);
      }
      uwp_own_use(sub, info, own, t, test, &ours, w, h);
      b = uwp_own_look(ours, w, h);
      error = uwp_own_error(ours, w, &b, t);
      if (pretend && ours && theirs && b.dots) {
         uint64_t away = 0;
         int most = 0;

         for (size_t i = 0; i < (size_t)w * h * 4; i++) {
            away += abs(ours[i] - theirs[i]);
            most = MAX2(most, abs(ours[i] - theirs[i]));
         }
         virgl_error("video: own colours against the program's: %.2f on average, at most %d\n", (double)away / b.dots / 3, most);
      }
      virgl_error("video: test picture with colours from %s, places from %s: %u dots, on average %d %d %d, they differ by %d, error %d%s\n",
                  slow ? "the processor" : "our own program", ours_place ? "us" : "the program", b.dots, b.mean[0], b.mean[1], b.mean[2],
                  b.differ, error, b.differ < 3 ? ": WRONG, too" : "");
      if (b.differ >= 3 && error < least) {
         if (best.program)
            glDeleteProgram(best.program);
         best = *own;
         least = error;
      } else {
         glDeleteProgram(own->program);
      }
      own->program = 0;
   }
   if (best.program) {
      best.rgb = own->rgb;
      best.rgb_w = own->rgb_w;
      best.rgb_h = own->rgb_h;
      *own = best;
      virgl_error("video: from now on the colours come from %s\n", own->slow ? "the processor" : "our own program");
   }
out:
   for (int i = 0; i < 3 && t[i]; i++) {
      glActiveTexture(GL_TEXTURE0 + unit[i]);
      glBindTexture(GL_TEXTURE_2D, bound[i]);
      glDeleteTextures(1, &test[i]);
   }
   glActiveTexture(active);
   for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++)
      ;
   free(theirs);
   free(ours);
   free(vs);
   free(fs);
   free(vs2);
   free(fs2);
   return own->program != 0;
}

static void uwp_own_free(struct vrend_linked_shader_program *prog)
{
   if (prog->uwp_own && prog->uwp_own->program)
      glDeleteProgram(prog->uwp_own->program);
   if (prog->uwp_own && prog->uwp_own->rgb)
      glDeleteTextures(1, &prog->uwp_own->rgb);
   free(prog->uwp_own);
   prog->uwp_own = NULL;
}

/* True: this draw is done */
static bool uwp_own_draw(struct vrend_sub_context *sub, const struct pipe_draw_info *info)
{
   struct vrend_linked_shader_program *prog = sub->prog;
   struct vrend_resource *t[3];

   if (!prog->uwp_own) {
      /* Firefox's program is known by the numbers of the colours in videos: 16, 128, 235, 240 */
      char *vs = !prog->is_pipeline && prog->ss[PIPE_SHADER_VERTEX] && prog->ss[PIPE_SHADER_FRAGMENT] && !prog->ss[PIPE_SHADER_GEOMETRY] ?
                 uwp_own_text(prog->ss[PIPE_SHADER_VERTEX]) : NULL;

      if (vs && strstr(vs, "16U,128U,235U,240U"))
         prog->uwp_own = calloc(1, sizeof(*prog->uwp_own));
      free(vs);
      if (!prog->uwp_own) {
         prog->uwp_own_no = true;
         return false;
      }
   }
   if (!uwp_own_planes(sub, t) || (prog->uwp_own->two && t[2]))
      return false;
   if (!prog->uwp_own->program) {
      const unsigned n = ++prog->uwp_own->draws;

      if (n & (n - 1))
         return false;
      if (!uwp_own_check(sub, info, prog->uwp_own, t)) {
         if (!prog->uwp_own->later) {
            uwp_own_free(prog);
            prog->uwp_own_no = true;
         }
         return false;
      }
   }
   return uwp_own_use(sub, info, prog->uwp_own, t, (GLuint[3]) { t[0]->gl_id, t[1]->gl_id, t[2] ? t[2]->gl_id : 0 }, NULL, 0, 0);
}
