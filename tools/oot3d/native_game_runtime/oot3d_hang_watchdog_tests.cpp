// Watchdog de travamento (política, texto sem malloc, marcadores) e a
// varredura limitada dos bins do malloc do newlib. Rode também com ASan:
// a varredura nunca pode ler fora do heap sintético, nem com elos
// corrompidos ao acaso.
#include "oot3d_hang_watchdog.h"
#include "oot3d_heap_bin_check.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace Oot3dNativeGame;
using HangWatch::StallTracker;
using HangWatch::Thread;

void Require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "oot3d_hang_watchdog_tests: %s\n", message);
        std::exit(1);
    }
}

constexpr size_t kGame = static_cast<size_t>(Thread::Game);
constexpr size_t kRender = static_cast<size_t>(Thread::Render);

StallTracker::Observation Observe(uint64_t now, uint64_t game, uint64_t render,
                                  bool active = true, bool watchRender = true) {
    StallTracker::Observation observation;
    observation.NowMilliseconds = now;
    observation.Active = active;
    observation.Watched[kGame] = true;
    observation.Watched[kRender] = watchRender;
    observation.Progress[kGame] = game;
    observation.Progress[kRender] = render;
    return observation;
}

void TestTrackerReportsOnceAndRecovers() {
    StallTracker tracker;
    uint64_t frames = 0;
    for (uint64_t now = 0; now <= 10000; now += 1000) {
        frames += 60;
        Require(tracker.Observe(Observe(now, frames, frames)).Kind == StallTracker::Verdict::None,
                "progressing threads reported");
    }
    // O jogo para em 10 s; a render thread continua (não fica ociosa).
    StallTracker::Result hang;
    int reports = 0;
    for (uint64_t now = 11000; now <= 20000; now += 1000) {
        const auto verdict = tracker.Observe(Observe(now, frames, now));
        if (verdict.Kind == StallTracker::Verdict::Hang) {
            hang = verdict;
            ++reports;
        }
        Require(verdict.Kind != StallTracker::Verdict::Recovered, "recovered while stalled");
    }
    Require(reports == 1, "a stall must be reported exactly once");
    Require(hang.StalledMask == (1U << kGame), "only the game thread was stalled");
    Require(hang.Milliseconds >= 3000 && hang.Milliseconds < 4000, "report after ~3 s");
    // Volta a andar: "recuperou" uma vez, com a duração do travamento.
    const auto recovered = tracker.Observe(Observe(21000, frames + 1, 21000));
    Require(recovered.Kind == StallTracker::Verdict::Recovered, "recovery not seen");
    Require(recovered.Milliseconds == 11000, "recovered duration");
    // Rearmado: um novo travamento é relatado de novo.
    frames += 1;
    reports = 0;
    for (uint64_t now = 22000; now <= 30000; now += 1000) {
        if (tracker.Observe(Observe(now, frames, frames)).Kind == StallTracker::Verdict::Hang) {
            ++reports;
        }
    }
    Require(reports == 1, "watchdog did not re-arm after recovering");
}

void TestTrackerIgnoresFocusLossAndSuspend() {
    StallTracker tracker;
    Require(tracker.Observe(Observe(0, 1, 1)).Kind == StallTracker::Verdict::None, "start");
    // HOME: nada anda por 20 s, fora de foco.
    for (uint64_t now = 1000; now <= 20000; now += 1000) {
        Require(tracker.Observe(Observe(now, 1, 1, false)).Kind == StallTracker::Verdict::None,
                "stall reported out of focus");
    }
    // De volta ao foco: conta a partir daqui.
    Require(tracker.Observe(Observe(21000, 1, 1)).Kind == StallTracker::Verdict::None,
            "focus regained counted the time away");
    Require(tracker.Observe(Observe(22000, 2, 2)).Kind == StallTracker::Verdict::None,
            "progress after focus");
    // Sleep do console: o watchdog também parou (salto de 60 s).
    Require(tracker.Observe(Observe(82000, 2, 2)).Kind == StallTracker::Verdict::None,
            "a suspension gap was taken as a stall");
    Require(tracker.Observe(Observe(83000, 3, 3)).Kind == StallTracker::Verdict::None,
            "progress after resume");
    // Render thread não vigiada (ociosa): só o jogo conta.
    uint64_t game = 3;
    for (uint64_t now = 84000; now <= 95000; now += 1000) {
        game += 60;
        Require(tracker.Observe(Observe(now, game, 3, true, false)).Kind ==
                    StallTracker::Verdict::None,
                "an idle render thread was reported");
    }
}

// Travadas curtas (logs/stalls.txt; port do John, f548fec1): na política
// padrão, amostra a partir de 150 ms, a cada 100 ms, 12 no máximo; um bloco
// quando a thread anda; nada para quadros em dia, ociosos ou fora de foco.
void TestShortStalls() {
    using Action = HangWatch::ShortStallTracker::Action;
    HangWatch::ShortStallTracker tracker;
    uint64_t progress = 1;
    // Quadros a cada ~33 ms: nunca amostrados.
    for (uint64_t now = 0; now <= 2000; now += 50) {
        progress += 2;
        Require(tracker.Observe(now, true, true, progress) == Action::None, "frames on time sampled");
    }
    // Um quadro de 1,2 s: amostras em 150, 250, ... 1150 ms, depois o fim.
    uint32_t samples = 0;
    uint64_t now = 2000;
    for (now = 2050; now < 3200; now += 50) {
        const Action action = tracker.Observe(now, true, true, progress);
        Require(action != Action::Ended, "ended while stalled");
        if (action == Action::Sample) {
            Require(tracker.StallMilliseconds() == now - 2000, "sample time into the stall");
            Require(tracker.StallProgress() == progress, "progress of the stalled frame");
            ++samples;
        }
    }
    Require(samples == 11 && tracker.Samples() == 11, "samples every 100 ms from 150 ms");
    const uint64_t stalledAt = progress;
    Require(tracker.Observe(3200, true, true, ++progress) == Action::Ended, "stall end");
    Require(tracker.StallMilliseconds() == 1200 && tracker.Samples() == 0, "stall length");
    Require(tracker.StallProgress() == stalledAt, "the block names the stalled frame, not the next");
    Require(tracker.Observe(3250, true, true, ++progress) == Action::None, "rearmed");
    // Uma travada longa: 12 amostras no máximo.
    samples = 0;
    for (now = 3300; now < 6000; now += 50)
        samples += tracker.Observe(now, true, true, progress) == Action::Sample ? 1U : 0U;
    Require(samples == 12, "samples capped");
    Require(tracker.Observe(6000, true, true, ++progress) == Action::Ended, "long stall end");
    // Não vigiada (render ociosa) ou fora de foco: nada, e as amostras caem.
    for (now = 6050; now < 7000; now += 50)
        Require(tracker.Observe(now, true, false, progress) == Action::None, "idle sampled");
    for (now = 7000; now < 7300; now += 50) (void)tracker.Observe(now, true, true, progress);
    Require(tracker.Samples() != 0U, "stall after idle not sampled");
    Require(tracker.Observe(7300, false, true, progress) == Action::None && tracker.Samples() == 0U,
            "focus loss keeps samples");
    Require(tracker.Observe(7350, true, true, ++progress) == Action::None, "dropped stall reported");
    // Um buraco (sleep): o que foi juntado cai.
    for (now = 7400; now < 7700; now += 50) (void)tracker.Observe(now, true, true, progress);
    Require(tracker.Samples() != 0U, "stall not sampled");
    Require(tracker.Observe(9000, true, true, ++progress) == Action::None, "stall across a gap reported");
}

// config/stall_samples: a política dos picos do MM3D (quadro de 33,3 ms).
// Sem número válido no arquivo: olha a cada 10 ms e amostra a cada 10 ms a
// partir de 40 ms sem progresso; o número (20 a 1000) troca só os 40 ms.
void TestShortStallConfig() {
    const auto check = [](const char* text, uint64_t after, const char* message) {
        const HangWatch::ShortStallPolicy policy = HangWatch::ShortStallPolicyFromConfig(text);
        Require(policy.SampleAfterMilliseconds == after, message);
        Require(policy.SampleEveryMilliseconds == 10U && policy.ObserveEveryMilliseconds == 10U &&
                    policy.SamplesMax == 12U && policy.GapMilliseconds == 1000U,
                "config policy: 10 ms cadence, 12 samples, 1 s gap");
    };
    check("", 40U, "empty file: 40 ms");
    check("60\n", 60U, "number in the file");
    check("  25 \r\n", 25U, "number with blanks");
    check("20", 20U, "lower bound");
    check("1000", 1000U, "upper bound");
    check("5", 40U, "below range: default");
    check("5000", 40U, "above range: default");
    check("abc", 40U, "not a number: default");
    check("7x", 40U, "trailing junk: default");
    check("99999999999999999999999", 40U, "overflow: default");
    // A política padrão (a do John no OoT3D) segue a mesma.
    const HangWatch::ShortStallPolicy john{};
    Require(john.SampleAfterMilliseconds == 150U && john.SampleEveryMilliseconds == 100U &&
                john.ObserveEveryMilliseconds == 50U && john.SamplesMax == 12U,
            "default policy changed");
}

// Os picos de lógica do MM3D (Pinnacle Rock, Snowhead, Stone Tower, Ikana:
// 50 a 150 ms no hitches.txt) ficam abaixo dos 150 ms da política padrão; a
// de config/stall_samples os pega e deixa em paz os quadros de 33,3 ms.
void TestShortStallsCatchMm3dSpikes() {
    using Action = HangWatch::ShortStallTracker::Action;
    // Fronteiras de quadro (tempo real): a cada 33 ms até 330, um quadro de
    // 95 ms, depois de novo 33 ms. O watchdog olha a cada 10 ms.
    std::vector<uint64_t> boundaries;
    for (uint64_t t = 0; t <= 330; t += 33) boundaries.push_back(t);
    boundaries.push_back(425);
    boundaries.push_back(458);
    boundaries.push_back(491);
    const auto progressAt = [&](uint64_t now) {
        uint64_t count = 0;
        for (const uint64_t boundary : boundaries) count += boundary <= now ? 1U : 0U;
        return count;
    };
    const auto run = [&](HangWatch::ShortStallPolicy policy, uint32_t& samples, uint32_t& ended,
                         uint64_t& endedMs, uint32_t& samplesBefore330) {
        HangWatch::ShortStallTracker tracker(policy);
        samples = ended = samplesBefore330 = 0U;
        endedMs = 0U;
        for (uint64_t now = 0; now <= 500; now += 10) {
            const Action action = tracker.Observe(now, true, true, progressAt(now));
            if (action == Action::Sample) {
                ++samples;
                if (now <= 330) ++samplesBefore330;
            }
            if (action == Action::Ended) {
                ++ended;
                endedMs = tracker.StallMilliseconds();
            }
        }
    };
    uint32_t samples = 0, ended = 0, before = 0;
    uint64_t endedMs = 0;
    run(HangWatch::ShortStallPolicyFromConfig(""), samples, ended, endedMs, before);
    Require(before == 0U, "33 ms frames sampled with config/stall_samples");
    Require(samples == 6U, "95 ms frame: samples at 40, 50, ... 90 ms");
    Require(ended == 1U && endedMs == 100U, "one block for the 95 ms frame");
    run(HangWatch::ShortStallPolicy{}, samples, ended, endedMs, before);
    Require(samples == 0U && ended == 0U, "default policy now samples a 95 ms frame");
}

void TestText() {
    char buffer[64];
    HangWatch::Text text(buffer, sizeof(buffer));
    text.Str("a=").Dec(0).Str(" b=").Dec(18446744073709551615ULL).Str(" c=").Hex(0xBEEF)
        .Str(" d=").SignedDec(-42);
    Require(std::string(text.Data()) == "a=0 b=18446744073709551615 c=0xbeef d=-42",
            "text formatting");
    char tiny[8];
    HangWatch::Text small(tiny, sizeof(tiny));
    small.Str("0123456789").Dec(12345);
    Require(small.Size() == 7 && std::strlen(tiny) == 7, "text must truncate in place");
}

void TestStageScope() {
    HangWatch::Bind(Thread::Game, 7U);
    HangWatch::Mark(HangWatch::Stage::GuestRefresh);
    {
        HangWatch::StageScope scope(HangWatch::Stage::WaitDrain);
        Require(HangWatch::CurrentStage() == HangWatch::Stage::WaitDrain, "scope stage");
    }
    Require(HangWatch::CurrentStage() == HangWatch::Stage::GuestRefresh, "scope restore");
    for (size_t stage = 0; stage < static_cast<size_t>(HangWatch::Stage::Count); ++stage) {
        Require(HangWatch::StageName(static_cast<uint8_t>(stage))[0] != '?', "stage name");
    }
    // Uma thread sem slot não escreve nada.
    std::thread([] {
        HangWatch::Mark(HangWatch::Stage::RenderSwap);
        HangWatch::Advance();
    }).join();
    Require(HangWatch::gSlots[kGame].CurrentStage.load() ==
                static_cast<uint8_t>(HangWatch::Stage::GuestRefresh),
            "an unbound thread wrote a slot");
}

// ---- heap sintético no layout do newlib ----------------------------------------

struct Chunk {
    size_t PrevSize;
    size_t Size;
    Chunk* Fd;
    Chunk* Bk;
};

struct SyntheticHeap {
    std::vector<uint64_t> Storage = std::vector<uint64_t>(1U << 16);  // 512 KiB
    std::vector<void*> Av = std::vector<void*>(2U * kNewlibMallocBins + 2U);
    size_t Next = 0;

    SyntheticHeap() {
        for (size_t bin = 0; bin < kNewlibMallocBins; ++bin) {
            Chunk* header = Header(bin);
            Av[2U * bin + 2U] = header;  // fd
            Av[2U * bin + 3U] = header;  // bk
        }
    }
    [[nodiscard]] uintptr_t Begin() const { return reinterpret_cast<uintptr_t>(Storage.data()); }
    [[nodiscard]] uintptr_t End() const {
        return reinterpret_cast<uintptr_t>(Storage.data() + Storage.size());
    }
    Chunk* Header(size_t bin) {
        return reinterpret_cast<Chunk*>(reinterpret_cast<char*>(&Av[2U * bin + 2U]) -
                                        2U * sizeof(size_t));
    }
    Chunk* Allocate(size_t bytes) {
        auto* chunk = reinterpret_cast<Chunk*>(reinterpret_cast<char*>(Storage.data()) + Next);
        Next += bytes;
        Require(Next <= Storage.size() * sizeof(uint64_t), "synthetic heap full");
        chunk->PrevSize = 0;
        chunk->Size = bytes | 1U;  // PREV_INUSE
        chunk->Fd = chunk->Bk = nullptr;
        return chunk;
    }
    // frontlink: insere no começo do bin.
    void Free(size_t bin, Chunk* chunk) {
        Chunk* header = Header(bin);
        chunk->Bk = header;
        chunk->Fd = header->Fd;
        header->Fd->Bk = chunk;
        header->Fd = chunk;
    }
    void Top(size_t bytes) { Av[2] = Allocate(bytes); }
    HeapBinCheckResult Check(uint64_t maxSteps = 1U << 20) {
        return CheckNewlibMallocBins(Av.data(), kNewlibMallocBins, Begin(), End(), maxSteps);
    }
};

void TestHeapWalkMatchesMallinfo() {
    SyntheticHeap heap;
    auto result = heap.Check();
    Require(result.Ok && result.FreeBytes == 0 && result.FreeChunks == 0, "empty heap");
    uint64_t expected = 0;
    for (size_t index = 0; index < 50; ++index) {
        Chunk* chunk = heap.Allocate(32U + 16U * (index % 7U));
        heap.Free(1U + index % 9U, chunk);
        expected += chunk->Size & ~uintptr_t{3};
    }
    heap.Top(4096);
    result = heap.Check();
    Require(result.Ok, "valid heap reported corrupt");
    Require(result.FreeChunks == 50 && result.TopBytes == 4096, "chunk count / top");
    Require(result.FreeBytes == expected + 4096, "free bytes (mallinfo fordblks)");
}

void TestHeapWalkStopsOnCorruption() {
    struct Case {
        const char* Name;
        void (*Corrupt)(SyntheticHeap&, std::vector<Chunk*>&);
    };
    const Case cases[] = {
        // double free: frontlink outra vez deixa a lista com p->bk == p
        {"double_free", [](SyntheticHeap& h, std::vector<Chunk*>& c) { h.Free(3, c[1]); }},
        {"self_loop", [](SyntheticHeap&, std::vector<Chunk*>& c) { c[2]->Bk = c[2]; }},
        {"cycle", [](SyntheticHeap&, std::vector<Chunk*>& c) {
             c[3]->Bk = c[1];
             c[1]->Fd = c[3];
         }},
        {"wild_bk", [](SyntheticHeap&, std::vector<Chunk*>& c) {
             c[2]->Bk = reinterpret_cast<Chunk*>(uintptr_t{0x1234560});
         }},
        {"misaligned_bk", [](SyntheticHeap&, std::vector<Chunk*>& c) {
             c[2]->Bk = reinterpret_cast<Chunk*>(reinterpret_cast<char*>(c[1]) + 3);
         }},
        {"bad_size", [](SyntheticHeap&, std::vector<Chunk*>& c) { c[2]->Size = 8; }},
        {"huge_size", [](SyntheticHeap&, std::vector<Chunk*>& c) { c[2]->Size = ~size_t{0}; }},
        {"fd_mismatch", [](SyntheticHeap&, std::vector<Chunk*>& c) { c[2]->Fd = c[0]; }},
        {"wild_top", [](SyntheticHeap& h, std::vector<Chunk*>&) {
             h.Av[2] = reinterpret_cast<void*>(uintptr_t{16});
         }},
    };
    for (const auto& item : cases) {
        SyntheticHeap heap;
        std::vector<Chunk*> chunks;
        for (size_t index = 0; index < 6; ++index) {
            chunks.push_back(heap.Allocate(64));
            heap.Free(3, chunks.back());
        }
        heap.Top(1024);
        Require(heap.Check().Ok, "setup heap corrupt");
        item.Corrupt(heap, chunks);
        const auto result = heap.Check();
        if (result.Ok) {
            std::fprintf(stderr, "case %s\n", item.Name);
            Require(false, "corruption not detected");
        }
        Require(result.Steps <= 64, "walk did not stop early on corruption");
    }
}

// Elos e tamanhos aleatórios: a varredura sempre termina e nunca lê fora do
// heap (ASan acusaria).
void TestHeapWalkFuzz() {
    std::mt19937_64 random(20261017U);
    uint64_t corrupt = 0;
    for (int round = 0; round < 3000; ++round) {
        SyntheticHeap heap;
        std::vector<Chunk*> chunks;
        const size_t count = 1U + random() % 40U;
        for (size_t index = 0; index < count; ++index) {
            chunks.push_back(heap.Allocate(32U + 16U * (random() % 8U)));
            heap.Free(1U + random() % 20U, chunks.back());
        }
        heap.Top(256);
        const size_t mutations = random() % 4U;
        for (size_t mutation = 0; mutation < mutations; ++mutation) {
            Chunk* chunk = chunks[random() % chunks.size()];
            const uintptr_t pick = random() % 5U;
            const uintptr_t value =
                pick == 0   ? reinterpret_cast<uintptr_t>(chunks[random() % chunks.size()])
                : pick == 1 ? reinterpret_cast<uintptr_t>(heap.Header(random() % 20U))
                : pick == 2 ? heap.Begin() + (random() % (heap.End() - heap.Begin()))
                : pick == 3 ? static_cast<uintptr_t>(random())
                            : reinterpret_cast<uintptr_t>(chunk);
            switch (random() % 3U) {
            case 0: chunk->Fd = reinterpret_cast<Chunk*>(value); break;
            case 1: chunk->Bk = reinterpret_cast<Chunk*>(value); break;
            default: chunk->Size = static_cast<size_t>(value); break;
            }
        }
        const auto result = heap.Check(100000U);
        Require(result.Steps <= 100000U, "fuzz walk exceeded its step cap");
        corrupt += result.Ok ? 0U : 1U;
    }
    Require(corrupt > 1000U, "fuzz mutations were not detected");
}

} // namespace

int main() {
    TestTrackerReportsOnceAndRecovers();
    TestTrackerIgnoresFocusLossAndSuspend();
    TestShortStalls();
    TestShortStallConfig();
    TestShortStallsCatchMm3dSpikes();
    TestText();
    TestStageScope();
    TestHeapWalkMatchesMallinfo();
    TestHeapWalkStopsOnCorruption();
    TestHeapWalkFuzz();
    std::puts("oot3d_hang_watchdog_tests: ok");
    return 0;
}
