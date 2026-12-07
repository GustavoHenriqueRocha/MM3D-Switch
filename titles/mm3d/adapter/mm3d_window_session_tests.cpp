// TriAevum: a sessão da tela única do MM3D na janela, com dado sintético.
//
// Imagem: só o código v1.1 dos dois sítios de dificuldade do dekui (o mesmo dado do
// mm3d_single_screen_tests do upstream). Registro A32: blocos montados à mão.
#include "mm3d_window_session.h"

#include "difficulty.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace Oot3dNativeGame;
namespace a32 = oot3d::recomp::a32;
namespace Difficulty = Mm3dDekui::Difficulty;

int failures = 0;
void Check(bool condition, std::string_view what) {
    if (!condition) {
        std::cerr << "FAIL " << what << '\n';
        ++failures;
    }
}

class WordMemory final : public a32::MemoryBus {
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

constexpr std::uint32_t kDamagePc = 0x0021E34CU;
constexpr std::uint32_t kSpawnPc = 0x0022053CU;
// Sentinelas de host, abaixo do código (0x00100000), sempre ligadas: o retorno das
// chamadas ao guest (Mm3dGuestCalls, 0x000FFFF0) e os 5 trampolins do Restoration
// (0x000FFF00-0x000FFF10, StoneDelay/Sot). O guest só chega nelas pelo LR que elas puseram.
constexpr std::uint32_t kReturnSentinel = 0x000FFFF0U;
constexpr std::size_t kHostSentinels = 6U;
std::size_t GamePcs(const std::vector<std::uint32_t>& pcs) {
    return static_cast<std::size_t>(std::count_if(pcs.begin(), pcs.end(), [](std::uint32_t pc) { return pc >= 0x00100000U; }));
}

WordMemory DifficultyCode() {
    WordMemory memory;
    for (std::size_t i = 0; i < Difficulty::HealthCode.size(); ++i)
        memory.Words[kDamagePc - 0x38U + 4U * i] = Difficulty::HealthCode[i];
    for (std::size_t i = 0; i < Difficulty::SpawnCode.size(); ++i)
        memory.Words[kSpawnPc + 4U * i] = Difficulty::SpawnCode[i];
    return memory;
}

// Registro com um bloco vazio em cada PC dado (FindBlock só procura o PC).
struct FakeRegistry {
    std::vector<a32::Block> Blocks;
    a32::BlockShard Shard{};
    a32::Registry Registry{};
    explicit FakeRegistry(std::vector<std::uint32_t> pcs) {
        std::sort(pcs.begin(), pcs.end());
        for (const auto pc : pcs) Blocks.push_back(a32::Block{pc, nullptr, 0U, false});
        Shard = {Blocks.front().pc, Blocks.back().pc, Blocks.data(), static_cast<std::uint32_t>(Blocks.size())};
        Registry = {&Shard, 1U, nullptr, 0U};
    }
};

struct Installed {
    a32::NativeFunctionCallback Callback = nullptr;
    void* User = nullptr;
    std::vector<std::uint32_t> Pcs;
    int Calls = 0;
};

Mm3dWindowSession::InstallCallback Recorder(Installed& out) {
    return [&out](a32::NativeFunctionCallback callback, void* user, std::vector<std::uint32_t> pcs) {
        out = {callback, user, std::move(pcs), out.Calls + 1};
    };
}

// Com os blocos no registro, os três sítios de dificuldade ligam, o callback do processo
// recebe exatamente esses PCs e o sítio de dano roda pelo callback instalado.
void TestMountEnablesAndInstalls() {
    Mm3dWindowSession session({{}, [] { return std::int64_t{0}; }});
    auto memory = DifficultyCode();
    const auto pcs = session.SitePcs();
    Check(std::is_sorted(pcs.begin(), pcs.end()) && std::adjacent_find(pcs.begin(), pcs.end()) == pcs.end(),
          "SitePcs ordenados e sem repetição");
    Check(std::binary_search(pcs.begin(), pcs.end(), kDamagePc) &&
              std::binary_search(pcs.begin(), pcs.end(), kDamagePc + 4U) &&
              std::binary_search(pcs.begin(), pcs.end(), kSpawnPc),
          "SitePcs traz os sítios e a instrução seguinte");
    Check(pcs.size() > 500U, "SitePcs cobre dekui e Restoration");
    // As saídas do whole-AOT são só os sítios: PC + 4 e alvos são fronteira de bloco
    // (o despachante retoma ali), não saída. Sair neles custava ~19% das saídas no PC.
    const auto exits = session.ExitPcs();
    Check(std::is_sorted(exits.begin(), exits.end()) && std::binary_search(exits.begin(), exits.end(), kDamagePc) &&
              std::binary_search(exits.begin(), exits.end(), kSpawnPc),
          "ExitPcs traz os sítios");
    Check(!std::binary_search(exits.begin(), exits.end(), kDamagePc + 4U) &&
              !std::binary_search(exits.begin(), exits.end(), 0x0056E494U),
          "ExitPcs sem a instrução seguinte e sem alvo (BomberApproach::ResetPC)");
    Check(exits.size() < pcs.size(), "ExitPcs menor que SitePcs");
    FakeRegistry registry(pcs);
    Installed installed;
    const auto report = session.ImageMounted(memory, &registry.Registry, Recorder(installed));
    Check(report.Enabled == 3U + kHostSentinels, "só os três sítios de dificuldade e as sentinelas ligam");
    Check(report.MissingBlock == 0U, "com o registro completo nenhum sítio fica sem bloco");
    Check(report.Sites == session.Patches().Statistics().size(), "relatório conta todos os sítios");
    Check(installed.Calls == 1 && installed.Callback == &Mm3dGuestPatches::Execute &&
              installed.Pcs == session.Patches().EnabledPcs() && GamePcs(installed.Pcs) == 3U &&
              installed.Pcs.size() == 3U + kHostSentinels &&
              std::binary_search(installed.Pcs.begin(), installed.Pcs.end(), kReturnSentinel),
          "callback instalado com os PCs ligados");
    Difficulty::damage_multiplier = 4;
    a32::GuestState state;
    state.r[2] = 0x30U;
    state.r[4] = static_cast<std::uint32_t>(-8);
    a32::ExecutionResult result;
    Check(installed.Callback(kDamagePc, state, memory, &result, installed.User) && result.pc == kDamagePc + 4U &&
              state.r[2] == 0x10U,
          "o sítio de dano roda pelo callback instalado (dano x4)");
    Difficulty::damage_multiplier = 1;
    Check(Mm3dWindowSession::Describe(report).find("ligados=9") != std::string::npos, "linha de log");
    // Sem a primeira palavra do construtor de frustum (0x00122FE8) na imagem: relatado.
    Check(!report.FrustumBuilder && Mm3dWindowSession::Describe(report).find("frustum=ausente") != std::string::npos,
          "construtor de frustum ausente relatado");
    memory.Words[kMm3dMtx44Frustum] = kMm3dMtx44FrustumFirstWord;
    Mm3dWindowSession other({{}, {}});
    Installed again;
    const auto withFrustum = other.ImageMounted(memory, &registry.Registry, Recorder(again));
    Check(withFrustum.FrustumBuilder && Mm3dWindowSession::Describe(withFrustum).find("frustum=ok") != std::string::npos,
          "construtor de frustum conferido");
}

// Sem bloco no registro o sítio desliga (MissingBlock) e o callback não recebe o PC.
void TestMissingBlockDisables() {
    Mm3dWindowSession session({{}, {}});
    auto memory = DifficultyCode();
    auto pcs = session.SitePcs();
    pcs.erase(std::remove(pcs.begin(), pcs.end(), kSpawnPc), pcs.end());
    FakeRegistry registry(pcs);
    Installed installed;
    const auto report = session.ImageMounted(memory, &registry.Registry, Recorder(installed));
    Check(report.Enabled == 2U + kHostSentinels && report.MissingBlock >= 1U, "sítio sem bloco desliga");
    Check(std::find(installed.Pcs.begin(), installed.Pcs.end(), kSpawnPc) == installed.Pcs.end(),
          "PC sem bloco fora do callback");
}

// Título whole-AOT (o MM3D): o registro A32 vem vazio (oot3d_native_a32_registry.cpp
// sem OOT3D_NATIVE_GENERATED_TRUE_AOT) e os blocos dos sítios estão no C++ gerado com
// guest_patch_supplemental.csv. Registro vazio não desliga sítio nenhum (24/11: com ele,
// 262 de 268 caíam em sem_bloco e o jogo travava no boot com a camada de RomFS).
void TestEmptyRegistryIsWholeAot() {
    Mm3dWindowSession session({{}, {}});
    auto memory = DifficultyCode();
    const a32::Registry empty{};
    Installed installed;
    const auto report = session.ImageMounted(memory, &empty, Recorder(installed));
    Check(report.MissingBlock == 0U && report.Enabled == 3U + kHostSentinels,
          "registro vazio (whole-AOT) não desliga os sítios");
    Check(GamePcs(installed.Pcs) == 3U, "registro vazio: callback com os sítios de dificuldade");
}

// Código diferente: nenhum sítio do jogo liga; só as sentinelas de host.
void TestWrongImage() {
    Mm3dWindowSession session({{}, {}});
    auto memory = DifficultyCode();
    for (auto& [address, word] : memory.Words) word ^= 1U;
    Installed installed;
    const auto report = session.ImageMounted(memory, nullptr, Recorder(installed));
    Check(report.Enabled == kHostSentinels && report.GuardMismatch + report.PreparedOff == report.Sites - kHostSentinels,
          "imagem errada: só as sentinelas ficam ligadas");
    Check(GamePcs(installed.Pcs) == 0U && installed.Pcs.size() == kHostSentinels,
          "imagem errada: callback só com as sentinelas");
}

// Configurações: arquivo ilegível cai nos padrões e é relatado; o savestate não muda as
// configurações e reinicia o estado de host do dekui.
void TestSettingsAndRestore(const std::filesystem::path& scratch) {
    const auto bad = scratch / "presentation-ruim.json";
    std::ofstream(bad) << "{ nao e json";
    Mm3dWindowSession session({bad, {}});
    auto memory = DifficultyCode();
    Installed installed;
    const auto report = session.ImageMounted(memory, nullptr, Recorder(installed));
    Check(!report.SettingsLoaded, "arquivo de configuração ilegível relatado");
    Check(Difficulty::damage_multiplier.load() == 1, "padrões do dekui depois do arquivo ilegível");
    Mm3dSingleScreen::SetDamageMultiplier(3);
    const auto settings = Mm3dSingleScreen::ActiveSettingsJson();
    const auto generation = session.SingleScreen().HostStateGeneration();
    // Um span de UI gravado antes do savestate não pode classificar a lista de depois.
    WordMemory cursor;
    cursor.Words[kMm3dCommandListCursorAddress] = 0x20000000U;
    a32::GuestState ui{};
    ui.r[14] = 0x00110D88U;
    session.UiComposition().ObserveBlockEntry(kMm3dQuadQueueDrawEntry, ui, cursor);
    cursor.Words[kMm3dCommandListCursorAddress] = 0x20000020U;
    session.UiComposition().ObserveBlockEntry(0x00110D88U, ui, cursor);
    std::vector<Oot3dPicaCommandListCompositionSpan> spans;
    Check(session.UiComposition().TakeCommandListCompositionSpans(0x20000000U, 0x20U, spans) && spans.size() == 1U,
          "span de UI gravado");
    session.StateRestored();
    Check(session.UiComposition().TakeCommandListCompositionSpans(0x20000000U, 0x20U, spans) && spans.empty(),
          "savestate larga os spans de UI");
    Check(session.SingleScreen().HostStateGeneration() == generation + 1U, "savestate reinicia o estado de host");
    Check(Mm3dSingleScreen::ActiveSettingsJson() == settings, "savestate mantém as configurações");
    Mm3dSingleScreen::SetDamageMultiplier(1);
    Mm3dWindowSession defaults({{}, {}});
    Installed other;
    Check(defaults.ImageMounted(memory, nullptr, Recorder(other)).SettingsLoaded, "sem arquivo: padrões, sem aviso");
}

// Minimapa (config/minimap_scale): sem arquivo e ilegível = 1,5 (pedido do Gustavo, 27/11; 1 = dekui/upstream);
// vírgula vale; fora de 0,5–3 é preso. A sessão entrega o fator ao dekui.
void TestMinimapSize() {
    namespace Minimap = Mm3dDekui::NativeMinimap;
    const auto size = [](std::optional<std::string_view> text) { return Mm3dMinimapSizeFromConfig(text); };
    Check(size(std::nullopt) == 1.5f, "sem config/minimap_scale: padrão 1,5");
    Check(size("2") == 2.f && size("2\n") == 2.f && size(" 1.25 \r\n") == 1.25f && size("1") == 1.f, "fator lido do arquivo");
    Check(size("1,25") == 1.25f, "vírgula decimal");
    Check(size("10") == 3.f && size("0.1") == .5f, "fator preso em 0,5-3");
    for (const char* bad : {"", "abc", "2x", "0", "-1", "nan", "inf"})
        Check(size(bad) == 1.5f, "texto ilegível: padrão 1,5");
    Minimap::size_multiplier.store(3.f);
    { Mm3dWindowSession session({{}, {}}); }
    Check(Minimap::size_multiplier.load() == 1.5f, "sessão sem opção: padrão 1,5");
    { Mm3dWindowSession session({{}, {}, 1.25f}); }
    Check(Minimap::size_multiplier.load() == 1.25f, "sessão entrega o fator ao dekui");
}


// Limitador do MM3D (upstream b8e9006c, mm3d_frame_pacing.h): ImageMounted confere as
// guardas dele junto com os sítios; os 3 PCs (begin/decisão/commit) são os ganchos de
// entrada de bloco que a janela pede, e o begin passa pela política compartilhada.
WordMemory WithPacingProofs(WordMemory memory) {
    namespace Timing = Mm3dTiming;
    for (std::size_t j = 2; j < Timing::Sites.size(); ++j)
        for (std::uint32_t i = 0; i < 4U; ++i) memory.Words[Timing::Sites[j].Pc + 4U * i] = Timing::Sites[j].Words[i];
    for (const auto& site : Timing::PacingProofs)
        for (std::uint32_t i = 0; i < 4U; ++i) memory.Words[site.Pc + 4U * i] = site.Words[i];
    for (const auto& [pc, word] : Timing::PacingLiterals) memory.Words[pc] = word;
    return memory;
}

void TestFramePacing() {
    const auto hooks = Mm3dWindowSession::PacingHookPcs();
    Check(hooks.size() == 3U && hooks[0] == 0x00124EC0U && hooks[1] == 0x00124F6CU && hooks[2] == 0x00124F7CU,
          "ganchos do limitador: begin, decisão e commit");
    Mm3dWindowSession session({{}, {}});
    auto memory = WithPacingProofs(DifficultyCode());
    const a32::Registry empty{};
    Installed installed;
    const auto report = session.ImageMounted(memory, &empty, Recorder(installed));
    Check(report.FramePacing && session.FramePacing().Verified(), "limitador conferido (registro vazio = whole-AOT)");
    Check(Mm3dWindowSession::Describe(report).find("limitador=ok") != std::string::npos, "limitador na linha de log");
    // Begin com o estado do gerenciador: a política conta o quadro.
    constexpr std::uint32_t kState = 0x01200000U;
    memory.Words[Mm3dTiming::ManagerPointer] = kState;
    memory.Words[Mm3dTiming::NativeInterval] = 2U;
    memory.Words[kState + 0xC8U] = 16U;
    memory.Words[kState + 0xCCU] = 2U;
    a32::GuestState state;
    state.r[0] = kState;
    session.FramePacing().Observe(hooks[0], state, memory);
    Check(session.FramePacing().Stats().FramePacingFramesObserved == 1U && session.FramePacing().Rejected == 0U,
          "begin observado pela política");
    session.StateRestored();
    Check(session.FramePacing().Resets >= 2U, "savestate reinicia o limitador");

    Mm3dWindowSession wrong({{}, {}});
    auto bad = WithPacingProofs(DifficultyCode());
    bad.Words[Mm3dTiming::PacingProofs[0].Pc] ^= 1U;
    Installed other;
    const auto off = wrong.ImageMounted(bad, &empty, Recorder(other));
    Check(!off.FramePacing && !wrong.FramePacing().Verified() &&
              Mm3dWindowSession::Describe(off).find("limitador=desligado") != std::string::npos,
          "guarda do limitador diferente: desligado e relatado");
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "uso: mm3d_window_session_tests <pasta-vazia-de-rascunho>\n";
        return 2;
    }
    TestMountEnablesAndInstalls();
    TestMissingBlockDisables();
    TestEmptyRegistryIsWholeAot();
    TestWrongImage();
    TestSettingsAndRestore(argv[1]);
    TestMinimapSize();
    TestFramePacing();
    if (failures != 0) {
        std::cerr << failures << " falha(s)\n";
        return 1;
    }
    std::cout << "PASS sessão da tela única do MM3D\n";
    return 0;
}
