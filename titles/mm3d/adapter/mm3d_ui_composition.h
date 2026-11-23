#pragma once

// TriAevum: os escopos de UI do MM3D, para o 16:9 do deko3d não esticar HUD,
// menus e textos 2D (domínio Ui da política de widescreen que o OoT3D já usa).
//
// Só a regra de identificação do rastreador de composição do upstream
// (d37c62fb, tools/oot3d/native_game_runtime/mm3d_pica_composition.cpp): um
// escopo é a entrada numa função de desenho com o LR de um chamador de UI até a
// chegada a esse LR; a faixa que o cursor da lista de comandos (0x006A3A88)
// andou nesse meio vira um span Ui. O passe opaco do mundo só marca o quadro de
// cena (o span vale dois quadros: a GPU roda a lista um quadro depois). Ficam de
// fora a iluminação e os escopos do mundo e do céu do upstream: o mundo segue no
// domínio que já tem.

#include "oot3d_native_pica_frontend.h"
#include "recomp/a32_runtime.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

// MM3D v1.1 (code.bin 6eec27b1...), valores do upstream d37c62fb.
inline constexpr std::uint32_t kMm3dCommandListCursorAddress = 0x006A3A88U;
// Visita de uma lista de renderização (o mundo e a cena 2D chamam a mesma).
inline constexpr std::uint32_t kMm3dRenderListVisitEntry = 0x005EF054U;
// O retorno da visita da lista opaca do mundo: o relógio de quadro de cena.
inline constexpr std::uint32_t kMm3dOpaqueWorldVisitReturn = 0x0011EF3CU;
inline constexpr std::uint32_t kMm3dLayoutDrawEntry = 0x001262E0U;
inline constexpr std::uint32_t kMm3dLayoutOwnerDrawEntry = 0x00126294U;
inline constexpr std::uint32_t kMm3dQuadQueueDrawEntry = 0x0012C6A8U;

struct Mm3dUiCompositionStats {
    std::uint64_t SceneFrames = 0;
    std::uint64_t ScopeEntries = 0;
    std::uint64_t NestedScopeEntries = 0;
    std::uint64_t EmptyScopes = 0;
    std::uint64_t InvalidRanges = 0;
    std::uint64_t ReadFailures = 0;
    std::uint64_t RecordedSpans = 0;
    std::uint64_t ReplacedSpans = 0;
    std::uint64_t ExpiredSpans = 0;
};

class Mm3dUiCompositionTracker final : public Oot3dPicaCommandListCompositionProvider {
  public:
    // PCs de entrada e de retorno que o despachante precisa ver (início de bloco
    // e saída observável do whole-AOT).
    static std::span<const std::uint32_t> HookPcs() noexcept;

    void ObserveBlockEntry(std::uint32_t pc, const oot3d::recomp::a32::GuestState& state,
                           oot3d::recomp::a32::MemoryBus& memory);
    // Os spans inteiros dentro da lista submetida (o frontend recusa a lista se
    // um span sair dela).
    bool TakeCommandListCompositionSpans(std::uint32_t commandListAddress, std::uint32_t commandListSize,
                                         std::vector<Oot3dPicaCommandListCompositionSpan>& spans,
                                         std::string* error = nullptr) override;
    void Reset() noexcept;
    const Mm3dUiCompositionStats& Statistics() const noexcept { return mStats; }

  private:
    struct ActiveScope {
        std::uint32_t ReturnPc = 0;
        std::uint32_t BeginAddress = 0;
        Oot3dPicaCompositionAttribution Attribution;
    };
    struct RecordedSpan {
        Oot3dPicaCommandListCompositionSpan Span;
        std::uint64_t SceneFrame = 0;
    };
    void Record(std::uint32_t begin, std::uint32_t end, const Oot3dPicaCompositionAttribution& attribution);

    std::optional<ActiveScope> mActive;
    std::vector<RecordedSpan> mSpans;
    Mm3dUiCompositionStats mStats;
};

} // namespace Oot3dNativeGame
