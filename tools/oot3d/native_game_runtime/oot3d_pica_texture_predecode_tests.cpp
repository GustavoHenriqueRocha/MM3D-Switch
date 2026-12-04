#include "fast/oot3d/pica_texture_predecode.h"

#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

std::vector<uint8_t> Pattern(size_t size, uint8_t seed) {
  std::vector<uint8_t> bytes(size);
  for (size_t i = 0; i < size; ++i)
    bytes[i] = static_cast<uint8_t>(seed + i * 37U);
  return bytes;
}

} // namespace

int main() {
  using namespace Fast::Oot3d;
  {
    // Mip count/size iguais aos do backend GL (64x32 RGBA8: 64x32, 32x16, 16x8).
    Require(PicaTextureMipCount(64, 32, 7) == 3U, "3 níveis");
    Require(PicaTextureMipCount(64, 32, 0) == 1U, "max level 0");
    Require(PicaTextureMipCount(0, 32, 7) == 0U, "sem tamanho");
    Require(PicaTextureEncodedMipSize(0, 64, 32) == size_t{64 * 32 * 4}, "RGBA8");
    Require(PicaTextureEncodedMipSize(12, 4, 4) == size_t{8 * 8 / 2}, "ETC1 mínimo 8x8");
    Require(!PicaTextureEncodedMipSize(14, 8, 8), "formato inválido");
  }
  {
    // Os mips pré-decodificados são exatamente os da decodificação por nível
    // que a render thread fazia.
    constexpr uint8_t kFormat = 0U; // RGBA8
    const auto bytes = Pattern(64 * 32 * 4 + 32 * 16 * 4 + 16 * 8 * 4, 3);
    auto decoded = DecodePicaTextureMips(kFormat, 64, 32, 7, bytes);
    Require(decoded && decoded->Mips.size() == 3U, "3 mips decodificados");
    size_t offset = 0;
    for (uint32_t level = 0; level < 3; ++level) {
      const uint32_t w = 64U >> level, h = 32U >> level;
      const size_t encoded = *PicaTextureEncodedMipSize(kFormat, w, h);
      std::vector<uint8_t> reference;
      Require(::Oot3d::Renderer::DecodePicaTextureRgba8(
                  kFormat, static_cast<uint16_t>(w), static_cast<uint16_t>(h),
                  std::span<const uint8_t>(bytes).subspan(offset, encoded), reference),
              "decodificação de referência");
      Require(decoded->Mips[level] == reference, "mip igual ao da render thread");
      offset += encoded;
    }
    Require(decoded->Bytes == (64 * 32 + 32 * 16 + 16 * 8) * 4U, "bytes contados");
    // Cadeia truncada: nada é guardado (a render thread reporta o erro).
    Require(!DecodePicaTextureMips(kFormat, 64, 32, 7,
                                   std::span<const uint8_t>(bytes).first(64 * 32 * 4)),
            "truncada");
  }
  {
    // Cada conteúdo é decodificado uma vez e entregue uma vez.
    PicaPredecodeCache cache(1U << 20U);
    const PicaPredecodeKey key{0x1234, 8, 8, 0, 1};
    Require(cache.Claim(key), "primeiro claim");
    Require(!cache.Claim(key), "claim repetido");
    cache.Put(key, DecodePicaTextureMips(0, 8, 8, 0, Pattern(256, 1)));
    auto taken = cache.Take(key);
    Require(taken && taken->Mips[0].size() == 256U, "take acerta");
    Require(!cache.Take(key), "entregue uma vez só");
    // Mesmo conteúdo com outro formato é outra textura.
    Require(cache.Claim({0x1234, 8, 8, 1, 1}), "formato faz parte da chave");
    // Textura que a render thread criou sozinha não é decodificada depois.
    const PicaPredecodeKey late{0x9999, 8, 8, 0, 1};
    Require(!cache.Take(late), "take sem worker erra");
    Require(!cache.Claim(late), "worker não refaz o que já subiu");
    // A cópia de GPU saiu (eviction): o próximo plano que a desenha decodifica
    // de novo adiantado, não a render thread no draw (John, 7e0d1c56/e5ae18ae).
    cache.Hold(late);
    cache.Release(late);
    Require(cache.Claim(late) && !cache.Claim(late), "esquecido após a eviction: claim de novo, uma vez");
    const auto stats = cache.Snapshot();
    Require(stats.Hits == 1U && stats.Misses == 2U && stats.Entries == 0U && stats.Bytes == 0U,
            "estatísticas");
  }
  {
    // Hold/Release contam as texturas de GPU feitas de um conteúdo, com
    // qualquer chave (a nativa, a imagem do pack resolvida da decodificação
    // dela, outro endereço ou sampler). Só quando sai a última o conteúdo é
    // esquecido e volta a ser decodificado adiantado; enquanto uma ainda está
    // na GPU, não (John, e5ae18ae: o pack com a chave salgada nunca esquecia).
    PicaPredecodeCache cache(1U << 20U);
    const PicaPredecodeKey content{0x7177, 64, 64, 12, 4};
    Require(!cache.Take(content), "decodificado na render thread");
    cache.Hold(content); // a textura nativa
    cache.Hold(content); // a imagem do pack, resolvida daquela decodificação
    Require(cache.Held(content) == 2U, "duas texturas de GPU seguram o conteúdo");
    cache.Release(content); // a nativa saiu (idle) depois que o pack subiu
    Require(!cache.Claim(content), "ainda na GPU (a imagem do pack): não decodifica adiantado");
    cache.Release(content); // a imagem do pack saiu
    Require(cache.Held(content) == 0U, "nenhuma sobrou");
    Require(cache.Claim(content), "desenhado de novo: decodificado adiantado pelo worker");
    cache.Put(content, DecodePicaTextureMips(0, 8, 8, 0, Pattern(256, 9)));
    Require(cache.Take(content) != nullptr, "e tomado pela render thread");
    // Release sem Hold não muda nada.
    cache.Release({0x1, 8, 8, 0, 1});
    Require(cache.Held({0x1, 8, 8, 0, 1}) == 0U, "release sem hold ignorado");
    Require(!cache.Claim(content), "tomado: visto de novo");
  }
  {
    // Decodificações recentes da render thread: outra textura do mesmo
    // conteúdo (outro endereço ou sampler) neste quadro ou no seguinte reusa
    // os mips (o cache entrega cada entrada uma vez só); as mais velhas saem
    // e o teto em bytes vale (John, e5ae18ae).
    PicaRecentDecodes recent(512U);
    const PicaPredecodeKey a{0xA, 8, 8, 0, 1}, b{0xB, 8, 8, 0, 1}, c{0xC, 8, 8, 0, 1};
    recent.NewFrame(10);
    recent.Remember(a, DecodePicaTextureMips(0, 8, 8, 0, Pattern(256, 1)));
    Require(recent.Find(a) != nullptr && recent.Find(b) == nullptr, "mesmo quadro: reusado");
    recent.Remember(b, DecodePicaTextureMips(0, 8, 8, 0, Pattern(256, 2)));
    recent.Remember(c, DecodePicaTextureMips(0, 8, 8, 0, Pattern(256, 3)));
    Require(recent.Entries() == 2U && recent.Bytes() == 512U && recent.Find(c) == nullptr, "teto");
    recent.NewFrame(11);
    Require(recent.Find(b) != nullptr, "o quadro seguinte: ainda lá");
    recent.NewFrame(12);
    Require(recent.Find(b) != nullptr && recent.Find(a) == nullptr, "achado no 11 fica; a (quadro 10) saiu");
    recent.NewFrame(14);
    Require(recent.Entries() == 0U && recent.Bytes() == 0U, "tudo saiu");
    recent.Remember(a, nullptr);
    Require(recent.Entries() == 0U, "nulo não entra");
  }
  {
    // Teto de memória: os mais antigos saem primeiro e a conta fecha.
    PicaPredecodeCache cache(3U * 256U);
    for (uint64_t hash = 1; hash <= 5; ++hash)
      cache.Put({hash, 8, 8, 0, 1}, DecodePicaTextureMips(0, 8, 8, 0, Pattern(256, uint8_t(hash))));
    const auto stats = cache.Snapshot();
    Require(stats.Entries == 3U && stats.Bytes == 3U * 256U && stats.Evicted == 2U, "teto");
    Require(!cache.Take({1, 8, 8, 0, 1}) && cache.Take({5, 8, 8, 0, 1}), "FIFO");
    // Maior que o teto inteiro: nem entra.
    cache.Put({7, 16, 16, 0, 1}, DecodePicaTextureMips(0, 16, 16, 0, Pattern(1024, 7)));
    Require(!cache.Take({7, 16, 16, 0, 1}), "grande demais");
  }
  {
    // Fila de ordem não cresce sem limite quando tudo é consumido.
    PicaPredecodeCache cache(1U << 20U);
    for (uint64_t hash = 1; hash <= 20000; ++hash) {
      cache.Put({hash, 8, 8, 0, 1}, DecodePicaTextureMips(0, 8, 8, 0, Pattern(256, 0)));
      Require(cache.Take({hash, 8, 8, 0, 1}) != nullptr, "consumido");
    }
    Require(cache.Snapshot().Bytes == 0U, "nada sobrando");
  }
  {
    // Worker e render thread ao mesmo tempo (rodar com TSan para conferir).
    PicaPredecodeCache cache(64U * 256U);
    std::thread worker([&] {
      for (uint64_t hash = 1; hash <= 2000; ++hash)
        if (cache.Claim({hash, 8, 8, 0, 1}))
          cache.Put({hash, 8, 8, 0, 1}, DecodePicaTextureMips(0, 8, 8, 0, Pattern(256, 0)));
    });
    uint64_t hits = 0;
    for (uint64_t hash = 1; hash <= 2000; ++hash)
      hits += cache.Take({hash, 8, 8, 0, 1}) != nullptr;
    worker.join();
    const auto stats = cache.Snapshot();
    Require(stats.Hits == hits && stats.Hits + stats.Misses == 2000U, "contagem concorrente");
  }
  std::puts("pica texture predecode: PASS");
  return 0;
}
