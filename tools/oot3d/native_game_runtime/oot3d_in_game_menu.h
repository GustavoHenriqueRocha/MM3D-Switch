#pragma once

// O menu L3+R3 do console com a interface do menu de jogo do upstream
// (coccofresco/TriAevum, oot3d_in_game_menu.cpp do Moonfall Curse / Echoes
// of Time: abas, descrição à direita, rodapé, navegação por botões e toque)
// e SÓ as opções que o nosso L3+R3 já tinha (pedido do Gustavo, 27/11):
// cada painel do menu antigo que é uma Menu::MenuRowSource entrega as suas
// linhas; aba sem opção nossa não aparece. O que ainda não virou linha
// (luzes da cena, estados salvos, remapear botões, ferramentas de dev) fica
// no painel antigo, aberto por "Opções avançadas".

#include "oot3d_menu_model.h"
#include "oot3d_menu_sections.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

struct InGameMenuOwners {
    // Os painéis do menu antigo que dão linhas (os MenuRowSource entre as
    // abas instaladas), na ordem do menu antigo.
    std::vector<std::shared_ptr<Menu::MenuRowSource>> Sources;
    // Fecha o jogo como HOME > Fechar (Fast::Oot3d::RequestExitGame); vazio:
    // sem a linha Sair do jogo.
    std::function<void()> ExitGame;
    // Mostra o painel antigo no lugar do menu novo até o L3+R3 fechar.
    bool AdvancedPanel = true;
};

class InGameMenu {
  public:
    explicit InGameMenu(InGameMenuOwners owners);

    // As seções de todas as fontes e as do próprio menu (Sair do jogo,
    // Opções avançadas), na ordem em que vieram.
    [[nodiscard]] std::vector<Menu::Section> CollectSections();
    // Monta de novo as abas: ao abrir e a cada atualização da aba atual. Com
    // as mesmas abas o foco fica na linha de mesmo nome.
    void Rebuild();

    // Um quadro: abre/fecha conforme `open` (o L3+R3) e processa a entrada.
    // Devolve false quando o painel antigo deve ser desenhado no lugar
    // (Opções avançadas). Quando o próprio menu fecha (B, Continuar),
    // CloseRequest avisa o L3+R3. O desenho fica com o chamador
    // (oot3d_menu_imgui.cpp no console).
    bool Step(bool open, const Menu::Input& input, const Menu::Pointer& pointer, double elapsedSeconds);
    [[nodiscard]] bool ShowingAdvanced() const noexcept { return mAdvanced; }

    [[nodiscard]] Menu::Model& Model() noexcept { return mModel; }
    std::function<void()> CloseRequest;

  private:
    InGameMenuOwners mOwners;
    Menu::Model mModel;
    bool mWasOpen = false;
    bool mAdvanced = false;
    bool mClosing = false; // fechou com o botão ainda apertado: solta o L3+R3 quando soltar
    double mRefreshTimer = 0.0;
};

// Liga o menu ao L3+R3 do console: o apresentador do Fast3dGui e as fontes
// (oot3d_menu_imgui.cpp).
void InstallInGameMenu(std::shared_ptr<InGameMenu> menu);

} // namespace Oot3dNativeGame
