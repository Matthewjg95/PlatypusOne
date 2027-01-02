// PlatypusOS vision — the photo as seen from straight above, without the lens.
//
// A lens bends the picture (11 % at the corner in the one real photo,
// scan-0053) and a tilted camera squashes it, so one scale from the area of the
// printed square is wrong everywhere but at the square. The sides of the square
// are straight in reality: how they bow in the photo gives the lens, one number,
// and the four straightened sides give the tilt. The photo is then drawn again
// with both taken out, and everything that measures works on that one.
//
// The lens comes first. Tilt worked out from bent sides is wrong, and the error
// grows with the distance to the part. So when the square says too little about
// the lens, neither is corrected and `why` says so.
//
// Not known here: whether the print is a true square, how far the part's upper
// face lies above the paper, and a lens that is not centred in the picture or
// needs more than one number. The photo must not be cropped.
#pragma once

#include <platypus/hal/ICamera.hpp>
#include <platypus/vision/ScoutAnalyzer.hpp>

#include <array>
#include <optional>
#include <string>

namespace platypus::vision {

struct PointPx {
    double x = 0.0, y = 0.0;  ///< integers are pixel centres
};

struct StraightPhoto {
    std::optional<hal::Frame> frame;  ///< Gray8; empty when nothing was corrected
    std::string why;                  ///< then: what was in the way, for a person

    /// Shift of the photo's corner that the lens causes, as a share of its
    /// distance from the middle; positive when it was pulled in (barrel).
    double lens = 0.0;
    double lensDoubt = 0.0;                      ///< two standard deviations of `lens`
    double tiltDeg = 0.0;                        ///< what is left after the lens
    double bowBeforePx = 0.0, bowAfterPx = 0.0;  ///< how far the sides stray from straight

    /// From `frame` back to the photo it was made from.
    [[nodiscard]] PointPx toPhoto(PointPx p) const noexcept;
    /// What the doubt about the lens means for a length near this point of
    /// `frame`, as a share of it.
    [[nodiscard]] double lengthDoubt(PointPx p) const noexcept;

    std::array<double, 9> matrix{1, 0, 0, 0, 1, 0, 0, 0, 1};  ///< `frame` to the bent-back photo
    double midX = 0.0, midY = 0.0;                            ///< of the photo
};

/// `reference` is the printed square analyzeFrame() found in `photo`.
[[nodiscard]] StraightPhoto straightenPhoto(const hal::Frame& photo, const BlobStats& reference);

}  // namespace platypus::vision
