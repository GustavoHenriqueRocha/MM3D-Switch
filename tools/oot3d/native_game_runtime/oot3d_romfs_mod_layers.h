#pragma once

// Mods de RomFS como camadas de pasta: os arquivos que o jogador põe em
// <pasta do produto>/mods/<nome>/romfs/ ficam por cima da RomFS do título, no
// caminho da RomFS (mods/ptbr/romfs/message/eu/eus.gmsg troca
// message/eu/eus.gmsg). No MM3D é assim que o PT-BR entra (o zip de release
// leva mods/ptbr/) por cima do game/romfs.bin importado do cartucho.
//
// Neutro quanto ao título: não há tradução de nomes USA -> EUR (a do OoT3D, em
// oot3d_romfs_mods.h da linha do OoT3D, é presa aos caminhos dele) nem O3RO; as
// camadas são as de oot3d_native_a32_romfs_layers.h (os dados são lidos da
// imagem e da pasta quando o jogo lê, nada é copiado nem gravado no game/).
//
// - Ordem: pasta pelo nome (std::filesystem::path <); um mod posterior vence.
// - A camada do título (a tela única do MM3D, romfs-layer/) vai por último e
//   vence todos os mods: os layouts dela são conferidos por hash ao serem
//   preparados e o dekui conta com eles.
// - Só pastas mods/<nome>/romfs que são pastas; link simbólico fica de fora.
// - config/no_romfs_mods (o mesmo nome da opção do OoT3D) desliga.

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <vector>

namespace Oot3dNativeGame {

inline constexpr const char *kRomFsModsOffConfigName = "no_romfs_mods";

inline bool ReadRomFsModsEnabled(const std::filesystem::path &config) {
  std::error_code error;
  return !std::filesystem::exists(config / kRomFsModsOffConfigName, error);
}

// As pastas mods/<nome>/romfs, ordenadas pelo nome do mod.
inline std::vector<std::filesystem::path> FindRomFsModLayers(const std::filesystem::path &modsDirectory) {
  std::vector<std::filesystem::path> layers;
  std::error_code error;
  for (std::filesystem::directory_iterator it(modsDirectory, error), end; !error && it != end;
       it.increment(error)) {
    std::error_code typeError;
    if (it->is_symlink(typeError) || !it->is_directory(typeError))
      continue;
    const auto romfs = it->path() / "romfs";
    if (std::filesystem::is_symlink(romfs, typeError) || !std::filesystem::is_directory(romfs, typeError))
      continue;
    layers.push_back(romfs);
  }
  std::sort(layers.begin(), layers.end());
  return layers;
}

// Mods primeiro, a camada do título (se houver) por último.
inline std::vector<std::filesystem::path> RomFsLayerStack(std::vector<std::filesystem::path> mods,
                                                          const std::filesystem::path &titleLayer) {
  if (!titleLayer.empty())
    mods.push_back(titleLayer);
  return mods;
}

} // namespace Oot3dNativeGame
