// soh/soh/Enhancements/combo/ComboMmAssets.h
// ComboShip (cross-game items): MM assets used by OOT's cross-game items, as "__OTR__@mm:" routed paths.
// libultraship resolves them against MM's ResourceManager (interpreter LoadTextureResourceRouted /
// Fast3dGui::LoadGuiTexture for textures, the DL route marker for display lists). Declared like the generated
// asset headers, ALIGN_ASSET(2): the interpreter only treats an EVEN pointer as a resource path.
// C-compatible; included from z_inventory.c and ComboMmMasks.cpp. Mirror of
// mm/2s2h/Rando/MiscBehavior/CrossItemAssets.h.
#ifndef COMBO_MM_ASSETS_H
#define COMBO_MM_ASSETS_H

#ifdef COMBO_BUILD

#include "align_asset_macro.h"

#define COMBO_MM_ASSET(path) "__OTR__@mm:" path

// Item icons (32x32 RGBA32, same format as OOT's icon_item_static).
static const ALIGN_ASSET(2) char gComboMmIconBlastMaskTex[] =
    COMBO_MM_ASSET("icon_item_static_yar/gItemIconBlastMaskTex");
static const ALIGN_ASSET(2) char gComboMmIconStoneMaskTex[] =
    COMBO_MM_ASSET("icon_item_static_yar/gItemIconStoneMaskTex");
static const ALIGN_ASSET(2) char gComboMmIconKamaroMaskTex[] =
    COMBO_MM_ASSET("icon_item_static_yar/gItemIconKamaroMaskTex");

// ComboShip (transformation masks)
static const ALIGN_ASSET(2) char gComboMmIconDekuMaskTex[] =
    COMBO_MM_ASSET("icon_item_static_yar/gItemIconDekuMaskTex");
static const ALIGN_ASSET(2) char gComboMmIconGoronMaskTex[] =
    COMBO_MM_ASSET("icon_item_static_yar/gItemIconGoronMaskTex");
static const ALIGN_ASSET(2) char gComboMmIconZoraMaskTex[] =
    COMBO_MM_ASSET("icon_item_static_yar/gItemIconZoraMaskTex");
static const ALIGN_ASSET(2) char gComboMmIconFierceDeityMaskTex[] =
    COMBO_MM_ASSET("icon_item_static_yar/gItemIconFierceDeityMaskTex");

// ComboShip (transformation masks): what each form's B button shows (MM Player_UpdateInterface /
// Interface_DrawBButtonIcons): its label (48x16 IA4, OOT's do-action format; MM has these in English only) or, for
// Fierce Deity Link, his sword's icon.
static const ALIGN_ASSET(2) char gComboMmDoActionPunchTex[] = COMBO_MM_ASSET("do_action_static/gDoActionPunchENGTex");
static const ALIGN_ASSET(2) char gComboMmDoActionPoundTex[] = COMBO_MM_ASSET("do_action_static/gDoActionPoundENGTex");
static const ALIGN_ASSET(2) char gComboMmDoActionDiveTex[] = COMBO_MM_ASSET("do_action_static/gDoActionDiveENGTex");
static const ALIGN_ASSET(2) char gComboMmDoActionShootTex[] = COMBO_MM_ASSET("do_action_static/gDoActionShootENGTex");
// ... and Zora Link's A in water (MM: "Surface" on the bottom).
static const ALIGN_ASSET(2) char gComboMmDoActionSurfaceTex[] =
    COMBO_MM_ASSET("do_action_static/gDoActionSurfaceENGTex");
static const ALIGN_ASSET(2) char gComboMmDoActionSwimTex[] = COMBO_MM_ASSET("do_action_static/gDoActionSwimENGTex");
static const ALIGN_ASSET(2) char gComboMmIconFierceDeitySwordTex[] =
    COMBO_MM_ASSET("icon_item_static_yar/gItemIconFierceDeitySwordTex");

// Pause-menu item names (128x16 IA4, the format OOT's item_name_static uses too).
static const ALIGN_ASSET(2) char gComboMmNameBlastMaskTex[] =
    COMBO_MM_ASSET("item_name_static/gItemNameBlastMaskENGTex");
static const ALIGN_ASSET(2) char gComboMmNameStoneMaskTex[] =
    COMBO_MM_ASSET("item_name_static/gItemNameStoneMaskENGTex");
static const ALIGN_ASSET(2) char gComboMmNameKamaroMaskTex[] =
    COMBO_MM_ASSET("item_name_static/gItemNameKamarosMaskENGTex");
static const ALIGN_ASSET(2) char gComboMmNameDekuMaskTex[] = COMBO_MM_ASSET("item_name_static/gItemNameDekuMaskENGTex");
static const ALIGN_ASSET(2) char gComboMmNameGoronMaskTex[] =
    COMBO_MM_ASSET("item_name_static/gItemNameGoronMaskENGTex");
static const ALIGN_ASSET(2) char gComboMmNameZoraMaskTex[] = COMBO_MM_ASSET("item_name_static/gItemNameZoraMaskENGTex");
static const ALIGN_ASSET(2) char gComboMmNameFierceDeityMaskTex[] =
    COMBO_MM_ASSET("item_name_static/gItemNameFierceDeitysMaskENGTex");

// Masks worn on Link's head (MM's player mask DLs; they expect the head limb matrix to be loaded).
static const ALIGN_ASSET(2) char gComboMmBlastMaskDL[] =
    COMBO_MM_ASSET("objects/object_mask_bakuretu/object_mask_bakuretu_DL_0005C0");
static const ALIGN_ASSET(2) char gComboMmBlastMaskFuseDL[] =
    COMBO_MM_ASSET("objects/object_mask_bakuretu/object_mask_bakuretu_DL_000440");
static const ALIGN_ASSET(2) char gComboMmStoneMaskDL[] =
    COMBO_MM_ASSET("objects/object_mask_stone/object_mask_stone_DL_000820");
static const ALIGN_ASSET(2) char gComboMmKamaroMaskDL[] =
    COMBO_MM_ASSET("objects/object_mask_dancer/object_mask_dancer_DL_000EF0");

#endif // COMBO_BUILD
#endif // COMBO_MM_ASSETS_H
