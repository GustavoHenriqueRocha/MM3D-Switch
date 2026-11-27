// As linhas do menu L3+R3 novo gravam os mesmos arquivos que o painel
// antigo: config/ de vídeo, o idioma e o arquivo de controles, numa pasta
// temporária sintética (sem jogo, ROM nem SD).
#include "oot3d_menu_rows.h"

#include "oot3d_menu_model.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace Oot3dNativeGame;
using namespace Oot3dNativeGame::Menu;

void Expect(bool condition, const char* what) {
    if (!condition) throw std::runtime_error(what);
}

std::filesystem::path FreshDirectory(const char* name) {
    const auto path = std::filesystem::temp_directory_path() / "triaevum_menu_rows_tests" / name;
    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);
    return path;
}

Row* Find(Document& document, const std::string& key) {
    for (auto& tab : document.Tabs)
        for (auto& row : tab.Rows)
            if (row.Key == key) return &row;
    throw std::runtime_error("linha ausente: " + key);
}

void TestVideo() {
    const auto config = FreshDirectory("video");
    auto state = std::make_shared<VideoMenuState>();
    state->Config = config;
    state->Boot = state->Settings = VideoSettings::Load(config);
    std::vector<Section> sections;
    AppendVideoMenuSections(state, sections);
    Document document = AssembleDocument(sections);
    Expect(document.Tabs.size() == 1 && document.Tabs[0].Title == "Vídeo", "as opções de vídeo vão para a aba Vídeo");
    Row* docked = Find(document, "Resolução no dock");
    Expect(docked->Read() == 0 && !docked->Modified(), "sem arquivo: 2x, o padrão");
    auto result = docked->Write(4);
    Expect(!result.Error && result.Message == "Salvo. Feche e abra o jogo para aplicar.", "gravou e pede reabrir");
    Expect(VideoSettings::Load(config).DockedScale == 4.0F && docked->Read() == 4 && docked->Modified(),
           "config/resolution_scale_docked = 4x");
    Row* fps = Find(document, "FPS");
    fps->Write(1);
    Expect(std::filesystem::exists(config / "fps60"), "60 FPS cria config/fps60");
    fps->Write(0);
    Expect(!std::filesystem::exists(config / "fps60"), "30 FPS apaga config/fps60");
    Find(document, "Ampliação")->Write(2);
    Expect(VideoSettings::Load(config).Upscaler == VideoSettings::Upscale::Linear, "Linear grava config/upscaler");
    Find(document, "Filtro anisotrópico")->Write(0);
    Expect(!VideoSettings::Load(config).Anisotropy, "filtro desligado grava config/anisotropy");
    Find(document, "Filtro anisotrópico")->Write(1);
    Find(document, "Ampliação")->Write(0);
    result = docked->Write(0);
    Expect(!result.Error && result.Message == "Valores em uso.", "de volta ao que está em uso");
    Expect(Find(document, "Resolução no portátil")->Choices.size() == 5, "portátil até 3x (720p)");
}

void TestLanguage() {
    const auto directory = FreshDirectory("language");
    auto language = std::make_shared<GameLanguageSettings>(
        directory / "language.json", std::vector<GameLanguage>{{"en", "English", 1}, {"es", "Português (BR)", 5}});
    std::vector<Section> sections;
    AppendLanguageMenuSections(language, sections);
    Document document = AssembleDocument(sections);
    Expect(document.Tabs.size() == 1 && document.Tabs[0].Title == "Jogo", "o idioma vai para a aba Jogo");
    Row* row = Find(document, "Idioma do jogo");
    Expect(row->Choices.size() == 2 && row->Choices[1] == "Português (BR)", "os idiomas disponíveis pelo nome");
    const int before = row->Read();
    const auto result = row->Write(before == 0 ? 1 : 0);
    Expect(!result.Error && language->Selected() == (before == 0 ? "es" : "en"), "a escolha passa pelo dono");
    Expect(std::filesystem::exists(directory / "language.json"), "e grava o arquivo do idioma");
}

void TestControls() {
    const auto directory = FreshDirectory("controls");
    auto controls = std::make_shared<NativeControlConfigRuntime>(directory / "controls.json", NativeControlDefaults());
    std::vector<Section> sections;
    AppendControlMenuSections(controls, sections);
    Document document = AssembleDocument(sections);
    Expect(document.Tabs.size() == 1 && document.Tabs[0].Title == "Controles", "a mira vai para a aba Controles");
    Row* source = Find(document, "Fonte da mira");
    Row* gyro = Find(document, "Sensibilidade do giroscópio");
    Expect(source->Choices[static_cast<std::size_t>(source->Read())] == "Automática", "fonte automática por padrão");
    Expect(gyro->Available() && gyro->Read() == 100, "giroscópio 1,00x disponível no automático");
    auto result = gyro->Write(150);
    Expect(!result.Error && controls->Snapshot().Config.ControllerGyroscopeSensitivity == 1.5F, "giroscópio 1,50x");
    Expect(std::filesystem::exists(directory / "controls.json"), "grava o arquivo de controles");
    Expect(gyro->Format(150) == "1,50x", "formato com vírgula");
    source->Write(3); // analógico direito
    Expect(controls->Snapshot().Config.NativeAimSource == NativeMotionSource::RightStick, "fonte no analógico direito");
    Expect(!gyro->Available() && Find(document, "Velocidade do analógico direito")->Available(),
           "sem giroscópio na fonte, a linha do giroscópio desliga");
    Find(document, "Inverter mira na vertical")->Write(1);
    Expect(controls->Snapshot().Config.NativeAimInvertY, "inverter Y");
    Find(document, "Zona morta do movimento")->Write(25);
    Expect(controls->Snapshot().Config.MovementStickDeadZonePercent == 25, "zona morta");
    NativeControlConfig reloaded;
    std::string error;
    Expect(LoadNativeControlConfig(directory / "controls.json", &reloaded, &error) &&
               reloaded.ControllerGyroscopeSensitivity == 1.5F && reloaded.NativeAimInvertY &&
               reloaded.MovementStickDeadZonePercent == 25,
           "o arquivo relido tem as mudanças");
}

} // namespace

int main() {
    try {
        TestVideo();
        TestLanguage();
        TestControls();
    } catch (const std::exception& error) {
        std::cerr << "FALHA: " << error.what() << '\n';
        return 1;
    }
    std::cout << "oot3d_menu_rows_tests ok\n";
    return 0;
}
