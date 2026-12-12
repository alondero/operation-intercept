#!/usr/bin/env bash
# Build the asm_diff 68k differential harness (Phase 1: oracle-only).
# Uses the MSYS2 MinGW toolchain (the PATH gcc on this box is broken).
set -e
cd "$(dirname "$0")/.."        # repo root

CC=/c/msys64/mingw64/bin/gcc.exe
CXX=/c/msys64/mingw64/bin/g++.exe
M=tests/vendor/musashi
OUT=tests/build
mkdir -p "$OUT"

# 68000-only: disable 010/020/030/040 + PMMU (avoids unused-variant paths).
DEFS="-DM68K_EMULATE_010=0 -DM68K_EMULATE_EC020=0 -DM68K_EMULATE_020=0 \
      -DM68K_EMULATE_030=0 -DM68K_EMULATE_040=0 -DM68K_EMULATE_PMMU=0"

# Generate opcode tables if missing.
if [ ! -f "$M/m68kops.c" ]; then
  "$CC" -O2 -o "$M/m68kmake.exe" "$M/m68kmake.c"
  ( cd "$M" && ./m68kmake.exe . m68k_in.c )
fi

echo "compiling Musashi core..."
$CC -O2 $DEFS -I"$M" -c "$M/m68kcpu.c"            -o "$OUT/m68kcpu.o"
$CC -O2 $DEFS -I"$M" -c "$M/m68kops.c"            -o "$OUT/m68kops.o"
$CC -O2 $DEFS -I"$M" -c "$M/m68kdasm.c"           -o "$OUT/m68kdasm.o"
$CC -O2 $DEFS -I"$M" -c "$M/softfloat/softfloat.c" -o "$OUT/softfloat.o"

echo "compiling harness..."
$CXX -O2 -std=c++20 $DEFS -Itests -Isrc -c tests/asm_diff.cpp -o "$OUT/asm_diff.o"

# Link the REAL translated code by reusing the game's already-compiled objects
# (every TU except main.cpp, whose main() and a few CLI globals the harness
# supplies itself). This pulls in func_seg8_0x0526 exactly as the game builds
# it, with SDL2/Pomme satisfying its siblings' references.
GAME_OBJ_DIR=build/CMakeFiles/OperationIntercept.dir
GAME_OBJS=""
for o in mac_compat seg1 seg2 seg4 seg5 seg7 seg8 texture_manager; do
  GAME_OBJS="$GAME_OBJS $GAME_OBJ_DIR/$o.cpp.obj"
done
LIBS="C:/msys64/mingw64/lib/libSDL2.dll.a C:/msys64/mingw64/lib/libSDL2main.a \
      build/pomme_build/libPomme.a -lkernel32 -luser32 -lgdi32 -lwinspool \
      -lshell32 -lole32 -loleaut32 -luuid -lcomdlg32 -ladvapi32"

echo "linking harness against game objects..."
$CXX -O2 -o "$OUT/asm_diff.exe" \
     "$OUT/asm_diff.o" $GAME_OBJS \
     "$OUT/m68kcpu.o" "$OUT/m68kops.o" "$OUT/m68kdasm.o" "$OUT/softfloat.o" \
     $LIBS

echo "built $OUT/asm_diff.exe"
