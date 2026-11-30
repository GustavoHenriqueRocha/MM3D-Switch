#pragma once

// Majora's Mask 3D no console: a camada de RomFS da tela única (romfs-layer/)
// e a fonte HD (font_coverage.zip) montadas no Switch a partir dos arquivos do
// próprio jogador, sem nada do jogo, do dekui ou do Restoration no zip do port.
//
// - Camada: os layouts do jogo importado (game/romfs.bin, com os mods de RomFS
//   por cima, como o jogo os vê) e os três do HD HUD do Project Restoration
//   (Joker.Main.New.gar, Joker.Main.Play.gar e Joker.mfpj do
//   mm3d_big_screen_layout_779512b.7z, que o jogador baixa da página oficial
//   do HD HUD e extrai), com as edições do setup do dekui. Porte em C++ de
//   titles/mm3d/dekui/setup/prepare_romfs_layer.py (transform),
//   dekui_gar.py (restore_actions, stop_map_slides) e
//   preparar_camada_ptbr.py (GPL-2.0-or-later, do tgacquin/mm3d-dekui pelo
//   port do upstream), com o Hud2 no quadro nativo de 400 (hud_16_9 = false).
//   Toda entrada e toda saída é conferida pelas impressões de
//   impressoes-ptbr.json (só hashes; tabela em mm3d_console_assets.cpp,
//   conferida contra o JSON por test_mm3d_console_assets.py): nada é escrito
//   se um hash não bate.
// - Fonte HD: a message/ltn16.gzf do jogo com a ltn16.qbf HD do mod
//   "OoT3D: Single Screen Experience" (GameBanana 695893, CC BY-NC-ND 4.0, o
//   mesmo que o NRO do OoT3D baixa), que o jogador copia para o SD. Porte em
//   C++ de tools/oot3d/ptbr/fonte_hd_mm3d.py (do forge-assets/src/mm3d_font.rs
//   do upstream) e de qbf_font.py; mesmo manifesto e mesmas folhas.
//
// Só C++ padrão e libzip (compila no host; testes em mm3d_console_assets_tests).

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::Mm3dConsoleAssets {

using Bytes = std::vector<std::uint8_t>;

class AssetError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

[[nodiscard]] std::string Sha256Hex(std::span<const std::uint8_t> data);

// ---- RomFS: arquivos por caminho (nível 3), com os mods por cima ----

// Uma RomFS nível 3 dentro de um arquivo (game/romfs.bin a partir de 0x1000).
class RomFsFiles {
public:
    RomFsFiles(std::filesystem::path image, std::uint64_t offset, std::uint64_t size);
    // nullopt quando o caminho não existe; lança AssetError em RomFS inválida
    // ou arquivo maior que maxBytes.
    [[nodiscard]] std::optional<Bytes> Read(std::string_view path, std::uint64_t maxBytes = 64ULL << 20) const;

private:
    std::filesystem::path mImage;
    std::uint64_t mOffset, mSize;
    Bytes mDirectories, mFiles;
    std::uint64_t mData = 0;
};

using FileReader = std::function<std::optional<Bytes>(std::string_view path)>;

// A RomFS como o jogo a vê: o último mod (mods/<nome>/romfs, na ordem de
// FindRomFsModLayers) que tem o arquivo vence; senão, a RomFS do título.
[[nodiscard]] FileReader GameView(const RomFsFiles& romfs, std::vector<std::filesystem::path> modLayers);
// Arquivos de uma pasta pelo caminho relativo (a pasta extraída do HD HUD).
[[nodiscard]] FileReader DirectoryView(std::filesystem::path directory);

// ---- Edições do setup do dekui (dekui_gar.py / prepare_romfs_layer.py) ----

[[nodiscard]] Bytes RestoreActions(std::span<const std::uint8_t> original, std::span<const std::uint8_t> modified);
// → (arquivo, quantos floats mudaram)
[[nodiscard]] std::pair<Bytes, int> StopMapSlides(std::span<const std::uint8_t> data);
// transform(name, source, original_play, widescreen=False) do prepare_romfs_layer.py.
[[nodiscard]] Bytes Transform(std::string_view name, std::span<const std::uint8_t> source,
                              std::span<const std::uint8_t> originalPlay);

struct LayerFile {
    const char* Output;        // caminho na RomFS (na camada)
    bool FromRestoration;      // entrada do HD HUD (senão, do jogo)
    const char* Input;         // caminho da entrada
    const char* InputSha256;
    const char* OutputSha256;
    std::uint64_t Size;
};

struct LayerFingerprints {
    std::span<const LayerFile> Files;
    const char* OriginalActionSha256; // layout/Joker.Main.Play.gar do jogo
};

// As impressões do EUR Rev 1 com o PT-BR por baixo (impressoes-ptbr.json,
// hud_16_9 = false): os 6 arquivos da camada (as fontes de reedição do dekui,
// *.mm3d-*-source, ficam fora dela e não são montadas).
[[nodiscard]] LayerFingerprints DekuiLayerFingerprints();

// Os arquivos da camada {caminho: bytes}, todos conferidos; lança AssetError
// citando a entrada ou a saída que não bate.
[[nodiscard]] std::map<std::string, Bytes> PrepareDekuiLayer(const FileReader& game, const FileReader& restoration,
                                                             const LayerFingerprints& fingerprints);

// Grava a camada em `layer` (que não pode existir) por uma pasta .partial ao
// lado, renomeada no fim.
void WriteDirectoryAtomically(const std::map<std::string, Bytes>& files, const std::filesystem::path& layer);

// ---- Fonte HD (fonte_hd_mm3d.py / qbf_font.py) ----

inline constexpr const char* kFontGzfPath = "message/ltn16.gzf"; // na RomFS do jogo
inline constexpr const char* kHdQbfSha256 = "8b83e081f721c6e1842b0a9cd90b71a3fb2849674d2b1040f3dc5c3221594169";
inline constexpr const char* kHdQbfZipSuffix = "/EUR/Emulator/load/mods/0004000000033600/romfs/message/eu/ltn16.qbf";

struct FontCoverage {
    std::map<std::string, Bytes> Entries; // nome no zip -> bytes, na ordem do Python abaixo
    std::vector<std::string> Order;
    std::string Manifest;                 // manifest.json, o mesmo texto do json.dumps do Python
    int ReplacedCells = 0;
    std::uint32_t NativeCharacters = 0;
};

[[nodiscard]] FontCoverage PrepareFontCoverage(std::span<const std::uint8_t> gzf, std::span<const std::uint8_t> qbf);
// Grava o zip (entradas sem compressão) por um .partial e renomeia.
void WriteFontCoverageZip(const FontCoverage& coverage, const std::filesystem::path& path);
// A ltn16.qbf HD EUR de um zip do Single Screen Experience (3.0, 3.2.1, 3.2.2),
// só se o SHA-256 for o conferido (kHdQbfSha256); nullopt sem a entrada.
[[nodiscard]] std::optional<Bytes> ReadHdQbfFromZip(const std::filesystem::path& zip, std::string* why = nullptr);

} // namespace Oot3dNativeGame::Mm3dConsoleAssets
