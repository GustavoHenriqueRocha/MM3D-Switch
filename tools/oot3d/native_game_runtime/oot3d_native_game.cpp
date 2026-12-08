#include "oot3d_interior_sun_prebuild.h"
#include <cstdlib>
#include "oot3d_game_language.h"
#include <array>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#include "fast/switch_sd_root.h"

#if defined(__SWITCH__) || defined(__ANDROID__)
#include <SDL.h>
#endif

#include "oot3d_demo_host_context.h"
#if defined(__ANDROID__)
#include "android_host.h"
#endif
#include "oot3d_native_game_bootstrap.h"
#include "oot3d_native_game_launch_profile.h"
#include "triaevum_product_info.h"
#include "oot3d_native_a32_window.h"
#if defined(OOT3D_REQUIRE_WHOLE_AOT_PLUGIN_V2)
#include "oot3d_native_direct_aot.h"
#include "triaevum_title_plugin_loader.h"
#endif

#if defined(__SWITCH__)
#include "oot3d_whole_aot_gcov.h"
#include "oot3d_native_status_file.h"
#include "oot3d_switch_rom_import.h"
#include "oot3d_romfs_mod_layers.h"
#if defined(TRIAEVUM_SWITCH_PRODUCT_MM3D)
#include "mm3d_switch_console_assets.h"
#endif
void PlaceSwitchMainThread(); // oot3d_switch_threads.cpp
#endif

namespace {

#if defined(__SWITCH__)
// Pelo escritor do boot-status.txt do processo (oot3d_native_status_file.h):
// um heartbeat ainda na fila da thread de serviço é descartado, nunca escrito
// por cima de completed/failed.
void WriteSwitchBootStatus(const char* status, const std::string& detail = {}) {
    std::string text = std::string("status=") + status + '\n' +
                       "whole_aot_functions=12419\n"
                       "host_boundaries=3\n"
                       "residual_a32=0\n";
    if (!detail.empty()) {
        text += "detail=" + detail + '\n';
    }
    (void)Oot3dNativeGame::SwitchBootStatusFile().WriteNow(text);
}
#endif

void SetRendererEnvironment(const char* name,
                            const std::filesystem::path& value) {
    if (value.empty())
        return;
#ifdef _WIN32
    if (_wputenv_s(std::filesystem::path(name).c_str(), value.c_str()) != 0)
#else
    if (setenv(name, value.string().c_str(), 1) != 0)
#endif
        throw std::runtime_error(std::string("could not set ") + name);
}

void ConfigurePicaAotShaders(const Oot3dNativeGameLaunch& launch) {
    SetRendererEnvironment("TRIAEVUM_RENDERER_CACHE_DIR", launch.RendererCacheDirectory);
    SetRendererEnvironment("TRIAEVUM_WATER_TEXTURE_CATALOG", launch.WaterTextureCatalogPath);
    SetRendererEnvironment("TRIAEVUM_SCENE_LIGHT_CATALOG", launch.SceneLightCatalogPath);
    SetRendererEnvironment("OOT3D_PICA_AOT_SHADER_PACK",
                           launch.PicaAotShaderPackPath);
    SetRendererEnvironment("OOT3D_PICA_EFFECTIVE_SHADER_INVENTORY",
                           launch.PicaEffectiveShaderInventoryPath);
    SetRendererEnvironment("OOT3D_PICA_PIPELINE_INVENTORY",
                           launch.PicaPipelineInventoryPath);
    SetRendererEnvironment("OOT3D_PICA_PIPELINE_MANIFEST",
                           launch.PicaPipelineManifestPath);
    if (launch.PicaAotShaderStrict) {
#ifdef _WIN32
        if (_putenv_s("OOT3D_PICA_AOT_SHADER_STRICT", "1") != 0)
#else
        if (setenv("OOT3D_PICA_AOT_SHADER_STRICT", "1", 1) != 0)
#endif
            throw std::runtime_error(
                "could not enable strict PICA AOT shaders");
    }
    if (launch.PicaPipelinePrewarm) {
#ifdef _WIN32
        if (_putenv_s("OOT3D_PICA_PIPELINE_PREWARM", "1") != 0)
#else
        if (setenv("OOT3D_PICA_PIPELINE_PREWARM", "1", 1) != 0)
#endif
            throw std::runtime_error(
                "could not enable PICA pipeline prewarm");
    }
}

struct NativeGameArguments {
    std::vector<std::string> Storage;
    std::vector<char*> Pointers;
};

NativeGameArguments PrepareNativeGameArguments(int argc, char** argv) {
    NativeGameArguments prepared;
    std::filesystem::path profilePath;
    int commandLineStart = argc;

    if (argc <= 1) {
        profilePath = Oot3dNativeGame::DefaultNativeGameLaunchProfilePath(
            argc > 0 ? argv[0] : "oot3d_native_game");
        commandLineStart = argc;
    } else if (std::string_view(argv[1]) == "--launch-profile") {
        if (argc <= 2) {
            throw std::runtime_error("--launch-profile requires a path");
        }
        profilePath = argv[2];
        commandLineStart = 3;
    } else {
        return prepared;
    }

    prepared.Storage.emplace_back(
        argc > 0 ? argv[0] : "oot3d_native_game");
    auto profileArguments =
        Oot3dNativeGame::LoadNativeGameLaunchProfile(profilePath);
    prepared.Storage.insert(prepared.Storage.end(),
                            std::make_move_iterator(profileArguments.begin()),
                            std::make_move_iterator(profileArguments.end()));
    for (int index = commandLineStart; index < argc; ++index) {
        prepared.Storage.emplace_back(argv[index]);
    }
    prepared.Pointers.reserve(prepared.Storage.size());
    for (auto& argument : prepared.Storage) {
        prepared.Pointers.push_back(argument.data());
    }
    std::cout << "Using native game launch profile: "
              << std::filesystem::absolute(profilePath).lexically_normal()
              << '\n';
    return prepared;
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc >= 2 && std::string_view(argv[1]) == "--prebuild-interior-sun")
            return Oot3dNativeGame::InteriorSunToolMain(argc, argv);
#if defined(__ANDROID__)
        InitializeAndroidGameHost();
#endif
#if defined(OOT3D_REQUIRE_WHOLE_AOT_PLUGIN_V2)
        if (argc == 3 && std::string_view(argv[1]) == "--verify-title-plugin") {
            Oot3dNativeGame::ConfigureTitlePlugin(argv[2]);
            if (!Oot3dNativeGame::Oot3dWholeAotPluginV2Available())
                throw std::runtime_error("Selected title plugin does not expose a valid whole-AOT ABI v2");
            WriteTriAevumProductInfo(std::cout);
            return 0;
        }
#endif
        if (argc == 3 && std::string_view(argv[1]) == "--game-language-info") {
            std::cout << Oot3dNativeGame::GameLanguageDocument(
                Oot3dNativeGame::DetectGameLanguages(argv[2])).dump() << '\n';
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--product-info") {
            WriteTriAevumProductInfo(std::cout);
            return 0;
        }
        Oot3dNativeGameLaunch launch;
        NativeGameArguments preparedArguments;
#if defined(__SWITCH__)
        PlaceSwitchMainThread();
        Oot3dNativeGame::Oot3dWholeAotGcovInitialize();
        // Primeiro início: monta o game/ a partir do dump decriptado do
        // jogador antes que qualquer coisa leia o manifesto ou a RomFS. Só
        // no lançamento padrão (sem argumentos), na pasta do produto; um
        // lançamento com argumentos próprios (outro título, testes) não passa
        // por aqui. Cada produto aceita só as receitas do seu título (o do
        // OoT3D, as do OoT3D; o do MM3D, a do EUR Rev 1).
        if (argc <= 1) {
            if (!Oot3dNativeGame::RunSwitchRomImport())
                return 0;
#if defined(TRIAEVUM_SWITCH_PRODUCT_MM3D)
            // A camada do dekui e a fonte HD saem dos arquivos do jogador.
            Oot3dNativeGame::PrepareMm3dConsoleAssets();
#endif
        }
        // A Mesa built with its Horizon disk cache (see docs) stores compiled
        // GLSL and nvc0 code here; the stock devkitPro Mesa ignores these.
        setenv("MESA_SHADER_CACHE_DIR", TRIAEVUM_SWITCH_SD_ROOT "/mesacache", 0);
        setenv("MESA_GLSL_CACHE_MAX_SIZE", "128M", 0);
        // SDL's positional face-button convention is useful for portable PC
        // layouts, but the Switch build should follow the labels printed on
        // Joy-Con and Pro Controllers: A is A, B is B, and so on.
        SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "1");
        launch.ControlConfig = Oot3dNativeGame::NativeControlPreset(
            Oot3dNativeGame::NativeControlProfile::Controller);
#if defined(TRIAEVUM_SWITCH_PRODUCT_MM3D)
        // MM3D (CMake TRIAEVUM_SWITCH_PRODUCT=mm3d), na pasta dele: perfil de
        // título MM3D (ctr_title_profile.h), sem o TopScreen (só OoT3D) e no
        // ritmo do console, 30 nativo sem interpolação (a do OoT3D é presa
        // aos PCs dele; o upstream também roda o MM3D assim,
        // titles/mm3d/adapter/mm3d_frame_pacing.h). config/fps60 (08/12): a
        // lógica fica a 30 e a interpolação genérica do PICA faz o quadro do
        // meio, como no OoT3D (plano 2026-11-24-mm3d-60fps-plano.md). Com a
        // tela única (mm3d-dekui + Restoration), os mods de RomFS do jogador
        // (o PT-BR em mods/ptbr) e a camada de RomFS da tela única por cima.
        std::array<char*, 22> homebrewArguments{
            argc > 0 ? argv[0] : const_cast<char*>("mm3d_native_game.nro"),
            const_cast<char*>("--a32-process-manifest"),
            const_cast<char*>(
                TRIAEVUM_SWITCH_SD_ROOT "/game/oot3d_native_process_manifest.json"),
            const_cast<char*>("--resource-root"),
            const_cast<char*>(TRIAEVUM_SWITCH_SD_ROOT "/resources.o2r"),
            const_cast<char*>("--renderer"),
            const_cast<char*>("opengl"),
            const_cast<char*>("--save-data"),
            const_cast<char*>(TRIAEVUM_SWITCH_SD_ROOT "/savedata"),
            const_cast<char*>("--ui-profile"),
            const_cast<char*>("oot3d"),
            const_cast<char*>("--controls-config"),
            const_cast<char*>(
                TRIAEVUM_SWITCH_SD_ROOT "/config/oot3d_controls.json"),
            const_cast<char*>("--gameplay-timing"),
            const_cast<char*>("native30_no_interpolation"),
            const_cast<char*>("--presentation-rate"),
            const_cast<char*>("30"),
            const_cast<char*>("--mm3d-single-screen"),
            const_cast<char*>("--romfs-mods"),
            const_cast<char*>(TRIAEVUM_SWITCH_SD_ROOT "/mods"),
            const_cast<char*>("--title-romfs-layer"),
            const_cast<char*>(TRIAEVUM_SWITCH_SD_ROOT "/romfs-layer"),
        };
        // Pares opcionais, nesta ordem: os mods (config/no_romfs_mods desliga;
        // sem a pasta, nada) e a camada da tela única (montada no console a
        // partir do jogo e do HD HUD do Restoration; sem a pasta, o jogo abre
        // com a tela única e os menus do dekui sem os layouts dele).
        if (std::ifstream(TRIAEVUM_SWITCH_SD_ROOT "/config/fps60")) {
            homebrewArguments[14] = const_cast<char*>("native30_interpolated");
            homebrewArguments[16] = const_cast<char*>("60");
        }
        std::size_t homebrewArgumentCount = homebrewArguments.size() - 4;
        std::error_code layerError;
        const auto keepPair = [&](std::size_t at, bool keep) {
            if (!keep) return;
            homebrewArguments[homebrewArgumentCount++] = homebrewArguments[at];
            homebrewArguments[homebrewArgumentCount++] = homebrewArguments[at + 1];
        };
        keepPair(homebrewArguments.size() - 4,
                 Oot3dNativeGame::ReadRomFsModsEnabled(TRIAEVUM_SWITCH_SD_ROOT "/config") &&
                     std::filesystem::is_directory(TRIAEVUM_SWITCH_SD_ROOT "/mods", layerError));
        keepPair(homebrewArguments.size() - 2,
                 std::filesystem::is_directory(TRIAEVUM_SWITCH_SD_ROOT "/romfs-layer", layerError));
#else
        std::array<char*, 21> homebrewArguments{
            argc > 0 ? argv[0] : const_cast<char*>("oot3d_native_game.nro"),
            const_cast<char*>("--a32-process-manifest"),
            const_cast<char*>(
                "sdmc:/switch/oot3dre/game/oot3d_native_process_manifest.json"),
            const_cast<char*>("--resource-root"),
            const_cast<char*>("sdmc:/switch/oot3dre/resources.o2r"),
            const_cast<char*>("--renderer"),
            const_cast<char*>("opengl"),
            const_cast<char*>("--save-data"),
            const_cast<char*>("sdmc:/switch/oot3dre/savedata"),
            const_cast<char*>("--ui-profile"),
            const_cast<char*>("topscreen"),
            const_cast<char*>("--topscreen-config"),
            const_cast<char*>(
                "sdmc:/switch/oot3dre/config/topscreen_ui.json"),
            const_cast<char*>("--topscreen-texture-overrides"),
            const_cast<char*>(
                "sdmc:/switch/oot3dre/config/atlas_overrides.o3tu"),
            const_cast<char*>("--controls-config"),
            const_cast<char*>(
                "sdmc:/switch/oot3dre/config/oot3d_controls.json"),
            const_cast<char*>("--gameplay-timing"),
            const_cast<char*>("native30_no_interpolation"),
            const_cast<char*>("--presentation-rate"),
            const_cast<char*>("30"),
        };
        // config/fps60: game logic stays at 30 steps per second and the
        // runtime interpolates an extra frame between steps (60 Hz output).
        // Doubles the GPU and render-thread work; pair it with a lower
        // config/resolution_scale.
        if (std::ifstream("sdmc:/switch/oot3dre/config/fps60")) {
            homebrewArguments[18] = const_cast<char*>("native30_interpolated");
            homebrewArguments[20] = const_cast<char*>("60");
        }
        const std::size_t homebrewArgumentCount = homebrewArguments.size();
#endif
        if (argc <= 1) {
            argc = static_cast<int>(homebrewArgumentCount);
            argv = homebrewArguments.data();
        }
#else
        preparedArguments = PrepareNativeGameArguments(argc, argv);
        if (!preparedArguments.Pointers.empty()) {
            argc = static_cast<int>(preparedArguments.Pointers.size());
            argv = preparedArguments.Pointers.data();
        }
#endif
#if defined(OOT3D_REQUIRE_WHOLE_AOT_PLUGIN_V2)
        std::vector<char*> runtimeArguments;
        bool pluginSelected = false;
        for (int index = 0; index < argc; ++index) {
            if (std::string_view(argv[index]) == "--title-plugin") {
                if (pluginSelected || index + 1 == argc)
                    throw std::runtime_error("--title-plugin requires exactly one path");
                Oot3dNativeGame::ConfigureTitlePlugin(argv[++index]);
                pluginSelected = true;
            } else {
                runtimeArguments.push_back(argv[index]);
            }
        }
        argc = static_cast<int>(runtimeArguments.size());
        argv = runtimeArguments.data();
#endif
        if (!ParseOot3dNativeGameArgs(argc, argv, launch)) {
            PrintOot3dNativeGameUsage();
            return 2;
        }

#if defined(OOT3D_REQUIRE_WHOLE_AOT_PLUGIN_V2)
        if (!Oot3dNativeGame::Oot3dWholeAotPluginV2Available()) {
            throw std::runtime_error(
                "the packaged whole-AOT ABI-v2 title module is missing or incompatible "
                "(memory visibility ABI 2 required); install a matching runtime/title package");
        }
#endif
#if defined(__SWITCH__)
        WriteSwitchBootStatus("launching");
#endif
        ConfigurePicaAotShaders(launch);
#ifdef OOT3D_NATIVE_A32_WINDOW_AVAILABLE
        RunOot3dNativeA32Window(launch);
        ClearLaunchMarkerForDemo();
        // The A32 window owns objects that refer back to the host context.
        // Destroy those locals on return before tearing the context down.
        DestroyContextForDemo();
#if defined(__SWITCH__)
        WriteSwitchBootStatus("completed");
#endif
        return 0;
#else
        throw std::runtime_error(
            "native A32 window runtime is unavailable in this build");
#endif
    } catch (const std::exception& ex) {
        std::cerr << "oot3d_native_game: " << ex.what() << '\n';
#if defined(__SWITCH__)
        WriteSwitchBootStatus("failed", ex.what());
#endif
        LogFatalErrorForDemo(ex.what());
        DestroyContextForDemo();
        return 1;
    }
}
