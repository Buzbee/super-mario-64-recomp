// The settings: RecompFrontend's General, Controls, Graphics, Sound and Mods tabs, with its default bindings, and the
// game's own enhancements on the Graphics tab. Each enhancement has an Original value that plays as the console does
// (README, Modern enhancements). RecompFrontend's own Graphics options carry the rest: Resolution and MS Anti-Aliasing
// (high resolution), Framerate (interpolation to the display's rate), Aspect Ratio and HUD Placement (widescreen,
// patches/widescreen.c). Hi-res Font is src/game/hires_font.cpp, the one enhancement that defaults to Original (the
// game's own pixel art), with On on the menu.

#include <atomic>
#include <filesystem>

#include "recompui/config.h"
#include "recompui/renderer.h"
#include "util/file.h"
#include "sm64.h"
#include "stereo.hpp"
#include "monitor.hpp"
#include "save_states.hpp"
#include "notices.hpp"

namespace {
    enum class InputLag {
        Reduced,
        Original,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> input_lag_options = {
        {InputLag::Reduced, "Reduced", "Reduced"},
        {InputLag::Original, "Original", "Original"},
    };
    const std::string input_lag_option = "input_lag";

    enum class LevelOfDetail {
        Original,
        High,
        Highest,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> level_of_detail_options = {
        {LevelOfDetail::Original, "Original", "Original"},
        {LevelOfDetail::High, "High", "High"},
        {LevelOfDetail::Highest, "Highest", "Highest"},
    };
    const std::string level_of_detail_option = "level_of_detail";

    enum class DrawDistance {
        Original,
        High,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> draw_distance_options = {
        {DrawDistance::Original, "Original", "Original"},
        {DrawDistance::High, "High", "High"},
    };
    const std::string draw_distance_option = "draw_distance";

    enum class HiresFont {
        On,
        Original,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> hires_font_options = {
        {HiresFont::On, "On", "On"},
        {HiresFont::Original, "Original", "Original"},
    };
    const std::string hires_font_option = "hires_font";

    enum class CopyFramesToRam {
        Off,
        Original,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> copy_frames_to_ram_options = {
        {CopyFramesToRam::Off, "Off", "Off"},
        {CopyFramesToRam::Original, "Original", "Original"},
    };
    const std::string copy_frames_to_ram_option = "copy_frames_to_ram";

    enum class CannonReticle {
        Landing,
        Original,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> cannon_reticle_options = {
        {CannonReticle::Landing, "Landing", "Landing"},
        {CannonReticle::Original, "Original", "Original"},
    };
    const std::string cannon_reticle_option = "cannon_reticle";

    enum class SaveStates {
        On,
        Original,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> save_states_options = {
        {SaveStates::On, "On", "On"},
        {SaveStates::Original, "Original", "Original"},
    };
    const std::string save_states_option = "save_states";

    enum class SaveStateNotifications {
        On,
        Off,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> save_state_notifications_options = {
        {SaveStateNotifications::On, "On", "On"},
        {SaveStateNotifications::Off, "Off", "Off"},
    };
    const std::string save_state_notifications_option = "save_state_notifications";

    enum class SaveStateCombo {
        Together,
        HoldFirst
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> save_state_combo_options = {
        {SaveStateCombo::Together, "Together", "Together"},
        {SaveStateCombo::HoldFirst, "Hold First", "Hold First"},
    };
    struct SaveStateComboOption {
        const char* key;
        const char* name;
        int action;
    };
    const SaveStateComboOption save_state_combo_option_list[] = {
        { "save_state_combo", "Save State Combo", 0 },
        { "load_state_combo", "Load State Combo", 1 },
        { "next_slot_combo", "Next Slot Combo", 2 },
    };

    // Read on the game thread every frame (src/game/recomp_api.cpp).
    std::atomic<bool> reduced_input_lag_setting{ true };
    std::atomic<uint32_t> level_of_detail_setting{ static_cast<uint32_t>(LevelOfDetail::High) };
    std::atomic<uint32_t> draw_distance_setting{ static_cast<uint32_t>(DrawDistance::High) };
    std::atomic<bool> cannon_reticle_setting{ false };
}

bool sm64::reduced_input_lag() {
    return reduced_input_lag_setting.load(std::memory_order_relaxed);
}

uint32_t sm64::level_of_detail_divisor() {
    // The distance a level-of-detail switch compares is divided by this: High picks each model at 4 times the game's
    // distance, Highest always the nearest one (a distance of 0 is inside every closest range the game draws).
    switch (static_cast<LevelOfDetail>(level_of_detail_setting.load(std::memory_order_relaxed))) {
        case LevelOfDetail::High:
            return 4;
        case LevelOfDetail::Highest:
            return 0;
        default:
            return 1;
    }
}

uint32_t sm64::draw_distance_scale() {
    // High draws an object the game hides for its distance out to 4 times that distance (patches/draw_distance.c).
    switch (static_cast<DrawDistance>(draw_distance_setting.load(std::memory_order_relaxed))) {
        case DrawDistance::High:
            return 4;
        default:
            return 1;
    }
}

bool sm64::cannon_reticle() {
    return cannon_reticle_setting.load(std::memory_order_relaxed);
}

void sm64::init_config() {
    std::filesystem::path app_dir = recompui::file::get_app_folder_path();
    if (!app_dir.empty()) {
        std::filesystem::create_directories(app_dir);
    }

    recompui::config::GeneralTabOptions general_options{};
    // Rumble Strength drives Shindou's rumble (patches/rumble.c), 0 keeping the gamepad still as the USA release does.
    general_options.has_rumble_strength = true;
    general_options.has_gyro_sensitivity = true;
    general_options.has_mouse_sensitivity = true;
    recompui::config::create_general_tab(general_options);
    recompui::config::create_controls_tab();

    recomp::config::Config& graphics = recompui::config::create_graphics_tab();
    graphics.add_enum_option(
        input_lag_option,
        "Input Lag",
        "<b>Reduced:</b> each frame is shown at the first refresh after the game has drawn it, so what you press shows "
        "on screen one frame (33 ms) sooner."
        "<br/>"
        "<b>Original:</b> each frame is shown a frame later, as on the console, which keeps one frame drawn ahead.",
        input_lag_options,
        InputLag::Reduced
    );
    // Called on load too, and while the menu previews a change.
    graphics.add_option_change_callback(input_lag_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            reduced_input_lag_setting = static_cast<InputLag>(std::get<uint32_t>(cur_value)) == InputLag::Reduced;
        });

    graphics.add_enum_option(
        level_of_detail_option,
        "Level of Detail",
        "How far away Mario and the other models switch to their less detailed versions."
        "<br/>"
        "<b>High:</b> 4 times as far as the game's own distances. <b>Highest:</b> always the most detailed. "
        "<b>Original:</b> the game's own distances.",
        level_of_detail_options,
        LevelOfDetail::High
    );
    graphics.add_option_change_callback(level_of_detail_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            level_of_detail_setting = std::get<uint32_t>(cur_value);
        });

    graphics.add_enum_option(
        draw_distance_option,
        "Draw Distance",
        "How far from Mario objects are drawn. The game hides an object further away than its own distance, 4000 "
        "units for most; out there it still moves and acts as the game has it, and only what is drawn changes."
        "<br/>"
        "<b>High:</b> 4 times as far as the game's own distances. <b>Original:</b> the game's own distances.",
        draw_distance_options,
        DrawDistance::High
    );
    graphics.add_option_change_callback(draw_distance_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            draw_distance_setting = std::get<uint32_t>(cur_value);
        });

    graphics.add_enum_option(
        cannon_reticle_option,
        "Cannon Reticle",
        "A ring on the ground where Mario will land while he aims a cannon, and a dotted line along the flight to it. "
        "The shot leaves along the barrel and then falls, so it lands below where the barrel points (out of the picture "
        "when you aim high); the flight is worked out with the game's own physics and floor (it doesn't look at walls "
        "on the way). In 3D the ring and the dots lie in the world at their own depth."
        "<br/>"
        "<b>Landing:</b> shown while aiming. <b>Original:</b> nothing, as in the game.",
        cannon_reticle_options,
        CannonReticle::Original
    );
    graphics.add_option_change_callback(cannon_reticle_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            cannon_reticle_setting = static_cast<CannonReticle>(std::get<uint32_t>(cur_value)) == CannonReticle::Landing;
        });

#ifndef __EMSCRIPTEN__
    sm64::save_states::init();
    graphics.add_enum_option(
        save_states_option,
        "Save States",
        "Save states, as in an emulator, to try a risky jump again. They are bound in the Controls tab's Hotkeys section: "
        "by default <b>F5</b> saves the game to the current slot, <b>F7</b> loads it back and <b>F6</b> picks the next "
        "slot (1 to 9), and on a gamepad both triggers save, both bumpers load, and the left stick's click with the "
        "D-pad right picks the next slot. Binding both controller slots of an action makes a two-button combo. A state is "
        "a file in the savestates folder beside the settings. It holds the game's memory, its threads and its clock, not "
        "the game's own save file, and what the patches remember from the last frame is not in it, so the first frame "
        "after a load can be off."
        "<br/>"
        "<b>On:</b> the hotkeys work. <b>Original:</b> nothing, as in the game.",
        save_states_options,
        SaveStates::Original
    );
    graphics.add_option_change_callback(save_states_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            sm64::save_states::set_enabled(static_cast<SaveStates>(std::get<uint32_t>(cur_value)) == SaveStates::On);
        });
    graphics.add_enum_option(
        save_state_notifications_option,
        "Save State Notifications",
        "Shows a line in the top left corner when a save state is saved or loaded and when another slot is picked. "
        "With <b>Off</b> they aren't shown; a line saying one couldn't be saved or loaded still is.",
        save_state_notifications_options,
        SaveStateNotifications::On
    );
    graphics.add_option_change_callback(save_state_notifications_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            sm64::notices::set_enabled(static_cast<SaveStateNotifications>(std::get<uint32_t>(cur_value)) == SaveStateNotifications::On);
        });
    for (const SaveStateComboOption& combo : save_state_combo_option_list) {
        graphics.add_enum_option(
            combo.key,
            combo.name,
            "How the controller combo is pressed, when both controller slots of the action are bound in the Controls tab. "
            "<br/>"
            "<b>Together:</b> both buttons go down at the same time. <b>Hold First:</b> hold the first button, then press "
            "the second. One button alone just presses it.",
            save_state_combo_options,
            SaveStateCombo::Together
        );
        const int action = combo.action;
        graphics.add_option_change_callback(combo.key,
            [action](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
                sm64::save_states::set_combo_style(action, static_cast<int>(std::get<uint32_t>(cur_value)));
            });
    }
#endif

    sm64::init_hires_font();
    graphics.add_enum_option(
        hires_font_option,
        "Hi-res Font",
        "The HUD, the power meter and the letters of the dialogs and menus, smoothed from the game's own pixel art "
        "(each upscaled four times when it is first drawn, and kept in the app folder)."
        "<br/>"
        "<b>On:</b> smooth at any resolution. <b>Original:</b> the game's own texels, as blocks at high resolution.",
        hires_font_options,
        HiresFont::Original
    );
    graphics.add_option_change_callback(hires_font_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            sm64::set_hires_font(static_cast<HiresFont>(std::get<uint32_t>(cur_value)) == HiresFont::On);
        });

    // The game never reads a frame back from memory (no screen samples a framebuffer, nothing writes into one), so
    // the copy RT64 makes of every frame into RDRAM, a second draw of it at 320x240, is work nothing uses. Still, it
    // is an option, in case a mod or an unknown path needs it. The render context reads it when it is made, at
    // startup after this loads, so a change takes effect on the next start. Its default is set here first: a first
    // start has no graphics.json, and then loading calls no callback, which would leave RT64's own default (on).
    recompui::renderer::set_render_to_ram(false);
    graphics.add_enum_option(
        copy_frames_to_ram_option,
        "Copy Frames to RAM",
        "Whether every frame is also copied back into the console's memory, as the N64 leaves it there for the game "
        "to read. The copy is a second draw of each frame at 320x240."
        "<br/>"
        "<b>Off:</b> no copy. The game doesn't read its frames back. "
        "<b>Original:</b> every frame is copied, as on the console."
        "<br/>"
        "Takes effect the next time the game is started.",
        copy_frames_to_ram_options,
        CopyFramesToRam::Off
    );
    graphics.add_option_change_callback(copy_frames_to_ram_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            recompui::renderer::set_render_to_ram(
                static_cast<CopyFramesToRam>(std::get<uint32_t>(cur_value)) == CopyFramesToRam::Original);
        });

#ifndef __EMSCRIPTEN__
    // Not on the web page: its RT64 has no shader to pack two eyes into one frame.
    sm64::stereo::add_graphics_options(graphics);
    sm64::monitor::add_graphics_options(graphics);
#endif

    recompui::config::create_sound_tab();
    recompui::config::create_mods_tab();
    recompui::config::finalize();

    // The saved stereo settings, to the renderer before the first frame.
#ifndef __EMSCRIPTEN__
    sm64::stereo::push_config_to_renderer();
#endif
}
