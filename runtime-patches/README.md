# runtime-patches

This game's own changes to the submodules, applied by `CMakeLists.txt` on top of N64Recomp-browser's patches, in order
of name, when it configures. A new change is a new file per submodule, `<submodule>-<n>-<what>.patch`, numbered after
that submodule's highest, with a line here.

```
N64ModernRuntime-0001  HUD Placement's 16:10 choice: the setting's value (the game's own code is src/game/recomp_api.cpp)
N64ModernRuntime-0002  save states, from Conker's Bad Fur Day: Recompiled's runtime patch (ultramodern/save_states.hpp and
                       librecomp/save_states.hpp tell how): the safe points, each thread's place and registers, the clock
                       and timers (a timer list the state can put back, and the timeline's clock). The page keeps upstream's
                       timers (timer.cpp has both) and has no save states. Save States (src/game/save_states.cpp) uses it
N64ModernRuntime-0003  save states also hold the 8 MB above the game's, where the patches keep their data
RecompFrontend-0001    built-in texture packs: packs the game makes itself (Hi-res Font, src/game/hires_font.cpp),
                       loaded below every pack the player enables
RecompFrontend-0002    stereoscopic 3D: the settings reach the renderer, the menu is shown in both halves of a split
                       screen, and its mouse follows (src/game/stereo.cpp)
RecompFrontend-0003    HUD Placement's 16:10 choice in the list, and RT64's HUD aspect for it
RecompFrontend-0004    a Hotkeys section on the Controls tab: Save State, Load State and Next Save State Slot, rebindable, with
                       the two controller slots of an action as a two-button combo (src/game/save_states.cpp reads them)
RecompFrontend-0005    Xbox Share and PlayStation touchpad: added to the controller mapping when a driver reports them only as extra buttons, so
                        they can be bound on the Controls tab.
RecompFrontend-0006    the launcher menu lets go of the mouse hover when the controller takes over, so two options no longer look selected
RecompFrontend-0007    a file the game handles itself (a GLideN64 .htc or .hts) is copied into the mods folder by the Mods menu's
                       installer, and the game is called before the menu rescans the mods folder (src/game/gliden64_packs.cpp)
rt64-0001              stereoscopic 3D: a second pass per frame for the other eye, the per-eye projections, and the
                       compose, depth sampling (Auto Convergence) and Leia SR paths
rt64-0002              stereoscopic 3D: a frame with no interpolation target draws the right eye into the last color image
                       it drew, so that eye is not left empty (the first frames after a start, some screens)
rt64-0003              the image that fallback draws the right eye into is the one the present shows as the left eye
rt64-0004              RT64 works out a texture's GLideN64 (Rice) name as the game loads it and finds a pack's replacement by it
                       when the pack's rt64.json has "autoPath": "rice" (from Banjo-Tooie Recompiled's)
plume-0001             a texture-to-buffer copy on Vulkan and D3D12, which Auto Convergence reads the depth with
                       (plume is rt64's own submodule)
```
