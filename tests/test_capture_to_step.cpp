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
#include <cstdint>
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
    assert(r.worstErrorMm < 0.30);  // 0.32 mm with lens and tilt left in
    // The lens by mesh2cad's own fit of the same photo: 11 % at the corner.
    assert(r.straightened && r.report.find("lens 10.9 %") != std::string::npos);
    assert(r.report.find("glint on the rim: 16 %") != std::string::npos);
    assert(r.profile.outer.rough && r.report.find("WARNING: outer") != std::string::npos);
    assert_closed_solid(r.step);

    // Calipers win, the photo's value stays in the report, truth still judges
    // the photo.
    options.set = options.truth;
    r = capture::convert(*frame, options);
    assert(r.ok() && r.profile.outer.corrected && r.worstErrorMm > 0.2);
    assert(r.step.find(",9.560000000)") != std::string::npos);
    assert(r.report.find("the photo says 18.84") != std::string::npos);
    assert(r.report.find("WARNING") == std::string::npos);

    // As traced and as photographed, without looking for the rim: 0.72 mm.
    options.set.clear();
    options.recoverRim = options.straighten = false;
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

/// The middle of a round edge with a notch or a bump is the middle of the rest.
void test_the_middle_of_an_uneven_circle() {
    // Radius 80 px about (200, 200), with up to `depth` px missing over `width`
    // degrees, fading in and out as a glint does. (A notch with sharp ends is a
    // shape of its own and is not taken for a circle.)
    const auto notched = [](double depth, double width, double squash = 1.0) {
        geometry::Outline2 o;
        for (int i = 0; i < 720; ++i) {
            const double a = i * kPi / 360.0;
            const double r =
                80.0 -
                (i / 2.0 < width ? depth * std::pow(std::sin(i / 2.0 / width * kPi), 2) : 0.0);
            o.outer.push_back({static_cast<float>(200 + r * std::cos(a)),
                               static_cast<float>(200 + r * squash * std::sin(a))});
        }
        return o;
    };
    const auto off = [](const geometry::Outline2& o, const exporter::ProfileLoop& p) {
        float minX = 1e9f, maxY = 0.0f;
        for (const auto& q : o.outer) {
            minX = std::min(minX, q.x);
            maxY = std::max(maxY, q.y);
        }
        return std::hypot(minX + p.centre.x / 0.1 - 200.0, maxY - p.centre.y / 0.1 - 200.0);  // px
    };
    for (const double depth : {5.0, 3.0, -4.0})
        for (const double width : {20.0, 60.0, 100.0}) {
            const auto o = notched(depth, width);
            const auto p = exporter::fitProfile(o, 0.1).outer;
            if (depth == 5.0 && width < 100.0) {  // deep and narrow: read as sides and arcs
                assert(p.kind != LoopKind::Circle);
                continue;
            }
            assert(p.kind == LoopKind::Circle && p.leftOut > 0.0);
            assert(off(o, p) < 0.15 && std::abs(p.diameter - 16.0) < 0.02);
            assert(p.maxMm > 0.09 * std::abs(depth));  // the stray part is still told
        }
    // Nothing strays: the circle of equal area, as before.
    for (const double depth : {0.0, 1.0}) {
        const auto p = exporter::fitProfile(notched(depth, 60.0), 0.1).outer;
        assert(p.kind == LoopKind::Circle && p.leftOut == 0.0);
    }
    // More than half of it gone, or an oval: no part of it is the right one.
    for (const auto& o : {notched(4.0, 200.0), notched(0.0, 0.0, 0.92), notched(0.0, 0.0, 0.95)}) {
        const auto p = exporter::fitProfile(o, 0.1).outer;
        assert(p.kind != LoopKind::Circle || p.leftOut == 0.0);
    }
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

double sizeOf(const exporter::ProfileLoop& loop, const std::string& name) {
    for (const auto& size : exporter::namedSizes(loop))
        if (size.name == name) return size.mm;
    assert(false && "no such size");
    return 0.0;
}

double direction(const exporter::ProfileLoop& loop, std::size_t i) {
    const auto &a = loop.corners[i], &b = loop.corners[(i + 1) % loop.corners.size()];
    return std::atan2(b.y - a.y, b.x - a.x);
}

exporter::ProfileLoop polygon(std::vector<exporter::PointMm> corners) {
    return {"p", LoopKind::Polygon, {}, 0, std::move(corners)};
}

/// Caliper values win, and the rest of the outline follows in a way that can
/// be worked out by hand.
void test_entered_sizes() {
    const auto near = [](double a, double b, double limit = 1e-5) {
        return std::abs(a - b) < limit;
    };
    const auto at = [&](const exporter::PointMm& p, double x, double y) {
        return near(p.x, x) && near(p.y, y);
    };

    // One side of a rectangle: still a rectangle, wider by half on each side.
    auto p = polygon({{0, 0}, {30, 0}, {30, 20}, {0, 20}});
    assert(exporter::enterSizes(p, {{"side1", 31}}).empty() && p.corrected);
    assert(at(p.corners[0], -0.5, 0) && at(p.corners[1], 30.5, 0));
    assert(at(p.corners[2], 30.5, 20) && at(p.corners[3], -0.5, 20));
    assert(near(p.centre.x, 15) && near(p.centre.y, 10));

    // A photo's rectangle is never quite one. With both long sides entered as
    // equal, the short sides must become parallel, not the plate much lower.
    p = polygon({{0, 0}, {30, 0}, {30.05, 20}, {0, 20}});
    assert(exporter::enterSizes(p, {{"side1", 30.2}, {"side3", 30.2}}).empty());
    assert(near(sizeOf(p, "side1"), 30.2) && near(sizeOf(p, "side3"), 30.2));
    assert(near(sizeOf(p, "side2"), 20, 0.01) && near(sizeOf(p, "side4"), 20, 0.01));
    assert(near(direction(p, 1) + kPi, direction(p, 3) + 2 * kPi, 1e-4));

    // Nearly equal: a plate 16 high with these directions would meet both.
    p = polygon({{0, 0}, {30, 0}, {30.05, 20}, {0, 20}});
    assert(exporter::enterSizes(p, {{"side1", 30.2}, {"side3", 30.24}}).empty());
    assert(near(sizeOf(p, "side2"), 20, 0.01) && near(sizeOf(p, "side4"), 20, 0.01));

    // A right triangle with 3-4-5 entered from a wrong photo: all three sides.
    p = polygon({{0, 0}, {39, 1}, {0, 30.5}});
    assert(exporter::enterSizes(p, {{"side1", 40}, {"side2", 50}, {"side3", 30}}).empty());
    assert(near(std::cos(direction(p, 0) - direction(p, 2)), 0.0, 1e-7));
    // Sides that no triangle has.
    const auto before = p.corners;
    assert(!exporter::enterSizes(p, {{"side1", 40}, {"side2", 90}, {"side3", 30}}).empty());
    assert(at(p.corners[1], before[1].x, before[1].y));  // left alone

    // Rounded plate 30 x 20, r 4: a radius does not change a side, nor a side a
    // radius. Corner at (30, 0) gets r 3, its centre moves to (27, 3).
    exporter::ProfileLoop plate{"r", LoopKind::Rounded, {}, 0, {}};
    plate.corners = {{4, 0}, {26, 0}, {30, 4}, {30, 16}, {26, 20}, {4, 20}, {0, 16}, {0, 4}};
    plate.arcs = {{}, {{26, 4}, 4}, {}, {{26, 16}, 4}, {}, {{4, 16}, 4}, {}, {{4, 4}, 4}};
    p = plate;
    assert(exporter::enterSizes(p, {{"radius1", 3}}).empty());
    assert(at(p.arcs[1].centre, 27, 3) && at(p.corners[1], 27, 0) && at(p.corners[2], 30, 3));
    assert(near(sizeOf(p, "side1"), 30) && near(sizeOf(p, "side2"), 20));
    assert(exporter::enterSizes(p, {{"side2", 21}}).empty());
    assert(near(sizeOf(p, "side4"), 21) && near(sizeOf(p, "side1"), 30));
    assert(near(sizeOf(p, "radius1"), 3) && near(sizeOf(p, "radius3"), 4));
    assert_tangent(p);
    assert_closed_solid(exporter::stepSheet({p, {}}, 2.0, {}));
    // Corners with more radius than the short side has room for.
    p = plate;
    assert(!exporter::enterSizes(
                p, {{"radius1", 11}, {"radius2", 11}, {"radius3", 11}, {"radius4", 11}})
                .empty());

    // A tab with one round end: its end is as round as the tab is wide.
    exporter::ProfileLoop tab{"t", LoopKind::Rounded, {}, 0, {}};
    tab.corners = {{0, 0}, {30, 0}, {30, 10}, {0, 10}};
    tab.arcs = {{}, {{30, 5}, 5}, {}, {}};
    p = tab;
    assert(exporter::enterSizes(p, {{"side3", 11}}).empty());
    assert(near(p.arcs[1].radius, 5.5) && near(sizeOf(p, "side1"), 30));
    assert_tangent(p);
    p = tab;
    assert(exporter::enterSizes(p, {{"radius1", 5.5}}).empty());
    assert(near(sizeOf(p, "side3"), 11));

    // A shaft end with a flat 6 from the middle: a larger radius leaves the
    // flat where it is, as good as, and both sizes can be entered together.
    exporter::ProfileLoop flat{"d", LoopKind::Rounded, {}, 0, {{6, -8}, {6, 8}}};
    flat.arcs = {{}, {{0, 0}, 10}};
    p = flat;
    assert(exporter::enterSizes(p, {{"radius1", 10.1}}).empty());
    assert(at(p.arcs[1].centre, 0, 0) && near(sizeOf(p, "side1"), 2 * std::sqrt(66.01)));
    p = flat;
    assert(exporter::enterSizes(p, {{"radius1", 10.1}, {"side1", 16}}).empty());
    assert(near(p.arcs[1].radius, 10.1) && near(sizeOf(p, "side1"), 16));
    p = flat;
    assert(!exporter::enterSizes(p, {{"radius1", 10}, {"side1", 21}}).empty());

    // A slot keeps its middle and axis; the ends stay half circles.
    exporter::ProfileLoop slot{"s", LoopKind::Rounded, {}, 0, {{0, 0}, {10, 0}, {10, 6}, {0, 6}}};
    slot.arcs = {{}, {{10, 3}, 3}, {}, {{0, 3}, 3}};
    p = slot;
    assert(exporter::enterSizes(p, {{"width", 5}}).empty());
    assert(near(sizeOf(p, "width"), 5) && near(sizeOf(p, "length"), 16));
    assert(at(p.centre, 5, 3) && at(p.corners[0], -0.5, 0.5) && at(p.corners[1], 10.5, 0.5));
    assert_tangent(p);
    assert_closed_solid(exporter::stepSheet({p, {}}, 2.0, {}));
    assert(exporter::enterSizes(p, {{"width", 17}}) == "s would be wider than long");

    for (const double bad : {0.0, -1.0, std::nan("")})
        assert(!exporter::enterSizes(p, {{"width", bad}}).empty());
    assert(exporter::enterSizes(p, {{"side1", 5}}) == "s.side1 is not a size of this part");
}

/// Random plates with random corners, and sizes as calipers would read them on
/// a part that differs from the photo by a few tenths. Judged only by what can
/// be read off the result.
void test_entered_sizes_on_random_parts() {
    std::uint32_t state = 20270101;
    const auto random = [&](double from, double to) {
        state = state * 1664525u + 1013904223u;
        return from + (to - from) * (state >> 8) / 16777216.0;
    };
    int parts = 0;
    for (int round = 0; round < 400; ++round) {
        // Sides touching an ellipse, in order: always a convex outline.
        const int sides = 3 + static_cast<int>(random(0, 5));
        std::vector<double> angle(static_cast<std::size_t>(sides));
        std::vector<double> off(angle.size());
        for (std::size_t i = 0; i < angle.size(); ++i) {
            angle[i] = 2 * kPi * (static_cast<double>(i) + random(-0.15, 0.15)) / sides;
            off[i] = random(18, 24);
        }
        const auto draw = [&](const std::vector<double>& turn, const std::vector<double>& away,
                              const std::vector<double>& radius) {
            exporter::ProfileLoop loop{"x", LoopKind::Rounded, {}, 0, {}};
            const std::size_t n = turn.size();
            for (std::size_t i = 0; i < n; ++i) {
                const std::size_t j = (i + 1) % n;
                // Centre at distance (away - radius) from both sides.
                const double c1 = std::cos(turn[i]), s1 = std::sin(turn[i]);
                const double c2 = std::cos(turn[j]), s2 = std::sin(turn[j]);
                const double det = c1 * s2 - s1 * c2;
                const double u = away[i] - radius[i], v = away[j] - radius[i];
                const exporter::PointMm c{(u * s2 - v * s1) / det, (v * c1 - u * c2) / det};
                if (radius[i] > 0.0) {
                    loop.corners.push_back({c.x + radius[i] * c1, c.y + radius[i] * s1});
                    loop.arcs.push_back({c, radius[i]});
                    loop.corners.push_back({c.x + radius[i] * c2, c.y + radius[i] * s2});
                } else {
                    loop.corners.push_back(c);
                }
                loop.arcs.push_back({});
            }
            return loop;
        };
        std::vector<double> radius(angle.size());
        for (auto& r : radius)
            r = random(0, 1) < 0.3 ? 0.0 : random(1, 4);
        const auto photo = draw(angle, off, radius);
        if (!exporter::profileProblem({photo, {}}).empty()) continue;

        auto trueTurn = angle;
        auto trueOff = off;
        auto trueRadius = radius;
        for (std::size_t i = 0; i < angle.size(); ++i) {
            trueTurn[i] += random(-0.004, 0.004);
            trueOff[i] += random(-0.2, 0.2);
            if (radius[i] > 0.0) trueRadius[i] += random(-0.2, 0.2);
        }
        const auto part = draw(trueTurn, trueOff, trueRadius);
        if (!exporter::profileProblem({part, {}}).empty()) continue;
        ++parts;

        const auto all = exporter::namedSizes(part);
        for (const double share : {0.0, 0.4, 1.0}) {  // one, some, all
            std::map<std::string, double> sizes;
            const auto pick = static_cast<std::size_t>(random(0, static_cast<double>(all.size())));
            for (std::size_t i = 0; i < all.size(); ++i)
                if (i == pick || random(0, 1) < share) sizes[all[i].name] = all[i].mm;
            auto loop = photo;
            const auto why = exporter::enterSizes(loop, sizes);
            if (!why.empty()) std::printf("round %d: %s\n", round, why.c_str());
            assert(why.empty());
            for (const auto& [name, mm] : sizes)
                assert(std::abs(sizeOf(loop, name) - mm) < 1e-6);
            assert(exporter::profileProblem({loop, {}}).empty());
            assert_tangent(loop);
            double farthest = 0.0;
            for (std::size_t i = 0; i < loop.corners.size(); ++i)
                farthest = std::max(farthest, std::hypot(loop.corners[i].x - photo.corners[i].x,
                                                         loop.corners[i].y - photo.corners[i].y));
            assert(farthest < 6.0);
            if (sizes.size() == 1)
                for (std::size_t i = 0; i < loop.corners.size(); ++i)
                    if (loop.arcs[i].radius == 0.0)
                        assert(std::abs(std::remainder(direction(loop, i) - direction(photo, i),
                                                       2 * kPi)) < 1e-9);
        }
    }
    std::printf("  entered sizes: %d random parts\n", parts);
    assert(parts > 300);
}

/// From the photo to the file: a rounded plate with a slot, where the calipers
/// say something else than the picture shows.
void test_entered_sizes_through_the_camera() {
    SyntheticScene scene;
    scene.addSquare(20, 150, 180);
    scene.addRoundedRect(420, 240, 32 * 9, 22 * 9, 4 * 9, 0.3);
    scene.addRoundedRect(420, 240, 14 * 9, 5 * 9, 2.5 * 9, 0.7, true);
    capture::Options options;
    options.thicknessMm = 3.0;
    const auto plain = capture::convert(scene.frame(), options);
    assert(plain.ok());
    std::string wide, high;
    for (const auto& d : plain.dimensions) {
        if (d.id.starts_with("outer.side")) (d.mm > 27 ? wide : high) = d.id;
        if (d.id.starts_with("outer.radius")) options.set[d.id] = 4.3;
    }
    options.set[wide] = 32.4;
    options.set["hole1.width"] = 5.2;
    options.set["hole1.length"] = 14.5;
    const auto r = capture::convert(scene.frame(), options);
    if (!r.ok()) std::printf("%s\n", r.error.c_str());
    assert(r.ok() && r.report.find("WARNING") == std::string::npos);
    int wides = 0;
    for (std::size_t i = 0; i < r.dimensions.size(); ++i) {
        const auto& d = r.dimensions[i];
        assert(d.id == plain.dimensions[i].id && d.measuredMm == plain.dimensions[i].mm);
        const auto given = options.set.find(d.id);
        if (given != options.set.end())
            assert(std::abs(d.mm - given->second) < 1e-6);
        else if (d.mm > 27) {  // the other long side followed
            assert(std::abs(d.mm - 32.4) < 0.15);
            ++wides;
        } else
            assert(std::abs(d.mm - d.measuredMm) < 0.02);
    }
    assert(wides == 1);
    assert_tangent(r.profile.outer);
    assert_closed_solid(r.step);
    // Each arc is one cylinder face with a circle above and below.
    assert(count(r.step, ",2.600000000)") == 2 * 3);  // the slot's two ends
    assert(count(r.step, ",4.300000000)") == 4 * 3);
    assert(r.report.find("follows the entered sizes") != std::string::npos);

    // The short side taken for the long one is done, but not silently.
    options.set = {{high, 32.0}};
    const auto odd = capture::convert(scene.frame(), options);
    assert(odd.ok() && odd.report.find("is it the right one?") != std::string::npos);
    options.set = {{"hole1.side1", 5.0}};
    assert(capture::convert(scene.frame(), options).error.find("hole1.side1") != std::string::npos);
    options.set = {{"hole1.width", 40.0}, {"hole1.length", 50.0}};
    assert(capture::convert(scene.frame(), options).error.find("no solid") != std::string::npos);
}

/// Distances between holes and to sides, in cases worked out by hand.
void test_entered_distances() {
    const auto near = [](double a, double b, double limit = 1e-6) {
        return std::abs(a - b) < limit;
    };
    const auto at = [&](const exporter::ProfileLoop& hole, double x, double y) {
        return near(hole.centre.x, x) && near(hole.centre.y, y);
    };
    const auto hole = [](const char* id, double x, double y, double d) {
        return exporter::ProfileLoop{id, LoopKind::Circle, {x, y}, d, {}};
    };
    // 40 x 30: side1 below, side2 right, side3 above, side4 left.
    exporter::SheetProfile plate;
    plate.outer = polygon({{0, 0}, {40, 0}, {40, 30}, {0, 30}});
    plate.outer.id = "outer";
    plate.holes = {hole("hole1", 10, 10, 4), hole("hole2", 30, 10, 4), hole("hole3", 30, 25, 2)};
    assert(near(*exporter::distanceOf(plate, "hole1-hole3"), 25));
    assert(near(*exporter::distanceOf(plate, "outer.side3-hole1"), 20));
    assert(near(*exporter::distanceOf(plate, "hole1-hole2.wall"), 16));
    assert(near(*exporter::distanceOf(plate, "hole3-outer.side2.wall"), 9));
    assert(exporter::namedDistances(plate).size() == 3 * 4 + 3);

    // To a side: this hole only, square to the side.
    auto p = plate;
    assert(exporter::enterDistances(p, {{"hole1-outer.side4", 11}}).empty());
    assert(at(p.holes[0], 11, 10) && at(p.holes[1], 30, 10) && at(p.holes[2], 30, 25));
    // Between holes: both by half; the other way round and as a wall is the same.
    for (const auto& [id, mm] : std::map<std::string, double>{
             {"hole1-hole2", 21}, {"hole2-hole1", 21}, {"hole2-hole1.wall", 17}}) {
        p = plate;
        assert(exporter::enterDistances(p, {{id, mm}}).empty());
        assert(at(p.holes[0], 9.5, 10) && at(p.holes[1], 30.5, 10) && at(p.holes[2], 30, 25));
    }
    // Held by a side, only the other one can move.
    p = plate;
    assert(exporter::enterDistances(p, {{"hole1-outer.side4", 10}, {"hole1-hole2", 21}}).empty());
    assert(at(p.holes[0], 10, 10) && at(p.holes[1], 31, 10));
    // The 15-20-25 triangle 1 % larger: still a right angle, its middle stays.
    p = plate;
    assert(exporter::enterDistances(
               p, {{"hole1-hole2", 20.2}, {"hole2-hole3", 15.15}, {"hole1-hole3", 25.25}})
               .empty());
    const auto &a = p.holes[0].centre, &b = p.holes[1].centre, &c = p.holes[2].centre;
    assert(near((a.x - b.x) * (c.x - b.x) + (a.y - b.y) * (c.y - b.y), 0.0, 1e-5));
    assert(near(a.x + b.x + c.x, 70) && near(a.y + b.y + c.y, 45));
    assert(near(p.outer.corners[2].x, 40) && p.holes[2].diameter == 2);

    // Contradictions are refused and nothing moves.
    p = plate;
    auto why =
        exporter::enterDistances(p, {{"hole1-outer.side2", 30.1}, {"hole1-outer.side4", 10}});
    assert(why.find("hole1-outer.side4 = 10.00 mm") == 0);
    assert(why.find("they make it 9.90 mm") != std::string::npos);
    assert(!exporter::enterDistances(
                p, {{"hole1-hole2", 20}, {"hole2-hole3", 15}, {"hole1-hole3", 36}})
                .empty());
    assert(at(p.holes[0], 10, 10) && at(p.holes[1], 30, 10) && at(p.holes[2], 30, 25));
    // Both ends of a row that do agree are fine.
    assert(exporter::enterDistances(p, {{"hole1-outer.side2", 28}, {"hole1-outer.side4", 12}})
               .empty());
    assert(at(p.holes[0], 12, 10));
    // Calipers never agree to the last digit: within 0.03 mm it is no contradiction,
    // and the hole does not slide along the sides to make it exact.
    p = plate;
    p.outer.corners[2].x = 40.05;
    why = exporter::enterDistances(p, {{"hole1-outer.side2", 30}, {"hole1-outer.side4", 10}});
    assert(why.empty());
    assert(std::hypot(p.holes[0].centre.x - 10, p.holes[0].centre.y - 10) < 0.03);
    // Sides that are nearly parallel: not met somewhere far along the plate.
    p = plate;
    p.outer.corners[2].x = 40.05;
    why = exporter::enterDistances(p, {{"hole1-outer.side2", 30}, {"hole1-outer.side4", 9.9}});
    assert(why.find("does not fit") != std::string::npos && at(p.holes[0], 10, 10));

    // Three holes in a row with both pitches and the whole: only a straight row
    // meets that, and the photo has the middle one 0.05 mm beside it.
    p = plate;
    p.holes = {hole("hole1", 10, 10, 4), hole("hole2", 20, 10.05, 4), hole("hole3", 30, 10, 4)};
    assert(exporter::enterDistances(
               p, {{"hole1-hole2", 10.1}, {"hole2-hole3", 10.1}, {"hole1-hole3", 20.2}})
               .empty());
    assert(near(*exporter::distanceOf(p, "hole1-hole2"), 10.1, 0.03));
    assert(near(*exporter::distanceOf(p, "hole2-hole3"), 10.1, 0.03));
    assert(near(*exporter::distanceOf(p, "hole1-hole3"), 20.2, 0.03));

    // A bore in a round part: on its middle, or refused where the photo cannot
    // tell the direction.
    exporter::SheetProfile washer{hole("outer", 10, 10, 20), {hole("hole1", 10.03, 9.96, 8)}};
    p = washer;
    assert(exporter::enterDistances(p, {{"hole1-outer", 0}}).empty() && at(p.holes[0], 10, 10));
    p = washer;
    assert(exporter::enterDistances(p, {{"hole1-outer", 0.5}}).find("direction") !=
           std::string::npos);
    washer.holes[0].centre = {13, 14};
    assert(exporter::enterDistances(washer, {{"hole1-outer", 5.5}}).empty());
    assert(at(washer.holes[0], 13.3, 14.4));

    // An L: the hole lies behind the line of the short side at the inside corner.
    p.outer = polygon({{0, 0}, {40, 0}, {40, 10}, {10, 10}, {10, 30}, {0, 30}});
    p.outer.id = "outer";
    p.holes = {hole("hole1", 5, 20, 4)};
    assert(exporter::enterDistances(p, {{"hole1-outer.side3", 11}}).empty());
    assert(at(p.holes[0], 5, 21));

    // A slot moves as a whole.
    exporter::ProfileLoop slot{
        "hole1", LoopKind::Rounded, {15, 13}, 0, {{10, 10}, {20, 10}, {20, 16}, {10, 16}}};
    slot.arcs = {{}, {{20, 13}, 3}, {}, {{10, 13}, 3}};
    p = plate;
    p.holes = {slot};
    assert(exporter::enterDistances(p, {{"hole1-outer.side1", 14}}).empty());
    assert(at(p.holes[0], 15, 14) && near(p.holes[0].corners[2].y, 17));
    assert(near(p.holes[0].arcs[1].centre.y, 14) && near(sizeOf(p.holes[0], "width"), 6));
    assert_closed_solid(exporter::stepSheet(p, 2.0, {}));
    assert(!exporter::enterDistances(p, {{"hole1-outer.side1.wall", 9}}).empty());

    // What cannot be meant.
    for (const char* id : {"hole1-hole9", "hole1-outer.side5", "hole1-outer", "hole1-hole1",
                           "outer-outer.side1", "hole1-", "-", "", "hole1-outer.wall",
                           "hole1-outer.side1.wall.wall", "hole1-hole2-hole3"}) {
        p = plate;
        assert(!exporter::distanceOf(p, id) && !exporter::enterDistances(p, {{id, 5}}).empty());
    }
    for (const double bad : {0.0, -1.0, std::nan(""), std::numeric_limits<double>::infinity()})
        assert(!exporter::enterDistances(p, {{"hole1-hole2", bad}}).empty());
    p.holes[0] = polygon({{5, 5}, {10, 5}, {10, 10}, {5, 10}});
    p.holes[0].id = "hole1";
    assert(exporter::enterDistances(p, {{"hole1-hole2", 20}}).find("no middle") !=
           std::string::npos);
    assert(exporter::enterDistances(p, {}).empty());
}

/// Random hole patterns, measured on a part whose holes are up to 0.3 mm from
/// where the photo has them. The part itself meets every distance, so the
/// result may never have moved the holes more than that: an independent check
/// that the change is the least one.
void test_entered_distances_on_random_parts() {
    std::uint32_t state = 20270102;
    const auto random = [&](double from, double to) {
        state = state * 1664525u + 1013904223u;
        return from + (to - from) * (state >> 8) / 16777216.0;
    };
    int parts = 0, entered = 0, contradictions = 0, exact = 0;
    for (int round = 0; round < 400; ++round) {
        exporter::SheetProfile photo;
        const auto corner = [&](double x, double y) {
            return exporter::PointMm{x + random(-3, 3), y + random(-3, 3)};
        };
        photo.outer = polygon({corner(0, 0), corner(60, 0), corner(60, 40), corner(0, 40)});
        photo.outer.id = "outer";
        const int holes = 1 + static_cast<int>(random(0, 5));
        for (int i = 0; i < holes; ++i)
            photo.holes.push_back({"hole" + std::to_string(i + 1),
                                   LoopKind::Circle,
                                   {10 + 9.0 * i + random(-2, 2), random(10, 30)},
                                   random(2, 5),
                                   {}});
        auto part = photo;
        double away = 0.0;
        for (auto& h : part.holes) {
            const double x = random(-0.2, 0.2), y = random(-0.2, 0.2);
            h.centre.x += x;
            h.centre.y += y;
            away += x * x + y * y;
        }
        const auto all = exporter::namedDistances(part);
        for (const double share : {0.0, 0.3, 1.0}) {  // one, some, all
            std::map<std::string, double> given;
            const auto pick = static_cast<std::size_t>(random(0, static_cast<double>(all.size())));
            for (std::size_t i = 0; i < all.size(); ++i)
                if (i == pick || random(0, 1) < share) given[all[i].name] = all[i].mm;
            auto result = photo;
            const auto why = exporter::enterDistances(result, given);
            if (!why.empty()) std::fprintf(stderr, "round %d: %s\n", round, why.c_str());
            assert(why.empty());
            ++parts;
            entered += static_cast<int>(given.size());
            for (const auto& [id, mm] : given) {
                const double off = std::abs(*exporter::distanceOf(result, id) - mm);
                assert(off <= 0.03 + 1e-9 && (given.size() > 1 || off < 1e-6));
                exact += off < 1e-6;
            }
            double moved = 0.0;
            for (std::size_t i = 0; i < photo.holes.size(); ++i)
                moved += std::pow(result.holes[i].centre.x - photo.holes[i].centre.x, 2) +
                         std::pow(result.holes[i].centre.y - photo.holes[i].centre.y, 2);
            assert(std::sqrt(moved) <= std::sqrt(away) + 0.01);
            if (share == 1.0) {
                // All of them place every hole: one distance read wrong must show.
                given[all[pick].name] += 0.5;
                auto wrong = photo;
                assert(!exporter::enterDistances(wrong, given).empty());
                ++contradictions;
            }
        }
    }
    std::printf(
        "  entered distances: %d cases, %d distances (%d exact), %d contradictions "
        "refused\n",
        parts, entered, exact, contradictions);
}

/// From the photo to the file: sizes keep what they are, and the distances
/// count from the sides as they were entered, not as the photo has them.
void test_entered_distances_through_the_camera() {
    capture::Options options;
    const auto frame = capture::examplePlate(options);
    options.truth["hole1-hole2"] = std::hypot(12.0, 15.0);
    options.truth["hole5-hole1.wall"] = std::hypot(12.0, 15.0) - 6.0 - 2.25;
    const auto plain = capture::convert(frame, options);
    assert(plain.ok() && plain.worstErrorMm < 0.05 && plain.distances.size() == 5 * 4 + 10);
    assert(plain.report.find("size error hole5-hole1.wall") != std::string::npos);

    options.set = {{"outer.side1", 34.4},       {"hole1", 12.1},       {"hole1-outer.side2", 17.2},
                   {"hole1-outer.side1", 20.1}, {"hole1-hole2", 19.3}, {"hole3-hole1.wall", 11.0}};
    const auto r = capture::convert(frame, options);
    if (!r.ok()) std::printf("%s\n", r.error.c_str());
    assert(r.ok() && r.report.find("WARNING") == std::string::npos);
    for (const auto& [id, mm] : options.set)
        if (id.find('-') != std::string::npos)
            assert(std::abs(*exporter::distanceOf(r.profile, id) - mm) < 1e-6);
    // The same without the distances: every size is the same to the last digit.
    auto sizesOnly = options;
    std::erase_if(sizesOnly.set,
                  [](const auto& s) { return s.first.find('-') != std::string::npos; });
    const auto sized = capture::convert(frame, sizesOnly);
    assert(sized.ok() && sizesOnly.set.size() == 2);
    for (std::size_t i = 0; i < r.dimensions.size(); ++i) {
        assert(r.dimensions[i].mm == sized.dimensions[i].mm);
        assert(r.dimensions[i].measuredMm == plain.dimensions[i].mm);
    }
    for (std::size_t i = 0; i < r.distances.size(); ++i)
        assert(r.distances[i].measuredMm == plain.distances[i].mm);
    assert(r.report.find("hole1-outer.side1 20.10 mm, entered by hand") != std::string::npos);
    assert(r.report.find("hole4 was moved") == std::string::npos);
    assert_closed_solid(r.step);

    options.set = {{"hole2-hole3", 24.0}};  // the long way across taken for the short one
    assert(capture::convert(frame, options).report.find("is it the right one?") !=
           std::string::npos);
    options.set = {{"hole1-outer.side1", 20.0}, {"hole1-outer.side3", 20.3}};
    assert(capture::convert(frame, options).error.find("does not fit") != std::string::npos);
    options.set = {{"hole2-outer.side4", 1.0}};  // through the edge
    assert(capture::convert(frame, options).error.find("no solid") != std::string::npos);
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
    test_entered_sizes();
    test_entered_sizes_on_random_parts();
    test_entered_sizes_through_the_camera();
    test_entered_distances();
    test_entered_distances_on_random_parts();
    test_entered_distances_through_the_camera();
    test_example_plate_becomes_an_editable_solid();
    test_real_washer_photo();
    test_the_middle_of_an_uneven_circle();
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
