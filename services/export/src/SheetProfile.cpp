#include "platypus/export/SheetProfile.hpp"

#include "RoundedFit.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <utility>

namespace platypus::exporter {

namespace {

using Loop = std::vector<PointMm>;
constexpr double kPi = std::numbers::pi;

// Limits in pixels, because the outline's noise is about a pixel at any scale.
constexpr double kCornerTolerancePx = 1.5;  ///< smaller bends are not corners
constexpr double kStraightRmsPx = 0.75;     ///< sides explain the outline to a pixel
/// A circle this close is a circle: the pixel steps of a small round hole make
/// an octagon that fits even better.
constexpr double kSurelyRoundRmsPx = 0.5;
constexpr std::size_t kMaxSides = 24;       ///< beyond this it is a curve
constexpr double kSmallestChamferPx = 3.0;  ///< a corner cut less than this is a corner
constexpr double kShortestSidePx = 6.0;     ///< too few points for a line below this
/// Two neighbouring corners that both turn less than this (40 degrees) are a
/// curve cut into chords. An octagon turns 45, a chamfered corner 45 + 45.
constexpr double kGentleTurn = 40.0 * std::numbers::pi / 180.0;
/// Sides and arcs replace plain sides only where the sides visibly miss.
constexpr double kArcGainPx = 0.75;
/// Stricter than straight sides: arcs can follow a free curve nearly as well,
/// and a slightly oval disc came out as four fillets at 0.67 px.
constexpr double kRoundedRmsPx = 0.6;
constexpr double kRoundedWorstPx = 2.5;      ///< one place farther off is an unnamed feature
constexpr double kCleanRoundness = 0.01;     ///< rms / radius of a well-lit circle
constexpr double kRoughestRoundness = 0.05;  ///< a regular octagon is 0.024, a hexagon 0.043
/// A circle is fitted without the points that stray more than this from it: a
/// notch where a glint was, a bump of shadow. Twice the outline's noise.
constexpr double kStrayPx = 1.5;
/// Only if this much of the edge is left, and no gap in it is wider: a short
/// arc says little about where its middle is, and an oval has no such circle.
constexpr double kLeftRmsPx = 0.5;
constexpr double kLeastShareLeft = 0.6;
constexpr double kWidestGap = 140.0 * std::numbers::pi / 180.0;

double cross(const PointMm& o, const PointMm& a, const PointMm& b) {
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

double distance(const PointMm& a, const PointMm& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

double toSegment(const PointMm& p, const PointMm& a, const PointMm& b) {
    const double dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
    if (len2 <= 0.0) return distance(p, a);
    const double t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.0, 1.0);
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

struct AreaCentre {
    double area = 0.0;  ///< signed
    PointMm centre;
};

AreaCentre areaCentre(const Loop& loop) {
    AreaCentre out;
    const PointMm o = loop.front();  // relative to a vertex, for precision
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const auto& a = loop[i];
        const auto& b = loop[(i + 1) % loop.size()];
        const double c = cross(o, a, b);
        out.area += c / 2.0;
        out.centre.x += c * (a.x + b.x - 2.0 * o.x) / 6.0;
        out.centre.y += c * (a.y + b.y - 2.0 * o.y) / 6.0;
    }
    if (out.area != 0.0) {
        out.centre.x = o.x + out.centre.x / out.area;
        out.centre.y = o.y + out.centre.y / out.area;
    }
    return out;
}

/// Points at even steps (at most `step`) along the closed loop, so that a long
/// segment counts for its length and not as two points.
Loop resample(const Loop& loop, double step) {
    Loop out;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const auto& a = loop[i];
        const auto& b = loop[(i + 1) % loop.size()];
        const int n = std::max(1, static_cast<int>(std::ceil(distance(a, b) / step)));
        for (int k = 0; k < n; ++k) {
            const double t = static_cast<double>(k) / n;
            out.push_back({a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)});
        }
    }
    return out;
}

std::size_t farthestFrom(const Loop& loop, const PointMm& p) {
    std::size_t best = 0;
    for (std::size_t i = 1; i < loop.size(); ++i)
        if (distance(loop[i], p) > distance(loop[best], p)) best = i;
    return best;
}

/// Indices of the corners. Starts from two points that are corners of any
/// polygon (farthest from the centre, then farthest from that one).
std::vector<std::size_t> findCorners(const Loop& pts, const PointMm& centre, double tolerance) {
    const std::size_t n = pts.size();
    const std::size_t first = farthestFrom(pts, centre);
    const std::size_t second = farthestFrom(pts, pts[first]);
    std::vector<std::size_t> corners{first, second};
    std::vector<std::pair<std::size_t, std::size_t>> stack{{first, second}, {second, first}};
    while (!stack.empty()) {
        const auto [a, b] = stack.back();
        stack.pop_back();
        double worst = tolerance;
        std::size_t index = n;
        for (std::size_t i = (a + 1) % n; i != b; i = (i + 1) % n) {
            const double d = toSegment(pts[i], pts[a], pts[b]);
            if (d > worst) {
                worst = d;
                index = i;
            }
        }
        if (index == n) continue;
        corners.push_back(index);
        stack.push_back({a, index});
        stack.push_back({index, b});
    }
    std::sort(corners.begin(), corners.end());
    corners.erase(std::unique(corners.begin(), corners.end()), corners.end());
    return corners;
}

struct Line {
    PointMm at, dir;
    double length = 0.0;  ///< of the outline it was fitted to
};

/// Total least squares through the middle 80 % of one side: the pixels next to
/// a corner are rounded by the camera.
Line fitSide(const Loop& pts, std::size_t from, std::size_t count) {
    const std::size_t skip = count / 10;
    double sx = 0, sy = 0, n = 0;
    const auto each = [&](auto&& use) {
        for (std::size_t k = skip; k + skip <= count; ++k)
            use(pts[(from + k) % pts.size()]);
    };
    each([&](const PointMm& p) {
        sx += p.x;
        sy += p.y;
        n += 1.0;
    });
    const PointMm mean{sx / n, sy / n};
    double xx = 0, yy = 0, xy = 0;
    each([&](const PointMm& p) {
        xx += (p.x - mean.x) * (p.x - mean.x);
        yy += (p.y - mean.y) * (p.y - mean.y);
        xy += (p.x - mean.x) * (p.y - mean.y);
    });
    const double angle = 0.5 * std::atan2(2.0 * xy, xx - yy);
    return {mean,
            {std::cos(angle), std::sin(angle)},
            distance(pts[from], pts[(from + count) % pts.size()])};
}

std::optional<PointMm> meeting(const Line& p, const Line& q) {
    const double det = p.dir.x * q.dir.y - p.dir.y * q.dir.x;
    if (std::abs(det) < 0.1) return std::nullopt;  // under 6 degrees: no usable corner
    const double t = ((q.at.x - p.at.x) * q.dir.y - (q.at.y - p.at.y) * q.dir.x) / det;
    return PointMm{p.at.x + t * p.dir.x, p.at.y + t * p.dir.y};
}

std::vector<Line> fitSides(const Loop& pts, const std::vector<std::size_t>& corners) {
    std::vector<Line> lines;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const std::size_t a = corners[i], b = corners[(i + 1) % corners.size()];
        lines.push_back(fitSide(pts, a, (b + pts.size() - a) % pts.size()));
    }
    return lines;
}

/// Removes sides that are only a corner marked twice: when the two neighbours,
/// extended, meet at the outline anyway, the side between them is not real (or
/// is a chamfer too small to see). Shortest first.
void dropFalseSides(const Loop& pts, std::vector<Line>& lines, double tolerance) {
    for (bool dropped = true; dropped && lines.size() > 3;) {
        dropped = false;
        std::vector<std::size_t> order(lines.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            return lines[a].length < lines[b].length;
        });
        for (const std::size_t i : order) {
            const std::size_t n = lines.size();
            const auto corner = meeting(lines[(i + n - 1) % n], lines[(i + 1) % n]);
            if (!corner || std::none_of(pts.begin(), pts.end(), [&](const PointMm& p) {
                    return distance(p, *corner) <= tolerance;
                }))
                continue;
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(i));
            dropped = true;
            break;
        }
    }
}

/// Where each side meets the one before it; empty when some do not.
Loop cornersOf(const std::vector<Line>& lines) {
    Loop out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto corner = meeting(lines[(i + lines.size() - 1) % lines.size()], lines[i]);
        if (!corner) return {};
        out.push_back(*corner);
    }
    return out;
}

/// Straight sides through the outline; empty when it is not a polygon.
Loop fitPolygon(const Loop& pts, const PointMm& centre, double mmPerPx) {
    const auto marks = findCorners(pts, centre, kCornerTolerancePx * mmPerPx);
    if (marks.size() < 3 || marks.size() > 2 * kMaxSides) return {};
    auto lines = fitSides(pts, marks);
    dropFalseSides(pts, lines, kSmallestChamferPx * mmPerPx);
    if (lines.size() > kMaxSides) return {};
    Loop out = cornersOf(lines);
    if (out.empty()) return {};

    // Fit again between the corners found, so that each side uses all of its
    // points.
    std::vector<std::size_t> corners;
    for (const auto& corner : out) {
        std::size_t best = 0;
        for (std::size_t i = 1; i < pts.size(); ++i)
            if (distance(pts[i], corner) < distance(pts[best], corner)) best = i;
        corners.push_back(best);
    }
    const std::size_t sides = corners.size();
    for (std::size_t i = 0; i < sides; ++i)
        if (distance(pts[corners[i]], pts[corners[(i + 1) % sides]]) < kShortestSidePx * mmPerPx)
            return {};
    out = cornersOf(fitSides(pts, corners));
    if (out.empty()) return {};

    const auto gentle = [&](std::size_t i) {
        const auto& a = out[(i + sides - 1) % sides];
        const auto& b = out[i % sides];
        const auto& c = out[(i + 1) % sides];
        const double dot = (b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y);
        return std::abs(std::atan2(cross(a, b, c), dot)) < kGentleTurn;
    };
    for (std::size_t i = 0; i < sides; ++i)
        if (gentle(i) && gentle(i + 1)) return {};
    return out;
}

struct Deviation {
    double rms = 0.0, max = 0.0;
};

template <typename Distance>
Deviation deviation(const Loop& pts, Distance&& of) {
    Deviation d;
    for (const auto& p : pts) {
        const double v = std::abs(of(p));
        d.rms += v * v;
        d.max = std::max(d.max, v);
    }
    d.rms = std::sqrt(d.rms / static_cast<double>(pts.size()));
    return d;
}

struct Circle {
    PointMm centre;
    double radius = 0.0;
    double leftOut = 0.0;  ///< share of the outline
};

/// The circle most of the outline lies on, with the places that stray left out.
/// The centroid of the area cannot do that: a notch pulls it to the other side.
/// Starts with all points and lets go of the worst ones step by step. Nothing
/// when too little of the edge agrees on one circle.
std::optional<Circle> circleWithoutStrays(const Loop& pts, Circle c, double mmPerPx) {
    const double last = kStrayPx * mmPerPx;
    double reach = 0.0;
    for (const auto& p : pts)
        reach = std::max(reach, std::abs(distance(p, c.centre) - c.radius));
    if (reach <= last) return std::nullopt;  // nothing strays
    reach *= 2.0;
    const double start = c.radius;
    for (int round = 0; round < 60; ++round) {
        // One Gauss-Newton step for the centre and the radius; a point counts
        // less the farther it is off and not at all beyond `reach` (Tukey).
        double m[3][4] = {};
        for (const auto& p : pts) {
            const double d = distance(p, c.centre), off = d - c.radius;
            if (std::abs(off) >= reach || d <= 0.0) continue;
            const double t = 1.0 - (off / reach) * (off / reach), w = t * t;
            const double row[4] = {(p.x - c.centre.x) / d, (p.y - c.centre.y) / d, 1.0, off};
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 4; ++j)
                    m[i][j] += w * row[i] * row[j];
        }
        for (int i = 0; i < 3; ++i) {  // symmetric and positive: no pivoting needed
            if (!(m[i][i] > 1e-9 * static_cast<double>(pts.size()))) return std::nullopt;
            for (int k = 0; k < 3; ++k) {
                if (k == i) continue;
                const double f = m[k][i] / m[i][i];
                for (int j = i; j < 4; ++j)
                    m[k][j] -= f * m[i][j];
            }
        }
        const double dx = m[0][3] / m[0][0], dy = m[1][3] / m[1][1], dr = m[2][3] / m[2][2];
        c.centre.x += dx;
        c.centre.y += dy;
        c.radius += dr;
        if (!(std::abs(c.radius - start) < 0.2 * start)) return std::nullopt;
        if (reach <= last && std::hypot(dx, dy, dr) < 1e-9) break;
        reach = std::max(last, 0.8 * reach);
    }

    std::vector<double> at;
    double squares = 0.0;
    for (const auto& p : pts) {
        const double off = distance(p, c.centre) - c.radius;
        if (std::abs(off) >= last) continue;
        at.push_back(std::atan2(p.y - c.centre.y, p.x - c.centre.x));
        squares += off * off;
    }
    if (static_cast<double>(at.size()) < kLeastShareLeft * static_cast<double>(pts.size()))
        return std::nullopt;
    // What is left must be round by itself, or the choice of points made the circle.
    if (std::sqrt(squares / static_cast<double>(at.size())) > kLeftRmsPx * mmPerPx)
        return std::nullopt;
    std::sort(at.begin(), at.end());
    double gap = at.front() + 2.0 * kPi - at.back();
    for (std::size_t i = 1; i < at.size(); ++i)
        gap = std::max(gap, at[i] - at[i - 1]);
    if (gap > kWidestGap) return std::nullopt;
    c.leftOut = 1.0 - static_cast<double>(at.size()) / static_cast<double>(pts.size());
    return c;
}

double toLoop(const PointMm& p, const Loop& loop) {
    double best = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < loop.size(); ++i)
        best = std::min(best, toSegment(p, loop[i], loop[(i + 1) % loop.size()]));
    return best;
}

/// Whether segments ab and cd meet, touching included.
bool meet(const PointMm& a, const PointMm& b, const PointMm& c, const PointMm& d) {
    const auto side = [](double v) { return (v > 0.0) - (v < 0.0); };
    if (side(cross(a, b, c)) * side(cross(a, b, d)) < 0 &&
        side(cross(c, d, a)) * side(cross(c, d, b)) < 0)
        return true;
    constexpr double kTouch = 1e-6;
    return toSegment(a, c, d) < kTouch || toSegment(b, c, d) < kTouch ||
           toSegment(c, a, b) < kTouch || toSegment(d, a, b) < kTouch;
}

bool crossesItself(const Loop& loop) {
    const std::size_t n = loop.size();
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t j = i + 2; j < n; ++j) {
            if (i == 0 && j == n - 1) continue;  // neighbours share a corner
            if (meet(loop[i], loop[i + 1], loop[j], loop[(j + 1) % n])) return true;
        }
    return false;
}

bool crossEachOther(const Loop& a, const Loop& b) {
    for (std::size_t i = 0; i < a.size(); ++i)
        for (std::size_t j = 0; j < b.size(); ++j)
            if (meet(a[i], a[(i + 1) % a.size()], b[j], b[(j + 1) % b.size()])) return true;
    return false;
}

bool contains(const Loop& loop, const PointMm& p) {
    bool in = false;
    for (std::size_t i = 0, j = loop.size() - 1; i < loop.size(); j = i++)
        if ((loop[i].y > p.y) != (loop[j].y > p.y) &&
            p.x < (loop[j].x - loop[i].x) * (p.y - loop[i].y) / (loop[j].y - loop[i].y) + loop[i].x)
            in = !in;
    return in;
}

/// The loop as short straight pieces, arcs at most 2 degrees each.
Loop boundary(const ProfileLoop& loop) {
    Loop out;
    if (loop.kind == LoopKind::Rounded) {
        for (std::size_t i = 0; i < loop.corners.size(); ++i) {
            const auto& a = loop.corners[i];
            const auto& arc = loop.arcs[i];
            out.push_back(a);
            if (arc.radius <= 0.0) continue;
            const double turn = sweep(arc, a, loop.corners[(i + 1) % loop.corners.size()]);
            const double from = std::atan2(a.y - arc.centre.y, a.x - arc.centre.x);
            const int steps = static_cast<int>(std::ceil(turn * 90.0 / kPi));
            for (int k = 1; k < steps; ++k) {
                const double at = from + (arc.outward ? turn : -turn) * k / steps;
                out.push_back({arc.centre.x + arc.radius * std::cos(at),
                               arc.centre.y + arc.radius * std::sin(at)});
            }
        }
        return out;
    }
    if (loop.kind != LoopKind::Circle) return loop.corners;
    constexpr int kSteps = 180;
    for (int i = 0; i < kSteps; ++i) {
        const double a = 2.0 * kPi * i / kSteps;
        out.push_back({loop.centre.x + loop.diameter / 2.0 * std::cos(a),
                       loop.centre.y + loop.diameter / 2.0 * std::sin(a)});
    }
    return out;
}

ProfileLoop fitLoop(Loop traced, double mmPerPx, std::string id) {
    ProfileLoop out;
    out.id = std::move(id);
    auto [area, centre] = areaCentre(traced);
    if (area < 0.0) std::reverse(traced.begin(), traced.end());
    out.centre = centre;
    const Loop pts = resample(traced, 0.5 * mmPerPx);

    const double radius = std::sqrt(std::abs(area) / kPi);
    const auto round =
        deviation(pts, [&](const PointMm& p) { return distance(p, out.centre) - radius; });
    const Loop polygon = fitPolygon(pts, centre, mmPerPx);
    const auto straight =
        polygon.empty() || crossesItself(polygon)
            ? Deviation{1e9, 1e9}
            : deviation(pts, [&](const PointMm& p) { return toLoop(p, polygon); });

    // With no more edges than the polygon the arcs only have to fit better (a
    // fillet, not a chamfer); with more edges they have to show.
    const auto arcsWin = [&](const ProfileLoop& rounded, const Deviation& fit) {
        return rounded.corners.size() <= polygon.size()
                   ? fit.rms < straight.rms && fit.max < 0.8 * straight.max
                   : fit.max + kArcGainPx * mmPerPx < straight.max;
    };
    if (round.rms > kSurelyRoundRmsPx * mmPerPx) {
        auto rounded = fitRounded(pts, mmPerPx);
        if (!rounded.corners.empty()) {
            const Loop edge = boundary(rounded);
            const auto fit = deviation(pts, [&](const PointMm& p) { return toLoop(p, edge); });
            // The area tells an arc that went the wrong way round.
            const double enclosed = areaCentre(edge).area;
            const double stray =
                kStraightRmsPx * mmPerPx * 0.5 * mmPerPx * static_cast<double>(pts.size());
            if (fit.rms <= kRoundedRmsPx * mmPerPx && fit.max <= kRoundedWorstPx * mmPerPx &&
                1.5 * fit.rms < round.rms && arcsWin(rounded, fit) &&
                std::abs(enclosed - std::abs(area)) <= stray && !crossesItself(edge)) {
                rounded.id = std::move(out.id);
                rounded.centre = areaCentre(edge).centre;
                rounded.rmsMm = fit.rms;
                rounded.maxMm = fit.max;
                return rounded;
            }
        }
    }

    if (round.rms > kSurelyRoundRmsPx * mmPerPx && straight.rms <= kStraightRmsPx * mmPerPx &&
        1.5 * straight.rms < round.rms) {
        out.kind = LoopKind::Polygon;
        out.corners = polygon;
        out.centre = areaCentre(polygon).centre;
        out.rmsMm = straight.rms;
        out.maxMm = straight.max;
        return out;
    }
    const double clean = std::max(kStraightRmsPx * mmPerPx, kCleanRoundness * radius);
    if (round.rms <= std::max(clean, kRoughestRoundness * radius)) {
        out.kind = LoopKind::Circle;
        out.diameter = 2.0 * radius;
        out.rmsMm = round.rms;
        out.maxMm = round.max;
        out.rough = round.rms > clean;
        if (const auto c = circleWithoutStrays(pts, {centre, radius, 0.0}, mmPerPx)) {
            out.centre = c->centre;
            out.diameter = 2.0 * c->radius;
            out.leftOut = c->leftOut;
            const auto fit = deviation(
                pts, [&](const PointMm& p) { return distance(p, c->centre) - c->radius; });
            out.rmsMm = fit.rms;
            out.maxMm = fit.max;
        }
        return out;
    }
    out.corners = std::move(traced);
    return out;
}

}  // namespace

double sweep(const ArcMm& arc, const PointMm& a, const PointMm& b) {
    const double from = std::atan2(a.y - arc.centre.y, a.x - arc.centre.x);
    const double to = std::atan2(b.y - arc.centre.y, b.x - arc.centre.x);
    const double turn = arc.outward ? to - from : from - to;
    return turn < 0.0 ? turn + 2.0 * kPi : turn;
}

void recentre(ProfileLoop& loop) {
    if (loop.kind != LoopKind::Circle) loop.centre = areaCentre(boundary(loop)).centre;
}

std::string_view to_string(LoopKind kind) noexcept {
    switch (kind) {
        case LoopKind::Circle:
            return "circle";
        case LoopKind::Polygon:
            return "polygon";
        case LoopKind::Rounded:
            return "rounded";
        case LoopKind::Traced:
            return "traced";
    }
    return "unknown";
}

SheetProfile fitProfile(const geometry::Outline2& outlinePx, double mmPerPx) {
    SheetProfile profile;
    if (outlinePx.empty() || !(mmPerPx > 0.0) || !std::isfinite(mmPerPx)) return profile;
    float minX = std::numeric_limits<float>::max();
    float maxY = std::numeric_limits<float>::lowest();
    for (const auto& p : outlinePx.outer) {
        minX = std::min(minX, p.x);
        maxY = std::max(maxY, p.y);
    }
    const auto toMm = [&](const std::vector<geometry::Vec2>& loop) {
        Loop out;
        for (const auto& p : loop)
            out.push_back({(static_cast<double>(p.x) - minX) * mmPerPx,
                           (static_cast<double>(maxY) - p.y) * mmPerPx});
        return out;
    };
    profile.outer = fitLoop(toMm(outlinePx.outer), mmPerPx, "outer");
    for (const auto& hole : outlinePx.holes)
        if (hole.size() >= 3)
            profile.holes.push_back(
                fitLoop(toMm(hole), mmPerPx, "hole" + std::to_string(profile.holes.size() + 1)));
    return profile;
}

std::optional<SlotSize> slotSize(const ProfileLoop& loop) {
    if (loop.kind != LoopKind::Rounded || loop.corners.size() != 4) return std::nullopt;
    const std::size_t i = loop.arcs[0].radius > 0.0 ? 0 : 1;
    const auto &a = loop.arcs[i], &b = loop.arcs[i + 2];
    if (!(a.radius > 0.0 && b.radius > 0.0 && a.outward && b.outward) ||
        loop.arcs[1 - i].radius > 0.0 || loop.arcs[3 - i].radius > 0.0)
        return std::nullopt;
    constexpr double kHalfTurn = 3.0 * kPi / 180.0;
    for (const std::size_t k : {i, i + 2})
        if (std::abs(sweep(loop.arcs[k], loop.corners[k], loop.corners[(k + 1) % 4]) - kPi) >
            kHalfTurn)
            return std::nullopt;
    return SlotSize{a.radius + b.radius, distance(a.centre, b.centre) + a.radius + b.radius};
}

double sideLength(const ProfileLoop& loop, std::size_t i) {
    const std::size_t n = loop.corners.size();
    const auto& a = loop.corners[i];
    const auto& b = loop.corners[(i + 1) % n];
    const double length = distance(a, b);
    if (loop.arcs.empty() || !(length > 0.0)) return length;
    if (loop.arcs[i].radius > 0.0) return loop.arcs[i].radius * sweep(loop.arcs[i], a, b);
    // The tangents at both ends of a fillet meet radius * tan(half its turn)
    // before it. Only for an arc that is tangent to this side and turns less
    // than about 150 degrees: beyond that it is the round end of something.
    const auto extra = [&](std::size_t k, const PointMm& end) {
        const auto& arc = loop.arcs[k];
        if (!(arc.radius > 0.0)) return 0.0;
        const double along =
            ((end.x - arc.centre.x) * (b.x - a.x) + (end.y - arc.centre.y) * (b.y - a.y)) /
            (length * arc.radius);
        const double turn = sweep(arc, loop.corners[k], loop.corners[(k + 1) % n]);
        if (std::abs(along) > 1e-6 || turn > 2.6) return 0.0;
        return arc.radius * std::tan(turn / 2.0);
    };
    return length + extra((i + n - 1) % n, a) + extra((i + 1) % n, b);
}

std::string profileProblem(const SheetProfile& profile) {
    std::vector<std::pair<const ProfileLoop*, Loop>> loops;
    const auto add = [&](const ProfileLoop& loop) -> std::string {
        if (loop.kind == LoopKind::Rounded) {
            const std::size_t n = loop.corners.size();
            if (loop.arcs.size() != n) return loop.id + " does not say which edges are arcs";
            for (std::size_t i = 0; i < n; ++i) {
                const auto& arc = loop.arcs[i];
                if (arc.radius == 0.0) continue;
                // A CAD kernel rejects an edge whose ends are not on its curve.
                for (const auto* p : {&loop.corners[i], &loop.corners[(i + 1) % n]})
                    if (!(arc.radius > 0.0) ||
                        !(std::abs(distance(*p, arc.centre) - arc.radius) < 1e-6))
                        return loop.id + " has an arc that misses its corners";
            }
        }
        auto edge = boundary(loop);
        if (edge.size() < 3 || (loop.kind == LoopKind::Circle && !(loop.diameter > 0.0)))
            return loop.id + " has no size";
        for (const auto& p : edge)
            if (!std::isfinite(p.x) || !std::isfinite(p.y)) return loop.id + " is not finite";
        if (!(areaCentre(edge).area > 0.0)) return loop.id + " is not counter-clockwise";
        if (loop.kind != LoopKind::Circle && crossesItself(edge))
            return loop.id + " crosses itself";
        loops.emplace_back(&loop, std::move(edge));
        return {};
    };
    if (auto why = add(profile.outer); !why.empty()) return why;
    for (const auto& hole : profile.holes)
        if (auto why = add(hole); !why.empty()) return why;
    for (std::size_t i = 1; i < loops.size(); ++i) {
        const auto& [hole, edge] = loops[i];
        if (crossEachOther(edge, loops[0].second) || !contains(loops[0].second, edge.front()))
            return hole->id + " is not inside the part";
        for (std::size_t j = 1; j < i; ++j)
            if (crossEachOther(edge, loops[j].second) || contains(edge, loops[j].second.front()) ||
                contains(loops[j].second, edge.front()))
                return hole->id + " meets " + loops[j].first->id;
    }
    return {};
}

}  // namespace platypus::exporter
