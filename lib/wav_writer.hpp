#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <span>

namespace multidumper::detail {

// Writes a 16-bit stereo PCM WAV file. The RIFF and data sizes are filled in
// by close(), which the destructor calls if you didn't.
class WavWriter {
public:
    WavWriter(const std::filesystem::path& path, std::uint32_t sample_rate);
    ~WavWriter();

    WavWriter(const WavWriter&) = delete;
    WavWriter& operator=(const WavWriter&) = delete;

    // Interleaved left/right samples; the size must be even.
    void write(std::span<const std::int16_t> samples);
    void close();

    std::uint64_t data_bytes() const { return data_bytes_; }

private:
    struct FileCloser {
        void operator()(std::FILE* f) const { std::fclose(f); }
    };

    void put(const void* data, std::size_t size);

    std::unique_ptr<std::FILE, FileCloser> file_;
    std::filesystem::path path_;
    std::uint64_t data_bytes_ = 0;
};

} // namespace multidumper::detail
