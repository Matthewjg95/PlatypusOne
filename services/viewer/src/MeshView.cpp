#include <platypus/viewer/MeshView.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace platypus::viewer {

namespace {

using geometry::Vec3;

constexpr std::array<std::uint8_t, 3> kBackground{12, 14, 18};
constexpr std::array<float, 3> kPart{150, 176, 204};
constexpr float kMargin = 0.94f;

float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

struct Projected {
    float x = 0, y = 0, depth = 0;
};

}  // namespace

Bounds boundsOf(const geometry::Mesh& mesh) {
    if (mesh.vertices.empty()) return {};
    Bounds b{mesh.vertices.front(), mesh.vertices.front()};
    for (const auto& v : mesh.vertices) {
        b.lo = {std::min(b.lo.x, v.x), std::min(b.lo.y, v.y), std::min(b.lo.z, v.z)};
        b.hi = {std::max(b.hi.x, v.x), std::max(b.hi.y, v.y), std::max(b.hi.z, v.z)};
    }
    return b;
}

void drawMesh(const geometry::Mesh& mesh, const Bounds& bounds, const Camera& camera,
              std::int32_t width, std::int32_t height, View& out) {
    out.width = std::max(0, width);
    out.height = std::max(0, height);
    const auto pixels = static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height);
    out.rgb.resize(pixels * 3);
    for (std::size_t i = 0; i < pixels; ++i)
        std::copy(kBackground.begin(), kBackground.end(),
                  out.rgb.begin() + static_cast<std::ptrdiff_t>(i * 3));
    out.depth.assign(pixels, std::numeric_limits<float>::infinity());
    const float diagonal = bounds.size().length();
    out.pixelsPerUnit = 0;
    if (pixels == 0 || !(diagonal > 0)) return;

    constexpr float kRad = std::numbers::pi_v<float> / 180.0f;
    const float cy = std::cos(camera.yawDeg * kRad), sy = std::sin(camera.yawDeg * kRad);
    const float cp = std::cos(camera.pitchDeg * kRad), sp = std::sin(camera.pitchDeg * kRad);
    const Vec3 right{cy, sy, 0}, forward{-sy * cp, cy * cp, -sp}, up{-sy * sp, cy * sp, cp};
    const Vec3 centre{(bounds.lo.x + bounds.hi.x) / 2, (bounds.lo.y + bounds.hi.y) / 2,
                      (bounds.lo.z + bounds.hi.z) / 2};
    // The diagonal is the longest the part can look from any side.
    const float scale =
        kMargin * static_cast<float>(std::min(out.width, out.height)) / diagonal * camera.zoom;
    out.pixelsPerUnit = scale;
    const float ox = static_cast<float>(out.width) / 2, oy = static_cast<float>(out.height) / 2;

    const auto project = [&](const Vec3& v) {
        const Vec3 d{v.x - centre.x, v.y - centre.y, v.z - centre.z};
        return Projected{ox + dot(d, right) * scale, oy - dot(d, up) * scale, dot(d, forward)};
    };

    for (const auto& t : mesh.triangles) {
        if (t[0] >= mesh.vertices.size() || t[1] >= mesh.vertices.size() ||
            t[2] >= mesh.vertices.size())
            continue;
        const Vec3 &va = mesh.vertices[t[0]], &vb = mesh.vertices[t[1]], &vc = mesh.vertices[t[2]];
        const Projected a = project(va), b = project(vb), c = project(vc);
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-6f) continue;  // seen edge-on, or no triangle at all

        // A pixel is covered when its centre is inside.
        const auto lowest = [](float v, std::int32_t limit) {
            return static_cast<std::int32_t>(
                std::clamp(std::ceil(v - 0.5f), 0.0f, static_cast<float>(limit)));
        };
        const std::int32_t x0 = lowest(std::min({a.x, b.x, c.x}), out.width);
        const std::int32_t x1 = lowest(std::max({a.x, b.x, c.x}) + 1.0f, out.width);
        const std::int32_t y0 = lowest(std::min({a.y, b.y, c.y}), out.height);
        const std::int32_t y1 = lowest(std::max({a.y, b.y, c.y}) + 1.0f, out.height);
        if (x0 >= x1 || y0 >= y1) continue;

        // Flat shading by the side that faces the viewer, so a part with
        // flipped triangles still reads. Light: from the viewer, upper left.
        const Vec3 e1{vb.x - va.x, vb.y - va.y, vb.z - va.z};
        const Vec3 e2{vc.x - va.x, vc.y - va.y, vc.z - va.z};
        Vec3 n{e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x};
        const float len = n.length();
        if (!(len > 0)) continue;
        const float side = dot(n, forward) > 0 ? -1.0f / len : 1.0f / len;
        n = {n.x * side, n.y * side, n.z * side};
        const float lit =
            std::max(0.0f, -0.70f * dot(n, forward) + 0.62f * dot(n, up) - 0.12f * dot(n, right));
        const float shade = std::min(1.0f, 0.27f + 0.73f * lit);
        std::array<std::uint8_t, 3> colour{};
        for (std::size_t i = 0; i < 3; ++i)
            colour[i] = static_cast<std::uint8_t>(kPart[i] * shade);

        const float inv = 1.0f / area;
        for (std::int32_t y = y0; y < y1; ++y) {
            const float py = static_cast<float>(y) + 0.5f;
            for (std::int32_t x = x0; x < x1; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float wb = ((px - a.x) * (c.y - a.y) - (py - a.y) * (c.x - a.x)) * inv;
                const float wc = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) * inv;
                const float wa = 1.0f - wb - wc;
                // A hair of tolerance: no pinholes between neighbours.
                if (wa < -1e-5f || wb < -1e-5f || wc < -1e-5f) continue;
                const float depth = wa * a.depth + wb * b.depth + wc * c.depth;
                const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) +
                               static_cast<std::size_t>(x);
                if (depth >= out.depth[i]) continue;
                out.depth[i] = depth;
                std::copy(colour.begin(), colour.end(),
                          out.rgb.begin() + static_cast<std::ptrdiff_t>(i * 3));
            }
        }
    }
}

}  // namespace platypus::viewer
