// Stereoscopic 3D settings for the Graphics tab. The rendering is RT64's
// (runtime-patches/rt64-0001-stereoscopic-3d.patch): it draws each frame twice, once per eye, and packs the pair for the
// display. The game tells it nothing but where the sky is (patches/interpolation.c): every perspective projection is
// the world, every orthographic one the HUD, and the sky is the one orthographic projection that stays behind the world.
//
// The options and their ranges follow Banjo-Tooie Recompiled's, with Conker's Interlaced reversed mode, HUD Depth from
// -100 to 100 % and the Ctrl and Alt hotkeys (poll_hotkeys). With Stereoscopic 3D Off, everything here is inert: the
// game is drawn once, as without it.
//
// Menu scenes: the title screen, the file select, the star select and the game over screen have no Mario object
// (patches/interpolation.c tells set_menu_scene every frame whether it is the Mario head of the title or game over
// screen). That head gets the Stereo Separation times Menu Depth, with Auto Convergence off and Menu Convergence for its
// zero-parallax plane (a plane farther than the head brings it out of the screen). The file select and the star select have
// their own Menu Separation and the other settings as they are; the world keeps all of them.
#include "stereo.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <utility>
#include <variant>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <vector>

#include "recompui/config.h"
#include "recompui/renderer.h"

#include <SDL.h>

namespace {
    using StereoMode = RT64::UserConfiguration::StereoMode;

    namespace keys {
        const char *const mode = "stereo_mode";
        const char *const separation = "stereo_separation";
        const char *const convergence = "stereo_convergence";
        const char *const hud_depth = "stereo_hud_depth";
        const char *const auto_convergence = "stereo_auto_convergence";
        const char *const comfort_target = "stereo_comfort_target";
        const char *const ghost_contrast = "stereo_ghost_contrast";
        const char *const ghost_black_floor = "stereo_ghost_black_floor";
        const char *const gamma = "stereo_gamma";
        const char *const menu_depth = "stereo_menu_depth";
        const char *const menu_convergence = "stereo_menu_convergence";
        const char *const menu_separation = "stereo_menu_separation";
    }

    // Written by the config callbacks, read by the game thread's culling hook.
    std::atomic<float> current_frustum_margin{1.0f};
    std::atomic<uint32_t> current_mode{static_cast<uint32_t>(StereoMode::Off)};

    // What the settings last sent to the renderer, and whether a menu screen is up: a change of screen sends it again with
    // Menu Depth applied (or not).
    struct SentConfig {
        StereoMode mode = StereoMode::Off;
        uint32_t separation = 0;
        uint32_t convergence = 10;
        uint32_t hud_depth = 50;
        bool auto_convergence = false;
        uint32_t comfort_biased = 50;
        uint32_t ghost_contrast = 100;
        uint32_t ghost_black_floor = 0;
        uint32_t gamma_percent = 100;
    };
    std::mutex sent_mutex;
    SentConfig sent_config;
    bool have_sent_config = false;
    std::atomic<int> menu_scene{0};
    std::atomic<uint32_t> menu_convergence_tenths{500};
    std::atomic<uint32_t> menu_depth_percent{35};
    std::atomic<uint32_t> menu_separation{2};

    // Sends the settings to the renderer, for a menu scene (0 the world, 1 the Mario head, 2 the file select and star select) or the world.
    void send_to_renderer(const SentConfig &c, int scene) {
        uint32_t separation = c.separation;
        uint32_t convergence = c.convergence;
        bool auto_convergence = c.auto_convergence;
        if (scene == static_cast<int>(sm64::stereo::Scene::MarioHead)) {
            separation = static_cast<uint32_t>(std::lround(double(separation) * double(menu_depth_percent.load()) / 100.0));
            convergence = menu_convergence_tenths.load();
            auto_convergence = false;
        } else if (scene == static_cast<int>(sm64::stereo::Scene::Select)) {
            separation = menu_separation.load();
        }
        recompui::renderer::set_stereo_config(c.mode, separation, convergence, c.hud_depth, auto_convergence,
            c.comfort_biased, c.ghost_contrast, c.ghost_black_floor, c.gamma_percent);
    }

    // The temporary value follows a slider while it is dragged, before Apply.
    template <typename T>
    T option_value(recomp::config::Config &config, const char *key) {
        return std::get<T>(config.get_temp_option_value(key));
    }

    uint32_t whole_number(recomp::config::Config &config, const char *key) {
        return static_cast<uint32_t>(std::max(std::lround(option_value<double>(config, key)), 0L));
    }

    // HUD Depth is -100..100 % on the menu, and RT64's slider runs 0..100 with 50 on the screen plane.
    uint32_t hud_depth_slider(recomp::config::Config &config) {
        const long percent = std::clamp(std::lround(option_value<double>(config, keys::hud_depth)), -100L, 100L);
        return static_cast<uint32_t>(50 + std::lround(percent / 2.0));
    }
}

void sm64::stereo::push_config_to_renderer() {
    recomp::config::Config &config = recompui::config::get_graphics_config();
    const StereoMode mode = static_cast<StereoMode>(option_value<uint32_t>(config, keys::mode));
    const uint32_t separation = std::min(whole_number(config, keys::separation), 50U);
    // Convergence steps in tenths, so it is sent in tenths.
    const uint32_t convergence = static_cast<uint32_t>(std::max(
        std::lround(option_value<double>(config, keys::convergence) * 10.0), 1L));
    // The comfort target is signed and travels biased by +50.
    const long comfort = std::lround(option_value<double>(config, keys::comfort_target));
    const uint32_t comfort_biased = static_cast<uint32_t>(std::clamp(comfort, -50L, 60L) + 50L);

    // Each separation point shifts each eye's projection by 0.002 of the half
    // width of the view. The margin is double that to leave some slack for the
    // lateral camera offset, which matters for nearby objects.
    current_mode.store(static_cast<uint32_t>(mode));
    current_frustum_margin.store(mode == StereoMode::Off ? 1.0f : 1.0f + 2.0f * 0.002f * float(separation));

    menu_separation.store(std::min(whole_number(config, keys::menu_separation), 50U));
    menu_depth_percent.store(std::min(whole_number(config, keys::menu_depth), 100U));
    menu_convergence_tenths.store(static_cast<uint32_t>(std::max(
        std::lround(option_value<double>(config, keys::menu_convergence) * 10.0), 1L)));

    SentConfig c;
    c.mode = mode;
    c.separation = separation;
    c.convergence = convergence;
    c.hud_depth = hud_depth_slider(config);
    c.auto_convergence = option_value<bool>(config, keys::auto_convergence);
    c.comfort_biased = comfort_biased;
    c.ghost_contrast = whole_number(config, keys::ghost_contrast);
    c.ghost_black_floor = whole_number(config, keys::ghost_black_floor);
    c.gamma_percent = static_cast<uint32_t>(std::clamp(std::lround(option_value<double>(config, keys::gamma) * 100.0), 100L, 200L));

    const std::lock_guard<std::mutex> lock(sent_mutex);
    sent_config = c;
    have_sent_config = true;
    send_to_renderer(c, menu_scene.load());
}

void sm64::stereo::set_menu_scene(int scene) {
    if (menu_scene.exchange(scene) == scene) {
        return;
    }
    const std::lock_guard<std::mutex> lock(sent_mutex);
    if (have_sent_config) {
        send_to_renderer(sent_config, scene);
    }
}

float sm64::stereo::frustum_margin() {
    return current_frustum_margin.load();
}

void sm64::stereo::add_graphics_options(recomp::config::Config &config) {
    static const std::vector<recomp::config::ConfigOptionEnumOption> mode_options = {
        {StereoMode::Off, "Off", "Off"},
        {StereoMode::SideBySide, "SideBySide", "SbS"},
        {StereoMode::SideBySideFull, "SideBySideFull", "SbS (Full)"},
        {StereoMode::TopAndBottom, "TopAndBottom", "TaB"},
        {StereoMode::RowInterlaced, "RowInterlaced", "RowInt"},
        {StereoMode::RowInterlacedReversed, "RowInterlacedReversed", "RowInt Rev."},
        {StereoMode::ColumnInterlaced, "ColumnInterlaced", "ColInt"},
        {StereoMode::Checkerboard, "Checkerboard", "Checker"},
        {StereoMode::Anaglyph, "Anaglyph", "Anaglyph"},
        {StereoMode::CrossEye, "CrossEye", "Cross-eye"},
#ifdef _WIN32
        {StereoMode::LeiaSR, "LeiaSR", "Leia SR"},
#endif
    };
    config.add_enum_option(
        keys::mode,
        "Stereoscopic 3D",
        "Renders the world from two viewpoints and packs them into a single frame for stereo-capable displays."
        "<br /><br /><recomp-color primary>SbS</recomp-color> and <recomp-color primary>TaB</recomp-color> are for 3D TVs, VR injectors and AR glasses. "
        "<recomp-color primary>SbS (Full)</recomp-color> gives each eye a whole half of the window at its own shape instead of squeezing it: for a 32:9 window (3840x1080, two 16:9 eyes) or a VR viewer set to full SbS. Menus are shown flat in both halves, laid out at half the window's width. "
        "<recomp-color primary>RowInt</recomp-color>, <recomp-color primary>ColInt</recomp-color> and <recomp-color primary>Checker</recomp-color> alternate the eyes per row, column or pixel cell for passive 3D displays, and work best at the display's native resolution. <recomp-color primary>RowInt Rev.</recomp-color> is RowInt with the eyes swapped, for a passive display (or glasses) that shows the depth inside out. "
        "<recomp-color primary>Anaglyph</recomp-color> is for red/cyan glasses. "
        "<recomp-color primary>Cross-eye</recomp-color> is side by side with the eyes swapped, for free viewing by crossing your eyes (X-view)."
#ifdef _WIN32
        " <recomp-color primary>Leia SR</recomp-color> weaves the two views for a Leia Simulated Reality display, which needs the SR Platform installed, "
        "<recomp-color primary>sm64_leia_sr.dll</recomp-color> next to the game and the <recomp-color primary>D3D12</recomp-color> graphics API; without them it shows side by side."
#endif
        "<br /><br />Stereo rendering roughly doubles GPU cost. MSAA is turned off while stereo is on.",
        mode_options,
        StereoMode::Off
    );
    config.add_number_option(
        keys::separation,
        "Stereo Separation",
        "Controls depth strength: how far apart the two eyes see the horizon, as a fraction of the screen width. Each point is 0.2% of the screen, so the default <recomp-color primary>10</recomp-color> is a comfortable 2% and the maximum <recomp-color primary>50</recomp-color> is 10% — roughly the most an average pair of eyes can still fuse on a 27-inch monitor, and too much on anything larger. Higher values give a stronger effect at the cost of eye strain.",
        0, 50, 1, 0, false, 10
    );
    config.add_number_option(
        keys::convergence,
        "Stereo Convergence",
        "Sets the distance to the zero-parallax plane (where geometry sits exactly on the screen). Lower values bring the plane toward the camera so more of the scene pops out of the display; higher values push it away so more of the scene sits behind the display. It no longer changes the overall depth strength — that is <recomp-color primary>Stereo Separation</recomp-color> alone. Each point is 100 of the game's units: Mario is about 160 units tall and the camera keeps about 1000 behind him, so the default <recomp-color primary>10</recomp-color> puts the screen plane about where he stands. Steps in tenths below <recomp-color primary>1</recomp-color>, where the plane is close enough to the camera to put essentially the whole scene behind the display.",
        0.1, 50, 0.1, 1, false, 10
    );
    config.add_number_option(
        keys::hud_depth,
        "HUD Depth",
        "Where the HUD, the dialogs and the text sit in stereo space. <recomp-color primary>0</recomp-color> places them flat on the screen plane. Negative values push them behind the screen, positive values bring them out toward you, up to <recomp-color primary>100</recomp-color>. The fades and other full-screen effects stay on the screen. The shift follows Stereo Separation, so a HUD stays flat when the separation is 0.",
        -100, 100, 1, 0, false, 0
    );
    config.add_number_option(
        keys::menu_separation,
        "Menu Separation",
        "The depth strength on the file select and the star select, in the same units as <recomp-color primary>Stereo Separation</recomp-color>, which keeps the rest of the game. "
        "The other settings, such as <recomp-color primary>Stereo Convergence</recomp-color> and <recomp-color primary>Auto Convergence</recomp-color>, stay as they are there.",
        0, 50, 1, 0, false, 2
    );
    config.add_number_option(
        keys::menu_depth,
        "Menu Depth",
        "How strong the depth is on Mario's head, on the title screen and the game over screen, as a percentage of <recomp-color primary>Stereo Separation</recomp-color>. "
        "<recomp-color primary>Auto Convergence</recomp-color> is off there, so its depth stays fixed; the game itself keeps the settings above. <recomp-color primary>0</recomp-color> shows it flat. "
        "The file select and the star select have <recomp-color primary>Menu Separation</recomp-color>.",
        0, 100, 5, 0, false, 35
    );
    config.add_number_option(
        keys::menu_convergence,
        "Menu Convergence",
        "The distance to the zero-parallax plane for Mario's head, on the title screen and the game over screen, like <recomp-color primary>Stereo Convergence</recomp-color>. "
        "A plane farther than the head brings it out of the screen, a nearer one pushes it back: raise it until the head comes out as far as you like.",
        0.1, 50, 0.1, 1, false, 50
    );
    config.add_bool_option(
        keys::auto_convergence,
        "Auto Convergence",
        "Measures the nearest thing on screen every frame and pulls the screen plane in when it would pop out further than <recomp-color primary>Comfort Target</recomp-color> allows. Stereo Convergence stays the farthest it goes.",
        true,
        false
    );
    config.add_number_option(
        keys::comfort_target,
        "Comfort Target",
        "How far the nearest thing on screen may pop out before <recomp-color primary>Auto Convergence</recomp-color> pulls the screen plane in, in tenths of a percent of screen width. <recomp-color primary>0</recomp-color> puts the screen plane right on the nearest object; <recomp-color primary>negative</recomp-color> values push it in front of that, so the whole scene sits behind the screen with no pop-out at all; positive values allow more pop-out.",
        -20, 30, 1, 0, false, 0
    );
    config.add_number_option(
        keys::ghost_contrast,
        "Ghost Reduction: Contrast",
        "Reduces <recomp-color primary>ghosting</recomp-color> (a faint copy of the other eye bleeding through) by squeezing the image's contrast before it reaches the display. How visible a display's crosstalk is depends on the brightness difference between the two eyes, so compressing the range shrinks the leak directly. Costs contrast across the whole image. <recomp-color primary>100</recomp-color> is off; try <recomp-color primary>90</recomp-color> first and go lower only if edges still ghost.",
        50, 100, 1, 0, false, 100
    );
    config.add_number_option(
        keys::ghost_black_floor,
        "Ghost Reduction: Black Floor",
        "Raises the black level, leaving white alone. Displays that cancel crosstalk themselves (some autostereoscopic panels) subtract part of the opposite eye, which drives dark pixels below zero where they clip — and the clipped part is what you still see as a ghost. Lifting the floor gives that subtraction room to work. Costs black level rather than contrast, and only helps on displays that actually cancel. <recomp-color primary>0</recomp-color> is off; try <recomp-color primary>2</recomp-color>–<recomp-color primary>5</recomp-color>, blacks go grey fast above that.",
        0, 20, 1, 0, false, 0
    );
    config.add_number_option(
        keys::gamma,
        "3D Gamma",
        "Brightens the picture to make up for the light 3D glasses take away. <recomp-color primary>1.00</recomp-color> is off; around <recomp-color primary>1.20</recomp-color> to <recomp-color primary>1.30</recomp-color> suits most passive displays. Black and white stay as they are.",
        1.0, 2.0, 0.05, 2, false, 1.0
    );
    static const char *const mode_dependents[] = {
        keys::separation, keys::convergence, keys::hud_depth, keys::menu_separation, keys::menu_depth, keys::menu_convergence, keys::auto_convergence,
        keys::comfort_target, keys::ghost_contrast, keys::ghost_black_floor, keys::gamma
    };
    for (const char *dependent : mode_dependents) {
        config.add_option_hidden_dependency(dependent, keys::mode, StereoMode::Off);
    }

    // The comfort target only does something with auto convergence on. This is a
    // disable dependency because a second hidden dependency on the same option
    // would override the first one.
    std::vector<recomp::config::ConfigValueVariant> auto_convergence_off = { false };
    config.add_option_disable_dependency(keys::comfort_target, keys::auto_convergence, auto_convergence_off);

    const auto on_change = [](recomp::config::ConfigValueVariant, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
        push_config_to_renderer();
    };
    static const char *const all_options[] = {
        keys::mode, keys::separation, keys::convergence, keys::hud_depth, keys::menu_separation, keys::menu_depth, keys::menu_convergence, keys::auto_convergence,
        keys::comfort_target, keys::ghost_contrast, keys::ghost_black_floor, keys::gamma
    };
    for (const char *key : all_options) {
        config.add_option_change_callback(key, on_change);
    }
}

// Ctrl + arrows slide the separation (left, right) and the convergence (up, down), Ctrl + Page Up and Page Down the HUD
// depth, and Alt in place of Ctrl takes steps five times as big, so a display can be tuned without the settings. The
// values go through the options themselves, so the settings show them and the change callback sends them to the
// renderer. A held combination repeats after a short delay. Called once a frame (src/main/main.cpp, update_gfx).
void sm64::stereo::poll_hotkeys() {
    const Uint8 *keys = SDL_GetKeyboardState(nullptr);
    if (keys == nullptr) {
        return;
    }

    const bool ctrl = (keys[SDL_SCANCODE_LCTRL] != 0) || (keys[SDL_SCANCODE_RCTRL] != 0);
    const bool alt = (keys[SDL_SCANCODE_LALT] != 0) || (keys[SDL_SCANCODE_RALT] != 0);
    constexpr int key_count = 6;
    const bool down[key_count] = {
        keys[SDL_SCANCODE_LEFT] != 0,
        keys[SDL_SCANCODE_RIGHT] != 0,
        keys[SDL_SCANCODE_UP] != 0,
        keys[SDL_SCANCODE_DOWN] != 0,
        keys[SDL_SCANCODE_PAGEUP] != 0,
        keys[SDL_SCANCODE_PAGEDOWN] != 0
    };

    static bool prev_down[key_count] = {};
    static Uint32 next_repeat[key_count] = {};

    const Uint32 now = SDL_GetTicks();
    bool apply[key_count] = {};
    bool any = false;
    for (int i = 0; i < key_count; i++) {
        // The subtraction wraps, so this also holds across SDL_GetTicks' rollover.
        if (down[i] && (ctrl || alt) && (!prev_down[i] || (int32_t(now - next_repeat[i]) >= 0))) {
            next_repeat[i] = now + (prev_down[i] ? 80 : 400);
            apply[i] = true;
            any = true;
        }
        prev_down[i] = down[i];
    }
    if (!any) {
        return;
    }

    recomp::config::Config &config = recompui::config::get_graphics_config();
    if (static_cast<StereoMode>(option_value<uint32_t>(config, keys::mode)) == StereoMode::Off) {
        return;
    }

    const double separation_step = alt ? 5.0 : 1.0;
    const double convergence_step = alt ? 2.5 : 0.5;
    const double hud_depth_step = alt ? 25.0 : 5.0;
    double separation = option_value<double>(config, keys::separation);
    double convergence = option_value<double>(config, keys::convergence);
    double hud_depth = option_value<double>(config, keys::hud_depth);
    separation += (apply[1] ? separation_step : 0.0) - (apply[0] ? separation_step : 0.0);
    convergence += (apply[2] ? convergence_step : 0.0) - (apply[3] ? convergence_step : 0.0);
    hud_depth += (apply[4] ? hud_depth_step : 0.0) - (apply[5] ? hud_depth_step : 0.0);
    separation = std::clamp(separation, 0.0, 50.0);
    convergence = std::clamp(convergence, 0.1, 50.0);
    hud_depth = std::clamp(hud_depth, -100.0, 100.0);

    const std::pair<const char *, double> changes[] = {
        {keys::separation, separation}, {keys::convergence, convergence}, {keys::hud_depth, hud_depth}
    };
    for (const auto &change : changes) {
        config.set_option_value(change.first, change.second);
        config.apply_option_value(change.first);
    }
    push_config_to_renderer();
    std::fprintf(stderr, "[stereo] separation %.0f (%.1f%%) convergence %.1f hud depth %.0f%%\n",
        separation, separation * 0.2, convergence, hud_depth);
}

float sm64::stereo::eye_aspect_ratio(int window_width, int window_height) {
    const float aspect = static_cast<float>(window_width) / static_cast<float>(window_height);
    switch (static_cast<StereoMode>(current_mode.load())) {
        case StereoMode::Off:
            return aspect;
        case StereoMode::SideBySideFull:
            // Each eye fills a half of the window.
            return aspect * 0.5f;
        default:
            // RT64 shows each eye at 16:9 at the widest.
            return std::min(aspect, 16.0f / 9.0f);
    }
}
