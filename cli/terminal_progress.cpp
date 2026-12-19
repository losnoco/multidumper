#include "terminal_progress.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

#ifdef _WIN32
#include <io.h>
#define MD_ISATTY(f) _isatty(_fileno(f))
#else
#include <unistd.h>
#define MD_ISATTY(f) isatty(fileno(f))
#endif

namespace {

std::string to_utf8(const std::filesystem::path& p)
{
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

} // namespace

TerminalProgress::TerminalProgress(ProgressMode mode) : mode_(mode), interactive_(MD_ISATTY(stderr) != 0) {}

void TerminalProgress::start(std::size_t lanes)
{
    fractions_.assign(lanes, 0.0);
    last_percent_.assign(lanes, -1);
}

void TerminalProgress::handle(const multidumper::ProgressEvent& e)
{
    if (mode_ == ProgressMode::none || e.lane >= fractions_.size()) return;

    fractions_[e.lane] = e.finished || e.total_ms == 0
        ? 1.0
        : std::min(1.0, static_cast<double>(e.position_ms) / static_cast<double>(e.total_ms));

    if (mode_ == ProgressMode::machine) {
        // One line per voice per whole percent is plenty for a parser.
        const int percent = static_cast<int>(fractions_[e.lane] * 100.0);
        if (percent == last_percent_[e.lane]) return;
        last_percent_[e.lane] = percent;
        std::printf("%zu|%llu|%llu\n", e.lane, static_cast<unsigned long long>(e.position_ms),
            static_cast<unsigned long long>(e.total_ms));
        std::fflush(stdout);
        return;
    }

    if (e.finished) {
        if (interactive_) std::fputs("\r\x1b[K", stderr);
        std::fprintf(stderr, "Wrote %s\n", to_utf8(e.file).c_str());
        last_tenths_ = -1;
    }
    draw_overall();
}

void TerminalProgress::finish()
{
    if (mode_ != ProgressMode::human || !interactive_) return;
    std::fputs("\r\x1b[K", stderr);
    std::fflush(stderr);
}

void TerminalProgress::draw_overall()
{
    if (!interactive_ || fractions_.empty()) return;

    double sum = 0.0;
    std::size_t finished = 0;
    for (double f : fractions_) {
        sum += f;
        if (f >= 1.0) ++finished;
    }
    const int tenths = static_cast<int>(sum / static_cast<double>(fractions_.size()) * 1000.0);
    if (tenths == last_tenths_) return;
    last_tenths_ = tenths;

    std::fprintf(stderr, "\r\x1b[KRendering: %5.1f%% (%zu of %zu files done)", tenths / 10.0, finished,
        fractions_.size());
    std::fflush(stderr);
}
