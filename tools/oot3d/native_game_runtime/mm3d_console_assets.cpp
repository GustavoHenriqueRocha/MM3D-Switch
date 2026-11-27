// Copyright TriAevum contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Porte em C++ de titles/mm3d/dekui/setup/{dekui_gar.py, prepare_romfs_layer.py}
// (do tgacquin/mm3d-dekui, tools/mm3d/build_release_assets.py,
// restore_action_flips.py e stop_map_slides.py, GPL-2.0-or-later, pelo port do
// upstream coccofresco/TriAevum) e de tools/oot3d/ptbr/fonte_hd_mm3d.py (do
// forge-assets/src/mm3d_font.rs do upstream, b5774b6b). Procedência em
// mm3d_console_assets.h e THIRD_PARTY_NOTICES.md.

#include "mm3d_console_assets.h"
#include "oot3d_rom_import.h"

#include <zip.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <system_error>
#include <utility>

namespace Oot3dNativeGame::Mm3dConsoleAssets {
namespace {

namespace fs = std::filesystem;
using Span = std::span<const std::uint8_t>;

[[noreturn]] void Fail(const std::string& what) { throw AssetError(what); }

std::uint16_t U16(Span b, std::size_t at) {
    if (at > b.size() || b.size() - at < 2) Fail("leitura fora do arquivo");
    return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8));
}
std::uint32_t U32(Span b, std::size_t at) {
    if (at > b.size() || b.size() - at < 4) Fail("leitura fora do arquivo");
    return b[at] | (b[at + 1] << 8) | (b[at + 2] << 16) | (std::uint32_t{b[at + 3]} << 24);
}
std::uint64_t U64(Span b, std::size_t at) { return U32(b, at) | (std::uint64_t{U32(b, at + 4)} << 32); }
void Put16(Bytes& b, std::size_t at, std::uint16_t v) {
    if (at > b.size() || b.size() - at < 2) Fail("escrita fora do arquivo");
    b[at] = static_cast<std::uint8_t>(v);
    b[at + 1] = static_cast<std::uint8_t>(v >> 8);
}
void Put32(Bytes& b, std::size_t at, std::uint32_t v) {
    if (at > b.size() || b.size() - at < 4) Fail("escrita fora do arquivo");
    for (int i = 0; i < 4; ++i) b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}
// struct.pack_into('<f', ...) de um double do Python: arredonda para float.
void PutFloat(Bytes& b, std::size_t at, double value) {
    const float f = static_cast<float>(value);
    std::uint32_t bits;
    std::memcpy(&bits, &f, 4);
    Put32(b, at, bits);
}

std::string String(Span b, std::size_t at) {
    if (at >= b.size()) Fail("deslocamento de nome inválido");
    std::string out;
    for (std::size_t i = at;; ++i) {
        if (i >= b.size()) Fail("nome sem terminador");
        if (b[i] == 0) break;
        if (b[i] >= 0x80) Fail("nome que não é ASCII");
        out.push_back(static_cast<char>(b[i]));
    }
    return out;
}

// ---------------------------------------------------------------- GAR v2

struct GarEntry {
    std::string Name;
    std::size_t Record, Address;
    Bytes Payload;
};

std::vector<GarEntry> Entries(Span b) {
    if (b.size() < 24 || std::memcmp(b.data(), "GAR\x02", 4) != 0 || U32(b, 4) != b.size())
        Fail("cabeçalho GAR não suportado");
    const std::size_t count = U16(b, 10), table = U32(b, 16), offsets = U32(b, 20);
    std::vector<GarEntry> result;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t record = table + i * 12, address = offsets + i * 4;
        const std::uint64_t size = U32(b, record), start = U32(b, address);
        std::string name = String(b, U32(b, record + 8));
        if (start + size > b.size() ||
            std::any_of(result.begin(), result.end(), [&](const GarEntry& e) { return e.Name == name; }))
            Fail("entrada GAR inválida ou repetida");
        result.push_back({std::move(name), record, address, Bytes(b.begin() + start, b.begin() + start + size)});
    }
    return result;
}

const GarEntry& Entry(const std::vector<GarEntry>& entries, std::string_view name) {
    for (const GarEntry& entry : entries)
        if (entry.Name == name) return entry;
    Fail("GAR sem " + std::string(name));
}

// ---------------------------------------------------------------- MFL v4

struct Animation {
    std::string Name;
    Bytes Raw;
    std::vector<std::pair<std::size_t, std::string>> Targets; // (offset da trilha, widget)
};

struct Layout {
    std::vector<std::string> Widgets;
    std::vector<Animation> Animations; // na ordem do arquivo
};

Layout ParseLayout(Span b) {
    if (b.size() < 32 || std::memcmp(b.data(), "MFL ", 4) != 0 || U32(b, 4) != 4) Fail("cabeçalho MFL não suportado");
    const std::size_t nodes = U16(b, 10), panes = U16(b, 14), players = U16(b, 16), animCount = U16(b, 18);
    const std::size_t start = U32(b, 24), strings = U32(b, 28);
    std::vector<std::string> names;
    std::size_t pos = strings;
    for (std::size_t i = 0; i < 1 + panes + nodes + players + animCount; ++i) {
        names.push_back(String(b, pos));
        pos += names.back().size() + 1;
    }
    Layout layout;
    layout.Widgets.assign(names.begin() + 1 + panes, names.begin() + 1 + panes + nodes);
    pos = start;
    for (std::size_t i = 1 + panes + nodes + players; i < names.size(); ++i) {
        const std::string& name = names[i];
        const std::size_t begin = pos;
        const std::size_t tracks = U16(b, pos), rate = U16(b, pos + 2);
        if (rate != 30 || std::any_of(layout.Animations.begin(), layout.Animations.end(),
                                      [&](const Animation& a) { return a.Name == name; }))
            Fail("cabeçalho de animação não suportado");
        pos += 8;
        Animation animation{name, {}, {}};
        for (std::size_t t = 0; t < tracks; ++t) {
            const std::size_t target = U16(b, pos);
            const std::uint64_t keys = U32(b, pos + 4);
            if (target >= nodes || keys > 1024) Fail("trilha de animação inválida");
            animation.Targets.emplace_back(pos - begin, layout.Widgets[target]);
            pos += 12 + keys * 12;
            if (pos > strings) Fail("animação passa da seção");
        }
        animation.Raw.assign(b.begin() + begin, b.begin() + pos);
        layout.Animations.push_back(std::move(animation));
    }
    if (pos != strings) Fail("enchimento inesperado na seção de animações");
    return layout;
}

const Animation& FindAnimation(const Layout& layout, std::string_view name) {
    for (const Animation& a : layout.Animations)
        if (a.Name == name) return a;
    Fail("animação ausente: " + std::string(name));
}

Bytes RestoreLayout(Span original, Span modified) {
    const Layout native = ParseLayout(original);
    const Layout current = ParseLayout(modified);
    std::map<std::string, Bytes> replacements;
    for (const char* name : {"action_text_display", "action_text_vanish"}) {
        const Animation& source = FindAnimation(native, name);
        if (source.Targets.empty()) Fail("a animação original não tem trilhas");
        Bytes mapped = source.Raw;
        for (const auto& [at, target] : source.Targets) {
            const auto count = std::count(current.Widgets.begin(), current.Widgets.end(), target);
            if (count != 1) Fail("alvo da animação ausente ou ambíguo: " + target);
            const auto index = std::find(current.Widgets.begin(), current.Widgets.end(), target) - current.Widgets.begin();
            Put16(mapped, at, static_cast<std::uint16_t>(index));
        }
        const Bytes& old = FindAnimation(current, name).Raw;
        if (U16(old, 0) && old != mapped) Fail(std::string("animação já personalizada; não troco ") + name);
        replacements[name] = std::move(mapped);
    }
    Bytes data;
    for (const Animation& a : current.Animations) {
        const auto found = replacements.find(a.Name);
        const Bytes& piece = found != replacements.end() ? found->second : a.Raw;
        data.insert(data.end(), piece.begin(), piece.end());
    }
    const std::size_t start = U32(modified, 24), strings = U32(modified, 28);
    Bytes result(modified.begin(), modified.begin() + start);
    result.insert(result.end(), data.begin(), data.end());
    result.insert(result.end(), modified.begin() + strings, modified.end());
    Put32(result, 28, static_cast<std::uint32_t>(start + data.size()));
    (void)ParseLayout(result);
    return result;
}

// ---------------------------------------------------------------- impressões

// impressoes-ptbr.json (hud_16_9 = false), só os arquivos da camada.
// test_mm3d_console_assets.py confere esta tabela contra o JSON.
constexpr LayerFile kDekuiLayerFiles[] = {
    {"layout/Joker.Main.New.gar", true, "layout/Joker.Main.New.gar", "3b5918df9251366f3688965bed882e56d1056d5e6dee2a479a8596cb884fc639", "bbc0f662dca6e528e248a1f367b6c4a9cbb729a1e39dfe066235cd7c1462840c", 169516},
    {"layout/Joker.Main.Play.SubMenu.gar", false, "layout/Joker.Main.Play.SubMenu.gar", "5e1c5c95465f2792518555c9a37e426164985104fce429ea084d5455a4e2049d", "0f9b8727841ddd56d66fde99630b42d7bdfc469d68f951f50ecb51daba7c361b", 244596},
    {"layout/Joker.Main.Play.gar", true, "layout/Joker.Main.Play.gar", "5b143a1e033a409e6ee9272d4d04f1902f4b2a11cc443f9b6c8128471617a16c", "d997af366a32a8f04257e53b20932716c3f23a337ddef01e64dc5e6e7c9b58dc", 72048},
    {"layout/Joker.Main.gar", false, "layout/Joker.Main.gar", "c89194586ee4d0b0616b28c9c9c0cfb87dac9850b34931c12fb75a1ddf2ab82c", "9114c419fc24f6993f0d71a51dac39710e1608d38822c6171b379a403e4f8f2e", 499736},
    {"layout/Joker.gar", false, "layout/Joker.gar", "857c4e41556d8cf1cbe0126dfc02b2430309713137324cd07a11b8e540e63964", "f7356ec27d9ff93618be57ab6752af5b85a5880fab0940ce053bb123fb37d355", 12468},
    {"layout/Joker.mfpj", true, "layout/Joker.mfpj", "ab79c65145c39a24dab8bf795e923ef5a56c1a85670a92ab86819af50402b237", "ab79c65145c39a24dab8bf795e923ef5a56c1a85670a92ab86819af50402b237", 6624},
};
constexpr const char* kOriginalActionSha256 = "b9f0f6461c9952c4b975eef99a27a76dbbe06d9faf1c0dd610e8e35247219cd0";

std::string BaseName(std::string_view path) {
    const auto slash = path.rfind('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

// ---------------------------------------------------------------- arquivos

Bytes ReadFile(const fs::path& path, std::uint64_t maxBytes) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error) Fail("não foi possível ler " + path.string());
    if (size > maxBytes) Fail(path.string() + " é grande demais");
    std::ifstream file(path, std::ios::binary);
    Bytes data(static_cast<std::size_t>(size));
    if (!file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
        Fail("não foi possível ler " + path.string());
    return data;
}

void WriteFile(const fs::path& path, Span data) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    file.flush();
    if (!file) Fail("não foi possível gravar " + path.string() + " (cartão SD cheio?)");
}

// ---------------------------------------------------------------- GZFX / QBF

struct Qbf {
    Span Data;
    std::vector<std::pair<std::uint16_t, std::uint16_t>> Characters; // (code, glyph)
    std::size_t Glyphs = 0, Width = 0, Height = 0, GlyphOffset = 0;

    std::vector<std::uint8_t> Coverage(std::size_t index) const {
        if (index >= Glyphs) Fail("glifo do QBF fora da tabela");
        const std::size_t bytes = Width * Height / 2, start = GlyphOffset + index * bytes;
        std::vector<std::uint8_t> out(Width * Height);
        for (std::size_t i = 0; i < bytes; ++i) {
            out[2 * i] = static_cast<std::uint8_t>((Data[start + i] >> 4) * 17);
            out[2 * i + 1] = static_cast<std::uint8_t>((Data[start + i] & 15) * 17);
        }
        return out;
    }
};

Qbf ParseQbf(Span data) {
    if (data.size() < 16 || data.size() > (32U << 20) || std::memcmp(data.data(), "QBF1", 4) != 0)
        Fail("cabeçalho ou tamanho do QBF inválido");
    Qbf font;
    font.Data = data;
    const std::size_t count = U16(data, 4);
    font.Glyphs = U16(data, 6);
    const std::uint16_t fallback = U16(data, 8);
    const int bpp = data[12], encoding = data[15];
    font.Width = data[13];
    font.Height = data[14];
    if (bpp != 4 || encoding != 2) Fail("codificação do QBF não suportada (esperado formato 2/A4)");
    if (!font.Width || !font.Height || font.Width % 8 || font.Height % 8) Fail("células do QBF inválidas");
    font.GlyphOffset = 16 + count * 8;
    if (!count || !font.Glyphs || font.GlyphOffset + font.Glyphs * font.Width * font.Height / 2 != data.size())
        Fail("diretório/bitmap do QBF não batem");
    int previous = -1;
    bool fallbackFound = false;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint16_t code = U16(data, 16 + i * 8), glyph = U16(data, 18 + i * 8);
        if (code <= previous) Fail("diretório do QBF fora de ordem");
        if (glyph >= font.Glyphs) Fail("caractere do QBF aponta glifo ausente");
        font.Characters.emplace_back(code, glyph);
        previous = code;
        fallbackFound = fallbackFound || code == fallback;
    }
    if (!fallbackFound) Fail("caractere de reserva do QBF ausente");
    return font;
}

constexpr int kDensity = 4;
constexpr std::string_view kBaseLetters = "acemnorsuvwxz";
constexpr std::string_view kCapLetters = "EFHILT";

std::size_t Pixel(std::size_t x, std::size_t y, std::size_t w) {
    const auto m = [](std::size_t v) { return (v & 1) | ((v & 2) << 1) | ((v & 4) << 2); };
    return ((y / 8) * (w / 8) + x / 8) * 64 + m(x & 7) + 2 * m(y & 7);
}
int ReadA4(Span b, std::size_t x, std::size_t y, std::size_t w) {
    const std::size_t p = Pixel(x, y, w);
    return (b[p / 2] >> ((p % 2) * 4)) & 15;
}
void WriteA4(Bytes& b, std::size_t x, std::size_t y, std::size_t w, int v) {
    const std::size_t p = Pixel(x, y, w);
    const int s = static_cast<int>(p % 2) * 4;
    b[p / 2] = static_cast<std::uint8_t>((b[p / 2] & ~(15 << s) & 0xff) | ((v & 15) << s));
}

struct Bounds { int X0, Y0, X1, Y1; };
std::optional<Bounds> Limits(const std::vector<std::uint8_t>& data, int w, int h) {
    int x0 = w, y0 = h, x1 = 0, y1 = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (data[static_cast<std::size_t>(y * w + x)] > 0) {
                x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1);
            }
    if (x1 > x0 && y1 > y0) return Bounds{x0, y0, x1, y1};
    return std::nullopt;
}
std::optional<int> Median(std::vector<int> values) {
    if (values.empty()) return std::nullopt;
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

std::string JsonString(const std::string& text) { return "\"" + text + "\""; } // só ASCII sem aspas

} // namespace

std::string Sha256Hex(Span data) { return RomImport::Hex(RomImport::Sha256Of(data)); }

// ---------------------------------------------------------------- RomFS

RomFsFiles::RomFsFiles(fs::path image, std::uint64_t offset, std::uint64_t size)
    : mImage(std::move(image)), mOffset(offset), mSize(size) {
    std::ifstream file(mImage, std::ios::binary);
    const auto read = [&](std::uint64_t at, std::uint64_t count) {
        if (at > mSize || count > mSize - at || count > (32U << 20)) Fail("RomFS: tabela fora da imagem");
        Bytes out(static_cast<std::size_t>(count));
        file.seekg(static_cast<std::streamoff>(mOffset + at));
        if (!file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size())))
            Fail("RomFS: não foi possível ler " + mImage.string());
        return out;
    };
    const Bytes header = read(0, 40);
    if (U32(header, 0) != 40) Fail("RomFS: cabeçalho do nível 3 não suportado");
    mDirectories = read(U32(header, 12), U32(header, 16));
    mFiles = read(U32(header, 28), U32(header, 32));
    mData = U32(header, 36);
}

std::optional<Bytes> RomFsFiles::Read(std::string_view path, std::uint64_t maxBytes) const {
    const auto name = [](Span table, std::size_t at, std::size_t length) {
        std::u16string out;
        if (at > table.size() || length > table.size() - at || length % 2) Fail("RomFS: nome fora da tabela");
        for (std::size_t i = 0; i < length; i += 2) out.push_back(static_cast<char16_t>(table[at + i] | (table[at + i + 1] << 8)));
        return out;
    };
    std::vector<std::u16string> parts;
    std::u16string part;
    for (const char c : path) {
        if (c == '/') { parts.push_back(part); part.clear(); }
        else part.push_back(static_cast<unsigned char>(c));
    }
    parts.push_back(part);
    std::uint32_t directory = 0;
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
        std::uint32_t child = U32(mDirectories, directory + 8);
        int guard = 0;
        while (child != 0xFFFFFFFFU) {
            if (++guard > 1 << 20) Fail("RomFS: laço na tabela de pastas");
            if (name(mDirectories, child + 24, U32(mDirectories, child + 20)) == parts[i]) break;
            child = U32(mDirectories, child + 4);
        }
        if (child == 0xFFFFFFFFU) return std::nullopt;
        directory = child;
    }
    std::uint32_t file = U32(mDirectories, directory + 12);
    int guard = 0;
    while (file != 0xFFFFFFFFU) {
        if (++guard > 1 << 20) Fail("RomFS: laço na tabela de arquivos");
        if (name(mFiles, file + 32, U32(mFiles, file + 28)) == parts.back()) {
            const std::uint64_t at = U64(mFiles, file + 8), size = U64(mFiles, file + 16);
            if (size > maxBytes) Fail("RomFS: " + std::string(path) + " é grande demais");
            if (mData + at > mSize || size > mSize - mData - at) Fail("RomFS: dados fora da imagem");
            std::ifstream stream(mImage, std::ios::binary);
            Bytes out(static_cast<std::size_t>(size));
            stream.seekg(static_cast<std::streamoff>(mOffset + mData + at));
            if (!stream.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size())))
                Fail("RomFS: não foi possível ler " + std::string(path));
            return out;
        }
        file = U32(mFiles, file + 4);
    }
    return std::nullopt;
}

FileReader GameView(const RomFsFiles& romfs, std::vector<fs::path> modLayers) {
    return [&romfs, layers = std::move(modLayers)](std::string_view path) -> std::optional<Bytes> {
        for (auto it = layers.rbegin(); it != layers.rend(); ++it) {
            const fs::path candidate = *it / fs::path(std::string(path));
            std::error_code error;
            if (fs::is_regular_file(candidate, error)) return ReadFile(candidate, 64ULL << 20);
        }
        return romfs.Read(path);
    };
}

FileReader DirectoryView(fs::path directory) {
    return [directory = std::move(directory)](std::string_view path) -> std::optional<Bytes> {
        const fs::path candidate = directory / fs::path(std::string(path));
        std::error_code error;
        if (fs::is_symlink(candidate, error) || !fs::is_regular_file(candidate, error)) return std::nullopt;
        return ReadFile(candidate, 64ULL << 20);
    };
}

// ---------------------------------------------------------------- dekui

Bytes RestoreActions(Span original, Span modified) {
    const auto originals = Entries(original), installed = Entries(modified);
    Bytes result(modified.begin(), modified.end());
    for (const char* name : {"AActionIcon.mfl", "BActionIcon.mfl"}) {
        const GarEntry& current = Entry(installed, name);
        const Bytes fixed = RestoreLayout(Entry(originals, name).Payload, current.Payload);
        if (fixed == current.Payload) continue;
        result.resize(result.size() + (8 - result.size() % 8) % 8, 0);
        Put32(result, current.Address, static_cast<std::uint32_t>(result.size()));
        Put32(result, current.Record, static_cast<std::uint32_t>(fixed.size()));
        result.insert(result.end(), fixed.begin(), fixed.end());
    }
    Put32(result, 4, static_cast<std::uint32_t>(result.size()));
    const auto actual = Entries(result);
    for (const GarEntry& entry : installed) {
        if (entry.Name != "AActionIcon.mfl" && entry.Name != "BActionIcon.mfl" &&
            Entry(actual, entry.Name).Payload != entry.Payload)
            Fail("entrada GAR alheia mudou");
    }
    return result;
}

std::pair<Bytes, int> StopMapSlides(Span data) {
    Bytes result(data.begin(), data.end());
    const auto entries = Entries(data);
    const GarEntry& map = Entry(entries, "MenuMapDungeon.mfl");
    const Layout layout = ParseLayout(map.Payload);
    const std::size_t base = U32(data, map.Address);
    std::size_t pos = U32(map.Payload, 24);
    int changed = 0;
    for (const Animation& animation : layout.Animations) {
        const Span raw = animation.Raw;
        std::size_t p = 8;
        const bool menu = animation.Name == "in_menu_map_anim" || animation.Name == "out_menu_map_anim";
        const bool area = animation.Name == "in_bb_map_area" || animation.Name == "out_bb_map_area";
        for (std::size_t t = 0; t < animation.Targets.size(); ++t) {
            const std::size_t object = U16(raw, p), property = U16(raw, p + 2), count = U16(raw, p + 4),
                              kind = U16(raw, p + 6);
            const std::uint64_t duration = U32(raw, p + 8);
            p += 12;
            if (object >= layout.Widgets.size()) Fail("trilha do mapa com objeto inválido");
            const std::string& widget = layout.Widgets[object];
            std::optional<double> value;
            if (menu && property <= 2) value = widget == "btn_return_l" && property == 1 ? 202.0 : 0.0;
            if (area) {
                if (property == 0) value = widget == "bb_map_area_right" ? 256.0 : 0.0;
                else if (property == 18) value = 1.0;
            }
            if (value) {
                std::vector<std::size_t> offsets;
                if (kind == 2)
                    for (std::size_t o = p; o < p + (duration + 1) * 4; o += 4) offsets.push_back(o);
                else
                    for (std::size_t o = p + 8; o < p + count * 12; o += 12) offsets.push_back(o);
                Bytes packed(4);
                PutFloat(packed, 0, *value);
                for (const std::size_t offset : offsets) {
                    const std::size_t at = base + pos + offset;
                    if (at + 4 > result.size()) Fail("trilha do mapa fora do arquivo");
                    changed += !std::equal(packed.begin(), packed.end(), result.begin() + at);
                    std::copy(packed.begin(), packed.end(), result.begin() + at);
                }
            }
            p += kind == 2 ? (duration + 1) * 4 : count * 12;
        }
        pos += raw.size();
    }
    return {std::move(result), changed};
}

Bytes Transform(std::string_view name, Span source, Span originalPlay) {
    Bytes result(source.begin(), source.end());
    if (name == "Joker.Main.Play.gar") return RestoreActions(originalPlay, source);
    if (name == "Joker.Main.Play.SubMenu.gar") {
        result = StopMapSlides(source).first;
        // UpQuestlist null_plate07/08: visibilidade padrão.
        for (const std::size_t offset : {0x9eecU, 0x9f74U}) {
            if (U16(result, offset) != 14) Fail("flags de visibilidade das linhas do caderno inesperadas");
            Put16(result, offset, 15);
        }
        return result;
    }
    if (name == "Joker.Main.New.gar") {
        // Hud2 no quadro nativo (margem 0; o dekui desloca para o 16:9).
        constexpr double margin = 0.0;
        const std::pair<std::size_t, double> values[] = {
            {0x1388, 0 + margin}, {0x13cc, 373 + margin}, {0x1498, 20 - margin}, {0x1c4c, 8 - margin},
            {0x1e28, 8 - margin}, {0x2994, 0 - margin}, {0x6ee4, 0 + margin}, {0x149c, 53.6},
            {0x2f70, -23.4}, {0x2f7c, 2}, {0x6ae8, 15 - 0.0}, {0x6aec, 49.6}};
        for (const auto& [offset, value] : values) PutFloat(result, offset, value);
        return result;
    }
    if (name == "Joker.Main.gar") {
        const std::tuple<std::size_t, double, double> bases[] = {
            {0xb368, -13.209999084472656, .5199999809265137}, {0xba0c, -13.209999084472656, .5199999809265137},
            {0xba94, -12.949999809265137, .5199999809265137}, {0xbb1c, 66.54999542236328, -.570000171661377}};
        for (const auto& [base, x, y] : bases) {
            PutFloat(result, base, x);
            PutFloat(result, base + 4, y);
            PutFloat(result, base + 12, .87);
            PutFloat(result, base + 16, .87);
        }
        PutFloat(result, 0xc3e4, -40);
        PutFloat(result, 0xc3f0, 480);
        PutFloat(result, 0xc414, -50);
        PutFloat(result, 0xc420, 500);
        return result;
    }
    if (name == "Joker.gar") {
        PutFloat(result, 0x590, 400 + 80.0 / 3);
        return result;
    }
    return result;
}

LayerFingerprints DekuiLayerFingerprints() { return {kDekuiLayerFiles, kOriginalActionSha256}; }

std::map<std::string, Bytes> PrepareDekuiLayer(const FileReader& game, const FileReader& restoration,
                                               const LayerFingerprints& fingerprints) {
    std::map<std::string, Bytes> inputs;
    for (const LayerFile& file : fingerprints.Files) {
        auto data = file.FromRestoration ? restoration(file.Input) : game(file.Input);
        if (!data)
            Fail(std::string(file.FromRestoration ? "falta no HD HUD do Restoration: " : "falta no jogo: ") + file.Input);
        if (Sha256Hex(*data) != file.InputSha256)
            Fail(std::string(file.FromRestoration ? "HD HUD do Restoration" : "arquivo do jogo") +
                 " diferente do conferido: " + file.Input + " (sha256 " + Sha256Hex(*data).substr(0, 16) + "...)");
        inputs[file.Output] = std::move(*data);
    }
    const auto play = game("layout/Joker.Main.Play.gar");
    if (!play || Sha256Hex(*play) != fingerprints.OriginalActionSha256)
        Fail("layout/Joker.Main.Play.gar do jogo diferente do conferido");
    std::map<std::string, Bytes> outputs;
    for (const LayerFile& file : fingerprints.Files) {
        Bytes data = Transform(BaseName(file.Output), inputs.at(file.Output), *play);
        if (data.size() != file.Size || Sha256Hex(data) != file.OutputSha256)
            Fail(std::string("a camada montada não confere: ") + file.Output);
        outputs[file.Output] = std::move(data);
    }
    return outputs;
}

void WriteDirectoryAtomically(const std::map<std::string, Bytes>& files, const fs::path& layer) {
    std::error_code error;
    if (fs::exists(layer, error)) Fail(layer.string() + " já existe; não sobrescrevo");
    fs::path partial = layer;
    partial += ".partial";
    fs::remove_all(partial, error);
    try {
        for (const auto& [name, data] : files) {
            const fs::path relative(name);
            if (relative.is_absolute() || std::any_of(relative.begin(), relative.end(),
                                                      [](const fs::path& p) { return p == ".." || p == "."; }))
                Fail("caminho inválido na camada: " + name);
            const fs::path target = partial / relative;
            fs::create_directories(target.parent_path(), error);
            if (error) Fail("não foi possível criar " + target.parent_path().string());
            WriteFile(target, data);
        }
        fs::rename(partial, layer, error);
        if (error) Fail("não foi possível mover " + partial.string() + " para " + layer.string());
    } catch (...) {
        fs::remove_all(partial, error);
        throw;
    }
}

// ---------------------------------------------------------------- fonte HD

FontCoverage PrepareFontCoverage(Span native, Span hdBytes) {
    const auto invalid = [] { Fail("Invalid MM GZFX font contract"); };
    if (native.size() > (32U << 20) || native.size() < 48 || std::memcmp(native.data(), "GZFX", 4) != 0) invalid();
    const std::size_t header = U16(native, 8), ps = U16(native, 10), cs = U16(native, 12);
    const std::size_t pages = U32(native, 16), total = U32(native, 20);
    const int cw = U16(native, 38), ch = U16(native, 40);
    if (header < 48 || ps < 8 || cs < 12 || !(pages > 0 && pages <= 16) || !(total > 0 && total <= 65536) ||
        !(cw > 0 && cw <= 128) || !(ch > 0 && ch <= 128) || (U16(native, 28) & 0x1ff) != 2)
        invalid();
    const std::size_t chars = header + pages * ps;
    if (chars + total * cs > native.size()) invalid();
    std::map<std::uint32_t, std::pair<std::size_t, std::size_t>> records; // code -> (page, cell)
    std::optional<std::uint32_t> previous;
    for (std::size_t i = 0; i < total; ++i) {
        const std::size_t at = chars + i * cs;
        const std::uint32_t code = U32(native, at);
        const std::size_t page = U16(native, at + 6), cell = U16(native, at + 10);
        if ((previous && code <= *previous) || page >= pages || U16(native, at + 4) > 128 || U16(native, at + 8) > 128)
            invalid();
        previous = code;
        records[code] = {page, cell};
    }
    const Qbf hd = ParseQbf(hdBytes);
    std::map<std::uint32_t, std::size_t> hdCodes;
    for (const auto& [code, glyph] : hd.Characters) hdCodes[code] = glyph;
    std::map<std::pair<std::size_t, std::size_t>, std::set<std::size_t>> owners;
    for (const auto& [code, cell] : records) {
        const auto found = hdCodes.find(code);
        owners[cell].insert(found == hdCodes.end() ? 0xFFFF : found->second);
    }
    const int hw = static_cast<int>(hd.Width), hh = static_cast<int>(hd.Height);
    const auto nativeCell = [&](std::size_t page, std::size_t cell) {
        const std::size_t at = header + page * ps;
        const std::size_t offset = U32(native, at), w = U16(native, at + 4), h = U16(native, at + 6);
        if (offset > native.size() || w * h / 2 > native.size() - offset || w % 8) invalid();
        const Span sheet = native.subspan(offset, w * h / 2);
        const std::size_t left = (cell & 255) * cw, top = (cell >> 8) * ch;
        if (left + cw > w || top + ch > h) invalid();
        std::vector<std::uint8_t> out;
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x) out.push_back(static_cast<std::uint8_t>(ReadA4(sheet, left + x, top + y, w)));
        return out;
    };
    // (escala, base nativa, base HD), ou nada sem as letras de referência.
    std::optional<std::tuple<double, double, double>> metrics;
    {
        const auto ink = [&](std::string_view letters, std::vector<std::pair<int, int>>& n, std::vector<std::pair<int, int>>& h) {
            for (const char letter : letters) {
                const std::uint32_t code = static_cast<unsigned char>(letter);
                if (!records.count(code) || !hdCodes.count(code)) continue;
                const auto& [page, cell] = records.at(code);
                const auto ln = Limits(nativeCell(page, cell), cw, ch);
                const auto lh = Limits(hd.Coverage(hdCodes.at(code)), hw, hh);
                if (ln && lh) {
                    n.emplace_back(ln->Y0, ln->Y1);
                    h.emplace_back(lh->Y0, lh->Y1);
                }
            }
        };
        std::vector<std::pair<int, int>> baseN, baseH, capN, capH;
        ink(kBaseLetters, baseN, baseH);
        ink(kCapLetters, capN, capH);
        const auto collect = [](const std::vector<std::pair<int, int>>& v, bool height) {
            std::vector<int> out;
            for (const auto& [a, b] : v) out.push_back(height ? b - a : b);
            return out;
        };
        const auto baseNative = Median(collect(baseN, false)), baseHd = Median(collect(baseH, false));
        const auto capNative = Median(collect(capN, true)), capHd = Median(collect(capH, true));
        if (baseNative && baseHd && capNative && capHd && *capNative && *capHd)
            metrics = std::tuple{static_cast<double>(*capNative * kDensity) / static_cast<double>(*capHd),
                                 static_cast<double>(*baseNative * kDensity), static_cast<double>(*baseHd)};
    }
    const int d = kDensity;
    FontCoverage out;
    std::string sheetsJson;
    for (std::size_t page = 0; page < pages; ++page) {
        const std::size_t at = header + page * ps;
        const std::size_t offset = U32(native, at), w = U16(native, at + 4), h = U16(native, at + 6);
        if (!(w > 0 && w <= 1024) || !(h > 0 && h <= 1024) || w % 8 || h % 8 || offset < chars + total * cs) invalid();
        if (offset > native.size() || w * h / 2 > native.size() - offset) invalid();
        const Span sheet = native.subspan(offset, w * h / 2);
        Bytes coverage(w * h * d * d / 2, 0);
        for (std::size_t y = 0; y < h * d; ++y)
            for (std::size_t x = 0; x < w * d; ++x) WriteA4(coverage, x, y, w * d, ReadA4(sheet, x / d, y / d, w));
        for (const auto& [key, glyphs] : owners) {
            const auto& [owner, cell] = key;
            if (owner != page || glyphs.size() != 1 || glyphs.count(0xFFFF)) continue;
            const int left = static_cast<int>((cell & 255) * cw), top = static_cast<int>((cell >> 8) * ch);
            if (static_cast<std::size_t>(left + cw) > w || static_cast<std::size_t>(top + ch) > h) invalid();
            std::vector<std::uint8_t> original;
            for (int y = 0; y < ch; ++y)
                for (int x = 0; x < cw; ++x) original.push_back(static_cast<std::uint8_t>(ReadA4(sheet, left + x, top + y, w)));
            const auto ln = Limits(original, cw, ch);
            if (!ln) continue;
            const auto glyph = hd.Coverage(*glyphs.begin());
            const auto lh = Limits(glyph, hw, hh);
            if (!lh) continue;
            for (int y = 0; y < ch * d; ++y)
                for (int x = 0; x < cw * d; ++x) WriteA4(coverage, left * d + x, top * d + y, w * d, 0);
            if (metrics) {
                const auto [scale, baseNative, baseHd] = *metrics;
                const double cx = (ln->X0 + ln->X1) * d / 2.0, cy = baseNative;
                const double hxc = (lh->X0 + lh->X1) / 2.0;
                for (int y = 0; y < ch * d; ++y) {
                    const double hy = baseHd + (y + 0.5 - cy) / scale;
                    if (hy < 0 || hy >= hh) continue;
                    for (int x = 0; x < cw * d; ++x) {
                        const double hx = hxc + (x + 0.5 - cx) / scale;
                        if (0 <= hx && hx < hw)
                            WriteA4(coverage, left * d + x, top * d + y, w * d,
                                    glyph[static_cast<std::size_t>(static_cast<int>(hy) * hw + static_cast<int>(hx))] / 17);
                    }
                }
            } else {
                const int tw = (ln->X1 - ln->X0) * d, th = (ln->Y1 - ln->Y0) * d;
                for (int y = 0; y < th; ++y)
                    for (int x = 0; x < tw; ++x) {
                        const int alpha = glyph[static_cast<std::size_t>((lh->Y0 + y * (lh->Y1 - lh->Y0) / th) * hw +
                                                                         lh->X0 + x * (lh->X1 - lh->X0) / tw)] / 17;
                        WriteA4(coverage, (left + ln->X0) * d + x, (top + ln->Y0) * d + y, w * d, alpha);
                    }
            }
            ++out.ReplacedCells;
        }
        const std::string nativeName = "native/" + std::to_string(page) + ".a4";
        const std::string coverageName = "coverage/" + std::to_string(page) + ".a4";
        const Bytes nativeSheet(sheet.begin(), sheet.end());
        if (!sheetsJson.empty()) sheetsJson += ", ";
        sheetsJson += "{\"width\": " + std::to_string(w) + ", \"height\": " + std::to_string(h) +
                      ", \"density\": " + std::to_string(d) + ", \"native_file\": " + JsonString(nativeName) +
                      ", \"coverage_file\": " + JsonString(coverageName) + ", \"native_sha256\": " +
                      JsonString(Sha256Hex(nativeSheet)) + ", \"coverage_sha256\": " +
                      JsonString(Sha256Hex(coverage)) + "}";
        out.Order.push_back(nativeName);
        out.Order.push_back(coverageName);
        out.Entries[nativeName] = nativeSheet;
        out.Entries[coverageName] = std::move(coverage);
    }
    if (!out.ReplacedCells) Fail("HD font has no compatible MM glyphs");
    out.NativeCharacters = static_cast<std::uint32_t>(total);
    out.Manifest = "{\"format\": \"triaevum_static_font_coverage_v1\", \"source_format\": \"MM3D GZFX\", "
                   "\"source_sha256\": " + JsonString(Sha256Hex(native)) +
                   ", \"coverage_source_sha256\": " + JsonString(Sha256Hex(hdBytes)) +
                   ", \"minimum_output_height\": 480, \"native_characters\": " + std::to_string(total) +
                   ", \"replaced_cells\": " + std::to_string(out.ReplacedCells) + ", \"sheets\": [" + sheetsJson + "]}";
    out.Order.push_back("manifest.json");
    out.Entries["manifest.json"] = Bytes(out.Manifest.begin(), out.Manifest.end());
    return out;
}

void WriteFontCoverageZip(const FontCoverage& coverage, const fs::path& path) {
    fs::path partial = path;
    partial += ".partial";
    std::error_code error;
    fs::remove(partial, error);
    int code = 0;
    zip_t* zip = zip_open(partial.string().c_str(), ZIP_CREATE | ZIP_TRUNCATE, &code);
    if (!zip) Fail("não foi possível criar " + partial.string());
    for (const std::string& name : coverage.Order) {
        const Bytes& data = coverage.Entries.at(name);
        zip_source_t* source = zip_source_buffer(zip, data.data(), data.size(), 0);
        const zip_int64_t index = source ? zip_file_add(zip, name.c_str(), source, ZIP_FL_ENC_UTF_8) : -1;
        if (index < 0) {
            if (source) zip_source_free(source);
            zip_discard(zip);
            fs::remove(partial, error);
            Fail("não foi possível gravar " + name + " no pacote da fonte");
        }
        zip_set_file_compression(zip, static_cast<zip_uint64_t>(index), ZIP_CM_STORE, 0);
    }
    if (zip_close(zip) != 0) {
        zip_discard(zip);
        fs::remove(partial, error);
        Fail("não foi possível gravar " + partial.string() + " (cartão SD cheio?)");
    }
    fs::remove(path, error); // o FS do Horizon não renomeia por cima
    fs::rename(partial, path, error);
    if (error) Fail("não foi possível mover " + partial.string() + " para " + path.string());
}

std::optional<Bytes> ReadHdQbfFromZip(const fs::path& path, std::string* why) {
    int code = 0;
    zip_t* zip = zip_open(path.string().c_str(), ZIP_RDONLY, &code);
    if (!zip) {
        if (why) *why = "não é um zip legível";
        return std::nullopt;
    }
    std::optional<Bytes> result;
    const zip_int64_t count = zip_get_num_entries(zip, 0);
    const std::string suffix = kHdQbfZipSuffix;
    for (zip_int64_t i = 0; i < count; ++i) {
        const char* name = zip_get_name(zip, static_cast<zip_uint64_t>(i), 0);
        if (!name) continue;
        const std::string entry = name;
        if (entry.size() < suffix.size() || entry.compare(entry.size() - suffix.size(), suffix.size(), suffix) != 0)
            continue;
        zip_stat_t info{};
        if (zip_stat_index(zip, static_cast<zip_uint64_t>(i), 0, &info) != 0 || info.size > (32U << 20)) break;
        zip_file_t* file = zip_fopen_index(zip, static_cast<zip_uint64_t>(i), 0);
        if (!file) break;
        Bytes data(static_cast<std::size_t>(info.size));
        const zip_int64_t read = zip_fread(file, data.data(), data.size());
        zip_fclose(file);
        if (read != static_cast<zip_int64_t>(data.size())) break;
        if (Sha256Hex(data) != kHdQbfSha256) {
            if (why) *why = "a ltn16.qbf do zip não é a conferida (sha256 " + Sha256Hex(data).substr(0, 16) + "...)";
            break;
        }
        result = std::move(data);
        break;
    }
    zip_close(zip);
    if (!result && why && why->empty()) *why = "o zip não tem a ltn16.qbf EUR do Single Screen Experience";
    return result;
}

} // namespace Oot3dNativeGame::Mm3dConsoleAssets
