#ifndef __SM64_MONITOR_HPP__
#define __SM64_MONITOR_HPP__

#include <SDL.h>

#include "librecomp/config.hpp"

namespace sm64::monitor {
    // Adds the Monitor option to the graphics tab. Call between create_graphics_tab() and recompui::config::finalize().
    void add_graphics_options(recomp::config::Config &config);

    // Moves the window to the monitor the option names whenever the applied value changes, and once on the first call
    // (so a saved choice takes effect at start). In fullscreen the window leaves it, moves and goes back. Call once a
    // frame from the thread that owns the window (src/main/main.cpp, update_gfx).
    void poll(SDL_Window *window);
}

#endif
