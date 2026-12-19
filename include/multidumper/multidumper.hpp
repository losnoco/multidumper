// libmultidumper: split a chiptune into one WAV file per voice.
//
// Supports every Game_Music_Emu format (AY, GBS, GYM, HES, KSS, NSF, NSFE,
// SAP, SPC, SFM, VGM, VGZ) and PlayStation SPU logs (.spu). Any input may be
// gzip-compressed, even more than once.
//
// Typical use:
//
//     auto song = multidumper::Song::open("Song.vgz");
//     for (const auto& voice : song.info().voices) ...
//     multidumper::DumpOptions options;
//     options.track = 0;
//     options.on_progress = [](const multidumper::ProgressEvent& e) { ... };
//     auto files = multidumper::dump(song, options);

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <vector>

namespace multidumper {

// Every failure the library reports: unreadable or unsupported input, emulator
// errors, output that can't be written.
struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Thrown by dump() when its stop token is triggered.
struct Cancelled : Error {
    Cancelled() : Error("Cancelled.") {}
};

enum class Format {
    gme, // a Game_Music_Emu format
    spu, // a PlayStation SPU log
};

struct ContainerInfo {
    std::string system;
    std::string game;
    std::string dumper;
    std::string copyright;
};

struct TrackInfo {
    std::string name;
    std::string author;
    std::string comment;
};

struct SongInfo {
    Format format = Format::gme;
    ContainerInfo container;
    std::vector<TrackInfo> tracks; // never empty
    std::vector<std::string> voices;
    int sample_rate = 44100; // of the WAV files dump() writes
};

// A loaded, decompressed and identified song. Cheap to copy; immutable.
class Song {
public:
    // Reads a file. The extension is used to recognize SPU logs and formats
    // GME can't identify from their contents (SFM); a trailing ".gz" is ignored.
    static Song open(const std::filesystem::path& path);

    // Loads a song from memory. `name` plays the role of the file name above.
    static Song from_memory(std::vector<std::uint8_t> data, const std::filesystem::path& name);

    const SongInfo& info() const;

    // The name it was opened with, without directories or a ".gz" suffix.
    const std::filesystem::path& name() const;

    // Where open() found it (empty for from_memory()).
    const std::filesystem::path& source_path() const;

    struct Impl;
    const Impl& impl() const { return *impl_; }

private:
    explicit Song(std::shared_ptr<const Impl> impl) : impl_(std::move(impl)) {}
    std::shared_ptr<const Impl> impl_;
};

struct ProgressEvent {
    std::size_t voice = 0;
    std::uint64_t position_ms = 0;
    std::uint64_t total_ms = 0;
    bool finished = false;      // the voice's file is complete
    std::filesystem::path file; // set when finished
};

// Called from dump()'s worker threads, but never by two threads at once.
// Updates come at most every 0.1% of a voice.
using ProgressCallback = std::function<void(const ProgressEvent&)>;

struct DumpOptions {
    int track = 0; // zero-based; SPU logs have one track

    // Where to write; empty means the song's own folder (or the current
    // folder for from_memory()).
    std::filesystem::path output_dir;

    // File names are prefix + voice name + ".wav". Empty means
    // "<song name without extension> - ".
    std::string file_prefix;

    unsigned threads = 0; // 0 = one per CPU core
    bool no_fx = false;   // disable echo (SPC only; SPU logs always render without reverb)

    ProgressCallback on_progress;

    // Request a stop to cancel; dump() deletes unfinished files and throws Cancelled.
    std::stop_token stop;
};

// Renders each voice of one track to its own WAV file and returns the paths
// in voice order.
std::vector<std::filesystem::path> dump(const Song& song, const DumpOptions& options);

const char* version();

} // namespace multidumper
