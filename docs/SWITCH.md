# Nintendo Switch port (in progress)

ComboShip on a modded Switch, as a homebrew `.nro` (devkitPro: devkitA64 + libnx). Not playable yet.

## Building

Switch builds run on GitHub Actions only (`.github/workflows/build-switch.yml`), in devkitPro's official container
image (`devkitpro/devkita64`), on demand and on every push to a `switch/*` branch. devkitPro's servers are behind
Cloudflare, which turns away cloud development environments, so the toolchain isn't installed outside CI.

The workflow configures the project with devkitPro's Switch toolchain file, then builds each part on its own
(libultraship, soh, 2ship, comboui, ComboShip), past errors (`-k 0`), so one run shows every part's state. The run
summary lists each part's result and its first errors; the full logs are an artifact (`switch-build-logs`), and the
`.nro` will be (`ComboShip-switch`) once one links. The job fails until every part builds.

## Switch-specific build changes

- **Libraries:** the container's portlibs (SDL2, SDL2_net, glad, tinyxml2, zlib, bzip2, png, ogg/vorbis/opus, glm)
  are installed with `dkp-pacman`. libzip, nlohmann-json and spdlog have no Switch package, so libultraship builds them
  from source (`libultraship/cmake/dependencies/switch.cmake`, Android's FetchContent setup).
- **SDL2_net** is found through pkg-config (devkitPro ships no CMake package for it), in `combo/CMakeLists.txt`.
- **storm** links plainly into libultraship: CMake has no `WHOLE_ARCHIVE` link feature for the Switch, and the
  Switch build is all static anyway.
- **Compiler and C library:** newlib (devkitPro's C library) hides POSIX functions (`fileno`, `ftruncate`, `fseeko`,
  ...) from strict C++, so the Switch build defines `_GNU_SOURCE`. devkitA64's GCC 15 makes the decomp's int/pointer
  conversions errors (older compilers only warn, and `-w` hides those), so they're warnings again for C. opusfile's
  header is in `include/opus`. `combo/switch/ComboSwitchCompat.h` is force-included first into every file: it drops
  newlib's `quad` macro (it renamed the colliders' `quad` member) and brings `memalign` (`<malloc.h>`).
- **tinyxml2** is built from source at 10.0.0, as on desktop: devkitPro's is 11, where the non-const `FindAttribute`
  that both games' skeleton importers call is private.
- **2ship's own `.nro`** (upstream's `2s2h.nro`) is off: 2ship is a library of the launcher here; the `.nro` will be
  the launcher's.

## Plan

1. **One program:** the launcher loads soh and 2ship as shared libraries (`dlopen`), which Switch homebrew can't do,
   and the two games share thousands of symbol names. Link each game into one object, hide all but its exported
   entry points, and link both with one libultraship into one executable.
2. **libultraship on the Switch:** window and graphics, controllers, paths, memory and applet mode (from upstream's
   former Switch support and the community ports).
3. **The launcher on the Switch:** no runtime library loading, SD card paths (`sdmc:/switch/comboship/`), menus
   usable with a controller, the `.nro`.
4. **Performance:** free the inactive game's resources when switching games (4 GB of RAM), frame time, load times,
   Anchor networking.
