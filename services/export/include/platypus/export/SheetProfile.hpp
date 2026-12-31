// PlatypusOS services: from a traced outline to a flat part someone can edit.
//
// A traced silhouette is a few hundred short segments. A CAD user needs the
// circle and the straight sides behind them. fitProfile() replaces each loop by
//
//   Circle   centre and diameter (equal area, as the analyzer reports holes)
//   Polygon  straight sides, a line fitted to each, corners where lines meet
//   Traced   the outline as it was, when neither explains it
//
// and says for each how far the outline is from the fitted shape. Nothing is
// snapped to round numbers or right angles: that would be inference.
//
// Known limits: fillets, slots and arcs stay Traced; an outline under
// about 12 px radius cannot tell a hexagon from a circle (an octagon: 20 px);
// a corner cut by less than about 4 px along each side reads as sharp; a nearly round shape
// (a 10 % oval, a square with very large corner radii) is called a circle with
// `rough` set.
#pragma once

#include <platypus/geometry/Types.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace platypus::exporter {

/// Millimetres in double: float would show in the last digits of a CAD file.
struct PointMm {
    double x = 0.0, y = 0.0;
};

enum class LoopKind : std::uint8_t { Circle, Polygon, Traced };
[[nodiscard]] std::string_view to_string(LoopKind kind) noexcept;

struct ProfileLoop {
    std::string id;  ///< "outer", "hole1", "hole2", ...
    LoopKind kind = LoopKind::Traced;
    PointMm centre;                ///< area centroid (Circle: the centre)
    double diameter = 0.0;         ///< Circle only
    std::vector<PointMm> corners;  ///< Polygon and Traced: counter-clockwise, y up
    double rmsMm = 0.0;            ///< outline to fitted shape; 0 for Traced
    double maxMm = 0.0;
    bool rough = false;      ///< a circle, but the outline strays by more than noise
    bool corrected = false;  ///< size entered by a person, not measured
};

/// CAD axes in mm: y up, origin at the outer outline's bounding-box minimum
/// (the same frame as outline.dxf).
struct SheetProfile {
    ProfileLoop outer;
    std::vector<ProfileLoop> holes;
};

[[nodiscard]] SheetProfile fitProfile(const geometry::Outline2& outlinePx, double mmPerPx);

/// Why this profile cannot become a solid (crossing sides, a hole that leaves
/// the part or meets another), or empty when it can.
[[nodiscard]] std::string profileProblem(const SheetProfile& profile);

}  // namespace platypus::exporter
