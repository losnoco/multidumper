#include "backends.hpp"
#include "input.hpp"

#include <algorithm>
#include <cctype>

namespace multidumper {

struct Song::Impl {
    std::vector<std::uint8_t> data;
    std::string extension; // lowercase, no dot
    std::filesystem::path name;
    std::filesystem::path source_path;
    SongInfo info;
};

namespace {

std::string lowercase(std::string s)
{
    std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::filesystem::path strip_gz(std::filesystem::path name)
{
    if (lowercase(detail::path_to_utf8(name.extension())) == ".gz") name.replace_extension();
    return name;
}

std::shared_ptr<const Song::Impl> load(std::vector<std::uint8_t> data, const std::filesystem::path& name,
    const std::filesystem::path& source_path)
{
    auto impl = std::make_shared<Song::Impl>();
    impl->data = detail::gunzip_all(std::move(data));
    impl->name = strip_gz(name.filename());
    impl->source_path = source_path;
    std::string extension = lowercase(detail::path_to_utf8(impl->name.extension()));
    if (!extension.empty()) extension.erase(0, 1);
    impl->extension = extension;

    const detail::Bytes bytes(impl->data);
    impl->info = extension == "spu" ? detail::spu_probe(bytes) : detail::gme_probe(bytes, extension);
    return impl;
}

} // namespace

Song Song::from_memory(std::vector<std::uint8_t> data, const std::filesystem::path& name)
{
    return Song(load(std::move(data), name, {}));
}

Song Song::open(const std::filesystem::path& path)
{
    return Song(load(detail::read_file(path), path, path));
}

const SongInfo& Song::info() const { return impl_->info; }
const std::filesystem::path& Song::name() const { return impl_->name; }
const std::filesystem::path& Song::source_path() const { return impl_->source_path; }

std::vector<std::filesystem::path> dump(const Song& song, const DumpOptions& options)
{
    const Song::Impl& impl = song.impl();
    const SongInfo& info = impl.info;
    const int track_count = static_cast<int>(info.tracks.size());
    if (options.track < 0 || options.track >= track_count)
        throw Error("Invalid track number " + std::to_string(options.track) + " (should be 0 - "
            + std::to_string(track_count - 1) + ").");

    std::filesystem::path output_dir = options.output_dir;
    if (output_dir.empty()) output_dir = impl.source_path.parent_path();
    if (output_dir.empty()) output_dir = ".";
    if (!std::filesystem::is_directory(output_dir))
        throw Error("Output folder doesn't exist: " + detail::path_to_utf8(output_dir));

    std::string prefix = options.file_prefix;
    if (prefix.empty()) prefix = detail::path_to_utf8(std::filesystem::path(impl.name).replace_extension()) + " - ";

    detail::RenderContext context(options, output_dir, prefix, info.voices.size());
    const detail::Bytes bytes(impl.data);
    if (info.format == Format::spu) {
        if (options.split == Split::samples) throw Error("Splitting by sample only works for SPC and SFM files.");
        return detail::spu_dump(bytes, info, context);
    }
    return detail::gme_dump(bytes, impl.extension, info, options.track, options.no_fx, options.split, context);
}

const char* version()
{
    return MULTIDUMPER_VERSION;
}

} // namespace multidumper
