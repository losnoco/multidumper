#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include <multidumper/multidumper.hpp>

namespace multidumper::detail {

using Bytes = std::span<const std::uint8_t>;

using multidumper::Error;

inline std::filesystem::path path_from_utf8(std::string_view s)
{
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

inline std::string path_to_utf8(const std::filesystem::path& p)
{
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

// Replaces characters that aren't allowed in file names on common systems.
inline std::string sanitize_file_name(std::string name)
{
    for (char& c : name) {
        switch (c) {
        case '/': case '\\': case ':': case '*': case '?':
        case '"': case '<': case '>': case '|':
            c = '_';
            break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) c = '_';
        }
    }
    return name;
}

} // namespace multidumper::detail
