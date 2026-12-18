#ifndef __SM64_QUICK_STATE_HPP__
#define __SM64_QUICK_STATE_HPP__

#include <SDL.h>

namespace sm64::quick_state {
    // The Quick Save option's value (src/game/config.cpp). Off, the keys do nothing and the runtime is not asked for its
    // safe points.
    void set_enabled(bool enabled);

    // Reads the keys, and shows the last result in the window's title for a moment. F5 saves, F9 loads; on a gamepad,
    // Back with the D-pad down saves and with the D-pad up loads. Call once a frame from the thread that owns the
    // window (src/main/main.cpp, update_gfx).
    void poll(SDL_Window *window);
}

#endif
