#include "wav_writer.hpp"

#include "common.hpp"

#include <array>
#include <cerrno>
#include <cstring>
#include <limits>
#include <vector>

namespace multidumper::detail {

namespace {

constexpr std::uint16_t channels = 2;
constexpr std::uint16_t bits_per_sample = 16;
constexpr std::uint16_t block_align = channels * bits_per_sample / 8;
constexpr std::size_t header_size = 44;
constexpr long riff_size_offset = 4;
constexpr long data_size_offset = 40;

void store_le16(std::uint8_t* p, std::uint16_t v)
{
    p[0] = static_cast<std::uint8_t>(v);
    p[1] = static_cast<std::uint8_t>(v >> 8);
}

void store_le32(std::uint8_t* p, std::uint32_t v)
{
    store_le16(p, static_cast<std::uint16_t>(v));
    store_le16(p + 2, static_cast<std::uint16_t>(v >> 16));
}

std::FILE* open_for_writing(const std::filesystem::path& path)
{
#ifdef _WIN32
    return _wfopen(path.c_str(), L"wb");
#else
    return std::fopen(path.c_str(), "wb");
#endif
}

} // namespace

WavWriter::WavWriter(const std::filesystem::path& path, std::uint32_t sample_rate)
    : file_(open_for_writing(path)), path_(path)
{
    if (!file_)
        throw Error("Unable to create " + path_to_utf8(path) + ": " + std::strerror(errno));

    std::array<std::uint8_t, header_size> h{};
    std::memcpy(&h[0], "RIFF", 4);
    std::memcpy(&h[8], "WAVE", 4);
    std::memcpy(&h[12], "fmt ", 4);
    store_le32(&h[16], 16);
    store_le16(&h[20], 1); // PCM
    store_le16(&h[22], channels);
    store_le32(&h[24], sample_rate);
    store_le32(&h[28], sample_rate * block_align);
    store_le16(&h[32], block_align);
    store_le16(&h[34], bits_per_sample);
    std::memcpy(&h[36], "data", 4);
    put(h.data(), h.size()); // sizes stay 0 until close()
}

WavWriter::~WavWriter()
{
    try {
        close();
    } catch (...) {
        // Destructors must not throw; call close() to see errors.
    }
}

void WavWriter::write(std::span<const std::int16_t> samples)
{
    std::vector<std::uint8_t> bytes(samples.size() * 2);
    for (std::size_t i = 0; i < samples.size(); ++i)
        store_le16(&bytes[i * 2], static_cast<std::uint16_t>(samples[i]));

    // A WAV file's sizes are 32-bit; stop before overflowing them.
    if (data_bytes_ + bytes.size() > std::numeric_limits<std::uint32_t>::max() - header_size)
        throw Error("Output is too long for a WAV file: " + path_to_utf8(path_));

    put(bytes.data(), bytes.size());
    data_bytes_ += bytes.size();
}

void WavWriter::close()
{
    if (!file_) return;

    std::uint8_t size[4];
    bool ok = true;
    store_le32(size, static_cast<std::uint32_t>(data_bytes_ + header_size - 8));
    ok = ok && std::fseek(file_.get(), riff_size_offset, SEEK_SET) == 0;
    ok = ok && std::fwrite(size, 1, 4, file_.get()) == 4;
    store_le32(size, static_cast<std::uint32_t>(data_bytes_));
    ok = ok && std::fseek(file_.get(), data_size_offset, SEEK_SET) == 0;
    ok = ok && std::fwrite(size, 1, 4, file_.get()) == 4;
    ok = (std::fclose(file_.release()) == 0) && ok;

    if (!ok) throw Error("Unable to finish writing " + path_to_utf8(path_));
}

void WavWriter::put(const void* data, std::size_t size)
{
    if (std::fwrite(data, 1, size, file_.get()) != size)
        throw Error("Unable to write " + path_to_utf8(path_) + ": " + std::strerror(errno));
}

} // namespace multidumper::detail
