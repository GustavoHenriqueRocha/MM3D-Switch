#pragma once

// Majora's Mask 3D no Switch: monta, no início, o que falta da tela única a
// partir dos arquivos do jogador (mm3d_console_assets.h), sem nada disso no
// zip do port:
//
// - romfs-layer/ (camada do dekui): precisa do game/ importado e do HD HUD do
//   Project Restoration extraído em restoration/ (o conteúdo do
//   mm3d_big_screen_layout_779512b.7z: restoration/romfs/layout/...).
// - font_coverage.zip (fonte HD): precisa do game/ e do zip do "OoT3D: Single
//   Screen Experience" (GameBanana 695893) em singlescreen/ (ou da ltn16.qbf
//   EUR dele, solta na mesma pasta).
//
// Cada peça só é montada se ainda não existe e se a entrada está lá; o que
// falta ou não confere vai para logs/mm3d_assets.txt e o jogo abre sem a peça
// (sem a camada, a tela única abre com os menus do jogo; sem a fonte, o texto
// fica na fonte nativa). config/no_mm3d_assets desliga.

namespace Oot3dNativeGame {

void PrepareMm3dConsoleAssets();

} // namespace Oot3dNativeGame
