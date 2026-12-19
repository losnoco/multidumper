#pragma once

#include "common.hpp"

#include <cstdint>
#include <variant>
#include <vector>

namespace multidumper::detail {

// A PlayStation SPU log: an SPU RAM image, the initial register file, then
// timestamped register writes and DMA transfers.
struct SpuLog {
    static constexpr std::size_t ram_size = 0x80000;
    static constexpr std::size_t register_size = 0x200;
    static constexpr std::uint32_t output_rate = 44100;

    struct RegisterWrite {
        std::uint32_t address;
        std::uint16_t value;
    };
    struct RegisterRead {
        std::uint32_t address;
    };
    struct DmaWrite {
        std::vector<std::uint16_t> words;
    };
    struct DmaRead {
        std::uint32_t words;
    };
    // Recorded but not played back: the SPU core has no XA or CD audio input.
    struct PlayXa {};
    struct PlayCdda {};

    using Action = std::variant<RegisterWrite, RegisterRead, DmaWrite, DmaRead, PlayXa, PlayCdda>;

    struct Event {
        std::uint32_t tick;
        Action action;
    };

    Bytes ram;       // ram_size bytes, little-endian 16-bit words
    Bytes registers; // register_size bytes, from 0x1f801c00
    std::uint32_t ticks_per_second = output_rate;
    std::uint64_t length_frames = 0; // at output_rate
    std::vector<Event> events;       // sorted by tick

    // The output frame at which a tick falls.
    std::uint64_t frame_of(std::uint32_t tick) const
    {
        return static_cast<std::uint64_t>(tick) * output_rate / ticks_per_second;
    }
};

// Parses a log. The returned spans point into `data`, which must outlive it.
// Throws md::Error for truncated or malformed logs.
SpuLog parse_spu_log(Bytes data);

} // namespace multidumper::detail
