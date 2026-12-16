#ifndef Z_EN_BOOM_H
#define Z_EN_BOOM_H

#include <libultraship/libultra.h>
#include "global.h"

struct EnBoom;

typedef void (*EnBoomActionFunc)(struct EnBoom*, PlayState*);

typedef struct EnBoom {
    /* 0x0000 */ Actor actor;
    /* 0x014C */ ColliderQuad collider;
    /* 0x01CC */ Actor* moveTo; // actor boomerang moves toward
    /* 0x01D0 */ Actor* grabbed; // actor grabbed by the boomerang
    /* 0x01D4 */ u8 returnTimer; // returns to Link when 0
    /* 0x01D5 */ u8 activeTimer; // increments once every update
    /* 0x01D8 */ s32 effectIndex;
    /* 0x01DC */ WeaponInfo boomerangInfo;
    /* 0x01F8 */ EnBoomActionFunc actionFunc;
#ifdef COMBO_BUILD
    // ComboShip (transformation masks): Zora Link's fins (MM's EnBoom, whose only boomerangs they are)
    s8 comboZoraFin; // 0: OOT's boomerang; 1: the left fin; 2: the right fin
    u8 comboTurn;    // MM unk_1CE: frames it sweeps outward before turning back for Link
    s8 comboHoming;  // MM unk_1CF: frames it homes in hard on the locked-on actor (then -1)
#endif
} EnBoom; // size = 0x01FC

#ifdef COMBO_BUILD
// ComboShip (transformation masks): Zora Link's fins are spawned with these params (MM ZORA_BOOMERANG_LEFT / _RIGHT).
#define COMBO_EN_BOOM_ZORA_FIN 0x100
#define COMBO_EN_BOOM_ZORA_FIN_LEFT (COMBO_EN_BOOM_ZORA_FIN | 0)
#define COMBO_EN_BOOM_ZORA_FIN_RIGHT (COMBO_EN_BOOM_ZORA_FIN | 1)
#endif

#endif
