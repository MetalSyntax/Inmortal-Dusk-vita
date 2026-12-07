#include "utils/init.h"
#include "utils/glutil.h"
#include "utils/logger.h"
#include "audio.h"
#include "menu.h"

#include <kubridge.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/power.h>
#include <psp2/io/stat.h>

#include <falso_jni/FalsoJNI.h>
#include <so_util/so_util.h>

#define SCREEN_W 800
#define SCREEN_H 480
#define VITA_W   960
#define VITA_H   544

int _newlib_heap_size_user = 256 * 1024 * 1024;

#ifdef USE_SCELIBC_IO
int sceLibcHeapSize = 4 * 1024 * 1024;
#endif

#include <psp2/io/fcntl.h>

#define LOG_BUF_SIZE (64 * 1024)
static char log_mem_buffer[LOG_BUF_SIZE];
static size_t log_mem_pos = 0;
static uint64_t last_log_flush_time = 0;
static char current_log_path[256] = "";

static void flush_log_buffer(void) {
    if (log_mem_pos == 0) return;
    if (current_log_path[0] == '\0') {
        sceIoMkdir("ux0:data/immortaldusk", 0777);
        sceIoMkdir("ux0:data/immortaldusk/logs", 0777);
        for (int i = 1; i <= 999; i++) {
            char path[256];
            snprintf(path, sizeof(path), "ux0:data/immortaldusk/logs/game_%03d.log", i);
            SceIoStat stat;
            if (sceIoGetstat(path, &stat) < 0) {
                strncpy(current_log_path, path, sizeof(current_log_path) - 1);
                break;
            }
        }
        if (current_log_path[0] == '\0') {
            snprintf(current_log_path, sizeof(current_log_path), "ux0:data/immortaldusk/logs/game_001.log");
        }
    }

    SceUID fd = sceIoOpen(current_log_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
    if (fd >= 0) {
        sceIoWrite(fd, log_mem_buffer, log_mem_pos);
        sceIoClose(fd);
    }
    log_mem_pos = 0;
    last_log_flush_time = sceKernelGetProcessTimeWide();
}

void game_log(const char *fmt, ...) {
    char buf[1024];
    va_list list;
    va_start(list, fmt);
    int len = vsnprintf(buf, sizeof(buf), fmt, list);
    va_end(list);
    sceClibPrintf("%s", buf);

    if (len > 0) {
        if (log_mem_pos + len >= LOG_BUF_SIZE - 1024) {
            flush_log_buffer();
        }
        if (log_mem_pos + len < LOG_BUF_SIZE) {
            memcpy(log_mem_buffer + log_mem_pos, buf, len);
            log_mem_pos += len;
        }
    }
}

void game_log_flush(void) {
    flush_log_buffer();
}

so_module so_mod;

/* Native JNI function pointers */
static void (*Java_com_gamevil_ast_global_SkeletonLauncher_initJni)(JNIEnv *env, jobject obj, jbyteArray path, jint telecom, jint game_type);
static void (*Java_com_gamevil_ast_global_SkeletonLauncher_startC)(JNIEnv *env, jobject obj, jint w, jint h);
static jint (*Java_com_gamevil_ast_global_SkeletonLauncher_runC)(JNIEnv *env, jobject obj, jshortArray sBuf);
static void (*Java_com_gamevil_ast_global_SkeletonLauncher_eventC)(JNIEnv *env, jobject obj, jint action, jint x, jint y);
static void (*Java_com_gamevil_ast_global_SkeletonLauncher_resumeC)(JNIEnv *env, jobject obj);
void (*Java_com_gamevil_ast_global_SkeletonLauncher_netState)(JNIEnv *env, jobject obj, jint nState, jint err) = NULL;
void (*Java_com_gamevil_ast_global_SkeletonLauncher_netRecv)(JNIEnv *env, jobject obj, jbyteArray buf) = NULL;

/* Movement: D-pad / left stick drag around the game's virtual pad.
 * Buttons are remappable touch points, see menu.c. */
#define DPAD_CENTER_X 110
#define DPAD_CENTER_Y 370
#define DPAD_RADIUS   60

/* UI strings hardcoded in libaist-jni.so (md5 e6451e007505f29470d244f283f736da),
 * swapped in place only if the expected text + NUL padding up to the slot is found. */
static const struct { uint32_t vaddr, cap; const char *s[3]; } so_strings[] = {
    { 0x694c4, 27, { "The item has been purchased", "Objeto comprado", "Item comprado" } },
    { 0x6c320, 7,  { "%d Gold", "%d Oro", "%d Ouro" } },
    { 0x6c330, 7,  { "Need.P", "Req.P", "Nec.P" } },
    { 0x6c338, 7,  { "Own.P", "Tus.P", "Seus.P" } },
};
static int game_started = 0;

/**
 * @brief Switches the text language live (menu.c) or at boot: .so strings
 *        swapped old->new, dis_str (menu labels, loaded once) reloaded. Every
 *        other text file is re-read by the engine on each lookup through
 *        getRes, which java.c redirects to the language dir.
 * @note ponytail: text already copied into engine buffers (an open window)
 *       keeps the old language until the game redraws it.
 */
void set_text_language(int old_lang, int new_lang) {
    int ok = 0;
    for (size_t i = 0; i < sizeof(so_strings) / sizeof(so_strings[0]); i++) {
        char *p = (char *)(so_mod.text_base + so_strings[i].vaddr);
        const char *from = so_strings[i].s[old_lang], *to = so_strings[i].s[new_lang];
        size_t cap = so_strings[i].cap, lf = strlen(from);
        int match = memcmp(p, from, lf + 1) == 0;
        for (size_t k = lf + 1; match && k <= cap; k++)
            match = p[k] == 0;
        if (!match)
            continue;
        char buf[32] = {0};
        strncpy(buf, to, cap);
        kuKernelCpuUnrestrictedMemcpy(p, buf, cap + 1);
        ok++;
    }
    void (*string_loading)(const char *) = (void *)so_symbol(&so_mod, "string_loading");
    if (game_started && string_loading)
        string_loading("/txt/dis_str.txt");
    l_info("[LANG] %d -> %d (%d .so strings)", old_lang, new_lang, ok);
}

/* Framebuffer Quad Renderer */
static GLuint fb_texture = 0;

static const GLfloat quad_vertices[] = {
    -1.0f,  1.0f,
    -1.0f, -1.0f,
     1.0f,  1.0f,
     1.0f, -1.0f
};

static const GLfloat quad_texcoords[] = {
    0.0f, 0.0f,
    0.0f, 1.0f,
    1.0f, 0.0f,
    1.0f, 1.0f
};

void apply_video_settings(int aspect_original, int filter_nearest) {
    (void)aspect_original;
    if (fb_texture) {
        glBindTexture(GL_TEXTURE_2D, fb_texture);
        GLint f = filter_nearest ? GL_NEAREST : GL_LINEAR;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    }
}

static void init_renderer(void) {
    glGenTextures(1, &fb_texture);
    glBindTexture(GL_TEXTURE_2D, fb_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, SCREEN_W, SCREEN_H, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, NULL);
    GLint f = menu_filter_nearest() ? GL_NEAREST : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glViewport(0, 0, VITA_W, VITA_H);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static void render_screen(const void *pixels) {
    glViewport(0, 0, VITA_W, VITA_H);
    glClear(GL_COLOR_BUFFER_BIT);
    if (menu_aspect())
        glViewport(27, 0, 906, VITA_H);

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, fb_texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SCREEN_W, SCREEN_H, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, pixels);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);

    glVertexPointer(2, GL_FLOAT, 0, quad_vertices);
    glTexCoordPointer(2, GL_FLOAT, 0, quad_texcoords);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisable(GL_TEXTURE_2D);
    glViewport(0, 0, VITA_W, VITA_H);
}

/* Single pointer touch state coordinator */
static int current_pointer_down = 0;
static int current_pointer_x = 0;
static int current_pointer_y = 0;

static void send_touch_event(JNIEnv *env, jobject act, int action, int x, int y) {
    if (action == 1) { // DOWN
        if (current_pointer_down) {
            Java_com_gamevil_ast_global_SkeletonLauncher_eventC(env, act, 2, current_pointer_x, current_pointer_y);
        }
        current_pointer_down = 1;
        current_pointer_x = x;
        current_pointer_y = y;
        Java_com_gamevil_ast_global_SkeletonLauncher_eventC(env, act, 1, x, y);
    } else if (action == 3) { // MOVE
        if (!current_pointer_down) {
            current_pointer_down = 1;
            current_pointer_x = x;
            current_pointer_y = y;
            Java_com_gamevil_ast_global_SkeletonLauncher_eventC(env, act, 1, x, y);
        } else if (current_pointer_x != x || current_pointer_y != y) {
            current_pointer_x = x;
            current_pointer_y = y;
            Java_com_gamevil_ast_global_SkeletonLauncher_eventC(env, act, 3, x, y);
        }
    } else if (action == 2) { // UP / RELEASE
        if (current_pointer_down) {
            Java_com_gamevil_ast_global_SkeletonLauncher_eventC(env, act, 2, current_pointer_x, current_pointer_y);
            current_pointer_down = 0;
        }
    }
}

int main(void) {
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);

    sceIoMkdir("ux0:data/immortaldusk", 0777);
    sceIoMkdir("ux0:data/immortaldusk/saves", 0777);
    sceIoMkdir("ux0:data/immortaldusk/logs", 0777);

    // Ensure main save file AIST exists with valid structure (24000 bytes: 3 slots x 8000 bytes)
    const char *aist_path = "ux0:data/immortaldusk/saves/AIST";
    SceIoStat aist_stat;
    if (sceIoGetstat(aist_path, &aist_stat) < 0 || aist_stat.st_size < 24000) {
        l_info("Creating initial save data file AIST (24,000 bytes)...");
        SceUID fd = sceIoOpen(aist_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
        if (fd >= 0) {
            char zero_buf[1000];
            memset(zero_buf, 0, sizeof(zero_buf));
            for (int i = 0; i < 24; i++) {
                sceIoWrite(fd, zero_buf, sizeof(zero_buf));
            }
            sceIoClose(fd);
            l_info("Save data file AIST created successfully.");
        }
    }

    l_info("Initializing soloader...");
    soloader_init_all();

    // Resolve native entrypoints
    Java_com_gamevil_ast_global_SkeletonLauncher_initJni = (void *)so_symbol(&so_mod, "Java_com_gamevil_ast_global_SkeletonLauncher_initJni");
    Java_com_gamevil_ast_global_SkeletonLauncher_startC = (void *)so_symbol(&so_mod, "Java_com_gamevil_ast_global_SkeletonLauncher_startC");
    Java_com_gamevil_ast_global_SkeletonLauncher_runC = (void *)so_symbol(&so_mod, "Java_com_gamevil_ast_global_SkeletonLauncher_runC");
    Java_com_gamevil_ast_global_SkeletonLauncher_eventC = (void *)so_symbol(&so_mod, "Java_com_gamevil_ast_global_SkeletonLauncher_eventC");
    Java_com_gamevil_ast_global_SkeletonLauncher_resumeC = (void *)so_symbol(&so_mod, "Java_com_gamevil_ast_global_SkeletonLauncher_resumeC");
    Java_com_gamevil_ast_global_SkeletonLauncher_netState = (void *)so_symbol(&so_mod, "Java_com_gamevil_ast_global_SkeletonLauncher_netState");
    Java_com_gamevil_ast_global_SkeletonLauncher_netRecv = (void *)so_symbol(&so_mod, "Java_com_gamevil_ast_global_SkeletonLauncher_netRecv");

    if (!Java_com_gamevil_ast_global_SkeletonLauncher_initJni || !Java_com_gamevil_ast_global_SkeletonLauncher_runC) {
        l_fatal("Failed to find native symbols in libaist-jni.so");
        return -1;
    }

    menu_init();
    set_text_language(0, menu_lang());

    // Initialize Video & Audio
    l_info("Initializing OpenGL and Audio subsystems...");
    gl_init();
    init_renderer();
    audio_init();

    JNIEnv *env = &jni;
    jobject fake_activity = (jobject)0x1000;

    // Prepare save directory path for initJni
    const char *save_path = "ux0:data/immortaldusk/saves/";
    jsize save_path_len = (jsize)strlen(save_path);
    jbyteArray j_save_path = (*env)->NewByteArray(env, save_path_len);
    (*env)->SetByteArrayRegion(env, j_save_path, 0, save_path_len, (const jbyte *)save_path);

    l_info("Calling initJni...");
    Java_com_gamevil_ast_global_SkeletonLauncher_initJni(env, fake_activity, j_save_path, 0, 0);

    l_info("Calling startC (800x480)...");
    Java_com_gamevil_ast_global_SkeletonLauncher_startC(env, fake_activity, SCREEN_W, SCREEN_H);
    game_started = 1;

    // Allocate Pixel Framebuffer for runC
    jshortArray sBuf = (*env)->NewShortArray(env, SCREEN_W * SCREEN_H);
    if (!sBuf) {
        l_fatal("Failed to allocate framebuffer short array");
        return -1;
    }

    SceTouchData touch;
    SceCtrlData pad;
    uint32_t old_buttons = 0;
    uint32_t old_m_buttons = 0;
    int wait_release = 0; // after the menu closes, ignore buttons until all released

    l_info("Entering main game loop...");
    last_log_flush_time = sceKernelGetProcessTimeWide();

    while (1) {
        uint64_t frame_start = sceKernelGetProcessTimeWide();

        // 1. Poll Inputs
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
        sceCtrlPeekBufferPositive(0, &pad, 1);
        uint32_t m_buttons = menu_read_pad(&pad);
        uint32_t m_pressed = m_buttons & ~old_m_buttons;
        uint32_t prev_phys = old_buttons;
        old_m_buttons = m_buttons;
        old_buttons = pad.buttons;

        if (!menu_active() && (pad.buttons & (SCE_CTRL_START | SCE_CTRL_SELECT)) == (SCE_CTRL_START | SCE_CTRL_SELECT)) {
            send_touch_event(env, fake_activity, 2, 0, 0);
            menu_open(NULL);
        }
        if (!menu_active() &&
            (pad.buttons & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)) == (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER) &&
            (prev_phys & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)) != (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)) {
            menu_toggle_vbuttons();
        }
        if (menu_active()) { // game paused: no runC while the menu is up
            if (menu_update(m_buttons, m_pressed, &touch)) wait_release = 1;
            if (menu_active()) {
                jshort *last = (*env)->GetShortArrayElements(env, sBuf, NULL);
                if (last) {
                    render_screen(last);
                    (*env)->ReleaseShortArrayElements(env, sBuf, last, JNI_ABORT);
                }
                menu_render();
                menu_mark_stable();
                gl_swap();
                sceKernelDelayThread(16666);
                continue;
            }
        }
        if (wait_release && !pad.buttons) wait_release = 0;
        if (wait_release) pad.buttons = 0;

        int target_down = 0;
        int target_action = 0;
        int target_x = 0;
        int target_y = 0;

        // Front Touch takes highest priority
        if (touch.reportNum > 0) {
            int bar = menu_aspect() ? 54 : 0;
            int tx = ((touch.report[0].x - bar) * SCREEN_W) / (1920 - 2 * bar);
            int ty = (touch.report[0].y * SCREEN_H) / 1088;
            if (tx < 0) tx = 0;
            if (tx >= SCREEN_W) tx = SCREEN_W - 1;
            if (ty < 0) ty = 0;
            if (ty >= SCREEN_H) ty = SCREEN_H - 1;

            target_down = 1;
            target_action = current_pointer_down ? 3 : 1;
            target_x = tx;
            target_y = ty;
        } else {
            // Physical Buttons (remappable, menu.c): first bound action held wins
            int button_pressed = 0;
            for (int i = 0; i < menu_action_count; i++) {
                if (pad.buttons & menu_binding[i]) {
                    target_down = 1;
                    target_action = current_pointer_down ? 3 : 1;
                    target_x = menu_actions[i].x;
                    target_y = menu_actions[i].y;
                    button_pressed = 1;
                    break;
                }
            }

            // Direction Joystick (Analog Stick / DPad)
            if (!button_pressed) {
                float dx = 0.0f;
                float dy = 0.0f;
                if (pad.buttons & SCE_CTRL_UP)    dy -= 1.0f;
                if (pad.buttons & SCE_CTRL_DOWN)  dy += 1.0f;
                if (pad.buttons & SCE_CTRL_LEFT)  dx -= 1.0f;
                if (pad.buttons & SCE_CTRL_RIGHT) dx += 1.0f;

                int sx = (int)pad.lx - 128;
                int sy = (int)pad.ly - 128;
                int dz = (menu_stick_deadzone() * 128) / 100;
                if (menu_stick_dpad() && (abs(sx) > dz || abs(sy) > dz)) {
                    dx = (float)sx / 128.0f;
                    dy = (float)sy / 128.0f;
                }

                float len = sqrtf(dx * dx + dy * dy);
                if (len > 0.1f) {
                    if (len > 1.0f) {
                        dx /= len;
                        dy /= len;
                    }
                    target_down = 1;
                    target_action = current_pointer_down ? 3 : 1;
                    target_x = DPAD_CENTER_X + (int)(dx * DPAD_RADIUS);
                    target_y = DPAD_CENTER_Y + (int)(dy * DPAD_RADIUS);
                }
            }
        }

        if (target_down) {
            send_touch_event(env, fake_activity, target_action, target_x, target_y);
        } else if (current_pointer_down) {
            send_touch_event(env, fake_activity, 2, current_pointer_x, current_pointer_y);
        }

        // 2. Execute Engine Frame
        int sleep_ms = Java_com_gamevil_ast_global_SkeletonLauncher_runC(env, fake_activity, sBuf);

        // 3. Upload and Render Frame
        jshort *pixels = (*env)->GetShortArrayElements(env, sBuf, NULL);
        if (pixels) {
            render_screen(pixels);
            (*env)->ReleaseShortArrayElements(env, sBuf, pixels, JNI_ABORT);
        }

        menu_render();
        menu_mark_stable();
        gl_swap();

        // 4. Periodic non-blocking log buffer flush (every 3 seconds)
        uint64_t now = sceKernelGetProcessTimeWide();
        if (now - last_log_flush_time > 3000000) {
            flush_log_buffer();
        }

        // 5. Frame limiter. The engine returns its tick length (in-game Game Speed:
        //    20/40/60/80/100 ms). AUTO = honour it below 60 ms, else 60 FPS (old
        //    behaviour); ORIGINAL = always honour it (as on Android); 60 = fixed.
        uint64_t elapsed = sceKernelGetProcessTimeWide() - frame_start;
        int honour = sleep_ms > 0 && (menu_fps_mode == FPS_ORIGINAL ? sleep_ms <= 1000 : menu_fps_mode == FPS_AUTO && sleep_ms < 60);
        uint32_t target_us = honour ? (uint32_t)sleep_ms * 1000 : 16666;
        if (elapsed < target_us) {
            sceKernelDelayThread(target_us - (uint32_t)elapsed);
        }
    }

    flush_log_buffer();
    audio_shutdown();
    sceKernelExitDeleteThread(0);
    return 0;
}
