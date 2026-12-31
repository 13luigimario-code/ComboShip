#include "global.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#include "objects/gameplay_field_keep/gameplay_field_keep.h"
#include "objects/object_link_boy/object_link_boy.h"
#include "objects/object_link_child/object_link_child.h"
#include "overlays/actors/ovl_Demo_Effect/z_demo_effect.h"

#include <libultraship/bridge/resourcebridge.h>
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
#include "soh/Enhancements/randomizer/draw.h"
#include "soh/ResourceManagerHelpers.h"
#ifdef COMBO_BUILD
#include "soh/Enhancements/combo/ComboTransform.h"
#include "overlays/actors/ovl_En_Arrow/z_en_arrow.h" // Deku Link's bubble (ARROW_COMBO_DEKU_BUBBLE)
#endif

#include <stdlib.h>
#include <libultraship/bridge/consolevariablebridge.h>

#ifdef COMBO_BUILD
int Combo_Ageless_Strength(void); // ComboShip: OoTMM's ageless strength (ComboAgeless.cpp)
#endif

typedef struct {
    /* 0x00 */ u8 flag;
    /* 0x02 */ u16 textId;
} TextTriggerEntry; // size = 0x04

typedef struct {
    /* 0x00 */ void* dList;
    /* 0x04 */ Vec3f pos;
} BowStringData; // size = 0x10

FlexSkeletonHeader* gPlayerSkelHeaders[] = { &gLinkAdultSkel, &gLinkChildSkel };

s16 sBootData[PLAYER_BOOTS_MAX][17] = {
    { 200, 1000, 300, 700, 550, 270, 600, 350, 800, 600, -100, 600, 590, 750, 125, 200, 130 },
    { 200, 1000, 300, 700, 550, 270, 1000, 0, 800, 300, -160, 600, 590, 750, 125, 200, 130 },
    { 200, 1000, 300, 700, 550, 270, 600, 600, 800, 550, -100, 600, 540, 270, 25, 0, 130 },
    { 200, 1000, 300, 700, 380, 400, 0, 300, 800, 500, -100, 600, 590, 750, 125, 200, 130 },
    { 80, 800, 150, 700, 480, 270, 600, 50, 800, 550, -40, 400, 540, 270, 25, 0, 80 },
    { 200, 1000, 300, 800, 500, 400, 800, 400, 800, 550, -100, 600, 540, 750, 125, 400, 200 },
};

// Used to map action params to model groups
u8 sActionModelGroups[] = {
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_NONE
    PLAYER_MODELGROUP_SWORD,            // PLAYER_IA_SWORD_CS
    PLAYER_MODELGROUP_10,               // PLAYER_IA_FISHING_POLE
    PLAYER_MODELGROUP_SWORD_AND_SHIELD, // PLAYER_IA_SWORD_MASTER
    PLAYER_MODELGROUP_SWORD_AND_SHIELD, // PLAYER_IA_SWORD_KOKIRI
    PLAYER_MODELGROUP_BGS,              // PLAYER_IA_SWORD_BIGGORON
    PLAYER_MODELGROUP_10,               // PLAYER_IA_DEKU_STICK
    PLAYER_MODELGROUP_HAMMER,           // PLAYER_IA_HAMMER
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_BOW
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_BOW_FIRE
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_BOW_ICE
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_BOW_LIGHT
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_BOW_0C
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_BOW_0D
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_BOW_0E
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_SLINGSHOT
    PLAYER_MODELGROUP_HOOKSHOT,         // PLAYER_IA_HOOKSHOT
    PLAYER_MODELGROUP_HOOKSHOT,         // PLAYER_IA_LONGSHOT
    PLAYER_MODELGROUP_EXPLOSIVES,       // PLAYER_IA_BOMB
    PLAYER_MODELGROUP_EXPLOSIVES,       // PLAYER_IA_BOMBCHU
    PLAYER_MODELGROUP_BOOMERANG,        // PLAYER_IA_BOOMERANG
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MAGIC_SPELL_15
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MAGIC_SPELL_16
    PLAYER_MODELGROUP_BOW_SLINGSHOT,    // PLAYER_IA_MAGIC_SPELL_17
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_FARORES_WIND
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_NAYRUS_LOVE
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_DINS_FIRE
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_DEKU_NUT
    PLAYER_MODELGROUP_OCARINA,          // PLAYER_IA_OCARINA_FAIRY
    PLAYER_MODELGROUP_OOT,              // PLAYER_IA_OCARINA_OF_TIME
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_FISH
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_FIRE
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_BUG
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_POE
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_BIG_POE
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_RUTOS_LETTER
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_POTION_RED
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_POTION_BLUE
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_POTION_GREEN
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_MILK_FULL
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_MILK_HALF
    PLAYER_MODELGROUP_BOTTLE,           // PLAYER_IA_BOTTLE_FAIRY
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_ZELDAS_LETTER
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_WEIRD_EGG
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_CHICKEN
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MAGIC_BEAN
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_POCKET_EGG
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_POCKET_CUCCO
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_COJIRO
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_ODD_MUSHROOM
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_ODD_POTION
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_POACHERS_SAW
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_BROKEN_GORONS_SWORD
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_PRESCRIPTION
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_FROG
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_EYEDROPS
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_CLAIM_CHECK
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MASK_KEATON
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MASK_SKULL
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MASK_SPOOKY
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MASK_BUNNY_HOOD
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MASK_GORON
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MASK_ZORA
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MASK_GERUDO
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_MASK_TRUTH
    PLAYER_MODELGROUP_DEFAULT,          // PLAYER_IA_LENS_OF_TRUTH
};

TextTriggerEntry sTextTriggers[] = {
    { 1, 0x3040 },
    { 2, 0x401D },
    { 0, 0x0000 },
    { 2, 0x401D },
};

// Used to map model groups to model types for [animation, left hand, right hand, sheath, waist]
u8 gPlayerModelTypes[PLAYER_MODELGROUP_MAX][PLAYER_MODELGROUPENTRY_MAX] = {
    /* PLAYER_MODELGROUP_0 */
    { PLAYER_ANIMTYPE_2, PLAYER_MODELTYPE_LH_OPEN, PLAYER_MODELTYPE_RH_SHIELD, PLAYER_MODELTYPE_SHEATH_16,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_CHILD_HYLIAN_SHIELD */
    { PLAYER_ANIMTYPE_1, PLAYER_MODELTYPE_LH_SWORD, PLAYER_MODELTYPE_RH_CLOSED, PLAYER_MODELTYPE_SHEATH_19,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_SWORD_AND_SHIELD */
    { PLAYER_ANIMTYPE_1, PLAYER_MODELTYPE_LH_SWORD, PLAYER_MODELTYPE_RH_SHIELD, PLAYER_MODELTYPE_SHEATH_17,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_DEFAULT */
    { PLAYER_ANIMTYPE_0, PLAYER_MODELTYPE_LH_OPEN, PLAYER_MODELTYPE_RH_OPEN, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_4 */
    { PLAYER_ANIMTYPE_0, PLAYER_MODELTYPE_LH_OPEN, PLAYER_MODELTYPE_RH_OPEN, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_BGS */
    { PLAYER_ANIMTYPE_3, PLAYER_MODELTYPE_LH_BGS, PLAYER_MODELTYPE_RH_CLOSED, PLAYER_MODELTYPE_SHEATH_19,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_BOW_SLINGSHOT */
    { PLAYER_ANIMTYPE_4, PLAYER_MODELTYPE_LH_CLOSED, PLAYER_MODELTYPE_RH_BOW_SLINGSHOT, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_EXPLOSIVES */
    { PLAYER_ANIMTYPE_5, PLAYER_MODELTYPE_LH_OPEN, PLAYER_MODELTYPE_RH_OPEN, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_BOOMERANG */
    { PLAYER_ANIMTYPE_0, PLAYER_MODELTYPE_LH_BOOMERANG, PLAYER_MODELTYPE_RH_OPEN, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_HOOKSHOT */
    { PLAYER_ANIMTYPE_4, PLAYER_MODELTYPE_LH_OPEN, PLAYER_MODELTYPE_RH_HOOKSHOT, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_10 */
    { PLAYER_ANIMTYPE_3, PLAYER_MODELTYPE_LH_CLOSED, PLAYER_MODELTYPE_RH_CLOSED, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_HAMMER */
    { PLAYER_ANIMTYPE_3, PLAYER_MODELTYPE_LH_HAMMER, PLAYER_MODELTYPE_RH_CLOSED, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_OCARINA */
    { PLAYER_ANIMTYPE_0, PLAYER_MODELTYPE_LH_OPEN, PLAYER_MODELTYPE_RH_OCARINA, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_OOT */
    { PLAYER_ANIMTYPE_0, PLAYER_MODELTYPE_LH_OPEN, PLAYER_MODELTYPE_RH_OOT, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_BOTTLE */
    { PLAYER_ANIMTYPE_0, PLAYER_MODELTYPE_LH_BOTTLE, PLAYER_MODELTYPE_RH_OPEN, PLAYER_MODELTYPE_SHEATH_18,
      PLAYER_MODELTYPE_WAIST },
    /* PLAYER_MODELGROUP_SWORD */
    { PLAYER_ANIMTYPE_0, PLAYER_MODELTYPE_LH_SWORD, PLAYER_MODELTYPE_RH_OPEN, PLAYER_MODELTYPE_SHEATH_19,
      PLAYER_MODELTYPE_WAIST },
};

Gfx* sPlayerRightHandShieldDLs[PLAYER_SHIELD_MAX * 4] = {
    // PLAYER_SHIELD_NONE
    gLinkAdultRightHandClosedNearDL,
    gLinkChildRightHandClosedNearDL,
    gLinkAdultRightHandClosedFarDL,
    gLinkChildRightHandClosedFarDL,
    // PLAYER_SHIELD_DEKU
    gLinkAdultRightHandClosedNearDL,
    gLinkChildRightFistAndDekuShieldNearDL,
    gLinkAdultRightHandClosedFarDL,
    gLinkChildRightFistAndDekuShieldFarDL,
    // PLAYER_SHIELD_HYLIAN
    gLinkAdultRightHandHoldingHylianShieldNearDL,
    gLinkChildRightHandClosedNearDL,
    gLinkAdultRightHandHoldingHylianShieldFarDL,
    gLinkChildRightHandClosedFarDL,
    // PLAYER_SHIELD_MIRROR
    gLinkAdultRightHandHoldingMirrorShieldNearDL,
    gLinkChildRightHandClosedNearDL,
    gLinkAdultRightHandHoldingMirrorShieldFarDL,
    gLinkChildRightHandClosedFarDL,
};

Gfx* sSheathWithSwordDLs[(PLAYER_SHIELD_MAX + 2) * 4] = {
    // PLAYER_SHIELD_NONE
    gLinkAdultMasterSwordAndSheathNearDL,
    gLinkChildSwordAndSheathNearDL,
    gLinkAdultMasterSwordAndSheathFarDL,
    gLinkChildSwordAndSheathFarDL,
    // PLAYER_SHIELD_DEKU
    gLinkAdultMasterSwordAndSheathNearDL,
    gLinkChildDekuShieldSwordAndSheathNearDL,
    gLinkAdultMasterSwordAndSheathFarDL,
    gLinkChildDekuShieldSwordAndSheathFarDL,
    // PLAYER_SHIELD_HYLIAN
    gLinkAdultHylianShieldSwordAndSheathNearDL,
    gLinkChildHylianShieldSwordAndSheathNearDL,
    gLinkAdultHylianShieldSwordAndSheathFarDL,
    gLinkChildHylianShieldSwordAndSheathFarDL,
    // PLAYER_SHIELD_MIRROR
    gLinkAdultMirrorShieldSwordAndSheathNearDL,
    gLinkChildSwordAndSheathNearDL,
    gLinkAdultMirrorShieldSwordAndSheathFarDL,
    gLinkChildSwordAndSheathFarDL,
    // PLAYER_SHIELD_NONE (child, no sword)
    NULL,
    NULL,
    NULL,
    NULL,
    // PLAYER_SHIELD_DEKU (child, no sword)
    NULL,
    gLinkChildDekuShieldWithMatrixDL,
    NULL,
    gLinkChildDekuShieldWithMatrixDL,
};

Gfx* sSheathWithoutSwordDLs[(PLAYER_SHIELD_MAX + 2) * 4] = {
    // PLAYER_SHIELD_NONE
    gLinkAdultSheathNearDL,
    gLinkChildSheathNearDL,
    gLinkAdultSheathFarDL,
    gLinkChildSheathFarDL,
    // PLAYER_SHIELD_DEKU
    gLinkAdultSheathNearDL,
    gLinkChildDekuShieldAndSheathNearDL,
    gLinkAdultSheathFarDL,
    gLinkChildDekuShieldAndSheathFarDL,
    // PLAYER_SHIELD_HYLIAN
    gLinkAdultHylianShieldAndSheathNearDL,
    gLinkChildHylianShieldAndSheathNearDL,
    gLinkAdultHylianShieldAndSheathFarDL,
    gLinkChildHylianShieldAndSheathFarDL,
    // PLAYER_SHIELD_MIRROR
    gLinkAdultMirrorShieldAndSheathNearDL,
    gLinkChildSheathNearDL,
    gLinkAdultMirrorShieldAndSheathFarDL,
    gLinkChildSheathFarDL,
    // PLAYER_SHIELD_NONE (child, no sword)
    NULL,
    NULL,
    NULL,
    NULL,
    // PLAYER_SHIELD_DEKU (child, no sword)
    gLinkAdultSheathNearDL,
    gLinkChildDekuShieldWithMatrixDL,
    gLinkAdultSheathNearDL,
    gLinkChildDekuShieldWithMatrixDL,
};

Gfx* gPlayerLeftHandBgsDLs[] = {
    // Biggoron Sword
    gLinkAdultLeftHandHoldingBgsNearDL,
    gLinkChildLeftHandHoldingMasterSwordDL,
    gLinkAdultLeftHandHoldingBgsFarDL,
    gLinkChildLeftHandHoldingMasterSwordDL,
    // Broken Giant's Knife
    gLinkAdultHandHoldingBrokenGiantsKnifeDL,
    gLinkChildLeftHandHoldingMasterSwordDL,
    gLinkAdultHandHoldingBrokenGiantsKnifeFarDL,
    gLinkChildLeftHandHoldingMasterSwordDL,
};

Gfx* gPlayerLeftHandOpenDLs[] = {
    gLinkAdultLeftHandNearDL,
    gLinkChildLeftHandNearDL,
    gLinkAdultLeftHandFarDL,
    gLinkChildLeftHandFarDL,
};

Gfx* gPlayerLeftHandClosedDLs[] = {
    gLinkAdultLeftHandClosedNearDL,
    gLinkChildLeftFistNearDL,
    gLinkAdultLeftHandClosedFarDL,
    gLinkChildLeftFistFarDL,
};

Gfx* sPlayerLeftHandSwordDLs2[] = {
    gLinkAdultLeftHandHoldingMasterSwordNearDL,
    gLinkChildLeftFistAndKokiriSwordNearDL,
    gLinkAdultLeftHandHoldingMasterSwordFarDL,
    gLinkChildLeftFistAndKokiriSwordFarDL,
};

Gfx* sPlayerLeftHandSwordDLs[] = {
    gLinkAdultLeftHandHoldingMasterSwordNearDL,
    gLinkChildLeftFistAndKokiriSwordNearDL,
    gLinkAdultLeftHandHoldingMasterSwordFarDL,
    gLinkChildLeftFistAndKokiriSwordFarDL,
};

Gfx* sPlayerRightHandOpenDLs[] = {
    gLinkAdultRightHandNearDL,
    gLinkChildRightHandNearDL,
    gLinkAdultRightHandFarDL,
    gLinkChildRightHandFarDL,
};

Gfx* sPlayerRightHandClosedDLs[] = {
    gLinkAdultRightHandClosedNearDL,
    gLinkChildRightHandClosedNearDL,
    gLinkAdultRightHandClosedFarDL,
    gLinkChildRightHandClosedFarDL,
};

Gfx* sPlayerRightHandBowSlingshotDLs[] = {
    gLinkAdultRightHandHoldingBowNearDL,
    gLinkChildRightHandHoldingSlingshotNearDL,
    gLinkAdultRightHandHoldingBowFarDL,
    gLinkChildRightHandHoldingSlingshotFarDL,
};

Gfx* sSwordAndSheathDLs[] = {
    gLinkAdultMasterSwordAndSheathNearDL,
    gLinkChildSwordAndSheathNearDL,
    gLinkAdultMasterSwordAndSheathFarDL,
    gLinkChildSwordAndSheathFarDL,
};

Gfx* sSheathDLs[] = {
    gLinkAdultSheathNearDL,
    gLinkChildSheathNearDL,
    gLinkAdultSheathFarDL,
    gLinkChildSheathFarDL,
};

Gfx* sPlayerWaistDLs[] = {
    gLinkAdultWaistNearDL,
    gLinkChildWaistNearDL,
    gLinkAdultWaistFarDL,
    gLinkChildWaistFarDL,
};

Gfx* sPlayerRightHandBowSlingshotDLs2[] = {
    gLinkAdultRightHandHoldingBowNearDL,
    gLinkChildRightHandHoldingSlingshotNearDL,
    gLinkAdultRightHandHoldingBowFarDL,
    gLinkChildRightHandHoldingSlingshotFarDL,
};

Gfx* sPlayerRightHandOcarinaDLs[] = {
    gLinkAdultRightHandHoldingOotNearDL,
    gLinkChildRightHandHoldingFairyOcarinaNearDL,
    gLinkAdultRightHandHoldingOotFarDL,
    gLinkChildRightHandHoldingFairyOcarinaFarDL,
};

Gfx* sPlayerRightHandOotDLs[] = {
    gLinkAdultRightHandHoldingOotNearDL,
    gLinkChildRightHandAndOotNearDL,
    gLinkAdultRightHandHoldingOotFarDL,
    gLinkChildRightHandHoldingOOTFarDL,
};

Gfx* sPlayerRightHandHookshotDLs[] = {
    gLinkAdultRightHandHoldingHookshotNearDL,
    gLinkChildRightHandNearDL,
    gLinkAdultRightHandHoldingHookshotNearDL, // The 'far' display list exists but is not used
    gLinkChildRightHandFarDL,
};

Gfx* sPlayerLeftHandHammerDLs[] = {
    gLinkAdultLeftHandHoldingHammerNearDL,
    gLinkChildLeftHandNearDL,
    gLinkAdultLeftHandHoldingHammerFarDL,
    gLinkChildLeftHandFarDL,
};

Gfx* gPlayerLeftHandBoomerangDLs[] = {
    gLinkAdultLeftHandNearDL,
    gLinkChildLeftFistAndBoomerangNearDL,
    gLinkAdultLeftHandFarDL,
    gLinkChildLeftFistAndBoomerangFarDL,
};

Gfx* sPlayerLeftHandBottleDLs[] = {
    gLinkAdultLeftHandOutNearDL,
    gLinkChildLeftHandUpNearDL,
    gLinkAdultLeftHandOutNearDL,
    gLinkChildLeftHandUpNearDL,
};

Gfx* sFirstPersonLeftForearmDLs[] = {
    gLinkAdultRightArmOutNearDL,
    NULL,
};

Gfx* sFirstPersonLeftHandDLs[] = {
    gLinkAdultRightHandOutNearDL,
    NULL,
};

Gfx* sFirstPersonRightShoulderDLs[] = {
    gLinkAdultRightShoulderNearDL,
    gLinkChildRightShoulderNearDL,
};

Gfx* sFirstPersonForearmDLs[] = {
    gLinkAdultLeftArmOutNearDL,
    NULL,
};

Gfx* sFirstPersonRightHandHoldingWeaponDLs[] = {
    gLinkAdultRightHandHoldingBowFirstPersonDL,
    gLinkChildRightArmStretchedSlingshotDL,
};

// Indexed by model types (left hand, right hand, sheath or waist)
Gfx** sPlayerDListGroups[PLAYER_MODELTYPE_MAX] = {
    gPlayerLeftHandOpenDLs,           // PLAYER_MODELTYPE_LH_OPEN
    gPlayerLeftHandClosedDLs,         // PLAYER_MODELTYPE_LH_CLOSED
    sPlayerLeftHandSwordDLs,          // PLAYER_MODELTYPE_LH_SWORD
    sPlayerLeftHandSwordDLs2,         // PLAYER_MODELTYPE_LH_SWORD_2
    gPlayerLeftHandBgsDLs,            // PLAYER_MODELTYPE_LH_BGS
    sPlayerLeftHandHammerDLs,         // PLAYER_MODELTYPE_LH_HAMMER
    gPlayerLeftHandBoomerangDLs,      // PLAYER_MODELTYPE_LH_BOOMERANG
    sPlayerLeftHandBottleDLs,         // PLAYER_MODELTYPE_LH_BOTTLE
    sPlayerRightHandOpenDLs,          // PLAYER_MODELTYPE_RH_OPEN
    sPlayerRightHandClosedDLs,        // PLAYER_MODELTYPE_RH_CLOSED
    sPlayerRightHandShieldDLs,        // PLAYER_MODELTYPE_RH_SHIELD
    sPlayerRightHandBowSlingshotDLs,  // PLAYER_MODELTYPE_RH_BOW_SLINGSHOT
    sPlayerRightHandBowSlingshotDLs2, // PLAYER_MODELTYPE_RH_BOW_SLINGSHOT_2
    sPlayerRightHandOcarinaDLs,       // PLAYER_MODELTYPE_RH_OCARINA
    sPlayerRightHandOotDLs,           // PLAYER_MODELTYPE_RH_OOT
    sPlayerRightHandHookshotDLs,      // PLAYER_MODELTYPE_RH_HOOKSHOT
    sSwordAndSheathDLs,               // PLAYER_MODELTYPE_SHEATH_16
    sSheathDLs,                       // PLAYER_MODELTYPE_SHEATH_17
    sSheathWithSwordDLs,              // PLAYER_MODELTYPE_SHEATH_18
    sSheathWithoutSwordDLs,           // PLAYER_MODELTYPE_SHEATH_19
    sPlayerWaistDLs,                  // PLAYER_MODELTYPE_WAIST
};

Gfx gCullBackDList[] = {
    gsSPSetGeometryMode(G_CULL_BACK),
    gsSPEndDisplayList(),
};

Gfx gCullFrontDList[] = {
    gsSPSetGeometryMode(G_CULL_FRONT),
    gsSPEndDisplayList(),
};

Vec3f* D_80160000;
s32 sDListsLodOffset;
Vec3f sGetItemRefPos;
s32 sLeftHandType;
s32 sRightHandType;

#ifdef COMBO_BUILD
// ComboShip (transformation masks): Zora Link's dive is OOT's Iron Boots state on him (MM
// PLAYER_BOOTS_ZORA_UNDERWATER: he sinks and walks on the bottom as with them). A form wears no boots of its own
// otherwise (Combo_Player_EquippedBoots), so on Zora Link that state is always the dive.
int Combo_Player_IsZoraDiving(Player* this) {
    return Combo_Transform_IsTransformed(this) && (Combo_Transform_Form() == COMBO_FORM_ZORA) &&
           (this->currentBoots == PLAYER_BOOTS_IRON);
}

// ComboShip (transformation masks): the boots Link moves on. The forms have their own feet (MM PLAYER_BOOTS_DEKU,
// _GORON, _ZORA_LAND, _FIERCE_DEITY), so OOT's Iron and Hover Boots do nothing on a transformed Link, as no boots do in
// MM. Only adult Link wears those: before this, an adult form moved on them (Hover Boots slid him about and turned
// Goron Link's roll aside as it landed; Iron Boots weighed down Deku Link's glide).
int Combo_Player_EquippedBoots(Player* this) {
    if (Combo_Transform_IsTransformed(this)) {
        return PLAYER_BOOTS_KOKIRI;
    }
    return BOOTS_EQUIP_TO_PLAYER(CUR_EQUIP_VALUE(EQUIP_TYPE_BOOTS));
}
#endif

void Player_SetBootData(PlayState* play, Player* this) {
    s32 currentBoots;
    s16* bootRegs;

    REG(27) = 2000;
    REG(48) = 370;

    currentBoots = this->currentBoots;
    if (currentBoots == PLAYER_BOOTS_KOKIRI) {
        if (!LINK_IS_ADULT) {
            currentBoots = PLAYER_BOOTS_KOKIRI_CHILD;
        }
    } else if (currentBoots == PLAYER_BOOTS_IRON) {
        if (this->stateFlags1 & PLAYER_STATE1_IN_WATER) {
            currentBoots = PLAYER_BOOTS_IRON_UNDERWATER;
        }
        REG(27) = 500;
        REG(48) = 100;
    }

    bootRegs = sBootData[currentBoots];
    REG(19) = bootRegs[0];
    REG(30) = bootRegs[1];
    REG(32) = bootRegs[2];
    REG(34) = bootRegs[3];
    REG(35) = bootRegs[4];
    REG(36) = bootRegs[5];
    REG(37) = bootRegs[6];
    REG(38) = bootRegs[7];
    REG(43) = bootRegs[8];
    REG(45) = bootRegs[9];
    REG(68) = bootRegs[10];
    REG(69) = bootRegs[11];
    IREG(66) = bootRegs[12];
    IREG(67) = bootRegs[13];
    IREG(68) = bootRegs[14];
    IREG(69) = bootRegs[15];
    MREG(95) = bootRegs[16];

#ifdef COMBO_BUILD
    // ComboShip (transformation masks): a transformed Link moves with his form's MM values (MM D_801BFE14: walk and run
    // speeds, how fast his walk/run animation plays, jump and gravity), over the boots'. Iron Boots keep OOT's, but
    // Zora Link's dive (on OOT's Iron Boots state) has MM's PLAYER_BOOTS_ZORA_UNDERWATER: in water, the row after it
    // (MM func_80123140's currentBoots++: gravity -140, REG(38) 200), and none of the Iron Boots' REG(27) / REG(48).
    {
        const s16* formRegs = Combo_Transform_BootData(this);
        s32 zoraDiving = Combo_Player_IsZoraDiving(this);

        if (zoraDiving) {
            REG(27) = 2000;
            REG(48) = 370;
        }
        if ((formRegs != NULL) && ((this->currentBoots != PLAYER_BOOTS_IRON) || zoraDiving)) {
            REG(19) = formRegs[0];
            REG(30) = formRegs[1];
            REG(32) = formRegs[2];
            REG(34) = formRegs[3];
            REG(35) = formRegs[4];
            REG(36) = formRegs[5];
            REG(37) = formRegs[6];
            REG(38) = formRegs[7];
            REG(39) = formRegs[8]; // MM's run animation base speed (OOT hard-codes 1.2)
            REG(43) = formRegs[9];
            REG(45) = formRegs[10];
            REG(68) = formRegs[11];
            REG(69) = formRegs[12];
            IREG(66) = formRegs[13];
            IREG(67) = formRegs[14];
            IREG(68) = formRegs[15];
            IREG(69) = formRegs[16];
            MREG(95) = formRegs[17];
            if (zoraDiving && (this->stateFlags1 & PLAYER_STATE1_IN_WATER)) {
                REG(38) = 200;
                REG(68) = -140;
            }
            if (Combo_Transform_Form() == COMBO_FORM_FIERCE_DEITY) {
                REG(27) = 1200; // MM func_80123140: Fierce Deity turns slower
            }
        }
    }
#endif

    if (play->roomCtx.curRoom.behaviorType1 == ROOM_BEHAVIOR_TYPE1_2) {
        REG(45) = 500;
    }
}

// SoH: Custom method used to determine if we're using a custom model for link
uint8_t Player_IsCustomLinkModel() {
    return (LINK_IS_ADULT && ResourceGetIsCustomByName(gLinkAdultSkel)) ||
           (LINK_IS_CHILD && ResourceGetIsCustomByName(gLinkChildSkel));
}

s32 Player_InBlockingCsMode(PlayState* play, Player* this) {
    return (this->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_IN_CUTSCENE)) || (this->csAction != 0) ||
           (play->transitionTrigger == TRANS_TRIGGER_START) || (this->stateFlags1 & PLAYER_STATE1_LOADING) ||
           (this->stateFlags3 & PLAYER_STATE3_FLYING_WITH_HOOKSHOT) ||
           ((gSaveContext.magicState != MAGIC_STATE_IDLE) && (Player_ActionToMagicSpell(this, this->itemAction) >= 0));
}

s32 Player_InCsMode(PlayState* play) {
    Player* this = GET_PLAYER(play);

    return Player_InBlockingCsMode(play, this) || (this->unk_6AD == 4);
}

/**
 * Checks if Player is currently locked onto a hostile actor.
 * `PLAYER_STATE1_HOSTILE_LOCK_ON` controls Player's "battle" response to hostile actors.
 *
 * Note that within Player, `Player_UpdateHostileLockOn` exists, which updates the flag and also returns the check.
 * Player can use this function instead if the flag should be checked, but not updated.
 */
s32 Player_CheckHostileLockOn(Player* this) {
    return (this->stateFlags1 & PLAYER_STATE1_HOSTILE_LOCK_ON);
}

s32 Player_IsChildWithHylianShield(Player* this) {
    return gSaveContext.linkAge != 0 && (this->currentShield == PLAYER_SHIELD_HYLIAN);
}

#ifdef COMBO_BUILD
// ComboShip (transformation masks): MM's func_80124618, a scale keyed by animation frame (percent per axis), linear in
// between; frames past the last key hold it.
typedef struct {
    s16 frame;
    Vec3s scale;
} ComboScaleKey;

static void Combo_ScaleFromKeys(const ComboScaleKey* keys, s32 count, f32 frame, Vec3f* out) {
    s32 i = 1;
    f32 t;

    if (frame >= keys[count - 1].frame) {
        out->x = keys[count - 1].scale.x * 0.01f;
        out->y = keys[count - 1].scale.y * 0.01f;
        out->z = keys[count - 1].scale.z * 0.01f;
        return;
    }
    while ((i < count - 1) && (keys[i].frame < frame)) {
        i++;
    }
    t = (frame - keys[i - 1].frame) / (f32)(keys[i].frame - keys[i - 1].frame);
    out->x = LERP((f32)keys[i - 1].scale.x, (f32)keys[i].scale.x, t) * 0.01f;
    out->y = LERP((f32)keys[i - 1].scale.y, (f32)keys[i].scale.y, t) * 0.01f;
    out->z = LERP((f32)keys[i - 1].scale.z, (f32)keys[i].scale.z, t) * 0.01f;
}

// ComboShip (transformation masks): the head limb's matrix was pushed by its override (Deku Link blowing); popped at
// the end of its post-limb draw, as MM's func_80125340 / func_8012536C.
static s32 sComboHeadPushed = false;

// ComboShip (transformation masks): the instrument a form is playing (MM Player_OverrideLimbDrawGameplayCommon /
// Player_PostLimbDrawGameplay): Deku Link's pipes over his head, Goron Link's drums at his torso, Zora Link's guitar
// in his left hand with his strumming hand. Their state comes from z_player.c's ocarina action
// (ComboInstrumentState). The torso's matrix is pushed by its override while the drums come out and popped before they
// are drawn (MM func_80125340 / func_8012536C).
static s32 sComboTorsoPushed = false;

static s32 Combo_Player_IsInstrumentAnim(Player* this, s32 which) {
    void* anim = Combo_Transform_InstrumentAnim(which);

    return Combo_Transform_IsTransformed(this) && (anim != NULL) && (this->skelAnime.animation == anim);
}

static void Combo_Player_DrawScaledDL(PlayState* play, void* dl, Vec3f* scale) {
    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push();
    Matrix_Scale(scale->x, scale->y, scale->z, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)dl);
    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}

// After the form's own limb models are in (VB_PLAYER_OVERRIDE_LIMB_DRAW): the guitar in Zora Link's left hand once
// it's out (MM: pz_gakkistart from frame 6, pz_gakkiplay; D_801C0538 / D_801C0560), Goron Link's torso while the
// drums come out (pg_gakkistart: D_801C0460).
static void Combo_Player_InstrumentOverride(Player* this, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot) {
    static const ComboScaleKey sGuitarOut[] = {
        { 0, { 100, 100, 100 } }, { 5, { 100, 100, 100 } },  { 6, { 0, 0, 0 } },
        { 8, { 100, 100, 100 } }, { 14, { 100, 100, 100 } },
    };
    // MM D_801C0560 with 2Ship's two extra keys (MM read past its end on frame 6).
    static const ComboScaleKey sGuitarPlay[] = {
        { 0, { 100, 100, 100 } }, { 2, { 95, 95, 100 } },   { 3, { 105, 105, 100 } },
        { 5, { 102, 102, 102 } }, { 0, { 100, 100, 100 } }, { 9, { 100, 100, 100 } },
    };
    static const ComboScaleKey sTorsoOut[] = {
        { 0, { 100, 100, 100 } }, { 5, { 100, 100, 100 } }, { 7, { 100, 74, 80 } },
        { 8, { 100, 180, 130 } }, { 10, { 100, 80, 80 } },  { 13, { 100, 100, 100 } },
    };
    Vec3f scale;

    if (limbIndex == PLAYER_LIMB_L_HAND) {
        s32 out =
            Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_START) && (this->skelAnime.curFrame >= 6.0f);

        if ((Combo_Transform_Form() == COMBO_FORM_ZORA) &&
            (out || Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_PLAY))) {
            *dList = (Gfx*)Combo_Transform_InstrumentDL(0);
            Matrix_TranslateRotateZYX(pos, rot);
            pos->x = pos->y = pos->z = 0.0f;
            rot->x = rot->y = rot->z = 0;
            if (out) {
                Combo_ScaleFromKeys(sGuitarOut, ARRAY_COUNT(sGuitarOut), this->skelAnime.curFrame, &scale);
            } else {
                Combo_ScaleFromKeys(sGuitarPlay, ARRAY_COUNT(sGuitarPlay), this->skelAnime.curFrame, &scale);
            }
            Matrix_Scale(scale.x, scale.y, scale.z, MTXMODE_APPLY);
        }
    } else if (limbIndex == PLAYER_LIMB_TORSO) {
        if ((Combo_Transform_Form() == COMBO_FORM_GORON) &&
            Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_START)) {
            Matrix_TranslateRotateZYX(pos, rot);
            Matrix_Push();
            sComboTorsoPushed = true;
            pos->x = pos->y = pos->z = 0.0f;
            rot->x = rot->y = rot->z = 0;
            Combo_ScaleFromKeys(sTorsoOut, ARRAY_COUNT(sTorsoOut), this->skelAnime.curFrame, &scale);
            Matrix_Scale(scale.x, scale.y, scale.z, MTXMODE_APPLY);
        }
    }
}

// In the limb's post-draw.
static void Combo_Player_InstrumentPostDraw(PlayState* play, Player* this, s32 limbIndex, Gfx** dList) {
    ComboInstrumentState* st = Combo_Transform_InstrumentState();
    s32 form = Combo_Transform_Form();
    s32 starting = Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_START);
    Vec3f scale;
    s32 i;

    if (limbIndex == PLAYER_LIMB_TORSO) {
        if (sComboTorsoPushed) {
            Matrix_Pop();
            sComboTorsoPushed = false;
        }
    }
    if (!Combo_Transform_IsTransformed(this) || (this->actor.scale.y < 0.0f)) {
        return;
    }

    if ((limbIndex == PLAYER_LIMB_HEAD) && (form == COMBO_FORM_DEKU) && (*dList != NULL) &&
        (starting || Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_PLAY))) {
        // MM: object_link_nuts_DL_007390 and the five pipes; while they come out, D_801C0340 and D_801C0368.
        static const ComboScaleKey sMouthpieceOut[] = {
            { 0, { 0, 0, 0 } },       { 5, { 0, 0, 0 } },        { 7, { 100, 100, 100 } },
            { 9, { 110, 110, 110 } }, { 11, { 100, 100, 100 } },
        };
        static const ComboScaleKey sPipesOut[] = {
            { 0, { 0, 0, 0 } },       { 4, { 0, 0, 0 } },      { 6, { 120, 150, 60 } },   { 8, { 130, 80, 160 } },
            { 9, { 100, 100, 100 } }, { 10, { 90, 100, 90 } }, { 11, { 100, 100, 100 } },
        };
        Vec3f mouthpiece = { 1.0f, 1.0f, 1.0f };
        Vec3f pipes[5];

        if (starting) {
            Combo_ScaleFromKeys(sMouthpieceOut, ARRAY_COUNT(sMouthpieceOut), this->skelAnime.curFrame, &mouthpiece);
            Combo_ScaleFromKeys(sPipesOut, ARRAY_COUNT(sPipesOut), this->skelAnime.curFrame, &pipes[0]);
            for (i = 0; i < 5; i++) {
                pipes[i] = pipes[0];
                st->pipeScale[i] = pipes[0].x;
            }
        } else {
            for (i = 0; i < 5; i++) {
                pipes[i].x = pipes[i].y = pipes[i].z = st->pipeScale[i];
            }
        }
        Combo_Player_DrawScaledDL(play, Combo_Transform_InstrumentDL(0), &mouthpiece);
        for (i = 0; i < 5; i++) {
            Combo_Player_DrawScaledDL(play, Combo_Transform_InstrumentDL(1 + i), &pipes[i]);
        }
    } else if ((limbIndex == PLAYER_LIMB_TORSO) && (form == COMBO_FORM_GORON)) {
        s32 waiting = Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_WAIT);

        if (starting || waiting || Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_PLAY)) {
            // MM: object_link_goron_DL_00FC18 and the five drums; coming out D_801C0428, a hit D_801C0510.
            static const ComboScaleKey sDrumsOut[] = {
                { 0, { 0, 0, 0 } },      { 6, { 0, 0, 0 } },        { 7, { 60, 60, 50 } },     { 8, { 120, 130, 100 } },
                { 9, { 100, 120, 80 } }, { 11, { 100, 100, 100 } }, { 13, { 100, 100, 100 } },
            };
            static const ComboScaleKey sDrumHit[] = {
                { 0, { 100, 100, 100 } }, { 4, { 100, 100, 100 } }, { 5, { 90, 110, 100 } },
                { 6, { 110, 105, 100 } }, { 8, { 100, 100, 100 } },
            };
            Vec3f base;
            Vec3f drums[5];

            if (starting) {
                Combo_ScaleFromKeys(sDrumsOut, ARRAY_COUNT(sDrumsOut), this->skelAnime.curFrame, &base);
                st->drumBase[0] = base.x;
                st->drumBase[1] = base.y;
                st->drumBase[2] = base.z;
            }
            base.x = st->drumBase[0];
            base.y = st->drumBase[1];
            base.z = st->drumBase[2];
            for (i = 0; i < 5; i++) {
                if (waiting) {
                    Combo_ScaleFromKeys(sDrumHit, ARRAY_COUNT(sDrumHit), st->drumFrame[i], &drums[i]);
                } else {
                    drums[i] = base;
                }
            }
            Combo_Player_DrawScaledDL(play, Combo_Transform_InstrumentDL(0), &base);
            for (i = 0; i < 5; i++) {
                Combo_Player_DrawScaledDL(play, Combo_Transform_InstrumentDL(1 + i), &drums[i]);
            }
        }
    } else if ((limbIndex == PLAYER_LIMB_L_HAND) && (form == COMBO_FORM_ZORA) && (*dList != NULL) &&
               (*dList == (Gfx*)Combo_Transform_InstrumentDL(0))) {
        // MM: the strumming hand (object_link_zora_DL_00E088), swinging with the stick while a note strums.
        s16 swingX = Math_SinS(st->strum[0]) * (ABS(this->upperLimbRot.x) * 20.0f / 100.0f);
        s16 swingY = Math_SinS(st->strum[1]) * (ABS(this->upperLimbRot.y) * 15.0f / 100.0f);

        OPEN_DISPS(play->state.gfxCtx);
        Matrix_Push();
        Matrix_RotateX(swingX * (M_PI / 0x8000), MTXMODE_APPLY);
        Matrix_RotateY(swingY * (M_PI / 0x8000), MTXMODE_APPLY);
        gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)Combo_Transform_InstrumentDL(1));
        Matrix_Pop();
        CLOSE_DISPS(play->state.gfxCtx);
    }
}

// ComboShip (transformation masks): Deku Link's glide (z_player.c's Combo_Player_Action_DekuFly), drawn as MM draws
// it: the propeller flowers over his hands (MM func_801271B0), his arms leaning with the stick, and his body swinging
// under them like a pendulum (MM func_801251C4 in Player_OverrideLimbDrawGameplayCommon's root).

// MM func_80124F18: a spring stepping an angle toward its target.
static void Combo_SpringToS(s16* angle, f32* vel, s16 target, f32 accel, f32 maxVel) {
    if (*angle < target) {
        *vel += accel;
    } else {
        *vel -= accel;
    }
    *vel = CLAMP(*vel, -maxVel, maxVel);
    *angle += (s16)*vel;
    if (((target - *angle) * (s16)*vel) < 0) {
        *angle = target;
    }
}

// MM func_80124FF0: one link of the pendulum, hanging length below pivot, tilted by tilt along yaw, swung toward hang.
static void Combo_PendulumLink(f32 length, s16 tilt, Vec3f* pivot, s16 yaw, Vec3f* hang, Vec3f* out, s16* angle,
                               f32* vel, f32 extra, s16 maxAngle) {
    Vec3f diff;
    f32 dist;
    s16 dir;
    s16 target;
    f32 up = Math_CosS(tilt) * length;
    f32 side = Math_SinS(tilt) * -length;

    out->x = (Math_SinS(yaw) * side) + pivot->x;
    out->y = pivot->y + up;
    out->z = (Math_CosS(yaw) * side) + pivot->z;

    Math_Vec3f_Diff(out, hang, &diff);
    dist = sqrtf(SQ(diff.x) + SQ(diff.z));
    dir = (dist <= 1.0f) ? yaw : Math_Atan2S(diff.z, diff.x);
    dist = (Math_CosS(dir - yaw) * dist) + extra;

    target = Math_Atan2S(diff.y, dist);
    target = CLAMP(target, (s16)-maxAngle, maxAngle);
    Combo_SpringToS(angle, vel, target, 20.0f, 2000.0f);
}

static s32 Combo_Player_DekuGliding(Player* this) {
    return Combo_Transform_IsTransformed(this) && (Combo_Transform_Form() == COMBO_FORM_DEKU) &&
           Combo_Transform_DekuFlyState()->gliding;
}

// The root while gliding: his body hangs from the propellers and swings (MM, PLAYER_STATE3_2000).
static s32 Combo_Player_DekuGlideRoot(Player* this, Vec3f* pos, Vec3s* rot) {
    ComboDekuFlyState* fly;
    Vec3f pivot;
    Vec3f feet;
    Vec3f hang;

    if (!Combo_Player_DekuGliding(this)) {
        return false;
    }
    fly = Combo_Transform_DekuFlyState();

    pivot.x = this->actor.world.pos.x;
    pivot.y = this->actor.world.pos.y + 60.0f;
    pivot.z = this->actor.world.pos.z;
    Combo_PendulumLink(-20.0f, fly->lean, &pivot, this->actor.shape.rot.y, &this->bodyPartsPos[PLAYER_BODYPART_WAIST],
                       &hang, &fly->swing[0], &fly->swingVel[0], 0.0f, 0x1F40);
    feet.x = (this->bodyPartsPos[PLAYER_BODYPART_L_FOOT].x + this->bodyPartsPos[PLAYER_BODYPART_R_FOOT].x) / 2.0f;
    feet.y = (this->bodyPartsPos[PLAYER_BODYPART_L_FOOT].y + this->bodyPartsPos[PLAYER_BODYPART_R_FOOT].y) / 2.0f;
    feet.z = (this->bodyPartsPos[PLAYER_BODYPART_L_FOOT].z + this->bodyPartsPos[PLAYER_BODYPART_R_FOOT].z) / 2.0f;
    Combo_PendulumLink(-20.0f, fly->swing[0], &hang, this->actor.shape.rot.y, &feet, &hang, &fly->swing[1],
                       &fly->swingVel[1], -1.9f, 0x1F40);

    hang.x -= this->actor.world.pos.x;
    hang.y -= this->actor.world.pos.y;
    hang.z -= this->actor.world.pos.z;
    Matrix_Translate(pos->x + hang.x, pos->y + hang.y, pos->z + hang.z, MTXMODE_APPLY);
    Matrix_RotateX(fly->swing[1] * (M_PI / 0x8000), MTXMODE_APPLY);
    Matrix_RotateZ(fly->roll * (M_PI / 0x8000), MTXMODE_APPLY);
    this->upperLimbRot.x = fly->swing[0] - fly->swing[1];
    Matrix_RotateZYX(rot->x, rot->y, rot->z, MTXMODE_APPLY);
    pos->x = pos->y = pos->z = 0.0f;
    rot->x = rot->y = rot->z = 0;
    return true;
}

// The hands while gliding lean with him (MM: rot->z -= unk_B8C).
static void Combo_Player_DekuGlideHands(Player* this, s32 limbIndex, Vec3s* rot) {
    if (((limbIndex == PLAYER_LIMB_L_HAND) || (limbIndex == PLAYER_LIMB_R_HAND)) && Combo_Player_DekuGliding(this)) {
        rot->z -= Combo_Transform_DekuFlyState()->lean;
    }
}

// MM func_801271B0: a propeller over the hand (0 left, 1 right) through the launch, glide and letting go.
static void Combo_Player_DekuPropeller(PlayState* play, Player* this, s32 hand) {
    // MM D_801C0678 / D_801C0698 (opening), D_801C06B8 / D_801C06E0 (letting go), D_801C06F8 / D_801C0718 (running
    // out), D_801C0730 / D_801C0740 (struggling): the stem's and the flower's sizes.
    static const ComboScaleKey sLaunchStem[] = {
        { 0, { 0, 0, 0 } }, { 6, { 0, 0, 0 } }, { 8, { 100, 100, 100 } }, { 11, { 100, 100, 100 } }
    };
    static const ComboScaleKey sLaunchFlower[] = {
        { 0, { 0, 0, 0 } }, { 7, { 1120, 112, 112 } }, { 8, { 140, 168, 168 } }, { 11, { 140, 140, 140 } }
    };
    static const ComboScaleKey sLetGoStem[] = { { 0, { 100, 100, 100 } },
                                                { 7, { 100, 100, 100 } },
                                                { 8, { 70, 30, 70 } },
                                                { 10, { 0, 0, 0 } },
                                                { 14, { 0, 0, 0 } } };
    static const ComboScaleKey sLetGoFlower[] = { { 0, { 140, 140, 140 } }, { 1, { 0, 0, 0 } }, { 14, { 0, 0, 0 } } };
    static const ComboScaleKey sRunOutStem[] = {
        { 0, { 100, 100, 100 } }, { 5, { 100, 100, 100 } }, { 6, { 0, 0, 0 } }, { 10, { 0, 0, 0 } }
    };
    static const ComboScaleKey sRunOutFlower[] = { { 0, { 140, 140, 140 } }, { 1, { 0, 0, 0 } }, { 10, { 0, 0, 0 } } };
    static const ComboScaleKey sStruggleStem[] = { { 0, { 100, 100, 100 } }, { 13, { 100, 100, 100 } } };
    static const ComboScaleKey sStruggleFlower[] = { { 0, { 140, 140, 140 } }, { 13, { 140, 140, 140 } } };
    static Vec3f sZero = { 0.0f, 0.0f, 0.0f };
    void* anim = this->skelAnime.animation;
    const ComboScaleKey* stemKeys;
    const ComboScaleKey* flowerKeys;
    s32 stemCount;
    s32 flowerCount;
    Vec3f scale;

    if (!Combo_Transform_IsTransformed(this) || (Combo_Transform_Form() != COMBO_FORM_DEKU)) {
        return;
    }
    if (anim == Combo_Transform_DekuFlyAnim(COMBO_DEKUFLY_ANIM_LAUNCH)) {
        stemKeys = sLaunchStem;
        stemCount = ARRAY_COUNT(sLaunchStem);
        flowerKeys = sLaunchFlower;
        flowerCount = ARRAY_COUNT(sLaunchFlower);
    } else if (anim == Combo_Transform_DekuFlyAnim(COMBO_DEKUFLY_ANIM_LET_GO)) {
        stemKeys = sLetGoStem;
        stemCount = ARRAY_COUNT(sLetGoStem);
        flowerKeys = sLetGoFlower;
        flowerCount = ARRAY_COUNT(sLetGoFlower);
    } else if (anim == Combo_Transform_DekuFlyAnim(COMBO_DEKUFLY_ANIM_RUN_OUT)) {
        stemKeys = sRunOutStem;
        stemCount = ARRAY_COUNT(sRunOutStem);
        flowerKeys = sRunOutFlower;
        flowerCount = ARRAY_COUNT(sRunOutFlower);
    } else if (anim == Combo_Transform_DekuFlyAnim(COMBO_DEKUFLY_ANIM_STRUGGLE)) {
        stemKeys = sStruggleStem;
        stemCount = ARRAY_COUNT(sStruggleStem);
        flowerKeys = sStruggleFlower;
        flowerCount = ARRAY_COUNT(sStruggleFlower);
    } else {
        return;
    }

    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push();

    Matrix_Translate(0.0f, 150.0f, 0.0f, MTXMODE_APPLY);
    Combo_ScaleFromKeys(stemKeys, stemCount, this->skelAnime.curFrame, &scale);
    Matrix_Scale(scale.x, scale.y, scale.z, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)Combo_Transform_DekuFlyDL((hand == 0) ? COMBO_DEKUFLY_DL_STEM_LEFT
                                                                                : COMBO_DEKUFLY_DL_STEM_RIGHT));

    Matrix_Translate(2150.0f, 0.0f, 0.0f, MTXMODE_APPLY);
    Matrix_RotateX(Combo_Transform_DekuFlyState()->spinAngle * (M_PI / 0x8000), MTXMODE_APPLY);
    Combo_ScaleFromKeys(flowerKeys, flowerCount, this->skelAnime.curFrame, &scale);
    Matrix_Scale(scale.x, scale.y, scale.z, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    // Closed while he drops fast, open otherwise.
    gSPDisplayList(POLY_OPA_DISP++,
                   (Gfx*)Combo_Transform_DekuFlyDL((this->actor.velocity.y < -6.0f) ? COMBO_DEKUFLY_DL_FLOWER_CLOSED
                                                                                    : COMBO_DEKUFLY_DL_FLOWER_OPEN));
    // The hand's body part follows the flower (where the sparkles come from).
    Matrix_MultVec3f(&sZero, &this->bodyPartsPos[(hand == 0) ? PLAYER_BODYPART_L_HAND : PLAYER_BODYPART_R_HAND]);

    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}
#endif

#ifdef COMBO_BUILD
// ComboShip (transformation masks): the bubble Deku Link is blowing, if he is (aiming, with one in hand).
static EnArrow* Combo_Player_HeldDekuBubble(Player* this) {
    Actor* held = this->heldActor;

    if ((held != NULL) && (this->stateFlags1 & PLAYER_STATE1_READY_TO_FIRE) && (held->id == ACTOR_EN_ARROW) &&
        (held->params == ARROW_COMBO_DEKU_BUBBLE) && Combo_Transform_IsTransformed(this) &&
        (Combo_Transform_Form() == COMBO_FORM_DEKU)) {
        return (EnArrow*)held;
    }
    return NULL;
}
#endif

s32 Player_ActionToModelGroup(Player* this, s32 itemAction) {
    s32 modelGroup = sActionModelGroups[itemAction];

#ifdef COMBO_BUILD
    // ComboShip (transformation masks): Deku Link's bubble (OOT's Slingshot item action) holds nothing in his hands
    // (MM: PLAYER_IA_DEKU_NUT -> PLAYER_MODELGROUP_DEFAULT).
    if ((itemAction == PLAYER_IA_SLINGSHOT) && Combo_Transform_IsTransformed(this) &&
        (Combo_Transform_Form() == COMBO_FORM_DEKU)) {
        return PLAYER_MODELGROUP_DEFAULT;
    }
#endif

    if ((modelGroup == PLAYER_MODELGROUP_SWORD_AND_SHIELD) && Player_IsChildWithHylianShield(this)) {
        // child, using kokiri sword with hylian shield equipped
        return PLAYER_MODELGROUP_CHILD_HYLIAN_SHIELD;
    } else {
        return modelGroup;
    }
}

void Player_SetModelsForHoldingShield(Player* this) {
    if ((this->stateFlags1 & PLAYER_STATE1_SHIELDING) &&
        ((this->itemAction < 0) || (this->itemAction == this->heldItemAction))) {
        if ((CVarGetInteger(CVAR_CHEAT("ShieldTwoHanded"), 0) && (this->heldItemAction != PLAYER_IA_DEKU_STICK) ||
             !Player_HoldsTwoHandedWeapon(this)) &&
            !Player_IsChildWithHylianShield(this)) {
            this->rightHandType = PLAYER_MODELTYPE_RH_SHIELD;
            if (LINK_IS_CHILD && (CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) &&
                (this->currentShield == PLAYER_SHIELD_MIRROR)) {
                this->rightHandDLists = &sPlayerDListGroups[PLAYER_MODELTYPE_RH_SHIELD][0];
            } else if (LINK_IS_ADULT && (CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) &&
                       (this->currentShield == PLAYER_SHIELD_DEKU)) {
                this->rightHandDLists = &sPlayerDListGroups[PLAYER_MODELTYPE_RH_SHIELD][1];
            } else {
                this->rightHandDLists = &sPlayerDListGroups[PLAYER_MODELTYPE_RH_SHIELD][gSaveContext.linkAge];
            }
            if (this->sheathType == PLAYER_MODELTYPE_SHEATH_18) {
                this->sheathType = PLAYER_MODELTYPE_SHEATH_16;
            } else if (this->sheathType == PLAYER_MODELTYPE_SHEATH_19) {
                this->sheathType = PLAYER_MODELTYPE_SHEATH_17;
            }
            this->sheathDLists = &sPlayerDListGroups[this->sheathType][gSaveContext.linkAge];
            if ((CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) && LINK_IS_CHILD &&
                gSaveContext.equips.buttonItems[0] != ITEM_SWORD_KOKIRI) {
                this->sheathDLists = &sPlayerDListGroups[this->sheathType][0];
            } else if ((CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) && LINK_IS_ADULT &&
                       gSaveContext.equips.buttonItems[0] == ITEM_SWORD_KOKIRI) {
                this->sheathDLists = &sPlayerDListGroups[this->sheathType][1];
            }
            this->modelAnimType = PLAYER_ANIMTYPE_2;
            this->itemAction = -1;
        }
    }
}

void Player_SetModels(Player* this, s32 modelGroup) {
    // Left hand
    this->leftHandType = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_LEFT_HAND];
    this->leftHandDLists = &sPlayerDListGroups[this->leftHandType][gSaveContext.linkAge];

    if (CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) {
        if (LINK_IS_CHILD &&
            (this->leftHandType == PLAYER_MODELTYPE_LH_HAMMER ||
             ((this->leftHandType == PLAYER_MODELTYPE_LH_SWORD || this->leftHandType == PLAYER_MODELTYPE_LH_BGS) &&
              (gSaveContext.equips.buttonItems[0] != ITEM_SWORD_KOKIRI)))) {
            this->leftHandDLists = &sPlayerDListGroups[this->leftHandType][0];
        }

        if (LINK_IS_ADULT && (this->leftHandType == PLAYER_MODELTYPE_LH_BOOMERANG ||
                              (this->leftHandType == PLAYER_MODELTYPE_LH_SWORD &&
                               gSaveContext.equips.buttonItems[0] == ITEM_SWORD_KOKIRI))) {
            this->leftHandDLists = &sPlayerDListGroups[this->leftHandType][1];
        }
    }

    // Right hand
    this->rightHandType = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_RIGHT_HAND];
    this->rightHandDLists = &sPlayerDListGroups[this->rightHandType][gSaveContext.linkAge];

    this->rightHandType = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_RIGHT_HAND];
    this->rightHandDLists = &sPlayerDListGroups[this->rightHandType][gSaveContext.linkAge];

    if (CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) {
        if (LINK_IS_CHILD &&
            (this->rightHandType == PLAYER_MODELTYPE_RH_HOOKSHOT ||
             (this->rightHandType == PLAYER_MODELTYPE_RH_SHIELD && this->currentShield == PLAYER_SHIELD_MIRROR))) {
            this->rightHandDLists = &sPlayerDListGroups[this->rightHandType][0];
        }
        if (LINK_IS_ADULT &&
            (this->rightHandType == PLAYER_MODELTYPE_RH_SHIELD && this->currentShield == PLAYER_SHIELD_DEKU)) {
            this->rightHandDLists = &sPlayerDListGroups[this->rightHandType][1];
        }
    }
    if ((CVarGetInteger(CVAR_ENHANCEMENT("BowSlingshotAmmoFix"), 0) ||
         CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) &&
        this->rightHandType == 11) { // If holding Bow/Slingshot
        this->rightHandDLists = &sPlayerDListGroups[this->rightHandType][Player_HoldsSlingshot(this)];
    }

    // Sheath
    this->sheathType = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_SHEATH];
    this->sheathDLists = &sPlayerDListGroups[this->sheathType][gSaveContext.linkAge];

    if (CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) {
        if (LINK_IS_CHILD && (this->currentShield == PLAYER_SHIELD_HYLIAN &&
                                  ((gSaveContext.equips.buttonItems[0] == ITEM_SWORD_MASTER) ||
                                   (gSaveContext.equips.buttonItems[0] == ITEM_SWORD_BGS)) ||
                              (this->currentShield == PLAYER_SHIELD_MIRROR) &&
                                  (gSaveContext.equips.buttonItems[0] != ITEM_SWORD_KOKIRI))) {
            this->sheathDLists = &sPlayerDListGroups[this->sheathType][0];
        } else if (LINK_IS_CHILD && this->currentShield == PLAYER_SHIELD_MIRROR &&
                   gSaveContext.equips.buttonItems[0] == ITEM_SWORD_KOKIRI &&
                   this->sheathType == PLAYER_MODELTYPE_SHEATH_18) {
            this->sheathDLists = &sPlayerDListGroups[this->sheathType][0];
        } else if (LINK_IS_ADULT && (this->currentShield == PLAYER_SHIELD_DEKU &&
                                     gSaveContext.equips.buttonItems[0] != ITEM_SWORD_MASTER) ||
                   (gSaveContext.equips.buttonItems[0] == ITEM_SWORD_MASTER &&
                    this->sheathType == PLAYER_MODELTYPE_SHEATH_18 && this->currentShield == PLAYER_SHIELD_DEKU)) {
            this->sheathDLists = &sPlayerDListGroups[this->sheathType][1];
        } else if (LINK_IS_CHILD && this->sheathType == PLAYER_MODELTYPE_SHEATH_17 &&
                   ((gSaveContext.equips.buttonItems[0] == ITEM_SWORD_MASTER) ||
                    (gSaveContext.equips.buttonItems[0] == ITEM_SWORD_BGS))) {
            this->sheathDLists = &sPlayerDListGroups[this->sheathType][0];
        }
    }

    // Waist
    this->waistDLists = &sPlayerDListGroups[gPlayerModelTypes[modelGroup][4]][gSaveContext.linkAge];

    Player_SetModelsForHoldingShield(this);
    GameInteractor_ExecuteOnPlayerSetModels(this, modelGroup);
}

void Player_SetModelGroup(Player* this, s32 modelGroup) {
    this->modelGroup = modelGroup;

    if (modelGroup == PLAYER_MODELGROUP_CHILD_HYLIAN_SHIELD) {
        this->modelAnimType = PLAYER_ANIMTYPE_0;
    } else {
        this->modelAnimType = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_ANIM];
    }

    if ((this->modelAnimType < PLAYER_ANIMTYPE_3) && (this->currentShield == PLAYER_SHIELD_NONE)) {
        this->modelAnimType = PLAYER_ANIMTYPE_0;
    }

    Player_SetModels(this, modelGroup);
}

void func_8008EC70(Player* this) {
    this->itemAction = this->heldItemAction;
    Player_SetModelGroup(this, Player_ActionToModelGroup(this, this->heldItemAction));
    this->unk_6AD = 0;
}

void Player_SetEquipmentData(PlayState* play, Player* this) {
    if (this->csAction != 0x56) {
        this->currentShield = SHIELD_EQUIP_TO_PLAYER(CUR_EQUIP_VALUE(EQUIP_TYPE_SHIELD));
#ifdef COMBO_BUILD
        // ComboShip (transformation masks): no form carries human Link's shield (MM); Zora Link guards with his fins
        // as with no shield (a metal guard: no Deku Shield burning, no Mirror Shield reflecting).
        if (Combo_Transform_IsTransformed(this)) {
            this->currentShield = PLAYER_SHIELD_NONE;
        }
#endif
        this->currentTunic = TUNIC_EQUIP_TO_PLAYER(CUR_EQUIP_VALUE(EQUIP_TYPE_TUNIC));
#ifdef COMBO_BUILD
        this->currentBoots = Combo_Player_EquippedBoots(this);
#else
        this->currentBoots = BOOTS_EQUIP_TO_PLAYER(CUR_EQUIP_VALUE(EQUIP_TYPE_BOOTS));
#endif
        this->currentSwordItemId = B_BTN_ITEM;
        Player_SetModelGroup(this, Player_ActionToModelGroup(this, this->heldItemAction));
        Player_SetBootData(play, this);
    }
}

void Player_UpdateBottleHeld(PlayState* play, Player* this, s32 item, s32 itemAction) {
    Inventory_UpdateBottleItem(play, item, this->heldItemButton);

    if (item != ITEM_BOTTLE) {
        this->heldItemId = item;
        this->heldItemAction = itemAction;
    }

    if (GameInteractor_Should(VB_PLAYER_UPDATE_BOTTLE_HELD, true, this)) {
        this->itemAction = itemAction;
    }
}

void Player_ReleaseLockOn(Player* this) {
    this->focusActor = NULL;
    this->stateFlags2 &= ~PLAYER_STATE2_LOCK_ON_WITH_SWITCH;
}

/**
 * This function aims to clear Z-Target related state when it isn't in use.
 * It also handles setting a specific free fall related state that is interntwined with Z-Targeting.
 * TODO: Learn more about this and give a name to PLAYER_STATE1_19
 */
void Player_ClearZTargeting(Player* this) {
    if ((this->actor.bgCheckFlags & BGCHECKFLAG_GROUND) ||
        (this->stateFlags1 & (PLAYER_STATE1_CLIMBING_LADDER | PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_IN_WATER)) ||
        (!(this->stateFlags1 & (PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL)) &&
         ((this->actor.world.pos.y - this->actor.floorHeight) < 100.0f))) {
        this->stateFlags1 &=
            ~(PLAYER_STATE1_Z_TARGETING | PLAYER_STATE1_FRIENDLY_ACTOR_FOCUS | PLAYER_STATE1_PARALLEL |
              PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL | PLAYER_STATE1_LOCK_ON_FORCED_TO_RELEASE);
    } else if (!(this->stateFlags1 &
                 (PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL | PLAYER_STATE1_CLIMBING_LADDER))) {
        this->stateFlags1 |= PLAYER_STATE1_FREEFALL;
    }

    Player_ReleaseLockOn(this);
}

/**
 * Sets the "auto lock-on actor" to lock onto an actor without Player's input.
 * This function will first release any existing lock-on or (try to) release parallel.
 *
 * When using Switch Targeting, it is not possible to carry an auto lock-on actor into a normal
 * lock-on when the auto lock-on is finished.
 * This is because the `PLAYER_STATE2_LOCK_ON_WITH_SWITCH` flag is never set with an auto lock-on.
 * With Hold Targeting it is possible to keep the auto lock-on going by keeping the Z button held down.
 *
 * The auto lock-on is considered "friendly" even if the actor is actually hostile. If the auto lock-on is hostile,
 * Player's battle response will not occur (if he is actionable) and the camera behaves differently.
 * When transitioning from auto lock-on to normal lock-on (with Hold Targeting) there will be a noticeable change
 * when it switches from "friendly" mode to "hostile" mode.
 */
void Player_SetAutoLockOnActor(PlayState* play, Actor* actor) {
    Player* this = GET_PLAYER(play);

    Player_ClearZTargeting(this);
    this->focusActor = actor;
    this->autoLockOnActor = actor;
    this->stateFlags1 |= PLAYER_STATE1_FRIENDLY_ACTOR_FOCUS;
    Camera_SetParam(Play_GetCamera(play, CAM_ID_MAIN), 8, actor);
    Camera_RequestMode(Play_GetCamera(play, CAM_ID_MAIN), 2);
}

s32 func_8008EF30(PlayState* play) {
    Player* this = GET_PLAYER(play);

    return (this->stateFlags1 & PLAYER_STATE1_ON_HORSE);
}

s32 func_8008EF44(PlayState* play, s32 ammo) {
    play->shootingGalleryStatus = ammo + 1;
    return 1;
}

s32 Player_IsBurningStickInRange(PlayState* play, Vec3f* pos, f32 xzRange, f32 yRange) {
    Player* this = GET_PLAYER(play);
    Vec3f diff;
    s32 pad;

    if ((this->heldItemAction == PLAYER_IA_DEKU_STICK) && (this->unk_860 != 0)) {
        Math_Vec3f_Diff(&this->meleeWeaponInfo[0].tip, pos, &diff);
        return ((SQ(diff.x) + SQ(diff.z)) <= SQ(xzRange)) && (0.0f <= diff.y) && (diff.y <= yRange);
    } else {
        return false;
    }
}

#ifdef COMBO_BUILD
static s32 Player_GetGauntletStrength(void);

// ComboShip (transformation masks): Goron Link has a Goron's strength (MM: he lifts big rocks and powder kegs without
// gauntlets), OOT's Silver Gauntlets' (whose rocks are MM's big rocks), or the gauntlets' if stronger. He has no age,
// so the Golden Gauntlets count at either age (child Link's gauntlets only count as a bracelet).
s32 Player_GetStrength(void) {
    s32 strength = Player_GetGauntletStrength();

    if (Combo_Transform_Form() == COMBO_FORM_GORON) {
        if (!(CVarGetInteger(CVAR_ENHANCEMENT("ToggleStrength"), 0) &&
              CVarGetInteger(CVAR_ENHANCEMENT("StrengthDisabled"), 0))) {
            strength = MAX(strength, CUR_UPG_VALUE(UPG_STRENGTH)); // PLAYER_STR_ matches the upgrade levels
        }
        return MAX(strength, PLAYER_STR_SILVER_G);
    }
    return strength;
}

static s32 Player_GetGauntletStrength(void) {
#else
s32 Player_GetStrength(void) {
#endif
    s32 strengthUpgrade = CUR_UPG_VALUE(UPG_STRENGTH);

    if (CVarGetInteger(CVAR_ENHANCEMENT("ToggleStrength"), 0) &&
        CVarGetInteger(CVAR_ENHANCEMENT("StrengthDisabled"), 0)) {
        return PLAYER_STR_NONE;
    }

#ifdef COMBO_BUILD
    // ComboShip: OoTMM's ageless strength - child Link uses the gauntlets too (ComboAgeless.cpp).
    if (Combo_Ageless_Strength()) {
        return strengthUpgrade;
    }
#endif
    if (GameInteractor_Should(VB_PLAYER_MEETS_AGE_REQ, LINK_IS_ADULT, LINK_AGE_ADULT)) {
        return strengthUpgrade;
    } else if (strengthUpgrade != 0) {
        return PLAYER_STR_BRACELET;
    } else {
        return PLAYER_STR_NONE;
    }
}

u8 Player_GetMask(PlayState* play) {
    Player* this = GET_PLAYER(play);

    return this->currentMask;
}

Player* Player_UnsetMask(PlayState* play) {
    Player* this = GET_PLAYER(play);

    this->currentMask = PLAYER_MASK_NONE;

    return this;
}

s32 Player_HasMirrorShieldEquipped(PlayState* play) {
    Player* this = GET_PLAYER(play);

    return (this->currentShield == PLAYER_SHIELD_MIRROR);
}

s32 Player_HasMirrorShieldSetToDraw(PlayState* play) {
    Player* this = GET_PLAYER(play);

    return (this->rightHandType == PLAYER_MODELTYPE_RH_SHIELD) && (this->currentShield == PLAYER_SHIELD_MIRROR);
}

s32 Player_ActionToMagicSpell(Player* this, s32 itemAction) {
    s32 magicSpell = itemAction - PLAYER_IA_MAGIC_SPELL_15;

    if ((magicSpell >= 0) && (magicSpell < 6)) {
        return magicSpell;
    } else {
        return -1;
    }
}

s32 Player_HoldsHookshot(Player* this) {
    return (this->heldItemAction == PLAYER_IA_HOOKSHOT) || (this->heldItemAction == PLAYER_IA_LONGSHOT);
}

// SoH
s32 Player_HoldsBow(Player* this) {
    switch (this->heldItemAction) {
        case PLAYER_IA_BOW:
        case PLAYER_IA_BOW_FIRE:
        case PLAYER_IA_BOW_ICE:
        case PLAYER_IA_BOW_LIGHT:
            return true;
        default:
            return false;
    }
}

// SoH
s32 Player_HoldsSlingshot(Player* this) {
    return this->heldItemAction == PLAYER_IA_SLINGSHOT;
}

s32 func_8008F128(Player* this) {
    return Player_HoldsHookshot(this) && (this->heldActor == NULL);
}

s32 Player_ActionToMeleeWeapon(s32 itemAction) {
    s32 sword = itemAction - PLAYER_IA_FISHING_POLE;

    if ((sword > 0) && (sword < 6)) {
        return sword;
    } else {
        return 0;
    }
}

s32 Player_GetMeleeWeaponHeld(Player* this) {
    return Player_ActionToMeleeWeapon(this->heldItemAction);
}

s32 Player_HoldsTwoHandedWeapon(Player* this) {
    if ((this->heldItemAction >= PLAYER_IA_SWORD_BIGGORON) && (this->heldItemAction <= PLAYER_IA_HAMMER)) {
        return true;
    } else {
        return false;
    }
}

s32 Player_HoldsBrokenKnife(Player* this) {
#ifdef COMBO_BUILD
    // ComboShip (transformation masks): Fierce Deity's sword (the Biggoron item action) is never the broken knife.
    if (Combo_Transform_IsTransformed(this) && (Combo_Transform_Form() == COMBO_FORM_FIERCE_DEITY)) {
        return false;
    }
#endif
    return (this->heldItemAction == PLAYER_IA_SWORD_BIGGORON) && (gSaveContext.swordHealth <= 0.0f);
}

s32 Player_ActionToBottle(Player* this, s32 itemAction) {
    s32 bottle = itemAction - PLAYER_IA_BOTTLE;

    if ((bottle >= 0) && (bottle < 13)) {
        return bottle;
    } else {
        return -1;
    }
}

s32 Player_GetBottleHeld(Player* this) {
    return Player_ActionToBottle(this, this->heldItemAction);
}

s32 Player_ActionToExplosive(Player* this, s32 itemAction) {
    s32 explosive = itemAction - PLAYER_IA_BOMB;

    if ((explosive >= 0) && (explosive < 2)) {
        return explosive;
    } else {
        return -1;
    }
}

s32 Player_GetExplosiveHeld(Player* this) {
    return Player_ActionToExplosive(this, this->heldItemAction);
}

s32 func_8008F2BC(Player* this, s32 itemAction) {
    s32 sword = 0;

    if (itemAction != PLAYER_IA_SWORD_CS) {
        sword = itemAction - PLAYER_IA_SWORD_MASTER;
        if ((sword < 0) || (sword >= 3)) {
            goto return_neg;
        }
    }

    return sword;

return_neg:
    return -1;
}

s32 Player_GetEnvironmentalHazard(PlayState* play) {
    Player* this = GET_PLAYER(play);
    TextTriggerEntry* triggerEntry;
    s32 envHazard;

    if (play->roomCtx.curRoom.behaviorType2 == ROOM_BEHAVIOR_TYPE2_3) { // Room is hot
        envHazard = PLAYER_ENV_HAZARD_HOTROOM - 1;
    } else if ((this->underwaterTimer > 80) &&
               ((this->currentBoots == PLAYER_BOOTS_IRON) || (this->underwaterTimer >= 300))) { // Deep underwater
        envHazard = ((this->currentBoots == PLAYER_BOOTS_IRON) && (this->actor.bgCheckFlags & BGCHECKFLAG_GROUND))
                        ? (PLAYER_ENV_HAZARD_UNDERWATER_FLOOR - 1)
                        : (PLAYER_ENV_HAZARD_UNDERWATER_FREE - 1);
    } else if (this->stateFlags1 & PLAYER_STATE1_IN_WATER) { // Swimming
        envHazard = PLAYER_ENV_HAZARD_SWIMMING - 1;
    } else {
        return PLAYER_ENV_HAZARD_NONE;
    }

    // Trigger general textboxes under certain conditions, like "It's so hot in here!"
    if (!Player_InCsMode(play)) {
        triggerEntry = &sTextTriggers[envHazard];

        if ((triggerEntry->flag != 0) && !(gSaveContext.textTriggerFlags & triggerEntry->flag) &&
            (((envHazard == (PLAYER_ENV_HAZARD_HOTROOM - 1)) &&
              (this->currentTunic != PLAYER_TUNIC_GORON && CVarGetInteger(CVAR_CHEAT("SuperTunic"), 0) == 0 &&
#ifdef COMBO_BUILD
               // ComboShip (transformation masks): no "It's so hot" for Goron Link.
               !(Combo_Transform_IsTransformed(this) && (Combo_Transform_Form() == COMBO_FORM_GORON)) &&
#endif
               CVarGetInteger(CVAR_ENHANCEMENT("DisableTunicWarningText"), 0) == 0)) ||
             (((envHazard == (PLAYER_ENV_HAZARD_UNDERWATER_FLOOR - 1)) ||
               (envHazard == (PLAYER_ENV_HAZARD_UNDERWATER_FREE - 1))) &&
              (this->currentBoots == PLAYER_BOOTS_IRON) &&
              (this->currentTunic != PLAYER_TUNIC_ZORA && CVarGetInteger(CVAR_CHEAT("SuperTunic"), 0) == 0 &&
               CVarGetInteger(CVAR_ENHANCEMENT("DisableTunicWarningText"), 0) == 0)))) {
            Message_StartTextbox(play, triggerEntry->textId, NULL);
            gSaveContext.textTriggerFlags |= triggerEntry->flag;
        }
    }

    return envHazard + 1;
}

u8 sEyeMouthIndexes[][2] = {
    { 0, 0 }, { 1, 0 }, { 2, 0 }, { 0, 0 }, { 1, 0 }, { 2, 0 }, { 4, 0 }, { 5, 1 },
    { 7, 2 }, { 0, 2 }, { 3, 0 }, { 4, 0 }, { 2, 2 }, { 1, 1 }, { 0, 2 }, { 0, 0 },
};

/**
 * Link's eye and mouth textures are placed at the exact same place in adult and child Link's respective object files.
 * This allows the array to only contain the symbols for one file and have it apply to both. This is a problem for
 * shiftability, and changes will need to be made in the code to account for this in a modding scenario. The symbols
 * from adult Link's object are used here.
 */

#if defined(MODDING) || defined(_MSC_VER) || defined(__GNUC__)
// TODO: Formatting
void* sEyeTextures[2][8] = {
    { gLinkAdultEyesOpenTex, gLinkAdultEyesHalfTex, gLinkAdultEyesClosedfTex, gLinkAdultEyesRollLeftTex,
      gLinkAdultEyesRollRightTex, gLinkAdultEyesShockTex, gLinkAdultEyesUnk1Tex, gLinkAdultEyesUnk2Tex },
    { gLinkChildEyesOpenTex, gLinkChildEyesHalfTex, gLinkChildEyesClosedfTex, gLinkChildEyesRollLeftTex,
      gLinkChildEyesRollRightTex, gLinkChildEyesShockTex, gLinkChildEyesUnk1Tex, gLinkChildEyesUnk2Tex },
};

#else
void* sEyeTextures[] = {
    gLinkAdultEyesOpenTex,      gLinkAdultEyesHalfTex,  gLinkAdultEyesClosedfTex, gLinkAdultEyesRollLeftTex,
    gLinkAdultEyesRollRightTex, gLinkAdultEyesShockTex, gLinkAdultEyesUnk1Tex,    gLinkAdultEyesUnk2Tex,
};
#endif

#if defined(MODDING) || defined(_MSC_VER) || defined(__GNUC__)
void* sMouthTextures[2][4] = {
    {
        gLinkAdultMouth1Tex,
        gLinkAdultMouth2Tex,
        gLinkAdultMouth3Tex,
        gLinkAdultMouth4Tex,
    },
    {
        gLinkChildMouth1Tex,
        gLinkChildMouth2Tex,
        gLinkChildMouth3Tex,
        gLinkChildMouth4Tex,
    },
};
#else
void* sMouthTextures[] = {
    gLinkAdultMouth1Tex,
    gLinkAdultMouth2Tex,
    gLinkAdultMouth3Tex,
    gLinkAdultMouth4Tex,
};
#endif

Color_RGB8 sTunicColors[] = {
    { 30, 105, 27 },
    { 100, 20, 0 },
    { 0, 60, 100 },
};

Color_RGB8 sGauntletColors[] = {
    { 255, 255, 255 },
    { 254, 207, 15 },
    // #region SOH [RBA] values matching OOB reads on N64
    { 0, 0, 6 },
    { 2, 89, 24 },
    { 6, 2, 90 },
    { 96, 6, 2 },
};

#ifdef COMBO_BUILD
// ComboShip (ageless boots / strength): child-sized gear meshes (soh/soh/Enhancements/combo/ComboChildGearMeshes.c).
extern Gfx gComboChildLeftIronBootDL[];
extern Gfx gComboChildRightIronBootDL[];
extern Gfx gComboChildLeftHoverBootDL[];
extern Gfx gComboChildRightHoverBootDL[];
extern Gfx gComboChildLeftGauntletPlate1DL[];
extern Gfx gComboChildRightGauntletPlate1DL[];
extern Gfx gComboChildLeftGauntletPlate3DL[];
extern Gfx gComboChildRightGauntletPlate3DL[];

// ComboShip: the cosmetic editor's Iron/Hover Boots colors, a tint over both boots (ComboGearCosmetics.cpp).
s32 Combo_OotBootsTint(s32 boots, Color_RGB8* out);
static void Combo_BootsTintBegin(PlayState* play, s32 boots) {
    Color_RGB8 tint;
    if (Combo_OotBootsTint(boots, &tint)) {
        OPEN_DISPS(play->state.gfxCtx);
        gDPSetGrayscaleColor(POLY_OPA_DISP++, tint.r, tint.g, tint.b, 255);
        gSPGrayscale(POLY_OPA_DISP++, true);
        CLOSE_DISPS(play->state.gfxCtx);
    }
}
static void Combo_BootsTintEnd(PlayState* play, s32 boots) {
    Color_RGB8 tint;
    if (Combo_OotBootsTint(boots, &tint)) {
        OPEN_DISPS(play->state.gfxCtx);
        gSPGrayscale(POLY_OPA_DISP++, false);
        CLOSE_DISPS(play->state.gfxCtx);
    }
}
#endif

Gfx* sBootDListGroups[][2] = {
    { gLinkAdultLeftIronBootDL, gLinkAdultRightIronBootDL },   // PLAYER_BOOTS_IRON
    { gLinkAdultLeftHoverBootDL, gLinkAdultRightHoverBootDL }, // PLAYER_BOOTS_HOVER
};

void Player_DrawImpl(PlayState* play, void** skeleton, Vec3s* jointTable, s32 dListCount, s32 lod, s32 tunic, s32 boots,
                     s32 face, OverrideLimbDrawOpa overrideLimbDraw, PostLimbDrawOpa postLimbDraw, void* data) {
    Color_RGB8* color;
    s32 eyeIndex = (jointTable[22].x & 0xF) - 1;
    s32 mouthIndex = (jointTable[22].x >> 4) - 1;

    OPEN_DISPS(play->state.gfxCtx);

    if (eyeIndex < 0) {
        eyeIndex = sEyeMouthIndexes[face][0];
    }

    if (eyeIndex > 7)
        eyeIndex = 7;

#if defined(MODDING) || defined(_MSC_VER) || defined(__GNUC__)
    gSPSegment(POLY_OPA_DISP++, 0x08, SEGMENTED_TO_VIRTUAL(sEyeTextures[gSaveContext.linkAge][eyeIndex]));
#else
    gSPSegment(POLY_OPA_DISP++, 0x08, SEGMENTED_TO_VIRTUAL(sEyeTextures[eyeIndex]));
#endif
    if (mouthIndex < 0) {
        mouthIndex = sEyeMouthIndexes[face][1];
    }

    if (mouthIndex > 3)
        mouthIndex = 3;

#if defined(MODDING) || defined(_MSC_VER) || defined(__GNUC__)
    gSPSegment(POLY_OPA_DISP++, 0x09, SEGMENTED_TO_VIRTUAL(sMouthTextures[gSaveContext.linkAge][mouthIndex]));
#else
    gSPSegment(POLY_OPA_DISP++, 0x09, SEGMENTED_TO_VIRTUAL(sMouthTextures[eyeIndex]));
#endif
#ifdef COMBO_BUILD
    // ComboShip (transformation masks): a Goron or Zora Link's own eyes and mouth.
    Combo_Transform_SetupDraw(play, data, eyeIndex, mouthIndex);
#endif

    Color_RGB8 sTemp;
    color = &sTunicColors[tunic];
    if (tunic == PLAYER_TUNIC_KOKIRI && CVarGetInteger(CVAR_COSMETIC("Link.KokiriTunic.Changed"), 0)) {
        sTemp = CVarGetColor24(CVAR_COSMETIC("Link.KokiriTunic.Value"), sTunicColors[PLAYER_TUNIC_KOKIRI]);
        color = &sTemp;
    } else if (tunic == PLAYER_TUNIC_GORON && CVarGetInteger(CVAR_COSMETIC("Link.GoronTunic.Changed"), 0)) {
        sTemp = CVarGetColor24(CVAR_COSMETIC("Link.GoronTunic.Value"), sTunicColors[PLAYER_TUNIC_GORON]);
        color = &sTemp;
    } else if (tunic == PLAYER_TUNIC_ZORA && CVarGetInteger(CVAR_COSMETIC("Link.ZoraTunic.Changed"), 0)) {
        sTemp = CVarGetColor24(CVAR_COSMETIC("Link.ZoraTunic.Value"), sTunicColors[PLAYER_TUNIC_ZORA]);
        color = &sTemp;
    }

    if (GameInteractor_Should(VB_APPLY_TUNIC_COLOR, true, data, color)) {
        gDPSetEnvColor(POLY_OPA_DISP++, color->r, color->g, color->b, 0);
    }

    // If we have a custom link model, always use the most detailed LOD
    if (Player_IsCustomLinkModel()) {
        lod = 0;
    }

    sDListsLodOffset = lod * 2;

    SkelAnime_DrawFlexLod(play, skeleton, jointTable, dListCount, overrideLimbDraw, postLimbDraw, data, lod);

    if (!GameInteractor_InvisibleLinkActive() &&
#ifdef COMBO_BUILD
        // ComboShip (transformation masks): no gauntlets or boots over a form's own hands and feet.
        !Combo_Transform_IsTransformed((Player*)data) &&
#endif
        ((CVarGetInteger(CVAR_ENHANCEMENT("FirstPersonGauntlets"), 0) && LINK_IS_ADULT) ||
         (overrideLimbDraw != Player_OverrideLimbDrawGameplayFirstPerson)) &&
        (overrideLimbDraw != Player_OverrideLimbDrawGameplayCrawling) &&
        (gSaveContext.gameMode != GAMEMODE_END_CREDITS)) {
        if (LINK_IS_ADULT) {
            s32 strengthUpgrade = CUR_UPG_VALUE(UPG_STRENGTH);

            if (strengthUpgrade >= 2) { // silver or gold gauntlets
                gDPPipeSync(POLY_OPA_DISP++);

                color = &sGauntletColors[strengthUpgrade - 2];
                if (strengthUpgrade == PLAYER_STR_SILVER_G &&
                    CVarGetInteger(CVAR_COSMETIC("Gloves.SilverGauntlets.Changed"), 0)) {
                    sTemp = CVarGetColor24(CVAR_COSMETIC("Gloves.SilverGauntlets.Value"), *color);
                    color = &sTemp;
                } else if (strengthUpgrade == PLAYER_STR_GOLD_G &&
                           CVarGetInteger(CVAR_COSMETIC("Gloves.GoldenGauntlets.Changed"), 0)) {
                    sTemp = CVarGetColor24(CVAR_COSMETIC("Gloves.GoldenGauntlets.Value"), *color);
                    color = &sTemp;
                }
                gDPSetEnvColor(POLY_OPA_DISP++, color->r, color->g, color->b, 0);

                gSPDisplayList(POLY_OPA_DISP++, gLinkAdultLeftGauntletPlate1DL);
                gSPDisplayList(POLY_OPA_DISP++, gLinkAdultRightGauntletPlate1DL);
                gSPDisplayList(POLY_OPA_DISP++, (sLeftHandType == PLAYER_MODELTYPE_LH_OPEN)
                                                    ? gLinkAdultLeftGauntletPlate2DL
                                                    : gLinkAdultLeftGauntletPlate3DL);
                gSPDisplayList(POLY_OPA_DISP++, (sRightHandType == PLAYER_MODELTYPE_RH_OPEN)
                                                    ? gLinkAdultRightGauntletPlate2DL
                                                    : gLinkAdultRightGauntletPlate3DL);
            }

            if (boots != 0) {
                Gfx** bootDLists = sBootDListGroups[boots - 1];

#ifdef COMBO_BUILD
                Combo_BootsTintBegin(play, boots); // ComboShip: the cosmetic editor's boot colors
#endif
                gSPDisplayList(POLY_OPA_DISP++, bootDLists[0]);
                gSPDisplayList(POLY_OPA_DISP++, bootDLists[1]);
#ifdef COMBO_BUILD
                Combo_BootsTintEnd(play, boots);
#endif
            }
        } else {
            s32 drawGoronBracelet = Player_GetStrength() > PLAYER_STR_NONE;
#ifdef COMBO_BUILD
            // ComboShip (ageless boots / strength): child Link wears the Iron/Hover Boots and Silver/Golden Gauntlets
            // too, with OoTMM's child-sized meshes (ComboChildGearMeshes.c), colored like adult Link's gauntlets.
            if ((boots == PLAYER_BOOTS_IRON) || (boots == PLAYER_BOOTS_HOVER)) {
                Combo_BootsTintBegin(play, boots); // the cosmetic editor's boot colors
                gSPDisplayList(POLY_OPA_DISP++,
                               (boots == PLAYER_BOOTS_IRON) ? gComboChildLeftIronBootDL : gComboChildLeftHoverBootDL);
                gSPDisplayList(POLY_OPA_DISP++,
                               (boots == PLAYER_BOOTS_IRON) ? gComboChildRightIronBootDL : gComboChildRightHoverBootDL);
                Combo_BootsTintEnd(play, boots);
            }
            if (Player_GetStrength() >= PLAYER_STR_SILVER_G) {
                s32 strengthUpgrade = Player_GetStrength();

                gDPPipeSync(POLY_OPA_DISP++);
                color = &sGauntletColors[strengthUpgrade - 2];
                if (strengthUpgrade == PLAYER_STR_SILVER_G &&
                    CVarGetInteger(CVAR_COSMETIC("Gloves.SilverGauntlets.Changed"), 0)) {
                    sTemp = CVarGetColor24(CVAR_COSMETIC("Gloves.SilverGauntlets.Value"), *color);
                    color = &sTemp;
                } else if (strengthUpgrade == PLAYER_STR_GOLD_G &&
                           CVarGetInteger(CVAR_COSMETIC("Gloves.GoldenGauntlets.Changed"), 0)) {
                    sTemp = CVarGetColor24(CVAR_COSMETIC("Gloves.GoldenGauntlets.Value"), *color);
                    color = &sTemp;
                }
                gDPSetEnvColor(POLY_OPA_DISP++, color->r, color->g, color->b, 0);
                gSPDisplayList(POLY_OPA_DISP++, gComboChildLeftGauntletPlate1DL);
                gSPDisplayList(POLY_OPA_DISP++, gComboChildRightGauntletPlate1DL);
                gSPDisplayList(POLY_OPA_DISP++, gComboChildLeftGauntletPlate3DL);
                gSPDisplayList(POLY_OPA_DISP++, gComboChildRightGauntletPlate3DL);
                drawGoronBracelet = false;
            }
#endif
            if (drawGoronBracelet) {
                gSPDisplayList(POLY_OPA_DISP++, gLinkChildGoronBraceletDL);
            }
        }
    }

    CLOSE_DISPS(play->state.gfxCtx);
}

Vec3f sZeroVec = { 0.0f, 0.0f, 0.0f };

Vec3f D_80126038[] = {
    { 1304.0f, 0.0f, 0.0f },
    { 695.0f, 0.0f, 0.0f },
};

f32 D_80126050[] = { 1265.0f, 826.0f };
f32 D_80126058[] = { SQ(13.04f), SQ(6.95f) };
f32 D_80126060[] = { 10.019104f, -19.925102f };
f32 D_80126068[] = { 5.0f, 3.0f };

Vec3f D_80126070 = { 0.0f, -300.0f, 0.0f };

void func_8008F87C(PlayState* play, Player* this, SkelAnime* skelAnime, Vec3f* pos, Vec3s* rot, s32 thighLimbIndex,
                   s32 shinLimbIndex, s32 footLimbIndex) {
    Vec3f spA4;
    Vec3f sp98;
    Vec3f footprintPos;
    CollisionPoly* sp88;
    s32 sp84;
    f32 sp80;
    f32 sp7C;
    f32 sp78;
    f32 sp74;
    f32 sp70;
    f32 sp6C;
    f32 sp68;
    f32 sp64;
    f32 sp60;
    f32 sp5C;
    f32 sp58;
    f32 sp54;
    f32 sp50;
    s16 temp1;
    s16 temp2;
    s32 temp3;

    if ((this->actor.scale.y >= 0.0f) && !(this->stateFlags1 & PLAYER_STATE1_DEAD) &&
        (Player_ActionToMagicSpell(this, this->itemAction) < 0)) {
        s32 pad;

        Vec3f thighLength = D_80126038[gSaveContext.linkAge];
        f32 shinLength = D_80126050[gSaveContext.linkAge];

        sp7C = D_80126058[gSaveContext.linkAge];
        sp78 = D_80126060[gSaveContext.linkAge];
        sp74 = D_80126068[gSaveContext.linkAge];
#ifdef COMBO_BUILD
        // ComboShip (transformation masks): a transformed Link's legs are his form's (MM's per-form leg tables), or the
        // knees bend to put the age's longer legs on the ground and the form's feet float above it.
        Combo_Transform_LegIK(this, &thighLength.x, &shinLength, &sp7C, &sp78, &sp74);
#endif
        sp74 -= this->unk_6C4;

        Matrix_Push();
        Matrix_TranslateRotateZYX(pos, rot);
        Matrix_MultVec3f(&sZeroVec, &spA4);
        Matrix_TranslateRotateZYX(&thighLength, &skelAnime->jointTable[shinLimbIndex]);
        Matrix_Translate(shinLength, 0.0f, 0.0f, MTXMODE_APPLY);
        Matrix_MultVec3f(&sZeroVec, &sp98);
        Matrix_MultVec3f(&D_80126070, &footprintPos);
        Matrix_Pop();

        footprintPos.y += 15.0f;

        sp80 = BgCheck_EntityRaycastFloor4(&play->colCtx, &sp88, &sp84, &this->actor, &footprintPos) + sp74;

        if (sp98.y < sp80) {
            sp70 = sp98.x - spA4.x;
            sp6C = sp98.y - spA4.y;
            sp68 = sp98.z - spA4.z;

            sp64 = sqrtf(SQ(sp70) + SQ(sp6C) + SQ(sp68));
            sp60 = (SQ(sp64) + sp78) / (2.0f * sp64);

            sp58 = sp7C - SQ(sp60);
            sp58 = (sp7C < SQ(sp60)) ? 0.0f : sqrtf(sp58);

            sp54 = Math_FAtan2F(sp58, sp60);

            sp6C = sp80 - spA4.y;

            sp64 = sqrtf(SQ(sp70) + SQ(sp6C) + SQ(sp68));
            sp60 = (SQ(sp64) + sp78) / (2.0f * sp64);
            sp5C = sp64 - sp60;

            sp58 = sp7C - SQ(sp60);
            sp58 = (sp7C < SQ(sp60)) ? 0.0f : sqrtf(sp58);

            sp50 = Math_FAtan2F(sp58, sp60);

            temp1 = (M_PI - (Math_FAtan2F(sp5C, sp58) + ((M_PI / 2) - sp50))) * (0x8000 / M_PI);
            temp1 = temp1 - skelAnime->jointTable[shinLimbIndex].z;

            if ((s16)(ABS(skelAnime->jointTable[shinLimbIndex].x) + ABS(skelAnime->jointTable[shinLimbIndex].y)) < 0) {
                temp1 += 0x8000;
            }

            temp2 = (sp50 - sp54) * (0x8000 / M_PI);
            rot->z -= temp2;

            skelAnime->jointTable[thighLimbIndex].z = skelAnime->jointTable[thighLimbIndex].z - temp2;
            skelAnime->jointTable[shinLimbIndex].z = skelAnime->jointTable[shinLimbIndex].z + temp1;
            skelAnime->jointTable[footLimbIndex].z = skelAnime->jointTable[footLimbIndex].z + temp2 - temp1;

            temp3 = SurfaceType_GetFloorType(&play->colCtx, sp88, sp84);

            if ((temp3 >= 2) && (temp3 < 4) && !SurfaceType_IsWallDamage(&play->colCtx, sp88, sp84)) {
                footprintPos.y = sp80;
                EffectSsGFire_Spawn(play, &footprintPos);
            }
        }
    }
}

s32 Player_OverrideLimbDrawGameplayCommon(PlayState* play, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot,
                                          void* thisx) {
    Player* this = (Player*)thisx;

    if (CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0) &&
        CVarGetInteger(CVAR_ENHANCEMENT("ScaleAdultEquipmentAsChild"), 0) && LINK_IS_CHILD) {
        if (limbIndex == PLAYER_LIMB_L_HAND) {
            if ((gSaveContext.equips.buttonItems[0] != ITEM_SWORD_KOKIRI &&
                 sLeftHandType == PLAYER_MODELTYPE_LH_SWORD) ||
                (sLeftHandType == PLAYER_MODELTYPE_LH_BGS) || (sLeftHandType == PLAYER_MODELTYPE_LH_HAMMER)) {
                Matrix_Scale(0.8, 0.8, 0.8, MTXMODE_APPLY);
            }
        }
        if (limbIndex == PLAYER_LIMB_R_HAND) {
            if ((this->currentShield == PLAYER_SHIELD_MIRROR && sRightHandType == PLAYER_MODELTYPE_RH_SHIELD) ||
                sRightHandType == PLAYER_MODELTYPE_RH_HOOKSHOT ||
                (sRightHandType == PLAYER_MODELTYPE_RH_BOW_SLINGSHOT && Player_HoldsBow(this))) {
                Matrix_Scale(0.8, 0.8, 0.8, MTXMODE_APPLY);
            }
        }
        if (limbIndex == PLAYER_LIMB_SHEATH) {
            if ((this->currentShield == PLAYER_SHIELD_MIRROR ||
                 (this->currentShield == PLAYER_SHIELD_HYLIAN &&
                  (gSaveContext.equips.buttonItems[0] == ITEM_SWORD_MASTER ||
                   gSaveContext.equips.buttonItems[0] == ITEM_SWORD_BGS))) &&
                ((this->sheathType == PLAYER_MODELTYPE_SHEATH_16) || (this->sheathType == PLAYER_MODELTYPE_SHEATH_17) ||
                 (this->sheathType == PLAYER_MODELTYPE_SHEATH_18) ||
                 (this->sheathType == PLAYER_MODELTYPE_SHEATH_19))) {
                Matrix_Translate(218, -100, 62, MTXMODE_APPLY);
                Matrix_Scale(0.8, 0.8, 0.8, MTXMODE_APPLY);
            }
            if ((this->currentShield == PLAYER_SHIELD_DEKU && gSaveContext.equips.buttonItems[0] != ITEM_SWORD_KOKIRI &&
                 (this->sheathType == PLAYER_MODELTYPE_SHEATH_16 || this->sheathType == PLAYER_MODELTYPE_SHEATH_17))) {
                Matrix_Translate(218, -100, 62, MTXMODE_APPLY);
                Matrix_Scale(0.8, 0.8, 0.8, MTXMODE_APPLY);
            }
        }
    }

    if (limbIndex == PLAYER_LIMB_ROOT) {
        sLeftHandType = this->leftHandType;
        sRightHandType = this->rightHandType;
        D_80160000 = &this->meleeWeaponInfo[2].base;

        s32 comboRootScaled = false;
#ifdef COMBO_BUILD
        // ComboShip (transformation masks): a transformed Link's root motion is scaled for his form instead.
        comboRootScaled = Combo_Transform_ScaleRoot(this, pos, this->skelAnime.movementFlags);
#endif
        if (!comboRootScaled && !LINK_IS_ADULT) {
            if (!(this->skelAnime.movementFlags & 4) || (this->skelAnime.movementFlags & 1)) {
                pos->x *= 0.64f;
                pos->z *= 0.64f;
            }

            if (!(this->skelAnime.movementFlags & 4) || (this->skelAnime.movementFlags & 2)) {
                pos->y *= 0.64f;
            }
        }

        pos->y -= this->unk_6C4;

#ifdef COMBO_BUILD
        s16 comboRoll = 0;
        s16 comboRollSpeed;
        // ComboShip (transformation masks): Zora Link's fast swim rolls his body too (MM: unk_B86[1] after the tilt).
        s32 comboSwim = Combo_Player_ZoraSwimRoll(this, &comboRoll, &comboRollSpeed);

        if (Combo_Player_DekuGlideRoot(this, pos, rot)) {
        } else if (comboSwim) {
            Matrix_Translate(pos->x, ((Math_CosS(this->unk_6C2) - 1.0f) * 200.0f) + pos->y, pos->z, MTXMODE_APPLY);
            Matrix_RotateX(this->unk_6C2 * (M_PI / 0x8000), MTXMODE_APPLY);
            // ... his barrier with it (MM: rotated with him, drawn from his root)
            Matrix_Push();
            Matrix_RotateZ(comboRoll * (M_PI / 0x8000), MTXMODE_APPLY);
            Matrix_RotateZYX(rot->x, rot->y, rot->z, MTXMODE_APPLY);
            Matrix_RotateX(-0x8000 * (M_PI / 0x8000), MTXMODE_APPLY);
            Matrix_Translate(0.0f, 0.0f, -4000.0f, MTXMODE_APPLY);
            Combo_Player_DrawZoraBarrier(play, this);
            Matrix_Pop();
            Matrix_RotateZ(comboRoll * (M_PI / 0x8000), MTXMODE_APPLY);
            Matrix_RotateZYX(rot->x, rot->y, rot->z, MTXMODE_APPLY);
            pos->x = pos->y = pos->z = 0.0f;
            rot->x = rot->y = rot->z = 0;
        } else
#endif
            if (this->unk_6C2 != 0) {
            Matrix_Translate(pos->x, ((Math_CosS(this->unk_6C2) - 1.0f) * 200.0f) + pos->y, pos->z, MTXMODE_APPLY);
            Matrix_RotateX(this->unk_6C2 * (M_PI / 0x8000), MTXMODE_APPLY);
            Matrix_RotateZYX(rot->x, rot->y, rot->z, MTXMODE_APPLY);
            pos->x = pos->y = pos->z = 0.0f;
            rot->x = rot->y = rot->z = 0;
        }
    } else {
        if (*dList != NULL) {
            D_80160000++;
        }

        if (limbIndex == PLAYER_LIMB_HEAD) {
            if (CVarGetInteger(CVAR_COSMETIC("Link.HeadScale.Changed"), 0)) {
                f32 scale = CVarGetFloat(CVAR_COSMETIC("Link.HeadScale.Value"), 1.0f);
                if (scale != 1.0f) {
                    Matrix_Scale(scale, scale, scale, MTXMODE_APPLY);
                    if (scale > 1.2f) {
                        Matrix_Translate(-((LINK_IS_ADULT ? 320.0f : 200.0f) * scale), 0.0f, 0.0f, MTXMODE_APPLY);
                    } else if (scale < 1.0f) {
                        Matrix_Translate((LINK_IS_ADULT ? 3600.0f : 2900.0f) * ABS(scale - 1.0f), 0.0f, 0.0f,
                                         MTXMODE_APPLY);
                    }
                }
            }
            rot->x += this->headLimbRot.z;
            rot->y -= this->headLimbRot.y;
            rot->z += this->headLimbRot.x;
#ifdef COMBO_BUILD
            // ComboShip (transformation masks): Deku Link's head while he blows (MM
            // Player_OverrideLimbDrawGameplayCommon, PLAYER_LIMB_HEAD, Deku). With a bubble, his cheeks fill as it
            // grows and his head tips forward by its size x 320, balancing the upper body's lean back so the bubble
            // leaves where he faces; during the blow, his head squashes (D_801C03C0). Only the head: the matrix is
            // pushed here and popped at the end of its post-limb draw (MM func_80125340 / func_8012536C).
            EnArrow* comboBubble = Combo_Player_HeldDekuBubble(this);
            if ((comboBubble != NULL) || Combo_Player_IsDekuBlowing(this) || Combo_Player_IsDekuDrinkEnd(this)) {
                static const ComboScaleKey sBlowKeys[] = {
                    { 0, { 200, 100, 110 } },
                    { 2, { 90, 100, 100 } },
                    { 3, { 100, 100, 100 } },
                    { 7, { 100, 100, 100 } },
                };
                Vec3f headScale;

                Matrix_TranslateRotateZYX(pos, rot);
                Matrix_Push();
                sComboHeadPushed = true;
                pos->x = pos->y = pos->z = 0.0f;
                rot->x = rot->y = rot->z = 0;
                if (comboBubble != NULL) {
                    headScale.x = 1.0f - (comboBubble->comboBubbleSize * 0.03f);
                    headScale.y = 1.0f - (comboBubble->comboBubbleSize * 0.01f);
                    headScale.z = 1.0f - (comboBubble->comboBubbleSize * 0.04f);
                    rot->z = (s16)(comboBubble->comboBubbleSize * 320.0f);
                } else if (Combo_Player_IsDekuDrinkEnd(this)) {
                    static const ComboScaleKey sDrinkKeys[] = {
                        { 0, { 100, 100, 110 } }, { 2, { 60, 100, 80 } },    { 3, { 130, 105, 110 } },
                        { 7, { 130, 105, 110 } }, { 10, { 100, 100, 100 } }, { 19, { 100, 100, 100 } },
                    }; // MM D_801C03E0

                    Combo_ScaleFromKeys(sDrinkKeys, ARRAY_COUNT(sDrinkKeys), this->skelAnime.curFrame, &headScale);
                } else {
                    Combo_ScaleFromKeys(sBlowKeys, ARRAY_COUNT(sBlowKeys), this->upperSkelAnime.curFrame, &headScale);
                }
                Matrix_Scale(headScale.x, headScale.y, headScale.z, MTXMODE_APPLY);
            }
#endif
        } else if (limbIndex == PLAYER_LIMB_L_HAND) {
            if (CVarGetInteger(CVAR_COSMETIC("Link.SwordScale.Changed"), 0)) {
                f32 scale = CVarGetFloat(CVAR_COSMETIC("Link.SwordScale.Value"), 1.0f);
                if (scale != 1.0f) {
                    Matrix_Scale(scale, scale, scale, MTXMODE_APPLY);
                    Matrix_Translate(-((LINK_IS_ADULT ? 320.0f : 200.0f) * (scale - 1.0f)), 0.0f, 0.0f, MTXMODE_APPLY);
                }
            }
        } else if (limbIndex == PLAYER_LIMB_UPPER) {
            if (this->upperLimbYawSecondary != 0) {
                Matrix_RotateZ(0x44C * (M_PI / 0x8000), MTXMODE_APPLY);
                Matrix_RotateY(this->upperLimbYawSecondary * (M_PI / 0x8000), MTXMODE_APPLY);
            }
            if (this->upperLimbRot.y != 0) {
                Matrix_RotateY(this->upperLimbRot.y * (M_PI / 0x8000), MTXMODE_APPLY);
            }
#ifdef COMBO_BUILD
            // ComboShip (transformation masks): Deku Link leans back as his bubble grows (MM
            // Player_OverrideLimbDrawGameplayCommon).
            s16 comboRotX = this->upperLimbRot.x;
            EnArrow* comboBubble = Combo_Player_HeldDekuBubble(this);
            if (comboBubble != NULL) {
                comboRotX += (s16)(comboBubble->comboBubbleSize * -470.0f);
            }
            if (comboRotX != 0) {
                Matrix_RotateX(comboRotX * (M_PI / 0x8000), MTXMODE_APPLY);
            }
#else
            if (this->upperLimbRot.x != 0) {
                Matrix_RotateX(this->upperLimbRot.x * (M_PI / 0x8000), MTXMODE_APPLY);
            }
#endif
            if (this->upperLimbRot.z != 0) {
                Matrix_RotateZ(this->upperLimbRot.z * (M_PI / 0x8000), MTXMODE_APPLY);
            }
        } else if (limbIndex == PLAYER_LIMB_L_THIGH) {
            func_8008F87C(play, this, &this->skelAnime, pos, rot, PLAYER_LIMB_L_THIGH, PLAYER_LIMB_L_SHIN,
                          PLAYER_LIMB_L_FOOT);
        } else if (limbIndex == PLAYER_LIMB_R_THIGH) {
            func_8008F87C(play, this, &this->skelAnime, pos, rot, PLAYER_LIMB_R_THIGH, PLAYER_LIMB_R_SHIN,
                          PLAYER_LIMB_R_FOOT);
            return false;
        } else {
            return false;
        }
    }

    return false;
}

s32 Player_OverrideLimbDrawGameplayDefault(PlayState* play, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot,
                                           void* thisx) {
    Player* this = (Player*)thisx;

    if (!Player_OverrideLimbDrawGameplayCommon(play, limbIndex, dList, pos, rot, thisx)) {
        if (limbIndex == PLAYER_LIMB_L_HAND) {
            Gfx** dLists = this->leftHandDLists;

            if ((sLeftHandType == PLAYER_MODELTYPE_LH_BGS) && (gSaveContext.swordHealth <= 0.0f)) {
                dLists += 4;
            } else if ((sLeftHandType == PLAYER_MODELTYPE_LH_BOOMERANG) &&
                       (this->stateFlags1 & PLAYER_STATE1_BOOMERANG_THROWN)) {
                dLists = &gPlayerLeftHandOpenDLs[gSaveContext.linkAge];
                sLeftHandType = PLAYER_MODELTYPE_LH_OPEN;
            } else if ((this->leftHandType == PLAYER_MODELTYPE_LH_OPEN) && (this->actor.speedXZ > 2.0f) &&
                       !(this->stateFlags1 & PLAYER_STATE1_IN_WATER)) {
                dLists = &gPlayerLeftHandClosedDLs[gSaveContext.linkAge];
                sLeftHandType = PLAYER_MODELTYPE_LH_CLOSED;
            }

            *dList = ResourceMgr_LoadGfxByName(dLists[sDListsLodOffset]);
        } else if (limbIndex == PLAYER_LIMB_R_HAND) {
            Gfx** dLists = this->rightHandDLists;

            if (sRightHandType == PLAYER_MODELTYPE_RH_SHIELD) {
                dLists += this->currentShield * 4;
            } else if ((this->rightHandType == PLAYER_MODELTYPE_RH_OPEN) && (this->actor.speedXZ > 2.0f) &&
                       !(this->stateFlags1 & PLAYER_STATE1_IN_WATER)) {
                dLists = &sPlayerRightHandClosedDLs[gSaveContext.linkAge];
                sRightHandType = PLAYER_MODELTYPE_RH_CLOSED;
            }

            *dList = ResourceMgr_LoadGfxByName(dLists[sDListsLodOffset]);
        } else if (limbIndex == PLAYER_LIMB_SHEATH) {
            Gfx** dLists = this->sheathDLists;

            if ((this->sheathType == PLAYER_MODELTYPE_SHEATH_18) || (this->sheathType == PLAYER_MODELTYPE_SHEATH_19)) {
                dLists += this->currentShield * 4;
                if (!LINK_IS_ADULT && (this->currentShield < PLAYER_SHIELD_HYLIAN) &&
                    (gSaveContext.equips.buttonItems[0] != ITEM_SWORD_KOKIRI)) {
                    dLists += PLAYER_SHIELD_MAX * 4;
                }
            } else if (!CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0) ||
                       (CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0) &&
                        ((gSaveContext.equips.buttonItems[0] != ITEM_SWORD_MASTER &&
                          gSaveContext.equips.buttonItems[0] != ITEM_SWORD_BGS) &&
                         this->currentShield == PLAYER_SHIELD_DEKU))) {
                if (!LINK_IS_ADULT &&
                    ((this->sheathType == PLAYER_MODELTYPE_SHEATH_16) ||
                     (this->sheathType == PLAYER_MODELTYPE_SHEATH_17)) &&
                    (gSaveContext.equips.buttonItems[0] != ITEM_SWORD_KOKIRI)) {
                    dLists = &sSheathWithSwordDLs[PLAYER_SHIELD_MAX * 4];
                }
            }

            if (dLists[sDListsLodOffset] != NULL) {
                *dList = ResourceMgr_LoadGfxByName(dLists[sDListsLodOffset]);
            } else {
                *dList = NULL;
            }

        } else if (limbIndex == PLAYER_LIMB_WAIST) {

            if (!Player_IsCustomLinkModel()) {
                *dList = ResourceMgr_LoadGfxByName(
                    this->waistDLists[sDListsLodOffset]); // NOTE: This needs to be disabled when using custom
                                                          // characters - they're not going to have LODs anyways...
            }
        }
    }

    GameInteractor_Should(VB_PLAYER_OVERRIDE_LIMB_DRAW, true, limbIndex, dList, thisx, play);
#ifdef COMBO_BUILD
    Combo_Player_InstrumentOverride(this, limbIndex, dList, pos, rot);
    Combo_Player_DekuGlideHands(this, limbIndex, rot);
#endif

    if (GameInteractor_InvisibleLinkActive()) {
        this->actor.shape.shadowDraw = NULL;
        *dList = NULL;
    }

    return false;
}

s32 Player_OverrideLimbDrawGameplayFirstPerson(PlayState* play, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot,
                                               void* thisx) {
    Player* this = (Player*)thisx;

    if (!Player_OverrideLimbDrawGameplayCommon(play, limbIndex, dList, pos, rot, thisx)) {
        if (this->unk_6AD != 2) {
            *dList = NULL;
        } else if (limbIndex == PLAYER_LIMB_L_FOREARM) {
            *dList = sFirstPersonLeftForearmDLs[gSaveContext.linkAge];
        } else if (limbIndex == PLAYER_LIMB_L_HAND) {
            s32 handOutDlIndex = gSaveContext.linkAge;
            if ((CVarGetInteger(CVAR_ENHANCEMENT("BowSlingshotAmmoFix"), 0) ||
                 CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) &&
                LINK_IS_ADULT && Player_HoldsSlingshot(this)) {
                handOutDlIndex = 1;
            }
            *dList = sFirstPersonLeftHandDLs[handOutDlIndex];
        } else if (limbIndex == PLAYER_LIMB_R_SHOULDER) {
            *dList = sFirstPersonRightShoulderDLs[gSaveContext.linkAge];
        } else if (limbIndex == PLAYER_LIMB_R_FOREARM) {
            *dList = sFirstPersonForearmDLs[gSaveContext.linkAge];
        } else if (limbIndex == PLAYER_LIMB_R_HAND) {
            s32 firstPersonWeaponIndex = gSaveContext.linkAge;
            if (CVarGetInteger(CVAR_ENHANCEMENT("BowSlingshotAmmoFix"), 0) ||
                CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) {
                if (Player_HoldsBow(this)) {
                    firstPersonWeaponIndex = 0;
                } else if (Player_HoldsSlingshot(this)) {
                    firstPersonWeaponIndex = 1;
                }
            }
            *dList = Player_HoldsHookshot(this) ? gLinkAdultRightHandHoldingHookshotFarDL
                                                : sFirstPersonRightHandHoldingWeaponDLs[firstPersonWeaponIndex];
        } else {
            *dList = NULL;
        }
    }

    GameInteractor_Should(VB_PLAYER_OVERRIDE_LIMB_DRAW, true, limbIndex, dList, thisx, play);

    return false;
}

s32 Player_OverrideLimbDrawGameplayCrawling(PlayState* play, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot,
                                            void* thisx) {
    if (!Player_OverrideLimbDrawGameplayCommon(play, limbIndex, dList, pos, rot, thisx)) {
        *dList = NULL;
    }

    return false;
}

u8 func_80090480(PlayState* play, ColliderQuad* collider, WeaponInfo* weaponInfo, Vec3f* newTip, Vec3f* newBase) {
    if (weaponInfo->active == 0) {
        if (collider != NULL) {
            Collider_ResetQuadAT(play, &collider->base);
        }
        Math_Vec3f_Copy(&weaponInfo->tip, newTip);
        Math_Vec3f_Copy(&weaponInfo->base, newBase);
        weaponInfo->active = 1;
        return 1;
    } else if ((weaponInfo->tip.x == newTip->x) && (weaponInfo->tip.y == newTip->y) &&
               (weaponInfo->tip.z == newTip->z) && (weaponInfo->base.x == newBase->x) &&
               (weaponInfo->base.y == newBase->y) && (weaponInfo->base.z == newBase->z)) {
        if (collider != NULL) {
            Collider_ResetQuadAT(play, &collider->base);
        }
        return 0;
    } else {
        if (collider != NULL) {
            Collider_SetQuadVertices(collider, newBase, newTip, &weaponInfo->base, &weaponInfo->tip);
            CollisionCheck_SetAT(play, &play->colChkCtx, &collider->base);
        }
        Math_Vec3f_Copy(&weaponInfo->base, newBase);
        Math_Vec3f_Copy(&weaponInfo->tip, newTip);
        weaponInfo->active = 1;
        return 1;
    }
}

void Player_UpdateShieldCollider(PlayState* play, Player* this, ColliderQuad* collider, Vec3f* quadSrc) {
    static u8 shieldColTypes[PLAYER_SHIELD_MAX] = {
        COLTYPE_METAL,
        COLTYPE_WOOD,
        COLTYPE_METAL,
        COLTYPE_METAL,
    };

#ifdef COMBO_BUILD
    // ComboShip (transformation masks): Deku Link has no shield; his guard is a cylinder (z_player.c).
    if (Combo_Transform_IsTransformed(this) && (Combo_Transform_Form() == COMBO_FORM_DEKU)) {
        return;
    }
#endif
    if (this->stateFlags1 & PLAYER_STATE1_SHIELDING) {
        Vec3f quadDest[4];

        this->shieldQuad.base.colType = shieldColTypes[this->currentShield];

        Matrix_MultVec3f(&quadSrc[0], &quadDest[0]);
        Matrix_MultVec3f(&quadSrc[1], &quadDest[1]);
        Matrix_MultVec3f(&quadSrc[2], &quadDest[2]);
        Matrix_MultVec3f(&quadSrc[3], &quadDest[3]);
        Collider_SetQuadVertices(collider, &quadDest[0], &quadDest[1], &quadDest[2], &quadDest[3]);

        CollisionCheck_SetAC(play, &play->colChkCtx, &collider->base);
        CollisionCheck_SetAT(play, &play->colChkCtx, &collider->base);
    }
}

Vec3f D_80126080 = { 5000.0f, 400.0f, 0.0f };
Vec3f D_8012608C = { 5000.0f, -400.0f, 1000.0f };
Vec3f D_80126098 = { 5000.0f, 1400.0f, -1000.0f };

Vec3f D_801260A4[3] = {
    { 0.0f, 400.0f, 0.0f },
    { 0.0f, 1400.0f, -1000.0f },
    { 0.0f, -400.0f, 1000.0f },
};

void func_800906D4(PlayState* play, Player* this, Vec3f* newTipPos) {
    Vec3f newBasePos[3];

    Matrix_MultVec3f(&D_801260A4[0], &newBasePos[0]);
    Matrix_MultVec3f(&D_801260A4[1], &newBasePos[1]);
    Matrix_MultVec3f(&D_801260A4[2], &newBasePos[2]);

    if (func_80090480(play, NULL, &this->meleeWeaponInfo[0], &newTipPos[0], &newBasePos[0]) &&
        !(this->stateFlags1 & PLAYER_STATE1_SHIELDING) &&
        !CVarGetInteger(CVAR_ENHANCEMENT("DisableLinkSwordTrail"), 0)) {
        EffectBlure_AddVertex(Effect_GetByIndex(this->meleeWeaponEffectIndex), &this->meleeWeaponInfo[0].tip,
                              &this->meleeWeaponInfo[0].base);
    }

    if ((this->meleeWeaponState > 0) && ((this->meleeWeaponAnimation < PLAYER_MWA_SPIN_ATTACK_1H) ||
                                         (this->stateFlags2 & PLAYER_STATE2_SPIN_ATTACKING))) {
        func_80090480(play, &this->meleeWeaponQuads[0], &this->meleeWeaponInfo[1], &newTipPos[1], &newBasePos[1]);
        func_80090480(play, &this->meleeWeaponQuads[1], &this->meleeWeaponInfo[2], &newTipPos[2], &newBasePos[2]);
    }
}

#ifdef COMBO_BUILD
// ComboShip (transformation masks): Goron Link's punches hit with the fist (MM func_80126AB4 / func_8012669C: the
// left fist for his first punch and the butt slam, the right for the second; D_801C09B8 from the hand, OOT's bases),
// without the sword's trail.
static s32 Combo_Player_GoronPunching(Player* this) {
    return Combo_Transform_IsTransformed(this) && (Combo_Transform_Form() == COMBO_FORM_GORON) &&
           (this->meleeWeaponAnimation >= PLAYER_MWA_GORON_PUNCH_LEFT) &&
           (this->meleeWeaponAnimation <= PLAYER_MWA_GORON_PUNCH_BUTT);
}

// The flame on Goron Link's fist while he punches (MM func_80127488: the left punch's on his left fist, the right
// punch's on his right, its alpha by frame from D_801C0778 / D_801C07AC), leaving afterimages that fade over three
// frames (MM func_80122BA4 / func_80122C20 / func_80122D44: up to four, kept from the frames the punch marks).
void* Combo_Player_GoronPunchAnim(s32 punch); // z_player.c

static const ALIGN_ASSET(2) char sComboGoronPunchFlameDL[] =
    "__OTR__@mm:objects/object_link_goron/gLinkGoronGoronPunchEffectDL";

// MM's translucent single-cycle render mode (Scene_SetRenderModeXlu index 1), which the flame's list takes from
// segment 0x0C; OOT's player draw leaves its cull list there. All four of MM's commands: MM's models call these lists
// at their third command too (G_DL_INDEX 2), which must not run past the end.
static Gfx sComboXluSingleCycleDL[] = {
    gsDPSetRenderMode(AA_EN | Z_CMP | IM_RD | CLR_ON_CVG | CVG_DST_WRAP | ZMODE_XLU | FORCE_BL |
                          GBL_c1(G_BL_CLR_IN, G_BL_0, G_BL_CLR_IN, G_BL_1),
                      G_RM_AA_ZB_XLU_SURF2),
    gsSPEndDisplayList(),
    gsDPSetRenderMode(AA_EN | Z_CMP | IM_RD | CLR_ON_CVG | CVG_DST_WRAP | ZMODE_XLU | FORCE_BL |
                          GBL_c1(G_BL_CLR_FOG, G_BL_A_SHADE, G_BL_CLR_IN, G_BL_1MA),
                      G_RM_AA_ZB_XLU_SURF2),
    gsSPEndDisplayList(),
};

// MM's afterimages (struct_80122D44_arg1 unk_3D0), by type: 1 Goron Link's curled-up ball (the ground pound's fall),
// 3 his punch's flame. (MM's type 2, the spiked ball's, is never marked.)
typedef struct {
    MtxF mf;
    u8 type;
    u8 alpha;
} ComboAfterimage;

static struct {
    u8 mark;  // the type the next recorded frame leaves (MM unk_3D0.unk_00)
    s8 index; // MM unk_3D0.unk_01
    ComboAfterimage ghosts[4];
} sComboGoronFlame;

static const ALIGN_ASSET(2) char sComboGoronCurledGhostDL[] = "__OTR__@mm:objects/object_link_goron/gLinkGoronCurledDL";

void Combo_Player_AfterimageMark(u8 type) {
    sComboGoronFlame.mark = type;
}

void Combo_Player_GoronFlameMark(void) {
    Combo_Player_AfterimageMark(3);
}

// MM func_80122BA4: a frame marked with this type leaves an afterimage where the current matrix is.
void Combo_Player_AfterimageRecord(u8 type, u8 alpha) {
    if (sComboGoronFlame.mark != type) {
        return;
    }
    if (--sComboGoronFlame.index < 0) {
        sComboGoronFlame.index = 3;
    }
    sComboGoronFlame.ghosts[sComboGoronFlame.index].type = type;
    sComboGoronFlame.ghosts[sComboGoronFlame.index].alpha = alpha;
    Matrix_Get(&sComboGoronFlame.ghosts[sComboGoronFlame.index].mf);
    sComboGoronFlame.mark = 0;
}

// Each frame (MM func_80122C20): the flame's afterimages fade by a third, the ball's by a fifth.
void Combo_Player_GoronFlameUpdate(void) {
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sComboGoronFlame.ghosts); i++) {
        u8* alpha = &sComboGoronFlame.ghosts[i].alpha;
        u8 fade = (sComboGoronFlame.ghosts[i].type == 3) ? (255 / 3) : (255 / 5);

        *alpha = (*alpha <= fade) ? 0 : (*alpha - fade);
    }
}

static void Combo_Player_DrawGoronFlame(PlayState* play, Player* this, s32 hand) {
    static const u8 sLeftAlphas[] = { 0, 0, 0, 0, 0, 100, 200, 255, 255, 255, 200, 100 };
    static const u8 sRightAlphas[] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 100, 200, 255, 255, 255, 200, 100, 0 };
    const u8* alphas = (hand == 0) ? sLeftAlphas : sRightAlphas;
    s32 count = (hand == 0) ? ARRAY_COUNT(sLeftAlphas) : ARRAY_COUNT(sRightAlphas);
    s32 frame = (s32)this->skelAnime.curFrame;
    u8 alpha;

    if (!Combo_Transform_IsTransformed(this) || (Combo_Transform_Form() != COMBO_FORM_GORON) ||
        (this->skelAnime.animation != Combo_Player_GoronPunchAnim(hand))) {
        return;
    }
    alpha = ((frame >= 0) && (frame < count)) ? alphas[frame] : 0;

    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(POLY_XLU_DISP++);
    gSPSegment(POLY_XLU_DISP++, 0x0C, sComboXluSingleCycleDL);
    gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDPSetEnvColor(POLY_XLU_DISP++, 255, 0, 0, alpha);
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)sComboGoronPunchFlameDL);
    CLOSE_DISPS(play->state.gfxCtx);

    Combo_Player_AfterimageRecord(3, alpha); // MM func_80122BA4: the marked frame leaves an afterimage here
}

// After his skeleton (MM func_80122D44): the fading afterimages, with MM's translucent render mode in segment 0x0C
// (MM Scene_SetRenderModeXlu(play, 1, 2)), then the segment's cull list back (the live flame changes it too).
void Combo_Player_DrawGoronFlameGhosts(PlayState* play, Gfx* cullDList) {
    s32 i;

    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push();
    for (i = 0; i < ARRAY_COUNT(sComboGoronFlame.ghosts); i++) {
        ComboAfterimage* ghost = &sComboGoronFlame.ghosts[i];

        if ((ghost->alpha != 0) && (ghost->alpha != 255)) {
            s32 ball = (ghost->type == 1); // MM D_801BFDD0: the ball pale blue, the flame red

            Matrix_Put(&ghost->mf);
            gDPPipeSync(POLY_XLU_DISP++);
            gSPSegment(POLY_XLU_DISP++, 0x0C, sComboXluSingleCycleDL);
            gDPSetEnvColor(POLY_XLU_DISP++, ball ? 180 : 255, ball ? 200 : 0, ball ? 255 : 0, ghost->alpha);
            gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gSPDisplayList(POLY_XLU_DISP++, ball ? (Gfx*)sComboGoronCurledGhostDL : (Gfx*)sComboGoronPunchFlameDL);
        }
    }
    gSPSegment(POLY_XLU_DISP++, 0x0C, cullDList);
    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}

// MM func_8012669C: the attack's hit quads from the current limb's matrix (tips and bases), with the sword's trail
// off the first pair if asked.
static void Combo_Player_MeleeQuads(PlayState* play, Player* this, Vec3f* tipsSrc, Vec3f* basesSrc, s32 trail) {
    Vec3f tips[3];
    Vec3f bases[3];
    s32 i;

    for (i = 0; i < 3; i++) {
        Matrix_MultVec3f(&tipsSrc[i], &tips[i]);
        Matrix_MultVec3f(&basesSrc[i], &bases[i]);
    }
    if (trail) { // MM's default trail colours (Player_OverrideBlureColors type 0)
        EffectBlureShip_ChangeType(Effect_GetByIndex(this->meleeWeaponEffectIndex), TRAIL_TYPE_KOKIRI_SWORD);
    }
    if (func_80090480(play, NULL, &this->meleeWeaponInfo[0], &tips[0], &bases[0]) && trail &&
        !(this->stateFlags1 & PLAYER_STATE1_SHIELDING) &&
        !CVarGetInteger(CVAR_ENHANCEMENT("DisableLinkSwordTrail"), 0)) {
        EffectBlure_AddVertex(Effect_GetByIndex(this->meleeWeaponEffectIndex), &this->meleeWeaponInfo[0].tip,
                              &this->meleeWeaponInfo[0].base);
    }
    if (this->meleeWeaponState > 0) {
        func_80090480(play, &this->meleeWeaponQuads[0], &this->meleeWeaponInfo[1], &tips[1], &bases[1]);
        func_80090480(play, &this->meleeWeaponQuads[1], &this->meleeWeaponInfo[2], &tips[2], &bases[2]);
    }
}

static void Combo_Player_GoronFistQuads(PlayState* play, Player* this) {
    static Vec3f sTips[3] = { { 0.0f, 750.0f, 750.0f },
                              { 1500.0f, 1500.0f, 1500.0f },
                              { -2500.0f, -2000.0f, -3000.0f } };

    Combo_Player_MeleeQuads(play, this, sTips, D_801260A4, false);
}

// ComboShip (transformation masks): Zora Link's attacks (MM func_80126BD0 and the right shin's post-limb draw).
static s32 Combo_Player_ZoraAttacking(Player* this) {
    return Combo_Transform_IsTransformed(this) && (Combo_Transform_Form() == COMBO_FORM_ZORA) &&
           (this->meleeWeaponAnimation >= PLAYER_MWA_ZORA_PUNCH_LEFT) &&
           (this->meleeWeaponAnimation <= PLAYER_MWA_ZORA_JUMPKICK_FINISH);
}

void* Combo_Player_ZoraJumpKickAnim(s32 end); // z_player.c
void* Combo_Player_ZoraSwimAnim(s32 which);   // z_player.c
int Combo_Player_ZoraFinsOut(Player* this);   // z_player.c

// Zora Link's fins (MM func_80126BD0, D_801C0AB4), drawn on his forearms apart from his skeleton: folded (0.4, 0.6,
// 0.7) unless an animation opens them (MM's keys: getting the guitar out, the jump kick). His first punch hits off the
// left fin, his second off the right (D_801C0A00 / D_801C09DC), his kicks off his right shin (D_801C0A48 /
// D_801C0A24), all with the sword's trail.
static const ALIGN_ASSET(2) char sComboZoraFinDLs[2][64] = {
    "__OTR__@mm:objects/object_link_zora/object_link_zora_DL_00CC38",
    "__OTR__@mm:objects/object_link_zora/object_link_zora_DL_00CDA0",
};

// The swept-back fins of his fast swim (MM D_801C0ABC), on his forearms over the folded ones.
static const ALIGN_ASSET(2) char sComboZoraSwimFinDLs[2][64] = {
    "__OTR__@mm:objects/object_link_zora/object_link_zora_DL_010868",
    "__OTR__@mm:objects/object_link_zora/object_link_zora_DL_010978",
};

// MM func_80126BD0: in the water, each swim fin leaves a trail from its tip and base (D_801C0AC4 / D_801C0ADC, at the
// fin's matrix) while it moves (func_80126440). A frame without the fin breaks its trail.
static void Combo_Player_ZoraSwimFinTrail(PlayState* play, Player* this, s32 fin) {
    static const Vec3f sTips[2] = { { 5400.0f, 1700.0f, 1800.0f }, { 5400.0f, 1700.0f, -1800.0f } };
    static const Vec3f sBases[2] = { { 5250.0f, 570.0f, 2400.0f }, { 5250.0f, 570.0f, -2400.0f } };
    static struct {
        Vec3f tip;
        Vec3f base;
        u32 frame;
        u8 active;
    } sLast[2];
    EffectBlure* trail = (EffectBlure*)Combo_Player_ZoraFinTrail(fin);
    Vec3f tip;
    Vec3f base;

    if ((trail == NULL) || !(this->stateFlags1 & PLAYER_STATE1_IN_WATER)) {
        return;
    }
    Matrix_MultVec3f(&sTips[fin], &tip);
    Matrix_MultVec3f(&sBases[fin], &base);
    if (sLast[fin].active && (sLast[fin].frame + 1 != play->gameplayFrames)) {
        EffectBlure_AddSpace(trail);
        sLast[fin].active = false;
    }
    if (!sLast[fin].active || (tip.x != sLast[fin].tip.x) || (tip.y != sLast[fin].tip.y) ||
        (tip.z != sLast[fin].tip.z) || (base.x != sLast[fin].base.x) || (base.y != sLast[fin].base.y) ||
        (base.z != sLast[fin].base.z)) {
        EffectBlure_AddVertex(trail, &tip, &base);
    }
    sLast[fin].tip = tip;
    sLast[fin].base = base;
    sLast[fin].frame = play->gameplayFrames;
    sLast[fin].active = true;
}

// MM func_80126BD0's second half: the swim fins grow as he rolls into the swim (D_801C05C8), spread with his roll's
// speed
// (|unk_B8A| * 0.00003 + 0.5) and fold away as he slows out of it (D_801C05F0, from where they were).
static void Combo_Player_ZoraSwimFins(PlayState* play, Player* this, s32 fin) {
    static const ComboScaleKey sRollIn[] = { { 0, { 0, 0, 0 } }, { 17, { 50, 50, 50 } } };
    static f32 sLastScale = 0.5f;
    void* anim = this->skelAnime.animation;
    s16 roll;
    s16 rollSpeed;
    Vec3f scale;

    if (anim == Combo_Player_ZoraSwimAnim(0)) {
        Combo_ScaleFromKeys(sRollIn, ARRAY_COUNT(sRollIn), this->skelAnime.curFrame, &scale);
        sLastScale = 0.5f;
    } else if (anim == Combo_Player_ZoraSwimAnim(2)) {
        ComboScaleKey out[3] = { { 0, { 0, 0, 0 } }, { 5, { 0, 0, 0 } }, { 9, { 0, 0, 0 } } };

        out[0].scale.x = out[0].scale.y = out[0].scale.z = out[1].scale.x = out[1].scale.y = out[1].scale.z =
            (s16)(sLastScale * 100.0f);
        Combo_ScaleFromKeys(out, ARRAY_COUNT(out), this->skelAnime.curFrame, &scale);
    } else if (anim == Combo_Player_ZoraSwimAnim(1)) {
        rollSpeed = 0;
        Combo_Player_ZoraSwimRoll(this, &roll, &rollSpeed);
        scale.x = scale.y = scale.z = sLastScale = (ABS(rollSpeed) * 0.00003f) + 0.5f;
    } else {
        return;
    }

    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push();
    Matrix_Scale(scale.x, scale.y, scale.z, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sComboZoraSwimFinDLs[fin]);
    Combo_Player_ZoraSwimFinTrail(play, this, fin);
    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}

static const ALIGN_ASSET(2) char sComboZoraFinGuardDL[] =
    "__OTR__@mm:objects/object_link_zora/object_link_zora_DL_0110A8";

static void Combo_Player_ZoraFins(PlayState* play, Player* this, s32 limbIndex, Gfx** dList) {
    static const ComboScaleKey sGuitarStart[] = {
        { 0, { 100, 100, 100 } }, { 9, { 100, 100, 100 } }, { 10, { 150, 150, 150 } },
        { 12, { 0, 0, 0 } },      { 14, { 0, 0, 0 } },
    }; // MM D_801C0580
    static const ComboScaleKey sJumpKick[] = {
        { 0, { 100, 100, 100 } },
        { 7, { 100, 100, 100 } },
        { 12, { 40, 60, 70 } },
    }; // MM D_801C0820
    static const ComboScaleKey sJumpKickEnd[] = {
        { 0, { 40, 60, 70 } },
        { 7, { 40, 60, 70 } },
        { 12, { 100, 100, 100 } },
    }; // MM D_801C0838
    static Vec3f sFinTips[3] = { { -2500.0f, 1400.0f, 1100.0f },
                                 { -2900.0f, 1000.0f, 1500.0f },
                                 { -2100.0f, 1800.0f, 700.0f } };
    static Vec3f sFinBases[3] = { { 900.0f, 300.0f, 100.0f },
                                  { 1300.0f, 700.0f, -300.0f },
                                  { 500.0f, -100.0f, 500.0f } };
    static Vec3f sKickTips[3] = { { 2000.0f, 0.0f, 0.0f }, { 2800.0f, -800.0f, -800.0f }, { 2800.0f, 800.0f, 800.0f } };
    static Vec3f sKickBases[3] = { { 0.0f, 0.0f, 0.0f }, { -800.0f, 800.0f, 800.0f }, { -800.0f, -800.0f, -800.0f } };
    void* anim = this->skelAnime.animation;
    Vec3f scale;
    s32 fin;

    if (!Combo_Transform_IsTransformed(this) || (Combo_Transform_Form() != COMBO_FORM_ZORA) ||
        (this->actor.scale.y < 0.0f) || (*dList == NULL)) {
        return;
    }
    if (limbIndex == PLAYER_LIMB_R_SHIN) {
        if ((this->meleeWeaponState != 0) && ((this->meleeWeaponAnimation == PLAYER_MWA_ZORA_PUNCH_KICK) ||
                                              (this->meleeWeaponAnimation == PLAYER_MWA_ZORA_JUMPKICK_START) ||
                                              (this->meleeWeaponAnimation == PLAYER_MWA_ZORA_JUMPKICK_FINISH))) {
            Combo_Player_MeleeQuads(play, this, sKickTips, sKickBases, true);
        }
        return;
    }
    if ((limbIndex != PLAYER_LIMB_L_FOREARM) && (limbIndex != PLAYER_LIMB_R_FOREARM)) {
        return;
    }
    if (Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_PLAY)) {
        return; // MM: not while he plays the guitar
    }
    fin = (limbIndex == PLAYER_LIMB_R_FOREARM);
    // Guarding, the right fin is his guard (MM: object_link_zora_DL_0110A8, unscaled).
    if ((fin == 1) && (this->stateFlags1 & PLAYER_STATE1_SHIELDING)) {
        OPEN_DISPS(play->state.gfxCtx);
        gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sComboZoraFinGuardDL);
        CLOSE_DISPS(play->state.gfxCtx);
        return;
    }
    // A thrown fin is off his arm until it's back (MM: the left fin is params 0, the right 1).
    if (this->stateFlags1 & PLAYER_STATE1_BOOMERANG_THROWN) {
        Actor* thrown = this->boomerangActor;

        if ((thrown == NULL) || ((thrown->params & 1) == fin) ||
            ((thrown->child != NULL) && ((thrown->child->params & 1) == fin))) {
            return;
        }
    }

    Combo_Player_ZoraSwimFins(play, this, fin);
    if (anim == Combo_Player_ZoraSwimAnim(1)) {
        return; // MM: swimming, only the swim fins
    }

    if (Combo_Player_IsInstrumentAnim(this, COMBO_INSTRUMENT_ANIM_START)) {
        Combo_ScaleFromKeys(sGuitarStart, ARRAY_COUNT(sGuitarStart), this->skelAnime.curFrame, &scale);
    } else if (anim == Combo_Player_ZoraSwimAnim(0)) { // MM D_801C05A8: folding away as he rolls in
        static const ComboScaleKey sRollIn[] = {
            { 0, { 100, 100, 100 } }, { 6, { 100, 100, 100 } }, { 7, { 0, 0, 0 } }, { 17, { 0, 0, 0 } }
        };

        Combo_ScaleFromKeys(sRollIn, ARRAY_COUNT(sRollIn), this->skelAnime.curFrame, &scale);
    } else if (anim == Combo_Player_ZoraSwimAnim(2)) { // MM D_801C05D8: back as he slows
        static const ComboScaleKey sOut[] = { { 0, { 0, 0, 0 } }, { 5, { 0, 0, 0 } }, { 9, { 100, 100, 100 } } };

        Combo_ScaleFromKeys(sOut, ARRAY_COUNT(sOut), this->skelAnime.curFrame, &scale);
    } else if (anim == Combo_Player_ZoraJumpKickAnim(false)) {
        Combo_ScaleFromKeys(sJumpKick, ARRAY_COUNT(sJumpKick), this->skelAnime.curFrame, &scale);
    } else if (anim == Combo_Player_ZoraJumpKickAnim(true)) {
        Combo_ScaleFromKeys(sJumpKickEnd, ARRAY_COUNT(sJumpKickEnd), this->skelAnime.curFrame, &scale);
    } else if (Combo_Player_ZoraFinsOut(this)) { // readied to throw (MM: PLAYER_IA_ZORA_BOOMERANG)
        scale.x = scale.y = scale.z = 1.0f;
    } else {
        scale.x = 0.4f;
        scale.y = 0.6f;
        scale.z = 0.7f;
    }

    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push();
    Matrix_Scale(scale.x, scale.y, scale.z, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sComboZoraFinDLs[fin]);
    if ((this->meleeWeaponState != 0) &&
        (((this->meleeWeaponAnimation == PLAYER_MWA_ZORA_PUNCH_LEFT) && (fin == 0)) ||
         ((this->meleeWeaponAnimation == PLAYER_MWA_ZORA_PUNCH_COMBO) && (fin == 1)))) {
        Combo_Player_MeleeQuads(play, this, sFinTips, sFinBases, true);
    }
    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}
#endif

void Player_DrawGetItemIceTrap(PlayState* play, Player* this, Vec3f* refPos, s32 drawIdPlusOne, f32 height) {
    OPEN_DISPS(play->state.gfxCtx);

    if (CVarGetInteger(CVAR_GENERAL("LetItSnow"), 0)) {
        Gfx_SetupDL_25Opa(play->state.gfxCtx);

        Matrix_Scale(0.2f, 0.2f, 0.2f, MTXMODE_APPLY);
        gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_MODELVIEW | G_MTX_LOAD);

        gDPSetGrayscaleColor(POLY_OPA_DISP++, 75, 75, 75, 255);
        gSPGrayscale(POLY_OPA_DISP++, true);

        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)gSilverRockDL);

        gSPGrayscale(POLY_OPA_DISP++, false);
    } else {
        if (iceTrapScale < 0.01) {
            iceTrapScale += 0.001f;
        } else if (iceTrapScale < 0.8f) {
            iceTrapScale += 0.2f;
        }

        // Draw the ice only after a bit so it doesn't spoil the fact that it's a trap
        if (iceTrapScale >= 0.01) {
            gSPSegment(POLY_XLU_DISP++, 0x08,
                       Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, 0, (0 - play->gameplayFrames) % 128, 32, 32, 1, 0,
                                          (play->gameplayFrames * -2) % 128, 32, 32, 0, -1, 0, -2));

            Matrix_Translate(0.0f, -40.0f, 0.0f, MTXMODE_APPLY);
            Matrix_Scale(iceTrapScale, iceTrapScale, iceTrapScale, MTXMODE_APPLY);
            gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gDPSetEnvColor(POLY_XLU_DISP++, 0, 50, 100, 255);
            gSPDisplayList(POLY_XLU_DISP++, gEffIceFragment3DL);

            // Reset matrix for the fake item model because we're animating the size of the ice block around it before
            // this.
            Matrix_Translate(refPos->x + (3.3f * Math_SinS(this->actor.shape.rot.y)), refPos->y + height,
                             refPos->z + ((3.3f + (IREG(90) / 10.0f)) * Math_CosS(this->actor.shape.rot.y)),
                             MTXMODE_NEW);
            Matrix_RotateZYX(0, play->gameplayFrames * 1000, 0, MTXMODE_APPLY);
            Matrix_Scale(0.2f, 0.2f, 0.2f, MTXMODE_APPLY);
        }

        // Draw fake item model.
        if (this->getItemEntry.drawFunc != NULL) {
            this->getItemEntry.drawFunc(play, &this->getItemEntry);
        } else {
            GetItem_Draw(play, drawIdPlusOne - 1);
        }
    }

    CLOSE_DISPS(play->state.gfxCtx);
}

void Player_DrawGetItemImpl(PlayState* play, Player* this, Vec3f* refPos, s32 drawIdPlusOne) {
    f32 height = (this->exchangeItemId != EXCH_ITEM_NONE) ? 6.0f : 14.0f;

    OPEN_DISPS(play->state.gfxCtx);

    gSegments[6] = VIRTUAL_TO_PHYSICAL(this->giObjectSegment);

    gSPSegment(POLY_OPA_DISP++, 0x06, this->giObjectSegment);
    gSPSegment(POLY_XLU_DISP++, 0x06, this->giObjectSegment);

    Matrix_Translate(refPos->x + (3.3f * Math_SinS(this->actor.shape.rot.y)), refPos->y + height,
                     refPos->z + ((3.3f + (IREG(90) / 10.0f)) * Math_CosS(this->actor.shape.rot.y)), MTXMODE_NEW);
    Matrix_RotateZYX(0, play->gameplayFrames * 1000, 0, MTXMODE_APPLY);
    Matrix_Scale(0.2f, 0.2f, 0.2f, MTXMODE_APPLY);

    if (this->getItemEntry.modIndex == MOD_RANDOMIZER && this->getItemEntry.getItemId == RG_ICE_TRAP) {
        Player_DrawGetItemIceTrap(play, this, refPos, drawIdPlusOne, height);
    } else if (this->getItemEntry.modIndex == MOD_RANDOMIZER &&
               (this->getItemEntry.getItemId == RG_TRIFORCE_PIECE || this->getItemEntry.getItemId == RG_TRIFORCE)) {
        Randomizer_DrawTriforcePieceGI(play, this->getItemEntry);
    } else if (this->getItemEntry.drawFunc != NULL) {
        this->getItemEntry.drawFunc(play, &this->getItemEntry);
    } else {
        GetItem_Draw(play, drawIdPlusOne - 1);
    }

    CLOSE_DISPS(play->state.gfxCtx);
}

void Player_DrawGetItem(PlayState* play, Player* this) {
    // if (!this->giObjectLoading || !osRecvMesg(&this->giObjectLoadQueue, NULL, OS_MESG_NOBLOCK)) // OTRTODO: Do
    // something about osRecvMesg here...
    {
        this->giObjectLoading = false;
#ifdef COMBO_BUILD
        // ComboShip (transformation masks): Deku Link holds an item up over his head, not between his hands, which sit
        // below it (MM Player_DrawGetItem: his position, 28 units up).
        if (Combo_Transform_IsTransformed(this) && (Combo_Transform_Form() == COMBO_FORM_DEKU) &&
            (this->stateFlags1 & PLAYER_STATE1_GETTING_ITEM)) {
            Vec3f refPos = { this->actor.world.pos.x, this->actor.world.pos.y + 28.0f, this->actor.world.pos.z };

            Player_DrawGetItemImpl(play, this, &refPos, ABS(this->unk_862));
            return;
        }
#endif
        Player_DrawGetItemImpl(play, this, &sGetItemRefPos, ABS(this->unk_862));
    }
}

void func_80090A28(Player* this, Vec3f* vecs) {
    D_8012608C.x = D_80126080.x;

    if (this->unk_845 >= 3) {
        this->unk_845 += 1;
        D_8012608C.x *= 1.0f + ((9 - this->unk_845) * 0.1f);
    }

    D_8012608C.x += 1200.0f;
    D_80126098.x = D_8012608C.x;

    Matrix_MultVec3f(&D_80126080, &vecs[0]);
    Matrix_MultVec3f(&D_8012608C, &vecs[1]);
    Matrix_MultVec3f(&D_80126098, &vecs[2]);
}

void Player_DrawHookshotReticle(PlayState* play, Player* this, f32 hookshotRange) {
    static Vec3f D_801260C8 = { -500.0f, -100.0f, 0.0f };
    CollisionPoly* colPoly;
    s32 bgId;
    Vec3f hookshotStart;
    Vec3f hookshotEnd;
    Vec3f firstHit;
    Vec3f sp68;
    f32 sp64;

    D_801260C8.z = 0.0f;
    Matrix_MultVec3f(&D_801260C8, &hookshotStart);
    D_801260C8.z = hookshotRange;
    Matrix_MultVec3f(&D_801260C8, &hookshotEnd);

    if (BgCheck_AnyLineTest3(&play->colCtx, &hookshotStart, &hookshotEnd, &firstHit, &colPoly, 1, 1, 1, 1, &bgId)) {
        OPEN_DISPS(play->state.gfxCtx);

        OVERLAY_DISP = Gfx_SetupDL(OVERLAY_DISP, 0x07);

        SkinMatrix_Vec3fMtxFMultXYZW(&play->viewProjectionMtxF, &firstHit, &sp68, &sp64);

        const f32 sp60 = (sp64 < 200.0f) ? 0.08f : (sp64 / 200.0f) * 0.08f;

        Matrix_Translate(firstHit.x, firstHit.y, firstHit.z, MTXMODE_NEW);
        Matrix_Scale(sp60, sp60, sp60, MTXMODE_APPLY);

        gSPMatrix(OVERLAY_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        if (GameInteractor_Should(VB_TARGETABLE_HOOKSHOT_RETICLE, true, colPoly, bgId)) {
            gSPSegment(OVERLAY_DISP++, 0x06, play->objectCtx.status[this->actor.objBankIndex].segment);
            gSPDisplayList(OVERLAY_DISP++, gLinkAdultHookshotReticleDL);
        }

        CLOSE_DISPS(play->state.gfxCtx);
    }
}

// Coordinates of the player focus position, in the head limb's own model space.
Vec3f sPlayerFocusOffsetFromHead = { 1100.0f, -700.0f, 0.0f };

f32 sMeleeWeaponLengths[] = {
    0.0f, 4000.0f, 3000.0f, 5500.0f, 0.0f, 2500.0f,
};

f32 sSwordTypes[] = {
    TRAIL_TYPE_REST,           TRAIL_TYPE_MASTER_SWORD, TRAIL_TYPE_KOKIRI_SWORD,
    TRAIL_TYPE_BIGGORON_SWORD, TRAIL_TYPE_REST,         TRAIL_TYPE_HAMMER,
};

Gfx* sBottleDLists[] = { gLinkAdultBottleDL, gLinkChildBottleDL };

Color_RGB8 sBottleColors[] = {
    { 255, 255, 255 }, { 80, 80, 255 },   { 255, 100, 255 }, { 0, 0, 255 }, { 255, 0, 255 },
    { 255, 0, 255 },   { 200, 200, 100 }, { 255, 0, 0 },     { 0, 0, 255 }, { 0, 255, 0 },
    { 255, 255, 255 }, { 255, 255, 255 }, { 80, 80, 255 },
};

Vec3f sLeftHandArrowVec3 = { 398.0f, 1419.0f, 244.0f };

BowStringData sBowStringData[] = {
    { gLinkAdultBowStringDL, { 0.0f, -360.4f, 0.0f } },        // bow
    { gLinkChildSlingshotStringDL, { 606.0f, 236.0f, 0.0f } }, // slingshot
};

Vec3f sRightHandLimbModelShieldQuadVertices[] = {
    { -4500.0f, -3000.0f, -600.0f },
    { 1500.0f, -3000.0f, -600.0f },
    { -4500.0f, 3000.0f, -600.0f },
    { 1500.0f, 3000.0f, -600.0f },
};

Vec3f D_80126184 = { 100.0f, 1500.0f, 0.0f };
Vec3f D_80126190 = { 100.0f, 1640.0f, 0.0f };

Vec3f sSheathLimbModelShieldQuadVertices[] = {
    { -3000.0f, -3000.0f, -900.0f },
    { 3000.0f, -3000.0f, -900.0f },
    { -3000.0f, 3000.0f, -900.0f },
    { 3000.0f, 3000.0f, -900.0f },
};

Vec3f sSheathLimbModelShieldOnBackPos = { 630.0f, 100.0f, -30.0f };
Vec3s sSheathLimbModelShieldOnBackZyxRot = { 0, 0, 0x7FFF };

Vec3f sLeftRightFootLimbModelFootPos[] = {
    { 200.0f, 300.0f, 0.0f },
    { 200.0f, 200.0f, 0.0f },
};

#ifdef COMBO_BUILD
// ComboShip (transformation masks): Deku Link's guard closes leaves over his head as he crouches (MM
// Player_PostLimbDrawGameplay, PLAYER_LIMB_HEAD: object_link_nuts_DL_00A348 scaled by D_801C0410 along pn_gurd).
static void Combo_Player_DrawDekuGuardLeaves(PlayState* play, Player* this) {
    static const ComboScaleKey sKeys[] = {
        { 0, { 0, 0, 0 } },
        { 2, { 80, 110, 80 } },
        { 3, { 100, 100, 100 } },
    };
    static const ALIGN_ASSET(2) char sLeavesDL[] = "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_00A348";
    Vec3f scale;

    Combo_ScaleFromKeys(sKeys, ARRAY_COUNT(sKeys), this->skelAnime.curFrame, &scale);

    OPEN_DISPS(play->state.gfxCtx);

    Matrix_Push();
    Matrix_Scale(scale.x, scale.y, scale.z, MTXMODE_APPLY);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sLeavesDL);
    Matrix_Pop();

    CLOSE_DISPS(play->state.gfxCtx);
}

// ComboShip (transformation masks): Deku Link's hat leaves a trail while he spins (MM Player_PostLimbDrawGameplay,
// PLAYER_LIMB_HAT with PLAYER_STATE3_100000: the sword-trail effect fed with two points along the hat). The trail's
// start is let go when the spin ends, so a later sword swing doesn't join on to it.
static void Combo_Player_DekuSpinTrail(PlayState* play, Player* this, s32 limbIndex) {
    // MM's Matrix_MultVecX(3000) / (2300): points along the hat's X axis.
    static Vec3f sTipOffset = { 3000.0f, 0.0f, 0.0f };
    static Vec3f sBaseOffset = { 2300.0f, 0.0f, 0.0f };
    static s32 sTrailing = false;
    Vec3f tip;
    Vec3f base;

    if (limbIndex != PLAYER_LIMB_HAT) {
        return;
    }
    if (!Combo_Player_IsDekuSpinTrailing(this) || (this->actor.scale.y < 0.0f)) {
        if (sTrailing) {
            sTrailing = false;
            this->meleeWeaponInfo[0].active = false;
        }
        return;
    }
    Matrix_MultVec3f(&sTipOffset, &tip);
    Matrix_MultVec3f(&sBaseOffset, &base);
    if (!sTrailing) {
        sTrailing = true;
        this->meleeWeaponInfo[0].active = false; // start a fresh strip
        // A white trail as MM's (the stick's trail type: white unless recolored in SoH's cosmetics).
        EffectBlureShip_ChangeType(Effect_GetByIndex(this->meleeWeaponEffectIndex), TRAIL_TYPE_STICK);
    }
    if (func_80090480(play, NULL, &this->meleeWeaponInfo[0], &tip, &base)) {
        EffectBlure_AddVertex(Effect_GetByIndex(this->meleeWeaponEffectIndex), &this->meleeWeaponInfo[0].tip,
                              &this->meleeWeaponInfo[0].base);
    }
}
#endif

void Player_PostLimbDrawGameplay(PlayState* play, s32 limbIndex, Gfx** dList, Vec3s* rot, void* thisx) {
    Player* this = (Player*)thisx;

    if (*dList != NULL) {
        Matrix_MultVec3f(&sZeroVec, D_80160000);
    }

#ifdef COMBO_BUILD
    if ((limbIndex == PLAYER_LIMB_HEAD) && (this->actor.scale.y >= 0.0f) && (*dList != NULL) &&
        Combo_Player_IsDekuGuarding(this)) {
        Combo_Player_DrawDekuGuardLeaves(play, this);
    }
    Combo_Player_InstrumentPostDraw(play, this, limbIndex, dList);
    if ((this->actor.scale.y >= 0.0f) && (*dList != NULL) &&
        ((limbIndex == PLAYER_LIMB_L_HAND) || (limbIndex == PLAYER_LIMB_R_HAND))) {
        Combo_Player_DekuPropeller(play, this, (limbIndex == PLAYER_LIMB_L_HAND) ? 0 : 1);
    }
    Combo_Player_ZoraFins(play, this, limbIndex, dList);
#endif

    if (limbIndex == PLAYER_LIMB_L_HAND) {
        MtxF sp14C;
        Actor* hookedActor;

        Math_Vec3f_Copy(&this->leftHandPos, D_80160000);
#ifdef COMBO_BUILD
        if (*dList != NULL) {
            Combo_Player_DrawGoronFlame(play, this, 0);
        }
#endif

        if (this->itemAction == PLAYER_IA_DEKU_STICK) {
            Vec3f sp124[3];

            OPEN_DISPS(play->state.gfxCtx);

            if (this->actor.scale.y >= 0.0f) {
                D_80126080.x = this->unk_85C * 5000.0f;
                func_80090A28(this, sp124);
                if (this->meleeWeaponState != 0) {
                    EffectBlureShip_ChangeType(Effect_GetByIndex(this->meleeWeaponEffectIndex), TRAIL_TYPE_STICK);
                    func_800906D4(play, this, sp124);
                } else {
                    Math_Vec3f_Copy(&this->meleeWeaponInfo[0].tip, &sp124[0]);
                }
            }

            Matrix_Translate(-428.26f, 267.2f, -33.82f, MTXMODE_APPLY);
            Matrix_RotateZYX(-0x8000, 0, 0x4000, MTXMODE_APPLY);
            Matrix_Scale(1.0f, this->unk_85C, 1.0f, MTXMODE_APPLY);

            gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gSPDisplayList(POLY_OPA_DISP++, gLinkChildLinkDekuStickDL);

            CLOSE_DISPS(play->state.gfxCtx);
#ifdef COMBO_BUILD
        } else if ((this->actor.scale.y >= 0.0f) && (this->meleeWeaponState != 0) && Combo_Player_GoronPunching(this)) {
            if (this->meleeWeaponAnimation != PLAYER_MWA_GORON_PUNCH_RIGHT) {
                Combo_Player_GoronFistQuads(play, this);
            }
        } else if ((this->actor.scale.y >= 0.0f) && (this->meleeWeaponState != 0) && Combo_Player_ZoraAttacking(this)) {
            // Zora Link hits off his fins and shin (Combo_Player_ZoraFins), not his hand
        } else if ((this->actor.scale.y >= 0.0f) && (this->meleeWeaponState == 0) &&
                   (this->leftHandType == PLAYER_MODELTYPE_LH_BGS) && Combo_Transform_IsTransformed(this) &&
                   (Combo_Transform_Form() == COMBO_FORM_FIERCE_DEITY)) {
            // Fierce Deity Link's blade is tracked even when he isn't swinging it (MM func_8012669C), for its
            // sparkles while he's locked on: its tip (MM D_801C0994, his sword 5500 long) and base (D_801C0970).
            static Vec3f sTip = { 5500.0f, 400.0f, 0.0f };
            static Vec3f sBase = { 0.0f, 400.0f, 0.0f };

            Matrix_MultVec3f(&sTip, &this->meleeWeaponInfo[0].tip);
            Matrix_MultVec3f(&sBase, &this->meleeWeaponInfo[0].base);
#endif
        } else if ((this->actor.scale.y >= 0.0f) && (this->meleeWeaponState != 0)) {
            Vec3f spE4[3];

            if (Player_HoldsBrokenKnife(this)) {
                D_80126080.x = 1500.0f;
            } else {
                D_80126080.x = sMeleeWeaponLengths[Player_GetMeleeWeaponHeld(this)];
                EffectBlureShip_ChangeType(Effect_GetByIndex(this->meleeWeaponEffectIndex),
                                           sSwordTypes[Player_GetMeleeWeaponHeld(this)]);
            }

            func_80090A28(this, spE4);
            func_800906D4(play, this, spE4);
        } else if ((*dList != NULL) && (this->leftHandType == PLAYER_MODELTYPE_LH_BOTTLE)) {
            Color_RGB8* bottleColor = &sBottleColors[Player_ActionToBottle(this, this->itemAction)];

            OPEN_DISPS(play->state.gfxCtx);

            gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            if (GameInteractor_Should(VB_PLAYER_DRAW_BOTTLE, true, this, play)) {
                gDPSetEnvColor(POLY_XLU_DISP++, bottleColor->r, bottleColor->g, bottleColor->b, 0);
                gSPDisplayList(POLY_XLU_DISP++, sBottleDLists[gSaveContext.linkAge]);
            }

            CLOSE_DISPS(play->state.gfxCtx);
        }

        if (this->actor.scale.y >= 0.0f) {
            if (!Player_HoldsHookshot(this) && ((hookedActor = this->heldActor) != NULL)) {
#ifdef COMBO_BUILD
                if (Combo_Player_HeldDekuBubble(this) != NULL) {
                    // ComboShip: Deku Link's bubble is at his mouth (head limb), not in his hand
                } else
#endif
                    if (this->stateFlags1 & PLAYER_STATE1_READY_TO_FIRE) {
                    Matrix_MultVec3f(&sLeftHandArrowVec3, &hookedActor->world.pos);
                    Matrix_RotateZYX(0x69E8, -0x5708, 0x458E, MTXMODE_APPLY);
                    Matrix_Get(&sp14C);
                    Matrix_MtxFToYXZRotS(&sp14C, &hookedActor->world.rot, 0);
                    hookedActor->shape.rot = hookedActor->world.rot;
                } else if (this->stateFlags1 & PLAYER_STATE1_CARRYING_ACTOR) {
                    Vec3s spB8;

                    Matrix_Get(&sp14C);
                    Matrix_MtxFToYXZRotS(&sp14C, &spB8, 0);

                    if (hookedActor->flags & ACTOR_FLAG_CARRY_X_ROT_INFLUENCE) {
                        hookedActor->world.rot.x = hookedActor->shape.rot.x = spB8.x - this->unk_3BC.x;
                    } else {
                        hookedActor->world.rot.y = hookedActor->shape.rot.y = this->actor.shape.rot.y + this->unk_3BC.y;
                    }
                }
            } else {
                Matrix_Get(&this->mf_9E0);
                Matrix_MtxFToYXZRotS(&this->mf_9E0, &this->unk_3BC, 0);
            }
        }
    } else if (limbIndex == PLAYER_LIMB_R_HAND) {
        Actor* heldActor = this->heldActor;

#ifdef COMBO_BUILD
        if ((this->actor.scale.y >= 0.0f) && (this->meleeWeaponState != 0) && Combo_Player_GoronPunching(this) &&
            (this->meleeWeaponAnimation == PLAYER_MWA_GORON_PUNCH_RIGHT)) {
            Combo_Player_GoronFistQuads(play, this);
        }
        if (*dList != NULL) {
            Combo_Player_DrawGoronFlame(play, this, 1);
        }
#endif
        if (this->rightHandType == PLAYER_MODELTYPE_RH_FF) {
            Matrix_Get(&this->shieldMf);
        } else if ((this->rightHandType == PLAYER_MODELTYPE_RH_BOW_SLINGSHOT) ||
                   (this->rightHandType == PLAYER_MODELTYPE_RH_BOW_SLINGSHOT_2)) {
            s32 stringModelToUse = gSaveContext.linkAge;
            if (CVarGetInteger(CVAR_ENHANCEMENT("BowSlingshotAmmoFix"), 0) ||
                CVarGetInteger(CVAR_ENHANCEMENT("EquipmentAlwaysVisible"), 0)) {
                stringModelToUse = Player_HoldsSlingshot(this);
            }
            BowStringData* stringData = &sBowStringData[stringModelToUse];

            OPEN_DISPS(play->state.gfxCtx);

            Matrix_Push();
            Matrix_Translate(stringData->pos.x, stringData->pos.y, stringData->pos.z, MTXMODE_APPLY);

            if ((this->stateFlags1 & PLAYER_STATE1_READY_TO_FIRE) && (this->unk_860 >= 0) && (this->unk_834 <= 10)) {
                Vec3f sp90;
                f32 distXYZ;

                Matrix_MultVec3f(&sZeroVec, &sp90);
                distXYZ = Math_Vec3f_DistXYZ(D_80160000, &sp90);

                this->unk_858 = distXYZ - 3.0f;
                if (distXYZ < 3.0f) {
                    this->unk_858 = 0.0f;
                } else {
                    this->unk_858 *= 1.6f;
                    if (this->unk_858 > 1.0f) {
                        this->unk_858 = 1.0f;
                    }
                }

                this->unk_85C = -0.5f;
            }

            Matrix_Scale(1.0f, this->unk_858, 1.0f, MTXMODE_APPLY);

            if (!LINK_IS_ADULT) {
                Matrix_RotateZ(this->unk_858 * -0.2f, MTXMODE_APPLY);
            }

            gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gSPDisplayList(POLY_XLU_DISP++, stringData->dList);

            Matrix_Pop();

            CLOSE_DISPS(play->state.gfxCtx);
        } else if ((this->actor.scale.y >= 0.0f) && (this->rightHandType == PLAYER_MODELTYPE_RH_SHIELD)) {
            Matrix_Get(&this->shieldMf);
            Player_UpdateShieldCollider(play, this, &this->shieldQuad, sRightHandLimbModelShieldQuadVertices);
        }

        if (this->actor.scale.y >= 0.0f) {
            if (GameInteractor_Should(VB_DRAW_ADDITIONAL_RETICLES,
                                      (this->heldItemAction == PLAYER_IA_HOOKSHOT) ||
                                          (this->heldItemAction == PLAYER_IA_LONGSHOT),
                                      this)) {
                Matrix_MultVec3f(&D_80126184, &this->unk_3C8);

                if (heldActor != NULL) {
                    MtxF sp44;
                    s32 pad;

                    Matrix_MultVec3f(&D_80126190, &heldActor->world.pos);
                    Matrix_RotateZYX(0, -0x4000, -0x4000, MTXMODE_APPLY);
                    Matrix_Get(&sp44);
                    Matrix_MtxFToYXZRotS(&sp44, &heldActor->world.rot, 0);
                    heldActor->shape.rot = heldActor->world.rot;

                    if (func_8002DD78(this) != 0) {
                        Matrix_Translate(500.0f, 300.0f, 0.0f, MTXMODE_APPLY);
                        Player_DrawHookshotReticle(
                            play, this,
                            ((this->heldItemAction == PLAYER_IA_HOOKSHOT) ? 38600.0f : 77600.0f) *
                                CVarGetFloat(CVAR_CHEAT("HookshotReachMultiplier"), 1.0f));
                    }
                }
            }

            if ((this->unk_862 != 0) || ((func_8002DD6C(this) == 0) && (heldActor != NULL))) {
                if (!(this->stateFlags1 & PLAYER_STATE1_GETTING_ITEM) && (this->unk_862 != 0) &&
                    (this->exchangeItemId != EXCH_ITEM_NONE)) {
                    Math_Vec3f_Copy(&sGetItemRefPos, &this->leftHandPos);
                } else {
                    sGetItemRefPos.x = (this->bodyPartsPos[15].x + this->leftHandPos.x) * 0.5f;
                    sGetItemRefPos.y = (this->bodyPartsPos[15].y + this->leftHandPos.y) * 0.5f;
                    sGetItemRefPos.z = (this->bodyPartsPos[15].z + this->leftHandPos.z) * 0.5f;
                }

                if (this->unk_862 == 0) {
                    Math_Vec3f_Copy(&heldActor->world.pos, &sGetItemRefPos);
                }
            }
        }
    } else if (this->actor.scale.y >= 0.0f) {
        if (limbIndex == PLAYER_LIMB_SHEATH) {
            if ((this->rightHandType != PLAYER_MODELTYPE_RH_SHIELD) &&
                (this->rightHandType != PLAYER_MODELTYPE_RH_FF)) {
                if (Player_IsChildWithHylianShield(this)) {
                    Player_UpdateShieldCollider(play, this, &this->shieldQuad, sSheathLimbModelShieldQuadVertices);
                }

                Matrix_TranslateRotateZYX(&sSheathLimbModelShieldOnBackPos, &sSheathLimbModelShieldOnBackZyxRot);
                Matrix_Get(&this->shieldMf);
            }
        } else if (limbIndex == PLAYER_LIMB_HEAD) {
            Matrix_MultVec3f(&sPlayerFocusOffsetFromHead, &this->actor.focus.pos);
#ifdef COMBO_BUILD
            // ComboShip (transformation masks): Deku Link holds his bubble at his mouth (MM
            // Player_PostLimbDrawGameplay, PLAYER_LIMB_HEAD, D_801C0EA0).
            EnArrow* comboBubble = Combo_Player_HeldDekuBubble(this);
            if (comboBubble != NULL) {
                static Vec3f sComboBubbleMouthPos = { 1300.0f, -400.0f, 0.0f };
                MtxF comboMf;

                Matrix_Push();
                Matrix_MultVec3f(&sComboBubbleMouthPos, &comboBubble->actor.world.pos);
                Matrix_RotateZYX(0, 0x4000, 0, MTXMODE_APPLY);
                Matrix_Get(&comboMf);
                Matrix_MtxFToYXZRotS(&comboMf, &comboBubble->actor.world.rot, 0);
                comboBubble->actor.shape.rot = comboBubble->actor.world.rot;
                Matrix_Pop();
            }
#endif
        } else {
            Vec3f* vec = &sLeftRightFootLimbModelFootPos[(gSaveContext.linkAge)];

            Actor_SetFeetPos(&this->actor, limbIndex, PLAYER_LIMB_L_FOOT, vec, PLAYER_LIMB_R_FOOT, vec);
        }
    }
#ifdef COMBO_BUILD
    Combo_Player_DekuSpinTrail(play, this, limbIndex);
    if (sComboHeadPushed) {
        Matrix_Pop();
        sComboHeadPushed = false;
    }
#endif
}

u32 func_80091738(PlayState* play, u8* segment, SkelAnime* skelAnime) {
    s16 linkObjectId = gLinkObjectIds[gSaveContext.linkAge];
    size_t size;
    void* ptr;

    size = gObjectTable[OBJECT_GAMEPLAY_KEEP].vromEnd - gObjectTable[OBJECT_GAMEPLAY_KEEP].vromStart;
    ptr = segment + 0x3800;
    DmaMgr_SendRequest1(ptr, gObjectTable[OBJECT_GAMEPLAY_KEEP].vromStart, size, __FILE__, __LINE__);

    size = gObjectTable[linkObjectId].vromEnd - gObjectTable[linkObjectId].vromStart;
    ptr = segment + 0x8800;
    DmaMgr_SendRequest1(ptr, gObjectTable[linkObjectId].vromStart, size, __FILE__, __LINE__);

    ptr = (void*)ALIGN16((intptr_t)ptr + size);

    gSegments[4] = VIRTUAL_TO_PHYSICAL(segment + 0x3800);
    gSegments[6] = VIRTUAL_TO_PHYSICAL(segment + 0x8800);

    SkelAnime_InitLink(play, skelAnime, gPlayerSkelHeaders[gSaveContext.linkAge], &gPlayerAnim_link_normal_wait, 9, ptr,
                       ptr, PLAYER_LIMB_MAX);

    return size + 0x8800 + 0x90;
}

u8 sPauseModelGroupBySword[] = {
    PLAYER_MODELGROUP_SWORD_AND_SHIELD, // PLAYER_SWORD_KOKIRI
    PLAYER_MODELGROUP_SWORD_AND_SHIELD, // PLAYER_SWORD_MASTER
    PLAYER_MODELGROUP_BGS,              // PLAYER_SWORD_BIGGORON
};

s32 Player_OverrideLimbDrawPause(PlayState* play, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot, void* arg) {
    u8* playerSwordAndShield = arg;
    // SOH: Ensure positive value from playerSwordAndShield[] to avoid OOB array access.
    //      This can occur in the case where playerSwordAndShield[0] is PLAYER_SWORD_NONE
    u8 modelGroup =
        sPauseModelGroupBySword[playerSwordAndShield[0] > 0 ? playerSwordAndShield[0] - PLAYER_SWORD_KOKIRI : 0];
    s32 type;
    s32 dListOffset = 0;
    Gfx** dLists;
    size_t ptrSize = sizeof(uint32_t);

    if ((modelGroup == PLAYER_MODELGROUP_SWORD_AND_SHIELD) && !LINK_IS_ADULT &&
        (playerSwordAndShield[1] == PLAYER_SHIELD_HYLIAN)) {
        modelGroup = PLAYER_MODELGROUP_CHILD_HYLIAN_SHIELD;
    }

    if (limbIndex == PLAYER_LIMB_L_HAND) {
        type = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_LEFT_HAND];
        sLeftHandType = type;

        // SOH: Handle unexpected swordless case. Previously OOB array access is avoided, but we want the
        //      hand model-type to be set to open (otherwise it is set to holding sword model-type)
        if (playerSwordAndShield[0] == PLAYER_SWORD_NONE) {
            type = PLAYER_MODELTYPE_LH_OPEN;
        }

        if ((type == PLAYER_MODELTYPE_LH_BGS) && (gSaveContext.swordHealth <= 0.0f)) {
            dListOffset = 4;
        }
    } else if (limbIndex == PLAYER_LIMB_R_HAND) {
        type = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_RIGHT_HAND];
        sRightHandType = type;
        if (type == PLAYER_MODELTYPE_RH_SHIELD) {
            dListOffset = playerSwordAndShield[1] * ptrSize;
        }
    } else if (limbIndex == PLAYER_LIMB_SHEATH) {
        type = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_SHEATH];
        if ((type == PLAYER_MODELTYPE_SHEATH_18) || (type == PLAYER_MODELTYPE_SHEATH_19)) {
            dListOffset = playerSwordAndShield[1] * ptrSize;
        }
    } else if (limbIndex == PLAYER_LIMB_WAIST) {
        type = gPlayerModelTypes[modelGroup][PLAYER_MODELGROUPENTRY_WAIST];

        if (Player_IsCustomLinkModel()) {
            return 0;
        }
    } else {
        return 0;
    }

    dLists = &sPlayerDListGroups[type][gSaveContext.linkAge];
    *dList = dLists[dListOffset];

    GameInteractor_Should(VB_PLAYER_OVERRIDE_LIMB_DRAW_PAUSE, true, limbIndex, dList, GET_PLAYER(play), play);

    return 0;
}

#include <overlays/actors/ovl_Demo_Effect/z_demo_effect.h>
void DemoEffect_DrawTriforceSpot(Actor* thisx, PlayState* play);

void Pause_DrawTriforceSpot(PlayState* play, s32 showLightColumn) {
    static DemoEffect triforce;
    static s16 rotation = 0;

    triforce.triforceSpot.crystalLightOpacity = 244;
    triforce.triforceSpot.triforceSpotOpacity = 249;
    triforce.triforceSpot.lightColumnOpacity = showLightColumn ? 244 : 0;
    triforce.triforceSpot.rotation = rotation;

    DemoEffect_DrawTriforceSpot(&triforce, play);

    rotation += 0x03E8;
}

void Player_DrawPauseImpl(PlayState* play, void* gameplayKeep, void* linkObject, SkelAnime* skelAnime, Vec3f* pos,
                          Vec3s* rot, f32 scale, s32 sword, s32 tunic, s32 shield, s32 boots, s32 width, s32 height,
                          Vec3f* eye, Vec3f* at, f32 fovy, void* colorFrameBuffer, void* depthFrameBuffer) {
    // Note: the viewport x and y values are overwritten below, before usage
    static Vp viewport = { (PAUSE_EQUIP_PLAYER_WIDTH / 2) << 2, (PAUSE_EQUIP_PLAYER_HEIGHT / 2) << 2, G_MAXZ / 2, 0,
                           (PAUSE_EQUIP_PLAYER_WIDTH / 2) << 2, (PAUSE_EQUIP_PLAYER_HEIGHT / 2) << 2, G_MAXZ / 2, 0 };
    static Lights1 lights1 = gdSPDefLights1(80, 80, 80, 255, 255, 255, 84, 84, -84);
    static Vec3f lightDir = { 89.8f, 0.0f, 89.8f };
    u8 playerSwordAndShield[2];
    Gfx* opaRef;
    Gfx* xluRef;
    u16 perspNorm;
    Mtx* perspMtx = Graph_Alloc(play->state.gfxCtx, sizeof(Mtx));
    Mtx* lookAtMtx = Graph_Alloc(play->state.gfxCtx, sizeof(Mtx));

    u8 mirrorWorldActive = CVarGetInteger(CVAR_ENHANCEMENT("MirroredWorld"), 0);

    OPEN_DISPS(play->state.gfxCtx);

    opaRef = POLY_OPA_DISP;
    POLY_OPA_DISP++;

    xluRef = POLY_XLU_DISP;
    POLY_XLU_DISP++;

    gSPDisplayList(WORK_DISP++, POLY_OPA_DISP);
    gSPDisplayList(WORK_DISP++, POLY_XLU_DISP);

    if (mirrorWorldActive) {
        gSPSetExtraGeometryMode(POLY_OPA_DISP++, G_EX_INVERT_CULLING);
        gSPSetExtraGeometryMode(POLY_XLU_DISP++, G_EX_INVERT_CULLING);
    }

    gSPSegment(POLY_OPA_DISP++, 0x00, NULL);

    gDPPipeSync(POLY_OPA_DISP++);

    gSPLoadGeometryMode(POLY_OPA_DISP++, 0);
    gSPTexture(POLY_OPA_DISP++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_SHADE, G_CC_SHADE);
    gDPSetOtherMode(POLY_OPA_DISP++,
                    G_AD_DISABLE | G_CD_MAGICSQ | G_CK_NONE | G_TC_FILT | G_TF_BILERP | G_TT_NONE | G_TL_TILE |
                        G_TD_CLAMP | G_TP_PERSP | G_CYC_FILL | G_PM_NPRIMITIVE,
                    G_AC_NONE | G_ZS_PIXEL | G_RM_NOOP | G_RM_NOOP2);

    // Also matches if some of the previous graphics commands are moved inside this block too. Possible macro?
    if (1) {
        s32 pad[2];

        gSPLoadGeometryMode(POLY_OPA_DISP++, G_ZBUFFER | G_SHADE | G_CULL_BACK | G_LIGHTING | G_SHADING_SMOOTH);
    }

    gDPSetScissor(POLY_OPA_DISP++, G_SC_NON_INTERLACE, 0, 0, width, height);
    gSPClipRatio(POLY_OPA_DISP++, FRUSTRATIO_1);

    gDPSetColorImage(POLY_OPA_DISP++, G_IM_FMT_RGBA, G_IM_SIZ_16b, width, depthFrameBuffer);
    gDPSetCycleType(POLY_OPA_DISP++, G_CYC_FILL);
    gDPSetRenderMode(POLY_OPA_DISP++, G_RM_NOOP, G_RM_NOOP2);
    gDPSetFillColor(POLY_OPA_DISP++, (GPACK_ZDZ(G_MAXFBZ, 0) << 16) | GPACK_ZDZ(G_MAXFBZ, 0));
    gDPFillRectangle(POLY_OPA_DISP++, 0, 0, width - 1, height - 1);

    gDPPipeSync(POLY_OPA_DISP++);

    gDPSetColorImage(POLY_OPA_DISP++, G_IM_FMT_RGBA, G_IM_SIZ_16b, width, colorFrameBuffer);
    gDPSetCycleType(POLY_OPA_DISP++, G_CYC_FILL);
    gDPSetRenderMode(POLY_OPA_DISP++, G_RM_NOOP, G_RM_NOOP2);
    gDPSetFillColor(POLY_OPA_DISP++, (GPACK_RGBA5551(0, 0, 0, 1) << 16) | GPACK_RGBA5551(0, 0, 0, 1));
    gDPFillRectangle(POLY_OPA_DISP++, 0, 0, width - 1, height - 1);

    gDPPipeSync(POLY_OPA_DISP++);

    gDPSetDepthImage(POLY_OPA_DISP++, depthFrameBuffer);

    viewport.vp.vscale[0] = viewport.vp.vtrans[0] = width * ((1 << 2) / 2);
    viewport.vp.vscale[1] = viewport.vp.vtrans[1] = height * ((1 << 2) / 2);
    gSPViewport(POLY_OPA_DISP++, &viewport);

    guPerspective(perspMtx, &perspNorm, fovy, (f32)width / (f32)height, 10.0f, 4000.0f, 1.0f);

    gSPPerspNormalize(POLY_OPA_DISP++, perspNorm);
    gSPMatrix(POLY_OPA_DISP++, perspMtx, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);

    guLookAt(lookAtMtx, eye->x, eye->y, eye->z, at->x, at->y, at->z, 0.0f, 1.0f, 0.0f);

    gSPMatrix(POLY_OPA_DISP++, lookAtMtx, G_MTX_NOPUSH | G_MTX_MUL | G_MTX_PROJECTION);

    playerSwordAndShield[0] = sword;
    playerSwordAndShield[1] = shield;

    Matrix_SetTranslateRotateYXZ(
        pos->x - ((CVarGetInteger(CVAR_ENHANCEMENT("PauseMenuAnimatedLink"), 0) && LINK_AGE_IN_YEARS == YEARS_ADULT)
                      ? 25
                      : 0),
        pos->y - (CVarGetInteger(CVAR_GENERAL("PauseMenuAnimatedLinkTriforce"), 0) ? 16 : 0), pos->z, rot);
    Matrix_Scale(scale * (mirrorWorldActive ? -1 : 1), scale, scale, MTXMODE_APPLY);

    gSPSegment(POLY_OPA_DISP++, 0x04, gameplayKeep);
    gSPSegment(POLY_OPA_DISP++, 0x06, linkObject);

    gSPSetLights1(POLY_OPA_DISP++, lights1);

    func_80093C80(play);

    POLY_OPA_DISP = Gfx_SetFog2(POLY_OPA_DISP++, 0, 0, 0, 0, 997, 1000);

    func_8002EABC(pos, &play->view.eye, &lightDir, play->state.gfxCtx);

    gSPSegment(POLY_OPA_DISP++, 0x0C, gCullBackDList);

    Player_DrawImpl(play, skelAnime->skeleton, skelAnime->jointTable, skelAnime->dListCount, 0, tunic, boots, 0,
                    Player_OverrideLimbDrawPause, NULL, &playerSwordAndShield);

    if (CVarGetInteger(CVAR_GENERAL("PauseMenuAnimatedLinkTriforce"), 0)) {
        Matrix_SetTranslateRotateYXZ(pos->x - (LINK_AGE_IN_YEARS == YEARS_ADULT ? 25 : 0),
                                     pos->y + 280 + (LINK_AGE_IN_YEARS == YEARS_ADULT ? 48 : 0), pos->z, rot);
        Matrix_Scale(scale * (mirrorWorldActive ? -1 : 1), scale * 1, scale * 1, MTXMODE_APPLY);

        Pause_DrawTriforceSpot(play, 1);
    }

    if (mirrorWorldActive) {
        gSPClearExtraGeometryMode(POLY_OPA_DISP++, G_EX_INVERT_CULLING);
        gSPClearExtraGeometryMode(POLY_XLU_DISP++, G_EX_INVERT_CULLING);
    }

    gSPEndDisplayList(POLY_OPA_DISP++);
    gSPEndDisplayList(POLY_XLU_DISP++);

    gSPBranchList(opaRef, POLY_OPA_DISP);
    gSPBranchList(xluRef, POLY_XLU_DISP);

    CLOSE_DISPS(play->state.gfxCtx);
}

void Player_DrawPause(PlayState* play, u8* segment, SkelAnime* skelAnime, Vec3f* pos, Vec3s* rot, f32 scale, s32 sword,
                      s32 tunic, s32 shield, s32 boots) {
    Input* p1Input = &play->state.input[0];
    Vec3f eye = { 0.0f, 0.0f, -400.0f };
    Vec3f at = { 0.0f, 0.0f, 0.0f };
    Vec3s* destTable;
    Vec3s* srcTable;
    s32 i;
    bool canswitchrnd = false;

    gSegments[4] = VIRTUAL_TO_PHYSICAL(segment + 0x3800);
    gSegments[6] = VIRTUAL_TO_PHYSICAL(segment + 0x8800);

    uintptr_t* PauseMenuAnimSet[4] = { // IDLE                       // Two Handed                       // No shield //
                                       // Kid Hylian Shield
                                       gPlayerAnim_link_normal_wait, gPlayerAnim_link_fighter_wait_long,
                                       gPlayerAnim_link_normal_wait_free, gPlayerAnim_link_normal_wait_free
    };

    if (CVarGetInteger(CVAR_ENHANCEMENT("PauseMenuAnimatedLink"), 0) ||
        CVarGetInteger(CVAR_GENERAL("PauseMenuAnimatedLinkTriforce"), 0)) {
        uintptr_t anim = 0; // Initialise anim

        s16 EquipedStance;
        if (CUR_EQUIP_VALUE(EQUIP_TYPE_SWORD) >= EQUIP_VALUE_SWORD_BIGGORON) {
            EquipedStance = 1;
        } else if (CUR_EQUIP_VALUE(EQUIP_TYPE_SHIELD) == EQUIP_VALUE_SWORD_NONE) {
            EquipedStance = 2;
        } else if (CUR_EQUIP_VALUE(EQUIP_TYPE_SHIELD) == EQUIP_VALUE_SWORD_MASTER && LINK_AGE_IN_YEARS == YEARS_CHILD) {
            EquipedStance = 3;
        } else {
            // Link is idle so revert to 0
            EquipedStance = 0;
        }

        if (!CVarGetInteger(CVAR_GENERAL("PauseMenuAnimatedLinkTriforce"), 0)) {
            anim = PauseMenuAnimSet[EquipedStance];
        } else {
            anim = gPlayerAnim_link_magic_kaze2;
            sword = 0;
            shield = 0;
        }

        if (skelAnime->animation != anim) {
            LinkAnimation_Change(play, skelAnime, anim, 1.0f, 0.0f, Animation_GetLastFrame(anim), ANIMMODE_LOOP, -6.0f);
        }

        LinkAnimation_Update(play, skelAnime);

        if (!LINK_IS_ADULT) {
            // Link is placed too far up by default when animating
            at.y += 60;
        }
    } else {

        if (!LINK_IS_ADULT) {
            if (shield == PLAYER_SHIELD_DEKU) {
                srcTable = gLinkPauseChildDekuShieldJointTable;
            } else {
                srcTable = gLinkPauseChildJointTable;
            }
        } else {
            if (sword == PLAYER_SWORD_BIGGORON) {
                srcTable = gLinkPauseAdultBgsJointTable;
            } else if (shield != PLAYER_SHIELD_NONE) {
                srcTable = gLinkPauseAdultShieldJointTable;
            } else {
                srcTable = gLinkPauseAdultJointTable;
            }
        }

        srcTable = ResourceMgr_LoadArrayByNameAsVec3s(srcTable);
        Vec3s* ogSrcTable = srcTable;
        destTable = skelAnime->jointTable;
        for (i = 0; i < skelAnime->limbCount; i++) {
            *destTable++ = *srcTable++;
        }
        free(ogSrcTable);
    }

    Player_DrawPauseImpl(play, segment + 0x3800, segment + 0x8800, skelAnime, pos, rot, scale, sword, tunic, shield,
                         boots, PAUSE_EQUIP_PLAYER_WIDTH, PAUSE_EQUIP_PLAYER_HEIGHT, &eye, &at, 60.0f,
                         play->state.gfxCtx->curFrameBuffer,
                         play->state.gfxCtx->curFrameBuffer + (PAUSE_EQUIP_PLAYER_WIDTH * PAUSE_EQUIP_PLAYER_HEIGHT));
}
