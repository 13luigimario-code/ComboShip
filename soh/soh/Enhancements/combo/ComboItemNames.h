#pragma once
// ComboShip (transformation masks): the name the player sees for an item. With MM's Goron and Zora Masks in OOT, OOT's
// own are gone (3drando/item_pool.cpp), so they're shown as plain "Goron Mask" / "Zora Mask" (OOT's own masks' names,
// in every language). Their item names keep "(Transform)": names identify items (spoilers, the combined fill, Shared
// Items), and OOT's own masks have the plain ones.
#ifdef COMBO_BUILD
#include "soh/Enhancements/randomizer/static_data.h"

inline const Text& Combo_ItemDisplayName(RandomizerGet rgid) {
    switch (rgid) {
        case RG_COMBO_MASK_GORON:
            return Rando::StaticData::RetrieveItem(RG_GORON_MASK).GetName();
        case RG_COMBO_MASK_ZORA:
            return Rando::StaticData::RetrieveItem(RG_ZORA_MASK).GetName();
        default:
            return Rando::StaticData::RetrieveItem(rgid).GetName();
    }
}
#endif
