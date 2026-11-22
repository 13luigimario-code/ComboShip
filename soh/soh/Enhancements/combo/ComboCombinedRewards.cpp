// ComboShip: OoTMM's combined dungeon-reward conditions, OOT side (combo/rando/CombinedRewards.h). With the Rainbow
// Bridge or Ganon's Boss Key combined, the goal counts the spiritual stones and medallions OOT holds (each if chosen)
// and MM's boss remains: the oracle is told MM's count at generation ("@combo:mmRemains:<n>"), and in play the
// launcher reads MM's save. settings.cpp forces OOT's own bridge / boss key options to their reward settings so the
// rest of OOT (the boss key's trigger check, the item pool) behaves as for any reward count; logic.cpp,
// hook_handlers.cpp and hint.cpp then ask here.
#ifdef COMBO_BUILD
#include "soh/OTRGlobals.h"
#include "ComboCombinedRewards.h"
#include "ComboExport.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include "rando/CombinedRewards.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/randomizer/randomizer.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
}

extern "C" uint64_t gComboCombinedRewards = 0; // ComboRando::CombinedRewards, pushed by SOH_SetComboCombinedRewards

namespace {

ComboRando::CombinedPeerFn sPeer = nullptr; // launcher: MM's remains count (-1 when MM's save isn't resident)
int sPeerLast = 0;                          // the last count MM gave, kept while its save isn't resident
bool sOracleQuery = false;                  // an oracle query is in progress (its owned list is being searched)
int sOracleRemains = 0;                     // MM's count for that query

} // namespace

bool Combo_OoT_CombinedOn(int goal) {
    return ComboRando::CombinedOn(gComboCombinedRewards, goal);
}

int Combo_OoT_PeerRemains() {
    if (sOracleQuery) {
        return sOracleRemains;
    }
    // Generating (OOT's own fills while the dump runs, or the headless tool with no save at all): the combined fill
    // decides what MM gives, so OOT assumes every remains here and leaves the check to it.
    if (IsRandoGenerating() || !GameInteractor::IsSaveLoaded() || !IS_RANDO) {
        return ComboRando::kCombinedRemains;
    }
    if (sPeer != nullptr) {
        const int n = sPeer();
        if (n >= 0) {
            sPeerLast = n;
        }
    }
    return sPeerLast;
}

bool Combo_OoT_CombinedMet(int goal, int stones, int medallions) {
    return ComboRando::CombinedMet(gComboCombinedRewards, goal, stones, medallions, Combo_OoT_PeerRemains());
}

int Combo_OoT_CombinedCount(int goal) {
    return ComboRando::CombinedCount(gComboCombinedRewards, goal);
}

uint8_t Combo_OoT_CombinedTypes(int goal) {
    return ComboRando::CombinedTypes(gComboCombinedRewards, goal);
}

void Combo_OoT_CombinedOracleBegin() {
    sOracleQuery = true;
}

void Combo_OoT_CombinedOracleEnd() {
    sOracleQuery = false;
    sOracleRemains = 0;
}

bool Combo_OoT_TakeCombinedIn(const std::string& name) {
    const int n = ComboRando::ParseCombinedCountName(name, ComboRando::kCwMmRemainsPrefix);
    if (n < 0) {
        return false;
    }
    if (n > sOracleRemains) {
        sOracleRemains = n; // owned lists only grow: keep the highest count pushed
    }
    return true;
}

extern "C" COMBO_EXPORT void SOH_SetComboCombinedRewards(ComboRando::CombinedRewards cr) {
    gComboCombinedRewards = cr;
    sPeerLast = 0; // a new seed or slot: forget the last one's answer
}

extern "C" COMBO_EXPORT ComboRando::CombinedRewards SOH_ReadComboCombinedRewardsCVars(void) {
    ComboRando::CombinedRewards cr = 0;
    for (const auto& def : ComboRando::kCombinedGoalDefs) {
        const std::string p = def.cvar;
        if (!CVarGetInteger((p + ".On").c_str(), 0)) {
            continue;
        }
        const uint8_t types = (CVarGetInteger((p + ".Stones").c_str(), 1) ? ComboRando::CR_STONES : 0) |
                              (CVarGetInteger((p + ".Medallions").c_str(), 1) ? ComboRando::CR_MEDALLIONS : 0) |
                              (CVarGetInteger((p + ".Remains").c_str(), 1) ? ComboRando::CR_REMAINS : 0);
        cr = ComboRando::CombinedSet(cr, def.goal, types, CVarGetInteger((p + ".Count").c_str(), 13));
    }
    return cr;
}

extern "C" COMBO_EXPORT void SOH_SetComboCombinedPeer(ComboRando::CombinedPeerFn peer) {
    sPeer = peer;
}

// MM's peer: OOT's spiritual stones and medallions on the loaded save, packed (CombinedRewards.h).
extern "C" COMBO_EXPORT int SOH_GetComboRewardCounts(void) {
    int stones = 0, medallions = 0;
    for (int q = QUEST_KOKIRI_EMERALD; q <= QUEST_ZORA_SAPPHIRE; q++) {
        stones += CHECK_QUEST_ITEM(q) ? 1 : 0;
    }
    for (int q = QUEST_MEDALLION_FOREST; q <= QUEST_MEDALLION_LIGHT; q++) {
        medallions += CHECK_QUEST_ITEM(q) ? 1 : 0;
    }
    return ComboRando::PackOotRewards(stones, medallions);
}
#endif
