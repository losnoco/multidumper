#pragma once

#include <multidumper/multidumper.hpp>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <thread>
#include <vector>

namespace multidumper::detail {

inline unsigned default_thread_count()
{
    return std::max(1u, std::thread::hardware_concurrency());
}

// Runs job(0) .. job(count - 1) on at most `max_threads` threads. Once every
// job has finished, rethrows the first real error by job index, or else the
// first Cancelled.
inline void run_parallel(std::size_t count, unsigned max_threads,
    const std::function<void(std::size_t)>& job)
{
    if (count == 0) return;
    const std::size_t threads = std::clamp<std::size_t>(max_threads, 1, count);

    std::vector<std::exception_ptr> errors(count);
    std::atomic<std::size_t> next{0};
    {
        std::vector<std::jthread> pool;
        pool.reserve(threads);
        for (std::size_t t = 0; t < threads; ++t) {
            pool.emplace_back([&] {
                for (std::size_t i; (i = next.fetch_add(1)) < count;) {
                    try {
                        job(i);
                    } catch (...) {
                        errors[i] = std::current_exception();
                    }
                }
            });
        }
    } // jthreads join here

    std::exception_ptr cancelled;
    for (const auto& e : errors) {
        if (!e) continue;
        try {
            std::rethrow_exception(e);
        } catch (const Cancelled&) {
            if (!cancelled) cancelled = e;
        }
    }
    if (cancelled) std::rethrow_exception(cancelled);
}

} // namespace multidumper::detail
