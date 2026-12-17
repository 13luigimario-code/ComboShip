// combo/switch/ComboSwitchCompat.h
// ComboShip (Switch): force-included into every C and C++ file of the Switch build (root CMakeLists.txt), ahead of
// anything else, for what devkitPro's newlib does differently from glibc.
#pragma once
#ifdef __SWITCH__
// newlib's <sys/types.h> defines `quad` as a macro (quad_t). A file that includes it after the decomp's headers then
// sees the colliders' `quad` member renamed (ColliderQuadDim::quad). Included first and the macro dropped, it stays
// gone (the header is guarded).
#include <sys/types.h>
#ifdef quad
#undef quad
#endif
// memalign (2Ship's heaps.c) is in <malloc.h> on newlib, not <stdlib.h>.
#include <malloc.h>
#endif
