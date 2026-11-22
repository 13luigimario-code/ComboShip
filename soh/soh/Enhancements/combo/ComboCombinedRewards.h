// ComboShip: OoTMM's combined dungeon-reward conditions, OOT side (ComboCombinedRewards.cpp,
// combo/rando/CombinedRewards.h).
#pragma once
#ifdef COMBO_BUILD
#include <cstdint>
#include <string>

// The goal (ComboRando::CombinedGoal) counts rewards across both games.
bool Combo_OoT_CombinedOn(int goal);
// The goal's count is met with these OOT counts and MM's remains (the oracle's input, or MM's save in play).
bool Combo_OoT_CombinedMet(int goal, int stones, int medallions);
int Combo_OoT_CombinedCount(int goal);
uint8_t Combo_OoT_CombinedTypes(int goal);
// MM's remains count as OOT sees it now.
int Combo_OoT_PeerRemains();
// Oracle: Combo_SOH_Rando_SetOwnedItems takes "@combo:mmRemains:<n>" (true when `name` was one) and brackets the
// query with Begin / End.
bool Combo_OoT_TakeCombinedIn(const std::string& name);
void Combo_OoT_CombinedOracleBegin();
void Combo_OoT_CombinedOracleEnd();
#endif
