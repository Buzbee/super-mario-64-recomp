# How Super Mario 64: Recompiled fits together

The facts about the game and its recompilation that the code can't say on its own. CLAUDE.md points here; a
finding that explains the game's code goes here or beside that code.

- **The code.** Three code segments, all stored raw in the ROM (MIO0 is only used for data), each a static section
  at a fixed address:
  - `main`: ROM 0x1000, VRAM 0x80246000, 0xF4580 bytes. The boot code copies it; the runtime maps it at start
    (it registers what lies in ROM 0x1000 plus 1 MB).
  - `engine`: ROM 0xF5580, VRAM 0x80378800, 0x13490 bytes, DMA'd in once by `load_engine_code_segment`.
  - `goddard` (the title screen's Mario head, the file and star select menus): ROM 0x21F4C0, VRAM 0x8016F000,
    0x4A9E0 bytes, loaded again and again by the level scripts' FIXED_LOAD.
  Every DMA the game makes goes through `dma_read` (src/game/memory.c), so `patches/overlays.c` patches it to tell the
  runtime which code it just brought in.
- **No TLB.** The runtime has none. The game's one real mapping is goddard's dynlists (the Mario head's), a
  segment linked at 0x04000000 that `load_dynlist` DMAs into a buffer and maps there: `patches/dynlist.c`
  relocates the buffer instead, which is exact for US 1.0 (its header says how that was checked). The boot's
  other osMapTLB is a no-op (`src/game/recomp_api.cpp`).
- **Busy waits.** ultramodern runs one game thread at a time and preempts none, so a loop that waits for another
  game thread has to yield (`recomp_yield`). `wait_for_audio_frames`, where the game waits for the sound thread
  while it resets the audio, is the one met so far (`patches/audio.c`).
- **Narrow arguments.** IDO narrows an s8, u8, s16 or u16 argument in the function that takes it, so the game's
  callers pass whatever the register holds; clang's code assumes the caller narrowed it. A patch replacing a game
  function whose caller passes a wider value takes that argument as an s32 and narrows it itself:
  `create_skybox_facing_camera` gets the background node's word, the background twice, and indexed the sky's lists
  with it otherwise (`patches/interpolation.c`).
- **Stubs.** `us.toml` stubs three functions whose code doesn't recompile or calls what the runtime lacks: debug and
  never-called code, each with its reason there.
- **The symbols.** The decomp's US build is IDO 5.3 at `-g`, so it is unoptimised. IDO writes no symbol for a static
  function, so the ELF is relinked keeping `.mdebug` and N64Recomp reads them from there (`use_mdebug`). Its `.mdebug`
  reader leaves those sizes 0 and the decomp's assembly gives its functions no size: `gen_syms.py` fills both in.
- **The entry point** is the decomp's `entry_point` at 0x80246000. `us.toml` ignores the labels inside libultra's
  exception handler, which use cop0 registers.
- **Microcodes.** Graphics: f3d_old, Fast3D 2.0D (`rsp/fast3d.s`), which RT64 knows by its hash as F3D_SM64 and
  draws as F3D, as it does Pilotwings 64's and Wave Race 64's. Audio: aspMain, libultra's standard audio microcode,
  recompiled by RSPRecomp from `aspMain.us.toml` (its header says how its layout and handler table were found).
  librecomp's vector unit uses SSE4.1, so `RecompiledFuncs` builds with `-march=nehalem` on x86-64.
- **Jump tables.** N64Recomp finds all of the game's itself (147, each a `switch` in `RecompiledFuncs/`, and
  `recomp.log` names no unresolved `jr`), so `us.toml` lists none by hand.
- **Saves.** EEPROM, 4 Kbit: the decomp's `save_file.h` has `EEPROM_SIZE` 0x200 and `save_file.c` asserts the save
  buffer is exactly that. `main.cpp` declares `SaveType::Eep4k`; the runtime keeps it in
  `saves/sm64.n64.us.1.0.bin`, in the game's own byte order, and writes it a moment after the game saves, so a test
  waits a few seconds before it stops the game. That the Linux build finds its save again after a restart, the save
  folder and its file reached through symlinks, is checked by N64Recomp-browser's `tools/frame_dump.mjs --saves` with
  `tools/save_plan.txt` (the file select's sound mode set to Headset, which the game writes to EEPROM) and
  `tools/load_plan.txt` (Headset read back in RAM at the next start's file select, then Mono saved); their headers
  say how each step is judged.
- **Input.** RecompFrontend's default bindings, nothing of the game's own. Keyboard: WASD the stick, Space A, Left
  Shift B, Q Z, R R, E L, Enter Start, the arrows the C buttons. A gamepad: the left stick, the south button A, the
  west one B, the left trigger Z, the right trigger R, the left bumper L, Start, and the right stick for the C
  buttons (or north, east, the right stick's click and the right bumper for C left, right, up and down). The game
  is played by one player: Mario reads the first controller found, and the second that `init_controllers` fills
  (`gPlayer2Controller`) is read by nothing, so there is no second port to give a pad to.
- **Testing without the speakers.** `main.cpp` asks SDL for WASAPI only when `SDL_AUDIODRIVER` isn't set, so a test
  records the game's sound with SDL's disk driver (`SDL_AUDIODRIVER=disk`, `SDL_DISKAUDIOFILE=<file>`: F32 stereo at
  48 kHz). On Windows that driver runs slow, about 0.92 of real time: it sleeps 5 ms per 5.33 ms buffer, and the
  sleeps overrun. The game makes its sound to the device's clock within 16 samples a frame, so a slow device shows
  up as skipped samples (`queue_samples` drops some above 100 ms queued). To keep real time, point
  `SDL_DISKAUDIOFILE` at a named pipe that the test reads at 48000 frames a second, with the delay off. Because
  SDL 2.30's `SDL_getenv` on Windows returns one shared buffer, `SDL_DISKAUDIODELAY` must hold the same text as the
  file name (its `atoi` is 0). Any other value replaces the file name, and SDL writes to a file named by it as fast
  as it can.
- **Sound at a screen change.** Each screen change resets the game's sound (`sound_reset`, `audio_reset_session` on the
  game thread): its notes fade out, then it holds `gAudioLoadLock` for 3 audio frames while it frees the sound's
  memory, and the sound thread sends the AI nothing for 4 retraces (66 ms), as on a console. That empties the desktop's
  queue (about 26 ms), and since the game sizes each buffer by what `osAiGetLength` says is left, it grows the queue
  back by under 1 ms a retrace: left to that, the device runs short for half a second into the next screen's music.
  So `queue_samples` queues a retrace of silence in front of a buffer that finds the queue empty, which puts the cushion
  back at once.
- **Driving it from a test.** A test that plays by posting `WM_KEYDOWN`/`WM_KEYUP` to the game's window (it reaches
  the game whether or not the window has focus) can't hold Left Shift, so B never registers: at every event pump
  SDL2 on Windows releases Left Shift if `GetKeyState(VK_LSHIFT)` says it is up, which is its fix for lost shift
  key-ups, and a posted message never sets that state. Such a test gives B a second key in the checkout's
  `controls.json` (`{"keyboard": {"B": [{"input_type": 1, "input_id": 225}, {"input_type": 1, "input_id": 27}]}}`
  keeps Left Shift and adds X; an input the file leaves out keeps its default) and presses that.
- **The game's own pacing**: 30 frames a second, two VIs a frame, triple-buffered. It yields its graphics task for
  audio (osSpTaskYield), which the runtime ignores.
- **Interpolation to the display's rate** (RT64's Framerate Display, the default) is `patches/interpolation.c`: every
  matrix the game draws is tagged with RT64's extended GBI so RT64 pairs each thing only with itself, and a camera cut,
  a new area or an object that jumps more than 500 units in a frame gets new ids, so it is drawn as it is rather than
  blended. Its header says what is tagged and why. Untagged, RT64 already blends most motion by guessing the pairs;
  what the tags fix shows at the edges. A driven play of the desktop build at 60 Hz (the castle grounds, the castle's
  front door, Bob-omb Battlefield's entry, a Goomba, a star spawned over Mario and its cutscene), captured from the
  game's window about 60 times a second, against the same build without the tags:
  - With the game at 30 and the screen at 60, each game frame's motion is two equal half steps, so every capture's
    change matches a neighbour's. Untagged, 12 of 38 moving captures by the Goomba matched neither, 28 of 303 in the
    star's cutscene and 10 of 338 in a full turn of the camera; tagged, none of them did.
  - Untagged, the castle door flashes open for one frame as Mario reaches for it, and the camera's settling behind
    Mario as he lands in Bob-omb Battlefield holds a frame and then jumps twice. Tagged, neither does.
  - Untagged, the dialogs' letters pair with any letter drawn with the same texture: in Lakitu's first dialog on the
    castle bridge, the letters of "reporting live from just" that repeat elsewhere drew blank or as another letter in 8
    to 17 of 24 captures, though every frame's list was the same. Tagged as one group in drawing order, none did, in
    24 captures of that line and 40 through its page turn.
  - The title's Mario head is goddard's own list, a matrix per part of the head and per sparkle of the star cursor.
    Paired in drawing order inside the generated node's group, its face was blended toward another part or a sparkle
    as the sparkles came and went: in about 6 of the first 16 captures of the title left alone at 4K, the skin, cap and
    hair were missing or squashed and the eyes, brows and mustache drew alone. Framerate Original drew it whole in all
    16. As a group of its own that RT64 paired by its guess (G_EX_ORDER_AUTO), it drew whole at rest, but parts drawn
    alike paired with each other as the head grew in from its dash, so the frames between drew it turned about 60° and
    winking, and the sparkles paired with each other, drawn where neither game frame had one: a check by machine
    found 58 of 1168 frames of the title unlike both neighbours. The sparkles change from frame to frame, so each
    particle is now a group of its own drawn as the newer frame has it (apply_obj_draw_fn), and what is left, the
    head's parts, is the same list every frame, paired in drawing order (G_EX_ORDER_LINEAR): 0 of 553 frames of the
    title failed at 59 Hz, and 3 of 1310 at 240 Hz, and in a play that grabs the head and drags it around, 3 of 1360
    (single frames of a sparkle or a head spinning fast).
  - The skybox shows no uncovered edge through a full turn, and the door's star or circle wipe grows in half steps.
    Colour fades (the fade from white into a course) step at 30 as on a console: RT64 blends geometry, not colour.
  - Cool, Cool Mountain's falling snow moves nearly with the camera, so drawn with the newer frame's vertices under a
    blended camera each flake swung back and forth by half the camera's step: captured about once a present from a
    small window (472x336) as Mario fell down the mountain, a near flake read x 395, 348, 391, 342 in four captures in
    a row, and 11% of the near flakes' positions stood over 10 px off the line through the captures either side. With
    its vertices blended (envfx_update_snow), a near flake read x 410, 408, 406, 404 as it rose up the screen, and 4%
    did, flakes the tracking matched wrongly.
- **Widescreen** (`patches/widescreen.c`, its header lists every place). RT64's Aspect Ratio Expand widens every
  full-screen projection by itself, hor+ about the middle, and stretches a fill or texture rectangle as wide as the
  scissor; the rest is the game's own code at the places the decomp's `GFX_DIMENSIONS` macros mark, reading the aspect
  ratio at run time (`recomp_get_aspect_ratio`, 4:3 under Original, so every patch falls through to the game's code).
  The HUD's rectangles are aligned to the window's edges with `gEXSetRectAlign`, and while they are the scissor is the
  window's (`gEXSetScissor` with LEFT and RIGHT origins, pushed and popped): the game's own 320-wide scissor is kept on
  the 4:3 middle, and a rectangle aligned past it draws clipped to it, a sliver or nothing. A label's origin defaults
  to NONE, not 0 (LEFT): text drawn at the window's edge on a screen that clears only its 4:3 (the title) stays there.
- **Stereoscopic 3D** (`src/game/stereo.cpp`, RT64's side in `runtime-patches/rt64-0001-stereoscopic-3d.patch`). RT64
  draws each frame twice and packs the eyes. The game is told nothing but where the sky is: every perspective projection
  is the world (the game draws nothing else in perspective) and gets RT64's per-eye shear and lateral view shift; the
  camera is in each object's modelview, so the lateral shift works on the matrix RT64 holds as the view, which is the
  identity. Every orthographic projection is the HUD, which HUD Depth moves, except the sky's: `create_skybox_facing_camera`
  gives it a matrix group whose id has 0x53 in its top byte (`sky_id`, `patches/interpolation.c`), and RT64 gives that
  projection the shear alone, which puts it at infinity. Convergence is in game units, 100 for each point of the slider,
  because the world is about five times Banjo's. Object culling (`obj_is_in_view`) widens by `recomp_get_stereo_cull_margin`,
  1 with stereo off. The title screen, the file select, the star select and the game over screen are the levels with no Mario object:
  `select_gfx_pool` tells `recomp_set_stereo_menu_scene` every frame which one is up: with `gMarioObject == NULL` it scans the object lists
  for the file select's `bhvMenuButtonManager` or the star select's `bhvActSelector` (both the select scene), and neither is Mario's
  head (title, game over). `src/game/stereo.cpp` sends RT64 Menu Separation in place of the separation for the select scene, with the other settings as they are, and for the head the separation times Menu Depth and Menu Convergence (default 50),
  head, with Auto Convergence off. The head is behind the screen at the world's convergence; a plane farther than it brings it out. RT64 draws each eye at its own shape: half the window's with SbS (Full), at most 16:9 with the other
  modes. Widescreen has to ask for that shape, not the window's (`stereo::eye_aspect_ratio`, used by `window_aspect_ratio`),
  or HUD pieces anchored to a side land outside what the eye shows. The web page has neither the options nor the compose
  shader.
- **Monitor** (`src/game/monitor.cpp`). The window's monitor is picked by number, 0 leaving it to the system. A window that
  fills its display (borderless fullscreen, which SDL does not flag as fullscreen, or one as big as its display) is
  resized to the target monitor's bounds, not just centred, or a window as wide as one display is cut off on another;
  an SDL fullscreen window leaves fullscreen, moves and goes back. The move repeats for the first seconds, because the
  renderer can put the window back into fullscreen on its old display after the first one. A display duplicated at
  another refresh rate shows a tear moving through the picture, so the game runs on one monitor.
- **Model detail** (`patches/enhancements.c`). Mario's level-of-detail switch (600 and 1600 units) is only drawn while
  he moves (`geo_switch_mario_stand_run`): standing, he is always the full model, so a test of it runs him. At the
  camera's usual distance a running Mario is about 860 units away, the middle model on Original. A `GEO_RENDER_RANGE`
  switches only what is drawn: the object's animation advances in `geo_process_object` either way. That isn't so for
  culling and drawing distance: an object's animation advances only while it is drawn, which is why Draw Distance
  draws its far objects apart from the game's state (below), and why widescreen's wider culling (inherent to showing
  more) is under Aspect Ratio.
- **Cannon Reticle** (`cannon_reticle_draw`, `patches/enhancements.c`, called by `render_game`). The cannon's shot is not
  a straight line: `act_in_cannon` (state 2, A) sets the forward speed to 100 times the cosine of the barrel's pitch, the
  vertical speed to 100 times its sine, and moves Mario 120 units along the barrel; `act_shot_from_cannon` then runs
  `perform_air_step` (four quarter steps, each looking at the floor under the intended position) and afterwards
  `apply_gravity`, which for this action takes 1 off the vertical speed a frame, down to -75. The ring steps the same way
  to the first quarter step at or below `find_floor`, and ignores walls, ceilings and objects. The flight's position every
  third frame (up to 200) is drawn as a dotted line of small squares facing the camera, each sized by its depth so it
  stays a few pixels wide; the line shows the way to the ring when aiming high looks up and the landing is behind the
  camera. The ring is drawn flat on the ground in the world, not on the HUD (as are the dots): its vertices go into the camera's view with `mtxf_lookat` on `gLakituState`'s
  position and focus (what `update_graph_node_camera` hands `geo_process_camera`), under a perspective projection of its
  own and an identity view, with no depth test. RT64's stereo shifts a HUD rectangle by HUD Depth and puts it on the
  screen's plane, but gives a world point the parallax of its depth, so the ring and the dots have the world's. Mario's own camera
  while aiming sits at the barrel looking along it, which is the direction of the launch, not the landing.
- **Save States** (`src/game/save_states.cpp`, `src/game/notices.cpp`; their headers say how). The state is
  N64ModernRuntime's, from `runtime-patches/N64ModernRuntime-0002-save-states.patch` (upstream has no save states; this
  is Conker's Bad Fur Day: Recompiled's module without its netplay, with the ROM read as it is, SM64's code being
  stored raw; the page keeps upstream's timers) (`librecomp/save_states.hpp`, `ultramodern/save_states.hpp`): the
  game's threads are host threads whose place in the game's code sits on their native stacks, which can't be written to
  a file, so a state is taken and loaded only at a safe point, when every thread but the running one waits at a known
  place and nothing is on its way to the game (`ultramodern::save_states::set_safe_point_callback`, asked for with
  `set_safe_points_wanted` only while a key is pending). It holds the game's 8 MB and the 8 MB above it where the patches
  keep their data (`runtime-patches/N64ModernRuntime-0003-save-states-patch-memory.patch`, layout 5), each thread's
  registers, the clock, the timers and the VI. It does not hold the mods' memory, the host's own state (what the
  natives remember), the renderer's state or the sound queued for the speakers. The file is "SM64STAT", the version, the program's version, the time, an empty host
  block and the runtime's state, written on a thread of its own to a temporary file and renamed, so a slot is never left
  half written. Not run when it was written: the first test is a save and a load a few seconds apart in a course.
  The actions are the Controls tab's Hotkeys section (`runtime-patches/RecompFrontend-0004-save-state-hotkeys.patch`: three
  more `GameInput`s, listed apart from the N64's). The keyboard defaults are F5 (save), F7 (load) and F6 (next slot); on a
  controller the two binding slots of an action are one two-button combo (both triggers save, both bumpers load, the left
  stick's click with the D-pad right picks the next slot; Back isn't used, it opens the menu), and one slot alone is a
  single button. A combo is judged when its second button goes down: at the same time (within 150 ms of the first), or
  with the first already held 150 ms (the Save State Combo, Load State Combo and Next Slot Combo options). It reads the
  bindings with `recompinput::get_input_digital` for controller 0, each frame in `update_gfx`, and not while a menu is open.
- **Draw Distance** (`patches/draw_distance.c`, its header says how). The game hides an object while Mario is further
  from it than its `oDrawingDistance` (4000 for most): at the end of `cur_obj_update`, or in
  `load_object_collision_model` for one with collision, as Bob-omb Battlefield's Chain Chomp gate. Hidden, it still
  runs its behaviour, but the game reads what it draws: its animation advances only in `geo_process_object`, behaviours
  wait on animations, a hidden object plays no sound (`spawn_sound.c`), and a few read `GRAPH_RENDER_ACTIVE` or
  `ACTIVE_FLAG_FAR_AWAY`. So the game keeps every flag as it decides it, and the renderer
  (`geo_process_node_and_siblings`) draws an object hidden only for its distance out to 4 times it, from a copy of the
  object's state that it puts back after: its animation's frame, `cameraToObject` (which places its sounds), the throw
  matrix, what its model's geo functions write, and the object it holds. The animation drawn advances in a copy of its
  own and goes back to the game's frame inside the game's distance. Objects in rooms and held objects are left as the
  game has them. A coin formation spawns its coins only within 2000 units of Mario and deletes them past 2100
  (`bhv_coin_formation_loop`), so the renderer draws the coins it would spawn, in their places, out to 4 times the
  formation's own drawing distance (4000, a lone coin's too), from a scratch object and without spawning them
  (`draw_distance_coins`). Goomba triplets, the other spawner that makes objects only near Mario, still do.
- **Input lag** (`patches/enhancements.c`). The game triple-buffers and swaps to the frame drawn the frame before
  (`sRenderedFramebuffer`); Reduced swaps to the one just sent. RT64 presents a swap after the task that draws it, so
  nothing tears.
- **Texture packs** (`runtime-patches/rt64-0004-*`, `src/game/gliden64_packs.cpp`, `tools/texture_packs/`). RT64 finds a
  replacement by a hash of the texture's TMEM contents. A pack made for GLideN64 names its textures by their Rice hash
  instead, so `rt64-0004` makes RT64 work the Rice name out as each texture loads (the replacement database's
  `autoPath: rice`) and the pack needs nothing dumped. `gliden64_packs.cpp` takes a `.htc` or `.hts` straight from the
  Mods menu (RecompFrontend's installer copies it in, `RecompFrontend-0007`) and converts it, when the player agrees,
  into a Rice-named PNG pack with an `rt64.json` whose auto path is Rice; its header has the file formats. Written
  without running the game: whether a Rice name matches an SM64 texture has not been seen.
- **Hi-res Font** (`src/game/hires_font.cpp`, its header says how), Original by default (the game's own pixel art) and
  On as the option, the one enhancement whose default is Original. On, the game makes its own texture pack from the ROM
  as it plays: each frame's list is walked, every texture drawn inside the game's text and HUD lists is hashed as RT64
  hashes it, and a new one is upscaled 4x with xBRZ into `hires_font/` in the app folder, a built-in pack
  (`runtime-patches/RecompFrontend-0001`). That folder is ROM-derived: never in git (`.gitignore`), CI or a page's
  `.data`. Its textures are made the first time each is drawn, so a test that wants the first-launch path turns it On
  and deletes the folder. While it is on, the text lists' render tiles are set to clamp in RDRAM: RT64 samples a
  replacement with a linear filter, and through the game's wrap a pixel-wide line of the letter's far edge showed down
  the side of a dialog letter. The clamp changes those shaders' sampler flags, so the page's shader list holds the
  text's shaders both ways (`src/rt64_shaders.txt`'s header). A pack made with another scaler or scale needs a new
  `pack_version`.
- **Rumble** (`patches/rumble.c`, its header says how): Shindou's rumble code over the US game. `patches/rumble/` holds
  each US function that Shindou rumbles in, 92 of them, copied from the decomp with its `#if ENABLE_RUMBLE` lines
  compiled in and nothing else changed but the narrow arguments (four of them). `rumble.h` turns ENABLE_RUMBLE on only
  after a file's headers, since it also gives `struct Controller` a field the US game doesn't have. The motor is the
  runtime's `osMotorStart` and `osMotorStop`, for which `main.cpp` reports a Rumble Pak in controller 1, and recompinput
  drives the gamepad at the General tab's Rumble Strength. A patch elsewhere of one of those 92 functions takes its
  rumble lines with it and leaves `patches/rumble/`.
