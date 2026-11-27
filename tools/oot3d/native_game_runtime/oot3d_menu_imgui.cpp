#include "oot3d_menu_imgui.h"

#include "oot3d_in_game_menu.h"
#include "oot3d_menu_presentation.h"

#include "fast/oot3d/debug_menu.h"

#include <imgui.h>

#include <cfloat>
#include <cstddef>

namespace Oot3dNativeGame {

extern const unsigned char kMenuFontRegular[];
extern const std::size_t kMenuFontRegularSize;
extern const unsigned char kMenuFontBold[];
extern const std::size_t kMenuFontBoldSize;

namespace {

// Tamanho de rasterização: o menu escala o texto a partir dele (14 a 35 px).
constexpr float kAtlasPixels = 30.0F;

ImFont*& MenuFont(Menu::FontStyle style) {
    static ImFont* regular = nullptr;
    static ImFont* bold = nullptr;
    return style == Menu::FontStyle::Heading ? bold : regular;
}

ImFont* FontFor(Menu::FontStyle style) {
    ImFont* font = MenuFont(style);
    return font != nullptr ? font : ImGui::GetFont();
}

ImU32 ToImColor(const Menu::Color& color) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(color.R, color.G, color.B, color.A));
}

} // namespace

void LoadInGameMenuFonts() {
    ImGuiIO& io = ImGui::GetIO();
    // Latin-1 (o português) mais • … ‹ › – — e as setas.
    static const ImWchar ranges[] = {0x0020, 0x00FF, 0x2013, 0x2014, 0x2022, 0x2022, 0x2026, 0x2026,
                                     0x2039, 0x203A, 0x2190, 0x2193, 0};
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false; // os arrays são estáticos
    config.OversampleH = 2;
    config.OversampleV = 1;
    MenuFont(Menu::FontStyle::Body) = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(kMenuFontRegular), static_cast<int>(kMenuFontRegularSize), kAtlasPixels, &config,
        ranges);
    MenuFont(Menu::FontStyle::Heading) = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(kMenuFontBold), static_cast<int>(kMenuFontBoldSize), kAtlasPixels, &config, ranges);
}

float ImGuiMenuCanvas::MeasureText(Menu::FontStyle font, float size, std::string_view text) const {
    if (text.empty()) return 0.0F;
    return FontFor(font)->CalcTextSizeA(size, FLT_MAX, 0.0F, text.data(), text.data() + text.size()).x;
}

Menu::FontMetrics ImGuiMenuCanvas::Metrics(Menu::FontStyle font, float size) const {
    const ImFont* imFont = FontFor(font);
    const float scale = size / imFont->FontSize;
    return {imFont->Ascent * scale, -imFont->Descent * scale};
}

void ImGuiMenuCanvas::Flush(ImDrawList& list) const {
    for (const auto& command : Sorted()) {
        if (!command.IsText) {
            list.AddRectFilled(ImVec2(command.Area.X, command.Area.Y),
                               ImVec2(command.Area.X + command.Area.Width, command.Area.Y + command.Area.Height),
                               ToImColor(command.Tint));
            continue;
        }
        ImFont* font = FontFor(command.Font);
        const float top = command.Baseline - font->Ascent * (command.Size / font->FontSize);
        list.AddText(font, command.Size, ImVec2(command.X, top), ToImColor(command.Tint), command.Text.data(),
                     command.Text.data() + command.Text.size());
    }
}

Menu::Input SampleMenuPad() {
    const auto down = [](ImGuiKey key) { return ImGui::IsKeyDown(key); };
    Menu::Input input;
    input.Up = down(ImGuiKey_GamepadDpadUp) || down(ImGuiKey_GamepadLStickUp);
    input.Down = down(ImGuiKey_GamepadDpadDown) || down(ImGuiKey_GamepadLStickDown);
    input.Left = down(ImGuiKey_GamepadDpadLeft) || down(ImGuiKey_GamepadLStickLeft);
    input.Right = down(ImGuiKey_GamepadDpadRight) || down(ImGuiKey_GamepadLStickRight);
    // Os mesmos botões da navegação do ImGui no menu antigo: A seleciona, B volta.
    input.Confirm = down(ImGuiKey_GamepadFaceDown);
    input.Back = down(ImGuiKey_GamepadFaceRight);
    input.TabPrevious = down(ImGuiKey_GamepadL1);
    input.TabNext = down(ImGuiKey_GamepadR1);
    return input;
}

Menu::Pointer SampleMenuPointer() {
    const ImGuiIO& io = ImGui::GetIO();
    Menu::Pointer pointer;
    if (!ImGui::IsMousePosValid(&io.MousePos)) return pointer;
    pointer.Present = true;
    pointer.X = io.MousePos.x;
    pointer.Y = io.MousePos.y;
    pointer.Pressed = io.MouseDown[0];
    return pointer;
}

void InstallInGameMenu(std::shared_ptr<InGameMenu> menu) {
    // B ou Continuar fecham o menu: o L3+R3 acompanha (o jogo volta a ter a entrada).
    menu->CloseRequest = [] { Fast::Oot3d::DebugMenuOpenFlag().store(false, std::memory_order_relaxed); };
    Fast::Oot3d::DebugMenuFontLoader() = [] { LoadInGameMenuFonts(); };
    Fast::Oot3d::DebugMenuPresenter() = [menu](bool open) {
        const ImGuiIO& io = ImGui::GetIO();
        const Menu::Input input = open ? SampleMenuPad() : Menu::Input{};
        const Menu::Pointer pointer = open ? SampleMenuPointer() : Menu::Pointer{};
        if (!menu->Step(open, input, pointer, io.DeltaTime)) return false;
        if (!menu->Model().IsOpen()) return true;
        // O dp do upstream é um pixel a 1080 linhas; no console o menu fica
        // maior (TV a 1,25x, portátil de 720 linhas a 1,5x) para ler de longe
        // e na tela pequena.
        const float width = io.DisplaySize.x;
        const float height = io.DisplaySize.y;
        const float scale = height <= 720.5F ? 1.5F : 1.25F;
        const Menu::Metrics metrics{height / 1080.0F * scale, false};
        static ImGuiMenuCanvas canvas;
        canvas.Clear();
        Menu::AppendMenuPresentation(menu->Model(), width, height, canvas, {}, {}, metrics);
        canvas.Flush(*ImGui::GetForegroundDrawList());
        return true;
    };
}

} // namespace Oot3dNativeGame
