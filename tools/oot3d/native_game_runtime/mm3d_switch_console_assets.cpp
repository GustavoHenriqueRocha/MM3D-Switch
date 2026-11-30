#include "mm3d_switch_console_assets.h"

#include "mm3d_console_assets.h"
#include "oot3d_romfs_mod_layers.h"
#include "fast/switch_sd_root.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace Oot3dNativeGame {
namespace {

namespace fs = std::filesystem;
namespace ca = Mm3dConsoleAssets;

constexpr const char* kRoot = TRIAEVUM_SWITCH_SD_ROOT;

void Log(const std::string& line) {
    std::error_code error;
    fs::create_directories(std::string(kRoot) + "/logs", error);
    std::ofstream(std::string(kRoot) + "/logs/mm3d_assets.txt", std::ios::app) << line << '\n';
}

bool Exists(const fs::path& path) {
    std::error_code error;
    return fs::exists(path, error);
}

// restoration/romfs (como o 7z extrai) ou restoration/ direto.
std::optional<fs::path> RestorationRoot() {
    const fs::path base = std::string(kRoot) + "/restoration";
    for (const fs::path& root : {base / "romfs", base}) {
        std::error_code error;
        if (fs::is_regular_file(root / "layout/Joker.Main.New.gar", error)) return root;
    }
    return std::nullopt;
}

std::optional<ca::Bytes> HdQbf() {
    const fs::path folder = std::string(kRoot) + "/singlescreen";
    std::error_code error;
    const fs::path loose = folder / "ltn16.qbf";
    if (fs::is_regular_file(loose, error) && fs::file_size(loose, error) < (32U << 20)) {
        std::ifstream file(loose, std::ios::binary);
        ca::Bytes data((std::istreambuf_iterator<char>(file)), {});
        if (ca::Sha256Hex(data) == ca::kHdQbfSha256) return data;
        Log("singlescreen/ltn16.qbf não é a EUR conferida do Single Screen Experience");
    }
    std::vector<fs::path> zips;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
        if (it->path().extension() == ".zip") zips.push_back(it->path());
    std::sort(zips.begin(), zips.end());
    for (const fs::path& zip : zips) {
        std::string why;
        if (auto data = ca::ReadHdQbfFromZip(zip, &why)) return data;
        Log(zip.filename().string() + ": " + why);
    }
    return std::nullopt;
}

} // namespace

void PrepareMm3dConsoleAssets() {
    const std::string root = kRoot;
    if (Exists(root + "/config/no_mm3d_assets")) return;
    const fs::path romfsPath = root + "/game/romfs.bin";
    const fs::path layerPath = root + "/romfs-layer";
    const fs::path fontPath = root + "/font_coverage.zip";
    const bool needLayer = !Exists(layerPath), needFont = !Exists(fontPath);
    if ((!needLayer && !needFont) || !Exists(romfsPath)) return;
    try {
        std::error_code error;
        const auto size = fs::file_size(romfsPath, error);
        if (error || size <= 0x1000) throw ca::AssetError("game/romfs.bin ilegível");
        const ca::RomFsFiles romfs(romfsPath, 0x1000, size - 0x1000);
        const auto mods = ReadRomFsModsEnabled(root + "/config") ? FindRomFsModLayers(root + "/mods")
                                                                 : std::vector<fs::path>{};
        const auto game = ca::GameView(romfs, mods);
        if (needLayer) {
            if (const auto restoration = RestorationRoot()) {
                try {
                    const auto files = ca::PrepareDekuiLayer(game, ca::DirectoryView(*restoration),
                                                             ca::DekuiLayerFingerprints());
                    ca::WriteDirectoryAtomically(files, layerPath);
                    Log("romfs-layer montada: " + std::to_string(files.size()) + " arquivos");
                } catch (const std::exception& e) {
                    Log(std::string("romfs-layer não montada: ") + e.what());
                }
            } else {
                Log("romfs-layer não montada: falta o HD HUD do Restoration em " + root +
                    "/restoration/ (conteúdo do mm3d_big_screen_layout_779512b.7z)");
            }
        }
        if (needFont) {
            if (auto qbf = HdQbf()) {
                try {
                    const auto gzf = game(ca::kFontGzfPath);
                    if (!gzf) throw ca::AssetError(std::string("o jogo não tem ") + ca::kFontGzfPath);
                    const auto font = ca::PrepareFontCoverage(*gzf, *qbf);
                    ca::WriteFontCoverageZip(font, fontPath);
                    Log("font_coverage.zip montada: " + std::to_string(font.ReplacedCells) + " células");
                } catch (const std::exception& e) {
                    Log(std::string("font_coverage.zip não montada: ") + e.what());
                }
            } else {
                Log("font_coverage.zip não montada: falta o zip do Single Screen Experience em " + root +
                    "/singlescreen/");
            }
        }
    } catch (const std::exception& e) {
        Log(std::string("tela única: ") + e.what());
    }
}

} // namespace Oot3dNativeGame
