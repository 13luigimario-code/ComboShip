// combo/rando/CrossTrackerLogic.h
// ComboShip: the check trackers' cross-game logic. Header-only, compiled into soh.dll and 2ship.dll.
//
// Each game's check tracker searches its own live save. The cross-game parts of the logic need what the OTHER game
// can do: the teleport songs (MM's copies of the warp songs reach their pads in Hyrule, OOT's Song of Soaring lands at
// an active owl in Termina; CrossWarpLogic.h) and the swapped dungeon and boss doors (an OOT dungeon behind an MM door,
// a temple behind an OOT door; CrossDungeons.h). The combined fill trades these between its two oracles as
// pseudo-owned names (ComboPlaythrough.h, RunPlaythrough's exchange); the trackers trade the same names between their
// two live searches, until nothing changes. The combined dungeon reward counts need no trading: each game's logic
// reads the other's save directly when no oracle query is running.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "CrossDungeons.h"
#include "CrossWarpLogic.h"

namespace ComboRando {

// What each tracker's search takes from the other game: pseudo-owned names, the forms the oracles take.
struct CrossTrackerInputs {
    std::vector<std::string> oot; // for OOT's search: "@combo:mmWarp:n", "@combo:xd:k:age", "@combo:xr:b:age", ...
    std::vector<std::string> mm;  // for MM's search: "@combo:ootSoaring", "@combo:xt:s:age", "@combo:xb:s:age", ...
    bool portalOpen = false;      // Termina is open to OOT (the Happy Mask Shop, or an MM start)
    bool mmAsked = false;         // MM was searched at all (Termina open, or a temple / lair entered from Hyrule)
};

// One search per game, on its live save with these names: OOT's returns its GetCrossOut bits and sets portalOpen
// (Combo_SOH_Rando_GetReachableChecks's); MM's its GetCrossOut bits (0 when MM isn't there).
using CrossTrackerOotQuery = std::function<uint32_t(const std::vector<std::string>& names, bool& portalOpen)>;
using CrossTrackerMmQuery = std::function<uint32_t(const std::vector<std::string>& names)>;

// Settles the names each tracker's search takes, as RunPlaythrough settles a sphere: OOT searched, then MM (asked
// "closed" when only a swapped temple or lair lets Link into Termina), then each other's new abilities handed over,
// again until nothing changes. mmStart: Termina is open from the start (#135).
inline CrossTrackerInputs SettleCrossTracker(const CrossDungeonPairs& dungeons, const CrossBossPairs& bosses,
                                             bool mmStart, const CrossTrackerOotQuery& ootQuery,
                                             const CrossTrackerMmQuery& mmQuery) {
    CrossTrackerInputs in;
    CrossWarpLatch warps;
    CrossDungeonLatch doors;
    const bool terminaBits = !dungeons.empty() || !bosses.empty();
    bool portal = mmStart;

    auto askOot = [&] {
        bool open = false;
        const uint32_t out = ootQuery(in.oot, open);
        portal = portal || open;
        return out;
    };
    auto askMm = [&] {
        std::vector<std::string> ask;
        if (!CrossMmQueryOwned(portal, doors, in.mm, ask))
            return 0u;
        in.mmAsked = true;
        return mmQuery(ask);
    };

    uint32_t ootOut = askOot();
    uint32_t mmOut = askMm();
    // Each round only ever adds names (the latches), so this ends; the cap is a backstop.
    for (int round = 0; round < 32; round++) {
        bool again = ApplyCrossWarps(ootOut, portal ? mmOut : 0u, portal, mmStart, in.oot, in.mm, warps, terminaBits);
        if (ApplyCrossDungeons(dungeons, ootOut, portal ? mmOut : 0u, (mmOut & CW_MM_OUT_AGE) != 0, in.oot, in.mm,
                               doors)) {
            again = true;
        }
        if (ApplyCrossBosses(bosses, ootOut, mmOut, (mmOut & CW_MM_OUT_AGE) != 0, in.oot, in.mm, doors))
            again = true;
        if (!again)
            break;
        ootOut = askOot();
        mmOut = askMm();
    }
    in.portalOpen = portal;
    // MM's own search takes what MM was asked with: "closed" when only a swapped temple or lair opens Termina.
    if (!portal && in.mmAsked)
        in.mm.push_back(kCwMmClosed);
    return in;
}

// FNV-1a, for the trackers' save signatures (a search is redone only when a save it reads has changed).
inline uint64_t CrossTrackerHash(const void* data, size_t size, uint64_t h = 14695981039346656037ull) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; i++) {
        h ^= p[i];
        h *= 1099511628211ull;
    }
    return h;
}

// A list of names as one cache key.
inline std::string CrossTrackerKey(const std::vector<std::string>& names) {
    std::string key;
    for (const auto& n : names) {
        key += n;
        key += '\n';
    }
    return key;
}

} // namespace ComboRando
