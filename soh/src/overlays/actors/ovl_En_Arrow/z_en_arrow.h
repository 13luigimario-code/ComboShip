#ifndef Z_EN_ARROW_H
#define Z_EN_ARROW_H

#include <libultraship/libultra.h>
#include "global.h"

struct EnArrow;

typedef void (*EnArrowActionFunc)(struct EnArrow*, PlayState*);

typedef struct EnArrow {
    /* 0x0000 */ Actor actor;
    /* 0x014C */ SkelAnime skelAnime;
    /* 0x0190 */ ColliderQuad collider;
    /* 0x0210 */ Vec3f unk_210;
    /* 0x021C */ Vec3f unk_21C;
    /* 0x0228 */ s32 effectIndex;
    /* 0x022C */ WeaponInfo weaponInfo;
    /* 0x0248 */ u8 timer; // used for dissapearing when flying or hitting a wall
    /* 0x0249 */ u8 hitFlags;
    /* 0x024A */ u8 touchedPoly;
    /* 0x024B */ u8 isCsNut;
    /* 0x024C */ Actor* hitActor;
    /* 0x0250 */ Vec3f unk_250;
    /* 0x025C */ EnArrowActionFunc actionFunc;
#ifdef COMBO_BUILD
    // ComboShip (transformation masks): Deku Link's bubble (ARROW_COMBO_DEKU_BUBBLE), MM's EnArrowBubble.
    f32 comboBubbleSize;     // MM bubble.unk_144: grows to 16 while held, shrinks back to 1 in flight
    u8 comboBubbleFullTimer; // MM bubble.unk_148: frames held at full size
    s8 comboBubbleState;     // MM bubble.unk_149: 0 held, 1 flying, -1 bounced (no longer hits)
    s16 comboBubbleWobbleX;  // MM bubble.unk_14A
    s16 comboBubbleWobbleY;  // MM bubble.unk_14C
#endif
} EnArrow; // size = 0x0260 (more under COMBO_BUILD)

typedef enum {
    /* -10 */ ARROW_CS_NUT = -10, // cutscene deku nuts are allowed to update in blocking mode
    /* -1  */ ARROW_NORMAL_SILENT = -1, // normal arrow that does not make a sound when being shot
    /*  0  */ ARROW_NORMAL_LIT, // normal arrow lit on fire
    /*  1  */ ARROW_NORMAL_HORSE, // normal arrow shot while riding a horse
    /*  2  */ ARROW_NORMAL,
    /*  3  */ ARROW_FIRE,
    /*  4  */ ARROW_ICE,
    /*  5  */ ARROW_LIGHT,
    /*  6  */ ARROW_0C,
    /*  7  */ ARROW_0D,
    /*  8  */ ARROW_0E,
    /*  9  */ ARROW_SEED,
    /*  10 */ ARROW_NUT
} ArrowType;

#ifdef COMBO_BUILD
// ComboShip (transformation masks): Deku Link's bubble, MM's ARROW_TYPE_DEKU_BUBBLE (EnArrow handles it in functions
// of its own, so OOT's ARROW_SEED/ARROW_NUT range checks never see it).
#define ARROW_COMBO_DEKU_BUBBLE 11
#endif

#endif
