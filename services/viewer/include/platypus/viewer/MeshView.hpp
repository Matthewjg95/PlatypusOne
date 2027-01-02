// Draws a mesh into an RGB image with a z-buffer. No GPU and no display, so
// the same picture comes out on the board and in a test.
//
// The projection is orthographic: parallel edges stay parallel and one scale
// holds over the whole picture, as on an engineering drawing. Z is up.
#pragma once

#include <platypus/geometry/Types.hpp>

#include <cstdint>
#include <vector>

namespace platypus::viewer {

struct Bounds {
    geometry::Vec3 lo, hi;
    [[nodiscard]] geometry::Vec3 size() const noexcept {
        return {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
    }
};
[[nodiscard]] Bounds boundsOf(const geometry::Mesh& mesh);

struct Camera {
    float yawDeg = 35;    ///< 0 looks along +Y with +X to the right
    float pitchDeg = 25;  ///< positive looks down on the part, 90 is the top view
    float zoom = 1;       ///< 1 fits the part in every orientation
};

/// A drawn view. `rgb` is width * height * 3, `depth` is the distance along
/// the view direction from the part's centre (infinity where nothing is).
struct View {
    std::int32_t width = 0, height = 0;
    float pixelsPerUnit = 0;
    std::vector<std::uint8_t> rgb;
    std::vector<float> depth;
};

/// Draws into `out`, reusing its buffers. A mesh without extent, or a size of
/// zero, gives a view with background only.
void drawMesh(const geometry::Mesh& mesh, const Bounds& bounds, const Camera& camera,
              std::int32_t width, std::int32_t height, View& out);

}  // namespace platypus::viewer
