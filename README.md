# Super Mario 64: Recompiled

> **Made with AI.** Almost all of the code, documentation and tests in this repo were written by AI agents
> (Claude), directed and play-tested by a person. None of it is offered to the upstream projects it builds on, which
> don't take AI-written code.

A native PC port of the N64 *Super Mario 64* (USA), made by static recompilation
([N64Recomp](https://github.com/N64Recomp/N64Recomp) + [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime) +
[RT64](https://github.com/rt64/rt64), with [RecompFrontend](https://github.com/N64Recomp/RecompFrontend)'s launcher
and menus): the game's own MIPS code translated to C and run natively, with RT64 drawing it. The symbols come from the
[n64decomp/sm64](https://github.com/n64decomp/sm64) decompilation. It is not an emulator.

The repo holds no ROM, no asset from the game and no data extracted from it: you supply your own ROM, and nothing in
git or CI is made from one except the symbol names and addresses in `syms/`.

**Status:** the desktop build plays: sound (the audio microcode recompiled), saves (EEPROM, kept across restarts) and
keyboard and gamepad input, drawn at the display's rate (the game runs at 30 and RT64 interpolates the frames between,
with nothing smeared at camera cuts, warps or spawns). Bob-omb Battlefield has been played from the file select
through King Bob-omb's star and back to the castle. It also builds into a web page (Chrome and Firefox, through WebGPU)
that plays the same.

**The web page plays at [n64hub.com/super-mario-64](https://n64hub.com/super-mario-64/)**,
from your own ROM through its Load ROM ([docs/web.md](docs/web.md)).

## Modern enhancements

Every one of these is an option on the settings menu's Graphics tab (rumble's is on its General tab), and every option
has an Original value that runs the game as it shipped.

- **High resolution**: renders at the window's size, up to 4K and beyond, instead of 320×240, with 2× MSAA. The 3D,
  the fades and the wipes are sharp at any size.
- **Hi-res text**, off by default (Hi-res Font On turns it on): the HUD's numbers and icons, the power meter, and the
  letters of the dialogs, the pause screen, the act select and the file select are drawn smooth at any size instead of
  as the game's own pixel art, where at 4K each texel is a block of about 9×9 pixels. Nothing is shipped for it: the
  game upscales each of these textures four times from your ROM (with xBRZ, a pixel-art scaler) the first time it draws
  it, and keeps the result in a `hires_font` folder beside its settings, so a new letter shows as the original for one
  frame, once.
- **Smooth motion at the display's rate**: RT64 interpolates between the game's frames up to the monitor's refresh
  rate, 60 on a 60 Hz screen and more on a faster one, or at a rate set by hand. The game logic stays at 30, as on the
  console: Mario, the camera and every object move 30 times a second, and only what is drawn between is new.
- **Lower input lag**: the game shows each frame at the first screen refresh after it has drawn it, instead of a frame
  later, so what you press shows on screen one frame (33 ms) sooner.
- **Widescreen**: the view widens to the window's aspect ratio (the same height of the world, more of it at the
  sides), and the game keeps up at the sides: objects there are drawn instead of culled as off screen, the sky has
  enough columns, the HUD's lives, stars, timer and camera icon move out to the window's edges, the fades, the pause
  screen's shade and the cannon's black cover the whole window, the star and circle wipes start and end beyond its
  corners, and the title screen's tiled backdrop reaches its edges. The black lines the game keeps at the top and the
  bottom of the screen (8 of its 240, hidden on a television by its overscan) are gone, so the picture fills the
  window from top to bottom; Original keeps them. The dialogs, the menus and the coin counter stay
  centred, as the game centres them. The file select keeps its 4:3 box.
- **Stereoscopic 3D**, off by default: the game is drawn once for each eye and packed for the display, in side by
  side, top and bottom, full side by side, cross-eye, row, column or checkerboard interlaced (and row interlaced
  reversed), red/cyan anaglyph, or Leia SR glasses-free (Windows, with the SR Platform installed). Stereo Separation
  sets the depth strength, Stereo Convergence the distance that sits on the screen, Auto Convergence pulls the screen
  plane in when something would pop out too far (Comfort Target says how far), and HUD Depth (-100 to 100 %) moves the
  HUD, the dialogs and the text off the screen plane; Menu Depth (a percentage of the separation, with Auto Convergence off)
  and Menu Convergence set the depth of Mario's head on the title screen and the game over screen (a convergence farther than
  the head brings it out of the screen); Menu Separation sets the depth of the file select and the star select, apart from the game's; Ghost Reduction and 3D Gamma tune the picture for the display.
  The sky is flat art, so it stays behind the world, and objects at the sides are not culled for one eye. While
  playing, Ctrl and the arrows change the separation (left, right) and the convergence (up, down), Ctrl and Page
  Up or Down the HUD depth, and Alt in place of Ctrl takes bigger steps. Not on the web page. It draws every frame
  twice, so it costs about twice the GPU time.
- **Model detail**: models keep their detailed versions four times as far out. Mario switches to a plainer model at
  600 and 1600 units while he moves, which at the camera's usual distance means the middle one: with this, it is the
  full one.
- **Cannon reticle**, off by default (Cannon Reticle Landing turns it on): a ring on the ground where Mario will land
  while he aims a cannon, and a dotted line along the flight to it. The shot leaves along the barrel and then falls
  under gravity, so it lands below where the barrel points, and out of the picture when you aim high; the dots show the
  way. The flight is worked out with the game's own physics and floor, without looking at walls on the way, so it is an
  estimate. It adds nothing to the game: no object and no change to the camera or Mario. In stereoscopic 3D each dot
  and the ring lie in the world at their own depth.
- **Save States**, off by default (Save States On turns it on): save states as in an emulator, to try a risky jump
  again. F5 saves the game to the current slot, F7 loads it back and F6 picks the next slot (1 to 9); on a gamepad,
  both triggers save, both bumpers load, and the left stick's click with the D-pad right picks the next slot. All three
  are in the Controls tab's Hotkeys section and can be rebound; binding both controller slots of an action makes a
  two-button combo, and the Save State Combo, Load State Combo and Next Slot Combo options choose whether a combo is
  pressed together or by holding the first button and then pressing the second. A state is a file in the
  savestates folder beside the settings, so it stays when the game is closed. It holds the game's memory, its threads
  and its clock, taken at the next safe moment after the key (N64ModernRuntime's save states, as in Conker's Bad Fur
  Day: Recompiled), not the game's own save file. What the patches remember from the last frame is not in it, so the
  first frame after a load can be drawn off. A line in the top left corner says what was done; Save State
  Notifications turns off the ones saying it worked (one saying it couldn't is still shown). It changes nothing while
  the option is Original.
- **Draw distance**: objects are drawn four times as far from Mario as the game draws them. The game hides most
  objects more than 4000 units from Mario, so across a course they appeared only as he came near: the bars in front of
  the star behind Chain Chomp's gate show from Bob-omb Battlefield's start, 10,000 units away. Only what is drawn
  changes: out there an object moves and acts as the game has it, its sounds stay the game's, and its animation plays
  for the picture alone, so nothing an object does waits on being drawn. A ring, line or arrow of coins, which the game
  makes only within 2000 units of Mario, is drawn as far out as a single coin, 16,000 units, without being made any
  sooner. A group of Goombas, which the game also makes only near Mario, still appears where it did.
- **No frame copies to RAM**: each frame stays on the GPU instead of also being drawn again at 320×240 and copied back
  into the console's memory, which the game never reads.
- **Rumble**: a gamepad rumbles as a Rumble Pak does in the Japanese *Shindou* edition, the later release that added
  it (the USA release has no rumble at all): a ground pound, a long or triple jump's landing, a hit, a star, a coin
  worth more than one, the cannon, a pipe, Bowser's throw, nearly drowning, the menus' choices and the rest, about 130
  places, each with Shindou's own timing and strength. It is Shindou's rumble code, run beside the USA game's, at the
  General tab's Rumble Strength; 0 turns it off. On the web page it rumbles through the browser's Gamepad API.

Settings are saved as JSON in `%LOCALAPPDATA%\SuperMario64Recompiled\` (`~/.config/SuperMario64Recompiled/` on
Linux), or in the working directory when it holds a `portable.txt`, so they can also be edited by hand while the game
is closed. For the game exactly as it shipped, set every Original value:

| Enhancement | Option | Key | Default | Original |
|---|---|---|---|---|
| Smooth motion | Framerate | `graphics.json` `rr_option` | `"Display"` (the monitor's refresh rate; `"Manual"` sets one) | `"Original"` (30 fps) |
| Lower input lag | Input Lag | `graphics.json` `input_lag` | `"Reduced"` | `"Original"` |
| Widescreen | Aspect Ratio | `graphics.json` `ar_option` | `"Expand"` (the window's) | `"Original"` (4:3) |
| Widescreen HUD | HUD Placement | `graphics.json` `hr_option` | `"Clamp16x9"` (out to 16:9's edges; `"Clamp16x10"`: 16:10's; `"Expand"`: the window's) | `"Original"` (4:3's edges) |
| Rendering resolution | Resolution | `graphics.json` `res_option` | `"Auto"` (the window's size) | `"Original"` (320×240) |
| Hi-res text | Hi-res Font | `graphics.json` `hires_font` | `"Original"` (the game's pixel art; `"On"`: smooth) | `"Original"` |
| Anti-aliasing | MS Anti-Aliasing | `graphics.json` `msaa_option` | `"MSAA2X"` | `"None"` |
| Model detail | Level of Detail | `graphics.json` `level_of_detail` | `"High"` (4× the distances; `"Highest"`: always the most detailed) | `"Original"` |
| Save states | Save States | `graphics.json` `save_states` | `"Original"` (the hotkeys do nothing; `"On"`: F5 saves, F6 picks the slot, F7 loads, as bound on the Controls tab) | `"Original"` |
| Cannon landing mark | Cannon Reticle | `graphics.json` `cannon_reticle` | `"Original"` (nothing; `"Landing"`: the landing ring and the dotted flight) | `"Original"` |
| Draw distance | Draw Distance | `graphics.json` `draw_distance` | `"High"` (4× the distances) | `"Original"` |
| No frame copies to RAM | Copy Frames to RAM | `graphics.json` `copy_frames_to_ram` | `"Off"` (takes effect on the next start) | `"Original"` (every frame copied) |
| Window on one monitor | Monitor | `graphics.json` `monitor` | `0` (the window opens where the system puts it; `1`: the main monitor, `2`: the next, and so on) | `0` |
| Rumble | Rumble Strength | `general.json` `rumble_strength` | `25` (percent) | `0` (none) |

Left out:

- **60 fps game logic**, because it would change how the game plays. The game's movement, physics, timers and
  animations are all counted in its 30 frames a second; running them at 60 is a port of every one of them, not an
  option.
- **Cheats.** None are built in; a code mod (Mods, below) can add them.

Not options, because they don't change the game: the keyboard and gamepad layouts (Controls), which are RecompFrontend's
defaults: WASD or the left stick for the stick, the arrows or the right stick for the C buttons.

## Mods

The Mods tab lists what is in the `mods` folder in the settings' folder (above), and turns each on or off. It takes
two kinds:

- **Texture packs** made for RT64 (`.rtz`, a zip holding an `rt64.json`): RT64 finds a texture by a hash of what the
  game loads, so a pack made with RT64's texture tools for this ROM works. A pack whose textures have GLideN64 (Rice)
  names, with `"autoPath": "rice"` in its `rt64.json`, needs no dumped textures: RT64 works out each texture's Rice name
  as the game loads it. A GLideN64 pack (`.htc`, old or current, or `.hts`) installs from the Mods menu (Install Mods,
  or drop the file onto the menu) or goes in the `mods` folder; when the launcher opens, or the Mods menu is
  refreshed, a prompt asks whether to convert it, whether to upscale it (None, 2x or 4x with a bicubic filter, 4x being
  large) and whether to make a folder or an `.rtz`, then converts it once and turns it on like any mod (not while a
  game is running). The scripts in [`tools/texture_packs/`](tools/texture_packs/) do the same from the command line. The
  packs hold no texture of the game: they are made from a pack someone else made. Packs for other kinds of renderer do
  not load: the PC ports' (sm64ex, Render96, which replace the PNG files of their build by name).
- **Code mods** (`.nrm`) built for this recomp with N64Recomp's mod tool against `syms/`, for the game ID `sm64`. A
  mod made for another recomp (Zelda64Recomp's, BanjoRecomp's) is another game's and doesn't load.

The web page takes no mods (docs/web.md).

## Getting it

Releases for Windows (a zip: unzip it and run `SuperMario64Recompiled.exe` from that folder) and Linux on x86-64 (a
`.tar.gz`: extract it and run `SuperMario64Recompiled` in that folder) are on the
[Releases page](https://github.com/n64hub/super-mario-64-recomp/releases), without the ROM: pick yours with Load ROM.
The Linux build needs glibc 2.35 or newer (Ubuntu 22.04, Debian 12 or later), a Vulkan driver, and GTK 3 and FreeType,
which desktop distributions have; it brings its own SDL2. Or build it as below.

## Building

You need Super Mario 64 (USA), SHA-1 `9bef1128717f958171a4afac3ed78ee2bb4e86ce`, as a big-endian `.z64`, at
`roms/sm64.us.z64`. On Windows: LLVM's clang-cl, CMake 3.31 and Ninja, and a clang with a MIPS backend plus ld.lld
for `patches/` (`tools/env.sh` sets the paths one machine uses; adjust it to yours). On Linux:
`clang lld libsdl2-dev libgtk-3-dev libfreetype-dev`, CMake 3.31 and Ninja.

From the repo's root in a bash shell:

```sh
git -c core.longpaths=true submodule update --init --recursive   # paths past Windows' 260 characters
bash tools/recompile.sh -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl   # the game's code as C
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl \
      -DPATCHES_C_COMPILER=<MIPS clang> -DPATCHES_LD=<ld.lld>
ninja -C build SuperMario64Recompiled
```

With [ccache](https://ccache.dev) on `PATH` every compile goes through it, so a new build dir or another checkout
of the same code compiles only what changed since the last build on that computer (CMakeLists.txt says how).

`tools/recompile.sh` builds N64Recomp from the submodule the first time, then translates the game. Run
`build/SuperMario64Recompiled.exe` from the repo's root, pick the ROM with Load ROM, then Start Game.

`.github/workflows/release.yml` builds a Windows zip by hand from the Actions tab, reading the ROM from a private
repository (its header says how to set that up).

The symbols in `syms/` are made from the decomp's own build of the game (`tools/build_decomp.sh`, which needs the ROM
and Docker, then `tools/gen_syms.sh`). They only change when `lib/sm64` moves.

A release is built by `tools/release.sh`: `windows` (Git Bash) and `linux` (Linux with Docker) build and pack its two
archives into `out/` from the same commit of `main`, `boot windows` and `boot linux` boot each from a new folder, as a
player first runs it, and `publish` publishes them as the GitHub release `v<version_string>` (`src/main/main.cpp`)
with `releases/v<version>.md` as its notes (the script's header says more).

The web page is built on Linux with Docker by `tools/build_web.sh`, through
[N64Recomp-browser](https://github.com/n64hub/N64Recomp-browser) in `lib/N64Recomp-browser`:
[docs/web.md](docs/web.md) says how, and how to serve and play it.

## License

GPL-3.0 (`COPYING`), as the recompilations it follows. The decomp in `lib/sm64` is its own project, under CC0.
`lib/xbrz` is xBRZ 1.9 by Zenju, GPL-3.0 with its own exception (`lib/xbrz/License.txt`).
