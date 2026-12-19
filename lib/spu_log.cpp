#include "spu_log.hpp"

#include "byte_reader.hpp"

namespace multidumper::detail {

namespace {

constexpr std::size_t header_offset = SpuLog::ram_size + SpuLog::register_size; // 0x80200
constexpr std::size_t old_entry_size = 12; // tick, register, value: 32 bits each
constexpr std::size_t xa_payload_size = 32 + 16384 * 2;

enum EventType : std::uint8_t {
    reg_write = 0,
    reg_read,
    dma_write,
    dma_read,
    play_adpcm,
    play_cdda,
};

void parse_old_format(ByteReader in, std::uint32_t count, SpuLog& log)
{
    log.events.reserve(count);
    std::uint32_t last_tick = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t tick = in.u32();
        const std::uint32_t address = in.u32();
        const std::uint16_t value = in.u16();
        in.skip(2);
        log.events.push_back({tick, SpuLog::RegisterWrite{address, value}});
        last_tick = tick;
    }
    // The old format ends at its last write.
    log.length_frames = log.frame_of(last_tick);
}

void parse_new_format(ByteReader in, SpuLog& log)
{
    while (!in.at_end()) {
        const std::uint32_t tick = in.u32();
        const std::uint8_t type = in.u8();
        switch (type) {
        case reg_write: {
            const std::uint32_t address = in.u32();
            log.events.push_back({tick, SpuLog::RegisterWrite{address, in.u16()}});
            break;
        }
        case reg_read:
            log.events.push_back({tick, SpuLog::RegisterRead{in.u32()}});
            break;
        case dma_write: {
            const std::uint32_t count = in.u32();
            if (count > in.remaining() / 2) throw Error("SPU log is truncated (DMA write).");
            std::vector<std::uint16_t> words(count);
            for (auto& w : words) w = in.u16();
            log.events.push_back({tick, SpuLog::DmaWrite{std::move(words)}});
            break;
        }
        case dma_read:
            log.events.push_back({tick, SpuLog::DmaRead{in.u32()}});
            break;
        case play_adpcm:
            in.skip(xa_payload_size);
            log.events.push_back({tick, SpuLog::PlayXa{}});
            break;
        case play_cdda:
            in.skip(in.u32() / 2 * 2);
            log.events.push_back({tick, SpuLog::PlayCdda{}});
            break;
        default:
            throw Error("Unknown event type " + std::to_string(type) + " in SPU log at offset "
                + std::to_string(in.pos() - 5) + ".");
        }
    }
}

} // namespace

SpuLog parse_spu_log(Bytes data)
{
    if (data.size() < header_offset + 8) throw Error("SPU log is too small.");

    SpuLog log;
    log.ram = data.subspan(0, SpuLog::ram_size);
    log.registers = data.subspan(SpuLog::ram_size, SpuLog::register_size);

    ByteReader header(data, header_offset);
    const std::uint32_t first = header.u32();
    const std::uint32_t count = header.u32();

    // The old format is a tick rate, an entry count and fixed-size entries; the
    // new one is a length in samples followed by variable-size events.
    const bool old_format = count > 0 && first > 0
        && data.size() == header_offset + 8 + std::uint64_t{count} * old_entry_size;
    if (old_format) {
        log.ticks_per_second = first;
        parse_old_format(ByteReader(data, header_offset + 8), count, log);
    } else {
        log.ticks_per_second = SpuLog::output_rate;
        log.length_frames = first;
        parse_new_format(ByteReader(data, header_offset + 4), log);
    }
    return log;
}

} // namespace multidumper::detail
