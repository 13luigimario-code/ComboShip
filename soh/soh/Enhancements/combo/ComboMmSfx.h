// ComboShip (MM sounds in OOT): plays MM's sound effects in OOT through MM's own sound engine, mixed into OOT's
// output. See ComboMmSfx.cpp and mm/2s2h/ComboSfxForOot.c. C ABI for the decomp C files.
#ifndef COMBO_MM_SFX_H
#define COMBO_MM_SFX_H

#ifdef COMBO_BUILD
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// An MM sound effect (MM's sfx id) heard at OOT's Link: followPlayer 1 places it at him (his projected position, kept
// current every frame), 0 centers it. footstepPitch >= 0 plays it as MM's footsteps (pitched by the walk's speed).
// Returns 0 if MM's engine isn't available (the caller then plays OOT's own sound).
int Combo_MmSfx_Play(uint16_t mmSfxId, int followPlayer, float footstepPitch);

// An MM sound effect heard at an OOT actor: projectedPos is the actor's projected position (Actor.projectedPos), copied
// into a slot kept per sound id, so playing the same id again every frame (MM's flagged, continuous sounds) moves it
// with the actor, and the actor may be gone by the time the sound finishes. Returns 0 as Combo_MmSfx_Play.
int Combo_MmSfx_PlayAt(uint16_t mmSfxId, const void* projectedPos);

// A transformation mask's instrument (MM's OCARINA_INSTRUMENT_* id): plays OOT's ocarina note (pitch, vibrato,
// bend, volume) on MM's engine, keeps the held note's bend/vibrato/volume current, and stops it. Note returns 0 if
// MM's engine isn't available (OOT then plays its own ocarina).
int Combo_MmOcarina_Note(uint8_t mmInstrumentId, uint8_t pitch, int8_t vibrato, float bend, float volume);
void Combo_MmOcarina_Update(int8_t vibrato, float bend, float volume);
void Combo_MmOcarina_Stop(void);

// Stops an MM sound effect that is playing (no-op if MM's engine isn't running in OOT).
void Combo_MmSfx_StopById(uint16_t mmSfxId);

// OOT's audio thread (OTRGlobals.cpp OTRAudio_Thread): mixes MM's next numSamples stereo samples into buf. A no-op
// until a first MM sound has been played since OOT last came to the foreground.
void Combo_MmSfx_Mix(int16_t* buf, uint32_t numSamples);
// OOT's audio thread is (re)starting: OOT is coming to the foreground, so MM's engine needs a clean start before it is
// heard again.
void Combo_MmSfx_OnOotAudioStart(void);

#ifdef __cplusplus
}
#endif

#endif // COMBO_BUILD
#endif // COMBO_MM_SFX_H
