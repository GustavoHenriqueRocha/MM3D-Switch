#pragma once
// O teclado do console no lugar do teclado de software do 3DS (Switch).

#include <optional>

#include "oot3d_native_a32_ctr_host.h"

namespace Oot3dNativeGame {

// Mostra o swkbd com o que o jogo pediu; nullopt quando ele não abre.
std::optional<SoftwareKeyboardAnswer> ShowSwitchSoftwareKeyboard(const SoftwareKeyboardRequest& asked);

} // namespace Oot3dNativeGame
