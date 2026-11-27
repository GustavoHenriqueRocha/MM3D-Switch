#pragma once

// Desenha o modelo do menu: janela translúcida centrada com a barra de abas,
// as linhas da aba à esquerda, a descrição e os valores da linha focada à
// direita, a linha de estado, o rodapé com os botões e o modal. Layout,
// cores e proporções são os do menu do upstream (coccofresco/TriAevum,
// tools/oot3d/ui_menu/oot3d_menu_presentation.cpp, GPL-3.0, que por sua vez
// segue o menu de opções do Dusklight); aqui o destino é um Canvas
// (oot3d_menu_canvas.h) em vez dos UiPrimitive do renderizador integrado.

#include "oot3d_menu_canvas.h"
#include "oot3d_menu_model.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::Menu {

// 1 dp é um pixel de uma janela de 1080 linhas.
inline constexpr float kDpPerPixelAt1080 = 1.0F;

struct Palette {
    Color Text{224.0F / 255.0F, 219.0F / 255.0F, 200.0F / 255.0F, 1.0F};
    Color Accent{194.0F / 255.0F, 164.0F / 255.0F, 45.0F / 255.0F, 1.0F};
    Color Border{146.0F / 255.0F, 135.0F / 255.0F, 91.0F / 255.0F, 1.0F};
    Color Surface{21.0F / 255.0F, 22.0F / 255.0F, 16.0F / 255.0F, 0.90F};
    Color Control{17.0F / 255.0F, 16.0F / 255.0F, 10.0F / 255.0F, 0.20F};
    Color Interactive{204.0F / 255.0F, 184.0F / 255.0F, 119.0F / 255.0F, 0.20F};
    Color Selected{204.0F / 255.0F, 184.0F / 255.0F, 119.0F / 255.0F, 0.40F};
    Color Error{204.0F / 255.0F, 68.0F / 255.0F, 68.0F / 255.0F, 1.0F};
    Color Success{68.0F / 255.0F, 204.0F / 255.0F, 85.0F / 255.0F, 1.0F};
    Color Backdrop{0.0F, 0.0F, 0.0F, 0.45F};
};

// O botão fixo do rodapé que fecha o menu e volta ao jogo.
inline constexpr const char* kResumeLabel = "Continuar";

// Os controles que o rodapé nomeia (botões do Switch). Vazio sai do rodapé.
struct Hints {
    std::string Confirm = "A";
    std::string Back = "B";
    std::string TabPrevious = "L";
    std::string TabNext = "R";
    std::string Change = "\xE2\x80\xB9 \xE2\x80\xBA"; // ‹ ›
    // As teclas que fecham o menu, ao lado do rótulo do botão Continuar.
    std::string Close = "L3+R3";
};

// `Dp`: unidades do canvas por dp. `Touch`: alvos do tamanho de um dedo.
struct Metrics {
    float Dp = 1.0F;
    bool Touch = false;
};

// Maiúsculas em UTF-8 para os títulos de aba e os nomes das linhas (o
// upstream só tinha ASCII): ASCII e o Latin-1 do português (á→Á, ç→Ç...).
[[nodiscard]] std::string UppercaseUtf8(std::string_view text);

// Desenha o menu de um quadro e diz ao modelo quantas linhas cabem e onde
// ficaram os alvos do ponteiro (toque). Devolve quantos comandos desenhou.
std::size_t AppendMenuPresentation(Model& model, float canvasWidth, float canvasHeight, Canvas& canvas,
                                   const Palette& palette = {}, const Hints& hints = {},
                                   const Metrics& metrics = {});

} // namespace Oot3dNativeGame::Menu
