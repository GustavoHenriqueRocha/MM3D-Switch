// TriAevum: a tela única do MM3D na janela, sem a camada de título do upstream.
//
// O upstream liga a tela única pela TitleSession do MM3D (titles/mm3d/adapter/
// mm3d_title_session.cpp, escolhida pelo TitleAdapter pelo hash do code.bin). Aqui o
// título vem do perfil (ctr_title_profile.h, CtrTitleKind::Mm3d) e a janela só chama
// esta sessão em três pontos: antes de montar a imagem (SitePcs, para as saídas
// observáveis do whole-AOT), depois de montar (ImageMounted: data patches do
// Restoration, guardas e blocos de cada sítio, callback de função nativa) e depois de
// carregar um savestate (StateRestored). A sequência é a da TitleSession do upstream,
// sem iluminação, câmera de foto, gameplay e ferramentas de desenvolvedor.
#pragma once

#include "mm3d_frame_pacing.h"
#include "mm3d_guest_calls.h"
#include "mm3d_guest_patches.h"
#include "mm3d_minimap_size.h"
#include "mm3d_restoration.h"
#include "mm3d_single_screen.h"
#include "mm3d_ui_composition.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

// Construtor de frustum perspectivo do MM3D (upstream 77e0dfe6): r0 = matriz,
// s0..s5 = left, right, bottom, top, near, far; o 0x002FDE9C do OoT3D sem o
// argumento de rotação. Primeira instrução: vldr s6, [pc, #0x8c].
inline constexpr std::uint32_t kMm3dMtx44Frustum = 0x00122FE8U;
inline constexpr std::uint32_t kMm3dMtx44FrustumFirstWord = 0xED9F3A23U;

class Mm3dWindowSession {
  public:
    struct Options {
        // presentation.json do dekui; vazio ou ausente = padrões do dekui.
        std::filesystem::path SettingsPath;
        // Relógio que o dekui usa nas animações (CoreTiming GetGlobalTimeUs no Azahar):
        // o relógio emulado do guest (NativeA32CtrHostServices::SystemTimeMicroseconds).
        std::function<std::int64_t()> GuestTimeUs;
        // Fator do minimapa sobre o tamanho do dekui (mm3d_minimap_size.h).
        float MinimapSize = kMm3dDefaultMinimapSize;
    };
    struct MountReport {
        std::size_t Sites = 0;
        std::size_t Enabled = 0;
        std::size_t GuardMismatch = 0;
        std::size_t MissingBlock = 0;
        std::size_t PreparedOff = 0; // guarda certa, mas a cadeia do dekui não muda a palavra
        std::size_t DataPatches = 0;
        bool SettingsLoaded = true;  // false: o arquivo dado não leu, valem os padrões
        bool FrustumBuilder = false; // a primeira palavra do 0x00122FE8 confere
        bool FramePacing = false;    // guardas e provas do limitador (mm3d_frame_pacing.h) conferem
    };
    // Instala o callback de função nativa do processo (NativeA32Process::SetNativeFunctionCallback).
    using InstallCallback = std::function<void(oot3d::recomp::a32::NativeFunctionCallback, void*,
                                               std::vector<std::uint32_t>)>;

    explicit Mm3dWindowSession(Options options);
    Mm3dWindowSession(const Mm3dWindowSession&) = delete;
    Mm3dWindowSession& operator=(const Mm3dWindowSession&) = delete;

    // PCs de todos os sítios registrados e das fronteiras que eles pedem (PC, PC + 4,
    // alvos), ordenados: o whole-AOT tem de sair para o despachante neles.
    std::vector<std::uint32_t> SitePcs() const;
    // Só os sítios (sem PC + 4 nem alvos, sem observadores), ordenados: onde o
    // whole-AOT sai para o despachante. PC + 4 e alvos só precisam ser bloco.
    std::vector<std::uint32_t> ExitPcs() const;
    // Sentinelas de host (fora do código do guest), ordenadas: com os sítios
    // compilados nos blocos (apply_title_sites.py), só elas ficam no despachante.
    std::vector<std::uint32_t> HostPcs() const;
    // Limitador do jogo (begin, decisão, commit): ganchos de entrada de bloco da janela,
    // que os repassa a FramePacing().Observe. Já são início de bloco no whole-AOT.
    static constexpr std::array<std::uint32_t, 3> PacingHookPcs() noexcept {
        return {Mm3dTiming::Sites[2].Pc, Mm3dTiming::Sites[3].Pc, Mm3dTiming::Sites[4].Pc};
    }
    // Depois de montar a imagem. registry nulo = sem conferência de bloco (teste).
    MountReport ImageMounted(oot3d::recomp::a32::MemoryBus& memory,
                             const oot3d::recomp::a32::Registry* registry,
                             const InstallCallback& install);
    // Savestate carregado: estado de host do dekui do zero, marcas SkipOnce e spans de
    // UI largados; as configurações ficam.
    void StateRestored();
    // Uma linha para o log (TRIAEVUM_MM3D_SINGLE_SCREEN ...).
    static std::string Describe(const MountReport& report);
    const Mm3dGuestPatches& Patches() const noexcept { return mPatches; }
    Mm3dSingleScreen& SingleScreen() noexcept { return mSingleScreen; }
    // Escopos de UI do MM3D: provedor de composição da janela (domínio Ui no 16:9).
    Mm3dUiCompositionTracker& UiComposition() noexcept { return mUiComposition; }
    // GlobalContext que o Restoration viu no último quadro em Play (0 fora).
    std::uint32_t PlayState() const noexcept { return mRestoration.PlayState(); }
    bool FileSelectSeen() const noexcept { return mRestoration.FileSelectSeen(); }
    // Limitador nativo a 30 pela política compartilhada (upstream b8e9006c); só observa e
    // limita depois de ImageMounted conferir as guardas.
    Mm3dTiming::FramePacing& FramePacing() noexcept { return mFramePacing; }

  private:
    bool mSettingsLoaded = true;
    // Ordem de destruição: os sítios (mPatches) guardam ponteiros para os outros três.
    Mm3dGuestCalls mCalls;
    Mm3dSingleScreen mSingleScreen;
    Mm3dRestorationPort mRestoration;
    Mm3dGuestPatches mPatches;
    Mm3dUiCompositionTracker mUiComposition;
    Mm3dTiming::FramePacing mFramePacing;
};

} // namespace Oot3dNativeGame
