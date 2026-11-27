#pragma once

// TriAevum: tamanho do minimapa da tela única do MM3D, por cima dos tamanhos do
// dekui (minimap_scale 0,36 e a escala do HUD dele). A seta do jogador e os outros
// ícones do radar são quads do mesmo desenho e crescem junto. O mapa cresce para
// cima e para a esquerda a partir do próprio canto de baixo à direita, e para na
// borda da tela (NativeMinimap::FitSize, titles/mm3d/dekui/native_minimap.h).
//
// Switch: arquivo config/minimap_scale no SD (pasta do MM3D) com o fator, ex. "2".
// Sem o arquivo, ou com texto ilegível, vale 1,5 (pedido do Gustavo, 27/11); "1" volta ao
// tamanho do dekui, o mesmo do Moonfall Curse do upstream
// (docs/pesquisas/2026-11-27-mm3d-minimapa-maior.md). Na Cidade do Relógio, ~1,6 encosta no relógio.
// Fora de 0,5–3 é preso na faixa. Janela: TRIAEVUM_MM3D_MINIMAP_SCALE, mesmas regras.

#include "native_minimap.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace Oot3dNativeGame {

inline constexpr float kMm3dDefaultMinimapSize = 1.5f;

inline float Mm3dMinimapSizeFromConfig(std::optional<std::string_view> text) {
    if (!text) return kMm3dDefaultMinimapSize;
    std::string value(*text);
    std::replace(value.begin(), value.end(), ',', '.'); // "1,5" também vale
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return kMm3dDefaultMinimapSize;
    const auto last = value.find_last_not_of(" \t\r\n");
    const char* begin = value.data() + first;
    const char* end = value.data() + last + 1;
    float size = 0.f;
    const auto [ptr, error] = std::from_chars(begin, end, size);
    if (error != std::errc{} || ptr != end || !std::isfinite(size) || size <= 0.f)
        return kMm3dDefaultMinimapSize;
    return std::clamp(size, Mm3dDekui::NativeMinimap::MinSize, Mm3dDekui::NativeMinimap::MaxSize);
}

} // namespace Oot3dNativeGame
