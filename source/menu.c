/**
 * @file menu.c
 * @brief Adapter connecting Immortal Dusk port to shared menu-extras-vita (vita_menu).
 */
#include <stddef.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>

#include "menu.h"
#include "vita_menu.h"

extern void set_text_language(int old_lang, int new_lang);
extern void apply_video_settings(int aspect_original, int filter_nearest);

const MenuAction menu_actions[] = {
    {"ATTACK", "Attack / OK", 700, 380, SCE_CTRL_CROSS},
    {"SKILL1", "Skill 1", 620, 420, SCE_CTRL_SQUARE},
    {"SKILL2", "Skill 2", 620, 310, SCE_CTRL_TRIANGLE},
    {"SKILL3", "Skill 3 / Cancel", 700, 260, SCE_CTRL_CIRCLE},
    {"SKILL4", "Skill 4", 770, 310, SCE_CTRL_RTRIGGER},
    {"HP_POTION", "HP potion", 420, 450, SCE_CTRL_LTRIGGER},
    {"MP_POTION", "MP potion", 480, 450, SCE_CTRL_SELECT},
    {"MENU", "Game menu", 760, 35, SCE_CTRL_START},
};
#define ACT_COUNT (int)(sizeof(menu_actions) / sizeof(menu_actions[0]))
const int menu_action_count = ACT_COUNT;

static const vita_menu_action_t id_actions[ACT_COUNT] = {
    {"Attack / OK",       SCE_CTRL_CROSS,    0},
    {"Skill 1",           SCE_CTRL_SQUARE,   1},
    {"Skill 2",           SCE_CTRL_TRIANGLE, 2},
    {"Skill 3 / Cancel",  SCE_CTRL_CIRCLE,   3},
    {"Skill 4",           SCE_CTRL_RTRIGGER, 4},
    {"HP potion",         SCE_CTRL_LTRIGGER, 5},
    {"MP potion",         SCE_CTRL_SELECT,   6},
    {"Game menu",         SCE_CTRL_START,    7},
};

uint32_t menu_binding[ACT_COUNT];
int menu_fps_mode = FPS_AUTO;

static const char *const lang_dirs[3] = {NULL, "txte_spa", "txte_por"};
static int cur_lang = 0;
static int cur_aspect = 0;
static int cur_filter = 0;

static void sync_from_cfg(const vita_menu_config_t *cfg, void *ctx) {
  (void)ctx;
  if (!cfg) return;

  for (int i = 0; i < ACT_COUNT; i++)
    menu_binding[i] = cfg->bindings[i];

  /* game_speed: 0 = Original, 1..3 = 23/25/30; fps_limit: 0=Unlim/AUTO, 1=30, 2=60 */
  if (cfg->game_speed == 0)
    menu_fps_mode = FPS_ORIGINAL;
  else if (cfg->fps_limit == 2)
    menu_fps_mode = FPS_60;
  else
    menu_fps_mode = FPS_AUTO;

  if (cur_aspect != cfg->aspect_original || cur_filter != cfg->filter_nearest) {
    cur_aspect = cfg->aspect_original;
    cur_filter = cfg->filter_nearest;
    apply_video_settings(cur_aspect, cur_filter);
  }

  if (cfg->lang >= 0 && cfg->lang < 3 && cur_lang != cfg->lang) {
    int old = cur_lang;
    cur_lang = cfg->lang;
    set_text_language(old, cur_lang);
  }
}

void menu_init(void) {
  vita_menu_desc_t desc = {
      .game_title = "IMMORTAL DUSK",
      .data_slug = "immortaldusk",
      .app_version = "01.00",
      .github_repo = "MetalSyntax/Inmortal-Dusk-vita",
      .base_w = 800,
      .base_h = 480,
      .capabilities = VITA_CAP_VBUTTONS | VITA_CAP_STICK_DPAD | VITA_CAP_DEADZONE |
                      VITA_CAP_ASPECT | VITA_CAP_FILTER | VITA_CAP_MSAA |
                      VITA_CAP_SHADER | VITA_CAP_FPS_LIMIT | VITA_CAP_GAME_SPEED |
                      VITA_CAP_FPS_COUNTER | VITA_CAP_POWER_PROFILE | VITA_CAP_LANG |
                      VITA_CAP_GITHUB_UPDATE | VITA_CAP_GITHUB_ISSUE,
      .actions = id_actions,
      .num_actions = ACT_COUNT,
      .on_apply = sync_from_cfg,
      .user_ctx = NULL,
  };
  vita_menu_init(&desc);
  const vita_menu_config_t *cfg = vita_menu_get_config();
  for (int i = 0; i < ACT_COUNT; i++)
    menu_binding[i] = cfg->bindings[i];
  cur_lang = (cfg->lang >= 0 && cfg->lang < 3) ? cfg->lang : 0;
  cur_aspect = cfg->aspect_original;
  cur_filter = cfg->filter_nearest;
  if (cfg->game_speed == 0)
    menu_fps_mode = FPS_ORIGINAL;
  else if (cfg->fps_limit == 2)
    menu_fps_mode = FPS_60;
  else
    menu_fps_mode = FPS_AUTO;
}

const char *menu_lang_dir(void) { return lang_dirs[cur_lang]; }
int menu_lang(void) { return cur_lang; }
int menu_aspect(void) { return cur_aspect; }
int menu_filter_nearest(void) { return cur_filter; }
int menu_stick_dpad(void) { return vita_menu_get_config()->stick_dpad; }
int menu_stick_deadzone(void) { return vita_menu_get_config()->stick_deadzone; }
int menu_vbuttons_visible(void) { return vita_menu_get_config()->vbuttons_visible; }
void menu_toggle_vbuttons(void) { vita_menu_toggle_vbuttons(); }
SceGxmMultisampleMode menu_msaa_mode(void) { return vita_menu_msaa_mode(); }

uint32_t menu_read_pad(const SceCtrlData *pad) { return vita_menu_read_pad(pad); }
int menu_active(void) { return vita_menu_active(); }
int menu_previewing(void) { return vita_menu_previewing(); }
void menu_open(const uint16_t *frame) { (void)frame; vita_menu_open(); }
int menu_update(uint32_t held, uint32_t pressed, const SceTouchData *touch) {
  return vita_menu_update(held, pressed, touch);
}
void menu_render(void) { vita_menu_render(); }
void menu_mark_stable(void) { vita_menu_mark_stable(); }
