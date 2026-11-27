#include "oot3d_in_game_menu.h"

#include <utility>

namespace Oot3dNativeGame {
namespace {

// A cada meio segundo as linhas da aba aberta são relidas (estado vivo, como
// no InGameMenu do upstream: kLiveRefreshSeconds).
constexpr double kLiveRefreshSeconds = 0.5;

// Ação que só abre um modal ou troca de tela: a linha de estado fica em
// branco (o modelo escreveria "Feito" numa mensagem vazia).
const char* const kNoStatus = " ";

bool SameTabs(const Menu::Document& a, const Menu::Document& b) {
    if (a.Tabs.size() != b.Tabs.size()) return false;
    for (std::size_t index = 0; index < a.Tabs.size(); ++index)
        if (a.Tabs[index].Title != b.Tabs[index].Title) return false;
    return true;
}

} // namespace

InGameMenu::InGameMenu(InGameMenuOwners owners)
    : mOwners(std::move(owners)), mModel(Menu::Document{}) {}

std::vector<Menu::Section> InGameMenu::CollectSections() {
    std::vector<Menu::Section> sections;
    for (const auto& source : mOwners.Sources)
        if (source) source->AppendMenuSections(sections);
    Menu::Section session{Menu::TabId::Game, "Sessão", {}};
    if (mOwners.ExitGame) {
        Menu::Row exit;
        exit.Key = "Sair do jogo";
        exit.Kind = Menu::RowKind::Action;
        exit.Help = "Fecha o jogo como HOME > Fechar. O progresso desde o último save será perdido.";
        exit.Activate = [this] {
            Menu::Modal modal;
            modal.Title = "Sair do jogo?";
            modal.Lines = {"O progresso desde o último save será perdido."};
            modal.ConfirmLabel = "Sair";
            modal.OnConfirm = [this] {
                if (mOwners.ExitGame) mOwners.ExitGame();
            };
            mModel.SetModal(std::move(modal));
            return Menu::WriteResult{kNoStatus, false};
        };
        session.Rows.push_back(std::move(exit));
    }
    if (mOwners.AdvancedPanel) {
        Menu::Row advanced;
        advanced.Key = "Opções avançadas";
        advanced.Kind = Menu::RowKind::Action;
        advanced.Help = "Abre o painel completo de antes, com o que ainda não está neste menu (como luzes da cena, "
                        "estados salvos e remapear botões). L3+R3 fecha; a próxima abertura volta a este menu.";
        advanced.Activate = [this] {
            mAdvanced = true;
            return Menu::WriteResult{kNoStatus, false};
        };
        session.Rows.push_back(std::move(advanced));
    }
    sections.push_back(std::move(session));
    return sections;
}

void InGameMenu::Rebuild() {
    Menu::Document document = Menu::AssembleDocument(CollectSections());
    if (!SameTabs(document, mModel.Doc())) {
        const bool open = mModel.IsOpen();
        mModel = Menu::Model(std::move(document));
        if (open) mModel.Open();
        return;
    }
    // Primeiro as outras abas, por último a atual (que relê os valores).
    for (std::size_t index = 0; index < document.Tabs.size(); ++index)
        if (index != mModel.TabIndex()) mModel.ReplaceTab(index, std::move(document.Tabs[index]));
    if (mModel.TabIndex() < document.Tabs.size())
        mModel.ReplaceTab(mModel.TabIndex(), std::move(document.Tabs[mModel.TabIndex()]));
}

bool InGameMenu::Step(bool open, const Menu::Input& input, const Menu::Pointer& pointer, double elapsedSeconds) {
    if (!open) {
        if (mModel.IsOpen()) mModel.Close();
        mWasOpen = false;
        mAdvanced = false;
        mClosing = false;
        return true;
    }
    if (mAdvanced) return false;
    if (mClosing) {
        // O jogo só volta a ter a entrada com A, B e o toque soltos: senão o
        // botão que fechou o menu chegaria ao jogo (o B é a espada do Link).
        if (input.Confirm || input.Back || pointer.Pressed) return true;
        mClosing = false;
        mWasOpen = false;
        if (CloseRequest) CloseRequest();
        return true;
    }
    if (!mWasOpen) {
        Rebuild();
        mModel.Open();
        mWasOpen = true;
        mRefreshTimer = 0.0;
    }
    mModel.Update(input, pointer, elapsedSeconds);
    if (!mModel.IsOpen()) {
        mClosing = true;
        return Step(open, input, pointer, 0.0);
    }
    if (mAdvanced) return false;
    mRefreshTimer += elapsedSeconds;
    if (mRefreshTimer >= kLiveRefreshSeconds && !mModel.CurrentModal().has_value()) {
        mRefreshTimer = 0.0;
        Rebuild();
    }
    return true;
}

} // namespace Oot3dNativeGame
