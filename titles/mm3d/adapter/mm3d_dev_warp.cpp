#include "mm3d_dev_warp.h"

#include "layout.h"
#include "recomp/a32_runtime.h"

#include <bit>
#include <cstdio>
#include <iterator>

namespace Oot3dNativeGame {

namespace {

namespace a32 = oot3d::recomp::a32;

namespace G = Mm3dRestoration::Layout::GlobalContext;
namespace L = Mm3dRestoration::Layout::ActorList;
// actors.lists[2].first: o jogador (Engine::Player do Restoration).
constexpr std::uint32_t kPlayPlayerActor = G::actors__lists + 2U * L::Size + L::first;
constexpr std::uint8_t kStatePlay = 4U;

// Primeira entrada de cada área (índices de entrada do jogo, os mesmos do
// mm3d-practice-tools include/entrances.h). Ficam de fora a cena de teste, as de
// cutscene (abertura, Deku, piratas, Lost Woods, Clock Tower por dentro), a Lua e
// os desafios dela, e as salas de chefe (o warp começa a luta).
constexpr Mm3dDevWarpArea kAreas[] = {
    {0xD800, "South Clock Town"},
    {0xD200, "East Clock Town"},
    {0xD400, "West Clock Town"},
    {0xD600, "North Clock Town"},
    {0xDA00, "Laundry Pool"},
    {0x2C00, "Clock Tower Rooftop"},
    {0xBC00, "Stock Pot Inn"},
    {0x2400, "Milk Bar"},
    {0x0000, "Mayor's Residence"},
    {0x5600, "Post Office"},
    {0x4C00, "Astral Observatory"},
    {0x5400, "Termina Field"},
    {0x7A00, "Road to Southern Swamp"},
    {0x8400, "Southern Swamp (poisoned)"},
    {0x0C00, "Southern Swamp (clear)"},
    {0xC200, "Woods of Mystery"},
    {0x5000, "Deku Palace"},
    {0x8600, "Woodfall"},
    {0x3000, "Woodfall Temple"},
    {0x3200, "Path to Mountain Village"},
    {0x9A00, "Mountain Village (winter)"},
    {0xAE00, "Mountain Village (spring)"},
    {0x9400, "Goron Village (winter)"},
    {0x8A00, "Goron Village (spring)"},
    {0x5E00, "Goron Shrine"},
    {0xB000, "Path to Snowhead"},
    {0xB200, "Snowhead"},
    {0x3C00, "Snowhead Temple"},
    {0x3E00, "Milk Road"},
    {0x6400, "Romani Ranch"},
    {0x6800, "Great Bay Coast"},
    {0x6A00, "Zora Cape"},
    {0x6000, "Zora Hall"},
    {0x7000, "Pirates' Fortress Moat"},
    {0x4400, "Pinnacle Rock"},
    {0x8C00, "Great Bay Temple"},
    {0xA000, "Road to Ikana"},
    {0x8000, "Ikana Graveyard"},
    {0x2000, "Ikana Canyon"},
    {0x9000, "Beneath the Well"},
    {0x3400, "Ancient Castle of Ikana"},
    {0xAA00, "Stone Tower"},
    {0xAC00, "Stone Tower (inverted)"},
    {0x2600, "Stone Tower Temple"},
    {0x2A00, "Stone Tower Temple (inverted)"},
};

template <class T> T Read(a32::MemoryBus& memory, std::uint32_t address) {
    if constexpr (sizeof(T) == 1) {
        std::uint8_t value = 0;
        (void)memory.Read8(address, &value);
        return static_cast<T>(value);
    } else if constexpr (sizeof(T) == 2) {
        std::uint16_t value = 0;
        (void)memory.Read16(address, &value);
        return static_cast<T>(value);
    } else {
        std::uint32_t value = 0;
        (void)memory.Read32(address, &value);
        return std::bit_cast<T>(value);
    }
}

// O índice de entrada sem as camadas de cutscene (4 bits de baixo): o jogo pode
// chegar numa camada diferente da pedida.
constexpr std::uint32_t SpawnOf(std::uint32_t entrance) { return entrance & 0xFFF0U; }

} // namespace

std::span<const Mm3dDevWarpArea> Mm3dDevWarpAreas() { return kAreas; }

void Mm3dDevWarp::Request(std::uint16_t entrance) {
    mEntrance = entrance;
    mFrames = 0;
    mNewScene = false;
    mPhase = Mm3dDevWarpPhase::Waiting;
    char text[64];
    std::snprintf(text, sizeof(text), "esperando o jogo para a entrada 0x%04X", entrance);
    mMessage = text;
}

void Mm3dDevWarp::Observe(a32::MemoryBus& memory, std::uint32_t playState) {
    mSeen = {};
    mSeen.PlayState = playState;
    mSeen.Entrance = Read<std::uint32_t>(memory, kMm3dCommonData + kMm3dCommonEntrance);
    if (playState == 0U || Read<std::uint8_t>(memory, playState + G::type) != kStatePlay) {
        if (mSawPlay) mLeftTitle = true;
        return;
    }
    mSawPlay = true;
    mSeen.Scene = Read<std::uint16_t>(memory, playState + G::scene);
    mSeen.StateFrame = Read<std::uint32_t>(memory, playState + G::frame_counter);
    const auto player = Read<std::uint32_t>(memory, playState + kPlayPlayerActor);
    // A tela-título também roda em Play (entrada 0xD800, cena 0x6F), às vezes sem o Link
    // (25/11) e às vezes com ele (27/11): só conta depois de ela ter saído do Play.
    mSeen.Gameplay = mLeftTitle && (mSeen.Entrance & 0xFE00U) != kMm3dCutsceneSceneEntrance && player != 0U;
    if (player != 0U) {
        for (std::uint32_t i = 0; i < 3U; ++i)
            mSeen.Position[i] = Read<float>(memory, player + Mm3dRestoration::Layout::act_Actor::pos__pos + 4U * i);
    }
}

void Mm3dDevWarp::Advance(a32::MemoryBus& memory, std::uint32_t playState) {
    Observe(memory, playState);
    if (mPhase == Mm3dDevWarpPhase::Waiting) {
        if (!mSeen.Gameplay) return;
        (void)memory.Write16(playState + kMm3dPlayNextEntrance, mEntrance);
        (void)memory.Write16(kMm3dCommonData + kMm3dCommonRespawnEntrance, mEntrance);
        (void)memory.Write8(playState + kMm3dPlayTransitionTrigger, kMm3dTransitionTriggerStart);
        mRequestStateFrame = mSeen.StateFrame;
        mPhase = Mm3dDevWarpPhase::Requested;
        char text[64];
        std::snprintf(text, sizeof(text), "entrada 0x%04X pedida", mEntrance);
        mMessage = text;
        return;
    }
    if (mPhase != Mm3dDevWarpPhase::Requested) return;
    ++mFrames;
    // A troca de cena refaz o GlobalContext: o frame_counter recomeça do zero.
    if (mSeen.Gameplay && mSeen.StateFrame < mRequestStateFrame) mNewScene = true;
    if (mNewScene && mSeen.Gameplay && SpawnOf(mSeen.Entrance) == SpawnOf(mEntrance)) {
        mPhase = Mm3dDevWarpPhase::Arrived;
        char text[64];
        std::snprintf(text, sizeof(text), "chegou na entrada 0x%04X", mSeen.Entrance);
        mMessage = text;
    } else if (mFrames >= kTimeoutFrames) {
        mPhase = Mm3dDevWarpPhase::Failed;
        char text[96];
        std::snprintf(text, sizeof(text), "entrada 0x%04X não chegou (cena nova: %s, entrada atual 0x%04X)",
                      mEntrance, mNewScene ? "sim" : "não", mSeen.Entrance);
        mMessage = text;
    }
}

} // namespace Oot3dNativeGame
