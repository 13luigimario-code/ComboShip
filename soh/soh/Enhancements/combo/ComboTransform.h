// ComboShip (transformation masks in OOT, stage 1): Majora's Mask's Deku, Goron, Zora and Fierce Deity Link as Ocarina
// of Time's player. See ComboTransform.cpp and docs/deviations/rando.md. C ABI: the decomp C files (z_player.c,
// z_player_lib.c) call it from small COMBO_BUILD-guarded hooks.
#ifndef COMBO_TRANSFORM_H
#define COMBO_TRANSFORM_H

#ifdef COMBO_BUILD

#ifdef __cplusplus
extern "C" {
#endif

struct PlayState;
struct Player;
struct Actor;
struct PlayerAgeProperties;

typedef enum ComboForm {
    COMBO_FORM_HUMAN,
    COMBO_FORM_DEKU,
    COMBO_FORM_GORON,
    COMBO_FORM_ZORA,
    COMBO_FORM_FIERCE_DEITY,
    COMBO_FORM_MAX
} ComboForm;

// Playing a transformation mask's instrument (z_player.c's ocarina action and z_player_lib.c's drawing): MM keeps
// these in Player fields OOT's Player doesn't have (unk_AF0, unk_B10, unk_B86, unk_B8A).
typedef struct ComboInstrumentState {
    float pipeScale[5]; // Deku: each pipe's size, swelling when its note plays (MM arr_AF0[1..5])
    float drumBase[3];  // Goron: the drums' size while they come out and during a played song (MM unk_AF0[1])
    float drumFrame[5]; // Goron: each drum's hit, as a frame of its swell and of the arm's hit animation (unk_B10)
    short drumArm[2];   // Goron: the drum each arm is hitting, or -1 (MM unk_B86)
    short strum[2];     // Zora: the strumming hand's swing (MM unk_B86)
    short strumTimer;   // Zora: frames left of strumming (MM unk_B8A)
    short lastStaffPos; // the playing staff's note count, to spot each new note
} ComboInstrumentState;
ComboInstrumentState* Combo_Transform_InstrumentState(void);

// Deku Link's launch and glide (z_player.c's Combo_Player_Action_DekuFly and z_player_lib.c's drawing): MM's
// Player_Action_94 state, kept in Player fields OOT's Player doesn't have. Cleared whenever Link's action changes, as
// MM's Player_SetAction clears them.
typedef struct ComboDekuFlyState {
    unsigned char rising;   // launched and still going up (MM PLAYER_STATE3_200)
    unsigned char gliding;  // hanging from the propellers (MM PLAYER_STATE3_2000)
    unsigned char sparkles; // MM unk_B66: the propellers' sparkles build up with their spin
    short spinSpeed;        // the propellers' spin speed (MM unk_B86[1])
    short spinAngle;        // the propellers' angle (MM unk_B8A)
    short lean;             // forward lean from the stick, which also swings the arms (MM unk_B8C)
    short roll;             // roll into turns (MM unk_B8E)
    short swing[2];         // the body's pendulum swing under the propellers (MM unk_B90, unk_B94)
    float swingVel[2];      // (MM unk_B10[0], unk_B10[2])
    float start[3];         // where the glide started, which limits its distance (MM unk_AF0[0])
    void* nut;              // the Deku Nut dropped with B, until it's gone (MM zoraBoomerangActor)
} ComboDekuFlyState;
ComboDekuFlyState* Combo_Transform_DekuFlyState(void);

enum {
    COMBO_DEKUFLY_ANIM_LAUNCH,   // pn_kakku: launched, then opening the propellers
    COMBO_DEKUFLY_ANIM_LET_GO,   // pn_kakkufinish: A lets go of them
    COMBO_DEKUFLY_ANIM_RUN_OUT,  // pn_rakkafinish: the glide has run its course
    COMBO_DEKUFLY_ANIM_STRUGGLE, // pn_batabata: struggling to stay up near its end
};
// MM's animations for Deku Link's launch and glide (routed to MM's archive).
void* Combo_Transform_DekuFlyAnim(int which);
enum {
    COMBO_DEKUFLY_DL_STEM_LEFT,     // object_link_nuts_DL_008760 (MM D_801C0B14)
    COMBO_DEKUFLY_DL_STEM_RIGHT,    // object_link_nuts_DL_008660
    COMBO_DEKUFLY_DL_FLOWER_CLOSED, // gLinkDekuClosedFlowerDL
    COMBO_DEKUFLY_DL_FLOWER_OPEN,   // gLinkDekuOpenFlowerDL
    COMBO_DEKUFLY_DL_PETAL,         // object_link_nuts_DL_008860: the petals shed on landing
};
// MM's models for Deku Link's propellers (routed to MM's archive).
void* Combo_Transform_DekuFlyDL(int which);

enum {
    COMBO_INSTRUMENT_ANIM_START, // MM D_8085D17C: getting the instrument out (played backwards to put it away)
    COMBO_INSTRUMENT_ANIM_PLAY,  // MM D_8085D190: playing
    COMBO_INSTRUMENT_ANIM_WAIT,  // Goron: pg_gakkiwait, between drum hits
    COMBO_INSTRUMENT_ANIM_HIT,   // Goron: the arm's hit for each ocarina button (+ OCARINA_BTN_*, MM D_8085D714)
};
// MM's animation for the current form's instrument, or NULL when Link plays OOT's ocarina (human, Fierce Deity).
void* Combo_Transform_InstrumentAnim(int which);
// MM's display list for the current form's instrument: Deku pipes (0: the mouthpiece, 1-5 the pipes), Goron drums (0:
// the frame, 1-5 the drums), Zora (0: the guitar in his left hand, 1: the strumming hand). NULL past the end.
void* Combo_Transform_InstrumentDL(int index);

// Link's form (COMBO_FORM_*). Kept across scenes; back to human on file load.
int Combo_Transform_Form(void);
// The actor is OOT's Link (not Dark Link, which shares the player code) and he is transformed.
int Combo_Transform_IsTransformed(struct Player* player);
// B holds a minigame's own item (the Shooting Gallery's bow or slingshot, Bombchu Bowling's chus, the Fishing Pond's
// rod), which a form uses as human Link does instead of his own B (returns that item, or 0).
int Combo_Transform_MinigameBItem(void);
// Player_Init / Player_InitCommon: the skeleton and body measurements for Link's form (the age's own for human Link
// and any other player-like actor).
void* Combo_Transform_Skeleton(struct Player* player, void* ageSkeleton);
struct PlayerAgeProperties* Combo_Transform_AgeProperties(struct Player* player, struct PlayerAgeProperties* age);
// Player_OverrideLimbDrawGameplayCommon, root limb: scales the animation's root motion for the form, as MM does.
// Returns 1 when it handled the root (the age's own scaling must then be skipped).
int Combo_Transform_ScaleRoot(struct Player* player, void* pos, int moveFlags); // pos: Vec3f*
// Player_AdjustLeg (foot IK): the form's leg lengths and IK constants (MM z_player_lib.c D_801C08C0 .. D_801C0938),
// written over the age's when Link is transformed.
void Combo_Transform_LegIK(struct Player* player, float* thigh, float* shin, float* thighSq, float* ikOffset,
                           float* footHeight);
// Player sounds while transformed: MM's for the form, through MM's engine (ComboMmSfx.cpp). voiceId is OOT's base
// voice id (before the age's offset), floorId OOT's base floor sound (before the floor's and age's offsets);
// footstepPitch < 0 for anything but a footstep. Return 1 if they played the sound (the caller then plays nothing).
int Combo_Transform_PlayVoice(struct Player* player, unsigned short voiceId);
// Stops the form's MM version of one of Link's voice lines (OOT's base voice id), as OOT stops its own.
void Combo_Transform_StopVoice(struct Player* player, unsigned short voiceId);
int Combo_Transform_PlayFloorSfx(struct Player* player, unsigned short floorId, float footstepPitch);
// Any other MM sound, at Link (followPlayer 1) or centered.
int Combo_Transform_PlayMmSfx(struct Player* player, unsigned short mmSfxId, int followPlayer);
// Knob doors (z_player.c): the form's own door animation (pulling: left; pushing: right), or NULL for human Link.
// *adultDoor is set to the door swing that matches the form's size (Deku: child's; the others: adult's).
void* Combo_Transform_DoorAnim(struct Player* player, int left, int* adultDoor);
// Player_SetBootData: the form's 18 MM movement values (MM D_801BFE14 row, MM's REG order: REG(19), 30, 32, 34, 35,
// 36, 37, 38, 39, 43, 45, 68, 69, IREG(66..69), MREG(95)), or NULL for human Link.
const short* Combo_Transform_BootData(struct Player* player);
// Player_DrawImpl, after OOT's eye and mouth segments: the form's own (Goron and Zora faces are textures).
void Combo_Transform_SetupDraw(struct PlayState* play, void* playerData, int eyeIndex, int mouthIndex);
// Actor_Draw (defined in z_player.c): Deku Link is spinning (the spin action or the last water hop's spin), so frame
// interpolation should follow turns wider than 90 degrees (2ship does the same).
int Combo_Player_IsDekuSpinning(struct Player* player);
// Deku Link's launch, hitting on its way up (z_player.c).
int Combo_Player_IsDekuLaunching(struct Player* player);
// Goron Link's spiked roll (z_player.c; MM PLAYER_STATE3_80000), which has MM's dash camera (z_camera.c).
int Combo_Player_IsGoronSpiked(struct Player* player);
// ComboShip (transformation masks): Zora Link's dive (B swimming: down to the bottom, MM PLAYER_BOOTS_ZORA_UNDERWATER,
// carried by OOT's Iron Boots state; z_player_lib.c).
int Combo_Player_IsZoraDiving(struct Player* player);
// The boots Link moves on: the equipped ones, or none on a form (MM: the forms wear no boots; z_player_lib.c).
int Combo_Player_EquippedBoots(struct Player* player);
// ... and his fast swim's body roll (and its speed), while it's on (z_player.c).
int Combo_Player_ZoraSwimRoll(struct Player* player, short* roll, short* rollSpeed);
// Do actions past OOT's (DO_ACTION_MAX), shown with MM's labels (z_parameter.c Interface_LoadActionLabel).
#define COMBO_DO_ACTION_MM_SURFACE 0x80
#define COMBO_DO_ACTION_MM_SWIM 0x81

// ComboShip (transformation masks): the craters Goron Link's pound and punches leave (MM En_Test,
// ComboGoronCrater.c), owned by Player: reset on his init, updated and drawn with him.
void Combo_Crater_Reset(void);
void Combo_Crater_SpawnOnFloor(struct PlayState* play, const void* pos);                  // pos: Vec3f*
void Combo_Crater_SpawnOnSurface(struct PlayState* play, const void* pos, void* colPoly); // CollisionPoly*
void Combo_Crater_Update(void);
void Combo_Crater_Draw(struct PlayState* play);
// One of MM's animated materials ("__OTR__@mm:" path) at a step, its segments set on both buffers (ComboGoronCrater.c).
void Combo_MmMatAnim_Draw(struct PlayState* play, const char* path, unsigned int step);
// Zora Link's electric barrier, drawn at the current matrix (z_player.c; nothing when it's off).
void Combo_Player_DrawZoraBarrier(struct PlayState* play, struct Player* player);
// Goron Link rolling, curled up (z_player.c; MM PLAYER_STATE3_1000): B ground-pounds.
int Combo_Player_IsGoronRolling(struct Player* player);
// Which of Goron Link's attacks a hit of his came from (z_player.c; z_collision_check.c reads MM's damage for it).
typedef enum {
    COMBO_GORON_ATTACK_NONE,
    COMBO_GORON_ATTACK_PUNCH,  // MM DMG_GORON_PUNCH
    COMBO_GORON_ATTACK_ROLL,   // MM DMG_NORMAL_ROLL
    COMBO_GORON_ATTACK_SPIKES, // MM DMG_GORON_SPIKES
    COMBO_GORON_ATTACK_POUND,  // MM DMG_GORON_POUND
} ComboGoronAttack;
int Combo_Player_GoronAttack(struct Player* player, const void* hitInfo);
// Which of Zora Link's attacks a hit came from (z_player.c; z_collision_check.c reads MM's damage for it): the
// attacker is the player for his punches and barrier, or the fin he threw (En_Boom).
typedef enum {
    COMBO_ZORA_ATTACK_NONE,
    COMBO_ZORA_ATTACK_PUNCH,   // MM DMG_ZORA_PUNCH
    COMBO_ZORA_ATTACK_FINS,    // MM DMG_ZORA_BOOMERANG
    COMBO_ZORA_ATTACK_BARRIER, // MM DMG_ZORA_BARRIER
} ComboZoraAttack;
int Combo_Player_ZoraAttack(struct Actor* attacker, const void* hitInfo);
// Zora Link swimming fast in the water, not leaping (z_player.c; z_camera.c's Camera_Jump3 uses MM's dash camera).
int Combo_Player_IsZoraFastSwimming(struct Player* player);
// One of Zora Link's two swim fins' trails, an EffectBlure (z_player.c; NULL if there's none).
void* Combo_Player_ZoraFinTrail(int fin);
// code_800EC960.c (OOT's ocarina): MM's instrument for the current form where MM plays one in place of the ocarina
// (Deku pipes, Goron drums, Zora guitar: MM's sPlayerFormOcarinaInstruments), or 0 (human Link and Fierce Deity, whose
// MM instrument is the ocarina, play OOT's).
int Combo_Transform_OcarinaInstrument(void);
// Player_PostLimbDrawGameplay (defined in z_player.c): Deku Link is guarding (playing pn_gurd, either way), so his
// guard's leaves are drawn over his head.
int Combo_Player_IsDekuGuarding(struct Player* player);
// Player_PostLimbDrawGameplay (defined in z_player.c): Deku Link's A spin is under way (MM's PLAYER_STATE3_100000: the
// spin action, its animation still playing), so his hat leaves a trail.
int Combo_Player_IsDekuSpinTrailing(struct Player* player);
// Player_OverrideLimbDrawGameplayCommon (defined in z_player.c): Deku Link's upper body is playing his blow
// (pn_tamahaki), which squashes his head (MM D_801C03C0).
int Combo_Player_IsDekuBlowing(struct Player* player);
// Player_OverrideLimbDrawGameplayCommon (defined in z_player.c): Deku Link is finishing a drink (pn_drinkend), which
// squashes his head (MM D_801C03E0).
int Combo_Player_IsDekuDrinkEnd(struct Player* player);

#ifdef __cplusplus
}
#endif

#endif // COMBO_BUILD
#endif // COMBO_TRANSFORM_H
