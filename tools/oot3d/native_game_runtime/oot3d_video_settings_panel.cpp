#include "oot3d_video_settings_panel.h"
#include "oot3d_menu_rows.h"
#include "oot3d_video_settings.h"
#include <imgui.h>
#include <array>
#include <cstdio>
#include <span>
#include <string>
namespace Oot3dNativeGame {
namespace {
bool ScaleCombo(const char *label, float &value, std::span<const VideoScaleOption> options) {
  std::string current;
  for (const auto &option : options)
    if (option.Scale == value) current = option.Label;
  if (current.empty()) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.2fx", value);
    current = text;
  }
  bool changed = false;
  if (ImGui::BeginCombo(label, current.c_str())) {
    for (const auto &option : options) {
      const bool selected = option.Scale == value;
      if (ImGui::Selectable(option.Label, selected)) {
        value = option.Scale;
        changed = true;
      }
      if (selected) ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }
  return changed;
}

class VideoSettingsPanel final : public Fast::Oot3d::GraphicsSettingsPanelTab, public Menu::MenuRowSource {
public:
  // O estado é dividido com as linhas do menu novo (oot3d_menu_rows.h).
  explicit VideoSettingsPanel(std::filesystem::path config) : mState(std::make_shared<VideoMenuState>()) {
    mState->Config = std::move(config);
    mState->Boot = mState->Settings = VideoSettings::Load(mState->Config);
  }
  void AppendMenuSections(std::vector<Menu::Section> &sections) override {
    AppendVideoMenuSections(mState, sections);
  }
  const char *Label() const noexcept override { return "Video"; }
  void Draw() override {
    bool changed = ScaleCombo("Resolucao no dock", mState->Settings.DockedScale, kVideoDockedScales);
    changed |= ScaleCombo("Resolucao no portatil", mState->Settings.HandheldScale, kVideoHandheldScales);
    const char *const rates[] = {"30 FPS", "60 FPS (interpolado)"};
    int rate = mState->Settings.Fps60 ? 1 : 0;
    if (ImGui::Combo("FPS", &rate, rates, 2)) {
      mState->Settings.Fps60 = rate == 1;
      changed = true;
    }
    const char *const upscalers[] = {"FSR + nitidez (padrao)", "FSR sem nitidez",
                                     "Linear (mais leve)"};
    int upscaler = static_cast<int>(mState->Settings.Upscaler);
    if (ImGui::Combo("Ampliacao", &upscaler, upscalers, 3)) {
      mState->Settings.Upscaler = static_cast<VideoSettings::Upscale>(upscaler);
      changed = true;
    }
    const char *const filters[] = {"Desligado", "4x (padrao)"};
    int anisotropy = mState->Settings.Anisotropy ? 1 : 0;
    if (ImGui::Combo("Filtro anisotropico", &anisotropy, filters, 2)) {
      mState->Settings.Anisotropy = anisotropy == 1;
      changed = true;
    }
    if (changed) mState->Error = mState->Settings.Save(mState->Config);
    if (!mState->Error.empty())
      ImGui::TextWrapped("Nao foi possivel gravar config/%s.", mState->Error.c_str());
    else if (mState->Settings != mState->Boot)
      ImGui::TextUnformatted("Salvo. Feche e abra o jogo para aplicar.");
    else
      ImGui::TextDisabled("Valores em uso.");
  }

private:
  std::shared_ptr<VideoMenuState> mState;
};
} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateVideoSettingsPanel(std::filesystem::path config) {
  return std::make_shared<VideoSettingsPanel>(std::move(config));
}
} // namespace Oot3dNativeGame
