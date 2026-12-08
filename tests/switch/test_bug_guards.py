#!/usr/bin/env python3
"""Guardas de regressão dos bugs já corrigidos no port do Switch.

Cada guarda confere no código-fonte que a correção de um bug visto no console
continua no lugar. São checagens estáticas (rodam em segundos, sem build): elas
não provam que o código está certo, mas falham se um merge do upstream, um
refactor ou um conflito resolvido às pressas apagar a correção. O teste de
comportamento de cada bug, quando existe, fica no alvo citado em `test`.

Uso: python3 tests/switch/test_bug_guards.py [--list]
"""
import json
import re
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


@dataclass
class Guard:
    bug: str          # o que se via no console
    path: str         # arquivo onde a correção mora
    pattern: str      # regex que precisa existir (re.S)
    test: str = ""    # teste de comportamento, quando houver
    forbid: str = ""  # regex que NÃO pode existir no mesmo arquivo


GUARDS = [
    # --- 04/12: onde a thread do jogo do MM3D está nos picos de lógica (> 33,3 ms) ---
    # Port do diagnóstico de travadas do John (f548fec1): o watchdog amostra PC/LR/cadeia/etapa da
    # thread do jogo (e da render ocupada) parada e grava um bloco por travada em logs/stalls.txt.
    # No MM3D os picos são de 50 a 150 ms (hitches.txt, cause=logica), abaixo dos 150 ms da política
    # do John: a política dos picos (olha e amostra a cada 10 ms a partir de 40 ms) só existe com
    # config/stall_samples. Sem o arquivo o watchdog segue acordando a cada 100 ms como antes, e
    # nada roda no quadro normal. A parte de "host stall" do John (game log, SariaUI, uiSplit) não
    # existe neste código e ficou fora.
    Guard("MM3D picos: travadas curtas só com config/stall_samples; sem ele o watchdog segue em fatias de 100 ms",
          "tools/oot3d/native_game_runtime/oot3d_hang_watchdog.cpp",
          r'kStallSamplesPath = TRIAEVUM_SWITCH_SD_ROOT "/config/stall_samples";.*?'
          r'const uint64_t sliceMs =\s*gShortStallsOn \? gShortStallPolicy\.ObserveEveryMilliseconds : 100U;.*?'
          r'if \(gShortStallsOn\) ObserveShortStalls\(',
          "oot3d_hang_watchdog_tests (TestShortStallConfig, TestShortStallsCatchMm3dSpikes)"),
    Guard("MM3D picos: logs/stalls.txt na pasta do produto, com teto de blocos por execução",
          "tools/oot3d/native_game_runtime/oot3d_hang_watchdog.cpp",
          r'kStallsPath = TRIAEVUM_SWITCH_SD_DIR "/logs/stalls\.txt";.*?'
          r'gStallReports\.load\(std::memory_order_relaxed\) >= kMaximumStallReports',
          "oot3d_hang_watchdog_tests (TestShortStalls)"),
    Guard("MM3D picos: o perf.txt diz quantos blocos foram para o stalls.txt",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'" stall_reports=" << Oot3dNativeGame::HangWatch::StallReportsWritten\(\)'),
    # --- 27/11: minimapa do MM3D pequeno no console ---
    # O minimapa da tela única (dekui: minimap_scale 0,36 x escala do HUD 1,21) é do mesmo tamanho do
    # Moonfall Curse do upstream (mesmo código); nos prints ele "sumia" porque o save não tinha o mapa.
    # Fator próprio por cima do dekui em config/minimap_scale no SD, 1 por padrão; o mapa e a seta crescem
    # a partir do canto de baixo à direita e param na borda da tela. Só a sessão do MM3D (depois da trava
    # "MM3D-only") lê o arquivo.
    # Ver docs/pesquisas/2026-11-27-mm3d-minimapa-maior.md.
    Guard("MM3D: config/minimap_scale lido só na sessão da tela única",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'#if defined\(TRIAEVUM_MM3D_SINGLE_SCREEN\) && !defined\(OOT3D_WHOLE_AOT_PRODUCT_MODE\)\s+// Despachante.*?'
          r'float ReadMm3dMinimapSize\(\) \{\s+#if defined\(__SWITCH__\)\s+'
          r'std::ifstream input\(TRIAEVUM_SWITCH_SD_ROOT "/config/minimap_scale"\);.*?'
          r'"--mm3d-single-screen is MM3D-only"\);\s+mm3dSingleScreen = std::make_shared<Oot3dNativeGame::Mm3dWindowSession>\(.*?'
          r'ReadMm3dMinimapSize\(\)\}\);',
          "oot3d_mm3d_window_session_tests"),
    Guard("MM3D: o limitador (begin/decisão/commit, upstream b8e9006c) é gancho e passa pela política a 30",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'if \(dispatch\.Pacing != nullptr\) dispatch\.Pacing->Observe\(pc, state, memory\);.*?'
          r'Mm3dWindowSession::PacingHookPcs\(\);\s+blockEntryHooks\.insert\(.*?'
          r'&mm3dSingleScreen->FramePacing\(\)\}\);',
          "oot3d_mm3d_window_session_tests"),
    Guard("MM3D: sem config/minimap_scale o minimapa fica 1,5x o do dekui/upstream (pedido do Gustavo, 27/11)",
          "titles/mm3d/adapter/mm3d_minimap_size.h",
          r'inline constexpr float kMm3dDefaultMinimapSize = 1\.5f;',
          "oot3d_mm3d_window_session_tests"),
    Guard("MM3D: o fator do minimapa pivota no canto do mapa e para na borda da tela",
          "titles/mm3d/dekui/native_minimap.h",
          r'inline std::atomic<float> size_multiplier\{1\.f\};.*?'
          r'const float player_scale=hud_scale\*FitSize\(SizeMultiplier\(\),corner_right,corner_bottom,',
          "oot3d_mm3d_dekui_hud_tests"),
    # --- 27/11: menu L3+R3 novo (interface do menu do upstream coccofresco, só as nossas opções) ---
    # Ver docs/pesquisas/2026-11-27-menu-novo-do-upstream.md. O painel antigo segue atrás de
    # "Opções avançadas"; as opções que já viraram linha gravam os mesmos arquivos de config/.
    Guard("menu L3+R3: o menu novo desenha no lugar das abas; o painel antigo só quando ele devolve false",
          "runtime/three_ds_recomp/src/fast/Fast3dGui.cpp",
          r'const auto& presenter = Oot3d::DebugMenuPresenter\(\); presenter && presenter\(open\)\) \{\s*'
          r'if \(IsVisible\(\)\) \{\s*SetVisibility\(false\);',
          test="oot3d_in_game_menu_tests"),
    Guard("menu L3+R3: as fontes do menu entram no atlas logo depois do Gui::Init (o deko3d sobe o atlas uma vez)",
          "runtime/three_ds_recomp/src/fast/Fast3dGui.cpp",
          r'Gui::Init\(\);\s*#if defined\(__SWITCH__\)\s*if \(const auto& loadFonts = Oot3d::DebugMenuFontLoader\(\)\) loadFonts\(\);'),
    Guard("menu L3+R3: o setup instala o menu com as abas que dão linhas, antes do contexto do ImGui",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'std::dynamic_pointer_cast<Oot3dNativeGame::Menu::MenuRowSource>\(tab\).*?'
          r'Oot3dNativeGame::InstallInGameMenu\(.*?InstallGraphicsSettingsPanelTabs\(.*?InitContextForDemo\(hostArgs\);'),
    Guard("menu L3+R3: B e Continuar fecham o menu e soltam o L3+R3 (o jogo volta a ter a entrada)",
          "tools/oot3d/native_game_runtime/oot3d_menu_imgui.cpp",
          r'menu->CloseRequest = \[\] \{ Fast::Oot3d::DebugMenuOpenFlag\(\)\.store\(false',
          test="oot3d_in_game_menu_tests"),
    Guard("menu L3+R3: fechado com B/A/toque, o jogo só volta a ter a entrada com o botão solto (o B iria para o Link)",
          "tools/oot3d/native_game_runtime/oot3d_in_game_menu.cpp",
          r'if \(mClosing\) \{.*?if \(input\.Confirm \|\| input\.Back \|\| pointer\.Pressed\) return true;.*?CloseRequest\(\);',
          test="oot3d_in_game_menu_tests"),
    Guard("menu L3+R3: Vídeo, Idioma e Controles do painel antigo continuam como linhas do menu novo",
          "tools/oot3d/native_game_runtime/oot3d_video_settings_panel.cpp",
          r'public Menu::MenuRowSource.*?AppendVideoMenuSections\(mState, sections\);',
          test="oot3d_menu_rows_tests"),
    Guard("menu L3+R3: o idioma do jogo é linha do menu novo",
          "tools/oot3d/native_game_runtime/oot3d_game_language_panel.cpp",
          r'public Menu::MenuRowSource.*?AppendLanguageMenuSections\(mSettings, sections\);',
          test="oot3d_menu_rows_tests"),
    Guard("menu L3+R3: mira, analógicos e sensores (controles) são linhas do menu novo",
          "tools/oot3d/native_game_runtime/oot3d_native_controls_settings_panel.cpp",
          r'public Menu::MenuRowSource.*?AppendControlMenuSections\(mControls, sections\);',
          test="oot3d_menu_rows_tests"),
    # --- 27/11: caminhos rápidos da captura do John, portados à mão no MM3D ---
    # Cada um atrás da sua chave em config/ (presente = ligado, ausente = caminho antigo), para A/B no
    # console. Exatidão em oot3d_native_snapshot_fast_tests (filas desligada, ligada e alternada dão os
    # mesmos snapshots, contadores e estado salvo). Ver docs/pesquisas/2026-11-27-mm3d-caminhos-rapidos-captura.md.
    Guard("captura: as chaves dos caminhos rápidos nascem desligadas (sem o arquivo = caminho antigo)",
          "tools/oot3d/native_game_runtime/oot3d_native_offload.h",
          r'inline bool ReadNativeOptInSwitch\(const char\* name, const char\* variable\) \{.*?'
          r'if \(!input\) return false;.*?return value != nullptr && std::string_view\(value\) != ""'),
    Guard("captura: config/geometry_lru_fast despeja a entrada usada há mais tempo (a mesma da varredura)",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_submission.cpp",
          r'if \(mGeometryLruFast\) \{.*?GeometrySnapshotCacheEntry &oldest = \*mGeometryLruOldest;.*?'
          r'\} else \{\s*const auto oldest = std::min_element\(.*?'
          r'mGeometrySnapshotCache = std::move\(geometrySnapshotCache\);\s*(?:ClearGeometryFront\(\);\s*)?'
          r'if \(mGeometryLruFast\) \{\s*RebuildGeometryLru\(\);',
          test="oot3d_native_snapshot_fast_tests"),
    Guard("captura: a janela lê config/geometry_lru_fast",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'submissionQueue\.SetGeometryLruFast\(Oot3dNativeGame::ReadNativeGeometryLruFast\(\)\);'),
    Guard("captura: config/vertex_snapshot_fast só vê direto uma faixa com um alias (alias vai ao caminho antigo)",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_a32_memory_view.cpp",
          r'if \(\+\+covering > 1U\) return DirectView::Fallback;.*?'
          r'generation = mDirectMemory->RangeWriteGeneration\(guestAddress, size\);',
          test="oot3d_native_snapshot_fast_tests"),
    Guard("captura: o nó despejado sai da tabela da frente do cache de geometria (nos dois despejos)",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_submission.cpp",
          r'UnlinkGeometry\(oldest\);\s*ForgetGeometryFront\(oldestKey, &oldest\);.*?'
          r'ForgetGeometryFront\(oldest->first, &oldest->second\);\s*mGeometrySnapshotCache\.erase\(oldest\);.*?'
          r'mGeometrySnapshotCache = std::move\(geometrySnapshotCache\);\s*ClearGeometryFront\(\);',
          test="oot3d_native_snapshot_fast_tests"),
    Guard("captura: a tabela da frente confere a chave inteira antes de usar o nó",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_submission.cpp",
          r'front = &mGeometryFront\[GeometryFrontIndex\(key\)\];\s*'
          r'if \(front->Node != nullptr && front->Key == key\) cached = front->Node;',
          test="oot3d_native_snapshot_fast_tests"),
    Guard("captura: a janela lê config/vertex_snapshot_fast",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'submissionQueue\.SetVertexSnapshotFast\(Oot3dNativeGame::ReadNativeVertexSnapshotFast\(\)\);'),
    Guard("captura: config/texture_snapshot_fast confere a chave inteira na tabela da frente e a limpa com o cache",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_submission.cpp",
          r'mTextureSnapshotCache\.clear\(\);\s*ClearTextureFront\(\);.*?'
          r'front = &mTextureFront\[TextureFrontIndex\(key\)\];\s*'
          r'if \(front->Node != nullptr && front->Key == key\) cached = front->Node;.*?'
          r'mTextureSnapshotCache = std::move\(textureSnapshotCache\);\s*ClearTextureFront\(\);',
          test="oot3d_native_snapshot_fast_tests"),
    Guard("captura: a textura compara as páginas cujo certificado mudou contra os de agora",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_submission.cpp",
          r'cacheHit = ComparePageRuns\(entry\.SourceBytes->data\(\), \*source,\s*'
          r'guestAddress, entry\.PageStamps, mPageStamps,',
          test="oot3d_native_snapshot_fast_tests"),
    Guard("captura: a janela lê config/texture_snapshot_fast",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'submissionQueue\.SetTextureSnapshotFast\(Oot3dNativeGame::ReadNativeTextureSnapshotFast\(\)\);'),
    Guard("plano: as três chaves config/plan_* nascem desligadas (sem arquivo = construtor de antes)",
          "tools/oot3d/native_game_runtime/oot3d_native_offload.h",
          r'switches\.NoIdentity = ReadNativeOptInSwitch\("plan_no_identity", "TRIAEVUM_PLAN_NO_IDENTITY"\);\s*'
          r'switches\.InPlace = ReadNativeOptInSwitch\("plan_in_place", "TRIAEVUM_PLAN_IN_PLACE"\);\s*'
          r'switches\.Parallel = ReadNativeOptInSwitch\("plan_parallel", "TRIAEVUM_PLAN_PARALLEL"\);'),
    Guard("plano: as opções padrão do construtor são as de antes (identidade, cópia, uma trava)",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_vulkan_plan.h",
          r'bool CanonicalIdentity = true;.*?bool InPlace = false;.*?std::mutex\* CacheMutex = nullptr;',
          test="oot3d_native_pica_plan_build_tests"),
    Guard("plano: builds sem a trava inteira pegam o mutex do cache de shaders em cada acesso "
          "(estrutural, vértice, fragmento + uber, binding fixo; John 3c819d5e)",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_vulkan_plan.cpp",
          r'CacheAccess access\(options\.CacheMutex\);\s*const auto cached =\s*'
          r'shaderCache->VertexStructuralStates\.find.*?'
          r'CacheAccess access\(options\.CacheMutex\);\s*const auto cachedVertex =.*?'
          r'CacheAccess access\(options\.CacheMutex\);\s*const auto cachedFragment =.*?'
          r'UberFragmentsBySpecializedKey\.emplace.*?'
          r'CacheAccess access\(options\.CacheMutex\);\s*auto& shared = shaderCache->FixedBindingBytes;',
          test="oot3d_native_pica_plan_build_tests"),
    Guard("plano: todo build adiado passa as opções do construtor (o mutex do cache com builds paralelos)",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_deferred_plan.cpp",
          r'options\.CacheMutex = mParallel \? &mCacheMutex : nullptr;',
          forbid=r'BuildOot3dPicaVulkanDrawPlanAndConsumeResources\([^;]*&mShaderCache\);',
          test="oot3d_native_pica_plan_build_tests"),
    Guard("plano: um resolve paralelo constrói os slots pendentes e só depois espera os do worker",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_deferred_plan.cpp",
          r'parallel\.Resolve\(\*slot, draw, error, true, deferred\).*?'
          r'run\.Close\(\);\s*for \(auto& \[drawIndex, slot\] : building\)',
          test="oot3d_native_pica_plan_build_tests"),
    Guard("plano: o draw do deko3d nunca lê a identidade canônica (vazia lá com config/plan_no_identity)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'SubmitPicaDraw',
          forbid=r'Canonical(VertexProgram|FragmentProgram|RasterState|Pipeline|DynamicState|FullRegisterState)Id'),
    Guard("plano: a identidade só sai no deko3d sem o rastro semântico nem diagnóstico estendido",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'const bool identityUnread =\s*std::string_view\(apiPointer->GetName\(\)\) == "deko3d" &&\s*'
          r'!picaSemanticTrace\.Enabled\(\) && !launch\.ExtendedDiagnostics;\s*'
          r'const bool canonicalIdentity = !\(planSwitches\.NoIdentity && identityUnread\);'),
    Guard("plano: a tabela de neblina convertida só é reusada com todas as palavras iguais",
          "tools/oot3d/native_pica_frontend/oot3d_native_pica_fragment_shader_gen.cpp",
          r'if \(reuseFogTable && fogCache\.Valid &&\s*fogCache\.Raw == packet\.FogLut\) \{',
          test="oot3d_native_pica_plan_build_tests"),
    Guard("plano: perf.txt mostra as opções do plano, draws do worker, custo por draw e esperas de slot",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'" plan_identity=".*?" plan_in_place=".*?" plan_parallel=".*?" plan_worker_draws=".*?'
          r'" plan_us_draw=".*?" plan_slot_waits=".*?" plan_slot_wait_ms="'),
    # --- 24/11: Tael escura na abertura do MM3D (deko3d) ---
    # A abertura reduz a cena com DisplayTransfer tiled->tiled 2x2 (02000020) para memória de textura
    # e faz um bloom em ping-pong entre alvos pequenos (upstream 1757f77c). Desde 93627fa4 essas
    # texturas liam preto transparente: sem brilho nem rastro. Com o perfil ligado, a textura lê a
    # imagem da GPU (alvo ou saída da transferência, a que escreveu por último). O OoT3D não muda.
    Guard("deko3d: OoT3D mantém o preto transparente nas texturas escritas pela GPU (perfil desligado)",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'bool GpuFeedbackTextures = false;.*?GenericTitleProfile.*?profile\.GpuFeedbackTextures = true;'
          r'.*?Mm3dTitleProfile\(std::optional<uint64_t> titleId\) \{\s+CtrTitleProfile profile = GenericTitleProfile\(titleId\);',
          test="oot3d_deko3d_backend_tests (TestFeedbackTextures)"),
    Guard("deko3d: a janela passa o perfil de título ao backend (texturas escritas pela GPU)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'api\.SetNativePicaGpuFeedbackTextures\(titleProfile\.GpuFeedbackTextures\);'),
    Guard("deko3d: o backend nasce com as texturas escritas pela GPU desligadas",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_api.h",
          r'bool mGpuFeedbackTextures = false;'),
    Guard("deko3d: textura escrita pela GPU decidida pelo plano puro com o perfil e a orientação do viewport",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'mResources\.Prepare\(draw, mDrawResources, &why, gpuWrittenSlots\).*?'
          r'ResolvePicaFeedbackTexture\(draw\.RenderTargetNamespace, texture\).*?'
          r'PlanPicaFeedbackTexture\(texture, fromTarget, fromDisplay, mGpuFeedbackTextures, mFlipY\).*?'
          r'\(plan\.FlipY \? static_cast<uint32_t>\(DkBlitFlag_FlipY\) : 0U\)',
          test="oot3d_deko3d_backend_tests (TestFeedbackTextures)"),
    Guard("deko3d: só draw com máscara de cor (e clear/fill) conta como escrita da GPU no alvo",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'\+\+target\.Version;\s+if \(colorMask != 0U\) \{\s+target\.WriteSerial = mTargets\.NextWriteSerial\(\);\s+\}'
          r'.*?display->WriteSerial = mTargets\.NextWriteSerial\(\);\s+'
          r'display->ColorFormat = PicaTransferOutputFormat\(transfer\.Flags\);\s+'
          r'display->TextureLayout = PicaTransferWritesTexture\(transfer\.Flags\);'),
    Guard("deko3d: só transferência tiled->tiled sem inversão vira textura (critério do upstream)",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_pica_feedback.h",
          r'return \(flags & \(1U \| 2U \| 8U \| 0x10000U\)\) == 0U && \(flags & 0x20U\) != 0U && \(\(flags >> 24U\) & 3U\) <= 2U;',
          test="oot3d_deko3d_backend_tests (TestFeedbackTextures)"),
    # --- 24/11: HUD do MM3D cortado fora do quadro nativo em 16:9 (deko3d) ---
    # O mm3d-dekui põe o HUD num quadro 16:9 (margens além do clip nativo); o deko3d punha a UI
    # no quadro nativo 5:3 e o clip cortava as margens. Lado do renderer do upstream d37c62fb:
    # viewport da UI da tela inteira no quadro e clip Y encolhido por clip_scale_delta, num
    # variante do vertex shader (o texto de sempre e o pack de sempre não mudam). Só no produto
    # MM3D; no OoT3D o fator é 1 e nenhum draw passa pelo quadro.
    Guard("deko3d: o quadro 16:9 da UI só existe no produto MM3D (fator 1 no OoT3D)",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_ui_frame.h",
          r'ProductPicaUiFrameExtensionY\(\) noexcept \{\s*#if defined\(TRIAEVUM_SWITCH_PRODUCT_MM3D\)\s*'
          r'return kMm3dUiFrameExtensionY;\s*#else\s*return 1\.0F;',
          "oot3d_deko3d_backend_tests (TestUiFrame)"),
    Guard("deko3d: o draw só resolve o quadro com fator do produto > 1 e volta ao quadro nativo sem o variante",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'if \(mUiFrameExtensionY > 1\.0F && target->Extent\.Wide\) \{.*?'
          r'if \(const DkShader\* framed = ResolvePicaUiFrameVertex\(draw\); framed != nullptr\) \{.*?'
          r'\} else \{\s*uiFrame\.Extension = 1\.0F;',
          "oot3d_deko3d_backend_tests (TestUiFrame)"),
    Guard("[decisão] o vertex shader de sempre não ganha clip_scale_delta (o deko3d.pack do OoT3D e do MM3D vale)",
          "tools/oot3d/native_pica_frontend/oot3d_native_pica_shader_gen.cpp",
          r'"    int flip_viewport;\\n"',
          "oot3d_deko3d_backend_tests (TestUiFrame: o variante tem chave própria)",
          forbid=r'clip_scale_delta'),
    # --- 24/11: Floresta Perdida do MM3D azul chapada sem as árvores (deko3d) ---
    # A limpeza da profundidade (preenchimento de 18537fc0) vale para o primeiro alvo que a cobre
    # e sai da fila. A cena (cor 18237fc0) e os alvos do borrão (183c...) dividem esse endereço de
    # profundidade, cada um com a sua imagem no deko3d; num unordered_map um alvo do borrão podia
    # levar a limpeza e a profundidade da cena nunca era limpa (só passava o mais próximo).
    # O GL percorre um std::map: os alvos vão na ordem da chave (cor menor primeiro).
    Guard("deko3d: preenchimentos e ForEach percorrem os alvos na ordem da chave do GL (std::map)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_targets.h",
          r'void ForEach\(F&& visit\) \{.*?std::sort\(.*?PicaTargetKeyOrder',
          "docs/pesquisas/2026-11-24-mm3d-tour-lab.md (censo do deko3d)"),
    # --- 24/11: tela azul na Floresta Perdida do MM3D (deko3d) ---
    # O brilho da cena (draw aditivo de tela cheia) amostra endereços que a própria GPU escreveu
    # no quadro (saída de cópia 18381180, alvos 183c9280/183cb300). O deko3d decodificava essas
    # texturas da memória do guest, que a GPU nunca atualiza: um borrão azul velho somado à cena.
    # Textura num alvo ou numa saída de cópia conhecida lê preto transparente (o PC lê zeros).
    Guard("deko3d: textura num endereço escrito pela GPU (alvo ou saída de cópia) lê preto transparente",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_resources.cpp",
          r'case PicaTextureUse::Color:\s+out\.Textures\[texture\.Slot\] =\s+\(gpuWrittenSlots & \(1U << texture\.Slot\)\) != 0U\s+'
          r'\? dkMakeTextureHandle\(kFallbackClearImage, kNearestSampler\)\s+: TextureHandle\(texture\);',
          "docs/pesquisas/2026-11-24-mm3d-tour-lab.md (censo do deko3d)"),
    Guard("deko3d: o draw marca as texturas que a GPU escreveu (alvo ou saída de cópia do mesmo namespace)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'if \(texture\.Slot < 32U && mTargets\.GpuWritten\(draw\.RenderTargetNamespace, texture\.PhysicalAddress\)\).*?'
          r'mResources\.Prepare\(draw, mDrawResources, &why, gpuWrittenSlots\)',
          "docs/pesquisas/2026-11-24-mm3d-tour-lab.md (censo do deko3d)"),
    # --- 24/11: a NRO do MM3D abria sem a tela única ---
    # O produto compilava a tela única (TRIAEVUM_MM3D_SINGLE_SCREEN=ON), mas o argv padrão do
    # NRO não passava --mm3d-single-screen: sem o Restoration, sem o GlobalContext do tour do
    # lab e com a tela de baixo no picture-in-picture. A camada de RomFS só vai se a pasta existir.
    # 27/11: os mods de RomFS (o PT-BR em mods/ptbr) entraram antes da camada; os dois pares são
    # opcionais e a camada continua só com a pasta.
    Guard("MM3D: o argv padrão do NRO liga a tela única, os mods de RomFS e a camada de RomFS do SD (se a pasta existir)",
          "tools/oot3d/native_game_runtime/oot3d_native_game.cpp",
          r'#if defined\(TRIAEVUM_SWITCH_PRODUCT_MM3D\).*?std::array<char\*, \d+> homebrewArguments\{.*?'
          r'const_cast<char\*>\("--mm3d-single-screen"\),\s+'
          r'const_cast<char\*>\("--romfs-mods"\),\s+'
          r'const_cast<char\*>\(TRIAEVUM_SWITCH_SD_ROOT "/mods"\),\s+'
          r'const_cast<char\*>\("--title-romfs-layer"\),\s+'
          r'const_cast<char\*>\(TRIAEVUM_SWITCH_SD_ROOT "/romfs-layer"\),\s+\};.*?'
          r'homebrewArgumentCount = homebrewArguments\.size\(\) - 4;.*?'
          r'keepPair\(homebrewArguments\.size\(\) - 4,\s+Oot3dNativeGame::ReadRomFsModsEnabled\(TRIAEVUM_SWITCH_SD_ROOT "/config"\) &&\s+'
          r'std::filesystem::is_directory\(TRIAEVUM_SWITCH_SD_ROOT "/mods", layerError\)\);\s+'
          r'keepPair\(homebrewArguments\.size\(\) - 2,\s+'
          r'std::filesystem::is_directory\(TRIAEVUM_SWITCH_SD_ROOT "/romfs-layer", layerError\)\);.*?#else',
          "tests/switch/test_bug_guards.py"),
    Guard("MM3D: mods de RomFS por baixo da camada da tela única (a camada vence), na ordem do nome da pasta",
          "tools/oot3d/native_game_runtime/oot3d_romfs_mod_layers.h",
          r'std::sort\(layers\.begin\(\), layers\.end\(\)\);.*?if \(!titleLayer\.empty\(\)\)\s+mods\.push_back\(titleLayer\);',
          "oot3d_native_a32_romfs_layers_tests (TestModLayers)"),
    # --- 24/11: tour do lab no MM3D ---
    # O DevWarpRuntime do OoT3D (warp, painel F1, banco de entrada) grava o SaveContext do
    # OoT3D (0x00587958): no produto mm3d ele escreveria em memória errada. O MM3D usa o
    # Mm3dDevWarp (titles/mm3d/adapter/mm3d_dev_warp.h); o OoT3D segue criando o seu.
    Guard("no produto mm3d o warp de desenvolvedor do OoT3D não é criado (grava endereços do OoT3D)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'#if defined\(TRIAEVUM_DEVELOPER_TOOLS\) && defined\(TRIAEVUM_SWITCH_PRODUCT_MM3D\)\s+'
          r'(?://[^\n]*\s+)*mm3dDevWarp = std::make_shared<Oot3dNativeGame::Mm3dDevWarp>\(\);\s+'
          r'#elif defined\(TRIAEVUM_DEVELOPER_TOOLS\)\s+devWarp = std::make_shared<Oot3dNativeGame::DevWarpRuntime>\(',
          "oot3d_mm3d_dev_warp_tests"),
    # --- 25/11: tour do MM3D "não rodou" (acks.sem-save.jsonl) ---
    # A tela-título do MM3D roda em Play (entrada 0xD800, cena 0x6F) sem o ator do jogador;
    # o lab a contava como jogo. "Em jogo" exige o jogador.
    Guard("tour do MM3D contava a tela-título como jogo (Play sem o Link)",
          "titles/mm3d/adapter/mm3d_dev_warp.cpp",
          r'mSeen\.Gameplay = mFileSelectSeen && \(mSeen\.Entrance & 0xFE00U\) != kMm3dCutsceneSceneEntrance && player != 0U;',
          "oot3d_mm3d_dev_warp_tests (TitleScreenIsNotGameplay)"),
    # 27/11 e 30/11: o demo da tela-título também roda COM o Link, e antes dele o boot passa pela
    # abertura (outro Play que sai do Play): "o primeiro Play é o título" (aec0cef1) falhou nos 4 tours
    # de 30/11 (bench/mm3d-ab-*). O layout FileSelect do dekui (bea275b1) também falhou: ele já aparece
    # na tela-título (bench/mm3d-pesadas-lab-1, fileSelect=true no quadro 394, cena 111). Só conta
    # como jogo depois de o jogo entrar no estado FileSelect (game::StateType 6).
    Guard("tour do MM3D contava o demo da tela-título com o Link como jogo",
          "titles/mm3d/adapter/mm3d_dev_warp.cpp",
          r'mSeen\.FileSelect = mFileSelectSeen;',
          "oot3d_mm3d_dev_warp_tests (TitleDemoAfterTheOpeningIsNotGameplay)"),
    Guard("lab do MM3D: a seleção de arquivo é o estado FileSelect visto pelo Calc do Restoration",
          "titles/mm3d/restoration/engine_state.inc",
          r's\.file_select_seen\|=type==kStateFileSelect;',
          "oot3d_mm3d_restoration_tests (TestFileSelectState)"),
    Guard("lab do MM3D: o quadro avisa o warp quando o jogo entra no estado FileSelect",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'if \(mm3dSingleScreen->FileSelectSeen\(\)\) mm3dDevWarp->NoteFileSelect\(\);'),
    # --- 08/11: "cannot replace TopScreen UI config: File exists" ao salvar uma opção ---
    # O FS do Horizon recusa rename() por cima de arquivo existente (EEXIST); o gravador do
    # TopScreen (e o do cache) só tinham o rename POSIX. Uma troca para todos os gravadores
    # (ship/config/FileReplace.h): arquivo antigo para <arquivo>.bak, novo no lugar, backup
    # apagado; um save interrompido é recuperado do .bak ao carregar.
    Guard("salvar uma opção do TopScreen falhava no Switch: 'cannot replace TopScreen UI config: File exists'",
          "tools/oot3d/ui_topscreen/oot3d_top_screen_config.cpp",
          r'Ship::RestoreInterruptedReplace\(path\);\s+std::ifstream stream\(path.*?'
          r'#else\s+.*?Ship::ReplaceFileWithTemporary\(temporary, path\);',
          "oot3d_config_file_replace_tests (TestTopScreenConfig)",
          forbid=r'std::filesystem::rename\('),
    Guard("troca de arquivo no Switch: EEXIST sobre arquivo existente tira o antigo do lugar, põe o novo, "
          "devolve o antigo se isso falhar; um arquivo que sumiu volta do backup",
          "runtime/three_ds_recomp/include/ship/config/FileReplace.h",
          r'std::filesystem::rename\(temporary, target, error\);\s+if \(error != std::errc::file_exists\).*?'
          r'std::filesystem::rename\(target, backup, error\);.*?'
          r'std::filesystem::rename\(temporary, target, error\);\s+if \(error\) \{.*?'
          r'std::filesystem::rename\(backup, target, restore\);.*?'
          r'RestoreInterruptedReplace\(.*?if \(std::filesystem::exists\(target, error\) \|\| error\)\s+\{\s+return true;'
          r'\s+\}\s+std::filesystem::rename\(backup, target, error\);',
          "oot3d_config_file_replace_tests (TestReplace, TestReplaceFailures, TestRecovery)"),
    Guard("troca de arquivo no Switch: arquivos de cache do renderer são substituídos, não recusados com EEXIST",
          "runtime/three_ds_recomp/src/fast/renderer/cache_file.cpp",
          r'#else\s+.*?Ship::ReplaceFileWithTemporary\(temporary, path\)',
          "oot3d_config_file_replace_tests (TestCacheFileWriter)",
          forbid=r'std::filesystem::rename\('),
    Guard("troca de arquivo no Switch: a inicialização recupera um save interrompido do TopScreen/controle antes de checar os arquivos",
          "tools/oot3d/native_game_runtime/oot3d_native_game_bootstrap.cpp",
          r'Ship::RestoreInterruptedReplace\(launch\.TopScreenConfigPath\);\s+'
          r'if \(!std::filesystem::is_regular_file\(launch\.TopScreenConfigPath\)\).*?'
          r'Ship::RestoreInterruptedReplace\(launch\.ControlConfigPath\);\s+'
          r'if \(std::filesystem::is_regular_file\(launch\.ControlConfigPath\)\)'),
    Guard("troca de arquivo no Switch: o arquivo de configurações volta do backup antes de ser lido",
          "runtime/three_ds_recomp/src/ship/config/Config.cpp",
          r'void Config::Reload\(\) \{\s+if \(mPath != "None"\) \{\s+RestoreInterruptedReplace\(mPath\);'),
    Guard("troca de arquivo no Switch: developer-tools.json volta do backup antes de ser lido",
          "tools/oot3d/native_game_runtime/oot3d_dev_warp.cpp",
          r'Ship::RestoreInterruptedReplace\(mStorage\);\s+std::error_code exists;'),
    Guard("troca de arquivo no Switch: o arquivo de idioma volta do backup antes de ser lido",
          "tools/oot3d/native_game_runtime/oot3d_game_language.cpp",
          r'Ship::RestoreInterruptedReplace\(mPath\);\s+if \(std::filesystem::exists\(mPath\)\)'),
    Guard("troca de arquivo no Switch: as preferências de savestate voltam do backup antes de serem lidas",
          "tools/oot3d/native_game_runtime/oot3d_savestate_library.cpp",
          r'Ship::RestoreInterruptedReplace\(mPreferencesPath\);\s+std::ifstream input\(mPreferencesPath'),
    Guard("troca de arquivo no Switch: perfis de ambiente voltam do backup antes de serem lidos",
          "tools/oot3d/native_game_runtime/oot3d_scene_environment_codec.cpp",
          r'Ship::RestoreInterruptedReplace\(path\);\s+std::error_code error;\s+'
          r'file\.Exists = std::filesystem::exists\(path, error\);'),
    # --- 08/11: correções do HUD do SingleScreen 3.0 do coccofresco (upstream main, 17/10) ---
    # Ele comparou o port do 3.0 com o mod original no Azahar e corrigiu o que divergia.
    # Portadas de JohnUzoka/TriAevum-Switch; ac63eb21 e as partes de pausa do 6f478bcc ficaram de fora.
    Guard("cruz do D-pad ficava opaca onde o 3.0 a deixa cinza (fc5ddfa6: 0x005CCF6C, primeira "
          "faixa ZR/ZL visível, senão 0,3 com dono aninhado)",
          "tools/oot3d/ui_topscreen/oot3d_top_screen_mod_profile_hud.cpp",
          r'ResolveTopScreenDpadGroupAlpha\(.*?lanes\.ItemZr > 0\.0F \? lanes\.ItemZr : lanes\.ItemZl;.*?'
          r'std::min\(lane, 1\.0F\);\s+return nestedOwner \? 0\.3F : 1\.0F;',
          "oot3d_top_screen_mod_profile_tests"),
    Guard("cruz do D-pad, ícones e marcas sem o alfa do grupo (fc5ddfa6, 94b293ea)",
          "tools/oot3d/native_game_runtime/oot3d_native_ui_lifecycle_bridge.cpp",
          r'const std::size_t clusterStart = output\.size\(\);.*?'
          r'ReadTopScreenPlayerNestedOwner\(mMemory, &nestedOwner\).*?'
          r'source_quad == 5U\) output\[index\]\.color\.alpha \*= dpadAlpha;.*?'
          r'dpadState\.GroupAlpha = dpadAlpha;',
          "oot3d_top_screen_mod_profile_tests (apresentação do D-pad)"),
    Guard("botas/marcas do D-pad opacas na Epona, o 3.0 desenha pela metade (94b293ea, laço 0x005DD78C)",
          "tools/oot3d/ui_topscreen/oot3d_top_screen_dpad_presentation.cpp",
          r'p\.color\.alpha \*= state\.ItemOpacity\.Ocarina;\s+else\s+p\.color\.alpha \*= state\.GroupAlpha;.*?'
          r'std::clamp\(alpha, 0\.0F, 1\.0F\) \* state\.GroupAlpha',
          "oot3d_top_screen_mod_profile_tests (apresentação do D-pad)"),
    Guard("anel do A 13% e texto 40% maiores que no 3.0 (5da8aa7c: anel 32 px, texto 0,68, texto "
          "escondido no modo de HUD alternativo 1/4)",
          "tools/oot3d/ui_topscreen/oot3d_top_screen_mod_profile_quest.cpp",
          r'if \(!square && context\.ActionLabelHidden\).*?'
          r'const float size = square \? 32\.0F / width : 0\.68F;\s+for \(auto &vertex : quad\) \{\s+'
          r'vertex\.X = 288\.0F \+ \(vertex\.X - centerX\) \* size;.*?'
          r'ActionLabelHidden = alternateHudMode == 1U \|\| alternateHudMode == 4U;',
          "oot3d_top_screen_mod_profile_tests",
          forbid=r'\(vertex\.X - centerX\) \* 0\.95F'),
    Guard("preenchimento translúcido do círculo do B apagava o ícone do B e a munição (d8ffc8f1)",
          "tools/oot3d/native_game_runtime/oot3d_native_ui_lifecycle_bridge.cpp",
          r'gate\.Draw && !CaptureTopScreenQuestBButtonCopies\(mMemory, mTopScreenConfig,.*?'
          r'ApplyTopScreenHudScale\(output, mTopScreenConfig\);.*?'
          r'AppendTopScreenQuestBButtonCopiesPresentation\(.*?ApplyTopScreenGameplayCanvas\(output\);',
          "oot3d_top_screen_mod_profile_tests"),
    Guard("cópias do B: capturadas em torno de (248, 24) depois da transformação do HUD, quads nativos "
          "tirados da tela",
          "tools/oot3d/ui_topscreen/oot3d_top_screen_mod_profile_quest.cpp",
          r'400\.0F \+ \(248\.0F - 400\.0F\) \* scale - static_cast<float>\(config\.HudMarginX\);.*?'
          r'vertex\.X \+= 500\.0F - quadX;',
          "oot3d_top_screen_mod_profile_tests"),
    Guard("controles da tela de baixo (círculos, rupias, D-pad) ficavam na tela em cutscene (6f478bcc: "
          "Gameplay_InCsMode esconde o HUD)",
          "tools/oot3d/ui_topscreen/oot3d_top_screen_mod_profile_hud.cpp",
          r'if \(gate->Draw && player != 0U\) \{.*?ReadTopScreenGameplayInCutsceneMode\(.*?gate->Draw = !cutscene;',
          "oot3d_top_screen_mod_profile_tests"),
    # --- 04/11: mapa da dungeon (pausa, TopScreen) preso no andar em que abre ---
    # 0x00442F38 (PauseDungeonMap_HandleCursorInput) é o cursor de andares por
    # D-pad/analógico (Cima/Baixo mudam o andar via SetSelectedFloor); o toque é
    # 0x004435B0. O port do TopScreen fazia o 0x00442F38 retornar na hora.
    Guard("mapa da dungeon na pausa não trocava de andar com o analógico (TopScreen pulava 0x00442F38)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_candidate_dispatch.cpp",
          r'PauseDungeonMap_HandleCursorInput \(0x00442F38\) is not intercepted',
          forbid=r'kPauseDungeonMapCursorInput|0x00442F38U'),
    Guard("mapa da dungeon: 0x00442F38 não pode voltar às listas de blocos do TopScreen",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'kPauseLowerScreenBlock,\s+kPauseUiNativeUpdateCall,',
          forbid=r'kPauseDungeonMapCursorInput|0x00442F38'),
    # --- 04/11: "cannot replace native control config" ao salvar controle no menu de dev ---
    # O FS do Horizon não renomeia por cima de arquivo existente (EEXIST). Desde 08/11 a
    # troca é a de ship/config/FileReplace.h (backup + recuperação), testada no host.
    Guard("salvar controle no menu de dev falhava no Switch (rename por cima de oot3d_controls.json dá EEXIST)",
          "tools/oot3d/native_game_runtime/oot3d_native_control_config.cpp",
          r'Ship::RestoreInterruptedReplace\(path\);.*?#else\s+.*?Ship::ReplaceFileWithTemporary\(temporary, path\);',
          "oot3d_config_file_replace_tests (TestControlConfig)",
          forbid=r'std::filesystem::rename\('),
    Guard("warp de dev não salvava developer-tools.json no Switch (sobrava o .tmp)",
          "tools/oot3d/native_game_runtime/oot3d_dev_warp.cpp",
          r'Ship::WriteConfigFileAtomically\(mStorage,',
          forbid=r'std::filesystem::rename\(temporary, mStorage'),
    Guard("preferências dos savestates não salvavam no Switch (rename por cima dá EEXIST)",
          "tools/oot3d/native_game_runtime/oot3d_savestate_library.cpp",
          r'Ship::WriteConfigFileAtomically\(mPreferencesPath,',
          forbid=r'std::filesystem::rename\('),
    Guard("savestate não sobrescrevia o arquivo existente no Switch (EEXIST)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_savestate.cpp",
          r'#if defined\(__SWITCH__\).*?renameError == std::errc::file_exists.*?std::filesystem::remove\(destination'),
    # --- 26/10: menu de dev sem botões no deko3d ---
    Guard("menu de dev (L3+R3) abria no deko3d mas não recebia o controle (sem backend SDL do ImGui)",
          "runtime/three_ds_recomp/src/fast/Fast3dGui.cpp",
          r'void Fast3dGui::ImGuiWMNewFrame\(\) \{\s+if \(Deko3dRendererSelected\(\)\) \{.*?FeedDeko3dGamepad\(io\);.*?return;'),
    # --- 24/10: backend deko3d (branch deko3d, docs/DEKO3D_PROGRESSO.md) ---
    Guard("[decisão] deko3d só com config/renderer = deko3d; sem o arquivo o GL de sempre",
          "runtime/three_ds_recomp/src/fast/Fast3dWindow.cpp",
          r'if \(Deko3dRendererSelected\(\)\) \{\s+mRenderingApi = CreateDeko3dRenderingApi\(\);\s+\}\s+'
          r'if \(mRenderingApi == nullptr\) \{\s+mRenderingApi = new GfxRenderingAPIOGL\(\);',
          "oot3d_deko3d_backend_tests (TestRendererConfigSelection)"),
    Guard("[decisão] deko3d: sem janela SDL (o SDL do Switch põe uma superfície EGL na janela nativa do swapchain)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_sdl2.cpp",
          r'if \(Deko3dRendererSelected\(\)\) \{.*?mNoWindow = true;.*?return;'),
    Guard("deko3d: glFlush (config/gl_pacing_flush) sem contexto GL chamaria ponteiro nulo",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'if \(gFlushBeforePacing && !Fast::Deko3dRendererSelected\(\)\)\s+glFlush\(\);'),
    Guard("deko3d: contexto GL não é movido para a render thread (não existe)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'if \(openGlWorker && !Fast::Deko3dRendererSelected\(\)\) \{'),
    Guard("deko3d: ImGui sem backend SDL/OpenGL3 (ponteiros GL nulos, ImplSDL2 sem janela)",
          "runtime/three_ds_recomp/src/fast/Fast3dGui.cpp",
          r'void Fast3dGui::ImGuiRenderDrawData\(ImDrawData\* data\) \{\s+if \(Deko3dRendererSelected\(\)\) \{\s+return;'
          r'.*?void Fast3dGui::ImGuiWMNewFrame|void Fast3dGui::ImGuiWMNewFrame\(\) \{\s+if \(Deko3dRendererSelected\(\)\)'),
    Guard("deko3d: profiler GL (config/gpu_timing) chamaria glGenQueries nulo",
          "runtime/three_ds_recomp/src/fast/backends/gl_frame_profiler.cpp",
          r'if \(Deko3dRendererSelected\(\)\) return;\s+const auto config = ReadConfig\(\);'),
    Guard("deko3d: dkCmdBufClear volta à memória do quadro anterior: o slot alimenta o próprio pedaço",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'dkCmdBufClear\(mCmd\);\s+dkCmdBufAddMemory\(mCmd, mCommandMemory, mSlot \* kCommandSliceBytes'),
    Guard("[decisão] deko3d: draws levam o programa paramétrico (uber) e nada compila na thread de render",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_api.h",
          r'bool UsesAlwaysAvailablePrograms\(\) const override \{\s+return true;'),
    Guard("deko3d: estágio sem DKSH no pacote é lembrado (sem retraduzir a cada draw)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d.cpp",
          r'return cache\.Get\(identity, \[&\]\(\) -> const DkShader\* \{.*?TranslatePicaShaderToOpenGl43',
          "oot3d_deko3d_backend_tests (TestStageCacheResolvesOnce)"),
    Guard("deko3d: especializado ausente cai no uber antes de pular o draw",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d.cpp",
          r'if \(specialized == nullptr\) \{\s+uber = ResolvePicaStage\(Deko3d::ShaderStage::Fragment, draw\.UberFragmentShaderSource',
          "oot3d_deko3d_backend_tests (TestProgramPick)"),
    Guard("deko3d: textura liberada com o GPU ainda lendo (despejo só depois da espera do fence do slot)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d.cpp",
          r'void GfxRenderingAPIDeko3d::EnsureFrame\(\) \{\s+mDevice\.BeginFrame\(\);.*?mResources\.BeginFrame\(mResourcesFrame\);'),
    Guard("deko3d: textura que não decodifica não é decodificada de novo a cada draw",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_resources.cpp",
          r'did not decode".*?return rememberFallback\(\);'),
    Guard("deko3d: atributo de vértice ausente lê (0,0,0,1) do buffer constante, como array GL desligado",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_pica_plan.h",
          r'PicaAttributeKind Kind = PicaAttributeKind::Constant;.*?uint8_t Binding = kPicaConstantVertexBinding;',
          "oot3d_deko3d_backend_tests (TestVertexPlan)"),
    # --- 24/10: deko3d pacote 5 (alvos, estado, draw, transfer, scanout) ---
    Guard("deko3d: atributo constante (0,0,0,1) nunca era alocado (endereço inválido em todo atributo ausente)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_resources.cpp",
          r'mConstantGpu = dkMemBlockGetGpuAddr\(mConstant\);'),
    Guard("deko3d: projeção alargada como no GL (senão o frustum vira 16:9 e o alvo fica 5:3 esticado)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'GetName\(\)\) == "OpenGL" \|\|\s*std::string_view\(apiPointer->GetName\(\)\) == "deko3d"'),
    Guard("deko3d: display transfer com barreira antes (fragmentos na memória) e depois (cache de textura) do blit",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'dkCmdBufBarrier\(cmd, DkBarrier_Full, 0\);.*?dkCmdBufBlitImage.*?dkCmdBufBarrier\(cmd, DkBarrier_Full, DkInvalidateFlags_Image\);'),
    Guard("[decisão] deko3d: sentido de face invertido em relação ao GL (origem em cima, como o Vulkan); config/deko3d_cull_invert desfaz",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_pica_pipeline.h",
          r'plan\.FrontCcw = invertWinding \? glCcw : !glCcw;',
          "oot3d_deko3d_backend_tests (TestCullPlan)"),
    Guard("deko3d: operação lógica PICA tem outra ordem que a do deko3d (Set=4 no PICA, 15 no deko3d)",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_pica_pipeline.h",
          r'case L::Set: return 15U;',
          "oot3d_deko3d_backend_tests (TestPipelineEnums)"),
    Guard("deko3d: scanout inverte v (origem em cima) para a tela não sair de cabeça para baixo",
          "tools/oot3d/deko3d_scanout/scanout_vsh.glsl",
          r'pica_uv = vec2\(position\.x \* 0\.5 \+ 0\.5, 0\.5 - position\.y \* 0\.5\);'),
    Guard("boot-status ficava em host_frames=1/guest_frames=1 sem cache de geometria (deko3d): parecia guest travado",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'runFrameCount == 1U \|\| gSwitchPicaGeometryCacheObserved \|\|\s*runFrameCount % 600U == 0U'),
    # --- 08/11: travada de 30-100 ms na thread do jogo a cada 600 quadros (hitches.txt: presents
    # 600k-3, game_ms bem acima de guest_ms): o heartbeat do boot-status.txt reescrevia o arquivo no SD
    # dentro do quadro. Vai por uma thread de serviço (config/async_status_writes, 0 = a escrita aqui).
    Guard("heartbeat do boot-status: postado à thread de serviço, não escrito na thread do jogo (chave ligada)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'runFrameCount % 600U == 0U\) \{.*?if \(asyncStatusWrites\) \{\s+'
          r'PostSwitchBootStage\("runtime_running"\);\s+\} else \{\s+WriteSwitchBootStage\("runtime_running"\);',
          test="oot3d_native_status_file_tests (TestPostNeverWaits)"),
    Guard("boot-status: config/async_status_writes fica ligada quando o arquivo não existe",
          "tools/oot3d/native_game_runtime/oot3d_native_status_file.h",
          r'TRIAEVUM_SWITCH_SD_ROOT "/config/async_status_writes"\);\s+if \(!input\) return true;',
          test="oot3d_native_status_file_tests (TestSwitch)"),
    Guard("boot-status: toda escrita passa pelo escritor único, então um heartbeat na fila nunca "
          "sobrescreve uma etapa do boot nem completed/failed",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window.cpp",
          r'void WriteSwitchBootStage\(const char\* stage\) \{\s+'
          r'\(void\)Oot3dNativeGame::SwitchBootStatusFile\(\)\.WriteNow\(FormatSwitchBootStage\(stage\)\);',
          test="oot3d_native_status_file_tests (TestWriteNowWins)",
          forbid=r'std::ofstream stream\((?:"sdmc:/switch/oot3dre|TRIAEVUM_SWITCH_SD_ROOT ")/boot-status\.txt"'),
    Guard("boot-status: completed/failed passam pelo mesmo escritor do heartbeat",
          "tools/oot3d/native_game_runtime/oot3d_native_game.cpp",
          r'void WriteSwitchBootStatus\(.*?Oot3dNativeGame::SwitchBootStatusFile\(\)\.WriteNow\(text\);',
          forbid=r'std::ofstream stream\(kSwitchBootStatusPath'),
    Guard("escritor do boot-status: o texto só sai da fila com o lock do arquivo (um WriteNow posterior sempre vence)",
          "tools/oot3d/native_game_runtime/oot3d_native_status_file.h",
          r'std::lock_guard file\(mFileMutex\);\s+std::optional<std::string> text;\s+\{\s+'
          r'std::lock_guard again\(mMutex\);\s+text\.swap\(mPending\);',
          test="oot3d_native_status_file_tests (TestWriteNowWins)"),
    Guard("deko3d.txt não dizia de qual NRO vinha nem se o PICA chegava ao backend (log do p5 parecia o do p3)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'pica: first draw.*?pica: first %s.*?pica: first render-target clear.*?pica: first memory fill',
          "oot3d_deko3d_backend_tests (TestLogSchedule)"),
    Guard("deko3d p5/p5b: crash (Data Abort) no 1º draw — views do alvo apontavam para o DkImage da cópia local na pilha",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_targets.cpp",
          r'auto& stored = mTargets\.emplace\(key, target\)\.first->second;.*?'
          r'dkImageViewDefaults\(&stored\.ColorView, &stored\.Color\);\s+'
          r'dkImageViewDefaults\(&stored\.DepthView, &stored\.DepthStencil\);',
          forbid=r'dkImageViewDefaults\(&target\.(ColorView|DepthView)'),
    Guard("deko3d p5c: jogo fechava ao entrar no gameplay ('renderer does not support the native UI sampler contract')",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_ui.cpp",
          r'bool GfxRenderingAPIDeko3d::SetNativeSamplerParameters\(int sampler, const GfxNativeSamplerState& state\) \{'
          r'.*?found->second\.Sampler = UiSamplerKey\(state\);\s+\}\s+return true;',
          "oot3d_deko3d_backend_tests (TestUiPlan)"),
    Guard("deko3d: sem ImGui na janela não havia medidor de FPS (config/fps_counter) — cópia desenhada na thread de render",
          "runtime/three_ds_recomp/src/fast/Fast3dGui.cpp",
          r'if \(Deko3dRendererSelected\(\)\) \{.*?mRendererRouting\.Deferred\(\s*'
          r'\[copy = CloneImGuiDrawData\(data\)\] \{ Deko3dRenderImGuiDrawData\(copy\.get\(\)\); \}\);',
          forbid=r'ImGui is not drawn on deko3d yet'),
    Guard("deko3d p6: UI de cabeça para baixo e cena girada 180° (NDC -1 na última linha); céu sumia e a cena arrastava",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'ApplyDkViewport\(cmd, static_cast<float>\(viewport\.X\).*?'
          r'ApplyDkViewport\(cmd, static_cast<float>\(placement\.Viewport\.X\)',
          "oot3d_deko3d_backend_tests (TestUiPlan: ClipYSwizzleNegates)",
          forbid=r'const DkViewport \w+ = \{'),
    Guard("deko3d p6b: tela preta — viewport de altura negativa vira retângulo de recorte inválido no deko3d 0.5.0",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_api.h",
          r'void ApplyDkViewport\(.*?dkCmdBufSetViewports\(cmd, 0, &viewport, 1\);.*?DkSwizzle_NegativeY.*?'
          r'dkCmdBufSetViewportSwizzles\(cmd, 0, &swizzle, 1\);',
          forbid=r'FlipViewportRows|\{x, y \+ height'),
    Guard("deko3d p6f: GPU rejeitava a lista ao sair da casa do Link — shaders com 4 KiB de scratch, fila com 2 KiB",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'queueMaker\.perWarpScratchMemorySize = kPerWarpScratchBytes;',
          "oot3d_deko3d_backend_tests (TestDkshScratch)"),
    Guard("deko3d p6k: crash ao sair da casa do Link — BindVtxBuffers do deko3d escreve além do bloco de comandos",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'slot\.CommandUsed \+ want \+ kCommandGuardBytes <= kCommandSliceBytes\).*?'
          r'slot\.CommandUsed \+= want \+ kCommandGuardBytes;.*?size - kCommandGuardBytes\);.*?'
          r'slot\.CommandUsed = kCommandChunkBytes \+ kCommandGuardBytes;',
          "oot3d_deko3d_backend_tests (TestCommandGuard)"),
    Guard("deko3d p6f: shader com mais scratch que a fila é recusado, não derruba a GPU",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_shaders.cpp",
          r'DkshPerWarpScratchBytes\(dksh\);\s+if \(!scratch\.has_value\(\) \|\| \*scratch > kPerWarpScratchBytes\)'),
    Guard("deko3d p6m: GPU ms incluía a espera do acquire (14,5 ms × 8,5 do GL) — carimbos em volta do acquire",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'kTimestampSlotBytes \+ kTimestampBytes\);\s+\}\s+Submit\(\);.*?'
          r'dkQueueAcquireImage\(mQueue, mSwapchain\);.*?TimestampPipelineTop.*?2U \* kTimestampBytes\);'),
    Guard("deko3d p6m: governador e DRS sem tempo de GPU no deko3d (só CPU) — Deko3dTagFrame/TakeGpuFrame",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'Fast::Deko3dTagFrame\(kind, costCpuMs\);.*?timer\.Poll\(onGpuResult\);.*?Fast::Deko3dTakeGpuFrame\(frame\)'),
    Guard("deko3d p6m: DRS — imagem de exibição na escala da alocação, conteúdo na escala desenhada (sem realocar)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          # 08/12 (John 0604d730): a alocação inteira vai junto (Scale, ScaleY e a amostragem em X).
          r'PlanPicaTransfer\(transfer, key->Width, key->Height, source->Extent, source->Alloc\);',
          "oot3d_deko3d_backend_tests (DRS: content smaller than the allocation)"),
    Guard("deko3d p6p: present no fio próprio sem esperar o anterior → nwindow perde o slot atual (dequeue antes do queue)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'WaitPresent\(\);(?:(?!dkQueueAcquireImage|QueuePresent).){0,800}?'
          r'mWindowSlot = dkQueueAcquireImage\(mQueue, mSwapchain\);'),
    Guard("deko3d p6p: janela comprimida com present no fio próprio (só dkQueuePresentImage descomprime)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'if \(!mPresentThreaded\) \{\s+layoutMaker\.flags \|= DkImageFlags_HwCompression;'),
    Guard("p6w: IPC do sys-clk na thread do jogo travou 4,4 s — SwitchClockPerfSummary só lê o cache",
          "tools/oot3d/native_game_runtime/oot3d_switch_clocks.cpp",
          r'std::string SwitchClockPerfSummary\(\) \{(?:(?!serviceDispatch|ReadClocks\(\)).)*?return text \+'),
    Guard("p6x: std::thread::detach() lança 'Function not implemented' no Switch (crash no primeiro perf)",
          "tools/oot3d/native_game_runtime/oot3d_switch_clocks.cpp",
          r'\A(?:(?!\.detach\(\)).)*\Z'),
    Guard("p6x: std::thread::detach() lança no Switch — gravação de áudio de depuração",
          "runtime/three_ds_recomp/src/ship/audio/SDLAudioPlayer.cpp",
          r'\A(?:(?!\.detach\(\)).)*\Z'),
    Guard("deko3d p6w: mailbox — o render não pode reusar a imagem que espera cópia ou está sendo copiada",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'while \(image == mMailboxPending \|\| image == mMailboxCopying\)'),
    Guard("deko3d p6w: mailbox — dequeue e queue da janela só na thread de present (nwindow empresta 1 imagem por vez)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'void Device::MailboxLoop\(\).*?dkSwapchainAcquireImage\(mSwapchain, &slot, &dequeued\);'
          r'.*?dkQueueWaitFence\(mPresentQueue, &dequeued\);.*?dkQueueWaitFence\(mPresentQueue, &drawn\);'
          r'.*?dkQueuePresentImage\(mPresentQueue, mSwapchain, slot\);'),
    Guard("deko3d p6w: mailbox — a GPU do render espera a cópia anterior sair da imagem antes de desenhar",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'if \(wait\) \{\s+dkQueueWaitFence\(mQueue, &copied\);'),
    Guard("deko3d p6q: deko3d_swapchain_images fora de 2-4 estouraria os arrays de imagens da janela",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'count >= 2U && count <= kMaxSwapchainImages\)'),
    # --- 24/10: picos fora de carregamento (worktree picos-logica) ---
    Guard("[decisão] som/DSP noutro núcleo descartado: resolveria 3 de 95 picos de guest (tour20+22)",
          "docs/GUIA_PORT_3DS_SWITCH.md",
          r'resolveria \*\*3 de 95\*\* picos de guest — \*\*descartado\*\*'),
    Guard("spikes.txt acumula sessões: análise de picos só da última (tour20 tinha 428 linhas do tour19)",
          "tools/oot3d/spike_report.py",
          r'if line\.startswith\("session_start"\):\s+rows = \[\]',
          "test_perf_tools.py (picos: só a última sessão)"),
    Guard("[decisão] early_frame_slot é opt-in (arquivo; conteúdo 0 desliga)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r"earlyFrameSlot = value\.empty\(\) \|\| value\[0\] != '0';"),
    Guard("early_frame_slot: slot devolvido quando o pacer começa a esperar (anúncio do prazo)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'PublishPresentationDeadline\(slot\.Serial, deadline\);\s+slot\.Session->renderStream\.ReleaseFrameSlot\(\);',
          "oot3d_native_render_command_stream_tests (TestEarlyFrameSlotRelease), oot3d_frame_spike_tests"),
    Guard("[decisão] early_frame_slot sem relógio pelo prazo do pacer piora imagens/s (refresh 0/2 alternado)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'PublishedPresentationDeadline\(presentationFrameCount - 2U\)',
          "oot3d_native_cadence_governor_tests (TestEarlyFrameSlotAbsorbsLongSteps)"),
    Guard("[decisão] frames_in_flight=2 segue ignorado (heap corrompido em 21 s, tour3b)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'frames_in_flight ignorado.*?SetMaxFramesInFlight\(1U\);'),
    Guard("Pacer anuncia o prazo também atrasado/desligado (senão o slot só volta depois do swap)",
          "tools/oot3d/native_game_runtime/oot3d_native_presentation_pacer.cpp",
          r'if \(!mEnabled\) \{\s+announce\(std::chrono::steady_clock::now\(\)\);',
          "oot3d_frame_spike_tests (TestPacerAnnouncesDeadlineBeforeWait)"),
    Guard("[decisão] varredura do heap com gpu_timing = pico de 16-21 ms a cada 20 janelas (artefato, documentado)",
          "docs/GUIA_PORT_3DS_SWITCH.md",
          r'varredura do heap \(a cada 20 janelas\) custa 16-21 ms'),
    # --- 24/10: "piscada" de textura/objeto ao girar a câmera rápido (só com fps60) ---
    Guard("Piscada ao girar a câmera (fps60): quadro de passo (alpha 0) desenhava o conjunto de draws do quadro novo",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_visual_frame.cpp",
          r'if \(mImpl->Options\.ExactStep && alpha <= 0\.0F\) \{.*?return ViewOot3dPicaVisualFrame\(previous, output\);',
          test="oot3d_native_pica_visual_cull_tests"),
    Guard("Piscada ao girar a câmera (fps60): intermediário sem os draws que o jogo cortou / com os novos na câmera errada",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_visual_frame.cpp",
          r'ApplyVisualUnmatchedCarry\(previous, current, mImpl->Carry, alpha, output\);',
          test="oot3d_native_pica_visual_cull_tests"),
    Guard("Correção da piscada ligada por padrão (config/interp_exact_step e interp_carry_unmatched = 0 desligam)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'transitionOptions\.ExactStep = true;\s*transitionOptions\.CarryUnmatched = true;.*?preparedVisualTransition\.SetOptions'),
    Guard("[decisão] piscada não é o DRS: o fill de profundidade limpa o anexo inteiro (sem scissor) e a escala só muda 1x por FrameSerial",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl_pica.cpp",
          r'glBindFramebuffer\(GL_FRAMEBUFFER, target\.Framebuffer\);\s*glDisable\(GL_SCISSOR_TEST\);\s*GLbitfield mask = 0U;'),
    Guard("[decisão] piscada não é o cache de texturas: chave por conteúdo (hash), entrada descartada é decodificada de novo dos bytes do plano",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl_pica.cpp",
          r'struct PicaGlTextureKey \{\s*uint64_t ContentHash = 0U;'),
    Guard("[decisão] piscada não é o hold: intermediário descartado reapresenta o último quadro apresentado inteiro",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'if \(present\) \{\s*capturedTemporalSample = temporalSample;\s*lastPresentedVisual\.emplace\(sample\.TopTransfer, renderTargetNamespace\);'),
    # --- 23/10: decisões medidas no console (não refazer) e bugs de análise ---
    Guard("[decisão] pacer_vsync só com o arquivo config/pacer_vsync (tour22: refresh perdido 3,7→4,1, interp 75→69)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'pacerVsyncConfigured = pacerVsyncFile\.good\(\);'),
    Guard("[decisão] ETC2 desligado sem config/gl_etc2=1 (nvc0/Mesa 20.1 sem ETC2 no GM20B: decodifica na CPU)",
          "runtime/three_ds_recomp/include/fast/oot3d/pica_etc1_transcode.h",
          r'config/gl_etc2.*?return false;\s*\}\s*return !text\.empty\(\) && text\[0\] == \'1\';'),
    Guard("[decisão] governador conta a espera do acquire (pgo5j sem ela: 58,52 fps, otimista demais)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'bool gCountRenderWait = true;'),
    Guard("[decisão] junção de draws do aurora/Dusklight descartada (~1% dos draws juntáveis; a medição inflava o render 3-4 ms)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl_pica.cpp",
          r'kGlCompressedRgb8Etc2', forbid=r'step_mergeable|merge_stats'),
    Guard("[decisão] registro da junção de draws descartada no guia",
          "docs/GUIA_PORT_3DS_SWITCH.md",
          r'Junção de draws \(técnica do aurora/Dusklight\): \*\*medida e descartada'),
    Guard("DRS decidia e nunca aplicava (pgo5n, drs_applied=0): aplica também no primeiro draw do quadro",
          "runtime/three_ds_recomp/include/fast/backends/gl_pica_dynamic_scale.h",
          r'drs_applied stayed 0.*?first draw'),
    Guard("Evento de vsync falha com 0x1272 (vi desc 9): relógio cai na reserva do acquire",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'!vsyncStarted && vsyncClock\.StartAcquireFallback\(\)', test="oot3d_frame_spike_tests"),
    Guard("perf.txt acumula execuções: relatório por área usa só a última sessão",
          "tools/oot3d/lab_tour_report.py",
          r'if h < prev: wins = \[\]'),
    Guard("lab_tour_report quebrava com acks sem quadro",
          "tools/oot3d/lab_tour_report.py",
          r'if "frame" in a'),
    Guard("Médias de perf.txt misturando sessões (tour22 contado com o tour21: 48 em vez de 4,1)",
          "tools/oot3d/perf_window_summary.py",
          r'if previous is not None and frames < previous:\s*windows = \[\]',
          test="tests/switch/test_perf_tools.py"),
    Guard("Perfil de picos saturado lido como perfil de picos (tour21: 97% dos quadros acima de 14 ms)",
          "tools/oot3d/perf_window_summary.py",
          r'def guest_spike_saturation', test="tests/switch/test_perf_tools.py"),
    Guard("[decisão] perfil de picos do guest só com config/guest_spike_ms (deixa o jogo lento)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'config/guest_spike_ms; desligado por padrão'),
    Guard("[decisão] efeitos de áudio 0x4A0338/0x4A022C já são nativos (não reescrever de novo)",
          "tools/oot3d/native_game_runtime/oot3d_native_guest_overrides.cpp",
          r'\{0x004A0338U, "AudioEffect_ProcessStereoReverb"\}'),
    Guard("Tempo por thread guest só com gpu_timing/thread_timing (mediu o som: ~1,2 ms/quadro, tour23)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'SetThreadTimingEnabled\(\s*std::ifstream\(TRIAEVUM_SWITCH_SD_ROOT "/config/gpu_timing"\)'),
    Guard("config/audio_deferred \"0\" sem quebra de linha era lido como ligado (good() falso no EOF)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'const bool present = audioDeferredFile\.good\(\);.*?deferDspAudio = !present',
          forbid=r'deferDspAudio = !audioDeferredFile\.good\(\)'),
    Guard("Áudio adiado: quadros DSP pendentes entregues no fim do RunFrame (nada fica para trás)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'frameCount \+= advanceGuest \? 1U : 0U;\s*\}\s*if \(deferredDspAudioFrames != 0U\)'),
    Guard("Áudio adiado depois da apresentação atrasava o quadro seguinte (tour24): vai na espera do render",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'deferredDspAudioFrames != 0U && renderStream\.FrameSlotsFull\(\)',
          test="oot3d_native_render_command_stream_tests"),
    Guard("Crash na abertura com config/gpu_timing (pgo5e): cntvct_el0 dá Data Abort no EL0 do Horizon",
          "runtime/three_ds_recomp/include/fast/backends/gl_pica_draw_phases.h",
          r'mrs %0, cntpct_el0',
          forbid=r'mrs %0, cntvct_el0'),
    Guard("Código gerado com -ffast-math diverge da emulação VFP exata",
          "CMake/oot3d/native_runtime.cmake",
          r'NintendoSwitch.*?oot3d_native_whole_aot PRIVATE\s+-fno-fast-math -ffp-contract=off'),
    Guard("std::thread::detach() lança no Horizon (pthread_detach = ENOSYS)",
          "tools/oot3d/native_demo_host/oot3d_demo_host_context.cpp",
          r'pthread_detach, so\s+// std::thread::detach\(\) always throws'),
    Guard("Polígono gigante na mira em 1ª pessoa (GL_DEPTH_CLAMP nos draws PICA)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl_pica_state_cache.h",
          r'Before a PICA draw: true means glDisable\(GL_DEPTH_CLAMP\)',
          "gfx_opengl_pica_near_clip_tests (EGL)"),
    Guard("HUD sumia: VAO do PICA vazava para a UI legada (divisor dos atributos)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl_pica.cpp",
          r'glVertexAttribDivisor\('),
    Guard("Game Over sem o prompt de continuar (dispatch 0x00300544 duplicado)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_candidate_dispatch.cpp",
          r'TopScreenRendererVisibilityCallDefersToGameOverDraw\(',
          "config/debug_force_game_over no console"),
    Guard("Congelamento: mallinfo() segura o lock do malloc e varre heap corrompido",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'__malloc_current_mallinfo.*?config/heap_stats',
          "oot3d_hang_watchdog_tests"),
    Guard("Config.cpp 'unable to atomically save' (rename sobre arquivo existente)",
          "runtime/three_ds_recomp/src/ship/config/ConfigPersistence.cpp",
          r'#else\s+.*?ReplaceFileWithTemporary\(temporary, target\);',
          "config_atomic_save_tests, oot3d_config_file_replace_tests (TestShipConfigWriter)",
          forbid=r'std::filesystem::rename\('),
    Guard("Pacing adaptive travava em 30 FPS (padrão precisa ser legacy)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'config/fps60_mode: legacy \(default\)',
          "oot3d_native_cadence_governor_tests"),
    Guard("Log rotacionado ao abrir (upstream #72) estragou leitura do .o3tu no SD",
          "runtime/three_ds_recomp/src/ship/Context.cpp",
          r'__SWITCH__.*?kRotateOnOpen = false',
          "tests/switch/eden_smoke.sh (status=failed + md5 do SD)"),
    Guard("Contador de FPS (e todo ImGui) invisível no Switch: ImGui sem contexto GL na thread do jogo",
          "runtime/three_ds_recomp/src/fast/Fast3dGui.cpp",
          r'OpenGlContextCurrent\(\)\) \{\s+(?:FlushDeferredWindowClear\(\);\s+)?ImGui_ImplOpenGL3_RenderDrawData\(data\);\s+\} else if \(mRendererRouting\.Deferred',
          "Eden com config/fps_counter (ver o canto superior esquerdo)"),
    Guard("Engasgos ao entrar em área nova: texturas decodificadas na render thread",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl_pica.cpp",
          r'SharedPicaPredecodeCache\(\)\.Take\(',
          "oot3d_pica_texture_predecode_tests + logs/hitches.txt (cause=texturas)"),
    Guard("Pré-decodificação de texturas desligada no worker de planos",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'picaPlanBuilder\.SetPredecodeTextures\(predecodeTextures\)',
          "oot3d_pica_texture_predecode_tests"),
    Guard("Menu de debug (L3+R3) inacessível no Switch: janela de ajustes só existe no Vulkan",
          "runtime/three_ds_recomp/src/fast/Fast3dGui.cpp",
          r'__SWITCH__.*?AddGuiWindow\(std::make_shared<Oot3dDebugMenuWindow>\(\)\)',
          "oot3d_debug_menu_tests"),
    Guard("L3+R3 não abria o menu no Switch: atalho estava só no module_host (fora do .nro)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_input.cpp",
          r'__SWITCH__.*?pollingState\.DebugMenuCombo\.Update\(debugCombo\)\) Fast::Oot3d::ToggleDebugMenu\(\);\s+\}\s+if \(Fast::Oot3d::DebugMenuOpen\(\)\) \{\s+hostGuiVisible = true;',
          "Eden: F+G (L3+R3) abre o menu de debug"),
    Guard("Jogo recebia os botões com o menu de debug aberto",
          "tools/oot3d/native_game_runtime/triaevum_oot3d_input_backend.cpp",
          r'if \(Fast::Oot3d::DebugMenuOpen\(\)\) \{\s+const auto sequence = mState\.sampleSequence;\s+mState = \{\};',
          "oot3d_debug_menu_tests"),
    Guard("Atalhos de teclado (F5/F8, F11, F2, teclas do jogo) ativos no Switch: console é só controle",
          "runtime/three_ds_recomp/src/fast/Fast3dWindow.cpp",
          r'IsKeyDown\(int32_t scancode\) const \{\s+#if defined\(__SWITCH__\)\s+\(void\)scancode;\s+return false;'
          r'.*?KeyUp\(int32_t scancode\) \{\s+#if defined\(__SWITCH__\).*?return true;'
          r'.*?KeyDown\(int32_t scancode\) \{\s+#if defined\(__SWITCH__\).*?return true;',
          "Eden: F5/F8 não fazem nada; menu L3+R3 continua abrindo"),
    Guard("Menu de debug do Switch mostrava atalhos de PC (F5/F8, F6, F2, teclado/mouse)",
          "tools/oot3d/native_game_runtime/oot3d_savestate_panel.cpp",
          r'TRIAEVUM_KEY_HINT\("Save state", "Save state \(F5\)"\)',
          "grep de F[0-9] nas abas: só dentro de TRIAEVUM_KEY_HINT ou #else de __SWITCH__"),
    Guard("Ring de vértices sem UNSYNCHRONIZED: nouveau (Mesa 20.1) cria staging a cada map (nfsu2-sw PERF_NOTES)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl_pica.cpp",
          r'WritePicaGlStream.*?glMapBufferRange\(.*?GL_MAP_UNSYNCHRONIZED_BIT',
          "nouveau_buffer_transfer_map: GART + UNSYNCHRONIZED devolve o map direto"),
    Guard("tour14: carimbo GPU 'antes do acquire' emitido depois do glFlush (buraco descontado ~0)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl.cpp",
          r'void GfxRenderingAPIOGL::FlushDeferredWindowClear\(\).*?gWindowAcquireHook\(false\);.*?glFlush\(\);.*?ClearFramebufferNow',
          "oot3d_native_gpu_frame_timer_tests"),
    Guard("tour14: espera do acquire contada como custo da render thread (intermediários descartados)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'NativeRenderThreadBusyMs\(cpuMs, waitMs\).*?timer\.EndFrame\(kind, costCpuMs\)',
          "oot3d_native_cadence_governor_tests (TestRenderWaitIsNotCost)"),
    Guard("tour15: par medido de 29-33 ms mantido (margem 0) e a área perdeu 3-5 FPS (custo sem a espera)",
          "tools/oot3d/native_game_runtime/oot3d_native_interpolation_pacing.h",
          r'kExcludedWaitMarginMs = 5\.0',
          "oot3d_native_cadence_governor_tests (TestMarginKeepsTheRefresh)"),
    Guard("tour16 (pgo5k): padrões do pacing voltam aos do pgo5i (espera contada, margem 0, sem glFlush antes do pacer)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'bool gCountRenderWait = true;.*?bool gFlushBeforePacing = false;'
          r'.*?!std::ifstream\(TRIAEVUM_SWITCH_SD_ROOT "/config/interp_cpu_exclude_wait"\)'
          r'.*?std::ifstream\(TRIAEVUM_SWITCH_SD_ROOT "/config/gl_pacing_flush"\)\.good\(\)',
          "oot3d_native_interpolation_pacing_tests (margem padrão 0)"),
    Guard("tour16 (pgo5k): carimbo do acquire na ordem do pgo5i salvo config/gl_acquire_stamp_before_flush",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl.cpp",
          r'bool gAcquireStampBeforeFlush = false;.*?if \(!gAcquireStampBeforeFlush && gWindowAcquireHook != nullptr\)'),
    Guard("ETC2 no GM20B passa pelo fallback do st/mesa (malloc por mip + decodificação na render thread): desligado por padrão",
          "runtime/three_ds_recomp/include/fast/oot3d/pica_etc1_transcode.h",
          r'if \(!file \|\| !std::getline\(file, text\)\) \{\s+return false;\s+\}\s+return !text\.empty\(\) && text\[0\] == \'1\';',
          "nvc0_screen_is_format_supported: ETC/ASTC só na classe 0xA297 (GK20A)"),
    Guard("tour16: Data Abort em st_FreeTextureImageBuffer sob TrimPicaGlResidency (heap corrompido)",
          "runtime/three_ds_recomp/tests/gfx_opengl_pica_residency_tests.cpp",
          r'TEST\(PicaGlResidency, ReleasesEachNameOnceAndNeverAPinnedOne\)',
          "gfx_opengl_pica_residency_tests (ASan)"),
    Guard("tour19 (pgo5n): DRS desceu até 2,25 mas drs_applied=0 (o alvo da cena nunca recebe clear de cor)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_opengl_pica.cpp",
          r'if \(ApplyPicaGlTargetScaleAtDraw\(target, targetKey\)\)',
          "oot3d_native_dynamic_resolution_tests (TestBackendAppliesAtFirstDraw)"),
    Guard("tour19 (pgo5n): FrameSerial avança a cada passo (sem ele a escala nunca muda no primeiro draw)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'\+\+Fast::PicaGlDynamicScale::gState\.FrameSerial;'),
    Guard("tour19 (pgo5n): DRS cego à GPU oculta (par 26 ms < 28,3 com o governador descartando)",
          "tools/oot3d/native_game_runtime/oot3d_native_dynamic_resolution.h",
          r'double HiddenGpuMs = 3\.0;.*?pairMs \+= std::max\(0\.0, mConfig\.HiddenGpuMs\);',
          "oot3d_native_dynamic_resolution_tests (TestTour19WaterTempleHiddenGpu)"),
    Guard("tour19 (pgo5n): relógio de vsync falhou (vsync_rc=0x1272) e o pacer_vsync ficou sem fonte",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'if \(!vsyncStarted && vsyncClock\.StartAcquireFallback\(\)\)',
          "oot3d_frame_spike_tests (TestAcquireFallbackFindsVsync)"),
    Guard("tour19 (pgo5n): o acquire que bloqueou alimenta o relógio reserva",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'clock->ObserveAcquire\(nowNs, waitMs\);'),
    Guard("SELECT parou de abrir Salvar/Sair (upstream #80)",
          "tools/oot3d/native_game_runtime/oot3d_top_screen_pause_transaction.cpp",
          r'.',
          "oot3d_top_screen_pause_transaction_tests"),
    # --- 26/10: picos de 14-18 ms a cada 1800 quadros (log do deko3d no render thread) ---
    Guard("deko3d: Log() gravava logs/deko3d.txt (fopen/fclose no SD) no render thread a cada 1800 quadros",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp",
          r'void Log\(const char\* format, \.\.\.\) \{.*?gLogQueue\.emplace_back\(line\);',
          "oot3d_frame_spike_tests (TestDeko3dPresentFieldsAtTheEnd)",
          forbid=r'void Log\(const char\* format, \.\.\.\) \{\s+std::lock_guard lock\(gLogMutex\);\s+FILE\*'),
    # --- 26/10: heap corrompido (tours 16-20: chunk 0x50 com bk trocado = uso após free) ---
    Guard("heap corrompido: alocador com páginas de guarda precisa embrulhar todo o malloc do newlib",
          "CMake/oot3d/game.cmake",
          r'oot3d_switch_guard_alloc\.cpp.*?-Wl,--wrap=_malloc_r -Wl,--wrap=_memalign_r -Wl,--wrap=_free_r '
          r'-Wl,--wrap=_realloc_r\s+-Wl,--wrap=_calloc_r -Wl,--wrap=_malloc_usable_size_r',
          "oot3d_switch_guard_alloc_tests"),
    Guard("guard_alloc: calloc/realloc reais leem o cabeçalho do chunk; com bloco de guarda seria lixo",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'tBypass = true;\s+void\* const pointer = __real__calloc_r.*?'
          r'tBypass = true;\s+void\* const moved = __real__realloc_r'),
    Guard("guard_alloc: TLS só depois de ligado (a libnx chama o malloc antes de tudo)",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'if \(gEnabled\.load\(std::memory_order_relaxed\) && InRange\(gConfig, size\) && !tBypass\)'),
    Guard("guard_alloc: malloc() do devkitA64 manda n >= 32 para _memalign_r(32, n); sem ele nada ganha guarda",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'void\* __wrap__memalign_r\(struct _reent\* reent, size_t alignment, size_t size\) \{\s+'
          r'(?:if \(void\* placed = Oot3dNativeGame::GuestWindow::TakePlacement\(size\)\) return placed;\s+)?'
          r'if \(gEnabled\.load\(std::memory_order_relaxed\) && alignment <= kAlignment',
          "oot3d_switch_guard_alloc_tests (TestLayout)"),
    Guard("guard_alloc: página de folga depois do objeto (cabeçalho do chunk seguinte do newlib)",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.h",
          r'kBlockPages = 2U;'),
    Guard("guard_alloc: guarda desde o boot = boot sem memória ('Not enough space'); só liga na sessão",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window.cpp",
          r'Oot3dNativeGame::GuardAlloc::Arm\(\);\s+// Hang watchdog'),
    Guard("guard_alloc modo página: 32768 páginas fechadas esgotaram o kernel (áudio SDL/FS falharam no 1º quadro)",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'if \(parsed\.GuardMode == Mode::Page && parsed\.QuarantineBlocks > kMaxPageQuarantine\)',
          "oot3d_switch_guard_alloc_tests (TestParse)"),
    Guard("guard_alloc canário: free lia ptr-256 direto e caiu em página não mapeada (p6t, exceção no __wrap__free_r)",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'reinterpret_cast<const uint64_t\*>\(address\)\[-1\] != kCanaryTailMagic\) return nullptr;\s+'
          r'auto\* header = reinterpret_cast<CanaryHeader\*>\(address - sizeof\(CanaryHeader\)\);'),
    Guard("guard_alloc canário: encher o objeto com 0xFD no free travou o console (leitura após free); só cópia",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'std::memcpy\(header->Snapshot, header \+ 1, header->Block\.Size\);',
          "oot3d_switch_guard_alloc_tests (TestCanary)", forbid=r'kCanaryFill'),
    Guard("guard_alloc: teto de blocos vivos (sem ele o heap acaba)",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'if \(gLive\.load\(std::memory_order_relaxed\) >= gConfig\.MaxLive\) \{'),
    Guard("handler de exceção grava logs/hang.txt sem alocar e devolve (crash report do Atmosphère continua)",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'void __libnx_exception_handler\(ThreadExceptionDump\* context\) \{\s+HandleException\(context\);\s+\}'),
    Guard("deko3d.pack previsto dos CMB (~7,5 MiB) lido byte a byte atrasava o boot",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_shaders.cpp",
          # Desde 24/11 o pack fica no SD (só o índice na RAM): o índice e cada DKSH em um fread só.
          r'std::fread\(table\.data\(\) \+ 16, 1U, table\.size\(\) - 16U, file\).*?'
          r'std::fread\(mBlob\.data\(\), 1U, mBlob\.size\(\), mPackFile\)',
          forbid=r'std::istreambuf_iterator'),
    # --- 24/11: pack completo do MM3D (41 902 shaders, ~210 MB) não cabia na RAM com o jogo (proc_used ~3185 MB) ---
    Guard("deko3d.pack: só o índice na memória, cada DKSH lido do SD no primeiro uso",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_shaders.cpp",
          r'mPack\.ParseTable\(table, fileSize, &error\).*?const auto entry = mPack\.Entry\(key\);',
          "oot3d_deko3d_backend_tests (TestShaderPackTable)", forbid=r'mPack\.Parse\(std::move\(bytes\)'),
    Guard("uber (paramétrico) de 91-154 KiB: loop do TEV desenrolado pelo uam",
          "runtime/three_ds_recomp/src/fast/renderer3ds/pica_tev_program.cpp",
          r'int stage_count = program\.control\.z == 0u \? 6 : int\(program\.control\.z\);\s+'
          r'for \(int stage = 0; stage < stage_count; \+\+stage\)',
          "pica_tev_gpu_tests (estágios PREVIOUS no fim)", forbid=r'for \(int stage = 0; stage < 6; \+\+stage\)'),
    Guard("uber embutia o avaliador de proctex mesmo com a unidade desligada",
          "tools/oot3d/native_pica_frontend/oot3d_native_pica_fragment_shader_gen.cpp",
          r'if \(procTexEnabled\)\s+source << Fast::Renderer3ds::PicaProcTexCode'),
    # --- 05/11: outro título (Super Mario 3D Land) no mesmo runtime ---
    # Os núcleos manuais (PicaCommandWriter 0x00307BD8, memcpy 0x00371738...) e o
    # desbloqueio do Master Quest estão presos a endereços/arquivos do OoT3D; num
    # outro code.bin corromperiam o processo. O perfil vem do program id.
    Guard("perfil genérico de título religou núcleos manuais/MQ do OoT3D (corromperia outro code.bin)",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'GenericTitleProfile.*?ManualCompiledFunctions = false;.*?GuestOverrides = false;'
          r'.*?MasterQuestUnlock = false;',
          "oot3d_native_a32_ctr_host_tests"),
    Guard("manifesto sem title_id (OoT3D antigo) deixou de escolher o perfil do OoT3D",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'if \(!titleId\.has_value\(\) \|\| IsOot3dTitleId\(\*titleId\)\)\s*\{\s+return Oot3dTitleProfile'),
    Guard("Zelda mudou: timeouts do kernel / serviços stub ligados por padrão no host",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host.h",
          r'bool StubUnknownServices = false;.*?bool KernelWaitTimeouts = false;.*?bool MasterQuestUnlock = true;',
          "oot3d_native_a32_ctr_host_tests (TestOot3dProfileWaitsStayInfinite)"),
    Guard("desbloqueio do Master Quest mexia no system.dat de outro título",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'const bool masterQuestUnlock = mConfig\.MasterQuestUnlock && !romfs &&'),
    Guard("boot de outro título parava em CreateMutex/CreateSemaphore/CreateTimer sem HLE",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host.cpp",
          r'case 0x13:\s+case 0x15:\s+case 0x16:\s+case 0x1A:\s+case 0x1B:\s+case 0x1C:\s+case 0x1D:'
          r'\s+return HandleKernelSyncObjectSvc',
          "oot3d_native_a32_ctr_host_tests (TestGuestKernelTimers)"),
    Guard("timers do kernel não entravam no relógio do host (SetTimer nunca disparava)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host.cpp",
          r'WakeSleepWaiters\(\);\s+// Ambos.*?FireKernelTimers\(\);\s+ExpireSynchronizationTimeouts\(\);'),
    # --- 05/11: fronteira de quadro genérica (commit de framebuffer no GSP) ---
    # O executável achava o fim do quadro só pelos PCs do OoT3D (GameState_Update
    # 0x00417014 + limitador 0x003FD27C/3A8/3B8). Outro título usa o provedor GSP;
    # o Zelda tem de continuar nos PCs, sem provedor no host (byte a byte igual).
    Guard("perfil OoT3D deixou de usar a fronteira de quadro pelos PCs do code.bin",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'CtrFrameBoundarySource FrameBoundary =\s+CtrFrameBoundarySource::Oot3dGuestPcs;'
          r'.*?GenericTitleProfile.*?profile\.FrameBoundary = CtrFrameBoundarySource::GspPresent;',
          "oot3d_native_a32_ctr_host_tests (TestFrameBoundaryProviderSelection)"),
    Guard("ganchos da fronteira do OoT3D mudaram (GameState_Update + limitador)",
          "tools/oot3d/native_game_runtime/ctr_frame_boundary.h",
          r'kOot3dFrameBoundaryGameStateUpdatePc = 0x00417014U;\s+'
          r'inline constexpr uint32_t kOot3dFrameBoundaryPacingBeginPc = 0x003FD27CU;\s+'
          r'inline constexpr uint32_t kOot3dFrameBoundaryPacingDecisionPc = 0x003FD3A8U;\s+'
          r'inline constexpr uint32_t kOot3dFrameBoundaryPacingCommitPc = 0x003FD3B8U;'
          r'.*?if \(pc != kOot3dFrameBoundaryGameStateUpdatePc\) \{\s+return false;',
          "oot3d_native_a32_ctr_host_tests (TestOot3dFrameBoundaryMatchesGsp)"),
    Guard("Zelda passou a entregar commits/VBlanks a um provedor de fronteira no host",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'if \(frameBoundaryProvider->Source\(\) ==\s+'
          r'Oot3dNativeGame::CtrFrameBoundarySource::GspPresent\) \{\s+'
          r'hostConfig\.FrameBoundary = frameBoundaryProvider\.get\(\);'),
    Guard("host passou a ter provedor de fronteira por padrão (Zelda mudaria)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host.h",
          r'FrameBoundaryProvider\* FrameBoundary = nullptr;',
          "oot3d_native_a32_ctr_host_tests (TestHostReportsGspFrameBoundaries)"),
    Guard("os ganchos do limitador do OoT3D sumiram da janela (fronteira por PCs)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'const auto frameBoundaryHooks = frameBoundaryProvider->GuestHookPcs\(\);\s+'
          r'blockEntryHooks\.insert\(blockEntryHooks\.end\(\), frameBoundaryHooks\.begin\(\),'),
    Guard("ctr_title_boot_probe ligava núcleos manuais do OoT3D sem olhar o perfil",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_boot_probe.cpp",
          r'dispatch != nullptr && dispatch->ManualCompiledFunctions, true, 0U\);'),
    # 23/11: título que não é o OoT3D (MM3D) só tinha o inglês; a tradução
    # PT-BR do MM3D vai no espanhol (eus.gmsg), então o idioma do sistema tem
    # de poder ser o espanhol (CFG 5) pelo game_language.json.
    Guard("título que não é o OoT3D ficava preso no idioma inglês (o PT-BR do MM3D vai no espanhol)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r': Oot3dNativeGame::CtrSystemLanguages\(\)\);\s*hostConfig\.SystemLanguage = languageSettings->SystemId\(\);',
          test="janela headless do MM3D com game_language.json selected=es"),
    Guard("lista de idiomas CFG sem o espanhol (5) ou sem o inglês (1) como padrão",
          "tools/oot3d/native_game_runtime/oot3d_game_language.cpp",
          r'std::vector<GameLanguage> CtrSystemLanguages\(\) \{\s*return \{\{"en", "English", 1U\}.*?\{"es", "Espanol", 5U\}',
          test="janela headless do MM3D com game_language.json selected=es"),
    # 23/11 (034405bd do upstream, muda o OoT3D de propósito): a saída de uma
    # thread do guest com as outras só esperando fechava o jogo (fim de uma
    # visão da Pedra Sheikah, thread do decodificador de vídeo).
    Guard("ExitThread de uma thread encerrava o processo com as outras esperando (OoT3D fechava na Pedra Sheikah)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_process.cpp",
          r'ResolveStoppedThreadRunKind\(\s*result\.Kind, AllThreadsTerminated\(\)\);.*?'
          r'ResolveStoppedThreadRunKind\(\s*result\.Kind, AllThreadsTerminated\(\)\);',
          test="oot3d_native_a32_process_tests (TestThreadExitWhileOthersWait)"),
    # 23/11: o teclado do sistema e o seletor de Mii têm dois ids cada
    # (0x201/0x401 e 0x202/0x402, como no Azahar); o MM3D usa 0x401 para nomear
    # o arquivo novo, o OoT3D o 0x401 também.
    Guard("applet de teclado/Mii reconhecia só um dos dois ids (0x201/0x401, 0x202/0x402)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_applet.cpp",
          r'kAptSoftwareKeyboard1 = 0x201U;.*?kAptMiiSelectorEd1 = 0x202U;.*?'
          r'kAptSoftwareKeyboard2 = 0x401U;.*?kAptMiiSelectorEd2 = 0x402U;.*?'
          r'appletId == kAptMiiSelectorEd1 \|\| appletId == kAptMiiSelectorEd2.*?'
          r'appletId == kAptSoftwareKeyboard1 \|\| appletId == kAptSoftwareKeyboard2',
          test="oot3d_native_a32_ctr_host_tests (TestSoftwareKeyboardApplet)"),
    # 23/11: o MM3D esperava para sempre o evento do giroscópio do hid:USER
    # (WaitSynchronization1 sem prazo): a janela avança o HID a cada quadro,
    # o boot probe não, e o boot parava em 0 quadros com 600 VBlanks.
    Guard("ctr_title_boot_probe não avançava o HID (MM3D parado no evento do giroscópio)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_boot_probe.cpp",
          r'hostServices\.AdvanceHidToCurrentTick\(\s*process\.Memory\(\),.*?'
          r'hostServices\.SignalVBlank\(process\.Memory\(\)\)'),
    # --- 05/11: Super Mario 3D Land no executável com janela (Linux, Vulkan) ---
    # A janela ligava sempre os ganchos por PC do OoT3D (projeção, PlayState,
    # composição PICA, UI, TopScreen), typed gameplay, mass/true AOT e núcleos
    # manuais; o perfil genérico desliga tudo. O OoT3D tem de continuar igual.
    Guard("perfil OoT3D perdeu os ganchos da janela/TopScreen (Zelda mudaria)",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'bool Oot3dGuestHooks = true;.*?bool TopScreenUi = true;'
          r'.*?GenericTitleProfile.*?profile\.Oot3dGuestHooks = false;\s+profile\.TopScreenUi = false;',
          "oot3d_native_a32_ctr_host_tests (TestWindowProfileGatesOot3dHooks)"),
    Guard("janela de outro título manteve os ganchos por PC do OoT3D",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'genericTitle = !titleProfile\.Oot3dGuestHooks;.*?'
          r'if \(genericTitle\) \{\s+// Só os ganchos da fronteira de quadro.*?'
          r'blockEntryHooks\.assign\(frameBoundaryHooks\.begin\(\), frameBoundaryHooks\.end\(\)\);',
          "oot3d_native_a32_ctr_host_tests (TestWindowProfileGatesOot3dHooks)"),
    Guard("typed gameplay do OoT3D ligado na janela de outro título",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'enableCompiledFunctions && !launch\.DisableTypedGameplay && !genericTitle,'),
    Guard("Mario preso no boot da janela: lista de ganchos vazia avisava em todo bloco (1 VBlank em 60 s)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'genericTitleWithoutHooks = genericTitle && blockEntryHooks\.empty\(\).*?'
          r'nativeCandidateDispatch\.BlockEntry = nullptr;.*?'
          r'else if \(genericTitleWithoutHooks\) \{\s+process\.SetBlockEntryCallback\(nullptr, nullptr'),
    Guard("janela de outro título caía na detecção de idiomas do OoT3D na RomFS",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'titleProfile\.Kind == Oot3dNativeGame::CtrTitleKind::Oot3d\s+\? Oot3dNativeGame::DetectGameLanguages'),
    Guard("Mario parava em MissingBlock 0x003A0D38 (__aeabi_f2ulz do RVCT fora do whole-AOT)",
          "tools/oot3d/native_game_runtime/ctr_library_natives.h",
          r'kRvctAeabiF2ulzWords\{\s+0xE1B02BC0U,.*?if \(exponent > 0xBEU\) \{\s+return ~uint64_t\{0\};',
          "oot3d_native_a32_ctr_host_tests (TestRvctLibraryNatives)"),
    Guard("MK7 parava em MissingBlock 0x005E9F38 (__aeabi_f2lz do RVCT; -2^63 exato não satura)",
          "tools/oot3d/native_game_runtime/ctr_library_natives.h",
          r'\{CtrLibraryNative::AeabiF2lz, "__aeabi_f2lz", kRvctAeabiF2lzWords\}.*?'
          r'if \(negative \? bits > 0xDF000000U : exponent >= 0xBEU\)',
          "oot3d_native_a32_ctr_host_tests (TestRvctLibraryNatives)"),
    Guard("MK7 caía no err:f: fs:USER InitializeWithSdkVersion/SetPriority/GetPriority sem HLE",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'if \(event\.Detail == kFsInitializeWithSdkVersionRequest\) \{.*?'
          r'if \(event\.Detail == kFsSetPriorityRequest &&.*?mFsPriority = priority;.*?'
          r'if \(event\.Detail == kFsGetPriorityRequest &&.*?Write32\(commandBuffer \+ 8U, mFsPriority\)',
          "oot3d_native_a32_ctr_fs_tests (TestFsSdkInitializeAndPriority)"),
    Guard("MK7 parava esperando num handle 0xFFFFFFFF: espera em handle inválido devolve InvalidHandle",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host.cpp",
          r'if \(record == nullptr && mConfig\.KernelWaitTimeouts\) \{.*?'
          r'state\.r\[0\] = kResultInvalidHandle;.*?return \{NativeA32HostAction::Resume\};',
          "oot3d_native_a32_ctr_host_tests (TestWaitOnInvalidHandle)"),
    Guard("MK7 esperava num handle 0 do stub cecd:u: GetCecInfoEventHandle/GetChangeStateEventHandle devolvem evento",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host.cpp",
          r'service == "stub:cecd:u".*?command == 0x000FU \|\| command == 0x0010U.*?'
          r'CreateHandle\(.*?"event:cecd_info".*?Write32\(commandBuffer \+ 12U, handle\)',
          "oot3d_native_a32_ctr_host_tests (TestCecdEventHandles)"),
    Guard("MK7 no probe: thread principal parada na fila de comandos do som (o probe nunca entregava quadros de áudio do DSP)",
          "tools/oot3d/native_game_runtime/ctr_dsp_audio_frames.cpp",
          r'mixFrame\(\);\s+if \(!host\.SignalDspAudioFrame\(\)\) \{\s+break;\s+\}\s+'
          r'\+\+delivered;\s+if \(!runGuest\(\)\)',
          "oot3d_native_a32_ctr_host_tests (TestDspAudioFrameDeliveryWakesSoundThread)"),
    Guard("boot probe deixou de entregar os quadros de áudio do DSP antes do VBlank (MK7 sem draws)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_boot_probe.cpp",
          r'Oot3dNativeGame::DeliverPendingDspAudioFrames\(\s+'
          r'hostServices, hostServices\.TakePendingDspAudioFrames\(\),.*?dspHle\.ProcessFrame\(.*?'
          r'deliverDspAudioFrames\(\);.*?hostServices\.SignalVBlank'),
    Guard("rotinas nativas da biblioteca do RVCT ligadas no OoT3D (só no título genérico)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'std::vector<Oot3dNativeGame::CtrLibraryNativeEntry> libraryNatives;\s+if \(genericTitle\) \{'),
    Guard("build Linux do executável com janela: Deko3dRendererSelected sem declaração fora do Switch",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'#endif\s+// Deko3dRendererSelected\(\).*?#include "fast/backends/gfx_deko3d\.h"'),
    Guard("build Linux do executável com janela: ~SwitchVsyncClock indefinido no link",
          "CMake/oot3d/game.cmake",
          r'if \(NOT CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch"\).*?oot3d_switch_vsync_clock\.cpp\)'),
    # --- 05/11: saves à prova de perda (docs/pesquisas/2026-11-05-saves-seguros.md) ---
    # weakly_canonical/canonical com raiz de dispositivo (sdmc:/) concatena o cwd
    # no devkitA64 e o DeleteFile respondia CommandNotAllowed no Switch.
    Guard("DeleteFile (Erase file) no Switch: contenção lexical, sem canonical/weakly_canonical com sdmc:/",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'CtrArchivePathContained\(archive->Root, \*relative\)',
          "oot3d_native_a32_ctr_fs_tests (TestArchiveContainmentLexical)",
          forbid=r'std::filesystem::(weakly_canonical|canonical|absolute)\('),
    Guard("FormatSaveData apagava a pasta do save (remove_all); agora move para <save>-backups/format-*",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'journal->MoveSaveAsideForFormat\(',
          "oot3d_native_a32_ctr_fs_tests (TestFormatNeverDeletesSave)",
          forbid=r'remove_all\(mConfig\.SaveDataDirectory'),
    # Commit por handle (05/11, rodada 2): a forma antiga journal->Commit(file.FilePath)
    # confirmava no Close/Flush de QUALQUER handle, até só de leitura (S3).
    Guard("escrita de save no lugar (queda no meio truncava o save): diário .triaevum-tmp/.triaevum-new, commit por handle",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'journal->BeginWrite\(file\.FilePath, file\.SaveJournalWriter\).*?'
          r'journal->Flush\(file\.FilePath, file\.SaveJournalWriter\).*?'
          r'journal->Close\(file\.FilePath, file\.SaveJournalWriter\)',
          "oot3d_native_a32_ctr_fs_tests (TestSaveWriteIsAtomic, TestReadOnlyCloseDoesNotCommit)",
          forbid=r'journal->Commit\(file\.FilePath\)'),
    # A forma antiga (remove do destino + rename) deixava o save sumido se o rename
    # do novo falhasse depois do remove; agora o destino vira .triaevum-old e volta.
    Guard("troca do save no Switch (EEXIST): destino vira .triaevum-old e volta se o rename do novo falhar",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_save_safety.cpp",
          r'error == std::errc::file_exists.*?RenamePath\(destination, previous, asideError\).*?'
          r'RenamePath\(source, destination, error\);\s+if \(error\) \{.*?RenamePath\(previous, destination, backError\)',
          "oot3d_native_a32_ctr_fs_tests (TestHorizonRenameCommit, TestRenameFailureNeverLosesSave)",
          forbid=r'std::filesystem::remove\(destination, \w+\);\s+error\.clear\(\);\s+'
                 r'(std::filesystem::rename|RenamePath)\(source, destination'),
    Guard("Write/SetSize do save que falha (SD cheio) era confirmado no Close (S2)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'if \(!success && journal != nullptr\) journal->MarkFailed\(file\.FilePath\);.*?'
          r'if \(!resized && journal != nullptr\) journal->MarkFailed\(file\.FilePath\);',
          "oot3d_native_a32_ctr_fs_tests (TestFailedWriteIsNotCommitted)"),
    Guard("svcCloseHandle do último handle escritor confirma a transação do save (S3)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host.cpp",
          r'object->Type == "client_session:file:savedata".*?journal->Close\(object->FilePath, object->SaveJournalWriter\)',
          "oot3d_native_a32_ctr_fs_tests (TestReadOnlyCloseDoesNotCommit)"),
    Guard("prune dos backups apagava a geração recém-criada (ordem pela data do nome; relógio para trás) (S4)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_save_safety.cpp",
          r'AppendBackupOrder\(mBackupRoot, mGeneration\.filename\(\)\.string\(\)\);\s+'
          r'PruneCtrSaveBackups\(mBackupRoot, kCtrSaveBackupGenerations, mGeneration\);',
          "oot3d_native_a32_ctr_fs_tests (TestBackupPruneUsesSequence)"),
    Guard("backup truncado/estragado contava como cópia: cópia em .triaevum-tmp conferida (tamanho + checksum) (S1)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_save_safety.cpp",
          r'copy\.size\(\) == bytes\.size\(\) &&\s+Checksum\(copy\) == Checksum\(bytes\).*?'
          r'const auto partial = WithSuffix\(destination, kCtrSaveJournalTemporarySuffix\);',
          "oot3d_native_a32_ctr_fs_tests (TestBackupIsVerified)"),
    Guard("troca interrompida não era recuperada quando a execução começa por savestate (S8)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'mSaveJournal = std::make_shared<CtrSaveJournal>\(mConfig\.SaveDataDirectory\);.*?mSaveJournal->RecoverOnce\(\);',
          "oot3d_native_a32_ctr_fs_tests (TestRecoveryBeforeFirstAccess)"),
    Guard("título genérico nunca usa a pasta de save do OoT3D (sdmc:/switch/oot3dre/savedata)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'ResolveCtrTitleSaveDataDirectory\(',
          "oot3d_native_a32_ctr_fs_tests (TestTitleSaveLayout)"),
    Guard("[compatibilidade] o save do OoT3D no Switch continua em sdmc:/switch/oot3dre/savedata",
          "tools/oot3d/native_game_runtime/oot3d_native_game.cpp",
          r'const_cast<char\*>\("--save-data"\),\s+const_cast<char\*>\("sdmc:/switch/oot3dre/savedata"\)'),
    # --- 23/11: produto Switch do MM3D (docs/pesquisas/2026-11-23-mm3d-produto-switch.md) ---
    # Um NRO por jogo, cada um na sua pasta do SD. A pasta virou a macro
    # TRIAEVUM_SWITCH_SD_ROOT, que no OoT3D é o mesmo literal de sempre.
    Guard("[compatibilidade] o OoT3D continua em sdmc:/switch/oot3dre: o padrão da pasta do produto não muda",
          "runtime/three_ds_recomp/include/fast/switch_sd_root.h",
          r'#ifndef TRIAEVUM_SWITCH_SD_DIR\s+#define TRIAEVUM_SWITCH_SD_DIR "/switch/oot3dre"\s+#endif\s+'
          r'#define TRIAEVUM_SWITCH_SD_ROOT "sdmc:" TRIAEVUM_SWITCH_SD_DIR',
          "tests/switch/test_produto_mm3d.py (SwitchProductCMake)"),
    Guard("[compatibilidade] o produto oot3d (padrão) não ganha definição de compilação: objetos do OoT3D iguais",
          "CMake/oot3d/switch_product.cmake",
          r'set\(TRIAEVUM_SWITCH_PRODUCT "oot3d" CACHE STRING.*?'
          r'if\(TRIAEVUM_SWITCH_PRODUCT STREQUAL "oot3d"\)\s+set\(TRIAEVUM_SWITCH_SD_DIR "/switch/oot3dre"\)'
          r'(?:(?!add_compile_definitions).)*?elseif\(TRIAEVUM_SWITCH_PRODUCT STREQUAL "mm3d"\)',
          "tests/switch/test_produto_mm3d.py (test_oot3d_padrao_nao_muda_nada)"),
    Guard("MM3D: o menu do Sphaira mostra o Gustavo como autor do port (pedido dele, 26/11)",
          "CMake/oot3d/switch_product.cmake",
          r'STREQUAL "mm3d"\)(?:(?!endif).)*?set\(TRIAEVUM_SWITCH_NACP_AUTHOR "Gustavo Henrique Rocha & TriAevum contributors"\)',
          "NACP da NRO (author); o OoT3D leva o mesmo crédito desde 69d4297c"),
    # 27/11: o NRO do MM3D passou a importar o dump (antes ia com o game/ pronto do PC). Continua sem
    # importar o OoT3D: a importação usa as receitas do título do produto (oot3d_switch_rom_import.cpp).
    Guard("MM3D: o NRO dele importa só o MM3D (receitas do título do produto) e não usa o argv do OoT3D (TopScreen, fps60)",
          "tools/oot3d/native_game_runtime/oot3d_native_game.cpp",
          r'if \(argc <= 1\) \{\s+if \(!Oot3dNativeGame::RunSwitchRomImport\(\)\)'
          r'.*?#if defined\(TRIAEVUM_SWITCH_PRODUCT_MM3D\).*?const_cast<char\*>\("oot3d"\),'
          r'.*?#else\s+std::array<char\*, 21> homebrewArguments\{'),
    # 27/11: a camada do dekui (romfs-layer/) e a fonte HD (font_coverage.zip) passaram a ser
    # montadas no console com os arquivos do jogador (o zip do port não leva layouts nem fontes).
    Guard("MM3D: camada do dekui e fonte HD montadas no console logo depois da importação, só no produto MM3D",
          "tools/oot3d/native_game_runtime/oot3d_native_game.cpp",
          r'if \(!Oot3dNativeGame::RunSwitchRomImport\(\)\)\s+return 0;\s+'
          r'#if defined\(TRIAEVUM_SWITCH_PRODUCT_MM3D\)\s+(?://[^\n]*\s+)*'
          r'Oot3dNativeGame::PrepareMm3dConsoleAssets\(\);\s+#endif',
          "mm3d_console_assets_tests"),
    Guard("[compatibilidade] montagem da camada/fonte do MM3D só entra no NRO do produto mm3d",
          "CMake/oot3d/game.cmake",
          r'if\(TRIAEVUM_SWITCH_PRODUCT STREQUAL "mm3d"\)(?:(?!endif).)*?'
          r'mm3d_console_assets\.cpp\s+tools/oot3d/native_game_runtime/mm3d_switch_console_assets\.cpp\)\s+endif\(\)',
          "tests/switch/test_produto_mm3d.py"),
    Guard("MM3D no console: a camada só é gravada com entradas (jogo e HD HUD) e saídas conferidas pelas impressões",
          "tools/oot3d/native_game_runtime/mm3d_console_assets.cpp",
          r'std::map<std::string, Bytes> PrepareDekuiLayer\(.*?'
          r'if \(Sha256Hex\(\*data\) != file\.InputSha256\).*?'
          r'Sha256Hex\(\*play\) != fingerprints\.OriginalActionSha256.*?'
          r'if \(data\.size\(\) != file\.Size \|\| Sha256Hex\(data\) != file\.OutputSha256\)\s+Fail',
          "mm3d_console_assets_tests (TestPrepareLayer); tests/switch/test_mm3d_console_assets.py"),
    Guard("MM3D: o zip de release recusa dados do jogo e o que o console monta (game/, dump, RomFS, camada, fontes, saves, tokens)",
          "tools/oot3d/mm3d_switch_release.py",
          r'FORBIDDEN_DIRS = \{"game", "import", "romfs-layer", "restoration", "singlescreen", "savedata",.*?'
          r'FORBIDDEN_NAMES = \{"code\.bin", "exheader\.bin", "romfs\.bin", "romfs-ptbr\.bin", "font_coverage\.zip",.*?'
          r'FORBIDDEN_SUFFIXES = \("\.3ds", "\.cci", "\.cia", "\.cxi", "\.7z", "\.partial"\).*?'
          r'for rel in entries:\s+check_path\(rel\)',
          "tools/oot3d/test_mm3d_switch_release.py"),
    Guard("MM3D no console: a ltn16.qbf HD só vale com o SHA-256 conferido do Single Screen Experience",
          "tools/oot3d/native_game_runtime/mm3d_console_assets.cpp",
          r'std::optional<Bytes> ReadHdQbfFromZip\(.*?if \(Sha256Hex\(data\) != kHdQbfSha256\) \{.*?break;\s+\}\s+result = std::move\(data\);',
          "mm3d_console_assets_tests (TestFont)"),
    Guard("importação no console: o título vem do produto (OoT3D no oot3dre, MM3D EUR no mm3dre) e passa a todas as chamadas",
          "tools/oot3d/native_game_runtime/oot3d_switch_rom_import.cpp",
          r'#if defined\(TRIAEVUM_SWITCH_PRODUCT_MM3D\)\s+constexpr CtrTitleKind kTitle = CtrTitleKind::Mm3d;'
          r'.*?#else\s+constexpr CtrTitleKind kTitle = CtrTitleKind::Oot3d;'
          r'.*?ri::SupportedRevisionsText\(kTitle\).*?ri::ImportIsCurrent\(source, game, kTitle\)'
          r'.*?ri::Identify\(source, kTitle\)',
          "oot3d_rom_import_tests (TestMm3dTitle)",
          forbid=r'ri::(?:Identify\(source\)|ImportIsCurrent\(source, game\)|SupportedRevisionsText\(\))'),
    Guard("importação do MM3D: só o EUR Rev 1 (o code.bin do port) com icon/banner; o USA v1.1 é recusado com mensagem própria",
          "tools/oot3d/native_game_runtime/oot3d_rom_import.cpp",
          r'constexpr FileIdentity kMm3dEurCode\{\s+5967872, "6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d"\};'
          r'.*?Adaptation::None, CtrTitleKind::Mm3d,\s+kMm3dEurExeFs\},'
          r'.*?if \(programId == kMm3dUsaTitleId\)\s+throw ImportError',
          "oot3d_rom_import_tests (TestMm3dTitle); importação da ROM real no host igual ao game/ do PC (27/11)"),
    Guard("perfil de título: manifesto sem program id ou com o do OoT3D continua no perfil do OoT3D (antes do MM3D)",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'SelectCtrTitleProfile\(std::optional<uint64_t> titleId\) \{\s+'
          r'if \(!titleId\.has_value\(\) \|\| IsOot3dTitleId\(\*titleId\)\) \{\s+return Oot3dTitleProfile\(titleId\);',
          "ctr_title_profile_tests (TestSelection)"),
    Guard("MM3D: os PCs de fronteira só valem com as palavras de guarda do code.bin (Rev 0 tem o mesmo program id)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'CtrFrameBoundarySource::TitleGuestPcs\) \{.*?CtrTitleGuestPcsMatch\(.*?ReadCodeBinWord\(.*?'
          r'if \(!sitesMatch\)\s+Oot3dNativeGame::FallBackToGspFrameBoundary\(titleProfile\);',
          "ctr_title_profile_tests (TestGuardWords)"),
    Guard("MM3D: ganchos da fronteira vão direto ao provedor, nunca à política de projeção do OoT3D; o OoT3D segue nela",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'titleFrameBoundaryHooksOnly =\s+genericTitle && !blockEntryHooks\.empty\(\) && !blockEntryForAll;\s+'
          r'blockEntryPolicy = titleFrameBoundaryHooksOnly\s+\? &ObserveTitleFrameBoundaryBlock\s+'
          r': &ApplyNativeWidescreenProjectionPolicy;',
          "ctr_title_profile_tests (TestProvider)"),
    # --- 23/11: tela única do MM3D (docs/pesquisas/2026-11-23-mm3d-tela-unica.md) ---
    Guard("[compatibilidade] tela única do MM3D: só o MM3D aceita, e só ela tira o picture-in-picture da tela de baixo",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'if \(launch\.Mm3dSingleScreen\) \{\s+#if defined\(TRIAEVUM_MM3D_SINGLE_SCREEN\) && !defined\(OOT3D_WHOLE_AOT_PRODUCT_MODE\)'
          r'.*?if \(titleProfile\.Kind != Oot3dNativeGame::CtrTitleKind::Mm3d\)\s+'
          r'throw std::runtime_error\("--mm3d-single-screen is MM3D-only"\);'
          r'.*?titleProfile\.BottomScreenPictureInPicture = false;\s+#elif defined\(OOT3D_WHOLE_AOT_PRODUCT_MODE\)',
          "mm3d_window_session_tests"),
    Guard("tela única do MM3D: o whole-AOT sai para o despachante em cada sítio, e o callback nativo vem depois de montar a imagem",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'if \(mm3dSingleScreen\) \{\s+(?://[^\n]*\n\s+)+'
          r'mm3dCompiledSites = Oot3dNativeGame::gOot3dWholeAotTitleSites\.CompiledShards > 0U;.*?'
          r'if \(!mm3dCompiledSites\) \{\s+for \(const uint32_t pc : mm3dSingleScreen->ExitPcs\(\)\)\s+'
          r'if \(pc >= 0x00100000U\) \{\s+wholeAotObservableExitBlocks\.push_back\(pc\);'
          r'.*?MountNativeA32ProcessImage\(.*?mm3dSingleScreen->ImageMounted\(\s+process\.Memory\(\), &Oot3dNativeGame::Oot3dNativeA32Registry\(\)',
          "mm3d_window_session_tests"),
    Guard("tela única do MM3D: os sítios são ganchos de entrada e o despachante do MM3D lança a saída observável "
          "(sem isso o whole-AOT nunca volta nos sítios: LoadPackages não carrega Joker.Main.New.gar e o HUD cai em 0x0015127C)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'void ObserveMm3dSingleScreenBlock\(.*?Mm3dWholeAotExecutionActive\(\)\s+&&\s+'
          r'std::binary_search\(dispatch\.Projection->WholeAotObservableExitPcs\.begin\(\),.*?Mm3dWholeAotExitAt\(pc, state\);'
          r'.*?for \(const uint32_t pc : mm3dSingleScreen->ExitPcs\(\)\)\s+'
          r'if \(pc >= 0x00100000U\) \{\s+wholeAotObservableExitBlocks\.push_back\(pc\);\s+blockEntryHooks\.push_back\(pc\);',
          "rastro TRIAEVUM_MM3D_GUEST_PATCH_TRACE=rst.LoadPackages na janela"),
    Guard("tela única do MM3D: com os sítios compilados nos blocos (apply_title_sites.py), o callback vai para o "
          "prólogo e o despachante fica só com as sentinelas de host (senão o sítio roda duas vezes)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'if \(mm3dCompiledSites\) \{.*?gOot3dWholeAotTitleSites\.Callback = callback;\s+'
          r'Oot3dNativeGame::gOot3dWholeAotTitleSites\.User = user;\s+'
          r'Oot3dNativeGame::gOot3dWholeAotTitleSites\.Pcs = mm3dSingleScreen->ExitPcs\(\);\s+'
          r'const auto host = mm3dSingleScreen->HostPcs\(\);\s+std::erase_if\(pcs, \[&\]\(uint32_t pc\) \{\s+'
          r'return !std::binary_search\(host\.begin\(\), host\.end\(\), pc\);',
          "tools/oot3d/native_a32_runtime/test_apply_title_sites.py"),
    Guard("deko3d: a resolução dinâmica vale para o alvo da cena de cima de 480 ou 512 (MM3D: drs_scale_avg=0 "
          "em todas as janelas com o alvo de 512x400)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_targets.cpp",
          r'target\.DynamicEligible = IsPicaTopScreenTarget\(key\.Width, key\.Height, kTopScreenPhysicalWidth,\s+kTopScreenPhysicalHeight\);',
          "oot3d_deko3d_backend_tests (IsPicaTopScreenTarget)"),
    Guard("[compatibilidade] o build do OoT3D não liga a cola da tela única do MM3D (opção desligada fora do produto mm3d)",
          "CMake/oot3d/game.cmake",
          r'if \(TRIAEVUM_MM3D_SINGLE_SCREEN\)\s+target_link_libraries\(oot3d_native_game PRIVATE oot3d_mm3d_single_screen oot3d_native_a32_romfs_layers\)',
          "tests/switch/test_produto_mm3d.py (test_oot3d_padrao_nao_muda_nada)"),
    Guard("tela única do MM3D: savestate reinicia o estado de host do dekui e larga os SkipOnce",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_savestate.cpp",
          r'ApplyLoadedSavestateSettings\(runtime, applySettings\);\s+#if defined\(TRIAEVUM_MM3D_SINGLE_SCREEN\).*?'
          r'if \(mm3dSingleScreen\) mm3dSingleScreen->StateRestored\(\);',
          "mm3d_window_session_tests (TestSettingsAndRestore)"),
    # 27/11: os mods de RomFS (--romfs-mods) entram pela mesma porta e com a mesma restrição.
    Guard("[compatibilidade] camada de RomFS e mods: só o MM3D monta, e a janela do OoT3D nem compila a camada",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'if \(!launch\.TitleRomFsLayerPath\.empty\(\) \|\| !launch\.RomFsModsDirectory\.empty\(\)\) \{\s+'
          r'#if defined\(TRIAEVUM_MM3D_SINGLE_SCREEN\).*?'
          r'if \(titleProfile\.Kind != Oot3dNativeGame::CtrTitleKind::Mm3d\)\s+'
          r'throw std::runtime_error\("--title-romfs-layer/--romfs-mods are MM3D-only"\);.*?'
          r'Oot3dNativeGame::RomFsLayerStack\(mods, launch\.TitleRomFsLayerPath\).*?'
          r'hostConfig\.RomFsLayers = built->File;',
          "oot3d_native_a32_romfs_layers_tests"),
    Guard("camada de RomFS: o arquivo RomFS do título é a camada inteira (offset 0, tamanho dela), também depois do savestate",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'if \(mConfig\.RomFsLayers != nullptr\) \{.*?file->FileOffset = 0U;\s+'
          r'file->FileSize = mConfig\.RomFsLayers->Size\(\);\s+file->FileBackend = mConfig\.RomFsLayers;',
          "oot3d_native_a32_ctr_fs_tests TestRomFsLayersServeTheTitleRomFs"),
    Guard("[compatibilidade] 16:9 do MM3D: o frustum do OoT3D continua o padrão (0x002FDE9C, publicado como vista da cena)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_shared.h",
          r'uint32_t PerspectiveFrustumEntry = kMtx4x4BuildFrustum;.*?bool FrustumIsSceneView = true;',
          "oot3d_native_a32_frustum_hook_tests"),
    Guard("[compatibilidade] 16:9 do MM3D: a política do OoT3D usa o mesmo gancho de frustum, com a mesma conta e a mesma publicação",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_projection_policy.cpp",
          r'if \(pc != projection\.PerspectiveFrustumEntry &&\s+pc != kMtx4x4BuildOrthographicProjectionRotated\).*?'
          r'ApplyPerspectiveFrustumHook\(state, projection\.Presentation,\s+projection\.FovMultiplier\);.*?'
          r'if \(hook\.Changed\) \{\s+\+\+projection\.FrustumCalls;.*?'
          r'runtime\.SceneViewProbe != nullptr && projection\.FrustumIsSceneView',
          "oot3d_native_a32_frustum_hook_tests"),
    Guard("[compatibilidade] 16:9 do MM3D: só a tela única troca o frustum, o provedor de composição e o despachante de blocos",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'#if defined\(TRIAEVUM_MM3D_SINGLE_SCREEN\) && !defined\(OOT3D_WHOLE_AOT_PRODUCT_MODE\)\s+'
          r'// Os escopos de UI do MM3D.*?if \(mm3dSingleScreen\)\s+'
          r'hostConfig\.PicaCompositionProvider = &mm3dSingleScreen->UiComposition\(\);.*?'
          r'if \(mm3dSingleScreen\) \{.*?widescreenProjection\.Projection\.PerspectiveFrustumEntry =\s+'
          r'Oot3dNativeGame::kMm3dMtx44Frustum;.*?'
          r'if \(mm3dSingleScreen && titleFrameBoundaryHooksOnly\) \{.*?blockEntryPolicy = &ObserveMm3dSingleScreenBlock;',
          "oot3d_mm3d_ui_composition_tests"),
    Guard("16:9 do MM3D: spans de UI só dentro da lista submetida (o frontend recusa a lista se um sair dela)",
          "titles/mm3d/adapter/mm3d_ui_composition.cpp",
          r'recorded\.Span\.BeginAddress >= commandListAddress && recorded\.Span\.EndAddress <= listEnd',
          "oot3d_mm3d_ui_composition_tests (TestOnlySpansOfTheSubmittedList)"),
    Guard("16:9 do MM3D: o savestate larga os spans de UI",
          "titles/mm3d/adapter/mm3d_window_session.cpp",
          r'void Mm3dWindowSession::StateRestored\(\) \{.*?mUiComposition\.Reset\(\);',
          "mm3d_window_session_tests (TestSettingsAndRestore)"),
    Guard("captura .png gravava BMP (primeira imagem do Mario em PNG)",
          "tools/oot3d/native_demo_host/oot3d_demo_host_screenshot.cpp",
          r'const bool png = ScreenshotPathIsPng\(screenshotPath\);.*?WritePngFromRgb8Framebuffer',
          "oot3d_demo_host_png_tests"),
    # --- 05/11: SM3DL parado no logo amarelo (docs/pesquisas/2026-11-05-sm3dl-logo.md) ---
    Guard("SM3DL: SelfNCCH (arquivo 3, ícone do ExeFS) dava err:f e matava o processo",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'archive->Id == kFsSelfNcchArchiveId.*?'
          r'validStaticBuffer && archiveId == kFsSelfNcchArchiveId',
          "oot3d_native_a32_ctr_host_tests (TestSelfNcchArchive)"),
    Guard("SM3DL: ncch_extract não extraía icon/banner/logo do ExeFS (SelfNCCH sem dados)",
          "tools/ctr/ncch_extract.py",
          r'EXEFS_SECTIONS = \(b"icon", b"banner", b"logo"\)',
          "python3 -I tools/ctr/test_ncch_extract.py"),
    Guard("SM3DL: janela/probe sem a pasta do ExeFS (SelfNCCH respondia ExeFSSectionNotFound)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'hostConfig\.ExeFsDirectory = manifest->ExeFsDirectory;'),
    Guard("SM3DL: cfg sem o bloco EULA 0x000D0000 = applet de EULA (0x406) esperado para sempre",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_system.cpp",
          r'case 0x000D0000U: value = \{0x7FU, 0x7FU, 0U, 0U\};.*?'
          r'else if \(auto fixed = AzaharDefaultConfigBlock\(blockId, size\)\)',
          "oot3d_native_a32_ctr_host_tests (TestCfgAzaharDefaultBlocks)"),
    Guard("SM3DL: CMDBUF_JUMP0/1 da PICA ignorado (sub-rotina sem IRQ, lista GX nunca concluía)",
          "tools/oot3d/native_pica_frontend/oot3d_native_pica_frontend.cpp",
          r'kPicaCommandBufferJump0 = 0x23CU;.*?pendingJumpChannel = id - kPicaCommandBufferJump0;.*?'
          r'commandListWords = jumpedListWords;',
          "oot3d_native_pica_frontend_tests"),
    Guard("SM3DL: seletor de Mii (applet 0x402) pré-carregado e GetAppletInfo esperado para sempre",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_applet.cpp",
          r'case kAptGetAppletInfoRequest: \{\s+if \(slot\.Registered && appletId == slot\.AppletId\).*?'
          r'SendAptParameter\(\{appletId, parent, kAptSignalWakeupByExit, nullptr, StandardMiiResult\(\)\}\);',
          "oot3d_native_a32_ctr_host_tests (TestAptLibraryAppletMiiSelector)"),
    Guard("SM3DL: APT:U sem o despacho do applet de biblioteca (Preload/GetAppletInfo viram stub)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_system.cpp",
          r'if \(auto applet = HandleAptAppletRequest\(state, memory, commandBuffer, event\)\) \{'),
    Guard("SM3DL: bloco de captura vazio do seletor de Mii (Map/Unmap no endereço 0) parava o processo",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host.cpp",
          r'if \(appletBlock && memoryBlock->Object->FileSize == 0 &&.*?'
          r'case 0x20: \{.*?event\.Name \+= ":applet-capture-empty";',
          "oot3d_native_a32_ctr_host_tests (TestAptLibraryAppletMiiSelector)"),
    Guard("SM3DL: fs:USER OpenDirectory sem HLE (err:f no VBlank ~1080)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'if \(event\.Detail == kFsOpenDirectoryRequest\) \{\s+return OpenFsDirectory\(',
          "oot3d_native_a32_ctr_host_tests (TestFsOpenDirectory)"),
    Guard("MK7 na janela: pool de descriptor do Vulkan fixo em 4096 sets esgotava (OUT_OF_POOL_MEMORY)",
          "runtime/three_ds_recomp/include/fast/backends/descriptor_pool_chain.h",
          r'case Attempt::PoolFull:\s+if \(fresh\) return false;\s+\+\+mActive;',
          "descriptor_pool_chain_tests"),
    Guard("MK7 na janela: os sets do native PICA saem da cadeia de pools do quadro",
          "runtime/three_ds_recomp/src/fast/backends/gfx_vulkan_pica.cpp",
          r'CheckNativeVk\(AllocateFrameDescriptorSet\(mNativePicaDescriptorSetLayout, &descriptor\),',
          "descriptor_pool_chain_tests"),
    Guard("MK7 na janela: tela de cima 16 linhas dentro da cópia (0x1f092000 em 0x1f090000) nunca era escolhida",
          "tools/oot3d/native_game_runtime/oot3d_native_display_transfer_selection.h",
          r'if \(exact != byOutput\.end\(\)\) return \{&exact->second, 0U\};.*?'
          r'auto containing = byOutput\.upper_bound\(address\);.*?'
          r'if \(rowBytes == 0U \|\| rowBytes != stride\) continue;',
          "oot3d_native_display_transfer_selection_tests"),
    Guard("MK7 na janela: topo, trace e tela de baixo usam a seleção que aceita cópia que contém a tela",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'const auto selected = Oot3dNativeGame::SelectPresentedDisplayTransfer\(\s+'
          r'displayTransfersByOutput, topFramebuffer->AddressLeft,',
          "oot3d_native_display_transfer_selection_tests"),
    Guard("SIGSEGV no desligamento depois de erro fatal: o Shutdown gravava vkCmdEndRenderPass no command buffer abandonado",
          "runtime/three_ds_recomp/src/fast/backends/gfx_vulkan_pica.cpp",
          r'DestroyNativePicaShaderResources\(\) \{\s+EndNativePicaRenderPass\(/\*shuttingDown=\*/true\);.*?'
          r'if \(end == NativePicaPassEnd::Abandon\) \{\s+mNativePicaRenderPassActive = false;',
          "native_pica_pass_end_tests"),
    Guard("MK7 caía ao entrar na corrida: display transfer com block_32 (0x12200) era 'mode is unsupported'; o Azahar ignora o bit",
          "runtime/three_ds_recomp/include/fast/oot3d/pica_display_transfer.h",
          r'inline bool PicaDisplayTransferModeSupported\(uint32_t flags\) \{\s+'
          r'return \(flags & 8U\) == 0U && \(\(flags >> 24U\) & 3U\) <= 2U;',
          "pica_display_transfer_mode_tests"),
    Guard("block_32: Vulkan, GL, deko3d e o plano usam a mesma regra de modo da display transfer",
          "runtime/three_ds_recomp/src/fast/backends/gfx_vulkan_pica_display.cpp",
          r'if \(!Oot3d::PicaDisplayTransferModeSupported\(transfer\.Flags\)\) \{',
          "pica_display_transfer_mode_tests"),
    Guard("MK7 na janela: a cópia inteira (416x256) era apresentada; o LCD mostra 400x240 a partir do endereço da tela",
          "runtime/three_ds_recomp/src/fast/backends/gfx_vulkan_pica_display.cpp",
          r'mNativePicaScreenCrops\.find\(transfer\.OutputPhysicalAddress\);.*?'
          r'const auto placement = PlaceNativePicaScanout\(.*?'
          r'const auto& presentation = placement\.Visible;\s+const VkViewport viewport\{\s+placement\.Viewport\.X',
          "native_pica_screen_crop_tests"),
    Guard("recorte do LCD: sem recorte (OoT3D) ou recorte da saída inteira, viewport e scissor ficam como antes",
          "runtime/three_ds_recomp/include/fast/backends/gfx_native_pica_layout.h",
          r'\(crop->FirstRow == 0U && crop->Rows == guestRows &&\s+crop->Pixels == guestPixels\)\) \{\s+'
          r'const auto whole = place\(displayRows, displayPixels\);\s+return \{whole, whole\};',
          "native_pica_screen_crop_tests (TestNoCropKeepsThePlacement)"),
    Guard("recorte do LCD só no perfil genérico: o OoT3D nunca chama SetPicaScreenCrop",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'if \(titleProfile\.LcdScreenCrop\) \{\s+renderStream\.Submit\(\[&, output = topSelection\.OutputPhysicalAddress,',
          "oot3d_native_a32_ctr_host_tests (perfil)"),
    Guard("MK7: fs:USER CreateDirectory sem HLE (err:f ao criar o save no primeiro A)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_fs.cpp",
          r'if \(event\.Detail == kFsCreateDirectoryRequest\) \{\s+return CreateFsDirectory\(',
          "oot3d_native_a32_ctr_host_tests (TestFsCreateDirectory)"),
    Guard("Listagem de diretório do save mostrava os arquivos do diário (.triaevum-*) ao jogo",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_host_directory.cpp",
          r'if \(journal != nullptr && IsSaveJournalName\(name\.string\(\)\)\) continue;.*?'
          r'journal->ActivePath\(it->path\(\)\)',
          "oot3d_native_a32_ctr_host_tests (TestFsOpenDirectory)"),
    Guard("SM3DL: depth do PICA sem stencil (D32) faz o quad de sombra pintar chão e céu de cinza",
          "runtime/three_ds_recomp/include/fast/renderer3ds/pica_vulkan_device_profile.h",
          r'for \(const auto format : \{VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT\}\)',
          "oot3d_native_pica_vulkan_bridge_tests (TestPicaDepthFormatKeepsStencil)"),
    Guard("SM3DL: janela sem leitor de command buffer (salto da PICA vira erro)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'picaFrontend\.SetCommandBufferReader\(\s+Oot3dNativeGame::MakeOot3dPicaCommandBufferReader\(picaMemoryView\)\);',
          "oot3d_native_pica_submission_tests"),
    Guard("despejo do estado do guest (TRIAEVUM_GUEST_STATE_DUMP) saiu do laço da janela",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'guestStateDumper != nullptr && guestStateDumper->Due\(vblankCount\)',
          "oot3d_native_a32_ctr_host_tests (TestGuestStateDump)"),
    Guard("build -O1 com GCC parava no -Werror do NRI (maybe-uninitialized em SharedVal.h)",
          "runtime/three_ds_recomp/CMakeLists.txt",
          r'if\(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND TARGET NRI_Shared\)\s+'
          r'(?:#[^\n]*\n\s*)*target_compile_options\(NRI_Shared PUBLIC -Wno-error=maybe-uninitialized\)',
          "build_title_boot_probe.sh com OPT=-O1"),
    Guard("SM3DL na apresentação paralela: pin resolvido nas versões já registradas deixava aposentar a "
          "versão capturada depois (producer version is not registered)",
          "runtime/three_ds_recomp/include/fast/renderer3ds/pica_texture_copy_pins.h",
          r'for \(const auto& reference : retained\) mCompletions\.insert\(reference\.CompletionId\);.*?'
          r'bool Retains\(uint64_t completionId\) const \{\s+return mCompletions\.contains\(completionId\);',
          "oot3d_native_pica_vulkan_bridge_tests (TestPicaTextureCopyPinCoversLaterVersions)"),
    Guard("--savestate-action FRAME:save:PATH ignorava o caminho (dois saves no mesmo segundo viram -2)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_savestate.cpp",
          r'const auto path = request->Path\.empty\(\)\s*\? savestateLibrary->NewStatePath\(request->WithSettings\)\s*: request->Path;',
          "investigação do savestate do SM3DL (save e load com caminho fixo)"),
    Guard("savestate regravava alvo de render abandonado por cima do heap (SM3DL W1-1, vtable de pixels)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_savestate.cpp",
          r'if \(!submissionQueue\.RenderTargetWrittenSinceDraw\(target\.ColorPhysicalAddress\)\) \{\s*'
          r'savestateStats\.PicaColorTargetBytesCaptured \+= color\.size\(\);\s*'
          r'runtime\.GuestMemoryOverlays\.push_back\(\{\*colorAddress, std::move\(color\)\}\);\s*\}.*?'
          r'!submissionQueue\.RenderTargetWrittenSinceDraw\(target\.DepthPhysicalAddress\)',
          "oot3d_native_pica_submission_tests (alvo escrito pela CPU depois do draw)"),
    Guard("alvo de render escrito pela CPU depois do draw tem de ser notado (carimbo por draw)",
          "tools/oot3d/native_game_runtime/oot3d_native_pica_submission.cpp",
          r'mRenderTargetStamps\[address\] = \{byteCount, mMemory\.RangeWriteGeneration\(address, byteCount\),.*?'
          r'return now\.has_value\(\) && now != stamp->second\.Generation;',
          "oot3d_native_pica_submission_tests (alvo escrito pela CPU depois do draw)"),
    Guard("tela de baixo de título genérico nunca aparecia na janela (SM3DL): PiP no canto, OoT3D fora",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'bool BottomScreenPictureInPicture = false;.*?GenericTitleProfile.*?'
          r'profile\.BottomScreenPictureInPicture = true;',
          "oot3d_native_a32_ctr_host_tests (TestWindowProfileGatesOot3dHooks)"),
    Guard("PiP da tela de baixo: o Vulkan desenha no canto (PlaceUiPictureInPicture) sobre o quadro",
          "runtime/three_ds_recomp/src/fast/backends/gfx_vulkan_pica_display.cpp",
          r'GfxNativePicaPresentationMode::AlphaOverlay \|\|\s*pictureInPicture\);.*?'
          # O recorte do LCD (PlaceNativePicaScanout) recebe a colocação como função.
          r'PlaceNativePicaScanout\(\s*\[&\]\(float width, float height\) \{\s*'
          r'return pictureInPicture\s*\? ::Oot3d::Renderer::PlaceUiPictureInPicture\(',
          "oot3d_native_pica_vulkan_bridge_tests (TestBottomScreenPictureInPictureLayout)"),
    Guard("PiP da tela de baixo: a janela apresenta o transfer de baixo depois do de cima",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'if \(titleProfile\.BottomScreenPictureInPicture &&.*?'
          r'LatestSnapshotCompletion\(.*?bottomSelection\.CompletionId = \*executed;.*?'
          r'PicaPresentationMode::\s*PictureInPicture\)',
          "oot3d_native_pica_vulkan_bridge_tests (modo PictureInPicture e LatestSnapshotCompletion)"),
    # O dobramento do 497828a7 mudou do transfer para o NativeA32Memory::FillPattern (27/11).
    Guard("MemoryFill do PICA montava o padrão byte a byte com divisão: 7 ms por fill de 768 KB (SM3DL 3/quadro)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'std::copy_n\(element\.begin\(\), first, destination\);\s*'
          r'for \(size_t filled = first; filled < size;\)',
          "oot3d_native_pica_transfer_tests (fill 16/24/32 bits)"),
    Guard("MemoryFill do PICA montava um vetor do tamanho do fill e copiava de novo: 0,63 ms/quadro no MM3D",
          "tools/oot3d/native_pica_frontend/oot3d_native_pica_transfer.cpp",
          r'return memory\.FillPattern\(\s*fill\.StartAddress, size,',
          "oot3d_native_pica_transfer_tests (TestMemoryFillInPlace)",
          forbid=r'std::vector<uint8_t> bytes\(size\);'),
    Guard("LUT de iluminação: escrita de valor igual copiava 24 KB e refazia o hash (SM3DL: 78% das escritas)",
          "tools/oot3d/native_pica_frontend/oot3d_native_pica_frontend.cpp",
          r'table < Oot3dPicaLightingLutState::TableCount &&\s*'
          r'mLightingLuts->Entry\(table, index\) != writeValue\)',
          "oot3d_native_pica_frontend_tests (escrita repetida)"),
    Guard("clique no PiP da tela de baixo vira toque do 3DS (F7 esconde/mostra), só no título genérico",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'LUS_KB_F7\);.*?const bool lowerScreenPictureInPicture =\s*titleProfile\.BottomScreenPictureInPicture &&\s*'
          r'bottomScreenPictureInPictureVisible;.*?WidescreenMenuCornersActive\(\),\s*lowerScreenPictureInPicture\);',
          "oot3d_native_a32_input_tests (LowerScreenPictureInPicture)"),
    Guard("toque do PiP: o ponteiro é mapeado pelo retângulo do PiP, não pela tela inteira",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_input.cpp",
          r'NativeA32TouchPresentation::LowerScreenPictureInPicture\s*\? Oot3d::Renderer::MapUiPictureInPicturePoint\(',
          "oot3d_native_a32_input_tests (LowerScreenPictureInPicture)"),
    Guard("tela de baixo do SM3DL vinha de 80 linhas dentro do alvo de cima e ia pela CPU (azul): sub-retângulo só no genérico",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'submissionQueue\.SetSubRectDisplayTransfers\(titleProfile\.SubRectDisplayTransfers\);',
          "oot3d_native_pica_submission_tests (sub-retângulo) + oot3d_native_a32_ctr_host_tests (perfil)"),
    Guard("transfer de sub-retângulo: o Vulkan copia das linhas do alvo (origem no blit, NRI só da linha 0)",
          "runtime/three_ds_recomp/src/fast/backends/gfx_vulkan_pica_display.cpp",
          r'PicaDisplayTransferSourceRowsFor\(.*?const bool nriDisplayCopy = sourceFirstRow == 0U &&.*?'
          r'blit\.srcOffsets\[0\] = \{\s*0, static_cast<int32_t>\(sourceFirstRow\), 0\};',
          "oot3d_native_pica_vulkan_bridge_tests (TestDisplayTransferSourceRows)"),
    # --- 04/11 (fork JohnUzoka, 0.1.0): mira por giroscópio no Switch ---
    # O SDL2 do devkitPro não informa sensores: sem o provedor da libnx o
    # host.ControllerMotion vinha sempre vazio e a mira por giroscópio nunca
    # funcionava no console (ee13d420).
    Guard("mira por giroscópio nunca funcionava no Switch (SDL do devkitPro sem sensores): seis eixos da libnx",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_input.cpp",
          r'if \(switchConsoleMotion && !host\.ControllerMotion\.GyroscopeValid &&\s*'
          r'!host\.ControllerMotion\.AccelerometerValid\) \{.*?PollSwitchMotion\(.*?'
          r'if \(switchMotion\.SourceChanged\) pollingState\.VirtualMotion\.ResetController\(\);\s*'
          r'host\.ControllerMotion = switchMotion\.Motion;.*?controls\.ObserveMotion\(host\.ControllerMotion\);',
          "oot3d_switch_motion_tests"),
    Guard("seis eixos do Switch -> referencial do 3DS: acelerômetro (-x, z, y), giroscópio 360*(-x, z, y)",
          "tools/oot3d/native_game_runtime/oot3d_switch_motion.cpp",
          r'result\.Accelerometer = \{-a\[0\], a\[2\], a\[1\]\};.*?'
          r'result\.GyroscopeDegreesPerSecond = \{-w\[0\] \* kDegreesPerRevolution, w\[2\] \* kDegreesPerRevolution,\s*'
          r'w\[1\] \* kDegreesPerRevolution\};',
          "oot3d_switch_motion_tests (TestMatchesSdlPath, TestRotationIsCoherent)"),
    Guard("o provedor de seis eixos entra no .nro do Switch",
          "CMake/oot3d/game.cmake",
          r'NintendoSwitch.*?tools/oot3d/native_game_runtime/oot3d_switch_motion\.cpp'),
    Guard("sensor de seis eixos do console só no OoT3D (perfil de título); genérico desligado",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'bool SwitchConsoleMotion = true;.*?GenericTitleProfile.*?profile\.SwitchConsoleMotion = false;',
          "oot3d_native_a32_ctr_host_tests (TestWindowProfileGatesOot3dHooks)"),
    Guard("sensor de seis eixos: a janela passa o perfil de título para o PollNativeA32Input",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp",
          r'nativeControlPollingState,\s*titleProfile\.SwitchConsoleMotion,'),
    # Mira Automatic guardava o yaw sintético (analógico, mouse) na rotação
    # sensor->virtual: depois de ~180 graus de giro pelo analógico o pitch do
    # giroscópio saía invertido (fb26eb4f).
    Guard("pitch do giroscópio invertia depois de ~180 graus de giro pelo analógico (mira Automatic)",
          "tools/three_ds/input/three_ds_motion_composition.cpp",
          r'return Normalize\(Multiply\(Delta\(\{pitchRate,0,0\}, t\), next\.SensorToVirtual\)\);',
          "three_ds_recomp_input_tests (TestPhysicalGyroAfterSyntheticAim)",
          forbid=r'Delta\(yawAxis'),
    # --- 08/11: importação do dump do jogador no primeiro início (port do fork JohnUzoka) ---
    # Portado de JohnUzoka/TriAevum-Switch a8695b96, 1b2af4ad, 19a8ea64. O game/
    # do OoT3D é montado no console a partir do .3ds/.cci decriptado do jogador.
    Guard("importação do dump roda antes de os argumentos lerem o game/ (manifesto), só no lançamento padrão do NRO (OoT3D)",
          "tools/oot3d/native_game_runtime/oot3d_native_game.cpp",
          # 27/11: no MM3D, a montagem da camada/fonte (que também lê o game/) vem logo depois, no mesmo bloco.
          r'if \(argc <= 1\) \{\s+if \(!Oot3dNativeGame::RunSwitchRomImport\(\)\)\s+return 0;\s+'
          r'(?:#if defined\(TRIAEVUM_SWITCH_PRODUCT_MM3D\)(?:(?!#endif).)*#endif\s+)?\}'
          r'.*?oot3d_native_process_manifest\.json'),
    Guard("[decisão] config/no_rom_import desliga a importação do dump (o boot lê o game/ como antes)",
          "tools/oot3d/native_game_runtime/oot3d_switch_rom_import.cpp",
          r'kDisabled = TRIAEVUM_SWITCH_SD_ROOT "/config/no_rom_import";.*?bool RunSwitchRomImport\(\) \{\s+'
          r'std::error_code error;\s+if \(fs::exists\(kDisabled, error\)\)\s+return true;'),
    Guard("importação do dump: o FS do Horizon não renomeia por cima de arquivo existente (apaga antes)",
          "tools/oot3d/native_game_runtime/oot3d_rom_import.cpp",
          r'void Replace\(const fs::path& from, const fs::path& to\) \{\s+std::error_code error;\s+fs::remove\(to, error\);',
          "oot3d_rom_import_tests"),
    Guard("importação do dump: commit interrompido não deixa manifesto (o manifesto antigo sai antes dos renames)",
          "tools/oot3d/native_game_runtime/oot3d_rom_import.cpp",
          r'for \(const char\* name : \{kManifestName, kReceiptName\}\) \{\s+fs::remove\(gameDirectory / name, error\);'
          r'.*?Replace\(codePartial, gameDirectory / "code\.bin"\);.*?Replace\(receiptPartial, gameDirectory / kReceiptName\);'),
    Guard("importação do dump: outro jogo de 3DS é recusado pelo program id (perfil de título) antes de qualquer hash",
          "tools/oot3d/native_game_runtime/oot3d_rom_import.cpp",
          r'if \(Oot3dNativeGame::IsOot3dTitleId\(programId\)\)\s+return;'
          r'.*?void RequireTitle\(std::uint64_t programId, CtrTitleKind title\) \{\s+if \(title == CtrTitleKind::Mm3d\)\s+'
          r'RequireMm3dTitle\(programId\);\s+else\s+RequireOot3dTitle\(programId\);'
          r'.*?plan\.ProgramId = layout\.ProgramId;\s+RequireTitle\(plan\.ProgramId, title\);'
          r'.*?plan\.ProgramId = U64\(plan\.Exheader\.data\(\) \+ 0x200\);\s+RequireTitle\(plan\.ProgramId, title\);',
          "oot3d_rom_import_tests (TestContainer)"),
    Guard("importação do dump: manifesto com process.title_id, igual ao build_process_manifest.py",
          "tools/oot3d/native_game_runtime/oot3d_rom_import.cpp",
          r'\{"title_id", U64\(x \+ 0x200\)\},',
          "oot3d_rom_import_tests (TestManifest)"),
    Guard("tela da importação: stdout/stderr voltam depois do consoleExit (a primeira linha de log travava o jogo)",
          "tools/oot3d/native_game_runtime/oot3d_switch_console_screen.h",
          r'consoleExit\(nullptr\);\s+devoptab_list\[STD_OUT\] = mStdout;\s+devoptab_list\[STD_ERR\] = mStderr;'),
    Guard("tela da importação: texto pt-BR sem acento no console do libnx (fonte de 256 glifos, sem UTF-8)",
          "tools/oot3d/native_game_runtime/oot3d_switch_console_screen.h",
          r'std::printf\("\\x1b\[1;1H\\x1b\[36m%s\\x1b\[0m\\n\\n%s", RomImport::ConsoleAscii\(mTitle\)\.c_str\(\),\s+'
          r'RomImport::ConsoleAscii\(body\)\.c_str\(\)\);',
          "oot3d_rom_import_tests (TestConsoleAscii)"),
    Guard("[decisão] manter o dump é o padrão: ele só é apagado com Y, depois de uma importação conferida",
          "tools/oot3d/native_game_runtime/oot3d_switch_rom_import.cpp",
          r'if \(!failure\.empty\(\)\) \{.*?return false;\s+\}.*?if \(\*button & HidNpadButton_Y\) \{\s+try \{\s+ri::RemoveSource\(plan->Input\);',
          forbid=r'RemoveSource\((?!plan->Input\);)'),
    # --- 23/11: regerar o MM3D com 158 funções novas mudava 123 de 256 shards (hash espalha) ---
    # O conversor usa address-append (as antigas ficam no shard do manifesto anterior, as novas vão
    # para shards de acréscimo); o OoT3D segue no affinity do CMake e não pode mudar de C++.
    # Ver docs/pesquisas/2026-11-23-shards-estaveis.md.
    Guard("[decisão] títulos do conversor: shards com acréscimo, só os tocados recompilam",
          "tools/ctr/ctr_convert.py",
          r'"--shards", "256",.*?"--shard-strategy", "address-append"\]',
          "test_whole_aot_cpp (AddressAppendShardingTests)"),
    Guard("[decisão] OoT3D: a estratégia de shards do CMake fica no affinity (C++ idêntico ao de antes)",
          "CMake/oot3d/native_runtime.cmake",
          r'set\(OOT3D_WHOLE_AOT_SHARD_STRATEGY "affinity" CACHE STRING',
          "test_whole_aot_cpp (AddressShardingTests.test_other_strategies_are_byte_identical)",
          forbid=r'OOT3D_WHOLE_AOT_SHARD_STRATEGY "address'),
    # --- 30/11: janela fastmem do John portada ao MM3D (6aba1ad9: cards por página) ---
    # docs/pesquisas/2026-11-30-mm3d-fastmem.md. Os cards substituíram o contador por store.
    Guard("store cards must keep their own alias set (union of an enum class), not uint8_t",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.h",
          r'enum class GuestCardState : uint8_t \{ Clean = 0, RangeWritten = 1, Written = 2, Dirty = 3 \};\s*'
          r'union GuestCard \{\s*GuestCardState State;',
          test="oot3d_native_a32_process_tests (TestMemoryStoreCards)",
          forbid=r'\+\+mRangeGeneration;'),
    Guard("a write must mark the card of every page it covers (crossing stores mark both pages)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.h",
          r'void NoteWrite\(uint32_t address, size_t size\) noexcept \{\s*'
          r'const size_t last = \(uint64_t\{address\} \+ size - 1U\) >> PageShift;\s*'
          r'for \(size_t page = address >> PageShift; page <= last; \+\+page\)',
          test="oot3d_native_a32_process_tests (TestMemoryStoreCards)"),
    Guard("WriteGeneration must step whenever a write happened since the last observation (savestates)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'if \(TakeWrittenCards\(\)\) \{\s*__atomic_add_fetch\(&mWriteGeneration, 1U, __ATOMIC_RELAXED\);',
          test="oot3d_native_a32_process_tests (TestMemoryStoreCards), oot3d_switch_guest_window_tests (TestPageFlags)"),
    Guard("the two generations take their own card bit with an atomic and-fetch (a racing store's mark survives)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'__atomic_fetch_and\(&words\[word\], ~written, __ATOMIC_ACQ_REL\).*?'
          r'TakeCardBit\(mCards\[page\], GuestCardState::RangeWritten\)',
          test="oot3d_switch_guest_window_tests (TestPageFlags)"),
    # --- 30/11: fastmem fase 1 (c80cecf1/b0ecdc5d do John) ---
    # Absent must stay today's allocation bit for bit; phase 1 must not touch a shard-visible
    # header (the 256 shards and the PGO profile stay valid).
    Guard("fastmem window, switch absent: a region is allocated as before unless the window takes it",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'const bool windowOwner =\s+GuestWindow::Accepting\(\) &&.*?'
          r'if \(windowOwner\) GuestWindow::Reserve\(region\.Bytes, config\.BaseAddress, config\.Size\);\s+'
          r'region\.Bytes\.assign\(config\.Size, 0\);',
          test="oot3d_switch_guest_window_tests (TestAbsent), sweep of the memory tests with the window off"),
    Guard("fastmem window, switch absent: a copy assignment copies the regions as before",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'if \(GuestWindow::IsOwner\(this\)\) \{\s+CopyRegionsHome\(mRegions, other\.mRegions\);\s+'
          r'\} else \{\s+mRegions = other\.mRegions;',
          test="oot3d_switch_guest_window_tests (TestAbsent, TestRehome)"),
    Guard("fastmem window: on by default on Switch (config/fastmem_window, na pasta do produto, só desliga ou pede verify), "
          "and no process handle (emulator) keeps it off",
          "tools/oot3d/native_game_runtime/oot3d_switch_guest_window.cpp",
          r'TRIAEVUM_SWITCH_SD_ROOT "/config/fastmem_window".*?if \(file == nullptr\) \{\s+mode = Mode::On;.*?'
          r'gProcess = envGetOwnProcessHandle\(\);\s+if \(gProcess == INVALID_HANDLE\) \{'),
    Guard("fastmem window: a refused slab mapping stops every new placement (today's allocation from then on)",
          "tools/oot3d/native_game_runtime/oot3d_switch_guest_window.cpp",
          r'if \(!PlatformMapSlab\(index\)\) \{.*?gAccepting\.store\(false, std::memory_order_release\);',
          test="oot3d_switch_guest_window_tests (TestRefusedMapping)"),
    Guard("fastmem window: newlib's free never gets a window buffer",
          "tools/oot3d/native_game_runtime/oot3d_switch_guard_alloc.cpp",
          r'void __wrap__free_r\(struct _reent\* reent, void\* pointer\) \{.*?'
          r'if \(Oot3dNativeGame::GuestWindow::Contains\(pointer\)\) \{\s+'
          r'Oot3dNativeGame::GuestWindow::ReleaseAllocation\(pointer\);\s+return;'),
    # --- fastmem fase 2 (e0427212/d6854daf do John), acesso checado pela janela (ABI 5) ---
    # Um byte de flag por página guest decide se o acesso tipado termina inline em base da janela
    # + endereço; o resto vai ao caminho lento original (faltas, observadores, escritas adiadas,
    # watches e traço exatos). Imagem fora da janela aponta para a tabela que trapeia tudo.
    Guard("fastmem phase 2: a typed load completes inline only where its page's flag allows it, at window base + address",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.h",
          r'if \(value != nullptr && \(address & PageMask\) <= PageSize - sizeof\(T\) &&\s*'
          r'PageAllows\(address, kGuestPageLoadFast\)\) \[\[likely\]\] \{\s*'
          r'\*value = LoadGuestValue<T>\(mWindowBase \+ address\);\s*return true;\s*\}\s*'
          r'return ReadFastSlow<T>\(address, value, faultAddress\);',
          test="oot3d_switch_guest_window_tests (TestPageFlags), memory_lean_diff/run_store_sequence_diff.sh"),
    Guard("fastmem phase 2: a typed store completes inline only where its page's flag allows it, then marks its card",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.h",
          r'if \(\(address & PageMask\) <= PageSize - sizeof\(T\) &&\s*'
          r'PageAllows\(address, kGuestPageStoreFast\)\) \[\[likely\]\] \{\s*'
          r'StoreGuestValue<T>\(mWindowBase \+ address, value\);\s*MarkCard\(address >> PageShift\);\s*'
          r'return true;\s*\}\s*return WriteFastSlow<T>\(address, value, faultAddress\);',
          test="oot3d_switch_guest_window_tests (TestPageFlags), memory_lean_diff/run_store_sequence_diff.sh"),
    Guard("fastmem phase 2: page flags keep their own alias set (union of an enum class), not uint8_t",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.h",
          r'enum class GuestPageFlags : uint8_t \{\};\s*union GuestPageFlag \{\s*GuestPageFlags Bits;'),
    Guard("fastmem phase 2: a flag allows an access only when the page entry's own pointer is the page's window address",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'\(entry\.Read == home \? kGuestPageLoadFast : 0U\) \|\s*'
          r'\(entry\.Write == home \? kGuestPageStoreFast : 0U\)',
          test="oot3d_switch_guest_window_tests (TestPageFlags, TestConflicts), TRIAEVUM_FASTMEM_WINDOW=verify sweep"),
    Guard("fastmem phase 2, window inactive: an image outside the window points at the all-trap table",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'if \(!inWindow \|\| !mOwnPageFlags\) \{\s*'
          r'if \(mPageFlags != sNoFastPages\) mPageFlags = sNoFastPages;',
          test="oot3d_switch_guest_window_tests (TestAbsent, TestConflicts, TestRefusedMapping), sweep with the window off"),
    Guard("fastmem phase 2: a store marks its card only when it is not Dirty already (no memory-wide written mark)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.h",
          r'OOT3D_AOT_HOT void MarkCard\(size_t page\) noexcept \{\s*GuestCard& card = mCards\[page\];\s*'
          r'if \(card\.State != GuestCardState::Dirty\) \[\[unlikely\]\] \{',
          test="oot3d_switch_guest_window_tests (TestPageFlags), oot3d_native_a32_process_tests (TestMemoryStoreCards)",
          forbid=r'mWritten'),
    Guard("fastmem phase 2: the inline paths changed, so the title-module ABI is 5 (rebuild every shard)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.h",
          r'WriteObservationAbiVersion\(\) noexcept \{ return 5U; \}'),
    Guard("fastmem phase 2: the global exclusive monitor serves the single-core path too (value token, no write-generation token)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'bool NativeA32Memory::LoadExclusive\(uint32_t address, uint8_t size,\s*'
          r'uint64_t\* value, uint64_t\* token,\s*uint32_t\* faultAddress\) \{\s*'
          r'if \(token == nullptr \|\| value == nullptr\) \{',
          test="oot3d_native_a32_process_tests (TestExclusiveMonitorSingleCore, TestMemoryStoreCards)",
          forbid=r'if \(!SecondCore::Active\(\)\)|token != WriteGeneration\(\)'),
    # No MM3D o RestoreState não tem a parte do segundo núcleo do John: o reset vem antes do return.
    Guard("fastmem phase 2: every guest context switch drops the reservation, every savestate load resets the monitor",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_process.cpp",
          r'if \(selectedId != mCurrentThreadId\) \{\s*SecondCore::ClearExclusive\(\);\s*\}.*?'
          r'SecondCore::ResetExclusiveMonitor\(\);\s*return true;',
          test="oot3d_native_a32_process_tests (TestExclusiveMonitorSingleCore, TestMemoryStoreCards)"),
    Guard("fastmem no MM3D: a cópia da imagem para a janela mantém o estado do kernel de cada região (svcQueryMemory)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'void CopyRegionsHome\(Regions& target, const Regions& source\) \{.*?'
          r'copy\.KernelState = region\.KernelState;',
          test="oot3d_switch_guest_window_tests (TestMm3dLayout)"),
    Guard("fastmem phase 2: the fastmem_window log line says whether the game's image takes the window (access=window|slow)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp",
          r'process\.Memory\(\)\.InGuestWindow\(\) \? " access=window" : " access=slow"'),
    Guard("fastmem phase 2: the store-sequence diff under qemu has no guarded static (its condition variable aborts there)",
          "tools/oot3d/native_a32_runtime/memory_lean_diff/store_sequence_side.cpp",
          r'static bool active = false;\s*if \(!active\) \{\s*SEQ_MONITOR::SetActive\(true\);',
          test="memory_lean_diff/run_store_sequence_diff.sh (TARGET=switch)",
          forbid=r'static const bool active = \['),
    Guard("global exclusive monitor: STREX is a compare-and-swap under the monitor (reservation per host core)",
          "tools/oot3d/native_game_runtime/oot3d_native_a32_memory.cpp",
          r'if \(gExclusiveGranule\[processor\] != granule\) \{.*?ClearExclusiveGranule\(granule\);\s+'
          r'if \(!AtomicCompareExchangeGuest\(bytes, size, token, value\)\)',
          test="oot3d_native_a32_process_tests (TestExclusiveMonitorSingleCore, TestMemoryStoreCards)"),
    Guard("MM3D: as substituições nativas dele (guest_overrides_mm3d.json) só rodam com o perfil Mm3d ligando-as; o genérico segue desligado",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'inline CtrTitleProfile GenericTitleProfile\([^}]*?profile\.GuestOverrides = false;'
          r'.*?inline CtrTitleProfile Mm3dTitleProfile\([^}]*?profile\.GuestOverrides = true;',
          test="ctr_title_profile_tests; run_guest_override_equivalence.py --title mm3d (x86 e --qemu-aarch64)"),
    Guard("MM3D: o teste diferencial no AArch64 roda sem o Oot3dGuestFpScope (o C++ do MM3D não tem --native-vfp-aarch64)",
          "tools/oot3d/native_a32_runtime/run_guest_override_equivalence.py",
          r'"-DOOT3D_GUEST_OVERRIDE_NO_FP_SCOPE"',
          test="run_guest_override_equivalence.py --title mm3d --qemu-aarch64"),
    # --- 02/12: LTO do GCC nos shards do MM3D (pacote LTO + inline + natives) ---
    # O link LTO recompila os shards: sem -fno-fast-math ali o -ffast-math global volta para o VFP
    # gerado (mesmo motivo da guarda "Código gerado com -ffast-math"). docs/pesquisas/2026-12-02-mm3d-lto.md.
    Guard("LTO do GCC: o link que recompila os shards repete -fno-fast-math -ffp-contract=off",
          "CMake/oot3d/native_runtime.cmake",
          r'target_link_options\(oot3d_native_whole_aot INTERFACE\s+"-flto=\$\{OOT3D_WHOLE_AOT_GCC_LTO_JOBS\}"\s+'
          r'-fno-fast-math -ffp-contract=off'),
    # --- 08/12: 60 fps no MM3D (etapa 4 do plano de 24/11, com a GPU a 8,9 ms por imagem) ---
    Guard("MM3D: config/fps60 na pasta dele liga native30_interpolated a 60 (lógica a 30, intermediário interpolado)",
          "tools/oot3d/native_game_runtime/oot3d_native_game.cpp",
          r'std::ifstream\(TRIAEVUM_SWITCH_SD_ROOT "/config/fps60"\)\) \{\s+'
          r'homebrewArguments\[14\] = const_cast<char\*>\("native30_interpolated"\);\s+'
          r'homebrewArguments\[16\] = const_cast<char\*>\("60"\);',
          test="tour das pesadas com config/fps60 (interp_frames, spikes.txt)"),
    Guard("MM3D a 60: névoa dos White Boes em retângulos (UV de atlas interpolado); desenho sem coordenadas de textura conhecidas fica com os vértices do quadro atual, só no perfil do MM3D",
          "tools/oot3d/native_game_runtime/ctr_title_profile.h",
          r'profile\.GuestFrameBoundary = kMm3dGuestFrameBoundary;\s+profile\.HoldUntrackedVertexValues = true;',
          test="oot3d_native_pica_vulkan_plan_tests: a draw without known texture coordinates blended its vertex values"),
    # --- 08/12: LUT de luz de volta a um conteúdo já visto (John 5ee45f23) ---
    Guard("frontend PICA: LUT de luz já vista reaproveita o objeto e o hash (impressão XOR + memcmp), sem refazer 24 KiB",
          "tools/oot3d/native_pica_frontend/oot3d_native_pica_frontend.cpp",
          r'entry\.Fingerprint == mLutFingerprint &&\s+std::memcmp\(entry\.State->PackedEntries\.data\(\), '
          r'mLightingLuts->PackedEntries\.data\(\),.*?mLightingLuts = entry\.State;',
          test="oot3d_native_pica_frontend_tests (LUT de volta a um conteúdo já visto)"),
    # --- 08/12: uma amostra por linha apresentada na tela de cima (John 0604d730, config/deko3d_line_samples) ---
    # A 3x o alvo de cima tinha 1440x1280 (OoT3D) ou 1536x1280 (MM3D) para 720 linhas: a segunda amostra do jogo
    # era desenhada na resolução do host e a transferência tirava a média. No MM3D, metade da GPU.
    Guard("[decisão] deko3d, tela de cima: uma amostra por linha, a não ser que config/deko3d_line_samples seja 2",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_pica_pipeline.h",
          r'return c == \'2\' \? TopScreenLineSamples::Two : TopScreenLineSamples::One;\s+\}\s+'
          r'return TopScreenLineSamples::One;',
          test="oot3d_deko3d_backend_tests (TestTopScreenLineSamples)"),
    Guard("deko3d, uma amostra por linha: a política do Vulkan decide a amostragem, o X escala por ela",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_pica_pipeline.h",
          r'extent\.ScaleX = scale \* samplingX;\s+extent\.Width = ScaledExtent\(width, extent\.ScaleX\);.*?'
          r'extent\.ScaleX = scale \* alloc\.SamplingX;',
          test="oot3d_deko3d_backend_tests (TestTopScreenLineSamples)"),
    Guard("deko3d, uma amostra por linha: o filtro 2:1 da transferência vira cópia 1:1",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_pica_pipeline.h",
          r'const uint32_t collapsedH = drawn\.SamplingX < 1\.0F \? horizontalSamples : 1U;\s+'
          r'plan\.Linear = horizontalSamples / collapsedH == 2U \|\| verticalSamples == 2U;',
          test="oot3d_deko3d_backend_tests (TestTopScreenLineSamples)"),
    Guard("deko3d, uma amostra por linha: alvos e resolução dinâmica mantêm a amostragem da alocação",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_targets.cpp",
          r'PicaTargetSamplingX\(key\.Width, key\.Height, mScale, mLines\)\);.*?'
          r'target\.Extent = PlanPicaDynamicExtent\(key\.Width, key\.Height, desired, target\.Alloc\);',
          test="oot3d_deko3d_backend_tests (TestTopScreenLineSamples)"),
    Guard("deko3d, uma amostra por linha: viewport, scissor e bordas alargadas em X usam ScaleX",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'scaleX, scale, target\.Extent\.Width, target\.Extent\.Height\);.*?'
          r'const auto edgeX = \[&\]\(float native\) \{ return static_cast<int32_t>\(std::lround\(native \* scaleX\)\); \};',
          test="oot3d_deko3d_backend_tests (TestTopScreenLineSamples)",
          forbid=r'native \* scale\)\)'),
    Guard("deko3d, uma amostra por linha: o alvo de 512x400 do MM3D conta como a cena de cima (480 em potência de 2)",
          "runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_pica_pipeline.h",
          r'if \(height == kTopScreenPhysicalHeight && width == std::bit_ceil\(kTopScreenPhysicalWidth\)\) \{\s+'
          r'width = kTopScreenPhysicalWidth;',
          test="oot3d_deko3d_backend_tests (TestTopScreenLineSamplesMm3d)"),
    Guard("deko3d, uma amostra por linha: a opção lê config/deko3d_line_samples na pasta do título",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_draw.cpp",
          r'ReadFirstLine\(TRIAEVUM_SWITCH_SD_ROOT "/config/deko3d_line_samples"\)'),
    # --- 04/12: memória e pré-decodificação de textura do deko3d (John, 7e0d1c56/e5ae18ae, sem a tela dividida) ---
    # Um dkMemBlockCreate por textura custava ~0,9 ms no console (54 num quadro = 46 ms); a eviction não
    # esquecia o conteúdo no cache de pré-decodificação, então textura que saiu e voltou era decodificada
    # na render thread (~6 ms cada).
    Guard("deko3d: imagens de até 4 MiB vão para os blocos de 16 MiB compartilhados (PicaTextureArena), não um bloco cada",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_resources.cpp",
          r'if \(size <= kArenaMaxImageBytes\) \{\s+auto place = mArena\.Allocate\(.*?'
          r'mDevice->MakeBlock\(kArenaChunkBytes, DkMemBlockFlags_GpuCached \| DkMemBlockFlags_Image,',
          "oot3d_deko3d_backend_tests (TestTextureArena)"),
    Guard("deko3d: a eviction solta o conteúdo no cache de pré-decodificação (Release), que volta a ser decodificado adiantado",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_resources.cpp",
          r'void PicaResources::Evict\(\) \{.*?ReleaseContent\(found->second\);\s+Destroy\(found->second\);',
          "oot3d_pica_texture_predecode_tests (Hold/Release)"),
    Guard("deko3d: a segunda textura do mesmo conteúdo no quadro reusa os mips (PicaRecentDecodes) antes do cache e da decodificação",
          "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_resources.cpp",
          r'auto decoded = mRecentDecodes\.Find\(content\);.*?SharedPicaPredecodeCache\(\);\s+'
          r'decoded = predecoded\.Take\(content\);.*?mRecentDecodes\.Remember\(content, decoded\);',
          "oot3d_pica_texture_predecode_tests (decodificações recentes)"),
]

# Substituições nativas com VFP que custam mais que a tradução: precisam continuar
# desligadas até alguém medir de novo (FPSCR do guest, 2026-10-18).
DISABLED_OVERRIDES = {"0x003727F0", "0x003325F0", "0x0036E168", "0x00372070", "0x002CDE90"}


def check_guard(guard: Guard) -> str | None:
    path = ROOT / guard.path
    if not path.exists():
        return f"arquivo sumiu: {guard.path}"
    text = path.read_text(encoding="utf-8", errors="replace")
    if not re.search(guard.pattern, text, re.S):
        return f"correção não encontrada em {guard.path}"
    if guard.forbid and re.search(guard.forbid, text, re.S):
        return f"padrão proibido voltou em {guard.path}"
    return None


def check_overrides() -> str | None:
    path = ROOT / "tools/oot3d/native_a32_runtime/guest_overrides.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    entries = data if isinstance(data, list) else next(
        value for value in data.values() if isinstance(value, list))
    disabled = {entry["entry"] for entry in entries if entry.get("disabled")}
    missing = sorted(DISABLED_OVERRIDES - disabled)
    if missing:
        return "substituições VFP religadas sem medição: " + ", ".join(missing)
    return None


# Literal da pasta do OoT3D no SD fora da macro do produto: o NRO do MM3D
# gravaria na pasta do Zelda. Só ficam o argv padrão do OoT3D (bloco #else de
# oot3d_native_game.cpp) e a pasta de save DO OoT3D (constante semântica).
SD_ROOT_LITERAL_ALLOWED = {
    "tools/oot3d/native_game_runtime/oot3d_native_game.cpp": 7,
    "tools/oot3d/native_game_runtime/oot3d_native_a32_ctr_save_safety.h": 1,
    # o padrão da macro (OoT3D)
    "runtime/three_ds_recomp/include/fast/switch_sd_root.h": 1,
}


def check_sd_root_literals() -> str | None:
    literal = re.compile(r'"[^"\n]*(?:sdmc:)?/switch/oot3dre')
    found = {}
    for top in ("runtime", "tools"):
        for path in (ROOT / top).rglob("*"):
            if path.suffix not in (".cpp", ".h") or path.name.endswith("_tests.cpp"):
                continue
            count = 0
            for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
                if line.lstrip().startswith("//"):
                    continue
                count += len(literal.findall(line.split("//")[0] if line.count('"') % 2 == 0 else line))
            if count:
                found[path.relative_to(ROOT).as_posix()] = count
    extra = {name: count for name, count in found.items()
             if count > SD_ROOT_LITERAL_ALLOWED.get(name, 0)}
    if extra:
        return "literal da pasta do OoT3D fora de TRIAEVUM_SWITCH_SD_ROOT: " + ", ".join(
            f"{name} ({count})" for name, count in sorted(extra.items()))
    return None


def main() -> int:
    if "--list" in sys.argv:
        for guard in GUARDS:
            print(f"- {guard.bug}\n    {guard.path}" + (f"\n    teste: {guard.test}" if guard.test else ""))
        return 0
    failures = 0
    for guard in GUARDS:
        error = check_guard(guard)
        print(("FAIL " if error else "ok   ") + guard.bug + (f"\n     {error}" if error else ""))
        failures += error is not None
    error = check_overrides()
    print(("FAIL " if error else "ok   ") + "5 substituições VFP seguem desligadas"
          + (f"\n     {error}" if error else ""))
    failures += error is not None
    error = check_sd_root_literals()
    print(("FAIL " if error else "ok   ") + "pasta do SD só pela macro do produto (fora o argv e o save do OoT3D)"
          + (f"\n     {error}" if error else ""))
    failures += error is not None
    print(f"{len(GUARDS) + 2 - failures}/{len(GUARDS) + 2} guardas ok")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
