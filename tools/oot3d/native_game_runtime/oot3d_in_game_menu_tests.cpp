// O menu L3+R3 novo sem ImGui nem jogo, com fontes de linhas sintéticas:
// abre e fecha com o L3+R3, B/Continuar fecham e avisam o L3+R3, só aparecem
// as abas com opção, Sair do jogo pede confirmação, Opções avançadas devolve
// o quadro ao painel antigo até o L3+R3 fechar, e o texto vivo de uma fonte
// (ex.: o progresso do download) é relido a cada atualização.
#include "oot3d_in_game_menu.h"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace Oot3dNativeGame;
using namespace Oot3dNativeGame::Menu;

void Expect(bool condition, const char* what) {
    if (!condition) throw std::runtime_error(what);
}

class FakeSource final : public MenuRowSource {
  public:
    int Toggle = 0;
    std::string Progress = "0 MB";
    int Calls = 0;
    void AppendMenuSections(std::vector<Section>& sections) override {
        ++Calls;
        Row toggle;
        toggle.Key = "Contador de FPS";
        toggle.Kind = RowKind::Toggle;
        toggle.Read = [this] { return Toggle; };
        toggle.Write = [this](int value) {
            Toggle = value;
            return WriteResult{};
        };
        sections.push_back({TabId::Video, "Desempenho", {toggle}});
        Row info;
        info.Key = "Download";
        info.Kind = RowKind::Info;
        info.Text = Progress;
        sections.push_back({TabId::Updates, "", {info}});
    }
};

Input Press(bool Input::*field) {
    Input input;
    input.*field = true;
    return input;
}

// Um quadro com o botão e outro solto.
void Tap(InGameMenu& menu, bool& open, bool Input::*field) {
    menu.Step(open, Press(field), {}, 0.016);
    menu.Step(open, {}, {}, 0.016);
}

const Row* FindRow(const Model& model, const std::string& key) {
    for (const auto& tab : model.Doc().Tabs)
        for (const auto& row : tab.Rows)
            if (row.Key == key) return &row;
    return nullptr;
}

std::size_t TabOf(const Model& model, const std::string& title) {
    for (std::size_t index = 0; index < model.Doc().Tabs.size(); ++index)
        if (model.Doc().Tabs[index].Title == title) return index;
    throw std::runtime_error("aba ausente: " + title);
}

void TestOpenCloseAndTabs() {
    auto source = std::make_shared<FakeSource>();
    InGameMenuOwners owners;
    owners.Sources = {source};
    InGameMenu menu(owners);
    bool open = false;
    int closeRequests = 0;
    menu.CloseRequest = [&] {
        ++closeRequests;
        open = false;
    };
    Expect(menu.Step(false, {}, {}, 0.016) && !menu.Model().IsOpen(), "fechado sem L3+R3");
    open = true;
    Expect(menu.Step(open, {}, {}, 0.016) && menu.Model().IsOpen(), "L3+R3 abre o menu novo");
    const auto& tabs = menu.Model().Doc().Tabs;
    Expect(tabs.size() == 3 && tabs[0].Title == "Vídeo" && tabs[1].Title == "Jogo" && tabs[2].Title == "Atualizações",
           "só as abas com opção: Vídeo, Jogo (Opções avançadas) e Atualizações");
    Expect(FindRow(menu.Model(), "Sair do jogo") == nullptr, "sem ExitGame não há Sair do jogo");
    Tap(menu, open, &Input::Confirm);
    Expect(source->Toggle == 1, "A muda a opção da fonte");
    menu.Step(open, Press(&Input::Back), {}, 0.016);
    Expect(open && closeRequests == 0 && !menu.Model().IsOpen(),
           "com o B ainda apertado o jogo não recebe a entrada (o B iria para o Link)");
    menu.Step(open, {}, {}, 0.016);
    Expect(!open && closeRequests == 1 && !menu.Model().IsOpen(), "B solto: fecha e avisa o L3+R3");
    Expect(menu.Step(open, {}, {}, 0.016), "fechado: nada a desenhar do painel antigo");
    open = true;
    menu.Step(open, {}, {}, 0.016);
    Expect(menu.Model().IsOpen() && menu.Model().TabIndex() == 0, "reabre na mesma aba");
    open = false;
    menu.Step(open, {}, {}, 0.016);
    Expect(!menu.Model().IsOpen() && closeRequests == 1, "L3+R3 fecha sem pedir de novo");
}

void TestExitGame() {
    InGameMenuOwners owners;
    int exits = 0;
    owners.ExitGame = [&] { ++exits; };
    InGameMenu menu(owners);
    bool open = true;
    menu.Step(open, {}, {}, 0.016);
    const auto game = TabOf(menu.Model(), "Jogo");
    while (menu.Model().TabIndex() != game) Tap(menu, open, &Input::TabNext);
    while (menu.Model().FocusedRow()->Key != "Sair do jogo") Tap(menu, open, &Input::Down);
    Tap(menu, open, &Input::Confirm);
    Expect(exits == 0 && menu.Model().CurrentModal().has_value() &&
               menu.Model().CurrentModal()->Title == "Sair do jogo?",
           "Sair do jogo pede confirmação");
    Tap(menu, open, &Input::Back);
    Expect(exits == 0 && !menu.Model().CurrentModal().has_value(), "B cancela");
    Tap(menu, open, &Input::Confirm);
    Tap(menu, open, &Input::Confirm);
    Expect(exits == 1, "A no Sair confirma e fecha o jogo");
}

void TestAdvancedPanel() {
    InGameMenuOwners owners;
    InGameMenu menu(owners);
    bool open = true;
    menu.CloseRequest = [&] { open = false; };
    menu.Step(open, {}, {}, 0.016);
    Expect(menu.Model().Doc().Tabs.size() == 1, "sem fontes só fica a aba Jogo");
    Expect(menu.Model().FocusedRow() != nullptr && menu.Model().FocusedRow()->Key == "Opções avançadas",
           "Opções avançadas na aba Jogo");
    menu.Step(open, Press(&Input::Confirm), {}, 0.016);
    Expect(menu.ShowingAdvanced(), "A abre o painel antigo");
    Expect(!menu.Step(open, {}, {}, 0.016), "com o painel antigo aberto o menu novo não desenha");
    Expect(open, "o L3+R3 continua aberto (o painel antigo usa o mesmo estado)");
    open = false;
    Expect(menu.Step(open, {}, {}, 0.016) && !menu.ShowingAdvanced(), "L3+R3 fecha o painel antigo");
    open = true;
    Expect(menu.Step(open, {}, {}, 0.016) && menu.Model().IsOpen(), "e a próxima abertura volta ao menu novo");

    InGameMenuOwners without;
    without.AdvancedPanel = false;
    InGameMenu bare(without);
    bare.Step(true, {}, {}, 0.016);
    Expect(bare.Model().Doc().Tabs.empty(), "sem nenhuma opção não há aba");
}

void TestLiveRefresh() {
    auto source = std::make_shared<FakeSource>();
    InGameMenuOwners owners;
    owners.Sources = {source};
    InGameMenu menu(owners);
    bool open = true;
    menu.Step(open, {}, {}, 0.016);
    const auto updates = TabOf(menu.Model(), "Atualizações");
    while (menu.Model().TabIndex() != updates) Tap(menu, open, &Input::TabNext);
    source->Progress = "12 MB";
    menu.Step(open, {}, {}, 0.2);
    Expect(FindRow(menu.Model(), "Download")->Text == "0 MB", "antes do intervalo o texto fica");
    menu.Step(open, {}, {}, 0.4);
    Expect(FindRow(menu.Model(), "Download")->Text == "12 MB", "a cada meio segundo as linhas são relidas");
    Expect(menu.Model().TabIndex() == updates, "a atualização não muda a aba");
}

} // namespace

int main() {
    try {
        TestOpenCloseAndTabs();
        TestExitGame();
        TestAdvancedPanel();
        TestLiveRefresh();
    } catch (const std::exception& error) {
        std::cerr << "FALHA: " << error.what() << '\n';
        return 1;
    }
    std::cout << "oot3d_in_game_menu_tests ok\n";
    return 0;
}
