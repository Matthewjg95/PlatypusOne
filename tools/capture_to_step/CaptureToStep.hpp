// One stored capture to one editable STEP file.
#pragma once

#include <platypus/export/SheetProfile.hpp>
#include <platypus/hal/ICamera.hpp>

#include <map>
#include <string>
#include <vector>

namespace platypus::capture {

struct Options {
    double thicknessMm = 0.0;  ///< a top-down photo cannot show it, so it is required
    double referenceMm = 20.0;
    /// Sizes a person measured, by dimension id ("hole1", "outer.side1"); used
    /// instead of the photo's. The rest of that outline follows (enterSizes).
    /// Also distances that place a hole ("hole1-outer.side2"); see distanceOf().
    std::map<std::string, double> set;
    /// Known sizes to compare with, by dimension id. Never changes the part.
    std::map<std::string, double> truth;
    bool recoverRim = true;  ///< look for the edge beyond a glint (RimGlint.hpp)
    bool straighten = true;  ///< take out lens and tilt first (StraightPhoto.hpp)
    std::string name = "part";
    std::string source;  ///< named in the STEP file and the report
    std::string timestampUtc = "1970-01-01T00:00:00Z";
};

struct Dimension {
    std::string id;  ///< "hole1" (a diameter), "outer.side1", "outer.radius1", "hole2.width"...
    double mm = 0.0;
    double measuredMm = 0.0;  ///< from the photo; differs from mm when this or a neighbour was set
};

struct Result {
    std::string error;  ///< empty on success
    exporter::SheetProfile profile;
    std::vector<Dimension> dimensions;
    std::vector<Dimension> distances;  ///< "hole1-hole2", "hole1-outer.side1": where holes are
    std::string step;
    std::string report;         ///< for a person: sizes, fit, warnings, size error
    bool straightened = false;  ///< lens and tilt were taken out
    double lengthDoubt = 0.0;   ///< left by the lens at the part, as a share of a length
    double rimShare = 0.0;      ///< part of the outer edge moved beyond a glint
    double worstErrorMm = 0.0;  ///< photo against truth, largest absolute value
    [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};

[[nodiscard]] Result convert(const hal::Frame& taken, const Options& options);

/// The built-in example: a 34 x 40 mm plate turned by 5 degrees, a 12 mm hole
/// in the middle and four 4.5 mm holes, drawn beside the 20 mm square. Fills
/// in the thickness and the true sizes.
[[nodiscard]] hal::Frame examplePlate(Options& options);

}  // namespace platypus::capture
