// Caminhos rápidos da captura PICA portados do John
// (docs/pesquisas/2026-11-27-mm3d-caminhos-rapidos-captura.md), cada um atrás
// da sua chave em config/. Três filas de submissão sobre três cópias da mesma
// história de memória do guest (NativeA32Memory, como no runtime): a de
// referência (todas as chaves desligadas), a rápida (as chaves ligadas) e uma
// com as chaves trocadas ao acaso entre draws.
//  - Entre quadros a memória muda: conteúdo novo dentro dos índices, vértices e
//    texturas, reescrita com o mesmo valor (a geração muda, os bytes não),
//    ponteiros de escrita escapados (a faixa perde o certificado), escritas
//    adiadas de dispositivo e uma faixa física com um segundo alias no guest.
//  - A cada draw: o mesmo sucesso ou erro, os mesmos snapshots (bytes, versões,
//    hashes) e contadores nas três filas, e os bytes iguais aos da memória no
//    draw (um espelho que o teste mantém).
//  - O estado salvo (CaptureState) é o mesmo byte a byte; no meio da sequência
//    as filas são refeitas a partir dele (RestoreState), e o cache de geometria
//    passa das 4096 entradas (despejos).
#include "oot3d_native_a32_memory.h"
#include "oot3d_native_pica_submission.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace Oot3dNativeGame;

[[noreturn]] void Fail(std::string_view message) {
    std::cerr << "oot3d_native_snapshot_fast_tests: " << message << '\n';
    std::exit(1);
}

void Require(bool condition, std::string_view message) {
    if (!condition) Fail(message);
}

// ------------------------------------------------------------ memória do guest

constexpr uint32_t kLinearGuest = 0x14000000U;
constexpr uint32_t kLinearPhysical = 0x20000000U;
constexpr size_t kLinearBytes = 0x400000U;
constexpr uint32_t kVramGuest = 0x1F000000U;
constexpr uint32_t kVramPhysical = 0x18000000U;
constexpr size_t kVramBytes = 0x100000U;
// Uma segunda visão no guest dos primeiros 256 KiB do heap linear.
constexpr uint32_t kAliasGuest = 0x30000000U;
constexpr size_t kAliasBytes = 0x40000U;
constexpr uint32_t kMaximumIndex = 1024U;
constexpr uint32_t kMaximumStride = 48U;

// Onde ficam os buffers de um molde (deslocamentos a partir da base da região).
struct Area {
    uint32_t Physical = 0;
    uint32_t IndexBegin = 0;
    uint32_t IndexEnd = 0;
    uint32_t VertexBegin = 0;
    uint32_t VertexEnd = 0;
    uint32_t TextureBegin = 0;
    uint32_t TextureEnd = 0;
};
constexpr Area kLinearArea{kLinearPhysical, 0x040000U, 0x0C0000U, 0x0C0000U, 0x280000U,
                           0x280000U, 0x400000U};
constexpr Area kVramArea{kVramPhysical, 0x000000U, 0x010000U, 0x010000U, 0x080000U,
                         0x080000U, 0x100000U};
constexpr Area kAliasArea{kLinearPhysical, 0x000000U, 0x008000U, 0x008000U, 0x020000U,
                          0x020000U, 0x040000U};

const Area& RandomArea(std::mt19937_64& random) {
    const unsigned choice = static_cast<unsigned>(random() % 8U);
    return choice == 0U ? kVramArea : choice == 1U ? kAliasArea : kLinearArea;
}

uint32_t GuestOf(const Area& area, uint32_t offset) {
    return (area.Physical == kVramPhysical ? kVramGuest : kLinearGuest) + offset;
}

struct Loader {
    uint32_t Offset = 0;
    uint32_t Stride = 0;
};

struct Texture {
    bool Enabled = false;
    uint32_t Offset = 0;
    uint32_t Size = 8;
    bool Mip = false;
};

struct DrawTemplate {
    uint32_t Base = 0;
    bool Indexed = true;
    bool Sixteen = false;
    uint32_t IndexOffset = 0;
    uint32_t Count = 0;
    uint32_t VertexOffset = 0;
    std::vector<Loader> Loaders;
    Texture Tex;
};

// Registradores como em oot3d_native_offload_tests: índices, até quatro
// carregadores de vértice e uma textura RGBA8 (com ou sem um segundo nível).
Oot3dPicaDrawPacket MakePacket(const DrawTemplate& draw) {
    Oot3dPicaDrawPacket packet{};
    packet.Indexed = draw.Indexed;
    packet.Registers[0x200] = draw.Base >> 3U;
    packet.Registers[0x201] = 0x00000003U;
    packet.Registers[0x202] = 0x00000000U;
    for (size_t index = 0; index < draw.Loaders.size(); ++index) {
        const uint16_t base = static_cast<uint16_t>(0x203U + index * 3U);
        packet.Registers[base] = draw.Loaders[index].Offset;
        packet.Registers[base + 1U] = 0U;
        packet.Registers[base + 2U] = (draw.Loaders[index].Stride << 16U) | (1U << 28U);
    }
    packet.Registers[0x227] = draw.IndexOffset | (draw.Sixteen ? 0x80000000U : 0U);
    packet.Registers[0x228] = draw.Count;
    packet.Registers[0x22A] = draw.VertexOffset;
    packet.Registers[0x11D] = 0x04000040U;
    if (draw.Tex.Enabled) {
        packet.Registers[0x080] = 1U;
        packet.Registers[0x085] = (draw.Base + draw.Tex.Offset) >> 3U;
        packet.Registers[0x08E] = 0U;
        packet.Registers[0x082] = (draw.Tex.Size << 16U) | draw.Tex.Size;
        if (draw.Tex.Mip) {
            packet.Registers[0x083] = (1U << 1U) | (1U << 2U) | (1U << 24U);
            packet.Registers[0x084] = 0x1F00U | (1U << 16U) | (1U << 24U);
        }
    }
    return packet;
}

uint32_t TextureBytes(const Texture& texture) {
    const uint32_t base = texture.Size * texture.Size * 4U;
    return texture.Mip ? base + base / 4U : base;
}

DrawTemplate RandomTemplate(std::mt19937_64& random) {
    const Area& area = RandomArea(random);
    DrawTemplate draw;
    draw.Base = area.Physical;
    draw.Indexed = random() % 6U != 0U;
    draw.Sixteen = random() % 3U != 0U;
    const uint32_t indexSize = draw.Sixteen ? 2U : 1U;
    draw.Count = 3U + static_cast<uint32_t>(random() % 600U);
    const uint32_t indexSpan = area.IndexEnd - area.IndexBegin - draw.Count * indexSize;
    draw.IndexOffset = area.IndexBegin + static_cast<uint32_t>(random() % indexSpan & ~uint64_t{1});
    draw.VertexOffset = static_cast<uint32_t>(random() % 300U);
    const size_t loaders = 1U + random() % 4U;
    const uint32_t vertexReach = (kMaximumIndex + 900U) * kMaximumStride;
    for (size_t index = 0; index < loaders; ++index) {
        Loader loader;
        loader.Stride = 4U + static_cast<uint32_t>(random() % (kMaximumStride - 3U));
        loader.Offset = area.VertexBegin +
                        static_cast<uint32_t>(random() % (area.VertexEnd - area.VertexBegin - vertexReach));
        draw.Loaders.push_back(loader);
    }
    if (random() % 4U != 0U) {
        static constexpr std::array<uint32_t, 5> kSizes{8U, 16U, 32U, 64U, 128U};
        draw.Tex.Enabled = true;
        draw.Tex.Size = kSizes[random() % kSizes.size()];
        draw.Tex.Mip = draw.Tex.Size >= 16U && random() % 2U != 0U;
        const uint32_t span = area.TextureEnd - area.TextureBegin - TextureBytes(draw.Tex);
        draw.Tex.Offset = area.TextureBegin + static_cast<uint32_t>(random() % span & ~uint64_t{7});
    }
    // De vez em quando uma faixa fora da memória mapeada: o mesmo erro.
    if (random() % 97U == 0U) draw.Loaders.back().Offset = 0x0FF00000U;
    return draw;
}

struct Mirror {
    std::vector<uint8_t> Linear = std::vector<uint8_t>(kLinearBytes);
    std::vector<uint8_t> Vram = std::vector<uint8_t>(kVramBytes);

    std::span<const uint8_t> Physical(uint32_t address, size_t size) const {
        if (address >= kLinearPhysical && address - kLinearPhysical + size <= kLinearBytes)
            return std::span<const uint8_t>(Linear).subspan(address - kLinearPhysical, size);
        if (address >= kVramPhysical && address - kVramPhysical + size <= kVramBytes)
            return std::span<const uint8_t>(Vram).subspan(address - kVramPhysical, size);
        return {};
    }
    std::span<uint8_t> Guest(uint32_t address, size_t size) {
        if (address >= kLinearGuest && address - kLinearGuest + size <= kLinearBytes)
            return std::span<uint8_t>(Linear).subspan(address - kLinearGuest, size);
        if (address >= kVramGuest && address - kVramGuest + size <= kVramBytes)
            return std::span<uint8_t>(Vram).subspan(address - kVramGuest, size);
        Fail("escrita do espelho fora das regiões do teste");
    }
};

// ---------------------------------------------------------------- as filas

struct FastOptions {
    bool GeometryLru = false;
    bool VertexSnapshot = false;
    bool TextureSnapshot = false;
};

struct Run {
    NativeA32Memory Memory;
    std::optional<Oot3dPicaPhysicalMemoryView> View;
    std::unique_ptr<Oot3dNativePicaSubmissionQueue> Queue;
    bool Lean = false;
    bool Transform = false;
    FastOptions Options;
    struct EscapedRange {
        uint8_t* Pointer = nullptr;
        size_t Size = 0;
    };
    std::vector<EscapedRange> Escaped;

    Run(FastOptions options, bool lean, bool transform)
        : Lean(lean), Transform(transform), Options(options) {
        std::string error;
        Require(Memory.MapRegion({"linear", kLinearGuest, kLinearBytes, true, false, {}}, &error), error);
        Require(Memory.MapRegion({"vram", kVramGuest, kVramBytes, true, false, {}}, &error), error);
        Require(Memory.MapRegion({"alias", kAliasGuest, kAliasBytes, true, false, {}}, &error), error);
        const std::vector<Oot3dPicaPhysicalMemoryRegion> regions{
            {kLinearPhysical, kLinearGuest, kLinearBytes},
            {kVramPhysical, kVramGuest, kVramBytes},
            {kLinearPhysical, kAliasGuest, kAliasBytes}};
        View.emplace(Memory, regions);
        MakeQueue();
        // Como o runtime liga (oot3d_native_a32_window_setup.cpp).
        Memory.SetWriteObserver([this](uint32_t address, size_t size) {
            Require(View->SynchronizeGuestWrite(Memory, address, size), "falhou a sincronização do alias");
            Queue->NotifyGuestWrite(address, size);
        });
    }
    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;

    void MakeQueue() {
        Queue = std::make_unique<Oot3dNativePicaSubmissionQueue>(*View, true);
        Queue->SetLeanCapture(Lean);
        if (Transform) {
            // Uma troca de conteúdo de textura (como a do pacote de texturas).
            Queue->SetTexturePayloadTransform(
                [](const Oot3dPicaTextureState&, std::span<uint8_t> payload) {
                    for (auto& byte : payload) byte = static_cast<uint8_t>(byte ^ 0x5AU);
                });
        }
        Apply(Options);
        Queue->BindGuestWriteObservation(
            [this](uint32_t address, size_t size) { return Memory.ObserveWrites(address, size); });
    }
    void Apply(FastOptions options) {
        Options = options;
        Queue->SetGeometryLruFast(options.GeometryLru);
        Queue->SetVertexSnapshotFast(options.VertexSnapshot);
        Queue->SetTextureSnapshotFast(options.TextureSnapshot);
    }
};

void RequireSameResources(const Oot3dPicaDrawSubmission& a, const Oot3dPicaDrawSubmission& b,
                          std::string_view what) {
    const auto fail = [&](std::string_view field) {
        Fail(std::string(what) + ": o draw " + std::to_string(a.Id) + " difere em " + std::string(field));
    };
    if (a.Id != b.Id || a.MinimumVertexIndex != b.MinimumVertexIndex ||
        a.MaximumVertexIndex != b.MaximumVertexIndex)
        fail("identidade ou faixa de índices");
    if (a.Resources.size() != b.Resources.size()) fail("número de snapshots");
    for (size_t index = 0; index < a.Resources.size(); ++index) {
        const auto& x = a.Resources[index];
        const auto& y = b.Resources[index];
        if (x.Kind != y.Kind || x.Slot != y.Slot || x.PhysicalAddress != y.PhysicalAddress ||
            x.FirstElement != y.FirstElement || !std::ranges::equal(x.ResolvedBytes(), y.ResolvedBytes()) ||
            x.ContentHash != y.ContentHash || x.ContentHashAvailable != y.ContentHashAvailable ||
            x.ContentVersion != y.ContentVersion || x.ContentVersionAvailable != y.ContentVersionAvailable ||
            x.BaseLevelContentHash != y.BaseLevelContentHash ||
            x.BaseLevelContentHashAvailable != y.BaseLevelContentHashAvailable)
            fail("snapshot " + std::to_string(index));
    }
}

// Os snapshots guardam a memória do guest como estava no draw.
void RequireMemoryContent(const Oot3dPicaDrawSubmission& draw, const DrawTemplate& source,
                          const Mirror& mirror, bool transform) {
    for (const auto& resource : draw.Resources) {
        const size_t size = resource.ResolvedBytes().size();
        const uint32_t address = resource.PhysicalAddress;
        if (resource.Kind == Oot3dPicaResourceKind::IndexBuffer) {
            Require(address == source.Base + source.IndexOffset &&
                        size == source.Count * (source.Sixteen ? 2U : 1U),
                    "snapshot de índices de outra faixa");
        } else if (resource.Kind == Oot3dPicaResourceKind::VertexLoader) {
            const auto& loader = source.Loaders.at(resource.Slot);
            Require(address == source.Base + loader.Offset + draw.MinimumVertexIndex * loader.Stride &&
                        size == (draw.MaximumVertexIndex - draw.MinimumVertexIndex + 1U) * loader.Stride,
                    "snapshot de vértices de outra faixa");
        } else {
            Require(address == source.Base + source.Tex.Offset && size == TextureBytes(source.Tex),
                    "snapshot de textura de outra faixa");
            if (transform) continue;  // os bytes resolvidos são os transformados
        }
        Require(std::ranges::equal(resource.ResolvedBytes(), mirror.Physical(address, size)),
                "um snapshot difere da memória do guest no seu draw");
    }
}

void RequireSameCounters(const Oot3dNativePicaSubmissionQueue::CaptureCounters& a,
                         const Oot3dNativePicaSubmissionQueue::CaptureCounters& b, std::string_view what) {
    Require(a.Draws == b.Draws && a.CopiedBytes == b.CopiedBytes && a.HashedBytes == b.HashedBytes &&
                a.IndexRangeReuses == b.IndexRangeReuses && a.GeometryMisses == b.GeometryMisses &&
                a.GeometryEvictions == b.GeometryEvictions && a.GeometryResources == b.GeometryResources &&
                a.GeometryVersionHits == b.GeometryVersionHits &&
                a.GeometryVersionMisses == b.GeometryVersionMisses &&
                a.GeometryUncertified == b.GeometryUncertified &&
                a.GeometryUnprovenBytes == b.GeometryUnprovenBytes &&
                a.TextureResources == b.TextureResources && a.TextureVersionHits == b.TextureVersionHits &&
                a.TextureVersionMisses == b.TextureVersionMisses &&
                a.TextureUncertified == b.TextureUncertified &&
                a.TextureUnprovenBytes == b.TextureUnprovenBytes && a.TextureMisses == b.TextureMisses &&
                a.TextureCopyReferenced == b.TextureCopyReferenced,
            std::string(what) + ": os contadores da captura diferem");
}

std::vector<uint8_t> StateBytes(const Run& run) {
    return nlohmann::json::to_msgpack(run.Queue->CaptureState());
}

// Uma escrita de dispositivo determinística: o byte que o leitor dá para um endereço.
uint8_t DeviceByte(uint64_t seed, uint32_t address) {
    const uint64_t value = (seed ^ address) * 0x9E3779B97F4A7C15ULL;
    return static_cast<uint8_t>(value >> 56U);
}

struct Totals {
    uint64_t Draws = 0;
    uint64_t Failures = 0;
    uint64_t Evictions = 0;
    uint64_t Restores = 0;
    // Geometria: bytes que a referência e a fila rápida compararam, páginas
    // que mudaram e recursos deixados ao caminho antigo (aliases).
    uint64_t ReferenceComparedBytes = 0;
    uint64_t FastComparedBytes = 0;
    uint64_t DirtyPages = 0;
    uint64_t Fallbacks = 0;
    // O mesmo para as texturas.
    uint64_t ReferenceTextureComparedBytes = 0;
    uint64_t FastTextureComparedBytes = 0;
    uint64_t TextureDirtyPages = 0;
    uint64_t TextureFallbacks = 0;
};

FastOptions RandomOptions(std::mt19937_64& random) {
    FastOptions options;
    options.GeometryLru = random() % 2U != 0U;
    options.VertexSnapshot = random() % 2U != 0U;
    options.TextureSnapshot = random() % 2U != 0U;
    return options;
}

void TestReplay(uint64_t seed, size_t frames, bool lean, bool transform, FastOptions fastOptions,
                Totals& totals) {
    std::mt19937_64 random(seed);
    Run reference(FastOptions{}, lean, transform);
    Run fast(fastOptions, lean, transform);
    Run toggled(RandomOptions(random), lean, transform);
    const std::array<Run*, 3> runs{&reference, &fast, &toggled};
    Mirror mirror;

    const auto write = [&](uint32_t guest, std::span<const uint8_t> bytes) {
        for (Run* run : runs) Require(run->Memory.WriteBytes(guest, bytes), "falhou a escrita no guest");
        std::ranges::copy(bytes, mirror.Guest(guest, bytes.size()).begin());
    };
    // Conteúdo inicial: as áreas de índices só têm índices abaixo de kMaximumIndex.
    {
        std::vector<uint8_t> bytes(kLinearBytes);
        for (auto& byte : bytes) byte = static_cast<uint8_t>(random());
        for (const Area* area : {&kLinearArea, &kAliasArea})
            for (uint32_t offset = area->IndexBegin; offset < area->IndexEnd; offset += 2U)
                bytes[offset + 1U] = static_cast<uint8_t>(random() % (kMaximumIndex / 256U));
        write(kLinearGuest, bytes);
        std::vector<uint8_t> vram(kVramBytes);
        for (auto& byte : vram) byte = static_cast<uint8_t>(random());
        for (uint32_t offset = kVramArea.IndexBegin; offset < kVramArea.IndexEnd; offset += 2U)
            vram[offset + 1U] = static_cast<uint8_t>(random() % (kMaximumIndex / 256U));
        write(kVramGuest, vram);
    }
    std::vector<DrawTemplate> scene;
    for (size_t index = 0; index < 160U; ++index) scene.push_back(RandomTemplate(random));

    for (size_t frame = 0; frame < frames; ++frame) {
        // Conteúdo novo nas áreas de índices, vértices e texturas.
        for (size_t count = random() % 6U; count != 0U; --count) {
            const Area& area = RandomArea(random);
            const unsigned kind = static_cast<unsigned>(random() % 3U);
            const size_t size = 2U + (random() % (kind == 2U ? 9000U : 600U) & ~size_t{1});
            const uint32_t begin = kind == 0U ? area.IndexBegin : kind == 1U ? area.VertexBegin : area.TextureBegin;
            const uint32_t end = kind == 0U ? area.IndexEnd : kind == 1U ? area.VertexEnd : area.TextureEnd;
            const uint32_t offset = begin + static_cast<uint32_t>(random() % (end - begin - size) & ~uint64_t{1});
            std::vector<uint8_t> bytes(size);
            for (size_t at = 0; at < size; ++at)
                bytes[at] = kind == 0U && at % 2U == 1U ? static_cast<uint8_t>(random() % (kMaximumIndex / 256U))
                                                        : static_cast<uint8_t>(random());
            write(GuestOf(area, offset), bytes);
        }
        // Reescrita com o mesmo valor: muda a geração das páginas, não os bytes.
        for (size_t count = random() % 4U; count != 0U; --count) {
            const Area& area = RandomArea(random);
            const size_t size = 1U + random() % 5000U;
            const uint32_t offset = area.VertexBegin +
                static_cast<uint32_t>(random() % (area.TextureEnd - area.VertexBegin - size));
            const uint32_t guest = GuestOf(area, offset);
            const std::vector<uint8_t> same(mirror.Guest(guest, size).begin(), mirror.Guest(guest, size).end());
            write(guest, same);
        }
        // Um ponteiro de escrita escapado: bytes escritos sem a memória ver.
        if (random() % 23U == 0U) {
            const Area& area = random() % 2U ? kLinearArea : kVramArea;
            const size_t size = 16U + random() % 4096U;
            const uint32_t offset = area.VertexBegin +
                static_cast<uint32_t>(random() % (area.TextureEnd - area.VertexBegin - size));
            const uint32_t guest = GuestOf(area, offset);
            for (Run* run : runs) {
                uint8_t* pointer = run->Memory.GetWritePointer(guest, size);
                Require(pointer != nullptr, "sem ponteiro de escrita");
                run->Escaped.push_back({pointer, size});
            }
            std::vector<uint8_t> bytes(size);
            for (auto& byte : bytes) byte = static_cast<uint8_t>(random());
            for (Run* run : runs) std::memcpy(run->Escaped.back().Pointer, bytes.data(), size);
            std::ranges::copy(bytes, mirror.Guest(guest, size).begin());
        }
        // Mais tarde, escritas pelos ponteiros já escapados.
        if (!reference.Escaped.empty() && random() % 3U == 0U) {
            const size_t which = random() % reference.Escaped.size();
            const size_t at = random() % reference.Escaped[which].Size;
            const uint8_t value = static_cast<uint8_t>(random());
            for (Run* run : runs) run->Escaped[which].Pointer[at] = value;
            const auto guest = reference.Memory.GetGuestAddress(reference.Escaped[which].Pointer + at, 1U);
            Require(guest.has_value(), "ponteiro escapado sem endereço");
            mirror.Guest(*guest, 1U)[0] = value;
        }
        // Escrita adiada de dispositivo (lida quando alguém precisa dos bytes).
        if (random() % 11U == 0U) {
            const Area& area = random() % 2U ? kLinearArea : kVramArea;
            const size_t size = 64U + random() % 8192U;
            const uint32_t offset = area.VertexBegin +
                static_cast<uint32_t>(random() % (area.TextureEnd - area.VertexBegin - size));
            const uint32_t guest = GuestOf(area, offset);
            const uint64_t deviceSeed = random();
            const std::array<std::pair<uint32_t, size_t>, 1> ranges{{{guest, size}}};
            bool deferred = true;
            for (Run* run : runs) {
                deferred = run->Memory.DeferWrites(ranges, [deviceSeed](uint32_t address, std::span<uint8_t> out) {
                    for (size_t at = 0; at < out.size(); ++at)
                        out[at] = DeviceByte(deviceSeed, address + static_cast<uint32_t>(at));
                    return true;
                }) && deferred;
            }
            if (deferred) {
                auto target = mirror.Guest(guest, size);
                for (size_t at = 0; at < size; ++at)
                    target[at] = DeviceByte(deviceSeed, guest + static_cast<uint32_t>(at));
            }
        }
        // As chaves trocadas ao acaso.
        if (random() % 5U == 0U) toggled.Apply(RandomOptions(random));
        // Um savestate no meio: as filas refeitas a partir do estado salvo.
        if (frame == frames / 2U) {
            const auto state = reference.Queue->CaptureState();
            for (Run* run : runs) {
                Require(nlohmann::json::to_msgpack(run->Queue->CaptureState()) ==
                            nlohmann::json::to_msgpack(state),
                        "os estados salvos diferem antes do restore");
                const FastOptions options = run->Options;
                run->MakeQueue();
                run->Apply(options);
                std::string error;
                Require(run->Queue->RestoreState(state, &error), error);
            }
            ++totals.Restores;
        }

        // Os draws do quadro: a cena (com faltas novas de vez em quando).
        const size_t draws = 8U + random() % 40U;
        for (size_t index = 0; index < draws; ++index) {
            // Um terço de draws novos; metade deles reusa os endereços de um
            // draw da cena com outra contagem (chaves de cache com o mesmo
            // endereço e outro tamanho, que se encontram na tabela da frente).
            DrawTemplate source = scene[random() % scene.size()];
            if (random() % 3U == 0U) {
                if (random() % 2U == 0U) {
                    source = RandomTemplate(random);
                } else {
                    const uint32_t indexSize = source.Sixteen ? 2U : 1U;
                    const Area& area = source.Base == kVramPhysical ? kVramArea
                                       : source.IndexOffset < kAliasArea.IndexEnd ? kAliasArea
                                                                                  : kLinearArea;
                    const uint32_t room = (area.IndexEnd - source.IndexOffset) / indexSize;
                    source.Count = 3U + static_cast<uint32_t>(random() % std::min<uint32_t>(600U, room - 2U));
                }
            }
            const auto packet = MakePacket(source);
            std::array<bool, 3> ok{};
            std::array<std::string, 3> errors;
            for (size_t run = 0; run < runs.size(); ++run)
                ok[run] = runs[run]->Queue->SubmitDrawPacket(packet, &errors[run]);
            Require(ok[0] == ok[1] && ok[0] == ok[2] && errors[0] == errors[1] && errors[0] == errors[2],
                    "o resultado do draw difere: " + errors[0] + " / " + errors[1] + " / " + errors[2]);
            ++totals.Draws;
            if (!ok[0]) {
                ++totals.Failures;
                continue;
            }
            const auto a = reference.Queue->TakePendingDraws();
            const auto b = fast.Queue->TakePendingDraws();
            const auto c = toggled.Queue->TakePendingDraws();
            Require(a.size() == 1U && b.size() == 1U && c.size() == 1U, "um draw por vez");
            RequireSameResources(a[0], b[0], "rápida");
            RequireSameResources(a[0], c[0], "alternada");
            RequireMemoryContent(a[0], source, mirror, transform);
            RequireSameCounters(reference.Queue->Counters(), fast.Queue->Counters(), "rápida");
            RequireSameCounters(reference.Queue->Counters(), toggled.Queue->Counters(), "alternada");
        }
        if (frame % 16U == 15U || frame + 1U == frames) {
            const auto state = StateBytes(reference);
            Require(StateBytes(fast) == state, "o estado salvo da fila rápida difere");
            Require(StateBytes(toggled) == state, "o estado salvo da fila alternada difere");
        }
    }
    totals.Evictions += reference.Queue->Counters().GeometryEvictions;
    const auto referenceCounters = reference.Queue->Counters();
    const auto fastCounters = fast.Queue->Counters();
    Require(fastCounters.GeometryComparedBytes <= referenceCounters.GeometryComparedBytes,
            "a fila rápida comparou mais bytes de geometria que a referência");
    totals.ReferenceComparedBytes += referenceCounters.GeometryComparedBytes;
    totals.FastComparedBytes += fastCounters.GeometryComparedBytes;
    totals.DirtyPages += fastCounters.GeometryDirtyPages;
    totals.Fallbacks += fastCounters.GeometryFallbacks;
    Require(fastCounters.TextureComparedBytes <= referenceCounters.TextureComparedBytes,
            "a fila rápida comparou mais bytes de textura que a referência");
    totals.ReferenceTextureComparedBytes += referenceCounters.TextureComparedBytes;
    totals.FastTextureComparedBytes += fastCounters.TextureComparedBytes;
    totals.TextureDirtyPages += fastCounters.TextureDirtyPages;
    totals.TextureFallbacks += fastCounters.TextureFallbacks;
}

} // namespace

int main() {
    Totals totals;
    for (uint64_t seed = 1U; seed <= 5U; ++seed) {
        FastOptions all;
        all.GeometryLru = true;
        all.VertexSnapshot = true;
        all.TextureSnapshot = true;
        // A semente 5 com a troca de conteúdo das texturas.
        TestReplay(seed, 260U, seed % 2U == 0U, seed == 5U, all, totals);
    }
    Require(totals.Evictions != 0U, "o cache de geometria nunca encheu: nenhum despejo conferido");
    Require(totals.Restores != 0U, "nenhum restore conferido");
    // O caminho por página rodou de fato: comparou menos e passou faixas com
    // alias ao caminho antigo.
    Require(totals.FastComparedBytes < totals.ReferenceComparedBytes && totals.DirtyPages != 0U,
            "a comparação por página nunca rodou");
    Require(totals.Fallbacks != 0U, "nenhuma faixa com alias foi ao caminho antigo");
    Require(totals.FastTextureComparedBytes < totals.ReferenceTextureComparedBytes &&
                totals.TextureDirtyPages != 0U,
            "a comparação de textura por página nunca rodou");
    Require(totals.TextureFallbacks != 0U, "nenhuma textura com alias foi ao caminho antigo");
    std::printf("snapshot_fast ok: draws=%llu falhas=%llu despejos=%llu restores=%llu\n",
                static_cast<unsigned long long>(totals.Draws),
                static_cast<unsigned long long>(totals.Failures),
                static_cast<unsigned long long>(totals.Evictions),
                static_cast<unsigned long long>(totals.Restores));
    std::printf("geometria: comparados %llu -> %llu bytes, paginas mudadas %llu, caminho antigo %llu\n",
                static_cast<unsigned long long>(totals.ReferenceComparedBytes),
                static_cast<unsigned long long>(totals.FastComparedBytes),
                static_cast<unsigned long long>(totals.DirtyPages),
                static_cast<unsigned long long>(totals.Fallbacks));
    std::printf("texturas: comparados %llu -> %llu bytes, paginas mudadas %llu, caminho antigo %llu\n",
                static_cast<unsigned long long>(totals.ReferenceTextureComparedBytes),
                static_cast<unsigned long long>(totals.FastTextureComparedBytes),
                static_cast<unsigned long long>(totals.TextureDirtyPages),
                static_cast<unsigned long long>(totals.TextureFallbacks));
    return 0;
}
