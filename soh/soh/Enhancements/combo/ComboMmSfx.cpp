// ComboShip (MM sounds in OOT): MM's sound effects for OOT's player in MM's transformation forms. OOT's engine only
// knows OOT's sounds, so these play through MM's own engine (mm/2s2h/ComboSfxForOot.c), driven from OOT's two threads
// while OOT is in the foreground: the game thread queues sounds and runs MM's per-frame sound update, the audio thread
// renders MM's output and adds it to OOT's buffer. Nothing runs until the first MM sound; MM's engine is then
// started clean (its leftover music and sounds stopped) once per OOT foreground stint.
#ifdef COMBO_BUILD
#include "ComboMmSfx.h"
#include "ComboResolve.h"
#include "soh/ShipInit.hpp"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
#include <atomic>
#include <cstring>

extern "C" {
#include "z64.h"
#include "macros.h"
extern PlayState* gPlayState;
}

namespace {

using BeginFn = void (*)(void);
using PlayFn = void (*)(uint16_t, Vec3f*, int32_t, float);
using UpdateFn = void (*)(void);
using RenderFn = void (*)(int16_t*, uint32_t);
using StopFn = void (*)(uint16_t);

BeginFn sBegin = nullptr;
PlayFn sPlay = nullptr;
UpdateFn sUpdate = nullptr;
RenderFn sRender = nullptr;
StopFn sStop = nullptr;

bool Resolve() {
    static bool sTried = false;
    if (!sTried) {
        sTried = true;
        sBegin = (BeginFn)Combo_ResolveSym("2ship", "MM_ComboSfx_Begin");
        sPlay = (PlayFn)Combo_ResolveSym("2ship", "MM_ComboSfx_Play");
        sUpdate = (UpdateFn)Combo_ResolveSym("2ship", "MM_ComboSfx_Update");
        sRender = (RenderFn)Combo_ResolveSym("2ship", "MM_ComboSfx_Render");
        sStop = (StopFn)Combo_ResolveSym("2ship", "MM_ComboSfx_StopById");
    }
    return (sBegin != nullptr) && (sPlay != nullptr) && (sUpdate != nullptr) && (sRender != nullptr) &&
           (sStop != nullptr);
}

// Set once MM's engine has been started clean for this OOT stint: the game thread then updates it every frame and the
// audio thread renders it.
std::atomic<bool> sRendering{ false };
std::atomic<bool> sNeedsBegin{ true };

// Where MM's sounds at Link are heard from: his projected (camera-relative) position, copied every frame. MM's
// engine keeps reading the position of a playing sound, so it lives here rather than in the player actor, which a
// scene change frees.
Vec3f sPlayerPos = { 0.0f, 0.0f, 0.0f };

void UpdatePlayerPos() {
    if (gPlayState != nullptr) {
        Player* player = GET_PLAYER(gPlayState);
        if (player != nullptr) {
            sPlayerPos = player->actor.projectedPos;
        }
    }
}

void OnFrame() {
    if (!sRendering) {
        return; // nothing to update until the first MM sound of this OOT stint
    }
    UpdatePlayerPos();
    sUpdate();
}

void RegisterComboMmSfx() {
    COND_HOOK(OnGameFrameUpdate, true, OnFrame);
}

} // namespace

extern "C" int Combo_MmSfx_Play(uint16_t mmSfxId, int followPlayer, float footstepPitch) {
    if (!Resolve()) {
        return 0;
    }
    if (sNeedsBegin.exchange(false)) {
        sBegin();
        sRendering = true;
    }
    UpdatePlayerPos();
    sPlay(mmSfxId, followPlayer ? &sPlayerPos : nullptr, (footstepPitch >= 0.0f) ? 1 : 0,
          (footstepPitch >= 0.0f) ? footstepPitch : 0.0f);
    return 1;
}

extern "C" int Combo_MmSfx_PlayAt(uint16_t mmSfxId, const void* projectedPos) {
    // MM's engine keeps reading the position it was given while the sound plays, so each sound gets a slot of its own
    // that outlives the caller; the same id reuses its slot (a continuous sound follows its actor), and a new id takes
    // the oldest slot.
    struct Slot {
        uint16_t id;
        Vec3f pos;
    };
    static Slot sSlots[16] = {};
    static uint32_t sNext = 0;

    if (projectedPos == nullptr) {
        return Combo_MmSfx_Play(mmSfxId, 0, -1.0f);
    }
    if (!Resolve()) {
        return 0;
    }
    if (sNeedsBegin.exchange(false)) {
        sBegin();
        sRendering = true;
    }
    Slot* slot = nullptr;
    for (Slot& s : sSlots) {
        if (s.id == mmSfxId) {
            slot = &s;
            break;
        }
    }
    if (slot == nullptr) {
        slot = &sSlots[sNext];
        sNext = (sNext + 1) % (sizeof(sSlots) / sizeof(sSlots[0]));
        slot->id = mmSfxId;
    }
    slot->pos = *(const Vec3f*)projectedPos;
    sPlay(mmSfxId, &slot->pos, 0, 0.0f);
    return 1;
}

using OcarinaNoteFn = void (*)(uint8_t, uint8_t, int8_t, float, float);
using OcarinaUpdateFn = void (*)(int8_t, float, float);
using OcarinaStopFn = void (*)(void);

extern "C" int Combo_MmOcarina_Note(uint8_t mmInstrumentId, uint8_t pitch, int8_t vibrato, float bend, float volume) {
    static auto sNote = (OcarinaNoteFn)Combo_ResolveSym("2ship", "MM_ComboOcarina_Note");
    if (!Resolve() || (sNote == nullptr)) {
        return 0;
    }
    if (sNeedsBegin.exchange(false)) {
        sBegin();
        sRendering = true;
    }
    sNote(mmInstrumentId, pitch, vibrato, bend, volume);
    return 1;
}

extern "C" void Combo_MmOcarina_Update(int8_t vibrato, float bend, float volume) {
    static auto sUpdateNote = (OcarinaUpdateFn)Combo_ResolveSym("2ship", "MM_ComboOcarina_Update");
    if (sRendering && (sUpdateNote != nullptr)) {
        sUpdateNote(vibrato, bend, volume);
    }
}

extern "C" void Combo_MmOcarina_Stop(void) {
    static auto sStopNote = (OcarinaStopFn)Combo_ResolveSym("2ship", "MM_ComboOcarina_Stop");
    if (sRendering && (sStopNote != nullptr)) {
        sStopNote();
    }
}

extern "C" void Combo_MmSfx_StopById(uint16_t mmSfxId) {
    // Only once MM's engine is running for this OOT stint (it was started by an MM sound, so sStop is resolved).
    if (sRendering && (sStop != nullptr)) {
        sStop(mmSfxId);
    }
}

extern "C" void Combo_MmSfx_Mix(int16_t* buf, uint32_t numSamples) {
    if (!sRendering || (sRender == nullptr)) {
        return;
    }
    // Stereo, as OOT's own buffer. 560 samples is the most OOT's audio thread asks for at once.
    static int16_t sMm[560 * 2];
    if (numSamples > 560) {
        numSamples = 560;
    }
    std::memset(sMm, 0, sizeof(sMm));
    sRender(sMm, numSamples);
    for (uint32_t i = 0; i < numSamples * 2; i++) {
        int32_t mixed = (int32_t)buf[i] + (int32_t)sMm[i];
        buf[i] = (int16_t)((mixed > 32767) ? 32767 : ((mixed < -32768) ? -32768 : mixed));
    }
}

extern "C" void Combo_MmSfx_OnOotAudioStart(void) {
    // MM may have been in the foreground since: its engine holds MM's state again. Render nothing until the next MM
    // sound restarts it clean.
    sRendering = false;
    sNeedsBegin = true;
}

static RegisterShipInitFunc initFunc(RegisterComboMmSfx, {});
#endif
