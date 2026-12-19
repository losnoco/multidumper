// The C API (multidumper.h) over the C++ one. No exception may cross it.

#include <multidumper/multidumper.h>
#include <multidumper/multidumper.hpp>

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <cstring>
#include <new>
#include <stop_token>
#include <string>
#include <vector>

struct md_song {
    multidumper::Song song;
};

struct md_cancel {
    std::stop_source source;
};

namespace {

char* copy_string(const std::string& s)
{
    auto* p = static_cast<char*>(std::malloc(s.size() + 1));
    if (p) std::memcpy(p, s.c_str(), s.size() + 1);
    return p;
}

std::filesystem::path from_utf8(const char* s)
{
    if (!s) return {};
    const std::string_view v(s);
    return std::filesystem::path(std::u8string(v.begin(), v.end()));
}

std::string to_utf8(const std::filesystem::path& p)
{
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

void set_error(char** error, const char* message)
{
    if (error) *error = copy_string(message);
}

// Runs f, turning exceptions into a status and message.
template <class F>
md_status guarded(char** error, F&& f)
{
    if (error) *error = nullptr;
    try {
        f();
        return MD_OK;
    } catch (const multidumper::Cancelled&) {
        return MD_CANCELLED;
    } catch (const std::bad_alloc&) {
        set_error(error, "Out of memory.");
    } catch (const std::exception& e) {
        set_error(error, e.what());
    } catch (...) {
        set_error(error, "Unknown error.");
    }
    return MD_ERROR;
}

} // namespace

extern "C" {

MD_API int md_api_version(void) { return MD_API_VERSION; }
MD_API const char* md_version(void) { return multidumper::version(); }
MD_API void md_free(void* p) { std::free(p); }

MD_API md_status md_song_open(const char* path, md_song** out, char** error)
{
    if (!out) return MD_ERROR;
    *out = nullptr;
    return guarded(error, [&] {
        if (!path) throw multidumper::Error("No file name given.");
        *out = new md_song{multidumper::Song::open(from_utf8(path))};
    });
}

MD_API void md_song_free(md_song* song) { delete song; }

MD_API char* md_song_info_json(const md_song* song)
{
    if (!song) return nullptr;
    try {
        const multidumper::SongInfo& info = song->song.info();
        nlohmann::json songs = nlohmann::json::array();
        for (const auto& t : info.tracks)
            songs.push_back({{"name", t.name}, {"author", t.author}, {"comment", t.comment}});
        const nlohmann::json j = {
            {"format", info.format == multidumper::Format::spu ? "spu" : "gme"},
            {"sampleRate", info.sample_rate},
            {"canSplitSamples", info.can_split_samples},
            {"containerinfo",
                {
                    {"system", info.container.system},
                    {"game", info.container.game},
                    {"dumper", info.container.dumper},
                    {"copyright", info.container.copyright},
                }},
            {"songs", songs},
            {"channels", info.voices},
        };
        // Tags may hold invalid UTF-8; replace rather than throw.
        return copy_string(j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
    } catch (...) {
        return nullptr;
    }
}

MD_API md_cancel* md_cancel_new(void) { return new (std::nothrow) md_cancel; }
MD_API void md_cancel_request(md_cancel* cancel)
{
    if (cancel) cancel->source.request_stop();
}
MD_API void md_cancel_free(md_cancel* cancel) { delete cancel; }

MD_API md_status md_dump(const md_song* song, const md_dump_options* options, char** error)
{
    return guarded(error, [&] {
        if (!song || !options) throw multidumper::Error("Missing song or options.");

        multidumper::DumpOptions o;
        o.track = options->track;
        o.split = options->split == MD_SPLIT_SAMPLES ? multidumper::Split::samples : multidumper::Split::voices;
        o.output_dir = from_utf8(options->output_dir);
        if (options->file_prefix) o.file_prefix = options->file_prefix;
        o.threads = options->threads;
        o.no_fx = options->no_fx != 0;
        if (options->cancel) o.stop = options->cancel->source.get_token();

        if (const md_start_fn start = options->on_start) {
            void* user = options->user;
            o.on_start = [start, user](const std::vector<std::string>& lanes) {
                std::vector<const char*> names;
                names.reserve(lanes.size());
                for (const auto& name : lanes) names.push_back(name.c_str());
                start(user, names.size(), names.data());
            };
        }
        if (const md_progress_fn progress = options->on_progress) {
            void* user = options->user;
            o.on_progress = [progress, user](const multidumper::ProgressEvent& e) {
                const std::string file = e.finished ? to_utf8(e.file) : std::string();
                progress(user, e.lane, e.position_ms, e.total_ms, e.finished ? 1 : 0,
                    e.finished ? file.c_str() : nullptr);
            };
        }

        multidumper::dump(song->song, o);
    });
}

} // extern "C"
