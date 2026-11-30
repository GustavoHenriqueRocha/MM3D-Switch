#include "mm3d_dev_warp.h"

#include "layout.h"
#include "recomp/a32_runtime.h"

#include <cstdlib>
#include <iostream>
#include <map>
#include <set>
#include <string_view>

namespace {

using namespace Oot3dNativeGame;
namespace a32 = oot3d::recomp::a32;
namespace G = Mm3dRestoration::Layout::GlobalContext;

void Require(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << "mm3d_dev_warp_tests: " << message << '\n';
        std::exit(1);
    }
}

class ByteMemory final : public a32::MemoryBus {
  public:
    std::map<std::uint32_t, std::uint8_t> Bytes;
    std::size_t Writes = 0;
    bool Read32(std::uint32_t address, std::uint32_t* value) override {
        *value = 0;
        for (std::uint32_t i = 0; i < 4U; ++i) *value |= std::uint32_t(Byte(address + i)) << (8U * i);
        return true;
    }
    bool Write32(std::uint32_t address, std::uint32_t value) override {
        for (std::uint32_t i = 0; i < 4U; ++i) Bytes[address + i] = std::uint8_t(value >> (8U * i));
        ++Writes;
        return true;
    }
    bool Read8(std::uint32_t address, std::uint8_t* value) override {
        *value = Byte(address);
        return true;
    }
    bool Read16(std::uint32_t address, std::uint16_t* value) override {
        *value = std::uint16_t(Byte(address) | (Byte(address + 1U) << 8U));
        return true;
    }
    bool Write8(std::uint32_t address, std::uint8_t value) override {
        Bytes[address] = value;
        ++Writes;
        return true;
    }
    bool Write16(std::uint32_t address, std::uint16_t value) override {
        Bytes[address] = std::uint8_t(value);
        Bytes[address + 1U] = std::uint8_t(value >> 8U);
        ++Writes;
        return true;
    }
    std::uint8_t Byte(std::uint32_t address) const {
        const auto found = Bytes.find(address);
        return found == Bytes.end() ? 0U : found->second;
    }
    std::uint16_t Half(std::uint32_t address) {
        std::uint16_t value = 0;
        Read16(address, &value);
        return value;
    }
};

constexpr std::uint32_t kPlay = 0x08100000U;

constexpr std::uint32_t kPlayer = 0x08200000U;

// Um quadro em Play: tipo 4, cena, frame_counter, a entrada do save e o ator do
// jogador (a tela-título também é Play, mas sem o Link).
void Play(ByteMemory& memory, std::uint16_t entrance, std::uint32_t frame, bool player = true) {
    memory.Bytes[kPlay + G::type] = 4U;
    memory.Bytes[kPlay + G::scene] = 0x6FU;
    memory.Bytes[kPlay + G::scene + 1U] = 0U;
    memory.Write32(kPlay + G::frame_counter, frame);
    memory.Write32(kMm3dCommonData + kMm3dCommonEntrance, entrance);
    memory.Write32(kPlay + G::actors__lists + 2U * 0xCU + 4U, player ? kPlayer : 0U);
}

// O boot de verdade: a abertura, o demo da tela-título e a seleção de arquivo.
void PastTitle(ByteMemory& memory, Mm3dDevWarp& warp) {
    Play(memory, 0x1C00U, 200U);
    warp.Advance(memory, kPlay);
    warp.Advance(memory, 0U);
    Play(memory, 0xD800U, 400U);
    warp.Advance(memory, kPlay);
    warp.NoteFileSelect();
    warp.Advance(memory, 0U);
}

void RequestWaitsForGameplay() {
    ByteMemory memory;
    Mm3dDevWarp warp;
    warp.Request(0x5400U);
    memory.Writes = 0;
    warp.Advance(memory, 0U); // fora de Play (file select)
    Require(warp.Phase() == Mm3dDevWarpPhase::Waiting && memory.Writes == 0U, "gravou fora de Play");
    Play(memory, 0x1C00U, 10U); // abertura: cena de cutscene
    memory.Writes = 0;
    warp.Advance(memory, kPlay);
    Require(warp.Phase() == Mm3dDevWarpPhase::Waiting && memory.Writes == 0U, "gravou na abertura");
    Require(!warp.Observation().Gameplay, "abertura contou como jogo");
}

// Console 25/11 (acks.sem-save.jsonl): a tela-título roda em Play com a entrada
// 0xD800, cena 0x6F e sem jogador; o lab contava como jogo e o tour seguia sem save.
void TitleScreenIsNotGameplay() {
    ByteMemory memory;
    Mm3dDevWarp warp;
    warp.Request(0x5400U);
    Play(memory, 0xD800U, 400U, false);
    memory.Writes = 0;
    warp.Advance(memory, kPlay);
    Require(!warp.Observation().Gameplay, "tela-título contou como jogo");
    Require(warp.Phase() == Mm3dDevWarpPhase::Waiting && memory.Writes == 0U, "gravou na tela-título");
}

// Console 27/11 (bench/mm3d-bis-3b86e317-titulo/acks.jsonl): o demo da tela-título
// roda na entrada 0xD800 (a mesma da Cidade do Relógio Sul), cena 0x6F e COM o Link;
// o lab aceitou o passo gameplay e o warp gravou no demo. Só conta como jogo depois
// da seleção de arquivo.
void TitleDemoWithLinkIsNotGameplay() {
    ByteMemory memory;
    Mm3dDevWarp warp;
    warp.Request(0x5400U);
    Play(memory, 0xD800U, 407U);
    memory.Writes = 0;
    warp.Advance(memory, kPlay);
    Require(!warp.Observation().Gameplay, "demo da tela-título com o Link contou como jogo");
    Require(warp.Phase() == Mm3dDevWarpPhase::Waiting && memory.Writes == 0U, "gravou no demo da tela-título");
    warp.NoteFileSelect();
    warp.Advance(memory, 0U); // seleção de arquivo
    Play(memory, 0xD800U, 3U);
    warp.Advance(memory, kPlay);
    Require(warp.Observation().Gameplay, "o jogo depois da seleção de arquivo não contou");
    Require(warp.Phase() == Mm3dDevWarpPhase::Requested, "não pediu o warp depois da seleção de arquivo");
}

// Console 30/11 (bench/mm3d-ab-*/acks.jsonl, 4 tours com aec0cef1): antes do demo da
// tela-título o boot passa por outro Play (a abertura, na cena de cutscene) e sai do
// Play; o lab aceitou o demo (cena 0x6F, Link em -280, 0, -730) nos 4. "O primeiro Play
// é o título" é falso: o jogo só começa depois da seleção de arquivo.
void TitleDemoAfterTheOpeningIsNotGameplay() {
    ByteMemory memory;
    Mm3dDevWarp warp;
    warp.Request(0x5400U);
    Play(memory, 0x1C00U, 200U); // abertura
    warp.Advance(memory, kPlay);
    warp.Advance(memory, 0U);    // troca de estado
    Play(memory, 0xD800U, 399U); // demo da tela-título, com o Link
    memory.Writes = 0;
    warp.Advance(memory, kPlay);
    Require(!warp.Observation().Gameplay, "demo da tela-título depois da abertura contou como jogo");
    Require(warp.Phase() == Mm3dDevWarpPhase::Waiting && memory.Writes == 0U, "gravou no demo depois da abertura");
    Require(!warp.Observation().FileSelect, "seleção de arquivo marcada sem ter aparecido");
    warp.NoteFileSelect();
    warp.Advance(memory, 0U);    // seleção de arquivo
    Play(memory, 0xD800U, 3U);   // o save nasce na Cidade do Relógio Sul
    warp.Advance(memory, kPlay);
    Require(warp.Observation().Gameplay && warp.Observation().FileSelect, "o jogo depois da seleção de arquivo não contou");
    Require(warp.Phase() == Mm3dDevWarpPhase::Requested, "não pediu o warp depois da seleção de arquivo");
}

void RequestWritesThePracticeToolsFields() {
    ByteMemory memory;
    Mm3dDevWarp warp;
    PastTitle(memory, warp);
    Play(memory, 0xD800U, 500U);
    warp.Request(0x5400U);
    warp.Advance(memory, kPlay);
    Require(warp.Phase() == Mm3dDevWarpPhase::Requested, "não pediu em jogo");
    Require(memory.Half(kPlay + 0xC52EU) == 0x5400U, "next_entrance errado");
    Require(memory.Half(kMm3dCommonData + 0x13638U) == 0x5400U, "sub13s[0].entrance_index errado");
    Require(memory.Byte(kPlay + 0xC529U) == 0x14U, "gatilho da transição errado");
}

void ArrivesOnlyInTheNewScene() {
    ByteMemory memory;
    Mm3dDevWarp warp;
    PastTitle(memory, warp);
    Play(memory, 0xD800U, 500U);
    warp.Request(0x5400U);
    warp.Advance(memory, kPlay);
    // Ainda na cena velha, mesmo com a entrada do save já trocada (o jogo a grava
    // ao fim da transição): o frame_counter não voltou.
    Play(memory, 0x5400U, 540U);
    warp.Advance(memory, kPlay);
    Require(warp.Phase() == Mm3dDevWarpPhase::Requested, "chegou sem cena nova");
    Play(memory, 0x5401U, 2U); // cena nova, camada 1 da mesma entrada
    warp.Advance(memory, kPlay);
    Require(warp.Phase() == Mm3dDevWarpPhase::Arrived, "não chegou na cena nova");
}

void OtherEntranceTimesOut() {
    ByteMemory memory;
    Mm3dDevWarp warp;
    PastTitle(memory, warp);
    Play(memory, 0xD800U, 500U);
    warp.Request(0x5400U);
    warp.Advance(memory, kPlay);
    for (std::uint32_t i = 0; i < Mm3dDevWarp::kTimeoutFrames; ++i) {
        Play(memory, 0xD810U, 3U + i); // a cena reabriu em outra entrada
        warp.Advance(memory, kPlay);
    }
    Require(warp.Phase() == Mm3dDevWarpPhase::Failed, "não desistiu da entrada errada");
}

void ObservationReadsThePlayer() {
    ByteMemory memory;
    Mm3dDevWarp warp;
    PastTitle(memory, warp);
    Play(memory, 0xD800U, 1U);
    constexpr std::uint32_t player = kPlayer;
    memory.Write32(player + 0x24U, 0x42C80000U); // 100.0f
    memory.Write32(player + 0x28U, 0xC1200000U); // -10.0f
    warp.Advance(memory, kPlay);
    const auto& seen = warp.Observation();
    Require(seen.Gameplay && seen.Scene == 0x6FU && seen.Entrance == 0xD800U, "observação errada");
    Require(seen.Position[0] == 100.0F && seen.Position[1] == -10.0F, "posição do jogador errada");
}

void AreasAreUniqueGameplayEntrances() {
    std::set<std::uint16_t> seen;
    for (const auto& area : Mm3dDevWarpAreas()) {
        Require(seen.insert(area.Entrance).second, "entrada repetida no catálogo");
        Require((area.Entrance & 0xFE00U) != kMm3dCutsceneSceneEntrance, "cena de cutscene no catálogo");
        Require((area.Entrance & 0x000FU) == 0U, "camada de cutscene no catálogo");
    }
    Require(seen.size() >= 40U, "catálogo curto");
}

} // namespace

int main() {
    RequestWaitsForGameplay();
    TitleScreenIsNotGameplay();
    TitleDemoWithLinkIsNotGameplay();
    TitleDemoAfterTheOpeningIsNotGameplay();
    RequestWritesThePracticeToolsFields();
    ArrivesOnlyInTheNewScene();
    OtherEntranceTimesOut();
    ObservationReadsThePlayer();
    AreasAreUniqueGameplayEntrances();
    std::cout << "mm3d_dev_warp_tests: 9/9\n";
    return 0;
}
