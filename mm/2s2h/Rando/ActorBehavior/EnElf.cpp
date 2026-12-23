// ComboShip (fairy shuffles): Ship of Harkinian's "Shuffle Fountain Fairies" for MM. MM's only fairy fountain with
// healing fairies is Beneath the Well's: its spawner (FAIRY_TYPE_4) releases eight fairies (FAIRY_TYPE_6), each a check
// here, drawn as its item and given on touch instead of healing.
#include "ActorBehavior.h"
#include "2s2h/ObjectExtension/ObjectExtension.h"

extern "C" {
#include "variables.h"
#include "functions.h"
#include "overlays/actors/ovl_En_Elf/z_en_elf.h"

void EnElf_Update(Actor* thisx, PlayState* play);
}

namespace {

// In the order the spawner releases them.
const RandoCheckId sFountainFairies[] = {
    RC_BENEATH_THE_WELL_FAIRY_FOUNTAIN_FAIRY_01, RC_BENEATH_THE_WELL_FAIRY_FOUNTAIN_FAIRY_02,
    RC_BENEATH_THE_WELL_FAIRY_FOUNTAIN_FAIRY_03, RC_BENEATH_THE_WELL_FAIRY_FOUNTAIN_FAIRY_04,
    RC_BENEATH_THE_WELL_FAIRY_FOUNTAIN_FAIRY_05, RC_BENEATH_THE_WELL_FAIRY_FOUNTAIN_FAIRY_06,
    RC_BENEATH_THE_WELL_FAIRY_FOUNTAIN_FAIRY_07, RC_BENEATH_THE_WELL_FAIRY_FOUNTAIN_FAIRY_08,
};

// Every fountain fairy of the batch is numbered, whether it holds a check or not (one already got this cycle stays a
// plain fairy), so the next one's number is how many of the batch are alive.
struct FountainFairy {
    int index = -1;
};
ObjectExtension::Register<FountainFairy> sFountainFairyRegister;

int CountFountainFairies(PlayState* play) {
    int count = 0;
    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_ITEMACTION].first; actor != nullptr; actor = actor->next) {
        const FountainFairy* fairy = ObjectExtension::GetInstance().Get<FountainFairy>(actor);
        if ((actor->id == ACTOR_EN_ELF) && (fairy != nullptr) && (fairy->index >= 0)) {
            count++;
        }
    }
    return count;
}

void DrawFountainFairy(Actor* actor, PlayState* play) {
    const RandoCheckId rc = Rando::ActorBehavior::GetObjectRandoCheckId(actor);
    // The fairy's scale (0.008) times this is about a stray fairy's item.
    Matrix_Scale(25.0f, 25.0f, 25.0f, MTXMODE_APPLY);
    Rando::DrawItem(Rando::ConvertItem(RANDO_SAVE_CHECKS[rc].randoItemId, rc), rc, actor);
}

// Flies as a fairy does; touched, it gives its check and goes, instead of healing Link.
void UpdateFountainFairy(Actor* actor, PlayState* play) {
    const RandoCheckId rc = Rando::ActorBehavior::GetObjectRandoCheckId(actor);
    RandoSaveCheck& randoSaveCheck = RANDO_SAVE_CHECKS[rc];
    if (randoSaveCheck.cycleObtained || randoSaveCheck.eligible) {
        Actor_Kill(actor);
        return;
    }
    Player* player = GET_PLAYER(play);
    if (Math_Vec3f_DistXYZ(&actor->world.pos, &player->bodyPartsPos[PLAYER_BODYPART_WAIST]) < 30.0f) {
        randoSaveCheck.eligible = true;
        Actor_Kill(actor);
        return;
    }
    EnElf_Update(actor, play);
}

} // namespace

void Rando::ActorBehavior::InitEnElfBehavior() {
    const bool shouldRegister = IS_RANDO && RANDO_SAVE_OPTIONS[RO_SHUFFLE_FOUNTAIN_FAIRIES];

    COND_ID_HOOK(OnActorInit, ACTOR_EN_ELF, shouldRegister, [](Actor* actor) {
        if ((gPlayState == nullptr) || (gPlayState->sceneId != SCENE_REDEAD) ||
            (FAIRY_GET_TYPE(actor) != FAIRY_TYPE_6)) {
            return;
        }
        const int index = CountFountainFairies(gPlayState);
        ObjectExtension::GetInstance().Set<FountainFairy>(actor, FountainFairy{ index });
        if (index >= (int)ARRAY_COUNT(sFountainFairies)) {
            return;
        }
        const RandoCheckId rc = sFountainFairies[index];
        const RandoSaveCheck& randoSaveCheck = RANDO_SAVE_CHECKS[rc];
        if (!randoSaveCheck.shuffled || randoSaveCheck.cycleObtained) {
            return;
        }
        SetObjectRandoCheckId(actor, rc);
        actor->draw = DrawFountainFairy;
        actor->update = UpdateFountainFairy;
    });
}
