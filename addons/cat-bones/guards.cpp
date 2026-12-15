// Cat Bones: every read of game memory and every call into the game, under __try / __except, so a bad pointer is an
// error and not a crash. Kept in its own file: with clang (build.sh) this one is compiled with -fasync-exceptions,
// which makes __except catch a fault inside the same function (MSVC: /EHa); clang 18 crashes compiling the rest of the
// addon with that switch on.
#include <windows.h>

#include <string.h>

#include "guards.h"

extern "C" {
int cb_peek(uintptr_t a, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uintptr_t cb_call1(uintptr_t fn, uintptr_t a) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uintptr_t)>(fn)(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
int cb_boneIndex(uintptr_t fn, uintptr_t skel, uint32_t id) {
    int ix = -1;
    __try {
        if (!reinterpret_cast<bool (*)(uintptr_t, uint32_t, int*)>(fn)(skel, id, &ix)) ix = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ix = -1;
    }
    return ix;
}
int cb_vec(uintptr_t fn, uintptr_t skel, int bone, V4* out) {
    __try {
        reinterpret_cast<void (*)(uintptr_t, V4*, int)>(fn)(skel, out, bone);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
}
