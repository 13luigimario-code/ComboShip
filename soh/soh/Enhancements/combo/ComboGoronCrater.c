// ComboShip (transformation masks in OOT): the crater Goron Link's pound and punches leave, MM's En_Test
// (z_en_test.c), which OOT doesn't have (OOT's ACTOR_EN_TEST is the Stalfos). MM spawns it as an actor; here it's a
// small pool owned by Player, updated and drawn with him.
//
// The crater is a keyframe skeleton from MM's gameplay_keep (gGameplayKeepKFSkel_6EB70 / gGameplayKeepKFAnim_6BB0C)
// with an animated material (gameplay_keep_Matanimheader_06B6A0) stepped by its frame, plus 20 flying rocks
// (gameplay_keep_DL_06AB30). OOT has neither MM's keyframe system (c_keyframe.c) nor its animated materials
// (z_scene_proc.c), so the parts En_Test uses are ported here: the flex-skeleton update and draw, and the material
// types. The data comes from MM's own ResourceManager (its keyframe and texture animation factories,
// ResourceMgr_LoadRoutedData); the limbs' display lists are MM's raw Gfx*, drawn inside a gSPComboRMPush("mm")
// bracket so what they reference resolves in MM's archive.
#include <math.h>
#include <string.h>
#include "align_asset_macro.h"
#include "global.h"
#include "soh/ResourceManagerHelpers.h"
#include "soh/Enhancements/combo/ComboTransform.h"

// MM's keyframe data, as 2Ship's factories lay it out (2s2h/resource/type/KeyFrame.h).
typedef struct {
    Gfx* dList;
    u8 numChildren;
    u8 drawFlags;
    u8 callbackIndex;
} ComboKFFlexLimb;

typedef struct {
    u8 limbCount;
    u8 dListCount;
    ComboKFFlexLimb* limbs;
} ComboKFSkeleton;

typedef struct {
    s16 frame;
    s16 value;
    s16 velocity;
} ComboKeyFrame;

typedef struct {
    u16* bitFlags;
    ComboKeyFrame* keyFrames;
    s16* kfNums;
    s16* fixedValues;
    s16 unk_10;
    s16 frameCount;
} ComboKFAnimation;

#define COMBO_KEYFRAME_DRAW_XLU (1 << 0) // MM KEYFRAME_DRAW_XLU

// MM's animated materials, as 2Ship's factory lays them out (2s2h/resource/type/TextureAnimation.h).
typedef struct {
    u8 r, g, b, a, lodFrac;
} ComboF3DPrimColor;

typedef struct {
    u8 r, g, b, a;
} ComboF3DEnvColor;

typedef struct {
    u16 keyFrameLength;
    u16 keyFrameCount;
    ComboF3DPrimColor* primColors;
    ComboF3DEnvColor* envColors;
    u16* keyFrames;
} ComboMatColorParams;

typedef struct {
    s8 xStep;
    s8 yStep;
    u8 width;
    u8 height;
} ComboMatTexScrollParams;

typedef struct {
    u16 keyFrameLength;
    void** textureList;
    u8* textureIndexList;
} ComboMatTexCycleParams;

typedef struct {
    s8 segment;
    s16 type;
    void* params;
} ComboAnimatedMaterial;

static const char sCraterSkel[] = "__OTR__@mm:objects/gameplay_keep/gGameplayKeepKFSkel_6EB70";
static const char sCraterAnim[] = "__OTR__@mm:objects/gameplay_keep/gGameplayKeepKFAnim_6BB0C";
static const char sCraterMatAnim[] = "__OTR__@mm:objects/gameplay_keep/gameplay_keep_Matanimheader_06B6A0";
static const ALIGN_ASSET(2) char sCraterRockDL[] = "__OTR__@mm:objects/gameplay_keep/gameplay_keep_DL_06AB30";

#define COMBO_CRATER_MAX 4
#define COMBO_CRATER_ROCKS 20
#define COMBO_CRATER_JOINTS 12 // MM EnTest jointTable

// MM EnTestStruct: a rock thrown out of the crater.
typedef struct {
    u8 active;
    s32 timer;
    Vec3f pos;
    Vec3f vel;
    Vec3f accel;
    f32 scale;
    Vec3s rot;
    Vec3s rotVel;
} ComboCraterRock;

// MM EnTest (its actor's position, rotation and scale; its KFSkelAnimeFlex's frame control).
typedef struct {
    u8 active;
    Vec3f pos;
    Vec3s rot;
    f32 scale;
    f32 curTime;
    f32 startTime;
    f32 endTime;
    f32 frameCount;
    u8 prevTime;    // MM unk_208
    u8 fade;        // MM unk_209
    u8 rocksThrown; // MM unk_174 & 1
    Vec3s jointTable[COMBO_CRATER_JOINTS];
    ComboCraterRock rocks[COMBO_CRATER_ROCKS];
} ComboCrater;

static ComboCrater sComboCraters[COMBO_CRATER_MAX];
static ComboKFSkeleton* sComboCraterSkel;
static ComboKFAnimation* sComboCraterAnim;
static ComboAnimatedMaterial* sComboCraterMatAnim;

static s32 Combo_Crater_LoadData(void) {
    if (sComboCraterSkel == NULL) {
        sComboCraterSkel = ResourceMgr_LoadRoutedData(sCraterSkel);
        sComboCraterAnim = ResourceMgr_LoadRoutedData(sCraterAnim);
        sComboCraterMatAnim = ResourceMgr_LoadRoutedData(sCraterMatAnim);
    }
    return (sComboCraterSkel != NULL) && (sComboCraterAnim != NULL) &&
           (sComboCraterSkel->limbCount <= (COMBO_CRATER_JOINTS / 3));
}

void Combo_Crater_Reset(void) {
    memset(sComboCraters, 0, sizeof(sComboCraters));
}

// MM func_80862CBC: a rock flies out 20 units from the centre, in a random direction.
static void Combo_Crater_ThrowRock(ComboCrater* crater) {
    s32 i;

    for (i = 0; i < COMBO_CRATER_ROCKS; i++) {
        ComboCraterRock* rock = &crater->rocks[i];

        if (!rock->active) {
            s16 angle = (s16)(s32)(Rand_ZeroOne() * 0xFFFF);
            f32 speed;

            rock->active = true;
            rock->pos.x = (Math_CosS(angle) * 20.0f) + crater->pos.x;
            rock->pos.y = crater->pos.y;
            rock->pos.z = (Math_SinS(angle) * 20.0f) + crater->pos.z;
            speed = Rand_ZeroOne();
            rock->vel.x = Math_CosS(angle) * 13.0f * speed;
            rock->vel.y = (Rand_ZeroOne() * 5.0f) + 8.0f;
            rock->vel.z = (Math_SinS(angle) * 13.0f) * speed;
            rock->accel.x = 0.0f;
            rock->accel.z = 0.0f;
            rock->accel.y = -2.0f;
            rock->scale = (Rand_ZeroOne() * 0.0004f) + 0.0004f;
            rock->rot.x = (s16)(Rand_ZeroOne() * 0x7FFE);
            rock->rot.y = (s16)(Rand_ZeroOne() * 0x7FFE);
            rock->rot.z = (s16)(Rand_ZeroOne() * 0x7FFE);
            rock->rotVel.x = (s16)(Rand_ZeroOne() * 0x2000);
            rock->rotVel.y = (s16)(Rand_ZeroOne() * 0x2000);
            rock->rotVel.z = (s16)(Rand_ZeroOne() * 0x2000);
            rock->timer = 10;
            break;
        }
    }
}

// MM func_80862EDC
static void Combo_Crater_UpdateRocks(ComboCrater* crater) {
    s32 i;

    for (i = 0; i < COMBO_CRATER_ROCKS; i++) {
        ComboCraterRock* rock = &crater->rocks[i];

        if (rock->active) {
            rock->timer--;
            if (rock->timer < 0) {
                rock->active = false;
            }
            rock->pos.x += rock->vel.x;
            rock->pos.y += rock->vel.y;
            rock->pos.z += rock->vel.z;
            rock->vel.x += rock->accel.x;
            rock->vel.y += rock->accel.y;
            rock->vel.z += rock->accel.z;
            rock->rot.x += rock->rotVel.x;
            rock->rot.y += rock->rotVel.y;
            rock->rot.z += rock->rotVel.z;
        }
    }
}

#define COMBO_CB(x) ((x) * (x) * (x))

// MM Keyframe_Interpolate (cKF_HermitCalc)
static f32 Combo_KF_Interpolate(f32 t, f32 delta, f32 x0, f32 x1, f32 v0, f32 v1) {
    f32 px1 = 3.0f * SQ(t) - 2.0f * COMBO_CB(t);
    f32 px0 = 1.0f - px1;
    f32 pv0 = COMBO_CB(t) - 2.0f * SQ(t) + t;
    f32 pv1 = COMBO_CB(t) - SQ(t);

    return px0 * x0 + px1 * x1 + (pv0 * v0 + pv1 * v1) * delta;
}

// MM Keyframe_KeyCalc (cKF_KeyCalc)
static s16 Combo_KF_KeyCalc(s16 kfStart, s16 kfNum, ComboKeyFrame* keyFrames, f32 t) {
    ComboKeyFrame* kf = &keyFrames[kfStart];
    s16 kf1 = 0;
    s16 kf2 = 1;

    if (t <= kf->frame) {
        return kf->value;
    }
    if (kf[kfNum - 1].frame <= t) {
        return kf[kfNum - 1].value;
    }
    while (true) {
        if (t < kf[kf2].frame) {
            f32 delta = (f32)(kf[kf2].frame - kf[kf1].frame);

            if (!IS_ZERO(delta)) {
                return (s16)nearbyint(Combo_KF_Interpolate((t - kf[kf1].frame) / delta, delta * (1.0f / 30),
                                                           kf[kf1].value, kf[kf2].value, kf[kf1].velocity,
                                                           kf[kf2].velocity));
            }
            return kf[kf1].value;
        }
        kf1++;
        kf2++;
    }
}

#define COMBO_KF_FMOD(x, mod) ((x) - ((s32)((x) * (1.0f / (mod))) * (f32)(mod)))

// MM FrameCtrl_PassCheck, for a once-through animation playing forward at speed 1.
static s32 Combo_KF_PassCheck(ComboCrater* crater, f32 t) {
    f32 speed = 1.0f * (30.0f / 20.0f);

    if (t == crater->curTime) {
        return false;
    }
    return (crater->curTime < t) && (t <= crater->curTime + speed);
}

// MM FrameCtrl_Update in KEYFRAME_ANIM_ONCE: whether the animation has ended.
static s32 Combo_KF_FrameUpdate(ComboCrater* crater) {
    s32 done;

    if (crater->curTime == crater->endTime) {
        done = true;
    } else if (Combo_KF_PassCheck(crater, crater->endTime) || Combo_KF_PassCheck(crater, crater->startTime)) {
        crater->curTime = crater->endTime;
        done = true;
    } else {
        done = false;
        crater->curTime += 1.0f * (30.0f / 20.0f);
    }
    if (crater->curTime < 1.0f) {
        crater->curTime = (crater->curTime - 1.0f) + crater->frameCount;
    } else if (crater->frameCount < crater->curTime) {
        crater->curTime = (crater->curTime - crater->frameCount) + 1.0f;
    }
    return done;
}

// MM Keyframe_UpdateFlex (no morph): each limb's scale, rotation and translation at the current time.
static s32 Combo_KF_UpdateFlex(ComboCrater* crater) {
    ComboKFAnimation* anim = sComboCraterAnim;
    s16* out = (s16*)crater->jointTable;
    s32 kfn = 0;
    s32 fixedIndex = 0;
    s32 kfStart = 0;
    s32 limbIndex;
    s32 i;
    s32 j;

    for (limbIndex = 0; limbIndex < sComboCraterSkel->limbCount; limbIndex++) {
        u32 bit = 1 << (3 * 3 - 1);

        for (i = 0; i < 3; i++) {
            for (j = 0; j < 3; j++) {
                if (anim->bitFlags[limbIndex] & bit) {
                    *out = Combo_KF_KeyCalc(kfStart, anim->kfNums[kfn], anim->keyFrames, crater->curTime);
                    kfStart += anim->kfNums[kfn];
                    kfn++;
                } else {
                    *out = anim->fixedValues[fixedIndex];
                    fixedIndex++;
                }
                bit >>= 1;
                if (i == 1) { // tenths of a degree to binary angle
                    *out = (s16)(s32)(COMBO_KF_FMOD(*out * 0.1f, 360) * (0x8000 / 180.0f)); // MM DEG_TO_BINANG
                }
                out++;
            }
        }
    }
    return Combo_KF_FrameUpdate(crater);
}

// MM Keyframe_DrawFlexLimb with En_Test's override (EnTest_OverrideLimbDraw): the dark ring (limb 3) fades out once
// the animation is over.
static void Combo_KF_DrawFlexLimb(PlayState* play, ComboCrater* crater, s32* limbIndex, Mtx** mtxStack) {
    ComboKFFlexLimb* limb = &sComboCraterSkel->limbs[*limbIndex];
    Vec3s* joint = &crater->jointTable[*limbIndex * 3];
    Vec3f scale = { joint[0].x * 0.01f, joint[0].y * 0.01f, joint[0].z * 0.01f };
    Vec3s rot = joint[1];
    Vec3f pos = { joint[2].x, joint[2].y, joint[2].z };
    s32 i;

    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push();
    if (*limbIndex == 3) {
        u8 alpha = (u8)(((20 - crater->fade) * 255.0f) / 20.0f);

        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0x80, 0, 0, 0, alpha);
        gDPSetEnvColor(POLY_XLU_DISP++, 0, 0, 0, alpha);
    }
    Matrix_TranslateRotateZYX(&pos, &rot);
    if ((scale.x != 1.0f) || (scale.y != 1.0f) || (scale.z != 1.0f)) {
        Matrix_Scale(scale.x, scale.y, scale.z, MTXMODE_APPLY);
    }
    if (limb->dList != NULL) {
        Matrix_ToMtx(*mtxStack, __FILE__, __LINE__);
        if (limb->drawFlags & COMBO_KEYFRAME_DRAW_XLU) {
            gSPMatrix(POLY_XLU_DISP++, *mtxStack, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gSPDisplayList(POLY_XLU_DISP++, limb->dList);
        } else {
            gSPMatrix(POLY_OPA_DISP++, *mtxStack, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gSPDisplayList(POLY_OPA_DISP++, limb->dList);
        }
        (*mtxStack)++;
    }
    (*limbIndex)++;
    for (i = 0; i < limb->numChildren; i++) {
        Combo_KF_DrawFlexLimb(play, crater, limbIndex, mtxStack);
    }
    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}

// MM AnimatedMat_SetColor
static void Combo_Mat_SetColor(PlayState* play, s32 segment, ComboF3DPrimColor* prim, ComboF3DEnvColor* env) {
    Gfx* gfx = Graph_Alloc(play->state.gfxCtx, 3 * sizeof(Gfx));

    OPEN_DISPS(play->state.gfxCtx);
    gSPSegment(POLY_OPA_DISP++, segment, (uintptr_t)gfx);
    gSPSegment(POLY_XLU_DISP++, segment, (uintptr_t)gfx);
    gDPSetPrimColor(gfx++, 0, prim->lodFrac, prim->r, prim->g, prim->b, prim->a);
    if (env != NULL) {
        gDPSetEnvColor(gfx++, env->r, env->g, env->b, env->a);
    }
    gSPEndDisplayList(gfx++);
    CLOSE_DISPS(play->state.gfxCtx);
}

static s32 Combo_Mat_Lerp(s32 min, s32 max, f32 norm) {
    return (s32)((max - min) * norm) + min;
}

// MM Scene_LagrangeInterpColor
static u8 Combo_Mat_LagrangeColor(s32 n, f32 x[], f32 fx[], f32 xp) {
    f32 weights[50];
    f32 intp = 0.0f;
    s32 i;
    s32 j;

    for (i = 0; i < n; i++) {
        f32 m = 1.0f;

        for (j = 0; j < n; j++) {
            if (j != i) {
                m *= x[i] - x[j];
            }
        }
        weights[i] = fx[i] / m;
    }
    for (i = 0; i < n; i++) {
        f32 m = 1.0f;

        for (j = 0; j < n; j++) {
            if (j != i) {
                m *= xp - x[j];
            }
        }
        intp += weights[i] * m;
    }
    return (u8)CLAMP((s32)intp, 0, 255);
}

// MM AnimatedMat_DrawMain with a step, to both buffers (AnimatedMat_DrawStep): each entry sets its segment.
static void Combo_Mat_DrawStep(PlayState* play, ComboAnimatedMaterial* mat, s32 step) {
    s32 segment;

    if ((mat == NULL) || (mat->segment == 0)) {
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    do {
        s32 seg;

        segment = mat->segment;
        seg = ABS(segment) + 7;
        switch (mat->type) {
            case 0: { // texture scroll
                ComboMatTexScrollParams* p = mat->params;
                Gfx* dl = Gfx_TexScrollEx(play->state.gfxCtx, p->xStep * step, -(p->yStep * step), p->width, p->height,
                                          p->xStep, -(p->yStep));

                gSPSegment(POLY_OPA_DISP++, seg, (uintptr_t)dl);
                gSPSegment(POLY_XLU_DISP++, seg, (uintptr_t)dl);
                break;
            }
            case 1: { // two-layer texture scroll
                ComboMatTexScrollParams* p = mat->params;
                Gfx* dl = Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, p[0].xStep * step, -(p[0].yStep * step), p[0].width,
                                             p[0].height, 1, p[1].xStep * step, -(p[1].yStep * step), p[1].width,
                                             p[1].height, p[0].xStep, -(p[0].yStep), p[1].xStep, -(p[1].yStep));

                gSPSegment(POLY_OPA_DISP++, seg, (uintptr_t)dl);
                gSPSegment(POLY_XLU_DISP++, seg, (uintptr_t)dl);
                break;
            }
            case 2: { // colour key frames, no interpolation
                ComboMatColorParams* p = mat->params;
                s32 cur = step % p->keyFrameLength;

                Combo_Mat_SetColor(play, seg, &p->primColors[cur], (p->envColors != NULL) ? &p->envColors[cur] : NULL);
                break;
            }
            case 3: { // colour key frames, linear
                ComboMatColorParams* p = mat->params;
                s32 cur = step % p->keyFrameLength;
                u16* keyFrames = p->keyFrames + 1;
                s32 i = 1;
                f32 norm;
                ComboF3DPrimColor* primMax;
                ComboF3DPrimColor* primMin;
                ComboF3DPrimColor prim;
                ComboF3DEnvColor env;

                while (p->keyFrameCount > i) {
                    if (cur < *keyFrames) {
                        break;
                    }
                    i++;
                    keyFrames++;
                }
                norm = (f32)(cur - keyFrames[-1]) / (f32)(keyFrames[0] - keyFrames[-1]);
                primMax = &p->primColors[i];
                primMin = primMax - 1;
                prim.r = Combo_Mat_Lerp(primMin->r, primMax->r, norm);
                prim.g = Combo_Mat_Lerp(primMin->g, primMax->g, norm);
                prim.b = Combo_Mat_Lerp(primMin->b, primMax->b, norm);
                prim.a = Combo_Mat_Lerp(primMin->a, primMax->a, norm);
                prim.lodFrac = Combo_Mat_Lerp(primMin->lodFrac, primMax->lodFrac, norm);
                if (p->envColors != NULL) {
                    ComboF3DEnvColor* envMax = &p->envColors[i];
                    ComboF3DEnvColor* envMin = envMax - 1;

                    env.r = Combo_Mat_Lerp(envMin->r, envMax->r, norm);
                    env.g = Combo_Mat_Lerp(envMin->g, envMax->g, norm);
                    env.b = Combo_Mat_Lerp(envMin->b, envMax->b, norm);
                    env.a = Combo_Mat_Lerp(envMin->a, envMax->a, norm);
                }
                Combo_Mat_SetColor(play, seg, &prim, (p->envColors != NULL) ? &env : NULL);
                break;
            }
            case 4: { // colour key frames, Lagrange interpolation
                ComboMatColorParams* p = mat->params;
                f32 cur = (f32)(step % p->keyFrameLength);
                s32 n = MIN(p->keyFrameCount, 50);
                f32 x[50];
                f32 fx[9][50];
                ComboF3DPrimColor prim;
                ComboF3DEnvColor env;
                s32 i;

                for (i = 0; i < n; i++) {
                    x[i] = p->keyFrames[i];
                    fx[0][i] = p->primColors[i].r;
                    fx[1][i] = p->primColors[i].g;
                    fx[2][i] = p->primColors[i].b;
                    fx[3][i] = p->primColors[i].a;
                    fx[4][i] = p->primColors[i].lodFrac;
                    if (p->envColors != NULL) {
                        fx[5][i] = p->envColors[i].r;
                        fx[6][i] = p->envColors[i].g;
                        fx[7][i] = p->envColors[i].b;
                        fx[8][i] = p->envColors[i].a;
                    }
                }
                prim.r = Combo_Mat_LagrangeColor(n, x, fx[0], cur);
                prim.g = Combo_Mat_LagrangeColor(n, x, fx[1], cur);
                prim.b = Combo_Mat_LagrangeColor(n, x, fx[2], cur);
                prim.a = Combo_Mat_LagrangeColor(n, x, fx[3], cur);
                prim.lodFrac = Combo_Mat_LagrangeColor(n, x, fx[4], cur);
                if (p->envColors != NULL) {
                    env.r = Combo_Mat_LagrangeColor(n, x, fx[5], cur);
                    env.g = Combo_Mat_LagrangeColor(n, x, fx[6], cur);
                    env.b = Combo_Mat_LagrangeColor(n, x, fx[7], cur);
                    env.a = Combo_Mat_LagrangeColor(n, x, fx[8], cur);
                }
                Combo_Mat_SetColor(play, seg, &prim, (p->envColors != NULL) ? &env : NULL);
                break;
            }
            case 5: { // texture cycle: MM-relative texture paths, resolved inside the "mm" bracket
                ComboMatTexCycleParams* p = mat->params;
                void* tex = p->textureList[p->textureIndexList[step % p->keyFrameLength]];

                gSPSegment(POLY_OPA_DISP++, seg, (uintptr_t)tex);
                gSPSegment(POLY_XLU_DISP++, seg, (uintptr_t)tex);
                break;
            }
            default:
                break;
        }
        mat++;
    } while (segment >= 0);
    CLOSE_DISPS(play->state.gfxCtx);
}

// Any of MM's animated materials (an "__OTR__@mm:" path) at a step, for others' use (Zora Link's barrier).
void Combo_MmMatAnim_Draw(PlayState* play, const char* path, u32 step) {
    Combo_Mat_DrawStep(play, ResourceMgr_LoadRoutedData(path), (s32)step);
}

// MM's crater actor spawned at pos: on the floor below (MM EnTest_Init with params 0: the pound) when floorAlign,
// otherwise as given (params > 0: the punch, tilted to the wall it hit), at the given scale.
static void Combo_Crater_Spawn(PlayState* play, Vec3f* pos, Vec3s* rot, f32 scale) {
    ComboCrater* crater = NULL;
    s32 i;

    if (!Combo_Crater_LoadData()) {
        return;
    }
    for (i = 0; i < COMBO_CRATER_MAX; i++) {
        if (!sComboCraters[i].active) {
            crater = &sComboCraters[i];
            break;
        }
    }
    if (crater == NULL) { // all in use: the oldest makes way (MM's actor list has no limit)
        crater = &sComboCraters[0];
        for (i = 1; i < COMBO_CRATER_MAX; i++) {
            if (sComboCraters[i].curTime > crater->curTime) {
                crater = &sComboCraters[i];
            }
        }
    }
    memset(crater, 0, sizeof(ComboCrater));
    crater->active = true;
    crater->pos = *pos;
    crater->rot = *rot;
    crater->scale = scale;
    // MM Keyframe_FlexPlayOnce, then curTime = 9
    crater->startTime = 1.0f;
    crater->frameCount = sComboCraterAnim->frameCount;
    crater->endTime = crater->frameCount;
    crater->curTime = 9.0f;
}

// The pound (MM func_80857AEC: params 0): on the floor under Goron Link, tilted to it.
void Combo_Crater_SpawnOnFloor(PlayState* play, const void* posArg) {
    CollisionPoly* poly = NULL;
    s32 bgId;
    Vec3f checkPos = *(const Vec3f*)posArg;
    f32 floorY;
    f32 nx;
    f32 ny;
    f32 nz;
    f32 yz;
    f32 cosX;
    f32 sinX;
    MtxF mf;
    Vec3s rot;

    checkPos.y += 10.0f;
    floorY = BgCheck_EntityRaycastFloor3(&play->colCtx, &poly, &bgId, &checkPos);
    if ((poly == NULL) || (floorY == BGCHECK_Y_MIN)) {
        return;
    }
    checkPos.y = floorY;

    // MM func_800C0094: the floor's orientation as a matrix
    nx = COLPOLY_GET_NORMAL(poly->normal.x);
    ny = COLPOLY_GET_NORMAL(poly->normal.y);
    nz = COLPOLY_GET_NORMAL(poly->normal.z);
    yz = sqrtf(SQ(ny) + SQ(nz));
    if (!IS_ZERO(yz)) {
        cosX = ny / yz;
        sinX = nz / yz;
    } else {
        cosX = 1.0f;
        sinX = 0.0f;
    }
    mf.xx = yz;
    mf.yx = -nx * cosX;
    mf.zx = -nx * sinX;
    mf.xy = nx;
    mf.yy = ny;
    mf.zy = nz;
    mf.xz = 0.0f;
    mf.yz = -sinX;
    mf.zz = cosX;
    mf.xw = checkPos.x;
    mf.yw = checkPos.y;
    mf.zw = checkPos.z;
    mf.wx = mf.wy = mf.wz = 0.0f;
    mf.ww = 1.0f;
    Matrix_MtxFToYXZRotS(&mf, &rot, true);
    Combo_Crater_Spawn(play, &checkPos, &rot, 0.01f);
}

// The punch into a wall or the floor (MM func_808401F4: params 500, scale 0.005), tilted to the surface hit.
void Combo_Crater_SpawnOnSurface(PlayState* play, const void* posArg, void* colPoly) {
    Vec3f pos = *(const Vec3f*)posArg;
    CollisionPoly* poly = colPoly;
    f32 nx = COLPOLY_GET_NORMAL(poly->normal.x);
    f32 ny = COLPOLY_GET_NORMAL(poly->normal.y);
    f32 nz = COLPOLY_GET_NORMAL(poly->normal.z);
    f32 yz = sqrtf(SQ(ny) + SQ(nz));
    f32 cosX = 1.0f;
    f32 sinX = 0.0f;
    MtxF mf;
    Vec3s rot;

    if (!IS_ZERO(yz)) {
        cosX = ny / yz;
        sinX = nz / yz;
    }
    mf.xx = yz;
    mf.yx = -nx * cosX;
    mf.zx = -nx * sinX;
    mf.xy = nx;
    mf.yy = ny;
    mf.zy = nz;
    mf.xz = 0.0f;
    mf.yz = -sinX;
    mf.zz = cosX;
    mf.xw = pos.x;
    mf.yw = pos.y;
    mf.zw = pos.z;
    mf.wx = mf.wy = mf.wz = 0.0f;
    mf.ww = 1.0f;
    Matrix_MtxFToYXZRotS(&mf, &rot, true);
    Combo_Crater_Spawn(play, &pos, &rot, 500 / 100000.0f);
}

// MM EnTest_Update: the crater opens, throws its rocks two frames in, and fades over 20 frames once it's open.
void Combo_Crater_Update(void) {
    s32 i;

    for (i = 0; i < COMBO_CRATER_MAX; i++) {
        ComboCrater* crater = &sComboCraters[i];

        if (!crater->active) {
            continue;
        }
        crater->prevTime = (u8)crater->curTime;
        if (Combo_KF_UpdateFlex(crater)) {
            crater->fade++;
            if (crater->fade > 20) {
                crater->active = false;
                continue;
            }
        }
        if ((crater->prevTime >= 2) && !crater->rocksThrown) {
            s32 j;

            crater->rocksThrown = true;
            for (j = 0; j < COMBO_CRATER_ROCKS; j++) {
                Combo_Crater_ThrowRock(crater);
            }
        }
        Combo_Crater_UpdateRocks(crater);
    }
}

// MM EnTest_Draw and func_80863048
void Combo_Crater_Draw(PlayState* play) {
    s32 i;

    if (sComboCraterSkel == NULL) {
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    Matrix_Push(); // Player_Draw's own transform (Actor_Draw's) stays for Link
    for (i = 0; i < COMBO_CRATER_MAX; i++) {
        ComboCrater* crater = &sComboCraters[i];
        Mtx* mtxStack;
        s32 limbIndex = 0;
        s32 step;
        s32 j;

        if (!crater->active) {
            continue;
        }
        step = MIN(crater->prevTime - 1, 29);
        mtxStack = Graph_Alloc(play->state.gfxCtx, sComboCraterSkel->dListCount * sizeof(Mtx));
        if (mtxStack == NULL) {
            continue;
        }
        Combo_Mat_DrawStep(play, sComboCraterMatAnim, step);

        // MM Actor_Draw's transform
        Matrix_SetTranslateRotateYXZ(crater->pos.x, crater->pos.y, crater->pos.z, &crater->rot);
        Matrix_Scale(crater->scale, crater->scale, crater->scale, MTXMODE_APPLY);

        Gfx_SetupDL_25Xlu(play->state.gfxCtx);
        gSPComboRMPush(POLY_OPA_DISP++, "mm");
        gSPComboRMPush(POLY_XLU_DISP++, "mm");
        gSPSegment(POLY_OPA_DISP++, 0x0D, (uintptr_t)mtxStack);
        gSPSegment(POLY_XLU_DISP++, 0x0D, (uintptr_t)mtxStack);
        Combo_KF_DrawFlexLimb(play, crater, &limbIndex, &mtxStack);
        gSPComboRMPop(POLY_OPA_DISP++);
        gSPComboRMPop(POLY_XLU_DISP++);

        Gfx_SetupDL_25Opa(play->state.gfxCtx);
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0x80, 255, 255, 255, 255);
        gDPSetEnvColor(POLY_OPA_DISP++, 255, 255, 255, 255);
        for (j = 0; j < COMBO_CRATER_ROCKS; j++) {
            ComboCraterRock* rock = &crater->rocks[j];

            if (!rock->active) {
                continue;
            }
            Matrix_Translate(rock->pos.x, rock->pos.y, rock->pos.z, MTXMODE_NEW);
            Matrix_RotateZYX(rock->rot.x, rock->rot.y, rock->rot.z, MTXMODE_APPLY);
            Matrix_Scale(rock->scale, rock->scale, rock->scale, MTXMODE_APPLY);
            gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(play->state.gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gSPDisplayList(POLY_OPA_DISP++, (Gfx*)sCraterRockDL);
        }
    }
    Matrix_Pop();
    CLOSE_DISPS(play->state.gfxCtx);
}
