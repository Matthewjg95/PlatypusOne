// Internal to the export service: what its source files share about loops of
// straight sides and arcs.
#pragma once

#include <platypus/export/SheetProfile.hpp>

#include <vector>

namespace platypus::exporter {

/// Corners and arcs of the closed counter-clockwise outline `pts` (even steps
/// of about half a pixel), or a loop without corners when it is not made of
/// straight sides and arcs between them. Says nothing about how good the fit
/// is; that is for the caller to judge.
[[nodiscard]] ProfileLoop fitRounded(const std::vector<PointMm>& pts, double mmPerPx);

/// How far an arc turns from a to b, in its own direction; 0 to 2 pi.
[[nodiscard]] double sweep(const ArcMm& arc, const PointMm& a, const PointMm& b);

/// Puts `centre` back on the area's centroid after corners or arcs moved.
void recentre(ProfileLoop& loop);

}  // namespace platypus::exporter
