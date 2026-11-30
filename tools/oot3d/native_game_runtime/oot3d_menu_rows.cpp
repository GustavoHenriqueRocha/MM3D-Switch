#include "oot3d_menu_rows.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <span>
#include <utility>

namespace Oot3dNativeGame {
namespace {

using Menu::Row;
using Menu::RowKind;
using Menu::WriteResult;

Row Choice(std::string key, std::string help, std::vector<std::string> choices, std::function<int()> read,
           std::function<WriteResult(int)> write) {
    Row row;
    row.Key = std::move(key);
    row.Kind = RowKind::Choice;
    row.Help = std::move(help);
    row.Choices = std::move(choices);
    row.Read = std::move(read);
    row.Write = std::move(write);
    return row;
}

Row Toggle(std::string key, std::string help, std::function<int()> read, std::function<WriteResult(int)> write) {
    Row row;
    row.Key = std::move(key);
    row.Kind = RowKind::Toggle;
    row.Help = std::move(help);
    row.Read = std::move(read);
    row.Write = std::move(write);
    return row;
}

Row Number(std::string key, std::string help, int minimum, int maximum, int step, std::function<std::string(int)> format,
           std::function<int()> read, std::function<WriteResult(int)> write) {
    Row row;
    row.Key = std::move(key);
    row.Kind = RowKind::Number;
    row.Help = std::move(help);
    row.Minimum = minimum;
    row.Maximum = maximum;
    row.Step = step;
    row.Format = std::move(format);
    row.Read = std::move(read);
    row.Write = std::move(write);
    return row;
}

std::string Hundredths(int value) {
    char text[16];
    std::snprintf(text, sizeof(text), "%d,%02dx", value / 100, value % 100);
    return text;
}

// ---- Vídeo --------------------------------------------------------------------

template <std::size_t N>
std::vector<std::string> ScaleLabels(const std::array<VideoScaleOption, N>& options) {
    std::vector<std::string> labels;
    for (const auto& option : options) labels.emplace_back(option.Label);
    return labels;
}

template <std::size_t N>
int ScaleIndex(const std::array<VideoScaleOption, N>& options, float scale) {
    for (std::size_t index = 0; index < N; ++index)
        if (options[index].Scale == scale) return static_cast<int>(index);
    // Um valor fora da lista (arquivo editado à mão): a opção mais próxima.
    std::size_t best = 0;
    for (std::size_t index = 1; index < N; ++index)
        if (std::abs(options[index].Scale - scale) < std::abs(options[best].Scale - scale)) best = index;
    return static_cast<int>(best);
}

WriteResult SaveVideo(VideoMenuState& state) {
    state.Error = state.Settings.Save(state.Config);
    if (!state.Error.empty()) return {"Não foi possível gravar config/" + state.Error + ".", true};
    if (state.Settings != state.Boot) return {"Salvo. Feche e abra o jogo para aplicar.", false};
    return {"Valores em uso.", false};
}

} // namespace

void AppendVideoMenuSections(const std::shared_ptr<VideoMenuState>& state, std::vector<Menu::Section>& sections) {
    if (!state) return;
    const VideoSettings defaults;
    Menu::Section resolution{Menu::TabId::Video, "Resolução", {}};
    auto docked = Choice(
        "Resolução no dock",
        "A imagem do jogo é a tela de cima do 3DS (400x240) vezes esta escala, com o console na TV. Mais alta fica "
        "mais nítida e pesa mais na GPU. Vale na próxima abertura do jogo.",
        ScaleLabels(kVideoDockedScales), [state] { return ScaleIndex(kVideoDockedScales, state->Settings.DockedScale); },
        [state](int value) {
            state->Settings.DockedScale = kVideoDockedScales[static_cast<std::size_t>(value)].Scale;
            return SaveVideo(*state);
        });
    docked.Modified = [state, defaults] { return state->Settings.DockedScale != defaults.DockedScale; };
    resolution.Rows.push_back(std::move(docked));
    auto handheld = Choice(
        "Resolução no portátil",
        "A mesma escala com o console na mão (tela de 720p). Vale na próxima abertura do jogo.",
        ScaleLabels(kVideoHandheldScales),
        [state] { return ScaleIndex(kVideoHandheldScales, state->Settings.HandheldScale); },
        [state](int value) {
            state->Settings.HandheldScale = kVideoHandheldScales[static_cast<std::size_t>(value)].Scale;
            return SaveVideo(*state);
        });
    handheld.Modified = [state, defaults] { return state->Settings.HandheldScale != defaults.HandheldScale; };
    resolution.Rows.push_back(std::move(handheld));
    sections.push_back(std::move(resolution));

    Menu::Section image{Menu::TabId::Video, "Imagem", {}};
    auto fps = Choice("FPS",
                      "60 FPS desenha um quadro entre dois passos do jogo, que segue a 30 passos por segundo. Vale "
                      "na próxima abertura do jogo.",
                      {"30 FPS", "60 FPS (interpolado)"}, [state] { return state->Settings.Fps60 ? 1 : 0; },
                      [state](int value) {
                          state->Settings.Fps60 = value == 1;
                          return SaveVideo(*state);
                      });
    fps.Modified = [state, defaults] { return state->Settings.Fps60 != defaults.Fps60; };
    image.Rows.push_back(std::move(fps));
    auto upscaler = Choice("Ampliação",
                           "Como a imagem do jogo chega ao tamanho da tela. Linear é o mais leve. Vale na próxima "
                           "abertura do jogo.",
                           {"FSR + nitidez (padrão)", "FSR sem nitidez", "Linear (mais leve)"},
                           [state] { return static_cast<int>(state->Settings.Upscaler); },
                           [state](int value) {
                               state->Settings.Upscaler = static_cast<VideoSettings::Upscale>(value);
                               return SaveVideo(*state);
                           });
    upscaler.Modified = [state, defaults] { return state->Settings.Upscaler != defaults.Upscaler; };
    image.Rows.push_back(std::move(upscaler));
    auto anisotropy = Choice("Filtro anisotrópico",
                             "Deixa nítidas as texturas vistas de lado (chão, paredes). Vale na próxima abertura do "
                             "jogo.",
                             {"Desligado", "4x (padrão)"}, [state] { return state->Settings.Anisotropy ? 1 : 0; },
                             [state](int value) {
                                 state->Settings.Anisotropy = value == 1;
                                 return SaveVideo(*state);
                             });
    anisotropy.Modified = [state, defaults] { return state->Settings.Anisotropy != defaults.Anisotropy; };
    image.Rows.push_back(std::move(anisotropy));
    sections.push_back(std::move(image));
}

// ---- Idioma -------------------------------------------------------------------

void AppendLanguageMenuSections(const std::shared_ptr<GameLanguageSettings>& language,
                                std::vector<Menu::Section>& sections) {
    if (!language || language->Available().empty()) return;
    std::vector<std::string> labels;
    for (const auto& available : language->Available()) labels.push_back(available.Label);
    auto row = Choice(
        "Idioma do jogo",
        "O idioma dos textos do jogo. Vale na próxima abertura do jogo, não ao carregar um estado salvo.",
        std::move(labels),
        [language] {
            const auto& available = language->Available();
            for (std::size_t index = 0; index < available.size(); ++index)
                if (available[index].Code == language->Selected()) return static_cast<int>(index);
            return 0;
        },
        [language](int value) {
            const auto& available = language->Available();
            if (value < 0 || static_cast<std::size_t>(value) >= available.size()) return WriteResult{};
            if (!language->Select(available[static_cast<std::size_t>(value)].Code))
                return WriteResult{"Não foi possível gravar o idioma: " + language->Error(), true};
            if (language->Selected() != language->BootLanguage())
                return WriteResult{"Salvo. Feche e abra o jogo para aplicar.", false};
            return WriteResult{};
        });
    sections.push_back({Menu::TabId::Game, "Idioma", {std::move(row)}});
}

// ---- Controles ----------------------------------------------------------------

namespace {

bool Uses(NativeMotionSource configured, NativeMotionSource source) {
    return configured == source || configured == NativeMotionSource::Automatic;
}

// Fonte da mira: a ordem do painel antigo (kMotionSources).
constexpr std::array<NativeMotionSource, 8> kAimSources{
    NativeMotionSource::Disabled,
    NativeMotionSource::DigitalLook,
    NativeMotionSource::Mouse,
    NativeMotionSource::RightStick,
    NativeMotionSource::ControllerGyroscope,
    NativeMotionSource::ControllerAccelerometer,
    NativeMotionSource::ControllerMotion,
    NativeMotionSource::Automatic,
};

} // namespace

void AppendControlMenuSections(const std::shared_ptr<NativeControlConfigRuntime>& controls,
                               std::vector<Menu::Section>& sections) {
    if (!controls) return;
    const auto config = [controls] { return controls->Snapshot().Config; };
    // Grava o arquivo de controles (como Save controls no painel antigo).
    const auto apply = [controls](const NativeControlConfig& changed) {
        std::string error;
        const bool saved = controls->Persistent() ? controls->Apply(changed, &error) : controls->Preview(changed, &error);
        if (!saved) return WriteResult{error.empty() ? "Não foi possível gravar os controles." : error, true};
        return WriteResult{controls->Persistent() ? "Salvo" : "Só nesta sessão", false};
    };
    const auto edit = [config, apply](std::function<void(NativeControlConfig&, int)> mutate) {
        return [config, apply, mutate](int value) {
            auto changed = config();
            mutate(changed, value);
            return apply(changed);
        };
    };
    const NativeControlConfig defaults = NativeControlDefaults();

    Menu::Section aim{Menu::TabId::Controls, "Mira", {}};
    auto source = Choice(
        "Fonte da mira",
        "O que move a mira em primeira pessoa (arco, gancho). Automática usa o analógico direito e o "
        "giroscópio quando o controle tem.",
        {"Desligada", "Visão digital", "Mouse", "Analógico direito", "Giroscópio", "Acelerômetro",
         "Giroscópio + acelerômetro", "Automática"},
        [config] {
            const auto found = std::find(kAimSources.begin(), kAimSources.end(), config().NativeAimSource);
            return found == kAimSources.end() ? 7 : static_cast<int>(found - kAimSources.begin());
        },
        edit([](NativeControlConfig& c, int value) { c.NativeAimSource = kAimSources[static_cast<std::size_t>(value)]; }));
    source.Modified = [config, defaults] { return config().NativeAimSource != defaults.NativeAimSource; };
    aim.Rows.push_back(std::move(source));
    auto stick = Number(
        "Velocidade do analógico direito", "Quantos graus por segundo a mira gira com o analógico direito no fim.",
        30, 720, 15, [](int value) { return std::to_string(value) + "°/s"; },
        [config] { return static_cast<int>(std::lround(config().RightStickAimMaximumDegreesPerSecond)); },
        edit([](NativeControlConfig& c, int value) { c.RightStickAimMaximumDegreesPerSecond = static_cast<float>(value); }));
    stick.Available = [config] {
        const auto aimSource = config().NativeAimSource;
        return Uses(aimSource, NativeMotionSource::RightStick) || Uses(aimSource, NativeMotionSource::DigitalLook);
    };
    stick.UnavailableReason = "Só com a fonte da mira no analógico direito, visão digital ou automática.";
    aim.Rows.push_back(std::move(stick));
    auto gyro = Number(
        "Sensibilidade do giroscópio", "Quanto a mira segue o giro do console ou do controle.", 10, 400, 5,
        Hundredths, [config] { return static_cast<int>(std::lround(config().ControllerGyroscopeSensitivity * 100.0F)); },
        edit([](NativeControlConfig& c, int value) { c.ControllerGyroscopeSensitivity = static_cast<float>(value) / 100.0F; }));
    gyro.Available = [config] {
        const auto aimSource = config().NativeAimSource;
        return Uses(aimSource, NativeMotionSource::ControllerGyroscope) ||
               aimSource == NativeMotionSource::ControllerMotion;
    };
    gyro.UnavailableReason = "Só com a fonte da mira no giroscópio, em giroscópio + acelerômetro ou automática.";
    aim.Rows.push_back(std::move(gyro));
    auto accelerometer = Number(
        "Sensibilidade do acelerômetro", "Quanto a mira segue a inclinação do console ou do controle.", 10, 400, 5,
        Hundredths,
        [config] { return static_cast<int>(std::lround(config().ControllerAccelerometerSensitivity * 100.0F)); },
        edit([](NativeControlConfig& c, int value) {
            c.ControllerAccelerometerSensitivity = static_cast<float>(value) / 100.0F;
        }));
    accelerometer.Available = [config] {
        const auto aimSource = config().NativeAimSource;
        return Uses(aimSource, NativeMotionSource::ControllerAccelerometer) ||
               aimSource == NativeMotionSource::ControllerMotion;
    };
    accelerometer.UnavailableReason =
        "Só com a fonte da mira no acelerômetro, em giroscópio + acelerômetro ou automática.";
    aim.Rows.push_back(std::move(accelerometer));
    aim.Rows.push_back(Toggle("Inverter mira na horizontal", "Troca esquerda e direita na mira.",
                              [config] { return config().NativeAimInvertX ? 1 : 0; },
                              edit([](NativeControlConfig& c, int value) { c.NativeAimInvertX = value != 0; })));
    aim.Rows.push_back(Toggle("Inverter mira na vertical", "Troca cima e baixo na mira.",
                              [config] { return config().NativeAimInvertY ? 1 : 0; },
                              edit([](NativeControlConfig& c, int value) { c.NativeAimInvertY = value != 0; })));
    sections.push_back(std::move(aim));

    Menu::Section sticks{Menu::TabId::Controls, "Analógicos e gatilhos", {}};
    const auto percent = [](int value) { return std::to_string(value) + "%"; };
    sticks.Rows.push_back(Number("Zona morta do movimento",
                                 "Quanto o analógico do movimento precisa sair do centro para o Link andar.", 0, 50, 1,
                                 percent, [config] { return config().MovementStickDeadZonePercent; },
                                 edit([](NativeControlConfig& c, int value) { c.MovementStickDeadZonePercent = value; })));
    sticks.Rows.push_back(Number("Zona morta da câmera",
                                 "Quanto o analógico da câmera e da mira precisa sair do centro para agir.", 0, 50, 1,
                                 percent, [config] { return config().LookStickDeadZonePercent; },
                                 edit([](NativeControlConfig& c, int value) { c.LookStickDeadZonePercent = value; })));
    sticks.Rows.push_back(Number("Zona morta dos gatilhos", "Quanto ZL e ZR precisam descer para contar como apertados.",
                                 0, 50, 1, percent, [config] { return config().TriggerDeadZonePercent; },
                                 edit([](NativeControlConfig& c, int value) { c.TriggerDeadZonePercent = value; })));
    sections.push_back(std::move(sticks));

    Menu::Section motion{Menu::TabId::Controls, "Sensores de movimento", {}};
    Row calibrate;
    calibrate.Key = "Calibrar o movimento";
    calibrate.Kind = RowKind::Action;
    calibrate.Help = "Deixe o console ou o controle parado na posição neutra de mirar e confirme: o jogo mede o "
                     "repouso dos sensores.";
    calibrate.Activate = [controls] {
        const auto status = controls->CalibrationStatus();
        if (status.Active) {
            controls->CancelMotionCalibration();
            return WriteResult{"Calibração cancelada", false};
        }
        const auto sensors = controls->MotionStatus();
        if (!sensors.GyroscopeValid && !sensors.AccelerometerValid)
            return WriteResult{"Sem leitura dos sensores neste controle.", true};
        controls->BeginMotionCalibration();
        return WriteResult{"Calibrando: deixe parado", false};
    };
    motion.Rows.push_back(std::move(calibrate));
    Row reset;
    reset.Key = "Redefinir a calibração";
    reset.Kind = RowKind::Action;
    reset.Help = "Volta os sensores à calibração de fábrica.";
    reset.Activate = [controls] {
        std::string error;
        if (!controls->ResetMotionCalibration(&error)) return WriteResult{error, true};
        return WriteResult{"Calibração redefinida", false};
    };
    motion.Rows.push_back(std::move(reset));
    sections.push_back(std::move(motion));
}

} // namespace Oot3dNativeGame
