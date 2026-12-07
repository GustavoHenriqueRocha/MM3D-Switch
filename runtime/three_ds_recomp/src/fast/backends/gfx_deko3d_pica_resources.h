#pragma once
// deko3d PICA resources (Switch), package 4 (docs/DEKO3D_PROGRESSO.md):
// textures (RGBA8 images from the decoded PICA mips, uploaded through stream
// memory with dkCmdBufCopyBufferToImage), the lighting LUT (R32UI 256x24),
// samplers deduplicated by state, one image + one sampler descriptor array
// for the whole device, and the per-draw vertex/index/uniform streams. The
// decisions (keys, wrap/filter, vertex plan) live in the pure
// fast/backends/gfx_deko3d_pica_plan.h.
//
// Lifetime: everything a frame records reads memory that stays valid until
// that frame's slot fence; evictions (gfx_opengl_pica_residency.h policy,
// never what the last two frames used) run right after BeginFrame waited
// for the slot, so no in-flight frame can still read an evicted image.

#if defined(__SWITCH__)
#include "fast/backends/gfx_deko3d_pica_plan.h"
#include "fast/backends/gfx_rendering_api.h"
#include "fast/oot3d/pica_texture_predecode.h"
#include "gfx_deko3d_device.h"
#include "oot3d/renderer/azahar_texture_pack.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace Fast::Deko3d {

struct PicaResourceStats {
    uint64_t TexturesCreated = 0;
    uint64_t TexturesEvicted = 0;
    uint64_t TextureBytes = 0;     // live
    uint64_t TextureUploadBytes = 0;
    uint64_t TexturesPredecoded = 0; // mips from the plan worker
    uint64_t TexturesDecoded = 0;    // mips decoded on the render thread at their first draw
    // Of those decoded: another GPU texture held the same content then (its decode had been taken).
    uint64_t TexturesDecodedHeld = 0;
    // Mips taken or decoded for another texture of the same content this frame or the last (PicaRecentDecodes).
    uint64_t TexturesDecodeReused = 0;
    // Texture images in shared chunks (PicaTextureArena): live chunks and their bytes, bytes in use; images in
    // their own memory block (larger than kArenaMaxImageBytes).
    uint64_t ArenaChunks = 0;
    uint64_t ArenaChunkBytes = 0;
    uint64_t ArenaUsedBytes = 0;
    uint64_t OwnBlockImages = 0;
    uint64_t TextureFailures = 0;    // decode/allocation failures (fallback used)
    uint64_t ShadowFallbacks = 0;    // Shadow2D textures (not in the first version)
    uint64_t UnsupportedWraps = 0;   // clamp-to-border/asymmetric (clamp to edge used)
    uint64_t LutsCreated = 0;
    uint64_t Samplers = 0;
    uint64_t VertexBytes = 0;
    uint64_t IndexBytes = 0;
    uint64_t UniformBytes = 0;
    uint64_t UniformReuses = 0;
    uint64_t StreamFailures = 0;
    uint64_t TextureReplacements = 0;    // texture pack images uploaded at their own size
    uint64_t TextureReplacementBytes = 0;
};

// What one draw binds: texture handles for bindings 1..3 and 13, the vertex
// streams and the uniform blocks (vertex binding 0, fragment binding 4).
struct PicaDrawResources {
    std::array<DkResHandle, 3> Textures{};
    DkResHandle LightingLut = 0;
    PicaVertexPlan Vertices;
    DkGpuAddr VertexStream = DK_GPU_ADDR_INVALID;
    DkGpuAddr IndexStream = DK_GPU_ADDR_INVALID;
    uint32_t IndexBytes = 0;
    DkGpuAddr VertexUniforms = DK_GPU_ADDR_INVALID;
    uint32_t VertexUniformBytes = 0;
    DkGpuAddr FragmentUniforms = DK_GPU_ADDR_INVALID;
    uint32_t FragmentUniformBytes = 0;
};

class PicaResources {
  public:
    static constexpr uint32_t kMaxImages = 4096U;
    static constexpr uint32_t kMaxSamplers = 512U;
    // Fixed image slots.
    static constexpr uint32_t kFallbackColorImage = 0U; // white RGBA8 1x1
    static constexpr uint32_t kFallbackIntegerImage = 1U; // R32UI 1x1 0xFFFFFFFF
    // Transparent black RGBA8 1x1: what a texture the GPU wrote this frame reads
    // (a target or a transfer output; the guest bytes there are stale).
    static constexpr uint32_t kFallbackClearImage = 2U;
    static constexpr uint32_t kReservedImages = 3U;
    static constexpr uint32_t kNearestSampler = 0U;
    // Texture memory (PicaTextureArena): chunks of this size; an image larger
    // than kArenaMaxImageBytes gets its own block.
    static constexpr uint32_t kArenaChunkBytes = 16U << 20;
    static constexpr uint32_t kArenaMaxImageBytes = kArenaChunkBytes / 4U;

    bool Init(Device& device);
    void Shutdown() noexcept;

    // After Device::BeginFrame: binds the descriptor arrays for the frame's
    // commands and releases what the policy no longer keeps.
    void BeginFrame(uint64_t frame);

    // Everything a draw reads, recorded into the frame (uploads included).
    // False with an error on a draw the GL backend rejects too.
    // gpuWrittenSlots: bit per texture slot whose address the GPU wrote.
    bool Prepare(const GfxNativePicaDrawView& draw, PicaDrawResources& out, std::string* error,
                 uint32_t gpuWrittenSlots = 0U);

    // True once after new descriptors or images were written: the caller
    // issues dkCmdBufBarrier(..., DkInvalidateFlags_Descriptors |
    // DkInvalidateFlags_Image) before the next draw.
    bool TakeInvalidate() noexcept {
        const bool pending = mInvalidate;
        mInvalidate = false;
        return pending;
    }

    [[nodiscard]] const PicaResourceStats& Stats() const noexcept { return mStats; }
    [[nodiscard]] DkGpuAddr ConstantAttribute() const noexcept { return mConstantGpu; }

    // Image descriptors owned by others (display images of package 5).
    // Allocate returns kMaxImages when full; Free only once no frame in
    // flight can read the slot.
    uint32_t AllocateImageSlot() noexcept { return mImageSlots.Allocate(); }
    void FreeImageSlot(uint32_t slot) noexcept {
        if (slot >= kReservedImages && slot < kMaxImages) {
            mImageSlots.Free(slot);
        }
    }
    void WriteImageDescriptor(uint32_t slot, const DkImage& image);
    // The descriptor slot of a sampler state (deduplicated).
    uint32_t SamplerSlot(const PicaSamplerKey& key);

  private:
    struct Texture {
        DkMemBlock Memory = nullptr;          // its own block (large images), or
        PicaTextureArena::Allocation Arena{}; // its place in a shared chunk
        DkImage Image{};
        uint32_t ImageSlot = 0;
        uint32_t SamplerSlot = 0;
        uint64_t Bytes = 0;
        uint64_t LastUsedFrame = 0;
        uint64_t PackHash = 0;          // texture pack identity while its image is still being decoded
        bool PackPending = false;
        // The decoded content it was made from (native, or a pack image resolved from it; MipLevels 0: none):
        // held in the predecode cache while this texture lives.
        Oot3d::PicaPredecodeKey Content{};
    };

    struct LastUniforms {
        uint64_t Frame = ~0ULL;
        DkGpuAddr Address = DK_GPU_ADDR_INVALID;
        std::vector<uint8_t> Bytes;
    };

    DkResHandle TextureHandle(const Renderer3ds::PicaTextureView& texture);
    DkResHandle LightingLutHandle(const Renderer3ds::PicaLightingLutView& lut);
    // A sampled 2D image in a shared chunk (or its own memory block when
    // large), its descriptor slot allocated.
    bool CreateImage(Texture& texture, DkImageFormat format, uint32_t width, uint32_t height, uint32_t levels);
    void UploadLevel(const Texture& texture, uint32_t level, uint32_t width, uint32_t height, DkGpuAddr source);
    void Destroy(Texture& texture) noexcept;
    // mStats' arena counts after a change.
    void UpdateArenaStats() noexcept;
    // The texture leaves for good: its content's hold in the predecode cache goes (the last one makes the
    // content decoded ahead again when drawn again).
    static void ReleaseContent(const Texture& texture);
    // The texture pack image (larger than the native one) under the replacement key; 0 when not now.
    // `content`: the native content it replaces (PicaPredecodeCache::Hold).
    DkResHandle UploadReplacement(const Renderer3ds::PicaTextureView& view, const PicaTextureKey& key,
                                  const ::Oot3d::Renderer::AzaharTextureReplacement& replacement,
                                  const Oot3d::PicaPredecodeKey& content);
    void Evict();

    Device* mDevice = nullptr;
    DkMemBlock mDescriptors = nullptr; // image descriptors, then sampler descriptors
    DkImageDescriptor* mImageDescriptors = nullptr;
    DkSamplerDescriptor* mSamplerDescriptors = nullptr;
    DkGpuAddr mImageDescriptorsGpu = DK_GPU_ADDR_INVALID;
    DkGpuAddr mSamplerDescriptorsGpu = DK_GPU_ADDR_INVALID;
    DkMemBlock mFixed = nullptr; // fallback images
    DkImage mFallbackColor{};
    DkImage mFallbackInteger{};
    DkImage mFallbackClear{};
    bool mNoFog = false; // config/deko3d_nofog (diagnóstico)
    DkMemBlock mConstant = nullptr; // (0, 0, 0, 1) floats, CPU-visible
    DkGpuAddr mConstantGpu = DK_GPU_ADDR_INVALID;
    DescriptorSlots<kMaxImages> mImageSlots{kReservedImages};
    std::unordered_map<PicaSamplerKey, uint32_t, PicaSamplerKeyHash> mSamplers;
    bool mTexturePack = false;                 // config/texture_pack present
    uint64_t mReplacementBytesThisFrame = 0;   // pack uploads are spread over frames
    std::unordered_map<PicaTextureKey, Texture, PicaTextureKeyHash> mTextures;
    std::unordered_map<uint64_t, Texture> mLuts;
    std::vector<PicaTextureKey> mTextureEvictions;
    std::vector<uint64_t> mLutEvictions;
    uint64_t mTextureBytes = 0;
    uint64_t mLutBytes = 0;
    uint64_t mFrame = 0;
    uint64_t mBudgetBytes = 0;
    bool mInvalidate = false;
    bool mFallbacksUploaded = false;
    LastUniforms mLastVertexUniforms;
    LastUniforms mLastFragmentUniforms;
    PicaResourceStats mStats{};
    // Texture memory: chunks of kArenaChunkBytes (their blocks by chunk index).
    PicaTextureArena mArena{kArenaChunkBytes};
    std::vector<DkMemBlock> mArenaBlocks;
    Oot3d::PicaRecentDecodes mRecentDecodes;
};

} // namespace Fast::Deko3d
#endif
