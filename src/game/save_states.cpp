// Save states: Save State, Load State and Next Save State Slot, bound in the Controls tab's Hotkeys section (F5, F7 and
// F6 on the keyboard by default). On a controller, the two binding slots of an action make a two-button combo (by
// default both triggers save, both bumpers load, and the left stick's click with the D-pad right picks the next slot);
// one slot alone is a single button. A combo is set to be pressed at the same time, or to be pressed by holding the
// first button and then pressing the second (Graphics: the three combo options). A state is a file in the savestates
// folder beside the settings. The Graphics tab's Save States turns it on (Original: nothing, as in the game). As in
// Conker's Bad Fur Day: Recompiled's.
//
// How a recompiled game can be saved at all is told in the runtime (ultramodern/save_states.hpp): a
// state is taken at a safe point, when every game thread but the running one waits (and the running
// one is at a known call), and loaded at a safe point where every thread is where it was in the state.
// So a key only asks for a save or a load: it's done at the next such moment (within a frame or so),
// and the result is shown in the messages' corner, top left (notices.cpp). Save State Notifications turns off
// the ones saying it was done (saved, loaded, the slot picked); one saying it couldn't be is still shown, as
// nothing else would tell.
//
// A load can only be done where the game's threads wait as they did when the state was taken (the
// runtime checks it: where each is in the game's code, so a state from an earlier version loads too,
// unless that version's game code differs where its threads wait). The game's threads wait at the same
// few places all through the game, so that's within a frame or so almost always; should they not, it
// keeps trying for a few seconds, then says it couldn't.
//
// Each state holds the runtime's (the game's memory, each thread's registers, the clock and the timers,
// the VI's state). The game's own save file (the EEPROM) isn't in a state: loading one never takes back
// what the game has saved. What the patches keep past the game's 8 MB (what the interpolation and the other
// patches remember from the last frame) isn't in it either, so the first frame after a load can be drawn off.
//
// The file: "SM64STAT", the file's version (u32), the program's version (u32 length, text), when it was
// taken (u64, seconds since 1970), a block of the host's own state (u32 length, bytes; empty here, kept so the
// layout is Conker's), then the runtime's state (u32 length, bytes; librecomp/save_states.hpp).
//
// savestates_log.txt beside the settings has each save and load, where each thread waited, and why one couldn't
// be done.
#include "save_states.hpp"

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <SDL.h>

#include "librecomp/game.hpp"
#include "librecomp/save_states.hpp"
#include "ultramodern/ultramodern.hpp"
#include "ultramodern/save_states.hpp"

#include "notices.hpp"

#include "recompinput/input_state.h"
#include "recompinput/profiles.h"

namespace {
    using clock = std::chrono::steady_clock;

    // Whether the Save States option is On (Graphics): the keys do nothing otherwise.
    std::atomic<bool> enabled{ false };

    // A line saying a save, a load or a slot change was done (unless Save State Notifications is Off).
    void notify_done(const std::string& text, bool replace = false) {
        sm64::notices::show(text, replace);
    }

    constexpr char file_magic[8] = { 'S', 'M', '6', '4', 'S', 'T', 'A', 'T' };
    constexpr uint32_t file_version = 1;
    constexpr int slot_count = 9;
    // How long a save or a load keeps trying for a moment it can be done at.
    constexpr auto give_up_after = std::chrono::seconds(5);

    enum class Request { None, Save, Load };

    std::atomic<Request> request = Request::None;
    std::atomic<int> current_slot = 1;
    // The request's, set before it's made (and read only by the safe point callback until it's done).
    int request_slot = 1;
    clock::time_point requested_at;
    std::vector<uint8_t> load_state;
    std::vector<uint8_t> load_progress;
    std::string load_version;
    bool load_same_build = true;
    bool logged_not_now = false;
    std::string last_failure;
    uint32_t attempts = 0;

    std::filesystem::path folder() {
        return recomp::get_config_path() / "savestates";
    }

    std::filesystem::path slot_path(int slot) {
        return folder() / ("slot" + std::to_string(slot) + ".state");
    }

    // savestates_log.txt beside the settings, while save states are new (docs/save-states.md, Debugging): each
    // save and load, where each thread waited, and why one couldn't be done. Written from the first save or load.
    std::mutex log_mutex;
    void log_line(const char* format, ...) {
        static FILE* file = std::fopen((recomp::get_config_path() / "savestates_log.txt").string().c_str(), "w");
        if (file == nullptr) {
            return;
        }
        std::lock_guard lock{log_mutex};
        va_list args;
        va_start(args, format);
        std::vfprintf(file, format, args);
        va_end(args);
        std::fputc('\n', file);
        std::fflush(file);
    }

    // --- The file ---

    template <typename T> void put(std::vector<uint8_t>& out, const T& value) {
        const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&value);
        out.insert(out.end(), bytes, bytes + sizeof(T));
    }

    void put_block(std::vector<uint8_t>& out, const void* data, size_t size) {
        put(out, (uint32_t)size);
        const uint8_t* bytes = static_cast<const uint8_t*>(data);
        out.insert(out.end(), bytes, bytes + size);
    }

    // Written on a thread of its own (a state is 8MB), to a temporary file first, so a slot is never
    // left half written.
    std::mutex write_mutex;
    std::atomic<int> writes_pending{ 0 };
    void write_state(int slot, std::vector<uint8_t> state, std::vector<uint8_t> progress) {
        writes_pending++;
        std::thread([slot, state = std::move(state), progress = std::move(progress)]() {
            struct Done { ~Done() { writes_pending--; } } done;
            std::lock_guard lock{write_mutex};
            std::vector<uint8_t> out;
            out.reserve(state.size() + progress.size() + 256);
            out.insert(out.end(), file_magic, file_magic + sizeof(file_magic));
            put(out, file_version);
            const std::string version = recomp::get_project_version().to_string();
            put_block(out, version.data(), version.size());
            put(out, (uint64_t)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
            put_block(out, progress.data(), progress.size());
            put_block(out, state.data(), state.size());

            std::error_code ec;
            std::filesystem::create_directories(folder(), ec);
            const std::filesystem::path path = slot_path(slot);
            std::filesystem::path temporary = path;
            temporary += ".new";
            {
                std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
                file.write(reinterpret_cast<const char*>(out.data()), (std::streamsize)out.size());
                if (!file.good()) {
                    log_line("[save] slot %d: couldn't write %s", slot, temporary.string().c_str());
                    sm64::notices::show_failure("Couldn't write the state to slot " + std::to_string(slot));
                    return;
                }
            }
            std::filesystem::rename(temporary, path, ec);
            if (ec) {
                log_line("[save] slot %d: couldn't replace %s (%s)", slot, path.string().c_str(), ec.message().c_str());
                sm64::notices::show_failure("Couldn't write the state to slot " + std::to_string(slot));
                return;
            }
            log_line("[save] slot %d written (%zu bytes)", slot, out.size());
        }).detach();
    }

    // Reads a slot's file into its parts. False, with why, if there's none or it isn't one.
    bool read_state(int slot, std::vector<uint8_t>& state, std::vector<uint8_t>& progress, std::string& version, std::string& error) {
        std::ifstream file(slot_path(slot), std::ios::binary);
        if (!file) {
            error = "Slot " + std::to_string(slot) + " is empty";
            return false;
        }
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        size_t at = 0;
        auto get = [&](void* out, size_t size) {
            if (at + size > data.size()) {
                return false;
            }
            std::memcpy(out, data.data() + at, size);
            at += size;
            return true;
        };
        auto get_block = [&](std::vector<uint8_t>& out) {
            uint32_t size = 0;
            if (!get(&size, sizeof(size)) || at + size > data.size()) {
                return false;
            }
            out.assign(data.begin() + at, data.begin() + at + size);
            at += size;
            return true;
        };
        char magic[sizeof(file_magic)] = {};
        uint32_t version_number = 0;
        uint64_t taken = 0;
        std::vector<uint8_t> version_bytes;
        if (!get(magic, sizeof(magic)) || std::memcmp(magic, file_magic, sizeof(magic)) != 0 ||
            !get(&version_number, sizeof(version_number)) || version_number != file_version ||
            !get_block(version_bytes) || !get(&taken, sizeof(taken)) || !get_block(progress) || !get_block(state)) {
            error = "Slot " + std::to_string(slot) + " isn't a state this version can load";
            return false;
        }
        version.assign(version_bytes.begin(), version_bytes.end());
        return true;
    }

    // --- The safe points ---

    void finish() {
        load_state.clear();
        load_state.shrink_to_fit();
        load_progress.clear();
        request = Request::None;
        ultramodern::save_states::set_safe_points_wanted(false);
    }

    // Whether the request has waited too long for a moment it can be done at.
    bool gave_up(const char* what) {
        if (clock::now() - requested_at < give_up_after) {
            return false;
        }
        log_line("[%s] slot %d: gave up after %u tries: %s", what, request_slot, attempts, last_failure.c_str());
        return true;
    }

    void on_safe_point(uint8_t* rdram) {
        const Request pending = request.load();
        if (pending == Request::None) {
            return;
        }
        attempts++;
        // A state is only taken (or loaded) with nothing on its way to the game; that's checked
        // again, with the timers held, as it's done.
        if (!ultramodern::save_states::is_quiet()) {
            last_failure = "the game was busy";
            if (gave_up(pending == Request::Save ? "save" : "load")) {
                sm64::notices::show_failure("Couldn't save now: the game stayed busy. Try again");
                finish();
            }
            return;
        }

        if (pending == Request::Save) {
            std::vector<uint8_t> state;
            std::string error;
            if (!recomp::save_states::capture(rdram, state, error)) {
                last_failure = error;
                if (gave_up("save")) {
                    sm64::notices::show_failure("Couldn't save now (" + error + "). Try again");
                    finish();
                }
                return;
            }
            log_line("[save] slot %d taken after %u tries, thread %d running\n%s", request_slot, attempts,
                (int)osGetThreadId(rdram, NULLPTR),
                recomp::save_states::describe_current_threads(rdram).c_str());
            write_state(request_slot, std::move(state), std::vector<uint8_t>());
            notify_done("State saved to slot " + std::to_string(request_slot));
            finish();
            return;
        }

        std::string error;
        const recomp::save_states::LoadResult result = recomp::save_states::restore(rdram, load_state, error);
        switch (result) {
            case recomp::save_states::LoadResult::Loaded:
                log_line("[load] slot %d loaded after %u tries", request_slot, attempts);
                notify_done("Loaded the state in slot " + std::to_string(request_slot));
                finish();
                break;
            case recomp::save_states::LoadResult::NotNow:
                // Where the threads differ, the first time (it's tried at each safe point).
                if (!logged_not_now) {
                    logged_not_now = true;
                    log_line("[load] slot %d not now: %s\n%s%s", request_slot, error.c_str(),
                        recomp::save_states::describe_threads(rdram, load_state).c_str(),
                        recomp::save_states::describe_current_threads(rdram).c_str());
                }
                last_failure = error;
                if (gave_up("load")) {
                    // A state from another version loads as long as the game's code its threads wait in
                    // is the same; one that never fits most likely comes from a version that changed it.
                    // One from this build was most likely asked for in the middle of something.
                    if (!load_same_build) {
                        sm64::notices::show_failure("Couldn't load slot " + std::to_string(request_slot) +
                            ": it was saved by another version of the program (" + load_version + "), which changed the game's code");
                    }
                    else {
                        sm64::notices::show_failure("Couldn't load slot " + std::to_string(request_slot) +
                            " right now. Try again in a moment");
                    }
                    finish();
                }
                break;
            case recomp::save_states::LoadResult::Invalid:
                log_line("[load] slot %d: %s", request_slot, error.c_str());
                sm64::notices::show_failure("Couldn't load slot " + std::to_string(request_slot) + ": " + error);
                finish();
                break;
        }
    }

    // --- The keys ---

    void start(Request what) {
        request_slot = current_slot;
        requested_at = clock::now();
        attempts = 0;
        last_failure.clear();
        logged_not_now = false;
        request = what;
        ultramodern::save_states::set_safe_points_wanted(true);
    }

    void ask_to_save() {
        if (request.load() != Request::None) {
            return;
        }
        start(Request::Save);
    }

    void ask_to_load() {
        if (request.load() != Request::None) {
            return;
        }
        // The file is read here (once the safe point callback is done with any request, nothing else touches
        // these), then the load is asked for.
        const int slot = current_slot;
        std::string error;
        if (!read_state(slot, load_state, load_progress, load_version, error)) {
            sm64::notices::show_failure(error);
            return;
        }
        load_same_build = recomp::save_states::same_build(load_state);
        log_line("[load] slot %d read: from version %s, %s", slot, load_version.c_str(),
            load_same_build ? "this build" : "another build");
        start(Request::Load);
    }

}

void sm64::save_states::set_enabled(bool value) {
    enabled = value;
}

void sm64::save_states::next_slot() {
    current_slot = current_slot % slot_count + 1;
    notify_done("Save state slot " + std::to_string(current_slot.load()), true);
}

namespace {
    // How a controller combo (both binding slots of an action) is pressed: at the same time, or the first button
    // held and then the second pressed. Set in Graphics, one for each action.
    enum class ComboStyle { Together, HoldFirst };
    enum ActionIndex { action_save, action_load, action_slot, action_count };
    std::atomic<int> combo_styles[action_count] = {};

    // How long apart two buttons can go down and still be at the same time, and how long the first is held before
    // the second goes down in the other style (ms).
    constexpr int64_t combo_window_ms = 150;

    struct ActionState {
        recompinput::GameInput input;
        bool key_was_down = false;
        bool single_was_down[2] = {};
        bool down[2] = {};
        int64_t down_at[2] = {};
        bool both_was_down = false;
    };

    bool is_controller_field(const recompinput::InputField& field) {
        return field.input_type == recompinput::InputType::ControllerDigital ||
            field.input_type == recompinput::InputType::ControllerAnalog;
    }

    // Whether the action fires this frame: a key of its keyboard bindings going down, or its controller binding
    // going down (a single button), or its combo (both slots) completed in the style set.
    bool action_fires(ActionState& state, ComboStyle style, int64_t now_ms) {
        bool fire = false;

        const int keyboard_profile = recompinput::profiles::get_sp_keyboard_profile_index();
        bool key_down = false;
        if (keyboard_profile >= 0) {
            for (size_t i = 0; i < recompinput::num_bindings_per_input; i++) {
                const recompinput::InputField& field = recompinput::profiles::get_input_binding(keyboard_profile, state.input, i);
                if (field.input_type == recompinput::InputType::Keyboard && recompinput::get_input_digital(0, field)) {
                    key_down = true;
                }
            }
        }
        if (key_down && !state.key_was_down) {
            fire = true;
        }
        state.key_was_down = key_down;

        const int controller_profile = recompinput::profiles::get_sp_controller_profile_index();
        recompinput::InputField fields[2];
        bool bound[2] = {};
        if (controller_profile >= 0) {
            for (size_t i = 0; i < 2; i++) {
                fields[i] = recompinput::profiles::get_input_binding(controller_profile, state.input, i);
                bound[i] = is_controller_field(fields[i]);
            }
        }
        bool pressed[2] = {};
        for (size_t i = 0; i < 2; i++) {
            pressed[i] = bound[i] && recompinput::get_input_digital(0, fields[i]);
        }

        if (bound[0] && bound[1]) {
            // A combo. It's judged when both are down at last: the later button's press.
            for (size_t i = 0; i < 2; i++) {
                if (pressed[i] && !state.down[i]) {
                    state.down_at[i] = now_ms;
                }
                state.down[i] = pressed[i];
            }
            const bool both = pressed[0] && pressed[1];
            if (both && !state.both_was_down) {
                const int64_t gap = state.down_at[1] - state.down_at[0];
                const bool ok = (style == ComboStyle::Together) ? (gap <= combo_window_ms && gap >= -combo_window_ms) : (gap >= combo_window_ms);
                if (ok) {
                    fire = true;
                }
            }
            state.both_was_down = both;
            state.single_was_down[0] = state.single_was_down[1] = false;
        }
        else {
            // One button, or none: either slot's press is the action.
            for (size_t i = 0; i < 2; i++) {
                if (pressed[i] && !state.single_was_down[i]) {
                    fire = true;
                }
                state.single_was_down[i] = pressed[i];
                state.down[i] = false;
            }
            state.both_was_down = false;
        }
        return fire;
    }
}

void sm64::save_states::set_combo_style(int action, int style) {
    if (action >= 0 && action < action_count) {
        combo_styles[action] = style;
    }
}

void sm64::save_states::poll() {
    if (!enabled.load()) {
        return;
    }

    static ActionState actions[action_count] = {
        { recompinput::GameInput::SAVE_STATE },
        { recompinput::GameInput::LOAD_STATE },
        { recompinput::GameInput::NEXT_STATE_SLOT },
    };
    const int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(clock::now().time_since_epoch()).count();
    const bool active = ultramodern::is_game_started() && !recompinput::game_input_disabled();
    bool fires[action_count];
    for (int i = 0; i < action_count; i++) {
        // Judged every frame, so a button held while a menu is open doesn't act when it closes.
        fires[i] = action_fires(actions[i], static_cast<ComboStyle>(combo_styles[i].load()), now_ms) && active;
    }
    if (fires[action_save]) {
        ask_to_save();
    }
    if (fires[action_slot]) {
        next_slot();
    }
    if (fires[action_load]) {
        ask_to_load();
    }
}

void sm64::save_states::wait_for_writes() {
    for (int waited = 0; writes_pending.load() > 0 && waited < 500; waited++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void sm64::save_states::init() {
    ultramodern::save_states::set_safe_point_callback(on_safe_point);
}
