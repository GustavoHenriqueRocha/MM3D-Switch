#pragma once

// Onde o menu se desenha: retângulos cheios e texto, com a medida do texto.
// O upstream (coccofresco/TriAevum, oot3d_menu_presentation.cpp) gera
// UiPrimitive com fontes assadas para o renderizador integrado; no Switch o
// menu é desenhado pelo ImGui que o deko3d já apresenta (L3+R3), então a
// apresentação fala com esta interface e cada destino a implementa
// (oot3d_menu_imgui.cpp no console; uma tela falsa nos testes).

#include "oot3d_menu_model.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::Menu {

enum class FontStyle : std::uint8_t { Body, Heading };
enum class TextAlign : std::uint8_t { Left, Center, Right };

struct Color {
    float R = 1.0F, G = 1.0F, B = 1.0F, A = 1.0F;
};

struct FontMetrics {
    float Ascent = 0.0F;
    float Descent = 0.0F;
    [[nodiscard]] float LineHeight() const noexcept { return Ascent + Descent; }
};

class Canvas {
  public:
    virtual ~Canvas() = default;
    virtual void FillRect(const Rect& rect, const Color& color, std::uint32_t layer) = 0;
    // `x` é a borda esquerda e `baseline` a linha de base do texto.
    virtual void DrawText(FontStyle font, float size, float x, float baseline, std::string_view text,
                          const Color& color, std::uint32_t layer) = 0;
    [[nodiscard]] virtual float MeasureText(FontStyle font, float size, std::string_view text) const = 0;
    [[nodiscard]] virtual FontMetrics Metrics(FontStyle font, float size) const = 0;
};

// Guarda os comandos do quadro e os devolve por camada (a ordem do upstream:
// fundo, janela, linhas, contornos, texto, depois o modal), estável dentro
// de cada camada. A medida fica com a subclasse.
class RecordingCanvas : public Canvas {
  public:
    struct Command {
        bool IsText = false;
        Rect Area;          // retângulo
        FontStyle Font = FontStyle::Body;
        float Size = 0.0F;  // texto
        float X = 0.0F, Baseline = 0.0F;
        std::string Text;
        Color Tint;
        std::uint32_t Layer = 0;
    };

    void FillRect(const Rect& rect, const Color& color, std::uint32_t layer) override {
        if (rect.Width <= 0.0F || rect.Height <= 0.0F || color.A <= 0.0F) return;
        Command command;
        command.Area = rect;
        command.Tint = color;
        command.Layer = layer;
        mCommands.push_back(std::move(command));
    }
    void DrawText(FontStyle font, float size, float x, float baseline, std::string_view text, const Color& color,
                  std::uint32_t layer) override {
        if (text.empty() || color.A <= 0.0F) return;
        Command command;
        command.IsText = true;
        command.Font = font;
        command.Size = size;
        command.X = x;
        command.Baseline = baseline;
        command.Text = std::string(text);
        command.Tint = color;
        command.Layer = layer;
        mCommands.push_back(std::move(command));
    }
    // Os comandos na ordem de desenho.
    [[nodiscard]] std::vector<Command> Sorted() const {
        std::vector<Command> sorted = mCommands;
        std::stable_sort(sorted.begin(), sorted.end(),
                         [](const Command& a, const Command& b) { return a.Layer < b.Layer; });
        return sorted;
    }
    [[nodiscard]] const std::vector<Command>& Commands() const noexcept { return mCommands; }
    void Clear() noexcept { mCommands.clear(); }

  private:
    std::vector<Command> mCommands;
};

} // namespace Oot3dNativeGame::Menu
