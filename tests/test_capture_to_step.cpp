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
    // Not an accuracy claim: part of the glint on the rim still counts as paper,
    // and the person is told that the edge is uneven. A change here must be
    // looked at.
    assert(r.worstErrorMm < 0.35);
    assert(r.report.find("glint on the rim: 16 %") != std::string::npos);
    assert(r.profile.outer.rough && r.report.find("WARNING: outer") != std::string::npos);
    assert_closed_solid(r.step);

    // Calipers win, the photo's value stays in the report, truth still judges
    // the photo.
    options.set = options.truth;
    r = capture::convert(*frame, options);
    assert(r.ok() && r.profile.outer.corrected && r.worstErrorMm > 0.3);
    assert(r.step.find(",9.560000000)") != std::string::npos);
    assert(r.report.find("the photo says 18.80") != std::string::npos);
    assert(r.report.find("WARNING") == std::string::npos);

    // As traced, without looking for the rim: 0.72 mm.
    options.set.clear();
    options.recoverRim = false;
    assert(capture::convert(*frame, options).worstErrorMm > 0.7);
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

/// Outline points 1 px apart along straight sides and arcs, 1 px = 0.1 mm.
struct Pen {
    geometry::Outline2 o;
    void line(double x0, double y0, double x1, double y1) {
        const int n = static_cast<int>(std::hypot(x1 - x0, y1 - y0));
        for (int i = 0; i < n; ++i)
            add(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n);
    }
    void arc(double x, double y, double r, double from, double to) {  // degrees
        const int n = static_cast<int>(std::abs(to - from) * kPi / 180.0 * r);
        for (int i = 0; i < n; ++i) {
            const double a = (from + (to - from) * i / n) * kPi / 180.0;
            add(x + r * std::cos(a), y + r * std::sin(a));
        }
    }
    void add(double x, double y) {
        o.outer.push_back({static_cast<float>(x), static_cast<float>(y)});
    }
};

/// Every corner of a rounded loop lies on its arcs, and every arc touches the
/// sides beside it without a kink.
void assert_tangent(const exporter::ProfileLoop& loop) {
    const std::size_t n = loop.corners.size();
    assert(loop.arcs.size() == n);
    for (std::size_t i = 0; i < n; ++i) {
        const auto& arc = loop.arcs[i];
        if (arc.radius == 0.0) continue;
        for (const std::size_t side : {(i + n - 1) % n, (i + 1) % n}) {
            const auto& end = loop.corners[side == (i + 1) % n ? side : i];
            const auto &a = loop.corners[side], &b = loop.corners[(side + 1) % n];
            const double rx = end.x - arc.centre.x, ry = end.y - arc.centre.y;
            assert(std::abs(std::hypot(rx, ry) - arc.radius) < 1e-7);
            assert(std::abs(rx * (b.x - a.x) + ry * (b.y - a.y)) <
                   1e-6 * arc.radius * std::hypot(b.x - a.x, b.y - a.y));
        }
    }
}

/// A plate with rounded corners, a slot and a round hole, turned in steps. A
/// level edge (0 degrees) and a nearly level one (2) have the longest pixel
/// stairs, which once were taken for sides.
void test_slots_and_rounded_corners_through_the_camera() {
    double worst = 0.0;
    const auto check = [&](double measured, double expected, double limit) {
        worst = std::max(worst, std::abs(measured - expected));
        assert(std::abs(measured - expected) < limit);
    };
    for (const int degrees : {0, 2, 17, 45, 88, 131}) {
        const double angle = degrees * kPi / 180.0, c = std::cos(angle), s = std::sin(angle);
        SyntheticScene scene;
        scene.addSquare(20, 150, 180);
        scene.addRoundedRect(420, 240, 32 * 9, 22 * 9, 4 * 9, angle);
        scene.addRoundedRect(420 - 5 * 9 * c, 240 - 5 * 9 * s, 14 * 9, 5 * 9, 2.5 * 9, angle + 0.4,
                             true);
        scene.addBore(420 + 10 * 9 * c, 240 + 10 * 9 * s, 2 * 9);
        capture::Options options;
        options.thicknessMm = 3.0;
        const auto r = capture::convert(scene.frame(), options);
        assert(r.ok() && r.report.find("WARNING") == std::string::npos);

        const auto& outer = r.profile.outer;
        assert(outer.kind == LoopKind::Rounded && outer.corners.size() == 8);
        assert_tangent(outer);
        for (std::size_t i = 0; i < 8; ++i) {
            const double mm = exporter::sideLength(outer, i);
            if (outer.arcs[i].radius > 0.0)
                check(outer.arcs[i].radius, 4.0, 0.25);
            else
                check(mm, mm > 27.0 ? 32.0 : 22.0, 0.15);
        }
        assert(r.profile.holes.size() == 2);
        const auto& slot = r.profile.holes[0];
        const auto size = exporter::slotSize(slot);
        assert(size && !exporter::slotSize(outer));
        assert_tangent(slot);
        check(size->width, 5.0, 0.06);
        check(size->length, 14.0, 0.06);
        assert(r.profile.holes[1].kind == LoopKind::Circle);

        // Four corners, two slot ends and the hole; four sides, two slot
        // sides, top and bottom.
        assert_closed_solid(r.step);
        assert(count(r.step, "CYLINDRICAL_SURFACE(") == 7);
        assert(count(r.step, "PLANE(") == 8);
        assert(r.report.find("slot") != std::string::npos);
    }
    std::printf("  slots and rounded corners: largest size error %.3f mm\n", worst);
}

void test_other_arcs() {
    // An angle with a fillet inside (r 3) and a rounded outer corner (r 5).
    Pen angle;
    angle.line(0, 0, 250, 0);
    angle.arc(250, 50, 50, -90, 0);
    angle.line(300, 50, 300, 400);
    angle.line(300, 400, 200, 400);
    angle.line(200, 400, 200, 130);
    angle.arc(170, 130, 30, 0, -90);
    angle.line(170, 100, 0, 100);
    angle.line(0, 100, 0, 0);
    auto p = exporter::fitProfile(angle.o, 0.1);
    assert(p.outer.kind == LoopKind::Rounded && p.outer.corners.size() == 8);
    assert_tangent(p.outer);
    int inwards = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        const auto& arc = p.outer.arcs[i];
        if (arc.radius == 0.0) continue;
        inwards += !arc.outward;
        assert(std::abs(arc.radius - (arc.outward ? 5.0 : 3.0)) < 0.05);
    }
    assert(inwards == 1);
    assert_closed_solid(exporter::stepSheet(p, 2.0, {}));

    // A round shaft end with a flat: the arc meets the flat at an angle and is
    // not forced to be tangent.
    Pen flat;
    const double half = std::acos(0.6) * 180.0 / kPi;
    flat.arc(200, 200, 100, half, 360.0 - half);
    flat.line(260, 120, 260, 280);
    p = exporter::fitProfile(flat.o, 0.1);
    assert(p.outer.kind == LoopKind::Rounded && p.outer.corners.size() == 2);
    const auto& arc = p.outer.arcs[p.outer.arcs[0].radius > 0.0 ? 0 : 1];
    assert(std::abs(arc.radius - 10.0) < 0.03 && !exporter::slotSize(p.outer));
    const auto &a = p.outer.corners[0], &b = p.outer.corners[1];
    assert(std::abs(std::hypot(a.x - b.x, a.y - b.y) - 16.0) < 0.05);
    assert_closed_solid(exporter::stepSheet(p, 2.0, {}));

    // Arc on arc (a lens) is not attempted and must not be passed off.
    Pen lens;
    lens.arc(200, 140, 100, 36.87, 143.13);
    lens.arc(200, 260, 100, 216.87, 323.13);
    assert(exporter::fitProfile(lens.o, 0.1).outer.kind == LoopKind::Traced);

    // An arc whose corners are not on it would be a broken edge in CAD.
    p.outer.arcs[0].radius = p.outer.arcs[1].radius = 9.0;
    assert(exporter::profileProblem(p) == "outer has an arc that misses its corners");
    assert(exporter::stepSheet(p, 2.0, {}).empty());
    p.outer.arcs.pop_back();
    assert(!exporter::profileProblem(p).empty());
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
    test_slots_and_rounded_corners_through_the_camera();
    test_other_arcs();
    test_impossible_parts_are_refused();
    test_capture_files();
    std::puts("test_capture_to_step: OK");
}
