#include "input.hpp"

#include <zlib.h>

#include <fstream>
#include <limits>

namespace multidumper::detail {

std::vector<std::uint8_t> read_file(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw Error("Unable to open file: " + path_to_utf8(path));

    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0) throw Error("Unable to read file: " + path_to_utf8(path));
    if (static_cast<std::uint64_t>(size) > max_input_size) throw Error("File is too large.");
    in.seekg(0, std::ios::beg);

    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    if (!in.read(reinterpret_cast<char*>(data.data()), size))
        throw Error("Unable to read file: " + path_to_utf8(path));
    return data;
}

namespace {

bool is_gzip(const std::vector<std::uint8_t>& data)
{
    return data.size() >= 2 && data[0] == 0x1F && data[1] == 0x8B;
}

std::vector<std::uint8_t> gunzip(const std::vector<std::uint8_t>& in)
{
    z_stream zs{};
    if (inflateInit2(&zs, 15 + 16) != Z_OK) throw Error("Unable to initialize zlib.");

    std::vector<std::uint8_t> out;
    std::uint8_t chunk[64 * 1024];
    zs.next_in = const_cast<Bytef*>(in.data());
    zs.avail_in = static_cast<uInt>(in.size()); // in.size() <= max_input_size < 4 GiB

    int ret = Z_OK;
    while (true) {
        zs.next_out = chunk;
        zs.avail_out = sizeof chunk;
        ret = inflate(&zs, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END && ret != Z_BUF_ERROR) break;
        out.insert(out.end(), chunk, chunk + (sizeof chunk - zs.avail_out));
        if (out.size() > max_input_size) {
            inflateEnd(&zs);
            throw Error("Decompressed file is too large.");
        }
        if (ret == Z_STREAM_END) {
            if (zs.avail_in == 0) break;
            inflateReset(&zs); // concatenated gzip members
            continue;
        }
        if (ret == Z_BUF_ERROR && zs.avail_in == 0) break; // truncated input
    }
    inflateEnd(&zs);

    if (ret != Z_STREAM_END) throw Error("Error reading gzipped file (corrupt or truncated).");
    return out;
}

} // namespace

std::vector<std::uint8_t> gunzip_all(std::vector<std::uint8_t> data)
{
    while (is_gzip(data)) data = gunzip(data);
    return data;
}

} // namespace multidumper::detail
