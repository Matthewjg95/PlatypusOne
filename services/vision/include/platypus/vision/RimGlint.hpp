// PlatypusOS vision — a glint on a part's rim is not paper.
//
// A rounded metal rim reflects the lamp: a strip as bright as the paper runs
// just inside the true edge, the threshold takes it for paper, and the traced
// outline gets a notch. What gives the strip away is the thin dark line of rim
// outside it. Going outward from the traced edge, brightness rises, falls again
// and only then reaches the paper. A plain edge and a shadow only rise.
//
// Where that second dark line is seen, the outline is moved out to its far
// side, half way between the line and the paper. Everywhere else it stays as
// traced, and a strip only counts where it is clearly brighter than paper or
// continues one that is: nothing is assumed about the shape of the part, and a glint that
// reaches the very edge without a dark line outside it stays a notch.
//
// Holes are not touched. Beyond the glint on the edge of a hole comes its wall,
// which a camera that is not exactly above sees at a slant: on the one real
// bore there is (scan-0053) the dark line was the wall, 0.4 mm too far in.
#pragma once

#include <platypus/geometry/Types.hpp>
#include <platypus/hal/ICamera.hpp>

namespace platypus::vision {

struct RimRecovery {
    geometry::Outline2 outline;  ///< the given one where nothing was found
    double share = 0.0;          ///< part of the outer edge that was moved, 0 to 1
    double largestShiftPx = 0.0;
    [[nodiscard]] bool changed() const noexcept { return largestShiftPx > 0.0; }
};

/// `outlinePx` is the traced outline of `frame` (ScoutAnalysis). The search
/// goes at most `reachPx` beyond it. Returns it unchanged when the frame cannot
/// be read.
[[nodiscard]] RimRecovery recoverRim(const hal::Frame& frame, const geometry::Outline2& outlinePx,
                                     double reachPx);

}  // namespace platypus::vision
