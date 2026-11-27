#pragma once

// As opções do nosso L3+R3 como linhas do menu novo. Cada painel do menu
// antigo (GraphicsSettingsPanelTab) que tem opções para o console também é
// uma MenuRowSource: entrega seções (uma aba de destino, um título e as
// linhas), que AssembleDocument junta nas abas na ordem fixa abaixo. Aba
// sem linha nossa não aparece (pedido do Gustavo, 27/11: do upstream vem só
// a interface).

#include "oot3d_menu_model.h"

#include <string>
#include <vector>

namespace Oot3dNativeGame::Menu {

// As abas, na ordem do upstream (VÍDEO, GRÁFICOS, CONTROLES, JOGO, AJUDA),
// mais ATUALIZAÇÕES, que é nossa. Sem MODO FOTO: o port não tem.
enum class TabId : std::uint8_t { Video, Graphics, Controls, Game, Updates, Help };
inline constexpr std::size_t kTabCount = 6;

[[nodiscard]] const char* TabTitle(TabId tab) noexcept;

struct Section {
    TabId Tab = TabId::Game;
    // Vira uma linha de título (Heading) antes das linhas; vazio: sem título.
    std::string Title;
    std::vector<Row> Rows;
};

class MenuRowSource {
  public:
    virtual ~MenuRowSource() = default;
    // Chamado ao montar o menu e de novo a cada atualização da aba aberta
    // (estado vivo, como o progresso do download): as linhas leem o dono
    // nos callbacks e os textos fixos podem mudar entre chamadas.
    virtual void AppendMenuSections(std::vector<Section>& sections) = 0;
};

// As seções viram abas na ordem de TabId, cada seção na ordem em que veio;
// seções sem linha e abas vazias ficam de fora.
[[nodiscard]] Document AssembleDocument(const std::vector<Section>& sections);

} // namespace Oot3dNativeGame::Menu
