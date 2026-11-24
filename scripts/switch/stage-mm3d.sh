#!/usr/bin/env bash
# Monta a pasta do Majora's Mask 3D no SD (sdmc:/switch/mm3dre) num diretório
# local. Não envia nada ao Switch e nunca toca sdmc:/switch/oot3dre.
#
# Uso:
#   scripts/switch/stage-mm3d.sh --nro <oot3d_native_game.nro do build-mm3d.sh> \
#       --work ~/oot3d-work/conv/mm3d \
#       [--romfs ~/oot3d-work/conv/mm3d-ptbr/romfs-ptbr.bin] \
#       [--pack ~/oot3d-work/conv/mm3d-shaders/deko3d.mm3d-previsto.pack] \
#       [--romfs-layer ~/oot3d-work/conv/mm3d-ptbr/romfs-layer] \
#       [--sd <raiz do SD local>]   (padrão: <work>/../sd-mm3d)
#
# Resultado em <sd>/switch/mm3dre/:
#   mm3d_native_game.nro            o NRO (NACP "Majora's Mask 3D Recompiled")
#   resources.o2r                   shader GLSL padrão (igual ao do OoT3D)
#   game/code.bin, exheader.bin     do extract/ do ctr_convert
#   game/romfs.bin                  a RomFS PT-BR (--romfs) ou a original
#   game/exefs/                     icon/banner/logo (archive SelfNCCH), se houver
#   game/oot3d_native_process_manifest.json  manifesto com caminhos relativos
#   shadercache/deko3d.pack         pack previsto do MM3D (--pack), se houver
#   romfs-layer/                    camada da tela única (--romfs-layer, feita por
#                                   titles/mm3d/dekui/setup/preparar_camada_ptbr.py),
#                                   trocada inteira; sem a opção, não é tocada
#   config/                         renderer=deko3d, controles e os ajustes de
#                                   apresentação do SD do OoT3D (17/11)
#   savedata/, logs/                vazios
#
# Arquivos grandes vão por cp --reflink=auto (no btrfs não copia bytes).
# Para enviar: o NRO e o resto pelo FTP do Sphaira, um envio por vez a 5 MB/s
# (CLAUDE.md, "Console/Switch"); este script não faz isso.
set -euo pipefail

REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
NRO="" WORK="" ROMFS="" PACK="" SD="" LAYER=""
PYTHON=${PYTHON:-python3}

usage() { sed -n '2,30p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-64}"; }
while [ $# -gt 0 ]; do
  case "$1" in
    --nro) NRO=$2; shift 2 ;;
    --work) WORK=$2; shift 2 ;;
    --romfs) ROMFS=$2; shift 2 ;;
    --pack) PACK=$2; shift 2 ;;
    --romfs-layer) LAYER=$2; shift 2 ;;
    --sd) SD=$2; shift 2 ;;
    -h|--help) usage 0 ;;
    *) echo "opção desconhecida: $1" >&2; usage ;;
  esac
done
[ -n "$NRO" ] && [ -n "$WORK" ] || { echo "faltam --nro e --work" >&2; usage; }
WORK=$(realpath "$WORK")
EXTRACT=$WORK/extract
ROMFS=${ROMFS:-$EXTRACT/romfs.bin}
SD=${SD:-$(dirname "$WORK")/sd-mm3d}
DEST=$SD/switch/mm3dre

for f in "$NRO" "$EXTRACT/code.bin" "$EXTRACT/exheader.bin" "$ROMFS"; do
  [ -s "$f" ] || { echo "não existe ou vazio: $f" >&2; exit 66; }
done
if [ -n "$LAYER" ]; then
  [ -d "$LAYER" ] || { echo "camada de RomFS não é pasta: $LAYER" >&2; exit 66; }
  # Só arquivos e pastas da própria camada: um link levaria outro arquivo ao SD.
  if [ -n "$(find "$LAYER" -type l -print -quit)" ]; then
    echo "camada de RomFS com link simbólico: $LAYER" >&2; exit 65
  fi
  [ -n "$(find "$LAYER" -type f -print -quit)" ] || { echo "camada de RomFS vazia: $LAYER" >&2; exit 66; }
fi
[ "$(od -An -tx1 -j 16 -N 4 "$NRO" | tr -d " \n")" = 4e524f30 ] || { echo "não é NRO: $NRO" >&2; exit 65; }
TITLE_ID=$(od -An -tx8 -j 512 -N 8 "$EXTRACT/exheader.bin" | tr -d ' \n')
[ "$TITLE_ID" = 0004000000125600 ] || { echo "exheader não é do MM3D EUR: $TITLE_ID" >&2; exit 65; }
# O NRO precisa ser o do produto mm3d: o NACP dele tem o nome do MM3D (a
# NRO do OoT3D gravaria em sdmc:/switch/oot3dre).
grep -aq "Majora's Mask 3D" "$NRO" || {
  echo "o NACP do NRO não é o do MM3D (build com TRIAEVUM_SWITCH_PRODUCT=mm3d?)" >&2; exit 65; }
# A RomFS PT-BR substitui a original byte a byte no tamanho? Não precisa: o
# manifesto é gerado sobre o arquivo copiado. Só avisa se mudou.
[ "$(stat -c %s "$ROMFS")" = "$(stat -c %s "$EXTRACT/romfs.bin" 2>/dev/null || echo x)" ] || \
  echo "aviso: RomFS de tamanho diferente da original (o manifesto usa a nova)"

copy() { cp --reflink=auto -f -- "$1" "$2"; }
mkdir -p "$DEST/game" "$DEST/config" "$DEST/shadercache" "$DEST/savedata" "$DEST/logs"
copy "$NRO" "$DEST/mm3d_native_game.nro"
copy "$EXTRACT/code.bin" "$DEST/game/code.bin"
copy "$EXTRACT/exheader.bin" "$DEST/game/exheader.bin"
copy "$ROMFS" "$DEST/game/romfs.bin"
EXEFS_ARGS=()
if [ -d "$EXTRACT/exefs" ]; then
  rm -rf -- "$DEST/game/exefs"
  mkdir -p "$DEST/game/exefs"
  for section in "$EXTRACT"/exefs/*; do
    [ -f "$section" ] && copy "$section" "$DEST/game/exefs/"
  done
  EXEFS_ARGS=(--exefs-dir "$DEST/game/exefs")
fi

# Manifesto sobre os arquivos do SD, com caminhos relativos ao game/ (o
# runtime resolve relativo à pasta do manifesto, como no OoT3D).
MANIFEST=$DEST/game/oot3d_native_process_manifest.json
"$PYTHON" -I "$REPO/tools/oot3d/native_a32_runtime/build_process_manifest.py" \
  --exheader "$DEST/game/exheader.bin" --code-bin "$DEST/game/code.bin" \
  --romfs-image "$DEST/game/romfs.bin" ${EXEFS_ARGS[@]+"${EXEFS_ARGS[@]}"} \
  --output "$MANIFEST" > /dev/null
"$PYTHON" -I - "$MANIFEST" <<'EOF'
import json, sys
from pathlib import Path
path = Path(sys.argv[1])
manifest = json.loads(path.read_text(encoding="utf-8"))
source = manifest["source"]
for key, name in (("exheader_path", "exheader.bin"), ("code_bin_path", "code.bin"),
                  ("romfs_image_path", "romfs.bin"), ("exefs_directory", "exefs")):
    if key in source:
        if Path(source[key]).name != name:
            raise SystemExit(f"{key} inesperado: {source[key]}")
        source[key] = name
if manifest["process"].get("title_id") != 0x0004000000125600:
    raise SystemExit("manifesto sem o program id do MM3D EUR")
path.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
EOF

if [ -n "$PACK" ]; then
  [ -s "$PACK" ] || { echo "pack não existe: $PACK" >&2; exit 66; }
  copy "$PACK" "$DEST/shadercache/deko3d.pack"
else
  echo "aviso: sem --pack; todo shader cai no programa uber até o pack existir"
fi

if [ -n "$LAYER" ]; then
  rm -rf -- "$DEST/romfs-layer"
  cp -r --reflink=auto -- "$LAYER" "$DEST/romfs-layer"
fi

# Configuração: o backend deko3d e os mesmos ajustes de apresentação que o
# OoT3D usa no SD (backup de 17/11, ~/Documentos/backup-switch-2026-11-17).
# Sem os do OoT3D só (grass, lighting, fps60, unlock_master_quest, TopScreen,
# texture_pack com caminho do oot3dre, skip_bottom_screen).
printf 'deko3d' > "$DEST/config/renderer"
printf '3.00\n' > "$DEST/config/resolution_scale"
printf '2.50\n' > "$DEST/config/resolution_scale_docked"
printf '4\n' > "$DEST/config/deko3d_swapchain_images"
printf '1' > "$DEST/config/early_frame_slot"
for flag in deko3d_present_mailbox deko3d_present_thread pacer_vsync \
            parallel_presentation dynamic_resolution frame_spikes; do
  : > "$DEST/config/$flag"
done
install -m 0644 "$REPO/config/oot3d_controls.switch.json" "$DEST/config/oot3d_controls.json"

resource_work=$(mktemp -d)
trap 'rm -rf -- "$resource_work"' EXIT
mkdir -p "$resource_work/shaders/opengl"
install -m 0644 "$REPO/runtime/three_ds_recomp/src/fast/shaders/opengl/default.shader.glsl" \
  "$resource_work/shaders/opengl/default.shader.glsl"
(cd -- "$resource_work" && cmake -E tar cf resources.o2r --format=zip shaders)
install -m 0644 "$resource_work/resources.o2r" "$DEST/resources.o2r"

echo "SD do MM3D montado em: $DEST"
find "$DEST" -type f -printf '%P %s bytes\n' | sort
