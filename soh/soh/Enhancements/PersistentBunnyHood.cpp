// 2Ship's "Persistent Bunny Hood" (mm/2s2h/Enhancements/Masks/PersistentMasks.cpp), for Ocarina of Time.
//
// In the pause menu, press L on the Bunny Hood (in the child trade slot) to keep it on without a button; press L again
// to take it off. (2Ship uses A, but A on that slot already starts mask cycling here.) While it's on, Link wears the
// hood and gets its effect (the "Bunny Hood Effect" setting, or rando's), even with another mask, or none, on his
// buttons. A mask he puts on is drawn instead of the hood, as Link can only wear one, but the hood's effect stays.
#include <libultraship/bridge/consolevariablebridge.h>

#include "soh/Enhancements/PersistentBunnyHood.h"
#include "soh/Enhancements/AdultMasks.h"
#include "soh/OTRGlobals.h"
#ifdef COMBO_BUILD
#include "soh/Enhancements/combo/ComboTransform.h"
#endif

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
#include "functions.h"
extern PlayState* gPlayState;
bool CanMaskSelect();
}

namespace {

bool OwnsBunnyHood() {
    if (IS_RANDO) {
        return Flags_GetRandomizerInf(RAND_INF_CHILD_TRADES_HAS_MASK_BUNNY);
    }
    // Vanilla: the hood in the slot, or every mask, once Mask Select is open.
    return (INV_CONTENT(ITEM_TRADE_CHILD) == ITEM_MASK_BUNNY) || CanMaskSelect();
}

bool CanWearMasks() {
#ifdef COMBO_BUILD
    // ComboShip (transformation masks): every form wears the hood, at either age.
    if ((gPlayState != nullptr) && Combo_Transform_IsTransformed(GET_PLAYER(gPlayState))) {
        return true;
    }
#endif
    return LINK_IS_CHILD || Ship_MasksEquippableAsAdult();
}

} // namespace

extern "C" bool Ship_PersistentBunnyHoodActive() {
    return CVarGetInteger(CVAR_PERSISTENT_BUNNY_HOOD_NAME, 0) && gSaveContext.ship.persistentBunnyHood &&
           OwnsBunnyHood() && CanWearMasks();
}

extern "C" bool Ship_PlayerWearsBunnyHood(Player* player) {
    if (player == nullptr) {
        return false;
    }
    if (player->currentMask == PLAYER_MASK_BUNNY) {
        return true;
    }
    // Only Link himself (not a cutscene double).
    return (gPlayState != nullptr) && (player == GET_PLAYER(gPlayState)) && Ship_PersistentBunnyHoodActive();
}

extern "C" uint8_t Ship_PlayerDrawnMask(Player* player) {
    if (player->currentMask != PLAYER_MASK_NONE) {
        return player->currentMask;
    }
    return Ship_PlayerWearsBunnyHood(player) ? PLAYER_MASK_BUNNY : PLAYER_MASK_NONE;
}

extern "C" void Ship_PersistentBunnyHood_HandlePause(PlayState* play) {
    if (!CVarGetInteger(CVAR_PERSISTENT_BUNNY_HOOD_NAME, 0)) {
        return;
    }
    PauseContext* pauseCtx = &play->pauseCtx;
    Input* input = &play->state.input[0];
    // L, or Z when the GameCube-style page buttons put "page left" on L.
    u16 button = CVarGetInteger(CVAR_ENHANCEMENT("NGCKaleidoSwitcher"), 0) ? BTN_Z : BTN_L;
    if ((pauseCtx->cursorSlot[PAUSE_ITEM] != SLOT_TRADE_CHILD) || (INV_CONTENT(ITEM_TRADE_CHILD) != ITEM_MASK_BUNNY) ||
        !CHECK_BTN_ALL(input->press.button, button)) {
        return;
    }
    if (!CanWearMasks()) {
        Audio_PlaySfxGeneral(NA_SE_SY_ERROR, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                             &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
        return;
    }
    gSaveContext.ship.persistentBunnyHood = !gSaveContext.ship.persistentBunnyHood;
    // A Bunny Hood worn from a button comes off: the always-on one replaces it.
    Player* player = GET_PLAYER(play);
    if (gSaveContext.ship.persistentBunnyHood && (player->currentMask == PLAYER_MASK_BUNNY)) {
        player->currentMask = PLAYER_MASK_NONE;
        gSaveContext.ship.maskMemory = PLAYER_MASK_NONE;
    }
    Audio_PlaySfxGeneral(gSaveContext.ship.persistentBunnyHood ? NA_SE_SY_CAMERA_ZOOM_DOWN : NA_SE_SY_CAMERA_ZOOM_UP,
                         &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale, &gSfxDefaultFreqAndVolScale,
                         &gSfxDefaultReverb);
}
