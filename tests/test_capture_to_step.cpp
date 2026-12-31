// Photo to STEP: the shapes that are found, the size error against known parts,
// and a solid whose edges close. An independent CAD kernel reads the same files
// in tools/capture_to_step/check_step.py (not part of CI).
#include "CaptureFile.hpp"
#include "CaptureToStep.hpp"

#include <platypus/export/StepExport.hpp>
#include <platypus/hal/testing/SyntheticScene.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace {

using namespace platypus;
using exporter::LoopKind;
using hal::testing::SyntheticScene;

constexpr double kPi = 3.14159265358979;

/// Loops drawn directly, 1 px = 0.1 mm, without a camera in between.
geometry::Outline2 ring(double radius, int points, double squash = 1.0) {
    geometry::Outline2 o;
    for (int i = 0; i < points; ++i) {
        const double a = 2.0 * kPi * i / points;
        o.outer.push_back({static_cast<float>(200 + radius * std::cos(a)),
                           static_cast<float>(200 + radius * squash * std::sin(a))});
    }
    return o;
}

/// Every entity is defined once, every reference exists, and every edge of the
/// solid is used exactly twice, in opposite directions: the solid is closed.
void assert_closed_solid(const std::string& step) {
    std::map<std::string, std::string> entities;
    for (std::size_t at = step.find("DATA;\n") + 6; step[at] == '#';) {
        const auto end = step.find(";\n", at), eq = step.find('=', at);
        assert(
            entities.emplace(step.substr(at, eq - at), step.substr(eq + 1, end - eq - 1)).second);
        at = end + 2;
    }
    std::map<std::string, int> forward, backward;
    for (const auto& [id, body] : entities) {
        for (auto at = body.find('#'); at != std::string::npos; at = body.find('#', at + 1)) {
            const auto end = body.find_first_not_of("0123456789", at + 1);
            assert(entities.count(body.substr(at, end - at)) == 1);
        }
        if (body.rfind("ORIENTED_EDGE", 0) != 0) continue;
        const auto at = body.find('#');
        const auto edge = body.substr(at, body.find(',', at) - at);
        (body.find(".T.") != std::string::npos ? forward : backward)[edge]++;
    }
    assert(!forward.empty() && forward.size() == backward.size());
    for (const auto& [edge, uses] : forward)
        assert(uses == 1 && backward[edge] == 1);
}

std::size_t count(const std::string& text, const std::string& what) {
    std::size_t n = 0;
    for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1))
        ++n;
    return n;
}

void test_example_plate_becomes_an_editable_solid() {
    capture::Options options;
    const auto frame = capture::examplePlate(options);
    const auto r = capture::convert(frame, options);
    if (!r.ok()) std::printf("%s\n", r.error.c_str());
    assert(r.ok());
    std::printf("  example plate: largest size error %.3f mm\n", r.worstErrorMm);
    assert(r.worstErrorMm < 0.05);  // half a pixel is 0.056 mm

    assert(r.profile.outer.kind == LoopKind::Polygon && r.profile.outer.corners.size() == 4);
    assert(r.profile.holes.size() == 5);
    // The four small holes stand on a 24 x 30 mm rectangle around the large one.
    const auto& big = r.profile.holes[0];
    for (std::size_t i = 1; i < 5; ++i) {
        const auto& h = r.profile.holes[i];
        assert(h.kind == LoopKind::Circle && !h.rough);
        const double d = std::hypot(h.centre.x - big.centre.x, h.centre.y - big.centre.y);
        assert(std::abs(d - std::hypot(12.0, 15.0)) < 0.05);
    }
    assert_closed_solid(r.step);
    assert(count(r.step, "CYLINDRICAL_SURFACE(") == 5);
    assert(count(r.step, "PLANE(") == 6);
    assert(count(r.step, "MANIFOLD_SOLID_BREP(") == 1);
    assert(r.step == capture::convert(frame, options).step);  // deterministic
}

void test_real_washer_photo() {
    const auto frame = capture::load(PLATYPUS_WASHER_CAPTURE);
    assert(frame);
    capture::Options options;
    options.thicknessMm = 1.6;  // assumed: the record says it was not measured
    options.truth = {{"outer", 19.12}, {"hole1", 8.71}};  // calipers, RUN_RECORD.md
    auto r = capture::convert(*frame, options);
    assert(r.ok());
    std::printf("  real washer: largest size error %.2f mm\n", r.worstErrorMm);
    assert(r.profile.outer.kind == LoopKind::Circle && r.profile.holes.size() == 1);
    assert(r.profile.holes[0].kind == LoopKind::Circle);
    // Not an accuracy claim: the glint on the rim costs 0.72 mm today, and the
    // person is told that the edge is uneven. A change here must be looked at.
    assert(r.worstErrorMm < 0.8);
    assert(r.profile.outer.rough && r.report.find("WARNING: outer") != std::string::npos);
    assert_closed_solid(r.step);

    // Calipers win, the photo's value stays in the report, truth still judges
    // the photo.
    options.set = options.truth;
    r = capture::convert(*frame, options);
    assert(r.ok() && r.profile.outer.corrected && r.worstErrorMm > 0.5);
    assert(r.step.find(",9.560000000)") != std::string::npos);
    assert(r.report.find("the photo says 18.40") != std::string::npos);
    assert(r.report.find("WARNING") == std::string::npos);
}

void test_shapes_are_told_apart() {
    const auto kind = [](const geometry::Outline2& o) {
        return exporter::fitProfile(o, 0.1).outer.kind;
    };
    assert(kind(ring(80, 120)) == LoopKind::Circle);
    assert(kind(ring(20, 60)) == LoopKind::Circle);
    for (const double radius : {25.0, 40.0, 80.0})
        for (const int sides : {3, 4, 5, 6, 8}) {
            const auto p = exporter::fitProfile(ring(radius, sides), 0.1).outer;
            assert(p.kind == LoopKind::Polygon);
            assert(p.corners.size() == static_cast<std::size_t>(sides));
        }
    // A slot-like oval is neither, and must not be passed off as a circle.
    const auto oval = exporter::fitProfile(ring(80, 120, 0.6), 0.1).outer;
    assert(oval.kind == LoopKind::Traced && oval.corners.size() == 120);
    assert(exporter::fitProfile(ring(80, 120, 0.92), 0.1).outer.rough);
    for (const double squash : {0.4, 0.5, 0.7, 0.8})
        for (const double radius : {30.0, 80.0, 150.0})
            assert(kind(ring(radius, 180, squash)) != LoopKind::Polygon);

    // Both drawing directions give the same counter-clockwise part.
    auto reversed = ring(40, 6);
    std::reverse(reversed.outer.begin(), reversed.outer.end());
    assert_closed_solid(exporter::stepSheet(exporter::fitProfile(reversed, 0.1), 2.0, {}));
}

/// Rotated parts through the camera. Hexagons were once taken for circles: a
/// side parallel to the first chord got a corner in its middle.
void test_rotated_parts_through_the_camera() {
    double worst = 0.0;
    for (const int step : {0, 3, 5, 11}) {  // each of these failed once
        const double angle = step * 7.0 * kPi / 180.0;
        for (const double size : {14.0, 24.0}) {  // mm at 9 px/mm
            for (const bool hexagon : {true, false}) {
                SyntheticScene scene;
                scene.addSquare(20, 150, 180);
                if (hexagon)
                    scene.addHexagon(420, 240, size * 9, angle);
                else
                    scene.addRect(420, 240, size * 9, 12 * 9, angle);
                capture::Options options;
                options.thicknessMm = 5.0;
                const auto r = capture::convert(scene.frame(), options);
                assert(r.ok() && r.profile.outer.kind == LoopKind::Polygon);
                assert(r.dimensions.size() == (hexagon ? 6u : 4u));
                for (const auto& d : r.dimensions) {
                    const double error =
                        hexagon ? std::abs(d.mm - size / std::sqrt(3.0))
                                : std::min(std::abs(d.mm - size), std::abs(d.mm - 12.0));
                    worst = std::max(worst, error);
                }
            }
        }
    }
    std::printf("  rotated hexagons and plates: largest side error %.3f mm\n", worst);
    assert(worst < 0.25);
}

/// The pixel steps of a small round hole look like an octagon.
void test_small_holes_stay_round() {
    for (int tenths = 25; tenths <= 80; tenths += 6) {
        const double diameter = tenths / 10.0;
        SyntheticScene scene;
        scene.addSquare(20, 150, 180);
        scene.addRect(420, 240, 200, 180, 0.3);
        scene.addBore(420, 240, diameter * 4.5);
        capture::Options options;
        options.thicknessMm = 5.0;
        const auto r = capture::convert(scene.frame(), options);
        assert(r.ok() && r.profile.holes.size() == 1);
        assert(r.profile.holes[0].kind == LoopKind::Circle);
        assert(std::abs(r.profile.holes[0].diameter - diameter) < 0.1);
    }
}

void test_l_shape_through_the_camera() {
    SyntheticScene scene;
    scene.addSquare(30, 150, 180);  // 20 mm at 9 px/mm
    scene.addRect(330, 240, 90, 360, 0.0);
    scene.addRect(420, 375, 270, 90, 0.0);
    capture::Options options;
    options.thicknessMm = 2.0;
    const auto r = capture::convert(scene.frame(), options);
    assert(r.ok() && r.dimensions.size() == 6);
    std::vector<double> sides;
    for (const auto& d : r.dimensions)
        sides.push_back(d.mm);
    std::sort(sides.begin(), sides.end());
    const double expected[] = {10, 10, 20, 30, 30, 40};
    for (std::size_t i = 0; i < 6; ++i)
        assert(std::abs(sides[i] - expected[i]) < 0.2);
    assert_closed_solid(r.step);
}

void test_impossible_parts_are_refused() {
    const exporter::StepInfo info;
    exporter::SheetProfile plate;
    plate.outer = {"outer", LoopKind::Polygon, {5, 5}, 0, {{0, 0}, {10, 0}, {10, 10}, {0, 10}}};
    assert(!exporter::stepSheet(plate, 3.0, info).empty());
    for (const double t : {0.0, -1.0, std::nan(""), std::numeric_limits<double>::infinity()})
        assert(exporter::stepSheet(plate, t, info).empty());

    const auto with = [&](std::vector<exporter::ProfileLoop> holes) {
        auto p = plate;
        p.holes = std::move(holes);
        return exporter::profileProblem(p);
    };
    const auto hole = [](const char* id, double x, double y, double d) {
        return exporter::ProfileLoop{id, LoopKind::Circle, {x, y}, d, {}};
    };
    assert(with({hole("a", 3, 3, 2), hole("b", 7, 7, 2)}).empty());
    assert(with({hole("a", 9.5, 5, 2)}) == "a is not inside the part");
    assert(with({hole("a", 20, 5, 2)}) == "a is not inside the part");
    assert(with({hole("a", 5, 5, 30)}) == "a is not inside the part");
    assert(with({hole("a", 4, 5, 3), hole("b", 6, 5, 3)}) == "b meets a");
    assert(with({hole("a", 5, 5, 6), hole("b", 5, 5, 2)}) == "b meets a");
    assert(with({hole("a", 5, 5, 0)}) == "a has no size");
    plate.outer.corners = {{0, 0}, {10, 10}, {10, 0}, {0, 12}};
    assert(!exporter::profileProblem(plate).empty());

    capture::Options options;
    const auto frame = capture::examplePlate(options);
    auto o = options;
    o.thicknessMm = 0.0;
    assert(!capture::convert(frame, o).ok());
    o = options;
    o.set = {{"hole9", 3.0}};
    assert(!capture::convert(frame, o).ok());
    o.set = {{"hole1", 60.0}};  // larger than the plate
    assert(capture::convert(frame, o).error.find("no solid") != std::string::npos);
    o.set = {{"hole1", -3.0}};
    assert(!capture::convert(frame, o).ok());
    o = options;
    o.truth = {{"hole9", 3.0}};
    assert(!capture::convert(frame, o).ok());
    assert(!capture::convert(SyntheticScene().frame(), options).ok());

    // Text from outside cannot end a STEP string early.
    plate.outer.corners = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
    const auto odd = exporter::stepSheet(plate, 1.0, {"it's\n#1;", "a\\b\xC3\xA9", ""});
    assert(odd.find("PRODUCT('it''s?#1;','it''s?#1;','a/b?"
                    "?'") != std::string::npos);
}

void test_capture_files() {
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "platypus_capture_to_step";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto write = [&](const char* name, const std::string& s) {
        std::ofstream(dir / name, std::ios::binary) << s;
    };
    assert(!capture::load(dir) && !capture::load(dir / "none.yuyv"));
    write("source.yuyv", std::string(8 * 4 * 2, 'x'));
    assert(!capture::load(dir));  // not 640x480, and nothing says otherwise
    write("observation.json", R"({"source":{"frame_width":"8","frame_height":"4"}})");
    const auto frame = capture::load(dir);
    assert(frame && frame->mode().width == 8 && frame->mode().height == 4);
    write("source.yuyv", std::string(8 * 4 * 2 - 1, 'x'));
    assert(!capture::load(dir));  // cut off
    fs::remove_all(dir);
}

}  // namespace

void test_capture_to_step() {
    test_example_plate_becomes_an_editable_solid();
    test_real_washer_photo();
    test_shapes_are_told_apart();
    test_rotated_parts_through_the_camera();
    test_small_holes_stay_round();
    test_l_shape_through_the_camera();
    test_impossible_parts_are_refused();
    test_capture_files();
    std::puts("test_capture_to_step: OK");
}
