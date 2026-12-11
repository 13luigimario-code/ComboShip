// ComboShip (MM sounds in OOT): MM's own sound engine plays MM's sound effects while OOT is in the foreground, for
// OOT's player in MM's transformation forms (soh/soh/Enhancements/combo/ComboMmSfx.cpp). OOT's engine can only play
// OOT's sounds; MM's engine is already initialized at OOT startup (MM_BootForCombo) and its data stays resident, but
// its audio thread only runs while MM is in the foreground. Here OOT drives it instead:
// - OOT's game thread calls MM_ComboSfx_Begin once per OOT foreground stint, then MM_ComboSfx_Play and, every frame,
//   MM_ComboSfx_Update: the main-thread half of MM's audio (Audio_Update's sound-effect steps).
// - OOT's audio thread calls MM_ComboSfx_Render for every buffer it makes and mixes the result into its own: the
//   audio-thread half (MM's AudioMgr_CreateNextAudioBuffer).
// MM's own audio thread is stopped whenever OOT is in the foreground (MM_PrepareForTransition, and the bracket around
// MM_BootForCombo), and OOT's is stopped whenever MM is, so the two halves never run against MM's own.
#ifdef COMBO_BUILD
#include "global.h"
#include "ComboExport.h"
#include "seqcmd.h"

void AudioMgr_CreateNextAudioBuffer(s16* samples, u32 num_samples);
u8 AudioSeq_UpdateAudioHeapReset(void);
u8 AudioSeq_ResetReverb(void);
void AudioSfx_ProcessRequests(void);
void AudioSfx_ProcessActiveSfx(void);
void AudioSfx_ProcessSfxSettings(void);
void AudioSfx_ResetSfxChannelState(void);
void AudioSfx_Reset(void);
void AudioSfx_Init(u16 fadeTimer);
void AudioSeq_ProcessSeqCmds(void);
void AudioSeq_UpdateActiveSequences(void);
s32 AudioThread_ScheduleProcessCmds(void);
void Audio_PlaySfx_AtPosForMetalEffectsWithSyncedFreqAndVolume(Vec3f* pos, u16 sfxId, f32 freqVolParam);

// Whatever MM left playing when it went to the background (its music, ambience, fanfares, and sound effects tied to
// its own actors) is stopped, and its sound effect player restarted clean.
COMBO_EXPORT void MM_ComboSfx_Begin(void) {
    SEQCMD_STOP_SEQUENCE(SEQ_PLAYER_BGM_MAIN, 0);
    SEQCMD_STOP_SEQUENCE(SEQ_PLAYER_FANFARE, 0);
    SEQCMD_STOP_SEQUENCE(SEQ_PLAYER_BGM_SUB, 0);
    SEQCMD_STOP_SEQUENCE(SEQ_PLAYER_AMBIENCE, 0);
    AudioSfx_ResetSfxChannelState();
    AudioSfx_Reset();
    AudioSfx_Init(1);
}

// kind 0: a sound at pos (NULL: centered); kind 1: a footstep, pitched by param as MM's player does
// (Player_AnimSfx_PlayFloorWalk). pos must stay valid while the sound plays.
COMBO_EXPORT void MM_ComboSfx_Play(u16 sfxId, Vec3f* pos, s32 kind, f32 param) {
    if (pos == NULL) {
        pos = &gSfxDefaultPos;
    }
    if (kind == 1) {
        Audio_PlaySfx_AtPosForMetalEffectsWithSyncedFreqAndVolume(pos, sfxId, param);
    } else {
        Audio_PlaySfx_AtPos(pos, sfxId);
    }
}

// A playing sound cut short (OOT's player stops his long voice lines, a fall's scream among them, when his action
// changes).
COMBO_EXPORT void MM_ComboSfx_StopById(u16 sfxId) {
    AudioSfx_StopById(sfxId);
}

// The sound-effect steps of MM's Audio_Update (code_8019AF00.c), without its music, ocarina and scene parts.
COMBO_EXPORT void MM_ComboSfx_Update(void) {
    if ((AudioSeq_UpdateAudioHeapReset() == 0) && !AudioSeq_ResetReverb()) {
        AudioSfx_ProcessRequests();
        AudioSeq_ProcessSeqCmds();
        AudioSfx_ProcessActiveSfx();
        AudioSeq_UpdateActiveSequences();
        AudioSfx_ProcessSfxSettings();
        AudioThread_ScheduleProcessCmds();
    }
}

COMBO_EXPORT void MM_ComboSfx_Render(s16* samples, u32 numSamples) {
    AudioMgr_CreateNextAudioBuffer(samples, numSamples);
}
#endif
