// Testes de mm3d_console_assets com RomFS, GAR, MFL, GZFX e QBF montados à mão
// (nenhum arquivo do jogo, do dekui ou do Restoration).
//
//   mm3d_console_assets_tests                      -> testes sintéticos
//   mm3d_console_assets_tests --layer <romfs.bin> <mods> <pasta do HD HUD> <saída>
//   mm3d_console_assets_tests --font <romfs.bin> <mods> <ltn16.qbf ou zip> <saída.zip>
// (os dois últimos montam com os arquivos reais, para conferir no host contra o PC).

#include "mm3d_console_assets.h"
#include "oot3d_romfs_mod_layers.h"

#include <zip.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <unistd.h>

using namespace Oot3dNativeGame;
using namespace Oot3dNativeGame::Mm3dConsoleAssets;
namespace fs = std::filesystem;

namespace {

int gFailures = 0;
#define CHECK(cond)                                                                        \
    do {                                                                                   \
        if (!(cond)) {                                                                     \
            std::fprintf(stderr, "%s:%d: falhou: %s\n", __FILE__, __LINE__, #cond);        \
            ++gFailures;                                                                   \
        }                                                                                  \
    } while (0)

template <typename F>
std::string ErrorOf(F&& f) {
    try {
        f();
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}

void P16(Bytes& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 2) b.resize(at + 2);
    b[at] = static_cast<std::uint8_t>(v);
    b[at + 1] = static_cast<std::uint8_t>(v >> 8);
}
void P32(Bytes& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 4) b.resize(at + 4);
    for (int i = 0; i < 4; ++i) b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}
void P64(Bytes& b, std::size_t at, std::uint64_t v) {
    P32(b, at, static_cast<std::uint32_t>(v));
    P32(b, at + 4, static_cast<std::uint32_t>(v >> 32));
}
void PF(Bytes& b, std::size_t at, float f) {
    std::uint32_t bits;
    std::memcpy(&bits, &f, 4);
    P32(b, at, bits);
}
float GF(const Bytes& b, std::size_t at) {
    float f;
    std::memcpy(&f, b.data() + at, 4);
    return f;
}
std::uint16_t G16(const Bytes& b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8)); }
Bytes Text(std::string_view s) { return Bytes(s.begin(), s.end()); }
void Append(Bytes& b, const Bytes& more) { b.insert(b.end(), more.begin(), more.end()); }
void Align(Bytes& b, std::size_t n) { b.resize((b.size() + n - 1) / n * n, 0); }
void Save(const fs::path& p, const Bytes& b) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

// ---- RomFS nível 3 (com as listas ligadas de pastas e arquivos, como a do 3DS)

Bytes Utf16(std::string_view s) {
    Bytes out;
    for (const char c : s) {
        out.push_back(static_cast<std::uint8_t>(c));
        out.push_back(0);
    }
    return out;
}

Bytes BuildRomFs(const std::map<std::string, Bytes>& files) {
    struct Dir { std::string Path, Name; int Parent; std::vector<int> Children; std::vector<std::string> Files; std::size_t At = 0; };
    std::vector<Dir> dirs{{"", "", 0, {}, {}}};
    const auto dirOf = [&](const std::string& path) {
        int current = 0;
        std::size_t start = 0;
        while (true) {
            const auto slash = path.find('/', start);
            if (slash == std::string::npos) return current;
            const std::string sub = path.substr(0, slash);
            int found = -1;
            for (int c : dirs[current].Children)
                if (dirs[c].Path == sub) found = c;
            if (found < 0) {
                dirs.push_back({sub, path.substr(start, slash - start), current, {}, {}});
                found = static_cast<int>(dirs.size() - 1);
                dirs[current].Children.push_back(found);
            }
            current = found;
            start = slash + 1;
        }
    };
    for (const auto& [name, data] : files) dirs[dirOf(name)].Files.push_back(name);
    std::size_t at = 0;
    for (Dir& d : dirs) {
        d.At = at;
        at += (24 + d.Name.size() * 2 + 3) & ~std::size_t{3};
    }
    std::map<std::string, std::size_t> fileAt;
    at = 0;
    for (const Dir& d : dirs)
        for (const std::string& f : d.Files) {
            fileAt[f] = at;
            at += (32 + (f.size() - f.rfind('/') - 1) * 2 + 3) & ~std::size_t{3};
        }
    Bytes dirTable, fileTable, data;
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        const Dir& d = dirs[i];
        const std::size_t p = d.At;
        P32(dirTable, p, static_cast<std::uint32_t>(dirs[d.Parent].At));
        std::uint32_t sibling = 0xFFFFFFFFU;
        const auto& peers = dirs[d.Parent].Children;
        for (std::size_t k = 0; i && k + 1 < peers.size(); ++k)
            if (peers[k] == static_cast<int>(i)) sibling = static_cast<std::uint32_t>(dirs[peers[k + 1]].At);
        P32(dirTable, p + 4, sibling);
        P32(dirTable, p + 8, d.Children.empty() ? 0xFFFFFFFFU : static_cast<std::uint32_t>(dirs[d.Children[0]].At));
        P32(dirTable, p + 12, d.Files.empty() ? 0xFFFFFFFFU : static_cast<std::uint32_t>(fileAt[d.Files[0]]));
        P32(dirTable, p + 16, 0xFFFFFFFFU);
        P32(dirTable, p + 20, static_cast<std::uint32_t>(d.Name.size() * 2));
        const Bytes name = Utf16(d.Name);
        dirTable.resize(std::max(dirTable.size(), p + 24 + name.size()));
        std::copy(name.begin(), name.end(), dirTable.begin() + p + 24);
        Align(dirTable, 4);
        for (std::size_t k = 0; k < d.Files.size(); ++k) {
            const std::string& f = d.Files[k];
            const std::size_t q = fileAt[f];
            const std::string leaf = f.substr(f.rfind('/') + 1);
            P32(fileTable, q, static_cast<std::uint32_t>(d.At));
            P32(fileTable, q + 4, k + 1 < d.Files.size() ? static_cast<std::uint32_t>(fileAt[d.Files[k + 1]]) : 0xFFFFFFFFU);
            P64(fileTable, q + 8, data.size());
            P64(fileTable, q + 16, files.at(f).size());
            P32(fileTable, q + 24, 0xFFFFFFFFU);
            P32(fileTable, q + 28, static_cast<std::uint32_t>(leaf.size() * 2));
            const Bytes name = Utf16(leaf);
            fileTable.resize(std::max(fileTable.size(), q + 32 + name.size()));
            std::copy(name.begin(), name.end(), fileTable.begin() + q + 32);
            Align(fileTable, 4);
            Append(data, files.at(f));
            Align(data, 16);
        }
    }
    Bytes out(40);
    std::size_t pos = 40;
    const Bytes hashes(4, 0xFF);
    std::uint32_t fields[8];
    int n = 0;
    for (const Bytes* part : std::initializer_list<const Bytes*>{&hashes, &dirTable, &hashes, &fileTable}) {
        fields[n++] = static_cast<std::uint32_t>(pos);
        fields[n++] = static_cast<std::uint32_t>(part->size());
        Append(out, *part);
        pos += part->size();
    }
    Align(out, 16);
    P32(out, 0, 40);
    for (int i = 0; i < 8; ++i) P32(out, 4 + 4 * i, fields[i]);
    P32(out, 36, static_cast<std::uint32_t>(out.size()));
    Append(out, data);
    Bytes image(0x1000, 0);
    std::memcpy(image.data(), "IVFC", 4);
    Append(image, out);
    return image;
}

// ---- GAR v2 e MFL v4 (o mínimo que dekui_gar.py lê)

Bytes BuildGar(const std::vector<std::pair<std::string, Bytes>>& entries) {
    const std::size_t n = entries.size();
    Bytes out(24 + 16 * n, 0);
    std::memcpy(out.data(), "GAR\x02", 4);
    P16(out, 10, static_cast<std::uint32_t>(n));
    P32(out, 16, 24);
    P32(out, 20, static_cast<std::uint32_t>(24 + 12 * n));
    for (std::size_t i = 0; i < n; ++i) {
        P32(out, 24 + 12 * i + 8, static_cast<std::uint32_t>(out.size()));
        Append(out, Text(entries[i].first));
        out.push_back(0);
    }
    for (std::size_t i = 0; i < n; ++i) {
        Align(out, 8);
        P32(out, 24 + 12 * i, static_cast<std::uint32_t>(entries[i].second.size()));
        P32(out, 24 + 12 * n + 4 * i, static_cast<std::uint32_t>(out.size()));
        Append(out, entries[i].second);
    }
    P32(out, 4, static_cast<std::uint32_t>(out.size()));
    return out;
}

struct Track { int Target, Property; std::vector<float> Values; };
struct Anim { std::string Name; std::vector<Track> Tracks; };

Bytes AnimBytes(const Anim& a) {
    Bytes out(8, 0);
    P16(out, 0, static_cast<std::uint32_t>(a.Tracks.size()));
    P16(out, 2, 30);
    for (const Track& t : a.Tracks) {
        Bytes h(12, 0);
        P16(h, 0, static_cast<std::uint32_t>(t.Target));
        P16(h, 2, static_cast<std::uint32_t>(t.Property));
        P16(h, 4, static_cast<std::uint32_t>(t.Values.size()));
        P32(h, 8, static_cast<std::uint32_t>(t.Values.size()));
        Append(out, h);
        for (std::size_t k = 0; k < t.Values.size(); ++k) {
            Bytes key(12, 0);
            PF(key, 0, static_cast<float>(k));
            PF(key, 8, t.Values[k]);
            Append(out, key);
        }
    }
    return out;
}

Bytes BuildMfl(const std::vector<std::string>& widgets, const std::vector<Anim>& anims) {
    Bytes out(32, 0);
    std::memcpy(out.data(), "MFL ", 4);
    P32(out, 4, 4);
    P16(out, 10, static_cast<std::uint32_t>(widgets.size()));
    P16(out, 18, static_cast<std::uint32_t>(anims.size()));
    P32(out, 24, 32);
    for (const Anim& a : anims) Append(out, AnimBytes(a));
    P32(out, 28, static_cast<std::uint32_t>(out.size()));
    Append(out, Text("root"));
    out.push_back(0);
    for (const auto& w : widgets) { Append(out, Text(w)); out.push_back(0); }
    for (const Anim& a : anims) { Append(out, Text(a.Name)); out.push_back(0); }
    return out;
}

Bytes GarPayload(const Bytes& gar, std::string_view name) {
    const std::size_t n = G16(gar, 10);
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t record = 24 + 12 * i;
        std::uint32_t size, nameAt, start;
        std::memcpy(&size, gar.data() + record, 4);
        std::memcpy(&nameAt, gar.data() + record + 8, 4);
        std::memcpy(&start, gar.data() + 24 + 12 * n + 4 * i, 4);
        if (std::string(reinterpret_cast<const char*>(gar.data() + nameAt)) == name)
            return Bytes(gar.begin() + start, gar.begin() + start + size);
    }
    return {};
}

// ---------------------------------------------------------------- testes

void TestRomFsAndGameView(const fs::path& dir) {
    const std::map<std::string, Bytes> files{
        {"layout/Joker.gar", Text("joker")},
        {"layout/EU_Spanish/menu.gar", Text("menu es")},
        {"message/eu/ltn16.gzf", Text("fonte")},
        {"top.bin", Text("topo")},
    };
    const fs::path image = dir / "romfs.bin";
    const Bytes built = BuildRomFs(files);
    Save(image, built);
    const RomFsFiles romfs(image, 0x1000, built.size() - 0x1000);
    for (const auto& [name, data] : files) CHECK(romfs.Read(name) == data);
    CHECK(!romfs.Read("layout/Nada.gar"));
    CHECK(!romfs.Read("nada/Joker.gar"));
    CHECK(ErrorOf([&] { (void)romfs.Read("layout/Joker.gar", 3); }).find("grande demais") != std::string::npos);

    Save(dir / "mods/a/romfs/layout/Joker.gar", Text("joker a"));
    Save(dir / "mods/b/romfs/layout/Joker.gar", Text("joker b"));
    Save(dir / "mods/b/romfs/novo.bin", Text("novo"));
    const auto view = GameView(romfs, FindRomFsModLayers(dir / "mods"));
    CHECK(view("layout/Joker.gar") == Text("joker b")); // o mod posterior vence
    CHECK(view("top.bin") == Text("topo"));
    CHECK(view("novo.bin") == Text("novo"));
    CHECK(!view("nada.bin"));

    const auto restoration = DirectoryView(dir / "mods/a/romfs");
    CHECK(restoration("layout/Joker.gar") == Text("joker a"));
    CHECK(!restoration("layout/Nada.gar"));
}

void TestRestoreActions() {
    const Anim nativeDisplay{"action_text_display", {{1, 0, {1.0f, 2.0f}}}};
    const Anim nativeVanish{"action_text_vanish", {{2, 3, {}}}};
    const Bytes original = BuildGar({
        {"AActionIcon.mfl", BuildMfl({"w0", "w1", "w2"}, {nativeDisplay, nativeVanish})},
        {"BActionIcon.mfl", BuildMfl({"w0", "w1", "w2"}, {nativeDisplay, nativeVanish})},
    });
    // O Restoration reordenou os widgets e deixou as animações vazias.
    const std::vector<std::string> widgets{"w2", "extra", "w1", "w0"};
    const Anim idle{"idle", {{0, 1, {5.0f}}}};
    const Bytes other = Text("intocado");
    const Bytes modified = BuildGar({
        {"AActionIcon.mfl", BuildMfl(widgets, {idle, {"action_text_display", {}}, {"action_text_vanish", {}}})},
        {"Outro.bin", other},
        {"BActionIcon.mfl", BuildMfl(widgets, {idle, {"action_text_display", {}}, {"action_text_vanish", {}}})},
    });
    const Bytes result = RestoreActions(original, modified);
    const Bytes expected = BuildMfl(widgets, {idle, {"action_text_display", {{2, 0, {1.0f, 2.0f}}}},
                                              {"action_text_vanish", {{0, 3, {}}}}});
    CHECK(GarPayload(result, "AActionIcon.mfl") == expected);
    CHECK(GarPayload(result, "BActionIcon.mfl") == expected);
    CHECK(GarPayload(result, "Outro.bin") == other);
    std::uint32_t size;
    std::memcpy(&size, result.data() + 4, 4);
    CHECK(size == result.size());
    // Já restaurado: nada muda.
    CHECK(RestoreActions(original, result) == result);
    // Animação já personalizada com outra coisa: recusa.
    const Bytes custom = BuildGar({
        {"AActionIcon.mfl", BuildMfl(widgets, {{"action_text_display", {{1, 0, {9.0f}}}}, {"action_text_vanish", {}}})},
        {"BActionIcon.mfl", BuildMfl(widgets, {{"action_text_display", {}}, {"action_text_vanish", {}}})},
    });
    CHECK(ErrorOf([&] { (void)RestoreActions(original, custom); }).find("personalizada") != std::string::npos);
    // Widget sumiu: recusa.
    const Bytes missing = BuildGar({
        {"AActionIcon.mfl", BuildMfl({"w0", "w2"}, {{"action_text_display", {}}, {"action_text_vanish", {}}})},
        {"BActionIcon.mfl", BuildMfl(widgets, {{"action_text_display", {}}, {"action_text_vanish", {}}})},
    });
    CHECK(ErrorOf([&] { (void)RestoreActions(original, missing); }).find("w1") != std::string::npos);
}

Bytes MapGar(std::size_t padTo) {
    const std::vector<std::string> widgets{"btn_return_l", "bb_map_area_right", "outro"};
    const Bytes map = BuildMfl(widgets, {
        {"in_menu_map_anim", {{0, 1, {5.0f, 6.0f}}, {2, 2, {7.0f}}, {2, 3, {8.0f}}}},
        {"out_bb_map_area", {{1, 0, {9.0f}}, {2, 0, {10.0f}}, {2, 18, {0.5f}}, {2, 4, {11.0f}}}},
        {"outra_anim", {{0, 0, {12.0f}}}},
    });
    std::vector<std::pair<std::string, Bytes>> entries{{"MenuMapDungeon.mfl", map}};
    if (padTo) entries.emplace_back("Pad.bin", Bytes(padTo, 0));
    return BuildGar(entries);
}

void TestStopMapSlides() {
    const auto [result, changed] = StopMapSlides(MapGar(0));
    const Bytes map = GarPayload(result, "MenuMapDungeon.mfl");
    // Valores das chaves (offset 8 de cada chave de 12) na ordem do arquivo.
    std::vector<float> values;
    std::size_t p = 32;
    for (int a = 0; a < 3; ++a) {
        const std::size_t tracks = G16(map, p);
        p += 8;
        for (std::size_t t = 0; t < tracks; ++t) {
            const std::size_t keys = G16(map, p + 4);
            p += 12;
            for (std::size_t k = 0; k < keys; ++k, p += 12) values.push_back(GF(map, p + 8));
        }
    }
    const std::vector<float> expected{202.0f, 202.0f, 0.0f, 8.0f, 256.0f, 0.0f, 1.0f, 11.0f, 12.0f};
    CHECK(values == expected);
    CHECK(changed == 6);
    CHECK(StopMapSlides(result).second == 0);
}

void TestTransform() {
    Bytes joker(0x600, 0);
    const Bytes j = Transform("Joker.gar", joker, {});
    CHECK(GF(j, 0x590) == static_cast<float>(400 + 80.0 / 3));
    CHECK(j.size() == joker.size());

    Bytes main(0xc500, 0);
    const Bytes m = Transform("Joker.Main.gar", main, {});
    CHECK(GF(m, 0xb368) == -13.209999084472656f && GF(m, 0xb36c) == .5199999809265137f);
    CHECK(GF(m, 0xbb1c) == 66.54999542236328f && GF(m, 0xbb1c + 12) == .87f && GF(m, 0xbb1c + 16) == .87f);
    CHECK(GF(m, 0xc3e4) == -40.0f && GF(m, 0xc3f0) == 480.0f && GF(m, 0xc414) == -50.0f && GF(m, 0xc420) == 500.0f);

    Bytes fresh(0x7000, 0);
    const Bytes n = Transform("Joker.Main.New.gar", fresh, {});
    CHECK(GF(n, 0x13cc) == 373.0f && GF(n, 0x1498) == 20.0f && GF(n, 0x149c) == 53.6f);
    CHECK(GF(n, 0x2f70) == -23.4f && GF(n, 0x6ae8) == 15.0f && GF(n, 0x6aec) == 49.6f);

    // SubMenu: mapa parado e as duas linhas do caderno visíveis (14 -> 15).
    Bytes sub = MapGar(0xa000);
    Bytes flags = sub;
    P16(flags, 0x9eec, 14);
    P16(flags, 0x9f74, 14);
    const Bytes s = Transform("Joker.Main.Play.SubMenu.gar", flags, {});
    CHECK(G16(s, 0x9eec) == 15 && G16(s, 0x9f74) == 15);
    CHECK(GarPayload(s, "MenuMapDungeon.mfl") == GarPayload(StopMapSlides(flags).first, "MenuMapDungeon.mfl"));
    CHECK(ErrorOf([&] { (void)Transform("Joker.Main.Play.SubMenu.gar", sub, {}); }).find("caderno") != std::string::npos);

    const Bytes mfpj = Text("igual");
    CHECK(Transform("Joker.mfpj", mfpj, {}) == mfpj);
}

void TestPrepareLayer(const fs::path& dir) {
    Bytes joker(0x600, 1);
    Bytes jokerOut = joker;
    PF(jokerOut, 0x590, static_cast<float>(400 + 80.0 / 3));
    const Bytes play = Text("play original");
    const Bytes mfpj = Text("mfpj do restoration");
    const std::string jokerIn = Sha256Hex(joker), jokerSha = Sha256Hex(jokerOut), mfpjSha = Sha256Hex(mfpj);
    const std::string playSha = Sha256Hex(play);
    const LayerFile files[] = {
        {"layout/Joker.gar", false, "layout/Joker.gar", jokerIn.c_str(), jokerSha.c_str(), jokerOut.size()},
        {"layout/Joker.mfpj", true, "layout/Joker.mfpj", mfpjSha.c_str(), mfpjSha.c_str(), mfpj.size()},
    };
    const LayerFingerprints prints{files, playSha.c_str()};
    const fs::path image = dir / "layer-romfs.bin";
    const Bytes built = BuildRomFs({{"layout/Joker.gar", joker}, {"layout/Joker.Main.Play.gar", play}});
    Save(image, built);
    const RomFsFiles romfs(image, 0x1000, built.size() - 0x1000);
    Save(dir / "restoration/layout/Joker.mfpj", mfpj);
    const auto restoration = DirectoryView(dir / "restoration");

    const auto layer = PrepareDekuiLayer(GameView(romfs, {}), restoration, prints);
    CHECK(layer.size() == 2 && layer.at("layout/Joker.gar") == jokerOut && layer.at("layout/Joker.mfpj") == mfpj);

    CHECK(ErrorOf([&] { (void)PrepareDekuiLayer(GameView(romfs, {}), DirectoryView(dir / "vazia"), prints); })
              .find("falta no HD HUD do Restoration: layout/Joker.mfpj") != std::string::npos);
    // Um mod que troca a entrada do jogo muda o que a camada vê: o hash recusa.
    Save(dir / "mods/x/romfs/layout/Joker.gar", Text("outro"));
    CHECK(ErrorOf([&] { (void)PrepareDekuiLayer(GameView(romfs, FindRomFsModLayers(dir / "mods")), restoration, prints); })
              .find("arquivo do jogo diferente do conferido: layout/Joker.gar") != std::string::npos);
    const std::string wrong(64, '0');
    const LayerFile badOut[] = {{"layout/Joker.gar", false, "layout/Joker.gar", jokerIn.c_str(), wrong.c_str(), jokerOut.size()}};
    CHECK(ErrorOf([&] { (void)PrepareDekuiLayer(GameView(romfs, {}), restoration, {badOut, playSha.c_str()}); })
              .find("não confere: layout/Joker.gar") != std::string::npos);
    CHECK(ErrorOf([&] { (void)PrepareDekuiLayer(GameView(romfs, {}), restoration, {files, wrong.c_str()}); })
              .find("Joker.Main.Play.gar") != std::string::npos);

    const fs::path out = dir / "romfs-layer";
    WriteDirectoryAtomically(layer, out);
    std::ifstream in(out / "layout/Joker.mfpj", std::ios::binary);
    CHECK(Bytes(std::istreambuf_iterator<char>(in), {}) == mfpj);
    CHECK(!fs::exists(dir / "romfs-layer.partial"));
    CHECK(ErrorOf([&] { WriteDirectoryAtomically(layer, out); }).find("já existe") != std::string::npos);
    CHECK(ErrorOf([&] { WriteDirectoryAtomically({{"../fora.bin", mfpj}}, dir / "outra"); }).find("inválido") != std::string::npos);
    CHECK(!fs::exists(dir / "outra") && !fs::exists(dir / "outra.partial") && !fs::exists(dir / "fora.bin"));
}

// GZFX de uma folha 16x8 (duas células 8x8: 'E' e 'a') e QBF 8x8 com os dois.
Bytes BuildGzfx() {
    Bytes out(48 + 8 + 2 * 12, 0);
    std::memcpy(out.data(), "GZFX", 4);
    P16(out, 8, 48);
    P16(out, 10, 8);
    P16(out, 12, 12);
    P32(out, 16, 1);
    P32(out, 20, 2);
    P16(out, 28, 2);
    P16(out, 38, 8);
    P16(out, 40, 8);
    P32(out, 48, static_cast<std::uint32_t>(out.size()));
    P16(out, 52, 16);
    P16(out, 54, 8);
    const std::pair<char, int> chars[] = {{'E', 0}, {'a', 1}};
    for (int i = 0; i < 2; ++i) {
        const std::size_t at = 56 + i * 12;
        P32(out, at, static_cast<unsigned char>(chars[i].first));
        P16(out, at + 4, 8);
        P16(out, at + 8, 8);
        P16(out, at + 10, static_cast<std::uint32_t>(chars[i].second));
    }
    Bytes sheet(16 * 8 / 2, 0);
    // tinta: 'E' nas linhas 1..6, 'a' nas linhas 3..6 (pixels da folha em Morton por bloco 8x8)
    const auto morton = [](std::size_t x, std::size_t y) {
        const auto m = [](std::size_t v) { return (v & 1) | ((v & 2) << 1) | ((v & 4) << 2); };
        return (x / 8) * 64 + m(x & 7) + 2 * m(y & 7);
    };
    for (std::size_t y = 1; y < 7; ++y)
        for (std::size_t x = 1; x < 6; ++x) {
            const std::size_t p = morton(x, y);
            sheet[p / 2] |= static_cast<std::uint8_t>(15 << ((p % 2) * 4));
            if (y >= 3) {
                const std::size_t q = morton(8 + x, y);
                sheet[q / 2] |= static_cast<std::uint8_t>(15 << ((q % 2) * 4));
            }
        }
    Append(out, sheet);
    return out;
}

Bytes BuildQbf(const std::vector<std::uint16_t>& codes) {
    Bytes out(16, 0);
    std::memcpy(out.data(), "QBF1", 4);
    P16(out, 4, static_cast<std::uint32_t>(codes.size()));
    P16(out, 6, static_cast<std::uint32_t>(codes.size()));
    P16(out, 8, codes.front());
    out[12] = 4;
    out[13] = 8;
    out[14] = 8;
    out[15] = 2;
    for (std::size_t i = 0; i < codes.size(); ++i) {
        Bytes d(8, 0);
        P16(d, 0, codes[i]);
        P16(d, 2, static_cast<std::uint32_t>(i));
        Append(out, d);
    }
    for (std::size_t i = 0; i < codes.size(); ++i) {
        Bytes g(32, 0);
        for (std::size_t y = 2; y < 8; ++y)
            for (std::size_t x = 0; x < 8; x += 2) g[y * 4 + x / 2] = 0xFF;
        Append(out, g);
    }
    return out;
}

void TestFont(const fs::path& dir) {
    fs::create_directories(dir);
    const Bytes gzf = BuildGzfx();
    const Bytes qbf = BuildQbf({'E', 'a'});
    const FontCoverage font = PrepareFontCoverage(gzf, qbf);
    CHECK(font.ReplacedCells == 2);
    CHECK(font.NativeCharacters == 2);
    CHECK((font.Order == std::vector<std::string>{"native/0.a4", "coverage/0.a4", "manifest.json"}));
    CHECK(font.Entries.at("native/0.a4") == Bytes(gzf.end() - 64, gzf.end()));
    CHECK(font.Entries.at("coverage/0.a4").size() == 16 * 4 * 8 * 4 / 2);
    CHECK(font.Manifest.find("\"format\": \"triaevum_static_font_coverage_v1\"") == 1);
    CHECK(font.Manifest.find("\"source_sha256\": \"" + Sha256Hex(gzf) + "\"") != std::string::npos);
    CHECK(font.Manifest.find("\"replaced_cells\": 2, \"sheets\": [{\"width\": 16, \"height\": 8, \"density\": 4") !=
          std::string::npos);
    // Folhas iguais às do fonte_hd_mm3d.py (a referência) nas mesmas entradas sintéticas:
    //   mm3d_console_assets_tests --synthetic-font <pasta>
    //   python -I tools/oot3d/ptbr/fonte_hd_mm3d.py <pasta>/ltn16.gzf <pasta>/ltn16{,-e}.qbf <saída.zip>
    // Com 'E' e 'a' há escala e linha de base; só com 'E' falta a letra de base e o
    // glifo é esticado na caixa da tinta nativa.
    CHECK(Sha256Hex(font.Entries.at("coverage/0.a4")) == "97fa64451d118617ff2e0a95a24398cc122bb7f7c27c8cb739ad48458407c99c");
    CHECK(font.Manifest.find("\"coverage_sha256\": \"97fa64451d118617ff2e0a95a24398cc122bb7f7c27c8cb739ad48458407c99c\"}]}") !=
          std::string::npos);
    const FontCoverage stretched = PrepareFontCoverage(gzf, BuildQbf({'E'}));
    CHECK(stretched.ReplacedCells == 1);
    CHECK(Sha256Hex(stretched.Entries.at("coverage/0.a4")) == "98d81c0866048476732f61c08053701b0222d63397ab1e7fba3ca625a7f926a6");

    CHECK(ErrorOf([&] { (void)PrepareFontCoverage(gzf, BuildQbf({'z'})); }).find("no compatible") != std::string::npos);
    Bytes badQbf = qbf;
    badQbf[15] = 1;
    CHECK(ErrorOf([&] { (void)PrepareFontCoverage(gzf, badQbf); }).find("QBF") != std::string::npos);
    Bytes badGzf = gzf;
    P16(badGzf, 28, 3);
    CHECK(ErrorOf([&] { (void)PrepareFontCoverage(badGzf, qbf); }).find("GZFX") != std::string::npos);

    const fs::path zipPath = dir / "font_coverage.zip";
    WriteFontCoverageZip(font, zipPath);
    CHECK(!fs::exists(dir / "font_coverage.zip.partial"));
    int code = 0;
    zip_t* zip = zip_open(zipPath.string().c_str(), ZIP_RDONLY, &code);
    CHECK(zip && zip_get_num_entries(zip, 0) == 3);
    if (zip) {
        for (zip_int64_t i = 0; i < 3; ++i) {
            zip_stat_t st{};
            zip_stat_index(zip, static_cast<zip_uint64_t>(i), 0, &st);
            CHECK(st.name == font.Order[static_cast<std::size_t>(i)] && st.comp_method == ZIP_CM_STORE &&
                  st.size == font.Entries.at(st.name).size());
        }
        zip_close(zip);
    }
    // ltn16.qbf do zip do Single Screen: só a conferida.
    const fs::path ss = dir / "singlescreen.zip";
    zip = zip_open(ss.string().c_str(), ZIP_CREATE | ZIP_TRUNCATE, &code);
    zip_source_t* src = zip_source_buffer(zip, qbf.data(), qbf.size(), 0);
    zip_file_add(zip, (std::string("SingleScreen_9.9") + kHdQbfZipSuffix).c_str(), src, 0);
    zip_close(zip);
    std::string why;
    CHECK(!ReadHdQbfFromZip(ss, &why) && why.find("não é a conferida") != std::string::npos);
    why.clear();
    CHECK(!ReadHdQbfFromZip(zipPath, &why) && why.find("não tem a ltn16.qbf") != std::string::npos);
    why.clear();
    CHECK(!ReadHdQbfFromZip(dir / "nada.zip", &why) && why.find("zip") != std::string::npos);
}

std::uint64_t FileSize(const char* path) { return fs::file_size(path); }

int Real(int argc, char** argv) {
    const std::string mode = argv[1];
    const RomFsFiles romfs(argv[2], 0x1000, FileSize(argv[2]) - 0x1000);
    const auto game = GameView(romfs, FindRomFsModLayers(argv[3]));
    if (mode == "--layer") {
        const auto layer = PrepareDekuiLayer(game, DirectoryView(argv[4]), DekuiLayerFingerprints());
        WriteDirectoryAtomically(layer, argv[5]);
        std::printf("camada: %zu arquivos em %s\n", layer.size(), argv[5]);
        return 0;
    }
    const fs::path source = argv[4];
    std::optional<Bytes> qbf;
    std::string why;
    if (source.extension() == ".zip") qbf = ReadHdQbfFromZip(source, &why);
    else {
        std::ifstream in(source, std::ios::binary);
        qbf = Bytes(std::istreambuf_iterator<char>(in), {});
    }
    if (!qbf) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
    const auto gzf = game(kFontGzfPath);
    if (!gzf) { std::fprintf(stderr, "sem %s\n", kFontGzfPath); return 1; }
    const FontCoverage font = PrepareFontCoverage(*gzf, *qbf);
    WriteFontCoverageZip(font, argv[5]);
    std::printf("fonte: %d células, %u caracteres em %s\n", font.ReplacedCells, font.NativeCharacters, argv[5]);
    (void)argc;
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--synthetic-font") { // para conferir contra o fonte_hd_mm3d.py
        Save(fs::path(argv[2]) / "ltn16.gzf", BuildGzfx());
        Save(fs::path(argv[2]) / "ltn16.qbf", BuildQbf({'E', 'a'}));
        Save(fs::path(argv[2]) / "ltn16-e.qbf", BuildQbf({'E'}));
        return 0;
    }
    if (argc == 6 && (std::string(argv[1]) == "--layer" || std::string(argv[1]) == "--font")) {
        try {
            return Real(argc, argv);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "erro: %s\n", e.what());
            return 1;
        }
    }
    const fs::path dir = fs::temp_directory_path() / ("mm3d_console_assets_tests." + std::to_string(::getpid()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto run = [&](const char* name, auto&& f) {
        try {
            f();
        } catch (const std::exception& e) {
            std::fprintf(stderr, "%s: exceção: %s\n", name, e.what());
            ++gFailures;
        }
    };
    run("RomFsAndGameView", [&] { TestRomFsAndGameView(dir / "romfs"); });
    run("RestoreActions", [&] { TestRestoreActions(); });
    run("StopMapSlides", [&] { TestStopMapSlides(); });
    run("Transform", [&] { TestTransform(); });
    run("PrepareLayer", [&] { TestPrepareLayer(dir / "layer"); });
    run("Font", [&] { TestFont(dir / "font"); });
    fs::remove_all(dir);
    if (gFailures) {
        std::fprintf(stderr, "mm3d_console_assets_tests: %d falhas\n", gFailures);
        return 1;
    }
    std::puts("mm3d_console_assets_tests: ok");
    return 0;
}
