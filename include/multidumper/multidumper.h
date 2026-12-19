/* libmultidumper C API: a stable, exception-free surface over the C++ API in
 * multidumper.hpp, for other languages (the .NET GUI P/Invokes it). Built as
 * the shared library "multidumper-native".
 *
 * Strings are UTF-8. Strings the library returns are freed with md_free().
 * Calls on different songs may run on different threads at once.
 */
#ifndef MULTIDUMPER_H
#define MULTIDUMPER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#  if defined(MULTIDUMPER_NATIVE_BUILD)
#    define MD_API __declspec(dllexport)
#  else
#    define MD_API __declspec(dllimport)
#  endif
#else
#  define MD_API __attribute__((visibility("default")))
#endif

/* Bumped whenever a declaration below changes incompatibly. */
#define MD_API_VERSION 1

typedef enum md_status {
    MD_OK = 0,
    MD_ERROR = 1,     /* *error gets a message; free it with md_free() */
    MD_CANCELLED = 2,
} md_status;

typedef enum md_split {
    MD_SPLIT_VOICES = 0,
    MD_SPLIT_SAMPLES = 1, /* SPC/SFM only; see "canSplitSamples" */
} md_split;

typedef struct md_song md_song;
typedef struct md_cancel md_cancel;

MD_API int md_api_version(void);
MD_API const char* md_version(void); /* static; don't free */
MD_API void md_free(void* p);

/* Opens, decompresses and identifies a song. */
MD_API md_status md_song_open(const char* path, md_song** out, char** error);
MD_API void md_song_free(md_song* song);

/* The song's information as JSON:
 * {"format": "gme"|"spu", "sampleRate": n, "canSplitSamples": bool,
 *  "containerinfo": {"system", "game", "dumper", "copyright"},
 *  "songs": [{"name", "author", "comment"}], "channels": ["..."]} */
MD_API char* md_song_info_json(const md_song* song);

/* A cancellation flag for md_dump(); md_cancel_request() may be called from
 * any thread. */
MD_API md_cancel* md_cancel_new(void);
MD_API void md_cancel_request(md_cancel* cancel);
MD_API void md_cancel_free(md_cancel* cancel);

/* Called once, on the thread that called md_dump(), before rendering. */
typedef void (*md_start_fn)(void* user, size_t lane_count, const char* const* lane_names);
/* Called from worker threads, never two at once. `file` is set when finished. */
typedef void (*md_progress_fn)(void* user, size_t lane, uint64_t position_ms, uint64_t total_ms,
    int finished, const char* file);

typedef struct md_dump_options {
    int32_t track;           /* zero-based */
    int32_t split;           /* md_split */
    const char* output_dir;  /* NULL or "" = the song's folder */
    const char* file_prefix; /* NULL or "" = "<song name> - " */
    uint32_t threads;        /* 0 = one per CPU core */
    int32_t no_fx;           /* nonzero = disable SPC echo */
    md_start_fn on_start;    /* optional */
    md_progress_fn on_progress; /* optional */
    void* user;              /* passed to the callbacks */
    md_cancel* cancel;       /* optional */
} md_dump_options;

/* Renders one file per lane. Blocks until done, failed or cancelled;
 * unfinished files are deleted when it doesn't succeed. */
MD_API md_status md_dump(const md_song* song, const md_dump_options* options, char** error);

#ifdef __cplusplus
}
#endif

#endif /* MULTIDUMPER_H */
