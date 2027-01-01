// PlatypusOS services: from a traced outline to a flat part someone can edit.
//
// A traced silhouette is a few hundred short segments. A CAD user needs the
// circle and the straight sides behind them. fitProfile() replaces each loop by
//
//   Circle   centre and diameter (equal area, as the analyzer reports holes;
//            where a notch or bump strays from an edge that is otherwise
//            round, the circle through the rest: see leftOut)
//   Polygon  straight sides, a line fitted to each, corners where lines meet
//   Rounded  straight sides and arcs: slots, fillets, rounded corners, a round
//            shape with a flat
//   Traced   the outline as it was, when none of these explains it
//
// and says for each how far the outline is from the fitted shape. Nothing is
// snapped to round numbers or right angles: that would be inference.
//
// An arc is made tangent to the sides beside it unless the outline contradicts
// that by more than about half a pixel; this is the one assumption.
//
// Known limits: two arcs that meet without a straight side between them, and
// free curves, stay Traced; an outline under
// about 12 px radius cannot tell a hexagon from a circle (an octagon: 20 px);
// a corner cut by less than about 4 px along each side reads as sharp; a nearly round shape
// (a 10 % oval, a square with very large corner radii) is called a circle with
// `rough` set.
#pragma once

#include <platypus/geometry/Types.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace platypus::exporter {

/// Millimetres in double: float would show in the last digits of a CAD file.
struct PointMm {
    double x = 0.0, y = 0.0;
};

enum class LoopKind : std::uint8_t { Circle, Polygon, Rounded, Traced };
[[nodiscard]] std::string_view to_string(LoopKind kind) noexcept;

/// Replaces the straight edge from one corner to the next. A radius of 0 means
/// that the edge is straight.
struct ArcMm {
    PointMm centre;
    double radius = 0.0;
    bool outward = true;  ///< bulges out of the loop, so it runs counter-clockwise
};

struct ProfileLoop {
    std::string id;  ///< "outer", "hole1", "hole2", ...
    LoopKind kind = LoopKind::Traced;
    PointMm centre;                ///< area centroid (Circle: the centre)
    double diameter = 0.0;         ///< Circle only
    std::vector<PointMm> corners;  ///< all but Circle: counter-clockwise, y up
    std::vector<ArcMm> arcs{};     ///< Rounded only: arcs[i] is the edge after corners[i]
    double rmsMm = 0.0;            ///< outline to fitted shape; 0 for Traced
    double maxMm = 0.0;
    bool rough = false;      ///< a circle, but the outline strays by more than noise
    bool corrected = false;  ///< size entered by a person, not measured
    double leftOut = 0.0;    ///< Circle only: share of the edge that strays and was not used
};

/// CAD axes in mm: y up, origin at the outer outline's bounding-box minimum
/// (the same frame as outline.dxf).
struct SheetProfile {
    ProfileLoop outer;
    std::vector<ProfileLoop> holes;
};

[[nodiscard]] SheetProfile fitProfile(const geometry::Outline2& outlinePx, double mmPerPx);

/// A slot: two parallel sides closed by two half circles.
struct SlotSize {
    double width = 0.0, length = 0.0;  ///< overall, rounded ends included
};
[[nodiscard]] std::optional<SlotSize> slotSize(const ProfileLoop& loop);

/// Length of the edge after corner i as a drawing states it. A side that ends
/// in a fillet counts to where the sides would meet without the fillet.
[[nodiscard]] double sideLength(const ProfileLoop& loop, std::size_t i);

struct NamedSize {
    std::string name;  ///< "" (a circle's diameter), "width", "length", "side1", "radius1"...
    double mm = 0.0;
};
/// The sizes a person can read off a loop and enter; none for Traced.
[[nodiscard]] std::vector<NamedSize> namedSizes(const ProfileLoop& loop);

/// Gives a loop the sizes a person measured, by name. Side directions and the
/// radii that were not entered stay as they are if the entered sizes allow it,
/// smooth joints stay smooth, and everything moves as little as possible, so a
/// wider plate grows to both sides. Sizes that hang together with the entered
/// ones change too: the opposite side of a rectangle follows. A slot keeps its
/// middle and axis. Returns why it is not possible (the loop is then left
/// alone), or empty.
[[nodiscard]] std::string enterSizes(ProfileLoop& loop, const std::map<std::string, double>& sizes);

/// A distance that says where a hole is, by id; nothing when the part has no
/// such distance. The middle of a round hole or a slot, and square to a side:
///
///   hole1-hole2        middle to middle
///   hole1-outer.side2  middle to the line of that side
///   hole1-outer        middle to the middle of a round or slotted part
///   hole1-hole2.wall, hole1-outer.side2.wall   what calipers read between the
///                      edges, round holes only
///
/// Either end may come first.
[[nodiscard]] std::optional<double> distanceOf(const SheetProfile& profile, const std::string& id);

/// Every middle-to-middle and middle-to-side distance, each once.
[[nodiscard]] std::vector<NamedSize> namedDistances(const SheetProfile& profile);

/// Moves the holes to the distances a person measured, by id. Holes keep size
/// and direction, the outer outline stays, and the holes move as little as
/// possible in sum: one distance to a side moves a hole square to that side, one
/// between two holes moves both by half. Enter sizes first. Distances that
/// contradict each other are refused, not averaged; one that the others already
/// give to 0.03 mm (calipers) is accepted and changes nothing. Returns why it is not possible (the
/// profile is then left alone), or empty.
[[nodiscard]] std::string enterDistances(SheetProfile& profile,
                                         const std::map<std::string, double>& distances);

/// Why this profile cannot become a solid (crossing sides, a hole that leaves
/// the part or meets another), or empty when it can.
[[nodiscard]] std::string profileProblem(const SheetProfile& profile);

}  // namespace platypus::exporter
