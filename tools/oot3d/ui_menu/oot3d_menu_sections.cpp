#include "oot3d_menu_sections.h"

#include <array>

namespace Oot3dNativeGame::Menu {

const char* TabTitle(TabId tab) noexcept {
    switch (tab) {
    case TabId::Video: return "Vídeo";
    case TabId::Graphics: return "Gráficos";
    case TabId::Controls: return "Controles";
    case TabId::Game: return "Jogo";
    case TabId::Updates: return "Atualizações";
    case TabId::Help: return "Ajuda";
    }
    return "";
}

Document AssembleDocument(const std::vector<Section>& sections) {
    std::array<Tab, kTabCount> tabs;
    for (const auto& section : sections) {
        if (section.Rows.empty()) continue;
        auto& tab = tabs[static_cast<std::size_t>(section.Tab)];
        if (!section.Title.empty()) {
            Row heading;
            heading.Key = section.Title;
            heading.Kind = RowKind::Heading;
            tab.Rows.push_back(std::move(heading));
        }
        tab.Rows.insert(tab.Rows.end(), section.Rows.begin(), section.Rows.end());
    }
    Document document;
    for (std::size_t index = 0; index < kTabCount; ++index) {
        if (tabs[index].Rows.empty()) continue;
        tabs[index].Title = TabTitle(static_cast<TabId>(index));
        document.Tabs.push_back(std::move(tabs[index]));
    }
    return document;
}

} // namespace Oot3dNativeGame::Menu
