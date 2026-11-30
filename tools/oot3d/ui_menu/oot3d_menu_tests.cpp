// O menu L3+R3 novo fora do jogo, com dado sintético: navegação e edição do
// modelo (testes do upstream coccofresco/TriAevum oot3d_menu_tests.cpp,
// portados para os textos em pt-BR), a apresentação numa tela falsa (alvos
// do toque, maiúsculas, rodapé) e a montagem das abas a partir das seções
// dos nossos painéis (aba sem opção não aparece).
#include "oot3d_menu_canvas.h"
#include "oot3d_menu_model.h"
#include "oot3d_menu_presentation.h"
#include "oot3d_menu_sections.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace Oot3dNativeGame::Menu;

void Expect(bool condition, const char* what) {
    if (!condition) throw std::runtime_error(what);
}

// Medida fixa: meio corpo por caractere (UTF-8 conta por ponto de código).
class FakeCanvas final : public RecordingCanvas {
  public:
    float MeasureText(FontStyle font, float size, std::string_view text) const override {
        std::size_t points = 0;
        for (const unsigned char c : text)
            if ((c & 0xC0U) != 0x80U) ++points;
        return static_cast<float>(points) * size * (font == FontStyle::Heading ? 0.55F : 0.5F);
    }
    FontMetrics Metrics(FontStyle, float size) const override { return {size * 0.8F, size * 0.2F}; }
    [[nodiscard]] bool DrewText(const std::string& text) const {
        return std::any_of(Commands().begin(), Commands().end(),
                           [&](const auto& command) { return command.IsText && command.Text == text; });
    }
    [[nodiscard]] bool DrewTextContaining(const std::string& text) const {
        return std::any_of(Commands().begin(), Commands().end(), [&](const auto& command) {
            return command.IsText && command.Text.find(text) != std::string::npos;
        });
    }
};

struct Store {
    int Toggle = 0;
    int Choice = 1;
    int Number = 10;
    int Actions = 0;
    bool FailWrites = false;
};

Document BuildDocument(Store& store) {
    Document document;
    Tab video;
    video.Title = "Vídeo";
    Row heading;
    heading.Key = "Tela";
    heading.Kind = RowKind::Heading;
    video.Rows.push_back(heading);
    Row toggle;
    toggle.Key = "Contador de FPS";
    toggle.Kind = RowKind::Toggle;
    toggle.Help = "Mostra o FPS no canto.";
    toggle.Read = [&store] { return store.Toggle; };
    toggle.Write = [&store](int value) {
        if (store.FailWrites) return WriteResult{"Não foi possível gravar: disco cheio", true};
        store.Toggle = value;
        return WriteResult{};
    };
    toggle.Modified = [&store] { return store.Toggle != 0; };
    video.Rows.push_back(toggle);
    Row choice;
    choice.Key = "Ampliação";
    choice.Kind = RowKind::Choice;
    choice.Choices = {"Desligado", "FSR", "Linear", "Outro"};
    choice.Read = [&store] { return store.Choice; };
    choice.Write = [&store](int value) {
        store.Choice = value;
        return WriteResult{};
    };
    choice.ChoiceAvailable = [](int value) { return value != 2; };
    video.Rows.push_back(choice);
    Row number;
    number.Key = "Zoom da câmera";
    number.Kind = RowKind::Number;
    number.Minimum = 10;
    number.Maximum = 15;
    number.Step = 1;
    number.Format = [](int value) { return std::to_string(value) + "0%"; };
    number.Read = [&store] { return store.Number; };
    number.Write = [&store](int value) {
        store.Number = value;
        return WriteResult{};
    };
    video.Rows.push_back(number);
    document.Tabs.push_back(video);
    Tab game;
    game.Title = "Jogo";
    Row action;
    action.Key = "Procurar atualização";
    action.Kind = RowKind::Action;
    action.Activate = [&store] {
        ++store.Actions;
        return WriteResult{"Consultando", false};
    };
    game.Rows.push_back(action);
    Row unavailable;
    unavailable.Key = "Câmera livre";
    unavailable.Kind = RowKind::Toggle;
    unavailable.Read = [] { return 0; };
    unavailable.Write = [](int) { return WriteResult{}; };
    unavailable.Available = [] { return false; };
    unavailable.UnavailableReason = "Só durante o jogo.";
    game.Rows.push_back(unavailable);
    Row info;
    info.Key = "Instalada";
    info.Kind = RowKind::Info;
    info.Text = "1.0.2";
    game.Rows.push_back(info);
    document.Tabs.push_back(game);
    return document;
}

Input Press(bool Input::*field) {
    Input input;
    input.*field = true;
    return input;
}

void Tap(Model& model, bool Input::*field) {
    model.Update(Press(field), 0.016);
    model.Update(Input{}, 0.016);
}

void TestModelNavigation() {
    Store store;
    Model model(BuildDocument(store));
    Expect(!model.IsOpen(), "fechado no começo");
    model.Open();
    Expect(model.IsOpen(), "aberto");
    Expect(model.RowIndex() == 1, "a primeira linha focável tem o foco, não o título");
    Expect(model.FocusedRow()->Value == 0, "os valores são lidos ao abrir");
    model.Update(Press(&Input::Confirm), 0.016);
    Expect(store.Toggle == 0, "o botão que abriu não confirma");
    model.Update(Input{}, 0.016);
    Tap(model, &Input::Confirm);
    Expect(store.Toggle == 1 && model.FocusedRow()->Value == 1, "A alterna e relê");
    Expect(model.Status() == "Salvo" && !model.StatusIsError(), "gravação boa diz Salvo");
    Expect(model.FocusedRow()->ValueText() == "Ligado", "toggle em pt-BR");
    Expect(model.FocusedRow()->IsModified, "marca de alterado");
    Tap(model, &Input::Right);
    Expect(store.Toggle == 0 && model.FocusedRow()->ValueText() == "Desligado", "direita alterna de volta");
    Tap(model, &Input::Down);
    Expect(model.RowIndex() == 2, "baixo vai à escolha");
    Tap(model, &Input::Right);
    Expect(store.Choice == 3, "direita pula a escolha indisponível");
    Tap(model, &Input::Right);
    Expect(store.Choice == 0, "as escolhas dão a volta");
    Tap(model, &Input::Left);
    Expect(store.Choice == 3, "esquerda volta dando a volta");
    Tap(model, &Input::Confirm);
    Expect(model.FocusPane() == Pane::Choices && model.ChoiceIndex() == 3, "A abre a lista no valor atual");
    Tap(model, &Input::Up);
    Tap(model, &Input::Up);
    Expect(model.ChoiceIndex() == 1, "cima move o cursor da lista");
    Tap(model, &Input::Confirm);
    Expect(store.Choice == 1 && model.FocusPane() == Pane::Rows, "A aplica e volta");
    Tap(model, &Input::Confirm);
    Tap(model, &Input::Down);
    Tap(model, &Input::Confirm);
    Expect(store.Choice == 1 && model.FocusPane() == Pane::Choices && model.StatusIsError(),
           "a escolha indisponível é recusada com erro");
    Tap(model, &Input::Back);
    Expect(model.FocusPane() == Pane::Rows && model.IsOpen(), "B sai da lista sem fechar o menu");
    Tap(model, &Input::Down);
    Tap(model, &Input::Right);
    Tap(model, &Input::Right);
    Expect(store.Number == 12 && model.FocusedRow()->ValueText() == "120%", "número anda e formata");
    for (int step = 0; step < 10; ++step) Tap(model, &Input::Right);
    Expect(store.Number == 15, "número para no máximo");
    Tap(model, &Input::Down);
    Expect(model.RowIndex() == 1, "baixo dá a volta");
    model.Update(Press(&Input::Up), 0.016);
    model.Update(Input{}, 0.016);
    model.Update(Press(&Input::Left), 0.016);
    Expect(store.Number == 14, "segurar: um passo na borda");
    model.Update(Press(&Input::Left), 0.2);
    Expect(store.Number == 14, "sem repetir antes do atraso");
    model.Update(Press(&Input::Left), 0.2);
    Expect(store.Number == 13, "repete depois do atraso");
    model.Update(Input{}, 0.016);
    Tap(model, &Input::TabNext);
    Expect(model.TabIndex() == 1 && model.RowIndex() == 0, "R: próxima aba, primeira linha");
    Tap(model, &Input::Confirm);
    Expect(store.Actions == 1 && model.Status() == "Consultando", "ação roda e informa");
    Tap(model, &Input::Down);
    Expect(!model.FocusedRow()->Enabled, "linha indisponível fica desligada");
    Tap(model, &Input::Down);
    Expect(model.RowIndex() == 0, "baixo pula a linha de informação");
    Tap(model, &Input::TabNext);
    Expect(model.TabIndex() == 0, "abas dão a volta");
    store.FailWrites = true;
    Tap(model, &Input::Confirm);
    Expect(model.StatusIsError() && model.Status() == "Não foi possível gravar: disco cheio",
           "erro de gravação chega à linha de estado");
    Tap(model, &Input::Back);
    Expect(!model.IsOpen(), "B nas linhas fecha o menu (volta ao jogo)");
}

void TestModal() {
    Store store;
    Model model(BuildDocument(store));
    model.Open();
    int confirmed = 0, cancelled = 0;
    Modal modal;
    modal.Title = "Sair do jogo?";
    modal.Lines = {"O progresso desde o último save será perdido."};
    modal.ConfirmLabel = "Sair";
    modal.OnConfirm = [&] { ++confirmed; };
    modal.OnCancel = [&] { ++cancelled; };
    model.SetModal(modal);
    Expect(model.FocusPane() == Pane::Modal && model.ModalConfirmHighlighted(), "modal com foco no confirmar");
    model.Update(Press(&Input::Confirm), 0.016);
    Expect(confirmed == 0, "o A que já estava apertado não confirma");
    model.Update(Input{}, 0.016);
    Tap(model, &Input::Right);
    Expect(!model.ModalConfirmHighlighted(), "direita destaca Cancelar");
    Tap(model, &Input::Confirm);
    Expect(cancelled == 1 && confirmed == 0 && !model.CurrentModal().has_value(), "A em Cancelar cancela");
    model.SetModal(modal);
    model.Update(Input{}, 0.016);
    Tap(model, &Input::Back);
    Expect(cancelled == 2 && model.IsOpen(), "B cancela o modal e o menu fica");
    model.SetModal(modal);
    model.Update(Input{}, 0.016);
    Tap(model, &Input::Confirm);
    Expect(confirmed == 1, "A confirma");
}

constexpr float kWidth = 1280.0F;
constexpr float kHeight = 720.0F;
const Metrics kHandheld{720.0F / 1080.0F * 1.5F, false};

// O toque (ponteiro) contra o layout do quadro desenhado.
void TestPointer() {
    Store store;
    Model model(BuildDocument(store));
    model.Open();
    FakeCanvas canvas;
    const auto draw = [&] {
        canvas.Clear();
        AppendMenuPresentation(model, kWidth, kHeight, canvas, {}, {}, kHandheld);
    };
    const auto region = [&](HitKind kind, std::size_t index) {
        for (const auto& candidate : model.CurrentLayout().Regions)
            if (candidate.Kind == kind && candidate.Index == index) return candidate;
        throw std::runtime_error(std::string("alvo fora do layout: ") + MenuHitKindName(kind));
    };
    const auto at = [&](HitKind kind, std::size_t index, bool pressed = false) {
        const auto found = region(kind, index);
        Pointer pointer;
        pointer.Present = true;
        pointer.X = found.Area.X + found.Area.Width * 0.5F;
        pointer.Y = found.Area.Y + found.Area.Height * 0.5F;
        pointer.Pressed = pressed;
        return pointer;
    };
    const auto click = [&](HitKind kind, std::size_t index) {
        model.Update(Input{}, at(kind, index, true), 0.016);
        model.Update(Input{}, at(kind, index, false), 0.016);
        draw();
    };
    draw();
    // Duas abas, três linhas focáveis e o botão Continuar.
    Expect(model.CurrentLayout().Regions.size() == 6, "o quadro desenhado tem seus alvos");
    model.Update(Input{}, at(HitKind::Row, 1), 0.016);
    model.Update(Input{}, at(HitKind::Row, 3), 0.016);
    Expect(model.RowIndex() == 3, "passar por cima foca a linha");
    click(HitKind::Row, 1);
    Expect(store.Toggle == 1, "tocar no toggle alterna");
    click(HitKind::Row, 2);
    Expect(model.FocusPane() == Pane::Choices, "tocar na escolha abre a lista");
    click(HitKind::Choice, 3);
    Expect(store.Choice == 3 && model.FocusPane() == Pane::Rows, "tocar num valor aplica");
    click(HitKind::Row, 3);
    click(HitKind::NumberUp, 0);
    Expect(store.Number == 11, "a seta › sobe o número");
    click(HitKind::Tab, 1);
    Expect(model.TabIndex() == 1, "tocar numa aba seleciona");
    click(HitKind::Row, 0);
    Expect(store.Actions == 1, "tocar numa ação roda");
    auto closePointer = at(HitKind::Close, 0, true);
    model.Update(Input{}, closePointer, 0.016);
    Expect(!model.IsOpen(), "tocar em Continuar fecha o menu");
}

void TestPresentation() {
    Store store;
    Model model(BuildDocument(store));
    FakeCanvas canvas;
    Expect(AppendMenuPresentation(model, kWidth, kHeight, canvas, {}, {}, kHandheld) == 0 && canvas.Commands().empty(),
           "menu fechado não desenha");
    model.Open();
    const auto count = AppendMenuPresentation(model, kWidth, kHeight, canvas, {}, {}, kHandheld);
    Expect(count > 25 && count == canvas.Commands().size(), "menu aberto desenha suas partes");
    for (const auto& command : canvas.Commands()) {
        if (command.IsText) continue;
        Expect(command.Area.X >= -0.5F && command.Area.Y >= -0.5F &&
                   command.Area.X + command.Area.Width <= kWidth + 0.5F &&
                   command.Area.Y + command.Area.Height <= kHeight + 0.5F,
               "dentro da tela");
    }
    Expect(canvas.DrewText("VÍDEO") && canvas.DrewText("JOGO"), "títulos das abas em maiúsculas com acento");
    Expect(canvas.DrewText("CONTADOR DE FPS"), "nome da linha em maiúsculas");
    Expect(canvas.DrewTextContaining("Mostra o FPS"), "a descrição da linha focada à direita");
    Expect(canvas.DrewText(kResumeLabel) && canvas.DrewText("L3+R3"), "rodapé com Continuar e L3+R3");
    Expect(canvas.DrewText("Selecionar") && canvas.DrewText("Abas"), "dicas do rodapé em pt-BR");
    Expect(canvas.DrewText("L") && canvas.DrewText("R"), "L e R trocam de aba");
    const auto sorted = canvas.Sorted();
    Expect(std::is_sorted(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.Layer < b.Layer; }),
           "camadas em ordem");
    Tap(model, &Input::Down);
    canvas.Clear();
    const auto withChoices = AppendMenuPresentation(model, kWidth, kHeight, canvas, {}, {}, kHandheld);
    Expect(withChoices > count && canvas.DrewText("Linear"), "a linha de escolha mostra a lista à direita");
    Modal modal;
    modal.Title = "Sair do jogo?";
    modal.Lines = {"O progresso desde o último save será perdido."};
    model.SetModal(modal);
    canvas.Clear();
    Expect(AppendMenuPresentation(model, kWidth, kHeight, canvas, {}, {}, kHandheld) > withChoices &&
               canvas.DrewText("Sair do jogo?") && canvas.DrewText("Cancelar"),
           "o modal desenha por cima");
}

void TestUppercase() {
    Expect(UppercaseUtf8("Vídeo") == "VÍDEO", "í");
    Expect(UppercaseUtf8("ação e câmera") == "AÇÃO E CÂMERA", "ç ã â");
    Expect(UppercaseUtf8("÷ 3x (720p)") == "÷ 3X (720P)", "÷ fica");
    Expect(UppercaseUtf8("\xE2\x80\xB9") == "\xE2\x80\xB9", "fora do Latin-1 fica");
}

Row Option(const std::string& key) {
    Row row;
    row.Key = key;
    row.Kind = RowKind::Toggle;
    row.Read = [] { return 0; };
    row.Write = [](int) { return WriteResult{}; };
    return row;
}

void TestAssemble() {
    std::vector<Section> sections;
    sections.push_back({TabId::Game, "Idioma", {Option("Idioma do jogo")}});
    sections.push_back({TabId::Video, "Resolução", {Option("No dock"), Option("No portátil")}});
    sections.push_back({TabId::Controls, "Vazia", {}});
    sections.push_back({TabId::Game, "", {Option("Sair do jogo")}});
    sections.push_back({TabId::Video, "Desempenho", {Option("Modo desempenho")}});
    const Document document = AssembleDocument(sections);
    Expect(document.Tabs.size() == 2, "aba sem opção não aparece (Controles vazia, Gráficos, Ajuda)");
    Expect(document.Tabs[0].Title == TabTitle(TabId::Video) && document.Tabs[1].Title == TabTitle(TabId::Game),
           "abas na ordem fixa, não na ordem das seções");
    const auto& video = document.Tabs[0].Rows;
    Expect(video.size() == 5 && video[0].Kind == RowKind::Heading && video[0].Key == "Resolução" &&
               video[3].Kind == RowKind::Heading && video[3].Key == "Desempenho",
           "cada seção ganha seu título");
    const auto& game = document.Tabs[1].Rows;
    Expect(game.size() == 3 && game[2].Key == "Sair do jogo", "seção sem título só junta as linhas");
    Expect(std::string(TabTitle(TabId::Video)) == "Vídeo" && std::string(TabTitle(TabId::Updates)) == "Atualizações",
           "títulos em pt-BR");
}

} // namespace

int main() {
    try {
        TestModelNavigation();
        TestModal();
        TestPointer();
        TestPresentation();
        TestUppercase();
        TestAssemble();
    } catch (const std::exception& error) {
        std::cerr << "FALHA: " << error.what() << '\n';
        return 1;
    }
    std::cout << "oot3d_menu_tests ok\n";
    return 0;
}
