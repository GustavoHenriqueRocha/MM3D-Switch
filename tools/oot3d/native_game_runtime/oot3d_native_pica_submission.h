#pragma once

#include "oot3d_native_pica_draw_state.h"

#include "fast/renderer3ds/pica_native_state.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json_fwd.hpp>

namespace Oot3dNativeGame {

inline uint64_t HashOot3dPicaSnapshot(std::span<const uint8_t> bytes) {
    uint64_t hash = 1469598103934665603ULL;
    for (const auto value : bytes) hash = (hash ^ value) * 1099511628211ULL;
    return hash;
}

class NativeA32Memory;

struct Oot3dPicaPhysicalMemoryRegion {
    uint32_t PhysicalBaseAddress = 0;
    uint32_t GuestBaseAddress = 0;
    size_t Size = 0;
};

class Oot3dPicaPhysicalMemoryView {
  public:
    using ReadView = std::function<std::span<const uint8_t>(
        uint32_t guestAddress, size_t size)>;
    using WriteGeneration = std::function<std::optional<uint64_t>(
        uint32_t guestAddress, size_t size)>;
    using MappingCheck = std::function<bool(uint32_t guestAddress, size_t size)>;
    using GuestAliasVisitor = std::function<bool(uint32_t guestAddress, size_t size)>;

    Oot3dPicaPhysicalMemoryView(
        const NativeA32Memory& memory,
        std::vector<Oot3dPicaPhysicalMemoryRegion> regions);
    Oot3dPicaPhysicalMemoryView(
        std::vector<Oot3dPicaPhysicalMemoryRegion> regions,
        ReadView readView, WriteGeneration writeGeneration = {},
        MappingCheck mappingCheck = {});

    std::optional<uint32_t> Translate(uint32_t physicalAddress,
                                      size_t size) const;
    std::optional<uint32_t> TranslateGuest(uint32_t guestAddress,
                                           size_t size) const;
    // Visit every mapped alias without allocating. False means no alias exists
    // or a visitor rejected one; observation must cover every alias.
    bool ForEachGuestAlias(uint32_t physicalAddress, size_t size,
                           const GuestAliasVisitor& visitor) const;
    // Longest mapped segment starting at guestAddress: a guest write may cross
    // the boundary between two mapped views, and each segment still has to be
    // attributed to its own physical range.
    std::optional<std::pair<uint32_t, size_t>> GuestSegment(
        uint32_t guestAddress, size_t size) const;
    // Mirror a completed CPU write through its physical aliases before GPU
    // ownership is invalidated. Never reads the untouched device-owned bytes.
    bool SynchronizeGuestWrite(NativeA32Memory& memory,
                               uint32_t guestAddress, size_t size) const;
    std::optional<std::span<const uint8_t>> View(
        uint32_t physicalAddress, size_t size) const;
    std::optional<uint64_t> RangeWriteGeneration(uint32_t physicalAddress,
                                                 size_t size) const;
    bool Read(uint32_t physicalAddress, std::span<uint8_t> output) const;
    bool ReadGuest(uint32_t guestAddress,
                   std::span<uint8_t> output) const;
    std::span<const uint8_t> ViewGuest(uint32_t address, size_t size) const {
        if (!mReadView) return {};
        const auto view = mReadView(address, size);
        return view.size() == size ? view : std::span<const uint8_t>{};
    }
    // config/vertex_snapshot_fast (ideia do John 5901e96b): View seguido do
    // certificado de SnapshotWriteGeneration para uma faixa que uma região só
    // cobre, em duas chamadas diretas à NativeA32Memory atrás desta visão
    // (SynchronousReadView, RangeWriteGeneration), sem os callbacks, as suas
    // checagens de mapeamento e as voltas pelos aliases: as mesmas chamadas à
    // memória, na mesma ordem. Fallback: sem essa memória (visão de callbacks)
    // ou com várias regiões cobrindo (alias precisa da observação de escrita
    // de SnapshotWriteGeneration); quem chama faz View e o certificado como
    // antes. Unmapped: View falharia.
    enum class DirectView : uint8_t { Viewed, Unmapped, Fallback };
    DirectView ViewCertified(uint32_t physicalAddress, size_t size,
                             std::span<const uint8_t>& bytes,
                             uint32_t& guestAddress,
                             std::optional<uint64_t>& generation) const;
    // O certificado de cada página do guest de [guestAddress, guestAddress +
    // size) (RangeWriteGeneration da parte da faixa em cada página), em ordem;
    // false (e `generations` vazio) quando uma não tem. Só depois de
    // ViewCertified ter dado Viewed para essa faixa.
    bool GuestPageGenerations(uint32_t guestAddress, size_t size,
                              std::vector<uint64_t>& generations) const;

  private:
    std::vector<Oot3dPicaPhysicalMemoryRegion> mRegions;
    ReadView mReadView;
    WriteGeneration mWriteGeneration;
    MappingCheck mMappingCheck;
    const NativeA32Memory* mDirectMemory = nullptr;
};

// Leitor de CMDBUF_JUMP0/1 do frontend sobre esta visão: endereço físico ->
// palavras e endereço do guest. A visão precisa viver mais que o frontend.
Oot3dPicaCommandBufferReader MakeOot3dPicaCommandBufferReader(
    const Oot3dPicaPhysicalMemoryView& view);

enum class Oot3dPicaResourceKind : uint8_t {
    IndexBuffer,
    VertexLoader,
    Texture,
};

struct Oot3dPicaResourceSnapshot {
    Oot3dPicaResourceKind Kind = Oot3dPicaResourceKind::VertexLoader;
    uint8_t Slot = 0;
    uint32_t PhysicalAddress = 0;
    uint32_t FirstElement = 0;
    std::vector<uint8_t> Bytes;
    std::shared_ptr<const std::vector<uint8_t>> SharedBytes;
    uint64_t ContentHash = 0;
    bool ContentHashAvailable = false;
    uint64_t ContentVersion = 0;
    bool ContentVersionAvailable = false;
    uint64_t BaseLevelContentHash = 0;
    bool BaseLevelContentHashAvailable = false;
    // Optional presentation texture extent; native decoded PICA state stays intact.
    uint16_t ReplacementWidth = 0;
    uint16_t ReplacementHeight = 0;
    // Explicit GPU producers of this immutable snapshot. Referenced bytes are
    // not CPU payload: their slots in ResolvedBytes are zeroed and must be
    // replaced by the immutable GPU version. Only uncovered bytes come from RAM.
    std::vector<Fast::Renderer3ds::PicaTextureCopyReference> CopyReferences;

    [[nodiscard]] std::span<const uint8_t> ResolvedBytes() const {
        return SharedBytes != nullptr
                   ? std::span<const uint8_t>(*SharedBytes)
                   : std::span<const uint8_t>(Bytes);
    }
};

struct Oot3dPicaDrawSubmission {
    Oot3dPicaDrawSubmission() = default;

    Oot3dPicaDrawSubmission(uint64_t id,
                            const Oot3dPicaDrawPacket& packet)
        : Id(id), Packet(packet) {
    }

    Oot3dPicaDrawSubmission(uint64_t id,
                            const Oot3dPicaDrawPacketSource& source)
        : Id(id), Packet(source) {
    }

    uint64_t Id = 0;
    Oot3dPicaDrawPacket Packet;
    Oot3dPicaDecodedDrawState State;
    uint32_t MinimumVertexIndex = 0;
    uint32_t MaximumVertexIndex = 0;
    std::vector<Oot3dPicaResourceSnapshot> Resources;
};

struct Oot3dPicaCompletionSubmission {
    uint64_t Id = 0;
    uint64_t AfterDrawSubmissionId = 0;
    Oot3dPicaInterruptId Interrupt = Oot3dPicaInterruptId::P3d;
};

struct Oot3dPicaDisplayTransferSubmission {
    uint64_t CompletionId = 0;
    uint64_t AfterDrawSubmissionId = 0;
    uint32_t InputPhysicalAddress = 0;
    uint32_t OutputPhysicalAddress = 0;
    Oot3dPicaDisplayTransfer Transfer;
    // A restored render target may need one GPU replay after its portable CPU
    // fallback already delivered the guest PPF interrupt.
    bool SignalInterrupt = true;
    // Native lines from the start of the render target at
    // InputPhysicalAddress to the transfer's source (SetSubRectDisplayTransfers).
    uint16_t InputLineOffset = 0;
};

struct Oot3dPicaMemoryFillSubmission {
    uint64_t CompletionId = 0;
    uint64_t BeforeDrawSubmissionId = 0;
    uint32_t StartPhysicalAddress = 0;
    uint32_t EndPhysicalAddress = 0;
    uint32_t Value = 0;
    uint16_t Control = 0;
    std::optional<Oot3dPicaInterruptId> Interrupt;
};

struct Oot3dPicaSubmissionBatch {
    std::vector<Oot3dPicaDrawSubmission> Draws;
    std::vector<Oot3dPicaCompletionSubmission> Completions;
    std::vector<Oot3dPicaDisplayTransferSubmission> DisplayTransfers;
    std::vector<Oot3dPicaMemoryFillSubmission> MemoryFills;

    bool Empty() const noexcept {
        return Draws.empty() && Completions.empty() &&
               DisplayTransfers.empty() && MemoryFills.empty();
    }
};

struct Oot3dPicaSubmissionRuntimeProfile {
    uint64_t DrawCalls = 0;
    uint64_t TotalNanoseconds = 0;
    uint64_t PacketCopyNanoseconds = 0;
    uint64_t DecodeNanoseconds = 0;
    uint64_t VertexCaptureNanoseconds = 0;
    uint64_t TextureCaptureNanoseconds = 0;
    uint64_t EnqueueNanoseconds = 0;
    uint64_t IndexBytes = 0;
    uint64_t VertexBytes = 0;
    uint64_t TextureBytes = 0;
    uint64_t TextureSnapshotCacheHits = 0;
    uint64_t TextureSnapshotCacheMisses = 0;
    uint64_t TextureSnapshotComparedBytes = 0;
    uint64_t TextureSnapshotCopiedBytes = 0;
    uint64_t GeometrySnapshotCacheHits = 0;
    uint64_t GeometrySnapshotCacheMisses = 0;
    uint64_t GeometrySnapshotVersionHits = 0;
    uint64_t GeometrySnapshotVersionMisses = 0;
    uint64_t GeometrySnapshotComparedBytes = 0;
    uint64_t GeometrySnapshotCopiedBytes = 0;
    uint64_t TextureCopyReferences = 0;
    uint64_t TextureCopyReferencedBytes = 0;
};

class Oot3dNativePicaSubmissionQueue final : public Oot3dPicaPacketSink {
  public:
    using TexturePayloadTransform =
        std::function<void(const Oot3dPicaTextureState&,
                           std::span<std::uint8_t>)>;
    using TextureSnapshotTransform = std::function<void(
        const Oot3dPicaTextureState&, Oot3dPicaResourceSnapshot&)>;
    void SetTextureSnapshotTransform(TextureSnapshotTransform transform) {
        mTextureSnapshotTransform = std::move(transform);
    }

    explicit Oot3dNativePicaSubmissionQueue(
        Oot3dPicaPhysicalMemoryView memory,
        bool deferGpuBackedDisplayTransfers = false);
    const Oot3dPicaPhysicalMemoryView& PhysicalMemory() const noexcept {
        return mMemory;
    }
    void SetRuntimeProfilingEnabled(bool enabled);
    // config/offload_capture: texture hashes in one pass over the bytes,
    // geometry content hashes only when a savestate needs them, index
    // ranges remembered with the cached index bytes. Same snapshots, same
    // hashes; false keeps the previous passes.
    void SetLeanCapture(bool enabled) noexcept { mLeanCapture = enabled; }
    // A display transfer from inside a known color target, at the start of
    // one of its tile rows, is that target's sub-rectangle and goes to the
    // GPU with InputLineOffset (SM3DL draws its bottom screen into the lower
    // lines of the top target). Off: such a source stays on the CPU path.
    void SetSubRectDisplayTransfers(bool enabled) noexcept { mSubRectDisplayTransfers = enabled; }
    [[nodiscard]] bool LeanCapture() const noexcept { return mLeanCapture; }
    // config/geometry_lru_fast (2026-11-27-mm3d-caminhos-rapidos-captura.md,
    // ideia do John 7fcbbef6): o cache de geometria cheio despeja a entrada
    // usada há mais tempo por uma lista intrusiva em O(1), em vez de varrer
    // as 4096 entradas a cada falta. Despeja a mesma entrada que a varredura
    // (menor LastUsedSequence); false = a varredura.
    void SetGeometryLruFast(bool enabled);
    [[nodiscard]] bool GeometryLruFast() const noexcept { return mGeometryLruFast; }
    // config/vertex_snapshot_fast (ideia do John 5901e96b): índices e
    // carregadores de vértice de um mapeamento só do guest são vistos e
    // certificados por chamadas diretas à memória (ViewCertified), achados por
    // uma tabela de acesso direto na frente do cache, e, quando o certificado
    // de uma faixa de várias páginas mudou, o de cada página é tirado e
    // guardado com a entrada: da próxima vez só as páginas cujo certificado
    // mudou são comparadas com os bytes do cache. Os mesmos acertos, faltas,
    // snapshots, versões e estado salvo; false = visão por callbacks, um
    // certificado por faixa e a comparação de todos os bytes.
    void SetVertexSnapshotFast(bool enabled);
    [[nodiscard]] bool VertexSnapshotFast() const noexcept { return mVertexSnapshotFast; }
    // config/texture_snapshot_fast (ideia do John 9eb475dd): uma textura de
    // um mapeamento só do guest é vista e certificada pelas chamadas diretas
    // do caminho de vértices (ViewCertified), achada por uma tabela da frente
    // do cache de texturas e, quando o certificado de uma textura de várias
    // páginas mudou, comparada só nas páginas cujo certificado mudou; no fim
    // de cada draw a posição do próximo pacote é buscada para escrita. Os
    // mesmos snapshots, hashes, contadores e estado salvo; false = visão por
    // callbacks, busca no mapa e comparação de todos os bytes. A parte das
    // tabelas do pacote deixadas ao log da captura por delta não entra (o
    // MM3D não tem capture_delta).
    void SetTextureSnapshotFast(bool enabled);
    [[nodiscard]] bool TextureSnapshotFast() const noexcept { return mTextureSnapshotFast; }
    // Always counted, cumulative (logs/perf.txt): time inside the draw
    // submissions (the guest's GX command, on the guest thread) and the bytes
    // copied into snapshots and hashed there.
    struct CaptureCounters {
        uint64_t Draws = 0;
        uint64_t Nanoseconds = 0;
        uint64_t CopiedBytes = 0;
        uint64_t HashedBytes = 0;
        uint64_t IndexRangeReuses = 0;
        // Geometry snapshots made anew (cache misses) and entries evicted to
        // make room for them (the cache is full: 4096 entries).
        uint64_t GeometryMisses = 0;
        uint64_t GeometryEvictions = 0;
        // Snapshots de geometria (índices e carregadores, perf.txt "vsnap:"):
        // recursos procurados; provados iguais pelo certificado (acertos de
        // versão) ou não; sem certificado (ponteiro escapado, alias não
        // observável); bytes dos recursos comparados e bytes de fato
        // comparados; páginas dos recursos certificados (só o caminho rápido),
        // as que mudaram num recurso comparado e recursos que o caminho rápido
        // deixou para o antigo (aliases).
        uint64_t GeometryResources = 0;
        uint64_t GeometryVersionHits = 0;
        uint64_t GeometryVersionMisses = 0;
        uint64_t GeometryUncertified = 0;
        uint64_t GeometryUnprovenBytes = 0;
        uint64_t GeometryComparedBytes = 0;
        uint64_t GeometryPages = 0;
        uint64_t GeometryDirtyPages = 0;
        uint64_t GeometryFallbacks = 0;
        // Texturas (perf.txt "tsnap:"), como os campos de geometria acima:
        // procuradas (sem referência de cópia da GPU), provadas iguais pelo
        // certificado ou não, sem certificado, KiB sem prova e de fato
        // comparados, páginas das texturas certificadas de várias páginas e
        // as que mudaram, deixadas ao caminho antigo (aliases), feitas de novo
        // (copiadas, transformadas e com hash) e texturas com referência de
        // cópia da GPU (os buracos de CPU lidos a cada draw).
        uint64_t TextureResources = 0;
        uint64_t TextureVersionHits = 0;
        uint64_t TextureVersionMisses = 0;
        uint64_t TextureUncertified = 0;
        uint64_t TextureUnprovenBytes = 0;
        uint64_t TextureComparedBytes = 0;
        uint64_t TexturePages = 0;
        uint64_t TextureDirtyPages = 0;
        uint64_t TextureFallbacks = 0;
        uint64_t TextureMisses = 0;
        uint64_t TextureCopyReferenced = 0;
    };
    [[nodiscard]] CaptureCounters Counters() const noexcept {
        std::lock_guard guard(mQueueMutex);
        return mCounters;
    }
    void SetTexturePayloadTransform(TexturePayloadTransform transform);
    Oot3dPicaSubmissionRuntimeProfile RuntimeProfile() const noexcept;

    // Guest-write observation for raw copy destinations. `registrar` traps
    // future writes into [guestAddress, guestAddress + byteCount) and returns
    // false when an escaped mutable pointer makes that range unobservable.
    // Without a registrar a raw copy cannot be assigned to the GPU: the queue
    // reports the failure instead of assuming ownership.
    using GuestWriteRegistrar =
        std::function<bool(uint32_t guestAddress, size_t byteCount)>;
    void BindGuestWriteObservation(GuestWriteRegistrar registrar);
    [[nodiscard]] bool HasGuestWriteObservation() const noexcept;
    // Entry point for the process memory's write observer. A guest write into a
    // producer's owned subrange removes exactly the bytes it covers, including a
    // same-value write, so a later snapshot never samples stale GPU bytes. Must
    // not be reached from the renderer's own materialization: that scope is
    // suppressed by the memory object.
    void NotifyGuestWrite(uint32_t guestAddress, size_t byteCount);
    // Appends the producers that still own copy destination bytes right now:
    // the versions a future snapshot can reference. The caller combines them
    // with the references of retained plans to pin the versions the backend
    // must keep alive; a superseded or CPU-overwritten producer is absent.
    void CollectLiveCopyReferences(
        std::vector<Fast::Renderer3ds::PicaTextureCopyReference>& out) const;

    bool SubmitHardwareRegisterWrite(
        const Oot3dPicaHardwareRegisterWrite& write,
        std::string* error = nullptr) override;
    bool SubmitDrawPacket(const Oot3dPicaDrawPacket& packet,
                          std::string* error = nullptr) override;
    // The packet is constructed in the queue's own submission (one copy of
    // the frontend state instead of two).
    bool SubmitDrawPacketSource(const Oot3dPicaDrawPacketSource& source,
                                std::string* error = nullptr) override;
    bool SubmitInterruptAfterGpuWork(
        Oot3dPicaInterruptId interrupt,
        std::string* error = nullptr) override;
    bool SubmitDisplayTransfer(
        const Oot3dPicaDisplayTransfer& transfer, bool* deferredToGpu,
        std::string* error = nullptr,
        bool* cpuCopySuppressed = nullptr) override;
    bool SubmitMemoryFill(
        const Oot3dPicaMemoryFillCommand& command, bool* deferredToGpu,
        std::string* error = nullptr) override;

    std::span<const Oot3dPicaDrawSubmission> PendingDraws() const;
    std::vector<Oot3dPicaDrawSubmission> TakePendingDraws();
    void TakePendingDraws(
        std::vector<Oot3dPicaDrawSubmission>& destination);
    std::span<const Oot3dPicaCompletionSubmission> PendingCompletions() const;
    std::vector<Oot3dPicaCompletionSubmission> TakePendingCompletions();
    std::span<const Oot3dPicaDisplayTransferSubmission>
    PendingDisplayTransfers() const;
    std::vector<Oot3dPicaDisplayTransferSubmission>
    TakePendingDisplayTransfers();
    std::span<const Oot3dPicaMemoryFillSubmission> PendingMemoryFills() const;
    std::vector<Oot3dPicaMemoryFillSubmission> TakePendingMemoryFills();
    Oot3dPicaSubmissionBatch TakePendingBatch();
    bool IsQuiescent() const noexcept;
    void RestoreGpuColorRenderTargetOwnership(
        std::span<const uint32_t> colorPhysicalAddresses);
    bool RenderTargetWrittenSinceDraw(uint32_t physicalAddress) const;
    nlohmann::json CaptureState() const;
    bool RestoreState(const nlohmann::json& state,
                      std::string* error = nullptr);

  private:
    struct GeometrySnapshotKey {
      Oot3dPicaResourceKind Kind = Oot3dPicaResourceKind::VertexLoader;
      uint8_t Slot = 0;
      uint32_t PhysicalAddress = 0;
      size_t Size = 0;

      bool operator==(const GeometrySnapshotKey &) const = default;
    };

    struct GeometrySnapshotKeyHash {
      size_t operator()(const GeometrySnapshotKey &key) const noexcept;
    };

    struct GeometrySnapshotCacheEntry {
      std::shared_ptr<const std::vector<uint8_t>> Bytes;
      uint64_t ContentHash = 0;
      // Lean capture: the hash of Bytes is computed when first needed
      // (savestate); a restored entry without bytes always has it.
      bool ContentHashValid = true;
      // Index range of Bytes read as 8- or 16-bit indices (lean capture):
      // 0 = not computed, 1 = 8-bit, 2 = 16-bit.
      uint8_t IndexRangeKind = 0;
      uint32_t IndexMinimum = 0;
      uint32_t IndexMaximum = 0;
      uint64_t ContentVersion = 0;
      uint64_t SourceWriteGeneration = 0;
      uint64_t LastUsedSequence = 0;
      // config/geometry_lru_fast: a ordem LRU do cache (mais antiga primeiro,
      // por LastUsedSequence), ligada pelos próprios nós do mapa, cujos
      // endereços sobrevivem ao rehash. Só a fila mantém (LinkGeometryNewest,
      // UnlinkGeometry); sem a chave ficam nulos.
      GeometrySnapshotCacheEntry* LruOlder = nullptr;
      GeometrySnapshotCacheEntry* LruNewer = nullptr;
      const GeometrySnapshotKey* LruKey = nullptr;
      // config/vertex_snapshot_fast: o certificado de cada página do guest de
      // uma faixa de várias páginas, tirado depois do da faixa e antes de os
      // bytes serem comparados com a memória ou copiados dela; vazio senão.
      std::vector<uint64_t> PageStamps;
    };
    using GeometrySnapshotNode =
        std::pair<const GeometrySnapshotKey, GeometrySnapshotCacheEntry>;
    // config/vertex_snapshot_fast: tabela de acesso direto na frente do
    // cache. Os nós de um unordered_map não mudam de endereço no rehash; um
    // nó despejado sai da tabela (ForgetGeometryFront) e o restore a limpa.
    struct GeometryFrontSlot {
      GeometrySnapshotKey Key;
      GeometrySnapshotNode *Node = nullptr;
    };
    static constexpr size_t kGeometryFrontSlots = 1024U;
    static size_t GeometryFrontIndex(const GeometrySnapshotKey &key) noexcept;
    void ClearGeometryFront() noexcept;
    void ForgetGeometryFront(const GeometrySnapshotKey &key,
                             const GeometrySnapshotCacheEntry *entry) noexcept;
    // Os bytes das páginas de [guestAddress, + guest.size()) cujo certificado
    // em `current` difere de `kept` (vizinhas num memcmp só) são iguais a
    // `cached`; as outras estão provadas iguais pelos certificados. Conta os
    // bytes comparados e as páginas que mudaram.
    static bool ComparePageRuns(const uint8_t *cached,
                                std::span<const uint8_t> guest,
                                uint32_t guestAddress,
                                std::span<const uint64_t> kept,
                                std::span<const uint64_t> current,
                                uint64_t &comparedBytes, uint64_t &dirtyPages);

    struct TextureSnapshotKey {
      uint32_t PhysicalAddress = 0;
      uint16_t Width = 0;
      uint16_t Height = 0;
      uint8_t Format = 0;
      uint8_t Type = 0;
      uint8_t WrapS = 0;
      uint8_t WrapT = 0;
      bool MinLinear = false;
      bool MagLinear = false;
      bool MipLinear = false;
      int16_t LodBiasRaw = 0;
      uint8_t MinMipLevel = 0;
      uint8_t MaxMipLevel = 0;

      bool operator==(const TextureSnapshotKey &) const = default;
    };

    struct TextureSnapshotKeyHash {
        size_t operator()(const TextureSnapshotKey& key) const noexcept;
    };

    struct TextureSnapshotCacheEntry {
        std::shared_ptr<const std::vector<uint8_t>> SourceBytes;
        std::shared_ptr<const std::vector<uint8_t>> ResolvedBytes;
        uint64_t SourceHash = 0;
        uint64_t ContentHash = 0;
        uint64_t BaseLevelContentHash = 0;
        uint64_t SourceWriteGeneration = 0;
        // config/texture_snapshot_fast: como em GeometrySnapshotCacheEntry,
        // o certificado de cada página do guest de uma textura de várias
        // páginas, tirado depois do da textura e antes de SourceBytes ser
        // comparado com a memória ou copiado dela; vazio senão.
        std::vector<uint64_t> PageStamps;
    };
    using TextureSnapshotNode =
        std::pair<const TextureSnapshotKey, TextureSnapshotCacheEntry>;
    // config/texture_snapshot_fast: a gêmea da tabela da frente de geometria
    // para o cache de texturas (cujos nós só somem com o mapa inteiro:
    // SetTexturePayloadTransform e o restore limpam a tabela).
    struct TextureFrontSlot {
      TextureSnapshotKey Key;
      TextureSnapshotNode *Node = nullptr;
    };
    static constexpr size_t kTextureFrontSlots = 512U;
    static size_t TextureFrontIndex(const TextureSnapshotKey &key) noexcept;
    void ClearTextureFront() noexcept;
    // Busca para escrita a posição do próximo draw pendente (mPendingDraws tem
    // espaço para ele).
    void PrefetchNextDraw() noexcept;

    // Ordered raw-copy producer: the physical destination subranges it still
    // owns, in registration order. A newer copy truncates an older producer's
    // overlapping subranges and a guest write truncates the bytes it covers, so
    // the newest registration is always the owner of every byte it holds.
    struct RawCopySpan {
        uint32_t Address = 0;
        uint32_t ByteCount = 0;
    };

    struct RawCopyProducer {
        uint64_t CompletionId = 0;
        uint64_t AfterDrawSubmissionId = 0;
        std::vector<RawCopySpan> Owned;

        bool operator==(const RawCopyProducer&) const = default;
    };

    // Removes [address, address + byteCount) from every span, keeping the parts
    // a write or a newer copy did not touch.
    static void SubtractOwnedSpan(std::vector<RawCopySpan>& spans,
                                  uint32_t address, size_t byteCount);
    // Certify all aliases, including pointers that escaped since the last draw.
    bool ObservePhysicalWriteSpan(uint32_t address, size_t byteCount);
    std::optional<uint64_t> SnapshotWriteGeneration(uint32_t address, size_t byteCount);
    void ResetSnapshotObservation();
    bool RegisterRawCopyProducer(uint64_t completionId,
                                 uint64_t afterDrawSubmissionId,
                                 std::span<const RawCopySpan> destinations,
                                 std::string* error);
    void InvalidateRawCopyOwnership(uint32_t physicalAddress,
                                    size_t byteCount);
    void CollectCopyReferences(
        uint64_t drawSubmissionId, uint32_t physicalAddress, size_t byteCount,
        std::vector<Fast::Renderer3ds::PicaTextureCopyReference>& out) const;

    bool CaptureIndexAndVertexResources(Oot3dPicaDrawSubmission &submission,
                                        std::string *error);
    bool CaptureGeometryResource(Oot3dPicaResourceKind kind, uint8_t slot,
                                 uint32_t physicalAddress,
                                 uint32_t firstElement, size_t byteCount,
                                 Oot3dPicaResourceSnapshot &resource,
                                 std::string *error,
                                 GeometrySnapshotCacheEntry **entry = nullptr);
    // config/geometry_lru_fast: a entrada de `node` vira a mais nova da ordem
    // LRU (não pode estar ligada); Unlink tira (sem efeito se não estiver).
    void LinkGeometryNewest(
        std::pair<const GeometrySnapshotKey, GeometrySnapshotCacheEntry>& node);
    void UnlinkGeometry(GeometrySnapshotCacheEntry& entry);
    // Liga todas as entradas por LastUsedSequence crescente (ao ligar a
    // chave e depois de restaurar um savestate).
    void RebuildGeometryLru();
    // Desfaz a lista inteira (ao desligar a chave).
    void ClearGeometryLru();
    bool SubmitDrawLocked(Oot3dPicaDrawSubmission& submission,
                          std::string* error);
    bool CaptureTextureResources(Oot3dPicaDrawSubmission &submission,
                                 std::string *error);

    Oot3dPicaPhysicalMemoryView mMemory;
    mutable std::mutex mQueueMutex;
    std::vector<Oot3dPicaHardwareRegisterWrite> mHardwareWrites;
    std::vector<Oot3dPicaDrawSubmission> mPendingDraws;
    std::vector<Oot3dPicaCompletionSubmission> mPendingCompletions;
    std::vector<Oot3dPicaDisplayTransferSubmission> mPendingDisplayTransfers;
    std::vector<Oot3dPicaMemoryFillSubmission> mPendingMemoryFills;
    std::unordered_set<uint32_t> mKnownColorRenderTargets;
    std::unordered_set<uint32_t> mInvalidatedColorRenderTargets;
    // Write generation of each color/depth target at its last draw. A save
    // writes GPU targets back over guest memory; a target the CPU wrote since
    // then was abandoned and its memory reused (SM3DL W1-1, 2026-11-06).
    struct RenderTargetStamp {
        size_t ByteCount = 0;
        std::optional<uint64_t> Generation;
        uint32_t Width = 0;
        uint32_t BytesPerPixel = 0;
    };
    std::unordered_map<uint32_t, RenderTargetStamp> mRenderTargetStamps;
    std::vector<Oot3dPicaDisplayTransferSubmission>
        mRestoredDisplayTransfersAwaitingTarget;
    std::vector<RawCopyProducer> mRawCopyProducers;
    GuestWriteRegistrar mGuestWriteRegistrar;
    bool mDeferGpuBackedDisplayTransfers = false;
    bool mSubRectDisplayTransfers = false;
    bool mRuntimeProfilingEnabled = false;
    bool mLeanCapture = false;
    CaptureCounters mCounters;
    TexturePayloadTransform mTexturePayloadTransform;
    TextureSnapshotTransform mTextureSnapshotTransform;
    std::unordered_map<TextureSnapshotKey, TextureSnapshotCacheEntry,
                       TextureSnapshotKeyHash>
        mTextureSnapshotCache;
    std::unordered_map<GeometrySnapshotKey, GeometrySnapshotCacheEntry,
                       GeometrySnapshotKeyHash>
        mGeometrySnapshotCache;
    Oot3dPicaSubmissionRuntimeProfile mRuntimeProfile;
    uint64_t mNextGeometryContentVersion = 1;
    uint64_t mGeometrySnapshotSequence = 0;
    bool mGeometryLruFast = false;
    GeometrySnapshotCacheEntry* mGeometryLruOldest = nullptr;
    GeometrySnapshotCacheEntry* mGeometryLruNewest = nullptr;
    bool mVertexSnapshotFast = false;
    // Os certificados das páginas do recurso em captura (reusa a capacidade).
    std::vector<uint64_t> mPageStamps;
    std::array<GeometryFrontSlot, kGeometryFrontSlots> mGeometryFront{};
    bool mTextureSnapshotFast = false;
    std::array<TextureFrontSlot, kTextureFrontSlots> mTextureFront{};
    uint64_t mNextSubmissionId = 1;
    uint64_t mNextCompletionId = 1;
};

} // namespace Oot3dNativeGame
