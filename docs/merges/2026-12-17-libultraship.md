# Upstream merge — libultraship — 2026-12-17

Brought to the commit Ship of Harkinian 9.3.2 pins (`da6daf1a5`, on `port-maintenance`), ahead of the soh 9.3.2
merge, which needs it.

### libultraship — `7f9b86a59` → `da6daf1a5` (6 merges)

<details><summary>new commits</summary>

```
da6daf1a5 Merge pull request #1314 from JeodC/fix-imagerect-hd-scale
cb9b2cdcb fast3d: reset an image rectangle's HD texture scale
b374560b7 Merge pull request #1232 from buddingmonkey/lus/context-partial-init
3015249d0 Merge pull request #1249 from bassdr/fix/stb-download-url-port-maintenance
10482eb5d Merge pull request #1235 from JeodC/fix-envmap
ac72d8b31 Merge pull request #1306 from bassdr/restore-hd-tile-region-clamp
2d65bb3d7 Sanitize the SpTri1 scale divide
9ae3e7557 Convert SpTri1 loaded sizes to N64 texels before the tile checks
a7a81fb3e fast3d: restore HD replacement tile-region clamp
c68f6223f Verify and retry the stb_image.h download
b6f4cda75 Let ~Context survive a partially initialised context
1b6561c45 Revert SPReset default changes, add comment
6169404fd fast3d: split F3DEX lookat cases instead of index arithmetic
665dc91b5 fast3d: fix swapped F3DEX lookat axes breaking env mapping
```
</details>

**Conflict surface** (our customized files upstream touched):

```
src/fast/interpreter.cpp
src/ship/Context.cpp
```

## Post-merge changes

- **`src/ship/Context.cpp`** (`~Context`) — conflicted. Upstream #1232 adds the same null guards our
  `CreateUninitializedInstance()` deviation added (Window, Config, Logger), so ours are **retired** and upstream's
  taken. The COMBO_BUILD `spdlog::shutdown()` + null default logger block is kept after the logger flush, as before.
- `src/fast/interpreter.cpp` — clean; the cross-RM blocks are intact.
- `cmake/dependencies/common.cmake` — clean (we hadn't changed it).

## Behaviour changes to know about

- **stb_image.h download (#1249):** the download is now SHA-256 checked and retried 4 times, and an existing valid
  file is kept. This fixes the flaky Windows CI builds where a failed download left an empty `stb_image.h`
  (`stbi_image_free` not declared). A build with no network and no valid cached copy now stops at configure with
  "Failed to download a valid stb_image.h" instead of failing later in the compile.
- **F3DEX lookat (#1235):** the X/Y lookat axes were swapped, which broke environment mapping in F3DEX games. OOT and
  MM use F3DEX2, so this shouldn't change them.
- **HD textures (#1306, #1314):** HD replacement texture fixes (tile-region clamp, image rectangle scale). Only
  affects texture packs.
