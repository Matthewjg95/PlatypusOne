#include "CaptureToStep.hpp"

#include <platypus/export/StepExport.hpp>
#include <platypus/hal/testing/SyntheticScene.hpp>
#include <platypus/vision/RimGlint.hpp>
#include <platypus/vision/ScoutAnalyzer.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numbers>

namespace platypus::capture {

namespace {

using exporter::LoopKind;

/// How wide a rounded rim can be: assumed, about half the thickness of a 2 mm part.
constexpr double kRimReachMm = 1.0;

template <typename... Args>
std::string format(const char* pattern, Args... args) {
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), pattern, args...);
    return buffer;
}

std::vector<exporter::ProfileLoop*> loopsOf(exporter::SheetProfile& profile) {
    std::vector<exporter::ProfileLoop*> loops{&profile.outer};
    for (auto& hole : profile.holes)
        loops.push_back(&hole);
    return loops;
}

}  // namespace

Result convert(const hal::Frame& frame, const Options& options) {
    Result result;
    const auto fail = [&](std::string why) {
        result.error = std::move(why);
        return result;
    };
    if (!(options.thicknessMm > 0.0) || !std::isfinite(options.thicknessMm))
        return fail("the thickness must be a positive number of millimetres");

    const auto analyzed = vision::analyzeFrame(frame, {options.referenceMm});
    if (!analyzed.ok())
        return fail("the photo cannot be measured: " +
                    std::string(vision::to_string(analyzed.error)));
    const auto& a = *analyzed.analysis;
    if (a.subject.touchesBorder) return fail("the part runs out of the photo");

    vision::RimRecovery rim{a.subjectOutlinePx};
    if (options.recoverRim)
        rim = vision::recoverRim(frame, a.subjectOutlinePx, kRimReachMm / a.mmPerPixel);
    result.rimShare = rim.share;
    result.profile = exporter::fitProfile(rim.outline, a.mmPerPixel);
    if (result.profile.outer.id.empty()) return fail("no outline was found");

    std::string sizes, warnings;
    if (rim.changed())
        sizes += format(
            "glint on the rim: %.0f %% of the outer edge was moved out to the dark line beyond "
            "it, by up to %.2f mm\n",
            100.0 * rim.share, rim.largestShiftPx * a.mmPerPixel);
    const auto warn = [&](const std::string& line) { warnings += "WARNING: " + line + "\n"; };
    std::size_t used = 0;
    for (auto* loop : loopsOf(result.profile)) {
        const auto given = options.set.find(loop->id);
        const std::string fit = format("fit rms %.2f mm, worst %.2f mm", loop->rmsMm, loop->maxMm);
        switch (loop->kind) {
            case LoopKind::Circle: {
                Dimension d{loop->id, loop->diameter, loop->diameter};
                if (given != options.set.end()) {
                    ++used;
                    if (!(given->second > 0.0) || !std::isfinite(given->second))
                        return fail("the size given for " + loop->id + " is not positive");
                    d.mm = loop->diameter = given->second;
                    loop->corrected = true;
                }
                sizes +=
                    format("%-7s circle   diameter %.2f mm at (%.2f, %.2f), %s\n", loop->id.c_str(),
                           d.mm, loop->centre.x, loop->centre.y, fit.c_str());
                if (loop->corrected)
                    sizes +=
                        format("        entered by hand; the photo says %.2f mm\n", d.measuredMm);
                if (loop->rough && !loop->corrected)
                    warn(loop->id +
                         " is taken as a circle but its edge is uneven (glint, shadow "
                         "or not round): check it with calipers and use --set " +
                         loop->id + "=MM");
                result.dimensions.push_back(d);
                break;
            }
            case LoopKind::Polygon: {
                sizes += format("%-7s polygon  %zu sides, %s\n", loop->id.c_str(),
                                loop->corners.size(), fit.c_str());
                for (std::size_t i = 0; i < loop->corners.size(); ++i) {
                    const auto& p = loop->corners[i];
                    const auto& q = loop->corners[(i + 1) % loop->corners.size()];
                    const double length = std::hypot(q.x - p.x, q.y - p.y);
                    result.dimensions.push_back(
                        {loop->id + ".side" + std::to_string(i + 1), length, length});
                    sizes += format("        side%zu %.2f mm\n", i + 1, length);
                }
                break;
            }
            case LoopKind::Rounded: {
                const auto size = [&](const std::string& what, double mm) {
                    result.dimensions.push_back({loop->id + "." + what, mm, mm});
                };
                if (const auto slot = exporter::slotSize(*loop)) {
                    size("width", slot->width);
                    size("length", slot->length);
                    sizes +=
                        format("%-7s slot     %.2f mm wide, %.2f mm long at (%.2f, %.2f), %s\n",
                               loop->id.c_str(), slot->width, slot->length, loop->centre.x,
                               loop->centre.y, fit.c_str());
                    break;
                }
                std::size_t sides = 0, arcs = 0;
                std::string lines;
                for (std::size_t i = 0; i < loop->corners.size(); ++i) {
                    const double radius = loop->arcs[i].radius;
                    const bool arc = radius > 0.0;
                    const auto what =
                        (arc ? "radius" : "side") + std::to_string(++(arc ? arcs : sides));
                    const double mm = arc ? radius : exporter::sideLength(*loop, i);
                    size(what, mm);
                    lines += format("        %s %.2f mm%s\n", what.c_str(), mm,
                                    arc && !loop->arcs[i].outward ? " (inwards)" : "");
                }
                sizes += format("%-7s rounded  %zu sides, %zu arcs, %s\n", loop->id.c_str(), sides,
                                arcs, fit.c_str()) +
                         "        (a side counts to where it would meet the next one without "
                         "the arc)\n" +
                         lines;
                break;
            }
            case LoopKind::Traced:
                sizes += format("%-7s traced   %zu short segments\n", loop->id.c_str(),
                                loop->corners.size());
                warn(loop->id +
                     " has curves this version cannot name (not sides and arcs): it "
                     "is in the file as short straight pieces");
                break;
        }
    }
    if (used != options.set.size())
        return fail("--set names something that is not a circle of this part\n" + sizes);
    if (a.cameraTiltDeg >= vision::kTiltWarningDeg)
        warn(format("the camera was tilted by about %.0f degrees: sizes read wrong",
                    a.cameraTiltDeg));

    std::string errors;
    std::size_t compared = 0;
    for (const auto& d : result.dimensions) {
        const auto truth = options.truth.find(d.id);
        if (truth == options.truth.end()) continue;
        ++compared;
        const double error = d.measuredMm - truth->second;
        result.worstErrorMm = std::max(result.worstErrorMm, std::abs(error));
        errors += format("size error %-12s %+.2f mm (photo %.2f, true %.2f)\n", d.id.c_str(), error,
                         d.measuredMm, truth->second);
    }
    if (compared != options.truth.size())
        return fail("--truth names a size this part does not have\n" + sizes);
    if (compared) errors += format("largest size error %.2f mm\n", result.worstErrorMm);

    if (const auto why = exporter::profileProblem(result.profile); !why.empty())
        return fail("no solid can be made: " + why + "\n" + sizes);
    const std::string origin =
        "From one photo (" + options.source + "), " + format("%.4f mm/px", a.mmPerPixel) +
        format(", thickness %.2f mm entered by hand; not checked against the part",
               options.thicknessMm);
    result.step = exporter::stepSheet(result.profile, options.thicknessMm,
                                      {options.name, origin, options.timestampUtc});
    if (result.step.empty()) return fail("the STEP file could not be written");
    result.report = origin + "\n" + sizes + errors + warnings;
    return result;
}

hal::Frame examplePlate(Options& options) {
    constexpr double kPxPerMm = 9.0;
    constexpr double angle = 5.0 * std::numbers::pi / 180.0;
    constexpr double cx = 410.0, cy = 240.0;
    hal::testing::SyntheticScene scene;
    scene.addSquare(20, 150, 180);
    scene.addRect(cx, cy, 34.0 * kPxPerMm, 40.0 * kPxPerMm, angle);
    scene.addBore(cx, cy, 6.0 * kPxPerMm);
    for (const double u : {-12.0, 12.0})
        for (const double v : {-15.0, 15.0})
            scene.addBore(cx + (u * std::cos(angle) - v * std::sin(angle)) * kPxPerMm,
                          cy + (u * std::sin(angle) + v * std::cos(angle)) * kPxPerMm,
                          2.25 * kPxPerMm);
    options.thicknessMm = 3.0;
    options.source = "built-in example plate, drawn, not photographed";
    // Holes are numbered by size, largest first.
    options.truth = {{"outer.side1", 34.0}, {"outer.side2", 40.0}, {"outer.side3", 34.0},
                     {"outer.side4", 40.0}, {"hole1", 12.0},       {"hole2", 4.5},
                     {"hole3", 4.5},        {"hole4", 4.5},        {"hole5", 4.5}};
    return scene.yuyvFrame();
}

}  // namespace platypus::capture
