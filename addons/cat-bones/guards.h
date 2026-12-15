// Cat Bones: the guarded reads and game calls (guards.cpp). Each returns 0 / -1 instead of crashing on a fault.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct alignas(16) V4 { float x = 0, y = 0, z = 0, w = 0; };

extern "C" {
int cb_peek(uintptr_t a, void* out, size_t n);                        // 1: copied; 0: faulted
uintptr_t cb_call1(uintptr_t fn, uintptr_t a);                        // fn(a); 0 on a fault
int cb_boneIndex(uintptr_t fn, uintptr_t skel, uint32_t id);          // the game's bone look-up; -1 when not found or on a fault
int cb_vec(uintptr_t fn, uintptr_t skel, int bone, V4* out);          // fn(skel, out, bone); 0 on a fault
}
