// config/list_walk_fast: o percurso rápido da lista PICA (tabela de despacho,
// comando consecutivo em lote, rajada de uniform float) tem de deixar o mesmo
// resultado do percurso palavra a palavra. Dois frontends recebem as mesmas
// listas sintéticas; depois de cada lista comparam-se o retorno e o erro, cada
// draw entregue ao sink (registradores, shaders, tabelas, hash das LUTs), as
// interrupções e o estado salvo inteiro (registradores, filas e tabelas).
// Pesquisa: docs/pesquisas/2026-11-26-mm3d-percurso-lista.md.

#include "oot3d_native_pica_frontend.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace {

using Oot3dNativeGame::Oot3dGspCommandPacket;
using Oot3dNativeGame::Oot3dNativePicaFrontend;
using Oot3dNativeGame::Oot3dPicaDrawPacket;
using Oot3dNativeGame::Oot3dPicaDrawPacketSource;
using Oot3dNativeGame::Oot3dPicaHardwareRegisterWrite;
using Oot3dNativeGame::Oot3dPicaInterruptId;
using Oot3dNativeGame::Oot3dPicaShaderState;

[[noreturn]] void Fail(std::string_view message) {
    std::cerr << "oot3d_native_pica_list_walk_tests: " << message << '\n';
    std::exit(1);
}

void Require(bool condition, std::string_view message) {
    if (!condition) {
        Fail(message);
    }
}

template <typename T>
void AppendBytes(std::vector<uint8_t>& out, const T& value) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

void AppendShader(std::vector<uint8_t>& out, const Oot3dPicaShaderState& shader) {
    for (size_t index = 0; index < shader.ProgramWordCount; ++index) {
        AppendBytes(out, shader.Program[index]);
    }
    for (size_t index = 0; index < shader.SwizzleWordCount; ++index) {
        AppendBytes(out, shader.Swizzles[index]);
    }
    AppendBytes(out, shader.FloatUniforms);
    AppendBytes(out, shader.IntegerUniforms);
    AppendBytes(out, shader.BooleanUniforms);
    AppendBytes(out, shader.ProgramWordCount);
    AppendBytes(out, shader.SwizzleWordCount);
}

// Guarda cada evento do sink como bytes; recusa o draw de número RefuseDraw.
class RecordingSink final : public Oot3dNativeGame::Oot3dPicaPacketSink {
  public:
    std::vector<std::vector<uint8_t>> Events;
    size_t Draws = 0;
    size_t RefuseDraw = SIZE_MAX;

    bool SubmitHardwareRegisterWrite(const Oot3dPicaHardwareRegisterWrite&,
                                     std::string*) override {
        return true;
    }
    bool SubmitDrawPacket(const Oot3dPicaDrawPacket& packet,
                          std::string* error) override {
        std::vector<uint8_t> event{'D'};
        AppendBytes(event, packet.CommandListAddress);
        AppendBytes(event, packet.CommandListOffsetWords);
        AppendBytes(event, packet.CompositionDomain);
        AppendBytes(event, packet.Indexed);
        AppendBytes(event, packet.Registers);
        AppendShader(event, packet.VertexShader);
        AppendShader(event, packet.GeometryShader);
        AppendBytes(event, packet.FogLut);
        AppendBytes(event, packet.ProcTexLuts);
        // O hash que o frontend calcula no draw (o mesmo que a captura usa);
        // as entradas das LUTs entram no estado salvo comparado.
        AppendBytes(event, packet.LightingLuts->ContentHashAvailable);
        AppendBytes(event, packet.LightingLuts->ContentHash);
        AppendBytes(event, packet.DefaultAttributes);
        Events.push_back(std::move(event));
        if (Draws++ == RefuseDraw) {
            if (error != nullptr) {
                *error = "sink refused the draw";
            }
            return false;
        }
        return true;
    }
    bool SubmitDrawPacketSource(const Oot3dPicaDrawPacketSource& source,
                                std::string* error) override {
        return SubmitDrawPacket(Oot3dPicaDrawPacket(source), error);
    }
    bool SubmitInterruptAfterGpuWork(Oot3dPicaInterruptId interrupt,
                                     std::string*) override {
        Events.push_back({'I', static_cast<uint8_t>(interrupt)});
        return true;
    }
};

// Buffers dos saltos CMDBUF_JUMP, por endereço físico.
using JumpTargets = std::map<uint32_t, std::vector<uint32_t>>;

struct Walker {
    RecordingSink Sink;
    std::unique_ptr<Oot3dNativePicaFrontend> Frontend;

    Walker(bool fast, bool inPlace, const JumpTargets& targets)
        : Frontend(std::make_unique<Oot3dNativePicaFrontend>(&Sink)) {
        Frontend->SetDiagnosticHistoryEnabled(false);
        Frontend->SetInPlaceDrawPackets(inPlace);
        Frontend->SetListWalkFast(fast);
        Frontend->SetCommandBufferReader(
            [&targets](uint32_t address, uint32_t size, std::vector<uint32_t>& words,
                       uint32_t& guestAddress) {
                const auto found = targets.find(address);
                if (found == targets.end() || found->second.size() * 4U != size) {
                    return false;
                }
                words = found->second;
                guestAddress = address + 0x10000000U;
                return true;
            });
    }
};

constexpr uint32_t kListAddress = 0x18000000U;

uint32_t Header(uint16_t id, uint32_t mask, uint32_t extra, bool grouped) {
    return id | (mask << 16U) | (extra << 20U) | (grouped ? 0x80000000U : 0U);
}

// Um comando: valor, cabeçalho, palavras extras e o alinhamento a 8 bytes.
void Command(std::vector<uint32_t>& list, uint16_t id, uint32_t mask, bool grouped,
             std::initializer_list<uint32_t> values) {
    auto value = values.begin();
    list.push_back(*value++);
    list.push_back(Header(id, mask, static_cast<uint32_t>(values.size() - 1U), grouped));
    for (; value != values.end(); ++value) {
        list.push_back(*value);
    }
    if ((list.size() & 1U) != 0U) {
        list.push_back(0U);
    }
}

// O estado salvo inteiro (JSON) é caro: compareState só a cada tanto; os
// draws de prova já levam registradores, shaders e tabelas a cada lista.
void CompareAfterList(Walker& reference, Walker& fast, const std::vector<uint32_t>& list,
                      std::string_view what, bool compareState) {
    Oot3dGspCommandPacket packet;
    packet.Control = 1U;
    packet.Parameters[0] = kListAddress;
    packet.Parameters[1] = static_cast<uint32_t>(list.size() * 4U);
    std::string referenceError;
    std::string fastError;
    const bool referenceOk =
        reference.Frontend->SubmitGspCommand(packet, list, &referenceError);
    const bool fastOk = fast.Frontend->SubmitGspCommand(packet, list, &fastError);
    const std::string where = std::string(what) + " (" + std::to_string(list.size()) +
                              " palavras)";
    Require(referenceOk == fastOk && referenceError == fastError,
            "retorno ou erro diferente: " + where + ": '" + referenceError + "' x '" +
                fastError + "'");
    Require(reference.Sink.Events.size() == fast.Sink.Events.size(),
            "número de eventos do sink diferente: " + where);
    for (size_t index = 0; index < reference.Sink.Events.size(); ++index) {
        Require(reference.Sink.Events[index] == fast.Sink.Events[index],
                "evento " + std::to_string(index) + " do sink diferente: " + where);
    }
    Require(reference.Frontend->TakePendingInterrupts() ==
                fast.Frontend->TakePendingInterrupts(),
            "interrupções pendentes diferentes: " + where);
    if (compareState) {
        const auto referenceState = reference.Frontend->CaptureState();
        const auto fastState = fast.Frontend->CaptureState();
        // Bytes do msgpack, não operator==: os uniforms float viram NaN com
        // as palavras do teste, e NaN != NaN no JSON.
        if (nlohmann::json::to_msgpack(referenceState) != nlohmann::json::to_msgpack(fastState)) {
            std::string keys;
            for (const auto& [key, value] : referenceState.items()) {
                if (!fastState.contains(key) ||
                    nlohmann::json::to_msgpack(fastState[key]) != nlohmann::json::to_msgpack(value)) {
                    keys += " " + key;
                }
            }
            Fail("estado do frontend diferente: " + where + ":" + keys);
        }
    }
    reference.Sink.Events.clear();
    fast.Sink.Events.clear();
}

// Todo id (com os que passam do banco e dão a volta) com as 16 máscaras:
// sozinho, repetido em modo consecutivo e numa escrita agrupada, cada um
// seguido de um draw de prova.
void RunEveryRegister(bool inPlace) {
    const JumpTargets targets;
    Walker reference(false, inPlace, targets);
    Walker fast(true, inPlace, targets);
    std::vector<uint16_t> ids;
    for (uint32_t id = 0; id < 0x300U; ++id) {
        if (id != 0x23CU && id != 0x23DU) {  // salto sem alvo: coberto nas sequências
            ids.push_back(static_cast<uint16_t>(id));
        }
    }
    for (const uint16_t id : {0x300, 0x3FF, 0x7FF, 0xFFFE, 0xFFFF}) {
        ids.push_back(id);
    }
    for (const uint16_t id : ids) {
        for (uint32_t mask = 0; mask < 16U; ++mask) {
            const uint32_t seed = id * 16U + mask;
            for (int shape = 0; shape < 3; ++shape) {
                std::vector<uint32_t> list;
                if (shape == 0) {
                    Command(list, id, mask, false, {0x9E3779B9U ^ seed});
                } else {
                    Command(list, id, mask, shape == 2,
                            {0x01020304U + seed, 0xA5A5A5A5U ^ seed, 0x3C3C0F0FU + seed,
                             0x7F800001U ^ seed});
                }
                Command(list, 0x22E, 0xF, false, {1U});
                CompareAfterList(reference, fast, list,
                                 "registrador " + std::to_string(id) + " máscara " +
                                     std::to_string(mask) + " forma " + std::to_string(shape),
                                 mask == 15U && shape == 2);
            }
        }
    }
}

// Listas com a cara do jogo e comandos aleatórios no espaço inteiro:
// materiais, rajadas de uniform float24/float32, LUTs, programa, atributos
// padrão, draws, interrupções que param a lista, saltos e listas truncadas.
void RunStreams(uint32_t seed, bool inPlace, size_t* totalWords, size_t* totalDraws) {
    JumpTargets targets;
    std::mt19937 random(seed);
    const auto next = [&random](uint32_t bound) {
        return static_cast<uint32_t>(random() % bound);
    };
    // Dois alvos de salto que desenham e voltam a escrever material.
    for (uint32_t target = 0; target < 2U; ++target) {
        std::vector<uint32_t> words;
        Command(words, static_cast<uint16_t>(0x100U + target), 0xF, false, {seed + target});
        Command(words, 0x2C0, 0xF, false, {0x80000000U | target});
        Command(words, 0x2C1, 0xF, false, {1U, 2U, 3U, 4U});
        Command(words, 0x22E, 0xF, false, {1U});
        targets[0x08000000U + target * 0x1000U] = words;
    }
    Walker reference(false, inPlace, targets);
    Walker fast(true, inPlace, targets);
    for (int listIndex = 0; listIndex < 400; ++listIndex) {
        std::vector<uint32_t> list;
        const uint32_t commands = 1U + next(80U);
        for (uint32_t command = 0; command < commands; ++command) {
            const uint32_t pick = next(100U);
            const uint32_t mask = next(5U) == 0U ? next(16U) : 0xFU;
            if (pick < 25) {  // registrador de material, sozinho ou em sequência
                const uint16_t id = static_cast<uint16_t>(0x0C0U + next(0x70U));
                const uint32_t extra = next(4U) == 0U ? next(8U) : 0U;
                std::vector<uint32_t> values(extra + 1U);
                for (auto& value : values) value = static_cast<uint32_t>(random());
                list.push_back(values[0]);
                list.push_back(Header(id, mask, extra, next(2U) == 0U));
                list.insert(list.end(), values.begin() + 1, values.end());
                if ((list.size() & 1U) != 0U) list.push_back(0U);
            } else if (pick < 45) {  // rajada de uniform float (vértice ou geometria)
                const uint16_t base = next(4U) == 0U ? 0x280U : 0x2B0U;
                if (next(3U) == 0U) {
                    Command(list, static_cast<uint16_t>(base + 0x10U), 0xF, false,
                            {(next(2U) ? 0x80000000U : 0U) | next(0x80U)});
                }
                const bool grouped = next(6U) == 0U;
                const uint32_t extra = grouped ? next(8U) : next(64U);
                std::vector<uint32_t> values(extra + 1U);
                for (auto& value : values) value = static_cast<uint32_t>(random());
                list.push_back(values[0]);
                list.push_back(Header(static_cast<uint16_t>(base + 0x11U + next(8U)), mask,
                                      extra, grouped));
                list.insert(list.end(), values.begin() + 1, values.end());
                if ((list.size() & 1U) != 0U) list.push_back(0U);
            } else if (pick < 52) {  // LUT de luz, fog, procedural, atributo padrão
                const uint16_t config[] = {0x1C5, 0x0E6, 0x0AF, 0x232};
                const uint16_t data[] = {0x1C8, 0x0E8, 0x0B0, 0x233};
                const uint32_t which = next(4U);
                Command(list, config[which], 0xF, false, {next(0x2000U)});
                const uint32_t extra = next(12U);
                std::vector<uint32_t> values(extra + 1U);
                for (auto& value : values) value = next(4U) == 0U ? 0U : static_cast<uint32_t>(random());
                list.push_back(values[0]);
                list.push_back(Header(static_cast<uint16_t>(data[which] + next(which == 3 ? 3U : 8U)),
                                      mask, extra, next(4U) == 0U));
                list.insert(list.end(), values.begin() + 1, values.end());
                if ((list.size() & 1U) != 0U) list.push_back(0U);
            } else if (pick < 57) {  // programa e swizzle, inteiros e booleanos
                const uint16_t base = next(3U) == 0U ? 0x280U : 0x2B0U;
                const uint16_t offsets[] = {0x00, 0x01, 0x04, 0x1B, 0x1C, 0x23, 0x25, 0x26, 0x2D};
                const uint16_t id = static_cast<uint16_t>(base + offsets[next(9U)]);
                Command(list, id, mask, next(2U) == 0U,
                        {static_cast<uint32_t>(random()), next(0x1000U), static_cast<uint32_t>(random())});
            } else if (pick < 60) {  // geometria liga ou desliga (espelho do vértice)
                Command(list, next(2U) ? 0x229 : 0x244, 0xF, false, {next(4U)});
            } else if (pick < 72) {  // draw
                Command(list, next(3U) ? 0x22E : 0x22F, 0xF, false, {1U});
            } else if (pick < 75) {  // pedido de interrupção (pode parar a lista)
                Command(list, 0x020, 0xF, false, {next(4U)});
                Command(list, 0x034, 0xF, false, {next(2U)});
                Command(list, 0x010, mask, false, {next(4U)});
            } else if (pick < 77) {  // salto para um dos alvos
                const uint32_t channel = next(2U);
                const uint32_t target = next(2U);
                const uint32_t address = 0x08000000U + target * 0x1000U;
                const uint32_t size = static_cast<uint32_t>(targets[address].size() * 4U) / 8U;
                Command(list, static_cast<uint16_t>(0x238U + channel), 0xF, false, {size});
                Command(list, static_cast<uint16_t>(0x23AU + channel), 0xF, false, {address / 8U});
                Command(list, static_cast<uint16_t>(0x23CU + channel), 0xF, false, {1U});
            } else {  // qualquer id, qualquer máscara, sozinho ou em sequência
                const uint16_t id = static_cast<uint16_t>(next(8U) == 0U ? random() : next(0x300U));
                const uint32_t extra = next(3U) == 0U ? next(20U) : 0U;
                const bool grouped = next(2U) == 0U;
                if (id == 0x23CU || id == 0x23DU) {
                    continue;
                }
                std::vector<uint32_t> values(extra + 1U);
                for (auto& value : values) value = static_cast<uint32_t>(random());
                list.push_back(values[0]);
                list.push_back(Header(id, next(16U), extra, grouped));
                list.insert(list.end(), values.begin() + 1, values.end());
                if ((list.size() & 1U) != 0U) list.push_back(0U);
            }
        }
        if (next(40U) == 0U && list.size() > 2U) {
            list.resize(list.size() - 1U - next(static_cast<uint32_t>(list.size() - 1U)));  // truncada
        }
        const size_t refuse = next(30U) == 0U ? next(4U) : SIZE_MAX;
        reference.Sink.RefuseDraw = refuse == SIZE_MAX ? SIZE_MAX : reference.Sink.Draws + refuse;
        fast.Sink.RefuseDraw = refuse == SIZE_MAX ? SIZE_MAX : fast.Sink.Draws + refuse;
        *totalWords += list.size();
        const size_t drawsBefore = reference.Sink.Draws;
        CompareAfterList(reference, fast, list,
                         "sequência " + std::to_string(seed) + " lista " + std::to_string(listIndex),
                         listIndex % 8 == 7 || listIndex == 399);
        *totalDraws += reference.Sink.Draws - drawsBefore;
    }
}

// O modo do uniform troca de float32 para float24 com 3 palavras na fila: a
// próxima palavra completa o vetor (Azahar pica.cpp: float_regs_counter >= 3),
// a fila zera e o setup avança. Com == a fila passava de 4 e escrevia fora do
// vetor (2026-11-26-mm3d-percurso-lista.md).
void RunUniformModeSwitch() {
    const JumpTargets targets;
    for (const bool fastWalk : {false, true}) {
        Walker walker(fastWalk, true, targets);
        std::vector<uint32_t> list;
        Command(list, 0x2C0, 0xF, false, {0x80000005U});
        Command(list, 0x2C1, 0xF, false, {0x11111111U, 0x22222222U, 0x33333333U});
        Command(list, 0x2C0, 0xF, false, {0x00000007U});
        Command(list, 0x2C1, 0xF, false, {0x44444444U});
        Oot3dGspCommandPacket packet;
        packet.Control = 1U;
        packet.Parameters[0] = kListAddress;
        packet.Parameters[1] = static_cast<uint32_t>(list.size() * 4U);
        std::string error;
        Require(walker.Frontend->SubmitGspCommand(packet, list, &error),
                "troca de modo do uniform: lista recusada: " + error);
        const auto state = walker.Frontend->CaptureState();
        Require(state["vertex_uniform_queue"]["count"] == 0U,
                std::string("troca de modo do uniform: a fila não zerou (") +
                    (fastWalk ? "rápido" : "palavra a palavra") + "), count " +
                    state["vertex_uniform_queue"]["count"].dump());
        Require((walker.Frontend->ReadPicaRegister(0x2C0).value_or(0U) & 0x7FU) == 8U,
                "troca de modo do uniform: o setup não avançou para o 8");
    }
}

}  // namespace

int main() {
    RunUniformModeSwitch();
    RunEveryRegister(true);  // o caminho do console (config/offload_capture)
    size_t words = 0;
    size_t draws = 0;
    for (uint32_t seed = 1; seed <= 16U; ++seed) {
        RunStreams(seed, (seed & 1U) != 0U, &words, &draws);
    }
    Require(draws > 1000U, "as sequências quase não desenharam");
    std::cout << "oot3d_native_pica_list_walk_tests: ok (" << words << " palavras, " << draws
              << " draws nas sequências)\n";
    return 0;
}
