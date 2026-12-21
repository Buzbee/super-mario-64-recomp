#ifndef __PATCHES_H__
#define __PATCHES_H__

// What every patch includes: the sections N64Recomp reads a patch's role from, the natives (syms.ld) and the decomp's
// headers.

#define RECOMP_EXPORT __attribute__((section(".recomp_export")))
#define RECOMP_PATCH __attribute__((section(".recomp_patch")))
#define RECOMP_FORCE_PATCH __attribute__((section(".recomp_force_patch")))
#define RECOMP_DECLARE_EVENT(func)                                                          \
    _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic ignored \"-Wunused-parameter\"") \
        __attribute__((noinline, weak, used, section(".recomp_event"))) void func {         \
    }                                                                                       \
    _Pragma("GCC diagnostic pop")

// libultra functions the runtime reimplements are called by their _recomp names (syms.ld).
#define osRecvMesg osRecvMesg_recomp
#define osPiStartDma osPiStartDma_recomp
#define osInvalDCache osInvalDCache_recomp
#define osViSwapBuffer osViSwapBuffer_recomp
#define osMotorInit osMotorInit_recomp
#define osMotorStart osMotorStart_recomp
#define osMotorStop osMotorStop_recomp

#include <ultra64.h>
#include "macros.h"
#include "types.h"

// The game's natives (src/game/recomp_api.cpp).
void recomp_load_overlays(u32 rom, void* ram, u32 size);
void recomp_yield(void);
f32 recomp_get_aspect_ratio(f32 original);
f32 recomp_get_hud_aspect_ratio(f32 original);
s32 recomp_get_reduced_input_lag(void);
s32 recomp_get_lod_divisor(void);
s32 recomp_get_draw_distance_scale(void);
s32 recomp_get_cannon_reticle(void);
s32 recomp_get_screen_border(s32 original);
f32 recomp_get_stereo_cull_margin(void);
void recomp_set_stereo_menu_scene(s32 scene);
void recomp_hires_font_scan(Gfx *list);

// shader_survey.c, called once a frame from display_and_vsync.
void shader_survey_tick(void);

// enhancements.c, called by render_game (widescreen.c) after the world is drawn.
void cannon_reticle_draw(void);

// draw_distance.c, for interpolation.c's geo_process_node_and_siblings.
struct Object;
s32 draw_distance_begin(struct Object *obj);
void draw_distance_end(struct Object *obj);
void draw_distance_coins(struct Object *obj);
extern u32 draw_distance_tag;

// widescreen.c, for the other patches.
f32 widescreen_aspect(void);
s32 widescreen_sky_columns(f32 scrollX, s32 *firstCol);

#endif
