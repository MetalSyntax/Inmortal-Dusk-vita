/**
 * @file accent_font.c
 * @brief Accented letters (á é í ó ú à â ê ô ã õ ü ñ ç + uppercase, ¿ ¡) for
 *        the translated text, drawn in the game's own font style.
 *
 * The engine draws every string through DrawStringLen(): bytes < 0x80 go to
 * xFont_ASCiiDraw (12 px advance), byte pairs >= 0x80 are EUC-KR Hangul
 * (18 px). Translations encode accented letters as codes from the KS X 1001
 * user-defined row 0xC9A1.. (never used by Korean text; the stock Hangul
 * path draws nothing for it). DrawStringLen and StrWidth are replaced by
 * faithful C copies that draw those codes from a small glyph sheet built at
 * runtime from the game's own font image (m_ifont): the base letter's pixels
 * plus a 2 px stroke accent, and ¿ ¡ as the font's ? ! rotated 180 degrees.
 * Drawing goes through the game's drawFontImage, so color/alpha are
 * identical to the stock glyphs.
 *
 * If the expected code isn't found the hooks are not installed and java.c
 * folds the codes back to plain ASCII letters (accent_font_active() == 0).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <so_util/so_util.h>
#include "utils/logger.h"

extern so_module so_mod;

#define ACC_FIRST 0xC9A1
// Must match ACCENTS in scripts/txt_lang.py (same order).
static const char acc_base[] = "aeiouaaeoaouncAEIOUAAEOAOUNC?!";
enum { A_ACUTE, A_GRAVE, A_CIRC, A_TILDE, A_DIAER, A_CEDIL, A_FLIP };
static const uint8_t acc_kind[] = {
    A_ACUTE, A_ACUTE, A_ACUTE, A_ACUTE, A_ACUTE, A_GRAVE, A_CIRC, A_CIRC, A_CIRC,
    A_TILDE, A_TILDE, A_DIAER, A_TILDE, A_CEDIL,
    A_ACUTE, A_ACUTE, A_ACUTE, A_ACUTE, A_ACUTE, A_GRAVE, A_CIRC, A_CIRC, A_CIRC,
    A_TILDE, A_TILDE, A_DIAER, A_TILDE, A_CEDIL,
    A_FLIP, A_FLIP,
};
#define ACC_COUNT (int)(sizeof(acc_kind))
_Static_assert(sizeof(acc_kind) == sizeof(acc_base) - 1, "accent tables out of sync");

// 3-row marks, 10 columns, same 2 px stroke as the font
static const char *marks[][3] = {
    [A_ACUTE] = {"......##..", ".....##...", "....##...."},
    [A_GRAVE] = {"..##......", "...##.....", "....##...."},
    [A_CIRC] = {"....##....", "...####...", "..##..##.."},
    [A_TILDE] = {".####..##.", ".##..####.", ".........."},
    [A_DIAER] = {"..........", "..##..##..", "..##..##.."},
    [A_CEDIL] = {"....##....", ".....##...", "...###...."},
};

#define CELL_W 10
#define CELL_H 24 // 4 rows above the stock glyph top for uppercase accents
#define TOP 4

static void (*SetAlign)(int *, int *, int, int, int);
static void (*xFont_ASCiiDraw)(int, int, int, int, int);
static void (*xFont_HangulDraw)(int, int, int, int, int, int);
static void (*drawFontImage)(int, int, void *, int, int, int, int, int, int);
static short **m_ifont;
static int *m_nAlpha, *m_nColor;
static short *sheet; // built on first use (after Init_NFont loaded m_ifont); drawFontImage image: short w, h, data offset, 0; then 8-bit pixels
static int active;

int accent_font_active(void) { return active; }

static int acc_index(int code) {
  int i = code - ACC_FIRST;
  return i >= 0 && i < ACC_COUNT ? i : -1;
}

/** Builds the sheet from m_ifont: 380x128, lowercase row y=90 (20 rows),
 *  uppercase y=74 (16 rows), punctuation y=110 (18 rows), 10 px cells. */
static int build_sheet(void) {
  const short *f = *m_ifont;
  if (!f || f[0] != 380 || f[1] != 128)
    return 0;
  const uint8_t *src = (const uint8_t *)f + f[2];
  int w = ACC_COUNT * CELL_W;
  sheet = calloc(1, 8 + w * CELL_H);
  if (!sheet)
    return 0;
  sheet[0] = w;
  sheet[1] = CELL_H;
  sheet[2] = 8;
  uint8_t *dst = (uint8_t *)sheet + 8, ink = 1;
  for (int i = 0; i < ACC_COUNT; i++) {
    char b = acc_base[i];
    int lower = b >= 'a', sx, sy, h, k = acc_kind[i];
    if (k == A_FLIP) {
      sx = b == '?' ? 210 : 10, sy = 110, h = 18;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < CELL_W; x++)
          dst[(TOP + y) * w + i * CELL_W + x] = src[(sy + h - 1 - y) * f[0] + sx + CELL_W - 1 - x];
      continue;
    }
    sx = (b - (lower ? 'a' : 'A')) * CELL_W, sy = lower ? 90 : 74, h = lower ? 20 : 16;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < CELL_W; x++)
        dst[(TOP + y) * w + i * CELL_W + x] = src[(sy + y) * f[0] + sx + x];
    if (b == 'i') // drop the dot (glyph rows 0..3) before the accent
      for (int y = 0; y < 4; y++)
        memset(&dst[(TOP + y) * w + i * CELL_W], 0, CELL_W);
    // mark rows: lowercase use glyph rows 0..2, uppercase the 4 rows above,
    // cedilla goes under the glyph
    int my = k != A_CEDIL ? (lower ? TOP : 0) : lower ? TOP + 16 : TOP + h;
    for (int r = 0; r < 3; r++)
      for (int x = 0; x < CELL_W; x++)
        if (marks[k][r][x] == '#' && my + r < CELL_H)
          dst[(my + r) * w + i * CELL_W + x] = ink;
  }
  return 1;
}

static int my_StrWidth(const char *s) {
  int n = strlen(s), w = 0;
  for (int i = 0; i < n;) {
    if ((signed char)s[i] >= 0) {
      i++, w += 12;
    } else {
      w += acc_index(((uint8_t)s[i] << 8) | (uint8_t)s[i + 1]) >= 0 ? 12 : 18;
      i += 2;
    }
  }
  return w;
}

/** C copy of DrawStringLen (thumb @0x67740), plus the accent codes. */
static void my_DrawStringLen(int x, int y, const char *str, int align, int start, int len) {
  const uint8_t *s = (const uint8_t *)str;
  int bx = x, by = y, n, cx = 0;
  SetAlign(&bx, &by, my_StrWidth(str), 22, align);
  n = strlen(str);
  if (len > 0 && len < n)
    n = len + 1;
  for (int i = start; i < n;) {
    if (s[i] < 0x80) {
      xFont_ASCiiDraw(cx, 0, s[i], bx, by);
      i++, cx += 12;
      continue;
    }
    int code = (s[i] << 8) | s[i + 1], a = acc_index(code);
    if (a >= 0 && !sheet && !build_sheet())
      a = -2; // font image not as expected: plain base letter
    if (a == -2) {
      xFont_ASCiiDraw(cx, 0, acc_base[code - ACC_FIRST], bx, by);
      cx += 12;
    } else if (a >= 0) {
      drawFontImage(cx, 2 - TOP, sheet, a * CELL_W, 0, CELL_W, CELL_H, bx, by);
      cx += 12;
    } else {
      xFont_HangulDraw(0, cx, 0, (short)code, bx, by);
      cx += 18;
    }
    i += 2;
  }
  *m_nAlpha = 0;
  *m_nColor = 0;
}

/** Called from so_patch() before the caches are flushed. */
void accent_font_install(void) {
  static const uint16_t dsl_head[] = {0xb5f0, 0x465f, 0x4656, 0x464d};
  static const uint16_t sw_head[] = {0xb510, 0x1c04};
  uintptr_t dsl = so_symbol(&so_mod, "DrawStringLen"), sw = so_symbol(&so_mod, "StrWidth");
  SetAlign = (void *)so_symbol(&so_mod, "SetAlign");
  xFont_ASCiiDraw = (void *)so_symbol(&so_mod, "xFont_ASCiiDraw");
  xFont_HangulDraw = (void *)so_symbol(&so_mod, "xFont_HangulDraw");
  drawFontImage = (void *)so_symbol(&so_mod, "drawFontImage");
  m_ifont = (short **)so_symbol(&so_mod, "m_ifont");
  m_nAlpha = (int *)so_symbol(&so_mod, "m_nAlpha");
  m_nColor = (int *)so_symbol(&so_mod, "m_nColor");
  if (!dsl || !sw || !SetAlign || !xFont_ASCiiDraw || !xFont_HangulDraw || !drawFontImage ||
      !m_ifont || !m_nAlpha || !m_nColor ||
      memcmp((void *)(dsl & ~1), dsl_head, sizeof(dsl_head)) ||
      memcmp((void *)(sw & ~1), sw_head, sizeof(sw_head))) {
    l_warn("[FONT] unexpected libaist-jni.so, accents fall back to ASCII");
    return;
  }
  hook_thumb(dsl, (uintptr_t)&my_DrawStringLen);
  hook_thumb(sw, (uintptr_t)&my_StrWidth);
  active = 1;
  l_info("[FONT] accent glyph hooks installed");
}
