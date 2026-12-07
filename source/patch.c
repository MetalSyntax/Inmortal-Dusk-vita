/*
 * Copyright (C) 2023 Volodymyr Atamanenko
 *
 * This software may be modified and distributed under the terms
 * of the MIT license. See the LICENSE file for details.
 */

/**
 * @file  patch.c
 * @brief Patching some of the .so internal functions or bridging them to native
 *        for better compatibility.
 */

#include <kubridge.h>
#include <so_util/so_util.h>
#include "menu.h"

extern so_module so_mod;
extern void accent_font_install(void);

static so_hook draw_ui_keypad_hook;
static so_hook draw_game_ui_hook;
static so_hook drawImage_hook;
static volatile int in_draw_game_ui = 0;

typedef struct { uint32_t w[16]; } draw_ctx16_t;

static int draw_ui_keypad_patched(void *ui, int mode) {
    if (!menu_vbuttons_visible())
        return 0;
    return SO_CONTINUE(int, draw_ui_keypad_hook, ui, mode);
}

static int draw_game_ui_patched(void *a0, void *a1, void *a2, void *a3) {
    in_draw_game_ui = 1;
    int r = SO_CONTINUE(int, draw_game_ui_hook, a0, a1, a2, a3);
    in_draw_game_ui = 0;
    return r;
}

static int drawImage_patched(draw_ctx16_t ctx, void *img, int x, int y,
                             int a1, int a2, int a3, int a4, int a5) {
    if (in_draw_game_ui && !menu_vbuttons_visible() && y >= 230)
        return 0;
    return SO_CONTINUE(int, drawImage_hook, ctx, img, x, y, a1, a2, a3, a4, a5);
}

void so_patch(void) {
    accent_font_install(); // accented glyphs for the translations (accent_font.c)
    uintptr_t draw_keypad = (uintptr_t)so_symbol(&so_mod, "draw_ui_keypad");
    if (draw_keypad)
        draw_ui_keypad_hook = hook_addr(draw_keypad, (uintptr_t)&draw_ui_keypad_patched);
    uintptr_t draw_gui = (uintptr_t)so_symbol(&so_mod, "draw_game_ui");
    if (draw_gui)
        draw_game_ui_hook = hook_addr(draw_gui, (uintptr_t)&draw_game_ui_patched);
    uintptr_t draw_img = (uintptr_t)so_symbol(&so_mod, "drawImage");
    if (draw_img)
        drawImage_hook = hook_addr(draw_img, (uintptr_t)&drawImage_patched);
}
