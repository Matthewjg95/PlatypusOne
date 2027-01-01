// Internal to the export service: straight sides and arcs behind an outline.
#pragma once

#include <platypus/export/SheetProfile.hpp>

#include <vector>

namespace platypus::exporter {

/// Corners and arcs of the closed counter-clockwise outline `pts` (even steps
/// of about half a pixel), or a loop without corners when it is not made of
/// straight sides and arcs between them. Says nothing about how good the fit
/// is; that is for the caller to judge.
[[nodiscard]] ProfileLoop fitRounded(const std::vector<PointMm>& pts, double mmPerPx);

}  // namespace platypus::exporter
