// PlatypusOS services: a flat part as a STEP solid (ISO 10303-21, AP214).
//
// Extrudes a SheetProfile from z = 0 to z = thickness. Circles and arcs become
// real cylinders and straight sides real planes, so CAD programs can pick a hole
// and change its diameter; nothing is a mesh. Written directly because the
// device has no CAD kernel; tools/capture_to_step/check_step.py reads the
// result with an independent one.
#pragma once

#include <platypus/export/SheetProfile.hpp>

#include <string>

namespace platypus::exporter {

struct StepInfo {
    std::string name = "part";
    std::string description;   ///< where the numbers come from
    std::string timestampUtc;  ///< "2026-12-31T00:00:00Z"
};

/// The STEP file's contents, or empty when the thickness is not a positive
/// number or profileProblem() finds something. Deterministic.
[[nodiscard]] std::string stepSheet(const SheetProfile& profile, double thicknessMm,
                                    const StepInfo& info);

}  // namespace platypus::exporter
