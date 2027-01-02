#include "CaptureToStep.hpp"

#include <platypus/export/StepExport.hpp>
#include <platypus/hal/testing/SyntheticScene.hpp>
#include <platypus/vision/RimGlint.hpp>
#include <platypus/vision/ScoutAnalyzer.hpp>
#include <platypus/vision/StraightPhoto.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <map>
#include <numbers>
#include <string>
#include <vector>

namespace platypus::capture {

namespace {

using exporter::LoopKind;

/// How wide a rounded rim can be: assumed, about half the thickness of a 2 mm part.
constexpr double kRimReachMm = 1.0;

/// An entered size this far from the photo is more likely the wrong side than a
/// bad photo; the worst real case so far was 0.72 mm.
constexpr double kSurprisingMm = 1.0;
constexpr double kSurprisingShare = 0.1;

template <typename... Args>
std::string format(const char* pattern, Args... args) {
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), pattern, args...);
    return buffer;
}

template <typename Profile>
auto loopsOf(Profile& profile) {
    std::vector loops{&profile.outer};
    for (auto& hole : profile.holes)
        loops.push_back(&hole);
    return loops;
}

bool isInwards(const exporter::ProfileLoop& loop, std::size_t i) {
    return loop.arcs[i].radius > 0.0 && !loop.arcs[i].outward;
}

}  // namespace

Result convert(const hal::Frame& taken, const Options& options) {
    Result result;
    const auto fail = [&](std::string why) {
        result.error = std::move(why);
        return result;
    };
    if (!(options.thicknessMm > 0.0) || !std::isfinite(options.thicknessMm))
        return fail("the thickness must be a positive number of millimetres");

    auto analyzed = vision::analyzeFrame(taken, {options.referenceMm});
    if (!analyzed.ok())
        return fail("the photo cannot be measured: " +
                    std::string(vision::to_string(analyzed.error)));
    vision::StraightPhoto straight;
    straight.why = "switched off";
    if (options.straighten) {
        straight = vision::straightenPhoto(taken, analyzed.analysis->reference);
        if (straight.frame) {
            analyzed = vision::analyzeFrame(*straight.frame, {options.referenceMm});
            if (!analyzed.ok())
                return fail("the straightened photo cannot be measured: " +
                            std::string(vision::to_string(analyzed.error)) +
                            "; --as-photographed leaves lens and tilt in");
        }
    }
    const auto& frame = straight.frame ? *straight.frame : taken;
    const auto& a = *analyzed.analysis;
    if (a.subject.touchesBorder) return fail("the part runs out of the photo");
    for (const auto& p : a.subjectOutlinePx.outer) {
        if (!straight.frame) break;
        const auto q = straight.toPhoto({p.x, p.y});
        if (q.x < 0.5 || q.y < 0.5 || q.x > taken.mode().width - 1.5 ||
            q.y > taken.mode().height - 1.5)
            return fail("the part runs out of the photo");
        result.lengthDoubt = std::max(result.lengthDoubt, straight.lengthDoubt({p.x, p.y}));
    }
    result.straightened = straight.frame.has_value();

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
    if (straight.frame)
        sizes += format(
            "lens and tilt taken out, as the square shows them: lens %.1f %% at the corner of the "
            "photo, tilt %.0f degrees; what is not known about the lens is %.1f %% of a length "
            "here\n",
            100.0 * straight.lens, straight.tiltDeg, 100.0 * result.lengthDoubt);
    else if (options.straighten)
        warn("lens and tilt are still in the sizes: " + straight.why);
    const auto surprising = [](double mm, double before) {
        return std::abs(mm - before) > std::max(kSurprisingMm, kSurprisingShare * before);
    };
    const auto ask = [&](const std::string& id, double mm, double before) {
        warn(
            format("%s was entered as %.2f mm but the photo says %.2f mm: is it the "
                   "right one?",
                   id.c_str(), mm, before));
    };
    std::map<std::string, std::map<std::string, double>> entered;
    std::map<std::string, double> places;
    for (const auto& [id, mm] : options.set) {
        if (id.find('-') != std::string::npos) {
            places[id] = mm;
            continue;
        }
        const auto dot = id.find('.');
        entered[id.substr(0, dot)][dot == std::string::npos ? "" : id.substr(dot + 1)] = mm;
    }
    std::string refused;
    const auto photoProfile = result.profile;
    const auto known = entered;  // enterSizes() first for all: a distance counts from the new side
    for (auto* loop : loopsOf(result.profile))
        if (const auto given = entered.extract(loop->id))
            if (const auto why = exporter::enterSizes(*loop, given.mapped()); !why.empty())
                refused += why + "\n";
    if (refused.empty())
        if (const auto why = exporter::enterDistances(result.profile, places); !why.empty())
            refused += why + "\n";

    const auto photoLoops = loopsOf(photoProfile);
    auto photoLoop = photoLoops.begin();
    for (auto* loop : loopsOf(result.profile)) {
        const std::string fit = format("fit rms %.2f mm, worst %.2f mm", loop->rmsMm, loop->maxMm);
        const auto photo = exporter::namedSizes(**photoLoop++);
        const auto given = known.find(loop->id);

        // What a size was before, when it is no longer what the photo says.
        const auto now = exporter::namedSizes(*loop);
        std::vector<std::string> notes(now.size());
        for (std::size_t i = 0; i < now.size(); ++i) {
            const auto& [name, mm] = now[i];
            const auto id = name.empty() ? loop->id : loop->id + "." + name;
            const double before = photo[i].mm;
            result.dimensions.push_back({id, mm, before});
            if (given != known.end() && given->second.contains(name)) {
                notes[i] = format("entered by hand; the photo says %.2f mm", before);
                if (surprising(mm, before)) ask(id, mm, before);
            } else if (std::abs(mm - before) >= 0.005) {
                notes[i] = format("follows the entered sizes; the photo says %.2f mm", before);
            }
        }
        const auto lines = [&] {
            std::string out;
            for (std::size_t i = 0; i < now.size(); ++i)
                out +=
                    format("        %s %.2f mm", now[i].name.c_str(), now[i].mm) +
                    (loop->kind == LoopKind::Rounded && isInwards(*loop, i) ? " (inwards)" : "") +
                    (notes[i].empty() ? "" : ", " + notes[i]) + "\n";
            return out;
        };
        switch (loop->kind) {
            case LoopKind::Circle:
                sizes +=
                    format("%-7s circle   diameter %.2f mm at (%.2f, %.2f), %s\n", loop->id.c_str(),
                           loop->diameter, loop->centre.x, loop->centre.y, fit.c_str());
                if (loop->leftOut > 0.0)
                    sizes += format(
                        "        through %.0f %% of the edge; the rest strays from it (glint, "
                        "shadow or a real notch)\n",
                        100.0 * (1.0 - loop->leftOut));
                if (!notes[0].empty()) sizes += "        " + notes[0] + "\n";
                if (loop->rough && !loop->corrected)
                    warn(loop->id +
                         " is taken as a circle but its edge is uneven (glint, shadow "
                         "or not round): check it with calipers and use --set " +
                         loop->id + "=MM");
                break;
            case LoopKind::Polygon:
                sizes += format("%-7s polygon  %zu sides, %s\n", loop->id.c_str(),
                                loop->corners.size(), fit.c_str()) +
                         lines();
                break;
            case LoopKind::Rounded: {
                if (const auto slot = exporter::slotSize(*loop)) {
                    sizes +=
                        format("%-7s slot     %.2f mm wide, %.2f mm long at (%.2f, %.2f), %s\n",
                               loop->id.c_str(), slot->width, slot->length, loop->centre.x,
                               loop->centre.y, fit.c_str());
                    for (std::size_t i = 0; i < now.size(); ++i)
                        if (!notes[i].empty())
                            sizes += "        " + now[i].name + " " + notes[i] + "\n";
                    break;
                }
                const auto arcs = static_cast<std::size_t>(
                    std::count_if(loop->arcs.begin(), loop->arcs.end(),
                                  [](const exporter::ArcMm& arc) { return arc.radius > 0.0; }));
                sizes += format("%-7s rounded  %zu sides, %zu arcs, %s\n", loop->id.c_str(),
                                loop->corners.size() - arcs, arcs, fit.c_str()) +
                         "        (a side counts to where it would meet the next one without "
                         "the arc)\n" +
                         lines();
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
    const auto before = exporter::namedDistances(photoProfile);
    const auto after = exporter::namedDistances(result.profile);
    for (std::size_t i = 0; i < after.size(); ++i)
        result.distances.push_back({after[i].name, after[i].mm, before[i].mm});
    if (!after.empty()) {
        sizes += "distances from the middle of a hole, in mm (enter one with --set " +
                 after.front().name + "=MM)\n";
        std::string from;
        for (const auto& [id, mm] : after) {
            const auto dash = id.find('-');
            const auto hole = id.substr(0, dash);
            if (hole == from)
                sizes += ", ";
            else
                sizes += (from.empty() ? "" : "\n") + format("%-7s to ", hole.c_str());
            from = hole;
            sizes += id.substr(dash + 1) + format(" %.2f", mm);
        }
        sizes += "\n";
    }
    if (refused.empty()) {
        for (const auto& [id, mm] : places) {
            const double photo = exporter::distanceOf(photoProfile, id).value_or(0.0);
            const double got = exporter::distanceOf(result.profile, id).value_or(0.0);
            sizes += id + format(" %.2f mm, entered by hand; the photo says %.2f mm", mm, photo) +
                     (std::abs(got - mm) < 0.005
                          ? ""
                          : format("; the others entered make it %.2f mm, which is used", got)) +
                     "\n";
            if (surprising(mm, photo)) ask(id, mm, photo);
        }
        for (std::size_t i = 0; i < photoProfile.holes.size(); ++i) {
            const auto &p = photoProfile.holes[i].centre, &q = result.profile.holes[i].centre;
            const double moved = std::hypot(q.x - p.x, q.y - p.y);
            if (moved >= 0.005)
                sizes += photoProfile.holes[i].id +
                         format(" was moved by %.2f mm to meet the entered distances\n", moved);
        }
    }
    for (const auto& [id, unused] : entered)
        refused += "this part has no " + id + "\n";
    if (!refused.empty()) return fail("--set: " + refused + "the sizes are\n" + sizes);
    if (a.cameraTiltDeg >= vision::kTiltWarningDeg)
        warn(format("the camera was tilted by about %.0f degrees: sizes read wrong",
                    a.cameraTiltDeg));

    std::string errors;
    std::size_t compared = 0;
    auto measured = result.dimensions;
    for (const auto& [id, mm] : options.truth)
        if (const auto photo = exporter::distanceOf(photoProfile, id))
            measured.push_back({id, *photo, *photo});
    for (const auto& d : measured) {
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
