#include "backends.hpp"

#include <gme.h>
// Internal headers, for per-sample soloing in the SNES DSP.
#include <Spc_Emu.h>
#include <Spc_Sfm.h>

using SuperFamicom::SPC_DSP;

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <vector>

namespace multidumper::detail {

namespace {

struct EmuDeleter {
    void operator()(Music_Emu* emu) const { gme_delete(emu); }
};
struct InfoDeleter {
    void operator()(gme_info_t* info) const { gme_free_info(info); }
};
using EmuPtr = std::unique_ptr<Music_Emu, EmuDeleter>;
using InfoPtr = std::unique_ptr<gme_info_t, InfoDeleter>;

constexpr int default_length_ms = 180'000;
constexpr int default_fade_ms = 8'000;

void check(gme_err_t err, const char* what)
{
    if (err) throw Error(std::string(what) + ": " + err);
}

std::string str(const char* s)
{
    return s ? s : "";
}

gme_type_t identify(Bytes data, const std::string& extension)
{
    gme_type_t type = nullptr;
    if (data.size() >= 4) type = gme_identify_extension(gme_identify_header(data.data()));
    if (!type && !extension.empty()) type = gme_identify_extension(extension.c_str());
    if (!type) throw Error("Unsupported file type.");
    return type;
}

// SPC and SFM render at the SNES's native rate; everything else at 44.1 kHz.
int sample_rate_for(gme_type_t type)
{
    return (type == gme_spc_type || type == gme_sfm_type) ? 32000 : 44100;
}

EmuPtr open(Bytes data, gme_type_t type, int sample_rate)
{
    EmuPtr emu(gme_new_emu(type, sample_rate));
    if (!emu) throw Error("Out of memory.");
    check(gme_load_data(emu.get(), data.data(), static_cast<long>(data.size())), "Error opening song");
    return emu;
}

InfoPtr track_info(Music_Emu* emu, int track)
{
    gme_info_t* info = nullptr;
    check(gme_track_info(emu, &info, track), "Error reading track info");
    return InfoPtr(info);
}

// The SNES DSP behind an SPC or SFM emulator, or null for other formats.
SPC_DSP* spc_dsp_of(Music_Emu* emu)
{
    if (auto* spc = dynamic_cast<Spc_Emu*>(emu)) return &spc->get_smp()->dsp.spc_dsp;
    if (auto* sfm = dynamic_cast<Sfm_Emu*>(emu)) return &sfm->get_smp()->dsp.spc_dsp;
    return nullptr;
}

std::string sample_lane_name(int srcn)
{
    char name[16];
    std::snprintf(name, sizeof name, "Sample %02X", srcn);
    return name;
}

struct Timing {
    int length_ms;
    int fade_ms;
};

// Two loops plus an 8 s fade when the loop is known, else the tagged length,
// else three minutes and a fade.
Timing timing_for(const gme_info_t& info)
{
    if (info.loop_length > 0) return {info.intro_length + info.loop_length * 2, default_fade_ms};
    if (info.length > 0) return {info.length, 0};
    return {default_length_ms, default_fade_ms};
}

} // namespace

SongInfo gme_probe(Bytes data, const std::string& extension)
{
    const gme_type_t type = identify(data, extension);
    SongInfo info;
    info.format = Format::gme;
    info.sample_rate = sample_rate_for(type);
    EmuPtr emu = open(data, type, info.sample_rate);

    const int track_count = gme_track_count(emu.get());
    if (track_count < 1) throw Error("The file has no tracks.");

    const InfoPtr first = track_info(emu.get(), 0);
    info.container = {str(first->system), str(first->game), str(first->dumper), str(first->copyright)};
    for (int t = 0; t < track_count; ++t) {
        const InfoPtr track = t == 0 ? nullptr : track_info(emu.get(), t);
        const gme_info_t& i = t == 0 ? *first : *track;
        info.tracks.push_back({str(i.song), str(i.author), str(i.comment)});
    }
    for (int v = 0; v < gme_voice_count(emu.get()); ++v) info.voices.push_back(str(gme_voice_name(emu.get(), v)));
    info.can_split_samples = spc_dsp_of(emu.get()) != nullptr;
    return info;
}

std::vector<std::filesystem::path> gme_dump(Bytes data, const std::string& extension, const SongInfo& info,
    int track, bool no_fx, Split split, RenderContext& context)
{
    const gme_type_t type = identify(data, extension);
    const int sample_rate = info.sample_rate;
    const int voice_count = static_cast<int>(info.voices.size());
    if (split == Split::samples && !info.can_split_samples)
        throw Error("Splitting by sample only works for SPC and SFM files.");

    Timing timing{};
    {
        EmuPtr emu = open(data, type, sample_rate);
        timing = timing_for(*track_info(emu.get(), track));
    }
    const auto total_ms = static_cast<std::uint64_t>(timing.length_ms + timing.fade_ms);
    const std::uint64_t total_frames = total_ms * static_cast<std::uint64_t>(sample_rate) / 1000;

    // Starts the track on a fresh emulator; render() calls it for every lane.
    auto start = [&](EmuPtr& emu) {
        emu = open(data, type, sample_rate);
        gme_ignore_silence(emu.get(), 1);
        if (no_fx) gme_disable_echo(emu.get(), 1);
        check(gme_start_track(emu.get(), track), "Error starting track");
        gme_set_fade_msecs(emu.get(), timing.length_ms, timing.fade_ms);
    };

    // Plays the track to the end, writing to `wav` when there is one.
    auto play = [&](Music_Emu* emu, WavWriter* wav, std::size_t lane) {
        constexpr std::size_t frames_per_block = 512;
        std::array<short, frames_per_block * 2> buffer{};
        std::uint64_t frames = 0;
        // Stop at the planned length even when the emulator doesn't flag
        // the end (no fade means no end-of-fade signal).
        while (frames < total_frames && !gme_track_ended(emu)) {
            context.check_stop();
            const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(frames_per_block, total_frames - frames));
            check(gme_play(emu, static_cast<int>(n * 2), buffer.data()), "Error rendering");
            frames += n;
            if (!wav) continue;
            wav->write(std::span<const std::int16_t>(buffer.data(), n * 2));
            context.progress(lane, frames * 1000 / static_cast<std::uint64_t>(sample_rate), total_ms);
        }
    };

    if (split == Split::voices) {
        return context.render_voices(info.voices, static_cast<std::uint32_t>(sample_rate), total_ms,
            [&](std::size_t solo, WavWriter& wav) {
                // Each lane gets its own emulator, opened only once a thread is free.
                EmuPtr emu;
                start(emu);
                for (int v = 0; v < voice_count; ++v)
                    gme_mute_voice(emu.get(), v, static_cast<std::size_t>(v) != solo);
                play(emu.get(), &wav, solo);
            });
    }

    // Split::samples: play the track once to see which samples it keys on.
    std::vector<int> samples;
    {
        EmuPtr emu;
        start(emu);
        SPC_DSP* dsp = spc_dsp_of(emu.get());
        dsp->clear_samples_used();
        dsp->attribute_sounding_voices();
        play(emu.get(), nullptr, 0);
        const std::uint8_t* used = dsp->samples_used();
        for (int s = 0; s < SPC_DSP::srcn_count; ++s)
            if (used[s]) samples.push_back(s);
    }
    if (samples.empty()) throw Error("The track plays no samples.");

    std::vector<std::string> lanes;
    for (int s : samples) lanes.push_back(sample_lane_name(s));

    return context.render_voices(lanes, static_cast<std::uint32_t>(sample_rate), total_ms,
        [&](std::size_t lane, WavWriter& wav) {
            EmuPtr emu;
            start(emu);
            SPC_DSP* dsp = spc_dsp_of(emu.get());
            dsp->attribute_sounding_voices();
            dsp->solo_sample(samples[lane]);
            play(emu.get(), &wav, lane);
        });
}

} // namespace multidumper::detail
