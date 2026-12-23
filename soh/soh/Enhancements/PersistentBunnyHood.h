#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "soh/cvar_prefixes.h"

// 2Ship's "Persistent Bunny Hood", for Ocarina of Time: press L on the Bunny Hood in the pause menu to keep it on
// without a button (Z with the GameCube-style page buttons). See PersistentBunnyHood.cpp.
#define CVAR_PERSISTENT_BUNNY_HOOD_NAME CVAR_ENHANCEMENT("PersistentBunnyHood")

typedef struct Player Player;
typedef struct PlayState PlayState;

#ifdef __cplusplus
extern "C" {
#endif
// The always-on hood is in effect: on, owned, and wearable at Link's age.
bool Ship_PersistentBunnyHoodActive();
// Link wears the Bunny Hood, as a mask or always-on.
bool Ship_PlayerWearsBunnyHood(Player* player);
// The mask drawn on Link's head: his mask, else the always-on hood.
uint8_t Ship_PlayerDrawnMask(Player* player);
// z_kaleido_item.c: the pause menu's toggle.
void Ship_PersistentBunnyHood_HandlePause(PlayState* play);
#ifdef __cplusplus
};
#endif
