#pragma once

#include <multidumper/multidumper.hpp>

#include <cstddef>
#include <vector>

enum class ProgressMode {
    human,   // overall percentage on stderr (when it's a terminal) and a line per finished file
    machine, // "voice|position_ms|total_ms" lines on stdout
    none,
};

// Turns the library's progress events into terminal output. The library
// never calls handle() from two threads at once.
class TerminalProgress {
public:
    explicit TerminalProgress(ProgressMode mode);

    void start(std::size_t lanes);

    void handle(const multidumper::ProgressEvent& event);
    void finish();

private:
    void draw_overall();

    ProgressMode mode_;
    bool interactive_;
    std::vector<double> fractions_;
    int last_tenths_ = -1;
    std::vector<int> last_percent_;
};
