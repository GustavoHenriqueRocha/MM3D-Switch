// TriAevum (Switch): os rótulos que o dekui desenha com a fonte do jogo, no RomFS PT-BR.
// SPDX-License-Identifier: GPL-2.0-or-later
//
// O RomFS PT-BR do produto Switch grava o português no arquivo de mensagens do espanhol
// europeu (message/eu/eus.gmsg, máscara 0x80), como no OoT3D. O dekui escolhe a coluna pela
// máscara do arquivo carregado, então sem a coluna portuguesa o jogo em PT-BR mostraria os
// rótulos do dekui em espanhol ("Cambiar pestaña"). Dado sintético: só a tabela e o arquivo
// de mensagens montado à mão (cabeçalho GMSG v1 com a máscara do espanhol).
#include "menu_help.h"
#include "prompt_text.h"

#include <cstdlib>
#include <iostream>
#include <map>
#include <string>

namespace {
namespace T = Mm3dDekui::PromptText;
using Mm3dDekui::MessageArchiveLanguage::PromptLanguage;

int failures = 0;
void Check(bool condition, const std::string& what) {
    if (!condition) {
        std::cerr << "FAIL " << what << '\n';
        ++failures;
    }
}
std::size_t Glyphs(std::string_view english) { return T::Codes(T::Translate(PromptLanguage::Spanish, english)).size(); }

void SpanishArchiveStaysSpanishByDefault() {
    T::SpanishArchiveIsPortuguese() = false;
    Check(T::Translate(PromptLanguage::Spanish, "Change tab") == "Cambiar pestaña", "espanhol de sempre sem o PT-BR");
    Check(T::Translate(PromptLanguage::French, "Change tab") == "Changer d'onglet", "francês intacto");
}

void SpanishArchiveCarriesPortuguese() {
    T::SpanishArchiveIsPortuguese() = true;
    for (const auto& e : T::Entries) {
        Check(!e.portuguese.empty(), "coluna portuguesa escrita: " + std::string(e.english));
        Check(T::Translate(PromptLanguage::Spanish, e.english) == e.portuguese, "espanhol vira PT-BR: " + std::string(e.english));
        Check(!T::Codes(e.portuguese).empty(), "rótulo PT-BR decodifica: " + std::string(e.english));
    }
    // Termos do glossário do MM3D PT-BR (~/oot3d-work/conv/mm3d-ptbr/glossario-mm3d.json).
    const std::map<std::string_view, std::string_view> pinned{
        {"Change tab", "Mudar de aba"}, {"Items", "Itens"}, {"Map", "Mapa"}, {"Back", "Voltar"},
        {"View schedule", "Ver horários"}, {"View events", "Ver eventos"}, {"Songs", "Canções"},
        {"Cancel", "Cancelar"}, {"Equip to II", "Equipar no II"}};
    for (const auto& [english, portuguese] : pinned)
        Check(T::Translate(PromptLanguage::Spanish, english) == portuguese, "termo PT-BR " + std::string(english));
    // Outras línguas não mudam com o PT-BR ligado.
    Check(T::Translate(PromptLanguage::German, "Back") == "Zurück" && T::Translate(PromptLanguage::English, "Back") == "Back",
          "alemão e inglês intactos");
    // Mesmos limites de glifos que language_tests.cpp confere para as outras colunas.
    for (auto label : {"Schedule details", "Event details"}) Check(Glyphs(label) <= 16, "limite do rótulo A do caderno");
    for (auto label : {"View map", "Set alarm"}) Check(Glyphs(label) <= 9, "limite mapa/alarme do caderno");
    for (auto label : {"View schedule", "View events"}) Check(Glyphs(label) <= 18, "limite de página do caderno");
    for (auto label : {"Back", "Return"}) Check(Glyphs(label) <= 8, "limite do voltar do caderno");
    for (auto label : Mm3dDekui::MenuHelp::Labels) Check(Glyphs(label) <= 16, "limite da ajuda do menu");
    for (auto label : {"Choose", "Cancel"}) Check(Glyphs(label) <= 16, "limite da ajuda do menu (present)");
    for (auto label : {"Select", "Back", "Items", "Map", "Move cursor", "Return", "Song list", "Zoom In", "Zoom Out"})
        Check(Glyphs(label) <= 16, "limite dos prompts de par/único");
    Check(Mm3dDekui::MenuHelp::EquipLabel(PromptLanguage::Spanish, false) == "ZL - Equipar no I", "EquipLabel em PT-BR");
    T::SpanishArchiveIsPortuguese() = false;
}

} // namespace

int main() {
    SpanishArchiveStaysSpanishByDefault();
    SpanishArchiveCarriesPortuguese();
    if (failures != 0) {
        std::cerr << failures << " falha(s)\n";
        return 1;
    }
    std::cout << "PASS rótulos do dekui em PT-BR no arquivo do espanhol\n";
    return 0;
}
