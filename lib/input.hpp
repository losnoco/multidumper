#pragma once

#include "common.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace multidumper::detail {

// Largest file, compressed or not, that multidumper will load.
inline constexpr std::size_t max_input_size = std::size_t{1} << 30;

std::vector<std::uint8_t> read_file(const std::filesystem::path& path);

// Decompresses gzip data, repeatedly while the result is still gzip.
// Returns the input unchanged when it isn't gzip.
std::vector<std::uint8_t> gunzip_all(std::vector<std::uint8_t> data);

} // namespace multidumper::detail
