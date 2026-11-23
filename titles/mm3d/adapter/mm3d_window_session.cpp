#include "mm3d_window_session.h"

#include <algorithm>
#include <cstdio>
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
    mSingleScreen.Register(mPatches);
    mCalls.Install(mPatches);
    mRestoration.Register(mPatches);
    mSingleScreen.BindRestoration(mRestoration);
}

std::vector<std::uint32_t> Mm3dWindowSession::SitePcs() const {
    auto pcs = mPatches.BlockBoundaries();
    for (const auto pc : Mm3dRestorationPort::RegistryBoundaries()) pcs.push_back(pc);
    std::sort(pcs.begin(), pcs.end());
    pcs.erase(std::unique(pcs.begin(), pcs.end()), pcs.end());
    return pcs;
}

Mm3dWindowSession::MountReport Mm3dWindowSession::ImageMounted(
    oot3d::recomp::a32::MemoryBus& memory, const oot3d::recomp::a32::Registry* registry,
    const InstallCallback& install) {
    MountReport report;
    report.SettingsLoaded = mSettingsLoaded;
    // O dekui roda sobre a imagem que o Restoration modificou: data patches primeiro,
    // depois a conferência de todos os sítios.
    report.DataPatches = mRestoration.ApplyDataPatches(memory);
    report.Enabled = mPatches.Verify(memory, registry);
    for (const auto& site : mPatches.Statistics()) {
        ++report.Sites;
        if (site.Enabled) continue;
        if (site.MissingBlock) ++report.MissingBlock;
        else if (site.MismatchAddress.has_value()) ++report.GuardMismatch;
        else if (!site.Prepared) ++report.PreparedOff;
    }
    install(&Mm3dGuestPatches::Execute, &mPatches, mPatches.EnabledPcs());
    return report;
}

void Mm3dWindowSession::StateRestored() {
    mSingleScreen.ResetHostState();
    mPatches.ResetPending();
}

std::string Mm3dWindowSession::Describe(const MountReport& report) {
    char line[256];
    std::snprintf(line, sizeof(line),
                  "TRIAEVUM_MM3D_SINGLE_SCREEN sitios=%zu ligados=%zu guarda_diferente=%zu sem_bloco=%zu "
                  "sem_troca=%zu data_patches=%zu configuracoes=%s",
                  report.Sites, report.Enabled, report.GuardMismatch, report.MissingBlock, report.PreparedOff,
                  report.DataPatches, report.SettingsLoaded ? "ok" : "ilegiveis(padroes)");
    return line;
}

} // namespace Oot3dNativeGame
