#ifndef __SM64_SAVE_STATES_HPP__
#define __SM64_SAVE_STATES_HPP__

namespace sm64::save_states {
    // Registers the runtime's safe point callback (the states are taken and loaded at its moments).
    void init();

    // The Save States option's value (src/game/config.cpp, Graphics). Off, the keys do nothing.
    void set_enabled(bool enabled);

    // Reads the keys and the gamepad's chords, once a frame from the main thread (src/main/main.cpp, update_gfx).
    void poll();

    // The next slot, 1 to 9 and round.
    void next_slot();

    // Waits (a few seconds at most) for the states being written, at exit.
    void wait_for_writes();
}

#endif
