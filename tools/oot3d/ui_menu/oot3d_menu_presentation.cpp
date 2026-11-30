// Porte da apresentação do menu do upstream (coccofresco/TriAevum,
// tools/oot3d/ui_menu/oot3d_menu_presentation.cpp, GPL-3.0): mesmo layout em
// dp, mesmas cores e camadas; o texto e os retângulos vão para um Canvas
// (oot3d_menu_canvas.h) e os rótulos do rodapé estão em pt-BR.
#include "oot3d_menu_presentation.h"

#include <algorithm>
#include <cmath>

namespace Oot3dNativeGame::Menu {
namespace {

constexpr std::uint32_t kLayerBackdrop = 0;
constexpr std::uint32_t kLayerWindow = 1;
constexpr std::uint32_t kLayerBorder = 2;
constexpr std::uint32_t kLayerRow = 3;
constexpr std::uint32_t kLayerOutline = 4;
constexpr std::uint32_t kLayerText = 5;
constexpr std::uint32_t kLayerModalBackdrop = 20;
constexpr std::uint32_t kLayerModalBox = 21;
constexpr std::uint32_t kLayerModalOutline = 22;
constexpr std::uint32_t kLayerModalText = 23;

Color WithAlpha(Color color, float alpha) noexcept {
    color.A = std::min(1.0F, color.A * alpha);
    return color;
}

struct TextStyle {
    FontStyle Font = FontStyle::Body;
    float Size = 0.0F;
    Color Tint;
    TextAlign Align = TextAlign::Left;
    bool Uppercase = false;
    std::uint32_t Layer = kLayerText;
};

void Quad(Canvas& canvas, const Rect& rect, const Color& color, std::uint32_t layer) {
    if (rect.Width <= 0.0F || rect.Height <= 0.0F || color.A <= 0.0F) return;
    canvas.FillRect(rect, color, layer);
}

void Outline(Canvas& canvas, const Rect& rect, float thickness, const Color& color, std::uint32_t layer) {
    Quad(canvas, {rect.X - thickness, rect.Y - thickness, rect.Width + 2.0F * thickness, thickness}, color, layer);
    Quad(canvas, {rect.X - thickness, rect.Y + rect.Height, rect.Width + 2.0F * thickness, thickness}, color, layer);
    Quad(canvas, {rect.X - thickness, rect.Y, thickness, rect.Height}, color, layer);
    Quad(canvas, {rect.X + rect.Width, rect.Y, thickness, rect.Height}, color, layer);
}

// Desenha e devolve a largura; `x` é a esquerda, o centro ou a direita
// conforme o alinhamento.
float AppendText(Canvas& canvas, const TextStyle& style, float x, float baseline, std::string_view text) {
    const std::string shown = style.Uppercase ? UppercaseUtf8(text) : std::string(text);
    const float width = canvas.MeasureText(style.Font, style.Size, shown);
    float left = x;
    if (style.Align == TextAlign::Center) left = x - width * 0.5F;
    else if (style.Align == TextAlign::Right) left = x - width;
    canvas.DrawText(style.Font, style.Size, left, baseline, shown, style.Tint, style.Layer);
    return width;
}

float Measure(const Canvas& canvas, FontStyle font, float size, std::string_view text, bool uppercase = false) {
    return canvas.MeasureText(font, size, uppercase ? UppercaseUtf8(text) : std::string(text));
}

// O tamanho em bytes do ponto de código UTF-8 que começa em `lead`.
std::size_t CodePointLength(unsigned char lead) noexcept {
    if (lead < 0x80U) return 1;
    if ((lead & 0xE0U) == 0xC0U) return 2;
    if ((lead & 0xF0U) == 0xE0U) return 3;
    if ((lead & 0xF8U) == 0xF0U) return 4;
    return 1;
}

// Corta o texto com "…" para caber em `width` (como ElideText do upstream).
std::string ElideText(const Canvas& canvas, FontStyle font, float size, std::string_view text, float width,
                      bool uppercase = false) {
    if (Measure(canvas, font, size, text, uppercase) <= width) return std::string(text);
    const std::string ellipsis = "\xE2\x80\xA6";
    std::string kept;
    std::size_t at = 0;
    while (at < text.size()) {
        const std::size_t length = std::min(CodePointLength(static_cast<unsigned char>(text[at])), text.size() - at);
        const std::string next = kept + std::string(text.substr(at, length));
        if (Measure(canvas, font, size, next + ellipsis, uppercase) > width) break;
        kept = next;
        at += length;
    }
    return kept + ellipsis;
}

// Quebra em linhas de até `width`, por palavra; "\n" força a quebra.
std::vector<std::string> WrapText(const Canvas& canvas, FontStyle font, float size, std::string_view text,
                                  float width) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        const std::string_view paragraph = text.substr(start, end - start);
        std::string line;
        std::size_t at = 0;
        while (at < paragraph.size()) {
            const std::size_t space = std::min(paragraph.find(' ', at), paragraph.size());
            const std::string word(paragraph.substr(at, space - at));
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && canvas.MeasureText(font, size, candidate) > width) {
                lines.push_back(line);
                line = word;
            } else {
                line = candidate;
            }
            at = space + 1;
        }
        lines.push_back(line);
        if (end >= text.size()) break;
        start = end + 1;
    }
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    return lines;
}

// A linha de base que centra uma linha de texto de `size` numa caixa.
float CenteredBaseline(float size, float y, float height) noexcept {
    // O centro visual de texto misto fica perto de 0,36 em acima da base.
    return y + height * 0.5F + size * 0.36F;
}

struct Frame {
    float Dp = 1.0F;
    bool Touch = false;
    Rect Window;
    float TabBarHeight = 0.0F;
    Rect Content;
    Rect LeftPane;
    Rect RightPane;
    float RowHeight = 0.0F;
    float RowGap = 0.0F;
    float ChoiceHeight = 0.0F;
    float HintsY = 0.0F;
    float HintsHeight = 0.0F;
    float StatusY = 0.0F;
};

// Abaixo de tantos dp de altura a janela ocupa a tela e as margens apertam.
constexpr float kCompactHeightDp = 700.0F;

Frame ComputeFrame(float canvasWidth, float canvasHeight, const Metrics& metrics) noexcept {
    Frame frame;
    const float dp = metrics.Dp;
    frame.Dp = dp;
    frame.Touch = metrics.Touch;
    const bool compact = canvasHeight / dp < kCompactHeightDp;
    const float margin = compact ? 24.0F * dp : 48.0F * dp;
    const float width = std::min(1088.0F * dp, canvasWidth - margin);
    const float height = std::min(768.0F * dp, canvasHeight - margin);
    frame.Window = {(canvasWidth - width) * 0.5F, (canvasHeight - height) * 0.5F, width, height};
    frame.TabBarHeight = (compact ? 52.0F : 64.0F) * dp;
    const float padding = (compact ? 20.0F : 32.0F) * dp;
    frame.HintsHeight = (metrics.Touch ? 44.0F : 36.0F) * dp;
    const float statusHeight = (compact ? 22.0F : 26.0F) * dp;
    frame.HintsY = frame.Window.Y + frame.Window.Height - frame.HintsHeight - 8.0F * dp;
    frame.StatusY = frame.HintsY - statusHeight;
    const float contentTop = frame.Window.Y + frame.TabBarHeight + (compact ? 10.0F : 20.0F) * dp;
    frame.Content = {frame.Window.X + padding, contentTop, frame.Window.Width - 2.0F * padding,
                     frame.StatusY - 8.0F * dp - contentTop};
    const float gap = (compact ? 16.0F : 24.0F) * dp;
    const float leftWidth = std::floor((frame.Content.Width - gap) * (compact ? 0.58F : 0.56F));
    frame.LeftPane = {frame.Content.X, frame.Content.Y, leftWidth, frame.Content.Height};
    frame.RightPane = {frame.Content.X + leftWidth + gap, frame.Content.Y, frame.Content.Width - leftWidth - gap,
                       frame.Content.Height};
    frame.RowHeight = (metrics.Touch ? 48.0F : 40.0F) * dp;
    frame.RowGap = 6.0F * dp;
    frame.ChoiceHeight = (metrics.Touch ? 44.0F : 34.0F) * dp;
    return frame;
}

bool Hovered(const Model& model, HitKind kind, std::size_t index) noexcept {
    return model.Hover().Kind == kind && model.Hover().Index == index;
}

void DrawTabBar(const Model& model, const Frame& frame, const Palette& palette, const Hints& hints, Canvas& canvas,
                Layout& layout) {
    const float dp = frame.Dp;
    const auto& tabs = model.Doc().Tabs;
    const float size = 18.0F * dp;
    const float padding = 24.0F * dp;
    const float baseline = CenteredBaseline(size, frame.Window.Y, frame.TabBarHeight);
    Quad(canvas, {frame.Window.X, frame.Window.Y + frame.TabBarHeight - 1.0F * dp, frame.Window.Width, 1.0F * dp},
         WithAlpha(palette.Border, 0.4F), kLayerBorder);
    float x = frame.Window.X + 32.0F * dp;
    TextStyle hintStyle{FontStyle::Heading, 15.0F * dp, palette.Accent, TextAlign::Left, false, kLayerText};
    const std::string& leftHint = hints.TabPrevious;
    const std::string& rightHint = hints.TabNext;
    if (!leftHint.empty()) {
        AppendText(canvas, hintStyle, x, baseline, leftHint);
        x += Measure(canvas, FontStyle::Heading, hintStyle.Size, leftHint) + padding;
    }
    // Títulos mais largos que a barra: a faixa desliza para manter a aba
    // atual e a seguinte à vista; aba cortada fica de fora.
    std::vector<float> widths;
    float total = 0.0F;
    float selectedEnd = 0.0F;
    for (std::size_t index = 0; index < tabs.size(); ++index) {
        widths.push_back(Measure(canvas, FontStyle::Heading, size, tabs[index].Title, true));
        if (index != 0) total += padding;
        total += widths.back();
        if (index == std::min(model.TabIndex() + 1, tabs.size() - 1)) selectedEnd = total;
    }
    const float rightHintWidth = rightHint.empty() ? 0.0F : Measure(canvas, FontStyle::Heading, hintStyle.Size, rightHint);
    const float limit =
        frame.Window.X + frame.Window.Width - 32.0F * dp - (rightHint.empty() ? 0.0F : rightHintWidth + padding);
    const float stripLeft = x;
    const bool overflow = x + total > limit;
    if (overflow) x -= std::max(0.0F, x + selectedEnd - limit);
    for (std::size_t index = 0; index < tabs.size(); ++index) {
        const float width = widths[index];
        if (overflow && (x < stripLeft - 0.5F * dp || x + width > limit + 0.5F * dp)) {
            x += width + padding;
            continue;
        }
        const bool selected = index == model.TabIndex();
        const bool hovered = !selected && Hovered(model, HitKind::Tab, index);
        TextStyle style{FontStyle::Heading, size, WithAlpha(palette.Text, selected ? 1.0F : hovered ? 0.7F : 0.35F),
                        TextAlign::Left, true, kLayerText};
        AppendText(canvas, style, x, baseline, tabs[index].Title);
        if (selected) {
            Quad(canvas,
                 {x - 8.0F * dp, frame.Window.Y + frame.TabBarHeight - 4.0F * dp, width + 16.0F * dp, 4.0F * dp},
                 palette.Accent, kLayerOutline);
        }
        layout.Regions.push_back(
            {{x - padding * 0.5F, frame.Window.Y, width + padding, frame.TabBarHeight}, HitKind::Tab, index});
        x += width + padding;
    }
    if (!rightHint.empty()) AppendText(canvas, hintStyle, overflow ? limit + padding : x, baseline, rightHint);
}

void DrawRows(Model& model, const Frame& frame, const Palette& palette, Canvas& canvas, Layout& layout) {
    const float dp = frame.Dp;
    const auto& tabs = model.Doc().Tabs;
    if (model.TabIndex() >= tabs.size()) return;
    const auto& rows = tabs[model.TabIndex()].Rows;
    const float stride = frame.RowHeight + frame.RowGap;
    const auto visible =
        static_cast<std::size_t>(std::max(1.0F, std::floor((frame.LeftPane.Height + frame.RowGap) / stride)));
    model.SetVisibleRows(visible);
    layout.RowsArea = frame.LeftPane;
    layout.RowStride = stride;
    const std::size_t first = model.ScrollOffset();
    const std::size_t last = std::min(rows.size(), first + visible);
    const bool rowsFocused = model.FocusPane() == Pane::Rows;
    const float keySize = 18.0F * dp;
    const float valueSize = 20.0F * dp;
    const float headingSize = 22.0F * dp;
    float y = frame.LeftPane.Y;
    for (std::size_t index = first; index < last; ++index, y += stride) {
        const auto& row = rows[index];
        const Rect rect{frame.LeftPane.X, y, frame.LeftPane.Width, frame.RowHeight};
        if (row.Kind == RowKind::Heading) {
            TextStyle style{FontStyle::Heading, headingSize, WithAlpha(palette.Text, 0.35F), TextAlign::Left, true,
                            kLayerText};
            AppendText(canvas, style, rect.X + 4.0F * dp, CenteredBaseline(headingSize, rect.Y, rect.Height), row.Key);
            continue;
        }
        const float inset = 16.0F * dp;
        if (row.Kind == RowKind::Info) {
            TextStyle textStyle{FontStyle::Body, valueSize, WithAlpha(palette.Text, 0.85F), TextAlign::Right, false,
                                kLayerText};
            const std::string text = ElideText(canvas, FontStyle::Body, valueSize, row.Text, rect.Width * 0.62F);
            const float textWidth = AppendText(canvas, textStyle, rect.X + rect.Width - inset,
                                               CenteredBaseline(valueSize, rect.Y, rect.Height), text);
            TextStyle keyStyle{FontStyle::Heading, keySize, WithAlpha(palette.Text, 0.6F), TextAlign::Left, true,
                               kLayerText};
            AppendText(canvas, keyStyle, rect.X + inset, CenteredBaseline(keySize, rect.Y, rect.Height),
                       ElideText(canvas, FontStyle::Heading, keySize, row.Key,
                                 rect.Width - 2.0F * inset - textWidth - 8.0F * dp, true));
            continue;
        }
        const bool focused = index == model.RowIndex();
        const bool hovered = !focused && Hovered(model, HitKind::Row, index);
        const float alpha = row.Enabled ? 1.0F : 0.35F;
        Quad(canvas, rect,
             focused ? palette.Interactive : hovered ? WithAlpha(palette.Interactive, 0.5F) : palette.Control,
             kLayerRow);
        if (focused) Outline(canvas, rect, 2.0F * dp, WithAlpha(palette.Accent, rowsFocused ? 1.0F : 0.5F), kLayerOutline);
        layout.Regions.push_back({rect, HitKind::Row, index});
        float valueWidth = 0.0F;
        if (row.Kind != RowKind::Action) {
            std::string value = row.ValueText();
            if (row.IsModified) value = "\xE2\x80\xA2 " + value; // • valor
            const FontStyle valueFont = row.IsModified ? FontStyle::Heading : FontStyle::Body;
            value = ElideText(canvas, valueFont, valueSize, value, rect.Width * 0.5F);
            TextStyle style{valueFont, valueSize, WithAlpha(palette.Text, alpha), TextAlign::Right, false, kLayerText};
            valueWidth = AppendText(canvas, style, rect.X + rect.Width - inset,
                                    CenteredBaseline(valueSize, rect.Y, rect.Height), value);
        } else {
            TextStyle style{FontStyle::Body, valueSize, WithAlpha(palette.Accent, alpha), TextAlign::Right, false,
                            kLayerText};
            valueWidth = AppendText(canvas, style, rect.X + rect.Width - inset,
                                    CenteredBaseline(valueSize, rect.Y, rect.Height), "\xE2\x80\xBA"); // ›
        }
        const float keyWidth = rect.Width - 2.0F * inset - valueWidth - 8.0F * dp;
        TextStyle keyStyle{FontStyle::Heading, keySize, WithAlpha(palette.Text, alpha), TextAlign::Left, true,
                           kLayerText};
        AppendText(canvas, keyStyle, rect.X + inset, CenteredBaseline(keySize, rect.Y, rect.Height),
                   ElideText(canvas, FontStyle::Heading, keySize, row.Key, keyWidth, true));
    }
    // Barra de rolagem quando há linhas escondidas.
    if (rows.size() > visible) {
        const Rect track{frame.LeftPane.X + frame.LeftPane.Width + 8.0F * dp, frame.LeftPane.Y, 3.0F * dp,
                         frame.LeftPane.Height};
        Quad(canvas, track, WithAlpha(palette.Text, 0.12F), kLayerRow);
        const float thumbHeight =
            std::max(12.0F * dp, track.Height * static_cast<float>(visible) / static_cast<float>(rows.size()));
        const float travel = track.Height - thumbHeight;
        const float thumbY = track.Y + travel * static_cast<float>(first) / static_cast<float>(rows.size() - visible);
        Quad(canvas, {track.X, thumbY, track.Width, thumbHeight}, WithAlpha(palette.Accent, 0.7F), kLayerOutline);
    }
}

void DrawRightPane(const Model& model, const Frame& frame, const Palette& palette, Canvas& canvas, Layout& layout) {
    const float dp = frame.Dp;
    const auto* row = model.FocusedRow();
    if (row == nullptr) return;
    const Rect& pane = frame.RightPane;
    float y = pane.Y;
    const float titleSize = 22.0F * dp;
    TextStyle title{FontStyle::Heading, titleSize, WithAlpha(palette.Text, 0.35F), TextAlign::Left, true, kLayerText};
    AppendText(canvas, title, pane.X, CenteredBaseline(titleSize, y, frame.RowHeight),
               ElideText(canvas, FontStyle::Heading, titleSize, row->Key, pane.Width, true));
    y += frame.RowHeight + 4.0F * dp;
    const float helpSize = 16.0F * dp;
    const auto helpMetrics = canvas.Metrics(FontStyle::Body, helpSize);
    const float lineHeight = helpMetrics.LineHeight() * 1.1F;
    const float itemHeight = frame.ChoiceHeight;
    const float stride = itemHeight + 4.0F * dp;
    // Uma descrição longa cede lugar aos controles abaixo dela.
    const float reserve = row->Kind == RowKind::Choice
                              ? 12.0F * dp + static_cast<float>(std::min<std::size_t>(row->Choices.size(), 3U)) * stride
                          : row->Kind == RowKind::Number ? 12.0F * dp + frame.RowHeight * 1.2F
                                                         : 0.0F;
    std::string help = row->Help;
    if (!row->Enabled && !row->UnavailableReason.empty()) help += (help.empty() ? "" : "\n") + row->UnavailableReason;
    for (const auto& line : WrapText(canvas, FontStyle::Body, helpSize, help, pane.Width)) {
        if (y + lineHeight > pane.Y + pane.Height - reserve) break;
        TextStyle style{FontStyle::Body, helpSize, WithAlpha(palette.Text, 0.85F), TextAlign::Left, false, kLayerText};
        AppendText(canvas, style, pane.X, y + helpMetrics.Ascent, line);
        y += lineHeight;
    }
    y += 12.0F * dp;
    if (row->Kind == RowKind::Choice) {
        const bool choicesFocused = model.FocusPane() == Pane::Choices;
        const float itemSize = 18.0F * dp;
        const auto count = row->Choices.size();
        const auto fit =
            static_cast<std::size_t>(std::max(1.0F, std::floor((pane.Y + pane.Height - y + 4.0F * dp) / stride)));
        const std::size_t cursor = choicesFocused ? model.ChoiceIndex() : static_cast<std::size_t>(std::max(0, row->Value));
        std::size_t first = 0;
        if (count > fit && cursor >= fit) first = std::min(cursor + 1 - fit, count - fit);
        if (count > fit) {
            layout.ChoicesArea = {pane.X, y, pane.Width, static_cast<float>(fit) * stride};
            layout.ChoiceStride = stride;
        }
        for (std::size_t index = first; index < std::min(count, first + fit); ++index, y += stride) {
            const Rect rect{pane.X, y, pane.Width, itemHeight};
            const bool current = static_cast<int>(index) == row->Value;
            const bool available = !row->ChoiceAvailable || row->ChoiceAvailable(static_cast<int>(index));
            const bool hovered = !current && Hovered(model, HitKind::Choice, index);
            Quad(canvas, rect, current ? palette.Selected : hovered ? palette.Interactive : palette.Control, kLayerRow);
            if (choicesFocused && index == model.ChoiceIndex()) Outline(canvas, rect, 2.0F * dp, palette.Accent, kLayerOutline);
            layout.Regions.push_back({rect, HitKind::Choice, index});
            TextStyle style{current ? FontStyle::Heading : FontStyle::Body, itemSize,
                            WithAlpha(palette.Text, available ? 1.0F : 0.35F), TextAlign::Left, false, kLayerText};
            AppendText(canvas, style, rect.X + 12.0F * dp, CenteredBaseline(itemSize, rect.Y, rect.Height),
                       ElideText(canvas, style.Font, itemSize, row->Choices[index], rect.Width - 24.0F * dp));
        }
    } else if (row->Kind == RowKind::Number) {
        const float valueSize = 28.0F * dp;
        TextStyle style{FontStyle::Heading, valueSize, palette.Text, TextAlign::Center, false, kLayerText};
        const float centre = pane.X + pane.Width * 0.5F;
        const float baseline = CenteredBaseline(valueSize, y, frame.RowHeight * 1.2F);
        AppendText(canvas, style, centre, baseline, row->ValueText());
        const float width = Measure(canvas, FontStyle::Heading, valueSize, row->ValueText());
        const float box = frame.RowHeight * 1.2F;
        const auto arrow = [&](float x, const char* glyph, HitKind kind) {
            const bool hovered = Hovered(model, kind, 0);
            const Rect rect{x - box * 0.5F, y, box, box};
            if (hovered) Quad(canvas, rect, palette.Interactive, kLayerRow);
            TextStyle arrows{FontStyle::Body, valueSize * 0.8F, WithAlpha(palette.Accent, hovered ? 1.0F : 0.9F),
                             TextAlign::Center, false, kLayerText};
            AppendText(canvas, arrows, x, baseline, glyph);
            layout.Regions.push_back({rect, kind, 0});
        };
        arrow(centre - width * 0.5F - 24.0F * dp, "\xE2\x80\xB9", HitKind::NumberDown); // ‹
        arrow(centre + width * 0.5F + 24.0F * dp, "\xE2\x80\xBA", HitKind::NumberUp);   // ›
    }
}

void DrawStatusAndHints(const Model& model, const Frame& frame, const Palette& palette, const Hints& hints,
                        Canvas& canvas, Layout& layout) {
    const float dp = frame.Dp;
    const float size = 15.0F * dp;
    if (!model.Status().empty()) {
        TextStyle style{FontStyle::Body, size, model.StatusIsError() ? palette.Error : palette.Success, TextAlign::Left,
                        false, kLayerText};
        AppendText(canvas, style, frame.Content.X, CenteredBaseline(size, frame.StatusY, frame.HintsY - frame.StatusY),
                   ElideText(canvas, FontStyle::Body, size, model.Status(), frame.Content.Width));
    }
    Quad(canvas, {frame.Window.X, frame.HintsY - 2.0F * dp, frame.Window.Width, 1.0F * dp},
         WithAlpha(palette.Border, 0.4F), kLayerBorder);
    const float hintSize = 14.0F * dp;
    const float baseline = CenteredBaseline(hintSize, frame.HintsY, frame.HintsHeight);
    // Continuar: ação fixa do rodapé, com as teclas que fecham o menu.
    const bool resumeHovered = model.Hover().Kind == HitKind::Close;
    const float labelSize = 15.0F * dp;
    const float labelWidth = Measure(canvas, FontStyle::Heading, labelSize, kResumeLabel);
    const float keysWidth = Measure(canvas, FontStyle::Body, hintSize, hints.Close);
    const float inner = 12.0F * dp;
    const float buttonWidth = inner + labelWidth + (keysWidth > 0.0F ? 8.0F * dp + keysWidth : 0.0F) + inner;
    const float buttonHeight = (frame.Touch ? 36.0F : 28.0F) * dp;
    const float right = frame.Content.X + frame.Content.Width;
    const Rect button{right - buttonWidth, frame.HintsY + (frame.HintsHeight - buttonHeight) * 0.5F, buttonWidth,
                      buttonHeight};
    float x = frame.Content.X;
    bool full = false;
    const auto hint = [&](const std::string& control, const char* label) {
        if (control.empty() || full) return;
        const float width = Measure(canvas, FontStyle::Heading, 16.0F * dp, control) + 6.0F * dp +
                            Measure(canvas, FontStyle::Body, hintSize, label);
        if (x + width > button.X - 12.0F * dp) {
            full = true;
            return;
        }
        TextStyle key{FontStyle::Heading, 16.0F * dp, palette.Accent, TextAlign::Left, false, kLayerText};
        x += AppendText(canvas, key, x, baseline, control) + 6.0F * dp;
        TextStyle text{FontStyle::Body, hintSize, WithAlpha(palette.Text, 0.7F), TextAlign::Left, false, kLayerText};
        x += AppendText(canvas, text, x, baseline, label) + 20.0F * dp;
    };
    const bool choices = model.FocusPane() == Pane::Choices;
    const bool modal = model.FocusPane() == Pane::Modal;
    hint(hints.Confirm, modal ? "Escolher" : "Selecionar");
    hint(hints.Back, modal ? "Cancelar" : choices ? "Voltar" : "Continuar");
    if (!modal) {
        const std::string tabs = hints.TabPrevious.empty() || hints.TabNext.empty()
                                     ? hints.TabPrevious + hints.TabNext
                                     : hints.TabPrevious + " " + hints.TabNext;
        hint(tabs, "Abas");
        hint(hints.Change, "Mudar");
    }
    Quad(canvas, button, resumeHovered ? palette.Selected : palette.Interactive, kLayerRow);
    Outline(canvas, button, 1.0F * dp, WithAlpha(palette.Accent, resumeHovered ? 1.0F : 0.6F), kLayerOutline);
    TextStyle label{FontStyle::Heading, labelSize, palette.Text, TextAlign::Left, false, kLayerText};
    const float labelEnd =
        button.X + inner +
        AppendText(canvas, label, button.X + inner, CenteredBaseline(labelSize, button.Y, button.Height), kResumeLabel);
    TextStyle keys{FontStyle::Body, hintSize, WithAlpha(palette.Text, resumeHovered ? 0.9F : 0.6F), TextAlign::Left,
                   false, kLayerText};
    AppendText(canvas, keys, labelEnd + 8.0F * dp, CenteredBaseline(hintSize, button.Y, button.Height), hints.Close);
    layout.Regions.push_back({button, HitKind::Close, 0});
}

void DrawModal(const Model& model, const Frame& frame, const Rect& area, const Palette& palette, Canvas& canvas,
               Layout& layout) {
    const float dp = frame.Dp;
    const auto& modal = model.CurrentModal();
    if (!modal.has_value()) return;
    if (!model.CardOnly()) Quad(canvas, area, WithAlpha(palette.Backdrop, 1.2F), kLayerModalBackdrop);
    const float padding = 24.0F * dp;
    const float width = std::min(std::max(240.0F, modal->WidthDp) * dp, area.Width - 2.0F * padding);
    const float titleSize = 24.0F * dp;
    const float lineSize = 17.0F * dp;
    const auto lineMetrics = canvas.Metrics(FontStyle::Body, lineSize);
    const float lineHeight = lineMetrics.LineHeight() * 1.15F;
    std::vector<std::string> lines;
    for (const auto& text : modal->Lines)
        for (auto& line : WrapText(canvas, FontStyle::Body, lineSize, text, width - 2.0F * padding))
            lines.push_back(std::move(line));
    const float buttonHeight = (frame.Touch ? 52.0F : 44.0F) * dp;
    const float height = padding + 36.0F * dp + 8.0F * dp + static_cast<float>(lines.size()) * lineHeight + 16.0F * dp +
                         buttonHeight + padding;
    const Rect box{area.X + (area.Width - width) * 0.5F, area.Y + std::max(0.0F, (area.Height - height) * 0.5F), width,
                   height};
    Quad(canvas, box, WithAlpha(palette.Surface, 1.0F), kLayerModalBox);
    Outline(canvas, box, 2.0F * dp, palette.Border, kLayerModalOutline);
    float y = box.Y + padding;
    TextStyle title{FontStyle::Heading, titleSize, palette.Text, TextAlign::Left, false, kLayerModalText};
    AppendText(canvas, title, box.X + padding, CenteredBaseline(titleSize, y, 36.0F * dp), modal->Title);
    y += 36.0F * dp + 8.0F * dp;
    for (const auto& line : lines) {
        TextStyle style{FontStyle::Body, lineSize, WithAlpha(palette.Text, 0.9F), TextAlign::Left, false, kLayerModalText};
        AppendText(canvas, style, box.X + padding, y + lineMetrics.Ascent, line);
        y += lineHeight;
    }
    y += 16.0F * dp;
    const float buttonWidth = (width - 2.0F * padding - 16.0F * dp) * 0.5F;
    const auto button = [&](float x, const std::string& label, bool highlighted, HitKind kind) {
        const Rect rect{x, y, buttonWidth, buttonHeight};
        Quad(canvas, rect, highlighted ? palette.Selected : palette.Control, kLayerModalBox);
        if (highlighted) Outline(canvas, rect, 2.0F * dp, palette.Accent, kLayerModalOutline);
        TextStyle style{FontStyle::Heading, 18.0F * dp, palette.Text, TextAlign::Center, false, kLayerModalText};
        AppendText(canvas, style, rect.X + rect.Width * 0.5F, CenteredBaseline(style.Size, rect.Y, rect.Height), label);
        layout.Regions.push_back({rect, kind, 0});
    };
    if (modal->SingleButton()) {
        button(box.X + (width - buttonWidth) * 0.5F, modal->ConfirmLabel, true, HitKind::ModalConfirm);
        return;
    }
    button(box.X + padding, modal->ConfirmLabel, model.ModalConfirmHighlighted(), HitKind::ModalConfirm);
    button(box.X + padding + buttonWidth + 16.0F * dp, modal->CancelLabel, !model.ModalConfirmHighlighted(),
           HitKind::ModalCancel);
}

} // namespace

std::string UppercaseUtf8(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t at = 0; at < text.size(); ++at) {
        const auto c = static_cast<unsigned char>(text[at]);
        if (c >= 'a' && c <= 'z') {
            result.push_back(static_cast<char>(c - 'a' + 'A'));
        } else if (c == 0xC3U && at + 1 < text.size()) {
            // U+00E0..U+00FE (à..þ) menos U+00F7 (÷): segundo byte 0xA0..0xBE.
            auto next = static_cast<unsigned char>(text[at + 1]);
            if (next >= 0xA0U && next <= 0xBEU && next != 0xB7U) next = static_cast<unsigned char>(next - 0x20U);
            result.push_back(static_cast<char>(c));
            result.push_back(static_cast<char>(next));
            ++at;
        } else {
            result.push_back(static_cast<char>(c));
        }
    }
    return result;
}

std::size_t AppendMenuPresentation(Model& model, float canvasWidth, float canvasHeight, Canvas& canvas,
                                   const Palette& palette, const Hints& hints, const Metrics& metrics) {
    if (!model.IsOpen()) return 0;
    std::size_t drawn = 0;
    // Conta os comandos que chegam à tela de fato.
    class Counting final : public Canvas {
      public:
        Counting(Canvas& inner, std::size_t& count) : mInner(inner), mCount(count) {}
        void FillRect(const Rect& rect, const Color& color, std::uint32_t layer) override {
            ++mCount;
            mInner.FillRect(rect, color, layer);
        }
        void DrawText(FontStyle font, float size, float x, float baseline, std::string_view text, const Color& color,
                      std::uint32_t layer) override {
            if (text.empty()) return;
            ++mCount;
            mInner.DrawText(font, size, x, baseline, text, color, layer);
        }
        float MeasureText(FontStyle font, float size, std::string_view text) const override {
            return mInner.MeasureText(font, size, text);
        }
        FontMetrics Metrics(FontStyle font, float size) const override { return mInner.Metrics(font, size); }

      private:
        Canvas& mInner;
        std::size_t& mCount;
    } counting(canvas, drawn);
    const Frame frame = ComputeFrame(canvasWidth, canvasHeight, metrics);
    Quad(counting, {0.0F, 0.0F, canvasWidth, canvasHeight}, palette.Backdrop, kLayerBackdrop);
    if (model.CardOnly()) {
        Layout cardLayout;
        DrawModal(model, frame, {0.0F, 0.0F, canvasWidth, canvasHeight}, palette, counting, cardLayout);
        model.SetLayout(std::move(cardLayout));
        return drawn;
    }
    Quad(counting, frame.Window, palette.Surface, kLayerWindow);
    Outline(counting, frame.Window, 2.0F * frame.Dp, palette.Border, kLayerBorder);
    Layout layout;
    DrawTabBar(model, frame, palette, hints, counting, layout);
    DrawRows(model, frame, palette, counting, layout);
    DrawRightPane(model, frame, palette, counting, layout);
    DrawStatusAndHints(model, frame, palette, hints, counting, layout);
    // Os botões do modal vêm primeiro: com ele aberto são os únicos alvos.
    Layout modalLayout;
    DrawModal(model, frame, frame.Window, palette, counting, modalLayout);
    modalLayout.Regions.insert(modalLayout.Regions.end(), layout.Regions.begin(), layout.Regions.end());
    if (!model.CurrentModal().has_value()) {
        modalLayout.RowsArea = layout.RowsArea;
        modalLayout.RowStride = layout.RowStride;
        modalLayout.ChoicesArea = layout.ChoicesArea;
        modalLayout.ChoiceStride = layout.ChoiceStride;
    }
    model.SetLayout(std::move(modalLayout));
    return drawn;
}

} // namespace Oot3dNativeGame::Menu
