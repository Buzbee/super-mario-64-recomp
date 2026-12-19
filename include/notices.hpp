#ifndef __SM64_NOTICES_HPP__
#define __SM64_NOTICES_HPP__

#include <string>

namespace sm64::notices {
    // Registers the Save State Notifications option (src/game/config.cpp, Graphics tab).
    void set_enabled(bool enabled);

    // A line in the top left corner for a few seconds. Any thread. With replace, it takes the place of the one
    // shown (and of an earlier replace waiting), as the slot is as F6 is pressed again and again.
    void show(const std::string& text, bool replace = false);

    // The same for a line saying something couldn't be done: shown whatever the option is.
    void show_failure(const std::string& text);

    // Shows what is waiting. Call once a frame from the main thread (src/main/main.cpp, update_gfx).
    void update();
}

#endif
