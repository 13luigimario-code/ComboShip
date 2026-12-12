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

#ifdef __cplusplus
}
#endif

#endif // COMBO_BUILD
#endif // COMBO_TRANSFORM_H
