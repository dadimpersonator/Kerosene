#!/bin/sh
# Builds CatBones.asi on Linux with clang and the MinGW-w64 headers and libraries (Ubuntu: apt install clang lld mingw-w64).
# ViceHook.lib is made from the SDK's export list with llvm-dlltool. guards.cpp is built with -fasync-exceptions, which
# makes __try / __except catch a bad read inside the same function (MSVC's /EHa); without it clang only guards calls.
# The rest is built without it: clang 18 crashes on it with that switch.
set -e
cd "$(dirname "$0")"
SDK=${VICEHOOK_SDK:-../../sdk/vicehook}
TARGET=x86_64-w64-windows-gnu
llvm-dlltool -m i386:x86-64 -d "$SDK/ViceHook.def" -l ViceHook.lib
clang++ --target=$TARGET -std=c++17 -O2 -fms-extensions -fasync-exceptions -Wall -c guards.cpp -o guards.o
clang++ --target=$TARGET -std=c++17 -O2 -fms-extensions -Wall -Wno-unknown-pragmas \
    -I../../include -I"$SDK/inc" -c cat_bones.cpp -o cat_bones.o
clang++ --target=$TARGET -shared -fuse-ld=lld -static -static-libgcc -static-libstdc++ \
    cat_bones.o guards.o ViceHook.lib -o CatBones.asi
rm -f cat_bones.o guards.o ViceHook.lib
echo Built CatBones.asi
