// mm/2s2h/Rando/MiscBehavior/Bags.cpp
// ComboShip: Ship of Harkinian's "Shuffle Deku Stick Bag", "Shuffle Deku Nut Bag" and "Shuffle Child's Wallet"
// randomizer settings, for Majora's Mask.
//
// - Deku Stick Bag / Deku Nut Bag: Link can't carry sticks (nuts) until he finds the bag. Without it, stick and nut
//   pickups give nothing, enemies and grass don't drop them, and shops won't sell them. The bag gives a full load.
//   A Progressive Stick (Nut) Capacity upgrade found first is the bag instead (as in SoH), and the bag becomes the
//   next capacity upgrade once owned.
// - Child's Wallet: Link can't hold rupees until he finds a wallet. Without one his rupees stay at 0 and the counter
//   is hidden. The first Progressive Wallet is the Child's Wallet (99 rupees); Shared Wallets turns it off, as in SoH.
//
// Each bag and the wallet are RandoInf flags (MM's own save has no "no bag" tier: a new file holds 10 sticks / 20
// nuts and a 99-rupee wallet). See docs/deviations/rando.md.
#ifdef COMBO_BUILD

#include "SohSettings.h"
#include "2s2h/Rando/Rando.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "rando/SharedItems.h"

extern "C" {
#include "variables.h"
#include "functions.h"
#include "macros.h"
extern uint64_t gMMComboSharedMask;
}

namespace {

void GiveBag(u8 item, s32 upgrade, RandoInf flag) {
    Flags_SetRandoInf(flag);
    if (CUR_UPG_VALUE(upgrade) == 0) {
        Inventory_ChangeUpgrade(upgrade, 1);
    }
    INV_CONTENT(item) = item;
    AMMO(item) = CUR_CAPACITY(upgrade);
}

} // namespace

bool Rando::HasStickBag() {
    return !IS_RANDO || (RANDO_SAVE_OPTIONS[RO_SHUFFLE_DEKU_STICK_BAG] != RO_GENERIC_YES) ||
           Flags_GetRandoInf(RANDO_INF_OBTAINED_DEKU_STICK_BAG);
}

bool Rando::HasNutBag() {
    return !IS_RANDO || (RANDO_SAVE_OPTIONS[RO_SHUFFLE_DEKU_NUT_BAG] != RO_GENERIC_YES) ||
           Flags_GetRandoInf(RANDO_INF_OBTAINED_DEKU_NUT_BAG);
}

bool Rando::ChildWalletShuffled() {
    return IS_RANDO && (RANDO_SAVE_OPTIONS[RO_SHUFFLE_CHILD_WALLET] == RO_GENERIC_YES) &&
           !((gMMComboSharedMask >> ComboRando::SF_WALLET) & 1);
}

bool Rando::HasWallet() {
    // A bigger wallet (a starting one, the Infinite Upgrades wallet) counts as a wallet too.
    return !ChildWalletShuffled() || Flags_GetRandoInf(RANDO_INF_OBTAINED_WALLET_CHILD) ||
           (CUR_UPG_VALUE(UPG_WALLET) >= 1);
}

RandoItemId Rando::BagFor(RandoItemId progressive) {
    switch (progressive) {
        case RI_PROGRESSIVE_STICK_UPGRADE:
            return HasStickBag() ? RI_UNKNOWN : RI_DEKU_STICK_BAG;
        case RI_PROGRESSIVE_NUT_UPGRADE:
            return HasNutBag() ? RI_UNKNOWN : RI_DEKU_NUT_BAG;
        case RI_PROGRESSIVE_WALLET:
            return HasWallet() ? RI_UNKNOWN : RI_WALLET_CHILD;
        default:
            return RI_UNKNOWN;
    }
}

bool Rando::BagsGive(RandoItemId randoItemId) {
    switch (randoItemId) {
        case RI_DEKU_STICK_BAG:
            GiveBag(ITEM_DEKU_STICK, UPG_DEKU_STICKS, RANDO_INF_OBTAINED_DEKU_STICK_BAG);
            return true;
        case RI_DEKU_NUT_BAG:
            GiveBag(ITEM_DEKU_NUT, UPG_DEKU_NUTS, RANDO_INF_OBTAINED_DEKU_NUT_BAG);
            return true;
        case RI_WALLET_CHILD:
            Flags_SetRandoInf(RANDO_INF_OBTAINED_WALLET_CHILD);
            return true;
        default:
            return false;
    }
}

bool Rando::BagsRemove(RandoItemId randoItemId) {
    switch (randoItemId) {
        case RI_DEKU_STICK_BAG:
            Flags_ClearRandoInf(RANDO_INF_OBTAINED_DEKU_STICK_BAG);
            INV_CONTENT(ITEM_DEKU_STICK) = ITEM_NONE;
            AMMO(ITEM_DEKU_STICK) = 0;
            return true;
        case RI_DEKU_NUT_BAG:
            Flags_ClearRandoInf(RANDO_INF_OBTAINED_DEKU_NUT_BAG);
            INV_CONTENT(ITEM_DEKU_NUT) = ITEM_NONE;
            AMMO(ITEM_DEKU_NUT) = 0;
            return true;
        case RI_WALLET_CHILD:
            Flags_ClearRandoInf(RANDO_INF_OBTAINED_WALLET_CHILD);
            return true;
        default:
            return false;
    }
}

extern "C" s32 Combo_Rando_HasStickBag(void) {
    return Rando::HasStickBag();
}

extern "C" s32 Combo_Rando_HasNutBag(void) {
    return Rando::HasNutBag();
}

static RegisterShipInitFunc initFunc(
    []() {
        // Fixed stick / nut pickups placed in a scene don't appear without their bag (drops are cut in
        // z_en_item00.c's func_800A7650). A shuffled freestanding check spawns as its own item, never these.
        COND_ID_HOOK(ShouldActorInit, ACTOR_EN_ITEM00, IS_RANDO, [](Actor* actor, bool* should) {
            s16 type = actor->params & 0xFF;
            bool stick = (type == ITEM00_DEKU_STICK);
            bool nut = (type == ITEM00_DEKU_NUTS_1) || (type == ITEM00_DEKU_NUTS_10);
            if ((stick && !Rando::HasStickBag()) || (nut && !Rando::HasNutBag())) {
                *should = false;
            }
        });

        // No wallet: no rupees, and no counter.
        COND_HOOK(OnGameStateUpdate, IS_RANDO, []() {
            if ((gPlayState != nullptr) && !Rando::HasWallet()) {
                gSaveContext.save.saveInfo.playerData.rupees = 0;
                gSaveContext.rupeeAccumulator = 0;
            }
        });
        COND_VB_SHOULD(VB_DRAW_RUPEE_ICON, IS_RANDO, {
            if (!Rando::HasWallet()) {
                *should = false;
            }
        });
        COND_VB_SHOULD(VB_DRAW_RUPEE_COUNTER, IS_RANDO, {
            if (!Rando::HasWallet()) {
                *should = false;
            }
        });
    },
    { "IS_RANDO" });

#endif
