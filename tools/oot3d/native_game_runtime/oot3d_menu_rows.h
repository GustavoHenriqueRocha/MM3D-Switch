#pragma once

// As opções do nosso L3+R3 como linhas do menu novo, sem ImGui (para os
// testes): cada painel do menu antigo chama a sua função daqui em
// AppendMenuSections e o menu antigo continua desenhando as mesmas opções
// com o mesmo estado.

#include "oot3d_game_language.h"
#include "oot3d_menu_sections.h"
#include "oot3d_native_control_config.h"
#include "oot3d_video_settings.h"

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

// A imagem da cena é a tela de cima (400x240) vezes a escala.
struct VideoScaleOption {
    float Scale;
    const char* Label;
};
inline constexpr std::array<VideoScaleOption, 6> kVideoDockedScales{{{2.0F, "2x (800x480)"},
                                                                      {2.5F, "2,5x (1000x600)"},
                                                                      {3.0F, "3x (720p)"},
                                                                      {3.5F, "3,5x (1400x840)"},
                                                                      {4.0F, "4x (1600x960)"},
                                                                      {4.5F, "4,5x (1080p)"}}};
inline constexpr std::array<VideoScaleOption, 5> kVideoHandheldScales{{{1.0F, "1x (400x240)"},
                                                                        {1.5F, "1,5x (600x360)"},
                                                                        {2.0F, "2x (800x480)"},
                                                                        {2.5F, "2,5x (1000x600)"},
                                                                        {3.0F, "3x (720p)"}}};

// O estado da aba Vídeo do menu antigo (oot3d_video_settings_panel.cpp),
// dividido com as linhas do menu novo.
struct VideoMenuState {
    std::filesystem::path Config;
    VideoSettings Boot;     // como o jogo abriu (o que está em uso)
    VideoSettings Settings; // como está em config/
    std::string Error;      // o arquivo que não gravou
};

void AppendVideoMenuSections(const std::shared_ptr<VideoMenuState>& state, std::vector<Menu::Section>& sections);
void AppendLanguageMenuSections(const std::shared_ptr<GameLanguageSettings>& language,
                                std::vector<Menu::Section>& sections);
// Mira, analógicos e sensores de movimento (o que do painel Controls serve
// no console); remapear botões e dispositivos ficam no painel antigo.
void AppendControlMenuSections(const std::shared_ptr<NativeControlConfigRuntime>& controls,
                               std::vector<Menu::Section>& sections);

} // namespace Oot3dNativeGame
