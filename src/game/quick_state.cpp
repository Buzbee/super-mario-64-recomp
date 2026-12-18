// Quick Save: one save state in memory, saved and loaded with a key, so a risky jump can be tried again.
//
// The state itself is N64ModernRuntime's (librecomp/save_states.hpp, ultramodern/save_states.hpp tell how it is taken
// and why a recompiled game is hard to save): the game's 8 MB, each thread's registers, the clock, the timers and the VI.
// It can only be taken or loaded at a safe point, a moment when every game thread but the running one waits and nothing
// is on its way to the game. poll() only records a request and asks the runtime for safe points (they are not asked for
// otherwise, as each costs a walk of the running thread's stack); the first safe point does the work, and the request
// is given up on after a few seconds without one.
//
// What a state does not hold: the memory the patches' own code keeps past the game's 8 MB (what the interpolation and
// the other patches remember from the last frame is the current frame's, so the first frame after a load can be drawn
// from the wrong one), the renderer's frames and caches, and the sound queued for the speakers. The save file (EEPROM)
// is the game's own and is not touched. With the option Original, nothing here runs.
#include "quick_state.hpp"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "librecomp/save_states.hpp"
#include "ultramodern/save_states.hpp"

namespace {
    enum Request : int {
        None = 0,
        Save = 1,
        Load = 2,
    };

    constexpr uint32_t give_up_after_ms = 3000;
    constexpr uint32_t message_ms = 2500;

    std::atomic<bool> enabled{ false };
    std::atomic<int> pending{ None };
    std::atomic<uint32_t> pending_since{ 0 };

    // The slot. Only the safe point's thread touches it (the game's threads take turns), the mutex is for the sake of it.
    std::mutex slot_mutex;
    std::vector<uint8_t> slot;

    std::mutex message_mutex;
    std::string message;
    std::atomic<uint32_t> message_serial{ 0 };

    void say(const char *text) {
        {
            std::lock_guard lock{ message_mutex };
            message = text;
        }
        message_serial++;
        printf("Quick Save: %s\n", text);
    }

    void finish(const char *text) {
        pending = None;
        ultramodern::save_states::set_safe_points_wanted(false);
        say(text);
    }

    // On a game thread, at a safe point (see above).
    void safe_point(uint8_t *rdram) {
        const int what = pending.load();
        if (what == None) {
            ultramodern::save_states::set_safe_points_wanted(false);
            return;
        }

        std::string error;
        if (what == Save) {
            std::vector<uint8_t> state;
            if (recomp::save_states::capture(rdram, state, error)) {
                std::lock_guard lock{ slot_mutex };
                slot.swap(state);
                finish("state saved");
                return;
            }
        }
        else {
            std::lock_guard lock{ slot_mutex };
            if (slot.empty()) {
                finish("nothing saved yet");
                return;
            }
            switch (recomp::save_states::restore(rdram, slot, error)) {
            case recomp::save_states::LoadResult::Loaded:
                finish("state loaded");
                return;
            case recomp::save_states::LoadResult::Invalid:
                slot.clear();
                fprintf(stderr, "Quick Save: the state is not valid: %s\n", error.c_str());
                finish("the saved state can't be loaded");
                return;
            case recomp::save_states::LoadResult::NotNow:
                break;
            }
        }

        // Not now: try again at the next safe point, until it has been too long.
        if (uint32_t(SDL_GetTicks() - pending_since.load()) > give_up_after_ms) {
            fprintf(stderr, "Quick Save: gave up: %s\n", error.c_str());
            finish(what == Save ? "couldn't save here" : "couldn't load here");
        }
    }

    void request(Request what) {
        if (!enabled.load()) {
            return;
        }
        int expected = None;
        if (!pending.compare_exchange_strong(expected, what)) {
            return;
        }
        pending_since = SDL_GetTicks();
        ultramodern::save_states::set_safe_points_wanted(true);
    }
}

void sm64::quick_state::set_enabled(bool value) {
    ultramodern::save_states::set_safe_point_callback(&safe_point);
    enabled = value;
    if (!value) {
        pending = None;
        ultramodern::save_states::set_safe_points_wanted(false);
        std::lock_guard lock{ slot_mutex };
        slot.clear();
    }
}

void sm64::quick_state::poll(SDL_Window *window) {
    if (enabled.load()) {
        const Uint8 *keys = SDL_GetKeyboardState(nullptr);
        bool save_down = (keys != nullptr) && (keys[SDL_SCANCODE_F5] != 0);
        bool load_down = (keys != nullptr) && (keys[SDL_SCANCODE_F9] != 0);

        const int joysticks = SDL_NumJoysticks();
        for (int i = 0; i < joysticks; i++) {
            if (!SDL_IsGameController(i)) {
                continue;
            }
            SDL_GameController *controller = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
            if ((controller == nullptr) || !SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_BACK)) {
                continue;
            }
            save_down |= SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_DOWN) != 0;
            load_down |= SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_UP) != 0;
        }

        static bool prev_save = false;
        static bool prev_load = false;
        if (save_down && !prev_save) {
            request(Save);
        }
        if (load_down && !prev_load) {
            request(Load);
        }
        prev_save = save_down;
        prev_load = load_down;
    }

    // The last result, in the window's title for a moment.
    static uint32_t shown_serial = 0;
    static uint32_t shown_at = 0;
    static std::string base_title;
    const uint32_t serial = message_serial.load();
    if ((serial != shown_serial) && (window != nullptr)) {
        shown_serial = serial;
        shown_at = SDL_GetTicks();
        if (base_title.empty()) {
            base_title = SDL_GetWindowTitle(window);
        }
        std::string text;
        {
            std::lock_guard lock{ message_mutex };
            text = message;
        }
        SDL_SetWindowTitle(window, (base_title + " - " + text).c_str());
    }
    else if ((shown_at != 0) && !base_title.empty() && (uint32_t(SDL_GetTicks() - shown_at) > message_ms) && (window != nullptr)) {
        SDL_SetWindowTitle(window, base_title.c_str());
        shown_at = 0;
    }
}
