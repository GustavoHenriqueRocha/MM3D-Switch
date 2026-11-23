// TriAevum: os escopos de UI do MM3D (mm3d_ui_composition.h), com dado sintético.
//
// A "memória" é só o cursor da lista de comandos (0x006A3A88); cada passe do jogo é
// simulado como entrada no PC do escopo (LR = retorno), avanço do cursor e chegada ao
// retorno.
#include "mm3d_ui_composition.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string_view>

namespace {

using namespace Oot3dNativeGame;
namespace a32 = oot3d::recomp::a32;

int failures = 0;
void Check(bool condition, std::string_view what) {
    if (!condition) {
        std::cerr << "FAIL " << what << '\n';
        ++failures;
    }
}

class CursorMemory final : public a32::MemoryBus {
  public:
    std::map<std::uint32_t, std::uint32_t> Words;
    bool Read32(std::uint32_t address, std::uint32_t* value) override {
        const auto found = Words.find(address);
        if (found == Words.end()) return false;
        *value = found->second;
        return true;
    }
    bool Write32(std::uint32_t address, std::uint32_t value) override {
        Words[address] = value;
        return true;
    }
};

struct Guest {
    Mm3dUiCompositionTracker Tracker;
    CursorMemory Memory;
    a32::GuestState State{};
    std::uint32_t Cursor = 0x20000000U;
    Guest() { Memory.Words[kMm3dCommandListCursorAddress] = Cursor; }
    // Um passe: entra em `entry` com LR = `ret`, escreve `bytes` e volta.
    void Pass(std::uint32_t entry, std::uint32_t ret, std::uint32_t bytes) {
        State.r[14] = ret;
        Tracker.ObserveBlockEntry(entry, State, Memory);
        Cursor += bytes;
        Memory.Words[kMm3dCommandListCursorAddress] = Cursor;
        Tracker.ObserveBlockEntry(ret, State, Memory);
    }
    void Frame() { Pass(kMm3dRenderListVisitEntry, 0x0011EF3CU, 0x100U); }
    std::vector<Oot3dPicaCommandListCompositionSpan> Spans() {
        std::vector<Oot3dPicaCommandListCompositionSpan> spans;
        Check(Tracker.TakeCommandListCompositionSpans(0x20000000U, 0x1000U, spans), "TakeCommandListCompositionSpans");
        return spans;
    }
};

// Os 8 escopos de UI do upstream (d37c62fb) viram spans Ui; o passe do mundo é só o
// relógio e não vira span nenhum (o domínio do mundo continua o de antes).
void TestUiScopesBecomeUiSpans() {
    Guest g;
    g.Frame();
    const std::array<std::pair<std::uint32_t, std::uint32_t>, 8> scopes{{
        {kMm3dRenderListVisitEntry, 0x0011EFD4U}, {kMm3dRenderListVisitEntry, 0x0011EFF4U},
        {kMm3dLayoutOwnerDrawEntry, 0x00126998U}, {kMm3dLayoutOwnerDrawEntry, 0x00126A64U},
        {kMm3dLayoutDrawEntry, 0x001269DCU},      {kMm3dLayoutDrawEntry, 0x00126AA8U},
        {kMm3dQuadQueueDrawEntry, 0x00110D88U},   {kMm3dQuadQueueDrawEntry, 0x00110DB8U},
    }};
    for (const auto& [entry, ret] : scopes) g.Pass(entry, ret, 0x20U);
    const auto spans = g.Spans();
    Check(spans.size() == scopes.size(), "um span por escopo de UI, nenhum do mundo");
    bool allUi = true, ordered = true;
    for (std::size_t i = 0; i < spans.size(); ++i) {
        allUi = allUi && spans[i].Attribution.Layer == Oot3dPicaCompositionLayer::Ui &&
                spans[i].Attribution.Provenance == Oot3dPicaCompositionProvenance::NativeUiLifecycle &&
                spans[i].EndAddress - spans[i].BeginAddress == 0x20U;
        ordered = ordered && (i == 0 || spans[i - 1].EndAddress <= spans[i].BeginAddress);
    }
    Check(allUi, "camada Ui, proveniência NativeUiLifecycle, faixa do passe");
    Check(ordered, "spans ordenados e disjuntos");
    Check(spans.front().BeginAddress == 0x20000100U, "o primeiro span começa onde o passe de UI começou");
    Check(std::all_of(Mm3dUiCompositionTracker::HookPcs().begin(), Mm3dUiCompositionTracker::HookPcs().end(),
                      [](std::uint32_t pc) { return pc >= 0x00100000U; }),
          "ganchos no código do jogo");
}

// O PC de entrada só conta com o LR do escopo: a mesma função chamada de outro lugar
// (o visitante das listas do mundo, 0x005EF054, vem de seis lugares) não é UI.
void TestEntryNeedsTheScopeReturn() {
    Guest g;
    g.Frame();
    g.Pass(kMm3dRenderListVisitEntry, 0x0011EF58U, 0x40U); // lista translúcida do mundo
    g.Pass(kMm3dLayoutDrawEntry, 0x00123456U, 0x40U);
    // Um passe de UI de verdade depois deles: só ele vira span (as entradas de antes não abriram escopo).
    g.Pass(kMm3dLayoutDrawEntry, 0x001269DCU, 0x20U);
    const auto spans = g.Spans();
    Check(spans.size() == 1U && spans[0].BeginAddress == 0x20000180U && spans[0].EndAddress == 0x200001A0U,
          "entrada sem o LR de um escopo de UI não vira span nem abre escopo");
}

// Passe vazio, cursor que volta (outra lista) e escopo aninhado não viram span.
void TestInvalidRanges() {
    Guest g;
    g.Frame();
    g.Pass(kMm3dLayoutDrawEntry, 0x001269DCU, 0U);
    g.State.r[14] = 0x001269DCU;
    g.Tracker.ObserveBlockEntry(kMm3dLayoutDrawEntry, g.State, g.Memory);
    g.Memory.Words[kMm3dCommandListCursorAddress] = g.Cursor - 0x40U;
    g.Tracker.ObserveBlockEntry(0x001269DCU, g.State, g.Memory);
    g.Memory.Words[kMm3dCommandListCursorAddress] = g.Cursor;
    // Aninhado: entra no dono e, dentro dele, no finalizador.
    g.State.r[14] = 0x00126998U;
    g.Tracker.ObserveBlockEntry(kMm3dLayoutOwnerDrawEntry, g.State, g.Memory);
    g.State.r[14] = 0x001269DCU;
    g.Tracker.ObserveBlockEntry(kMm3dLayoutDrawEntry, g.State, g.Memory);
    g.Cursor += 0x10U;
    g.Memory.Words[kMm3dCommandListCursorAddress] = g.Cursor;
    g.Tracker.ObserveBlockEntry(0x00126998U, g.State, g.Memory);
    const auto spans = g.Spans();
    const auto& stats = g.Tracker.Statistics();
    Check(spans.size() == 1U && spans[0].EndAddress - spans[0].BeginAddress == 0x10U,
          "só o escopo externo fica, com a faixa toda");
    Check(stats.EmptyScopes == 1U && stats.InvalidRanges == 1U && stats.NestedScopeEntries == 1U,
          "vazio, faixa inválida e aninhado contados");
}

// A lista é montada um quadro antes de a GPU rodar: o span vale por dois quadros de
// cena e some depois; um quadro novo que escreve os mesmos bytes troca o span.
void TestLifetimeAndReplacement() {
    Guest g;
    g.Frame();
    g.Pass(kMm3dQuadQueueDrawEntry, 0x00110D88U, 0x20U);
    g.Frame();
    g.Frame();
    Check(g.Spans().size() == 1U, "o span vive dois quadros de cena");
    g.Frame();
    Check(g.Spans().empty(), "e expira no terceiro");
    Guest h;
    h.Frame();
    h.Pass(kMm3dQuadQueueDrawEntry, 0x00110D88U, 0x40U);
    h.Cursor -= 0x40U;
    h.Memory.Words[kMm3dCommandListCursorAddress] = h.Cursor;
    h.Pass(kMm3dQuadQueueDrawEntry, 0x00110DB8U, 0x20U);
    const auto spans = h.Spans();
    Check(spans.size() == 1U && spans[0].Attribution.SourcePc == kMm3dQuadQueueDrawEntry &&
              spans[0].Attribution.NativeValue == 0x00110DB8U,
          "bytes reescritos trocam o span antigo");
    h.Tracker.Reset();
    Check(h.Spans().empty() && h.Tracker.Statistics().RecordedSpans == 0U, "Reset limpa spans e contagens");
}

// O frontend recusa a lista inteira se um span sair dela (e o OoT3D não muda): só os
// spans dentro da lista submetida são entregues.
void TestOnlySpansOfTheSubmittedList() {
    Guest g;
    g.Frame();
    g.Pass(kMm3dQuadQueueDrawEntry, 0x00110D88U, 0x20U); // 0x20000100..0x20000120
    g.Pass(kMm3dQuadQueueDrawEntry, 0x00110DB8U, 0x20U); // 0x20000120..0x20000140
    std::vector<Oot3dPicaCommandListCompositionSpan> spans;
    Check(g.Tracker.TakeCommandListCompositionSpans(0x20000120U, 0x20U, spans) && spans.size() == 1U &&
              spans[0].BeginAddress == 0x20000120U,
          "só o span da lista submetida");
    Check(g.Tracker.TakeCommandListCompositionSpans(0x20000110U, 0x20U, spans) && spans.empty(),
          "span que atravessa a borda da lista fica de fora");
    Check(g.Tracker.TakeCommandListCompositionSpans(0x30000000U, 0x40U, spans) && spans.empty(),
          "outra lista não recebe nada");
}

// Cursor ilegível: nada é gravado e a falha é contada.
void TestUnreadableCursor() {
    Guest g;
    g.Memory.Words.clear();
    g.State.r[14] = 0x00110D88U;
    g.Tracker.ObserveBlockEntry(kMm3dQuadQueueDrawEntry, g.State, g.Memory);
    Check(g.Spans().empty() && g.Tracker.Statistics().ReadFailures == 1U, "cursor ilegível contado");
}

} // namespace

int main() {
    TestUiScopesBecomeUiSpans();
    TestEntryNeedsTheScopeReturn();
    TestInvalidRanges();
    TestLifetimeAndReplacement();
    TestOnlySpansOfTheSubmittedList();
    TestUnreadableCursor();
    if (failures != 0) {
        std::cerr << failures << " falha(s)\n";
        return 1;
    }
    std::cout << "PASS escopos de UI do MM3D\n";
    return 0;
}
