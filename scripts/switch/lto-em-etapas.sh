#!/usr/bin/env bash
# LTO do whole-AOT em etapas (OOT3D_WHOLE_AOT_GCC_LTO_GROUPS, 03/12/2026).
#
#   lto-em-etapas.sh <arquivo.a> <grupos> <compilador> <gcc-ar> -- <flags do link LTO>
#
# O WPA do LTO carrega o programa inteiro: no MM3D passa de 5 GB mesmo com -flto=1. Este script
# divide os membros do arquivo (objetos LTO dos shards, na ordem do arquivo, que mantém juntos os
# shards vizinhos) em <grupos> blocos e faz um LTO parcial por vez (-r -flinker-output=nolto-rel):
# cada bloco vira um objeto comum, com o inline e a IPA dentro dele. O arquivo é regravado com
# esses objetos, então o link final não faz LTO. O pico de memória cai para o de um bloco; perde-se
# só a otimização entre blocos. Se algo falhar, o arquivo original fica como estava.
set -euo pipefail
[ $# -ge 5 ] && [ "$5" = "--" ] || { echo "uso: $0 <arquivo.a> <grupos> <compilador> <gcc-ar> -- <flags>" >&2; exit 2; }
arquivo=$(realpath "$1"); grupos=$2; cxx=$3; ar=$4; shift 5

mapfile -t membros < <("$ar" t "$arquivo")
total=${#membros[@]}
[[ "$grupos" =~ ^[1-9][0-9]*$ ]] && [ "$grupos" -le "$total" ] ||
    { echo "lto-em-etapas: grupos=$grupos inválido para $total membros" >&2; exit 2; }
[ "$(printf '%s\n' "${membros[@]}" | sort | uniq -d | wc -l)" = 0 ] ||
    { echo "lto-em-etapas: membros com nome repetido em $arquivo" >&2; exit 2; }

tmp=$(mktemp -d "$arquivo.etapas.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
(cd "$tmp" && "$ar" x "$arquivo")
por=$(( (total + grupos - 1) / grupos ))
saidas=()
for ((g = 0; g < grupos; g++)); do
    bloco=("${membros[@]:g*por:por}")
    [ ${#bloco[@]} -gt 0 ] || continue
    echo "lto-em-etapas: grupo $((g + 1))/$grupos, ${#bloco[@]} objetos ($(date '+%H:%M:%S'))"
    (cd "$tmp" && "$cxx" "$@" -r -nostdlib -flinker-output=nolto-rel "${bloco[@]}" -o "grupo_$((g + 1)).o")
    saidas+=("grupo_$((g + 1)).o")
done
(cd "$tmp" && "$ar" rcs novo.a "${saidas[@]}")
mv "$tmp/novo.a" "$arquivo"
echo "lto-em-etapas: $arquivo com ${#saidas[@]} objetos sem LTO ($(date '+%H:%M:%S'))"
