// Perfil de título do MM3D e fronteira de quadro por PCs de título, com dado
// sintético (sem ROM): code.bin montado à mão com as palavras de guarda.
// Também confere que o OoT3D e o genérico não mudam.

#include "ctr_code_bin_words.h"
#include "ctr_frame_boundary.h"
#include "ctr_title_profile.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

using namespace Oot3dNativeGame;

namespace {

int gFailures = 0;

void Require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FALHOU: %s\n", message);
        ++gFailures;
    }
}

struct Segment {
    uint32_t Address = 0;
    size_t FileOffset = 0;
    size_t FileSize = 0;
};

// code.bin com um segmento de texto em 0x00100000 (como o do CTR) grande o
// bastante para os PCs do MM3D, com as palavras de guarda gravadas nos PCs.
struct SyntheticCodeBin {
    std::vector<Segment> Segments{{0x00100000U, 0U, 0x30000U}};
    std::string Bytes = std::string(0x30000U, '\0');

    void Put(uint32_t address, uint32_t word) {
        const size_t offset = address - 0x00100000U;
        for (size_t index = 0; index < 4U; ++index) {
            Bytes[offset + index] = static_cast<char>((word >> (8U * index)) & 0xFFU);
        }
    }
    void PutSite(const CtrGuestPcSite& site) {
        for (size_t index = 0; index < site.Words.size(); ++index) {
            Put(site.Pc + static_cast<uint32_t>(index * 4U), site.Words[index]);
        }
    }
    bool Matches(const CtrTitleProfile& profile) const {
        std::istringstream stream(Bytes);
        return CtrTitleGuestPcsMatch(profile, [&](uint32_t address, uint32_t& word) {
            return ReadCodeBinWord(Segments, stream, address, word);
        });
    }
};

void TestSelection() {
    const CtrTitleProfile mm3d = SelectCtrTitleProfile(0x0004000000125600ULL);
    Require(mm3d.Kind == CtrTitleKind::Mm3d, "MM3D EUR escolhe o perfil Mm3d");
    Require(std::string(mm3d.Name) == "mm3d", "nome do perfil MM3D");
    Require(mm3d.FrameBoundary == CtrFrameBoundarySource::TitleGuestPcs,
            "MM3D usa a fronteira pelos PCs dele");
    Require(mm3d.GuestFrameBoundary.has_value() &&
                mm3d.GuestFrameBoundary->FrameStart.Pc == 0x00106750U &&
                mm3d.GuestFrameBoundary->Pacing[0].Pc == 0x00124EC0U &&
                mm3d.GuestFrameBoundary->Pacing[1].Pc == 0x00124F6CU &&
                mm3d.GuestFrameBoundary->Pacing[2].Pc == 0x00124F7CU,
            "PCs do MM3D: GameState_Update 0x106750, limitador 0x124EC0/0x124F6C/0x124F7C");
    // Nada preso a endereço do OoT3D no MM3D.
    Require(!mm3d.ManualCompiledFunctions &&
                !mm3d.MasterQuestUnlock && !mm3d.Oot3dGuestHooks &&
                !mm3d.TopScreenUi && !mm3d.SwitchConsoleMotion,
            "MM3D herda do genérico: sem ganchos, núcleos, MQ, TopScreen nem giroscópio");
    // As substituições nativas do MM3D (guest_overrides_mm3d.json) ficam
    // ligadas: o C++ dele só tem os prólogos dos PCs do MM3D.
    Require(mm3d.GuestOverrides, "MM3D liga as substituições nativas dele");
    Require(mm3d.StubUnknownServices && mm3d.KernelWaitTimeouts,
            "MM3D herda do genérico: serviços stub e timeouts do kernel");

    // OoT3D e genérico como antes.
    for (const auto id : {std::optional<uint64_t>{}, std::optional<uint64_t>{0x0004000000033500ULL}}) {
        const CtrTitleProfile oot = SelectCtrTitleProfile(id);
        Require(oot.Kind == CtrTitleKind::Oot3d &&
                    oot.FrameBoundary == CtrFrameBoundarySource::Oot3dGuestPcs &&
                    !oot.GuestFrameBoundary.has_value() && oot.Oot3dGuestHooks,
                "OoT3D continua com o perfil e a fronteira de sempre");
    }
    const CtrTitleProfile mario = SelectCtrTitleProfile(0x0004000000054000ULL);
    Require(mario.Kind == CtrTitleKind::Generic &&
                mario.FrameBoundary == CtrFrameBoundarySource::GspPresent &&
                !mario.GuestFrameBoundary.has_value(),
            "outro título segue genérico pelo GSP");
    // MM3D USA (0x125500) ainda não tem PCs conferidos: genérico.
    Require(SelectCtrTitleProfile(0x0004000000125500ULL).Kind == CtrTitleKind::Generic,
            "MM3D USA fica no genérico até ter os PCs conferidos");
}

void TestProvider() {
    const CtrTitleProfile mm3d = Mm3dTitleProfile(kMm3dEurTitleId);
    const auto provider = MakeFrameBoundaryProvider(mm3d);
    Require(provider->Source() == CtrFrameBoundarySource::TitleGuestPcs,
            "provedor do MM3D é o de PCs de título");
    const auto hooks = provider->GuestHookPcs();
    Require(hooks.size() == 1U && hooks[0] == 0x00106750U,
            "só o GameState_Update do MM3D entra nos ganchos");
    Require(!provider->ObserveGuestBlock(0x00124F7CU) &&
                !provider->ObserveGuestBlock(0x00417014U),
            "limitador do MM3D e GameState_Update do OoT3D não fecham quadro no MM3D");
    for (int frame = 0; frame < 3; ++frame) {
        provider->ObserveVBlank();
        provider->ObserveVBlank();
        Require(provider->ObserveGuestBlock(0x00106750U),
                "GameState_Update do MM3D fecha um quadro");
    }
    const auto& stats = provider->Stats();
    Require(stats.Boundaries == 3U && stats.VBlanks == 6U &&
                stats.MinimumIntervalVBlanks == 2U &&
                stats.MaximumIntervalVBlanks == 2U,
            "três quadros a cada dois VBlanks (30 nativo)");
    Require(std::string(FrameBoundarySourceName(provider->Source())) == "title_guest_pcs",
            "nome da fonte no relatório");

    // Sem os PCs (perfil montado errado): cai na do GSP, nunca na do OoT3D.
    CtrTitleProfile noSites = mm3d;
    noSites.GuestFrameBoundary.reset();
    Require(MakeFrameBoundaryProvider(noSites)->Source() == CtrFrameBoundarySource::GspPresent,
            "TitleGuestPcs sem PCs vira GSP");
    Require(MakeFrameBoundaryProvider(Oot3dTitleProfile())->Source() ==
                CtrFrameBoundarySource::Oot3dGuestPcs,
            "OoT3D segue nos PCs dele");
}

void TestGuardWords() {
    const CtrTitleProfile mm3d = Mm3dTitleProfile(kMm3dEurTitleId);
    SyntheticCodeBin code;
    Require(!code.Matches(mm3d), "code.bin sem as palavras de guarda não confere");
    code.PutSite(mm3d.GuestFrameBoundary->FrameStart);
    for (const auto& site : mm3d.GuestFrameBoundary->Pacing) {
        code.PutSite(site);
    }
    Require(code.Matches(mm3d), "code.bin do MM3D EUR Rev 1 confere");
    // Outra revisão: uma palavra diferente no limitador basta para recusar.
    SyntheticCodeBin otherRevision = code;
    otherRevision.Put(0x00124F7CU + 12U, 0xE1A00000U);
    Require(!otherRevision.Matches(mm3d), "uma palavra diferente recusa os PCs");
    // PC além do fim do arquivo do segmento (BSS): recusado.
    SyntheticCodeBin truncated = code;
    truncated.Segments[0].FileSize = 0x24F80U;
    Require(!truncated.Matches(mm3d), "palavra fora do arquivo do segmento não confere");

    CtrTitleProfile fallback = mm3d;
    FallBackToGspFrameBoundary(fallback);
    Require(fallback.FrameBoundary == CtrFrameBoundarySource::GspPresent &&
                !fallback.GuestFrameBoundary.has_value() &&
                MakeFrameBoundaryProvider(fallback)->Source() ==
                    CtrFrameBoundarySource::GspPresent,
            "code.bin que não confere volta ao GSP");
    // Perfis sem PCs de título não leem nada e conferem.
    Require(code.Matches(Oot3dTitleProfile()) &&
                code.Matches(GenericTitleProfile(0x0004000000054000ULL)),
            "OoT3D e genérico não dependem de palavras de guarda");
}

void TestReadCodeBinWord() {
    SyntheticCodeBin code;
    code.Segments = {{0x00100000U, 0x10U, 0x10U}, {0x00200000U, 0x20U, 0x8U}};
    code.Bytes = std::string(0x40U, '\0');
    const std::string word = "\x78\x56\x34\x12";
    code.Bytes.replace(0x24U, 4U, word);
    std::istringstream stream(code.Bytes);
    uint32_t value = 0;
    Require(ReadCodeBinWord(code.Segments, stream, 0x00200004U, value) && value == 0x12345678U,
            "palavra little-endian pelo segundo segmento");
    Require(!ReadCodeBinWord(code.Segments, stream, 0x00200006U, value),
            "palavra que cruza o fim do segmento é recusada");
    Require(!ReadCodeBinWord(code.Segments, stream, 0x000FFFFCU, value),
            "endereço antes de todo segmento é recusado");
}

} // namespace

int main() {
    TestSelection();
    TestProvider();
    TestGuardWords();
    TestReadCodeBinWord();
    if (gFailures != 0) {
        std::fprintf(stderr, "%d falha(s)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::puts("ctr_title_profile_tests: ok");
    return EXIT_SUCCESS;
}
