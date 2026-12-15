#!/bin/sh
# Builds build/Kerosene.asi on Linux with llvm-mingw (https://github.com/mstorsjo/llvm-mingw/releases, any
# ucrt-ubuntu-x86_64 release from 20261202 on; unpack it and point LLVM_MINGW at the folder). build.bat (MSVC) stays the
# reference build; this one is for building without Windows.
#
# KEROSENE_SEH switches on the code that reads and patches game memory under __try / __except (MSVC always has it), and
# -Xclang -fasync-exceptions makes __except catch a fault inside the same function, as MSVC does (the driver flag
# -fasync-exceptions is silently dropped for MinGW targets). clang crashes when async SEH meets C++ exception cleanups,
# so C++ exceptions are off (-fno-exceptions); with libstdc++ that would turn __try into a plain block, which is why this
# needs llvm-mingw's libc++ and not Ubuntu's mingw-w64 g++ headers. ViceHook.lib is made from the SDK's export list.
set -e
cd "$(dirname "$0")"
if [ -z "$LLVM_MINGW" ]; then echo "Set LLVM_MINGW to an unpacked llvm-mingw release folder."; exit 1; fi
CXX="$LLVM_MINGW/bin/x86_64-w64-mingw32-clang++"
DLLTOOL="$LLVM_MINGW/bin/llvm-dlltool"
SDK=${VICEHOOK_SDK:-sdk/vicehook}
JOBS=${JOBS:-3}
CFLAGS="-std=c++17 -O2 -fno-exceptions -fms-extensions -Xclang -fasync-exceptions -DKEROSENE_SEH=1 -D_CRT_SECURE_NO_WARNINGS -w"
mkdir -p build/obj
rm -f build/obj/*.o
"$DLLTOOL" -m i386:x86-64 -d "$SDK/ViceHook.def" -l build/ViceHook.lib
export CXX CFLAGS SDK
ls src/*.cpp | xargs -P "$JOBS" -I{} sh -c '
    f={}; o=build/obj/$(basename "$f" .cpp).o
    "$CXX" $CFLAGS -I"$SDK"/inc -Isrc -c "$f" -o "$o" || { echo "FAILED: $f"; exit 255; }'
"$CXX" -shared -static -Wl,--exclude-all-symbols build/obj/*.o build/ViceHook.lib \
    -luser32 -lgdi32 -lhid -lsetupapi -lole32 -lshell32 -lwinhttp -ldbghelp -o build/Kerosene.asi
echo "Built build/Kerosene.asi"
