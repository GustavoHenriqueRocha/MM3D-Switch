#include "mm3d_ui_composition.h"

#include <algorithm>
#include <array>

namespace Oot3dNativeGame {
namespace {

struct UiScope {
    std::uint32_t EntryPc;
    std::uint32_t ReturnPc;
};

// Os escopos Ui do upstream d37c62fb (kScopes de mm3d_pica_composition.cpp).
constexpr std::array kUiScopes{
    // 0x0011EFAC: as duas listas da cena 2D.
    UiScope{kMm3dRenderListVisitEntry, 0x0011EFD4U},
    UiScope{kMm3dRenderListVisitEntry, 0x0011EFF4U},
    // Fila de layouts 2D (0x001267E8): cada dono, dos dois laços, e o finalizador.
    UiScope{kMm3dLayoutOwnerDrawEntry, 0x00126998U},
    UiScope{kMm3dLayoutOwnerDrawEntry, 0x00126A64U},
    UiScope{kMm3dLayoutDrawEntry, 0x001269DCU},
    UiScope{kMm3dLayoutDrawEntry, 0x00126AA8U},
    // Filas de quads 2D 4 e 5 do desenho do quadro (0x00110D84/0x00110DB4).
    UiScope{kMm3dQuadQueueDrawEntry, 0x00110D88U},
    UiScope{kMm3dQuadQueueDrawEntry, 0x00110DB8U},
};

constexpr auto BuildHookPcs() {
    std::array<std::uint32_t, kUiScopes.size() * 2U + 1U> pcs{};
    std::size_t cursor = 0;
    for (const auto& scope : kUiScopes) {
        pcs[cursor++] = scope.EntryPc;
        pcs[cursor++] = scope.ReturnPc;
    }
    pcs[cursor++] = kMm3dRenderListVisitEntry; // relógio (LR do mundo opaco)
    std::sort(pcs.begin(), pcs.end());
    return pcs;
}
constexpr auto kHookPcsWithDuplicates = BuildHookPcs();
constexpr std::size_t kHookPcCount = [] {
    std::size_t count = 0;
    for (std::size_t i = 0; i < kHookPcsWithDuplicates.size(); ++i)
        if (i == 0 || kHookPcsWithDuplicates[i] != kHookPcsWithDuplicates[i - 1]) ++count;
    return count;
}();
constexpr auto kHookPcs = [] {
    std::array<std::uint32_t, kHookPcCount> pcs{};
    std::size_t cursor = 0;
    for (std::size_t i = 0; i < kHookPcsWithDuplicates.size(); ++i)
        if (i == 0 || kHookPcsWithDuplicates[i] != kHookPcsWithDuplicates[i - 1])
            pcs[cursor++] = kHookPcsWithDuplicates[i];
    return pcs;
}();

// A GPU roda a lista um quadro de cena depois de montada.
constexpr std::uint64_t kSpanLifetimeSceneFrames = 2U;
// Um passe maior que isso saiu da lista em que começou (valor do upstream).
constexpr std::uint32_t kMaximumScopeBytes = 0x00400000U;

} // namespace

std::span<const std::uint32_t> Mm3dUiCompositionTracker::HookPcs() noexcept { return kHookPcs; }

void Mm3dUiCompositionTracker::ObserveBlockEntry(std::uint32_t pc, const oot3d::recomp::a32::GuestState& state,
                                                 oot3d::recomp::a32::MemoryBus& memory) {
    if (mActive.has_value() && pc == mActive->ReturnPc) {
        const ActiveScope scope = *mActive;
        mActive.reset();
        std::uint32_t end = 0;
        if (!memory.Read32(kMm3dCommandListCursorAddress, &end)) {
            ++mStats.ReadFailures;
        } else if (end == scope.BeginAddress) {
            ++mStats.EmptyScopes;
        } else if (end < scope.BeginAddress || (end & 7U) != 0U || (scope.BeginAddress & 7U) != 0U ||
                   end - scope.BeginAddress > kMaximumScopeBytes) {
            ++mStats.InvalidRanges;
        } else {
            Record(scope.BeginAddress, end, scope.Attribution);
        }
        return;
    }
    if (pc == kMm3dRenderListVisitEntry && state.r[14] == kMm3dOpaqueWorldVisitReturn) {
        const std::uint64_t frame = ++mStats.SceneFrames;
        const auto expired = std::remove_if(mSpans.begin(), mSpans.end(), [frame](const RecordedSpan& span) {
            return span.SceneFrame + kSpanLifetimeSceneFrames < frame;
        });
        mStats.ExpiredSpans += static_cast<std::uint64_t>(mSpans.end() - expired);
        mSpans.erase(expired, mSpans.end());
        return;
    }
    const auto scope = std::find_if(kUiScopes.begin(), kUiScopes.end(), [&](const UiScope& candidate) {
        return candidate.EntryPc == pc && candidate.ReturnPc == state.r[14];
    });
    if (scope == kUiScopes.end()) return;
    if (mActive.has_value()) {
        ++mStats.NestedScopeEntries;
        return;
    }
    std::uint32_t begin = 0;
    if (!memory.Read32(kMm3dCommandListCursorAddress, &begin)) {
        ++mStats.ReadFailures;
        return;
    }
    ++mStats.ScopeEntries;
    mActive = ActiveScope{scope->ReturnPc, begin,
                          {Oot3dPicaCompositionLayer::Ui, Oot3dPicaCompositionProvenance::NativeUiLifecycle,
                           scope->EntryPc, scope->ReturnPc}};
}

void Mm3dUiCompositionTracker::Record(std::uint32_t begin, std::uint32_t end,
                                      const Oot3dPicaCompositionAttribution& attribution) {
    // Um quadro novo que escreve os mesmos bytes troca o que estava lá.
    const auto overlapped = std::remove_if(mSpans.begin(), mSpans.end(), [begin, end](const RecordedSpan& span) {
        return span.Span.BeginAddress < end && begin < span.Span.EndAddress;
    });
    mStats.ReplacedSpans += static_cast<std::uint64_t>(mSpans.end() - overlapped);
    mSpans.erase(overlapped, mSpans.end());
    const auto at = std::lower_bound(mSpans.begin(), mSpans.end(), begin,
                                     [](const RecordedSpan& span, std::uint32_t address) {
                                         return span.Span.BeginAddress < address;
                                     });
    Oot3dPicaCommandListCompositionSpan span;
    span.BeginAddress = begin;
    span.EndAddress = end;
    span.Attribution = attribution;
    mSpans.insert(at, {span, mStats.SceneFrames});
    ++mStats.RecordedSpans;
}

bool Mm3dUiCompositionTracker::TakeCommandListCompositionSpans(
    std::uint32_t commandListAddress, std::uint32_t commandListSize,
    std::vector<Oot3dPicaCommandListCompositionSpan>& spans, std::string*) {
    spans.clear();
    const std::uint64_t listEnd = std::uint64_t{commandListAddress} + commandListSize;
    for (const auto& recorded : mSpans)
        if (recorded.Span.BeginAddress >= commandListAddress && recorded.Span.EndAddress <= listEnd)
            spans.push_back(recorded.Span);
    return true;
}

void Mm3dUiCompositionTracker::Reset() noexcept {
    mActive.reset();
    mSpans.clear();
    mStats = {};
}

} // namespace Oot3dNativeGame
