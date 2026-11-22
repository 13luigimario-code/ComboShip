// combo/rando/CombinedRewards.h
// ComboShip: OoTMM's combined dungeon-reward conditions. A goal (Ocarina of Time's Rainbow Bridge or Ganon's Boss
// Key, Majora's Mask's Moon or Majora access) can ask for a number of dungeon rewards counted across both games: the
// spiritual stones and medallions (OOT's) and the boss remains (MM's), each type on or off. Header-only, compiled into
// the exe, soh.dll, 2ship.dll and comborando. See docs/deviations/rando.md "Combined Dungeon Rewards".
//
// Seed-bound like the cross-game shuffles: the menu CVars are read at generation, recorded in the spoiler
// ("combinedRewards", absent on older seeds = none), and pushed into both DLLs at generation and on slot load. A solo
// seed has none.
//
// Each game counts its own rewards natively; what crosses is the other game's count. At generation the combined fill
// hands it over as pseudo items (like the teleport songs, CrossWarpLogic.h): OOT's oracle gets "@combo:mmRemains:<n>",
// MM's "@combo:ootStones:<n>" and "@combo:ootMedallions:<n>". In play, each DLL asks the launcher for the other save's
// count.
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace ComboRando {

enum CombinedGoal : int {
    CG_BRIDGE = 0,   // OOT: Rainbow Bridge
    CG_GANON_BK = 1, // OOT: Ganon's Boss Key
    CG_MOON = 2,     // MM: Moon access (Oath to Order at the Clock Tower)
    CG_MAJORA = 3,   // MM: Majora access (the Moon Child)
    CG_COUNT
};

enum CombinedRewardType : uint8_t {
    CR_STONES = 1 << 0,     // OOT's three spiritual stones
    CR_MEDALLIONS = 1 << 1, // OOT's six medallions
    CR_REMAINS = 1 << 2,    // MM's four boss remains
};
inline constexpr int kCombinedStones = 3;
inline constexpr int kCombinedMedallions = 6;
inline constexpr int kCombinedRemains = 4;

// Packed per goal: goal g holds bits [16g, 16g + 16): the low byte its types, the high byte its count. A goal with no
// types is not combined (its game's own option applies). The integer is only an ABI between the launcher and the
// DLLs; spoilers store the JSON form below.
using CombinedRewards = uint64_t;

inline uint8_t CombinedTypes(CombinedRewards cr, int goal) {
    return static_cast<uint8_t>((cr >> (16 * goal)) & 0x07);
}
inline int CombinedCount(CombinedRewards cr, int goal) {
    return static_cast<int>((cr >> (16 * goal + 8)) & 0xFF);
}
inline bool CombinedOn(CombinedRewards cr, int goal) {
    return CombinedTypes(cr, goal) != 0;
}
inline int CombinedMax(uint8_t types) {
    return ((types & CR_STONES) ? kCombinedStones : 0) + ((types & CR_MEDALLIONS) ? kCombinedMedallions : 0) +
           ((types & CR_REMAINS) ? kCombinedRemains : 0);
}
// Sets one goal; the count is kept within 1..the most its types can give (no types clears the goal).
inline CombinedRewards CombinedSet(CombinedRewards cr, int goal, uint8_t types, int count) {
    types &= 0x07;
    cr &= ~(CombinedRewards{ 0xFFFF } << (16 * goal));
    if (types == 0)
        return cr;
    const int max = CombinedMax(types);
    count = count < 1 ? 1 : (count > max ? max : count);
    return cr | (CombinedRewards{ static_cast<uint64_t>(types) | (static_cast<uint64_t>(count) << 8) } << (16 * goal));
}

// The rewards that count toward a goal, from each game's counts.
inline int CombinedHave(CombinedRewards cr, int goal, int stones, int medallions, int remains) {
    const uint8_t t = CombinedTypes(cr, goal);
    return ((t & CR_STONES) ? stones : 0) + ((t & CR_MEDALLIONS) ? medallions : 0) + ((t & CR_REMAINS) ? remains : 0);
}
inline bool CombinedMet(CombinedRewards cr, int goal, int stones, int medallions, int remains) {
    return CombinedHave(cr, goal, stones, medallions, remains) >= CombinedCount(cr, goal);
}

// What each game needs to know about the other's rewards.
inline bool CombinedOotNeedsRemains(CombinedRewards cr) {
    return ((CombinedTypes(cr, CG_BRIDGE) | CombinedTypes(cr, CG_GANON_BK)) & CR_REMAINS) != 0;
}
inline bool CombinedMmNeedsOotRewards(CombinedRewards cr) {
    return ((CombinedTypes(cr, CG_MOON) | CombinedTypes(cr, CG_MAJORA)) & (CR_STONES | CR_MEDALLIONS)) != 0;
}

struct CombinedGoalDef {
    CombinedGoal goal;
    const char* key;   // spoiler key
    const char* label; // menu label
    const char* cvar;  // menu CVar prefix: <cvar>.On, .Stones, .Medallions, .Remains, .Count (soh's store)
    bool ootGoal;      // the goal is Ocarina of Time's (else Majora's Mask's)
};

inline constexpr CombinedGoalDef kCombinedGoalDefs[CG_COUNT] = {
    { CG_BRIDGE, "bridge", "Rainbow Bridge", "gCombo.Rando.Combined.Bridge", true },
    { CG_GANON_BK, "ganonBossKey", "Ganon's Boss Key", "gCombo.Rando.Combined.GanonBossKey", true },
    { CG_MOON, "moon", "Moon Access", "gCombo.Rando.Combined.Moon", false },
    { CG_MAJORA, "majora", "Majora Access", "gCombo.Rando.Combined.Majora", false },
};

// Spoiler form: { "bridge": { "stones": true, "medallions": true, "remains": true, "count": 10 }, ... }, combined goals
// only.
inline nlohmann::json CombinedToJson(CombinedRewards cr) {
    nlohmann::json out = nlohmann::json::object();
    for (const auto& def : kCombinedGoalDefs) {
        const uint8_t t = CombinedTypes(cr, def.goal);
        if (t == 0)
            continue;
        out[def.key] = { { "stones", (t & CR_STONES) != 0 },
                         { "medallions", (t & CR_MEDALLIONS) != 0 },
                         { "remains", (t & CR_REMAINS) != 0 },
                         { "count", CombinedCount(cr, def.goal) } };
    }
    return out;
}
inline CombinedRewards CombinedFromJson(const nlohmann::json& j) {
    CombinedRewards cr = 0;
    if (!j.is_object())
        return cr;
    for (const auto& def : kCombinedGoalDefs) {
        auto it = j.find(def.key);
        if (it == j.end() || !it->is_object())
            continue;
        const uint8_t t = (it->value("stones", false) ? CR_STONES : 0) |
                          (it->value("medallions", false) ? CR_MEDALLIONS : 0) |
                          (it->value("remains", false) ? CR_REMAINS : 0);
        cr = CombinedSet(cr, def.goal, t, it->value("count", 0));
    }
    return cr;
}
inline CombinedRewards CombinedFromSpoiler(const std::string& spoilerJson) {
    try {
        return CombinedFromJson(nlohmann::json::parse(spoilerJson).value("combinedRewards", nlohmann::json::object()));
    } catch (...) { return 0; }
}

// Headless form: comma-separated "<goal key>=<types>:<count>", types from s (stones), m (medallions), r (remains),
// e.g. "bridge=smr:10,moon=sm:5". Unknown goals are skipped.
inline CombinedRewards CombinedFromSpec(const std::string& spec) {
    CombinedRewards cr = 0;
    size_t start = 0;
    while (start <= spec.size()) {
        size_t end = spec.find(',', start);
        if (end == std::string::npos)
            end = spec.size();
        const std::string part = spec.substr(start, end - start);
        const size_t eq = part.find('='), colon = part.find(':');
        if (eq != std::string::npos && colon != std::string::npos && colon > eq) {
            const std::string key = part.substr(0, eq);
            uint8_t t = 0;
            for (char c : part.substr(eq + 1, colon - eq - 1))
                t |= c == 's' ? CR_STONES : c == 'm' ? CR_MEDALLIONS : c == 'r' ? CR_REMAINS : 0;
            int count = 0;
            try {
                count = std::stoi(part.substr(colon + 1));
            } catch (...) {}
            for (const auto& def : kCombinedGoalDefs)
                if (key == def.key)
                    cr = CombinedSet(cr, def.goal, t, count);
        }
        start = end + 1;
    }
    return cr;
}

// --- Generation: the other game's count, as pseudo items ---

inline constexpr const char* kCwMmRemainsPrefix = "@combo:mmRemains:";         // + count -> OOT oracle
inline constexpr const char* kCwOotStonesPrefix = "@combo:ootStones:";         // + count -> MM oracle
inline constexpr const char* kCwOotMedallionsPrefix = "@combo:ootMedallions:"; // + count -> MM oracle

inline constexpr const char* kOotStoneNames[kCombinedStones] = { "Kokiri's Emerald", "Goron's Ruby",
                                                                 "Zora's Sapphire" };
inline constexpr const char* kOotMedallionNames[kCombinedMedallions] = {
    "Forest Medallion", "Fire Medallion", "Water Medallion", "Spirit Medallion", "Shadow Medallion", "Light Medallion",
};
inline constexpr const char* kMmRemainsNames[kCombinedRemains] = { "Odolwa's Remains", "Goht's Remains",
                                                                   "Gyorg's Remains", "Twinmold's Remains" };

// DLL side: the count of a pseudo name with that prefix, or -1 when the name isn't one.
inline int ParseCombinedCountName(const std::string& name, const char* prefix) {
    const std::string p = prefix;
    if (name.size() <= p.size() || name.compare(0, p.size(), p) != 0)
        return -1;
    int n = 0;
    for (size_t i = p.size(); i < name.size(); ++i) {
        if (name[i] < '0' || name[i] > '9')
            return -1;
        n = n * 10 + (name[i] - '0');
    }
    return n;
}

// Counts pushed so far, so each new count is pushed once (owned lists only grow; the DLL keeps the highest).
struct CombinedLatch {
    int mmRemains = 0;
    int ootStones = 0;
    int ootMedallions = 0;
};

inline int CountNames(const std::vector<std::string>& owned, const char* const* names, int n) {
    int count = 0;
    for (int i = 0; i < n; ++i) {
        for (const auto& o : owned) {
            if (o == names[i]) {
                ++count;
                break; // one of each reward
            }
        }
    }
    return count;
}

// Give each game the other's reward counts its combined goals use. True if anything changed: query again. A seed
// without combined goals is left untouched (same owned lists and memo keys).
inline bool ApplyCombinedRewards(CombinedRewards cr, std::vector<std::string>& ootOwned,
                                 std::vector<std::string>& mmOwned, CombinedLatch& latch) {
    bool changed = false;
    if (CombinedOotNeedsRemains(cr)) {
        const int remains = CountNames(mmOwned, kMmRemainsNames, kCombinedRemains);
        if (remains > latch.mmRemains) {
            ootOwned.push_back(std::string(kCwMmRemainsPrefix) + std::to_string(remains));
            latch.mmRemains = remains;
            changed = true;
        }
    }
    if (CombinedMmNeedsOotRewards(cr)) {
        const int stones = CountNames(ootOwned, kOotStoneNames, kCombinedStones);
        const int medallions = CountNames(ootOwned, kOotMedallionNames, kCombinedMedallions);
        if (stones > latch.ootStones) {
            mmOwned.push_back(std::string(kCwOotStonesPrefix) + std::to_string(stones));
            latch.ootStones = stones;
            changed = true;
        }
        if (medallions > latch.ootMedallions) {
            mmOwned.push_back(std::string(kCwOotMedallionsPrefix) + std::to_string(medallions));
            latch.ootMedallions = medallions;
            changed = true;
        }
    }
    return changed;
}

// --- Play: one game asks the other's save through the launcher ---

// OOT asks for MM's remains count; MM asks for OOT's, packed stones | medallions << 4. -1: the other save isn't
// resident (the caller keeps its last answer).
typedef int (*CombinedPeerFn)(void);

inline int PackOotRewards(int stones, int medallions) {
    return (stones & 0xF) | ((medallions & 0xF) << 4);
}
inline int UnpackOotStones(int packed) {
    return packed & 0xF;
}
inline int UnpackOotMedallions(int packed) {
    return (packed >> 4) & 0xF;
}

} // namespace ComboRando
