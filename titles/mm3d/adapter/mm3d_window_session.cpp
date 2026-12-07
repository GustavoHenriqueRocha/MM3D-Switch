#include "mm3d_window_session.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <system_error>

namespace Oot3dNativeGame {

namespace {
bool LoadDekuiSettings(const std::filesystem::path& path) {
    // Padrões do dekui sem arquivo; arquivo ausente também (primeira execução).
    std::error_code error;
    const bool given = !path.empty() && std::filesystem::exists(path, error);
    const bool loaded = Mm3dSingleScreen::LoadSettings(given ? path : std::filesystem::path{});
    return !given || loaded;
}
} // namespace

// Mesma ordem da TitleSession do upstream: configurações, cola do dekui, sentinela das
// chamadas ao guest, Restoration e a ponte entre os dois.
Mm3dWindowSession::Mm3dWindowSession(Options options)
    : mSettingsLoaded(LoadDekuiSettings(options.SettingsPath)),
      mSingleScreen(std::move(options.GuestTimeUs)),
      mRestoration(mCalls) {
    Mm3dDekui::NativeMinimap::size_multiplier.store(options.MinimapSize);
    mSingleScreen.Register(mPatches);
    mCalls.Install(mPatches);
    mRestoration.Register(mPatches);
    mSingleScreen.BindRestoration(mRestoration);
    // Diagnóstico F07 (mm3d_guest_patches.h): TRIAEVUM_MM3D_GUEST_PATCH_TRACE=<prefixo do sítio>.
    if (const char* prefix = std::getenv("TRIAEVUM_MM3D_GUEST_PATCH_TRACE"); prefix != nullptr && *prefix != '\0') {
        mPatches.SetTrace(prefix, [](const std::string& line) { std::fprintf(stderr, "%s\n", line.c_str()); });
    }
}

std::vector<std::uint32_t> Mm3dWindowSession::SitePcs() const {
    auto pcs = mPatches.BlockBoundaries();
    for (const auto pc : Mm3dRestorationPort::RegistryBoundaries()) pcs.push_back(pc);
    std::sort(pcs.begin(), pcs.end());
    pcs.erase(std::unique(pcs.begin(), pcs.end()), pcs.end());
    return pcs;
}

std::vector<std::uint32_t> Mm3dWindowSession::ExitPcs() const {
    return mPatches.GuestSitePcs();
}

std::vector<std::uint32_t> Mm3dWindowSession::HostPcs() const {
    return mPatches.HostSitePcs();
}

Mm3dWindowSession::MountReport Mm3dWindowSession::ImageMounted(
    oot3d::recomp::a32::MemoryBus& memory, const oot3d::recomp::a32::Registry* registry,
    const InstallCallback& install) {
    MountReport report;
    report.SettingsLoaded = mSettingsLoaded;
    // O dekui roda sobre a imagem que o Restoration modificou: data patches primeiro,
    // depois a conferência de todos os sítios.
    report.DataPatches = mRestoration.ApplyDataPatches(memory);
    // Título whole-AOT: o registro A32 vem vazio e os blocos dos sítios estão no C++
    // gerado (guest_patch_supplemental.csv, guarda em mm3d_guest_patch_boundaries_tests);
    // conferir contra ele desligaria todos os sítios do código.
    if (registry != nullptr && registry->shard_count == 0U) registry = nullptr;
    report.Enabled = mPatches.Verify(memory, registry);
    mPatches.TraceVerify();
    for (const auto& site : mPatches.Statistics()) {
        ++report.Sites;
        if (site.Enabled) continue;
        if (site.MissingBlock) ++report.MissingBlock;
        else if (site.MismatchAddress.has_value()) ++report.GuardMismatch;
        else if (!site.Prepared) ++report.PreparedOff;
    }
    install(&Mm3dGuestPatches::Execute, &mPatches, mPatches.EnabledPcs());
    // Registro vazio (whole-AOT): os blocos estão no C++ gerado, como nos sítios.
    report.FramePacing = mFramePacing.Verify(memory, [registry](std::uint32_t pc) {
        return registry == nullptr || oot3d::recomp::a32::FindBlock(*registry, pc) != nullptr;
    });
    std::uint32_t frustumWord = 0;
    report.FrustumBuilder = memory.Read32(kMm3dMtx44Frustum, &frustumWord) &&
                            frustumWord == kMm3dMtx44FrustumFirstWord;
    return report;
}

void Mm3dWindowSession::StateRestored() {
    mSingleScreen.ResetHostState();
    mPatches.ResetPending();
    mUiComposition.Reset();
    mFramePacing.Reset();
}

std::string Mm3dWindowSession::Describe(const MountReport& report) {
    char line[320];
    std::snprintf(line, sizeof(line),
                  "TRIAEVUM_MM3D_SINGLE_SCREEN sitios=%zu ligados=%zu guarda_diferente=%zu sem_bloco=%zu "
                  "sem_troca=%zu data_patches=%zu configuracoes=%s frustum=%s limitador=%s",
                  report.Sites, report.Enabled, report.GuardMismatch, report.MissingBlock, report.PreparedOff,
                  report.DataPatches, report.SettingsLoaded ? "ok" : "ilegiveis(padroes)",
                  report.FrustumBuilder ? "ok" : "ausente", report.FramePacing ? "ok" : "desligado");
    return line;
}

} // namespace Oot3dNativeGame
