/*
 * File: z_en_boom.c
 * Overlay: ovl_En_Boom
 * Description: Thrown Boomerang. Actor spawns when thrown and is killed when caught.
 */

#include "z_en_boom.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#ifdef COMBO_BUILD
#include "align_asset_macro.h"
// ComboShip (transformation masks): Zora Link's fins fly as MM's (z_en_boom.c: they sweep out to the sides, home in on
// a locked-on actor, fly through what they hit, splash through water and come back to Link) and look like MM's
// (gameplay_keep_DL_06FE20 / 06FF68, through "@mm:" routing). They keep OOT's boomerang's hit (it stuns, fetches items
// and hits OOT's boomerang switches), with MM's 2 damage.
static const ALIGN_ASSET(2) char sComboZoraFinDLs[2][64] = {
    "__OTR__@mm:objects/gameplay_keep/gameplay_keep_DL_06FE20",
    "__OTR__@mm:objects/gameplay_keep/gameplay_keep_DL_06FF68",
};
void Combo_Player_ZoraFinCaught(Player* player); // z_player.c
static void EnBoom_ComboZoraFly(EnBoom* this, PlayState* play);
#endif

#define FLAGS (ACTOR_FLAG_UPDATE_CULLING_DISABLED | ACTOR_FLAG_DRAW_CULLING_DISABLED)

void EnBoom_Init(Actor* thisx, PlayState* play);
void EnBoom_Destroy(Actor* thisx, PlayState* play);
void EnBoom_Update(Actor* thisx, PlayState* play);
void EnBoom_Draw(Actor* thisx, PlayState* play);

void EnBoom_Fly(EnBoom* this, PlayState* play);

const ActorInit En_Boom_InitVars = {
    ACTOR_EN_BOOM,
    ACTORCAT_MISC,
    FLAGS,
    OBJECT_GAMEPLAY_KEEP,
    sizeof(EnBoom),
    (ActorFunc)EnBoom_Init,
    (ActorFunc)EnBoom_Destroy,
    (ActorFunc)EnBoom_Update,
    (ActorFunc)EnBoom_Draw,
    NULL,
};

static ColliderQuadInit sQuadInit = {
    {
        COLTYPE_NONE,
        AT_ON | AT_TYPE_PLAYER,
        AC_NONE,
        OC1_NONE,
        OC2_TYPE_PLAYER,
        COLSHAPE_QUAD,
    },
    {
        ELEMTYPE_UNK2,
        { 0x00000010, 0x00, 0x01 },
        { 0xFFCFFFFF, 0x00, 0x00 },
        TOUCH_ON | TOUCH_NEAREST | TOUCH_SFX_NORMAL,
        BUMP_NONE,
        OCELEM_NONE,
    },
    { { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } } },
};

static InitChainEntry sInitChain[] = {
    ICHAIN_S8(targetMode, 5, ICHAIN_CONTINUE),
    ICHAIN_VEC3S(shape.rot, 0, ICHAIN_STOP),
};

void EnBoom_SetupAction(EnBoom* this, EnBoomActionFunc actionFunc) {
    this->actionFunc = actionFunc;
}

void EnBoom_Init(Actor* thisx, PlayState* play) {
    EnBoom* this = (EnBoom*)thisx;
    EffectBlureInit1 blure;

    this->actor.room = -1;

    Actor_ProcessInitChain(&this->actor, sInitChain);

    blure.p1StartColor[0] = 255;
    blure.p1StartColor[1] = 255;
    blure.p1StartColor[2] = 100;
    blure.p1StartColor[3] = 255;

    blure.p2StartColor[0] = 255;
    blure.p2StartColor[1] = 255;
    blure.p2StartColor[2] = 100;
    blure.p2StartColor[3] = 64;

    blure.p1EndColor[0] = 255;
    blure.p1EndColor[1] = 255;
    blure.p1EndColor[2] = 100;
    blure.p1EndColor[3] = 0;

    blure.p2EndColor[0] = 255;
    blure.p2EndColor[1] = 255;
    blure.p2EndColor[2] = 100;
    blure.p2EndColor[3] = 0;

    blure.elemDuration = 8;
    blure.unkFlag = 0;
    blure.calcMode = 0;
    blure.trailType = TRAIL_TYPE_BOOMERANG;

    Effect_Add(play, &this->effectIndex, EFFECT_BLURE1, 0, 0, &blure);

    Collider_InitQuad(play, &this->collider);
    Collider_SetQuad(play, &this->collider, &this->actor, &sQuadInit);

    EnBoom_SetupAction(this, EnBoom_Fly);
#ifdef COMBO_BUILD
    if (this->actor.params & COMBO_EN_BOOM_ZORA_FIN) {
        this->comboZoraFin = 1 + (this->actor.params & 1);
        this->collider.info.toucher.damage = 2; // MM sQuadInit
        EnBoom_SetupAction(this, EnBoom_ComboZoraFly);
    }
#endif
}

void EnBoom_Destroy(Actor* thisx, PlayState* play) {
    EnBoom* this = (EnBoom*)thisx;

    Effect_Delete(play, this->effectIndex);
    Collider_DestroyQuad(play, &this->collider);
#ifdef COMBO_BUILD
    // MM EnBoom_Destroy: the other fin (if still out) becomes Link's; the last one back ends the throw. Each one back
    // plays Link's catch.
    if (this->comboZoraFin != 0) {
        Player* player = GET_PLAYER(play);
        Actor* other;

        if (player != NULL) {
            if ((other = this->actor.child) != NULL) {
                other->parent = NULL;
                player->boomerangActor = other;
            } else if ((other = this->actor.parent) != NULL) {
                other->child = NULL;
            } else {
                player->boomerangActor = NULL;
                player->stateFlags1 &= ~PLAYER_STATE1_BOOMERANG_THROWN;
            }
            Combo_Player_ZoraFinCaught(player);
        }
    }
#endif
}

#ifdef COMBO_BUILD
// MM func_808A24DC: bubbles under water, a splash and ripples where it goes in or out.
static void EnBoom_ComboZoraWater(EnBoom* this, PlayState* play) {
    WaterBox* waterBox;
    f32 surfaceY = this->actor.world.pos.y;
    u16 wasInWater = this->actor.bgCheckFlags & BGCHECKFLAG_WATER;

    if (WaterBox_GetSurface1(play, &play->colCtx, this->actor.world.pos.x, this->actor.world.pos.z, &surfaceY,
                             &waterBox) &&
        (this->actor.world.pos.y < surfaceY)) {
        Vec3f bubblePos;

        this->actor.bgCheckFlags |= BGCHECKFLAG_WATER;
        bubblePos.x = this->actor.world.pos.x;
        bubblePos.y = this->actor.world.pos.y - 20.0f;
        bubblePos.z = this->actor.world.pos.z;
        EffectSsBubble_Spawn(play, &bubblePos, 20.0f, 10.0f, 20.0f, 0.13f);
    } else {
        this->actor.bgCheckFlags &= ~BGCHECKFLAG_WATER;
    }

    if ((this->actor.bgCheckFlags & BGCHECKFLAG_WATER_TOUCH) &&
        ((this->actor.bgCheckFlags & BGCHECKFLAG_WATER) != wasInWater)) {
        Vec3f diff;
        Vec3f splashPos;

        Math_Vec3f_Diff(&this->actor.world.pos, &this->actor.prevPos, &diff);
        splashPos = this->actor.world.pos;
        if (diff.y != 0.0f) {
            f32 t = (surfaceY - this->actor.prevPos.y) / diff.y;

            splashPos.x = this->actor.prevPos.x + (diff.x * t);
            splashPos.y = surfaceY;
            splashPos.z = this->actor.prevPos.z + (diff.z * t);
            EffectSsGSplash_Spawn(play, &splashPos, NULL, NULL, 0, 300);
        }
        Audio_PlayActorSound2(&this->actor, NA_SE_EV_DIVE_INTO_WATER_L);
        EffectSsGRipple_Spawn(play, &splashPos, 100, 500, 0);
        EffectSsGRipple_Spawn(play, &splashPos, 100, 500, 4);
        EffectSsGRipple_Spawn(play, &splashPos, 100, 500, 8);
    }
    this->actor.bgCheckFlags |= BGCHECKFLAG_WATER_TOUCH;
}

// MM func_808A2918: a fin's flight.
static void EnBoom_ComboZoraFly(EnBoom* this, PlayState* play) {
    Player* player = GET_PLAYER(play);
    Actor* target = this->moveTo;

    if (target != NULL) {
        s16 yawTarget = Actor_WorldYawTowardPoint(&this->actor, &target->focus.pos);
        s16 yawDiff = this->actor.world.rot.y - yawTarget;
        s16 pitchTarget = Actor_WorldPitchTowardPoint(&this->actor, &target->focus.pos);
        s16 pitchDiff = this->actor.world.rot.x - pitchTarget;
        f32 turnScale = (200.0f - Math_Vec3f_DistXYZ(&this->actor.world.pos, &target->focus.pos)) * 0.005f;

        if (turnScale < 0.12f) {
            turnScale = 0.12f;
        }
        if ((&player->actor != target) &&
            ((target->update == NULL) || ((this->comboHoming < 0) && (ABS(yawDiff) > 0x4000)))) {
            this->moveTo = NULL;
        } else {
            if (this->comboTurn != 0) { // sweeping out to its side before turning back
                this->comboTurn--;
                this->actor.world.rot.y += (this->comboZoraFin == 1) ? 0x190 : -0x190;
            } else {
                if (this->comboHoming > 0) {
                    this->comboHoming--;
                } else {
                    this->comboHoming = -1;
                }
                Math_ScaledStepToS(&this->actor.world.rot.y, yawTarget,
                                   (this->comboHoming > 0) ? 0x3E8 : (s16)(s32)(ABS(yawDiff) * turnScale));
            }
            Math_ScaledStepToS(&this->actor.world.rot.x, pitchTarget, (s16)(s32)(ABS(pitchDiff) * turnScale));
        }
    }

    Actor_SetProjectileSpeed(&this->actor, 12.0f);
    Actor_MoveXZGravity(&this->actor);
    EnBoom_ComboZoraWater(this, play);
    Actor_PlaySfx_Flagged(&this->actor, NA_SE_IT_BOOMERANG_FLY - SFX_FLAG);

    // It carries back items (not heart pieces or containers, MM) and Gold Skulltula tokens.
    if ((this->collider.base.atFlags & AT_HIT) && (((this->collider.base.at->id == ACTOR_EN_ITEM00) &&
                                                    (this->collider.base.at->params != ITEM00_HEART_CONTAINER) &&
                                                    (this->collider.base.at->params != ITEM00_HEART_PIECE)) ||
                                                   (this->collider.base.at->id == ACTOR_EN_SI))) {
        this->grabbed = this->collider.base.at;
        if (this->collider.base.at->id == ACTOR_EN_SI) {
            this->collider.base.at->flags |= ACTOR_FLAG_HOOKSHOT_ATTACHED;
        }
    }

    // Walls turn it back (not what OOT's boomerang flies through: Jabu-Jabu's tentacle wall).
    if (DECR(this->returnTimer) != 0) {
        s32 bgId;
        Vec3f hitPoint;
        s32 hit = BgCheck_EntityLineTest1(&play->colCtx, &this->actor.prevPos, &this->actor.world.pos, &hitPoint,
                                          &this->actor.wallPoly, true, true, true, true, &bgId);

        if (hit) {
            DynaPolyActor* dyna;

            if ((func_8002F9EC(play, &this->actor, this->actor.wallPoly, bgId, &hitPoint) != 0) ||
                ((bgId != BGCHECK_SCENE) && ((dyna = DynaPoly_GetActor(&play->colCtx, bgId)) != NULL) &&
                 (dyna->actor.id == ACTOR_BG_BDAN_OBJECTS) && (dyna->actor.params == 0))) {
                hit = false;
            } else {
                CollisionCheck_SpawnShieldParticlesMetal(play, &hitPoint);
            }
        }
        if (hit) {
            this->actor.world.rot.x = -this->actor.world.rot.x;
            this->actor.world.rot.y += 0x8000;
            this->moveTo = &player->actor;
            this->returnTimer = 0;
        }
    }

    // Coming back: caught within 40 units of Link.
    if (this->returnTimer <= 16) {
        if (&player->actor != this->moveTo) {
            if (this->moveTo == NULL) {
                this->comboTurn = 8;
            }
            this->moveTo = &player->actor;
        }
        if (Math_Vec3f_DistXYZ(&this->actor.world.pos, &player->actor.focus.pos) < 40.0f) {
            target = this->grabbed;
            if (target != NULL) {
                Math_Vec3f_Copy(&target->world.pos, &player->actor.world.pos);
                if (target->id == ACTOR_EN_ITEM00) {
                    target->gravity = -0.9f;
                    target->bgCheckFlags &= ~(BGCHECKFLAG_GROUND | BGCHECKFLAG_GROUND_TOUCH);
                } else {
                    target->flags &= ~ACTOR_FLAG_HOOKSHOT_ATTACHED;
                }
            }
            Actor_Kill(&this->actor);
            return;
        }
    }

    target = this->grabbed;
    if (target != NULL) {
        if (target->update == NULL) {
            this->grabbed = NULL;
        } else {
            Math_Vec3f_Copy(&target->world.pos, &this->actor.world.pos);
        }
    }
}
#endif

void EnBoom_Fly(EnBoom* this, PlayState* play) {
    Actor* target;
    Player* player;
    s32 collided;
    s16 yawTarget;
    s16 yawDiff;
    s16 pitchTarget;
    s16 pitchDiff;
    s32 pad1;
    f32 distXYZScale;
    f32 distFromLink;
    DynaPolyActor* hitActor;
    s32 hitDynaID;
    Vec3f hitPoint;
    s32 pad2;

    player = GET_PLAYER(play);
    target = this->moveTo;

    // If the boomerang is moving toward a targeted actor, handle setting the proper x and y angle to fly toward it.
    if (target != NULL) {
        yawTarget = Actor_WorldYawTowardPoint(&this->actor, &target->focus.pos);
        yawDiff = this->actor.world.rot.y - yawTarget;

        pitchTarget = Actor_WorldPitchTowardPoint(&this->actor, &target->focus.pos);
        pitchDiff = this->actor.world.rot.x - pitchTarget;

        distXYZScale = (200.0f - Math_Vec3f_DistXYZ(&this->actor.world.pos, &target->focus.pos)) * 0.005f;
        if (distXYZScale < 0.12f) {
            distXYZScale = 0.12f;
        }

        if ((target != &player->actor) && ((target->update == NULL) || (ABS(yawDiff) > 0x4000))) {
            //! @bug  This condition is why the boomerang will randomly fly off in a the down left direction sometimes.
            //      If the actor targetted is not Link and the difference between the 2 y angles is greater than 0x4000,
            //      the moveTo pointer is nulled and it flies off in a seemingly random direction.
            this->moveTo = NULL;
        } else {
            Math_ScaledStepToS(&this->actor.world.rot.y, yawTarget, (s16)(ABS(yawDiff) * distXYZScale));
            Math_ScaledStepToS(&this->actor.world.rot.x, pitchTarget, (s16)(ABS(pitchDiff) * distXYZScale));
        }
    }

    // Set xyz speed, move forward, and play the boomerang sound
    Actor_SetProjectileSpeed(&this->actor, 12.0f);
    Actor_MoveXZGravity(&this->actor);
    Actor_PlaySfx_Flagged(&this->actor, NA_SE_IT_BOOMERANG_FLY - SFX_FLAG);

    // If the boomerang collides with EnItem00 or a Skulltula token, set grabbed pointer to pick it up
    collided = this->collider.base.atFlags & AT_HIT;
    collided = !!(collided);
    if (collided) {
        if (((this->collider.base.at->id == ACTOR_EN_ITEM00) || (this->collider.base.at->id == ACTOR_EN_SI))) {
            this->grabbed = this->collider.base.at;
            if (this->collider.base.at->id == ACTOR_EN_SI) {
                this->collider.base.at->flags |= ACTOR_FLAG_HOOKSHOT_ATTACHED;
            }
        }
    }

    // Decrement the return timer and check if it's 0. If it is, check if Link can catch it and handle accordingly.
    // Otherwise handle grabbing and colliding.
    if (DECR(this->returnTimer) == 0 || player->boomerangQuickRecall) {
        distFromLink = Math_Vec3f_DistXYZ(&this->actor.world.pos, &player->actor.focus.pos);
        this->moveTo = &player->actor;

        // If the boomerang is less than 40 units away from Link, he can catch it.
        if (distFromLink < 40.0f || player->boomerangQuickRecall) {
            target = this->grabbed;
            if (target != NULL) {
                Math_Vec3f_Copy(&target->world.pos, &player->actor.world.pos);

                // If the grabbed actor is EnItem00 (HP/Key etc) set gravity and flags so it falls in front of Link.
                // Otherwise if it's a Skulltula Token, just set flags so he collides with it to collect it.
                if (target->id == ACTOR_EN_ITEM00) {
                    target->gravity = -0.9f;
                    target->bgCheckFlags &= ~0x03;
                } else {
                    target->flags &= ~ACTOR_FLAG_HOOKSHOT_ATTACHED;
                }
            }
            // Set player flags and kill the boomerang beacause Link caught it.
            player->stateFlags1 &= ~PLAYER_STATE1_BOOMERANG_THROWN;
            player->boomerangQuickRecall = false;
            Actor_Kill(&this->actor);
        }
    } else {
        collided = (this->collider.base.atFlags & AT_HIT);
        collided = (!!(collided));
        if (collided) {
            // Copy the position from the prevous frame to the boomerang to start the bounce back.
            Math_Vec3f_Copy(&this->actor.world.pos, &this->actor.prevPos);
        } else {
            collided = BgCheck_EntityLineTest1(&play->colCtx, &this->actor.prevPos, &this->actor.world.pos, &hitPoint,
                                               &this->actor.wallPoly, true, true, true, true, &hitDynaID);

            if (collided) {
                // If the boomerang collides with something and it's is a Jabu Object actor with params equal to 0, then
                // set collided to 0 so that the boomerang will go through the wall.
                // Otherwise play a clank sound and keep collided set to bounce back.
                if (func_8002F9EC(play, &this->actor, this->actor.wallPoly, hitDynaID, &hitPoint) != 0 ||
                    (hitDynaID != BGCHECK_SCENE && ((hitActor = DynaPoly_GetActor(&play->colCtx, hitDynaID)) != NULL) &&
                     hitActor->actor.id == ACTOR_BG_BDAN_OBJECTS && hitActor->actor.params == 0)) {
                    collided = false;
                } else {
                    CollisionCheck_SpawnShieldParticlesMetal(play, &hitPoint);
                }
            }
        }

        // If the boomerang needs to bounce back, set x and y angle accordingly.
        // Set timer to 0 and set return actor to player so it goes back to Link.
        if (collided) {
            this->actor.world.rot.x = -this->actor.world.rot.x;
            this->actor.world.rot.y += 0x8000;
            this->moveTo = &player->actor;
            this->returnTimer = 0;
        }
    }

    // If the actor the boomerang is holding has a null update function, set grabbed to null.
    // Otherwise, copy the position from the boomerang to the actor to move it.
    target = this->grabbed;
    if (target != NULL) {
        if (target->update == NULL) {
            this->grabbed = NULL;
        } else {
            Math_Vec3f_Copy(&target->world.pos, &this->actor.world.pos);
        }
    }
}

void EnBoom_Update(Actor* thisx, PlayState* play) {
    EnBoom* this = (EnBoom*)thisx;
    Player* player = GET_PLAYER(play);

    if (!(player->stateFlags1 & PLAYER_STATE1_IN_CUTSCENE)) {
        this->actionFunc(this, play);
#ifdef COMBO_BUILD
        // MM EnBoom_Update: a pair of fins is looked at between them; the right one spins the other way.
        if (this->comboZoraFin != 0) {
            Actor* other = (this->actor.child != NULL) ? this->actor.child : this->actor.parent;

            if (other != NULL) {
                this->actor.focus.pos.x = (this->actor.world.pos.x + other->world.pos.x) * 0.5f;
                this->actor.focus.pos.y = (this->actor.world.pos.y + other->world.pos.y) * 0.5f;
                this->actor.focus.pos.z = (this->actor.world.pos.z + other->world.pos.z) * 0.5f;
            } else {
                Actor_SetFocus(&this->actor, 0.0f);
            }
            this->activeTimer += (this->comboZoraFin == 1) ? 1 : -1;
            return;
        }
#endif
        Actor_SetFocus(&this->actor, 0.0f);
        this->activeTimer = this->activeTimer + 1;
    }
}

void EnBoom_Draw(Actor* thisx, PlayState* play) {
    static Vec3f sMultVec1 = { -960.0f, 0.0f, 0.0f };
    static Vec3f sMultVec2 = { 960.0f, 0.0f, 0.0f };
    EnBoom* this = (EnBoom*)thisx;
    Vec3f vec1;
    Vec3f vec2;

    OPEN_DISPS(play->state.gfxCtx);

    Matrix_RotateY(this->actor.world.rot.y * (M_PI / 0x8000), MTXMODE_APPLY);
#ifdef COMBO_BUILD
    // MM: the left fin tilts the other way
    Matrix_RotateZ(((this->comboZoraFin == 1) ? -0x1F40 : 0x1F40) * (M_PI / 0x8000), MTXMODE_APPLY);
#else
    Matrix_RotateZ(0x1F40 * (M_PI / 0x8000), MTXMODE_APPLY);
#endif
    Matrix_RotateX(this->actor.world.rot.x * (M_PI / 0x8000), MTXMODE_APPLY);
    Matrix_MultVec3f(&sMultVec1, &vec1);
    Matrix_MultVec3f(&sMultVec2, &vec2);

    if (func_80090480(play, &this->collider, &this->boomerangInfo, &vec1, &vec2) != 0) {
        EffectBlure_AddVertex(Effect_GetByIndex(this->effectIndex), &vec1, &vec2);
    }

    Gfx_SetupDL_25Opa(play->state.gfxCtx);
    Matrix_RotateY((this->activeTimer * 12000) * (M_PI / 0x8000), MTXMODE_APPLY);

    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
#ifdef COMBO_BUILD
    if (this->comboZoraFin != 0) {
        gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sComboZoraFinDLs[this->comboZoraFin - 1]);
    } else
#endif
        gSPDisplayList(POLY_OPA_DISP++, gBoomerangRefDL);

    CLOSE_DISPS(play->state.gfxCtx);
}
