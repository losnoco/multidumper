#pragma once

#include "common.hpp"
#include "wav_writer.hpp"
#include "worker_pool.hpp"

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

namespace multidumper::detail {

// Shared state for rendering one track's voices in parallel: where files go,
// progress reporting and cancellation.
class RenderContext {
public:
    RenderContext(const DumpOptions& options, std::filesystem::path output_dir, std::string file_prefix,
        std::size_t)
        : options_(options), output_dir_(std::move(output_dir)), file_prefix_(std::move(file_prefix))
    {
    }

    // Throws Cancelled when the caller asked to stop or another voice failed.
    void check_stop() const
    {
        if (aborted_.load(std::memory_order_relaxed) || options_.stop.stop_requested()) throw Cancelled();
    }

    void progress(std::size_t lane, std::uint64_t position_ms, std::uint64_t total_ms)
    {
        if (!options_.on_progress) return;
        const int permille = total_ms ? static_cast<int>(std::min(position_ms, total_ms) * 1000 / total_ms) : 1000;
        std::lock_guard lock(mutex_);
        if (permille == last_permille_[lane]) return;
        last_permille_[lane] = permille;
        options_.on_progress({lane, position_ms, total_ms, false, {}});
    }

    // Renders every lane with render(lane, wav) and returns the files in
    // lane order. Unfinished files are deleted when anything fails.
    template <class Render>
    std::vector<std::filesystem::path> render_voices(const std::vector<std::string>& voice_names,
        std::uint32_t sample_rate, std::uint64_t total_ms, Render render)
    {
        last_permille_.assign(voice_names.size(), -1);
        if (options_.on_start) options_.on_start(voice_names);

        std::vector<std::filesystem::path> files;
        files.reserve(voice_names.size());
        for (const std::string& name : voice_names)
            files.push_back(output_dir_ / path_from_utf8(file_prefix_ + sanitize_file_name(name) + ".wav"));

        const unsigned threads = options_.threads ? options_.threads : default_thread_count();
        run_parallel(voice_names.size(), threads, [&](std::size_t voice) {
            check_stop();
            try {
                WavWriter wav(files[voice], sample_rate);
                render(voice, wav);
                wav.close();
            } catch (...) {
                aborted_ = true;
                std::error_code ignored;
                std::filesystem::remove(files[voice], ignored);
                throw;
            }
            if (options_.on_progress) {
                std::lock_guard lock(mutex_);
                options_.on_progress({voice, total_ms, total_ms, true, files[voice]});
            }
        });
        return files;
    }

private:
    const DumpOptions& options_;
    std::filesystem::path output_dir_;
    std::string file_prefix_;
    std::atomic<bool> aborted_{false};
    std::mutex mutex_;
    std::vector<int> last_permille_;
};

} // namespace multidumper::detail
