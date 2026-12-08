#pragma once

// Perfil de título do runtime CTR: o que é específico do OoT3D e só pode ser
// ligado quando o processo montado é mesmo o OoT3D.
//
// O host, o processo e o boot probe nasceram para um título só. Várias
// peças estão presas a endereços guest do code.bin do OoT3D (núcleos nativos
// escritos à mão em PCs fixos, substituições de guest_overrides.json, o
// desbloqueio do Master Quest no system.dat). Num outro code.bin esses PCs
// caem no meio de funções quaisquer e corromperiam o processo. O perfil é
// escolhido pelo program id do ExHeader (process.title_id do manifesto do
// processo); manifesto sem title_id é um manifesto antigo do OoT3D e mantém
// o comportamento de sempre.
//
// Defaults do NativeA32CtrHostConfig = perfil OoT3D: o Zelda não muda.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace Oot3dNativeGame {

enum class CtrTitleKind : uint8_t {
    Oot3d,
    Generic,
    // Majora's Mask 3D EUR (Rev 1): o genérico mais os PCs do code.bin dele
    // que o produto Switch usa (fronteira de quadro).
    Mm3d,
};

// Como o runtime acha a fronteira de quadro do jogo (ctr_frame_boundary.h).
enum class CtrFrameBoundarySource : uint8_t {
    // PCs do code.bin do OoT3D (GameState_Update 0x00417014 + limitador).
    Oot3dGuestPcs,
    // Commit de framebuffer no GSP apresentado no VBlank: qualquer título.
    GspPresent,
    // PCs do code.bin de um título conhecido (CtrTitleProfile::GuestFrameBoundary),
    // conferidos pelas palavras de guarda antes de valer.
    TitleGuestPcs,
};

// Um PC do code.bin e as quatro primeiras palavras da instrução dele: o PC só
// vale se o code.bin carregado tem essas palavras ali (outra revisão do mesmo
// title id tem outro código no mesmo endereço).
struct CtrGuestPcSite {
    uint32_t Pc = 0;
    std::array<uint32_t, 4> Words{};
};

// Fronteira de quadro por PCs de um título: FrameStart fecha um quadro (como
// o GameState_Update do OoT3D); os do limitador só entram nos ganchos e nas
// contagens (o OoT3D usa os dele na política de frame rate).
struct CtrTitleGuestFrameBoundary {
    CtrGuestPcSite FrameStart;
    std::array<CtrGuestPcSite, 3> Pacing{};
};

struct CtrTitleProfile {
    CtrTitleKind Kind = CtrTitleKind::Oot3d;
    std::optional<uint64_t> TitleId;
    // Prefixo de arquivos do probe (save data, relatórios).
    std::string_view Name = "oot3d";
    // Núcleos nativos manuais em PCs do OoT3D (oot3d_native_compiled_functions.cpp:
    // PicaCommandWriter 0x00307BD8, memcpy 0x00371738, Mtx3x4 0x0036C174,
    // efeitos de áudio...). Em outro título: desligado.
    bool ManualCompiledFunctions = true;
    // Substituições nativas (guest_overrides.json no OoT3D,
    // guest_overrides_mm3d.json no MM3D; só existem se os prólogos foram
    // aplicados no C++ do título; o liga/desliga em tempo de execução as anula).
    bool GuestOverrides = true;
    // config/unlock_master_quest / TRIAEVUM_UNLOCK_MASTER_QUEST mexe no
    // primeiro byte de /system.dat do save: só no OoT3D.
    bool MasterQuestUnlock = true;
    // srv:GetServiceHandle de serviço desconhecido devolve uma sessão stub que
    // registra cada comando IPC no stderr e responde sucesso, em vez de parar
    // o boot. O OoT3D nunca pede serviço desconhecido; fica desligado nele.
    bool StubUnknownServices = false;
    // WaitSynchronization1/N respeitam o timeout (0 = consulta, >0 = prazo).
    // O host do OoT3D sempre tratou toda espera como infinita; mantido.
    bool KernelWaitTimeouts = false;
    // RTC fixo do probe (ms desde a época CTR "1900"; ver
    // NativeA32CtrHostConfig::FixedDateTimeMilliseconds).
    uint64_t ProbeDateTimeMilliseconds = 3517257600000ULL; // 2011-06-16
    // Executável com janela (oot3d_native_a32_window_setup.cpp): ganchos por
    // PC do code.bin do OoT3D (projeção 16:9, PlayState/Player, composição
    // PICA, ciclo de vida da UI, TopScreen, efeitos, diagnósticos) e os
    // caminhos nativos presos a esses PCs (typed gameplay, mass AOT, true
    // AOT). Em outro título: só o whole-AOT do próprio título.
    bool Oot3dGuestHooks = true;
    // --ui-profile topscreen (HUD/16:9 do OoT3D) só existe no OoT3D.
    bool TopScreenUi = true;
    // Tela de baixo como picture-in-picture no canto da janela. O OoT3D
    // apresenta a dele pelo próprio ciclo de vida da UI (frontend nativo).
    bool BottomScreenPictureInPicture = false;
    // Transferência de dentro de um alvo de render (sub-retângulo) vai para a
    // GPU: o SM3DL desenha a tela de baixo nas linhas de baixo do alvo de cima.
    // O OoT3D não faz isso; fica no caminho de CPU de sempre.
    bool SubRectDisplayTransfers = false;
    // A tela mostra só a parte da cópia que o LCD vê (400 ou 320 colunas de
    // 240 pixels a partir do endereço da tela): o MK7 aponta a de cima 16
    // linhas dentro de uma cópia de 416 com linhas de 256 pixels. O OoT3D
    // apresenta a cópia inteira (TopScreen 16:9); fica como sempre.
    bool LcdScreenCrop = false;
    // Textura no endereço de um alvo de cor ou da saída de um DisplayTransfer
    // tiled lê a imagem da GPU (deko3d, gfx_deko3d_pica_feedback.h): brilho,
    // rastro e bloom em ping-pong do MM3D (Tael na abertura). No OoT3D fica
    // o preto transparente de 93627fa4, como sempre.
    bool GpuFeedbackTextures = false;
    // Mira por giroscópio no Switch: o sensor de seis eixos do console
    // (oot3d_switch_motion.h) vira o movimento de controle que o SDL do
    // devkitPro não informa. Só testado no OoT3D; em outro título o sensor
    // fica desligado e o movimento segue só o que o SDL informar.
    bool SwitchConsoleMotion = true;
    // 60 FPS interpolado: desenho cujo shader não tem as coordenadas de
    // textura conhecidas (só o layout Cmb do OoT3D as tem) fica com os
    // vértices do quadro atual no quadro do meio. Partícula com UV de atlas
    // escrito pela CPU virava retângulo (névoa dos White Boes no MM3D, 08/12).
    // O OoT3D segue interpolando como sempre.
    bool HoldUntrackedVertexValues = false;
    // Fronteira de quadro: no OoT3D, pelos PCs de sempre (Zelda não muda).
    CtrFrameBoundarySource FrameBoundary =
        CtrFrameBoundarySource::Oot3dGuestPcs;
    // Só com FrameBoundary == TitleGuestPcs.
    std::optional<CtrTitleGuestFrameBoundary> GuestFrameBoundary;
};

// Program ids conhecidos do OoT3D (JPN, USA, EUR).
constexpr bool IsOot3dTitleId(uint64_t titleId) noexcept {
    switch (titleId) {
    case 0x0004000000033400ULL:
    case 0x0004000000033500ULL:
    case 0x0004000000033600ULL:
        return true;
    default:
        return false;
    }
}

// Majora's Mask 3D EUR. A ROM do port é a EUR Rev 1 (CTR-P-AJRP); a Rev 0
// tem o mesmo program id, por isso os PCs do perfil vêm com palavras de guarda.
inline constexpr uint64_t kMm3dEurTitleId = 0x0004000000125600ULL;

constexpr bool IsMm3dTitleId(uint64_t titleId) noexcept {
    return titleId == kMm3dEurTitleId;
}

// PCs do code.bin do MM3D EUR Rev 1 (upstream coccofresco/TriAevum,
// titles/mm3d/adapter/mm3d_timing_observer.h, "EUR v1.1, MAP_4 G5.01/.02/.04";
// docs/pesquisas/2026-11-23-mm3d-mapa-especifico.md). No MM3D o r0 do
// GameState_Update é o contexto gráfico e o GameState vem em r1.
inline constexpr CtrTitleGuestFrameBoundary kMm3dGuestFrameBoundary{
    {0x00106750U, {0xE92D5FF3U, 0xE1A04000U, 0xED2D8B06U, 0xE24DDE76U}},
    {{
        {0x00124EC0U, {0xE92D41F0U, 0xE1A04000U, 0xE1A06002U, 0xE5D00004U}},
        {0x00124F6CU, {0xE5960010U, 0xE59410D0U, 0xE1510000U, 0xCAFFFFF9U}},
        {0x00124F7CU, {0xE1C40CDCU, 0xE5B62010U, 0xE596300CU, 0xE0421001U}},
    }},
};

inline CtrTitleProfile Oot3dTitleProfile(
    std::optional<uint64_t> titleId = std::nullopt) {
    CtrTitleProfile profile;
    profile.TitleId = titleId;
    return profile;
}

// Qualquer outro título: nada preso a endereço do OoT3D, serviços
// desconhecidos registrados em vez de travar, timeouts do kernel reais.
inline CtrTitleProfile GenericTitleProfile(std::optional<uint64_t> titleId) {
    CtrTitleProfile profile;
    profile.Kind = CtrTitleKind::Generic;
    profile.TitleId = titleId;
    profile.Name = "ctr_title";
    profile.ManualCompiledFunctions = false;
    profile.GuestOverrides = false;
    profile.MasterQuestUnlock = false;
    profile.StubUnknownServices = true;
    profile.KernelWaitTimeouts = true;
    profile.ProbeDateTimeMilliseconds = 3530649600000ULL; // 2011-11-18
    profile.FrameBoundary = CtrFrameBoundarySource::GspPresent;
    profile.Oot3dGuestHooks = false;
    profile.TopScreenUi = false;
    profile.BottomScreenPictureInPicture = true;
    profile.SubRectDisplayTransfers = true;
    profile.LcdScreenCrop = true;
    profile.GpuFeedbackTextures = true;
    profile.SwitchConsoleMotion = false;
    return profile;
}

// MM3D: tudo do genérico (nenhum PC do OoT3D) e a fronteira de quadro pelos
// PCs dele. Nome "mm3d" no probe (save data e relatório). As substituições
// nativas ficam ligadas: o C++ do MM3D só tem os prólogos dos PCs dele
// (guest_overrides_mm3d.json), nunca os do OoT3D.
inline CtrTitleProfile Mm3dTitleProfile(std::optional<uint64_t> titleId) {
    CtrTitleProfile profile = GenericTitleProfile(titleId);
    profile.Kind = CtrTitleKind::Mm3d;
    profile.Name = "mm3d";
    profile.GuestOverrides = true;
    profile.FrameBoundary = CtrFrameBoundarySource::TitleGuestPcs;
    profile.GuestFrameBoundary = kMm3dGuestFrameBoundary;
    profile.HoldUntrackedVertexValues = true;
    return profile;
}

// Os PCs do perfil valem para o code.bin carregado? read32(endereço, &palavra)
// lê do code.bin (false = fora dos segmentos). Sem PCs no perfil: true.
template <class Read32>
bool CtrTitleGuestPcsMatch(const CtrTitleProfile& profile, Read32&& read32) {
    if (!profile.GuestFrameBoundary.has_value()) {
        return profile.FrameBoundary != CtrFrameBoundarySource::TitleGuestPcs;
    }
    const auto matches = [&](const CtrGuestPcSite& site) {
        for (size_t index = 0; index < site.Words.size(); ++index) {
            uint32_t word = 0;
            if (!read32(site.Pc + static_cast<uint32_t>(index * 4U), word) ||
                word != site.Words[index]) {
                return false;
            }
        }
        return true;
    };
    if (!matches(profile.GuestFrameBoundary->FrameStart)) {
        return false;
    }
    for (const auto& site : profile.GuestFrameBoundary->Pacing) {
        if (!matches(site)) {
            return false;
        }
    }
    return true;
}

// Code.bin que não confere: o perfil volta à fronteira genérica do GSP.
inline void FallBackToGspFrameBoundary(CtrTitleProfile& profile) {
    profile.FrameBoundary = CtrFrameBoundarySource::GspPresent;
    profile.GuestFrameBoundary.reset();
}

inline CtrTitleProfile SelectCtrTitleProfile(std::optional<uint64_t> titleId) {
    if (!titleId.has_value() || IsOot3dTitleId(*titleId)) {
        return Oot3dTitleProfile(titleId);
    }
    if (IsMm3dTitleId(*titleId)) {
        return Mm3dTitleProfile(titleId);
    }
    return GenericTitleProfile(titleId);
}

} // namespace Oot3dNativeGame
