#ifndef __GLIDEN64_PACKS_HPP__
#define __GLIDEN64_PACKS_HPP__

#include <filesystem>
#include <string>

namespace sm64::texture_packs {
    // src/game/gliden64_packs.cpp: asks (prompts) about each GLideN64 texture pack (.htc or .hts) in the mods folder not
    // converted yet, then converts the ones the player agrees to (RT64 finds a texture by its Rice name, so a converted
    // pack needs nothing dumped). Called when the launcher opens and, through RecompFrontend, before the Mods menu rescans.
    void unpack_gliden64_packs();
    // On the main thread (update_gfx): shows the prompts and the conversion's progress, and once a pack is done has the
    // runtime open it.
    void update_unpacking();
    // The mod id of the pack a .htc unpacks into.
    std::string gliden64_pack_id(const std::filesystem::path& htc);
    // Registers the .htc and .hts extensions with the Mods menu's installer and the rescan with the unpacking.
    void register_file_extensions();
}

#endif
