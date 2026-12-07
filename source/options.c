// Extras menu & video/control options (SELECT+START), delegating to menu-extras-vita (vita_menu.h).
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <stddef.h>
#include <vitaGL.h>

#include "hle.h"
#include "input.h"
#include "log.h"
#include "options.h"
#include "patch.h"
#include "port_config.h"
#include "vita_menu.h"

#ifndef PORT_STRETCH
#define PORT_STRETCH 0
#endif

extern int port_rotation;
extern void audio_set_master_volume(int pct);
extern const unsigned char font8x8[];

const struct {
    unsigned char *glyphs;
} psvDebugScreenFont = {(unsigned char *)font8x8};

int opt_filter = FILTER_BILINEAR, opt_msaa = 0, opt_msaa_active = 0, opt_stretch = PORT_STRETCH;
int opt_fps = FPS_60;
double options_fps_interval(void) { return opt_fps == FPS_30 ? 1.0 / 30.0 : 1.0 / 60.0; }

static volatile int open_req;
static vita_menu_action_t menu_actions[VITA_MENU_MAX_ACTIONS];

static void apply_cfg(const vita_menu_config_t *cfg, void *user_ctx) {
    (void)user_ctx;
    if (!cfg)
        return;
    opt_stretch = !cfg->aspect_original;
    opt_filter = cfg->filter_nearest ? FILTER_PIXEL : FILTER_BILINEAR;
    port_rotation = (cfg->rotation >= 0 && cfg->rotation <= 2) ? cfg->rotation : 0;
    opt_msaa = (cfg->msaa == 2) ? 4 : (cfg->msaa == 1) ? 2 : 0;
    opt_fps = (cfg->fps_limit == 1) ? FPS_30 : FPS_60;
    audio_set_master_volume(cfg->audio_volume);
    patch_frame();
}

void options_load(void) {
    int n = input_bind_count();
    if (n > VITA_MENU_MAX_ACTIONS)
        n = VITA_MENU_MAX_ACTIONS;
    for (int i = 0; i < n; i++) {
        menu_actions[i].label = input_bind_label(i);
        menu_actions[i].default_mask = input_bind_mask(i);
        menu_actions[i].user_id = i;
    }

    vita_menu_desc_t desc = {
        .game_title = PORT_NAME,
        .data_slug = PORT_SLUG,
        .app_version = "1.00",
        .github_repo = "MetalSyntax/Rayman-Fiesta-Run-vita",
        .base_w = 0,
        .base_h = 0,
        .capabilities = VITA_CAP_STICK_DPAD | VITA_CAP_DEADZONE | VITA_CAP_REAR_TOUCH |
                        VITA_CAP_ASPECT | VITA_CAP_FILTER | VITA_CAP_ROTATION |
                        VITA_CAP_MSAA | VITA_CAP_SHADER | VITA_CAP_FPS_LIMIT |
                        VITA_CAP_FPS_COUNTER | VITA_CAP_POWER_PROFILE | VITA_CAP_LANG |
                        VITA_CAP_AUDIO | VITA_CAP_GITHUB_UPDATE | VITA_CAP_GITHUB_ISSUE,
        .actions = n > 0 ? menu_actions : NULL,
        .num_actions = n,
        .hud_items = NULL,
        .num_hud_items = 0,
        .device_profiles = NULL,
        .num_device_profiles = 0,
        .on_apply = apply_cfg,
        .user_ctx = NULL,
    };

    vita_menu_init(&desc);
    apply_cfg(vita_menu_get_config(), NULL);
    opt_msaa_active = opt_msaa;
    l_info("vita_menu_init: MSAA %dx, rotation %d, stretch %d, fps %s",
           opt_msaa, port_rotation, opt_stretch, opt_fps == FPS_30 ? "30" : "60");
}

int options_msaa_mode(void) {
    return (int)vita_menu_msaa_mode();
}

void options_open(void) { open_req = 1; }
int options_pending(void) { return open_req; }
int options_active(void) { return vita_menu_active(); }

static uint32_t read_pad_raw(void) {
    SceCtrlData c;
    sceCtrlPeekBufferPositive(0, &c, 1);
    return vita_menu_read_pad(&c);
}

void options_run(void (*draw_game)(void)) {
    open_req = 0;
    if (!vita_menu_active())
        vita_menu_open();
    uint32_t prev = read_pad_raw();
    l_info("menú de extras abierto");
    while (vita_menu_active()) {
        SceCtrlData c;
        SceTouchData t;
        sceCtrlPeekBufferPositive(0, &c, 1);
        if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1) < 1)
            t.reportNum = 0;
        uint32_t held = vita_menu_read_pad(&c);
        uint32_t pressed = held & ~prev;
        prev = held;
        if (vita_menu_update(held, pressed, &t))
            break;
        draw_game();
        vita_menu_render();
        vita_menu_mark_stable();
        vglSwapBuffers(GL_FALSE);
    }
    apply_cfg(vita_menu_get_config(), NULL);
    while (read_pad_raw()) {
        draw_game();
        vita_menu_render();
        vglSwapBuffers(GL_FALSE);
    }
}
