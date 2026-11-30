#pragma once

#include <atomic>
#include <functional>

namespace Fast::Oot3d {

// Debug menu on the console (like Ship of Harkinian's): both stick buttons
// (L3+R3, unused by OoT3D) open and close a window with the application
// settings tabs (Dev Tools warp, savestates, ...). While it is open the game
// gets no input and the controller drives ImGui.
class DebugMenuCombo {
  public:
    // One sample of "both stick buttons held"; true once per press.
    bool Update(bool held) noexcept {
        const bool pressed = held && !mHeld;
        mHeld = held;
        return pressed;
    }

  private:
    bool mHeld = false;
};

inline std::atomic<bool>& DebugMenuOpenFlag() noexcept {
    static std::atomic<bool> open{false};
    return open;
}

inline bool DebugMenuOpen() noexcept {
    return DebugMenuOpenFlag().load(std::memory_order_relaxed);
}

inline void ToggleDebugMenu() noexcept {
    auto& open = DebugMenuOpenFlag();
    bool current = open.load(std::memory_order_relaxed);
    while (!open.compare_exchange_weak(current, !current, std::memory_order_relaxed)) {
    }
}

// O menu L3+R3 novo (tools/oot3d/native_game_runtime/oot3d_in_game_menu.h)
// se desenha no lugar das abas: chamado a cada quadro do ImGui com o estado
// do L3+R3; devolve false quando o painel completo (as abas antigas) deve
// ser desenhado neste quadro. Vazio: só o painel antigo.
inline std::function<bool(bool open)>& DebugMenuPresenter() noexcept {
    static std::function<bool(bool)> presenter;
    return presenter;
}

// As fontes do menu novo entram no atlas do ImGui antes do primeiro quadro
// (Fast3dGui::Init): o deko3d sobe o atlas uma vez só.
inline std::function<void()>& DebugMenuFontLoader() noexcept {
    static std::function<void()> loader;
    return loader;
}

} // namespace Fast::Oot3d
