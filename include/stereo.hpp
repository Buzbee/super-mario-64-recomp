#ifndef __SM64_STEREO_HPP__
#define __SM64_STEREO_HPP__

#include "librecomp/config.hpp"

// Stereoscopic 3D (stereo.cpp): the options on the Graphics tab, and what the game needs of them.
namespace sm64::stereo {
    // Adds the stereoscopic 3D options to the graphics tab. Call between create_graphics_tab() and
    // recompui::config::finalize().
    void add_graphics_options(recomp::config::Config &config);

    // Sends the current settings to the renderer. Call once after finalize() so the saved settings apply from the first
    // frame.
    void push_config_to_renderer();

    // The hotkeys: Ctrl or Alt with the arrows and Page Up and Page Down. Call once a frame.
    void poll_hotkeys();

    // The menu scenes (patches/interpolation.c, STEREO_SCENE_*): the world (and the star select), the Mario head of the title
    // and game over screens, and the file select.
    enum class Scene : int { World = 0, MarioHead = 1, FileSelect = 2 };
    // Which scene is up. With 3D on, the Mario head draws with Menu Depth and Menu Convergence and the file select with a
    // fixed 25% of the separation, both with Auto Convergence off; the world with the settings as they are. Called every
    // frame; sends to the renderer only on a change. Safe to call from any thread.
    void set_menu_scene(int scene);

    // Extra widening for the game's culling of objects at the screen's sides, so that an object only one eye sees isn't
    // culled. 1.0 when stereo is off. Safe to call from any thread.
    float frustum_margin();

    // The aspect ratio RT64 draws each eye at for a window of this size, the one the game's widescreen code has to
    // match: half the window's width with SbS (Full), the window's capped at 16:9 with the other stereo modes, and the
    // window's own with Stereoscopic 3D Off. Safe to call from any thread.
    float eye_aspect_ratio(int window_width, int window_height);
}

#endif
