#pragma once

// O menu L3+R3 novo no ImGui do console: as fontes Fira Sans Condensed do
// upstream no atlas, um Canvas que desenha na lista de primeiro plano e a
// leitura do controle (as teclas de gamepad que o Fast3dGui alimenta no
// deko3d) e do toque (o mouse de toque do HostMenuTouchGesture, quando há).

#include "oot3d_menu_canvas.h"
#include "oot3d_menu_model.h"

struct ImDrawList;

namespace Oot3dNativeGame {

// Põe as duas fontes no atlas; chamar depois de criar o contexto do ImGui e
// antes do primeiro quadro (Fast::Oot3d::DebugMenuFontLoader).
void LoadInGameMenuFonts();

class ImGuiMenuCanvas final : public Menu::RecordingCanvas {
  public:
    [[nodiscard]] float MeasureText(Menu::FontStyle font, float size, std::string_view text) const override;
    [[nodiscard]] Menu::FontMetrics Metrics(Menu::FontStyle font, float size) const override;
    // Os comandos do quadro, por camada, na lista dada.
    void Flush(ImDrawList& list) const;
};

// Botões e direcionais seguros neste quadro (A confirma, B volta, L/R trocam
// de aba, direcional ou analógico esquerdo movem).
[[nodiscard]] Menu::Input SampleMenuPad();
// O ponteiro em pixels da tela do ImGui (o canvas do menu).
[[nodiscard]] Menu::Pointer SampleMenuPointer();

} // namespace Oot3dNativeGame
