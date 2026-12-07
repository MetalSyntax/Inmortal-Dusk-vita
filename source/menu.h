/**
 * @file menu.h
 * @brief Start+Select extras menu powered by shared menu-extras-vita (vita_menu).
 */
#ifndef IMMORTALDUSK_MENU_H
#define IMMORTALDUSK_MENU_H

#include <stdint.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <vitaGL.h>

enum { FPS_AUTO, FPS_ORIGINAL, FPS_60, FPS_MODE_COUNT };

typedef struct {
  const char *key, *label;
  int x, y;     /**< simulated touch point on the 800x480 game screen */
  uint32_t def; /**< default SCE_CTRL_* binding */
} MenuAction;

extern const MenuAction menu_actions[];
extern const int menu_action_count;
extern uint32_t menu_binding[];
extern int menu_fps_mode;

void menu_init(void);
const char *menu_lang_dir(void);
int menu_lang(void);
int menu_aspect(void);
int menu_filter_nearest(void);
int menu_stick_dpad(void);
int menu_stick_deadzone(void);
int menu_vbuttons_visible(void);
void menu_toggle_vbuttons(void);
SceGxmMultisampleMode menu_msaa_mode(void);

uint32_t menu_read_pad(const SceCtrlData *pad);
int menu_active(void);
int menu_previewing(void);
void menu_open(const uint16_t *frame);
int menu_update(uint32_t held, uint32_t pressed, const SceTouchData *touch);
void menu_render(void);
void menu_mark_stable(void);

#endif
