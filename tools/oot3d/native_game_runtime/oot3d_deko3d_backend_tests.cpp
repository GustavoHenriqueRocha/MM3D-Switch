// Pure parts of the deko3d backend (docs/DEKO3D_PROGRESSO.md): what runs
// without a GPU is tested here on the host.
#include "fast/backends/gfx_deko3d.h"
#include "fast/backends/gfx_deko3d_pica_pipeline.h"
#include "fast/backends/gfx_deko3d_pica_plan.h"
#include "fast/oot3d/scene_presentation_policy.h"
#include "fast/backends/gfx_deko3d_programs.h"
#include "fast/backends/gfx_deko3d_shader_pack.h"
#include "fast/backends/gfx_deko3d_ui_plan.h"
#include "fast/backends/gfx_deko3d_pica_feedback.h"
#include "ctr_title_profile.h"
#include "fast/backends/gfx_deko3d_ui_frame.h"

#include <array>
#include <cmath>
#include <limits>
#include <span>
#include <string>
#include <cstring>
#include <string_view>
#include <vector>

#include <cstdio>
#include <cstdlib>

namespace {

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

void TestRendererConfigSelection() {
  using Fast::Deko3dRendererConfigSelects;
  Require(Deko3dRendererConfigSelects("deko3d"), "deko3d seleciona");
  Require(Deko3dRendererConfigSelects("deko3d\n"), "com quebra de linha");
  Require(Deko3dRendererConfigSelects("  DEKO3D \r\n"), "maiúsculas e espaços");
  Require(Deko3dRendererConfigSelects("deko3d\ngl"), "só a primeira linha conta");
  Require(!Deko3dRendererConfigSelects(""), "arquivo vazio = GL");
  Require(!Deko3dRendererConfigSelects("gl"), "gl = GL");
  Require(!Deko3dRendererConfigSelects("opengl"), "opengl = GL");
  Require(!Deko3dRendererConfigSelects("deko3d2"), "nome com sufixo = GL");
  Require(!Deko3dRendererConfigSelects("\ndeko3d"), "primeira linha vazia = GL");
  // Fora do Switch nunca seleciona (o arquivo nem é lido).
  Require(!Fast::Deko3dRendererSelected(), "host: GL sempre");
}

void Put32(std::vector<uint8_t> &bytes, size_t at, uint32_t value) {
  std::memcpy(bytes.data() + at, &value, sizeof(value));
}

std::vector<uint8_t> MakePack(uint64_t keyA, uint64_t keyB) {
  // header 16 + 2 entries 24 + two 8-byte DKSH stubs
  std::vector<uint8_t> bytes(16 + 48 + 16, 0);
  Put32(bytes, 0, Fast::Deko3d::kShaderPackMagic);
  Put32(bytes, 4, Fast::Deko3d::kShaderPackVersion);
  Put32(bytes, 8, 2);
  Fast::Deko3d::ShaderPackEntry entries[2] = {{keyA, 64, 8, 0, 0}, {keyB, 72, 8, 1, 0}};
  std::memcpy(bytes.data() + 16, entries, sizeof(entries));
  Put32(bytes, 64, Fast::Deko3d::kDkshMagic);
  Put32(bytes, 72, Fast::Deko3d::kDkshMagic);
  bytes[76] = 0x42;
  return bytes;
}

void TestShaderPack() {
  using namespace Fast::Deko3d;
  // Mesmo vetor de tools/oot3d/deko3d_shader_pack.py --selftest.
  Require(ShaderTextKey(ShaderStage::Fragment, "abc") == 0x593522965D44E8B2ULL,
          "chave FNV igual à da ferramenta de pacote");
  Require(ShaderTextKey(ShaderStage::Vertex, "abc") != ShaderTextKey(ShaderStage::Fragment, "abc"),
          "o estágio entra na chave");
  ShaderPackIndex index;
  std::string error;
  Require(index.Parse(MakePack(10, 20), &error), "pacote válido");
  Require(index.Count() == 2, "duas entradas");
  ShaderStage stage = ShaderStage::Vertex;
  const auto blob = index.Find(20, &stage);
  Require(blob.size() == 8 && blob[4] == 0x42 && stage == ShaderStage::Fragment, "acha a entrada 20");
  Require(index.Find(15).empty(), "chave ausente");
  Require(!index.Parse(MakePack(20, 10), &error) && index.Count() == 0, "fora de ordem reprova");
  auto bad = MakePack(10, 20);
  Put32(bad, 72, 0);
  Require(!index.Parse(bad, &error), "blob sem DKSH reprova");
  auto shortPack = MakePack(10, 20);
  shortPack.resize(70);
  Require(!index.Parse(shortPack, &error), "blob além do fim reprova");
  Require(!index.Parse({}, &error), "vazio reprova");
}

// MM3D (24/11): o pack completo previsto (41 902 shaders, ~210 MB) não cabe na RAM
// junto do jogo (proc_used ~3185 MB). Só o índice fica na memória; cada DKSH é lido
// do arquivo quando a chave aparece.
void TestShaderPackTable() {
  using namespace Fast::Deko3d;
  const auto pack = MakePack(10, 20);
  const std::vector<uint8_t> table(pack.begin(), pack.begin() + 64);
  ShaderPackIndex index;
  std::string error;
  Require(ShaderPackTableBytes(table) == 64, "tamanho do índice pelo cabeçalho");
  Require(index.ParseTable(table, pack.size(), &error), "índice válido sem os blobs");
  Require(index.Count() == 2, "duas entradas no índice");
  const auto entry = index.Entry(20);
  Require(entry.has_value() && entry->Offset == 72 && entry->Size == 8 &&
              entry->Stage == static_cast<uint32_t>(ShaderStage::Fragment),
          "entrada 20 com posição e tamanho no arquivo");
  Require(!index.Entry(15).has_value(), "chave ausente no índice");
  Require(index.Find(20).empty(), "sem os blobs na memória, Find não inventa bytes");
  Require(!index.ParseTable(table, 75, &error) && index.Count() == 0, "blob além do fim do arquivo reprova");
  const auto swapped = MakePack(20, 10);
  Require(!index.ParseTable({swapped.begin(), swapped.begin() + 64}, swapped.size(), &error),
          "índice fora de ordem reprova");
  Require(!index.ParseTable({table.begin(), table.begin() + 40}, pack.size(), &error), "índice cortado reprova");
  Require(ShaderPackTableBytes({}) == 0, "cabeçalho ausente");
}

// p6f no console: shaders de iluminação com 4096 bytes de scratch e a fila com o
// padrão de 2048 derrubavam a GPU ao sair da casa do Link.
void TestDkshScratch() {
  using namespace Fast::Deko3d;
  std::vector<uint8_t> dksh(0x80, 0);
  Put32(dksh, 0, kDkshMagic);
  Put32(dksh, 16, 0x40); // programs_off
  Put32(dksh, 20, 1);    // num_programs
  Put32(dksh, 0x40 + 8, 105);
  Put32(dksh, 0x40 + 20, 4096);
  Require(DkshPerWarpScratchBytes(dksh) == 4096U, "lê per_warp_scratch_sz");
  Require(kPerWarpScratchBytes >= 4096U && kPerWarpScratchBytes % 0x200U == 0U,
          "a fila cobre os shaders do pacote (múltiplo de 0x200)");
  // 23/11: 4 bases paramétricas do pack v9 (538f292b..., 9360ef3f..., 9a9b7571...,
  // b673d614...) pedem 10240 bytes; com a fila de 8 KiB o ShaderStore as recusava.
  Require(kPerWarpScratchBytes >= 10240U, "a fila cobre as bases de 10 KiB do pack v9");
  Put32(dksh, 20, 0);
  Require(!DkshPerWarpScratchBytes(dksh).has_value(), "sem programas reprova");
  Put32(dksh, 20, 1);
  Put32(dksh, 16, 0x7C);
  Require(!DkshPerWarpScratchBytes(dksh).has_value(), "cabeçalho além do fim reprova");
  Put32(dksh, 0, 0);
  Require(!DkshPerWarpScratchBytes(dksh).has_value(), "sem DKSH reprova");
}

// p6d-p6j: o bind dos 16 buffers de vértice escrevia além do bloco de comandos
// (deko3d 0.5.0 reserva 5 palavras por buffer e grava 6) e o bloco seguinte
// sobrescrevia: "GPU rejected command list" ao sair da casa do Link.
void TestCommandGuard() {
  using namespace Fast::Deko3d;
  Require(DekoBindVtxBuffersOverrunWords(kPicaVertexAttributeCount) == 16U, "16 buffers estouram 16 palavras");
  Require(kCommandGuardBytes >= 16U * 4U && kCommandGuardBytes % 4U == 0U, "a folga cobre o estouro");
}

void TestProgramPick() {
  using namespace Fast::Deko3d;
  Require(PickPicaProgram(true, true, true) == PicaProgramPick::Specialized, "especializado vence o uber");
  Require(PickPicaProgram(true, true, false) == PicaProgramPick::Specialized, "especializado sem uber");
  Require(PickPicaProgram(true, false, true) == PicaProgramPick::Uber, "falta o especializado: uber");
  Require(PickPicaProgram(true, false, false) == PicaProgramPick::NoFragment, "sem nenhum fragment: pula");
  Require(PickPicaProgram(false, true, true) == PicaProgramPick::NoVertex, "sem vertex: pula mesmo com fragment");
  PicaProgramPickCounters counters;
  counters.Count(PicaProgramPick::Uber);
  counters.Count(PicaProgramPick::Uber);
  counters.Count(PicaProgramPick::NoVertex);
  Require(counters.Uber == 2 && counters.NoVertex == 1 && counters.Specialized == 0, "contadores por escolha");
}

// config/deko3d_zcull: o ZCULL guarda a faixa de profundidade por bloco pela
// profundidade interpolada; um fragment que escreve gl_FragDepth (depth
// offset/w-buffer do PICA) a contradiz, como o depth bias nos decalques do
// SwitchWakerHD (PR #78). Invalida na entrada e na saída de cada sequência.
void TestZcullDepthRuns() {
  using namespace Fast::Deko3d;
  Require(FragmentWritesDepth("void main() {\n    gl_FragDepth = pica_depth;\n}"),
          "fragment com gl_FragDepth escreve profundidade");
  Require(!FragmentWritesDepth("void main() {\n    color = vec4(gl_FragCoord.z);\n}"),
          "gl_FragCoord.z só lê");
  ZcullDepthRuns runs;
  Require(!runs.Next(false) && !runs.Next(false), "sem escrita de profundidade: nada a invalidar");
  Require(runs.Next(true), "entrada na sequência: invalida");
  Require(!runs.Next(true), "dentro da sequência: nada");
  Require(runs.Next(false), "saída da sequência: invalida");
  Require(!runs.Next(false), "depois da saída: nada");
  Require(runs.Next(true), "nova sequência: invalida de novo");
}

// Regressão de desenho: cada texto é traduzido/procurado no pacote uma vez só
// por identidade, inclusive quando falta (senão cada draw sem DKSH refaria a
// tradução de ~31 KB na thread de render).
void TestStageCacheResolvesOnce() {
  using namespace Fast::Deko3d;
  struct FakeShader {
    int Id;
  };
  const FakeShader shader{7};
  PicaStageCache<FakeShader> cache;
  const auto present = Fast::Renderer3ds::IdentifyPicaShaderSource("void main() {}");
  const auto absent = Fast::Renderer3ds::IdentifyPicaShaderSource("void main() { discard; }");
  int calls = 0;
  for (int draw = 0; draw < 5; ++draw) {
    Require(cache.Get(present, [&] { ++calls; return &shader; }) == &shader, "acha o shader");
    Require(cache.Get(absent, [&]() -> const FakeShader* { ++calls; return nullptr; }) == nullptr,
            "ausente continua ausente");
  }
  Require(calls == 2 && cache.Resolutions() == 2 && cache.Size() == 2, "uma resolução por identidade");
  cache.Clear();
  Require(cache.Size() == 0, "Clear esvazia");
}

// Pacote 4: as mesmas regras do backend GL (ToPicaGlWrap, PicaGlMinFilter,
// faixa de LOD) para o deko3d amostrar igual.
void TestSamplerAndTextureKeys() {
  using namespace Fast::Deko3d;
  Require(MapPicaWrap(0) == PicaWrap::ClampToEdge, "wrap 0 = clamp to edge");
  Require(MapPicaWrap(2) == PicaWrap::Repeat && MapPicaWrap(6) == PicaWrap::Repeat &&
              MapPicaWrap(7) == PicaWrap::Repeat, "wrap 2/6/7 = repeat");
  Require(MapPicaWrap(3) == PicaWrap::MirroredRepeat, "wrap 3 = mirrored");
  Require(MapPicaWrap(1) == PicaWrap::Unsupported && MapPicaWrap(4) == PicaWrap::Unsupported &&
              MapPicaWrap(9) == PicaWrap::Unsupported, "borda/assimétrico/inválido = não suportado");
  Fast::Renderer3ds::PicaTextureView view;
  view.Width = 128;
  view.Height = 64;
  view.MinLinear = true;
  view.MagLinear = true;
  view.MipLinear = true;
  view.MinMipLevel = 9;
  view.MaxMipLevel = 7;
  view.NativeWrapS = 2;
  view.NativeWrapT = 3;
  view.LodBiasRaw = -128;
  auto key = MakePicaSamplerKey(view, 4);
  Require(key.Mip == PicaMipFilter::Linear, "mip linear com cadeia");
  Require(key.MaxLevel == 3, "MAX_LEVEL limitado à cadeia enviada (min(7, 4-1))");
  Require(key.MinLevel == 3, "BASE_LEVEL não passa do MAX_LEVEL");
  Require(key.WrapS == PicaWrap::Repeat && key.WrapT == PicaWrap::MirroredRepeat && key.LodBiasRaw == -128,
          "wrap e bias");
  Require(MakePicaSamplerKey(view, 1).Mip == PicaMipFilter::None, "sem mip: filtro de mip desligado");
  PicaSamplerKeyHash samplerHash;
  Require(samplerHash(key) == samplerHash(MakePicaSamplerKey(view, 4)), "hash estável");
  const auto textureKey = MakePicaTextureKey(view, 0x1234);
  auto other = view;
  other.NativeWrapS = 0;
  Require(!(textureKey == MakePicaTextureKey(other, 0x1234)), "estado do sampler entra na chave (como no GL)");
  PicaTextureKeyHash textureHash;
  Require(textureHash(textureKey) == textureHash(MakePicaTextureKey(view, 0x1234)), "hash de textura estável");
  Require(ClassifyPicaTexture(view) == PicaTextureUse::Color, "tipo 0 = cor");
  view.NativeType = 2;
  Require(ClassifyPicaTexture(view) == PicaTextureUse::Shadow2D, "tipo 2 no slot 0 = Shadow2D");
  view.Slot = 1;
  Require(ClassifyPicaTexture(view) == PicaTextureUse::Unsupported, "tipo 2 fora do slot 0 = rejeitado");
  view.Slot = 0;
  view.NativeType = 3;
  Require(ClassifyPicaTexture(view) == PicaTextureUse::Color, "tipo 3 no slot 0 = cor");
}

void TestMipPlanAndSlots() {
  using namespace Fast::Deko3d;
  std::array<PicaMipPlan, kMaxPicaMipLevels> mips{};
  const uint32_t total = PlanPicaRgba8Mips(64, 32, 3, 256, mips);
  Require(mips[0].Bytes == 64 * 32 * 4 && mips[0].Offset == 0, "nível 0");
  Require(mips[1].Width == 32 && mips[1].Height == 16 && mips[1].Offset == 8192, "nível 1 alinhado");
  Require(mips[2].Width == 16 && mips[2].Height == 8 && mips[2].Offset == 8192 + 2048, "nível 2");
  Require(total == 8192 + 2048 + 512, "total da cadeia");
  Require(PlanPicaRgba8Mips(0, 8, 1, 256, mips) == 0 && PlanPicaRgba8Mips(8, 8, 17, 256, mips) == 0,
          "cadeia vazia/longa demais = 0");
  DescriptorSlots<4> slots(2);
  Require(slots.Allocate() == 2 && slots.Allocate() == 3, "reservados pulados");
  Require(slots.Allocate() == 4, "cheio devolve a capacidade");
  slots.Free(2);
  Require(slots.Live() == 3 && slots.Allocate() == 2, "slot livre reaproveitado");
  slots.Free(9);
  Require(slots.Live() == 4, "slot fora da faixa ignorado");
}

// Memória de textura em blocos compartilhados (John, e5ae18ae: 54
// dkMemBlockCreate num quadro custaram 46 ms no console): first fit,
// alinhado, vizinhos livres juntados, bloco esvaziado devolvido só enquanto
// outro vazio fica.
void TestTextureArena() {
  using namespace Fast::Deko3d;
  PicaTextureArena arena(64U << 10);
  Require(arena.Allocate(4096, 512).Chunk == PicaTextureArena::kNoChunk, "sem bloco ainda: quem chama cria");
  Require(arena.AddChunk() == 0U && arena.Chunks() == 1U, "primeiro bloco");
  const auto a = arena.Allocate(1000, 512);
  Require(a.Chunk == 0U && a.Offset == 0U && a.Bytes == 1000U, "primeira em 0");
  const auto b = arena.Allocate(4096, 4096);
  Require(b.Chunk == 0U && b.Offset == 4096U, "alinhada depois da primeira (o vão fica livre)");
  const auto c = arena.Allocate(512, 512);
  Require(c.Chunk == 0U && c.Offset == 1024U, "first fit: no vão antes de b");
  Require(arena.UsedBytes() == 1000U + 4096U + 512U, "bytes em uso");
  Require(arena.Allocate((64U << 10) + 1U, 512).Chunk == PicaTextureArena::kNoChunk, "maior que um bloco");
  Require(arena.Allocate(60U << 10, 512).Chunk == PicaTextureArena::kNoChunk, "sem espaço para 60 KiB");
  Require(arena.AddChunk() == 1U, "segundo bloco");
  const auto d = arena.Allocate(60U << 10, 512);
  Require(d.Chunk == 1U && d.Offset == 0U, "no bloco novo");
  Require(!arena.Free(c) && !arena.Free(a), "o bloco 0 ainda tem b");
  Require(arena.FreeRanges(0) == 2U, "os livres antes de b juntaram; a cauda depois dele");
  Require(!arena.Free(b), "bloco 0 vazio, mas é o único vazio: fica");
  Require(arena.FreeRanges(0) == 1U && arena.Allocate(64U << 10, 4096).Chunk == 0U,
          "juntou inteiro: cabe uma imagem do tamanho do bloco");
  const auto whole = PicaTextureArena::Allocation{0U, 0U, 64U << 10};
  Require(!arena.Free(whole), "vazio de novo, ainda o único vazio");
  Require(arena.Free(d), "bloco 1 vazio com o 0 também vazio: devolve um");
  arena.ReleaseChunk(1U);
  Require(arena.Chunks() == 1U && arena.UsedBytes() == 0U, "sobra um bloco de reserva");
  Require(arena.AddChunk() == 1U, "índice devolvido é reaproveitado");
  Require(!arena.Free({}) && !arena.Free({7U, 0U, 16U}), "nada ou faixa de outro bloco: ignorado");
  Require(arena.Allocate(16, 3).Chunk == PicaTextureArena::kNoChunk, "alinhamento tem de ser potência de 2");
}

void TestVertexPlan() {
  using namespace Fast::Deko3d;
  using Fast::Renderer3ds::PicaVertexAttributeView;
  using Fast::Renderer3ds::PicaVertexBindingView;
  using Fast::Renderer3ds::PicaVertexFormat;
  const std::vector<uint8_t> a(36, 1), b(10, 2);
  const PicaVertexBindingView bindings[] = {{0, 12, false, a}, {3, 2, false, b}};
  const PicaVertexAttributeView attributes[] = {{0, 0, PicaVertexFormat::Float, 3, 0},
                                                {5, 3, PicaVertexFormat::SignedShort, 1, 0}};
  PicaVertexPlan plan;
  Require(PlanPicaVertices(bindings, attributes, plan), "plano válido");
  Require(plan.BindingOffset[0] == 0 && plan.BindingOffset[3] == 48 && plan.StreamBytes == 58,
          "bindings alinhados a 16 num bloco só");
  Require(plan.Attributes[0].Kind == PicaAttributeKind::Float && plan.Attributes[0].Components == 3,
          "posição float x3");
  Require(plan.Attributes[5].Kind == PicaAttributeKind::SignedShort && plan.Attributes[5].Binding == 3,
          "atributo 5 no binding 3");
  // Regressão de desenho: atributo ausente lê (0,0,0,1) como array GL desligado.
  Require(plan.Attributes[1].Kind == PicaAttributeKind::Constant &&
              plan.Attributes[1].Binding == kPicaConstantVertexBinding, "ausente = buffer constante");
  Require(plan.AttributeMask == 0x21 && plan.BindingMask == 0x9, "máscaras");
  const PicaVertexAttributeView orphan[] = {{2, 7, PicaVertexFormat::Float, 4, 0}};
  Require(!PlanPicaVertices(bindings, orphan, plan) && plan.Error != nullptr, "atributo sem binding reprova");
  const PicaVertexBindingView reserved[] = {{15, 4, false, a}};
  Require(!PlanPicaVertices(reserved, {}, plan), "binding 15 é do buffer constante");
  const PicaVertexAttributeView five[] = {{0, 0, PicaVertexFormat::Float, 5, 0}};
  Require(!PlanPicaVertices(bindings, five, plan), "5 componentes reprova");
  Require(PicaUniformBindBytes(1) == 256 && PicaUniformBindBytes(256) == 256 && PicaUniformBindBytes(6112) == 6144 &&
              PicaUniformBindBytes(1 << 20) == 0x10000, "tamanho de UBO alinhado e limitado a 64 KiB");
}

} // namespace

// Off the Switch the selection is constant (gfx_deko3d_selection.cpp is not
// linked into this test).
namespace Fast {
bool Deko3dRendererSelected() { return false; }
} // namespace Fast

// ---- pacote 5: alvos, estado, transfer, scanout ----

void TestPipelineEnums() {
  using namespace Fast::Deko3d;
  using C = Fast::Renderer3ds::PicaCompareFunction;
  // Valores do deko3d.h (DkCompareOp_*): Never=1 ... Always=8.
  Require(DekoCompareOp(C::Never) == 1 && DekoCompareOp(C::Less) == 2 && DekoCompareOp(C::Equal) == 3 &&
              DekoCompareOp(C::LessOrEqual) == 4 && DekoCompareOp(C::Greater) == 5 &&
              DekoCompareOp(C::NotEqual) == 6 && DekoCompareOp(C::GreaterOrEqual) == 7 &&
              DekoCompareOp(C::Always) == 8,
          "comparações no valor do DkCompareOp");
  using L = Fast::Renderer3ds::PicaLogicOperation;
  // A ordem PICA não é a do GL/deko3d: Set (PICA 4) é DkLogicOp_Set 15.
  Require(DekoLogicOp(L::Copy) == kDekoLogicOpCopy && DekoLogicOp(L::Set) == 15 && DekoLogicOp(L::Xor) == 6 &&
              DekoLogicOp(L::Invert) == 10 && DekoLogicOp(L::NoOp) == 5 && DekoLogicOp(L::Nand) == 14 &&
              DekoLogicOp(L::CopyInverted) == 12 && DekoLogicOp(L::AndInverted) == 4,
          "operação lógica PICA -> DkLogicOp");
  using F = Fast::Renderer3ds::NativeBlendFactor;
  Require(DekoBlendFactor(F::DestColor) == 9 && DekoBlendFactor(F::SourceAlpha) == 5 &&
              DekoBlendFactor(F::OneMinusConstantAlpha) == (4 | 0x20) && DekoBlendFactor(F::SourceAlphaSaturate) == 11,
          "fatores de blend no valor do DkBlendFactor");
  using T = Fast::Renderer3ds::PicaTopology;
  Require(DekoPrimitive(T::TriangleList) == 4 && DekoPrimitive(T::GeometryShader) == 4 &&
              DekoPrimitive(T::TriangleStrip) == 5 && DekoPrimitive(T::TriangleFan) == 6,
          "topologias como no GL");
}

void TestCullPlan() {
  using namespace Fast::Deko3d;
  using M = Fast::Renderer3ds::NativeCullMode;
  Require(!PlanPicaCull(M::KeepAll, false, false).Enabled, "KeepAll sem cull");
  // Origem em cima (como o Vulkan): o sentido de face inverte em relação ao GL.
  const auto ccw = PlanPicaCull(M::KeepCounterClockwise, false, false);
  Require(ccw.Enabled && !ccw.CullFront && !ccw.FrontCcw, "KeepCCW -> frente CW, cull de trás");
  const auto cw = PlanPicaCull(M::KeepClockwise, true, false);
  Require(cw.Enabled && cw.CullFront && cw.FrontCcw, "framebuffer invertido corta a frente");
  Require(PlanPicaCull(M::KeepCounterClockwise, false, true).FrontCcw, "config/deko3d_cull_invert volta ao GL");
}

void TestTargetsAndRects() {
  using namespace Fast::Deko3d;
  Require(kTopScreenPhysicalWidth == Fast::Oot3d::kNativeTopScreenPhysicalWidth &&
              kTopScreenPhysicalHeight == Fast::Oot3d::kNativeTopScreenPhysicalHeight,
          "tela de cima = a do GL");
  const auto top = PlanPicaTargetExtent(480, 400, 2.0F, 1.0666F, 480, 400);
  Require(top.Width == 960 && top.Wide && top.Height == 853 && top.ScaleY > 2.13F, "alvo de cima alargado");
  const auto bottom = PlanPicaTargetExtent(320, 240, 2.0F, 1.0666F, 480, 400);
  Require(bottom.Width == 640 && bottom.Height == 480 && !bottom.Wide, "outros alvos não alargam");
  Require(!PlanPicaTargetExtent(480, 400, 3.0F, 1.0F, 480, 400).Wide, "widescreen desligado");
  // MM3D: o alvo da cena tem a largura 480 arredondada para potência de 2
  // (512x400, deko3d.txt do console); sem alargar, a UI 16:9 do dekui é cortada.
  const auto padded = PlanPicaTargetExtent(512, 400, 3.0F, 1.0666F, 480, 400);
  Require(padded.Wide && padded.Width == 1536 && padded.Height == 1280, "alvo de cima com largura 512 alargado");
  Require(!PlanPicaTargetExtent(512, 256, 3.0F, 1.0666F, 480, 400).Wide &&
              !PlanPicaTargetExtent(256, 400, 3.0F, 1.0666F, 480, 400).Wide,
          "só a largura 480 ou 512 com altura 400");
  // A resolução dinâmica vale para o mesmo alvo que alarga: no MM3D (512x400)
  // ela ficava ligada sem nenhum alvo elegível (drs_scale_avg=0 no perf.txt).
  Require(IsPicaTopScreenTarget(480, 400, 480, 400) && IsPicaTopScreenTarget(512, 400, 480, 400),
          "alvo da cena de cima: 480 (OoT3D) e 512 (MM3D)");
  Require(!IsPicaTopScreenTarget(512, 256, 480, 400) && !IsPicaTopScreenTarget(240, 400, 480, 400),
          "outros alvos não são a cena de cima");
  Require(ScaledEdge(7, 1.5F) == 11 && ScaledExtent(0, 2.0F) == 0 && ScaledExtent(1, 0.1F) == 1,
          "edges same as PicaGlScale's");
  const PicaRect viewport = PlanPicaViewport(10.7F, 0.0F, 240.9F, 400.0F, 2.0F, 2.0F);
  Require(viewport == PicaRect{20, 0, 480, 800}, "viewport truncates and scales both edges");
  Require(PlanPicaScissor(3, 5, 6, 14, 6, 2.0F, 2.0F, 960, 800) == PicaRect{10, 12, 20, 2}, "inclusive scissor");
  Require(PlanPicaScissor(0, 5, 6, 14, 6, 2.0F, 2.0F, 960, 800) == PicaRect{0, 0, 960, 800}, "no scissor = target");
  Require(PlanPicaScissor(3, 9, 0, 3, 0, 1.0F, 1.0F, 64, 64).Width == 0, "inverted scissor empty");
  Require(PlanPicaViewport(10.7F, 0.0F, 240.9F, 400.0F, 1.5F, 3.0F) == PicaRect{15, 0, 360, 1200},
          "viewport: X and Y scaled apart");
  Require(PlanPicaScissor(3, 5, 6, 14, 6, 1.5F, 3.0F, 720, 1200) == PicaRect{8, 18, 15, 3},
          "scissor: X and Y scaled apart, edges rounded");
  Require(ClipPicaRect({-4, 10, 20, 100}, 64, 64) == PicaRect{0, 10, 16, 54}, "clip to the target");
  Require(ClipPicaRect({70, 0, 5, 5}, 64, 64) == PicaRect{}, "outside the target = empty");
  PicaTargetKey a{1, 0x18000000, 0x18100000, 240, 400, 0, 3};
  PicaTargetKey b = a;
  Require(a == b && PicaTargetKeyHash{}(a) == PicaTargetKeyHash{}(b), "chave igual");
  b.DepthFormat = 2;
  Require(!(a == b), "formato de depth diferencia");
}

void TestFills() {
  using namespace Fast::Deko3d;
  Fast::Renderer3ds::PicaMemoryFillView fill;
  fill.RenderTargetNamespace = 1;
  fill.StartPhysicalAddress = 0x1000;
  fill.EndPhysicalAddress = 0x1000 + 240 * 400 * 4;
  fill.Value = 0x11223344;
  fill.Control = 1U | (1U << 9U); // 32 bits
  const PicaTargetKey key{1, 0x1000, 0, 240, 400, 0, 0};
  const auto coverage = PicaFillCovers(fill, key);
  Require(coverage.Color && !coverage.Depth, "fill cobre a cor; sem depth (endereço 0)");
  const auto color = DecodePicaClearColor(fill, 0);
  Require(color[0] == 0x11 / 255.0F && color[3] == 0x44 / 255.0F, "RGBA8 do fill (byte 3 = R)");
  PicaTargetKey shortKey = key;
  shortKey.Height = 401;
  Require(!PicaFillCovers(fill, shortKey).Color, "fill menor que o alvo não limpa");
  Fast::Renderer3ds::PicaMemoryFillView depth;
  depth.Value = 0x00FFFFFF;
  depth.Control = 1U | (1U << 9U);
  const auto [d, s] = DecodePicaClearDepthStencil(depth, 3);
  Require(d == 1.0F && s == 0, "D24S8 1.0 / stencil 0");
}

void TestTransferAndScanout() {
  using namespace Fast::Deko3d;
  Fast::Renderer3ds::PicaDisplayTransferView transfer;
  transfer.InputPhysicalAddress = 0x1000;
  transfer.OutputPhysicalAddress = 0x2000;
  transfer.InputWidth = 240;
  transfer.InputHeight = 400;
  transfer.OutputWidth = 240;
  transfer.OutputHeight = 400;
  transfer.Flags = 0;
  const auto at1 = PlanPicaTargetExtent(240, 400, 1.0F, 1.0F, 480, 400);
  const auto at2 = PlanPicaTargetExtent(240, 400, 2.0F, 1.0F, 480, 400);
  const auto at3 = PlanPicaTargetExtent(240, 400, 3.0F, 1.0F, 480, 400);
  auto plan = PlanPicaTransfer(transfer, 240, 400, at2, at2);
  Require(plan.Valid && !plan.Linear && plan.SourceWidth == 480 && plan.ContentHeight == 800, "1:1 copy");
  transfer.Flags = 1U << 24U; // 2:1 horizontal
  transfer.OutputWidth = 120;
  plan = PlanPicaTransfer(transfer, 240, 400, at2, at2);
  Require(plan.Valid && plan.Linear && plan.OutputWidth == 120 && plan.SourceWidth == 480 && plan.AllocWidth == 240,
          "2:1 linear lê o dobro");
  transfer.Flags = 8U;
  Require(!PlanPicaTransfer(transfer, 240, 400, at2, at2).Valid, "unsupported mode rejects");
  transfer.Flags = 0;
  transfer.InputWidth = 300;
  Require(!PlanPicaTransfer(transfer, 240, 400, at2, at2).Valid, "larger than the source rejects");
  // Flip: non-linear input without dont-swizzle and without bit 0 = flipped (GL).
  transfer.InputWidth = 240;
  transfer.OutputWidth = 240;
  Require(PlanPicaTransfer(transfer, 240, 400, at1, at1).Flip, "default flip as in GL");
  transfer.Flags = 1U;
  Require(!PlanPicaTransfer(transfer, 240, 400, at1, at1).Flip, "bit 0 undoes the flip");
  // Dynamic resolution (p6m): target allocated at 3x drawn at 2x — the display
  // image stays at the allocation size and the content is the 2x corner.
  transfer.Flags = 0;
  const auto at3drawn2 = PlanPicaDynamicExtent(240, 400, 2.0F, at3);
  Require(at3drawn2.Width == 480 && at3drawn2.Height == 800 && at3drawn2.Scale == 2.0F &&
              PlanPicaDynamicExtent(240, 400, 3.0F, at3).Width == 720,
          "DRS: the drawn corner at 2x, the allocation at its own scale");
  plan = PlanPicaTransfer(transfer, 240, 400, at3drawn2, at3);
  Require(plan.Valid && plan.AllocWidth == 720 && plan.AllocHeight == 1200 && plan.ContentWidth == 480 &&
              plan.ContentHeight == 800 && plan.SourceWidth == 480 && plan.SourceHeight == 800,
          "DRS: content smaller than the allocation");
  plan = PlanPicaTransfer(transfer, 240, 400, at3, at3);
  Require(plan.AllocWidth == plan.ContentWidth && plan.AllocHeight == plan.ContentHeight, "no DRS: content = allocation");
  // 400x240 top screen presented at 1280x720: 5:3 with bars.
  const auto placement = PlanPicaScanout(240, 400, 800, 2.0F, 1280, 720);
  Require(placement.Viewport == PicaRect{40, 0, 1200, 720} && !placement.CoversWindow, "5:3 centralizado");
  // Alargada (16:9): cobre a janela sem barra de 1 pixel.
  const auto wide = PlanPicaScanout(240, 400, 853, 2.0F, 1280, 720);
  Require(wide.CoversWindow && wide.Viewport.Width == 1280, "16:9 covers the window");
}

// config/deko3d_line_samples: the top screen at one sample per presented
// line (default) or the game's two (test.7), at every dynamic-resolution
// level of the Switch (3 down to the 2.25 floor and below), widened or not.
// MM3D (08/12): a cena de cima é um alvo de 512x400 (480 arredondado para potência de 2) e a transferência
// do jogo leva 512x400 -> 240x400 com o filtro 2:1 em X (flags 01001004). Sem uma amostra por linha o alvo
// tinha 1536x1280 a 3x, o dobro dos pixels do OoT3D (720x1280).
void TestTopScreenLineSamplesMm3d() {
  using namespace Fast::Deko3d;
  using Lines = TopScreenLineSamples;
  Require(PicaTargetSamplingX(512, 400, 3.0F, Lines::One) == 0.5F, "MM3D: alvo de 512 colunas a uma amostra por linha");
  Require(PicaTargetSamplingX(512, 400, 3.0F, Lines::Two) == 1.0F, "MM3D: config 2 mantém as duas amostras");
  Require(PicaTargetSamplingX(512, 256, 3.0F, Lines::One) == 1.0F, "512 de outra altura não é a cena de cima");
  const float factor = 1280.0F / 1200.0F;
  const auto alloc = PlanPicaTargetExtent(512, 400, 3.0F, factor, kTopScreenPhysicalWidth, kTopScreenPhysicalHeight,
                                          PicaTargetSamplingX(512, 400, 3.0F, Lines::One));
  Require(alloc.Width == 768U && alloc.Height == 1280U && alloc.Wide, "MM3D a 3x: 768x1280 em vez de 1536x1280");
  Fast::Renderer3ds::PicaDisplayTransferView transfer;
  transfer.InputPhysicalAddress = 0x1000;
  transfer.OutputPhysicalAddress = 0x2000;
  transfer.InputWidth = 512;
  transfer.InputHeight = 400;
  transfer.OutputWidth = 240;
  transfer.OutputHeight = 400;
  transfer.Flags = 0x01001004U;
  const auto plan = PlanPicaTransfer(transfer, 512, 400, alloc, alloc);
  Require(plan.Valid && !plan.Linear && plan.SourceWidth == 720U && plan.ContentWidth == 720U &&
              plan.AllocWidth == 720U,
          "MM3D: o filtro 2:1 vira cópia 1:1 das 480 colunas do jogo");
}

void TestTopScreenLineSamples() {
  using namespace Fast::Deko3d;
  using Lines = TopScreenLineSamples;
  Require(ParseTopScreenLineSamples("2") == Lines::Two && ParseTopScreenLineSamples(" 2\r\n") == Lines::Two,
          "\"2\" keeps the game's two samples");
  Require(ParseTopScreenLineSamples("") == Lines::One && ParseTopScreenLineSamples("1") == Lines::One &&
              ParseTopScreenLineSamples("x2") == Lines::One,
          "absent, 1 or anything else: one sample");
  const auto presented = PresentedTopScreenExtent(3.0F);
  Require(presented.Width == 1200 && presented.Height == 720, "3x presents 1200x720 before widescreen");
  // The Vulkan policy (render_resolution_policy.h) decides: one sample once
  // the allocation presents the game's 480 samples (scale >= 2).
  Require(PicaTargetSamplingX(480, 400, 3.0F, Lines::One) == 0.5F &&
              PicaTargetSamplingX(480, 400, 2.0F, Lines::One) == 0.5F &&
              PicaTargetSamplingX(480, 400, 3.0F, Lines::One) ==
                  Fast::Oot3d::NativeTopScreenStorageSamplingX({480, 400}, {1280, 720}),
          "top screen from 2x: one sample per line, as Vulkan in handheld");
  Require(PicaTargetSamplingX(480, 400, 1.75F, Lines::One) == 1.0F, "below 480 presented lines: the game's sampling");
  Require(PicaTargetSamplingX(480, 400, 3.0F, Lines::Two) == 1.0F, "config 2 keeps the game's sampling");
  Require(PicaTargetSamplingX(320, 240, 3.0F, Lines::One) == 1.0F && PicaTargetSamplingX(240, 400, 3.0F, Lines::One) == 1.0F,
          "the bottom screen and other targets keep their sampling");

  // The game's top-screen transfer: 480x400 -> 240x400, 2:1 along X.
  Fast::Renderer3ds::PicaDisplayTransferView transfer;
  transfer.InputPhysicalAddress = 0x1000;
  transfer.OutputPhysicalAddress = 0x2000;
  transfer.InputWidth = 480;
  transfer.InputHeight = 400;
  transfer.OutputWidth = 240;
  transfer.OutputHeight = 400;
  transfer.Flags = 0x01001000U;
  for (const float factor : {1.0F, 1280.0F / 1200.0F}) {
    const auto alloc = [&](Lines lines) {
      return PlanPicaTargetExtent(480, 400, 3.0F, factor, 480, 400, PicaTargetSamplingX(480, 400, 3.0F, lines));
    };
    const auto oneAlloc = alloc(Lines::One);
    const auto twoAlloc = alloc(Lines::Two);
    Require(twoAlloc.Width == 1440 && oneAlloc.Width == 720 && oneAlloc.Height == twoAlloc.Height &&
                oneAlloc.Height == (factor > 1.0F ? 1280U : 1200U),
            "3x: 720 lines, not 1440 samples; the presented width unchanged");
    const auto onePlan = PlanPicaTransfer(transfer, 480, 400, oneAlloc, oneAlloc);
    Require(onePlan.Valid && !onePlan.Linear && onePlan.SourceWidth == 720 && onePlan.ContentWidth == 720 &&
                onePlan.AllocWidth == 720 && onePlan.SourceHeight == onePlan.ContentHeight,
            "one sample: the 2:1 filter becomes a 1:1 copy of the whole target");
    const uint64_t onePixelsAt3 = uint64_t{oneAlloc.Width} * oneAlloc.Height;
    for (const float scale : {3.0F, 2.75F, 2.5F, 2.25F, 2.0F, 1.5F}) {
      const auto one = PlanPicaDynamicExtent(480, 400, scale, oneAlloc);
      const auto two = PlanPicaDynamicExtent(480, 400, scale, twoAlloc);
      Require(one.Width * 2U == two.Width && one.Height == two.Height && one.SamplingX == 0.5F &&
                  one.ScaleX == scale * 0.5F && one.Scale == scale,
              "every DRS level: the same presented lines from half the samples");
      Require(one.Width == ScaledExtent(240, scale) && one.Height <= oneAlloc.Height && one.Width <= oneAlloc.Width,
              "one sample per presented line, inside the allocation");
      // The controller's pixel model: the area follows (s / max)^2.
      const double area = static_cast<double>(uint64_t{one.Width} * one.Height) / static_cast<double>(onePixelsAt3);
      Require(std::abs(area - (scale / 3.0) * (scale / 3.0)) < 0.005, "DRS pixel area ~ scale squared");
      const auto onePlanAt = PlanPicaTransfer(transfer, 480, 400, one, oneAlloc);
      const auto twoPlanAt = PlanPicaTransfer(transfer, 480, 400, two, twoAlloc);
      Require(onePlanAt.Valid && twoPlanAt.Valid && !onePlanAt.Linear && twoPlanAt.Linear,
              "copy (one) against the averaging blit (two)");
      Require(onePlanAt.ContentWidth == twoPlanAt.ContentWidth && onePlanAt.ContentHeight == twoPlanAt.ContentHeight &&
                  onePlanAt.AllocWidth == twoPlanAt.AllocWidth && onePlanAt.AllocHeight == twoPlanAt.AllocHeight,
              "the display image and its content are the same with both policies");
      Require(onePlanAt.SourceWidth == onePlanAt.ContentWidth && onePlanAt.SourceHeight == onePlanAt.ContentHeight &&
                  onePlanAt.SourceWidth == one.Width && onePlanAt.SourceHeight <= one.Height &&
                  twoPlanAt.SourceWidth == two.Width,
              "1:1 copy of the drawn corner, never past it");
      Require((onePlanAt.ContentWidth < onePlanAt.AllocWidth) == (scale < 3.0F),
              "below the top scale the edge bands still apply");
      const auto scanout = PlanPicaScanout(onePlanAt.OutputWidth, onePlanAt.OutputHeight, onePlanAt.AllocHeight,
                                           oneAlloc.Scale, 1280, 720);
      Require(scanout.CoversWindow == (factor > 1.0F), "the scanout is unchanged (16:9 covers the window)");
      // A full-target draw lands on the drawn corner (non-widened path; the
      // widened one shares its X edges).
      if (factor == 1.0F) {
        Require(PlanPicaViewport(0.0F, 0.0F, 480.0F, 400.0F, one.ScaleX, one.Scale) ==
                    PicaRect{0, 0, static_cast<int32_t>(one.Width), static_cast<int32_t>(one.Height)},
                "a full-screen viewport covers the drawn extent");
        const PicaRect left = PlanPicaViewport(0.0F, 0.0F, 241.0F, 400.0F, one.ScaleX, one.Scale);
        const PicaRect right = PlanPicaViewport(241.0F, 0.0F, 239.0F, 400.0F, one.ScaleX, one.Scale);
        Require(left.X + left.Width == right.X && right.X + right.Width == static_cast<int32_t>(one.Width),
                "neighbouring viewports tile at half the scale");
      }
    }
  }
  // A top-screen transfer without the filter (a 1:1 crop) keeps the source's
  // density; both axes filtered still averages Y.
  const auto oneAlloc = PlanPicaTargetExtent(480, 400, 3.0F, 1.0F, 480, 400, 0.5F);
  transfer.OutputWidth = 480;
  transfer.Flags = 0x00001000U;
  auto plan = PlanPicaTransfer(transfer, 480, 400, oneAlloc, oneAlloc);
  Require(plan.Valid && !plan.Linear && plan.SourceWidth == 720 && plan.ContentWidth == 720 && plan.AllocWidth == 720,
          "unfiltered transfer: content at the source's density");
  transfer.OutputWidth = 240;
  transfer.OutputHeight = 200;
  transfer.Flags = 0x02001000U;
  plan = PlanPicaTransfer(transfer, 480, 400, oneAlloc, oneAlloc);
  Require(plan.Valid && plan.Linear && plan.SourceWidth == 720 && plan.ContentWidth == 720 &&
              plan.SourceHeight == 1200 && plan.ContentHeight == 600,
          "2:1 on both axes: X copied, Y still averaged");
}

void TestLogSchedule() {
  // Linhas que mostram se o p5 chegou ao console (24/10: o log não dizia de
  // qual NRO vinha nem se o PICA chegava ao backend antes do quadro 1800).
  // 25/10: a etiqueta mudou para p5c sem atualizar este teste. Só a forma é
  // conferida (pN...), não o valor de cada build.
  const std::string_view tag(Fast::kDeko3dBuildTag);
  Require(tag.size() >= 2U && tag[0] == 'p' && tag[1] >= '0' && tag[1] <= '9', "etiqueta do build no topo do log");
  Require(Fast::Deko3dFrameLogDue(1) && Fast::Deko3dFrameLogDue(60) && Fast::Deko3dFrameLogDue(300) &&
              Fast::Deko3dFrameLogDue(1800) && Fast::Deko3dFrameLogDue(7200) && !Fast::Deko3dFrameLogDue(61) &&
              !Fast::Deko3dFrameLogDue(0),
          "quadros com log");
  Require(Fast::Deko3dPicaLogDue(300) && Fast::Deko3dPicaLogDue(1800) && Fast::Deko3dPicaLogDue(3600) &&
              !Fast::Deko3dPicaLogDue(60) && !Fast::Deko3dPicaLogDue(0),
          "contadores PICA cedo (300) e a cada 1800");
}

void TestUiPlan() {
  using namespace Fast::Deko3d;
  // Pacote 6: a UI e o ImGui na janela (origem em cima, NDC y = -1 no topo).
  // glViewport da janela GL (origem embaixo) vira retângulo com origem em cima.
  Require(GlRectToUpperLeft(160, 0, 960, 720, 1280, 720, false) == UiRect{160, 0, 960, 720}, "viewport cheio");
  Require(GlRectToUpperLeft(0, 600, 100, 120, 1280, 720, false) == UiRect{0, 0, 100, 120},
          "retângulo do alto (GL y=600) vai para a linha 0");
  Require(GlRectToUpperLeft(0, 600, 100, 120, 1280, 720, true) == UiRect{0, 600, 100, 120},
          "framebuffer invertido mantém y");
  Require(GlRectToUpperLeft(-50, -10, 100, 40, 1280, 720, false) == UiRect{0, 690, 50, 30},
          "recorta nas bordas");
  Require(UiClipYScale(false) == -1.0F && UiClipYScale(true) == 1.0F, "y da UI negado na janela");
  // Layouts dos dois programas da UI (oot3d_legacy_ui_adapters.cpp).
  Require(ClassifyUiVertices(2U * 3U * 8U, 2U) == UiVertexLayout::Solid, "sólido: xyzw + rgba");
  Require(ClassifyUiVertices(2U * 3U * 10U, 2U) == UiVertexLayout::Textured, "texturizado: xyzw + uv + rgba");
  Require(ClassifyUiVertices(2U * 3U * 9U, 2U) == UiVertexLayout::Unsupported, "outro layout é recusado");
  Require(ClassifyUiVertices(0U, 0U) == UiVertexLayout::Unsupported, "lista vazia é recusada");
  Require(ClassifyUiVertices(25U, 1U) == UiVertexLayout::Unsupported, "tamanho quebrado é recusado");
  // ImGui: pixels (origem em cima) para o clip GL; com UiClipYScale(false) o topo vira -1.
  const auto topLeft = ImGuiVertexToUi(0.0F, 0.0F, 0.25F, 0.5F, 0xFF3366FFU, 0.0F, 0.0F, 1280.0F, 720.0F);
  Require(topLeft[0] == -1.0F && topLeft[1] == 1.0F && topLeft[3] == 1.0F, "canto de cima à esquerda");
  Require(topLeft[1] * UiClipYScale(false) == -1.0F, "topo da tela = NDC -1 no deko3d");
  Require(topLeft[4] == 0.25F && topLeft[5] == 0.5F, "uv");
  Require(topLeft[6] == 1.0F && topLeft[7] == 0x66 / 255.0F && topLeft[8] == 0x33 / 255.0F && topLeft[9] == 1.0F,
          "IM_COL32 é ABGR: vermelho no byte baixo");
  const auto bottomRight = ImGuiVertexToUi(1280.0F, 720.0F, 0.0F, 0.0F, 0U, 0.0F, 0.0F, 1280.0F, 720.0F);
  Require(bottomRight[0] == 1.0F && bottomRight[1] == -1.0F, "canto de baixo à direita");
  Require(ImGuiClipToScissor(10.0F, 20.0F, 110.0F, 70.0F, 0.0F, 0.0F, 1280U, 720U) == UiRect{10, 20, 100, 50},
          "clip do ImGui vira scissor direto");
  Require(ImGuiClipToScissor(-5.0F, 700.0F, 2000.0F, 900.0F, 0.0F, 0.0F, 1280U, 720U) == UiRect{0, 700, 1280, 20},
          "clip recortado na janela");
  Require(ImGuiClipToScissor(50.0F, 50.0F, 40.0F, 60.0F, 0.0F, 0.0F, 1280U, 720U).Width == 0U, "clip vazio");
  // Samplers: o contrato da UI (linear + clamp) que o p5c não aceitava.
  Fast::Renderer3ds::NativeSamplerState ui;
  ui.MinFilter = Fast::Renderer3ds::NativeTextureFilter::Linear;
  ui.MagFilter = Fast::Renderer3ds::NativeTextureFilter::Linear;
  ui.WrapS = Fast::Renderer3ds::NativeTextureWrap::ClampToEdge;
  ui.WrapT = Fast::Renderer3ds::NativeTextureWrap::ClampToEdge;
  const PicaSamplerKey key = UiSamplerKey(ui);
  Require(key.MinLinear && key.MagLinear && key.WrapS == PicaWrap::ClampToEdge &&
              key.WrapT == PicaWrap::ClampToEdge && key.Mip == PicaMipFilter::None,
          "sampler da UI: linear, clamp, sem mips");
  ui.WrapS = Fast::Renderer3ds::NativeTextureWrap::MirroredRepeat;
  Require(UiSamplerKey(ui).WrapS == PicaWrap::MirroredRepeat, "espelhado");
  const PicaSamplerKey legacy = UiLegacySamplerKey(false, 2U, 1U);
  Require(!legacy.MinLinear && legacy.WrapS == PicaWrap::ClampToEdge && legacy.WrapT == PicaWrap::MirroredRepeat,
          "cms/cmt do N64: 2 clamp, 1 espelho");
  Require(UiLegacySamplerKey(true, 0U, 0U).WrapS == PicaWrap::Repeat, "0 = repete");
  // p6 no console: NDC -1 caía na última linha (UI de cabeça para baixo, cena girada 180°).
  // p6b (altura negativa) deu tela preta: o flip é o swizzle NegativeY.
  Require(ClipYSwizzleNegates(true) && !ClipYSwizzleNegates(false), "swizzle NegativeY só com deko3d_flip_y");
}

// ---- superfícies que a GPU escreveu amostradas como textura (Tael/MM3D) ----
// Upstream 1757f77c: a abertura do MM3D reduz a cena (DisplayTransfer 2x2,
// flags 02000020) para memória de textura e faz um bloom em ping-pong entre
// alvos pequenos. Números do censo deko3d (~/oot3d-work/bench/mm3d-fix2):
// 18237fc0 512x400 -> 18381180 256x200, lida como 256x256 RGBA8; 183c1200
// 64x128 -> 183c9280 32x64; alvos 183c9280/183d3c00 32x64 lendo um ao outro.
void TestFeedbackTextures() {
  using namespace Fast::Deko3d;
  Require(PicaTransferWritesTexture(0x02000020U), "02000020 (tiled->tiled 2x2) escreve textura");
  Require(PicaTransferWritesTexture(0x00000020U), "tiled->tiled 1:1 escreve textura");
  Require(!PicaTransferWritesTexture(0x01001004U), "apresentação (saída linear) não é textura");
  Require(!PicaTransferWritesTexture(0x00001004U), "tiled->linear não é textura");
  Require(!PicaTransferWritesTexture(0x02000021U), "invertida não é textura");
  Require(!PicaTransferWritesTexture(0x00000022U), "entrada linear não é textura");
  Require(!PicaTransferWritesTexture(0x00000028U), "TextureCopy crua não é este caminho");
  Require(!PicaTransferWritesTexture(0x00010020U), "block 32 não é textura");
  Require(!PicaTransferWritesTexture(0x03000020U), "escala 3 é inválida");

  Fast::Renderer3ds::PicaTextureView texture;
  texture.Width = 32;
  texture.Height = 64;
  texture.NativeFormat = 0; // RGBA8
  texture.PhysicalAddress = 0x183c9280U;
  PicaFeedbackProducer target;
  target.Present = true;
  target.NativeWidth = 32;
  target.NativeHeight = 64;
  target.AllocWidth = target.ContentWidth = 64; // escala 2
  target.AllocHeight = target.ContentHeight = 128;
  target.WriteSerial = 10;
  PicaFeedbackProducer display = target;
  display.TextureLayout = PicaTransferWritesTexture(0x02000020U);
  display.WriteSerial = 5;
  const PicaFeedbackProducer none;

  // Desligado (OoT3D): o de hoje, preto transparente onde a GPU escreveu.
  auto plan = PlanPicaFeedbackTexture(texture, target, display, false, true);
  Require(plan.Source == PicaFeedbackSource::Clear, "desligado: alvo amostrado lê preto como antes");
  Require(PlanPicaFeedbackTexture(texture, none, none, true, true).Source == PicaFeedbackSource::Guest,
          "sem produtor: memória do guest");
  Require(PlanPicaFeedbackTexture(texture, none, none, false, true).Source == PicaFeedbackSource::Guest,
          "sem produtor e desligado: memória do guest");

  // Ping-pong: o desenho no alvo (série 10) é mais novo que a cópia (5).
  plan = PlanPicaFeedbackTexture(texture, target, display, true, true);
  Require(plan.Source == PicaFeedbackSource::Target && plan.WriteSerial == 10, "alvo mais novo que a cópia vence");
  Require(plan.ImageWidth == 64 && plan.ImageHeight == 128 && plan.SourceWidth == 64 && plan.SourceHeight == 128 &&
              plan.DestWidth == 64 && plan.DestHeight == 128 && plan.CoversImage && !plan.Linear,
          "alvo 32x64 a 2x vira imagem 64x128 inteira, sem filtro");
  Require(plan.FlipY, "linha 0 do alvo é o fundo do quadro; a da textura, o começo da memória");
  Require(!PlanPicaFeedbackTexture(texture, target, display, true, false).FlipY,
          "config/deko3d_flip_y 0: o alvo já fica na ordem da memória");
  display.WriteSerial = 12;
  plan = PlanPicaFeedbackTexture(texture, target, display, true, true);
  Require(plan.Source == PicaFeedbackSource::Display && plan.WriteSerial == 12, "cópia mais nova que o desenho vence");
  display.WriteSerial = 5;

  // Saída da redução 2x2 lida por uma textura maior (256x256 sobre 256x200),
  // com a cena em resolução dinâmica (conteúdo 1,5x numa alocação de 2x).
  Fast::Renderer3ds::PicaTextureView big;
  big.Width = 256;
  big.Height = 256;
  big.NativeFormat = 0;
  PicaFeedbackProducer reduced;
  reduced.Present = true;
  reduced.TextureLayout = PicaTransferWritesTexture(0x02000020U);
  reduced.NativeWidth = 256;
  reduced.NativeHeight = 200;
  reduced.AllocWidth = 512;
  reduced.AllocHeight = 400;
  reduced.ContentWidth = 384;
  reduced.ContentHeight = 300;
  reduced.WriteSerial = 3;
  plan = PlanPicaFeedbackTexture(big, none, reduced, true, true);
  Require(plan.Source == PicaFeedbackSource::Display, "redução 2x2 em memória de textura é produtor");
  Require(plan.ImageWidth == 512 && plan.ImageHeight == 512 && plan.DestWidth == 512 && plan.DestHeight == 400 &&
              plan.SourceWidth == 384 && plan.SourceHeight == 300 && plan.Linear && !plan.CoversImage,
          "textura maior: a cópia cobre as primeiras 200 linhas da memória, com filtro (DRS)");

  // Casos que continuam no preto de hoje.
  const auto clear = [&](const Fast::Renderer3ds::PicaTextureView& view, const PicaFeedbackProducer& t,
                         const PicaFeedbackProducer& d, const char* message) {
    Require(PlanPicaFeedbackTexture(view, t, d, true, true).Source == PicaFeedbackSource::Clear, message);
  };
  PicaFeedbackProducer linear = reduced;
  linear.TextureLayout = PicaTransferWritesTexture(0x01001004U);
  clear(big, none, linear, "saída linear lida como textura: preto");
  Fast::Renderer3ds::PicaTextureView ia8 = texture;
  ia8.NativeFormat = 5; // asset IA8 carregado na memória do alvo do bloom (upstream)
  clear(ia8, target, display, "outro formato no endereço do alvo: preto");
  PicaFeedbackProducer rgb5a1 = target;
  rgb5a1.ColorFormat = 2;
  clear(texture, rgb5a1, none, "alvo fora de RGBA8: preto");
  Fast::Renderer3ds::PicaTextureView mipped = texture;
  mipped.MaxMipLevel = 2;
  clear(mipped, target, none, "textura com mips: preto");
  Fast::Renderer3ds::PicaTextureView cube = texture;
  cube.NativeType = 1;
  clear(cube, target, none, "textura que não é 2D: preto");
  Fast::Renderer3ds::PicaTextureView narrow = texture;
  narrow.Width = 16;
  clear(narrow, target, none, "largura diferente (outra linha de tiles): preto");
  Fast::Renderer3ds::PicaTextureView shorter = texture;
  shorter.Height = 32;
  clear(shorter, target, none, "textura menor que o alvo: preto");
  PicaFeedbackProducer partial = target;
  partial.NativeHeight = 60;
  Fast::Renderer3ds::PicaTextureView tall = texture;
  clear(tall, partial, none, "linha de tiles incompleta: preto");
  PicaFeedbackProducer fresh = target;
  fresh.WriteSerial = 0;
  clear(texture, fresh, none, "alvo que nenhum desenho escreveu: preto");

  // Perfil de título: o OoT3D não muda; MM3D e genéricos ligam.
  Require(!Oot3dNativeGame::Oot3dTitleProfile().GpuFeedbackTextures, "OoT3D: textura do alvo continua preta");
  Require(Oot3dNativeGame::GenericTitleProfile(std::nullopt).GpuFeedbackTextures, "genérico: liga");
  Require(Oot3dNativeGame::Mm3dTitleProfile(Oot3dNativeGame::kMm3dEurTitleId).GpuFeedbackTextures, "MM3D: liga");
}
// ---- fim: superfícies que a GPU escreveu ----
// ---- Quadro fixo da interface do MM3D (upstream d37c62fb, lado do renderer no deko3d) ----
void TestUiFrame() {
  using namespace Fast::Deko3d;
  using Fast::Oot3d::GlWidescreenDrawPlacement;
  using Fast::Oot3d::GlWidescreenPresentedAxisInput;
  using Fast::Oot3d::ResolveGlWidescreenPresentedAxis;
  constexpr float kExt = kMm3dUiFrameExtensionY;
  Require(kExt > 1.0666F && kExt < 1.0667F, "quadro da UI: 16:9 sobre 400:240 = 16/15");
  // Host e OoT3D (sem TRIAEVUM_SWITCH_PRODUCT_MM3D): sem quadro.
  Require(ProductPicaUiFrameExtensionY() == 1.0F, "fora do produto MM3D o quadro é a própria tela");

  GlWidescreenDrawPlacement canvas;
  canvas.Canvas = true;
  // Alvo de cima do MM3D (512x400) alargado para 1280x720, em três escalas.
  for (const float scale : {1.5F, 2.0F, 3.0F}) {
    const auto extent = PlanPicaTargetExtent(512U, 400U, scale, Fast::Oot3d::GlWidescreenFactor(1280U, 720U),
                                             kTopScreenPhysicalWidth, kTopScreenPhysicalHeight);
    Require(extent.Wide, "alvo do MM3D alargado");
    const auto targetHeight = static_cast<int32_t>(extent.Height);
    GlWidescreenPresentedAxisInput input;
    input.ViewportY = 0.0F;
    input.ViewportHeight = 400.0F;
    input.FramebufferHeight = 400U;
    input.TargetHeight = extent.Height;
    input.ResolutionScale = scale;
    input.TargetScaleY = extent.ScaleY;
    const auto native = ResolveGlWidescreenPresentedAxis(canvas, input);
    const auto framed = ResolvePicaUiFramePresentedAxis(canvas, input, kExt);
    // O quadro 16:9 cobre o alvo inteiro (no máximo 1 px de sobra de cada lado).
    Require(framed.Axis.ViewportBegin <= 0 && framed.Axis.ViewportBegin >= -1 &&
                framed.Axis.ViewportEnd >= targetHeight && framed.Axis.ViewportEnd <= targetHeight + 1,
            "o viewport da UI no quadro cobre o alvo alargado");
    // A tela nativa dentro dele cai nos mesmos pixels do quadro nativo de hoje:
    // mesmo centro e largura do quadro vezes o clip Y = largura do quadro nativo.
    Require(framed.Axis.ViewportBegin + framed.Axis.ViewportEnd == native.ViewportBegin + native.ViewportEnd,
            "o quadro tem o centro do quadro nativo");
    const float frameWidth = static_cast<float>(framed.Axis.ViewportEnd - framed.Axis.ViewportBegin);
    const float nativeWidth = static_cast<float>(native.ViewportEnd - native.ViewportBegin);
    Require(framed.ClipScaleY < 1.0F && std::abs(frameWidth * framed.ClipScaleY - nativeWidth) < 1.0e-3F,
            "o clip Y encolhe o conteúdo de volta para a tela nativa");
    // Sem recorte do jogo, ou com um da tela inteira: o quadro, dentro do alvo.
    Require(framed.Axis.ScissorBegin == 0 && framed.Axis.ScissorEnd == targetHeight,
            "recorte da UI no quadro = o alvo (antes só o quadro nativo)");
    input.GuestScissor = true;
    input.ScissorY1 = 0U;
    input.ScissorY2 = 399U;
    const auto whole = ResolvePicaUiFramePresentedAxis(canvas, input, kExt);
    Require(whole.Axis.ScissorBegin == 0 && whole.Axis.ScissorEnd == targetHeight,
            "recorte do jogo da tela inteira = o quadro");
    // Recorte parcial: limita conteúdo, que fica nos pixels de hoje (PicaUiFrameContentCanvas).
    input.ScissorY1 = 100U;
    input.ScissorY2 = 299U;
    const auto partial = ResolvePicaUiFramePresentedAxis(canvas, input, kExt);
    const auto partialNative = ResolveGlWidescreenPresentedAxis(canvas, input);
    Require(partial.Axis.ScissorBegin == partialNative.ScissorBegin &&
                partial.Axis.ScissorEnd == partialNative.ScissorEnd &&
                partial.Axis.ViewportBegin == framed.Axis.ViewportBegin,
            "recorte parcial: os pixels nativos de hoje, viewport no quadro");
  }
  // Saída mais estreita que o quadro: o recorte nunca passa do alvo.
  {
    GlWidescreenPresentedAxisInput input;
    input.ViewportHeight = 400.0F;
    input.FramebufferHeight = 400U;
    input.TargetHeight = 800U;
    input.ResolutionScale = 2.0F;
    input.TargetScaleY = 2.0F;
    const auto framed = ResolvePicaUiFramePresentedAxis(canvas, input, kExt);
    Require(framed.Axis.ScissorBegin == 0 && framed.Axis.ScissorEnd == 800, "recorte preso ao alvo");
  }
  // Fator 1 (OoT3D) em qualquer colocação, e o que não fica no quadro (cena
  // esticada, fade de tela cheia, perspectiva compensada) com o fator do MM3D:
  // o eixo de sempre e o clip intacto.
  GlWidescreenDrawPlacement stretched;
  GlWidescreenDrawPlacement fill;
  fill.FillTarget = true;
  fill.FillHorizontalExtent = 0.9375F;
  GlWidescreenDrawPlacement compensate = canvas;
  compensate.CompensateWidening = true;
  GlWidescreenPresentedAxisInput input;
  input.ViewportHeight = 400.0F;
  input.FramebufferHeight = 400U;
  input.TargetHeight = 853U;
  input.ResolutionScale = 2.0F;
  input.TargetScaleY = 853.0F / 400.0F;
  const std::array<GlWidescreenDrawPlacement, 4> placements{canvas, stretched, fill, compensate};
  for (size_t index = 0; index < placements.size(); ++index) {
    const auto& placement = placements[index];
    for (const float extension : {1.0F, kExt}) {
      if (index == 0U && extension > 1.0F) {
        continue; // a UI no quadro com o fator do MM3D: os casos de cima
      }
      const auto result = ResolvePicaUiFramePresentedAxis(placement, input, extension);
      Require(result.Axis == ResolveGlWidescreenPresentedAxis(placement, input) && result.ClipScaleY == 1.0F,
              "sem quadro: o eixo e o clip de sempre");
    }
  }
  // Quais draws: UI no quadro com o viewport da tela de cima inteira (o
  // IsMm3dTopScreenCanvas do upstream: 240x400 ou 480x400 no canto).
  Require(PicaUiFrameExtensionForDraw(kExt, true, canvas, 0.0F, 0.0F, 480.0F, 400.0F) == kExt, "HUD 480x400");
  Require(PicaUiFrameExtensionForDraw(kExt, true, canvas, 0.0F, 0.0F, 240.0F, 400.0F) == kExt, "HUD 240x400");
  Require(PicaUiFrameExtensionForDraw(kExt, true, canvas, 0.0F, 40.0F, 480.0F, 320.0F) == 1.0F,
          "viewport parcial fica no quadro nativo");
  Require(PicaUiFrameExtensionForDraw(kExt, true, canvas, 2.0F, 0.0F, 480.0F, 400.0F) == 1.0F, "fora do canto");
  Require(PicaUiFrameExtensionForDraw(kExt, false, canvas, 0.0F, 0.0F, 480.0F, 400.0F) == 1.0F,
          "painel fora do domínio Ui fica como está");
  Require(PicaUiFrameExtensionForDraw(1.0F, true, canvas, 0.0F, 0.0F, 480.0F, 400.0F) == 1.0F, "OoT3D: fator 1");
  for (const auto& placement : {stretched, fill, compensate}) {
    Require(PicaUiFrameExtensionForDraw(kExt, true, placement, 0.0F, 0.0F, 480.0F, 400.0F) == 1.0F,
            "só a UI posta no quadro");
  }
  // O delta no bloco de vértice: offset 8, o padding std140 depois de flip_viewport.
  Require(Fast::Oot3d::kPicaPackedVertexClipScaleDeltaOffset == 8U, "clip_scale_delta no offset 8");
  std::vector<uint8_t> block(Fast::Oot3d::kPicaPackedVertexUniformSize, 0xABU);
  Require(WritePicaClipScaleDelta(block, 0.9375F), "delta gravado");
  float delta[2] = {1.0F, 1.0F};
  std::memcpy(delta, block.data() + 8, sizeof(delta));
  Require(delta[0] == 0.0F && delta[1] == 0.9375F - 1.0F, "delta = (0, clip Y - 1)");
  Require(block[7] == 0xABU && block[16] == 0xABU, "só os 8 bytes do delta mudam");
  std::vector<uint8_t> small(12U, 0U);
  Require(!WritePicaClipScaleDelta(small, 0.9375F), "bloco curto recusado");
  // O vertex shader do quadro: as duas linhas do gerador do upstream, só nele.
  const std::string canonical =
      "#version 450\n"
      "layout(set=0,binding=0,std140) uniform PicaVertexUniforms {\n"
      "    uint b;\n"
      "    int flip_viewport;\n"
      "    uvec4 i[4];\n"
      "    vec4 f[96];\n"
      "} uniforms;\n"
      "void main() {\n"
      "    vec4 pica_position = vec4(1.0);\n"
      "    if (uniforms.flip_viewport != 0) pica_position.y = -pica_position.y;\n"
      "    gl_Position = pica_position;\n"
      "}\n";
  const std::string expected =
      "#version 450\n"
      "layout(set=0,binding=0,std140) uniform PicaVertexUniforms {\n"
      "    uint b;\n"
      "    int flip_viewport;\n"
      "    vec2 clip_scale_delta;\n"
      "    uvec4 i[4];\n"
      "    vec4 f[96];\n"
      "} uniforms;\n"
      "void main() {\n"
      "    vec4 pica_position = vec4(1.0);\n"
      "    pica_position.xy *= vec2(1.0) + uniforms.clip_scale_delta;\n"
      "    if (uniforms.flip_viewport != 0) pica_position.y = -pica_position.y;\n"
      "    gl_Position = pica_position;\n"
      "}\n";
  std::string framedText;
  Require(AddPicaClipScaleDelta(canonical, framedText) && framedText == expected,
          "vertex do quadro = o texto do gerador do upstream");
  std::string again = "x";
  Require(!AddPicaClipScaleDelta(framedText, again) && again.empty(), "texto que já tem o delta é recusado");
  Require(!AddPicaClipScaleDelta("void main() {}\n", again) && again.empty(), "texto sem as âncoras é recusado");
  Require(ShaderTextKey(ShaderStage::Vertex, framedText) != ShaderTextKey(ShaderStage::Vertex, canonical),
          "o variante tem chave própria no pack (o vertex de sempre não muda)");
}

int main() {
  TestRendererConfigSelection();
  TestShaderPack();
  TestShaderPackTable();
  TestDkshScratch();
  TestCommandGuard();
  TestProgramPick();
  TestZcullDepthRuns();
  TestStageCacheResolvesOnce();
  TestSamplerAndTextureKeys();
  TestMipPlanAndSlots();
  TestTextureArena();
  TestVertexPlan();
  TestPipelineEnums();
  TestCullPlan();
  TestTargetsAndRects();
  TestFills();
  TestTransferAndScanout();
  TestTopScreenLineSamples();
  TestTopScreenLineSamplesMm3d();
  TestLogSchedule();
  TestUiPlan();
  TestFeedbackTextures();
  TestUiFrame();
  std::puts("oot3d_deko3d_backend_tests: ok");
  return 0;
}
