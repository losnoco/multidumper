// multidumper: command-line front end for libmultidumper.

#include "terminal_progress.hpp"

#include <multidumper/multidumper.hpp>

#include <CLI/CLI.hpp>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <iostream>
#include <map>
#include <optional>
#include <string>

namespace {

std::filesystem::path from_utf8(const std::string& s)
{
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

nlohmann::json to_json(const multidumper::SongInfo& info)
{
    nlohmann::json songs = nlohmann::json::array();
    for (const auto& t : info.tracks) songs.push_back({{"name", t.name}, {"author", t.author}, {"comment", t.comment}});

    return {
        {"subsongCount", info.tracks.size()},
        {"containerinfo",
            {
                {"system", info.container.system},
                {"game", info.container.game},
                {"dumper", info.container.dumper},
                {"copyright", info.container.copyright},
            }},
        {"songs", songs},
        {"channels", info.voices},
        {"canSplitSamples", info.can_split_samples},
    };
}

} // namespace

int main(int argc, char** argv)
{
    CLI::App app{"Split a chiptune into one WAV file per voice.\n"
                 "Supports Game_Music_Emu formats and PlayStation SPU logs (.spu), optionally gzipped."};
    app.set_version_flag("--version", multidumper::version());

    std::string file;
    std::optional<int> track;
    bool json = false;
    bool no_fx = false;
    multidumper::Split split = multidumper::Split::voices;
    bool instruments = false;
    std::string output_dir;
    unsigned jobs = 0;
    ProgressMode progress_mode = ProgressMode::human;

    app.add_option("file", file, "Song to split")->required();
    app.add_option("track", track, "Zero-based track to dump; omit to print the track count");
    app.add_flag("--json", json, "Print song information as JSON and exit");
    app.add_option("--split", split,
           "One file per: voices (each sound channel) or samples (each SPC/SFM sample, wherever it plays)")
        ->transform(CLI::CheckedTransformer(
            std::map<std::string, multidumper::Split>{
                {"voices", multidumper::Split::voices}, {"samples", multidumper::Split::samples}},
            CLI::ignore_case));
    app.add_flag("--instruments", instruments, "Same as --split samples (the 1.x name)");
    app.add_flag("--no-fx", no_fx, "Disable echo (SPC)");
    app.add_option("-o,--output-dir", output_dir, "Folder for the WAV files (default: the song's folder)");
    app.add_option("-j,--jobs", jobs, "Voices to render at once (default: one per CPU core)")
        ->check(CLI::PositiveNumber);
    app.add_option("--progress", progress_mode, "Progress output: human, machine (voice|ms|total_ms on stdout) or none")
        ->transform(CLI::CheckedTransformer(
            std::map<std::string, ProgressMode>{
                {"human", ProgressMode::human}, {"machine", ProgressMode::machine}, {"none", ProgressMode::none}},
            CLI::ignore_case));

    CLI11_PARSE(app, argc, argv);

    try {
        const multidumper::Song song = multidumper::Song::open(from_utf8(file));
        const multidumper::SongInfo& info = song.info();

        if (json) {
            std::cout << to_json(info) << '\n';
            return 0;
        }

        if (!track) {
            std::cout << info.tracks.size() << (info.tracks.size() == 1 ? " track" : " tracks")
                      << "; pass a track number (0 - " << info.tracks.size() - 1 << ") to dump one.\n";
            return 0;
        }

        TerminalProgress progress(progress_mode);
        multidumper::DumpOptions options;
        options.track = *track;
        options.split = instruments ? multidumper::Split::samples : split;
        options.output_dir = from_utf8(output_dir);
        options.threads = jobs;
        options.no_fx = no_fx;
        options.on_start = [&](const std::vector<std::string>& lanes) { progress.start(lanes.size()); };
        options.on_progress = [&](const multidumper::ProgressEvent& e) { progress.handle(e); };

        multidumper::dump(song, options);
        progress.finish();
        return 0;
    } catch (const std::exception& e) {
        if (json)
            std::cerr << nlohmann::json{{"error", e.what()}} << '\n';
        else
            std::cerr << "multidumper: " << e.what() << '\n';
        return 1;
    }
}
