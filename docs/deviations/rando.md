# ComboShip deviations — Randomizer & cross-world fill

Preserved deviations — keep across upstream merges. See [../UPSTREAM_MERGES.md](../UPSTREAM_MERGES.md) for the merge mechanism.

## Cross-World Randomizer (ComboShip feature) — Increment 1 (2026-06-04)

A net-new ComboShip feature (cross-game item delivery), not an upstream adaptation — but it adds
`#ifdef COMBO_BUILD`-guarded blocks to vendored **soh** and **mm** port files. Every block is guarded
and carries a `// ComboShip:` comment; **preserve these on future upstream merges** (they will not
conflict unless upstream rewrites the exact functions). Spec/plan:
`docs/superpowers/specs/2026-06-04-combo-crossworld-randomizer-scope-a.md` /
`docs/superpowers/plans/2026-06-04-crossworld-randomizer-increment-1-mailbox.md`.

The delivery channel is a header-only mailbox `combo/rando/CrossMailbox.h` (`namespace ComboRando`,
not an upstream file) backed by `saves/combo/slot{N}.mailbox.json`, keyed by the canonical 0-based
slot N. **Both engines hold N in `gSaveContext.fileNum` at runtime** — OOT directly, and MM because
`SaveManager_LoadSaveFile` stores `mmFileNum - 1` (the `+1` MM-file offset is on-disk only). So all
four mailbox sites use `gSaveContext.fileNum` as-is; do NOT subtract 1 on the MM side (that was an
early bug — it made OOT(N) and MM(N-1) miss each other and killed slot 0 via a `slot<0` guard).
Increment 1 proves the channel with debug send-triggers + a
placeholder blue-rupee grant on receive; real seed generation, pickup-interception, foreign-item
markers and the gift presentation are later increments.

**New, non-upstream files (no merge risk):**
- `combo/rando/CrossMailbox.h` — the shared mailbox module (compiled into soh.dll, 2ship.dll, ComboShip.exe).

**Build glue (preserve on merges):**
- `combo/CMakeLists.txt` — `find_package(nlohmann_json)` + link to `ComboShip`; `target_include_directories(ComboShip PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})`.
- `soh/CMakeLists.txt` and `mm/CMakeLists.txt` — added `${CMAKE_CURRENT_SOURCE_DIR}/../combo` to each game target's include dirs so `"rando/CrossMailbox.h"` resolves.

**soh (`soh/soh/...`, all COMBO_BUILD-guarded):**
- `combo/ComboShip.cpp` — startup log of any leftover mailbox (slot 0) — diagnostic only.
- `Enhancements/randomizer/hook_handlers.cpp` — `RandomizerOnPlayerUpdateForCrossMailboxHandler` (drains OOT-bound mailbox entries on `OnPlayerUpdate`, placeholder blue-rupee grant; `0xFF` no-save guard) + its hook register/unregister/reset lifecycle (mirrors `onPlayerUpdateForItemQueueHook`). **Registered BEFORE the `if (!IS_RANDO) return;` gate** so it runs in any combo save, not just rando ones (the channel is a combo-level feature; no-op on empty mailbox). Guarded `#include "rando/CrossMailbox.h"`.
- `Enhancements/debugconsole.cpp` — `cross_send <itemName>` console command (enqueues an MM-bound entry for the current slot).

**mm (`mm/2s2h/...`, all COMBO_BUILD-guarded):**
- `Rando/MiscBehavior/CheckQueue.cpp` — `Rando_CrossMailboxDrain` (drains MM-bound entries each player-update, placeholder grant; guards the `0xFF` no-save sentinel and uses `gSaveContext.fileNum` directly as the slot) and `InitCrossMailboxDrain` (registers it via `COND_ID_HOOK(OnActorUpdate, ACTOR_PLAYER, true, …)` — **NOT rando-gated**: combo MM saves aren't `SAVETYPE_RANDO` until the Increment 2 generator, and the channel must deliver regardless; no-op on empty mailbox).
- `Rando/MiscBehavior/MiscBehavior.h` / `MiscBehavior.cpp` — declaration of `InitCrossMailboxDrain` + its call from `OnFileLoad` (alongside the CheckQueue hook).
- `DeveloperTools/SaveEditor.cpp` — debug button in `DrawRandoTab()` enqueuing an OOT-bound entry.

**Note:** the receive drains read the mailbox file every player-update frame — an accepted Increment-1
simplification (tiny file, correctness-first); a later increment can throttle or drain on
game-gain-control instead.

## Cross-World Randomizer — Increment 2, Task 3: OOT placement injection at save creation (2026-06-04)

Net-new ComboShip feature (OOT side of the combo rando injection pipeline). Only one vendored
game-source file is touched, and only via an additive `#ifdef COMBO_BUILD` guard.

**Game-source deviation (additive, guarded — preserve on future soh merges):**

- `soh/src/code/z_sram.c` (`Sram_InitSave`, ~line 266): new `#ifdef COMBO_BUILD` block fires
  `gComboGenerateCallback(fileNum)` immediately before `u8 currentQuest = ...` is read, then
  forces `questType[buttonIndex] = QUEST_RANDOMIZER`. **Why:** the combo generator must run
  (via `SOH_ApplyRandoPlacements`) and `SetSeedGenerated(true)` must be called **before**
  `Randomizer_IsSeedGenerated()` is tested two lines later; if the callback hasn't run yet,
  the `currentQuest == QUEST_RANDOMIZER && IsSeedGenerated()` branch is never taken and
  `Randomizer_InitSaveFile()` is never called. The force-to-RANDOMIZER is intentional: in a
  ComboShip session every save is a rando save (the combo generator owns placement).

**New non-upstream files (no merge risk):**
- `combo/rando/CrossWorldRando.h` — header-only combo spoiler generator (permutation phase 1).

**soh.dll exports added (`soh/soh/OTRGlobals.cpp`, all `extern "C" __declspec(dllexport)`):**
- `SOH_DumpRandoStaticData` — now runs the headless prep sequence
  (`GetLogic()->Reset()`, `FinalizeSettings({},{})`, `GenerateLocationPool()`) to dump only
  `ctx->allLocations` (the real shuffled-check set) instead of all RC_MAX entries. Required
  `#include "soh/Enhancements/randomizer/logic.h"` in `OTRGlobals.cpp` (Logic was forward-declared
  in SeedContext.h; `->Reset()` needs the full type).
- `SOH_ApplyRandoPlacements(const char* json)` — applies the combo generator's `{"check":"item",...}`
  map: `locationNameToEnum[name]` → rc, `itemNameToEnum[item]` → rg, `PlaceItemInLocation(rc,rg,false,false)`,
  then `SetSeedGenerated(true)`. Calls `ItemReset()` first so all locations start from RG_NONE.
- `SOH_SetOnComboGenerateCallback(void(*)(int))` — registers `gComboGenerateCallback`, the
  fn-pointer fired by the z_sram.c hook. Pattern mirrors `gComboSaveInitCallback`.

## Cross-World Randomizer — Increment 2, Task 4: MM rando save injection at save creation (2026-06-04)

MM side of the combo rando injection pipeline. No vendored MM game-source touched — the new export
lives in port code (`BenPort.cpp`), and placement is fed through MM's *existing*
`Rando::Spoiler::ApplyToSaveContext` path. The combo layer owns placement; MM's own generator
(`GeneratePools`/logic) is never run.

**2ship.dll export added (`mm/2s2h/BenPort.cpp`, `extern "C" __declspec(dllexport)`):**
- `MM_InitRandoSaveFile(int fileNum, const char* placementJson, const unsigned char* ootName8)` — creates a RANDO MM save for the
  given OOT slot from the combined spoiler's `"mm"` slice (`{ "<RC_name>": "<itemSpoilerName>", ... }`):
  1. `SaveManager_InitNewSaveForSlot(fileNum + 1)` — playable combo baseline (Human Link, South Clock
     Town, ocarina/songs), then restore `gSaveContext.fileNum = fileNum` (Sram_InitNewSave reset it) so
     `SaveManager_SaveCurrentForCombo` re-writes the right slot.
  2. `saveType = SAVETYPE_RANDO`, zero the rando struct + seed `foundDungeonKeys` (mirrors `OnFileCreate`).
  3. Build a minimal MM spoiler (`finalSeed:0`, empty `options`/`startingItems`, `checks` = the placement
     slice) and call `Rando::Spoiler::ApplyToSaveContext` — which writes `randoSaveChecks`. **Never** calls
     `GrantStartingItems`/`Item_Give` (headless; those need `gPlayState`). Marks the two always-eligible
     starting checks (Deku Mask / Song of Healing) like `OnFileCreate` does. Falls back to a vanilla save
     on any exception.
  4. `SaveManager_SaveCurrentForCombo()` persists the rando save to `saves/2ship/file{N+1}.json`.

**combo (`combo/ComboShip.cpp`):**
- `Combo_OnGenerate` now stashes the spoiler's `"mm"` slice into `g_PendingMMPlacements` (cleared first
  so a generator failure can't reuse a stale slice).
- `Combo_OnOOTSaveInit` calls `MM_InitRandoSaveFile(fileNum, g_PendingMMPlacements)` when a placement is
  stashed (the generate callback fires earlier in the same new-save flow), else falls back to the vanilla
  `MM_InitSaveFile`. Resolves the new `MM_InitRandoSaveFile` symbol from `2ship.dll`. Both init exports
  also take the OOT-entered file name (`SOH_GetCurrentPlayerName`, same font codes in both games) so the
  MM save is created with the player's name instead of the LINK default.

## Cross-World Randomizer — Increment 6: foreign markers + send interception + real grants (2026-06-04)

Wires cross-placed (foreign) items to the delivery channel: a check whose item belongs to the OTHER
game holds a per-game **sentinel** item; at pickup the game diverts the real item through the mailbox
instead of granting locally, and the receiving game grants the real item. Replaces the Increment 1
placeholder blue-rupee grants on both receive drains. All vendored-source edits are additive and
either `#ifdef COMBO_BUILD`-guarded or appended enum/table entries — **preserve on future merges.**

**New non-upstream file (no merge risk):**
- `combo/rando/CrossForeign.h` — header-only foreign-item marker map (`namespace ComboRando`), backed
  by `saves/combo/slot{N}.foreign.json`. Schema is per-game-keyed (`oot`/`mm`) check→{itemGame,
  itemName,displayName}. `itemName` is in the **destination** game's namespace (OOT English names,
  MM `RI_*` spoilerNames) since that game grants it. Defines the two sentinel name constants
  (`kForeignSentinelNameOOT = "Combo Foreign Item"`, `kForeignSentinelNameMM = "RI_COMBO_FOREIGN"`).

**Sentinel enum/table additions (appended — keep before the terminators so existing values/save data
are unchanged):**
- `soh/soh/Enhancements/randomizer/randomizerEnums/RandomizerGet.h` — `RG_COMBO_FOREIGN` before `RG_MAX`.
- `soh/soh/Enhancements/randomizer/item_list.cpp` — `itemTable[RG_COMBO_FOREIGN]` entry (harmless
  blue-rupee GIEntry; English name "Combo Foreign Item" → auto-registered in `itemNameToEnum`). Never
  granted — only resolved defensively by `GetFinalGIEntry`/`RetrieveItem` before the divert.
- `mm/2s2h/Rando/Types.h` — `RI_COMBO_FOREIGN` before `RI_MAX_TRAP`.
- `mm/2s2h/Rando/StaticData/Items.cpp` — `RI(RI_COMBO_FOREIGN, …)` entry (spoilerName "RI_COMBO_FOREIGN"
  via the `#id` macro; RITYPE_JUNK, blue-rupee model).

**combo (`combo/ComboShip.cpp`, `Combo_OnGenerate`):**
- After the fill, writes the foreign map (`WriteForeignFromAnnotations`) from the spoiler's `"foreign"`
  array, then builds the OOT/MM apply payloads with each foreign check's slot **overwritten by that
  game's sentinel name** (so the check's own game places the sentinel; the spoiler keeps the real
  foreign item names for readability).

**soh send interception + real grant (`hook_handlers.cpp`, COMBO_BUILD-guarded):**
- `RandomizerOnPlayerUpdateForRCQueueHandler` — new branch: when `loc->GetPlacedRandomizerGet() ==
  RG_COMBO_FOREIGN`, calls `OOT_SendForeignCheck` (enqueue mailbox to the item's home game, "Sent to
  Termina" toast, mark `RCSHOW_COLLECTED` + tracker recalc so it never re-queues) instead of queueing
  a local grant. Per-slot foreign map is cached (`OOT_LookupForeign`).
- `RandomizerOnPlayerUpdateForCrossMailboxHandler` — placeholder blue rupee replaced with the real
  grant: `itemNameToEnum[itemName]` → `RetrieveItem(rg).GetGIEntry_Copy()` →
  `GiveItemEntryWithoutActor`, plus a "Received from Termina" toast.
- Added `#include "rando/CrossForeign.h"`.

**mm send interception + real grant (`Rando/MiscBehavior/CheckQueue.cpp`, COMBO_BUILD-guarded):**
- `CheckQueue` giveItem lambda — new branch on the **raw** `randoSaveCheck.randoItemId ==
  RI_COMBO_FOREIGN` (before `ConvertItem`): marks obtained, calls `Rando_SendForeignCheck` (enqueue +
  "Sent to Hyrule" toast + `SaveManager_SaveCurrentForCombo`), and returns without granting.
- `Rando_CrossMailboxDrain` — placeholder blue rupee replaced with `GetItemIdFromName(itemName)` →
  `Rando::GiveItem(ri)`, plus a "Received from Hyrule" toast.
- Added `#include "rando/CrossForeign.h"`.

**Known limitation (functional polish, not blocking):** the foreign map's `displayName` currently
falls back to the raw spoiler name, so MM-bound items show as `RI_*` in the "Sent/Received" toasts
(OOT-bound items already show English names). Improving requires the per-game dumps to carry a
human-readable display name. Tracked for a later pass.

**Runtime-verified 2026-06-05:** opened a foreign OOT chest (Deku Tree Map Chest holding
`RI_MAGIC_JAR_BIG`) → "Sent to Termina" toast → portal to MM → mailbox entry `delivered: true`
(MM's drain granted it). Full Increment 6 loop confirmed end-to-end.

## Cross-world fill rework: advancement flags + oracle lookup maps (2026-06-12)

**Why:** the combined fill was rewritten (combo-owned `combo/rando/CrossWorldRando.h`) from
"logic-place every pool item with a full oracle round-trip each" to the SoH-shaped assumed fill:
logic-place only advancement items in batches, fast-fill junk, and fix the semantic bug where the
assumed set included already-placed items (placed items are now collected by a driver-level
cross-game sphere fixpoint — required because foreign placements can't be represented in either
game's native state). Measured: 82s → ~6.5s per generate (Debug, 1151 checks), and the silent
place-anywhere fallback is deleted (loud `result.error` after 10 failed passes instead).

**`soh/soh/OTRGlobals.cpp` (`SOH_DumpRandoStaticData`, 2 sites):** each check entry now also emits
`"advancement": RetrieveItem(vanillaRG).IsAdvancement()` so the combo fill can partition the pool.
Inside the existing ComboShip export block.

**`mm/2s2h/BenPort.cpp` (`MM_DumpRandoStaticData`):** same flag, MM predicate mirrors
GlitchlessLogic's progression test: `randoItemType != RITYPE_JUNK && != RITYPE_HEALTH`.

**`mm/2s2h/BenPort.cpp` (oracle block):** added build-once function-local-static lookup maps
`Combo_MM_SpoilerNameToItemId` / `Combo_MM_CheckNameToCheckId`; `Combo_MM_Rando_SetOwnedItems` and
`Combo_MM_Rando_PlaceItem` use them instead of per-name linear scans over `StaticData::Items` /
`Checks` (SetOwnedItems runs once per reachability query — the fill's hot path). Plus
`#include <unordered_map>` at the top. All inside the existing ComboShip export blocks.

**On future merges:** if upstream reshapes `RandoItemType`, `StaticData::Items/Checks`, or SoH's
`Item::IsAdvancement`, re-check the dump flag predicates and the two lookup-map builders.

## Foreign OOT items render real models in the MM world (2026-06-13)

**Why:** the mirror of the OOT-side foreign rendering (commit `164460dce`). An MM check holding the
foreign sentinel (`RI_COMBO_FOREIGN`, an OOT-bound item) drew a blue rupee because `Rando::DrawItem`
had no case for it. Now it renders the real OOT model via the same cross-RM mechanism OOT already
uses for MM items, just in the opposite direction (`"__OTR__@oot:"` paths resolved against OOT's
resident ResourceManager). All real logic is combo-owned; the game-source footprint is one guarded
function plus one guarded include + case.

**`soh/src/code/z_draw.c` (vendored, COMBO_BUILD-guarded — preserve on future soh merges):** added a
self-contained `GetItem_GetDrawTableEntry(drawId, outDlists, maxDlists, outXluStart, outScale)`
immediately after `GetItem_Draw`. The exact OOT analog of MM's same-named function
(`mm/src/code/z_draw.c`, added earlier for the reverse direction): it decodes one `sDrawItemTable`
row into submission-ordered OTR dlist paths + OPA/XLU split + optional uniform scale, for the
"self-contained" draw funcs only (`GetItem_DrawOpa0`/`Opa0Xlu1`/`Xlu01`/`EggOrMedallion`/`Compass`/
`MaskOrBombchu`/`MagicArrow`/`Opa10Xlu2`/`Opa1023`/`Opa10Xlu32`/`SmallRupee`(0.7 scale)/`BulletBag`/
`Wallet`). Funcs needing extra runtime state (segment-8 scrolls, billboard, grayscale, per-instance
prim/env globals, special matrices) return 0 → MM falls back to its sentinel. No original lines
moved/deleted. On future merges: if upstream changes the `sDrawItemTable` draw-func set or row
layout, re-check the func→order mapping here.

**Combo-owned (no further vendored churn):**
- `combo/menu/ComboItemDrawOOT.h` — soh.dll exports `OOT_GetItemDrawInfo` / `OOT_GetItemAnimDrawInfo`
  (C ABI in `ComboItemDrawABI.h`). Mirror of `ComboItemDrawMM.h`. Resolves the foreign map's English
  `itemName` → `itemNameToEnum` → `RetrieveItem(rg).GetGIEntry_Copy().gid` → `GetItem_GetDrawTableEntry`.
  The anim export always returns 0 (OOT has no skeletal-animated foreign class). Included once from
  `soh/soh/Enhancements/randomizer/item_list.cpp` under COMBO_BUILD (mirror of the `ComboItemDrawMM.h`
  include in `mm/2s2h/BenPort.cpp`).
- `combo/menu/ComboForeignDrawMM.h` — 2ship.dll consumer `MM_DrawComboForeign(RandoCheckId)`. Mirror
  of `Randomizer_DrawComboForeign` (`soh/.../draw.cpp`): `MM_LookupForeign` → `Combo_ResolveSym("soh",
  "OOT_GetItemDrawInfo")` → route paths with `"__OTR__@oot:"` → submit OPA/XLU layers (per-check
  per-slot cache + sentinel fallback). MM passes the `RandoCheckId` straight into `Rando::DrawItem`,
  so no GetItemEntry-stamping analog is needed.

**`mm/2s2h/Rando/DrawItem.cpp` (port code, COMBO_BUILD-guarded):** `#include "ComboForeignDrawMM.h"`
(outside the `extern "C"` block) + a `case RI_COMBO_FOREIGN: MM_DrawComboForeign(randoCheckId);` in
`Rando::DrawItem`.

## Cross-world pool: inject settings-added skill items (2026-06-22)

**Why:** The cross-world dump (`SOH_DumpRandoStaticData`) builds the combined fill's item pool from each
check's **vanilla** item (`loc->GetVanillaItem()`). That silently omits every item the *settings ADD* to
the pool — most importantly the shuffled "skill" items: `RG_OPEN_CHEST`, `RG_SPEAK_*`, `RG_CLIMB`,
`RG_CRAWL` (when `RSK_SHUFFLE_OPEN_CHEST` / `_SPEAK` / `_CLIMB` / `_CRAWL` are on). Those grant the logic
flags `CAN_OPEN_CHEST` / `CAN_SPEAK_*` etc. — and **every chest, deku scrub, and shop check gates on
them** (e.g. `logic.cpp` chest access = `CheckRandoInf(RAND_INF_CAN_OPEN_CHEST)`). With the items absent
from the pool, the oracle never grants the flags, so all chests/scrubs/shops are logically unreachable
(OOT showed 145/470 reachable with a "full" inventory), and the assumed fill dead-ends. Standalone SoH
works because it fills from the real `GenerateItemPool()`, which adds these items; our combined fill took
a vanilla-per-check shortcut that drops them.

**Vendored (`COMBO_BUILD`-guarded, `soh/soh/OTRGlobals.cpp`):** after the per-check dump loop, inject the
enabled skill items into the emitted pool, overwriting an equal number of junk slots so items stay 1:1
with checks. Swim/Grab need no injection (they map to Progressive Scale/Strength, already carried by the
vanilla pool). Verified: OOT reachable 145→460, seeds 1234–1238 generate (5/5).

**Known limitation / follow-up:** RESOLVED — superseded by the real-pool rework below (2026-07-07),
which sources the pool from `GenerateItemPool()` and deletes this skill-injection block.

## Cross-world pool: real generated pool + confinement fidelity (2026-07-07)

**Why:** The skill-injection above only patched 4 item families. Every other settings-added item that is
not a check's vanilla item was still dropped (OOT: Triforce pieces, WinCon Triforce, Skeleton Key, Roc's
Feather, ocarina buttons, mask-quest masks, magic-bean pack, progressive identity/counts; MM: Boss/Enemy
Souls, Clock items, ocarina buttons, swim, bonus songs, Tycoon wallet, Triforce). Missing advancement
items → unreachable locations. Separately, the cross fill ignored placement **confinement** (own-dungeon
keys/boss keys, dungeon rewards, restricted songs, MM stray fairies), shuffling them anywhere.

**Fix — source the pool from each game's real generator, confine via each game's own code:**
- `soh/.../3drando/fill.cpp`: extracted the restricted-song block into `PlaceRestrictedSongs()` (pure
  extract-method, `Fill()` unchanged) and added `COMBO_BUILD`-guarded `ComboFillConfined()` — it *calls*
  Fill()'s own functions (`GenerateItemPool`, `RandomizeDungeonRewards`, per-dungeon `RandomizeOwnDungeon`,
  `PlaceRestrictedSongs`, `RandomizeDungeonItems`), skipping shops/entrances/Link's Pocket and the free
  Assumed/FastFill. Temp `GetMinVanillaShopItems` is injected for reachability then erased (mirrors
  Fill()'s entrance-validation trick). Declared in `fill.hpp`.
- `soh/.../OTRGlobals.cpp` `SOH_DumpRandoStaticData`: runs `ComboFillConfined()`, then partitions
  `allLocations` by `GetItemLocation(rc)->GetPlacedRandomizerGet()` into `fixed[]` (confined) vs `checks[]`
  (empty/fillable), and emits the residual `itemPool` as `pool[]`. Skill-injection block deleted.
- `mm/2s2h/BenPort.cpp` `MM_DumpRandoStaticData`: calls upstream `PreplaceConfinedItems(checkPool,
  itemPool)`, captures the confined placements (checkPool diff → `RANDO_SAVE_CHECKS`) as `fixed[]`, emits
  the reduced `itemPool` as `pool[]` and reduced `checkPool` as `checks[]`.
- `combo/rando/CrossWorldRando.h`: dump schema gains `pool[]` (real item pool) and `fixed[]` (locked
  pre-placements); `parsePool` reads them (falls back to per-check `vanillaItem` for an older DLL). Locked
  placements are seeded into `placements`/`filledChecks` each pass so `reachableFixpoint` credits them
  when their check is reached (collected-in-place, unlike owned-from-start Link's Pocket).

**Invariant (corrected 2026-07-29 — see "Pool/check balance" below):** the combo fill enforces
`items == checks` PER GAME. The dumps deliberately over-supply and the over-supply is **progression**,
not junk, so reconciling it means sacrificing junk to make room. Shuffled shopsanity slots aren't in
`itemPool` (`CountEmptyLocations(false)` excludes shops), so the OOT dump adds each shuffled shop slot's
vanilla buy item to `pool[]`. Link's Pocket is excluded from the dump entirely — it stays owned by
`SOH_GetForcedPlacements`, which reserves its item out of `pool[]`.

## Pool/check balance: only JUNK may ever be discarded (2026-07-29)

**The bug this replaced.** The old invariant above read "*`pool.size() >= checks.size()` … surplus is
junk … that the cross fill drops*". That premise was false, and it made a truncating `for` loop look
safe. A reported seed (masterSeed 1568694522, No Logic both games, ALR on) silently lost three OOT
advancement items — `Volvagia's Soul`, `Nocturne of Shadow`, `Water Temple Boss Key` — leaving
`Volvagia` (Goron's Ruby), `Fire Temple Volvagia Heart Container` and the Water Temple reward
permanently unobtainable while generation reported success.

**Why the pool exceeds the checks.** Both generators add items that have no vanilla location *precisely
because they are special*, and every one is progression:
- MM (`Rando/Logic/GeneratePools.cpp`): progressive sword `:158`, hero shield `:159`, boss souls
  `:164-171`, enemy souls `:174-178`, clock items `:181-196`, swim `:199-201`, progressive wallet `:226`,
  **20x `RI_TRIFORCE_PIECE`** `:230-236`, skeleton key `:238` (+27), minus starting items whose locations
  remain `:281-287` (−18) = **+9**. Excluded checks (`:139-149`) push the item but not the check: +1 each.
  2Ship reconciles in `MiscBehavior/OnFileCreate.cpp:91-137`; the dump only mirrored the pad direction.
- OOT: `ComboFillConfined` runs `FillExcludedLocations()` (`fill.cpp:1565`), which places a *fresh*
  `GetJunkItem()` so the location moves to `fixed[]` while its pool item stays (+1 each); plus
  `RC_LINKS_POCKET`, counted in `locCount` but omitted from `checks[]` (+1). Stock soh discards its
  leftover safely at `fill.cpp:1505` only because `:1497-1499` extracts every `IsAdvancement()` item first.

**The rules.**
1. **Only items whose native category is `JUNK` may be discarded** — never advancement, hearts, masks,
   keys or tokens. If the surplus can't be absorbed by `JUNK` alone, generation fails loudly.
2. **No Logic constrains PLACEMENT, never MEMBERSHIP.** It may put any item on any check, including
   unreachable ones (validation tolerates that outside `ALL_REACHABLE`). It is never licence to omit an
   item. "Anywhere" is not "nowhere".

**Implementation.**
- `pool[]` entries now carry `category` (`OTRGlobals.cpp` `comboCategory`, `BenPort.cpp` `categoryName`)
  — a stable string from each game's own taxonomy (OOT `GetItemCategory`, MM `RandoItemType`), which are
  the same 7 categories modulo MM's `mask`/`strayFairy`. The old single `advancement` bool fused junk with
  hearts and traps, so "only junk" was not expressible; `advancement` is retained as the orthogonal axis
  (it selects the fill *phase*, not discardability). Unknown/absent category => never discardable.
- `CrossWorldRando.h` balances per game after the forced-placement block, before `CwRng rng(masterSeed)`:
  trims surplus `JUNK` most-duplicated-name-first (RNG-free, so the seeded stream can't shift), pads a
  deficit with cloned junk, hard-fails if `JUNK` runs out. Per-game rather than global on purpose: under
  global-only an OOT surplus and an MM deficit cancel and the defect stays invisible.
- Phase B's stream is `fastFillItems` (it holds junk *and* relaxed OOT advancement; the old name
  `junkToPlace` asserted the discarded tail was junk while it discarded a boss key). A `stable_partition`
  puts advancement ahead of junk with a named `mustPlace` boundary, so the truncatable tail is junk by
  construction. This does not narrow No Logic's freedom: `allChecks` is the uniformly shuffled sequence,
  so advancement still takes a uniformly random subset of the free checks.
- Any leftover that isn't `JUNK`, any unfilled check, or `ji < mustPlace` is a hard failure (returns
  `!success` -> the caller's `kFillAttempts` reroll -> a loud user-visible error), not a warning.
- Post-fill backstop: the full pool multiset must appear in `placements`, checked per pass ahead of the
  validation fixpoint. Non-`JUNK` residue is reported by name — this is the assertion that would have
  named the three lost items. Guards key on **category**, never on `advancement`: a Heart Container is
  `advancement == false`, so an advancement-keyed guard would have let a stranded heart pass.
- Deleted the Link's Pocket junk filler: the dump's pool already carries LP's item, so the reservation is
  self-balancing and the filler left a permanent +1 surplus.

**Seed compatibility:** every existing seed string now yields different placements — removing surplus
items changes `cwShuffle`'s draw count, and no correct fix avoids that. Headless <-> in-game parity is
preserved (all logic is in the shared header).

**Known follow-up:** Heart Containers stay `advancement == false` (`comboIsAdv`'s deliberate demotion);
`category == HEALTH` is what protects them from discarding. They can still land on an unreachable check
in relaxed modes. Revisit only if that becomes a real complaint.

## Cross-world Link's Pocket placement (2026-06-21)

Link's Pocket is a rando-only OOT check with no vanilla item, so it's absent from the cross-world
dump and the combined fill never placed it — leaving it unset, which crashed save creation
(`Item_Give(0xFF)` assert) and ignored `RSK_LINKS_POCKET`.

- `soh/.../OTRGlobals.cpp`: new `SOH_GetForcedPlacements` returns Link's Pocket's item. For the
  dungeon-reward case it now reads the item `RandomizeDungeonRewards` already placed at
  `RC_LINKS_POCKET` (inside the preceding `SOH_DumpRandoStaticData`), instead of re-rolling a separate
  LCG. The old re-roll disagreed with the fill's pick, so one dungeon reward was orphaned (nowhere in
  the spoiler → altar hint "an unknown place") and another duplicated. Non-dungeon-reward modes
  (advancement/any/nothing) unchanged.
- `soh/.../savefile.cpp`: `StartingItemGive` skips an unresolved (ITEM_NONE/MOD_NONE) item instead of
  asserting — safety net for any residual unplaced save-creation check.
- `combo/rando/CrossWorldRando.h` + `ComboShip.cpp`: the fill reserves forced items out of the pool,
  treats them as owned-from-start for logic, and appends them to the OOT placements.

## Cross-game items: immediate dual-context delivery (replaces the JSON mailbox) — issue #3 (2026-06-19)

**Why:** the cross-world randomizer delivered a foreign item (an item whose home is the *other*
game) via a JSON "mailbox" (`combo/rando/CrossMailbox.h` + `saves/combo/slot{N}.mailbox.json`) that
the target game drained **per-frame, only while that game was active**. So an item never landed
until you switched into the target game, on a disk stash + poll. Under eager-MM-boot both games'
`gSaveContext` are always resident (one active, one dormant), so we now grant the item into the
**dormant target game's resident save immediately** at detection — no stash, no poll — and persist
it then and there (survives quitting before ever switching games). The same "deliver item X to
game G" mechanism also serves networked co-op: a collected foreign item is broadcast and routed to
each teammate's correct game regardless of which game they're currently in.

**Footprint:** net vendored complexity went **down** — the JSON mailbox and both per-frame drain
handlers (`Rando_CrossMailboxDrain`, `RandomizerOnPlayerUpdateForCrossMailboxHandler`) and all their
hook registration/zeroing plumbing were deleted. `CrossMailbox.h` is gone; its `GameId` enum moved
into `combo/rando/CrossForeign.h` (which stays — still maps each check → foreign item + target game
at detection). The routing **policy** lives in the combo layer; only the irreducible
grant-into-own-save shims live in the DLLs.

**Key insight (de-risks the dormant grant):** save-only grant primitives already exist on both
sides and never touch `gPlayState`, so a frozen dormant play state is safe — MM
`GiveItemForOracle` (the fill oracle's headless grant, `BenPort.cpp`) and OOT `Randomizer_Item_Give`
(`randomizer.cpp`, save-direct; `Magic_Fill` ignores `play`, `Rupees_ChangeBy` null-guards
`gPlayState`). We deliberately do **not** use `Rando::GiveItem`/`GiveItemEntryWithoutActor` (their
`Item_Give` paths stage onto a live play state).

**Dormant rupee cap (`soh/src/code/z_parameter.c`, COMBO_BUILD-guarded):** `Rupees_ChangeBy`'s
null-`gPlayState` branch skips the wallet cap, so MM-found OOT rupees could push the balance past 1900
and crash `Interface_Draw` (`digitTextures[]` out of bounds). It now clamps to `CUR_CAPACITY(UPG_WALLET)`,
and `Interface_Update` clamps again so already-overflowed saves recover.

**Paused-save flush (#214, `soh/soh/OTRGlobals.cpp`, `soh/soh/Network/Anchor/Anchor.cpp`,
`mm/2s2h/BenPort.cpp`, COMBO_BUILD-guarded):** when a game was played and then parked behind the other,
its play state is still live, so rupee grants go into `rupeeAccumulator` (OOT: magic upgrades into a
pending `MAGIC_STATE_FILL`; MM: refills into `magicToAdd`). Only the interface tick drains these, it never
runs while parked, and saves skip them — so quitting from the other game lost the grant. Rule: **every
save taken while a game is not foreground calls its flush helper first.** OOT's
`Combo_FlushDormantAccumulators` (rupees clamped to the wallet, magic set to the fill target) runs in
`Combo_GrantResolvedOOT` (when OOT isn't foreground), `Anchor::PumpDormant`, and the Mask Shop switch
save. MM's `Combo_MM_FlushAccumulators` (lifted out of `Combo_MM_GiveDormantResolved`, unchanged) runs
there, in `MM_RaiseSharedTier`'s live-play-state branch (when MM isn't foreground), and in the Clock Tower
portal return save.

**`soh/soh/OTRGlobals.cpp` (vendored, COMBO_BUILD-guarded):** four new exports —
`SOH_GrantCrossItem` (resolve OOT English name → `Randomizer_Item_Give` → `SaveManager::SaveFile`),
`SOH_MarkForeignObtained` (mark a foreign OOT check collected, save-only, for network idempotency),
and the setters `SOH_SetCrossDeliver` / `SOH_SetMarkForeignObtained` storing the launcher routing
callbacks `gComboCrossDeliver` / `gComboMarkForeignObtained`. `declspec` follows `extern "C"`.

**`mm/2s2h/BenPort.cpp` (vendored, COMBO_BUILD-guarded):** the MM analogs — `MM_GrantCrossItem`
(resolve RI_* via the existing `Combo_MM_SpoilerNameToItemId` map → `GiveItemForOracle` →
`SaveManager_SaveCurrentForCombo`), `MM_MarkForeignObtained` (set `RANDO_SAVE_CHECKS[].obtained`
via the existing `Combo_MM_CheckNameToCheckId` map), and the `MM_SetCrossDeliver` /
`MM_SetMarkForeignObtained` setters with their `gMMCombo*` globals.

**Detection rewire (vendored, both COMBO_BUILD-guarded, net reduction):**
`soh/.../randomizer/hook_handlers.cpp` `OOT_SendForeignCheck` and
`mm/2s2h/Rando/MiscBehavior/CheckQueue.cpp` `Rando_SendForeignCheck` now call the cross-deliver seam
+ the Anchor broadcast instead of `ComboRando::Enqueue`. Drains + `InitCrossMailboxDrain` and its
registrations in `Rando.cpp` / `MiscBehavior.{cpp,h}` were removed.

**Networked path (combo-owned + minimal vendored):** a ComboShip-private `COMBO_CROSS_ITEM` packet
(the public hm64 server relays unknown types peer-to-peer — no server change). MM side lives in the
combo-owned `MMAnchor.{h,cpp}` (`SendPacket_CrossItem`/`HandlePacket_CrossItem` + dispatch +
`MMAnchor_BroadcastCrossItem`). **OOT side** (`soh/soh/Network/Anchor/Anchor.cpp`, vendored,
COMBO_BUILD-guarded) is kept minimal: cross-item send/receive are *free functions* over Anchor's
public members, so the only edit to the vendored `Anchor` class is **one** dispatch branch — no new
member methods. Both receive handlers guard own-clientId echo + team, then route through
`gComboCrossDeliver` (grant into target) and `gComboMarkForeignObtained` (mark source check, so the
receiver won't physically collect it later and double-deliver). The grant exports bypass the
check-collect path, so applying a received item never re-broadcasts.

**`combo/ComboShip.cpp` / `combo/rando/CrossForeign.h` / `CrossWorldRando.h`:** the
`DeliverCrossItem` + `MarkForeignObtained` dispatchers (route `targetGame`/`srcGame` 0=OOT/1=MM to
the right DLL), registered into both DLLs before `SOH_Init`. `CrossForeign.h` gained the `GameId`
enum; `CrossWorldRando.h` now includes it directly. Debug tools (`debugconsole.cpp` `cross_send`,
`SaveEditor.cpp` cross-send button) were repointed to the deliver seam.

**Known limitation (accepted, co-op race):** if both teammates physically collect their own copy of
the same foreign check before the sync arrives, the target item can be granted twice (counted items
double) — the same class of race the same-game item sync (2c) already tolerates.

**On future merges:** if upstream restructures the Anchor receive dispatch, re-apply the single
`COMBO_CROSS_ITEM` branch; the handlers themselves are COMBO_BUILD free functions that don't depend
on Anchor internals beyond its public members.

**Save-slot note (added on cherry-pick to `fix/randomizer-improvements`):** the foreign map is
written once per seed to canonical slot 0 but looked up at runtime by `gSaveContext.fileNum`;
`LoadForeignForGame` falls back to slot 0 when the per-slot file is absent so saves in File 2/3
still resolve foreign items (names + models). The immediate-delivery grant targets the resident
save by `fileNum` directly, so it is unaffected.

## Non-blocking combo generation: worker thread + file-select driven (2026-06-27)

**Why:** combo generation ran synchronously on the render thread, freezing the game (no music, no
progress) for its whole duration. Stock SoH stays responsive by running the fill on a worker thread
while the main loop keeps running (it polls `Randomizer_IsGenerating()` in `FileChoose_UpdateRandomizer`;
since 2026-09-28 a combo flag folded into `IsRandoGenerating()` replaces the old `RandoGenerating` CVar,
swaps to gallop music, draws "Generating…", plays a fanfare). Combo couldn't naively copy that: its
fill calls into the single-threaded game DLLs (dumps, oracles, and the `gSaveContext`-mutating
apply), and a prior whole-pipeline-off-thread attempt crashed.

**Design:** split the pipeline. The launcher (`combo/ComboShip.cpp`) runs dump→fill→playthrough on a
worker thread (`g_GenerateThread`) and stashes the result; the `gSaveContext` **apply** runs on the
main thread via `Combo_FinalizeGenerate`, polled each frame from the file-select loop. Generation is
hard-gated to the file-select screen so the worker can't race a live game tick. The launcher owns the
single `ComboGenProgress` and shares a read-only pointer with soh.

**Vendored `soh` deviations:**
- `OTRGlobals.cpp`/`.h`: new combo exports `SOH_TriggerComboGenerate` (now arg-less; reads the
  `gGeneral.ComboSeed` CVar, gates on + sets `RandoGenerating`), `SOH_SetComboProgressPtr` /
  `SOH_GetComboGenProgress` / `SOH_GetComboGenPercent`, `SOH_SetOnComboFinalizeCallback` /
  `SOH_PollComboFinalize`, and `SOH_IsOnFileSelect` (matches `gGameState->main == FileChoose_Main`,
  since `::init` is cleared after init). The generate-request callback type changed to
  `void(*)(const char*)`.
- `z_file_choose.c` (`COMBO_BUILD`-guarded): `RSM_GENERATE_RANDOMIZER` → `SOH_TriggerComboGenerate`;
  `RSM_OPEN_RANDOMIZER_SETTINGS` → `SOH_OpenComboRandoSettings()` → comboui export
  `ComboUI_OpenRandomizerSettings()` (opens the combo menu on its Randomizer tab; the menu's
  visibility is object-state, so setting `gOpenWindows.Menu` no longer works); the
  `FileChoose_UpdateRandomizer` "generating" branch polls `SOH_PollComboFinalize` and clears
  `RandoGenerating` when done; a "Generating… XX%" line is drawn from `SOH_GetComboGenPercent`.

**On future merges:** if upstream restructures the file-select randomizer menu (`RSM_*` actions) or
`FileChoose_UpdateRandomizer`, re-apply the two action repoints + the finalize poll. If `GameState`'s
`main` field or `FileChoose_Main` moves, re-check `SOH_IsOnFileSelect`.

### Closing the window mid-generate (2026-10-08)

**Why:** pressing X during generation made the app look hung. The window stopped drawing, but the
shutdown's `g_GenerateThread.join()` waited for the whole fill, retries included.

**Design:** `ComboGenProgress::cancel`, set by the shutdown block just before the join. The worker
polls it between DLL calls: `CrossWorldCombinedFill` (pass, prereq-try and placement loop heads,
before validation), `PareDownPlaythrough` (per candidate) and `RunComboFill` (each attempt, around
the fill, pare-down and playthrough, and before the spoiler is assembled). No thread is killed and
nothing throws. Headless `comborando` passes `progress = nullptr`, so it never sees a cancel.

**After a cancel:** it is a failed generation. It is never retried and never relaxes constraints or
budgets. The MM oracle session and the menu goal are restored, no seed is bound
(`g_ConsolidatedJson`/`g_Finalize*`/`g_ComboPendingFinalize` untouched), and no spoiler is written.
A cancel that lands during the spoiler write lets it finish; that file belongs to no save.
`RandoGenerating` stays 1 on disk and `BootCommands_Init` clears it on the next boot. soh's own
`randoThread` is out of scope: in combo only the debug console can start it (the menu button and
its joiner are `#ifndef COMBO_BUILD`).

## Consolidated combo spoiler: share/drop + remember-seed + sphere hints (2026-06-28)

**Why:** combo generation scattered per-seed data (`slot{N}.foreign.json`, `slot0.playthrough.txt`)
and kept the result only in memory — no sharing, no remembering, regenerate every session. Now one
consolidated `Randomizer/save{N}-Randomizer-<hash>.json` (+ a `Randomizer/Last-Generated-Randomizer.json`
pending file) holds everything (both games' settings, placements, foreign map, structured playthrough,
hash); it's the runtime foreign source, the remembered seed, the shareable drag-drop artifact, and the
hint data. Mostly combo-owned (`combo/ComboShip.cpp`, `combo/rando/CrossForeign.h`,
`combo/gui/ComboMenu.*`, `ComboGenProgress.h`). Vendored deviations:

- **`soh` `OTRGlobals.cpp`/`.h`** — new combo exports: `SOH_DumpRandoSettings`/`SOH_RestoreRandoSettings`
  (CVar-block snapshot/restore so a dropped seed reproduces cross-machine), `SOH_PrepRandoContext`
  (refactored out of `SOH_DumpRandoStaticData`'s prep so reload/drop can build the settings-scoped pool
  before re-applying placements — the dump now calls it), `SOH_RequestComboReload`/
  `SOH_SetOnComboReloadCallback` (launcher reload seam), `SOH_GetActiveFileNum`, and
  `Combo_SOH_GetObtainedChecks` (hint state).
- **`soh` `randomizer.cpp`** — `Rando_HandleSpoilerDrop` also accepts `fileType=="ComboShipRandomizer"`
  (sets `CVAR_GENERAL("ComboDroppedFile")`). The native SoH spoiler branch is compiled out under
  `COMBO_BUILD` (2026-10-09): such a file has no MM half, and parsing it set `SpoilerLoaded`, which
  could enable Start Randomizer after a failed combo generation. `OTRGlobals.cpp` also clears a leftover `SpoilerLog` CVar at boot.
- **`soh` `z_file_choose.c`** (`COMBO_BUILD`) — `FileChoose_UpdateRandomizer` reloads a dropped combo
  file (priority) or the remembered pending seed (first frame) via `SOH_RequestComboReload`.
- **`mm` `BenPort.cpp`** — `MM_DumpRandoSettings`/`MM_RestoreRandoSettings` (MM options are CVar-backed;
  restore runs before `MM_InitRandoSaveFile`) and `Combo_MM_GetObtainedChecks` (hint state).

**On future merges:** the apply/prep must stay main-thread (the worker only computes). If upstream
changes the rando settings/option CVar scheme, re-check the dump/restore. If the spoiler-drop handler
or `FileChoose_UpdateRandomizer` is restructured, re-apply the combo `fileType` accept + the reload
routing.

## MM starting items + OOT items in MM shops (issues #39 #40, 2026-07-01)

**Why:** The combo MM save is created headless by `MM_InitRandoSaveFile`, which stored starting
items but never granted them (#39). And `EnGirlA_RandoBuyFunc` granted shop items directly, bypassing
the `RI_COMBO_FOREIGN` cross-delivery that `CheckQueue` uses, so OOT items bought in MM shops were
never delivered or saved (#40).

**Vendored (`COMBO_BUILD`-guarded):**
- `mm/2s2h/BenPort.cpp` — `MM_InitRandoSaveFile` now calls `Rando::GrantStartingItems()` with
  `gPlayState` forced `NULL`, baking items into the save like native `OnFileCreate` (whose `Item_Give`
  null-guards make it headless-safe). The forced `NULL` defends against a stale eager-boot `gPlayState`.
- `mm/2s2h/Rando/MiscBehavior/CheckQueue.cpp` + `MiscBehavior.h` — `Rando_SendForeignCheck` exposed as
  `Rando::MiscBehavior::SendForeignCheck` for reuse.
- `mm/2s2h/Rando/ActorBehavior/EnGirlA.cpp` — `EnGirlA_RandoBuyFunc` routes `RI_COMBO_FOREIGN` through
  `SendForeignCheck` (sets `obtained`+`cycleObtained`, skips local give).
- `mm/2s2h/Rando/ConvertItem.cpp` — `IsItemObtainable` gains a `RI_COMBO_FOREIGN` case
  (`!hasObtainedCheck`); without it foreign shop items stayed obtainable and restocked/re-delivered.

## Foreign items: full get-item presentation + model coverage + spoiler names (issues #4 #2 #1, 2026-07-07)

**Why:** a foreign check (holding the OTHER game's item) used to divert BEFORE the get-item pipeline —
instant/silent, blue-rupee sentinel model, no held-up animation, and the consolidated spoiler listed
the sentinel name. Now a foreign item is presented in the collecting game like a native item (real
model, real name, held-up animation gated by the skip-animation setting), and only the grant is
diverted cross-game.

**Foreign-item importance carried across (drives the animation):** the per-game dumps now emit an
`advancement` flag per item (`soh/.../OTRGlobals.cpp` `SOH_DumpRandoStaticData` items array;
`mm/2s2h/BenPort.cpp` `MM_DumpRandoStaticData`). The combo generator maps it into the foreign array
(`combo/ComboShip.cpp`), and it rides in `ComboRando::ForeignItem::advancement`
(`combo/rando/CrossForeign.h`). KNOWN SIMPLIFICATION: importance is binary (advancement vs not), so a
foreign lesser/token/small-key over-animates vs its native 3-tier skip behavior — cosmetic only.

**OOT (`COMBO_BUILD`-guarded — preserve on merges):**
- `Enhancements/randomizer/item_list.cpp` — `RG_COMBO_FOREIGN` entry is now `MOD_RANDOMIZER` with
  `textId = TEXT_RANDOMIZER_CUSTOM_ITEM` so it flows through the normal get-item presentation + custom
  message (draw func already `Randomizer_DrawComboForeign`).
- `Enhancements/randomizer/hook_handlers.cpp` — `RandomizerOnPlayerUpdateForRCQueueHandler` no longer
  diverts foreign early; it overrides the get-item category by home-importance. `OOT_SendForeignCheck`
  replaced by `OOT_DeliverForeign(rc)` (cross-deliver + Anchor share + toast only; guarded against
  `RC_UNKNOWN_CHECK`), called at grant time. item00 guard tightened to genuinely-empty MOD_NONE.
- `Enhancements/randomizer/randomizer.cpp` — `Randomizer_Item_Give` intercepts `RG_COMBO_FOREIGN` at
  the top → `OOT_DeliverForeign(comboForeignCheck)`, no local grant. Single choke for both the held-up
  and dropped-collectible paths.
- `Enhancements/randomizer/Messages/ItemMessages.cpp` — `BuildComboForeignMessage` (foreign
  `displayName` in the get-item textbox).
- `Network/Anchor/HookHandlers.cpp` — `OnItemReceive` skips broadcasting `RG_COMBO_FOREIGN` (the real
  cross-item is shared via `OOT_DeliverForeign`'s `Anchor_BroadcastCrossItem`).
- `src/code/z_draw.c` — `GetItem_GetDrawTableEntry` exposes `GetItem_DrawSkullToken` (static body,
  animated flame dropped) so GS tokens render cross-game.

**MM (`COMBO_BUILD`-guarded — preserve on merges):**
- `2s2h/Rando/MiscBehavior/CheckQueue.cpp` — the foreign branch presents (name + get-item cutscene
  when important) then `SendForeignCheck`s instead of returning early; `ShouldShowForeignCutscene`
  helper; emplace `showGetItemCutscene` foreign override.
- `src/code/z_draw.c` — `GetItem_DrawSkullToken` static-body case (symmetry).

**Combo-owned (no merge risk):** `combo/menu/ComboItemDrawMM.h` — `MM_FillOwlDrawInfo` renders owl
statues via `gOwlStatueOpenedDL` (held-up position may need playtest tuning — no translate carried).
`combo/ComboShip.cpp` — consolidated spoiler `oot`/`mm` placement arrays show real foreign names
(apply payloads keep the sentinel).

**Playtest-pending:** MM songs cross-game render (env-color path looks correct statically); owl-statue
held-up position; foreign item landing on a starting check (Link's Pocket etc.) delivering at
save-init.

## Ending gated on both final bosses defeated (2026-07-07)

**Why:** OOT and MM each fired their own credits the instant their final boss died — but only one game
ticks at a time, so beating Ganon played OOT's full ending while Majora was still alive (and vice
versa). Now the ending plays only after BOTH are dead: the first kill plays its death cutscene then
warps the player back to the cross-game portal to finish the other game; the second kill lets that
game's native ending run as the finale.

**Combo-owned (`combo/ComboShip.cpp`, no merge risk):** `Combo_OnFinalBossDefeated(game, fileNum)`
records each kill in a per-slot sidecar (`Randomizer/save{N}-ComboCompletion.json`, `{oot,mm}` bools),
returns 1 iff both are dead. Loaded on OOT save-load (`Combo_OnOOTSaveLoad`) so it survives
quit/resume and MM's Song-of-Time cycles. Registered into both DLLs via the new setters below.

**Port seams (`COMBO_BUILD`-guarded — preserve on merges):**
- `soh/soh/OTRGlobals.cpp` — `gComboFinalBossDefeated` pointer + `SOH_SetFinalBossDefeatedCb` export.
- `mm/2s2h/BenPort.cpp` — `gComboFinalBossDefeated` pointer + `MM_SetFinalBossDefeatedCb` export.

**Vendored boss seams (`COMBO_BUILD`-guarded — preserve on merges, ~13 lines each):**
- `soh/src/overlays/actors/ovl_Boss_Ganon2/z_boss_ganon2.c` — death cutscene `case 20`: if not both
  dead, warp to `ENTR_TEMPLE_OF_TIME_WARP_PAD` (adult, no cutscene) instead of the Chamber of the
  Sages credits. The pedestal is the guaranteed route to Child (the Master Sword is in hand after
  Ganon) and from there to the Mask Shop portal.
- `mm/src/overlays/actors/ovl_Boss_07/z_boss_07.c` — Majora's Wrath death: if not both dead, warp to
  `ENTRANCE(SOUTH_CLOCK_TOWN, 0)` (no cutscene) instead of the Termina Field `0xFFF7` credits.

**Revised (2026-08-13, issue #137):** the first-kill warp originally targeted
`ENTR_MARKET_DAY_OUTSIDE_HAPPY_MASK_SHOP` with `linkAgeOnLoad = 0` — but 0 is `LINK_AGE_ADULT`, so
Link stayed adult and the adult scene layer (+2) landed him in Market Ruins with the Mask Shop
boarded up. Now warps to the Temple of Time adult spawn instead of forcing child: the player must
travel to Child via the pedestal anyway to reach the portal.

**Playtest-pending:** both orders (Ganon-first and Majora-first); portal reachable after each warp;
resume-after-first-kill keeps the flag; finale plays on the second kill.

## Headless rando playthrough validator (`comborando --playthrough`)

`comborando` (own `EXCLUDE_FROM_ALL` target) forward-simulates a finished cross-world seed to judge
beatability with an exact item-by-item sphere trace, so a seed's completability (and, when stuck, the
exact reason) can be verified headless. Traversal lives in `combo/rando/ComboPlaythrough.h`
(`ComboRando::RunPlaythrough`, shared with the in-game generator).

**Port seams (`COMBO_BUILD`-guarded — preserve on merges):**
- `soh/soh/Enhancements/Lang/Lang.cpp` — `Lang::Translate` returns the raw key (cached; it returns a
  reference now) and `TryTranslate` reports not-initialized instead of asserting when language data isn't loaded, **gated on `gComboHeadlessRando`** (set only by `SOH_InitRandoHeadless`,
  never the game). Lets the headless option/trick tables build without the ResourceManager/assets. In-game
  the flag is false → the assert is unchanged (byte-identical behavior).
- `soh/soh/OTRGlobals.cpp` — `gComboHeadlessRando` flag + `Rando::Settings::CreateOptions()` in
  `SOH_InitRandoHeadless` (wires RSK CVar names so a spoiler's settings reach the Context headless).

**Tricks honored by fill + oracle (`soh/soh/OTRGlobals.cpp`):** the player's enabled tricks live in the
`EnabledTricks` CVar (CSV of stable NameTags, written by the rando menu); nothing pushed them into the
Context, so `SetAllToContext` left every trick off — the cross-world **fill** and the reachability oracle
both ran trick-less. `Combo_ApplyEnabledTricks()` now applies that CVar to `ctx->GetTrickOption` after every
`SetAllToContext` (in `SOH_PrepRandoContext` + `EnsureOracleInit`), so a seed generated with tricks enabled
is generated *and* validated with them. Exports `SOH_DumpEnabledTricks` / `SOH_SetEnabledTricks` /
`SOH_SetAllTricks` drive it for the validator; the consolidated spoiler carries `oot.enabledTricks`.
NOTE: this changes generation — seeds made with tricks on become trick-dependent (intended).

**Combo-owned oracle fix (MM dump):**
- `mm/2s2h/BenPort.cpp` `MM_DumpRandoStaticData` — when boss remains aren't shuffled, `GeneratePools`
  drops `RCTYPE_REMAINS` checks, so the four Remains never reach the oracle even though Moon/Majora access
  gates on `RemainsCount()`. Emit each non-shuffled Remains as a `fixed` placement of its vanilla item
  (credited when its boss-warp check is reachable). Mirrors the OOT vanilla-shop Deku Shield fix.

**Follow-ups (not done):** the in-game apply of the new Remains fixed-placements isn't playtested
(comborando doesn't apply placements); the port-touching seams aren't runtime-verified in-game; naming the
exact trick that unblocks Pass 2 (vs. the blocking location) would need bisection.

## MM save init: sariaPriorityItems required by upstream Saria's-Song hint (2026-07-14)

The 2026-07-13 upstream merge added the Saria's-Song-hint feature; `Rando::Spoiler::ApplyToSaveContext`
now hard-reads `spoiler["sariaPriorityItems"]` (SariasSongHint.cpp). ComboShip's `MM_InitRandoSaveFile`
(`mm/2s2h/BenPort.cpp`) builds a synthetic spoiler that lacked the key → `type_error.302` → every combo
rando save fell back to a vanilla MM save. Fixed by supplying an empty array (combo seeds carry no MM
hint priorities; cross-game hints are a future feature).

## MM rando save-init strips + combo-return fixes (2026-07-14)

**Why:** Combo MM rando saves started with the vanilla Kokiri Sword / Hero's Shield and the combo
baseline's force-granted Magic — `MM_InitRandoSaveFile` mirrored native `OnFileCreate` but missed
its "Remove Sword & Shield" step, and never cleared the baseline's `isMagicAcquired`. Separately,
the MM→OOT return crashed (UAF in `DungeonInfo::IsVanilla`) and the moon crash kicked the player
back to OOT instead of restarting the MM cycle.

**Vendored (`COMBO_BUILD`-guarded):**
- `mm/2s2h/BenPort.cpp` — `MM_InitRandoSaveFile` strips sword/shield equip values and
  `isMagicAcquired` alongside the existing Ocarina/Deku-Mask/songs strip; the MM→OOT portal
  trigger now requires `spawnNum == 1` (the South Clock Town door) so cycle resets (moon crash /
  Song of Time respawn at spawns 0/2/3/6 in `SCENE_INSIDETOWER`) stay in MM.
- `soh/src/code/title_setup.c` — the combo-return jump fires `GameInteractor_ExecuteOnLoadGame`
  after `Sram_OpenSave` like `FileChoose_LoadGame` does; `Save_LoadFile` recreates `gRandoContext`,
  and without the hook the check tracker's region-table `ctx` dangled → UAF on the next recalc.

## Cross-game hints (closes GAP-2/GAP-3, 4 phases, 2026-07-14/15)

**Why:** native `CreateAllHints`/`CreateWarpSongTexts`/`PareDownPlaythrough` never ran for combo
seeds (GAP-3's interim was forcing hint settings off, vanilla NPC text). This feature runs a
combo-owned equivalent (`combo/rando/CrossHints.h::Generate`, Phase 3) after the pare-down
(`ComboPlaythrough.h`, Phase 3) and wires both games to *display* its pre-rendered output — no
runtime lookups on either game's side, since only the combo layer sees both worlds.

**Phase 1 (bug fixes preceding the feature):**
- `mm/2s2h/Rando/Rando.cpp`/`.h` — new `GetItemLocationHintName(randoItemId, exact)`: resolves a
  hint's location whether the item lives in an MM check or was cross-placed into OOT (family-B),
  replacing ad hoc `FindItemPlacement` + `GetLocationNameForHint` call pairs at 6 call sites
  (`DmStk.cpp`, `EnKgy.cpp`×2, `EnTimeTag.cpp`, `EnTalk.cpp`×2, `EnZow.cpp`) that broke for
  cross-placed items (no `RandoCheckId` to find).
- `mm/2s2h/BenPort.cpp` — dump additions feeding `GetItemLocationHintName`'s and CrossHints's data
  needs (locationHints/weightClass — see Phase 2).
- `soh/soh/OTRGlobals.cpp` — hint dump + apply-time hookup for the combo hint layer.

**Phase 2 (schema/data exports):**
- `soh/soh/Enhancements/randomizer/3drando/hints.cpp`/`.hpp` — `GetAlwaysHintCandidates()` (resolved
  always-hint check list) and per-piece `CreateChildAltarHint()`/`CreateAdultAltarHint()` exposed
  (combo owns hint distribution separately from `CreateStaticHints()`'s bundle).
- `soh/soh/Enhancements/randomizer/Messages/StaticHints.cpp` — skulltula reward + 100-skulls hint
  text now check `RG_COMBO_FOREIGN` and substitute the real cross-placed item's display name via
  `OOT_LookupForeign` (previously showed the sentinel's own placeholder hint).
- `soh/soh/OTRGlobals.cpp` — `SOH_DumpRandoHintData` (checks/items/hintTextTable/requiredTrials
  schema `CrossHints.h` consumes).

**Phase 3 (generation + OOT injection):**
- `combo/rando/CrossHints.h` (new) — `ComboRando::Generate`: seeded (`masterSeed ^ 0x48494E54`)
  weighted hint distribution mirroring `hintSettingTable`, drawing candidates from both games'
  dumps with no world bias; outputs `{oot: [...], mm: {gossipPool, itemLocations}, stats}`.
  Superseded the ComboMenu-owned sphere-hint panel (removed from `combo/gui/ComboMenu.cpp`/`.h`).
- `combo/rando/ComboPlaythrough.h` — `RequirednessResult`/pare-down parsing feeding WotH/Foolish
  hint categories (closes GAP-2).
- `combo/ComboShip.cpp` — `SOH_ApplyComboHints` call after OOT placement apply (generate + reload
  paths).
- `soh/soh/OTRGlobals.cpp` — `SOH_ApplyComboHints` applies the consolidated `hints.oot[]` array as
  real `Rando::Hint` MESSAGE-type entries (gossip stones, trials, Ganondorf).
- `soh/soh/SaveManager.cpp` — combo MESSAGE hints round-trip all 3 languages (`comboMessagesEn/De/Fr`)
  since the native per-hint save schema is current-language-only.

**Phase 4 (MM gossip stones + Family-B upgrade + docs, this phase):**
- `mm/2s2h/Rando/ActorBehavior/EnGs.cpp` — `GetRandomCheck` folds `hints.mm.gossipPool` entries
  (loaded lazily per save-slot, cached like `MM_LookupForeign`) into the SAME weighted draw via the
  existing `100 + (w-1)*strength` formula — one RNG source, no bias. A cross entry has no
  `RandoCheckId`; it's returned via a new `outForeignText` out-param the caller displays directly,
  short-circuiting the native item/location lookup. Excluded from the purchasable-repeat pool
  (`repeatableOnlyObtained`) since MM can't see OOT's obtained-state.
- `mm/2s2h/Rando/Rando.cpp` — `GetItemLocationHintName`'s family-B path tries `hints.mm.itemLocations`
  (Phase-3 region-rendered text) first, falling back to Phase 1's raw check-name string for seeds
  generated before the hints object existed.
- `combo/rando/CrossForeign.h` — `MmHints`/`LoadHintsMM(slot)`: per-slot lazy loader for the
  consolidated file's `hints.mm` object, mirroring `LoadForeignForGame`'s never-throws contract.

**Code-review fixes (2026-07-15):**
- `soh/soh/OTRGlobals.cpp` — `SOH_DumpRandoHintData`'s `dump()` moved inside the try + uses
  `error_handler_t::replace`, so malformed UTF-8 in authored hint text can no longer throw
  `type_error.316` across the extern "C" boundary.
- `combo/rando/CrossHints.h` — native "Always"-hint checks (Big Poes, Mask Shop, frogs, skull-reward
  counts, etc) are now actually distributed: `Preset` gained `alwaysCopies` (mirroring
  `hintSettingTable`'s 0/1/2/2), and `Generate` places one hint per exported `alwaysHintChecks` entry
  (× copies) before the weighted loop, using the same location+item composition as the other
  categories. Previously these were exported but never consumed, so native always-hints never landed
  on a gossip stone.

**Known v1 limitations (documented, not bugs):** trial/gossip text for cross entries is English-only
(no translation source); MM can't exclude an already-obtained OOT item from its own gossip pool
(only its own-game repeat-hint pool is protected). ~~Ganondorf's combined-hint phrasing variant isn't
mirrored~~ — fixed 2026-08-29, see below.

## Ganondorf hint variants + foreign item names in hints (2026-08-29)

**Why:** a player's Ganondorf hint showed an EMPTY textbox. `BuildGanondorfHint` (StaticHints.cpp)
picks the message by INDEX from live state — 1 or 2 while Master Sword is shuffled and unowned — but
the combo payload carried a single message, and `Hint::GetHintMessage` returns empty text for an
out-of-range index. The seed had Master Sword shuffled, so the player could never see a hint.

- `combo/rando/CrossHints.h` — new `itemAreaText` resolver (an OOT item's area wherever it landed, in
  either game), shared with the altar block's `rewardArea`. The Ganondorf hint now emits all three
  variants in native's `hintKeys` order (LA_ONLY / MS_ONLY / LA_AND_MS) when the sword is shuffled and
  isn't a starting item. `nullopt` (item in no check at all — starting item, or category not shuffled)
  means the hint is not emitted, so native fills that slot from its own placement instead: a static
  hint never names a location for an item that isn't in the pool.
- `soh/soh/OTRGlobals.cpp` — `SOH_DumpRandoHintData` exports `shuffleMasterSword`/`startingMasterSword`;
  `Combo_IsUsedHintTemplate` allows the two extra Ganondorf templates plus `RHT_YOUR_POCKET`.
- `soh/soh/Enhancements/randomizer/hint.cpp` — `GetHintMessage` falls back to the LAST message when a
  builder indexes past a MESSAGE hint's payload, so an old seed (or any short payload) shows the one
  variant it has instead of a blank box. It has to sit here, not in the apply walk: `LoadRandomizer`
  rebuilds every hint from the save's own `comboMessagesEn` array AFTER `SOH_ApplyComboHints` runs, so
  anything the walk padded is thrown away on a save load.
- `soh/soh/Enhancements/randomizer/hint.cpp` — `GetItemHintText` resolves `RG_COMBO_FOREIGN` through
  the foreign map. The sentinel's own hint key is `RHT_NONE`, which renders as the literal string
  "No Hint", so every item-naming hint pointing at a cross-placed check used to say "I will give you
  No Hint!" (Loach, HBA, Malon, Big Poes, Chickens, Biggoron, Frogs, OoT, Mask Shop). A lookup that
  races the blob push falls back to "something", never to the sentinel.
- `soh/soh/Enhancements/randomizer/hook_handlers.{h,cpp}` — `OOT_LookupForeignByCheck`, the same
  lookup keyed by check for callers with no save/location context.
- `combo/gui/ComboHintTracker.cpp` — shows a multi-message hint's last (most complete) variant.

Verified headlessly: regenerating the reported seed changes only the Ganondorf entry (1 -> 3 messages,
message 0 byte-identical); all 42 other OOT hints, the MM hints and both placement maps are unchanged,
because the new templates have no clarity variants and so draw nothing from the RNG.

**Known limitations (unchanged):** composed area names are English in all three languages, including
for OOT areas that do have translations (`areaText` wraps them in `EnglishOnly`); warp-song hints still
use native's OOT-only area resolution; ~~the 12 area-type NPC static hints (Sheik, boss keys, Dampé,
Greg, Saria, Mido, Fishing Pole) still say "an Isolated Place" for a cross-placed target~~ — fixed
2026-09-02, see "NPC item hints resolve cross-placed items" below.

**Settings-persistence fix (2026-07-16):** the silent file-select auto-reload
(`Combo_OnReloadRequest(NULL)`) was writing the pending seed's `gRando.*` CVars over the user's
configured settings, which then leaked into `comboship.json`. Fix, all in `combo/ComboShip.cpp`:
- OOT: snapshot the user's settings (`SOH_DumpRandoSettings`) before the seed's are restored for
  reproduction, then restore the snapshot right after `SOH_ApplyRandoPlacements`/hints — OOT only
  reads settings CVars at that prep step, never again during play.
- MM: `MM_RestoreRandoSettings(mmSettings)` no longer runs at reload time. The seed's MM settings are
  stashed (`g_PendingMMSettingsJson`) and applied in `Combo_OnOOTSaveInit`, immediately before
  `MM_InitRandoSaveFile` (the only place MM reads them), then the user's snapshot
  (`g_UserMMSettingsSnapshot`) is restored right after.
- An explicit dropped-file load (non-null path) is a deliberate seed switch: its settings are left in
  place instead of being restored back (`g_ComboReloadRestoreUserMM`).

**Settings-persistence review follow-up (2026-07-16):** `Combo_FinalizeGenerate` (a fresh in-game
generate, not a reload) now clears `g_PendingMMSettingsJson`/`g_UserMMSettingsSnapshot`/
`g_ComboReloadRestoreUserMM` — a stale pending-seed's MM settings were otherwise left to apply at the
next slot-bind over the freshly generated seed's placements. An explicit drop also applies its MM
settings to CVars immediately (not just at slot-bind), matching OOT's immediate baseline switch, so
quit-before-Start can't persist a mixed OOT=seed/MM=old-user `comboship.json`.

Known limitation (not fixed — see `randomizer_check_objects.cpp` `UpdateImGuiVisibility`, called from
`SohMenuRandomizer.cpp`): it reads ~67 `CVAR_RANDOMIZER_SETTING(...)` CVars directly rather than
`gRandoContext->GetOption()`. During a combo session the OOT Randomizer settings menu shows (and this
function reacts to) the user's live config, not the loaded seed's — opening that menu mid-session can
compute check-tracker visibility against the wrong option set. Rewriting ~67 vendored reads to go
through the rando context was judged too large/risky for this fix; left as a documented gap.

## Cross-hint playtest fixes: color, dump size, altar (2026-07-16)

**Why:** playtest of the cross-hints feature found 3 issues: hint text displayed with no color,
Debug seed-gen was slow due to a ~2MB hint-schema JSON dump per fill, and the altar hint showed a
literal `[[3]]`/`[[N]]` for any dungeon reward cross-placed into MM.

**Fix 1 (color lost):** `soh/soh/OTRGlobals.cpp`'s `Combo_CustomMessageToJson` exported hint text with
`MF_RAW`, which never runs `EncodeColors` — the native `colors` vector (never itself serialized) was
silently dropped, so the reconstructed `CustomMessage` on the combo side had no colors and rendered
plain. Switched to `MF_ENCODE`, which bakes colors into `%g`/`%w`-style escapes while the vector is
still attached and leaves `[[N]]`/`&`/`^`/`|sing|plur|` untouched, so combo's substitution and the
existing display path are unaffected.

**Fix 2 (perf, partial — safe wins only, per explicit scope):**
- `soh/soh/OTRGlobals.cpp`'s `SOH_DumpRandoHintData`: `hintTextTable` trimmed from all ~1646 `RHT_*`
  entries to `Combo_IsUsedHintTemplate`'s allowlist (the WotH/Foolish/CanBeFoundAt/Hoards/Ganondorf/
  junk/altar + option-driven end-clause templates `CrossHints.h` can actually emit). Checks/items
  dumps were NOT trimmed: an attempt to filter them to the seed's placed set (`checks[]`/`items[]`
  restricted via a caller-supplied filter) caused a reproducible crash in headless verification and
  was reverted — flagged as a follow-up, not shipped. Net effect: ~2.05MB -> ~1.53MB dump (seed 1).
- `combo/ComboShip.cpp`: `buildOotCheckAreas(sohHintDump)` was re-parsed twice (once for the pare-down
  call, once for the foreign-array enrichment after the fill loop) — now parsed once into
  `ootCheckAreasCache` and reused. `Combo_FinalizeGenerate`'s `ComboHintsPresentInJson`/
  `ComboHintsJsonFrom` both re-parsed the whole consolidated spoiler just to check/extract the
  `hints` field — merged into one `ComboHintsJsonFrom` that returns the parsed sub-object directly.
- `combo/rando/CrossHints.h`'s `NeedsRequirednessPareDown`: also skips the pare-down when
  `hintDistribution` is 0 ("Useless" preset — no WotH/Foolish category at all), not just when gossip
  stones are off; conservative for every other distribution (WotH/Foolish always nonzero there).

**Fix 3 (altar `[[N]]` literal):** native `CreateChildAltarHint`/`CreateAdultAltarHint`
(`3drando/hints.cpp`) resolve reward locations via `FindItemsAndMarkHinted`, which only searches
`ctx->allLocations` (OOT's own checks) — a reward cross-placed into MM comes back `RC_UNKNOWN_CHECK`
and is skipped, leaving `InsertNames` with fewer areas than template slots.
- `soh/soh/OTRGlobals.cpp`: `SOH_ApplyRandoPlacements` now skips its own
  `CreateChildAltarHint()`/`CreateAdultAltarHint()` calls when `sComboHintsPresent` (combo supplies
  the altar hint instead, via `SOH_ApplyComboHints`'s new `"__ALTAR_CHILD__"`/`"__ALTAR_ADULT__"`
  sentinels -> `RH_ALTAR_CHILD`/`RH_ALTAR_ADULT`, added as `HINT_TYPE_MESSAGE`); `CreateStaticHints()`
  (called at the end of `SOH_ApplyComboHints`) self-skips the already-enabled key, so native never
  overwrites combo's version. Back-compat (no combo hints payload) is unaffected — those two calls
  still run as before.
  `SOH_DumpRandoHintData`'s options now also resolve the exact end-clause template key + count for
  each option family (bridge/Ganon's-boss-key/Ganon's-soul/win-condition + door-of-time), mirroring
  `hint.cpp`'s `GetBridgeReqsText`/`GetGanonBossKeyText`/`GetGanonsSoulText`/`GetWinconText`/altar
  door-of-time branch exactly (same `Is()` checks) — the combo side gets a template NAME + count, not
  an enum ordinal to reinterpret, so there's no ordinal-drift risk if the enums change.
- `combo/rando/CrossHints.h`: composes both altar hints from `RHT_CHILD_ALTAR_STONES`/
  `RHT_ADULT_ALTAR_MEDALLIONS`, resolving each reward (`Kokiri's Emerald`/`Goron's Ruby`/
  `Zora's Sapphire`/5 medallions + Light Medallion) by scanning the FULL placement list (not the
  advancement-filtered candidate list — a reward's advancement stamp isn't guaranteed reliable) for
  an OOT-owned item of that name, then resolving its check's area via `ootChecks`/`mmLocationHints`
  regardless of which game holds the check. Appends the resolved end clauses (door-of-time for child;
  bridge+GBK+soul+wincon+text-end for adult), replicating `InsertNumber`'s `|singular|plural|`+`[[d]]`
  substitution. Only emitted when `totAltarHint` is on (matches native gating; off leaves the earlier
  "No Hint" fix's behavior untouched).
  **Known residual gap:** one dungeon-reward item occasionally isn't found in the placement list at
  all for a given seed (pre-existing fill/dump completeness gap, not something introduced by this
  composition) — degrades to "an unknown place" for that one slot rather than crashing or leaving a
  literal `[[N]]`; needs its own investigation, out of scope here.

**Verified:** all 4 targets (soh/2ship/ComboShip/comborando) build clean; headless
`comborando.exe --seed <n>` run repeatedly (multiple seeds, 3x each) with no crash; same seed run
twice produces byte-identical `hints` and placements (determinism preserved); consolidated spoiler's
`hints.oot[]` altar entries contain `%`-color codes and every `[[N]]` slot filled (no literal
placeholder) except the one known residual gap above.

## Native barren predicate: major-item signal (2026-07-16)

**Why:** Native (`fill.cpp CalculateBarren`) marks a region barren iff it has NO WotH item AND
NO major item (`Item::IsMajorItem`, `item.cpp`). ComboShip's cross-hint rollup had only a WotH
signal (`areaHasRequired`), so it over-marked barren: a region holding a major-but-not-required
item (e.g. a second progressive copy) was wrongly foolish.

**`soh/soh/OTRGlobals.cpp` (`SOH_DumpRandoStaticData`, COMBO_BUILD pool/fixed):** each `pool[]`
and `fixed[]` entry now also emits `"major": RetrieveItem(rg).IsMajorItem()` beside `advancement`.
`IsMajorItem` reads the live Context options, same as `IsAdvancement`, so it's valid during the dump.

**MM:** no `IsMajorItem` equivalent; `MM_DumpRandoStaticData` is unchanged and emits no `major`
flag. `ParseSpoilerPlacements` falls back to `major = advancement` when the flag is absent, so MM
placements treat every advancement item as major (conservative — never over-marks barren).

**`combo/rando/ComboPlaythrough.h`:** `CwPlacedItem` gains `major`; `ParseSpoilerPlacements` loads
`majorByName` from the dump (fallback to advancement) and stamps each placement.
**`combo/rando/CrossHints.h`:** a region enters the foolish pool only if it has no WotH item AND
no major item (`areaHasMajor`). Deliberately produces fewer barren regions than before (native parity).

**If future upstream touches `Item::IsMajorItem`:** re-check the dump flag and the barren derivation.

## OOT hearts as junk in the combo fill (2026-07-17)

**Why:** MM already dumps hearts as non-advancement (`BenPort.cpp` `isAdvancement` skips
`RITYPE_HEALTH`). OOT's `IsAdvancement()` marks Piece of Heart / Heart Container / Treasure-Game
Heart as advancement, bloating the OOT advancement pool the cross-fill must place reachably. Hearts
are never logic-required under glitchless, so treating them as junk shrinks dead-ends. Only caveat:
high `RSK_DAMAGE_MULTIPLIER` (8x/16x) — conservative, matches MM, never a softlock.

**`soh/soh/OTRGlobals.cpp` (`SOH_DumpRandoStaticData`):** a local `comboIsAdv(rg)` returns false for
`RG_PIECE_OF_HEART`/`RG_HEART_CONTAINER`/`RG_TREASURE_GAME_HEART`, else `IsAdvancement()`. Used at
every advancement emit site (pool, fixed, fallback, items). `item_list.cpp`/`IsAdvancement()` is NOT
touched, so native single-game SoH is unchanged.

## Honor OOT logic/accessibility settings in the combo fill (2026-07-17)

**Why:** The cross-fill ignored OOT's `RSK_LOGIC_RULES` and `RSK_ALL_LOCATIONS_REACHABLE` — it always
ran an all-reachable assumed fill. Native OOT relaxes: No Logic fast-fills everything; ALR-off places
with logic only until beatable. The combo fill now honors these **per-game**: OOT relaxes, MM always
stays all-reachable (MM reachability must never degrade).

**`soh/soh/OTRGlobals.cpp` (`SOH_DumpRandoStaticData`):** the dump gains an `"accessibility"` block
(`noLogic`, `allLocationsReachable`, `lockOverworldDoors`) read from the live
Context. Defaults (ALL_REACHABLE) if the prep throws.

**`combo/rando/CrossWorldRando.h`:** `enum class OotAccess { ALL_REACHABLE, BEATABLE_ONLY, NO_LOGIC }`
+ `OotAccessFromDump` (No Logic wins; else ALR-off => BEATABLE_ONLY). `CrossWorldCombinedFill` takes a
defaulted `OotAccess` param. Per mode:
- **ALL_REACHABLE:** unchanged; `toPlace = advItems` unreordered so a fixed seed is bit-identical.
- **NO_LOGIC:** assumed-fill only MM advancement; OOT advancement rides the junk fast-fill.
- **BEATABLE_ONLY:** assumed-fill the full set, but a single dead-ended OOT item is stranded to the
  junk fast-fill (MM dead-ends still retry the pass).
Validation classifies unreachable advancement by **item-game**: MM unreachable is always fatal/retry;
OOT unreachable is fatal only under ALL_REACHABLE, tolerated (logged) under relaxed modes. BEATABLE_ONLY
additionally requires the win still holds (`reachableFixpoint` now also returns the final `ootOwned`).

See "Gate MM on the OOT→MM portal region" below — the portal is no longer ungated, which is what makes
the MM-always-all-reachable rule above sound.

**`combo/rando/ComboPlaythrough.h`:** `MmOnlyMajoraGoal` — under NO_LOGIC the pare-down (WotH) gates
requiredness on MM only, since OOT may be structurally unbeatable from empty. Wired at both
`PareDownPlaythrough` call sites (`ComboShip.cpp`, `ComboRandoHeadless.cpp`).

**`combo/ComboRandoHeadless.cpp` (`--playthrough` verdict):** a No Logic seed that is OOT/Ganon
unbeatable but keeps MM fully reachable + Majora beatable is downgraded from FAIL to PASS (No Logic).

**Hearts:** see the preceding "OOT hearts as junk" section — shrinks the OOT advancement pool.

## Cross-game foreign-draw hardening: cache liveness, colour pinning, recipe validation (2026-07-26)

Review follow-ups on the foreign-item draw path (`combo/menu/ComboForeignDraw{OOT,MM}.h`,
`ComboItemDraw{ABI,OOT,MM}.h`, `ComboForeignAnim.h`, both `z_draw.c` exposures).

**1. Transient vs permanent resolution failures.** The per-check draw cache used to write a sticky
`ok=false` entry on *every* failure path, so a lookup that merely ran too early froze the sentinel
into that check for the whole save slot — and worst on `stateDependent` recipes, which re-resolve
every frame and therefore get thousands of chances to hit a transient failure. Two changes:
- The fill is now a separate function returning `Ok / Unknown / NotReady`, and the recipe is built
  into a **local** that is only copied into the cache after the attempt — a failure can never clobber
  a live cached recipe (this also fixed the animated branch silently dropping `stateDependent`).
  `NotReady` erases the entry and retries next frame; only `Unknown` negative-caches (that path is
  what keeps junk checks from making a cross-DLL call every frame).
- Producers can now say "not ready" over the ABI: `CW_DRAW_NOT_READY (-1)`. `OOT_GetItemDrawInfo`
  returns it while `OTRGlobals::Instance` / `gRandomizer` / `gRandoContext` are null (normal while OOT
  is dormant) instead of the old `0`.
- Both draw caches are additionally keyed on the foreign-map **generation** — MM already had
  `Rando::MiscBehavior::ComboRandoGen()`; OOT gained `OOT_ForeignMapGen()`, bumped by
  `SOH_LoadComboRando` and by the lazy rebuild inside `OOT_LookupForeign`. A negative entry recorded
  before the spoiler blob arrived is therefore discarded when the map is (re)built, without paying a
  per-frame retry for seeds that genuinely have no foreign checks.

**2. Colour pinning on every handler.** MM's scene `AnimatedMaterial` type-4 entries leave a
continuously-interpolated prim colour in the pipeline; a foreign recipe that only sets env inherits
it (playtest bug: an OOT key ring cycling colours in MM). The pin existed on two handlers only. It is
now a macro per consumer (`MM_FOREIGN_PIN_{OPA,XLU}` / `OOT_FOREIGN_PIN_{OPA,XLU}`) emitted
immediately after *every* `Gfx_SetupDL25_*` / `Gfx_SetupDL_25*` and before the handler's own colour
commands, including both streams of the ops interpreter (`CW_OP_SETUP_OPA` / `CW_OP_SETUP_XLU` each
re-pin, so an ops recipe opening on XLU — MM's `DrawDoubleDefense` — is covered).
`MM_DrawForeignMusicNote` is the one exception to "pin the setup's stream": its OOT original sets up
*Opa* state but submits on XLU, so the XLU pin is used.

**3/4. Recipe validation.** soh's `z_draw.c` mirror of `CwDrawKind` now carries explicit `= N` values
(MM's already did), so inserting a kind can't silently re-tag every OOT recipe. And
`CwMinDlistsForKind()` (in the ABI header) gives the lowest `dlists[]` slot each kind's handler
blind-indexes; both resolvers reject a shorter recipe as `Unknown` before caching it, so a handler
can never `gSPDisplayList(disp, NULL)`. `CW_DRAW_KIND_OPS` is exempt — the interpreter already
bounds-checks each `CW_OP_DLIST` index.

**5/6. Misc.** The OOT-host animated branch now copies `anim.stateDependent` (the MM mirror always
did). All four `*_GetItem{,Anim}DrawInfo` exports wrap their **entire** body in `try/catch(...)`:
`itemNameToEnum.find` / `GetItemIdFromDisplayName` construct `std::string`s and `CVarGetInteger`
runs before the fill, and an unwind across the C ABI into the other DLL is unrecoverable.

**Detail moved out of inline comments** (project rule: 1-2 line inline comments):
- *Draw bytecode (`CwDrawOp`)*: for funcs shaped as per-DL transforms/colours rather than one flat
  OPA/XLU submission (MM's `DrawClock`, `DrawOwlStatue`, `DrawTycoonWallet`). The producer folds its
  own live values into the ops; the consumer replays them against its own matrix stack and gbi.
  Anything needing GPU state beyond this (texture scrolls, skeletons) gets a dedicated `CwDrawKind`.
- *`matAnimPath`*: generalizes `xluSeg8TexScroll` for items whose animation lives in a
  `TextureAnimation` resource (MM's Moon's Tear). The consumer loads it from the owning game's RM
  (`ComboForeignTexAnim_Run`) and binds the animated segment before the DLs; the path is the owning
  game's own unrouted `"__OTR__..."` string. The skulltula token has *no* such resource — MM draws it
  with an inline `Gfx_TwoTexScrollEx` — hence the separate hardcoded flag.
- *Handler invariant (`ComboForeignDraw{MM,OOT}.h`)*: every DL that samples a segment is preceded by
  a bind of that segment **in the same stream**, so we never submit a DL against an unbound segment
  (the documented garbage-DL crash class). Scroll/matrix params are constant per func and taken
  verbatim from the owning game's source; only per-instance colours travel as data.
- *No namespace in `ComboForeignAnim.h`*: `OPEN_DISPS`/`CLOSE_DISPS` embed block-scope declarations of
  `FrameInterpolation_Record*Child`. A prior visible `extern "C"` declaration gives the block-scope
  redeclaration C linkage — but only at global scope; inside a namespace MSVC mangles it as C++ and
  the link fails (verified). Hence the `extern "C"` pre-declaration and `Cfa-`/`ComboForeignAnim_`
  name prefixes instead of a namespace.
- *Limb-DL routing*: limb DLs in a foreign loaded skeleton are `"__OTR__<path>"` string pointers
  (`SkeletonLimbFactory` stores `path.c_str()`). The host's GbiWrap resolves plain `"__OTR__"` strings
  at submission time against the *host's* RM (wrong game); `"__OTR__@<game>:"` strings instead go out
  as `G_DL_OTR_FILEPATH` commands the interpreter resolves against the named game's RM with scoped
  inner-reference resolution. `CfaRouteLimbDList` rewrites and interns them (the pointer is emitted
  into the display list and dereferenced later, so it must outlive the frame).
- *Texanim segment hygiene*: OOT re-establishes segments 8-D at the start of each frame's buffers
  (`Scene_Draw` -> scene draw config, `z_scene_table.c sDefaultDisplayList`), so contamination is
  bounded to commands *after* the draw in the current stream; re-pointing at an empty DL makes those
  see a no-op instead of our prim/env-colour DL.
- *MM `GetItem_GetDrawTableEntry` portability*: only self-contained funcs (plain
  `Gfx_SetupDL25 Opa/Xlu` + optional scale) are exposed as `KIND_SIMPLE`. Funcs needing extra MM
  runtime state that *can* be replayed get a `CwDrawKind` and the raw table row; the rest return 0 and
  the other game falls back to its sentinel. Remains ARE portable (their object-segment setup is
  vestigial under OTR extraction) — only the 0.02 scale must carry across.

## Foreign draws for the soh 9.3.0 rando items (2026-10-09)

soh 9.3.0 added four bespoke draw funcs (silver rupees, Scarecrow's Song, nut bag, stick bag) with no
row in `OOT_DescribeCustomDraw`, so MM drew their gid fallback (small key, white note, plain nut/stick).
`combo/menu/ComboItemDrawOOT.h` now describes all four; MM consumes them in `ComboForeignDrawMM.h`.

- **Progressive tiers:** the effective RG is now the resolved tier (`actual` from `GetGIEntry`), not
  only `drawItemId` of rando-table entries. Nut/stick capacity tiers are vanilla-table, so the old rule
  missed their bag draw. This mirrors native, which draws with the resolved tier's own draw func.
- **Nut bag** reuses `CW_DRAW_KIND_DEKU_NUTS` with `setupDlOpa` = 26 Opa; `MM_DrawForeignDekuNuts` now
  honours it (null for vanilla nuts, so they are unchanged).
- **Silver rupee, NewDrops on:** `COLOR_LAYERS` inner/outer rupee. `CwLayerPrim` emits lodFrac 0 where
  native uses 0x80; accepted.
- **Silver rupee, NewDrops off:** new `CW_DRAW_KIND_SILVER_RUPEE` plus an appended ABI field
  `segTexPath` (OOT's own unrouted texture path). It cannot go in `dlists[]` because the resolver
  routes every entry. `gRupeeSilverTex` exists in both archives, so seg 8 is bound under OOT's RM
  (same rule as `CfaBindSeg`, see resource-mgmt.md). Grayscale cosmetic travels in `primColorOpa`
  (alpha 0 = off). Both silver branches are `stateDependent` (CVars can flip mid-session).
- **Fallback warning:** an item with a custom draw func but no row logs one `SPDLOG_WARN` per RG, so
  the next upstream draw func shows up in the log instead of silently drawing the wrong model.

## Gate MM on the OOT→MM portal region (2026-07-26)

**Why:** the cross-fill never modeled the portal — every call site passed `portalCheckName=""`, so
`portalOpen` was unconditionally true and MM was reachable from sphere 0. The fixpoint then credited an
OOT item placed on an MM check back into `ootOwned` and re-queried OOT with it, "proving" the portal
reachable using an item obtainable only through the portal. Real softlocks (adult start, Door of Time
behind Song of Time, Song of Time behind the portal). `portalCheckName` can never work: `RR_MARKET_MASK_SHOP`
holds no real checks (`RC_MASK_SHOP_HINT` is an `OtherHint`, `RC_MK_MASK_SHOP_SIGN` a sign), and the
oracle only returns `allLocations` names. The portal must be modeled as **region** access.

**`soh/soh/OTRGlobals.cpp`:** `Combo_SOH_Rando_GetReachableChecks` stashes
`RegionTable(RR_MARKET_MASK_SHOP)->Child() || ->Adult()` into a file-static at the end of its existing
`ReachabilitySearch`; new export `Combo_SOH_Rando_GetPortalOpen()` returns it. **Contract:** call it
right after `GetReachableChecks` — it describes that owned-set. Piggybacking is deliberate; a second
traversal per fixpoint iteration would roughly double gen time. Any age, not child-only: the
age/time/key requirement is already in the entrance condition (`market.cpp`), so with vanilla entrances
it collapses to child-day on its own, and under interior entrance shuffle the mask-shop scene can sit
behind a different door.

**`combo/rando/CrossWorldRando.h`:** `OracleFns` gains a nullable `GetPortalOpen` (MM leaves it null).
`CrossWorldCombinedFill` drops `portalCheckName` and reads the gate off the OOT oracle **immediately
after** the OOT query in each fixpoint iteration, before any MM check is credited — that ordering is
what makes it sound. Latched (monotone) for the rest of the fixpoint. Retry/validation conditions are
unchanged: `mmAdvUnreachable > 0` is already fatal in every mode, so a closed portal fails the pass.

- **NO_LOGIC bypass:** the gate is skipped entirely (`portalGated == false`). An impossible seed is that
  mode's point.
- **Hard fail on missing export:** any non-NO_LOGIC mode with a null `GetPortalOpen` returns
  `success=false` naming the export. Silently degrading to ungated would reproduce exactly this bug, and
  stale-DLL mismatches are a known hazard here. Both entry points also refuse up front when the other
  oracle exports resolved but this one didn't: the launcher errors instead of taking its no-logic
  fallback (which would have generated an ungated seed), and headless hard-fails on required exports.

  The gate is bypassed for NO_LOGIC in `ComboPlaythrough.h` too (`portalGated` parameter), so the hint
  pare-down and the fill agree; otherwise a NO_LOGIC seed's `MmOnlyMajoraGoal` could never be met and
  every advancement item would be classified required, flattening WotH/Foolish hints.

**`combo/rando/ComboPlaythrough.h`:** the same latched gate in `RunPlaythrough` (sphere trace + the
full-inventory "ever reachable" pass) and in `PareDownPlaythrough`'s `winsWithout`, or the
`--playthrough` validator would keep certifying these seeds beatable. The reachability memo now caches
the portal bit next to the set (`ReachResult`): a memo hit runs no search, so reading the DLL's bit
afterwards would be stale.

**`soh/.../3drando/fill.cpp` (`ComboFillConfined`):** the Mask Shop Key is filled within
`ctx->allLocations` (OOT-only), which keeps it out of the cross-world pool. The `RSK_COMBO_FORCE_MASK_SHOP_KEY`
setting that used to force it onto a fixed early check is **deleted**: its target was
`RC_KF_BEHIND_MIDOS_RUPEE`, an `RCTYPE_FREESTANDING` location, so with Shuffle Freestanding off (the
default) it was absent from `allLocations` and the force silently degraded to `AssumedFill` — it had
likely never worked for child starts. Measured over 10 seeds on adult + song-only Door of Time +
songsanity, forcing changed the hard-failure rate not at all (1/10 either way); it only cut retry churn
~41%. Not worth a user-facing switch whose "off" position is strictly worse.

**Deliberately NOT done:** hand-enumerating the portal's prerequisites (Ocarina / Song of Time /
`RG_OPEN_CHEST` / stones) anywhere. That would re-encode `market.cpp` + `temple_of_time.cpp` in a second
place and go stale. They are *derived* per seed instead — see below.

### Portal-aware fill (2026-07-26, same change)

The gate alone left a cliff: `AssumedFill` assumes every not-yet-placed item is owned, so a prerequisite
could land late, `portalOpen` flip false, and **every** remaining MM check vanish at once — MM items
dead-end. ~1/10 hard failures on adult + song-only Door of Time + songsanity. Fixed in three parts.

**Mask Shop exclusions.** The scene never runs, so everything in `RR_MARKET_MASK_SHOP` is uncollectable.
`RC_MK_MASK_SHOP_SIGN` is **not registered** under `COMBO_BUILD` (`ShuffleSigns.cpp`), which leaves its
`locationTable` slot at `RC_UNKNOWN_CHECK` → `GenerateLocationPool` and the check tracker both skip it. An
exclusion set or a dump filter would have kept it visible in the tracker. `RSK_MASK_SHOP_HINT` is forced
off in `FinalizeSettings` — `RH_MASK_SHOP_HINT` is delivered inside that scene, so leaving it on silently
burns a hint. `RC_MASK_SHOP_HINT` is an `OtherHint`, never in `allLocations`; nothing to do.

**Derived prerequisite set (`CrossWorldCombinedFill`).** A **sufficient witness**, built forward from an
empty owned set, not a required set: remove-one minimization fails when routes are interchangeable (Song
of Time vs. an entrance-shuffle route — dropping either alone keeps the portal open, so neither looks
required and nothing gets constrained). Each round bisects the canonically-sorted OOT advancement pool for
the item that flips `GetPortalOpen`, adds it to the witness and drops everything after it: O(log n) queries
per witness item. RNG-free so it cannot shift the seeded stream.

The probe is `ootClosedFixpoint`, not a single query, and that detail is the whole correctness argument.
Only `ootForcedOwned` is owned outright; an OOT `fixed[]` item is credited **when its check is reachable**,
which is exactly what `reachableFixpoint` does in the real fill. Owning `fixed[]` items outright instead
looks self-consistent (the Tier-1 check agrees with the derivation) but is optimistic in the same direction
as the derivation, so nothing ever detects the disagreement with the real model — and on default settings
(`RSK_SHUFFLE_SONGS` = Song Locations) Song of Time is a `fixed[]` entry, so the witness would collapse to
`{Ocarina}`, Phase A0 would place the Ocarina in a child-only area that really needs Song of Time first,
Tier 1 would pass, and the seed would deadlock. Where the whole requirement set is `fixed[]`, the witness
would come out empty and Phase A0 would not run at all. Budget `kMaxDeriveQueries = 1500` (queries, not
probes — each probe is a fixpoint); over it, warn and fall through to the old unconstrained behaviour.

**Prerequisites placed first (Phase A0).** Before general placement — mixing them into the normal random
order would let one land at position ~400/460, keeping MM locked for most of the fill so MM receives
almost only junk (a silently bad seed, worse than the failure being fixed). Candidates come from
`ootClosedFixpoint`: an OOT-only fixpoint with the portal shut, nothing assumed beyond forced-owned items,
MM never queried. Each item is chosen **randomly** across that whole valid set — variety comes from the
choice, not the ordering. (A deterministic first-match put the key on the same check five attempts running
and burned the entire retry budget.)

**Same constraint on the soh side**, because that layer places some of the carriers itself:
`ComboFillPortalClosed` (`fill.cpp`, `COMBO_BUILD`) is an assumed-fill variant that assumes **nothing**
from the free pool — candidates are only what's reachable from starting inventory plus already-placed
items. `ComboFillConfined` routes the Mask Shop Key and `PlaceRestrictedSongs` through it,
unconditionally; items with no such check fall through to the normal `AssumedFill`, so it is never worse
than before, and it logs placed-vs-fell-through so the path can't silently become a no-op. The combo layer
cannot fix the key at all: it arrives as a `fixed[]` entry the cross-fill never re-fills or validates.

*Not* wired into `RandomizeDungeonRewards`: its End-of-Dungeon branch fills the 9 boss checks, none of
which are reachable from starting inventory with nothing placed, so every candidate set would be empty —
9 wasted `ReachabilitySearch` calls for no placements. The plan's "spiritual stones" case is Own
Dungeon/Vanilla anyway, which goes through `RandomizeOwnDungeon`/`PlaceVanillaItem`; when rewards are
shuffled Anywhere they land in the cross pool and the derivation picks them up like any other item.

**Failure policy.** Tier 1 — portal still shut after the prerequisites are placed: repick just those,
`kMaxPrereqTries = 4`. (Phase A0 runs before any general placement, so a repick resets `placements` to
`lockedPlacements` and costs nothing but the prerequisite choices.) Tier 2 — budget exhausted: fail the
pass into the retry loop, `kMaxPasses = 3` × `kFillAttempts = 2` (`CrossWorldRando.h:171-172`), down from
10 × 5 — the old ceiling is
what produced the 300-800 s waits, and 15 still covers the observed pre-fix tail (seeds seen succeeding on
attempt 4 and pass 10). Both are pass counts, never wall-clock: a time limit makes success
machine-dependent and breaks seed sharing. All three budgets are `constexpr` in `CrossWorldRando.h`;
`ComboShip.cpp` and `comborando` both read `kFillAttempts` from there, since headless seeds only reproduce
in-game ones while the two loops agree. Tier 3 — the derivation finds the portal unreachable even with
everything owned: **warn loudly and generate anyway**, since a prediction of structural impossibility was
already made once and proved wrong. Terminal failures now name the last pass cause instead of "assumed
fill failed".

## MM rando save always SAVETYPE_RANDO (2026-07-31)

A player reported Song of Time wiping all Stray Fairies and dungeon Small Keys. That wipe
(`z_sram_NES.c:687-691`) is correct *vanilla* MM behaviour; only the rando-only `AfterEndOfCycleSave`
hook (`Rando/MiscBehavior/OnCycleSave.cpp`) restores them, and `COND_HOOK` tests `IS_RANDO` **once, at
registration** (fired from `title_setup.c` on every MM entry). So a `SAVETYPE_VANILLA` MM save silently
disables it — plus every other `IS_RANDO` behaviour, and `BenJsonConversions.hpp` then omits the whole
`rando` block from the save.

ComboShip could reach that state two ways, both now closed:

- **Stale placement cache.** `g_PendingMMPlacements` was set only at generation / seed-reload and
  *cleared after the first file creation*, never repopulated. Creating a second save file (or erase +
  re-create) without re-generating fell through to a vanilla MM save, while `g_ConsolidatedJson` was
  *not* cleared — so the slot still looked like a valid seed (baked `combo.rando`, randomized OOT).
  Fixed by deleting the cache: `Combo_OnOOTSaveInit` re-derives MM's apply payload from the bound
  consolidated seed on every creation, via the new `ComboRando::ApplyPayloadFromConsolidated`
  (`combo/rando/CrossForeign.h`, extracted from the reconstruction `Combo_OnReloadRequest` already
  used). The `MM_InitSaveFile` vanilla fallback and that now-dead export are gone.
- **Silent catch.** `MM_InitRandoSaveFile`'s exception path marked the save `SAVETYPE_VANILLA`. It still
  rebuilds the playable baseline (the rando strips run before the apply, so a bare return would persist
  a soft-locked slot) but keeps `SAVETYPE_RANDO` and now returns nonzero; the launcher logs loudly. Same
  for the empty-placement early return.

Tripwire: `Combo_LoadMMSaveFile` logs an error whenever a loaded MM save isn't `SAVETYPE_RANDO`.
Already-broken saves are not repaired — re-create the file. The legacy population from before this was
caught is retired by the 0.3.0 container gate (see below).

### Residual key-loss gaps closed (2026-08-22)

The 2026-07-31 pass covered every *creation* path. A re-audit found four more ways the same symptom
(Song of Time eating Small Keys) still reached players.

**Loading never creates or persists.** `SaveManager_LoadSaveFile` used to build *and write* a fresh
`SAVETYPE_VANILLA` save whenever the container had no `mm` section — reachable from the read-only dormant
peek (`Combo_OnOOTSaveLoad` → `MM_LoadSaveForCombo`), which permanently poisoned the slot. That block is
gone. The function now returns a code (`0` ok, `-1` missing, `-2` unreadable, `-3` migrate, `-4` no
`newCycleSave`, `-5` parse throw), `Combo_LoadMMSaveFile` adds `-6` for a non-`SAVETYPE_RANDO` save, and
every failure parks `gSaveContext.fileNum` at `0xFF` and clears `saveType`. Both halves of that matter:
`0xFF` is the "no save" sentinel `Combo_MM_GiveDormantResolved`, `MM_MarkForeignObtained` and MMAnchor's
`PumpDormant` all test, so a stray write lands *nowhere* rather than persisting the previous slot's save
(or zeroed vanilla BSS) into the failed slot; and since `fileNum` is signed and `0xFF` still passes the
peek trackers' `>= 0` test, only the cleared `saveType` (→ `IS_RANDO` false) stops them from drawing the
previous slot's save as this one — `ItemTracker`'s peek gate was missing that `IS_RANDO` term and now has
it. The dormant peek only marks a slot resident when the load returned 0, so it is strictly read-only and
fail-closed: it never rebuilds, it just goes blank.
`SaveManager_SysFlashrom_WriteData`'s owl branch also used to emit an `owlSave`-only section when its
pre-read failed, which nothing could ever load again; under `COMBO_BUILD` it now seeds `newCycleSave` from
the owl snapshot (resuming a little late beats a dead slot).

**No rebuild, no repair, no blocked entry.** ComboShip never blocks MM entry *and* never repairs a save.
There is deliberately nothing between those two: a missing or unloadable `mm` section means either the
file was created with **no seed bound** — which `Combo_OnOOTSaveInit` already refuses loudly, writing no
`mm` section at all — or the file is damaged. In both cases the load logs an error, the fail-closed
sentinel above keeps stray writes and tracker draws off the slot, play proceeds, and the remedy is
re-creating the file. `title_setup.c` therefore just calls `Combo_LoadMMSaveFile` and ignores the code;
the return value's only consumers are that log and the dormant peek's success check.

**Legacy broken saves are retired by the `0.3.0` container gate, not by runtime repair.**
`LoadOrCreateContainer` backs up any container whose `comboRelease` differs in `major.minor` and starts
fresh, so the pre-0.3.0 population poisoned by the old load-side auto-create is invalidated wholesale —
there is no migration path for a save whose MM half was silently vanilla for an unknown stretch of play,
and inventing one at runtime would only mask the bug. `SaveManager_InitNewSaveForSlot` does stamp
`SAVETYPE_RANDO` before its write (it persists, and it is a combo-only function), so the legitimate
creation path can never leave a vanilla MM save in the container even transiently.

**Key-mirror safety net.** A small-key check left `shuffled == false` delivers through vanilla `Item_Give`
(`z_parameter.c:4228`), which bumps `inventory.dungeonKeys` but not `rando.foundDungeonKeys`; the cycle
restore then truncates keys down to the stale mirror. A `COND_ID_HOOK(OnItemGive, ITEM_KEY_SMALL, IS_RANDO)`
registered in `Rando::MiscBehavior::OnFileLoad()` (so it re-registers per `OnSaveLoad`, honoring the
`COND_*` re-sample invariant) raises the mirror to the inventory count. It gates on
`Map_IsInDungeonOrBossScene` because outside a dungeon `gSaveContext.mapIndex` is the overworld minimap
index, which aliases key indices. Idempotent, monotonic, and a no-op after a rando grant. The two paths
that could produce such a check are now loud rather than silent: `MM_InitRandoSaveFile` counts unknown
checks/items and substitutes junk for an unknown *item* (keeping the check shuffled, so its vanilla key can
never take the vanilla path), and `Spoiler/Apply.cpp` forces `shuffled = true` + `RI_JUNK` when an absent
check's vanilla item is `RITYPE_SMALL_KEY`. Small keys are always shuffled in MM rando, so that is a
provable anomaly — every other absent check keeps its legitimate vanilla revert.

**Skeleton Key self-heals.** `Rando::GiveItem`'s `RI_SKELETON_KEY` case gated the mirror write on the
*inventory* count, so it could not repair a desync. It now raises both counters independently to
`max(current, N)` from a shared table (`Rando::skeletonKeyCounts`) — never lowering either, healing `-1`
sentinels and drift in both directions. The headless oracle (`GiveItemForOracle`) had no
`RI_SKELETON_KEY` case at all, so key-gated regions stayed unreachable during fill; it now shares the same
table, and its four `RI_*_SMALL_KEY` cases normalize the mirror sentinel before bumping instead of a bare
`++`. Consequence: newly generated skeleton-key seeds may place differently now that fill reachability is
correct. Stored seeds re-apply saved placements and are unaffected.

**Three edits are deliberately un-guarded**, because each is behavior-neutral upstream rather than a
combo deviation: the `z_sram_NES.c:1279` moon-crash `memcpy` now targets `gSaveContext.save` like the
sibling read two lines up (`save` is `SaveContext`'s first member, so the bytes landed identically
before); `GiveItem.cpp`'s `RI_SKELETON_KEY` rewrite and the four `RI_*_SMALL_KEY` cases only ever raise
counters that vanilla MM rando already intended to be equal; and `Rando.h`'s `skeletonKeyCounts` table
plus `Rando::AddSmallKey()` are pure factoring of constants and arithmetic that already existed inline.

**Anchor.** See `anchor.md` — MM's `HandlePacket_UpdateTeamState` wholesale-replaced `saveInfo`/
`shipSaveInfo` (including `saveType` and the key counters), and the cycle-save broadcast could outrun the
restore hook. Hook execution order is *not* registration order (`RegisteredGameHooks<H>::functions` is an
`std::unordered_map`), so the fix defers the broadcast rather than ordering the hooks.

## Per-seed spoiler names + shop-only prices (2026-07-31)

**Spoilers no longer overwrite each other.** Generation wrote a single
`Randomizer/Last-Generated-Randomizer.json` (`ComboRando::PendingPath()`), so every new seed clobbered
the previous one. Replaced with `ComboRando::ComboSpoilerPath(fileHash, stem)` →
`Randomizer/Combo-23-48-56-60-85.json`, built from the same 5 hash-icon indexes SoH names its own
spoilers with (`spoiler_log.cpp`). The newest is remembered in `CVAR_GENERAL("ComboSpoiler")`, mirroring
SoH's `SpoilerLog` CVar, via new `SOH_Set/GetComboSpoilerPath` exports — the launcher has no CVar access
of its own. The file-select auto-reload reads that CVar instead of a fixed path.

Two traps this had to avoid:

- **CVars are main-thread only.** `libultraship`'s `ConsoleVariable` map is completely unlocked, and
  `Save()` iterates it while ImGui touches CVars every frame. `RunComboFill` runs on a worker thread, so
  it only *writes the file* (`WriteComboSpoiler`); `Combo_FinalizeGenerate` sets the CVar
  (`RememberComboSpoiler`). Same hazard the main-thread-only placement apply already documents.
- **The plandomizer export** wrote to the pending path; under per-seed naming that would overwrite the
  source seed with the edited copy, so it writes `Combo-Plando-<hash>.json` instead.

Nothing reads `Last-Generated-Randomizer.json` any more; an install with only that file has no
remembered seed until the next generate or drag-drop.

**`mm.prices` is now shops only.** It carried a price for ~every shuffled check (390 of 392 placements,
against 104 of 1246 on OOT's side). Root cause is upstream: `GeneratePools.cpp`'s tingle-shop guard is
`if (type == RCTYPE_TINGLE_SHOP && shuffle == NO) continue; else roll price;` — the `else` binds to the
whole compound condition, so it rolls for every check that got past the shuffle gates. With tingle
shuffle on, the `continue` is unreachable entirely.

Not fixed locally: `Ship_Random` is the fill's own stream, so dropping ~390 draws per generation would
shift every seed and break reproduction of existing spoilers. Filed as a 2Ship upstream bug. Instead
`MM_DumpRandoStaticData` emits only `RCTYPE_SHOP` / `RCTYPE_TINGLE_SHOP` into the spoiler while
`sMMComboCheckPrices` still captures the full set for the oracle. Safe because all 37 checks using
`CAN_AFFORD` are exactly those 25 + 12, and the only runtime readers of `.price` are the shop/tingle
actors (`EnGirlA`, `EnBal`, `EnIn`, `EnTab`).

**The spoiler's `playthrough` steps are plain strings.** They were objects
(`{check, game, item, foreign}`), which reads as noise for something a player scans. Now each sphere's
`steps` is a string array of `"[OOT] Check --> Item"`; cross-game placements aren't marked, since which
game owns an item isn't actionable. `RunPlaythrough` still emits the structured form — the headless
`--playthrough` validator's affordability canary needs `game`/`check`/`item`/`foreign`/`advancement` —
so the flattening happens in `ComboRando::PlaythroughLines`, applied only where the consolidated spoiler
is assembled. The validator builds its own `pt1` from its own `RunPlaythrough` call and never reads the
spoiler's section, so the two formats don't collide.

## Foreign traps fire on the finder, and use each game's curated trick names (2026-08-03)

**Why (effect):** a foreign trap did nothing to the player who found it. MM's `CheckQueue` foreign
branch showed "You found &lt;disguise&gt;!" and called `SendForeignCheck` — mailing the trap into the
other game's save — so the freeze never happened where it was collected. Native `RI_TRAP` by contrast
shows `GetTrapMessage()` and calls `OfferTrapItem()`.

**Why (names):** both games ship curated near-miss name tables — OOT's `trickNameTable`
(`soh/soh/Enhancements/randomizer/Traps.cpp`, trilingual) and MM's `fakeItemNames`
(`mm/2s2h/Rando/StaticData/Items.cpp`, English) — but the combo layer used neither. `MakeTrickName`
only doubled a letter, so a disguised trap read as "Ganon's Souul" instead of "Rauru's Medallion".
Note upstream MM's own fallback is broken (`fakeItemName` is still empty when the `else` runs, so it
indexes an empty string), which is why the curated table matters rather than the fallback.

**Trap identity** now rides in the seed. Both dumps already emitted a per-item `trap` flag
(`rg == RG_ICE_TRAP` / `id == RI_TRAP`) but only `AssignTrapDisguises` consumed it, to pick disguises.
It now also stamps `fm["trap"] = true` — **before** the no-candidate bail, so a trap that got no
disguise is still flagged — the emitter writes it into each `foreign[]` entry, and `ForeignItem` gained
`bool trap`. Absent in older saves → defaults false → previous behaviour, so this needs a regenerated
seed to take effect.

**Firing:** each game springs its **own** flavour, so an OOT Ice Trap found in MM becomes an MM trap
and an MM trap found in OOT becomes OOT's freeze. Porting trap implementations between engines would
be a lot of work for no player-visible gain.
- MM (`Rando/MiscBehavior/CheckQueue.cpp`): `GetTrapMessage()` + `OfferTrapItem()`, no cross-grant.
  Fires on every collection, matching native — a Song of Time cycle reset re-arms a native trap check,
  so a foreign one should re-arm too.
- OOT (`Enhancements/randomizer/hook_handlers.cpp` `OOT_DeliverForeign`): `FreezePlayer()` directly.
  **Not** `pendingIceTrapCount++` — that counter is consumed by `VB_SHORT_CIRCUIT_GIVE_ITEM_PROCESS`,
  which has already run by grant time, so incrementing it springs the trap on the player's **next**
  pickup and short-circuits that item's presentation instead.
- OOT text (`Messages/ItemMessages.cpp`): a foreign trap taunts with OOT's real ice-trap tables via a
  new `Rando::Traps::BuildIceTrapMessageNamed`, naming what it pretended to be. The stock
  `BuildIceTrapMessage` resolves the name from the draw entry, which for a foreign sentinel would read
  "Combo Foreign Item" — and a foreign disguise may be an item of the *other* game with no local
  `RandomizerGet` to resolve at all.

**Anchor teammates still get trapped.** The grant and the broadcast were bundled in one branch; only
the local cross-grant is skipped. `Anchor_BroadcastCrossItem` / `MMAnchor_BroadcastCrossItem` still
fire, and the receive path springs the trap on teammates (`Packets/GiveItem.cpp`). Verified with two
clients in OOT (2026-08-03): both froze once and the finder was not re-frozen, so the broadcast is not
echoed back to the sender. Note a teammate playing the *other* game still banks the trap and springs
it on switch — that is the item-routing model, not a bug in this change.

**Trick names:** both games expose their tables through small `COMBO_BUILD` accessors
(`Rando::Traps::GetTrickNamesEnglish`, `Rando::StaticData::GetTrickNames`), emitted as `trickNames`
beside the existing `advancement`/`trap` flags and parsed into `ForeignItemMeta`.
`AssignTrapDisguises` prefers a curated name and falls back to letter-doubling only where an item has
no entry. English only — OOT's table is trilingual but the foreign schema carries single strings, so
localisation would mean widening `fakeTrickName` everywhere it is consumed.

**Known nit:** the Similar fallback doubles punctuation (`Tingle''s Clock Town Map`). Upstream skips
spaces but not apostrophes. Kept as is so Similar seeds stay byte-identical.

**Ice Trap Names (2026-10-09):** OOT's `IceTrapNames` option (dump `accessibility.iceTrapNames`) now
names **every** foreign trap, including MM "Knockoff Item" traps shown in OOT. That is a deliberate
deviation: native MM has no such option. Identical = the disguise's real name; Similar = the behaviour
above; Misspelled (Vowel) / (Duplicate) mirror soh `text.cpp` (letters only); Revealed = the trap's own
name ("Ice Trap (OOT)" / "Knockoff Item (MM)") with the disguise model kept. Each disguised trap still
takes exactly one RNG draw for its name, so changing the option never moves models or placements.
Known, unchanged: combo's OOT pickup text names the trap by `fakeTrickName`, native by the real name.

## MM oracle: zeroed inventory read as "owns Ocarina" (2026-08-09)

`Combo_MM_Rando_Reset` (`mm/2s2h/BenPort.cpp`) resets the headless oracle save with a whole-struct
`memset(0)`. MM's `ITEM_OCARINA_OF_TIME` is item id **0** and `HAS_ITEM` is an equality compare
(`INV_CONTENT(item) == item`), so a zeroed slot reads as "ocarina owned" — every song became playable
from sphere 0 and the fill placed MM's ocarina arbitrarily late (player-reported unbeatable seed:
Snowhead at sphere 10, ocarina at sphere 23). A real fresh save inits `inventory.items` to
`ITEM_NONE` (0xFF, `z_sram_NES.c`). Masked whenever `RI_OCARINA` was a starting item (the default
kit); exposed by `gRando.StartingItems: []`, which shuffles the kit into the pool. The
`--playthrough` validator shares the same oracle, so it could not catch it.

Fix: after the memset, re-init `inventory.items` (48 slots, items + masks) to `ITEM_NONE`, plus a
one-time sweep asserting no inventory-slot item reads as owned on the empty context.

## Hints never target non-shuffled placements (issue #132, 2026-08-14)

**Why:** Native only hints locations that went through a shuffle fill (`ItemLocation::SetAsHintable`,
enforced at `hints.cpp` `FilterHintability`). The combined fill merges each dump's `fixed[]` (confined)
placements into the flat spoiler maps, and the cross-hint layer filtered only on `advancement` — so
gossip stones hinted own-dungeon keys, dungeon rewards, min-set Buy items, excluded checks and MM's
non-shuffled Boss Remains, and an area could turn "way of the hero" off its own confined boss key.

**`soh/soh/OTRGlobals.cpp` (`SOH_DumpRandoStaticData`):** each `fixed[]` entry now emits
`"hintable": GetItemLocation(rc)->IsHintable()` — captured here, right after `ComboFillConfined()`,
because the oracle's per-query `ItemReset()` wipes the flag long before the hint dump runs.
`SOH_DumpRandoHintData` additionally emits `"hintAccessibleChecks"`, mirroring `CreateStoneHints`'
two `SetHintAccesible` cases (Song from Impa with Zelda's letter unshuffled; ToT Master Sword).

**`soh/.../3drando/fill.cpp`:** the combo-only Mask Shop Key confinement now passes
`setLocationsAsHintable = true` — it's a genuinely shuffled item that native would place hintable.

**MM (`mm/2s2h/BenPort.cpp`):** the dump's `fixed[]` splits — confined pre-placements emit
`"hintable": true` (`PreplaceConfinedItems` sets `shuffled = true`), the ComboShip Boss Remains block
emits `false`. `MM_InitRandoSaveFile` also clears `shuffled` on every `RCTYPE_REMAINS` check when
`RO_SHUFFLE_BOSS_REMAINS` is off (the spoiler apply stamps `shuffled = true` on all payload checks),
restoring native state for MM's own stone draw, tracker, prices and the Saria hint. `randoItemId` is
untouched — remains delivery resolves from it, never from `shuffled`.

**Forced placements:** the fill spoiler now carries `startKnown` (forced checks, e.g. Link's Pocket
— skipped by the dump's `fixed[]`, owned at start); CrossHints folds them into the same set, matching
native's `RA_LINKS_POCKET` exclusion.

**`combo/rando/CrossHints.h`:** `nonHintable` (both dumps' `fixed[]`, `"oot:"/"mm:" + check`) stamps
`HintCandidate::hintable`. Candidates are kept either way — the Ganondorf/altar/always item lookups and
`areaHasMajor` still need the FULL view; only the stone-draw sites filter: Song/Overworld/Dungeon and
NamedItem/Random pools, MM's `gossipPool`, and always-hints (an excluded always-check is junk-filled
non-hintably). WotH now needs a `hintable && required` check in the area; the foolish universe and the
`areaHasMajor` signal stay unfiltered (native counts majors regardless of hintability). Start-known
checks are pre-inserted into `usedCheckKeys` after the always block, matching native's ordering.

**Absent flag = old DLL:** `hintable` defaults to true (previous behavior) and a dump with a non-empty
`fixed[]` carrying no `hintable` key logs one warning naming the DLLs to rebuild. Hint TEXT for a given
seed changes versus older builds (smaller pools -> different draws); placements are untouched and the
same-seed byte-identity protocol still holds.

**Known remaining gap (pre-existing):** native reserves its static-hint targets (`FindItemsAndMarkHinted`
— the Light Arrows check, altar-named rewards) before stone hints, so stones never re-hint them; the
combo distributor doesn't, and MM's cross `gossipPool` doesn't consult `usedCheckKeys` either — a stone
may duplicate a static hint's target. Duplication only, never a non-shuffled target.

## Container Matches Contents dresses foreign checks as the real item (issue #103, 2026-08-10)

Both foreign sentinels are hard-typed junk (`itemTable[RG_COMBO_FOREIGN]` = `ITEM_CATEGORY_JUNK`,
`RI_COMBO_FOREIGN` = `RITYPE_JUNK`), so every CMC surface — OOT chests + the Shuffle* containers, MM
chests/grass/pots/barrels/crates — rendered every cross-game item as junk.

**Seed schema:** `foreign[]` entries gain `category` — `CwCatName(p.item.cat)` stamped by the fill
(the per-item `category` both dumps already emit in `pool[]`), carried by `BuildForeignArray` /
`ForeignItem`. `CwCat::UNKNOWN` is omitted so consumers fall back to
`advancement ? major : junk` (also the rule for pre-category seeds and plando imports, which cannot
compute categories; the plando writer carries `category` over for unchanged rows like the disguise
fields). Traps always classify **major** — OOT-native parity (`RG_ICE_TRAP` is MAJOR; a junk-looking
container never gets opened, so the trap would never fire) — deliberately diverging from MM's native
`RI_TRAP` = LESSER. `advancement`/`trap` are now emitted only when true (loaders already default
false), and `checkArea` is no longer persisted: its only reader was `CrossHints.h::Generate`, which
now derives the area from its own `ootChecks` table (same `sohHintDump` source, same
empty-→checkName fallback, so hint text is unchanged).

**OOT consumption:** `OOT_GetForeignCategory(rc)` (`hook_handlers.cpp`, per-rc cache invalidated by
`g_ootForeignGen`); `GetFinalGIEntry` overrides `giEntry.getItemCategory` for the sentinel inside
the existing `COMBO_BUILD` block — the table entry stays junk. MM-only `mask`/`strayFairy` map to
MAJOR (no OOT textures). `Randomizer_AdjustItemCategory` early-returns for the sentinel so OOT's
Skeleton Key cannot junk a foreign MM small key. The skip-animation classification in
`RandomizerOnPlayerUpdateForRCQueueHandler` is intentionally untouched (animation gate ≠ container
art).

**MM consumption:** `Rando::GetItemTypeForCheck(itemId, checkId)` (`ConvertItem.cpp`) resolves the
sentinel via `MM_LookupForeign` (category → `RITYPE_*`, same rules) and otherwise returns the old
`Items[ConvertItem(...)].randoItemType`; the 8 CMC draw sites in `Rando/ActorBehavior/` now call it.

## Chest Size Matches Contents (OoTMM's, both games) (2026-11-22)

**Why:** OoTMM sizes chests by their contents; neither SoH (texture-only Containers Match Contents) nor 2ship
(Container Style Matches Contents) does, so a cross-game major item sat in whatever chest the check had. One CVar,
`gCombo.ChestSizeMatchesContents` (default off), drawn in both games' menus next to their texture option: OOT's
Enhancements menu (`SohMenuEnhancements.cpp`) and MM's Rando menu Live Options (`Rando/Menu.cpp`). It is independent of
the texture options and only applies to rando files.

- **Rule:** big for a major item or a boss key (MM also a mask), small for the rest. A cross-game item's category is
  the item's own: OOT reads the chest's `getItemEntry`, whose category `GetFinalGIEntry` already takes from
  `OOT_GetForeignCategory`; MM reads `Rando::GetItemTypeForCheck`, which resolves `RI_COMBO_FOREIGN` the same way. So a
  chest looks the same as it would if the item were in its own game, traps included (major, as for the textures).
- **OOT (`ovl_En_Box/z_en_box.c`):** `EnBox_ComboContentsSize` (1 big / 0 small / -1 own size) is applied after the
  type's own scale in `EnBox_UpdateTexture` (run every frame, so the toggle is live) and to the focus in
  `EnBox_Update`. Sizes are the game's own: 0.01 / 0.005. It keeps the chest's own size under Containers of Agony
  without the Stone, and in the treasure game's earlier rooms unless the game is shuffled (as the textures do).
- **MM (`Rando/ActorBehavior/EnBox.cpp`):** an `OnActorInit` hook resizes after `EnBox_Init` (0.01 / 0.0075), only for
  a shuffled check (found as `ShouldActorInit` does); a ShipInit on the CVar resizes the chests already loaded. An
  opened chest keeps the type latched in `home.rot.z` by the texture code.
- Chest collision follows the actor's scale in both games, and the open range and Link's animation don't depend on
  chest size, so a resized chest opens like a native one of that size.

## Mask Shop exclusion sub-options (#133/#134) (2026-08-15)

**Why:** the Happy Mask Shop scene is the OOT→MM portal, so two stock shuffles gate cross-world
routing: **Lock Overworld Doors** puts `RG_MASK_SHOP_KEY` in the pool, and **Interior Entrances** can
move the portal behind an arbitrary door. Two default-off opt-outs let players keep the portal
predictable: `RSK_EXCLUDE_MASK_SHOP_KEY` ("Exclude Mask Shop Key", CVar `ExcludeMaskShopKey`) and
`RSK_EXCLUDE_MASK_SHOP_ENTRANCE` ("Exclude Mask Shop", CVar `ExcludeMaskShopEntrance`). Both are
children of their parent setting, `defaultHidden` and revealed by the parent's callback.

**Touches** (all `soh/soh/Enhancements/randomizer/`, marked `// ComboShip: (#133)` / `(#134)`):

- `randomizerEnums/RandomizerSettingKey.h` — two keys before `RSK_MAX` (spoiler settings are
  name-keyed, so appending is safe).
- `soh/assets/custom/lang/en_US.json` — `exclude_mask_shop_key` / `exclude_mask_shop_entrance` name +
  description (upstream moved option text there; `option_descriptions.cpp` is gone).
- `settings.cpp` — option creation + parent Hide/Unhide callbacks (`RSK_LOCK_OVERWORLD_DOORS` gained
  its first callback), menu groups (`RSG_MENU_SECTION_AREA_ACCESS`, `RSG_MENU_SECTION_ENTRANCES`, plus
  legacy `RSG_OPEN`/`RSG_WORLD` for consistency), `FinalizeSettings` coupling, `RandomizeAllSettings`
  skip-list.
- `3drando/item_pool.cpp` — the `RG_MASK_SHOP_KEY` pool add is skipped when excluded.
- `3drando/starting_inventory.cpp` — `AddItemToInventory(RG_MASK_SHOP_KEY)` so logic/oracle own it
  from sphere 0; the market entrance condition collapses to child+day.
- `savefile.cpp` — the matching runtime grant in `Randomizer_InitSaveFile`.
- `entrance.cpp` — the mask-shop entrance is erased from the Interior pool.

**`RAND_INF_MASK_SHOP_KEY_OBTAINED` only, not `RAND_INF_MASK_SHOP_UNLOCKED`.** `LockOverworldDoors.cpp`
reads UNLOCKED for door state and KEY_OBTAINED for "have key". Granting only the latter keeps the door
visibly locked until the player opens it once, matching how a found key behaves, and shows the key in
the item tracker.

**Erase ordering.** The `std::erase_if` sits *after* the `SpecialInterior` append (the mask shop is in
the base Interior list, but this keeps the erase applying to the fully assembled pool) and *before* the
decoupled reverse push, so the reverse entrance is never pushed either and decoupled mode needs no
separate handling. Mixed pools are assembled later from these pools, so
they inherit the exclusion. `CreateEntranceOverrides` skips unshuffled entrances, so no override is
emitted and runtime keeps the identity mapping — no save/serialization change.

**Coupling.** `Context::FinalizeSettings` force-clears each child when its parent is off, so a spoiler
never claims an exclusion that had no effect; every consumer additionally `&&`s the parent.

**No `#ifdef COMBO_BUILD`.** The neighbouring `RSK_MASK_SHOP_HINT` ifdef guards a *forced* deviation.
These are default-off opt-ins that are coherent in vanilla SoH too, so they carry `// ComboShip:`
markers instead — which is what identifies combo lines during upstream merges.

**Portal gate unchanged.** Both options only relax constraints, and the gate is region-based
(`RR_MARKET_MASK_SHOP` reachability) — see "Gate MM on the OOT→MM portal region (2026-07-26)".

## Starting Game: OOT / MM / Random (#135) (2026-08-15)

**What:** `gCombo.Rando.StartingGame` (0 = OOT, 1 = MM, 2 = Random) picks which game a new file boots
into. An MM start spawns the player in South Clock Town — the same place the portal arrives at — via
the existing launcher handoff: `Combo_OnOOTSaveInit` sets the slot's lastGame to MM, and
`Combo_ResumeMMIfLastSavedThere` does the rest. Boot order is unchanged (OOT first, MM eager-booted).
The resolved value is written to the spoiler as top-level `startingGame` ("OOT"/"MM") and is
seed-bound; every read defaults to "OOT", so old spoilers, saves and plando files still load.

**Random is resolved per generation attempt** from `ComboHash("startingGame:" + masterSeed) & 1`.
ComboShip.cpp and ComboRandoHeadless.cpp each hold a copy of that derivation; the string must stay
byte-identical or headless seeds stop reproducing in-game ones.

**Forced settings.** `Context::FinalizeSettings` (`#ifdef COMBO_BUILD`, reading `gComboStartingGameMM`)
forces, when the resolved start is MM:

- `RSK_STARTING_AGE` → Child. The Clock Tower door lands the player outside the Happy Mask Shop, and a
  child there can always walk back in.
- `RSK_FOREST` Closed → Closed Deku (Closed Deku / Open untouched), so an itemless child who saved and
  quit in OOT can always leave the forest and reach the Market.
- `RSK_EXCLUDE_MASK_SHOP_KEY` ON when Lock Overworld Doors is on, and `RSK_EXCLUDE_MASK_SHOP_ENTRANCE`
  ON when interior shuffle is on — the portal's own key/door must not sit behind the portal.

Both force-branches are `else`-chained onto #134's force-clears, so parent-off still wins. As with
`RSK_WINCON`, the spoiler's `oot.settings` blob records the player's CVars, not the forced values; the
authoritative record is top-level `startingGame`.

**UI.** `SOH_RefreshComboStartingGameUI` greys out those three options with the tooltip "Starting Game
is Majora's Mask" — only under an *explicit* MM start. Under Random they stay editable and the force is
silent when MM rolls. `HandleStartingAgeUI` owns `RSK_STARTING_AGE` in both directions (it re-applies
the MM disable at its end), so the refresh can't undo its own unbeatable-config disable.

**Fill.** `CrossWorldCombinedFill` takes `GameId startingGame`; the whole reachability change is
`portalOpen = !portalGated || mmStart` in `reachableFixpoint`. MM's logic already roots at South Clock
Town unconditionally — today's fill just suppresses that root until the portal opens. The OOT side
still roots on OOT's own start-of-game regions; the transient "standing in the Market" state right
after the Clock Tower door is deliberately not modelled (an under-approximation, so sound).

The portal-prerequisite derivation and Phase A0 stay active under an MM start: there they are the
*re-entry* guarantee, not the entry one. Because `mmAdvUnreachable` no longer catches a closed portal
under an MM start, each pass additionally asserts `ootClosedFixpoint(placements, {}).portalOpen` — a
player who strays into OOT with nothing must always be able to walk back in. RNG-free, one portal-closed
fixpoint over the placements per pass, MM starts only. `ComboPlaythrough.h` mirrors the seed in
`RunPlaythrough`, `PareDownPlaythrough` and `everPortalOpen`.

**Fail policy.** Explicit MM that exhausts its attempts hard-fails, with an error naming the re-entry
requirement and telling the player to loosen the OOT access settings. Random silently pins the
remaining attempts to an OOT start after any failed attempt that resolved MM, and its last attempt
always resolves OOT — Random can never hard-fail on an MM start.

**Hints are unchanged (strict).** Recovery/witness items stay non-WotH under the strict counterfactual;
keeping the seed escapable is generation's job, not the hint layer's.

**Residual:** NO_LOGIC + MM start has no re-entry guarantee — that mode's point. No MM-side setter
exists (nothing in MM reads the value); add one when a consumer appears.

## Games: OoT only / MM only / Combo (OoTMM `games`, 2026-10-17)

Item #22 of the 2026-10-13 notes. Combo menu "Games" (`gCombo.Rando.Games`: 0 = both, 1 = Ocarina of Time only, 2 =
Majora's Mask only; `combo/rando/ComboGames.h`). Seed-bound: the spoiler (and so the slot's `combo.rando`) records
top-level `games` = `"ootmm"` / `"oot"` / `"mm"`; absent = `"ootmm"`, so every older seed and save is a combo seed.

**Generation.** A solo seed still goes through the combined fill over both games, so both saves exist and every
existing path (save creation, foreign data, trackers) is unchanged, but nothing crosses between the games:
- `CrossWorldCombinedFill(..., games)`: every item only takes a check of its own game (Phase A draws among the item's
  own game's reachable checks and treats a game with too few as a dead end; Phase B fast-fills each game's checks with
  that game's items, in order; the pools are already balanced per game). Both games are rooted at their own starts
  (`portalOpen` from the start), no cross-game teleport songs are applied in logic, and the portal prerequisites
  (Phase A0) and the MM-start re-entry assertion are skipped. Combo seeds take the old code paths unchanged.
- The launcher and `comborando` (`--games ootmm|oot|mm`): the starting game is the played game
  (`ComboGamesStartingGameCfg`), Shared Items are off (mask 0), the Triforce Hunt puts every piece in the played game
  up to 50 (`ComboGamesOotPieces` / `ComboGamesMmPieces`, mirrored by `settings.cpp`'s menu-side split), the pare-down
  goal is that game's boss (`OotOnlyGanonGoal`, `MmOnlyMajoraGoal`; skipped for No Logic + OoT only) and the hints
  only target the played game's checks (`CrossHints::Generate(..., games)`).

**Runtime.** `SOH_SetComboGames` / `MM_SetComboGames` (pushed at slot bind, after generation, on reload) set each DLL's
copy; `Combo_GamesSolo()`:
- OOT: entering the Happy Mask Shop no longer switches to MM (`OTRGlobals.cpp` OnSceneInit); the Song of Soaring's
  owl chooser refuses like a no-warp room (`ComboOwlWarp.cpp`).
- MM: the Clock Tower's South Clock Town door no longer switches to OOT (`BenPort.cpp` OnSceneInit); OOT warp songs
  refuse like a room that forbids soaring (`WarpSongs.cpp`).
- Both: `Combo_RequestCrossSwitch` refuses (covers Cross-Games Farore's Wind and the console commands).
- `Combo_OnFinalBossDefeated` completes the run on the played game's final boss alone (`ComboBossesComplete`), so its
  own ending plays.

**Menu.** Starting Game and Shared Items are greyed out for a solo seed; Majora's Mask only greys out the same OOT
options an MM start does (`SOH_RefreshComboStartingGameUI`, `HandleStartingAgeUI`).

**Not changed:** the headless `--playthrough` and the sphere playthrough still apply cross-game teleports (a solo seed
is beatable without them, and both games are filled from their own starts); the other game's settings still shape its
own (unplayed) pool.

**Tested (Linux build, 2026-10-18):** headless, 4 OoT-only and 4 MM-only seeds beat with no item of either game in the
other's checks and the starting game forced; an MM-only Triforce Hunt puts all 30 pieces in MM; `--playthrough` beats
both solo spoilers; combo seeds are unchanged. In game, an MM-only file starts in MM and the Clock Tower door stays in
MM; an OoT-only file's Mask Shop stays in OOT; each solo file's own final boss completes the run.

## Combo-owned unified Hint Tracker (#164) (2026-08-20)

**Why:** the Hint Tracker arrived in the 2026-07-13 soh merge as vendored OOT-only code, reachable
only from the OOT per-game tab. It is a poor fit for combo seeds even for OOT alone: combo injects
every hint as a pre-rendered MESSAGE hint (`SOH_ApplyComboHints`), so native's Journal view,
WotH/Foolish coloring and found-tracking are all dead. MM had no hint tracker at all. Replaced by a
combo-owned window under Settings, directly below Check Tracker, covering both games.

**No generator changes.** The tracker reads the seed's existing `hints` slice
(`combo/rando/CrossHints.h`): `hints.oot[] {checkName, type, messages[{en,de,fr}]}` and
`hints.mm {gossipPool[{weight,text}], itemLocations{item -> text}}`.

**New files (no merge risk):** `combo/gui/ComboHintTracker.h`/`.cpp` — the `"Hint Tracker##Combo"`
GuiWindow (the `##` tail keeps a distinct Gui-map/ImGui identity from OOT's native `"Hint Tracker"`)
plus the Settings panel. It draws only from plain strings the launcher pushes — no ResourceManager or
game-DLL dependency — so it renders under either foreground game with none of the dormant-draw
machinery the icon trackers need. `ComboTracker::ForegroundPaused` was de-`static`ed out of
`ComboTrackerSwap.cpp` so the window's OnlyPaused option reuses the same fail-open pause probe.

**Read-state store.** `.combosav` gains `combo.hintsRead`:

    "hintsRead": {
      "oot":      ["__GANONDORF__", "__STONE__3", ...],   // combo checkName keys
      "mmPool":   [0, 4, 7],                              // hints.mm.gossipPool indices
      "mmNative": [{ "check": "...", "text": "..." }],     // MM's own stone hints
      "mmNpc":    ["Great Fairy Sword", ...]              // hints.mm.itemLocations keys
    }

Absent means empty. Every bucket is set-semantics (insert-if-absent), so a hook that fires repeatedly
per textbox is free, and `FlushContainer` only runs on an actual insert. `mmNative` dedupes on `check`
alone (first write wins): a trap check's disguise name re-rolls per scene init, so comparing the whole
`{check, text}` object would append a fresh entry — and flush the container — on every talk.
`Combo_OnOOTSaveInit` erases `combo.hintsRead` unconditionally, not only on the rebake path: a slot
whose container survived a delete path arrives with no pending seed, and the new file must not inherit
the old one's read marks. `EraseComboContainer` pushes an empty slot -1 payload so a deleted slot's
hints stop showing on the file-select screen. MM-native stone hints have no stable upfront list (they
are composed at talk time from live save state), so they appear only as a "revealed" group built from
`mmNative`.

**Three new ABI points:**
- `soh.dll` `SOH_SetComboHintRevealCb(void (*)(int fileNum, const char* comboKey))` — OOT's
  `OnRandoHintRevealed` subscriber (registered once from `SOH_LoadComboRando`) maps the
  `RandomizerHint` back to the combo `checkName` it was applied from and reports it. Non-combo hints
  (native static hints, warp songs) and disabled hints are dropped.
- `2ship.dll` `MM_SetComboHintRevealCb(void (*)(int fileNum, int kind, int poolIndex, const char* key,
  const char* text))` — kind 0 = cross `gossipPool` pick (by index, from a new report-only out-param on
  `EnGs.cpp GetRandomCheck`), 1 = native MM stone hint (key = combo-spoiler check name, plain text),
  2 = NPC `itemLocations` hint (key = item friendly name, reported where
  `Rando.cpp GetItemLocationHintName`'s COMBO_BUILD branch resolves). `SECOND_GS_MESSAGE` reports only
  in the paid-and-shown branch. `DmStk.cpp`'s Skull Kid taunt now resolves the Oath-to-Order location
  inside the branch that actually has a `{{location}}` placeholder — resolving it for the taunt marked
  the hint read without the player ever seeing it. The out-param changes no draw logic and consumes no RNG, so the stone
  draw stays byte-identical.
- `comboui.dll` `ComboUI_SetHintTrackerData(int slot, const char* hintsJson, const char* readStateJson)`
  — pushed at `Combo_OnOOTSaveInit` (after bake) and `Combo_OnOOTSaveLoad`, and re-pushed after every
  reveal that actually inserted. Push-only; there is no comboui -> launcher direction, so manual
  mark-read from the UI is a later phase. comboui copies both strings under a small mutex (the launcher
  reuses its buffers and the reveal path runs on the reporting game's thread) and re-parses lazily on
  the draw thread via a dirty flag; corrupt JSON degrades to "no seed loaded".

**Shared hint resolver.** `SOH_ApplyComboHints`' resolution loop was extracted into
`Combo_WalkComboHints(hints, isTaken, emit, ...)`, used by two callers. Apply runs it with `isTaken =
ctx->GetHint(rh)->IsEnabled()` and records `RandomizerHint -> checkName` as it goes; the lazy replay
(`Combo_EnsureHintKeyMap`) runs it with a claimed-set predicate over the pushed blob's hints slice.
**The replay is the path that actually serves every real flow**: it is keyed on `OOT_ForeignMapGen()`,
and `SOH_LoadComboRando` bumps that generation unconditionally after apply, so the first reveal of a
session always rebuilds from the blob. Apply-side recording is only a narrow safety net for a process
where the blob was never pushed. That makes the two walks staying one function load-bearing, not
belt-and-braces: the sentinel (`__STONE__n`/`__TRIAL__…`/`__JUNK__n`) to physical-stone mapping
depends on the claiming order. Both callers build into a local map and commit (map + generation stamp)
only past a successful walk, so a throw logs and retries at the next reveal instead of latching an
empty map. Worst case a wrong entry is marked read.

**Native OOT Hint Tracker suppressed.** `"Hint Tracker"` is gone from the OOT per-game tab's rando
allow-list (only Entrance Tracker remains), and `ComboUI_Register` forces
`gOpenWindows.HintTracker`/`…Settings` to 0 and `Hide()`s both windows via the Gui map — a config that
persisted `HintTracker=1` would otherwise keep showing a window with no reachable settings and no
combo hint content. This closes the `docs/merges/2026-07-13.md` follow-up for that window pair.

**New CVars:** `gCombo.HintTracker.{Enabled, WindowType, OnlyPaused, ShowUnrevealed, ShowJunk,
HideRead}`. Unread entries render as `???` unless ShowUnrevealed; the search box only matches text the
player is allowed to see.

**Residuals:** MM's plain-text recomposition for a native stone hint may diverge cosmetically from the
formatted in-game string (colors/line breaks are stripped); MM-native NPC hints outside the combo
`itemLocations` path are not reported; there is no manual mark-read.

## Randomize cosmetics on combo generation + cross-game sync (#169) (2026-08-21)

**Why:** both games offer "randomize all cosmetics when a randomizer seed is generated"
(`gCosmetics.RandomizeCosmeticsGenModes` = On Rando Gen Only; MM's `gCosmetics.RandomizeOnSeedGen`),
but combo owns generation and never reaches either game's vanilla fire site, so neither hook ran. The
same gap silently disabled both Audio Editors' "randomize all on rando gen" — they consume the same
two hooks, and they are the only other consumers, so firing the hooks fixes them too.

**Vendored deltas (all inside existing combo-only functions):**

- `soh/soh/OTRGlobals.cpp` — `SOH_ApplyRandoPlacements` now calls `ctx->SetSeed(sComboRandoSeed)` when
  the launcher supplied a seed. Combo bypasses `Playthrough_Init`/spoiler-load, the only vanilla
  `SetSeed` sites, so the ctx seed sat at 0 and every seed-derived feature degenerated: save
  `finalSeed` was always 0, Anchor's roster seed-mismatch check compared 0 to 0, and the in-game
  seeded derivations (EnemyRandomizer, ExtraTraps, MirroredWorld, Audio) were not per-seed at all.
  Both the fresh-gen and the reload path call `SOH_SetComboRandoSeed(masterSeed)` before the apply, so
  generator and reloader agree; the u64→u32 truncation is consistent across clients.
- `soh/soh/OTRGlobals.cpp` — new export `SOH_FireGenerationCompleteHooks`, an RM-scoped
  `ExecuteHooks<OnGenerationCompletion>()` (same `CrossRMRegistry::Get("oot")` pattern as
  `SOH_MenuApplyCVarChange`; the cosmetic consumers patch OOT gfx). Vanilla fires this from the rando
  worker thread — we fire from the main thread, which is strictly safer. The `ExecuteHooks` call is
  wrapped in `try`/`catch(...)` with `SPDLOG_ERROR`, like the MM side: subscribers reach `std::map::at`
  and allocate, and a throw must not unwind across the C ABI into `ComboShip.exe`.
- `soh/soh/Enhancements/cosmetics/CosmeticsEditor.cpp` and `soh/soh/Enhancements/audio/AudioEditor.cpp` —
  both seeded branches (`RandomizeColor`, `RandomizeGroup`) fold in the `Rando::Context` seed in one
  strictly degenerate case: `!IS_RANDO && fileCreatedAt == 0`. Vanilla seeds from
  `IS_RANDO ? GetSeed() : fileCreatedAt`, but combo fires the gen roll at file select where `IS_RANDO`
  is false and no file is loaded, so both terms are 0 and every seed would get the *same* palette and
  the *same* audio shuffle. With the `SetSeed` above in place the rolls are genuinely seed-derived and
  reproduce identically on the generator and on every recipient. Vanilla is bit-for-bit unchanged in
  every other case (any real save has a nonzero `fileCreatedAt`).
- `mm/2s2h/BenPort.cpp` — `MM_InitRandoSaveFile` now fires `ExecuteHooks<OnRandoSeedGeneration>()`,
  mirroring `OnFileCreate.cpp`'s tail (that function re-implements `OnFileCreate`'s body and had omitted
  only this line). Deliberately placed *after* the placement `try`/`catch` and inside its own
  `try`/`catch`: a throwing cosmetic/audio subscriber must not send the catch path off to rebuild the
  slot as a placement-less vanilla save. `MM_InitRandoSaveFile` intentionally re-implements
  `OnFileCreate`'s tail rather than calling it, so it must be re-audited whenever upstream changes
  `OnFileCreate`; a shared-helper refactor was considered and declined precisely because the hook fire
  has to sit outside the try/catch.
- `mm/2s2h/Enhancements/Audio/AudioEditor.cpp` — `ReplayCurrentBGM` early-returns on
  `NA_BGM_DISABLED`. MM's audio randomize-on-gen subscriber now runs while MM is dormant (combo fires
  the hook during OOT's save init), where the active seq id is `0xFFFF`; the queued
  `SEQCMD_PLAY_SEQUENCE` would index `gSequenceMap[0xFFFF]` and crash on MM's first frame after a
  portal. Replaying a disabled BGM is meaningless in vanilla too, so the guard is behavior-neutral there.

**Where combo fires them.** OOT: end of `Combo_FinalizeGenerate`, after `SOH_ApplyComboHints` and
before the pending-settings bookkeeping. Also on the seed-**reload** path (`Combo_OnReloadRequest`,
after the placement apply + seed hash): a client that merely loads a shared seed never runs
`Combo_FinalizeGenerate`, so without this its OOT colors would never roll at all. Since the roll is
seed-derived, the recipient reproduces the generator's colors exactly. MM: inside
`MM_InitRandoSaveFile`, i.e. per rando save-file creation (fresh or reloaded seed) — exactly vanilla
MM's semantics.

**Once per seed, per machine.** The reload path runs on *every* boot (silent auto-load re-applies the
remembered seed), so an unconditional fire there would re-roll on each launch and wipe cosmetic/audio
edits the user made by hand. A persisted latch CVar (`gCombo.Rando.GenRollSeed`, a comma-separated list
of master seeds as hex strings — the int CVar store is 32-bit) makes the roll happen once per seed:
`ComboUI_ClaimGenRollSeed` returns 1 (and appends the seed) only when the seed is not already in the
list, and `Combo_FireGenRollHooksOnce` fires on that. The list keeps the **last 8** seeds, not one slot:
with a single slot, playing seed A, then B, then A again would re-roll A over the user's manual edits.
Beyond 8 the oldest entry is pruned, so a very long rotation can cost one extra roll — the failure mode
is a re-roll, never a lost seed. A claim also only happens when a subscriber is actually **enabled** to
roll (OOT cosmetics mode == `RANDOMIZE_ON_RANDO_GEN_ONLY`, or `gAudioEditor.RandomizeAudioGenModes` ==
the same); otherwise the default config's every-boot auto-load would silently burn each seed and turning
the options on mid-seed would do nothing. A fresh generation passes `force=true`: it claims the seed
(so subsequent loads leave manual edits alone) but fires regardless, which is vanilla's unconditional
gen-only semantics. The fire is deliberately **not** coupled to the cosmetics sync gate — each hook
subscriber gates on its own CVars, and a recipient who wants audio randomization but not cosmetic sync
must still get its roll. `Combo_OnOOTSaveInit` calls the same helper just before the sync when the sync
gate passes, which is what makes enabling the options plus sync mid-seed roll and sync fresh colors on
the next file creation.

**Sync Randomized Cosmetics** (`gCombo.Rando.SyncCosmetics`, default off, combo settings panel).
`combo/gui/ComboCosmeticsSync.cpp` copies OOT's colors onto MM's semantically-shared elements after
`MM_InitRandoSaveFile` returns 0 — MM has just rolled its own, so this overwrites it. OOT is the source
of truth because its roll is seed-derived and MM's is not. It lives in comboui (not the launcher exe)
because comboui already links libultraship, so the CVar API is called directly instead of through a
hand-cast `Combo_ResolveSym` shim; the launcher drives it through three exports,
`ComboUI_SyncRandomizedCosmetics`, `ComboUI_CosmeticsSyncGateEnabled` (one predicate, so the gate's CVar
reads are never duplicated) and `ComboUI_ClaimGenRollSeed` (the latch above). The CVar store is one
shared instance across the exe and every DLL (shared `libultraship.dll`), so this is plain CVar
reads/writes with no IPC. MM's `MM_MenuApplyCVarChange` comes from `ComboMenuModel`'s cached resolver,
which retries until `2ship.dll` is loaded.

- **Gate:** sync on AND OOT mode == `RANDOMIZE_ON_RANDO_GEN_ONLY` AND MM's `RandomizeOnSeedGen` == 1.
  The File-Load modes deliberately don't count — they re-roll OOT *after* the sync and would drift the
  games apart again. The UI note says so.
- **Keys:** OOT `gCosmetics.<Id>.{Value,Changed,Locked,Rainbow}` vs MM `gCosmetic.<Id>.{Color,Changed,
  Locked,Rainbow}`. The singular MM prefix is what keeps the two games' cosmetic keys from colliding —
  do not "fix" it.
- **Per-pair gate:** copy only when OOT `.Changed`==1 && MM `.Changed`==1 && MM `.Locked`==0. That covers
  OOT's *advanced* rows (not randomized unless AdvancedMode, so they simply don't fire and MM keeps its
  own color), MM's suppressed options (custom model override → randomize skipped → `Changed` stays 0),
  and MM rows the user locked. A **locked OOT** row is deliberately still copied: it is a color the user
  pinned, and sync's job is to make MM match it.
- **Copy:** OOT RGB via `CVarGetColor24` with alpha 255 — every mapped MM option is `supportsAlpha=false`
  and MM's draw path takes alpha from the caller, never from the CVar — plus `.Changed`=1, `.Rainbow`=0,
  then `MM_MenuApplyCVarChange` on each written key, mirroring MM's own `CosmeticEditorRefreshElement`.
  A **rainbow** OOT source has no fixed color to copy, so MM gets `.Rainbow`=1 instead and both keep
  cycling (reachable when the user turned rainbow on for an *advanced* row, which the gen roll then never
  overwrites).
- **Drift tripwire:** each pair carries an `ootAdvanced` flag. When a non-advanced pair copies nothing
  and its OOT row has neither `.Changed` nor `.Locked` (read with a `-1` sentinel), the id no longer
  exists upstream — logged as a warning naming the pair. The warnings only fire when the run copied at
  least one *other* pair: an upstream rename kills one mapping while the rest still copy, whereas an OOT
  "Reset All" or a run where no roll happened kills all 16 non-advanced pairs and must stay silent.
  Cheap, non-fatal, and the only signal we get that an upstream rename has silently broken a mapping.

**Residuals:**

- OOT's *advanced* rows are not rolled for default users, so their MM counterparts keep their own random
  color. That includes the three arrow **Secondary** colors — a default user can get two-tone arrow
  mismatches (OOT rolls the primaries only; MM's secondaries keep their independent roll). The spin
  attack pairs are unaffected: OOT derives its advanced Primaries from the non-advanced Secondary roll.
- Link's tunic is mapped Kokiri → all four MM forms on purpose. OOT's Goron/Zora tunic rolls are
  equipment colors with no MM equivalent and are intentionally not mirrored.
- `ctx->SetSeed` means OOT saves created from this version on persist a real `finalSeed`, while saves
  made before it carry 0. Per project policy save compatibility across versions is not required, so
  `COMBO_RELEASE_VERSION` is unchanged; the practical effect is that a pre-existing save and a new one
  disagree on seeded features and can report an Anchor seed mismatch against each other.
- The fire is the whole `OnGenerationCompletion` hook, so it also rolls OOT's Audio Editor "randomize
  all on rando gen" (the hook's only other subscriber). That is intended — the same combo gap had
  silently disabled it too.
- The sync itself only ever runs from `Combo_OnOOTSaveInit`, so a seed loaded but never started keeps
  MM's own colors until a slot is created.
- A hand-edited seed file with no `masterSeed` key falls back to 0 consistently on every path (latch,
  `SOH_SetComboRandoSeed`, the rolls), so all such seeds share one palette and one audio shuffle — the
  pre-existing behavior of `SOH_SetComboRandoSeed(0)`, not a new deviation.

## NPC item hints resolve cross-placed items (2026-09-02)

**Why:** a player's Greg hint (Treasure Chest Shop owner) said the rupee was "somewhere in an Isolated
Place"; Greg was in a Snowhead Temple pot. Native `CreateStaticHintFromData` (hints.cpp) resolves each
static hint's target item through `FindItemsAndMarkHinted`, which searches only `ctx->allLocations`
(OOT's own checks). An item cross-placed into MM comes back `RC_UNKNOWN_CHECK`, whose empty area set
is stored as `RA_NONE`, and `StaticData::areaNames[RA_NONE]` is `RHT_ISOLATED_PLACE`. The same path
covered every area-type NPC hint with a target item: Sheik's Light Arrows, the six boss-door hints,
Dampé's diary (hookshot), Greg, Saria (magic meter), Mido (Kokiri Sword) and the fishing pond owner.

- `combo/rando/CrossHints.h` — new block after the Ganondorf hint composes those 12 hints from the
  two-game placement list via the existing `itemAreaText` (Link's Pocket -> `RHT_YOUR_POCKET` for the
  rows native flags `yourPocket`). Each is emitted as `"__STATIC__<RandomizerHint>"` with `type:
  "static"`, one message per native `hintKeys` entry (Saria gets talk + song). The hinted check is
  reserved in `usedCheckKeys`, mirroring native's `SetHintAccesible` (static hints are created before
  stone/always hints natively, so stones never re-target them). An item in no check at all (starting
  item, category not shuffled) is skipped and native fills the slot as before. These templates have no
  clarity variants, so the block draws nothing from the RNG — existing seeds regenerate with identical
  stone picks.
- `soh/soh/OTRGlobals.cpp` — `SOH_DumpRandoHintData` exports the seven NPC hint options
  (`sheikLaHint`, `bossKeyHint`, `dampesDiaryHint`, `gregHint`, `sariaHint`, `midoHint`,
  `fishingPoleHint`); `Combo_IsUsedHintTemplate` allows the eight templates; `Combo_WalkComboHints`
  maps the sentinel back to its `RandomizerHint` (checked BEFORE the generic `__` branch, which would
  otherwise burn a gossip-stone slot on it). Native `CreateStaticHints()` then self-skips the enabled
  key.
- `soh/soh/Enhancements/randomizer/hint.cpp` — `GetHintMessage` re-stamps a MESSAGE-type Saria hint's
  slot 1 as `TEXTBOX_TYPE_BLUE` (native's `RHT_SARIA_SONG_HINT` box type; the payload and the save
  carry text only). Placed in the reader, not the apply walk, for the same reason as the last-message
  fallback above it: `LoadRandomizer` rebuilds hints from the save arrays after the walk.
- `combo/gui/ComboHintTracker.cpp` — new "NPC Item Hints" group, labelled by speaker.

**Behavior change for OOT-placed targets too:** these hints are now composed by combo for every seed
with the option on, not only cross-placed ones, so their area names follow the composer's conventions
(English in all three languages, clear area name regardless of the obscure/ambiguous area-name pool
native's `NamesChosen` draws from). Progressive items (hookshot, magic) hint the first copy in
placement order, as native hinted the first copy in `allLocations` order — either copy is a valid
target for both.

## Foreign progressive models froze one tier too late (2026-09-04)

`24d328af3` (#88) made a foreign progressive item draw the tier it actually grants instead of its
static tier-1 model, by resolving through `Rando::ConvertItem` / `Item::GetGIEntry` and marking the
recipe `stateDependent` — which makes both draw caches re-resolve it **every frame**.

That is right while the item is only being *previewed* (lying in the world, on a shop shelf), but the
cross-grant fires **mid-presentation**: `OOT_DeliverForeign` runs from `Randomizer_Item_Give` while
the item is still held up, and MM's foreign branch cross-delivers from inside the `giveItem` lambda.
The grant moves the other game's dormant save, so the next frame resolves one tier higher — picking
up MM's Progressive Bow in OOT drew a Bow for one frame, then a Large Quiver. Every progressive, both
directions, plus the MM foreign shop shelf (which keeps drawing until `boughtFunc` blanks it).

MM's own **native** items never had this: `CheckQueue` converts once before the give and latches the
concrete id into `CUSTOM_ITEM_PARAM`. The foreign path had no equivalent because its recipe is keyed
by *check*, not by a stored resolved item.

**Fix — a grant-time latch.** Both foreign caches gained a second entry point
(`ComboLatchForeignDraw` / `ComboLatchForeignDrawOOT`) that resolves the recipe once, immediately
before the grant, and stores it with `stateDependent = false`. The three function-local statics moved
into a `ComboForeignDrawCache{,OOT}` struct + accessor so the resolver and the latch share one
slot/generation sweep. The OOT latch re-adopts the generation after a successful fill, because
`OOT_LookupForeign` can bump it from inside that fill (`OOT_GetForeignCategory` does the same);
MM needs no equivalent — `ComboRandoGen()` is only ever bumped by `MM_LoadComboRando`. Vendored seams are thin wrappers: `Randomizer_LatchComboForeign` (draw.cpp,
`int32_t` because `RandomizerCheck` isn't in `draw.h`'s scope) and `Rando::LatchComboForeign`
(DrawItem.cpp). Call sites: `OOT_DeliverForeign`, `CheckQueue`'s foreign branch, `EnGirlA_RandoBuyFunc`.

**Why clearing the flag beats a separate `latched` field:** the resolver returns at the cache-hit gate
*before* reaching the fill, so a mid-presentation `NotReady` can no longer `erase` the latch and an
`Unknown` can no longer overwrite it with `ok=false`. Both hazards become structurally unreachable.

**Placement traps.**
- OOT: the latch goes *after* the `fi` lookup, not at the top of `OOT_DeliverForeign` —
  `OOT_LookupForeign` can lazily build the map and bump `OOT_ForeignMapGen()`, which would sweep the
  latch straight back out. (`OOT_GetForeignCategory` documents the same hazard.)
- MM: gated on `!wasObtained`, so a Song-of-Time re-presentation — which grants nothing — keeps
  showing the tier the check actually gave instead of live-resolving one it will never grant. That
  guarantee is session-scoped: any cache sweep (below) drops it and the re-presentation goes live again.
- Neither trap branch latches: a foreign trap fires on the finder and touches only that game's save.
- `info.animOk` recipes are skipped. No item in either anim class is progressive, so the skip is a
  no-op on the OOT host (MM's stray fairies / souls / minifrogs never set `stateDependent` at all),
  and on the MM host it preserves the one real anim state-dependence: the `SimplerBossSoulModels` CVar,
  which a grant never moves and which must keep tracking a mid-session toggle.

**Failure-path invariant:** any non-`Ok` resolution at latch time writes nothing and erases nothing.
The entry keeps `stateDependent == true`, the draw resumes live per-frame re-resolution, and the worst
case is exactly the pre-fix behaviour. The latch never sentinels a check and never negative-caches —
the resolver's `erase`/`ok=false` are correct *for a draw* (something must be on screen this frame),
but the latch isn't drawing, so it has no licence to poison a check for the rest of the slot.

**Latch lifetime:** cleared by save-slot change, foreign-map generation change, save reload/seed
rebake (both go through the first two), and re-latching on a later grant. Deliberately *not* cleared
when the presentation ends — a frame-gap heuristic would reintroduce the bug on any frame the held-up
item isn't submitted (fade, pause, textbox-only phase).

**Residual:** the *name* alongside is static (`fi->displayName` both directions) and never re-resolved,
so an OOT player now sees the correct Bow model under "You found Progressive Bow!". Resolving the text
to the granted tier needs a new cross-game name ABI, and every other `displayName` consumer (check
tracker, hints, merchant text, MM shop descriptions) must keep the generic name or it leaks
progression. Separate follow-up.

## Cross-game teleport songs: Song of Soaring in OOT, OOT warp songs in MM

**Why:** OoTMM's `songSoaringOot` / `songMinuetMm`..`songPreludeMm`. MM's Song of Soaring played in Hyrule
opens Termina's owl map and switches to the chosen statue; an OOT warp song played in Termina switches to
that warp pad. Opt-in seed settings: OOT `RSK_SONG_OF_SOARING_OOT`, MM `RO_SHUFFLE_SONG_WARP_SONGS`.

- **Handoff.** `Combo_RequestCrossSwitch(entrance)` stages an arrival entrance; the launcher drains it
  (`SOH_/MM_GetPendingCrossTarget`) and pushes it (`SOH_/MM_SetTargetEntrance`) before the other game's
  boot/resume. Only portal-kind returns apply it. Debug: `combo_warp_mm` / `combo_warp_oot`.
- **OOT warp songs in MM (vendored, guarded).** `OCARINA_SONG_MINUET..PRELUDE` = 24..29 in `z64ocarina.h`,
  rows in `code_8019AF00.c`, `z_message.c` gate/fanfare/name-box changes; items are
  `RANDO_INF_OBTAINED_SONG_*`. Behavior in `mm/2s2h/Rando/MiscBehavior/WarpSongs.cpp`.
- **Song of Soaring in OOT.** `RG_SONG_OF_SOARING` / `RAND_INF_HAS_SONG_OF_SOARING`; chooser and
  recognition in `soh/soh/Enhancements/combo/ComboOwlWarp.cpp`, owl flags read from MM through the launcher.
- **Shared.** Seven `SharedItems.h` rows (`SF_SONG_OF_SOARING`, `SF_MINUET_OF_FOREST`..); the six warp rows
  share one CVar. Needs both games' features on, otherwise the family is skipped.
- **Logic.** `combo/rando/CrossWarpLogic.h`: each oracle exports `GetCrossOut` and the fill feeds it to the
  other as `@combo:*` pseudo-owned names. OOT root warp exits accept `Logic::ComboCrossWarp(n)`; MM owl
  exits accept `CAN_SOAR_TO_OWL`. Standalone single-game generation ignores the songs.
- **Spoiler tags.** `SuffixCrossGameItems` tags the seven song names "(OOT)"/"(MM)" only when the guest
  game's copy is on (any name of the song's group in its pool, fixed or starting items). The usual rule
  reads each game's full item table, which holds all seven songs every seed, so every seed got tagged.
  Gap: MM starting with all six warp songs leaves no trace in its dump, so they stay untagged. Harmless,
  since MM then has no warp-song placement to confuse.

## Cross-placed MM junk is baked at generation (2026-09-07)

A foreign MM junk check used to give three different answers. The grant forced a Red Rupee
(`mm/2s2h/BenPort.cpp`, `MM_GrantCrossItem`); the model called `Rando::CurrentJunkItem()` with no
check id (`combo/menu/ComboItemDrawMM.h`), so every foreign junk check in a seed drew the same item;
and the text read "Junk (MM)".

It can't be fixed by passing a check id through. `CurrentJunkItem(checkId)` seeds on
`MM_finalSeed + randoCheckId` (`mm/2s2h/Rando/ConvertItem.cpp`), and a cross-placed item has no MM
check id — the check lives in OOT, and `DeliverCrossItem` carries the OOT check *name*. The default
mode also mixes in `gameplayFrames / 30`, and `gPlayState` is null while MM is dormant (combo pins
`frames = 0`), so cross junk could never rotate visually either.

**Fix:** resolve it once at generation. `CrossWorldCombinedFill` rewrites `p.item.name` for any MM
junk placeholder landing in an OOT check, before the spoiler, the placements and the oracle commit
all read it — so those three can't disagree. Downstream everything then sees an ordinary named item.

**Details that matter:**
- Candidates come from MM's **own** rotation set, exposed as `junkPool` in `MM_Dump` via
  `Rando::ComboJunkPool()` — not derived from the dump's `pool[]`. Deriving it looked cheaper but let
  three unsafe items through: `RI_NONE` ("literally nothing", `RITYPE_JUNK`, the vanilla item of 179
  pot/crate checks) would have granted nothing at all and slipped past the Red Rupee fallback because
  `ConvertItem` passes it through; and the singular `RI_DEKU_STICK`/`RI_DEKU_NUT` are item ids 0x08 and
  0x09, i.e. real inventory slots that MM's logic gates on all over `Logic.h`. MM's own list carries
  the inert `*_5` variants (0x8B/0x8D) instead, drops `RI_NONE`, and omits Huge/Silver Rupee.
- MM picks uniformly from that list too (`obtainableJunkItems[Ship_Random(0, size)]`), so sampling it
  uniformly matches MM's distribution rather than the pool's frequencies.
- An older 2ship.dll emits no `junkPool`, so the bake no-ops and logs how many placements it skipped.
  Those seeds keep the old placeholder behaviour.
- Candidates are sorted and de-duplicated, and the pick uses its own RNG stream seeded per check
  (`masterSeed << 32 ^ CwHashName(checkName) ^ 0x4A554E4B`). It never draws from the fill's `rng`, so
  same-seed output stays byte-identical, and per-check seeding makes it independent of placement
  order. Same rule the trap disguises and cross-hints already follow.
- MM-only and one-directional: OOT pads with concrete items (`GetJunkItem`), so it has no junk
  placeholder. MM junk in MM checks is untouched and still rotates at pickup.
- Junk display names keep the `" (MM)"`/`" (OOT)"` suffix. Dropping it for junk was tried and reverted:
  a bare "10 Arrows" in OOT that is really MM's grants no OOT ammo, and the suffix is the only thing
  that tells the player why. It matters most for the ammo and refill entries, which look native.
- The `RI_JUNK -> RI_RUPEE_RED` line in `MM_GrantCrossItem` stays as a fallback: an older seed or a
  hand-written plando row can still name the placeholder, and the plando writer round-trips
  `itemName` verbatim.

**Accepted behaviour change:** `Rando::CurrentJunkItem` additionally filters by MM's live
obtainability (don't hand out arrows with no bow). Generation can't do that, so the pick is unfiltered
and may be an item the player can't use yet — low-value but harmless, and the same class of item MM
would have offered. Seeds generated before this change keep their old behaviour.

**Two consequences worth knowing:**
- The playthrough pare-down, the sphere log and cross-hint requiredness all replay the *baked* spoiler,
  so they now credit a real junk item where the fill validated a no-op placeholder. Every candidate is
  non-advancement and inert in the oracle, so the fill's beatability guarantee holds — but this is why
  the candidate set has to stay free of anything that lands in an inventory slot.
- The oracle commit now skips foreign placements entirely. It previously fed the *other* game's item
  name to a game's `PlaceItem`, which harmlessly missed the name lookup for "Junk" — but a baked name
  like "Blue Rupee" exists in OOT too, so it would have placed the wrong native item at that check.

**Follow-up — resolved tier name.** `CwItemDrawInfo` gained an appended `resolvedName` field, set by a
producer only when a progressive placeholder actually converted to a tier (MM after the junk/trap
indirection, so a maxed progressive that fell to junk names the junk item; OOT via a defaulted
out-param on `Item::GetGIEntry`, see below). Each consumer cache copies it alongside the model and
exposes two accessors: `ComboForeignLatchedName{,OOT}` (frozen — NULL unless the entry is latched
with a non-empty name, so a pickup can never show the next tier) and `ComboForeignLiveName{,OOT}` (runs
the per-frame resolver, for previews). `ShownForeignName` in `CrossForeign.h` tags the resolved name
with the same `(MM)`/`(OOT)` suffix as `displayName`, or falls back to `displayName` when there is no
name. Pickup text (OOT textbox/toast, MM textbox/toast) uses the latched accessor; shop/merchant/scrub
previews use the live one. Everything else (trackers, hints, MM's other ~15 `GetItemName` callers)
stays generic by construction: MM's `GetItemName` gained a defaulted `livePreview` parameter, opted
into only at the purchase-preview call sites, so a hint feeder that reuses the same function can never
leak a live tier into persisted hint text.

**`Item::GetGIEntry` out-param (COMBO_BUILD-guarded deviation):** the vanilla signature returns
`std::shared_ptr<GetItemEntry>`; the resolved `RandomizerGet` it computes for a progressive tier is a
local (`actual`) never exposed. Combo appends a defaulted `RandomizerGet* actualOut = nullptr` and
writes it once, right before the final `return`, only when the progressive branch actually resolved
(the two earlier returns — non-progressive `giEntry`, and `actual == RG_NONE` falling back to
`giEntry` — leave `*actualOut` untouched at the caller's default). All 17 existing callers are
unaffected. Rejected: a combo-owned reverse `(modIndex, getItemId) -> RandomizerGet` map — real
collisions exist (`GI_BRACELET` is both `RG_GORONS_BRACELET` and `RG_POWER_BRACELET`; `GI_SCALE_SILVER`
is shared by four different RGs; the stick/nut capacity GIs are shared with the bag items).

## Shared Items (OoTMM-style) — combo-owned feature (2026-09-10)

A new Combo menu section ("Shared Items", 17 toggles: Bows, Bomb Bags, Bombchu Bags, Magic, Wallets,
Hookshot, Fire/Ice/Light Arrows, Lens of Truth, Epona's Song, Song of Storms, Goron/Zora/Keaton/Bunny/
Truth masks). Design: OOT keeps the family's pool copies, MM's are trimmed at generation, and a
runtime ABI reconciles tiers in both directions — a shared item found in MM is simply a foreign OOT
item, reusing every existing piece (foreign sentinels, #201 model latch, #202 resolved name, cross-grant
exports, Anchor packets) unchanged. Table + mask helpers: `combo/rando/SharedItems.h` (new, header-only,
`namespace ComboRando`, compiled into soh.dll/2ship.dll/comborando/exe like `CrossWorldRando.h`).

**CVars:** `gCombo.Rando.Shared.<Family>` (menu-authored, one per family — see the table's `cvar` field).
**Spoiler key:** top-level `sharedItems: ["bows", ...]` (effective mask — a family with zero OOT copies
in the pool is left alone and not listed, even if requested). Absent key = mask 0 = feature off (old
seeds unaffected; no save-format change, no `COMBO_RELEASE_VERSION` bump, spoiler `version` stays 1).

**Skip rule:** a mask family whose OOT pool holds none of `ootName` AND that OOT does not start with is
skipped with a log line — sound, MM keeps its native copies. A family OOT *starts* with stays effective:
MM's copies are trimmed and MM owns them from the start (`sharedStartingMm` in the spoiler). Masks additionally require OOT's Mask Quest = Shuffle (checked via a new
`accessibility.maskQuestShuffle` dump field, `OTRGlobals.cpp`); otherwise skipped with a log line + a
menu footer note. A family whose OOT copies exist but whose MM name doesn't match anything in MM's
pool (a future name drift) also logs and is left out of the effective mask, rather than failing
generation — this exact bug shipped twice during implementation (Magic, Hookshot) and was caught by
the headless smoke test, not by inspection.

**Known gap:** the trim only counts `advItems`/`lockedPlacements`; it does not scan MM's own
confined/fixed pre-placements for `mmName`. None of the 16 first-cut families are ever
confined-placed in practice (masks route through trade slots, not confinement), so this is inert
today — flagged here so a future family addition checks it.

**Wallet special case:** OOT's optional Child Wallet tier has no MM equivalent, so a shared wallet pool
would be ambiguous (3 copies = child+adult+giant, or adult+giant+tycoon?). When Shared Wallets is on,
`Context::FinalizeSettings` (`soh/soh/Enhancements/randomizer/settings.cpp`, same `#ifdef COMBO_BUILD`
seam as the #135 forces) forces `RSK_SHUFFLE_CHILD_WALLET` off, reading `gComboSharedMask` — pushed by
`SOH_SetComboSharedItems(mask)` before every dump and on reload, mirroring `SOH_SetComboStartingGame`.

**Runtime ABI (C-ABI, canonical `extern "C" __declspec(dllexport)`, try/catch inside):**
`SOH_/MM_GetSharedTier(family)`, `SOH_/MM_RaiseSharedTier(family, tier)`, `SOH_/MM_SetSharedChangedCb`,
`SOH_/MM_SetSharedTickCb`, `SOH_SetComboSharedItems`/`SOH_ReadComboSharedCVars` (OOT-only — MM has no
gen-time setting keyed on the mask). `SOH_GetSharedTier`'s magic case reads `isMagicAcquired +
isDoubleMagicAcquired`, **never `magicLevel`** (a HUD-tick value, reset to 0 on load, never advanced
while dormant — the exact trap the side-fix below closes). `SOH_RaiseSharedTier` resolves a **concrete**
RG per tier (`RG_FAIRY_BOW`/`RG_BIG_QUIVER`/..., `RG_MAGIC_SINGLE`/`RG_MAGIC_DOUBLE`, etc.) and grants via
the existing `Combo_GrantResolvedOOT` — never the progressive resolver (`Combo_SOH_Rando_Reset` rebinds
`Logic::mSaveContext` to a scratch save, so that resolver's magic branch reads a frozen `magicLevel`).
`MM_RaiseSharedTier` uses `Rando::ConvertItem(RI_PROGRESSIVE_*)` (default `RC_UNKNOWN` check id is safe —
none of these families gate on `hasObtainedCheck`) and clamps to the family's `mmTierCap`; `RI_JUNK`
means "stop", never "substitute".

**Pokes (vendored, guarded, one-to-three lines each — the five deviations this feature adds):**
- `soh/soh/Enhancements/randomizer/settings.cpp` — the wallet force above.
- `soh/soh/Network/Anchor/Packets/GiveItem.cpp` — `gComboSuppressAnchorSend` check at the top of
  `SendPacket_GiveItem`, so a local `SOH_RaiseSharedTier` grant doesn't broadcast a teammate toast for
  the player's own reconcile (set/cleared by `SOH_RaiseSharedTier` around the grant).
- `mm/2s2h/Rando/GiveItem.cpp` — one poke after the switch (single exit), mirroring the #136 poke.
- `soh/soh/Network/Anchor/Packets/UpdateTeamState.cpp` and `mm/2s2h/Network/Anchor/MMAnchor.cpp` — one
  poke each beside the existing #136 Triforce poke (the inventory-union merge bypasses grants).

OOT's own poke is an always-on `OnItemReceive` + `OnGameFrameUpdate` hook registered in `InitOTR`'s
existing combo-owned block (no vendored edit needed there); MM's per-frame tick is `OnGameStateUpdate`,
also always-on — **`PumpDormant` is Anchor-gated** (OOT under `isConnected`, MM under `isActive`) and
cannot be reused as the drain path.

**Launcher (`combo/ComboShip.cpp`):** `Combo_OnSharedChanged(game, fileNum)` rejects `fileNum == 0xFF`
(file-select) and only ever sets `g_sharedReconcilePending = true` — **deferred, never inline** (a raise
into the *active* game from inside its own give lambda would be re-entrant). `Combo_SharedTick()` (the
tick-cb target) drains it when pending **and** both saves are resident
(`g_MmSaveInMemorySlot == g_comboCompletionSlot`): clears pending first, then `Combo_SharedReconcileNow()`
raises the lower side of every effective family to `max(oot, mm)`. Raises re-fire the poke and re-arm
pending; the next tick finds equality and no-ops — convergence takes two frames, expected. Full
reconcile also runs at OOT slot bind (`Combo_OnOOTSaveLoad`, both branches) and right after
`MM_InitRandoSaveFile` in `Combo_OnOOTSaveInit` (closes the accepted under-approximation: OOT's
*starting* copies aren't mirrored into the MM oracle's base state at gen time, so the runtime reconcile
grants them for real at save creation).

**Failure-path invariant:** for every effective family, after any drained reconcile,
`ootTier == mmTier == max(before)` unless a side is capped (MM Tycoon Wallet not shuffled, OOT child
trade slot occupied — the RandoInf flag still counts). A lost pending flag, a crash before persist, or a
capped raise leaves `min(o,m) < max(o,m)`; the next pickup, slot bind, or Anchor merge re-runs the same
idempotent reconcile and closes the gap. No junk is ever substituted, no seed state is mutated, no
refusal/repair on old saves.

**Naming (decision: no game suffix on shared families):** `combo/rando/CrossForeign.h` is the single
suffix source. `SuffixCrossGameItems` gained an `untagged` set parameter (built by
`SharedUntaggedNames(mask)` — both games' pool name for every effective family) erased from the
collision set before tagging. `BuildForeignArray` gained a `sharedMask` parameter: an OOT foreign marker
whose `itemName` is an effective family's `ootName` gets `"shared": true` and skips the suffix on
`displayName`/`fakeDisplayName`/`fakeTrickName` alike (a disguise *as* a shared item is also untagged).
`ForeignItem::shared` (parsed from the spoiler, absent = false) makes `ShownForeignName` return the bare
resolved name instead of appending `GameSuffix`. Old seeds: `shared` absent everywhere → tagged exactly
as before.

**Bombchu Bag family (2026-09-13, split out of Bomb Bag):** MM's own Bomb Bag semantics grant Bombchu
access (`INV_CONTENT(ITEM_BOMBCHU)`), leaking chus into MM whenever *any* Bomb Bag family is shared. New
`SharedFamilyDef` fields `mmHasItem` (false = no MM pool copy, no trim, no oracle mirror — the family's
`mmName` is `""`) and `ootToMmOnly` (true = one-way; MM's only tier signal, `INV_CONTENT(ITEM_BOMBCHU)`,
is also set by vanilla ammo, so a two-way reconcile would hand OOT a free bag off a junk chest) model
this: `SF_BOMBCHU_BAG` mirrors OOT's `RSK_BOMBCHU_BAG` option (Single/Progressive), key `bombchuBags`.
MM gets the loaded slot's effective mask via a new `MM_SetComboSharedItems(mask)` export (mirrors
`SOH_SetComboSharedItems`, bound/pushed alongside it in `combo/ComboShip.cpp`) and a helper,
`Combo_MM_BombchuBagShared()`, so the vendored pokes below never include the family header. While the
family is effective: `mm/2s2h/Rando/GiveItem.cpp` `RI_BOMB_BAG_*` grants bombs only (chus untouched
unless already owned); `mm/2s2h/Rando/ConvertItem.cpp` `IsItemObtainable` blocks chu-ammo pickups
(`RI_BOMBCHU*`) until a bag is owned, substituting instead. `GiveItemForOracle` (`BenPort.cpp`) is left
unchanged — it runs at gen time against the loaded slot's mask, not the seed being generated, and MM
logic never gates on chus alone. Standalone MM (mask off/missing) keeps 2ship's default bag-grants-chus
behavior — the export is fail-open, never fail-into-suppression.

**Side fix (separate commit, not folded into Shared Items):** `SOH_GrantCrossItem`
(`soh/soh/OTRGlobals.cpp`) resolved a dormant "Progressive Magic Meter" through `Item::GetGIEntry()`'s
progressive resolver, which switches on `logic->GetSaveContext()->magicLevel` — stale/frozen once
`Combo_SOH_Rando_Reset` has ever rebound `Logic::mSaveContext` to a scratch save (true after any
generation). A second cross-granted magic upgrade re-resolved to single magic and was lost. Fixed the
same way as the Shared Items reader: resolve by `isMagicAcquired`/`isDoubleMagicAcquired` to a concrete
`RG_MAGIC_SINGLE`/`RG_MAGIC_DOUBLE` before the generic `itemNameToEnum` lookup.

## `SOH_RestoreRandoSettings`: upstream CVar renames + authoritative restore (2026-09-28)

Upstream appended these renames to the ConfigVersion7 updater, which existing configs already ran, so
older combo spoilers still carry the old keys. The restore renames them (values unchanged; the new key
wins if both are present):

| Old key (`gRandoSettings.`) | New key |
|---|---|
| `LogicRules` | `NoLogic` |
| `AllLocationsReachable` | `AllChecksReachable` |
| `SkipScarecrowsSong` | `StartingScarecrowsSong` |
| `Lacs{Stone,Medallion,Reward,Dungeon,Token}Count`, `LacsRewardOptions` | `Gbk…` (same suffix) |
| `CompleteMaskQuest` = 1 (Completed) | `ShuffleMasks` 1 + the six `Starting…Mask`, `StartingBunnyHood`, `StartingMaskOfTruth` 1 |
| `CompleteMaskQuest` = 2 (Shuffle) | `ShuffleMasks` 1 |

Before applying, every `GetAllOptions()` CVar is cleared (and `ExcludedLocations` emptied), so a key an
older spoiler lacks reads as the default, not the local machine's value. A user's `comboship.json`
keeps its stale leaf keys (no clash); those settings fall back to defaults.

## Cross-game items: Ocarina of Time gear in Majora's Mask (2026-10-11)

**Why:** OoTMM's "Cross-Game" item settings — `bootsIronMm`, `bootsHoverMm`, `tunicGoronMm`, `tunicZoraMm`,
`scalesMm`, `strengthMm` and their `shared*` twins. Human Link can wear/use OOT equipment in Termina. Opt-in
MM seed options (Item Pool tab, "Ocarina of Time Gear"): `RO_CROSS_BOOTS_IRON`, `RO_CROSS_BOOTS_HOVER`,
`RO_CROSS_TUNIC_GORON`, `RO_CROSS_TUNIC_ZORA`, `RO_CROSS_SCALES`, `RO_CROSS_STRENGTH` (all default off, so
existing seeds and settings are unchanged). Gameplay is ported from OoTMM's MM Player patches (MIT,
`packages/generator/src/mm/actors/Player.c`) onto 2ship's decomp names; the address → function map used
is: `func_80123140` (Player_SetBootData), `Player_GetStrength`, `Player_UseItem`, `func_808430E0`
(hover update), `func_8083827C` (fall start), `func_8083EA44` (step sfx), `func_80844784` (ground
movement), `func_80834600` (floor damage), `Player_UpdateBodyBurn`, `Player_Action_24`,
`Player_ActionHandler_2` (lift / underwater pickup), `Player_Action_59` + `Player_UpdateInterface` (dive).

**State:** ownership and what is worn are `RandoInf` flags (`RANDO_INF_OBTAINED_BOOTS_IRON`..,
`RANDO_INF_COMBO_WEARING_*`), appended before `RANDO_INF_MAX`. The rando save arrays are positional JSON,
so `BenJsonConversions.hpp` reads `randoInf` and `randoSaveOptions` tolerantly (`ComboGetArrayTolerant`:
shorter arrays from older saves load with the new tail zeroed instead of throwing). New `RI_*` ids are
appended after `RI_COMBO_FOREIGN`; new `RO_*` ids before `RO_MAX`.

**Item ids (`mm/include/z64item.h`, guarded):** `ITEM_COMBO_*` reuse unused `ItemId` values `0xB8..0xC4`
(only `z_message.c`'s textbox-icon table names them, never as inventory). `0xB5..0xB7` are skipped on
purpose: kaleido uses them as transient magic-arrow equip ids. Every table that can be indexed by them is
widened to `ITEM_COMBO_TABLE_SIZE` (externs in `variables.h` too):
- `gItemSlots` (`z_inventory.c`): the gap up to `ITEM_COMBO_MIN` is **explicit `SLOT_NONE`**. Callers test
  `itemId < ARRAY_COUNT(gItemSlots) && gItemSlots[itemId] != SLOT_NONE`; a zero-filled gap would read as
  `SLOT_OCARINA` and write e.g. a sword over the ocarina. (MSVC C has no range designators.)
- `gItemIcons` (`z_inventory.c`): the gap is `gEmptyTexture` (what callers drew before for ids past the
  end); `LoadGuiTextures` skips it.
- `gPlayerFormItemRestrictions` (`z_parameter.c`): the human row allows the combo ids.
- `Kaleido_LoadItemNameStatic`: OOT name textures for the combo ids.
- `Player_ItemToItemAction`: combo ids return `PLAYER_IA_NONE` (past `sItemItemActions`).

**OOT textures in MM (libultraship, guarded by being ComboShip-only code):** texture paths of the form
`"__OTR__@oot:<path>"` load from OOT's ResourceManager — `LoadTextureResourceRouted` in
`fast/interpreter.cpp` (raw `G_SETTIMG`, `G_SETTIMG_OTR_FILEPATH`, BG) and `Fast3dGui::LoadGuiTexture`
(ImGui; also null-checks the resource now). Paths live in `mm/2s2h/Rando/MiscBehavior/CrossItemAssets.h`
as `ALIGN_ASSET(2)` arrays: the interpreter only treats an even pointer as a path.

**UX:** Iron Boots + Goron Tunic join the Room Key / Letter to Mama cycle, Hover Boots + Zora Tunic the
Letter to Kafei / Pendant cycle (`KaleidoItemPage.cpp`, like OoTMM's trade slots); using one from a C button
toggles it (`Combo_CrossItem_TryUse`, top of `Player_UseItem`). Boots are drawn on Link with OoTMM's
child-sized meshes (`CrossGearBoots.c`, after `SkelAnime_DrawFlexLod` in `Player_DrawImpl` while segment
0x0D still holds the limb matrices). Tunic color reuses the cosmetic editor's human-tunic DL patch through
`CosmeticEditor_SetHumanTunicOverride`.

**Effects:** Iron Boots use MM's Goron boot index (every `currentBoots >= PLAYER_BOOTS_ZORA_UNDERWATER` path
sinks Link and walks him on the bottom) with OoTMM's child boot regs and press heavy switches; Hover Boots
port OOT's hover timer (`gComboHoverBootsTimer`, reset on jump / hookshot / jump attack like OOT), ledge
float, hover hum and no traction; Goron Tunic delays hot-floor damage (OOT's 120/60 frames, via the unused
`floorTypeTimer`/`prevFloorType` remnants), burns like Goron Link and clears hot-room hazards; Zora Tunic
clears the underwater hazard (MM still carries OOT's tunic checks in `Interface_Update`); scales raise
human Link's dive depth 120 → 240 → 360 (OoTMM's table, 8-step dive counter); Silver Gauntlets give human
Link Zora strength (heavy blocks), Golden give Goron strength (boulders, kegs via `Player_GetStrength`).

**Fixes (2026-10-16):**
- *Strength:* with OOT's strength in the MM pool (`RO_CROSS_STRENGTH`), human Link's strength *is* OOT's, like
  OoTMM's `Player_GetStrengthCustom`: nothing without the Goron's Bracelet (bomb flowers and bushes don't come up,
  MM's Deku-strength check), human strength with it, Zora with Silver, Goron with Golden. Before, the gauntlets only
  raised it, so Link could lift everything without the Bracelet. Under Cross-Games Age, gauntlets restricted to the
  other age count as the Bracelet (OoTMM's `Player_GetEffectiveHumanStrength`); item conversion and progressive
  gives use the owned tier (`Combo_Gear_GetStrengthOwned`), which the age check used to zero.
- *Hover Boots glow:* OOT's glowing ring under the boots while hovering (`Combo_Gear_DrawHoverGlow` from
  `Player_Draw`, OOT's `gHoverBootsCircleDL` through "@oot:").
- *Colors:* the MM cosmetic editor (Link) gains "Goron Tunic (OoT)", "Zora Tunic (OoT)", "Adult Link Tunic",
  "Silver Gauntlets (OoT)" and "Golden Gauntlets (OoT)" (`CosmeticEditor_GetComboColor`, OOT's colors by default).
  MM's own "Goron Tunic"/"Zora Tunic" entries are the transformation forms' tunics, which is why editing them never
  changed OOT's tunics.
- *Short Hookshot:* shows MM's Hookshot icon.

**Logic:** none yet. MM's logic never requires these items (no new MM routes), so the fill places them as
non-required majors. OoTMM's MM logic uses them heavily (hover routes, `underwater_walking`,
`can_lift_*`); porting those to 2ship's regions is follow-up work.

**Cross-game presentation:** MM's copies draw OOT's model by OOT item name (`MM_DrawOOTItemByName`, a by-name
resolver split out of `ComboFillForeignDrawInfoOOT`); found in OOT, they draw OOT's native model
(`ComboCrossGearNativeOOT` in `ComboForeignDrawOOT.h`), since MM has no model to describe.

**Shared Items:** six families (`SF_IRON_BOOTS`..`SF_STRENGTH`, keys `bootsIron` `bootsHover` `tunicGoron`
`tunicZora` `scales` `strength`). MM's copy only exists with the matching MM option on; otherwise the
family logs "MM pool has none" and stays unshared. `SF_COUNT` is now 30 of the mask's 32 bits
(`static_assert`); the next batch of families must widen the mask first.

### OOT masks in MM: Gerudo, Skull, Spooky (2026-10-11)

OoTMM's `gerudoMaskMm`, `skullMaskMm`, `spookyMaskMm`. MM options `RO_CROSS_MASK_GERUDO/SKULL/SPOOKY`; items
`RI_MASK_GERUDO/SKULL/SPOOKY` (`ITEM_COMBO_MASK_*`), owned/worn as `RANDO_INF_OBTAINED_MASK_*` /
`RANDO_INF_COMBO_WEARING_MASK_*`. They join the item page's trade cycles (Gerudo: Moon's Tear/Deeds, Skull:
Room Key/Letter to Mama, Spooky: Letter to Kafei/Pendant — kaleido's cycle UI is item-page only) and toggle
from a C button. An OOT mask is exclusive with MM's own masks: putting one on clears `currentMask`
(`equippedMask` too), and any MM mask or transformation going on clears the OOT mask (`Combo_Gear_OnPlayerUpdate`).
Drawn after the skeleton with the head limb matrix (`0x0D0001C0`, OoTMM's `prepareMask`) and OOT's
`gLinkChild*MaskDL` through `"@oot:"` routing.

**Actor effects (vendored, guarded, one hook each):** `EnDns` (`func_8092CC68`) and `EnGuardNuts` let a
Skull-Masked human Link into Deku Palace; `EnLookNuts`, `EnFirefly`, `EnCrow`, `EnBat` see the Skull Mask as
the Stone Mask (file-local `Player_GetMask` macro → `Combo_Gear_GetMaskSkullAsStone`); `EnGe2_DetectPlayer`
ignores proximity for the Gerudo Mask. Spooky has no effect (OoTMM uses it only for night gibdos in logic).

**Logic:** `HAS_COMBO_MASK_SKULL` opens `RR_DEKU_PALACE_INSIDE_LOWER` (OoTMM `can_enter_deku_palace`: the
lower palace, throne room and bean grotto are all child-reachable there); `HAS_COMBO_MASK_GERUDO` joins the
Pirates' Fortress plaza-tower guard alternatives (OoTMM `can_evade_gerudo`). Shared variants wait for the
Shared Items mask to be widened past 32 bits.

### Shared Items mask widened to 64 bits (2026-10-11)

`ComboRando::SharedMask` (`uint64_t`) + `SharedBit(i)` replace the `uint32_t` mask and `1u << i` everywhere
(`SharedItems.h`, `CrossWorldRando.h`, `CrossForeign.h`, `CrossHints.h`, `ComboPlaythrough.h`, launcher,
validator, menu). The ABIs moved with it: `SOH_SetComboSharedItems` / `MM_SetComboSharedItems` take, and
`SOH_ReadComboSharedCVars` returns, a `SharedMask`; `gComboSharedMask` (soh, read by `settings.cpp`'s wallet
force) and `gMMComboSharedMask` are `uint64_t`. Spoilers store family keys, so no seed/save format change.
New families: `maskGerudo`, `maskSkull`, `maskSpooky` (need OOT Shuffle Masks + MM's matching OOT-mask
option), `songSun`, `songSaria` (need MM's Sun's/Saria's Song shuffle; sharing Saria's replaces MM's
hint-charge copies with the one shared song, as OoTMM).

### MM masks in OOT: Blast, Stone, Kamaro (2026-10-11)

OoTMM's `blastMaskOot`, `stoneMaskOot`, `kamaroMaskOot` and their `sharedMask*` twins. OOT seed options
`RSK_COMBO_MASK_BLAST/STONE/KAMARO` (Additional Items; default off); items `RG_COMBO_MASK_*`, owned as
`RAND_INF_OBTAINED_COMBO_MASK_*` (appended, `RandoGetToRandInf` sets them on grant).

- **Item ids (`soh/include/z64item.h`, guarded):** `ITEM_COMBO_MASK_BLAST/STONE/KAMARO` = `0x9E..0xA0`, after
  `ITEM_ROCS_FEATHER`; `gItemIcons` (and its `variables.h` extern) widen to `ITEM_COMBO_TABLE_SIZE` with MM's
  icons through `"@mm:"` (`soh/soh/Enhancements/combo/ComboMmAssets.h`). `gItemSlots` is left alone, as for
  Roc's Feather: every `SLOT(item)` caller is ammo/bottle-ranged. `gItemAgeReqs` = child (`z_play.c`).
- **Child trade cycle (`ShuffleTradeItems.c`):** the three masks follow Weird Egg..Mask of Truth; the grant
  (`randomizer.cpp`) fills an empty slot like the vanilla masks.
- **Use/wear (`ComboMmMasks.cpp`):** `VB_CHANGE_HELD_ITEM_AND_USE_ITEM` toggles the worn mask (`VB_ITEM_ACTION_BE_NONE`:
  they have no item action); worn state is separate from `Player::currentMask` (its tables cover OOT's eight
  masks only) and the two exclude each other. Name textures: `VB_DRAW_CUSTOM_ITEM_NAME`, MM's own.
- **Draw (`z_player.c`, guarded):** `Combo_OotMask_Draw` after the vanilla mask block in `Player_DrawGameplay`:
  head-limb matrix `0x0D0001C1` then MM's player mask DL (`object_mask_*`) via `"@mm:"`. Blast Mask: segment 9 =
  opaque env color (MM's unlit-fuse branch of `Player_DrawBlastMask`).
- **Effects:** Blast — B (read in `ShouldActorUpdate` for the player, before its update, then swallowed) spawns
  an `EnBom` with `timer = 1` at Link's focus whose explosion AT is `AT_TYPE_PLAYER` (hits enemies and bombable
  walls, never Link); cooldown 0x136 frames (OoTMM's default). Stone — OoTMM's `shouldActorIgnorePlayer` list
  sees Link far away for the length of its update (`ShouldActorUpdate` fakes `yawTowardsPlayer` /
  `xzDistToPlayer` / `yDistToPlayer` / `xyzDistToPlayerSq`, `OnActorUpdate` restores; a skipped update is
  restored at the next actor). Kamaro — cosmetic (OoTMM's dance needs MM's animation; not ported).
- **Models:** OOT draws MM's real get-item model by MM item name (`Randomizer_DrawComboMmMask` →
  `OOT_DrawMMItemByName`, a by-name split of `ComboFillForeignDrawInfo`); OOT's copies placed in MM draw MM's
  native mask (`ComboCrossMaskNativeMM` in `ComboForeignDrawMM.h`).
- **Shared Items:** `maskBlast`, `maskStone`, `maskKamaro` (`SF_BLAST_MASK`..). **Logic:** none.

### Songs in the other game (2026-10-11)

OoTMM's `elegyOot`, `songHealingOot`, `songAwakeningOot`, `songGoronOot`, `songZoraOot`, `songOrderOot` (one OOT
toggle, `RSK_COMBO_MM_SONGS`) and `songZeldaLullabyMm` (MM `RO_CROSS_SONG_ZELDA`). Like OoTMM they have no
effect in the other game except the Elegy's statue in OOT; their use is as items and with Shared Items.

- **OOT (`ComboMmSongs.cpp`):** `RG_COMBO_SONG_*` / `RAND_INF_OBTAINED_COMBO_SONG_*`; recognized by a note ring
  on `OnOcarinaNote` (the Song of Soaring's rules, OOT's song table untouched) during free play: chime, ocarina
  put away, an `OCEFF_WIPE3` flash (Elegy: OoTMM's green time-block flash). Drawn as song notes in MM's colors.
- **Elegy statue in OOT (2026-10-16, `ComboElegyShell.cpp`):** like OoTMM's `Custom_Torch2` (MM's `En_Torch2`), the
  Elegy leaves a statue of Link where he stood: one at a time (a replay moves it), fading in, solid once he steps
  away; it blocks him, holds down switches and can be hookshotted. MM's human shell model (`gElegyShellHumanDL`,
  "@mm:"), a dynamic-id actor (ActorDB, `ACTORCAT_PROP`). Found while testing: an `EnWood02` spawner over the void
  kills itself right after spawning its trees, which then write into its freed memory; the statue reused it and
  crashed. `EnWood02_Destroy` (guarded) now orphans its trees.
- **MM (`MiscBehavior/CrossSongs.cpp`):** `RI_SONG_ZELDA` / `RANDO_INF_OBTAINED_SONG_ZELDA` make MM's leftover
  `OCARINA_SONG_ZELDAS_LULLABY` recognizable through `VB_SONG_AVAILABLE_TO_PLAY` (yielding to the Termina wall
  like the warp songs); its name box (`0x1B72 + 21`) is supplied in `OnOpenText`. In free play MM treats it
  as a generic song event.
- **Shared Items:** `songElegy`, `songHealing`, `songAwakening`, `songZora`, `songOrder`, `songGoron`,
  `songZeldaLullaby`.
- **Shared Goron Lullaby (2026-11-22):** MM's is a two-tier progressive (intro, full) while OOT's copy is one item,
  so, like OoTMM's single Goron Lullaby, the shared copy is the full song in MM. Both MM Progressive Goron Lullabies
  are trimmed; `SharedFamilyDef::mmCopiesPerTier` (2 for this family, 1 for every other) makes the fill, the
  playthrough and `sharedStartingMm` credit MM logic with both copies per OOT copy (`SharedMmCopies`). MM's tier is
  the full song (`QUEST_SONG_LULLABY`; the intro alone is tier 0, so it never raises OOT), and `MM_RaiseSharedTier`
  grants the intro, then the full song.
- **Draw across games:** OOT's copies placed in MM draw MM's song notes; MM's Zelda's Lullaby placed in OOT
  draws OOT's own.

### OOT spells in MM: Din's Fire, Farore's Wind, Nayru's Love (2026-10-11)

OoTMM's `spellFireMm`, `spellWindMm`, `spellLoveMm` and their `sharedSpell*` twins. MM options
`RO_CROSS_SPELL_FIRE/WIND/LOVE`; items `RI_SPELL_*` (`ITEM_COMBO_SPELL_*`, already reserved with icons, names, slots
and form restrictions), owned as `RANDO_INF_OBTAINED_SPELL_*`. They join the trade cycles (Din's: Moon's Tear /
Deeds, Farore's: Room Key / Letter to Mama, Nayru's: Letter to Kafei / Pendant) and are cast from a C button by
human Link (`Combo_CrossItem_TryUse` → `Combo_Spell_Cast`).

**Effects (`mm/2s2h/Rando/MiscBehavior/CrossSpells.cpp`):** OOT's `Magic_Fire` / `Magic_Dark` logic run as combo
state from `Combo_Gear_OnPlayerUpdate` and drawn from an `OnActorDraw` hook on the player, not as actors (MM's actor
table has no slot for them); models are OOT's own (`"@oot:overlays/ovl_Magic_*"`).
- Din's Fire (12 magic): the expanding sphere and screen tint; its cylinder (owned by the player actor) carries
  `DMG_FIRE_ARROW`, like OoTMM, so enemies burn as from a fire arrow. A scene change ends it.
- Nayru's Love (24 magic): `invincibilityTimer = -100` for 1200 frames, the diamond around Link's waist; carries
  over scene changes like OOT's `nayrusLoveTimer`.
- Farore's Wind (12 magic): first cast stores the spot (`Play_SetRespawnData(RESPAWN_MODE_HUMAN, ...)`, which
  MM only initializes). With a point set, casting asks like OOT's (free, as in OOT): "Return to the warp point /
  Dispel the warp point / Exit"; Return transitions with `respawnFlag = RESPAWN_MODE_HUMAN + 1` (Player_Init reads
  `respawn[flag - 1]`), using the point up. Refused where the Song of Soaring is. The point is saved (see Cross-Games
  Farore's Wind). The prompt is a hand-laid `CustomMessage` box polled from `Combo_Spells_OnPlayerUpdate`; Link's
  input is held (`PLAYER_STATE1_20`) while it is up.
- The magic meter: MM leaves it flashing after `MAGIC_CONSUME_NOW` until the caster calls `Magic_Reset` (OOT's Player
  does when a spell ends), and `Magic_Consume` refuses while it flashes, so a second cast in the same scene failed.
  `UpdateMagicReset` puts it back to idle 20 frames after the magic is drained (2026-10-17).
- No casting animation: the effect starts from the C-button press.

**Shared Items:** `spellFire`, `spellWind`, `spellLove`. **Logic:** none. OOT draws MM's copies with its own models.

### OOT tools in MM: Megaton Hammer, Boomerang, Fairy Slingshot, Deku Shield (2026-10-11)

OoTMM's `hammerMm`, `boomerangMm`, `slingshotMm`, `dekuShieldMm` and the `sharedHammer` / `sharedBoomerang` /
`sharedSlingshot` twins. MM options `RO_CROSS_HAMMER/BOOMERANG/SLINGSHOT/SHIELD_DEKU` (Item Pool, default off); items
`RI_HAMMER/BOOMERANG/SLINGSHOT/SHIELD_DEKU`, owned as `RANDO_INF_OBTAINED_*`. Logic and behavior live in
`mm/2s2h/Rando/MiscBehavior/CrossTools.cpp` (C ABI in `CrossGear.h`).

**Held tools ride on MM item actions.** `Player_ItemToItemAction` maps the three `ITEM_COMBO_*` ids for human Link
(`Combo_Tools_ItemAction`), and `Combo_CrossItem_TryUse` lets vanilla `Player_UseItem` take them:
- Megaton Hammer → `PLAYER_IA_SWORD_TWO_HANDED` (the Great Fairy's Sword swings); `func_8083375C` swaps in OoTMM's
  `{ DMG_GORON_PUNCH, 2, 4, 2, 4 }`.
- Boomerang → `PLAYER_IA_11`, OOT's own boomerang action that MM kept and re-pointed at Zora Link's fins. For human
  Link (`COMBO_HUMAN_BOOMERANG`) `func_80830E30` / `Player_UpperAction_12..15` play OOT's animations
  (`link_boom_throw_wait2waitR`, `throwR`, `catch` from OOT's archive; the `waitR` loop is MM's own) and
  `Player_UpperAction_14` spawns one `EnBoom` (left half, no partner: `EnBoom_Destroy` already clears the thrown
  state when it has neither child nor parent) like OOT's `func_808359FC`. `EnBoom_Draw` uses OOT's `gBoomerangRefDL`
  for it. It flies like OOT's boomerang, not a Zora fin (`EnBoom::comboOot` -> `EnBoom_ComboOotFly`, a port of OOT's
  `EnBoom_Fly`, 2026-10-17): straight at a locked-on actor with no outward sweep, OOT's 12 units a frame (8 in MM,
  whose `Actor_UpdatePos` scales speed by 1.5), back after 20 frames, turning back on hitting an actor as well as a
  wall, 1 damage (OOT's) with MM's `DMG_ZORA_BOOMERANG` flag so MM enemies react to it. MM's fin behavior stays for
  water splashes and for not grabbing heart pieces / containers. After the catch, `Player_UpperAction_16` returns
  to the Boomerang's own `Player_UpperAction_11` (MM went to `Player_UpperAction_0`, which never throws again: Zora
  Link throws with B), so it can be thrown again.
- Fairy Slingshot → `PLAYER_IA_BOW`. `func_808305BC` returns `ITEM_COMBO_SLINGSHOT` + `ARROW_TYPE_SLINGSHOT` (MM's
  EnArrow still has the seed) with its own ammo, `RandoSaveInfo::comboSlingshotSeeds` (30 max, OOT's first bullet bag;
  full on grant; JSON `comboSlingshotSeeds`, tolerant). Seeds hit as `DMG_DEKU_BUBBLE` (OoTMM). `Inventory_ChangeAmmo`
  and `Interface_DrawAmmoCount` handle the id. Arrow drops also spawn while the Slingshot is owned (`func_800A7650`)
  and every arrow pickup refills seeds (`Combo_Tools_OnArrowPickup`, both pickup paths in `z_en_item00.c`).
- `Player_UseItem`: pressing a tool's button while holding the MM item sharing its action (or the reverse) switches
  `heldItemId` instead of firing/swinging; the model follows `heldItemId`.

**Inventory:** the three tools join the trade-slot cycles (Hammer: Moon's Tear/Deeds, Boomerang: Room Key/Letter
to Mama, Slingshot: Letter to Kafei/Pendant); their `gItemSlots` entries moved from the Great Fairy's Sword /
Pictograph Box / Bow slots (reserved earlier, never used) to those trade slots.

**Deku Shield:** no inventory item. `Combo_Tools_EquipDekuShield` puts it in an empty shield slot as
`EQUIP_VALUE_SHIELD_HERO` + `RANDO_INF_COMBO_SHIELD_IS_DEKU`; Link burning, or fire (damage effect 1) blocked with it,
takes it away (`Combo_Tools_OnPlayerUpdate`). `Item_Give` of a Hero's/Mirror Shield drops the marker first
(`Combo_Tools_ReplaceDekuShield`), and `IsItemObtainable(RI_SHIELD_HERO)` ignores an equipped Deku Shield. No Shared
Deku Shield: OOT's burns and is re-bought, and a shared one would keep coming back.

**Models (`z_player_lib.c`, guarded):** OOT's own, loaded at runtime from the player's OOT archive; nothing of OOT's
is compiled in. The Hammer and the held Boomerang are OOT's hand-holding-the-tool display lists
(`gLinkAdultLeftHandHoldingHammerNearDL`, `gLinkChildLeftFistAndBoomerangFarDL` + `gLinkChildDL_18580`) cut where
OOT's fist material begins (the first texture named `Gauntlet` / `gLinkChildHandTex`, backed up over its pipe sync /
othermode / texture commands: the same cuts as OoTMM's custom objects). The cut copies the loaded LUS `Gfx` words
(`DisplayListFactory`'s two-word opcodes are skipped as pairs) and is drawn after MM's closed left fist inside a
`G_COMBO_RM_PUSH("oot")` bracket, so its texture/vertex hashes resolve against OOT's archive; the cache holds the OOT
resource and is released from a `CrossRMRegistry` teardown listener. The Slingshot hand, its first-person arm and
string, and the Deku Shield in hand and on the back are whole OOT display lists by "@oot:" path
(`Combo_Tools_*DL`). The slingshot string uses OOT's child offset `{606, 236, 0}` and bend.

**Routed animations (`BenPort.cpp`):** `ResourceMgr_LoadAnimByName` loads `"__OTR__@<game>:"` paths from that game's
ResourceManager inside a `ResourceManagerScope` (the owning factory nested-loads Link animation frame data through the
active RM); a missing one falls back to MM's `link_boom_throw_waitR` so callers never see NULL. OOT and MM Link
animations share the frame layout (22 limbs + face word), as OoTMM relies on.

**Shared Items:** `hammer`, `boomerang`, `slingshot` (OOT `Progressive Slingshot` tier 1 ↔ MM `Fairy Slingshot`).
**Logic:** none, like the other cross-game items. Not ported: OoTMM's hammer shockwave and Snowhead pillar/rusty
switch interactions, boomerang item-fetch tuning, and the Deku Shield icon on the equipment page (it shows the Hero's
Shield).

### Extra child swords: Razor and Gilded Swords in OOT (2026-10-12)

OoTMM's `extraChildSwordsOot`: the Kokiri Sword upgrades like MM's sword. OOT option `RSK_COMBO_CHILD_SWORDS`
(`ComboChildSwords`, default off) adds two `RG_COMBO_PROGRESSIVE_CHILD_SWORD` to the pool. The Kokiri Sword and both
progressive copies resolve in `Item::GetGIEntry` to the next tier (Kokiri Sword → `RG_COMBO_RAZOR_SWORD` →
`RG_COMBO_GILDED_SWORD`), owned as `RAND_INF_OBTAINED_COMBO_RAZOR_SWORD/_GILDED_SWORD`; obtainability stops at the
Gilded Sword. The equipment stays OOT's Kokiri Sword (equip flag, B button, `ITEM_SWORD_KOKIRI`), so everything that
checks for it is unchanged; MM's Razor Sword durability is not ported.

**Gameplay (`soh/soh/Enhancements/combo/ComboChildSwords.cpp`):**
- Damage: `CollisionCheck_ApplyDamage` (guarded) multiplies hits carrying `DMG_SLASH_KOKIRI`, `DMG_SPIN_KOKIRI` or
  `DMG_JUMP_KOKIRI` by 2 (Razor) or 3 (Gilded); zero-damage table entries stay zero.
- Models: `VB_PLAYER_OVERRIDE_LIMB_DRAW` / `_PAUSE` replace child Link's Kokiri-Sword hand and sheath display lists
  (matched by OOT resource name, near and far LOD) with MM's `gLinkHuman*RazorSword*` / `*GildedSword*` by "@mm:"
  path; sheath variants that carry the Deku Shield add OOT's `gLinkChildDekuShieldWithMatrixDL`. A Hylian Shield on
  the back keeps OOT's combined model.
- Icon and name: `gItemIcons[ITEM_SWORD_KOKIRI]` is pointed at MM's Razor/Gilded icon each frame (restored at
  tier 0), and `VB_DRAW_CUSTOM_ITEM_NAME` supplies MM's name texture on the equipment page.

**Logic:** only the Kokiri Sword, as before; the upgrades are out of logic. **Shared Items:** "Shared Kokiri Sword"
(below). OOT's progressive copies placed in MM draw as OOT's Kokiri Sword.

### Shared Kokiri Sword (OoTMM `sharedSwords`) (2026-10-16)

A Shared Items family, `SF_CHILD_SWORDS` (key `childSwords`, CVar `gCombo.Rando.Shared.ChildSwords`, menu label
"Shared Kokiri Sword"): OOT's Kokiri Sword and its two Progressive Kokiri Swords (Extra Child Swords) are three
progressive child swords for both games, and MM's Progressive Swords are trimmed from its pool. The tiers are
Kokiri, Razor, Gilded in both games: OOT's equip flag + `RAND_INF_OBTAINED_COMBO_RAZOR/GILDED_SWORD`, MM's sword
equip value (counting a sword the Takkuri stole, like `ConvertItem`, so a theft isn't undone; the Fierce Deity's
Sword never counts). Raises use `RG_KOKIRI_SWORD` / `RG_COMBO_RAZOR_SWORD` / `RG_COMBO_GILDED_SWORD` and MM's
`RI_PROGRESSIVE_SWORD`. Two-way, so MM's starting Kokiri Sword also gives OOT its Kokiri Sword once both saves
sync (OOT's logic doesn't expect it; that only makes the seed easier).

- **Two OOT names:** `SharedFamilyDef` gained `ootAltName` (here "Kokiri Sword", beside "Progressive Kokiri Sword").
  The trim count, the fill's MM mirror (`CrossWorldRando.h`, `ComboPlaythrough.h`), the shared-item hint lookup
  (`CrossHints.h`), the cross-game suffix (`CrossForeign.h`) and `SharedUntaggedNames` count both names
  (`SharedFamilyOotNameMatches` / `SharedFamilyOotCount`).
- **Needs Extra Child Swords**, like OoTMM: without it OOT has one sword tier and MM would lose its Razor and Gilded
  Swords, so a family with an alt name is only effective when OOT's pool has its main name (the log says "OOT pool
  has no 'Progressive Kokiri Sword', left MM copies alone").

Tested headless: 2/2 seeds pass with it and Extra Child Swords on (2 MM swords trimmed), and with Extra Child Swords
off it stays unshared. In game: OOT raised Kokiri → Gilded, MM raised Kokiri → Gilded.

### OOT items in MM: Stone of Agony, Fairy Ocarina, Short Hookshot, Deku Stick & Nut upgrades (2026-10-12)

OoTMM's `stoneAgonyMm`, `fairyOcarinaMm`, `shortHookshotMm` and `sticksNutsUpgradesMm`. MM options
`RO_CROSS_STONE_AGONY`, `RO_CROSS_OCARINA_FAIRY`, `RO_CROSS_HOOKSHOT_SHORT`, `RO_CROSS_STICKS_NUTS` (Item Pool, default
off). Gameplay in `mm/2s2h/Rando/MiscBehavior/CrossUpgrades.cpp` (C ABI in `CrossGear.h`).

- **Stone of Agony:** `RI_STONE_OF_AGONY` / `RANDO_INF_OBTAINED_STONE_OF_AGONY`. MM already rumbles near secrets
  (`Player_DetectSecrets`); with the option on that rumble waits for the Stone (`Combo_Upgrades_SecretRumble`,
  guarded in `z_player.c`), and each rumble flashes OOT's 24x24 Stone of Agony icon above the rupee counter
  (`OnInterfaceDrawStart`, OoTMM's `Interface_AgonyIconDraw`). Out of logic (OoTMM's `MM_HIDDEN_GROTTOS` trick on).
- **Fairy Ocarina:** a second `RI_OCARINA` in the pool. `ConvertItem` turns the first one (the starting ocarina too)
  into `RI_OCARINA_FAIRY`: MM's own `ITEM_OCARINA_OF_TIME` plus `RANDO_INF_COMBO_OCARINA_IS_FAIRY`, so it plays every
  song (OoTMM's `has_ocarina` counts the Fairy Ocarina) and logic is unchanged. The next `RI_OCARINA` clears the
  marker. While marked: OOT's icon (`gItemIcons[ITEM_OCARINA_OF_TIME]`, swapped each frame and C/D-pad icons
  reloaded), OOT's pause name (`z_kaleido_scope_NES.c`), OOT's `gLinkChildRightHandHoldingFairyOcarinaNearDL` in
  human Link's hand (`Combo_Tools_RightHandDL`, `PLAYER_MODELTYPE_RH_INSTRUMENT`).
- **Short Hookshot:** a second `RI_HOOKSHOT`; the first becomes `RI_HOOKSHOT_SHORT` (MM's Hookshot plus
  `RANDO_INF_COMBO_HOOKSHOT_IS_SHORT`). `ArmsHook_Wait` flies 13 frames instead of 26 (OoTMM's
  `ArmsHook_SetTimerAndParent`) and the first-person reticle uses OOT's Hookshot range (38600 vs 77600); MM's
  Hookshot icon (OOT's until 2026-10-16). MM's logic `HAS_ITEM(ITEM_HOOKSHOT)` (`Logic.h`) ignores a Short Hookshot, so logic needs both copies
  (OoTMM's `can_hookshot`; its `can_hookshot_short` uses are not ported).
- **Deku Stick & Nut upgrades:** `RI_PROGRESSIVE_STICK_UPGRADE` / `RI_PROGRESSIVE_NUT_UPGRADE` x2 each, raising MM's
  leftover `UPG_DEKU_STICKS` / `UPG_DEKU_NUTS` (sticks 10/20/30, nuts 20/30/40) and refilling what is owned. They don't
  grant sticks/nuts themselves. No `sticksNutsUpgradesInitial`.

**Shared Items:** `stoneAgony` (OOT's `QUEST_STONE_OF_AGONY`), `stickUpgrades` + `nutUpgrades` (one menu toggle,
"Shared Deku Sticks & Nuts"; tier = upgrades past the first capacity in both games, OOT's Deku Stick/Nut Bag included).
`hookshot` now holds two MM tiers: with the Short Hookshot, OOT's Hookshot/Longshot pair with MM's Short Hookshot/
Hookshot; without it MM's Hookshot comes with the first copy and the second is ignored there. No Shared Ocarinas yet.
MM's copies placed in OOT draw OOT's own models (`ComboCrossGearNativeOOT`).

### Roc's Feather in MM (Ship of Harkinian's, 2026-10-17)

Item #15 of the 2026-10-13 notes. MM option `RO_CROSS_ROCS_FEATHER` (Item Pool, "Ocarina of Time Gear", default off)
adds `RI_ROCS_FEATHER` (`ITEM_COMBO_ROCS_FEATHER` = `ITEM_C5`, `ITEM_COMBO_MAX` moved to `ITEM_C6`), owned as
`RANDO_INF_OBTAINED_ROCS_FEATHER`. It sits in the Letter to Kafei / Pendant cycle (SoH keeps it with Nayru's Love,
which is in that cycle in MM) and is used from a C button by human Link (adult Link too, under Cross-Games Age).

- **Jump (`mm/2s2h/Rando/MiscBehavior/CrossRocsFeather.cpp`):** a port of SoH's `RocsFeather.cpp`. One use per time in
  the air, back after 3 frames on the ground; SoH's own jump animation (`gPlayerAnim_link_rocs_feather_jump`, a soh.o2r
  asset served through "@oot:"), jump speed 7.0 (7.5 for adult Link), a forward push of 5, the ripple and splash at
  Link's feet and the skip sound; it drops the sidehop/backflip state so ledges can be grabbed. The jump itself is MM's
  jump setup, `func_80834D50` (OOT's `func_80838940`), through a guarded `Combo_Player_Jump` in `z_player.c` that adds
  the floor-jump sound OOT's twin always plays.
- **Icon / name / model:** SoH's `gRocsFeatherTex` and `gRocsFeatherItemNameENGTex` ("@oot:", `CrossItemAssets.h`);
  MM's copy draws SoH's `gGiRocsFeatherDL` by OOT item name, and in OOT it draws OOT's own (`ComboCrossGearNativeOOT`).
- **Shared Items:** `SF_ROCS_FEATHER` (key `rocsFeather`, "Shared Roc's Feather"): needs SoH's Roc's Feather in OOT's
  pool and MM's option. OOT's tier is `RAND_INF_OBTAINED_ROCS_FEATHER`, raised with `RG_ROCS_FEATHER`.
- **Logic:** none in MM, like the other OOT items there.

**Tested (Linux build, 2026-10-18):** headless, Shared Roc's Feather trims MM's copy from the pool, and unshared both
copies are placed ("Roc's Feather (OOT)" / "(MM)"). In game, from a C button in MM: one jump per time in the air (peak
about 31 units over 14 frames, no second use in the air), back after landing.

## Ageless items (OoTMM `items.ageless`) (2026-10-12)

Twelve OOT options, `RSK_COMBO_AGELESS_SWORDS/SHIELDS/TUNICS/BOOTS/STICKS/BOOMERANG/HAMMER/HOOKSHOT/SLINGSHOT/BOW/
CHILD_TRADE/STRENGTH` (`ComboAgeless*` CVars, Logic section of the OOT randomizer menu, default off): OoTMM's
`agelessSwords` ... `agelessStrength`. Each lets Link use that group at either age.

- **In game (`soh/soh/Enhancements/combo/ComboAgeless.cpp`):** SoH's "Timeless Equipment" cheat split per group on
  the same checks. `VB_ITEM_MEETS_AGE_REQ` / `VB_SLOT_MEETS_AGE_REQ` handlers map item ids / inventory slots to
  their group (bow covers the magic arrows and quivers, slingshot the bullet bags, child trade the whole child trade
  slot including masks and the MM masks). `CHECK_AGE_REQ_EQUIP` (`z_kaleido_scope.h`, guarded) also asks
  `Combo_Ageless_Equip(type)`, since its `VB_PLAYER_MEETS_AGE_REQ` carries only the age; `Player_GetStrength`
  (guarded) returns the full upgrade with ageless strength. Models are the game's per-age ones, as with the cheat.
- **Logic (`Logic::CanUse`, guarded):** the `// || HookshotAsChild` placeholders become `|| ctx->GetOption(...)`.
  Region rules that pair an explicit age with the item (`IsAdult && logic->CanUse(RG_HOOKSHOT)`, ~100 of them) are
  left alone, so logic under-credits ageless items there rather than assuming a child can make an adult-only reach.
- **Not ported:** `agelessGFS` (OOT has no Great Fairy's Sword) and `agelessSoaring` (ComboShip's Song of Soaring in
  OOT already works and is in logic at both ages).
- **Child Link's gear (2026-10-16):** child Link now wears what he can use.
  - Iron and Hover Boots, and Silver and Golden Gauntlets, use OoTMM's child-sized meshes
    (`soh/soh/Enhancements/combo/ComboChildGearMeshes.c`). The boots are the same meshes MM's human Link wears; the
    gauntlets are OoTMM's `DrawChildGauntlets`. They are drawn in `Player_DrawImpl` (`z_player_lib.c`, guarded), with
    OOT adult Link's textures and the cosmetics editor's gauntlet colors. The Goron Bracelet shows only at bracelet
    strength.
  - An adult sword (Master Sword, Giant's Knife, Biggoron's Sword) with no shield or the Deku Shield: OOT drew its
    swordless child models, so the sword was missing from his back. With SoH's "Show Age-Dependent Equipment" he now
    wears adult Link's sheath (moved and scaled like SoH's other adult gear when "Scale Adult Equipment as Child" is on)
    with the Deku Shield over it; without it, his own sheath, matching the Kokiri Sword model in his hand
    (`OverrideChildAdultSwordSheath`, `ComboAgeless.cpp`, through `VB_PLAYER_OVERRIDE_LIMB_DRAW`). The Hylian and
    Mirror Shield cases were already handled by SoH. The pause-menu Link is unchanged.

## Cross-Games Farore's Wind (OoTMM `crossGameFw`) (2026-10-12, a point per game 2026-10-17)

MM option `RO_CROSS_GAME_FW` (Item Pool, under Farore's Wind; it needs `RO_CROSS_SPELL_WIND`). Each game keeps its own
Farore's Wind point, and casting in one game offers to warp to the other game's point (the teleport songs'
`Combo_RequestCrossSwitch`), spawning there and using that point up. **Deviation:** OoTMM has one point across both
games (setting it in one game replaces the other's); ComboShip keeps both and asks which one, as requested.

What casting does (the same in both games; "here" is the game cast in, "there" the other one):

| Points | Prompt | Choices |
| --- | --- | --- |
| none | none | sets a point here (spends magic) |
| here only | "Warp to the warp point?" (OOT: its own box) | Return / Dispel / Exit |
| there only | "There is a warp point in Hyrule/Termina." | Warp to Hyrule/Termina / Set a warp point here (spends magic) / Exit |
| both | as "here only"; Return then asks "which point?" | Termina / Hyrule (each game lists its own first) |

Opening a prompt is free, like OOT's. Dispel only clears this game's point.

- **Protocol (`combo/rando/CrossFw.h`):** each DLL exports `<GAME>_ComboFw(op)` on its own save (state, the point's
  entrance, arm the arrival, clear a legacy marker) and takes a peer callback from the launcher
  (`<GAME>_SetComboFwPeer`) that forwards to the other game while both halves of the slot are resident
  (`combo/ComboShip.cpp`). Dormant writes persist immediately, like dormant item grants. `CFW_MARK_CROSS` is a no-op
  now; a "lives over there" marker saved by the one-point version (`CFW_CROSS`) reads as no point and is dropped.
- **MM (`CrossSpells.cpp`):** the point lives in the save (`RandoSaveInfo::comboFwState` / `comboFw`, JSON
  `comboFwState` / `comboFw`, tolerant), with or without the option. `FwPrompt` drives the boxes (`CustomMessage`,
  laid out by hand: `\x11` new line, `\xC2` / `\xC3` choices). `title_setup.c` (guarded) calls
  `Combo_MM_ApplyFwArrival` after a cross arrival: entrance, `respawn[RESPAWN_MODE_HUMAN]` and `respawnFlag` from the
  point.
- **OOT (`soh/soh/Enhancements/combo/ComboCrossFw.cpp`):** OOT's own point is `gSaveContext.fw` as always.
  `z_player.c` (guarded): `Player_UseItem` / `Player_ActionHandler_13` open the prompt when only Termina has a point,
  and `Player_Action_8085063C` shows `TEXT_COMBO_FW_THERE` (Termina only) or OOT's own box, then `TEXT_COMBO_FW_WHICH`
  after Return when both exist (`OnOpenText` hooks load the `CustomMessage`s). "Set a warp point here" runs OOT's normal
  cast (`func_8083AF44`), so magic and the point work as vanilla. OOT's two-choice box only indents lines from the
  third on, so the "which point?" question takes two lines. `title_setup.c` calls `Combo_OoT_ApplyFwArrival`:
  `respawnFlag` 3 with `respawn[RESPAWN_MODE_TOP]` from the point, like OOT's own return. OOT stores its point from the
  room-entry respawn (`fw.pos = respawn[RESPAWN_MODE_DOWN]`), so arriving from Termina lands there, as OOT's own return
  from another area does.
- **Not ported:** OoTMM keeps one point per age; SoH already keeps OOT's per age, MM keeps one.
- **Known:** a point set while standing in the Clock Tower's doorway in South Clock Town respawns Link on the door's
  exit, which carries him back to Hyrule (`SCENE_INSIDETOWER` spawn 1 is the way back).

Also: MM's `title_setup.c` now includes `consolevariablebridge.h` for its Remember Save Location `CVarGetInteger`
(an implicit declaration clang rejects).

## Cross-Games Age (OoTMM `crossAge`) (2026-10-12)

Majora's Mask played at Ocarina of Time's age. The setting is the MM option `RO_CROSS_GAME_AGE` (Item Pool tab,
"Cross-Games Age"); the sections below cover the setting, the adult model, the age requirements and the logic.

### Cross-Games Age: the setting (2026-10-12)

- **Entering Termina:** when Link crosses from Hyrule (the Happy Mask Shop, a teleport song, Cross-Games Farore's
  Wind), the launcher passes OOT Link's age (`SOH_ComboLinkIsAdult` -> `MM_SetComboEntryAge`) and MM takes it as it
  loads the save (`Combo_AdultLink_ApplyEntryAge` in `title_setup.c`). Resuming a slot last saved in MM keeps the age
  MM was saved at (as OoTMM, whose MM save carries the age). The age lives in the MM save
  (`shipSaveInfo.rando.comboLinkAdult`).
- **Per-age loadout (OoTMM `Age_SwapEquipmentMm`):** each age keeps its own C buttons and worn OOT boots and tunic
  (`comboAgeLoadout[2]`). The first visit at an age starts from the other age's buttons. On restore each button
  re-reads its inventory slot (bottle contents, a traded-away deed), except the OOT items that share MM's cycling
  trade slots, which are never used up. Masks, OOT masks and transformations come off on an age change.
- **Logic:** the fill reads the same option (the menu's choice for the dump and file creation; the save's afterwards),
  so the adult pass and the age requirements switch on with it.
- The developer CVar `gCombo.Dev.MmAdultLink` still forces adult Link (and the age system) for testing.

Tested in game: entering MM from adult OOT Link draws adult Link; swapping ages restores each age's C buttons (two
OOT items on the same trade slot stay distinct) and Iron Boots. Headless: on with all "Any age" and with three
adult-only items passes; the same without OOT's Song of Soaring fails with the hint; off passes as before.

### Cross-Games Age: adult Link in MM (2026-10-12)

Human Link can be OOT's adult Link (`mm/2s2h/Rando/MiscBehavior/AdultLink.{h,cpp}`), read when the player actor is
created (`Player_Init`, human form only, `Combo_AdultLink_IsAdultAge`).

- **Body:** MM's Fierce Deity skeleton is OOT's adult skeleton limb for limb (FD is drawn at 1.5x), so adult Link runs
  on it at human Link's scale with MM's animations. `Player_Init` (guarded) takes that skeleton and an age-properties
  entry built from FD's (OOT adult Link's vectors, voice, surface sounds and animations) with OOT's adult sizes, the
  same values OoTMM writes. `Player_GetHeight` (z_actor.c) returns OOT's adult 68; the leg IK and foot tables use FD's
  rows, which equal OOT's adult ones.
- **Model (z_player_lib.c, guarded):** `Player_DrawImpl` wraps the limb override: whatever MM picks per limb becomes
  OOT adult Link's display list ("@oot:" routing to `object_link_boy`, near/far by LOD), with OOT's adult eyes and
  mouth on segments 0x08/0x09 and the tunic as the environment color (Kokiri, Goron, Zora). First-person aiming uses
  OOT's own first-person arms, including the right forearm MM leaves out.
- **MM gear:** as on OoTMM's adult Link, he carries MM's own gear. MM's human item hands are a call to the closed fist
  and calls to the item; they are rebuilt with OOT adult Link's fist and the item 1.25x bigger. Sheaths and back
  shields are 1.25x bigger too. The Ocarina is OOT's adult hand holding the Ocarina of Time. Sword reach follows
  OoTMM's adult values (4000 Kokiri/Razor, 5500 Gilded/Great Fairy's Sword). The bow string is OOT's adult one.
- **Masks:** MM's masks and the OOT masks (Gerudo, Skull, Spooky) are scaled 1.25x in head space, OoTMM's adult mask
  matrix (`mm_adult_link_mask_mtx.bin`). Under hat-like masks (Bunny Hood, Kafei's Mask, Postman's Hat, Captain's
  Hat) his long cap is hidden.
- **OOT gear:** Iron and Hover Boots are OOT's adult boot meshes (same skeleton, same limb matrices). Silver and
  Golden Gauntlets draw OOT's gauntlet plates (open or closed per hand). Bottles use OOT's adult bottle glass,
  tinted by its contents.
- **Cross-game tools:** the Megaton Hammer is OOT adult Link's own hammer hand. The Boomerang, Slingshot, Deku Shield
  and Fairy Ocarina (child items in OOT) are cut out of OOT child Link's meshes and drawn in adult Link's fist. The
  Slingshot mesh draws the hand first, so its cut drops only the hand's triangles. In first person the Slingshot uses
  OOT adult Link's bow hand without the bow (as OoTMM does), and its string stretches up to OoTMM's adult 1.65.
- **Fixes (2026-10-16):**
  - *Tunic color:* MM's sword, sheath and shield lists set their own environment color, which OOT's tunic is shaded
    with, so a limb drawn after them could come out the wrong color (a player's Goron Tunic chest turned black with the
    Mirror Shield and Razor Sword, likely with a sheath mod installed). Every MM gear list built for adult Link now ends
    by restoring the tunic color (`sTunicEnvDL`, rewritten each frame), and so does the shield on his back
    (`Combo_AdultLink_RestoreTunicColor`).
  - *Items held overhead:* the rando's get-item model (`CustomItem.cpp`) sat at human Link's height, in front of adult
    Link's face; it now uses adult heights (72 in the get-item pose, 68 for quick pickups).
  - *Riding Epona:* MM's riding animations put adult Link's hips 12.7 units higher than human Link's, so he floated
    over the saddle; he now sits 12.7 lower while riding and when mounting (`Combo_AdultLink_RiderDrop`, `z_player.c`).
    Epona is still MM's young horse (OoTMM swaps in its own adult Epona).
  - *First person:* the Bow and Hookshot are MM's own in adult Link's fist, as in third person, instead of OOT's
    adult first-person bow and hookshot hands.
- **Known gaps:** a held Deku Stick and the transformation-mask cutscene items keep MM's child placement. The
  All-Night and Kamaro masks fit closely enough that adult Link's face shows through at the edges.

### Cross-Games Age: MM age requirements (OoTMM `items.mmAgeRequirements`) (2026-10-12)

OoTMM's "<item> requires Child Link / requires Adult Link" pairs and "Random MM Age Requirements", as one MM option per
item: `RO_AGE_REQ_<item>` (Any age, Child only, Adult only, Random; `RandoOptionAgeReq`). The 63 items, in OoTMM's
order, are `mm/2s2h/Rando/MiscBehavior/AgeReqList.h` (an X-macro shared by the option enum, the option table and the
menu). The module is `AgeRequirements.{h,cpp}`.

- **Only with an adult Link:** the requirements apply, and the menu card (Item Pool tab, "Age Requirements (MM)")
  shows, only while MM can have an adult Link (the Cross-Games Age setting: `Combo_AdultLink_AgeSystemOn` for a
  save, `Combo_AdultLink_AgeSystemConfigured` for the menu before one exists). A save created without it stores "Any age" for every item, so no seed can ask for an age
  MM can't reach.
- **Random:** resolved when the save is created (native `OnFileCreate` and the combo `MM_InitRandoSaveFile`, with the
  seed), with OoTMM's solver (`randomizeMmAgeRequirements`): each random item gets a coin flip for its preferred age,
  and a backtracking search keeps OoTMM's dependencies (Deku Mask with the Swamp Title Deed, Goron Mask with the
  Mountain Title Deed and the Powder Keg, Zora Mask with the Ocean Title Deed, Strength with the Powder Keg; the
  Powder Keg may follow either the Goron Mask or Strength when those two differ). Items outside the pool (an OOT item
  whose option is off) aren't restricted. Its own random stream (splitmix64 from the seed), so it doesn't shift the
  seed's other rolls; the combo logic will call `Rando::AgeReq::Resolve` with the same seed to agree with the save.
  If no assignment fits, the random items stay unrestricted (OoTMM throws).
- **In game:** an item for the other age is greyed out like an item the current form can't use
  (`VB_ITEM_BE_RESTRICTED`: C buttons, D-pad and pause menu). OoTMM refuses to equip it instead; ComboShip lets it be
  assigned, unusable. The Fairy Ocarina and Short Hookshot share the Ocarina of Time and Hookshot slots, so the slot
  follows whichever one Link has. Elemental arrows count while drawn (`ITEM_BOW_FIRE` etc.). Strength upgrades at the
  wrong age count as none (`Combo_Gear_GetStrength`).
- **Minigames:** like OoTMM, the Town and Swamp Shooting Galleries and Honey & Darling (bombchus, bombs, bow by day)
  refuse Link at the wrong age, with their own "no bow" / wrong-form lines (`COMBO_AGE_OK` in `z_en_syateki_man.c`
  and `z_en_fu.c`).
- **Not ported yet:** OoTMM also refuses Romani's ranch defense, Cremia's cart escort and Koume's boat archery at the
  wrong bow age (these lend Link the bow, so they need new dialogue), and drops no arrows or seeds when the Bow or
  Slingshot belongs to the other age.
- **Random dependency added by ComboShip:** elemental arrows share the Bow's age (OoTMM can roll a child Bow with adult
  Light Arrows, which no age can shoot).

### Cross-Games Age: age-aware MM logic (2026-10-12)

The combined fill's MM oracle (`Combo_MM_Rando_GetReachableChecks`, `mm/2s2h/BenPort.cpp`) now explores Termina once
per age Link can be in it, as OoTMM's pathfinder does:

- **Child** always (the Happy Mask Shop link is child-only in OOT, as in OoTMM). **Adult** when MM can have an adult
  Link, OOT reports that adult Link can play the Song of Soaring (`CW_OOT_OUT_ADULT_SOAR`: Soaring owned and an adult
  region reached; fed to MM as `kCwOotAdultSoaring`, `combo/rando/CrossWarpLogic.h`) and an owl statue is active to
  land on. That is OoTMM's only adult route too (`"MM SOARING"` from OOT's `GLOBAL` area).
- Regions and their times are tracked per age; MM events are shared (the world remembers them); a check counts when
  either age reaches it. `HAS_ITEM`, the trade-item flags (`HAS_TRADE_ITEM`) and the OOT masks in MM logic only count
  an item at an age its requirement allows (`gComboLogicAge`, `Combo_AgeReq_LogicAllowsItem`; an O(1) table, since
  `HAS_ITEM` runs on every item test). Outside the fill, `gComboLogicAge` is -1 and Link's real age is used.
- **Owls:** unshuffled owl statues aren't items, so the oracle never owned one. With the age system on, an owl is
  activated in the search once its statue's check is reachable (at either age), like hitting it in game, and the
  adult pass starts as soon as one is. The oracle's save state is wiped per query, so this never leaks between
  searches.
- **Same "Random" as the save:** the oracle resolves the age requirements with the attempt's combo seed
  (`Rando::AgeReq::Resolve` in `Combo_MM_Rando_Reset`), the same call `MM_InitRandoSaveFile` makes.
- **Failure hint:** the MM dump carries `ageNeedsAdult` (some item is adult-only or Random); if the fill then fails
  without ever getting adult Link into Termina, the error says so and names the Song of Soaring routes.
- Off (no adult Link), every requirement is "Any age", no adult pass runs and the owned lists and memo keys are
  unchanged, so existing seeds generate as before.

Tested headless: off and all-"Any age" pass; Bow/Hookshot/Gibdo Mask adult-only passes (the adult pass runs); the
same with OOT's Song of Soaring removed fails with the hint; a Random subset (non-transformation masks, Bow, Hookshot,
Bombchu) passes 3/3. Randomizing every item at once usually can't be beaten (e.g. both ocarinas child-only leaves
adult Link no songs), as in OoTMM.

## Ship of Harkinian's randomizer settings in MM (2026-10-16)

Four of SoH's randomizer settings, which 2Ship's randomizer didn't have, ported to MM's. Each is a new MM rando
option (`gRando.Options.RO_*`, appended to `RandoOptionId` since save arrays are positional) and follows the seed:
it is read from the save's `randoSaveOptions`, so the combined fill's MM oracle and the save agree. New items and
RandoInf flags are appended too. Shared header: `mm/2s2h/Rando/MiscBehavior/SohSettings.h`.

### Shop prices (SoH's shopsanity prices)

**What:** Rando → Check Pool → World & NPCs, under Shops / Tingle Maps: "Shop Prices" with SoH's modes for every
shuffled shop item and Tingle map. Random (2Ship's own 0-199 roll for every check) stays the default and keeps the RNG
stream, so default seeds are unchanged.

- Vanilla: MM's prices, read from its shop messages (the Goron Shop's winter ones; Tingle's 5/20/40).
- Cheap Balanced / Balanced: SoH's tables (0-95 / 0-295 in steps of 5).
- Fixed / Range: in steps of 5 rupees.
- Set By Wallet: weights for free, the starting wallet (1-99), the Adult's (100-200), the Giant's (201-500) and the
  Tycoon's (501-999) Wallets. MM has no "no wallet", so SoH's no-wallet/child weights become free/starting.
- Affordable (not Fixed): the cheapest price of the wallet a roll needs (0, 5, 100, 205, 505).
- Prices are capped at the biggest wallet in the seed (999 with the Tycoon's Wallet shuffled, else 500), and
  `CAN_AFFORD` (Logic.h) now asks for the Giant's Wallet up to 500 and the Tycoon's past it (it assumed 200 max).

`mm/2s2h/Rando/Logic/ShopPrices.cpp` (`RollCheckPrice`, called where `GeneratePools` rolled `Ship_Random(0, 200)`).

### Infinite Upgrades

**What:** Rando → Item Pool → Abilities & Upgrades: Off / Progressive / Condensed Progressive (it replaces the "Coming
Soon" placeholder). Progressive adds one more copy of each upgrade to the pool; the copy past the last tier is its
infinite item. Condensed adds none: the copy after the first tier is already infinite (for the Deku Stick & Nut
Upgrades, whose first tier is MM's own capacity, the first upgrade). Families: bomb bag, quiver, wallet, magic, Bombchu
Bag, and the Deku Stick & Nut Upgrades when those are on.

An infinite item also raises its upgrade to the last tier (a skipped Condensed tier never leaves logic or capacity
behind); owned, the ammo / magic / rupees stay full every frame and the ammo count is hidden on C and D-pad buttons
and in the pause menu (the B button keeps it for minigame ammo). `ConvertItem` gives the infinite item through
`Rando::InfiniteUpgradeFor`, before the tier switch. `mm/2s2h/Rando/MiscBehavior/InfiniteUpgrades.cpp`.

### Bombchu Bag

**What:** Rando → Item Pool → Abilities & Upgrades: None / Single Bag / Progressive Bags. With a bag on, bombchus
need it and the bomb bag stops carrying them (`GiveItem`, the oracle's `GiveItemForOracle`, `InfiniteUpgradesGive`).
Single: one bag holding 40. Progressive: three bags holding 20, 30 and 40 (MM's bomb bag sizes). Owned tiers are
`RANDO_INF_OBTAINED_BOMBCHU_BAG_*`; a bombchu in the inventory without one (a starting Bombchu) counts as the first.
The bag is drawn as OOT's Bombchu Bag (`MM_DrawOOTItemByName`), as is the infinite one, like SoH.

**Vendored:** bombchu capacity was the bomb bag's everywhere, so these ask `Combo_Rando_BombchuCapacity()`:
- `mm/src/code/z_parameter.c` — `Item_Give` (bombchus and refills; refills need the bag), `Inventory_ChangeAmmo`,
  `Item_CheckObtainabilityImpl` (refills need the bag, not a bomb bag), and the HUD's full-ammo color.
- `mm/src/overlays/kaleido_scope/ovl_kaleido_scope/z_kaleido_item.c` — the pause menu's full-ammo color.
- `mm/src/overlays/actors/ovl_En_GirlA/z_en_girla.c` — `EnGirlA_CanBuyBombchus` (unshuffled Bomb Shop bombchus).

`mm/2s2h/Rando/MiscBehavior/BombchuBag.cpp`. Not combined with the Shared Bombchu Bags family, which keeps its own
behavior (OOT's bag grants MM's bombchus).

### Key Rings

**What:** Rando → Item Pool → Dungeon Items, under Small Keys: Off / Random / Count / Selection, as in SoH. A temple's
key ring replaces all of its small keys in the pool (`ApplyKeyrings`, `GeneratePools`) and gives them at once: the
found count logic reads (`foundDungeonKeys`) goes to the temple's total and the keys in hand grow by the difference,
so the Song of Time keeps restoring them. Random/Count pick temples with the seeded RNG and write them back into
`RO_KEYRINGS_*`. Vanilla or Start With small keys ignore it (no keys to replace). Own Dungeon confines a ring to its
temple (`PlacementConstraints.cpp`). `mm/2s2h/Rando/MiscBehavior/Keyrings.cpp`.

Drawn like OoTMM's key rings (2026-10-27, `DrawKeyring` in `DrawItem.cpp`): OoTMM gives every key ring the plain silver
small key, with no temple emblem. Its `gi.yml` `MM_KEY_RING_*` entries draw `[SMALL_KEY, 0]` from MM's
`object_gi_key`, and `drawgi.c`'s `DrawGi_CustomSmallKey` colors it prim 255,255,255 / env 60,80,90, which are the
colors MM's `gGiSmallKeyDL` already sets. So the key ring is MM's own generic small key get-item model
(`GetItem_Draw(GID_KEY_SMALL)`). Before, it was the temple's emblem key fanned out three times. Checked in game: the
Woodfall key ring draws the silver key, next to the Woodfall small key's pink emblem key.

### Stick / nut capacity kept on the first pickup

**Vendored:** `mm/src/code/z_parameter.c` `Item_Give` set the stick / nut upgrade back to tier 1 whenever Link had
none in his inventory, so a capacity upgrade (Deku Stick & Nut Upgrades, Infinite Upgrades) found before the first
stick or nut was lost. With `COMBO_BUILD` it only sets tier 1 when there is no tier yet.

Tested in game: tier-by-tier conversion and grants for every family in both modes, the HUD hiding the ammo counts,
both bag modes, key rings (4/4 keys from 1/4), the bombchu bag and key ring models; pools and prices for every mode
(`GeneratePools` on a live save); headless `comborando`: 3/3 seeds pass with Set By Wallet prices, Tycoon's Wallet,
Progressive Infinite Upgrades, Progressive Bags, Random key rings and the stick & nut upgrades all on.

## Strength upgrades on human Link in MM, and MM colors for OOT's Link models (2026-10-17)

**Strength (`CrossGear.cpp` `Combo_Gear_DrawStrength`):** with OOT strength in MM (`RO_CROSS_STRENGTH`), human Link
now wears what he owns, as in OoTMM's MM `Player_Draw` (`DrawGauntlets` / `DrawChildGauntlets`):
- Goron's Bracelet: OOT child Link's own bracelet (`gLinkChildGoronBraceletDL`, "@oot:" routed).
- Silver / Golden Gauntlets: OoTMM's child-sized plates (`CrossGearGauntlets.c`, ported from OoTMM's
  `common/gauntlets.c` + `gauntlets.vtx.inc`; textures are OOT adult Link's), tinted with the cosmetic editor's
  "Silver/Golden Gauntlets (OoT)" colors; the gem's color is a sub-list rewritten each draw.
- Adult Link (Cross-Games Age) keeps OOT's adult gauntlets (`AdultLink.cpp`) and, as in OOT, no bracelet.

Drawn from `Player_DrawImpl` (`mm/src/code/z_player_lib.c`, guarded) after the boots, with the same limb matrices.

**Colors (`CrossGearColors.cpp`, `BenGui/CosmeticEditor.cpp`):** new MM cosmetic options, beside "Adult Link Tunic"
and the gauntlet colors: Adult Link Hair, Adult Link Linen, Adult Link Boots, Goron's Bracelet (OoT), Gauntlets Gem
(OoT). SoH colors these by patching OOT's display lists in place; MM draws the same lists from OOT's archive, so that
would recolor OOT's Link too. Instead, while one of these options is set, MM draws its own copy of the list with SoH's
patches applied at SoH's command indices (`gsDPSetPrimColor` / `gsDPSetGrayscaleColor` / `gsSPGrayscale`), inside a
`G_COMBO_RM_PUSH("oot")` bracket so the copy's references still resolve in OOT's archive. Unset, MM draws OOT's list,
so the color follows OOT's cosmetic editor as before. Copies are dropped on the CrossRMRegistry teardown; custom
(mod) models are left alone, like SoH. Hooked in `Combo_AdultLink_RemapLimb` (every adult limb), the adult gauntlet
hand plates, and the child bracelet.

Tested in game: the bracelet and both gauntlets on child Link; adult Link with every new color set (hair, linen,
boots, gauntlets); the bracelet and gem colors on child Link.

## Majora's Mask title screen + file select (2026-10-17)

Item #27 of the 2026-10-13 notes. Settings > "Title & File Select" (`gCombo.FrontEnd`: 0 = Ocarina of Time's, the
default; 1 = Majora's Mask's). Read by the launcher at startup and whenever a game goes back to its title screen.

**Design.** MM's title screen and file select are the front end, but every file action is still carried out by OOT's
file select, so the slot/seed machinery is unchanged: MM picks, OOT loads or creates.
- **Startup (`combo/ComboShip.cpp`):** after the eager MM boot, the loop enters MM first with no file
  (`MM_ResumeGame(-1)`: Setup -> logo -> title -> file select) instead of `SOH_RunMain`. OOT is booted only when a file
  is picked (`SOH_ResumeForeground` + `SOH_RunMain`).
- **Load (`z_file_choose_NES.c` `FileSelect_LoadGame`, guarded):** with the front end on, MM records "load slot N"
  (`Combo_MM_FrontEndOpenFile`) and its loop ends at the next frame start (return kind 3,
  `MM_TakeComboFrontEndAction`). The launcher passes it to OOT (`SOH_SetComboFileSelectAction`); OOT's `TitleSetup` goes
  straight to `FileChoose_Init` while one is pending, and `FileChoose_Main`'s first frame runs `FileChoose_LoadGame` on
  that slot (`Combo_RunFileSelectAction`). From there it is a normal OOT file-select load: slot bind, and
  `Combo_ResumeMMIfLastSavedThere` takes the player to MM when the slot was last saved there.
- **New file (`z_file_nameset_NES.c`, guarded):** MM's name entry confirms "create slot N named X" instead of
  `Sram_InitSave`. It needs a combo seed: the launcher reloads the remembered one first (`Combo_FrontEndSeedReady`),
  otherwise MM shows a notification and the name entry stays open. OOT copies the name into the slot's meta info and runs `Sram_InitSave` as its own name entry does, which fires
  the launcher's new-save handling (MM save, seed bind), then loads the slot. 2ship's New File Setup screen (preset /
  vanilla or rando / seed) is skipped (`NewFileSetup.cpp`): combo files take the ComboShip seed.
- **Copy / erase:** erase already wiped both saves and the slot (`gMMComboDeleteForeignSave`); copy now copies the whole
  slot too (`z_file_copy_erase.c` -> `Combo_FrontEndCopy` -> `Combo_CopyContainer`).
- **Generation:** the ComboShip menu's Generate is allowed on MM's file select too (`SOH_IsOnComboFileSelect`), and MM's
  file select drives the main-thread finalize each frame (`Combo_MM_FrontEndFileSelectFrame` -> `SOH_PollComboFinalize`).
  While a seed generates MM's file select ignores input: the MM reachability searches borrow MM's `gSaveContext`.
  `SOH_PollComboFinalize` / `SOH_RequestComboReload` now run inside OOT's ResourceManager scope, since MM's is the
  active one there.
- **Back to the title:** a reset or owl-save quit in MM (return kinds 1/2) re-enters MM's title instead of OOT's; OOT
  reaching its own `TitleSetup` (a reset, the credits) asks the launcher (`Combo_FrontEndTakeTitle`), which parks OOT
  and enters MM's title.
- **File names (`combo/ComboFileNames.h`):** the two games share the characters but not their codes: MM (and OOT's PAL
  order) keep A-Z at 0x0A and space at 0x3E, while OOT on an NTSC ROM keeps A-Z at 0xAB and space at 0xDF. OOT's name now
  goes into a new MM save converted (`SOH_GetCurrentPlayerName`; before this every NTSC-made file's MM name was blank),
  MM's name entry's name goes into OOT converted back, and MM's file select shows the OOT file's name
  (`ComboFixupReadSave` in MM's `SaveManager.cpp`), so files made before the fix show their names too.
- **"ZELDA3" marker:** combo MM saves come from `Sram_InitNewSave`, which leaves MM's file marker empty, so MM's file
  select read every slot as empty. `ComboFixupReadSave` stamps it on read.
- **No empty slots from opening it:** MM's file select clears every empty slot when it opens (a null write of the MM
  section). A null write to a slot with no container on disk is now a no-op (`Combo_WriteGameSave`), instead of making
  an empty `fileN.combosav`.
- **First OOT boot after the front end:** OOT's window "running" flag was still off, so OOT quit on its first frame;
  `SOH_ResumeForeground` turns it back on.

**Tested (Linux build, 2026-10-18):** MM title and file select with three slots; loading an MM-last slot resumes MM, an
OoT-only slot goes to OOT; a reset from MM and from OOT both return to MM's title; Generate from MM's file select
finalizes; a new file from MM's name entry ("Ab2.") is created with the seed, starts in Link's house, and its name shows
on MM's file select and in both games' saves; Copy duplicates the whole slot (both games and the seed); Erase removes
the slot and leaves no file behind; the Mask Shop still switches to MM in a two-game seed loaded this way.

## Cosmetics for the cross-game gear (2026-10-26)

Each game's cosmetic editor now covers the other game's gear that Link uses there, where the gear's own game has a color
for it.

**MM's editor (Link group), OoT's tools in MM:** "Boomerang Body (OoT)", "Boomerang Gem (OoT)", "Slingshot String (OoT)",
"Hammer Head (OoT)", "Hammer Handle (OoT)" (`Player.Oot*`), SoH's own Equipment colors. They go through
`CrossGearColors.cpp`, as the adult Link / bracelet colors do: SoH's patch points, index for index (`gBoomerangDL` 39/23,
`gLinkChildLeftFistAndBoomerangNear/FarDL`, `gLinkChildSlinghotStringDL` 9, `gLinkAdultLeftHandHoldingHammerNear/FarDL`
38/18). Unset, MM draws OOT's own colors.
- The flying Boomerang (`z_en_boom.c`) draws `gBoomerangDL` (what OOT's `gBoomerangRefDL` calls) through
  `Combo_Gear_Recolor`; so do the slingshot string and adult Link's hammer hand (`CrossTools.cpp`).
- The held Hammer and Boomerang are cut copies of OOT's hand lists (`CutOotDL`). `Combo_Gear_RecolorCopy` rewrites
  their patch points every draw, with MM's color or OOT's current command. Before, the copy froze whatever OOT color
  was set the first time the tool was drawn.
- Not covered at first: the Slingshot body (SoH's own option is disabled), and gear SoH has no color for (boots, Deku
  Shield, masks, spells, Roc's Feather). See "Cosmetics for the rest of OOT's gear" below. The get-item models keep
  following OOT's editor.

**OOT's editor, MM's gear in OOT:**
- Trails: "Razor Sword (MM)" / "Gilded Sword (MM)" (`Trails.RazorSword` / `GildedSword`, MM's own Razor/Gilded Sword
  Trail). The upgraded Kokiri Sword uses its tier's trail color when set (`Combo_ChildSwordTrailColor`, called from
  `z_eff_blure.c`), else the Kokiri Sword's.
- Equipment: "Blast Mask (MM)", "Stone Mask (MM)", "Kamaro's Mask (MM)". MM has no colors for them, so this is a tint
  over the whole worn mask (grayscale + color around MM's mask list, `ComboMmMasks.cpp`); unset, MM's colors.

**Cosmetics sync (`ComboCosmeticsSync.cpp`):** with "sync" on, OOT's Boomerang, Slingshot String and Hammer colors fill
MM's "(OoT)" rows, and OOT's Razor/Gilded trail rows fill MM's Razor/Gilded Sword Trail.

**Tested (Linux build, 2026-10-26):** in MM with "Hammer Head (OoT)" red, "Boomerang Body (OoT)" blue and "Slingshot
String (OoT)" green: the held Hammer's head is red, the held and the thrown Boomerang are blue (gem unset, so OOT's
pink), and the Slingshot's string is green. In OOT with "Stone Mask (MM)" red, the worn Stone Mask is red, and MM's gray
stone again once the color is reset. Not checked in game: the Razor/Gilded trail colors, the mask tint on the Blast and
Kamaro's Masks, the cosmetics sync rows.

## Cosmetics for the rest of OOT's gear (2026-10-26)

Follows "Cosmetics for the cross-game gear": every piece of OOT gear Link can wear or hold in either game now has a
color, in OOT's editor and (as a "(OoT)" row) in MM's.

**OOT's editor, Equipment group (new rows, `ComboGearCosmetics.cpp`):** Iron Boots, Hover Boots, Deku Shield,
Slingshot Body, Keaton / Skull / Spooky / Goron / Zora / Gerudo Masks, Mask of Truth, Roc's Feather.
- The Deku Shield and the Slingshot share Link's hand and sheath lists, so their color is the PRIM color of their own
  material (SoH's `PATCH_GFX`, like the gauntlets), with the hand's following PRIM put back to white: child Link's
  fist/shield/sheath Near/Far lists, `gLinkChildDekuShieldDL`, the slingshot hand and first-person arm lists, and the
  get-item models (`gGiDekuShieldDL`, `gGiSlingshotDL`). The Slingshot row replaces SoH's disabled "Slingshot Body".
- The boots, the masks and the Roc's Feather have several materials and no white base color, so the color is a tint
  over the whole piece (grayscale + color, as for MM's masks in OOT): `z_player.c` around the mask draw and its `VB_DRAW_PLAYER_MASK` (adult Link's masks are drawn inside the VB, by
  `AgeDependentMasks.cpp`),
  `z_player_lib.c` around the adult and child boot lists, `draw.cpp` around `Randomizer_DrawRocsFeather`.
- Unset (the default), nothing changes: OOT's own colors.

**MM's editor, Link group:** "Slingshot (OoT)", "Deku Shield (OoT)", "Iron Boots (OoT)", "Hover Boots (OoT)",
"Gerudo / Skull / Spooky Mask (OoT)" (the OOT masks MM has), and "Din's Fire / Nayru's Love Primary / Secondary
(OoT)". Unset, each follows OOT's row for the same piece (`Combo_Gear_OotTint`), then OOT's own colors.
- Deku Shield and Slingshot: `CrossGearColors.cpp` patch points at OOT's indices; the hand lists go through
  `Combo_Gear_Recolor`, the adult hand's cut shield through `RecolorCut`, and the shield on the back through
  `Combo_Gear_RecolorBackShield` (a copy of OOT's back-shield list whose call points at the recolored shield). Not
  covered: adult Link's held Slingshot, a triangle cut of OOT's list with no material of its own (it keeps OOT's color).
- Boots and masks: the same whole-piece tint in `Combo_Gear_DrawBoots`.
- Spells (`CrossSpells.cpp`): Din's Fire's and Nayru's Love's prim/env colors. Farore's Wind has no visual in MM.
- The Roc's Feather in MM is OOT's own get-item draw, so OOT's row covers it.

**Cosmetics sync:** OOT's new rows (and its Din's / Nayru's rows) fill MM's matching "(OoT)" rows.

**Tested (Linux build, 2026-10-26):** in MM, with OOT's "Skull Mask" green, "Deku Shield" blue, "Din's Primary" green /
"Din's Secondary" blue and MM's "Iron Boots (OoT)" blue: the worn Skull Mask is green, the Iron Boots' soles blue (MM's
row over OOT's red), the Deku Shield on the back blue, and Din's Fire's sphere green. In OOT: the Keaton Mask is magenta
with its row set and yellow again with it cleared, the child Iron Boots' soles red against the default gray, and the Deku
Shield on the back blue. Not checked in game: the held Slingshot and Deku Shield in either game, the Hover Boots, the
other masks, Nayru's Love, the Roc's Feather and the get-item models, the cosmetics sync rows.

## Cosmetics for Majora's Mask's gear (2026-10-26)

Follows "Cosmetics for the rest of OOT's gear": MM's own gear and masks get colors too, in MM's editor and, for the MM
gear Link uses in Hyrule, in OOT's.

**MM's editor, "Link & Items" tab:** two new groups, "Equipment" (Kokiri / Razor / Gilded Sword Blade and Hilt, Great
Fairy's Sword, Hero's Shield, Hero's Bow, Hookshot) and "Masks" (all 24 masks Link wears, transformation masks included).
2 Ship has no colors for these. MM's gear has palette textures under a white PRIM color, so each color is a tint over the
whole piece (grayscale + color), like the OOT gear tints. Unset, nothing changes.
- Gear (`mm/2s2h/Rando/MiscBehavior/MmGearColors.cpp`): every draw site (hand, sheath, back, first person) calls the
  gear's own leaf list (`gKokiriSwordBladeDL`, `gLinkHumanHerosShieldDL`, ...), so the leaf is patched in place. Its
  leading `G_MARKER` becomes a call that turns the tint on, and its `gsSPEndDisplayList` becomes a branch that turns it
  off. The first-person bow and hookshot hands (`object_link_child_DL_018490` / `_017B40`) draw the item and the hand in
  one list, so the tint is turned off where the hand starts, at that list's pipe sync. A list whose commands don't match
  the vanilla asset (a mod's model) is left alone.
- Masks: `z_player_lib.c` wraps the worn mask's draw, and the mask in Link's hand while he puts it on or takes it off
  (`Combo_MmMaskTint`).
- Not covered: the get-item models, the Hookshot's chain and tip (`Arms_Hook`), and Fierce Deity's sword.

**OOT's editor, Equipment group:** "Razor Sword Blade / Hilt (MM)" and "Gilded Sword Blade / Hilt (MM)" (Extra Child
Swords). OOT draws those swords from MM's archive, so MM's patches color them in Hyrule too. While OOT is the game being
played, OOT's rows come first, then MM's rows. Each game settles this every frame: MM through its frame hook, OOT through
a new launcher seam (`SOH_SetMmGearTintsRefresh` <- `MM_ComboGearTintsRefresh`). The patches change only when the result
does, and the refresh from OOT runs with MM's resource manager in scope. The worn Blast / Stone / Kamaro's Masks in OOT
(`ComboMmMasks.cpp`) follow MM's "Masks" row when OOT's own row is unset.

**Cosmetics sync:** OOT's Razor/Gilded rows and its Blast/Stone/Kamaro rows fill MM's matching rows.

**Tested (Linux build, 2026-10-26):** in MM, with the Kokiri Sword Blade red, Hilt green, Hero's Shield blue, Hero's Bow
magenta, Hookshot cyan and the Keaton Mask magenta: the shield on the back and in hand is blue, the swung blade is red
with a green hilt, the first-person bow is magenta and the hookshot cyan (the hand keeps its skin color), and the worn
Keaton Mask is magenta. In OOT (Extra Child Swords, Razor tier), with OOT's "Razor Sword Blade (MM)" cyan and MM's Razor
Sword Blade red / Hilt yellow: the swung blade is cyan (OOT's row wins) and the sheathed hilt is yellow (MM's row). Not
checked in game: the Gilded Sword, the Great Fairy's Sword, the other masks, the MM masks in OOT following MM's rows, and
the cosmetics sync rows.

## Item trackers: trade-slot cells with a cross-game item in the slot (2026-10-26)

The cross-game items share the other game's trade slots: OOT's gear in MM's three trade slots (`KaleidoItemPage.cpp`),
MM's Blast/Stone/Kamaro's Masks in OOT's child trade slot (`ShuffleTradeItems.c`). Both trackers lit a trade-slot cell
whenever the slot held anything. MM's tracker also drew the slot's first item for an id it has no icon for, so Din's
Fire in the slot showed as an owned Moon's Tear (and Farore's Wind / the Hover Boots as the Room Key / the Letter to
Kafei). The cross-game items already have cells of their own. With one of them in the slot, the slot's cell now shows the
furthest trade item of that slot that Link owns (the trade cycles' own ownership flags), or stays dark. MM:
`ComboTradeSlotMmItem` in `ItemTracker.cpp`. OOT: `DrawItem` in `randomizer_item_tracker.cpp`.

**Tested (Linux build, 2026-10-26):** MM, with Din's Fire / Farore's Wind / the Hover Boots put in the three trade slots
and only the Mountain Title Deed owned: the cells show the Mountain Title Deed lit and the Room Key and Letter to Kafei
dark. OOT, with the Blast Mask in the child trade slot and no child trade item owned: the cell draws as not owned, the
same as with the slot empty.

## Ship of Harkinian's item settings in 2 Ship (2026-10-26)

SoH's Enhancements -> Items settings for explosives, the bow / slingshot, the hookshot, the boomerang and the magic
spells, checked against Majora's Mask. 2 Ship's menu, Explosives section, gets two new sections:

**Hookshot: "Targetable Hookshot Reticle"** (`gEnhancements.Items.HookshotableReticle`,
`Enhancements/Items/HookshotReticle.cpp`). The reticle turns green on a hookshot surface
(`SurfaceType_IsHookshotSurface`) and stays red elsewhere. MM's reticle list sets its own red PRIM color, and the Bow
Reticle draws the same list, so the list isn't patched. `Player_DrawHookshotReticle` asks `VB_DRAW_HOOKSHOT_RETICLE`, and
the setting draws a frame-allocated copy with its PRIM colors replaced (any layout, so a reticle mod keeps working).

**Boomerang** (Ocarina of Time's Boomerang, which human Link uses in MM):
- "Instant Boomerang Recall" (`gEnhancements.Items.FastBoomerang`): pressing the Boomerang's button (C button, or D-pad
  with D-pad equips) while it flies brings it straight back with what it grabbed, as SoH's `boomerangQuickRecall` does
  (`Combo_Tools_BoomerangRecallPressed` in `CrossTools.cpp`, read by `EnBoom_ComboOotFly`). Zora Link's fins already have
  2 Ship's "Instant Fin Boomerangs Recall".
- "Aiming Reticle for Boomerang" (`gEnhancements.Items.BoomerangReticle`, `Enhancements/Items/BoomerangReticle.cpp`):
  while Link aims the Boomerang or Zora Link's fins, the Hookshot's reticle sits where the throw line (released 30 / 50
  units up, along Link's facing and aim pitch) meets the first wall.

**Not ported, MM already does it or has nothing for it:**
- Explosives: Remote Bombchu, Remove Explosive Limit and Deku Nuts Explode Bombs were already in 2 Ship. "Static
  Explosion Radius": MM's explosion is already a fixed radius (100, Powder Keg 200). "Prevent Bombchus Forcing
  First-Person": MM's drop calls `func_80831814(..., PLAYER_UNKAA5_0)`, which is no camera change. "Better Bombchu
  Shopping": MM's shop never sells Bombchus out.
- Bow / Slingshot: the reticle (2 Ship's Bow Reticle) and arrow cycling were already there, and the Bow Reticle covers the
  OOT Slingshot (it runs on the Bow's item action). "Equip Multiple Arrows": MM's magic arrows are separate items.
  "Blue Fire Arrows" / "Sunlight Arrows": MM has no red ice, and its Light Arrows already work sun blocks. "Bow as Child /
  Slingshot as Adult": no ages in MM.
- Boomerang: "Aim Boomerang in First-Person Mode": MM already aims boomerangs in the Bow's aiming mode
  (`func_80831010`, `PLAYER_UNKAA5_3`).
- Magic Spells: "Faster Farore's Wind": the OOT Farore's Wind in MM (`CrossSpells.cpp`) already casts with no animation.
  "Better Farore's Wind": its changes are OOT-specific (two OOT scenes, keeping the point through the Master Sword age
  swap).

**Tested (Linux build, 2026-10-26):** the hookshot reticle shows red on the floor and on rock walls (not hookshot
surfaces). A throwaway build that took every surface as a hookshot surface drew it green (the color swap works). The
Boomerang's reticle sits on the floor ahead while aiming downward. In Termina Field, a throw stayed out 46 frames, and with
its button pressed mid-flight it came back after 6. Not checked in game: a real hookshot target turning green, the reticle
with Zora Link's fins.

## MM matrix stack guard (2026-10-26)

**Crash report (Windows, build 1a64145):** MM crashed in `Interface_Draw` (`z_parameter.c`) on
`gSPSegment(OVERLAY_DISP++, 0x09, interfaceCtx->doActionSegment[DO_ACTION_SEG_A].mainTex)`. The A button label's texture
pointer was `0xBBD64BA338000100`, which reads as two small floats (-0.0065, 0.00003), matrix-like data rather than a
pointer. The player was three minutes into the Swamp Spider House. The frames were resolved against the release
`2ship.dll` (same timestamp and size as the crashed module) through its `.pdata` and disassembly.

`Play_Init` allocates the HUD's buffers from the top of the play arena and then the matrix stack right below them (tail
order: `doActionSegment`, `iconItemSegment`, `mapSegment`, then `Matrix_Init`). `Matrix_Push` grows the stack upward, and
nothing resets it between frames, so pushes that are never popped climb out of it a matrix at a time. They go through the
unused `mapSegment` and into the item icon and A button label pointers. The dump didn't hold the stack itself, and every
ComboShip push / pop site checks out as balanced, so the leaking code isn't known yet.

**Guard (`sys_matrix.c`, `mm/2s2h/ComboMatrixGuard.cpp`):**
- `Matrix_Push` with the stack full is refused (the top matrix is reused, a drawing glitch at worst), and so is
  `Matrix_Pop` with it empty. The pops that match refused pushes are absorbed.
- Each push records its caller. `Play_Draw` starts with `Combo_Matrix_FrameCheck`: pushes still on the stack from the last
  frame are reported and the stack starts over from the bottom.
- Reports go to the log once per calling address, as `[ComboShip] matrix stack ... from <module>+0x<offset>`. The offset
  names the function in that build's binary.

**Tested (Linux build, 2026-10-26):** a normal MM session logs nothing. Through the test hook, 3 pushes left on the stack
log one line naming the leaking line (`lib2ship.so+0xc019e5` -> `ZTestHook.cpp:104` with `addr2line`). 40 more, enough to
overflow, are absorbed, and the game keeps running with the HUD intact.

## Majora's Mask dungeon entrance shuffle (2026-10-26)

MM's Randomizer menu, Logic tab: "Shuffle Dungeon Entrances" (`RO_SHUFFLE_DUNGEON_ENTRANCES`, appended to the option
enum). 2 Ship has no entrance shuffle of its own. This is the first step toward Cross-Game Dungeon Entrances, which will
pool these doors with Ocarina of Time's.

**Layout.** The temple behind each of the four temple doors (Woodfall, Snowhead, Great Bay, Stone Tower), a random
permutation in which any temple can stay behind its own door. Inverted Stone Tower Temple stays behind the inverted
tower's door, and Woodfall's second door (the prison, after the temple is cleared) stays vanilla. It's saved in
`RandoSaveInfo::comboDungeonEntrances` (temple + 1 per door, all 0 = vanilla; absent on older saves). Dungeon Access
stays with the door: it gates the way to the door, not the temple.

**One rule for the logic and the game** (`Rando::DungeonEntrances::Remap`, `mm/2s2h/Rando/MiscBehavior/
DungeonEntrances.cpp`), keyed on the scene the transition is taken from:
- a temple door taken from outside that temple leads into the temple behind it;
- a temple's entrance exit taken from inside it leads out of the door it's behind;
- its boss's warp, first or repeat, from the boss lair lands outside the door it's behind (vanilla when it's behind its
  own door).
Nothing inside a temple moves, so a void-out respawn and the boss door are untouched. Every moved transition drops the
destination's arrival cutscene (the turtle ride, Ikana's river after Twinmold): those scene layers belong to the
vanilla route.

- Logic: `FindReachableRegions` (`Logic.cpp`) runs each exit through `Remap` with the source region's scene.
- Game: `Play_UpdateTransition`'s `TRANS_MODE_SETUP` (`z_play.c`) runs `play->nextEntrance` through it once, as a
  transition starts. The first blue warp skips the Giants' Chamber (`HandleGiantsCutsceneSkip`), so its queued
  destination goes through it too.

**Generation.** Native file creation shuffles from the seed before the logic runs. The combo generator calls
`MM_ShuffleDungeonEntrancesForCombo(masterSeed)` per attempt, after the OOT entrance shuffle; the MM oracle's reset
copies the layout into its save context. The spoiler records it as `entrances.mm` (`[{door, temple}]`, empty =
vanilla), and the launcher pushes it back (`MM_SetDungeonEntrances`) before `MM_InitRandoSaveFile` writes it into the
new save. `comborando` records and replays it the same way.

**Tested (Linux build, 2026-10-26):** headless, 8 seeds with the setting on generate and pass. `--playthrough` beats
one (sphere 21); the same placements with the layout removed are unbeatable, so the fill really did use it. With the
setting off, generation is unchanged and `entrances.mm` is empty. In game, on an MM-start seed with Great Bay and Stone
Tower swapped (test hook warps, which go through the same transition path as doors):
- the Great Bay door led into Stone Tower Temple;
- leaving Stone Tower Temple by its entrance came out at Zora Cape;
- the Woodfall door, not shuffled, was unchanged;
- Twinmold's warp landed at Zora Cape, and Gyorg's at the top of Stone Tower;
- re-entering Stone Tower Temple from inside it (a void-out's respawn) stayed put.

Not checked in game: walking through the real doors, or a first boss warp through the Giants' Chamber skip.

### Majora's Mask boss room shuffle (2026-10-26)

MM's Randomizer menu, Logic tab: "Shuffle Boss Rooms" (`RO_SHUFFLE_BOSS_ENTRANCES`). Each temple's boss door leads into
a random boss's lair, a permutation of Odolwa's, Goht's, Gyorg's and Twinmold's, saved in
`RandoSaveInfo::comboBossEntrances` (the lair's temple + 1 per boss door; all 0 = vanilla, which is what older saves
read). It's the first step toward Cross-Game Boss Shuffle, and shares the remap with the temple shuffle above
(`Rando::DungeonEntrances::Remap`, now given both layouts):
- a temple's boss door, taken from inside that temple (its main scene, or inverted Stone Tower Temple for Twinmold's
  door), leads into the lair behind it;
- a boss's warp out of its lair goes back through the temple whose boss door led there, landing outside the door that
  temple is behind (vanilla only when the boss and the temple are both in their own places).

What stays with the boss: its remains check (`RC_*_BOSS_WARP`, by lair), its heart container, and the region it clears.
Gyorg brings back Great Bay's water wherever he's fought, since the warp's clear flags and the logic's `RE_CLEARED_*`
events are both the lair's. What stays with the door: the Boss Key it needs (the logic exit's condition). The
boss-room warp pads near each temple's entrance aren't in the logic; taken from inside their temple, they go through
the same remap as the boss door.

Generation: `MM_ShuffleDungeonEntrancesForCombo` rolls both layouts (the boss layout from the seed salted with
`kBossSeedSalt`, so the two never mirror each other). `entrances.mm` gains `{bossDoor, boss}` entries next to
`{door, temple}`, and `MM_SetDungeonEntrances` reads both. Native file creation rolls both too.

**Tested (Linux build, 2026-10-26):** headless, 7 seeds with both shuffles on generate and pass, and `--playthrough`
beats one (sphere 16). Swapping Stone Tower Temple's Boss Key onto Goht's remains check makes the playthrough reach the
win a sphere earlier with the boss layout than without it, so the logic reads the layout. In game, on an MM-start seed
(Stone Tower's door → Snowhead Temple, Snowhead's door → Stone Tower Temple, Snowhead's boss door → Gyorg, Stone
Tower's boss door → Goht; test hook warps, which take the same transition path as doors):
- Snowhead Temple's boss door led into Gyorg's Lair;
- Gyorg's warp landed at the top of Stone Tower, outside the door Snowhead Temple is behind;
- inverted Stone Tower Temple's boss door led into Goht's Lair;
- Goht's warp went to Snowhead's temple-door spawn (`ENTRANCE(SNOWHEAD, 1)`), outside the door Stone Tower Temple is
  behind.

Arriving at that spawn puts Link at the bottom of the Snowhead path. A plain warp there does the same, and so does
leaving Snowhead Temple in an unshuffled seed, so that's MM's own behavior, not the shuffle's. Not checked in game: the
real boss door actors, the warp pads, and a first boss warp through the Giants' Chamber skip.

## Cross-Game Dungeon Entrances (OoTMM cross-game dungeon ER) (2026-10-27)

Combo menu, Cross-Game Shuffles: "Cross-Game Dungeon Entrances" (`gCombo.Rando.CrossDungeonEntrances`, crossShuffle key
`dungeonEntrances`, seed-bound like Cross-Game Dungeon Rewards). It needs both games' own dungeon shuffles and doesn't
force them: Ocarina of Time's Dungeon Entrances (On or On + Ganon, not decoupled) and Majora's Mask's Shuffle Dungeon
Entrances. Without both, each game shuffles on its own. Shared code: `combo/rando/CrossDungeons.h`.

**Layout.** Each game shuffles its own dungeons first. The cross-game part is a set of swaps, each between an OOT dungeon
door and an MM temple door, which trade what's behind them:
- OOT door k now leads into the temple MM put behind door s. That temple's exit and its boss's warp come back out of
  OOT door k.
- MM door s now leads into the dungeon OOT put behind door k. That dungeon's exit and its boss's blue warp come back out
  of MM door s.

The number of swaps follows a pooled shuffle of all 15 dungeons over all 15 doors, i.e. how many OOT dungeons land
behind the four MM doors (`ShuffleCrossDungeons`, deterministic in the master seed). The eleven OOT doors are the
dungeon entrance shuffle's (`SOH_CrossDungeonDoors`):
- Ganon's Castle never swaps, neither its door nor a door holding it.
- Coming back into Hyrule through an MM door, Link has the age he left Hyrule with, and adult Link only gets into
  Termina by playing the Song of Soaring (the Happy Mask Shop is child-only). Without Ocarina of Time's Song of Soaring
  setting (or starting with it), only a door holding a dungeon Link can do as child (Deku Tree, Dodongo's Cavern, Jabu
  Jabu's Belly, Bottom of the Well) may swap.
- Like Ship of Harkinian's own entrance validation, a set of swaps is kept only if, with every item of both games,
  every check either game reaches without swaps is still reached (`PickCrossDungeons`, `CrossWorldRando.h`). Up to 16
  sets are tried per attempt, then none.
The spoiler records the swaps as `entrances.cross` (`[{oot, mm}]`, door names; absent/empty = none) and the fill's own
spoiler as `crossDungeons`. Each game resolves everything else from its own layout, so the swaps are all either game
needs.

**Game.**
- OOT (`soh/soh/Enhancements/combo/ComboCrossDungeons.cpp`): `Entrance_OverrideNextIndex` and
  `Entrance_OverrideDynamicExit` (`randomizer_entrance.c`) check each entrance before and after Ship of Harkinian's
  override.
  - Going through a swapped door (its vanilla entrance) switches to Termina.
  - So does any override that lands outside a swapped door: that is how the dungeon behind it is left, by its exit or by
    its boss's blue warp, which Ship of Harkinian already sends outside the door the dungeon is behind.
- MM (`DungeonEntrances.cpp`): `Remap` takes the swaps (`RandoSaveInfo::comboCrossDungeons`, OOT door + 1 per temple
  door; absent on older saves). A swapped temple door from outside, or the exit or boss warp of the temple behind it,
  returns `kToHyrule` with a symbolic OOT arrival, and `z_play.c` / the Giants' Chamber skip switch to Hyrule.
- Arrivals: switches use the teleport songs' `Combo_RequestCrossSwitch` with a symbolic target (`CrossTarget`: the
  dungeon behind this game's door n, or outside it). The arriving game's title setup resolves it from its own layout
  and spawns there exactly, without an entrance override on top (`Combo_OoT_ResolveCrossTarget`,
  `Combo_MM_ResolveCrossTarget`). Cross-Games Age carries Link's age into Termina as on any crossing. Coming back into
  Hyrule, Link has the age he left it with.

**Logic.** Neither oracle can see the other game, so the swapped doors are exchanged through the fill's fixpoint like
the teleport songs. The fill, the playthrough and the pare-down use `ApplyCrossDungeons` and `CrossMmQueryOwned`.
- The OOT oracle disconnects each swapped door, the exit of the dungeon behind it, and the blue warps that land outside
  it (`SOH_ApplyCrossDungeonsToLogic`). It reports the swapped doors Link can reach and use, per age, as `GetCrossOut`
  bits (keyed by the MM door each swapped with, as MM's are): the door's region at that age, and the door's own
  condition at that age and time.
- The MM oracle routes a swapped door, and the way out of the temple behind it, to `kToHyrule` (not followed). It
  reports the swapped temple doors it reaches, per age pass (`Combo_MM_ReportCrossDoor`).
- The fill hands each oracle the other's doors as pseudo-owned names:
  - `@combo:xt:<s>:<age>` to MM. Logic's root enters the temple behind door s (`Combo_MM_CrossTempleEntered`), at that
    age with Cross-Games Age, else at any. With Cross-Games Age, an adult arrival adds MM's adult pass. That pass stays
    out of the rest of Termina unless adult Link can also soar in.
  - `@combo:xd:<k>:<age>` to OOT. Root Exits enter the dungeon behind door k (`Logic::ComboCrossDungeon`) at that age,
    if Link can also be in Termina at that age (`Logic::ComboInTermina`: the portal, an MM start, Soaring to an active
    owl). Without Cross-Games Age, an MM door reached at all counts for both ages. The teleport latch then also delivers
    the owl and MM-start bits, and a portal bit once the fill has seen the Happy Mask Shop reached
    (`ApplyCrossWarps`'s `terminaBits`, `@combo:mmPortal`): OOT's search may not revisit its root after reaching the
    shop, which holds no checks, so the same search can't be relied on to tell.
- A swapped temple counts even while the OOT->MM portal is shut. MM is then asked with `@combo:mmClosed`, which shuts
  logic's root (`gComboMmRootClosed`: no save warp, no owls), so only those temples are reachable.

**Tested (Linux build, 2026-10-27), headless:**
- Same settings (both games' dungeon shuffles on), 10 seeds: 5/10 generate with the option on, 6/10 with it off, and
  `xd2` (6 seeds) 3/6 both ways, the same seeds. Every failure, with or without the option, is the same validation
  failure ("goal=UNBEATABLE(ganon=0)" with every advancement item reachable). It comes from Ocarina of Time's own dungeon
  entrance shuffle in the combo, not from this option. The combo places OOT's dungeon rewards, songs and own-dungeon
  keys before it shuffles OOT's entrances, and that shuffle's validation assumes every item, so it can't see a reward
  that its own layout puts out of reach (a stone behind an adult-only door, needed to become adult).
- `xd1` (OOT Spirit Temple <-> MM Stone Tower Temple, Ice Cavern <-> Snowhead Temple) generates, and `--playthrough`
  beats it at sphere 20. The same placements with the swaps removed also beat it, but collect 641 items before the win
  instead of 597, so the logic follows the swaps.
- Before the child-dungeon rule and `PickCrossDungeons`, swaps put adult-only dungeons behind MM doors in seeds with no
  way for adult Link into Termina, and most seeds failed.

**Tested (Linux build, 2026-10-27), in game** on `xd1` (MM put Woodfall Temple behind the Stone Tower Temple door and
Snowhead Temple's door is swapped with OOT's Ice Cavern door, behind which OOT put the Shadow Temple):
- OOT's Spirit Temple door switches to MM inside Woodfall Temple; Woodfall Temple's exit and Odolwa's warp switch back to
  OOT outside the Spirit Temple door (Desert Colossus).
- MM's Snowhead Temple door switches to OOT inside the Shadow Temple; the Shadow Temple's exit and Bongo Bongo's blue
  warp switch back to MM outside the Snowhead Temple door.
- A second switch through the Spirit Temple door after coming back from MM first stayed in OOT: the switch stopped
  OOT's loop, but a transition that set its next game state in the same frame kept it going. The switch now also
  clears the next game state (`OTRGlobals.cpp`, the switch's frame hook), which ends OOT's loop either way.

- Found later: each candidate set of swaps disconnected entrances in OOT's logic graph and nothing put them back, so a
  rejected candidate's cuts stayed for the next one and for the fill (a door could then be swapped in the game but not
  in the logic). Each logic apply now first reconnects what the previous one cut (`RestoreCuts`). With that fixed, the
  same 10 seeds generate 6/10 with the option on, as many as with it off.

**Not done:** hints and the entrance tracker don't name the other game's door. Cross-game boss rooms: see Cross-Game
Boss Entrances below.

## Cross-Game Boss Entrances (OoTMM cross-game boss ER) (2026-10-27)

Combo menu, Cross-Game Shuffles: "Cross-Game Boss Entrances" (`gCombo.Rando.CrossBossEntrances`, crossShuffle key
`bossEntrances`, seed-bound). It needs both games' own boss room shuffles and doesn't force them: Ocarina of Time's Boss
Entrances (any mode, not decoupled) and Majora's Mask's Shuffle Boss Rooms. Without both, each game shuffles on its
own. It works with or without Cross-Game Dungeon Entrances. Shared code: `combo/rando/CrossDungeons.h`.

**Layout.** Each game shuffles its own boss rooms first. The cross-game part is a set of swaps, each between an OOT boss
door b (the boss door inside dungeon b: Deku Tree to Shadow Temple) and an MM boss door s (inside temple s), which trade
the boss rooms behind them:
- OOT boss door b leads into the lair MM put behind boss door s. That boss's warp lands outside the door holding
  dungeon b: outside OOT's door, or outside the MM door it swapped with under Cross-Game Dungeon Entrances.
- MM boss door s leads into the room OOT put behind boss door b. That boss's blue warp lands outside the door holding
  temple s: outside MM's door, or outside the OOT door it swapped with.
- MM's lairs have no way back out. The OOT room's exit door, entered from Termina, leads back to the start of temple s
  (MM has no spawn at a boss door).

The number of swaps follows a pooled shuffle of the 8 + 4 boss rooms (`ShuffleCrossBosses`). Without Ocarina of Time's
Song of Soaring setting (or starting with it), only an OOT boss door holding a room Link can do as child (Queen Gohma,
King Dodongo, Barinade) may swap, as for the dungeon doors (`SOH_CrossBossDoors`). `PickCrossBosses` keeps a set of
swaps only if, with every item, both games still reach every check they reach without boss swaps (the dungeon swaps
kept). Up to 16 sets are tried per attempt, then none. Each swap also records the two warp doors (`ootWarp`: the OOT door
holding dungeon b, from `SOH_CrossDungeonDoorOf`; `mmWarp`: the MM door holding temple s, from `MM_CrossTempleDoorOf`),
so neither game needs the other's layout. The spoiler records the swaps as `entrances.crossBosses`
(`[{oot, mm, ootWarp, mmWarp}]`, door names; absent/empty = none) and the fill's spoiler as `crossBosses`.

**Game.**
- OOT (`ComboCrossDungeons.cpp`, checked before the dungeon doors in the same entrance hooks): a swapped boss door (its
  vanilla entrance) switches to Termina, into the lair. The room OOT put behind it, entered from Termina: its exit (the
  override that lands back at boss door b) switches to the start of temple s, and its boss's blue warp (its vanilla
  blue warp entrance) lands outside the door holding temple s, switching to Termina unless that door swapped with an
  OOT door.
- MM (`DungeonEntrances.cpp`): `Remap` takes the swaps (`RandoSaveInfo::comboCrossBosses`, OOT boss door + 1 per temple
  boss door, and `comboCrossBossWarps`, the OOT warp door + 1; absent on older saves). A swapped boss door returns
  `kToHyrule` with the OOT boss room as the target. The warp out of the lair behind it lands outside the OOT warp door
  (`kCrossTargetWarp`: where a blue warp out of that door's dungeon lands), or outside the MM door that OOT door
  swapped with, without switching.
- Arrivals use the same symbolic targets, resolved by the arriving game (`kCrossTargetBossRoom`, `kCrossTargetTemple`,
  `kCrossTargetWarp`).
- Dying or save-warping in an OOT boss room entered from Termina restarts where Ship of Harkinian restarts that room:
  at the entrance of dungeon b, in Hyrule. This is extra access the logic never relies on.

**Logic.** As for the dungeon doors, through the same latch and fixpoints (`ApplyCrossBosses`):
- The OOT oracle disconnects each swapped boss door and the exit and blue warp of the room behind it
  (`SOH_ApplyCrossBossesToLogic`), and reports the swapped boss doors Link can reach and open, per age
  (`GetCrossOut` bits 16 and up, keyed by MM boss door). The room is entered from Termina through Root Exits
  (`Logic::ComboCrossBoss`, `@combo:xr:<b>:<age>`, if Link can be in Termina at that age).
- The MM oracle routes a swapped boss door, and the warp out of the lair behind it, to `kToHyrule` (not followed), and
  reports the swapped boss doors it reaches (`Combo_MM_ReportCrossBossDoor`). Logic's root enters the lair behind boss
  door s (`Combo_MM_CrossLairEntered`, `@combo:xb:<s>:<age>`), with `@combo:mmClosed` while the portal is shut, like
  the temples.
- A boss room entered from the other game is a dead end to the logic: its warp and its exit aren't followed.

**Tested (Linux build, 2026-10-27), headless** (both games' boss room shuffles on, dungeon shuffles off, no Song of
Soaring):
- 10 seeds: 9/10 generate with the option on, 5/10 with it off. Every failure, either way, is the "ganon=0" validation
  failure described under Cross-Game Dungeon Entrances; Ocarina of Time's boss room shuffle hits it too (the dungeon
  rewards sit on the bosses and are placed before OOT's entrances are shuffled). Moving some bosses into Termina
  happens to break more of those cycles than it makes.
- `xb1` (OOT boss doors Dodongo's Cavern, Jabu Jabu's Belly and Fire Temple swapped with MM boss doors Snowhead,
  Great Bay and Stone Tower) generates, and `--playthrough` beats it at sphere 19. With the swaps removed, the same
  placements are not beatable, so the fill relied on them.

**Tested (Linux build, 2026-10-27), in game** on `xb1` (MM put Twinmold's lair behind Snowhead Temple's boss door; OOT
put Barinade's room behind Dodongo's Cavern's boss door):
- OOT Dodongo's Cavern boss door switches to MM inside Twinmold's lair; Twinmold's warp switches back to OOT at Death
  Mountain Trail's blue warp spot (outside Dodongo's Cavern).
- MM Snowhead Temple's boss door switches to OOT inside Barinade's room. Its exit switches to MM at the start of
  Snowhead Temple; Barinade's blue warp switches to MM outside the Snowhead Temple door.

- With both cross options on (both games' dungeon and boss shuffles on), 8 seeds: 3/8 generate, 0/8 with both options
  off; the failures either way are the same "ganon=0" validation failure, or Ship of Harkinian's own entrance shuffle
  finding no layout. `xc3` (dungeon doors Woodfall <-> Bottom of the Well and Stone Tower <-> Jabu Jabu's Belly; boss
  doors Woodfall <-> Jabu Jabu's Belly and Snowhead <-> Dodongo's Cavern) generates and `--playthrough` beats it at
  sphere 22. In game on `xc3`: OOT Jabu Jabu's Belly's boss door switches to MM inside Gyorg's lair, and Gyorg's warp
  lands outside MM's Stone Tower Temple door without switching (Jabu Jabu's Belly's door swapped with it). MM Woodfall
  Temple's boss door switches to OOT inside King Dodongo's room, and its blue warp lands outside OOT's Bottom of the
  Well without switching (Woodfall Temple's door swapped with it).
- The boss swaps' logic apply undoes the previous candidate's cuts too (`RestoreCuts`, see Cross-Game Dungeon
  Entrances).

**Not done:** hints and the entrance tracker don't name the other game's boss rooms.

## Combined Dungeon Rewards (OoTMM special conditions) (2026-11-22)

**Why:** OoTMM lets a goal ask for a number of dungeon rewards counted across both games. Four goals can: Ocarina of
Time's Rainbow Bridge and Ganon's Boss Key, Majora's Mask's Moon access (Oath at the Clock Tower) and Majora access
(the Moon Child). Each picks the kinds that count, Spiritual Stones (3), Medallions (6) and Boss Remains (4), and a
number up to what they add to. Combo menu, Randomizer > "Combined Dungeon Rewards"; CVars
`gCombo.Rando.Combined.<Goal>.On/.Stones/.Medallions/.Remains/.Count` (soh's store, read through
`SOH_ReadComboCombinedRewardsCVars`). Off in a solo seed.

**Seed-bound** like the cross-game shuffles: `combo/rando/CombinedRewards.h` packs the four goals into one
`CombinedRewards` (`uint64_t`, an ABI between the launcher and the DLLs only); spoilers carry
`"combinedRewards": { "bridge": { "stones", "medallions", "remains", "count" }, ... }` (combined goals only; absent =
none, so older seeds and seeds without it are unchanged). The launcher pushes it into both DLLs before every dump and
on slot load / reload (`SOH_` / `MM_SetComboCombinedRewards`). Headless: `--combined bridge=smr:10,moon=sm:5`.

**Each game counts its own rewards natively; only the other game's count crosses.**

- **Generation:** `ApplyCombinedRewards` (beside `ApplyCrossWarps` in the combined fill, `PareDownPlaythrough` and
  `RunPlaythrough`) counts the other game's rewards in its owned list and pushes the count as a pseudo item when it
  rises: OOT's oracle gets `@combo:mmRemains:<n>`, MM's `@combo:ootStones:<n>` and `@combo:ootMedallions:<n>`. Only
  for a goal that counts them, so other seeds keep identical owned lists and memo keys. The swap validation of the
  cross-game entrance shuffles (`CrossReachAllItems`) doesn't push them: it compares two runs that both lack them.
- **OOT (`soh/soh/Enhancements/combo/ComboCombinedRewards.cpp`):** `FinalizeSettings` forces the bridge to "Dungeon
  Rewards" and the boss key to "Dungeon Rewards" (no Greg; counts capped at 9, shown only in menus), so the rest of
  OOT treats the goal as a reward count: the boss key waits at its trigger check `RC_GANONS_BOSS_KEY`, out of the
  pool. `Logic::CanBuildRainbowBridge` / `CanTriggerGBK` (logic.cpp), `MeetsRainbowBridgeRequirements` /
  `MeetsGBKRequirements` (hook_handlers.cpp) and the altar texts (hint.cpp, English in every language) ask
  `Combo_OoT_CombinedMet` with OOT's own stone and medallion counts. MM's remains count comes from the oracle input
  during a query (`Combo_SOH_Rando_SetOwnedItems` .. `GetReachableChecks`), from MM's save through the launcher in
  play (kept from the last answer while MM's save isn't resident), and is taken as all four while generating or with
  no save loaded: OOT's own placements in the dump and its entrance validation then don't block on MM, and the
  combined fill checks the real counts.
- **MM (BenPort.cpp, Logic.h):** `MeetsMoonRemains` / `MeetsMajoraRemains` take the place of the remains counts in
  `MeetsMoonRequirements`, the Majora's Lair exit (Moon.cpp), the Moon Child (EnJs.cpp) and the Clock Tower taunt
  (DmStk.cpp); MM's masks counts still apply. OOT's counts come from the oracle input during a query, OOT's save in
  play, and are taken as all nine while dumping, during a fill, or with no MM save in play.
- **Launcher (`combo/ComboShip.cpp`):** `Combo_CombinedPeerForOot` / `ForMm` read the other DLL's
  `*_GetComboRewardCounts` only while both halves of the slot are resident (the Farore's Wind peers' rule).

**Known gaps:** a reward a game starts with outside the item pool (Link's Pocket is in it) isn't seen by the other
game's oracle; the Rainbow Bridge's and boss key's altar texts aren't translated.

## Transformation masks in Ocarina of Time, stage 1: the change itself (2026-11-23)

Majora's Mask's Deku, Goron, Zora and Fierce Deity forms as OOT's Link, at either age
(`soh/soh/Enhancements/combo/ComboTransform.cpp`). This first stage is only the change: the masks are not items yet,
and the forms have none of their own moves. For testing, Dev Tools > General > "OoT Link's Form (test)" (CVar `gCombo.Dev.OotForm`) picks the form
(0 human, 1 Deku, 2 Goron, 3 Zora, 4 Fierce Deity); a file load puts Link back to human.

- **Skeleton and model.** MM's own form skeleton (`object_link_nuts` / `_goron` / `_zora` / `_boy`), loaded from MM's
  archive through an `__OTR__@mm:` path (`ResourceMgr_LoadSkeletonByName` now routes skeletons the way the interpreter
  routes display lists). MM's player skeletons have OOT's 21 limbs in OOT's order and MM animates them with the same
  Link animations, so OOT's animations drive them unchanged. Every limb draws the form's own MM display list; Goron and
  Zora faces are MM's eye/mouth textures (OOT's eye order mapped onto MM's).
- **Body.** MM's `sPlayerAgeProperties` for the form (sizes, ledge/climb heights, attachment vectors) over the age's
  own OOT entry, which keeps OOT's animations and voice/sfx offsets. Root motion is scaled by the form's factor as MM
  does (Fierce Deity not at all); Fierce Deity is drawn 1.5x bigger, as in MM.
- **Change in place.** `Player_ComboRebuildModel` (z_player.c) swaps both skeletons without restarting the current
  animations, applies the body, takes off any OOT mask and puts away the held item. A form's skeleton is kept out of
  SoH's alternate-asset skeleton reloads.
- **Legs.** The foot IK that bends Link's knees on slopes and steps uses the form's leg lengths (MM's per-form leg
  tables) instead of the age's; with the age's, Deku Link's feet floated above the ground.
- **Limits.** A transformed Link uses only the ocarina and bottles (B included: no sword). No gauntlets or boots are
  drawn over the form. The pause screen still shows human Link.

## Transformation masks in Ocarina of Time, stage 1b: the masks as items (2026-12-10)

Four OOT randomizer options under Additional Items, "Deku Mask / Goron Mask / Zora Mask / Fierce Deity's Mask (MM
Transformation in OoT)" (`RSK_COMBO_MASK_DEKU` .. `RSK_COMBO_MASK_FIERCE_DEITY`), each add one item to OOT's pool:
`RG_COMBO_MASK_DEKU` .. `RG_COMBO_MASK_FIERCE_DEITY`, in game `ITEM_COMBO_MASK_DEKU` .. `ITEM_COMBO_MASK_FIERCE_DEITY`
(0xA1..0xA4), with MM's icons, pause-menu names and get-item models through `__OTR__@mm:`.

- **Separate items.** OOT's own Goron and Zora Masks (the Happy Mask Shop ones) stay as they are; the transformation
  copies are named "Goron Mask (Transform)" and "Zora Mask (Transform)" in OOT's pool, spoiler and tracker. Deku Mask
  and Fierce Deity's Mask have no OOT namesake.
- **Where they live.** The child trade slot, after the Blast/Stone/Kamaro Masks in the trade cycle
  (`ShuffleTradeItems.c`). Unlike the rest of the slot they work at either age: their item age requirement is "none"
  and the slot opens for adult Link while one of them is in it (`VB_SLOT_MEETS_AGE_REQ`, ComboTransform.cpp).
- **Use.** From a C button: Link changes into that form, or back to human if he already is it; another transformation
  mask changes him straight into its form. Not while in water, in a cutscene, carrying something or on Epona (error
  sound). Worn MM masks (Blast/Stone/Kamaro) come off when he transforms. The Dev Tools picker still works and follows
  the current form.
- **Logic.** Out of OOT logic, like the Blast/Stone/Kamaro Masks (the forms have no moves yet).
- **Shared Items.** Four families: `maskDeku`, `maskGoronTransform`, `maskZoraTransform`, `maskFierceDeity`, each
  linking OOT's copy to MM's mask ("Fierce Deity Mask" in MM's pool). `maskGoronTransform` / `maskZoraTransform` claim
  the same MM masks as the older `goronMask` / `zoraMask` (OOT's shop masks); the combined fill applies the
  transformation families first (`SharedFamilyProcessOrder`), so with both on, MM's Goron/Zora Mask is shared with
  OOT's transformation copy and the shop-mask family logs that it was left unshared.
- **In MM's world.** OOT's copies placed in MM draw MM's own mask models (`ComboCrossMaskNativeMM`). "Deku Mask" is
  in both pools, so unshared copies carry the usual " (OOT)" / " (MM)" suffix.

## Transformation masks in Ocarina of Time, stage 2a: Deku Link on water (2026-12-11)

Deku Link can't swim (MM z_player.c, ported into OOT's `z_player.c` under `COMBO_BUILD`):

- **Hopping.** Running into water deeper than he can stand in, or falling onto it, he skips off its surface instead of
  swimming: up to five hops (MM's `remainingHopsCounter`, here `sComboDekuHops`), refilled whenever he stands on
  ground. Each hop's height follows MM's formula (the first is the lowest). The hop sound is OOT's jump-out-of-water
  splash: MM's Deku hop sounds aren't in OOT's sound bank.
- **Sinking.** Out of hops, he sinks and voids out through OOT's own void-out (respawn point and damage as for a
  bottomless pit). MM instead fades to his last safe floor in the same room; OOT has no such respawn point.
- Not ported: the spin on the fifth hop, and MM's scene-specific cases (Southern Swamp tour boat, Great Bay).

## MM sounds in Ocarina of Time, for the transformation forms (2026-12-11)

OOT's sound engine only has OOT's sounds; Deku (and later Goron, Zora, Fierce Deity) Link's voice, footsteps and
moves are MM's. They play through **MM's own sound engine, run by OOT while OOT is in the foreground**, and mixed
into OOT's output:

- **MM side** (`mm/2s2h/ComboSfxForOot.c`, exports `MM_ComboSfx_*`): `Begin` stops whatever MM left playing (music,
  ambience, fanfare, sound effects tied to its actors) and restarts its sound effect player; `Play` queues an MM sound
  (positional, or a footstep pitched like MM's own); `Update` is the sound effect half of MM's `Audio_Update` (no
  music, ocarina or scene logic); `Render` is MM's `AudioMgr_CreateNextAudioBuffer`.
- **OOT side** (`soh/soh/Enhancements/combo/ComboMmSfx.cpp`): the first MM sound after OOT comes to the foreground
  calls `Begin`; from then on OOT's game thread runs `Update` every frame (`OnGameFrameUpdate`) and OOT's audio thread
  (`OTRGlobals.cpp` `OTRAudio_Thread`) renders MM's buffer after each of its own and adds it in (clamped). OOT's audio
  thread restarting (`OTRAudio_Init`, i.e. OOT returning to the foreground) stops the rendering until the next MM
  sound restarts MM's engine clean.
- **Why it's safe:** MM's engine is initialized at OOT startup (`MM_BootForCombo`) and its sound data stays resident;
  MM's own audio thread is stopped whenever OOT is in the foreground and OOT's whenever MM is, so MM's engine only
  ever has one game thread and one audio thread driving it. Both engines run at 32 kHz into the same output.
- Positional sounds follow Link through a position copied from his projected position every frame (MM's engine keeps
  reading it while a sound plays; the player actor itself is freed on a scene change).
- **What plays:** while transformed, Link's voice (`Player_PlayVoiceSfx`) uses MM's voice bank offset for the form
  and his footsteps, jumps and landings (`Player_PlaySteppingSfx` / `PlayJumpingSfx` / `PlayLandingSfx` /
  `PlayFloorSfxByAge`) MM's surface offset for the form (MM `sPlayerAgeProperties` `voiceSfxIdOffset` /
  `surfaceSfxIdOffset`; OOT's adult/child offsets are MM's Fierce Deity/human ones, and the two games share these
  sound ids). Deku Link's water hops play MM's rising hop sounds and sinking MM's "hop failed" jingle. Iron Boots
  keep OOT's sounds. If MM's engine can't be found, OOT's own sounds play.
- MM's sound effect volume setting applies to them (its port volume, set when MM's engine started).
- **Stopping.** OOT cuts Link's long voice lines (sweat, sneeze, relax, a fall's scream) whenever his action changes
  (`func_808326F0`, from `Player_SetupAction` / `Player_SetUpperActionFunc`); while transformed it also stops the
  form's MM versions (`MM_ComboSfx_StopById`), so a scream from a high fall ends when Deku Link hops off the water.

## Transformation masks: forms open doors their own way (2026-12-11)

Knob doors (`z_player.c`, the `EnDoor` branch of the door handler) play the form's own MM door animation
(`gPlayerAnim_pn_/pg_/pz_doorA_open` pulling, `doorB_open` pushing, MM `Player_Door_Knob`), loaded from MM's archive
through a routed `__OTR__@mm:` path: OOT's `ResourceMgr_LoadAnimByName` now routes animations the way it routes
skeletons. Fierce Deity uses adult Link's door animations at either age, as in MM. The door itself (`EnDoor`) swings
with MM's door animation for the form (MM `z_en_door.c` `sAnimations`: Deku, Goron, and one shared by Zora and Fierce
Deity), in step with Link's, with MM's open/close sound frames: `animStyle` values 4..11
(`ENDOOR_COMBO_ANIM_STYLE`) past OOT's four, routed to MM's archive (MM's door skeleton is OOT's). `DoorKiller` (the
fake doors), which shares `animStyle` but has only OOT's four animations, swings with OOT's child animation for Deku
Link and adult animation for the other forms.

## Transformation masks: forms move with MM's values (2026-12-11)

`Player_SetBootData` (`z_player_lib.c`) sets OOT's movement registers from the boots (walk and run speeds, how fast
the walk/run animation steps, deceleration, top speed, gravity, jump heights). While transformed, MM's row for the
form's own "boots" (MM `D_801BFE14`: `PLAYER_BOOTS_DEKU`, `_GORON`, `_ZORA_LAND`, `_FIERCE_DEITY`) replaces them, as
MM's `func_80123140` does; Iron Boots keep OOT's. MM's row has one more value, `REG(39)`, the run animation's base
step that OOT hard-codes as 1.2: the two run-animation steps in `z_player.c` use it while transformed (Fierce Deity's
is 0.6). Fierce Deity also turns slower (`REG(27)` 1200), as in MM. `Player_ComboRebuildModel` re-applies the boot data
on every change of form. Deku Link's run animation, for instance, now steps 2.5x faster than child Link's (MM's
`REG(38)` 1000 against OOT's 400), as in MM.

## Transformation masks in Ocarina of Time, stage 2b: Deku Link's spin attack (2026-12-12)

Ported from MM's player (`Player_Action_95`, `func_80839A84`, `func_808373A4`) into OOT's `z_player.c` under
`COMBO_BUILD` (`Combo_Player_Action_DekuSpin`):

- **A spins** instead of rolling (`Player_ActionHandler_Roll`), and while Z-targeting, A with the stick forward or
  centered spins instead of the jump slash/roll (`Player_ActionHandler_10`), as MM's handlers 6 and 10 do. He turns
  0x30000 in total, starting at 20000 a frame and slowing by 800, can be steered (more slowly as the spin winds
  down), and can still use C items mid-spin (`Player_ActionHandler_13`). MM's animation (`gPlayerAnim_pn_attack`,
  routed from MM's archive), its "Deku attack" and sliding sounds (MM's engine), sparkles and dust.
- **Hitting.** MM turns his body cylinder into a 30-unit attack collider with `DMG_DEKU_SPIN`. OOT has no such damage
  type (MM's bit is OOT's `DMG_ARROW_UNK2`), so the spin deals `DMG_SLASH_KOKIRI`, damage 1: enemies take it like a
  Kokiri Sword slash, and it cuts grass (MM's grass takes the Deku spin too). The cylinder is registered as an attack
  only during the spin and put back to OOT's own (radius 12, no attack) when the action changes
  (`Player_SetupAction`), as MM's `Player_SetAction` resets it.
- **Last hop.** The fifth water hop ends in the same spin, turning in the air (MM `func_808373F8` / `Player_Action_25`).
- **Trail.** While the spin animation plays, MM's hat leaves a trail (`Player_PostLimbDrawGameplay`, `PLAYER_LIMB_HAT`
  with `PLAYER_STATE3_100000`: the sword-trail effect fed with two points 2300 and 3000 units along the hat). Ported the
  same way (`Combo_Player_IsDekuSpinTrailing`), with SoH's stick trail type (white, as MM's, unless recolored in the
  cosmetics), and the trail's start let go when the spin ends so a later sword swing doesn't join on to it.
- **Smooth turning above 20 fps.** SoH's frame interpolation snaps any turn wider than 90 degrees in one frame, and
  the spin starts at about 110 degrees a frame, so it looked choppy. 2ship widens the cut-off to 0x5700 (~123 degrees)
  for the player's matrix while Deku Link spins (`FrameInterpolation_InterpolateWiderAngles`, called from `Actor_Draw`);
  the same function is ported into SoH's `frame_interpolation.cpp`, and `Actor_Draw` calls it under `COMBO_BUILD` during
  the spin and the last hop's spin (`Combo_Player_IsDekuSpinning`).
- **Camera.** OOT's camera follows the player's body facing (`playerPosRot.rot.y` from `shape.rot`), so with the body
  turning ~110 degrees a frame it lurched, and because the stick steers relative to the camera, the spin veered off
  course too. MM's normal camera follows the direction he moves instead (`NORMAL1_FLAG_1`, `unk_0F0`) and never sees
  the spin. `Camera_Update` (under `COMBO_BUILD`) hands OOT's camera his movement facing (`player->yaw`) while
  `Combo_Player_IsDekuSpinning`.
- **Ending.** As MM's `func_8083B2E4` does, a spin that ends while he is still moving goes straight into the run
  (`func_8083C858`, keeping his speed for the next spin); only a spin that ends standing goes to idle.
- **Landing.** MM's `func_80837134` gives Deku Link a landing branch of his own that skips the rest of the chain, so
  he never rolls on landing from a height (OOT rolls when the stick is held forward) and always uses the plain landing
  animation; `Player_Action_8084411C`'s landing does the same for him.
- Not ported: the Deku Flower dive that MM's `func_80839A84` checks first (OOT has no Deku Flowers).

## Transformation masks in Ocarina of Time, stage 2c: Deku Link's guard (2026-12-11)

MM gives Deku Link no shield: R makes him crouch and cover himself (`gPlayerAnim_pn_gurd`, routed from MM's archive),
and a hard cylinder around him blocks hits. Ported under `COMBO_BUILD` in `z_player.c`:

- **R** (`Player_ActionHandler_11`): Deku Link always guards, whether or not a shield is equipped and whether or not
  he is locked on (MM: `Player_IsGoronOrDeku`). pn_gurd plays from its first frame at MM's speed (2/3), with MM's
  `NA_SE_PL_CHANGE_ARMS` (MM's engine); no shield models (`Player_SetModelsForHoldingShield` skipped). Letting go
  plays pn_gurd back to its start with MM's `NA_SE_IT_SHIELD_REMOVE`. In `Player_Action_80843188` he takes OOT's
  child-with-Hylian-Shield path (no wait loop, no upper-body update), which is how MM treats Goron/Deku.
- **Blocking.** OOT's player has no `shieldCylinder`, so a static one (`sComboDekuGuardCylinder`, MM's `D_8085C318`
  with OOT's shield bumper flags) is initialised and destroyed with the player. While guarding it is a 20x30 hard AC
  cylinder at his feet and his body cylinder shrinks to it, as in MM. A hit it bounces counts as blocked: no damage, no
  recoil animation, pushed back at -18 (MM pushes Goron/Deku back too). OOT's shield quad is not used for him
  (`Player_UpdateShieldCollider` returns early).
- **Leaves.** As he crouches, leaves close over his head: MM draws `object_link_nuts_DL_00A348` at the head limb,
  scaled by `D_801C0410` (0 at frame 0, 80/110/80% at frame 2, full from frame 3) along pn_gurd, both ways; so does
  `Player_PostLimbDrawGameplay` here (`Combo_Player_IsDekuGuarding`; not in first person, where the head isn't drawn).
- Not reachable for him: OOT's raised-shield upper-body pose while Z-targeting (`func_80834758`) and the crouch stab
  (`func_808428D8`), neither of which MM's Deku Link has.

## Transformation masks in Ocarina of Time, stage 2d: Deku Link's bubble (2026-12-12)

MM's Deku Link blows bubbles with B: his Deku Nut item action runs the bow's aim / hold / fire flow, and EnArrow's
`ARROW_TYPE_DEKU_BUBBLE` is the bubble. Ported under `COMBO_BUILD`:

- **B** (`Player_ProcessItemButtons`): for Deku Link, B is OOT's Slingshot item action (`ITEM_SLINGSHOT`), whose
  upper-body flow is the one MM changes for him. It is taken in hand at once, without OOT's arm animations (its upper-body action set
  then, as the change animation's end would), and the press that does it starts blowing (`Player_UseItem`); it holds nothing in his hands (`Player_ActionToModelGroup`:
  `PLAYER_MODELGROUP_DEFAULT`, as MM's `PLAYER_IA_DEKU_NUT`), and OOT's "item not on any button" put-away leaves it
  alone. Any held item is put away across a change of form, both ways (`Player_ComboRebuildModel`).
- **Aim / hold / fire**, MM's Deku changes in each step (`func_80834380` = MM `func_808305BC`, `func_8083442C` =
  `func_808306F8`, `func_808351D4` = `Player_UpperAction_7`, `func_808353D8` = `Player_UpperAction_8`,
  `func_808350A4` = `func_80831194`): each bubble takes 2 magic as it starts (`Magic_RequestChange`, no ammo), there is
  no draw sound, his own `pn_tamahakidf` / `pn_tamahaki` animations (routed from MM's archive) stand in for the bow's
  and no upper-body tilt, the next bubble waits for the blow to finish, and without magic letting go fizzles (MM's
  `NA_SE_PL_DEKUNUTS_MISS_FIRE`). Aiming is OOT's (first person unless Z-targeting), as MM's.
- **Camera**: MM aims the bubble with its own camera mode, `CAM_MODE_DEKUSHOOT` (first person, `Camera_Subject1`, with
  the eye 5 up and 6.5 back from his focus point). OOT's slingshot (or adult bow) camera would put the eye inside the
  bubble, so `Camera_Subj3` (OOT's counterpart) takes MM's Deku values while he aims it.
- **Drawing him**: the bubble sits at his mouth (head limb, MM's offset) and he leans back as it grows (upper limb,
  bubble size x -470), as MM's `z_player_lib`.
- **The bubble** (`ARROW_COMBO_DEKU_BUBBLE` = 11 in OOT's EnArrow, handled in functions of its own so OOT's
  `ARROW_SEED`/`ARROW_NUT` range checks never see it; fields added to `EnArrow` under `COMBO_BUILD`): it grows to full
  size while held and gives out on its own after 20 frames at full size; let go, it flies slower the bigger it is,
  wobbling and shrinking, and pops when it shrinks away, hits something or touches a wall; something hard (but not a
  torch) bounces it back harmlessly. It hits as OOT's Slingshot seed (`DMG_SLINGSHOT`, MM's damage 2: OOT has no
  bubble damage; OoTMM pairs the two the other way round). MM's models (gameplay_keep DLs `06F380`, `06F9F0`,
  `06FAE0`), refracting a copy of the frame as 2Ship does (`FB_WriteFramebufferSliceToCPU`, segment 0x0F), and MM's
  sounds (breath, blow, flight, pop) through MM's engine, placed at the bubble with the new `Combo_MmSfx_PlayAt`.
- **Aiming fixes** (after testing): B blows the next bubble instead of leaving first person (MM's `Player_Action_43`
  leaves only when B's item isn't the one aimed with; OOT's `Player_Action_8084B1D8` always left on B). His head while
  he blows follows MM's `Player_OverrideLimbDrawGameplayCommon`: with a bubble his cheeks fill and his head tips
  forward by its size x 320, balancing the upper body's lean (without it the bubble left pointing up), and during the
  blow his head squashes (`D_801C03C0`); the head's matrix is pushed there and popped at the end of its post-limb draw,
  as MM's `func_80125340` / `func_8012536C`. A released bubble gets MM's 20-frame window (`unk_A73`, OOT's 4).
- Not ported: MM's water splash for a bubble entering water (`func_8088AA98`, which OOT's EnArrow has no counterpart
  for) and its splash on walls (`EffectSsSbn`, no OOT effect). B still shows his sword's icon.

## Transformation masks in Ocarina of Time: opening chests and holding items up (2026-12-12)

MM gives each form its own chest opening, and Deku Link his own way of holding up what he gets. Ported under
`COMBO_BUILD`:

- **Chest animation**: the form's `openChestAnim` from MM's `sPlayerAgeProperties` (Deku `pn_Tbox_open`, Goron
  `pg_Tbox_open`, Zora `pz_Tbox_open`, Fierce Deity `link_demo_Tbox_open`, routed from MM's archive) as OOT's
  `ageProperties->unk_98` (`Combo_Transform_AgeProperties`), and the form stands where it expects, MM's per-form
  distance from the chest (`unk_9C`: 33, 42, 36 and 44.15 against OOT's 29.43).
- **Holding it up**: Deku Link uses `pn_getA` / `pn_getB`, the other forms MM's `link_demo_get_itemA` / `B` (MM data,
  routed), in place of OOT's (`PLAYER_GET_ITEM_ANIM` in `z_player.c`: the chest, picking things up, and the turn to
  the camera); `pn_getA` lands on frame 10 as in MM.
- **Sounds**: MM plays its chest-opening sounds by form (`D_8085D74C` for Deku Link, none for the other forms; OOT's
  child list is human Link's only).
- Not changed: the item-get cutscene action (`PLAYER_CSACTION_28`'s table entry) keeps OOT's animation.

## Transformation masks in Ocarina of Time: Deku Link's attack damage (2026-12-12)

MM's enemies have damage-table rows of their own for Deku Link's spin (`DMG_DEKU_SPIN`) and bubble
(`DMG_DEKU_BUBBLE`); OOT's enemies don't, so each attack reads the OOT row that matches what MM's does, in
`CollisionCheck_ApplyDamage` (`Combo_FormAttackDamageIndex`, `z_collision_check.c`, under `COMBO_BUILD`):

- **Bubble**: MM's bubble row equals the arrow row on nearly every enemy, so OOT's arrow row (`DMG_ARROW_NORMAL`) is
  read. For the collision itself it stays a Slingshot seed (which colliders it can touch).
- **Spin**: in MM it hits like the sword on smaller enemies, and on tougher ones stuns without damage (as a Deku Nut)
  or does nothing. OOT enemies with an MM counterpart follow it: Wolfos, Tektite, Stalchild, ReDead/Gibdo, Like Like,
  Wallmaster, Floormaster, Dodongo, Leever (MM's Neo Reeba) and Lizalfos/Dinolfos (MM's Dinofos) read the Deku Nut
  row (stunned where OOT's nut stuns); Iron Knuckle, Freezard, Skulltula and Shell Blade take nothing; everything else
  keeps the sword's (Kokiri slash) row, as MM's smaller enemies do (Deku Babas, Keese, Octoroks, Skullwalltulas,
  Peahats, Poes, Bubbles, Guays, Mad Scrubs, Armos...).
- Enemies that look at the attack's damage flags themselves, rather than through their damage table, still see the
  Kokiri slash (spin) and the Slingshot seed (bubble). The other forms' attacks will be matched the same way as they
  are ported.

## Transformation masks in Ocarina of Time: the forms' instruments, sound (2026-12-12)

In MM, Deku, Goron and Zora Link play their own instruments where Link plays the ocarina (Deku pipes, Goron drums,
Zora guitar: `sPlayerFormOcarinaInstruments`); Fierce Deity's is the ocarina. Those instruments are in MM's sound data
only, so their notes are played by MM's sound engine (already running in OOT for the forms' sound effects):

- OOT's ocarina logic runs as ever (input, pitch bend and vibrato from the stick, song recognition, the staff, song
  playback). In `code_800EC960.c`, wherever OOT would sound a note with Link's own ocarina
  (`OCARINA_INSTRUMENT_DEFAULT`) while he is a Deku, Goron or Zora, the note goes to MM's engine instead
  (`Combo_MmOcarina_Note` → `MM_ComboOcarina_Note` in `mm/2s2h/ComboSfxForOot.c`, which plays it as MM's
  `AudioOcarina_PlayControllerInput` does: the instrument, vibrato and pitch on MM's ocarina channel, then
  `NA_SE_OC_OCARINA` with the bend and volume); the held note's bend, vibrato and volume follow every frame, and every
  place OOT stops its note stops MM's too.
- Other instruments stay OOT's: the teachers' (Saria, Malon, Sheik...), the frogs', the memory game's Skull Kid, and
  human Link's and Fierce Deity's ocarina. If MM's engine isn't available, OOT plays its own ocarina.
- Not yet: the forms' playing animations and instrument models (MM's `pn/pg/pz_gakki*` and the pipes, drums and
  guitar), which come in a follow-up.

## Transformation masks in Ocarina of Time: the forms' instruments, animations and models (2026-12-12)

Deku, Goron and Zora Link also play their instruments the way MM shows them (MM `Player_Action_63`, `func_808525C4`,
`func_8085255C`, and the drawing in `Player_OverrideLimbDrawGameplayCommon` / `Player_PostLimbDrawGameplay`), with
MM's animations and models (routed from MM's archive):

- Taking the ocarina out plays the form's own animation (`pn_`/`pg_`/`pz_gakkistart`), and putting it away plays that
  animation backwards, as in MM. The ocarina cutscenes (the Song of Time's door, the ocarina-getting scenes) stay OOT's.
- **Deku**: the pipes come out over his head (`object_link_nuts` mouthpiece and five pipes, with MM's scale keys); each
  note swells its pipe and plays `pn_gakkiplay`; a played song bounces all of them.
- **Goron**: the drums come out from his belly (with MM's torso squash); he waits with `pg_gakkiwait` and each note hits
  its drum with the left or right arm (MM's five hit animations, played on that arm's limbs only, as MM does), swelling
  the drum; a played song loops `pg_gakkiplay` with the drums bouncing.
- **Zora**: the guitar appears in his left hand and the strumming hand over it; the control stick tilts him and the
  guitar (as MM's does, the stick also bends the note), and each note strums for 8 frames.
- The notes come from OOT's playing staff (`sPlayingStaff`, read directly: `msgCtx.ocarinaStaff` only points at it once
  the staff is shown, after the instrument is ready, and reading it before then crashed): a note counts when its
  position moves on. OOT's ocarina logic is untouched.

## Transformation masks in Ocarina of Time: Deku Link's held-up item (2026-12-15)

Deku Link holds an item up over his head, as in MM (`Player_DrawGetItem`): while he's getting an item, it's drawn at his
position, 28 units up, instead of between his hands, which sit below his head (OOT's place for it put the item in front
of his face). The other forms keep the place between the hands, as in MM.

## Transformation masks in Ocarina of Time: the forms' ocarina camera (2026-12-15)

OOT's item cameras (`Camera_KeepOn4`: the ocarina, bottles) frame Link by his height, which OOT only knows as child or
adult Link's (`Player_GetHeight`), so a form playing the ocarina was filmed as if child-sized, far too close. As in MM:

- While Link is transformed, those cameras use the form's own height (MM `Player_GetHeight`: Deku 36, Goron 80, Zora
  68, Fierce Deity 124).
- Free play of the ocarina uses MM's ocarina camera for the form (MM `CAM_SET_ITEM1`, the KeepOn4 values for each
  form), with MM's placement of the eye: in front of Deku Link, Goron Link and Fierce Deity, to the side the camera is
  on; at a fixed angle from Zora Link. OOT's HUD and letterbox settings for it stay. Its point a little ahead of the
  form (MM `unk_10`: Zora 30, Deku 15, Goron 6, Fierce Deity 5) is added to the camera's target once, as MM does; OOT's
  KeepOn4 adds it to the eased look-at point every frame, which settles at twice the distance and left the form off
  center. Playing for an actor (OOT's
  camera that turns toward it) keeps OOT's values, at the form's height.

## Transformation masks in Ocarina of Time: Deku Link's gust launch and glide (2026-12-15)

In MM, Deku Link launches from a Deku Flower and glides under two propeller flowers. OOT has no Deku Flowers, so
**holding his guard (R) and pressing A** sends a gust under him that launches him as a fully charged flower does (MM
`Player_Action_93`'s launch: 27 units/frame up, with its dust and sound). It's free and can be used anywhere he stands.
Everything after is MM's (`Player_Action_94`):

- At the top of the launch the propellers open; the stick steers him and leans him forward, the propellers' spin carries
  him, and his body swings under them (MM's pendulum, `func_801251C4`).
- The glide lasts 600 units (horizontal) from where it started; past 300 he struggles (`pn_batabata`) as the spin
  slows, then falls (`pn_rakkafinish`). A lets go early (`pn_kakkufinish`). Landing from either, the propellers shed
  their petals.
- B drops a Deku Nut (it falls with his speed and flashes where it lands; OOT's `EnArrow` learned MM's dropped nut).
- Falling onto deep water mid-glide hops off it, as his other falls do.
- The gust makes the jump itself and starts the glide as Link's action at once (not through OOT's jump and fall
  action), marked as a midair action of its own (`PLAYER_STATE3_MIDAIR`: OOT's update otherwise hands any airborne
  Link to its fall action, `func_8083AA10`, which is what cut the first glides short), and the glide doesn't take the
  floor flag as a landing while he's still going up.

- Going up, the launch hits what it passes (MM `Player_SetCylinderForAttack(DMG_DEKU_LAUNCH, 2, 20)`, until the
  propellers open). OOT has no Deku-launch damage type: it hits as the Master Sword's slash, which is 2 damage on most
  enemies as MM's launch is, and the enemies whose MM counterparts it can't hurt (Iron Knuckle, Freezard, Shell Blade)
  take none.

- Coming down in the glide, the camera is MM's glide camera (`CAM_MODE_DEKUFLY`: `Camera_Normal1` with
  `sSetNormal0ModeDekuFlyData`): OOT's normal camera with MM's glide values where they differ from MM's normal camera
  (looking from higher up and lower down, wider: y offset -80, pitch 40 degrees, field of view 80), keeping the
  scene's distances. Z-targeting in the glide uses OOT's targeting camera (MM switches to its own parallel camera,
  `CAM_MODE_DEKUFLYZ`).

- Wind pushes the glide: OOT's own pushes already do (the Shadow Temple's fans, water spouts: `pushedSpeed`, added
  to his speed in the air too), and a room's wind of 50 or more pushes him as MM's scene wind does (MM
  `Player_UpdateCommon`: against the wind's direction, `(speed - 50) * 0.1 * 1.5` for Deku Link, never lifting him
  faster than 10 up). MM's scene wind pushes every form on foot too; OOT's rooms weren't made for that, so here it's
  only the glide. MM's wind actor (`ObjWind`: the updrafts that open his propellers, and lean him into the wind) has
  no counterpart in OOT.

The randomizer's logic doesn't count on the glide yet.

## Transformation masks in Ocarina of Time: Goron Link's punches (2026-12-15)

Goron Link punches with B, as in MM, never drawing a sword:

- **The combo** (MM `func_808335F4` / `func_80833864`): a left punch, a right punch, then a butt slam, with MM's
  animations (`pg_punchA`/`B`/`C`, their ends, and their ends while locked on) and hit windows (frames 6-8, 12-18,
  8-14; his fist is out from frame 5). B pressed during the left or right punch queues the next one (MM
  `Player_Action_84`); after the butt slam the combo starts over. The combo lasts through each punch and 4 frames
  after it, as MM's does (`unk_ADC`: the punch's length + 4; OOT's sword combo window, 8 frames, ran out mid-punch). The punches have their own attack types, placed
  before the spin attacks as in MM's list (`PLAYER_MWA_GORON_PUNCH_*`; OOT's `EnKanban` sign, which reads its cut
  by attack for the sword, skips them; the punch knocks its post, as the hammer does).
- **The hit** comes off his fist (MM `func_80126AB4`: the left fist for the first punch and the butt slam, the right
  for the second), with no sword trail. MM's Goron punch (`DMG_GORON_PUNCH`, 2 damage) hits as OOT's Megaton Hammer
  swing, its counterpart (ComboShip's hammer already hits as the Goron punch in MM): 2 damage on most enemies, and it
  breaks what the hammer's swing breaks.
- **Into a wall or the floor**, the punch shakes it as the hammer does (freeze flash, quake, rumble, the hammer's hit
  sound: MM `func_808401F4`) and stops (MM `Player_Action_85`), unless it hit what it was punching. Its swing has
  MM's whoosh (`NA_SE_IT_GORON_PUNCH_SWING`).
- No jump attack, crouch stab or spin attack (MM has none for him).
- **The flame on his fist** (MM `func_80127488`): the left punch's on his left fist, the right punch's on his right,
  fading in and out over the punch (MM's alphas by frame), with afterimages that fade over three frames (MM
  `func_80122BA4` / `func_80122C20` / `func_80122D44`, up to four). The butt slam has none, as in MM.
- **His step forward** is MM's: a form's root motion is scaled on every axis by its size (MM
  `AnimTask_ActorMovement`: Goron 0.74, Deku 0.3, Zora 1.0, Fierce Deity 1.5), where OOT's
  `AnimationContext_MoveActor` scales only the height; his punches had carried him far too far forward. This applies
  to every form's animated moves.

## Transformation masks in Ocarina of Time: the forms' B button (2026-12-15)

A transformed Link's B button shows what MM's does (MM `Player_UpdateInterface`'s B do action, drawn by
`Interface_DrawBButtonIcons` in place of the item) instead of human Link's sword:

- **Goron Link:** "Punch".
- **Zora Link:** "Punch", or "Dive" while swimming.
- **Deku Link:** "Shoot" (his bubble), or nothing until he has magic, as in MM.
- **Fierce Deity Link:** his sword's icon (MM `ITEM_SWORD_DEITY`).

The labels are MM's own (`do_action_static`), which MM has in English only, so they show in English whatever OOT's
language. OOT's own B labels still take the button when they come up, as MM's interface ones do.

## Transformation masks in Ocarina of Time: Goron Link's roll (2026-12-15)

Goron Link curls up and rolls, as in MM (`Player_Action_96`), on A out of water (MM `func_80839F98`) or landing from
a fall. Moving, he rolls off at once. Standing still, he curls up in place (MM's `pg_maru_change`), and from there
can roll off or ground pound. The roll keeps going while A is held. Letting go of A uncurls him (MM `func_80857950`, the
curl played backwards).

- **Steering:** the stick steers the ball, up to 2.6 times his run speed (MM). Turning the stick back past 135 degrees
  brakes it first. It leans into turns and with the ground across its path, and squashes and stretches with its spin.
- **Slopes and walls:** slopes pull it downhill and slow or speed it up. A fast ball (speed 12 or more) glances off
  walls, or bonks off one it hits head-on, as OOT's roll bonks: it bounces up, and trees and big crates react.
- **The hit:** the plain ball only bumps enemies, as MM's `DMG_NORMAL_ROLL` does nearly everywhere (see "Goron Link's
  damage" below).
- **The look:** MM's curled-up model (`gLinkGoronCurledDL`) replaces his skeleton while rolling, with a round
  shadow. The curl/uncurl, roll, skid and wall-reflection sounds are MM's.
- **The spiked roll** (MM's charge and dash): rolling at full speed on flat ground with 2 magic to spare charges it
  (MM's charging sound; braking or slowing resets the charge). After 50 frames the spikes come out and the ball dashes
  at its top speed (18), taking 2 magic and then 1 every 10 frames, the magic meter's border flashing (MM
  `MAGIC_STATE_CONSUME_GORON_ZORA`). It keeps going until A is let go, the magic runs out, it slows below 12, or it
  turns too sharply; then the spikes go back in. Spiked, it flies on further off ledges (gravity -1) and hits as his
  punch does on enemies (MM `DMG_GORON_SPIKES`), but as the Master Sword's slash rather than his punch's Megaton Hammer
  swing, so it doesn't break boulders or open hidden grottos. A spiked bonk off a wall uncurls him as he comes down.
- **The red glow while charging** (MM `grt_01_model` / `grt_02_model`) grows with the charge and fades as the spikes
  come out. MM's texture animations for it (`AnimatedMat`, which OOT doesn't have) are done by hand: the glow's second
  texture layer scrolls 2 a frame, the flare's colors switch every frame (red / dark red, orange / red).
- **The spiked roll's camera** is MM's (`CAM_MODE_GORONDASH` on the ground, `CAM_MODE_GORONJUMP` in the air), as
  OOT's normal camera with MM's values for them: on the ground close behind and low (distance 160-255, y offset 50,
  pitch -2 degrees, field of view 92); in the air pulled back and level (160-400, -10, 0 degrees, 80), barely following
  the ball up and down (MM `NORMAL1_FLAG_3`).
- **The ground pound** (B while rolling, MM `func_80857640`): the ball jumps up, hangs at the top, drifts down, then
  slams down leaving pale blue afterimages (MM's type 1). Landing shakes the ground as OOT's Megaton Hammer does (quake,
  rumble, and the enemies' hammer reactions), with MM's punch sound and white shockwave, and hits all around him as
  the hammer's jump attack (4 damage, radius 60). The ball turns blue and sits squashed for 10 frames, then rolls on.
  The B button reads "Pound" while rolling and nothing with the spikes out, as in MM.
- **2Ship's Goron roll settings** apply here too, so the roll is the same in both games: "Goron Rolling Fast Spikes"
  (the charge takes 8 more a frame), "Goron Rolling Ignores Magic" and "Goron Rolling Spikes Require Shield".
- **Sounds:** the charging and skidding sounds are MM's continuous ones, which MM stops the first frame they aren't
  asked for again; here they're stopped then too, and whenever the roll ends.

## Transformation masks in Ocarina of Time: Goron Link sinks (2026-12-15)

Goron Link can't swim, as in MM (`func_8083BB4C`): he wades in water he can stand in (MM's depth for him), and in
deeper water he goes down with the "swim down" animation, splashing in (with a cry from high up), then voids out back
to where he came into the area 10 frames later (MM `func_80834140` / `Player_Action_77`), through OOT's own void out
(the abyss sound, a fast fade). Rolling into deep water does the same.

## Transformation masks in Ocarina of Time: Goron Link and heat (2026-12-15)

Goron Link takes the heat as the Goron Tunic does, whatever tunic human Link wears, as in MM:

- **Hot rooms** (Death Mountain Crater, the Fire Temple): no heat timer, no "It's so hot" message.
- **Hot floors** (lava): they don't hurt him out of water (MM: only floors that are also damage walls do), and he
  doesn't catch fire standing on them (MM `Player_Action_24`).
- **Flames** on him burn out fast (MM `Player_UpdateBodyBurn`: 20, the Goron Tunic's).

## Transformation masks in Ocarina of Time: Goron Link's guard (2026-12-15)

Holding R, Goron Link curls up to guard, as in MM (`Player_ActionHandler_11` / `Player_Action_18`), shield or not and
locked on or not: MM's curled-up guard model (`gLinkGoronShieldingSkel`, with its own animation, `pg_gurdmotion`)
takes his body's place while he guards, with MM's squat sound going in and ball-to-Goron sound coming out. Like Deku
Link's guard, it's a hard cylinder around him (30 wide, 35 tall): hits on it bounce off, pushing him back without a
recoil animation (MM: `Player_IsGoronOrDeku` skips it).

## Transformation masks in Ocarina of Time: what Goron Link can't climb (2026-12-15)

As in MM:

- **No climbing:** Goron Link doesn't pull himself up ledges, or climb vines or ladders (MM
  `Player_ActionHandler_12` leaves him out).
- **No automatic jump** off a ledge he walks or runs off: he just drops (MM's walk-off check leaves him out).
- **No catching the ledge** he walks off to hang from it, for Goron or Deku Link (MM `func_80837DEC`).

He keeps the sidehops and backflips (MM gives them to him too).

## Transformation masks in Ocarina of Time: Goron Link's strength (2026-12-15)

Goron Link has a Goron's strength, as in MM (where he lifts big rocks and powder kegs without gauntlets): OOT's Silver
Gauntlets' (whose silver rocks are MM's big rocks), or the gauntlets' if those are stronger (the Golden Gauntlets). With
it he lifts bomb flowers and silver rocks. He has no age, so the Golden Gauntlets count at either age (2026-12-16:
before, child Link's gauntlets only counted as a bracelet, leaving a child Goron Link at Silver strength).

## Transformation masks in Ocarina of Time: Goron Link's damage (2026-12-15)

Goron Link's attacks hurt enemies as in MM. MM's damage is the attack's own (his punch 2, his plain and spiked roll
1, his ground pound 4) times the enemy's entry for it, which is a multiplier (x0, x1, x2, x1/2, x1/4, x3 or x4); the
Kokiri Sword's is 1 times the sword's entry. On each OOT enemy with an MM counterpart he does MM's damage over the
Kokiri Sword's there in OOT Kokiri Sword slashes, with the slash's effect; under one slash is nothing. **Stun** is
MM's 0 with a reaction: no damage, the reaction to his OOT stand-in (the Megaton Hammer's swing for his punch and
spikes, its jump attack for his pound).

| Enemy (MM counterpart) | Punch | Plain roll | Spiked roll | Ground pound |
| --- | --- | --- | --- | --- |
| Skullwalltula | 2 | 0 | 1 | 8 |
| Withered Deku Baba, Stalchild | 4 | 0 | 1 | 4 |
| Wolfos, Dodongo, Freezard | 4 | 0 | 1 | 2 |
| Iron Knuckle (armored) | 4 | 0 | 0 | 2 |
| Deku Baba | 4 | 0 | 1 | 1 |
| Like Like | 2 | 0 | 2 | 2 |
| Octorok, Poe, Poe Sisters, Skulltula, Tektite | 2 | 0 | 1 | 0 |
| Armos, Bubble, Guay, Mad Scrub, Keese, Floormaster, Peahat, ReDead, Wallmaster, Leever, Lizalfos | 2 | 0 | 1 | 4 |
| Shell Blade, Beamos | 0 | 0 | 0 | 0 |

**Bosses, minibosses and OOT-only enemies (2026-12-16).** Those without an MM counterpart take their nearest MM
equivalent's numbers. Where there's none, they take MM's bosses' (Odolwa, Goht and Majora all take 2, 0, 1, 4) or MM's
usual small-enemy values (Bad Bat, Real Bombchu, Hiploop, Takkuri: also 2, 0, 1, 4):

| Enemy (MM equivalent) | Punch | Plain roll | Spiked roll | Ground pound |
| --- | --- | --- | --- | --- |
| Bongo Bongo, Barinade, Big Octo (MM's bosses) | 2 | 0 | 1 | 4 |
| Stalfos (Garo), Dark Link (Garo Master), Dead Hand (ReDead) | 2 | 0 | 1 | 4 |
| Gerudo fighter (Gerudo pirate) | 2 | 0 | 1 | stun |
| Big Poe and field Poes (Big Poe), Cursed Skulltula (Skulltula) | 2 | 0 | 1 | 0 |
| Flare Dancer and its core (Fire Wizrobe) | 2 | 0 | 0 | 2 |
| Biri, Bari (Chuchu: blunt hits bounce off the jelly) | stun | stun | 1 | stun |
| Dead Hand's hands (Dexihand) | 0 | 0 | 0 | 0 |
| Shabom, Baby Dodongo, Torch Slug, Stingers, Moblins, Spike, Electric Tailpasaran, Skull Kid (MM's usual) | 2 | 0 | 1 | 4 |

(Until 2026-12-16 these read MM's entries as hit counts, not multipliers of his attacks' own damage: his punch was
half what it should be, his pound off either way.)

MM's numbers are in Kokiri Sword hits. Enemies child Link never meets (Freezard, Red Bubble, Torch Slug, Spike) have 0
for the Kokiri Sword, so there the unit is half the Master Sword's, with its effect. Before, Goron Link couldn't hurt
Freezards or Red Bubbles. Anubis keeps OOT's rules (only fire hurts it). Bosses that check what hit them themselves
(Gohma, King Dodongo, Phantom Ganon, Volvagia, Morpha, Twinrova, Ganondorf, Ganon) still treat his attacks as the
hammer's.

On every other enemy his punch, rolls and pound do MM's usual damage (2026-12-23), from MM's x1 entries, which nearly
every MM enemy has for them:
- the punch does 2 Kokiri Sword hits;
- the plain roll bumps (0);
- the spiked roll does 1 Kokiri Sword hit;
- the pound does 4.

Where an enemy has no Kokiri or Master Sword entry to measure by, they keep their OOT stand-ins: the Master Sword's
slash for the spikes, the Megaton Hammer's swing for the punch and its jump attack for the pound. The Razor and Gilded
Swords' damage doesn't carry over to his punch or roll.

## Transformation masks in Ocarina of Time: Goron Link's tracks (2026-12-16)

Goron Link's ball leaves tracks, as in MM (`EffectTireMark`, `z_eff_tire_mark.c`, which OOT doesn't have; ported as a
small effect of Player's own): a strip 30 units wide pressed into the floor under the ball, dark blue, fading over 62
frames (MM's 63, capped at 62 as MM's effect does), following the floor's folds. The spiked roll leaves them anywhere; the
plain roll only on soft ground. MM's soft ground is dirt, sand, shallow dirt and snow. OOT has no snow, and its floor
type 3 (MM's shallow dirt) is Jabu-Jabu's flesh, so here it's dirt and sand. The strip breaks when the ball leaves the
ground, stops rolling or is on something that moves, as in MM, and a new area starts with none.

## Transformation masks in Ocarina of Time: Goron Link's craters (2026-12-16)

Goron Link's pound and punches leave MM's crater (`En_Test`; OOT has no such actor, and its own `ACTOR_EN_TEST` is
the Stalfos). The crater opens and fades, and 20 rocks fly out of it, as in MM.

- **Where:** the pound leaves a full-size crater on the floor under him, tilted to the floor (MM `func_80857AEC`). A
  punch into a wall or the floor leaves a half-size one where it hit, tilted to the surface (MM `func_808401F4`,
  params 500).
- **How:** the crater is MM's keyframe skeleton and animation from gameplay_keep, with its animated material stepped
  by the animation's frame, and the rocks are MM's rock model. OOT has neither MM's keyframe system nor its animated
  materials, so the parts the crater uses are ported (`ComboGoronCrater.c`). The data comes from MM's own resource
  manager (`ResourceMgr_LoadRoutedData`). The skeleton's display lists are drawn inside a `gSPComboRMPush("mm")`
  bracket, so what they reference resolves in MM's archive.
- **Differences:** MM spawns an actor for each crater. Here Player owns a pool of 4, updated and drawn with him; a
  fifth replaces the oldest. A new area starts with none. MM's snow crater (`gameplay_keep_Matanimheader_06B730`)
  isn't used, as OOT has no snow floors.

## Transformation masks in Ocarina of Time: Zora Link's fins and attacks (2026-12-16)

- **Fins:** Zora Link's forearm fins are drawn, as in MM (`func_80126BD0`: MM draws them apart from his skeleton, so
  they were missing). They're folded (MM's 0.4, 0.6, 0.7) and open with MM's keys while he gets the guitar out and
  through the jump kick. They're hidden while he plays the guitar. The fin guard, the thrown fins and the swimming fins
  come with those moves.
- **Punches:** B punches with nothing in hand (never the sword), as Goron Link does: MM's punch, second punch and kick
  (`pz_attackA/B/C`, each with its end and its locked-on end). B during either punch queues the next. The punches hit
  off the fins (MM's left fin for the first, right for the second) and the kick off his right shin, with the sword's
  white trail. The kick whooshes with MM's punch swing sound.
- **Their step:** the attacks move him as MM's do. They start as MM starts them (`func_80833864`: from where his
  root is, the first frame not moving him), not as OOT's 0x209, which measured that first frame from OOT Link's root
  and added a step forward to every punch, kick and Goron punch (2026-12-16).
- **Jump kick:** his jump attack (B in a jump, or the locked-on A jump attack) is MM's jump kick (`pz_jumpAT` then
  `pz_jumpATend` on landing), a little longer (×1.1) and lower (×0.9), with MM's lighter gravity (-0.8). It has no
  voice, as in MM.
- **Damage:** MM's Zora B is the Kokiri Sword's item, so his punches and kicks hit as the Kokiri Sword's slash and the
  jump kick as its jump attack. MM's own Zora damage table comes in a later change.

## Transformation masks in Ocarina of Time: Zora Link's boomerang fins (2026-12-16)

- **Readying:** holding B as a punch ends readies the fins, as in MM (`Player_ActionHandler_8`): the punch's own
  wind-up (`pz_cutterwaitA/B/C`), then the held loop. The fins open to full size on his arms.
- **Aiming:** held, they aim as OOT's boomerang does: first person (OOT's boomerang aiming camera) unless locked on.
  It's OOT's boomerang's own state (`PLAYER_STATE1_USING_BOOMERANG`), as in MM, where it's the bow's.
- **Throw:** letting go of B throws both, one from each hand (`pz_cutterattack`, 6th frame). Each sweeps out to its
  side, then curves back, or curves in on a locked-on actor. They fly through what they hit, splash through water and
  carry back items and Gold Skulltula tokens (not heart pieces or containers, as in MM). A wall turns them back. Each
  one caught plays his catch (`pz_cuttercatch`). A thrown fin is off his arm until it's back. He can't punch while
  they're out. The camera follows them as it follows OOT's boomerang.
- **The fins:** MM's flight (`func_808A2918`) and look (`gameplay_keep_DL_06FE20` / `06FF68`) on OOT's boomerang actor,
  `En_Boom` (params `COMBO_EN_BOOM_ZORA_FIN_LEFT` / `_RIGHT`). They keep OOT's boomerang's hit, with MM's 2 damage: they
  stun what OOT's boomerang stuns, and OOT's boomerang switches and targets (Jabu-Jabu's) take them. Like OOT's
  boomerang, they fly through Jabu-Jabu's tentacle wall.
- **Difference:** in MM, Zora Link's fins also stay open after his punches until he puts them away (his B is an item
  he draws). Here they open only while readied, thrown and caught.

## Transformation masks in Ocarina of Time: Zora Link's guard (2026-12-16)

Zora Link guards with his fins on R, as in MM, where he guards as human Link does with a shield:
- **Standing:** R gives OOT's full-body guard, when not locked on.
- **Locked on:** the upper-body guard.
- **Fins thrown:** no guard until they're back.
- **Look:** his right fin becomes MM's guard fin (`object_link_zora_DL_0110A8`) and his right hand a fist (MM's
  shield hand model for Zora is the closed hand).
- **Collider:** the guard is OOT's shield collider on that hand. It's metal, as MM's is: sparks, no burning, no
  reflecting.
- **No form carries human Link's shield:** as in MM, Deku, Goron and Zora Link have no shield equipped while
  transformed; it's back when he's human again. So Zora Link's guard is never the Deku Shield (no burning) or the Mirror
  Shield (no reflected light). Before, a shield on Link's back also covered Deku and Goron Link from behind.

## Transformation masks in Ocarina of Time: Zora Link's dive (2026-12-16)

- **Breathing:** Zora Link doesn't run out of air under water (MM `func_8083BB4C` keeps his underwater timer at 0),
  and never gets the "Zora Tunic" warning.
- **Diving:** swimming, B ("Dive") takes him down, as in MM (`func_8083A04C`, `PLAYER_BOOTS_ZORA_UNDERWATER`). He
  sinks and walks on the bottom, where he can punch, guard and throw his fins. A ("Surface", MM's label) brings him back
  up; he also stops diving once out of the water.
- **How:** his dive is OOT's Iron Boots state on him without the boots equipped. OOT's own boot changes in water do the
  sinking, landing and rising, with MM's movement values for his dive (MM's in-water row: gravity -140). So what reacts
  to the Iron Boots reacts to his dive too (the Water Temple's whirlpools, the Shadow Temple's fans), as a heavy Zora
  on the bottom. A form change puts back the equipped boots.

## Transformation masks in Ocarina of Time: Zora Link's fast swim (2026-12-16)

- **Start:** swimming, A held rolls him into MM's fast swim (`Player_Action_56`: `pz_waterroll`, then the `pz_fishswim`
  loop, MM's dash and swimming sounds). A on the surface reads "Swim" (MM's label) in place of OOT's "Dive"; Zora Link
  has no OOT duck dive.
- **Steering:** while A is held, the stick's up and down tilts him (MM's default: up swims up) and its sideways turns
  him, rolling his body; pushed hard sideways, he spins all the way round (MM's roll sound).
  - Near the surface he stays just under it.
  - He bounces off the bottom, kicking up silt.
- **Leaping:** steering steeply up at the surface, he leaps out (MM `Player_Action_28`), flying in an arc in the
  swimming pose.
  - Back in the water, he swims on.
  - Landing on ground, he rolls; diving steeply onto it hurts.
  - A running jump into deep water starts the fast swim too (MM `func_8083B930`).
- **Ending:** letting go of A, he slows into the swim's idle (`pz_swimtowait`); A again rolls him back in. B dives (the
  previous section) and ends it.
- **Look:** his body tilts (OOT's swim pitch, `unk_6C2`, MM's `unk_AAA`) and rolls (MM's `unk_B86[1]`) with the swim.
  His arm fins fold away as he rolls in, and MM's swept-back swim fins (`object_link_zora_DL_010868` / `010978`) spread
  with his roll's speed, then fold back as he slows (MM's scale keys).
- **Not yet:** MM's camera for the fast swim and its fin trails; bonking into walls (he slides along them).

## Transformation masks in Ocarina of Time: Zora Link's electric barrier (2026-12-16)

- **When:** swimming (or leaping out of the water), R held raises MM's electric barrier while he has magic
  (`func_8082F164` / `func_8082F1AC`).
- **Magic:** it takes 2 magic, then 1 every 10 frames, the meter's border flashing, as Goron Link's spikes. Below 16
  magic it's weaker. Let go, or out of magic, it fades over 5 frames.
- **Look and sound:** MM's barrier model (`object_link_zora_DL_011760`, its texture scrolling, its vertices' alpha by
  the barrier's strength), around him swimming and rolling with him in the fast swim. MM's crackle, and the scene's
  light shifts to MM's blue-white barrier lighting, with a point light circling him.
- **What it does:** it shocks what it touches: a cylinder around his body (MM's radius 50, height 80). OOT has no
  electric attack, so it hits as a Deku Nut: a stun without damage, close to MM's barrier, which stuns most enemies
  without hurting them. MM's own barrier damage comes with Zora Link's damage table.

## Transformation masks in Ocarina of Time: Zora Link's damage (2026-12-16)

Zora Link's attacks hurt enemies as in MM, read the same way as Goron Link's: MM's damage (his punches and kicks 1,
his jump kick 2, his fins 2, his barrier 2, times the enemy's multiplier) over the Kokiri Sword's there, in OOT Kokiri
Sword slashes with the slash's effect. **Stun** means no damage, with the reaction to his OOT stand-in (OOT's
Boomerang for the fins, the Deku Nut for the barrier, both of which stun nearly everything): MM's barrier shocks most
enemies without hurting them, and a few shrug off the fins with a stun. A barrier that hurts also stuns, where the
enemy's Deku Nut entry does (MM's shock). 0 is nothing. His jump kick does twice the punch below.

| Enemy (MM counterpart) | Punch / kick | Fins | Barrier |
| --- | --- | --- | --- |
| Like Like | 2 | stun | 4 |
| Stalchild | 1 | 1 | stun |
| Mad Scrub, Withered Deku Baba, Skullwalltula, Shell Blade | 1 | 2 | 2 |
| Bubble, Guay, Deku Baba, Keese, Floormaster, Peahat, Skulltula, Tektite, Wallmaster, Wolfos, Leever, Lizalfos | 1 | 2 | stun |
| Dodongo, ReDead | 1 | stun | stun |
| Octorok, Poe, Poe Sisters | 1 | 2 | 0 |
| Armos, Freezard | 1 | 0 | 0 |
| Iron Knuckle (armored), Beamos | 0 | 0 | 0 |
| Bongo Bongo, Barinade, Big Octo (MM's bosses: Odolwa, Goht, Majora) | 1 | 2 | 0 |
| Stalfos (Garo), Dark Link (Garo Master), Cursed Skulltula (Skulltula) | 1 | 2 | stun |
| Dead Hand (ReDead) | 1 | stun | stun |
| Gerudo fighter (Gerudo pirate: guards the barrier) | 1 | stun | 0 |
| Big Poe and field Poes (Big Poe), Flare Dancer and its core (Fire Wizrobe) | 1 | 2 | 0 |
| Dead Hand's hands (Dexihand) | 0 | 2 | 2 |
| Biri, Bari (Chuchu) | 1 | 2 | 2 |
| Shabom, Baby Dodongo, Torch Slug, Stingers, Moblins, Spike, Electric Tailpasaran, Skull Kid (MM's usual) | 1 | 2 | stun |

(Until 2026-12-16 these read MM's entries as hit counts: his fins and barrier did half, his jump kick no more than
a punch.)

Before, his fins only did what OOT's Boomerang does (stun, or kill only the weakest), and his barrier only stunned as a
Deku Nut. Iron Knuckles are immune to all three in their armor in MM, so Zora Link can't fight them.

Elsewhere his punches keep the Kokiri Sword slash's entry, his fins the Boomerang's and his barrier the Deku Nut's. The
Razor and Gilded Swords' damage no longer carries over to his punches (they carry the Kokiri Sword's hit flags).
Bosses that check what hit them themselves (Gohma, King Dodongo, Phantom Ganon, Volvagia, Morpha, Twinrova, Ganondorf,
Ganon) still treat them as those three.

## Transformation masks in Ocarina of Time: Zora Link's fast swim, polish (2026-12-16)

- **Camera:** swimming fast in open water, the camera is MM's dash camera for it (MM `CAM_MODE_GORONDASH` in the
  water setting, `sSetNormal3ModeGoronDashData`): close behind him, nearly level and wider (field of view 80). Leaping
  out of the water, it's OOT's free-fall camera (MM `CAM_MODE_FREEFALL`). Water with a camera of its own (some
  dungeon rooms) keeps it.
- **Fin trails:** in the water, each of his swept-back swim fins leaves a pale blue trail for 8 frames (MM's sword
  trails recolored by `Player_OverrideBlureColors(1, 8)`). OOT's player has only his sword's trail, so the fins get
  two of their own. SoH's trail duration setting applies to them.
- **Walls:** swimming fast head-on into a wall (or a tree, or a big crate), he bonks off it as MM's does
  (`func_80840A30` in `Player_Action_56`): a quake, a rumble and the thud, then he drifts back at a fifth of his speed
  (`link_swimer_swim_hit`, MM `Player_Action_61`) into the swim's idle.

## Transformation masks in Ocarina of Time: Deku and Goron Link, MM rules missed (2026-12-16)

A pass over MM's player code for everything it does differently for Deku and Goron Link found these still missing:

- **Deku Link doesn't press floor switches.** He's too light: MM's `Player_Init` withholds
  `ACTOR_FLAG_CAN_PRESS_SWITCHES` from him, the same flag OOT's floor switches (`Obj_Switch`, Jabu-Jabu's) check.
  Switches that only look for Link standing on them (platforms, Fire Temple pillars) still react.
- **Deku Link lifts nothing:** pots, bushes, rocks, bombs, Cuccos (MM `func_8083798C` / `Player_ActionHandler_2`). No
  "Grab" label for them either. Chests and items held up are unchanged.
- **Goron Link never catches a ledge in the air** (jumping or falling against one), nor Deku Link once he has used his
  five water hops (MM `Player_Action_25`). Walking off ledges was already handled.
- **Only human Link rides Epona** (MM `Player_ActionHandler_3`): a transformed Link gets no "Climb" label by her and A
  doesn't mount. MM shows a message about it, which OOT doesn't have, so nothing happens.
- **Deku Link drinks with his own animations** (MM `Player_Action_67`): `pn_drinkstart`, `pn_drink` while it takes
  effect, and `pn_drinkend`, which pauses on its fifth frame for a puff in front of his mouth (MM `func_808530E0`) while
  his head squashes (MM `D_801C03E0`).

## Transformation masks in Ocarina of Time: Fierce Deity Link's sword (2026-12-16)

Fierce Deity Link fights with his own sword, two-handed, as in MM (`PLAYER_IA_SWORD_TWO_HANDED`):

- **Always in hand.** B swings it whatever B holds, and with no button pressed he takes it out again whenever it's
  put away (MM `Player_ProcessItemButtons`), out of water. It's carried by OOT's Biggoron's Sword item action (OOT's
  two-handed sword: its animations, spin attack, swing sound and damage for now), drawn as his own blade in his left
  hand (MM `gLinkFierceDeityLeftHandHoldingSwordDL`).
- **On B whatever B shows (2026-12-16).** OOT puts an item away when no button holds it
  (`VB_PUTAWAY_BECAUSE_DISABLED_ITEM_BUTTONS`); his sword counts as on B, as Deku Link's bubble does. Before, it was
  put away as soon as it was out and he drew it again, over and over.
- **Never the Giant's Knife.** It doesn't break, doesn't count as broken, and charges spin attacks whatever the
  knife's state.
- **Guard.** R guards with it, always, locked on or not (MM `func_80830B88`), with OOT's two-handed sword guard.
- **Items.** Only bottles and the Fierce Deity's Mask (to take it off) from the C buttons, as MM allows him; no
  ocarina, no other masks.

His sword beams, speed and damage table come in the next steps.

## Transformation masks in Ocarina of Time: fixes from testing Zora Link (2026-12-16)

- **Changing form with something in hand** empties his hands at once, as MM's change does, instead of the new form
  playing human Link's put-away (with the Master Sword's own animation) — all forms.
- **No punch without B.** Goron and Zora Link's punches only come from a press of B. OOT's held-item change asks for
  its item to be used when it ends, which putting something away (a sword when transforming, a bottle) turned into a
  punch.
- **Zora Link's jump kick from Z-targeting:** A with the stick forward while Z-targeting does his jump kick, as OOT's
  jump slash (MM `Player_ActionHandler_10`), unless his fins are thrown.
- **Zora Link's barrier on land:** guarding (R) with B held puts it up, as in MM (`func_8082F164(BTN_R | BTN_B)`).
- **Zora Link's leap** out of his fast swim keeps its arc and his swimming pose: OOT's fall (`func_8083AA10`) took any
  airborne action without its mid-air flag, and turned the leap into a fall with arms out.

## Transformation masks in Ocarina of Time: Fierce Deity Link's sword beams (2026-12-16)

- **Beams.** A slash while locked on (Z-targeting an enemy or anything else, or parallel) fires a sword beam from his
  waist, pitched towards what he's locked on to (MM `Player_ActionHandler_7` / `func_808332A0`). It costs 1 unit of
  magic, taken at once while no other magic is in use (MM `MAGIC_CONSUME_DEITY_BEAM`; the Lens of Truth goes off).
  With no magic, or no magic meter, there's no beam and the slash still hits.
- **The beam** is MM's (`En_M_Thunder`'s sword-beam subtype, as a mode of OOT's `En_M_Thunder`): 80 units a frame,
  growing to scale 12 as it fades over 20 frames, lighting the room like a spin attack, drawn with MM's
  `gSwordBeamDL` in the colors of MM's great-spin beam. Until his damage table comes, it hits as a Master Sword spin
  attack (MM's `DMG_SWORD_BEAM` has no OOT counterpart).
- **Sparkles.** While he's locked on, his blade sparkles pale cyan (MM `func_80844D80`): his blade's tip and base are
  tracked even when he isn't swinging it, as MM does for him.

## Transformation masks in Ocarina of Time: Fierce Deity Link's movement (2026-12-16)

- **Speed.** For the same stick, he moves half again as fast as the other forms, up to his speed cap (MM
  `Player_CalcSpeedAndYawFromControlStick`: walking, running, rolling, swimming targets all go through it).
- **Wading.** He climbs out of water onto a ledge as if wading in water up to 80 deep (human Link: 50; MM
  `Player_ActionHandler_12`), his height being half again Link's. His swimming depths were MM's already.

## Transformation masks in Ocarina of Time: where the Fierce Deity's Mask works (2026-12-16)

A seed setting next to the mask, "Fierce Deity's Mask Usable" (`RSK_COMBO_FIERCE_DEITY_WHERE`):

- **Boss Rooms** (default, as in MM): the mask only works in a boss's room: Gohma's, King Dodongo's, Barinade's,
  Phantom Ganon's, Volvagia's, Morpha's, Twinrova's, Bongo Bongo's, Ganondorf's and Ganon's. Elsewhere it gives the
  error sound. Leaving such a room (a blue warp, a door, Ganon's Castle collapsing), Fierce Deity Link turns back into
  himself as soon as he can change, as MM takes the mask off.
- **Anywhere:** wherever the other transformation masks work.

Outside a randomizer seed (the Dev Tools picker) it works anywhere. Logic will read this setting with the forms'
logic.

## Transformation masks in Ocarina of Time: Fierce Deity Link's damage (2026-12-16)

MM gives each attack a damage of its own, which an enemy's damage-table entry multiplies (x0, x1, x2, x1/2, x1/4,
x3 or x4). Fierce Deity Link's sword hits with the swords' flag, so its multiplier on an enemy is the Kokiri Sword's:

- **His sword** does 4 where the Kokiri Sword does 1, 8 in a jump attack (MM `D_8085D09C`, the two-handed sword's
  damage while transformed): on every OOT enemy, 4 or 8 of OOT's Kokiri Sword slashes (half the Master Sword's where
  child Link's sword does nothing), with the slash's effect. Enemies the Kokiri Sword can't hurt, he can't either.
- **His beam** (3, `DMG_SWORD_BEAM`) only hurts bosses and a few enemies in MM: bosses x2 (Odolwa, Majora), Stalchild
  x2, Dinolfos and Big Poe x1. So 6 slashes on OOT's bosses (and Big Octo) and Stalchildren, 3 on Lizalfos/Dinolfos
  and Big Poes. Every other enemy it passes through untouched, no damage and no reaction, as MM's 0 entries with no
  effect do; it still hits switches and anything that isn't an enemy.
- Bosses that judge what hit them themselves (Gohma, King Dodongo, Phantom Ganon, Volvagia, Morpha, Twinrova,
  Ganondorf, Ganon) still see the Biggoron's Sword and a Master Sword spin attack.

## Transformation masks in Ocarina of Time, stage 6a: logic, Goron Link's heat and strength (2026-12-16)

With the Goron Mask (`RG_COMBO_MASK_GORON`), logic counts what Goron Link does:

- **Heat:** the mask stands in for the Goron Tunic (`CanUse(RG_GORON_TUNIC)`, so `FireTimer()` too): no heat timer
  for Goron Link, and lava floors don't hurt him. Where logic also needs an item in the heat (the Hookshot in the Fire
  Temple, say), he turns human for it: OOT then starts its heat timer afresh (health / 2 seconds) and stops it when he
  changes back, so each such moment has the tunic-less timer, far more than an item's use.
- **Strength:** it stands in for the Goron's Bracelet (`HasItem(RG_GORONS_BRACELET)`: bomb flowers, rocks, the
  bracelet's blocks) and the Silver Gauntlets (`CanUse(RG_SILVER_GAUNTLETS)`: silver rocks and blocks), at either age
  (`Player_GetStrength`, also behind OOT's pushable blocks). Not the Golden Gauntlets.
- The few places that take the tunic as an alternative to taking damage (Shadow Temple's spike floors, MQ Dodongo's
  Cavern's lava room boulders, the Thieves' Hideout soup) accept the mask too; each also accepts taking the damage.

## Transformation masks in Ocarina of Time, stage 6b: logic, the forms' own pass, and Zora Link underwater (2026-12-16)

**Evaluating as a form.** Some form abilities can't be mixed with Link's items in one go: Zora Link sinking to the
bottom of the Water Temple can't fire the Hookshot there. So every logic condition (events, locations, entrances) that
fails as human Link is evaluated again as each form whose mask Link can use (`Logic::ComboEvalWithForms`). In that pass
`CanUse` answers only what the form can do (`Logic::ComboFormCanUse`): its own abilities, plus what every form does as
Link does (its instrument for the ocarina's songs, bottles, changing masks), and none of Link's swords, shields, tools,
boots or spells. No form crawls; Goron and Deku Link don't climb, Zora Link does. A condition that passes as human Link
isn't evaluated again, so this costs time only where it can matter.

**Zora Link underwater:**

- **Swimming:** as Zora Link, `HasItem(RG_BRONZE_SCALE)` ("can swim", for the swim shuffle) is true; in-game, the swim
  shuffle no longer voids Zora Link out of water he can't swim in without the item. Deku and Goron Link can't swim in
  their pass.
- **Diving:** as Zora Link, the scales (`HasItem(RG_SILVER_SCALE)`, `RG_GOLDEN_SCALE`) and the Iron Boots
  (`CanUse(RG_IRON_BOOTS)`, which OOT's logic only ever needs in water) are true: his B dive takes him to the bottom
  and holds him there as the boots do, and he swims back up.
- **No drowning:** the Zora Tunic (`CanUse(RG_ZORA_TUNIC)`, so `WaterTimer()`) is true as Zora Link, and also as human
  Link with the mask: turning human underwater (in Iron Boots), he gets OOT's underwater timer afresh, as with no
  tunic, and it stops when he changes back.

## Transformation masks in Ocarina of Time, stage 6c: logic, the forms' ranged hits (2026-12-16)

Two more abilities in the forms' own logic pass (stage 6b):

- **Zora Link's fins** count as the Boomerang (`CanUse(RG_BOOMERANG)`) at either age: they hit as it does (stuns,
  switches, grass) and carry back items and Gold Skulltula tokens. Not where they differ: they don't carry heart pieces
  (as in MM: Zora's River's two), and they turn back at walls OOT's Boomerang flies through, so none of Jabu-Jabu's
  Belly's Boomerang uses count them.
- **Deku Link's bubble** counts as the Slingshot (`CanUse(RG_FAIRY_SLINGSHOT)`, and so `CanHitEyeTargets()`) at either
  age, with a magic meter (it costs magic, not seeds): it hits as a seed (eye and crystal switches, Skulltulas,
  stuns). Not for the Lost Woods target, a Slingshot game's prize.

The forms are tried in turn: Zora Link, then Deku Link. A location's own check is known to the pass
(`Logic::ComboFormCheck`), for exceptions like these.

## Transformation masks in Ocarina of Time, stage 6d: logic, the forms' fighting (2026-12-17)

The forms fight in their own logic pass (stages 6b and 6c), at either age, as the weapons their hits are in-game:

- **Goron Link's punch and ground pound** count as the Megaton Hammer (`CanUse(RG_MEGATON_HAMMER)`): they carry its
  swing's and jump attack's damage flags, so they break bronze boulders, brown rocks and big crates, flatten rusty
  switches and the Fire Temple's hammer steps, and hit Volvagia.
- **Zora Link's punches and jump kick** count as the Kokiri Sword (`CanUse(RG_KOKIRI_SWORD)`): they hit as its slash
  and jump attack (enemies, grass, pots, switches).
- **Fierce Deity Link's sword** counts as the Biggoron's Sword (`CanUse(RG_BIGGORON_SWORD)`), its item action
  in-game. He is tried only where the Fierce Deity's Mask works: anywhere, or, with the "Boss Rooms" setting, in a
  boss's room (`CanUse(RG_COMBO_MASK_FIERCE_DEITY)` checks the region's scene).
- Deku Link's spin, short and weak, isn't counted.

Enemies MM's damage tables leave a form unable to hurt don't count as killed by it: an armored Iron Knuckle and a
Beamos for Zora Link; a Shell Blade, a Beamos and a Bari (its jelly bounces his punch) for Goron Link.

OOT's tricks are Link's (jump slashes, item extension, hover boosts): in the forms' pass, every trick is off. The forms
are tried in turn: Zora, Deku, Goron, then Fierce Deity Link.

## Transformation masks in Ocarina of Time, stage 6e: logic, the forms' own tricks (2026-12-17)

The forms' movement goes in logic as tricks (`RT_COMBO_*`, under the general tricks, off by default). OOT's own tricks
stay off in the forms' pass (stage 6d); these are the ones it uses.

- **Deku Link's Flight as Hover Boots** (`RT_COMBO_DEKU_FLIGHT`, "CmbDkFly"): as Deku Link, the Hover Boots
  (`CanUse(RG_HOVER_BOOTS)`) are his gust launch (R + A in his guard) and the glide after it (600 units), or his hops
  across water: over gaps, lava, quicksand and water. He also crosses Gerudo Valley's broken bridge, both ways at
  either age, where a child's Cucco jump goes (`Logic::ComboFormTrick`, for spots no item stands in for): the launch
  rises about 100 units before the glide, more than the Cucco's jump. A low ceiling can cut the launch short, hence a
  trick.

Not in logic: Goron Link's roll jumps and Zora Link's leaps. Rolling off an edge, the spiked roll (18 units a frame)
drops about 35 units over a 150-unit gap, so it only crosses to lower ground, which the logic already reaches by
falling; the leap out of water rises about 90 units. Either needs spots checked in-game before it can be counted.

## Transformation masks in Ocarina of Time: the forms' idles, as MM's (2026-12-17)

As MM's `Player_GetIdleAnim` and its fidget check (`Player_ChooseNextIdleAnim` here):

- Zora Link stands in his own idle (`pz_wait`), Goron Link in his (`pg_wait`); Deku and Fierce Deity Link in Link's.
- Deku, Goron and Zora Link don't fidget (no looking around, stretching, sword swings or shield and tunic
  adjustments, no shivering or panting): only their idle plays. Fierce Deity Link fidgets as Link does.
- Readying an item (`func_80834D2C`, MM `func_80830E30`), the legs go to the form's idle; Zora Link's keep what
  they're doing while he readies his fins.

## Transformation masks in Ocarina of Time: instant fin recall (2026-12-17)

2Ship's "Instant Fin Boomerangs Recall" (`Enhancements/Equipment/InstantRecall.cpp`), for Zora Link's fins in OOT:
a setting of the same name in SoH's Enhancements menu, under Boomerang (`gEnhancements.InstantFinRecall`, off by
default; each game's own, as MM's is). With it on, B pressed while the fins are out brings back at once every fin not
carrying something: it's caught as it would be (`EnBoom_Destroy`, Link's catch). A fin carrying an item or a Gold
Skulltula token flies back with it, as in 2Ship. In `Combo_Player_ZoraFinWait`, his upper body's action while they fly.

## Transformation masks in Ocarina of Time: MM's Goron and Zora Masks replace OOT's (2026-12-17)

OOT's own Goron and Zora Masks do nothing in a randomizer but change some NPCs' lines. With MM's Goron Mask in OOT on
(`RSK_COMBO_MASK_GORON`, "Goron Mask (MM Transformation in OoT)"), OOT's Goron Mask is gone; the same for the Zora
Mask (`RSK_COMBO_MASK_ZORA`):

- **Shuffle Masks:** OOT's mask isn't added to the pool (`item_pool.cpp`). MM's is, as before: one Goron Mask.
- **Starting with the mask** (`RSK_STARTING_GORON_MASK` / `_ZORA_MASK`): Link starts with MM's mask instead
  (`starting_inventory.cpp` for logic, `savefile.cpp` in-game: its obtained flag and the trade slot), and it's taken
  out of the pool.
- **Happy Mask Shop** (Shuffle Masks off): the shop doesn't lend OOT's Goron and Zora Masks; their shelf spots are sold
  out (`EnOssan_SpawnItemsOnShelves`). The other masks are lent as before.
- **Shared Items:** "Shared Goron Mask" links OOT's own mask, which no longer exists; with the option on it finds none
  and leaves MM's alone (as the combined fill already does), and its tooltip points to "Shared Goron Mask (Transform)".
  Same for Zora.

- **Names:** with only one Goron Mask and one Zora Mask in OOT, MM's are shown as plain "Goron Mask" / "Zora Mask"
  (OOT's own masks' names, in every language): the item get message, shop names, the check and item trackers, their
  hints ("the Goron Mask"), and in MM when found there (the dump's `displayName`). `Combo_ItemDisplayName`
  (`combo/ComboItemNames.h`). Their item names stay "Goron Mask (Transform)" / "Zora Mask (Transform)": names identify
  items (spoilers, the combined fill, Shared Items), and OOT's own masks have the plain ones.

The options' descriptions say so, and no longer say the transformation masks are out of logic (stage 6).

## Excluded Items (2026-12-17)

A section of the combined randomizer menu (after Shared Items): items the player takes out of either game's item pool.
`combo/rando/ExcludedItems.h`.

- **Menu:** "Add Items..." opens a searchable list of both games' pool items under the current settings (read from
  each game's dump, as the plandomizer's Load does, so on the file-select screen only; Refresh re-reads them after a
  settings change). Progression items show in gold. The excluded ones are listed with a Remove button each, and
  Clear All. Stored as `gCombo.Rando.ExcludedItems.Oot` / `.Mm`, JSON arrays of pool item names.
- **Generation:** soh.dll copies the lists into its dump (`comboExcludedItems`), and the combined fill takes every
  pool copy of each excluded item out (`CrossWorldCombinedFill`, right after the pools are parsed, before Shared
  Items), putting a junk item of the same game in each one's place (the game's junk names in turn, sorted:
  deterministic and RNG-free). Dungeon rewards are never taken out (bosses hold them). An item that isn't in the pool
  (off, a starting item, or left on its vanilla check by the settings, like the Wasteland carpet salesman's Bombchus)
  isn't affected; the log says so.
- **Logic:** the fill never owns an excluded item, so logic plays without it. A seed that can't be finished without
  one fails to generate; the error ends with "Excluded Items took out progression the seed may need: ..." naming the
  excluded progression items.
- Before Shared Items: excluding a shared item's OOT copy leaves the family with none, so MM keeps its own.

## Transformation masks in Ocarina of Time: Fierce Deity Link's attack movement (2026-12-17)

Fierce Deity Link plays OOT's sword animations, made at adult Link's size, while MM moves him by its own, made at child
Link's size (OOT's 0.64 of adult), times his 1.5 scale. Unshrunk, an attack's root motion carried him about half again
as far as in MM: chained z-targeted stabs (with their beams) slid him far forward. `Player_ApplyAnimMovementScaledByAge`
now shrinks his horizontal root motion by OOT's child factor (0.64) at either age, and his attacks start their root
motion as Goron and Zora Link's do (MM `func_80833864`: from where the root is), since OOT's age-scaled start (0x209)
measured from his root scaled by 1.5, which his drawn root isn't. The sword lunge (15) is unchanged, as in MM.

## Transformation masks in Ocarina of Time: Deku Link's gust with his bubble out (2026-12-17)

With Deku Link's bubble out (A showing "Put Away"), the gust from his guard launched him with the bubble's item action
still in hand: the glide was cut off before the propellers opened, dropping him straight back down. The gust now
empties his hands at once (`Combo_Player_DekuGust`), as a form change does: MM launches him from a flower, nothing in
hand.

## Transformation masks in Ocarina of Time: a form's B with no sword (2026-12-23)

With no sword, OOT never turns B back on once a ladder, a crawlspace or the like turned it off: its empty B has nothing
to do, so it stays dimmed. A transformed Link's B does something (Goron and Zora Link punch, Deku Link blows bubbles),
so B comes back on for him as soon as the scene allows it, as MM's is. Before this, the label stayed greyed out, and
the Goron ground pound, which checks B, wouldn't come out.

## Transformation masks in Ocarina of Time: Zora Link's B in the water (2026-12-23)

OOT turns B off in the water (swimming, and deep underwater), where its sword can't be used. Zora Link's B still works
there (MM: "Dive" while swimming, his punch on the bottom), so for him B stays on and isn't dimmed. The C buttons
follow OOT's rules as before.

## Transformation masks in Ocarina of Time: a form's B where B is off (2026-12-23)

A form's B (Goron and Zora Link's punch, Deku Link's bubble, Fierce Deity Link's sword) now does nothing while B is
off, as in MM (`Inventory_GetBtnBItem` gives nothing then): in the shops and houses where OOT doesn't allow B, on a
ladder, crawling. Before this it worked there anyway, behind a greyed-out label. With no sword, OOT leaves its empty B
on in those shops and houses, since it does nothing; for a transformed Link it goes off there too, and dims, as it
would with a sword. Zora Link's B stays on in the water (above).

## Transformation masks in Ocarina of Time: the forms in minigames (2026-12-23)

The minigames that put their own item on B (the Shooting Gallery's bow or slingshot, Bombchu Bowling's chus, the
Fishing Pond's rod) give it to a transformed Link too. B uses that item as it does for human Link, instead of his own
B. Goron and Zora Link don't punch, and Fierce Deity Link doesn't draw his sword. The button shows the item's icon, with
the shots or chus left, instead of the form's label. Deku Link still blows his bubble in the Shooting Gallery: each
bubble is one of the gallery's shots and takes no magic.

## Transformation masks in Ocarina of Time: the forms on ladders (2026-12-23)

Each form now climbs ladders and vine walls with MM's animations for it (MM `sPlayerAgeProperties`). Deku Link uses MM's
child Link climb, Goron and Zora Link their own, and Fierce Deity Link MM's adult Link climb. The forms already used
MM's measurements for where Link sits on the ladder between steps. Those measurements go with MM's animations, but the
climb itself had stayed OOT's for Link's age. Each step put him off by the difference, until he came off the ladder
and fell. That happened to Goron and Zora Link at either age, Deku Link as an adult, and Fierce Deity Link as a child.

## Transformation masks in Ocarina of Time: Goron Link's roll hits (2026-12-23)

Goron Link's roll, spikes and pound now hit what they run into. They hit with his cylinder, as MM's do, but OOT only
registered that cylinder's attack for Deku Link's spin and launch. Until now the ball hit nothing, and enemies it ran
into hurt him instead. As in MM:

- A hit with his cylinder's attack spares him the enemy's touch that frame. This covers Deku Link's spin and launch too.
- Coming down in the pound, nothing hits him and he hits nothing until he lands.

## Transformation masks in Ocarina of Time: Goron Link's pound landing (2026-12-23)

The ground pound's landing hits with a cylinder 60 units wide. As in MM (no OC past a radius of 30), that cylinder
neither pushes nor is pushed, and nothing hurts him in it (MM: no AC for the pound). Before this it pushed against
whatever stood near where he landed (a gravestone, a sign, a tree), and that threw him off in that direction in a
frame. The roll and spikes push and can be hurt as before.

## Check trackers: the cross-game logic (2026-12-23)

Both games' check trackers now count the parts of the logic that depend on the other game, the same way the combined
fill's two oracles do (`combo/rando/CrossTrackerLogic.h`, after `RunPlaythrough`'s exchange):

- **Teleport songs.** MM's copies of the warp songs reach their pads in Hyrule, and OOT's Song of Soaring lands at an
  active owl in Termina.
- **Cross-Game Dungeon and Boss Entrances.** OOT's tracker now builds the seed's swapped doors into its logic, as
  generation does. A swapped door leads into the other game, and what OOT put behind it is entered from Termina. A
  dungeon or boss room behind a door in the other game counts once that tracker's search reaches the door.
- **How the trackers trade.** Each tracker searches its own live save. It hands the other game's search what it gives
  that game: the songs it can play, its active owls, Termina opening (the Happy Mask Shop or an MM start), and the
  swapped doors it reaches. They go back and forth until nothing changes.

Some cross-game items need no trading. Shared Items, and OOT gear usable in MM, are put into both saves when found, so
each tracker already sees them. The combined dungeon reward counts are read straight from the other game's save; MM
now does that while it's in the background too, where it used to assume every OOT reward.

The search is redone whenever either save changes. MM's tracker refreshes every 20 frames, so it reuses the last
trade until a save changes, and OOT keeps its own results for MM's questions per save state. OOT's tracker polls MM's
save twice a second.

## SoH: Persistent Bunny Hood, from 2Ship (2026-12-23)

There's a new SoH enhancement, Enhancements > Masks > "Persistent Bunny Hood" (`soh/soh/Enhancements/PersistentBunnyHood.cpp`),
ported from 2Ship's option of the same name:

- **Toggling.** In the pause menu, press L on the Bunny Hood (child trade slot) to keep it on without a C button, and
  L again to take it off. With the GameCube-style page buttons, L is "page left", so Z toggles instead.
  - 2Ship uses A, but in SoH A on that slot already starts mask cycling.
  - A Bunny Hood worn from a button comes off when the always-on hood is turned on.
- **When it applies.** The always-on hood applies while it's owned (the rando trade flag, or in vanilla the hood in the
  slot or Mask Select open) and wearable (child, or "Masks Equippable as Adult").
  - It gives the Bunny Hood Effect (speed / jump) and counts toward the hood's play-time stat.
  - It's drawn on Link's head, ears included, unless he wears another mask. Unlike 2Ship, which draws both, SoH shows
    only the worn mask; the hood's effect stays.
  - NPCs react only to a mask Link actually wears.
- **Saving.** The state is saved per file (`persistentBunnyHood`).
- **What differs from 2Ship.** Using the Bunny Hood from a C button still wears it as usual. 2Ship toggles the
  always-on hood from the C button too.

## MM: Shuffle Fountain Fairies and Gossip Stone Fairies (2026-12-23)

Two new MM rando options (off by default), after Ship of Harkinian's fairy shuffles:

- **Fountain Fairies** (8 checks). MM's one healing-fairy fountain is Beneath the Well's: the spawner there releases
  eight fairies, and each is now a check, drawn as its item and given on touch instead of healing Link. One already
  got this cycle comes back as a plain fairy.
- **Gossip Stone Fairies** (48 checks). Playing the Song of Healing, Epona's Song or the Song of Storms to a gossip
  stone gives its check instead of the fairy (vanilla: a small fairy for the first two, a big one for Storms). It's one
  check per stone, since a stone's fairy is once per visit whichever song is played; the four grottos with gossip
  stones are one check each, as only one stone in each takes songs. The Moon's stones count too (logic: the trial's
  form, and the Goron trial's magic).

SoH's third kind, fairies from playing a song at a fairy spot, has no MM version: MM's scenes have no such spots.

## MM: Shuffle Deku Stick Bag, Deku Nut Bag and Child's Wallet (2026-12-23)

Three new MM rando options (off by default), after Ship of Harkinian's settings of the same names
(`mm/2s2h/Rando/MiscBehavior/Bags.cpp`):

- **Deku Stick Bag / Deku Nut Bag.** Link can't carry sticks (nuts) until he finds the bag, which is added to the
  pool. Until then:
  - stick and nut pickups give nothing;
  - enemies, grass and pots don't drop them;
  - shops won't sell them.

  The bag gives a full load. With Deku Stick & Nut Upgrades on, a capacity upgrade found before the bag is the bag
  (as in SoH), and the bag found after it is the next capacity upgrade.
- **Child's Wallet.** Link can't hold rupees until he finds a wallet: his rupees stay at 0 and the counter is hidden.
  One more Progressive Wallet goes in the pool, and the first one found is the Child's Wallet (99 rupees). Logic now
  needs a wallet for everything that costs rupees: shop items and Tingle maps (anything priced above 0), and the
  checks OoTMM marks the same way, listed below. Shared Wallets turns it off, as it does SoH's.
  - **Clock Town:** the bank's first reward, the lottery, the Swordsman's School Piece of Heart, Honey & Darling, the
    Deku Playground, the shooting gallery and the Treasure Chest Shop.
  - **Southern Swamp:** the swamp shooting gallery, the scrub's beans, bean refills and Koume's paid boat ride.
  - **Elsewhere:** the Fisherman's game, the Zora Hall scrub, the Ghost Hut, the Doggy Racetrack and Gorman's race.

MM's save has no "no bag" tier (a new file holds 10 sticks, 20 nuts and a 99-rupee wallet), so each bag and the
wallet are RandoInf flags. The capacities stay MM's.

## Transformation masks: the forms wear the Bunny Hood (2026-12-23)

Deku, Goron, Zora and Fierce Deity Link can wear the Bunny Hood in OoT, as 2Ship's Persistent Bunny Hood lets them in
MM:

- **From a C button.** A form can put it on from a C button, at either age. While Link is transformed, the child trade
  slot and the hood ignore their child-only requirement.
- **Through a form change.** A Bunny Hood already on stays on when Link changes form; any other mask still comes off.
- **Persistent Bunny Hood.** With that setting on, the always-on hood works in every form too.
- **Effect.** The hood gives the form its effect (the Bunny Hood Effect setting), applied to the form's own MM run
  speed.
- **Drawing.** The hood sits on the form's head, at the place of child Link's head, as in 2Ship. It uses the child's
  model at either age, because the forms are the same at both. Goron Link's rolling ball shows no hood.

## Vulkan renderer backend: ray tracing plan, step 1 (2026-12-31)

ComboShip can now draw with Vulkan. This is the first step of the hybrid ray tracing plan: the game keeps rasterizing
the N64 scene as it does now, and later steps add ray-traced shadows, ambient occlusion and reflections, which need a
Vulkan (or D3D12) renderer. Upstream SoH and 2Ship have no Vulkan backend.

- **Where.** Settings → Graphics → Renderer API → "Vulkan", on Windows and Linux. OpenGL and DirectX 11 are unchanged
  and stay the defaults. macOS keeps Metal (Vulkan there would need MoltenVK).
- **Needs.** A GPU and driver with Vulkan 1.3 and `VK_KHR_push_descriptor`, which current NVIDIA, AMD and Intel drivers
  have. If the device lacks them, Vulkan is not offered in the list.
- **What it draws.** Everything the other backends draw: the game, the pause menu's framebuffer effects, MSAA, the
  ImGui menus, window resizing and windowed fullscreen. Shaders are generated the same way as OpenGL's and compiled
  to SPIR-V at run time.
- **Not yet.** ImGui windows can't be dragged outside the game window (multi-viewport) on Vulkan; they stay inside it.
- **Debugging.** Starting ComboShip with the environment variable `LUS_VULKAN_VALIDATION=1` turns on the Khronos
  validation layer, if it is installed, and logs its warnings.

## Transformation masks: the forms as adult Link (2026-12-31)

A form is the same at either age, so adult Link's forms now move and behave exactly as child Link's do. Run with the
same inputs at both ages, adult Link's forms used to drift apart from child Link's in four ways:

- **Boots.** The forms have their own feet (MM `PLAYER_BOOTS_DEKU`, `_GORON`, `_ZORA_LAND`, `_FIERCE_DEITY`), so OOT's
  Iron and Hover Boots now do nothing on a transformed Link, as no boots do in MM. Only adult Link wears those, and an
  adult form used to move on them:
  - Hover Boots made him slide about, and turned Goron Link's roll aside as it landed (off a ledge, it came down
    heading somewhere else).
  - Iron Boots slowed Deku Link's launch and glide.

  Zora Link's dive is still OOT's Iron Boots state on him, whatever boots are equipped.
- **Height** (`Player_GetHeight`): child Link's 44, not adult Link's 68. This is the height the camera follows, the
  depth he can sink to before voiding out (Goron Link sank nearly twice as deep), and how tall actors see him. At 68
  the camera sat higher over a form and turned differently, which changed which way the stick sent him.
- **Ledge climbs** (`Player_ApplyAnimMovementScaledByAge`): the root motion is shrunk by child Link's 0.64 at either
  age. Before this, adult forms climbed ledges half again as far forward. The jump up to a high ledge also gets
  child Link's extra lift.
- **Aiming:** Deku Link aims his bubble with child Link's camera.

Adult Link's areas have enemies that child Link's don't, and those still push him. A Deku Baba next to Link's house
pushes Link as it always has, but the fast ball gets deeper into it first, so it can be shoved up to 30 units in a
frame.

## Ray tracing, step 2: scene capture (2026-12-31)

The renderer now records the 3D scene of each frame, so the ray tracing steps after this one have geometry to trace
rays against. Nothing changes on screen: capture is off by default, and the console variable
`gRayTracing.SceneCapture` turns it on.

- **Tags.** A new display-list command, `G_RT_TAG` (opcode `0x2c`, `gSPRtTag`), marks what the draws after it are:
  `G_RT_TAG_WORLD`, `G_RT_TAG_ACTOR` or `G_RT_TAG_NONE`. Both games tag their rooms as world (`Room_Draw`) and every
  actor's model as actor (`Actor_Draw`, around `actor->draw`, so the blob shadow under it is left out). Everything
  else is untagged and left out: the sky, effects and particles, the HUD and other 2D.
- **What's captured.** Every tagged triangle, in world space, with the face culling it was drawn with. Capture happens
  before clipping and culling, so geometry off screen or facing away from the camera is included; it can still cast a
  shadow or show in a reflection. Each frame also keeps the camera's view-projection matrix. The games put the camera
  in the projection matrix, so the modelview matrix alone takes a vertex to world space. Draws under an orthographic
  projection are never captured, even if tagged.
- **Reading it.** `Interpreter::GetRtScene()` returns the last completed frame. Each rendered frame is its own capture,
  so with frame interpolation the capture matches what's on screen.
- **Checking it.** Setting `gRayTracing.DumpScene` to 1 writes the next captured frame to `rt_scene.obj` in the app
  folder, in two groups, `world` and `actor`, with the view-projection matrix in a comment.

**Limits, for the next steps:** both games skip drawing actors and rooms they think the camera can't see, so those
aren't captured. A shadow from something just off screen will need its caster drawn anyway. OoT's pre-rendered rooms
(Market, Kakariko's houses) have no 3D geometry to capture; the plan is to use their collision meshes. Textures and
alpha aren't recorded yet, so cut-out leaves and fences will be solid to rays until a later step adds them.

## Ray tracing, step 3: ray-traced shadows (2026-12-31)

**Settings → Graphics → Ray-Traced Shadows** casts real shadows from the sun and the moon outdoors, traced by the
graphics card. It needs the Vulkan renderer and a card with ray tracing (NVIDIA RTX 20-series or newer, AMD RX 6000 or
newer, Intel Arc). On anything else it does nothing, and the game looks as before. **Shadow Darkness** (10–90%,
default 45%) sets how dark a shadow is in full sunlight.

- **What casts and receives.** Every room mesh and every actor (Link, NPCs, enemies, objects) casts shadows onto
  everything opaque: the ground, walls, other actors, and Link himself. Shadows come from the frame's captured scene
  (step 2), so they move with everything that moves.
- **Where.** Outdoors only: OOT's scenes that aren't `indoors`, MM's scenes lit by the time of day. Not in
  pre-rendered rooms (OOT's Market and Kakariko houses), which have no 3D geometry.
- **The light.** The sun by day. At night it's the moon, opposite the sun as the games draw it. The shadows are as
  strong as that light is bright (its colour from the scene's lighting), and fade out as it nears the horizon, so dusk
  and dawn soften them.
- **Blob shadows.** While ray-traced shadows are drawn, actors don't draw their round blob shadows (or Link's foot
  shadows), so there aren't two shadows under everyone.
- **How it's drawn.** Each game puts a new command, `G_RT_SHADOW` (opcode `0x2d`, `gSPRtShadow`), first in the
  translucent display list, after everything opaque. There the Vulkan renderer builds an acceleration structure of the
  frame's captured triangles, works out each opaque pixel's world position from the depth buffer, and traces one ray
  towards the light; a hit darkens the pixel. Translucent surfaces, effects and the HUD are drawn after it and are
  unaffected.

**Limits:**

- **Hard edges:** one ray per pixel, so shadow edges are sharp.
- **Cut-outs:** leaves, fences and other alpha-tested textures cast solid shadows, because textures aren't captured
  yet.
- **Off-screen casters:** the games don't draw some rooms and actors when the camera can't see them, so those can't
  cast a shadow into view.
- **Testing:** tested on Linux with Mesa's software ray tracing (lavapipe) in OOT's Hyrule Field and MM's South
  Clock Town, with the Vulkan validation layer reporting nothing. Not yet tested on a real GPU.

## Vulkan renderer: offered on Windows (2027-01-01)

The Windows build's SDL2 comes from vcpkg, whose `sdl2` port leaves Vulkan out unless its `vulkan` feature is asked
for. Without it, SDL couldn't load the Vulkan loader, so the Vulkan renderer was never offered on Windows, even with
a capable GPU. Now, when SDL can't do Vulkan, the renderer does those steps itself on Windows: it loads the driver's
`vulkan-1.dll` directly (volk), asks for the Win32 surface extension, opens a plain window (no `SDL_WINDOW_VULKAN`) and
makes its surface from the window's HWND. Where SDL has Vulkan (Linux), nothing changes. When Vulkan isn't offered,
the log now says why.

## Ray tracing, step 4: ray-traced ambient occlusion (2027-01-01)

**Settings → Graphics → Ray-Traced Ambient Occlusion** adds soft shading where light has a hard time reaching: in
corners, where walls meet floors, under and around characters and objects. Unlike the shadows, it works indoors too
(dungeons, houses, caves). Like them, it needs the Vulkan renderer and a ray tracing graphics card, and does nothing
otherwise. **Ambient Occlusion Strength** (10–100%, default 60%) sets how dark the most enclosed spots get.
**Ambient Occlusion Radius** (10–120 game units, default 40; child Link is about 50 tall) sets how far away geometry
still shades a spot.

- **How it's drawn.** The same pass as the shadows (`G_RT_SHADOW`), now in two steps.
  1. For each opaque pixel, 8 short rays go out over the hemisphere above the surface. Hits closer in shade more. The
     shadow ray is traced in the same step, and both results go into a small two-channel target.
  2. The AO is blurred (5×5, only across similar depths, so it doesn't bleed over edges), then multiplied into the
     picture along with the shadow.
- **Indoors:** the games now put the pass in the translucent list indoors too, with no light, so there it's AO only.
  It's still left out in pre-rendered rooms (fixed-camera rooms with a painted background, such as Link's house and
  the shops): what shows there is a picture, with no 3D geometry to shade.
- **Blob shadows:** actors drop theirs only while ray-traced shadows are drawn; with AO alone, they keep them.
- **Better surface normals.** The normal at each pixel now comes from its neighbours on the same surface (of each pair,
  the nearer in depth) instead of screen-space derivatives. That also removes most of the speckles the shadows had on
  characters' outlines.
- `gRayTracing.AoRays` (1–32, default 8) sets the rays per pixel; it isn't in the menu.

**Limits:** AO comes only from captured geometry, so the same holes as the shadows apply (cut-out textures block
fully, casters off screen are missing). With 8 rays and no accumulation over frames, a faint pattern can show
through the blur on flat surfaces.

## Ray tracing, step 5: ray-traced reflections (2027-01-01)

**Settings → Graphics → Ray-Traced Reflections** adds reflections on water, ice and polished floors, in both games.
**Reflection Strength** (10–100%, default 100%) scales them. Like the other ray-traced settings, this needs the Vulkan
renderer and a ray tracing graphics card, and does nothing otherwise.

- **What reflects.** The games list the reflecting surfaces from the scene's collision, every game frame (actors move
  the water: adult Lake Hylia's drained level, the Water Temple's, wells):
  - water: the top of every water box in the loaded rooms;
  - ice: collision polygons of the ice material;
  - polished floors: the upward-facing stone floor polygons of a short list of scenes (for now OoT's Temple of Time,
    where stone leaves out the carpet; none in MM yet).

  The list goes to the renderer with a new display-list command, `G_RT_REFLECT` (0x2e), at the end of the translucent
  list, after the water is drawn and before the HUD.
- **How it's drawn.** The reflecting surfaces get their own instance in the acceleration structure (mask 2; the scene is
  mask 1). For each pixel:
  1. The camera's ray is traced against the reflecting surfaces, up to the opaque surface there. Water counts in front
     of it; ice and floors count only where their collision matches what's drawn.
  2. Where a reflecting surface is hit, the reflected ray is traced through the opaque scene (translucent triangles,
     such as the water itself and effects, are left out).
  3. The colour comes from a copy of the picture where the hit point is on screen and not hidden (checked against the
     depth buffer). Off-screen hits fade toward the fog colour, and rays that reach the sky take the sky from the
     picture when it's visible in that direction.
  4. The result is blended over the picture, weighted by Fresnel (more at grazing angles) and by each surface's
     reflectivity (water 0.65, ice 0.45, polished floors 0.3). Water gets small animated ripples.
- **Scene capture** now marks blended triangles, the same test as the draw's `use_alpha`, so the reflections can
  leave them out.

**Limits:**
- Reflections of off-screen things show as the fog colour, not as the things themselves: the ray tracing knows what
  geometry is there, but not its colour.
- Moving platforms' collision (dynapoly) isn't included, so their water and ice don't reflect.
- There's no blur for rough surfaces; every surface reflects like a mirror.

## Ray tracing: cheaper ambient occlusion (2027-01-02)

Ambient occlusion traced 8 rays for every pixel of the framebuffer, which slowed the game a lot at 1440p and above (and
with a raised internal resolution). Now:

- It's traced in a pass of its own, into a target of about 720 lines at most (the framebuffer's size divided by a whole
  number), so its cost no longer grows with the resolution. The target also holds each sample's depth, and the composite
  pass brings the AO back up to size from samples at a similar depth, so it doesn't bleed over edges.
- 4 rays per pixel instead of 8 (`gRayTracing.AoRays`), with their pattern varied more between neighbours.
- It fades out far away, where the radius covers only a few pixels, and no rays are traced there.
- The shadow (one ray per pixel) is still traced at full size. It and the AO are each traced only when wanted.
- The acceleration structures are built for fast tracing instead of fast building.

This replaces the two-step description and the `AoRays` default in step 4's section.

## Vulkan: paths drawn over Link (2027-01-02)

With the Vulkan renderer, the dirt paths of Hyrule Field could cover Link, who looked transparent, seen from a high
camera. Decals had a constant depth bias of -2 (from the OpenGL backend). With Vulkan's float depth buffer, that bias's
unit depends on the largest depth in the triangle, which can be huge for one that reaches behind the camera. Decals now
have only the slope-scaled bias, as with Direct3D 11, which has the same depth format.

## Ray tracing, step 6: material packs (2027-01-02)

**Settings → Graphics → Material Packs (Glow and Shine)** lets textures glow (they stay bright in ray-traced shadow, with
a halo) and shine (ray-traced reflections, and a highlight from the sun or moon). **Glow Strength** (0–300%, default 100%)
scales the halo; **Reflection Strength** also scales the shine. Packs are JSON files in mods, `materials/*.json`, by texture
name; both games have a built-in starter pack (`assets/custom/materials/starter-oot.json`, `starter-mm.json`). How to make one:
`docs/material-packs.md`.

- **Finding them.** When a texture is loaded for a draw, its name (without `alt/`, so HD packs count) is looked up in the
  active game's materials. Each game's come from its own ResourceManager, the first time they're needed.
- **The material target.** The visible triangles with a material are collected as the game draws them (clip position,
  texture coordinates, world-space normal) and drawn again into an RGBA16F target: glow, shine, and the normal. A pixel is
  kept only where its depth is what's in the depth buffer. Draws that don't write depth (flames) only add glow. This
  happens at `G_RT_SHADOW` for the opaque scene, and at `G_RT_REFLECT` for what came after.
- **Glow:** the lighting composite doesn't darken glowing pixels. After the reflections, the glowing part of the picture
  is shrunk to about 270 lines, blurred, and added back.
- **Shine:** the reflection pass also reflects at pixels that shine, by the drawing's smooth normal if it's lit, else the
  face's. The pixel's own colour tints the reflection. The highlight is traced for shadow.
- The games now send `G_RT_SHADOW` and `G_RT_REFLECT` when only materials are on, too.
- **Write Texture List** (`gRayTracing.ListTextures`) writes the names of the textures in view to `rt_textures.txt`.

**Limits:** glowing things don't light their surroundings (bounce light is a possible later step). Translucent surfaces
don't shine.

**Also fixed:** ray-traced reflections were skipped when the game draws straight to the window (no MSAA, internal
resolution 100%). They now work there as long as the window's images can be copied, which drivers normally allow.

## Ray tracing: glowing things light their surroundings (2027-01-02)

With material packs on, a texture's material can also have a `light` colour and `lightStrength`; then what has it lights
up what's around it, with ray-traced soft shadows. The starter packs give one to lava, fire, lightning, lit windows and a
few crystals. **Settings → Graphics → Glow Light** (0–300%, default 100%) scales it; 0 turns it off.

- **From surfaces to lights.** As triangles are captured (before culling, so also off screen), those with a `light` are cut
  into pieces and gathered by where they are into cells; each cell is a light with a position, area, colour, and the way
  it faces (flames, which don't write depth, shine all around). The 96 that matter most from the camera are used in the
  next frame's lighting pass.
- **No popping.** Lights fade in and out. A room's stay for 10 s after they're last drawn (behind the camera), an
  actor's go with it. Another scene starts from none (the games send the scene number with the reflector list).
- **Lighting a pixel.** In a target of about 720 lines, like the AO: every light's share without shadows, then 4 rays to
  lights picked by their share. It's smoothed along surfaces, multiplied by the surface's colour (guessed from the
  picture), and added.

**Limits:** light doesn't bounce a second time, and translucent surfaces (water) aren't lit.
