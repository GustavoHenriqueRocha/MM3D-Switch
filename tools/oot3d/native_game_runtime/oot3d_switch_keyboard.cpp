// Teclado do console para o teclado de software do 3DS (nome do arquivo novo
// no MM3D): o swkbd do libnx com o que o jogo pediu (dica, texto do botão de
// confirmar, tamanho, validação e texto inicial), como o teclado do 3DS
// mostraria. Sem teclado (o applet não abre), nullopt: o host confirma o
// próprio texto ("Link").
#if defined(__SWITCH__)
#include <switch.h>

#include <algorithm>
#include <optional>
#include <string>

#include "oot3d_switch_keyboard.h"

namespace Oot3dNativeGame {
namespace {

std::string ToUtf8(const std::u16string& text) {
    std::string out(text.size() * 3U + 1U, '\0');
    const ssize_t size = utf16_to_utf8(reinterpret_cast<uint8_t*>(out.data()),
                                       reinterpret_cast<const uint16_t*>(text.data()), text.size());
    out.resize(size > 0 ? static_cast<size_t>(size) : 0U);
    return out;
}

std::u16string ToUtf16(const char* text) {
    std::u16string out(std::char_traits<char>::length(text) + 1U, u'\0');
    const ssize_t size = utf8_to_utf16(reinterpret_cast<uint16_t*>(out.data()),
                                       reinterpret_cast<const uint8_t*>(text), out.size());
    out.resize(size > 0 ? static_cast<size_t>(size) : 0U);
    return out;
}

// Tipo do 3DS (Normal, QWERTY, NumPad, Western) no do Switch.
SwkbdType SwitchType(uint32_t type) {
    switch (type) {
    case 1U: return SwkbdType_QWERTY;
    case 2U: return SwkbdType_NumPad;
    case 3U: return SwkbdType_Latin;
    default: return SwkbdType_Normal;
    }
}

bool Blank(const std::u16string& text) {
    return std::all_of(text.begin(), text.end(), [](char16_t c) { return c == u' ' || c == u'　'; });
}

} // namespace

std::optional<SoftwareKeyboardAnswer> ShowSwitchSoftwareKeyboard(const SoftwareKeyboardRequest& asked) {
    // ValidInput do 3DS: 1 NotEmpty, 2 NotEmptyNotBlank, 3 NotBlank, 4 FixedLength.
    const bool notEmpty = asked.ValidInput == 1U || asked.ValidInput == 2U;
    const bool notBlank = asked.ValidInput == 2U || asked.ValidInput == 3U;
    const bool fixed = asked.ValidInput == 4U && asked.MaxTextLength != 0U;
    std::u16string initial = asked.InitialText;
    for (;;) {
        SwkbdConfig keyboard;
        if (R_FAILED(swkbdCreate(&keyboard, 0))) return std::nullopt;
        swkbdConfigMakePresetDefault(&keyboard);
        swkbdConfigSetType(&keyboard, SwitchType(asked.Type));
        if (asked.MaxTextLength != 0U) swkbdConfigSetStringLenMax(&keyboard, asked.MaxTextLength);
        if (fixed) {
            swkbdConfigSetStringLenMin(&keyboard, asked.MaxTextLength);
        } else if (notEmpty) {
            swkbdConfigSetStringLenMin(&keyboard, 1U);
        }
        const std::string hint = ToUtf8(asked.HintText);
        const std::string start = ToUtf8(initial);
        // O botão de confirmar é o da direita.
        const std::string ok =
            asked.Buttons != 0U ? ToUtf8(asked.ButtonText[asked.Buttons - 1U]) : std::string{};
        if (!hint.empty()) swkbdConfigSetGuideText(&keyboard, hint.c_str());
        if (!start.empty()) swkbdConfigSetInitialText(&keyboard, start.c_str());
        if (!ok.empty()) swkbdConfigSetOkButtonText(&keyboard, ok.c_str());
        char typed[0x400] = {};
        const Result rc = swkbdShow(&keyboard, typed, sizeof(typed));
        swkbdClose(&keyboard);
        if (rc == MAKERESULT(Module_Libnx, LibnxError_LibAppletBadExit)) {
            // B: o botão da esquerda, se o jogo deu um; sem ele, o teclado
            // do 3DS não fecha, então abre de novo.
            if (asked.Buttons >= 2U) return SoftwareKeyboardAnswer{false, {}};
            continue;
        }
        if (R_FAILED(rc)) return std::nullopt;
        std::u16string text = ToUtf16(typed);
        if (notBlank && Blank(text)) {
            initial = text;
            continue;
        }
        return SoftwareKeyboardAnswer{true, std::move(text)};
    }
}

} // namespace Oot3dNativeGame
#endif
