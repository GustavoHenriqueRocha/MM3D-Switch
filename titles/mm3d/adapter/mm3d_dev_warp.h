#pragma once

// Warp de desenvolvedor do MM3D (só build com TRIAEVUM_DEVELOPER_TOOLS): o tour do
// lab por área, como o do OoT3D (oot3d_dev_warp.h). Não monta cena: grava o que o
// warp por índice de entrada do mm3d-practice-tools grava (EntranceWarp,
// code/source/msys/entrances.cpp) e o próprio jogo faz a troca:
//   GlobalContext +0xC52E  next_entrance (u16)
//   CommonData    +0x13638 sub13s[0].entrance_index (s16)
//   GlobalContext +0xC529  gatilho da transição = 0x14
// Offsets calculados dos headers do Z3DR/mm3dr (code/include/game/context.h e
// common_data.h); o sub1.entrance (0x3518) bate com titles/mm3d/restoration/layout.h.

#include <cstdint>
#include <span>
#include <string>

namespace oot3d::recomp::a32 {
class MemoryBus;
}

namespace Oot3dNativeGame {

inline constexpr std::uint32_t kMm3dCommonData = 0x007751D8U;
inline constexpr std::uint32_t kMm3dPlayNextEntrance = 0xC52EU;
inline constexpr std::uint32_t kMm3dPlayTransitionTrigger = 0xC529U;
inline constexpr std::uint8_t kMm3dTransitionTriggerStart = 0x14U;
inline constexpr std::uint32_t kMm3dCommonRespawnEntrance = 0x13628U + 0x10U;
inline constexpr std::uint32_t kMm3dCommonEntrance = 0x3518U;
// A cena dos textos e da abertura (título e demo): não conta como jogo.
inline constexpr std::uint16_t kMm3dCutsceneSceneEntrance = 0x1C00U;

struct Mm3dDevWarpArea {
    std::uint16_t Entrance;
    const char* Name;
};
// As áreas do tour, na ordem do roteiro (o índice i é o "better":[i,0] do lab).
std::span<const Mm3dDevWarpArea> Mm3dDevWarpAreas();

struct Mm3dDevWarpObservation {
    std::uint32_t PlayState = 0; // GlobalContext do último Calc em Play; 0 fora
    bool Gameplay = false;       // em Play, fora da cena de abertura, depois da seleção de arquivo
    bool FileSelect = false;     // o jogo já entrou no estado FileSelect (NoteFileSelect)
    std::uint16_t Scene = 0xFFFFU;
    std::uint32_t Entrance = 0;  // CommonData sub1.entrance
    std::uint32_t StateFrame = 0; // GlobalContext frame_counter (zera em cada cena)
    float Position[3]{};
};

enum class Mm3dDevWarpPhase : std::uint8_t { Idle, Waiting, Requested, Arrived, Failed };

class Mm3dDevWarp {
  public:
    // Quadros do guest até desistir de um pedido (o do OoT3D espera 3600 no lab).
    static constexpr std::uint32_t kTimeoutFrames = 3600U;

    // Pede a entrada; é gravada no primeiro quadro em jogo.
    void Request(std::uint16_t entrance);
    // O jogo entrou no estado FileSelect (o Calc do Restoration viu): só depois dele o
    // Play é o jogo com save; antes, a abertura e o demo da tela-título também são Play.
    void NoteFileSelect() noexcept { mFileSelectSeen = true; }
    // Uma vez por quadro do guest, com o GlobalContext que o Restoration viu.
    void Advance(oot3d::recomp::a32::MemoryBus& memory, std::uint32_t playState);

    const Mm3dDevWarpObservation& Observation() const noexcept { return mSeen; }
    Mm3dDevWarpPhase Phase() const noexcept { return mPhase; }
    const std::string& Message() const noexcept { return mMessage; }

  private:
    void Observe(oot3d::recomp::a32::MemoryBus& memory, std::uint32_t playState);

    Mm3dDevWarpObservation mSeen;
    Mm3dDevWarpPhase mPhase = Mm3dDevWarpPhase::Idle;
    std::string mMessage;
    std::uint16_t mEntrance = 0;
    std::uint32_t mFrames = 0;
    std::uint32_t mRequestStateFrame = 0;
    // A cena nova começou: o frame_counter do GlobalContext voltou para trás.
    bool mNewScene = false;
    bool mFileSelectSeen = false;
};

} // namespace Oot3dNativeGame
