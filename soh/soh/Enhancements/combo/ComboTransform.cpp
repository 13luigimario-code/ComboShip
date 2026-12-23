// ComboShip (transformation masks in OOT, stage 1): Majora's Mask's Deku, Goron, Zora and Fierce Deity Link as Ocarina
// of Time's player, at either age. This stage is the change itself: the form's skeleton, model and body measurements,
// and what a transformed Link can't do. Each form's own moves come in later stages; until the masks are items, the
// developer CVar gCombo.Dev.OotForm (0 human, 1 Deku, 2 Goron, 3 Zora, 4 Fierce Deity) picks the form.
//
// The same approach as MM's adult Link (mm/2s2h/Rando/MiscBehavior/AdultLink.cpp), the other way round:
// - Skeleton: MM's own form skeleton (object_link_nuts / _goron / _zora / _boy), loaded from MM's archive through an
//   "__OTR__@mm:" routed path (ResourceMgr_LoadSkeletonByName). MM's player skeletons have OOT's 21 limbs in OOT's
//   order, and MM animates every form with OOT's (shared) Link animations, so OOT's animations drive them as they are.
// - Model: every limb drawn with the form's own MM display list, routed the same way (the skeleton's own limb lists
//   point into MM's archive, whose textures OOT's ResourceManager can't resolve). Goron and Zora faces are textures
//   (segments 0x08 / 0x09), MM's.
// - Body: MM's sizes for the form (sPlayerAgeProperties, MM z_player.c) over the age's own OOT entry, which keeps OOT's
//   animations and sounds. The root motion is scaled by the form as MM does (Fierce Deity not at all), and Fierce
//   Deity is 1.5x bigger, as in MM (Player_SetBootData).
// - Limits: a transformed Link uses only the ocarina and bottles, as in MM; his sword stays sheathed.
#ifdef COMBO_BUILD
#include "ComboTransform.h"
#include "ComboMmSfx.h"
#include "soh/ShipInit.hpp"
#include "soh/OTRGlobals.h"
#include "soh/Enhancements/randomizer/randomizer.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <cstdio>
#include <cstring>

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
SkeletonHeader* ResourceMgr_LoadSkeletonByName(const char* path, SkelAnime* skelAnime);
void Player_ComboRebuildModel(Player* player, PlayState* play); // z_player.c
}

namespace {

constexpr const char* kFormCVar = "gCombo.Dev.OotForm";

int sForm = COMBO_FORM_HUMAN;

struct FormDef {
    const char* object; // MM object holding the form's skeleton and model
    const char* prefix; // its symbols' prefix
    float scale;        // the actor's scale (MM Player_SetBootData)
    bool openHands;     // Goron and Zora have open and closed hands; Deku and Fierce Deity one of each
    bool collarSheath;  // a collar and a sheath limb (all but Fierce Deity)
};

const FormDef kForms[COMBO_FORM_MAX] = {
    {},
    { "object_link_nuts", "gLinkDeku", 0.01f, false, true },
    { "object_link_goron", "gLinkGoron", 0.01f, true, true },
    { "object_link_zora", "gLinkZora", 0.01f, true, true },
    { "object_link_boy", "gLinkFierceDeity", 0.015f, false, false },
};

// MM's sPlayerAgeProperties (z_player.c) for each form: the 17 sizes and the 13 vectors up to voiceSfxIdOffset, which
// share OOT's layout (MM's unk_7A[4] is OOT's unk_7A[2] + unk_86[2]).
struct FormSizes {
    f32 f[17];
    s16 v[39];
};
const FormSizes kSizes[COMBO_FORM_MAX] = {
    {},
    // Deku
    { { 35.0f, 50.0f, 0.3f, 71.0f, 50.0f, 49.0f, 39.0f, 27.0f, 19.0f, 8.0f, 13.6f, 24.0f, 24.0f, 70.0f, 14.0f, 12.0f,
        55.0f },
      { -0x18,  0xDED, 0x36C,  -0x18,  0xD92, 0x35E,  -0x18,  0x1371, 0x3A9,  8,      0x1256, 0x17C,  9,
        0x17EA, 0x167, -0x18,  0x1371, 0x3A9, -0x18,  0x195F, 0x3A9,  9,      0x17EA, 0x167,  9,      0x1E0D,
        0x17C,  8,     0x1256, 0x17C,  9,     0x17EA, 0x167,  -0x638, 0x1256, 0x17C,  -0x637, 0x17EA, 0x167 } },
    // Goron
    { { 70.0f, 90.0f, 0.74f, 111.0f, 70.0f, 79.4f, 59.0f, 41.0f, 19.0f, 36.0f, 50.0f, 56.0f, 68.0f, 70.0f, 19.5f, 18.2f,
        80.0f },
      { 0x17,   0xF3B, 0xDF,   0x18,   0xF3B, 0xDF,   0x17,   0x14CF, 0xDF,   0x18,   0xF3B,  0xDF,   0x17,
        0x14CF, 0xDF,  0x17,   0x14CF, 0xDF,  0x18,   0x1AF2, 0xDF,   0x17,   0x14CF, 0xDF,   0x18,   0x1AF2,
        0xDF,   8,     0x1256, 0x17C,  9,     0x17EA, 0x167,  -0x638, 0x1256, 0x17C,  -0x637, 0x17EA, 0x167 } },
    // Zora
    { { 56.0f, 90.0f, 1.0f, 111.0f, 70.0f, 79.4f, 59.0f, 41.0f, 19.0f, 36.0f, 50.0f, 56.0f, 68.0f, 70.0f, 18.0f, 23.0f,
        70.0f },
      { 0x17,   0x1323, -0x6D,  0x17,   0x1323, -0x58,  0x17,   0x18B7, -0x6D,  0x17,   0x1323, -0x58,  0x17,
        0x18B7, -0x6D,  0x17,   0x18B7, -0x6D,  0x18,   0x1EDA, -0x58,  0x17,   0x18B7, -0x6D,  0x18,   0x1EDA,
        -0x58,  8,      0x1256, 0x17C,  9,      0x17EA, 0x167,  -0x638, 0x1256, 0x17C,  -0x637, 0x17EA, 0x167 } },
    // Fierce Deity
    { { 84.0f, 90.0f, 1.5f, 166.5f, 105.0f, 119.100006f, 88.5f, 61.5f, 28.5f, 54.0f, 75.0f, 84.0f, 102.0f, 70.0f, 27.0f,
        24.75f, 105.0f },
      { 9,      0x123F, 0x167,  8,      0x1256, 0x17C,  9,      0x17EA, 0x167,  8,      0x1256, 0x17C,  9,
        0x17EA, 0x167,  9,      0x17EA, 0x167,  9,      0x1E0D, 0x17C,  9,      0x17EA, 0x167,  9,      0x1E0D,
        0x17C,  8,      0x1256, 0x17C,  9,      0x17EA, 0x167,  -0x638, 0x1256, 0x17C,  -0x637, 0x17EA, 0x167 } },
};

PlayerAgeProperties sFormProperties;

// Resource paths sit at even addresses: an odd pointer reads as a segmented address.
struct alignas(2) Path {
    char s[112];
    const char* get() const {
        return s[0] != '\0' ? s : nullptr;
    }
};

Path sSkeleton[COMBO_FORM_MAX];
Path sLimb[COMBO_FORM_MAX][PLAYER_LIMB_MAX];
Path sHandClosed[COMBO_FORM_MAX][2]; // [0] left, [1] right; Goron and Zora only
Path sFierceDeitySwordHand;          // his left hand holding his sword (MM gPlayerLeftHandTwoHandSwordDLs)
Path sEyes[COMBO_FORM_MAX][8];
Path sMouth[COMBO_FORM_MAX][4];

void SetPath(Path& p, int form, const char* name) {
    snprintf(p.s, sizeof(p.s), "__OTR__@mm:objects/%s/%s%s", kForms[form].object, kForms[form].prefix, name);
}

void BuildPaths() {
    static bool sBuilt = false;
    if (sBuilt) {
        return;
    }
    sBuilt = true;
    for (int form = COMBO_FORM_DEKU; form < COMBO_FORM_MAX; form++) {
        const FormDef& def = kForms[form];
        SetPath(sSkeleton[form], form, "Skel");
        Path* limb = sLimb[form];
        SetPath(limb[PLAYER_LIMB_WAIST], form, "WaistDL");
        SetPath(limb[PLAYER_LIMB_R_THIGH], form, "RightThighDL");
        SetPath(limb[PLAYER_LIMB_R_SHIN], form, "RightShinDL");
        SetPath(limb[PLAYER_LIMB_R_FOOT], form, "RightFootDL");
        SetPath(limb[PLAYER_LIMB_L_THIGH], form, "LeftThighDL");
        SetPath(limb[PLAYER_LIMB_L_SHIN], form, "LeftShinDL");
        SetPath(limb[PLAYER_LIMB_L_FOOT], form, "LeftFootDL");
        SetPath(limb[PLAYER_LIMB_HEAD], form, "HeadDL");
        SetPath(limb[PLAYER_LIMB_HAT], form, "HatDL");
        SetPath(limb[PLAYER_LIMB_L_SHOULDER], form, "LeftShoulderDL");
        SetPath(limb[PLAYER_LIMB_L_FOREARM], form, "LeftForearmDL");
        SetPath(limb[PLAYER_LIMB_R_SHOULDER], form, "RightShoulderDL");
        SetPath(limb[PLAYER_LIMB_R_FOREARM], form, "RightForearmDL");
        SetPath(limb[PLAYER_LIMB_TORSO], form, "TorsoDL");
        if (def.collarSheath) {
            SetPath(limb[PLAYER_LIMB_COLLAR], form, "CollarDL");
            SetPath(limb[PLAYER_LIMB_SHEATH], form, "SheathDL");
        }
        if (def.openHands) {
            SetPath(limb[PLAYER_LIMB_L_HAND], form, "LeftHandOpenDL");
            SetPath(limb[PLAYER_LIMB_R_HAND], form, "RightHandOpenDL");
            SetPath(sHandClosed[form][0], form, "LeftHandClosedDL");
            SetPath(sHandClosed[form][1], form, "RightHandClosedDL");
        } else {
            SetPath(limb[PLAYER_LIMB_L_HAND], form, "LeftHandDL");
            SetPath(limb[PLAYER_LIMB_R_HAND], form, "RightHandDL");
        }
    }
    SetPath(sFierceDeitySwordHand, COMBO_FORM_FIERCE_DEITY, "LeftHandHoldingSwordDL");
    // MM's sPlayerEyesTextures / sPlayerMouthTextures: Goron and Zora faces are textures, Deku and Fierce Deity's are
    // in their head models. Goron has four eyes; MM shows the surprised one for wincing.
    static const char* kGoronEyes[8] = { "EyesOpenTex", "EyesHalfTex", "EyesClosedTex", "EyesSurprisedTex",
                                         "EyesOpenTex", "EyesOpenTex", "EyesOpenTex",   "EyesSurprisedTex" };
    static const char* kZoraEyes[8] = { "EyesOpenTex", "EyesHalfTex", "EyesClosedTex", "EyesRightTex",
                                        "EyesLeftTex", "EyesUpTex",   "EyesDownTex",   "EyesWincingTex" };
    static const char* kZoraMouth[4] = { "MouthClosedTex", "MouthHalfTex", "MouthOpenTex", "MouthSmileTex" };
    for (int i = 0; i < 8; i++) {
        SetPath(sEyes[COMBO_FORM_GORON][i], COMBO_FORM_GORON, kGoronEyes[i]);
        SetPath(sEyes[COMBO_FORM_ZORA][i], COMBO_FORM_ZORA, kZoraEyes[i]);
    }
    for (int i = 0; i < 4; i++) {
        SetPath(sMouth[COMBO_FORM_ZORA][i], COMBO_FORM_ZORA, kZoraMouth[i]);
    }
}

bool IsRealPlayer(Player* player) {
    return (player != nullptr) && (gPlayState != nullptr) && (&player->actor == (Actor*)GET_PLAYER(gPlayState));
}

// MM's archive serves the form's skeleton (MM isn't loaded on some setups: then Link stays human).
bool FormAvailable(int form) {
    if (form == COMBO_FORM_HUMAN) {
        return true;
    }
    BuildPaths();
    return ResourceMgr_LoadSkeletonByName(sSkeleton[form].get(), nullptr) != nullptr;
}

bool IsTransformMask(s32 item) {
    return (item >= ITEM_COMBO_MASK_DEKU) && (item <= ITEM_COMBO_MASK_FIERCE_DEITY);
}

// What a transformed Link can use: the ocarina, bottles and the transformation masks (MM's forms play their
// instruments, use bottles and change form). Fierce Deity Link only bottles and his own mask, to take it off (MM's
// Interface restrictions for him): his B is his sword (z_player.c). Every form can wear the Bunny Hood, as with
// 2Ship's Persistent Bunny Hood in MM.
bool FormAllowsItem(s32 item) {
    const bool bottle = (item >= ITEM_BOTTLE) && (item <= ITEM_POE);
    if (sForm == COMBO_FORM_FIERCE_DEITY) {
        return bottle || (item == ITEM_COMBO_MASK_FIERCE_DEITY) || (item == ITEM_MASK_BUNNY) || (item >= ITEM_NONE_FE);
    }
    return (item == ITEM_OCARINA_FAIRY) || (item == ITEM_OCARINA_TIME) || bottle || IsTransformMask(item) ||
           (item == ITEM_MASK_BUNNY) || (item >= ITEM_NONE_FE);
}

// A form wears the Bunny Hood at either age (the forms have none).
bool TransformedLinkPresent() {
    return (gPlayState != nullptr) && Combo_Transform_IsTransformed(GET_PLAYER(gPlayState));
}

// Where the Fierce Deity's Mask works this seed (RSK_COMBO_FIERCE_DEITY_WHERE): anywhere, or as in MM only in a boss's
// room (OOT's eight dungeon bosses, Ganondorf's and Ganon's). Outside a randomizer seed it works anywhere.
bool FierceDeityAllowedHere() {
    if (!IS_RANDO || (gPlayState == nullptr) ||
        (OTRGlobals::Instance->gRandomizer->GetRandoSettingValue(RSK_COMBO_FIERCE_DEITY_WHERE) ==
         RO_COMBO_FIERCE_DEITY_ANYWHERE)) {
        return true;
    }
    switch (gPlayState->sceneNum) {
        case SCENE_DEKU_TREE_BOSS:
        case SCENE_DODONGOS_CAVERN_BOSS:
        case SCENE_JABU_JABU_BOSS:
        case SCENE_FOREST_TEMPLE_BOSS:
        case SCENE_FIRE_TEMPLE_BOSS:
        case SCENE_WATER_TEMPLE_BOSS:
        case SCENE_SPIRIT_TEMPLE_BOSS:
        case SCENE_SHADOW_TEMPLE_BOSS:
        case SCENE_GANONDORF_BOSS:
        case SCENE_GANON_BOSS:
            return true;
        default:
            return false;
    }
}

// The form to change into on Link's next update (a mask used, or the Dev Tools picker), or -1.
int sPendingForm = -1;
// The Dev Tools picker's value last seen: only a change to it asks for a form.
int sLastDevForm = COMBO_FORM_HUMAN;

// A form change happens between Link's updates, when nothing else is holding him.
bool CanChangeNow(Player* player) {
    return !(player->stateFlags1 & (PLAYER_STATE1_IN_CUTSCENE | PLAYER_STATE1_LOADING | PLAYER_STATE1_DEAD |
                                    PLAYER_STATE1_CARRYING_ACTOR | PLAYER_STATE1_ON_HORSE)) &&
           (player->csAction == 0);
}

void ApplyScale(Player* player) {
    const float scale = (sForm == COMBO_FORM_HUMAN) ? 0.01f : kForms[sForm].scale;
    if (player->actor.scale.x != scale) {
        Actor_SetScale(&player->actor, scale);
    }
}

void OnPlayerUpdate() {
    Player* player = GET_PLAYER(gPlayState);
    if (!IsRealPlayer(player)) {
        return;
    }
    int dev = CVarGetInteger(kFormCVar, COMBO_FORM_HUMAN);
    if ((dev < COMBO_FORM_HUMAN) || (dev >= COMBO_FORM_MAX)) {
        dev = COMBO_FORM_HUMAN;
    }
    if (dev != sLastDevForm) {
        sLastDevForm = dev;
        sPendingForm = dev;
    }
    // Out of a boss's room (the boss-rooms setting), Fierce Deity Link turns back into himself (MM).
    if ((sForm == COMBO_FORM_FIERCE_DEITY) && (sPendingForm < 0) && !FierceDeityAllowedHere()) {
        sPendingForm = COMBO_FORM_HUMAN;
    }
    if ((sPendingForm >= 0) && CanChangeNow(player)) {
        const int want = sPendingForm;
        sPendingForm = -1;
        if ((want != sForm) && FormAvailable(want)) {
            sForm = want;
            Player_ComboRebuildModel(player, gPlayState);
            Player_PlaySfx(&player->actor, NA_SE_PL_CHANGE_ARMS);
        } else if (want != sForm) {
            Sfx_PlaySfxCentered(NA_SE_SY_ERROR); // MM isn't loaded: nothing to change into
        }
        sLastDevForm = sForm;
        CVarSetInteger(kFormCVar, sForm);
    }
    ApplyScale(player);
}

void RegisterComboTransform() {
    BuildPaths();

    COND_HOOK(OnPlayerUpdate, true, OnPlayerUpdate);

    // A new file, or a game switch back into OOT, starts human.
    COND_HOOK(OnLoadGame, true, [](int32_t fileNum) {
        sForm = COMBO_FORM_HUMAN;
        sPendingForm = -1;
        sLastDevForm = COMBO_FORM_HUMAN;
        CVarSetInteger(kFormCVar, COMBO_FORM_HUMAN);
    });

    // A transformation mask used from a C button changes Link into its form, or back to human if he already is
    // that form; it never becomes a held item (ComboMmMasks.cpp gives it no item action).
    COND_VB_SHOULD(VB_CHANGE_HELD_ITEM_AND_USE_ITEM, true, {
        const int32_t item = va_arg(args, int32_t);
        if (!IsTransformMask(item)) {
            return;
        }
        *should = false;
        Player* player = GET_PLAYER(gPlayState);
        if (!IsRealPlayer(player) || !CanChangeNow(player) || (player->stateFlags1 & PLAYER_STATE1_IN_WATER)) {
            Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
            return;
        }
        const int form = COMBO_FORM_DEKU + (item - ITEM_COMBO_MASK_DEKU);
        if ((form == COMBO_FORM_FIERCE_DEITY) && (sForm != COMBO_FORM_FIERCE_DEITY) && !FierceDeityAllowedHere()) {
            Sfx_PlaySfxCentered(NA_SE_SY_ERROR); // not here (the boss-rooms setting)
            return;
        }
        sPendingForm = (form == sForm) ? COMBO_FORM_HUMAN : form;
    });

    // The transformation masks share the child trade slot (ShuffleTradeItems.c) but work at either age: the slot
    // opens for adult Link while one of them is in it.
    COND_VB_SHOULD(VB_SLOT_MEETS_AGE_REQ, true, {
        const s32 slot = va_arg(args, s32);
        const s32 slotItem = gSaveContext.inventory.items[SLOT_TRADE_CHILD];
        if (!*should && (slot == SLOT_TRADE_CHILD) &&
            (IsTransformMask(slotItem) || ((slotItem == ITEM_MASK_BUNNY) && TransformedLinkPresent()))) {
            *should = true;
        }
    });
    COND_VB_SHOULD(VB_ITEM_MEETS_AGE_REQ, true, {
        if (!*should && (va_arg(args, int) == ITEM_MASK_BUNNY) && TransformedLinkPresent()) {
            *should = true;
        }
    });

    // Every limb with the form's own model (routed to MM's archive). A limb OOT left empty stays empty (first-person
    // view, an invisible Link), except the sheath, which on the forms is part of the body.
    COND_VB_SHOULD(VB_PLAYER_OVERRIDE_LIMB_DRAW, true, {
        const s32 limbIndex = va_arg(args, s32);
        Gfx** dList = va_arg(args, Gfx**);
        Player* player = va_arg(args, Player*);
        if (!Combo_Transform_IsTransformed(player) || (limbIndex <= PLAYER_LIMB_ROOT) ||
            (limbIndex >= PLAYER_LIMB_MAX) || (dList == nullptr)) {
            return;
        }
        if ((*dList == nullptr) && (limbIndex != PLAYER_LIMB_SHEATH)) {
            return;
        }
        const char* path = sLimb[sForm][limbIndex].get();
        // Goron and Zora close their hands when running, as OOT's human Link does.
        if (kForms[sForm].openHands && (player->actor.speedXZ > 2.0f) &&
            !(player->stateFlags1 & PLAYER_STATE1_IN_WATER)) {
            if (limbIndex == PLAYER_LIMB_L_HAND) {
                path = sHandClosed[sForm][0].get();
            } else if (limbIndex == PLAYER_LIMB_R_HAND) {
                path = sHandClosed[sForm][1].get();
            }
        }
        // Fierce Deity Link's sword is in his left hand when OOT's two-handed sword would be (MM
        // gPlayerLeftHandTwoHandSwordDLs).
        if ((sForm == COMBO_FORM_FIERCE_DEITY) && (limbIndex == PLAYER_LIMB_L_HAND) &&
            (player->leftHandType == PLAYER_MODELTYPE_LH_BGS)) {
            path = sFierceDeitySwordHand.get();
        }
        // Zora Link's guarding hand is a fist (MM: PLAYER_MODELTYPE_RH_SHIELD is gPlayerRightHandClosedDLs).
        if ((sForm == COMBO_FORM_ZORA) && (limbIndex == PLAYER_LIMB_R_HAND) &&
            (player->stateFlags1 & PLAYER_STATE1_SHIELDING)) {
            path = sHandClosed[sForm][1].get();
        }
        *dList = (Gfx*)path;
    });

    // Only the ocarina and bottles while transformed (the sword included: it stays in its sheath).
    COND_VB_SHOULD(VB_OVERRIDE_BUTTON_ITEM_USED, true, {
        va_arg(args, s32*);
        Player* player = va_arg(args, Player*);
        s32* item = va_arg(args, s32*);
        if (Combo_Transform_IsTransformed(player) && (item != nullptr) && !FormAllowsItem(*item)) {
            *item = ITEM_NONE;
        }
    });
}

} // namespace

extern "C" int Combo_Transform_Form(void) {
    return sForm;
}

extern "C" ComboInstrumentState* Combo_Transform_InstrumentState(void) {
    static ComboInstrumentState sState = {};
    return &sState;
}

extern "C" ComboDekuFlyState* Combo_Transform_DekuFlyState(void) {
    static ComboDekuFlyState sState = {};
    return &sState;
}

// Routed to MM's archive; even-sized slots keep each path even-aligned (an odd pointer reads as segmented).
struct alignas(2) InstrumentPath {
    char s[80];
};

extern "C" void* Combo_Transform_DekuFlyAnim(int which) {
    static const InstrumentPath kAnims[] = {
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_kakku" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_kakkufinish" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_rakkafinish" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_batabata" },
    };
    return ((which >= 0) && (which < 4)) ? (void*)kAnims[which].s : nullptr;
}

extern "C" void* Combo_Transform_DekuFlyDL(int which) {
    static const InstrumentPath kDLs[] = {
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_008760" },
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_008660" },
        { "__OTR__@mm:objects/object_link_nuts/gLinkDekuClosedFlowerDL" },
        { "__OTR__@mm:objects/object_link_nuts/gLinkDekuOpenFlowerDL" },
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_008860" },
    };
    return ((which >= 0) && (which < 5)) ? (void*)kDLs[which].s : nullptr;
}

extern "C" void* Combo_Transform_InstrumentAnim(int which) {
    static const InstrumentPath kDeku[] = {
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_gakkistart" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_gakkiplay" },
    };
    static const InstrumentPath kZora[] = {
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pz_gakkistart" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pz_gakkiplay" },
    };
    static const InstrumentPath kGoron[] = {
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_gakkistart" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_gakkiplay" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_gakkiwait" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_gakkiplayA" }, // OCARINA_BTN_A
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_gakkiplayL" }, // OCARINA_BTN_C_DOWN
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_gakkiplayD" }, // OCARINA_BTN_C_RIGHT
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_gakkiplayU" }, // OCARINA_BTN_C_LEFT
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_gakkiplayR" }, // OCARINA_BTN_C_UP
    };
    switch (sForm) {
        case COMBO_FORM_DEKU:
            return ((which >= 0) && (which < 2)) ? (void*)kDeku[which].s : nullptr;
        case COMBO_FORM_ZORA:
            return ((which >= 0) && (which < 2)) ? (void*)kZora[which].s : nullptr;
        case COMBO_FORM_GORON:
            return ((which >= 0) && (which < 8)) ? (void*)kGoron[which].s : nullptr;
        default:
            return nullptr;
    }
}

extern "C" void* Combo_Transform_InstrumentDL(int index) {
    // MM z_player_lib.c: object_link_nuts_DL_007390 and D_801C0E2C; object_link_goron_DL_00FC18 and D_801C0DF0;
    // object_link_zora_DL_00E2A0 (guitar) and DL_00E088 (strumming hand).
    static const InstrumentPath kDeku[] = {
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_007390" },
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_007A28" },
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_0077D0" },
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_007548" },
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_007900" },
        { "__OTR__@mm:objects/object_link_nuts/object_link_nuts_DL_0076A0" },
    };
    static const InstrumentPath kGoron[] = {
        { "__OTR__@mm:objects/object_link_goron/object_link_goron_DL_00FC18" },
        { "__OTR__@mm:objects/object_link_goron/object_link_goron_DL_010590" },
        { "__OTR__@mm:objects/object_link_goron/object_link_goron_DL_010368" },
        { "__OTR__@mm:objects/object_link_goron/object_link_goron_DL_010140" },
        { "__OTR__@mm:objects/object_link_goron/object_link_goron_DL_00FF18" },
        { "__OTR__@mm:objects/object_link_goron/object_link_goron_DL_00FCF0" },
    };
    static const InstrumentPath kZora[] = {
        { "__OTR__@mm:objects/object_link_zora/object_link_zora_DL_00E2A0" },
        { "__OTR__@mm:objects/object_link_zora/object_link_zora_DL_00E088" },
    };
    switch (sForm) {
        case COMBO_FORM_DEKU:
            return ((index >= 0) && (index < 6)) ? (void*)kDeku[index].s : nullptr;
        case COMBO_FORM_GORON:
            return ((index >= 0) && (index < 6)) ? (void*)kGoron[index].s : nullptr;
        case COMBO_FORM_ZORA:
            return ((index >= 0) && (index < 2)) ? (void*)kZora[index].s : nullptr;
        default:
            return nullptr;
    }
}

extern "C" int Combo_Transform_OcarinaInstrument(void) {
    // MM's OCARINA_INSTRUMENT_* ids (z64ocarina.h), by COMBO_FORM_*.
    static const int kInstruments[COMBO_FORM_MAX] = {
        0, // human: OOT's ocarina
        9, // Deku: OCARINA_INSTRUMENT_DEKU_PIPES
        7, // Goron: OCARINA_INSTRUMENT_GORON_DRUMS
        8, // Zora: OCARINA_INSTRUMENT_ZORA_GUITAR
        0, // Fierce Deity: MM's OCARINA_INSTRUMENT_DEFAULT, so OOT's ocarina
    };
    return kInstruments[sForm];
}

extern "C" int Combo_Transform_IsTransformed(Player* player) {
    return (sForm != COMBO_FORM_HUMAN) && IsRealPlayer(player);
}

extern "C" int Combo_Transform_MinigameBItem(void) {
    // Only these minigames put these items on B (OOT's temp B, Interface's minigame branches); B never holds them
    // otherwise.
    const u8 item = gSaveContext.equips.buttonItems[0];
    if ((item == ITEM_BOW) || (item == ITEM_SLINGSHOT) || (item == ITEM_BOMBCHU) || (item == ITEM_FISHING_POLE)) {
        return item;
    }
    return 0;
}

extern "C" void* Combo_Transform_Skeleton(Player* player, void* ageSkeleton) {
    if (!Combo_Transform_IsTransformed(player)) {
        return ageSkeleton;
    }
    BuildPaths();
    return (void*)sSkeleton[sForm].get();
}

extern "C" PlayerAgeProperties* Combo_Transform_AgeProperties(Player* player, PlayerAgeProperties* age) {
    if (!Combo_Transform_IsTransformed(player)) {
        return age;
    }
    // The age's own entry (its animations and sounds) with the form's sizes and attachment vectors.
    sFormProperties = *age;
    f32* sizes = &sFormProperties.ceilingCheckHeight;
    static_assert(offsetof(PlayerAgeProperties, unk_40) == 16 * sizeof(f32), "17 sizes before the vectors");
    memcpy(sizes, kSizes[sForm].f, sizeof(kSizes[sForm].f));
    static_assert(offsetof(PlayerAgeProperties, unk_92) - offsetof(PlayerAgeProperties, unk_44) == 39 * sizeof(s16),
                  "13 vectors before the sound offsets");
    memcpy(&sFormProperties.unk_44, kSizes[sForm].v, sizeof(kSizes[sForm].v));
    // The form's own chest-opening animation (MM sPlayerAgeProperties openChestAnim, routed to MM's archive; an
    // even-aligned path, as the other paths here).
    struct alignas(2) AnimPath {
        char s[72];
    };
    static const AnimPath kChestAnims[COMBO_FORM_MAX] = {
        {},
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_Tbox_open" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_Tbox_open" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pz_Tbox_open" },
        { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_link_demo_Tbox_open" },
    };
    sFormProperties.unk_98 = (LinkAnimationHeader*)kChestAnims[sForm].s;
    // The form's own climbing animations (MM sPlayerAgeProperties unk_AC..unk_D4). The vectors above place Link on the
    // ladder between steps for these animations: with the age's own (OOT's child or adult Link's) instead, each step
    // left him off by the difference, until he was off the ladder and fell. Deku Link climbs as MM's child Link,
    // Goron and Zora Link with their own, Fierce Deity Link as MM's adult Link.
#define COMBO_KEEP_ANIM(name) "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_" name
    struct ClimbAnims {
        AnimPath startA, startB, up[4], side[2], endA[2], endB[2];
    };
    static const ClimbAnims kClimbAnims[COMBO_FORM_MAX] = {
        {},
        // Deku
        { { COMBO_KEEP_ANIM("clink_normal_climb_startA") },
          { COMBO_KEEP_ANIM("clink_normal_climb_startB") },
          { { COMBO_KEEP_ANIM("clink_normal_climb_upL") },
            { COMBO_KEEP_ANIM("clink_normal_climb_upR") },
            { COMBO_KEEP_ANIM("link_normal_Fclimb_upL") },
            { COMBO_KEEP_ANIM("link_normal_Fclimb_upR") } },
          { { COMBO_KEEP_ANIM("link_normal_Fclimb_sideL") }, { COMBO_KEEP_ANIM("link_normal_Fclimb_sideR") } },
          { { COMBO_KEEP_ANIM("clink_normal_climb_endAL") }, { COMBO_KEEP_ANIM("clink_normal_climb_endAR") } },
          { { COMBO_KEEP_ANIM("clink_normal_climb_endBR") }, { COMBO_KEEP_ANIM("clink_normal_climb_endBL") } } },
        // Goron (MM: his own climb both ways up a ladder and a vine wall)
        { { COMBO_KEEP_ANIM("pg_climb_startA") },
          { COMBO_KEEP_ANIM("pg_climb_startB") },
          { { COMBO_KEEP_ANIM("pg_climb_upL") },
            { COMBO_KEEP_ANIM("pg_climb_upR") },
            { COMBO_KEEP_ANIM("pg_climb_upL") },
            { COMBO_KEEP_ANIM("pg_climb_upR") } },
          { { COMBO_KEEP_ANIM("link_normal_Fclimb_sideL") }, { COMBO_KEEP_ANIM("link_normal_Fclimb_sideR") } },
          { { COMBO_KEEP_ANIM("pg_climb_endAL") }, { COMBO_KEEP_ANIM("pg_climb_endAR") } },
          { { COMBO_KEEP_ANIM("pg_climb_endBR") }, { COMBO_KEEP_ANIM("pg_climb_endBL") } } },
        // Zora
        { { COMBO_KEEP_ANIM("pz_climb_startA") },
          { COMBO_KEEP_ANIM("pz_climb_startB") },
          { { COMBO_KEEP_ANIM("pz_climb_upL") },
            { COMBO_KEEP_ANIM("pz_climb_upR") },
            { COMBO_KEEP_ANIM("link_normal_Fclimb_upL") },
            { COMBO_KEEP_ANIM("link_normal_Fclimb_upR") } },
          { { COMBO_KEEP_ANIM("link_normal_Fclimb_sideL") }, { COMBO_KEEP_ANIM("link_normal_Fclimb_sideR") } },
          { { COMBO_KEEP_ANIM("pz_climb_endAL") }, { COMBO_KEEP_ANIM("pz_climb_endAR") } },
          { { COMBO_KEEP_ANIM("pz_climb_endBR") }, { COMBO_KEEP_ANIM("pz_climb_endBL") } } },
        // Fierce Deity
        { { COMBO_KEEP_ANIM("link_normal_climb_startA") },
          { COMBO_KEEP_ANIM("link_normal_climb_startB") },
          { { COMBO_KEEP_ANIM("link_normal_climb_upL") },
            { COMBO_KEEP_ANIM("link_normal_climb_upR") },
            { COMBO_KEEP_ANIM("link_normal_Fclimb_upL") },
            { COMBO_KEEP_ANIM("link_normal_Fclimb_upR") } },
          { { COMBO_KEEP_ANIM("link_normal_Fclimb_sideL") }, { COMBO_KEEP_ANIM("link_normal_Fclimb_sideR") } },
          { { COMBO_KEEP_ANIM("link_normal_climb_endAL") }, { COMBO_KEEP_ANIM("link_normal_climb_endAR") } },
          { { COMBO_KEEP_ANIM("link_normal_climb_endBR") }, { COMBO_KEEP_ANIM("link_normal_climb_endBL") } } },
    };
#undef COMBO_KEEP_ANIM
    const ClimbAnims& climb = kClimbAnims[sForm];
    sFormProperties.unk_A4 = (LinkAnimationHeader*)climb.startA.s;
    sFormProperties.unk_A8 = (LinkAnimationHeader*)climb.startB.s;
    for (int i = 0; i < 4; i++) {
        sFormProperties.unk_AC[i] = (LinkAnimationHeader*)climb.up[i].s;
    }
    for (int i = 0; i < 2; i++) {
        sFormProperties.unk_BC[i] = (LinkAnimationHeader*)climb.side[i].s;
        sFormProperties.unk_C4[i] = (LinkAnimationHeader*)climb.endA[i].s;
        sFormProperties.unk_CC[i] = (LinkAnimationHeader*)climb.endB[i].s;
    }
    return &sFormProperties;
}

extern "C" int Combo_Transform_ScaleRoot(Player* player, void* posArg, int moveFlags) {
    Vec3f* pos = (Vec3f*)posArg;
    if (!Combo_Transform_IsTransformed(player)) {
        return 0;
    }
    // MM's Player_OverrideLimbDrawGameplayCommon: every form but Fierce Deity scales the root motion by its unk_08.
    if (sForm != COMBO_FORM_FIERCE_DEITY) {
        const f32 k = player->ageProperties->unk_08;
        if (!(moveFlags & 4) || (moveFlags & 1)) {
            pos->x *= k;
            pos->z *= k;
        }
        if (!(moveFlags & 4) || (moveFlags & 2)) {
            pos->y *= k;
        }
    }
    return 1;
}

extern "C" void Combo_Transform_LegIK(Player* player, float* thigh, float* shin, float* thighSq, float* ikOffset,
                                      float* footHeight) {
    if (!Combo_Transform_IsTransformed(player)) {
        return;
    }
    // MM's per-form leg tables (D_801C08C0, D_801C08FC, D_801C0910, D_801C0924, D_801C0938), by COMBO_FORM_*.
    struct LegIK {
        float thigh, shin, thighSq, ikOffset, footHeight;
    };
    static const LegIK kLegs[COMBO_FORM_MAX] = {
        {},
        { 408.0f, 359.0f, 16.646399f, 3.7582989f, 1.0f },   // Deku
        { 1156.0f, 1056.0f, 133.63359f, 22.120003f, 4.0f }, // Goron
        { 1406.0f, 1506.0f, 197.68358f, -29.12001f, 1.0f }, // Zora
        { 1304.0f, 1265.0f, 170.0416f, 10.019104f, 5.0f },  // Fierce Deity
    };
    const LegIK& leg = kLegs[sForm];
    *thigh = leg.thigh;
    *shin = leg.shin;
    *thighSq = leg.thighSq;
    *ikOffset = leg.ikOffset;
    *footHeight = leg.footHeight;
}

// MM's sPlayerAgeProperties voiceSfxIdOffset / surfaceSfxIdOffset for each form, by COMBO_FORM_*. They extend
// OOT's own scheme (adult 0 / 0x80 = Fierce Deity's, child 0x20 / 0 = human MM Link's) to the forms' own voices and
// footsteps, which only MM's sound bank has.
static const u16 kVoiceOffset[COMBO_FORM_MAX] = { 0, 0x20 * 4, 0x20 * 6, 0x20 * 5, 0 };
static const u16 kSurfaceOffset[COMBO_FORM_MAX] = { 0, 0xF0, 0x150, 0x120, 0x80 };

extern "C" int Combo_Transform_PlayVoice(Player* player, unsigned short voiceId) {
    if (!Combo_Transform_IsTransformed(player)) {
        return 0;
    }
    return Combo_MmSfx_Play((u16)(voiceId + kVoiceOffset[sForm]), 1, -1.0f);
}

extern "C" void Combo_Transform_StopVoice(Player* player, unsigned short voiceId) {
    if (Combo_Transform_IsTransformed(player)) {
        Combo_MmSfx_StopById((u16)(voiceId + kVoiceOffset[sForm]));
    }
}

extern "C" int Combo_Transform_PlayFloorSfx(Player* player, unsigned short floorId, float footstepPitch) {
    if (!Combo_Transform_IsTransformed(player)) {
        return 0;
    }
    return Combo_MmSfx_Play((u16)(floorId + player->floorSfxOffset + kSurfaceOffset[sForm]), 1, footstepPitch);
}

extern "C" int Combo_Transform_PlayMmSfx(Player* player, unsigned short mmSfxId, int followPlayer) {
    if (!Combo_Transform_IsTransformed(player)) {
        return 0;
    }
    return Combo_MmSfx_Play(mmSfxId, followPlayer, -1.0f);
}

extern "C" void* Combo_Transform_DoorAnim(Player* player, int left, int* adultDoor) {
    if (!Combo_Transform_IsTransformed(player)) {
        return nullptr;
    }
    // MM's D_8085D118 / D_8085D124 (Deku, Goron, Zora); Fierce Deity uses adult Link's "free" door animations, as in
    // MM (OOT's own, here routed through MM only for the forms that have their own).
    // An even-aligned path (an odd pointer reads as a segmented address), as the other paths here.
    struct alignas(2) DoorPath {
        char s[80];
    };
    static const DoorPath kDoors[COMBO_FORM_MAX][2] = {
        {},
        { { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_doorB_open" },
          { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pn_doorA_open" } },
        { { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_doorB_open" },
          { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pg_doorA_open" } },
        { { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pz_doorB_open" },
          { "__OTR__@mm:objects/gameplay_keep/gPlayerAnim_pz_doorA_open" } },
        { { "__OTR__objects/gameplay_keep/gPlayerAnim_link_demo_doorB_link_free" },
          { "__OTR__objects/gameplay_keep/gPlayerAnim_link_demo_doorA_link_free" } },
    };
    *adultDoor = (sForm != COMBO_FORM_DEKU);
    return (void*)kDoors[sForm][left ? 1 : 0].s;
}

extern "C" const short* Combo_Transform_BootData(Player* player) {
    if (!Combo_Transform_IsTransformed(player)) {
        return nullptr;
    }
    // MM's D_801BFE14 rows for each form's boots (PLAYER_BOOTS_DEKU, _GORON, _ZORA_LAND, _FIERCE_DEITY).
    static const short kBootData[COMBO_FORM_MAX][18] = {
        {},
        { 200, 1000, 300, 700, 550, 270, 600, 1000, 120, 800, 600, -100, 600, 590, 750, 125, 200, 130 }, // Deku
        { 200, 1000, 300, 700, 550, 270, 700, 200, 120, 800, 600, -140, 600, 590, 750, 125, 200, 130 },  // Goron
        { 200, 1000, 300, 700, 550, 270, 700, 300, 120, 800, 600, -100, 600, 590, 750, 125, 200, 130 },  // Zora
        { 200, 666, 200, 700, 366, 200, 600, 175, 60, 800, 1000, -100, 600, 590, 800, 125, 300, 65 },    // Fierce Deity
    };
    return kBootData[sForm];
}

extern "C" void Combo_Transform_SetupDraw(PlayState* play, void* playerData, int eyeIndex, int mouthIndex) {
    if (!Combo_Transform_IsTransformed((Player*)playerData)) {
        return;
    }
    // OOT's eye order (open, half, closed, roll left, roll right, shock, down, squint) in MM's (open, half, closed,
    // right, left, up, down, wincing).
    static const int kOotToMmEyes[8] = { 0, 1, 2, 4, 3, 7, 6, 7 };
    eyeIndex = kOotToMmEyes[(eyeIndex < 0) ? 0 : ((eyeIndex > 7) ? 7 : eyeIndex)];
    mouthIndex = (mouthIndex < 0) ? 0 : ((mouthIndex > 3) ? 3 : mouthIndex);
    const char* eyes = sEyes[sForm][eyeIndex].get();
    const char* mouth = sMouth[sForm][mouthIndex].get();
    OPEN_DISPS(play->state.gfxCtx);
    if (eyes != nullptr) {
        gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)eyes);
    }
    if (mouth != nullptr) {
        gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)mouth);
    }
    CLOSE_DISPS(play->state.gfxCtx);
}

static RegisterShipInitFunc initFunc(RegisterComboTransform, {});
#endif
