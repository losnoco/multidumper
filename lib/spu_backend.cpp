#include "backends.hpp"
#include "spu_log.hpp"

#include <array>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <type_traits>

// Last: emuconfig.h defines uint8, uint16, ... as macros.
#include <spu.h>
#include <spucore.h>

namespace multidumper::detail {

namespace {

constexpr std::size_t voice_count = 24;
constexpr std::uint32_t register_base = 0x1f801c00;
constexpr std::uint32_t transfer_address = 0x1f801da6;
constexpr std::uint32_t transfer_fifo = 0x1f801da8;

void init_once()
{
    static std::once_flag once;
    std::call_once(once, [] {
        spu_init();
        spucore_init();
    });
}

// Voice volume registers are base + voice * 16 + {0, 2}. Writes to the voices
// we aren't soloing are forced to 0, which silences them but keeps them
// running (pitch modulation still sees them).
bool is_muted_volume(std::uint32_t address, std::size_t solo)
{
    const std::uint32_t offset = (address - register_base) & 0x1FE;
    if (address < register_base || offset >= 0x180 || (offset & 0xE) > 2) return false;
    return offset >> 4 != solo;
}

struct StateDeleter {
    void operator()(void* p) const { std::free(p); }
};

std::uint16_t le16(Bytes b, std::size_t offset)
{
    return static_cast<std::uint16_t>(b[offset] | (b[offset + 1] << 8));
}

} // namespace

SongInfo spu_probe(Bytes data)
{
    const SpuLog log = parse_spu_log(data); // validates the whole file
    (void)log;
    SongInfo info;
    info.format = Format::spu;
    info.sample_rate = static_cast<int>(SpuLog::output_rate);
    info.container.system = "Sony PlayStation";
    info.tracks.push_back({});
    for (std::size_t v = 0; v < voice_count; ++v) info.voices.push_back("SPU #" + std::to_string(v));
    return info;
}

std::vector<std::filesystem::path> spu_dump(Bytes data, const SongInfo&, RenderContext& context)
{
    init_once();
    const SpuLog log = parse_spu_log(data);
    const std::uint64_t total_frames = log.length_frames;
    const std::uint64_t total_ms = total_frames * 1000 / SpuLog::output_rate;

    std::vector<std::string> file_names;
    for (std::size_t v = 0; v < voice_count; ++v) file_names.push_back("ch #" + std::to_string(v));

    return context.render_voices(file_names, SpuLog::output_rate, total_ms, [&](std::size_t solo, WavWriter& wav) {
        std::unique_ptr<void, StateDeleter> state(std::malloc(spu_get_state_size(1)));
        if (!state) throw Error("Out of memory.");
        void* spu = state.get();

        spu_clear_state(spu, 1);
        spu_enable_main(spu, 1);
        spu_enable_reverb(spu, 0);

        auto write_register = [&](std::uint32_t address, std::uint16_t value) {
            spu_sh(spu, address, is_muted_volume(address, solo) ? 0 : value);
        };

        // Upload SPU RAM through the transfer FIFO, then the initial registers.
        spu_sh(spu, transfer_address, 0);
        for (std::size_t a = 0; a < SpuLog::ram_size; a += 2) spu_sh(spu, transfer_fifo, le16(log.ram, a));
        for (std::size_t a = 0; a < SpuLog::register_size; a += 2) {
            const auto address = register_base + static_cast<std::uint32_t>(a);
            if (address == transfer_fifo) continue;
            write_register(address, le16(log.registers, a));
        }

        auto apply = [&](const SpuLog::Event& event) {
            std::visit(
                [&](const auto& action) {
                    using T = std::decay_t<decltype(action)>;
                    if constexpr (std::is_same_v<T, SpuLog::RegisterWrite>) {
                        write_register(action.address, action.value);
                    } else if constexpr (std::is_same_v<T, SpuLog::DmaWrite>) {
                        auto* words = const_cast<std::uint16_t*>(action.words.data());
                        spu_dma(spu, 0, words, 0, ~0u, static_cast<std::uint32_t>(action.words.size() * 2), 1);
                    } else if constexpr (std::is_same_v<T, SpuLog::DmaRead>) {
                        // Reads only advance the transfer address; mask 0
                        // keeps every word landing in `sink`.
                        std::uint32_t sink = 0;
                        spu_dma(spu, 0, &sink, 0, 0, action.words * 2, 0);
                    }
                    // Register reads, XA and CDDA don't affect the output.
                },
                event.action);
        };

        constexpr std::uint32_t frames_per_block = 512;
        std::array<std::int16_t, frames_per_block * 2> buffer{};
        std::uint64_t frame = 0;
        std::size_t next_event = 0;

        while (frame < total_frames) {
            while (next_event < log.events.size() && log.frame_of(log.events[next_event].tick) <= frame)
                apply(log.events[next_event++]);

            std::uint64_t until = total_frames;
            if (next_event < log.events.size())
                until = std::min(until, log.frame_of(log.events[next_event].tick));

            while (frame < until) {
                context.check_stop();
                const auto n = static_cast<std::uint32_t>(std::min<std::uint64_t>(frames_per_block, until - frame));
                spu_render(spu, buffer.data(), n);
                wav.write(std::span<const std::int16_t>(buffer.data(), std::size_t{n} * 2));
                frame += n;
                context.progress(solo, frame * 1000 / SpuLog::output_rate, total_ms);
            }
        }
    });
}

} // namespace multidumper::detail
