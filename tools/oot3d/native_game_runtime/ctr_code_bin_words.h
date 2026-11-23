#pragma once

// Leitura de uma palavra do code.bin pelo endereço guest, usando os segmentos
// do manifesto do processo (Address, FileOffset, FileSize). Serve para
// conferir as palavras de guarda dos PCs de um perfil de título
// (ctr_title_profile.h, CtrTitleGuestPcsMatch) antes de o processo existir.

#include <cstdint>
#include <istream>

namespace Oot3dNativeGame {

// Palavra little-endian em address. false se os 4 bytes não estão inteiros
// dentro da parte do arquivo de um segmento (BSS e endereço fora não contam).
template <class Segments>
bool ReadCodeBinWord(const Segments& segments, std::istream& codeBin,
                     uint32_t address, uint32_t& word) {
    for (const auto& segment : segments) {
        if (address < segment.Address) {
            continue;
        }
        const uint64_t offset = static_cast<uint64_t>(address) - segment.Address;
        if (offset + 4U > segment.FileSize) {
            continue;
        }
        codeBin.clear();
        codeBin.seekg(static_cast<std::streamoff>(segment.FileOffset + offset));
        unsigned char bytes[4]{};
        if (!codeBin.read(reinterpret_cast<char*>(bytes), sizeof(bytes))) {
            return false;
        }
        word = static_cast<uint32_t>(bytes[0]) |
               static_cast<uint32_t>(bytes[1]) << 8U |
               static_cast<uint32_t>(bytes[2]) << 16U |
               static_cast<uint32_t>(bytes[3]) << 24U;
        return true;
    }
    return false;
}

} // namespace Oot3dNativeGame
