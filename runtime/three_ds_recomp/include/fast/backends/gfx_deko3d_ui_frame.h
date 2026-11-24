#pragma once

// Quadro fixo da interface no deko3d: o lado do renderer do upstream d37c62fb
// ("keep the interface in a fixed 16:9 frame at any output aspect"), sobre a
// colocação do widescreen do GL que o deko3d usa (não o ResolvePicaRasterCanvas
// do Vulkan). Código puro, testado no host (oot3d_deko3d_backend_tests,
// TestUiFrame).
//
// O mm3d-dekui monta o HUD do MM3D para um quadro 16:9: a tela 400x240 no meio,
// nas proporções dela, e as margens além do clip nativo (|y| > 1 no eixo de 400,
// o horizontal apresentado). Sem isto a UI do alvo alargado fica no quadro
// nativo centralizado (GlWidescreenDrawPlacement::Canvas) e o que passa do clip
// some. Com o quadro, o viewport de um draw de UI da tela inteira cresce pelo
// fator em torno do mesmo centro e o clip Y do vertex shader encolhe na mesma
// razão (clip_scale_delta, no padding std140 do bloco de vértice): a tela nativa
// cai exatamente nos pixels de hoje e as margens aparecem.
//
// Pacote de shaders: só o vertex shader de um draw no quadro muda de texto
// (AddPicaClipScaleDelta, as duas linhas do gerador do upstream). O fragment
// não muda, e o vertex de todos os outros draws também não: o variante é uma
// entrada nova do deko3d.pack, as de sempre continuam valendo. Sem o variante
// no pack, o draw volta ao quadro nativo (o backend nunca fica sem o vertex).

#include "fast/oot3d/gl_widescreen_menu_policy.h"
#include "fast/oot3d/pica_uniform_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

namespace Fast::Deko3d {

// O quadro da UI do MM3D ao longo do Y nativo em relação à tela: 16:9 sobre o
// 400:240 da tela de cima (mm3d_title_contracts.h do upstream).
inline constexpr float kMm3dUiFrameExtensionY = (16.0F / 9.0F) / (400.0F / 240.0F);

// O fator do produto: o NRO do MM3D (TRIAEVUM_SWITCH_PRODUCT_MM3D, que roda
// sempre com a tela única do dekui) usa o quadro 16:9; o OoT3D e o host, 1
// (nenhum draw muda). Guarda em tests/switch/test_bug_guards.py.
[[nodiscard]] constexpr float ProductPicaUiFrameExtensionY() noexcept {
#if defined(TRIAEVUM_SWITCH_PRODUCT_MM3D)
    return kMm3dUiFrameExtensionY;
#else
    return 1.0F;
#endif
}

// O viewport é a tela de cima inteira (IsMm3dTopScreenCanvas do upstream): no
// canto, 400 no eixo largo e 240 ou 480 (resolução dobrada) no outro.
[[nodiscard]] constexpr bool IsPicaTopScreenCanvasViewport(float x, float y, float width,
                                                           float height) noexcept {
    return x == 0.0F && y == 0.0F && height == 400.0F && (width == 240.0F || width == 480.0F);
}

// Posto no quadro nativo (não esticado, não fade de tela cheia, não a
// perspectiva compensada dos menus).
[[nodiscard]] constexpr bool PicaPlacedOnCanvas(const Oot3d::GlWidescreenDrawPlacement& placement) noexcept {
    return placement.Canvas && !placement.FillTarget && !placement.CompensateWidening;
}

// O fator de um draw: o do produto só para UI (domínio Ui) posta no quadro com
// o viewport da tela inteira; 1 para todo o resto.
[[nodiscard]] constexpr float PicaUiFrameExtensionForDraw(float productExtension, bool uiDomain,
                                                          const Oot3d::GlWidescreenDrawPlacement& placement,
                                                          float viewportX, float viewportY, float viewportWidth,
                                                          float viewportHeight) noexcept {
    return productExtension > 1.0F && uiDomain && PicaPlacedOnCanvas(placement) &&
                   IsPicaTopScreenCanvasViewport(viewportX, viewportY, viewportWidth, viewportHeight)
               ? productExtension
               : 1.0F;
}

struct PicaUiFramePresentedAxis {
    Oot3d::GlWidescreenPresentedAxis Axis;
    // Multiplicador do clip Y do draw (1 + clip_scale_delta.y).
    float ClipScaleY = 1.0F;
};

// ResolveGlWidescreenPresentedAxis com o quadro da UI: o viewport do quadro
// nativo de hoje ganha uma margem inteira de cada lado (o quadro, com o mesmo
// centro) e o clip Y encolhe para a largura de hoje sobre a do quadro, então
// a tela nativa fica nos mesmos pixels. Recorte: sem recorte do jogo, ou com
// um que cobre o viewport no eixo largo, o quadro (dentro do alvo); um recorte
// parcial limita conteúdo, que continua nos pixels de hoje (o
// PicaUiFrameContentCanvas do upstream), então fica o de hoje. Sem margem
// alguma no alvo (saída mais estreita que o quadro) as margens saem cortadas
// pelo alvo, sem encolher a tela; o Switch apresenta sempre em 16:9.
[[nodiscard]] inline PicaUiFramePresentedAxis ResolvePicaUiFramePresentedAxis(
    const Oot3d::GlWidescreenDrawPlacement& placement, const Oot3d::GlWidescreenPresentedAxisInput& input,
    float extension) noexcept {
    PicaUiFramePresentedAxis result{Oot3d::ResolveGlWidescreenPresentedAxis(placement, input), 1.0F};
    const int32_t contentBegin = result.Axis.ViewportBegin;
    const int32_t contentEnd = result.Axis.ViewportEnd;
    const int32_t content = contentEnd - contentBegin;
    if (!(extension > 1.0F) || !PicaPlacedOnCanvas(placement) || content <= 0) {
        return result;
    }
    const auto margin = static_cast<int32_t>(
        std::lround(static_cast<float>(content) * (extension - 1.0F) * 0.5F));
    result.Axis.ViewportBegin = contentBegin - margin;
    result.Axis.ViewportEnd = contentEnd + margin;
    result.ClipScaleY = static_cast<float>(content) / static_cast<float>(content + 2 * margin);
    const bool scissorSpansViewport =
        !input.GuestScissor || (static_cast<float>(input.ScissorY1) <= input.ViewportY &&
                                static_cast<float>(input.ScissorY2) + 1.0F >= input.ViewportY + input.ViewportHeight);
    if (scissorSpansViewport) {
        result.Axis.ScissorBegin = std::max<int32_t>(0, result.Axis.ViewportBegin);
        result.Axis.ScissorEnd =
            std::min<int32_t>(static_cast<int32_t>(input.TargetHeight), result.Axis.ViewportEnd);
        result.Axis.ScissorEnd = std::max(result.Axis.ScissorEnd, result.Axis.ScissorBegin);
    }
    return result;
}

// Grava clip_scale_delta = (0, clipScaleY - 1) no bloco de vértice empacotado
// (kPicaPackedVertexClipScaleDeltaOffset). Falso se o bloco não chega lá.
[[nodiscard]] inline bool WritePicaClipScaleDelta(std::span<uint8_t> block, float clipScaleY) noexcept {
    constexpr size_t kAt = Oot3d::kPicaPackedVertexClipScaleDeltaOffset;
    const float delta[2] = {0.0F, clipScaleY - 1.0F};
    if (block.size() < kAt + sizeof(delta)) {
        return false;
    }
    std::memcpy(block.data() + kAt, delta, sizeof(delta));
    return true;
}

// As linhas do gerador do upstream (d37c62fb, oot3d_native_pica_shader_gen.cpp):
// o membro depois de flip_viewport e a escala antes do flip.
inline constexpr std::string_view kPicaFlipViewportMember = "    int flip_viewport;\n";
inline constexpr std::string_view kPicaClipScaleDeltaMember = "    vec2 clip_scale_delta;\n";
inline constexpr std::string_view kPicaFlipViewportLine =
    "    if (uniforms.flip_viewport != 0) pica_position.y = -pica_position.y;\n";
inline constexpr std::string_view kPicaClipScaleDeltaLine =
    "    pica_position.xy *= vec2(1.0) + uniforms.clip_scale_delta;\n";

// O vertex shader canônico de um draw no quadro: o texto que o gerador do
// upstream produz (mesma chave do pack se um dia o gerador daqui ganhar as
// linhas). Falso, com `framed` vazio, se o texto já tem o delta ou não tem
// cada âncora exatamente uma vez, na ordem.
[[nodiscard]] inline bool AddPicaClipScaleDelta(std::string_view canonical, std::string& framed) {
    framed.clear();
    const auto once = [&](std::string_view needle) {
        const size_t at = canonical.find(needle);
        return at != std::string_view::npos && canonical.find(needle, at + 1U) == std::string_view::npos
                   ? at
                   : std::string_view::npos;
    };
    if (canonical.find("clip_scale_delta") != std::string_view::npos) {
        return false;
    }
    const size_t member = once(kPicaFlipViewportMember);
    const size_t line = once(kPicaFlipViewportLine);
    if (member == std::string_view::npos || line == std::string_view::npos || line < member) {
        return false;
    }
    const size_t afterMember = member + kPicaFlipViewportMember.size();
    framed.reserve(canonical.size() + kPicaClipScaleDeltaMember.size() + kPicaClipScaleDeltaLine.size());
    framed.append(canonical.substr(0U, afterMember));
    framed.append(kPicaClipScaleDeltaMember);
    framed.append(canonical.substr(afterMember, line - afterMember));
    framed.append(kPicaClipScaleDeltaLine);
    framed.append(canonical.substr(line));
    return true;
}

} // namespace Fast::Deko3d
