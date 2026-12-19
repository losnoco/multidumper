#pragma once

#include "common.hpp"
#include "render.hpp"

#include <string>

namespace multidumper::detail {

// Game_Music_Emu formats. `extension` (without the dot) is a fallback for
// files GME can't identify from their header, such as SFM.
SongInfo gme_probe(Bytes data, const std::string& extension);
std::vector<std::filesystem::path> gme_dump(Bytes data, const std::string& extension, const SongInfo& info,
    int track, bool no_fx, Split split, RenderContext& context);

SongInfo spu_probe(Bytes data);
std::vector<std::filesystem::path> spu_dump(Bytes data, const SongInfo& info, RenderContext& context);

} // namespace multidumper::detail
