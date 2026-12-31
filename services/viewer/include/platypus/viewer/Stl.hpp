// STL reader for the 3D viewer: binary and ASCII.
//
// A file from a card or a network share is untrusted input, so sizes are
// checked before anything is allocated and a damaged file is refused with a
// reason instead of being drawn in part. STL carries no units; the numbers are
// passed on as they are.
#pragma once

#include <platypus/geometry/Types.hpp>

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>

namespace platypus::viewer {

inline constexpr std::size_t kMaxStlBytes = 64u * 1024u * 1024u;
inline constexpr std::size_t kMaxTriangles = 1'000'000;

struct StlResult {
    geometry::Mesh mesh;  ///< three vertices per triangle, not merged
    std::string error;    ///< empty when the mesh is usable
    [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};

[[nodiscard]] StlResult parseStl(std::span<const std::byte> bytes);
[[nodiscard]] StlResult loadStl(const std::filesystem::path& file);

}  // namespace platypus::viewer
