#!/usr/bin/env bash
# NRO do Majora's Mask 3D (produto TRIAEVUM_SWITCH_PRODUCT=mm3d) a partir da
# pasta do tools/ctr/ctr_convert.py do MM3D. Não envia nada ao Switch: depois
# rode scripts/switch/stage-mm3d.sh para montar o SD.
#
# Uso:
#   scripts/switch/build-mm3d.sh --work ~/oot3d-work/conv/mm3d \
#       [--build ~/oot3d-work/build-switch-mm3d] [--jobs 1] \
#       [--deps-from ~/oot3d-work/build-switch/_deps] [--configure-only] [--dry-run]
#
# <work>: cpp/ (256 shards do whole-AOT do MM3D, generate do ctr_convert) e
# extract/{code.bin,exheader.bin,aot_program.json,functions.json}.
#
# Mesma configuração da janela de PC (build_title_window.sh: modo produto
# desligado, registro A32 do OoT3D vazio, sem perfil PGO do OoT3D) com o
# toolchain do Switch, Release -O2 como o NRO do OoT3D, e o produto mm3d:
# pasta sdmc:/switch/mm3dre, NACP e ícone próprios (CMake/oot3d/switch_product.cmake).
# O modo produto (OOT3D_WHOLE_AOT_PRODUCT_MODE) fica desligado: ele audita o
# manifesto de produto do OoT3D e tira o runtime A32 decodificado, que roda o
# Thumb do MM3D (docs/pesquisas/2026-11-23-mm3d-produto-switch.md).
#
# --dry-run: configura e só conta as etapas (ninja -n), sem compilar.
# Comandos pesados vão com ionice -c3 nice -n19; no notebook use --jobs 1 e
# confira ~/.cache/agentes/QUADRO antes (os 256 shards são o grosso: horas no
# notebook; no Ryzen, JOBS do WSL).
set -euo pipefail

REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
WORK="" BUILD="" JOBS=1 CONFIGURE_ONLY=0 DRY_RUN=0
DEPS_FROM=${HOME}/oot3d-work/build-switch/_deps

usage() { sed -n '2,25p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-64}"; }
while [ $# -gt 0 ]; do
  case "$1" in
    --work) WORK=$2; shift 2 ;;
    --build) BUILD=$2; shift 2 ;;
    --jobs) JOBS=$2; shift 2 ;;
    --deps-from) DEPS_FROM=$2; shift 2 ;;
    --configure-only) CONFIGURE_ONLY=1; shift ;;
    --dry-run) DRY_RUN=1; shift ;;
    -h|--help) usage 0 ;;
    *) echo "opção desconhecida: $1" >&2; usage ;;
  esac
done
[ -n "$WORK" ] || { echo "falta --work" >&2; usage; }
WORK=$(realpath "$WORK")
BUILD=${BUILD:-$(dirname "$WORK")/build-switch-mm3d}
SHARDS=$WORK/cpp EXTRACT=$WORK/extract

for f in "$SHARDS/oot3d_whole_aot_generated.h" "$SHARDS/oot3d_whole_aot_generated.cpp" \
         "$EXTRACT/code.bin" "$EXTRACT/exheader.bin" \
         "$EXTRACT/aot_program.json" "$EXTRACT/functions.json"; do
  [ -f "$f" ] || { echo "não existe: $f (rode o ctr_convert.py do MM3D antes)" >&2; exit 66; }
done
# O exheader tem de ser o do MM3D EUR (program id 0x0004000000125600 em 0x200):
# o perfil de título e a pasta do SD dependem disso.
TITLE_ID=$(od -An -tx8 -j 512 -N 8 "$EXTRACT/exheader.bin" | tr -d ' \n')
[ "$TITLE_ID" = 0004000000125600 ] || {
  echo "exheader não é do MM3D EUR: program id $TITLE_ID" >&2; exit 65; }

if [ -z "${DEVKITPRO:-}" ]; then
  [ -f /opt/devkitpro/cmake/Switch.cmake ] || { echo "DEVKITPRO não definido" >&2; exit 2; }
  export DEVKITPRO=/opt/devkitpro
fi
export DEVKITA64=${DEVKITA64:-$DEVKITPRO/devkitA64}
export PATH=$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH

DEPS=()
if [ -d "$DEPS_FROM" ]; then
  for src in "$DEPS_FROM"/*-src; do
    [ -d "$src" ] || continue
    dep=$(basename "$src" -src)
    DEPS+=("-DFETCHCONTENT_SOURCE_DIR_${dep^^}=$src")
  done
fi
LAUNCHER=()
command -v ccache > /dev/null && LAUNCHER=(-DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER_LAUNCHER=ccache)

mkdir -p "$BUILD/sem_registro_a32"   # vazio: sem o registro A32 do OoT3D
echo "configurando $BUILD (produto mm3d, $JOBS jobs)"
ionice -c3 nice -n19 cmake -S "$REPO" -B "$BUILD" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/Switch.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  "${LAUNCHER[@]}" "${DEPS[@]}" \
  -DTRIAEVUM_SWITCH_PRODUCT=mm3d \
  -DOOT3D_ENABLE_VULKAN_RENDERER=OFF \
  -DOOT3D_WHOLE_AOT_GENERATED_DIR="$SHARDS" \
  -DOOT3D_WHOLE_AOT_PROGRAM="$EXTRACT/aot_program.json" \
  -DOOT3D_WHOLE_AOT_SELECTION="$EXTRACT/functions.json" \
  -DOOT3D_WHOLE_AOT_CODE_BIN="$EXTRACT/code.bin" \
  -DOOT3D_WHOLE_AOT_EXHEADER="$EXTRACT/exheader.bin" \
  -DOOT3D_WHOLE_AOT_PREBUILT_LIBRARY= \
  -DOOT3D_REBUILD_WHOLE_AOT=ON \
  -DOOT3D_REGENERATE_WHOLE_AOT=OFF \
  -DOOT3D_WHOLE_AOT_PRODUCT_MODE=OFF \
  -DOOT3D_DIRECT_AOT_PLUGIN=OFF \
  -DOOT3D_REQUIRE_WHOLE_AOT=ON \
  -DOOT3D_WHOLE_AOT_LEAN_STATS=ON \
  -DOOT3D_WHOLE_AOT_PROFILE_MODE=none \
  -DOOT3D_WHOLE_AOT_THINLTO=OFF \
  -DOOT3D_WHOLE_AOT_MAX_PARALLEL_COMPILES="$JOBS" \
  -DOOT3D_A32_AOT_GENERATED_DIR="$BUILD/sem_registro_a32" \
  -DTHREE_DS_RECOMP_ENABLE_SSSR=OFF -DTHREE_DS_RECOMP_ENABLE_CACAO=OFF \
  > "$BUILD/configure.log" 2>&1 || { tail -30 "$BUILD/configure.log"; exit 1; }
grep -q '^TRIAEVUM_SWITCH_PRODUCT:STRING=mm3d$' "$BUILD/CMakeCache.txt" || {
  echo "o cache não ficou com TRIAEVUM_SWITCH_PRODUCT=mm3d" >&2; exit 1; }
[ "$CONFIGURE_ONLY" = 1 ] && { echo "configurado: $BUILD"; exit 0; }

# O glob dos shards força um re-run do CMake; sem isto o dry-run conta 0.
ionice -c3 nice -n19 ninja -C "$BUILD" build.ninja > /dev/null 2>&1 || true
ETAPAS=$(cd "$BUILD" && ninja -n oot3d_native_game_nro | grep -c -E 'Building|Linking' || true)
SHARD_ETAPAS=$(cd "$BUILD" && ninja -n oot3d_native_game_nro | grep -c whole_aot_shard || true)
echo "etapas: $ETAPAS (shards: $SHARD_ETAPAS), $JOBS jobs"
[ "$DRY_RUN" = 1 ] && exit 0

START=$(date +%s)
ionice -c3 nice -n19 ninja -C "$BUILD" -j "$JOBS" oot3d_native_game_nro > "$BUILD/build.log" 2>&1 || {
  grep -E 'error:|FAILED' "$BUILD/build.log" | head -20; exit 1; }
NRO=$BUILD/oot3d_native_game.nro
[ "$(od -An -tx1 -j 16 -N 4 "$NRO" | tr -d " \n")" = 4e524f30 ] || { echo "NRO sem cabeçalho NRO0: $NRO" >&2; exit 1; }
echo "NRO do MM3D em $(( ($(date +%s) - START) / 60 )) min: $NRO"
md5sum "$NRO"
