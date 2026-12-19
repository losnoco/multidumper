#pragma once

#include "common.hpp"

#include <cstddef>
#include <cstdint>

namespace multidumper::detail {

// Reads little-endian values from a byte span, throwing md::Error instead of
// reading past the end.
class ByteReader {
public:
    explicit ByteReader(Bytes data, std::size_t pos = 0) : data_(data), pos_(pos) {}

    std::size_t pos() const { return pos_; }
    std::size_t remaining() const { return pos_ < data_.size() ? data_.size() - pos_ : 0; }
    bool at_end() const { return remaining() == 0; }

    void skip(std::size_t n)
    {
        need(n);
        pos_ += n;
    }

    std::uint8_t u8()
    {
        need(1);
        return data_[pos_++];
    }

    std::uint16_t u16()
    {
        need(2);
        const auto v = static_cast<std::uint16_t>(data_[pos_] | (data_[pos_ + 1] << 8));
        pos_ += 2;
        return v;
    }

    std::uint32_t u32()
    {
        need(4);
        const auto v = static_cast<std::uint32_t>(data_[pos_])
            | static_cast<std::uint32_t>(data_[pos_ + 1]) << 8
            | static_cast<std::uint32_t>(data_[pos_ + 2]) << 16
            | static_cast<std::uint32_t>(data_[pos_ + 3]) << 24;
        pos_ += 4;
        return v;
    }

private:
    void need(std::size_t n) const
    {
        if (remaining() < n)
            throw Error("File is truncated (needed " + std::to_string(n) + " more bytes at offset "
                + std::to_string(pos_) + ").");
    }

    Bytes data_;
    std::size_t pos_;
};

} // namespace multidumper::detail
