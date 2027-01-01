/* SPDX-License-Identifier: GPL-3.0-or-later
 * picture.c - the decoder's pictures into the video area of the page, with OpenGL ES 2 inside Qt's afterRendering (the kit's
 * on_draw). After the picture part of Senstream's core/draw.c (mackattack3k), which has it from Android Auto+ (aaayd), src/screen.c;
 * GPL-3.0. Every setting of Qt's is put back; no OpenGL function that takes a float is called (the unit's libraries want floats in
 * other registers than this compiler puts them). */
#include "unit.h"
#include "player.h"

enum {
  TRIANGLE_STRIP = 5, UNSIGNED_BYTE = 0x1401, FLOAT = 0x1406, LUMINANCE = 0x1909, LUMINANCE_ALPHA = 0x190A, TEXTURE_2D = 0x0DE1, LINEAR = 0x2601,
  CLAMP = 0x812F, MAG = 0x2800, MIN = 0x2801, WRAP_S = 0x2802, WRAP_T = 0x2803, BLEND = 0x0BE2, DEPTH = 0x0B71, SCISSOR = 0x0C11, CULL = 0x0B44,
  STENCIL = 0x0B90, PROGRAM = 0x8B8D, ARRAY_BUFFER = 0x8892, ARRAY_BINDING = 0x8894, TEXTURE0 = 0x84C0, ACTIVE = 0x84E0, TEX_BINDING = 0x8069,
  ATTRIB_ENABLED = 0x8622, FRAGMENT = 0x8B30, VERTEX = 0x8B31, COMPILED = 0x8B81, LINKED = 0x8B82, ALIGNMENT = 0x0CF5
};
#define GL(X) \
  X(unsigned, CreateShader, (unsigned)) X(void, ShaderSource, (unsigned, int, const char *const *, const int *)) X(void, CompileShader, (unsigned)) \
  X(void, GetShaderiv, (unsigned, unsigned, int *)) X(unsigned, CreateProgram, (void)) X(void, AttachShader, (unsigned, unsigned)) \
  X(void, BindAttribLocation, (unsigned, unsigned, const char *)) X(void, LinkProgram, (unsigned)) X(void, GetProgramiv, (unsigned, unsigned, int *)) \
  X(void, UseProgram, (unsigned)) X(int, GetUniformLocation, (unsigned, const char *)) X(void, Uniform1i, (int, int)) \
  X(void, GenTextures, (int, unsigned *)) X(void, BindTexture, (unsigned, unsigned)) X(void, ActiveTexture, (unsigned)) \
  X(void, TexParameteri, (unsigned, unsigned, int)) X(void, PixelStorei, (unsigned, int)) \
  X(void, TexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) \
  X(void, TexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) \
  X(void, GetIntegerv, (unsigned, int *)) X(unsigned char, IsEnabled, (unsigned)) \
  X(void, Enable, (unsigned)) X(void, Disable, (unsigned)) X(void, BindBuffer, (unsigned, unsigned)) X(void, GetVertexAttribiv, (unsigned, unsigned, int *)) \
  X(void, EnableVertexAttribArray, (unsigned)) X(void, DisableVertexAttribArray, (unsigned)) \
  X(void, VertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *)) X(void, DrawArrays, (unsigned, int, int)) X(unsigned, GetError, (void))
#define X(ret, name, args) static ret (*gl##name) args;
GL(X)
#undef X

static int loaded, broken, ready, tex_w, tex_h;
static unsigned program, texture[2];
static u32 upload_ms;
u32 picture_upload_ms(void) { return upload_ms; }
void picture_upload_clear(void) { upload_ms = 0; }

static int load(void)
{
  HANDLE dll = dll_load("libGLESv2.dll");
#define X(ret, name, args) if (!(gl##name = (ret (*) args)dll_function(dll, "gl" #name))) return 0;
  GL(X)
#undef X
  return 1;
}

#define PRECISE "#ifdef GL_ES\nprecision highp float;\n#endif\n"
static const char vertex_text[] = PRECISE "attribute vec4 p; varying vec2 v; void main() { v = p.zw; gl_Position = vec4(p.x / 384.0 - 1.0, 1.0 - p.y / 512.0, 0.0, 1.0); }";
static const char fragment_text[] =                    /* BT.601, 16 to 235 */
  PRECISE "uniform sampler2D y; uniform sampler2D c; varying vec2 v;"
  "void main() { float l = (texture2D(y, v).r - 0.0627) * 1.1644; vec2 d = texture2D(c, v).ra - 0.502;"
  " gl_FragColor = vec4(l + 1.596 * d.y, l - 0.3918 * d.x - 0.813 * d.y, l + 2.0172 * d.x, 1.0); }";

static unsigned shader(unsigned kind, const char *text)
{
  unsigned s = glCreateShader(kind);
  int ok = 0;
  glShaderSource(s, 1, &text, 0);
  glCompileShader(s);
  glGetShaderiv(s, COMPILED, &ok);
  if (!ok) LOGE("[picture] a shader does not compile");
  return ok ? s : 0;
}
static int set_up(void)
{
  unsigned v = shader(VERTEX, vertex_text), f = shader(FRAGMENT, fragment_text);
  int ok = 0;
  if (!v || !f) return 0;
  program = glCreateProgram();
  glAttachShader(program, v);
  glAttachShader(program, f);
  glBindAttribLocation(program, 0, "p");
  glLinkProgram(program);
  glGetProgramiv(program, LINKED, &ok);
  if (!ok) { LOGE("[picture] the program does not link"); return 0; }
  glUseProgram(program);
  glUniform1i(glGetUniformLocation(program, "y"), 0);
  glUniform1i(glGetUniformLocation(program, "c"), 1);
  glGenTextures(2, texture);
  for (int i = 0; i < 2; i++) {
    glBindTexture(TEXTURE_2D, texture[i]);
    glTexParameteri(TEXTURE_2D, MIN, LINEAR); glTexParameteri(TEXTURE_2D, MAG, LINEAR);
    glTexParameteri(TEXTURE_2D, WRAP_S, CLAMP); glTexParameteri(TEXTURE_2D, WRAP_T, CLAMP);
  }
  LOG("[picture] ready");
  return 1;
}

/* the picture for player_clock() into x, y, w, h of the window (768 x 1024), as large as it fits, in the middle */
void picture_draw(int x, int y, int w, int h)
{
  static const unsigned unwanted[] = { SCISSOR, STENCIL, DEPTH, CULL };
  int pw = 0, ph = 0, fresh = 0, prog, buffer, unit, bound, bound1, align, attrib;
  int were_on = 0;
  unsigned char blend;
  const u8 *uv = 0, *luma;
  if (broken || w <= 0 || h <= 0) return;
  if (!loaded) { loaded = 1; if (!load()) { broken = 1; LOGE("[picture] OpenGL ES is not there: no picture"); return; } }
  luma = video_take(player_clock(), &uv, &pw, &ph, &fresh);
  if (!luma || pw <= 0 || ph <= 0) return;

  glGetIntegerv(PROGRAM, &prog);
  glGetIntegerv(ARRAY_BINDING, &buffer);
  glGetIntegerv(ACTIVE, &unit);
  glGetIntegerv(ALIGNMENT, &align);
  glActiveTexture(TEXTURE0 + 1); glGetIntegerv(TEX_BINDING, &bound1);
  glActiveTexture(TEXTURE0); glGetIntegerv(TEX_BINDING, &bound);
  glGetVertexAttribiv(0, ATTRIB_ENABLED, &attrib);
  for (int k = 0; k < 4; k++) if (glIsEnabled(unwanted[k])) { were_on |= 1 << k; glDisable(unwanted[k]); }
  if ((blend = glIsEnabled(BLEND))) glDisable(BLEND);

  if (!ready) { while (glGetError()) {} ready = set_up(); if (!ready || glGetError()) { broken = 1; LOGE("[picture] OpenGL refused: no picture"); } }
  if (!broken) {
    int sar_w = 1, sar_h = 1;
    video_sar_of(&sar_w, &sar_h);
    /* Fit the display shape. A 16:9 picture with square samples stays 16:9. 720x576 uses the stream aspect. */
    float dw = (float)pw * (float)sar_w, dh = (float)ph * (float)sar_h;
    float fw = (float)w, fh = fw * dh / dw;
    if (fh > (float)h) { fh = (float)h; fw = fh * dw / dh; }
    float l = (float)x + ((float)w - fw) / 2, t = (float)y + ((float)h - fh) / 2;
    float at[16] = { l, t, 0, 0, l + fw, t, 1, 0, l, t + fh, 0, 1, l + fw, t + fh, 1, 1 };
    int news = pw != tex_w || ph != tex_h;
    u32 upload_at = 0;
    glBindBuffer(ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glUseProgram(program);
    glPixelStorei(ALIGNMENT, 1);
    if (news || fresh) upload_at = GetTickCount();
    glActiveTexture(TEXTURE0 + 1);
    glBindTexture(TEXTURE_2D, texture[1]);
    if (news) glTexImage2D(TEXTURE_2D, 0, LUMINANCE_ALPHA, pw / 2, ph / 2, 0, LUMINANCE_ALPHA, UNSIGNED_BYTE, uv);
    else if (fresh) glTexSubImage2D(TEXTURE_2D, 0, 0, 0, pw / 2, ph / 2, LUMINANCE_ALPHA, UNSIGNED_BYTE, uv);
    glActiveTexture(TEXTURE0);
    glBindTexture(TEXTURE_2D, texture[0]);
    if (news) glTexImage2D(TEXTURE_2D, 0, LUMINANCE, pw, ph, 0, LUMINANCE, UNSIGNED_BYTE, luma);
    else if (fresh) glTexSubImage2D(TEXTURE_2D, 0, 0, 0, pw, ph, LUMINANCE, UNSIGNED_BYTE, luma);
    if (news || fresh) upload_ms = GetTickCount() - upload_at;
    if (fresh) player_shown();
    if (news) LOG("[picture] %dx%d into %d,%d %dx%d", pw, ph, x, y, w, h);
    tex_w = pw; tex_h = ph;
    glVertexAttribPointer(0, 4, FLOAT, 0, 16, at);
    glDrawArrays(TRIANGLE_STRIP, 0, 4);
  }

  glActiveTexture(TEXTURE0 + 1); glBindTexture(TEXTURE_2D, (unsigned)bound1);
  glActiveTexture(TEXTURE0); glBindTexture(TEXTURE_2D, (unsigned)bound);
  glActiveTexture((unsigned)unit);
  glPixelStorei(ALIGNMENT, align);
  glUseProgram((unsigned)prog);
  glBindBuffer(ARRAY_BUFFER, (unsigned)buffer);
  if (!attrib) glDisableVertexAttribArray(0);
  for (int k = 0; k < 4; k++) if (were_on & 1 << k) glEnable(unwanted[k]);
  if (blend) glEnable(BLEND);
}
