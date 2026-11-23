// TriAevum: as fronteiras de bloco que os sítios da tela única do MM3D precisam.
//
// Um sítio de patch de guest só roda se o registro A32 tiver um bloco começando no PC dele
// (Mm3dGuestPatches::Verify desliga o sítio com MissingBlock). Então o gerador do C++ do
// MM3D tem de receber como entradas suplementares o PC de cada sítio, a instrução seguinte e
// os alvos declarados. O upstream entrega essa lista em
// titles/mm3d/a32/guest_patch_supplemental.csv (--supplemental-entries do generate_aot.py e
// do generate_whole_aot.py). Este teste confere que ela cobre os sítios portados aqui:
// todos os candidatos do dekui (Mm3dDekui::Core::CandidatePcs) e os do Project Restoration
// (Mm3dRestorationPort::RegistryBoundaries). Uso:
//   mm3d_guest_patch_boundaries_tests <guest_patch_supplemental.csv>   confere a lista
//   mm3d_guest_patch_boundaries_tests --list                           imprime as fronteiras
#include "core.h"
#include "mm3d_restoration.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>

namespace {

using Oot3dNativeGame::Mm3dRestorationPort;

std::set<std::uint32_t> Needed() {
    std::set<std::uint32_t> boundaries;
    for (const auto pc : Mm3dDekui::Core::CandidatePcs()) {
        boundaries.insert(pc);
        boundaries.insert(pc + 4U);
    }
    for (const auto pc : Mm3dRestorationPort::RegistryBoundaries()) boundaries.insert(pc);
    return boundaries;
}

// Entradas do CSV (cabeçalho entry,size,...; entrada em hexadecimal 0x...).
std::set<std::uint32_t> ReadCsv(const char* path, bool* ok) {
    std::set<std::uint32_t> entries;
    std::ifstream in(path);
    *ok = in.good();
    std::string line;
    std::getline(in, line);
    if (line.rfind("entry,", 0) != 0) *ok = false;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        entries.insert(static_cast<std::uint32_t>(std::stoul(line.substr(0, line.find(',')), nullptr, 16)));
    }
    return entries;
}

} // namespace

int main(int argc, char** argv) {
    const auto needed = Needed();
    if (argc == 2 && std::string_view(argv[1]) == "--list") {
        for (const auto pc : needed) std::printf("0x%08X\n", pc);
        return 0;
    }
    if (argc != 2) {
        std::cerr << "uso: mm3d_guest_patch_boundaries_tests <guest_patch_supplemental.csv> | --list\n";
        return 2;
    }
    if (needed.size() < 100U) {
        std::cerr << "FAIL só " << needed.size() << " fronteiras: candidatos do dekui ou do Restoration sumiram\n";
        return 1;
    }
    bool ok = false;
    const auto csv = ReadCsv(argv[1], &ok);
    if (!ok) {
        std::cerr << "FAIL não li " << argv[1] << '\n';
        return 1;
    }
    std::size_t missing = 0;
    for (const auto pc : needed)
        if (!csv.count(pc)) {
            if (missing++ < 20U) std::fprintf(stderr, "falta 0x%08X\n", pc);
        }
    if (missing != 0U) {
        std::cerr << "FAIL " << missing << " de " << needed.size() << " fronteiras fora do CSV\n";
        return 1;
    }
    std::cout << "PASS " << needed.size() << " fronteiras dos sítios portados no CSV (" << csv.size()
              << " entradas)\n";
    return 0;
}
