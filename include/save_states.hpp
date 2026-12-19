#ifndef __SM64_SAVE_STATES_HPP__
#define __SM64_SAVE_STATES_HPP__

namespace sm64::save_states {
    // Registers the runtime's safe point callback (the states are taken and loaded at its moments).
    void init();

    // The Save States option's value (src/game/config.cpp, Graphics). Off, the keys do nothing.
    void set_enabled(bool enabled);

    // How an action's controller combo (both of its binding slots) is pressed: 0 save, 1 load, 2 next slot; style 0 at
    // the same time, 1 the first button held and then the second pressed (the Graphics tab's combo options).
    void set_combo_style(int action, int style);

    // Reads the hotkeys' bindings (Controls tab) and the combo styles, once a frame from the main thread (src/main/main.cpp, update_gfx).
    void poll();

    // The next slot, 1 to 9 and round.
    void next_slot();

    // Waits (a few seconds at most) for the states being written, at exit.
    void wait_for_writes();
}

#endif
