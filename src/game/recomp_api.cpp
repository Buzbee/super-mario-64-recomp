// The natives the patches call (patches/syms.ld gives each a dummy address that N64Recomp turns into a call by name),
// and the libultra functions the game calls that N64Recomp leaves out and the runtime doesn't have.

#include "recomp.h"
#include "librecomp/overlays.hpp"
#include "librecomp/helpers.hpp"
#include "ultramodern/config.hpp"
#include "recompui/recompui.h"
#include "sm64.h"
#include "stereo.hpp"

#include <algorithm>

// recomp_load_overlays(rom, ram, size): the code sections in that stretch of ROM are now at ram (patches/overlays.c).
extern "C" void recomp_load_overlays(uint8_t* rdram, recomp_context* ctx) {
    u32 rom = _arg<0, u32>(rdram, ctx);
    PTR(void) ram = _arg<1, PTR(void)>(rdram, ctx);
    u32 size = _arg<2, u32>(rdram, ctx);

    load_overlays(rom, ram, size);
}

// The runtime has no TLB. The game's one real mapping, goddard's dynlists, is replaced by patches/dynlist.c, which
// leaves only the boot's (src/game/main.c, a mapping it unmaps again at once).
extern "C" void osMapTLB_recomp(uint8_t* rdram, recomp_context* ctx) {
}

extern "C" void yield_self_1ms(uint8_t* rdram);

// recomp_yield(): for a patch that waits on another game thread. ultramodern runs one game thread at a time, so this
// hands the CPU to a ready thread of higher priority, after waiting up to 1 ms for an event (a VI, an RCP task) to
// make one ready.
extern "C" void recomp_yield(uint8_t* rdram, recomp_context* ctx) {
    yield_self_1ms(rdram);
}

// The aspect ratio the game is drawn at (patches/widescreen.c): the window's (each eye's with stereoscopic 3D) when
// Aspect Ratio is Expand, where RT64 widens the view to it, and the game's own (the argument, 4:3) when it is Original or the window is narrower.
static float window_aspect_ratio(float original) {
    int width, height;
    recompui::get_window_size(width, height);
    if (ultramodern::renderer::get_graphics_config().ar_option != ultramodern::renderer::AspectRatio::Expand ||
        width <= 0 || height <= 0) {
        return original;
    }
    // With stereoscopic 3D, RT64 draws each eye at its own shape, and so must the game.
    return std::max(sm64::stereo::eye_aspect_ratio(width, height), original);
}

// recomp_get_aspect_ratio(original): the aspect ratio of the screen the game draws to.
extern "C" void recomp_get_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, window_aspect_ratio(_arg<0, float>(rdram, ctx)));
}

// recomp_get_hud_aspect_ratio(original): the aspect ratio of the area HUD Placement puts the HUD in, the one RT64
// aligns the HUD's rectangles to: the game's own with Original, at most 16:9 with 16:9, at most 16:10 with 16:10, the screen with Expand.
extern "C" void recomp_get_hud_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    float original = _arg<0, float>(rdram, ctx);
    float aspect = window_aspect_ratio(original);
    switch (ultramodern::renderer::get_graphics_config().hr_option) {
        case ultramodern::renderer::HUDRatioMode::Original:
            aspect = original;
            break;
        case ultramodern::renderer::HUDRatioMode::Clamp16x9:
            aspect = std::max(std::min(aspect, 16.0f / 9.0f), original);
            break;
        case ultramodern::renderer::HUDRatioMode::Clamp16x10:
            aspect = std::max(std::min(aspect, 16.0f / 10.0f), original);
            break;
        default:
            break;
    }
    _return(ctx, aspect);
}

// recomp_get_screen_border(original): how many lines at the top and at the bottom of the screen the game keeps black,
// the game's own (the argument) with Aspect Ratio Original and none with Expand, where the picture fills the window
// (patches/widescreen.c).
extern "C" void recomp_get_screen_border(uint8_t* rdram, recomp_context* ctx) {
    s32 original = _arg<0, s32>(rdram, ctx);
    bool expand = ultramodern::renderer::get_graphics_config().ar_option == ultramodern::renderer::AspectRatio::Expand;
    _return<s32>(ctx, expand ? 0 : original);
}

// recomp_get_reduced_input_lag(): whether Input Lag is Reduced (patches/enhancements.c).
extern "C" void recomp_get_reduced_input_lag(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(ctx, sm64::reduced_input_lag() ? 1 : 0);
}

// recomp_get_lod_divisor(): what Level of Detail divides a level-of-detail switch's distance by, 0 for always the
// nearest model (patches/enhancements.c).
extern "C" void recomp_get_lod_divisor(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(ctx, static_cast<s32>(sm64::level_of_detail_divisor()));
}

// recomp_get_stereo_cull_margin(): how many times as wide as the screen's edges the object culling looks while stereoscopic
// 3D is on (patches/widescreen.c), 1 when it is off.
extern "C" void recomp_get_stereo_cull_margin(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, sm64::stereo::frustum_margin());
}

// recomp_set_stereo_menu_scene(): tells stereoscopic 3D which menu scene is up (sm64::stereo::Scene), which draws with its own depth
// (patches/interpolation.c, select_gfx_pool, once a frame).
extern "C" void recomp_set_stereo_menu_scene(uint8_t* rdram, recomp_context* ctx) {
    sm64::stereo::set_menu_scene(_arg<0, s32>(rdram, ctx));
}

// recomp_get_draw_distance_scale(): how many times its own drawing distance an object is drawn out to, 1 for the
// game's (patches/draw_distance.c).
extern "C" void recomp_get_draw_distance_scale(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(ctx, static_cast<s32>(sm64::draw_distance_scale()));
}

// recomp_get_cannon_reticle(): 1 when Cannon Reticle draws its dot (patches/enhancements.c).
extern "C" void recomp_get_cannon_reticle(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(ctx, sm64::cannon_reticle() ? 1 : 0);
}
