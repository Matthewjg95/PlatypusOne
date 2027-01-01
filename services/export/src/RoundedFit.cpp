// How an outline is cut into straight sides and arcs:
//
//   1. Every stretch of the outline is tried as a line and as a circle. The
//      cheapest chain of stretches wins (dynamic programming); each further
//      piece costs a fixed amount, so noise does not buy extra pieces.
//   2. Lines are fitted again to the middle of their stretch.
//   3. Each arc is fitted again and made tangent to the sides next to it unless
//      the outline contradicts that. Tangent is the normal case (fillet, slot)
//      and the only one in which a small arc is well determined.
//   4. Sides and arcs are fitted once more together: a short side between two
//      large corners says little about its own direction, the arcs know it.
//
// An arc beside another arc is not attempted: an ellipse or a free curve would
// come out as a chain of arcs nobody drew.
#include "RoundedFit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <optional>
#include <utility>

namespace platypus::exporter {

namespace {

using Loop = std::vector<PointMm>;

// Limits in pixels, as in SheetProfile.cpp. Everything here works in pixels.
constexpr double kNoisePx = 0.35;  ///< typical stray of a traced edge
/// Pixel steps alone stray by 0.29 px (1 / sqrt 12), in long regular stairs on
/// an edge that is almost level. Up to here stray is nearly free, or every
/// stair would become a side; not quite free, so that cuts still land well.
constexpr double kStairsPx = 0.3;
constexpr double kStairsShare = 0.03;
constexpr double kPiecePrice = 14.0;
/// Two arcs side by side are avoided, but not at any price: an outline that
/// wants them this much is a free curve.
constexpr double kChainGain = 30.0;
constexpr double kLeastBulgePx = 1.0;  ///< an arc flatter than this is a bent side
constexpr double kShortestLinePx = 5.0;
constexpr double kShortestArcPx = 4.0;
constexpr double kSmallestRadiusPx = 4.0;  ///< the camera rounds every corner a little
constexpr double kLargestRadiusPx = 2000.0;
constexpr double kTangentRmsPx = 0.75;  ///< a tangent arc this close is not contradicted
constexpr double kTangentTurn = 12.0 * std::numbers::pi / 180.0;  ///< nor is a kink this small
constexpr std::size_t kMostNodes = 260;  ///< the search grows with the square
constexpr std::size_t kMostPieces = 48;

double dot(const PointMm& a, const PointMm& b) {
    return a.x * b.x + a.y * b.y;
}
PointMm minus(const PointMm& a, const PointMm& b) {
    return {a.x - b.x, a.y - b.y};
}
double length(const PointMm& a) {
    return std::hypot(a.x, a.y);
}
PointMm left(const PointMm& dir) {
    return {-dir.y, dir.x};
}

struct Circle {
    PointMm centre;
    double radius = 0.0;
};

/// Running sums over the outline, so that any stretch is fitted in constant time.
class Sums {
   public:
    explicit Sums(const Loop& pts) {
        at_.push_back({});
        for (const auto& p : pts) {
            const double z = p.x * p.x + p.y * p.y;
            auto s = at_.back();
            const std::array<double, kCount> add{1,         p.x,     p.y,     p.x * p.x, p.y * p.y,
                                                 p.x * p.y, z * p.x, z * p.y, z * z};
            for (std::size_t i = 0; i < kCount; ++i)
                s[i] += add[i];
            at_.push_back(s);
        }
    }

    struct Fit {
        double line = 0.0;  ///< sum of squared distances to the best line
        double arc = std::numeric_limits<double>::max();
        Circle circle;
    };

    /// Points from..to, both included, without wrapping around.
    [[nodiscard]] Fit fit(std::size_t from, std::size_t to) const {
        std::array<double, kCount> s{};
        for (std::size_t i = 0; i < kCount; ++i)
            s[i] = at_[to + 1][i] - at_[from][i];
        const auto [n, x, y, xx0, yy0, xy0, zx, zy, zz] = s;
        const double mx = x / n, my = y / n, m2 = mx * mx + my * my;
        const double xx = xx0 - n * mx * mx, yy = yy0 - n * my * my, xy = xy0 - n * mx * my;
        Fit out;
        out.line = std::max(0.0, (xx + yy) / 2.0 - std::hypot((xx - yy) / 2.0, xy));

        // Algebraic circle fit about the mean.
        const double det = xx * yy - xy * xy;
        if (!(det > 1e-9 * (xx + yy) * (xx + yy))) return out;  // straight
        const double z = xx0 + yy0;
        const double zu = zx - mx * z - 2.0 * mx * xx - 2.0 * my * xy;
        const double zv = zy - my * z - 2.0 * mx * xy - 2.0 * my * yy;
        const double zzc = zz + 4.0 * mx * mx * xx0 + 4.0 * my * my * yy0 + n * m2 * m2 -
                           4.0 * mx * zx - 4.0 * my * zy + 2.0 * m2 * z + 8.0 * mx * my * xy0 -
                           4.0 * m2 * (mx * x + my * y);
        const double u = (zu * yy - zv * xy) / (2.0 * det);
        const double v = (zv * xx - zu * xy) / (2.0 * det);
        const double spread = (xx + yy) / n;
        const double r2 = u * u + v * v + spread;
        const double rest = zzc - n * spread * spread - 2.0 * u * zu - 2.0 * v * zv;
        out.circle = {{mx + u, my + v}, std::sqrt(r2)};
        out.arc = std::max(0.0, rest) / (4.0 * r2);
        return out;
    }

   private:
    static constexpr std::size_t kCount = 9;
    std::vector<std::array<double, kCount>> at_;
};

struct Piece {
    std::size_t from = 0, to = 0;  ///< points, both included
    bool arc = false;
};

/// The cheapest chain of lines and arcs from the first point to the last, with
/// a line between any two arcs. Empty when the outline clearly wants arcs side
/// by side.
std::vector<Piece> cut(const Loop& pts) {
    const Sums sums(pts);
    const std::size_t last = pts.size() - 1;
    const std::size_t stride = std::max<std::size_t>(2, last / kMostNodes + 1);
    std::vector<std::size_t> nodes;
    for (std::size_t i = 0; i < last; i += stride)
        nodes.push_back(i);
    nodes.push_back(last);

    // For each node the cheapest chain that ends there with a line [0] or with
    // an arc [1], and the cheapest one if arcs might touch.
    constexpr double kNever = std::numeric_limits<double>::max();
    struct Best {
        std::array<double, 2> cost{kNever, kNever};
        std::array<std::size_t, 2> before{};
        std::array<bool, 2> arcBefore{};
        double free = kNever;
    };
    std::vector<Best> best(nodes.size());
    best[0] = {{0.0, 0.0}, {}, {}, 0.0};
    constexpr double kStep = 0.5;  // pixels between points
    for (std::size_t j = 1; j < nodes.size(); ++j)
        for (std::size_t i = 0; i < j; ++i) {
            const double px = kStep * static_cast<double>(nodes[j] - nodes[i]);
            if (px < kShortestArcPx || best[i].free == kNever) continue;
            const auto fit = sums.fit(nodes[i], nodes[j]);
            const double stairs =
                kStairsPx * kStairsPx * static_cast<double>(nodes[j] - nodes[i] + 1);
            const auto price = [&](double squares) {
                const double counted = std::max(0.0, squares - stairs) + kStairsShare * squares;
                return kPiecePrice + kStep * counted / (kNoisePx * kNoisePx);
            };
            const auto offer = [&](bool arc, bool after, double cost) {
                if (best[i].cost[after] == kNever) return;
                cost += best[i].cost[after];
                if (cost >= best[j].cost[arc]) return;
                best[j].cost[arc] = cost;
                best[j].before[arc] = i;
                best[j].arcBefore[arc] = after;
            };
            if (px >= kShortestLinePx) {
                const double cost = price(fit.line);
                offer(false, false, cost);
                offer(false, true, cost);
                best[j].free = std::min(best[j].free, best[i].free + cost);
            }
            const double radius = fit.circle.radius;
            const double half = std::min(px / (2.0 * std::max(radius, 1e-9)), std::numbers::pi);
            if (fit.arc < kNever && radius <= kLargestRadiusPx &&
                radius * (1.0 - std::cos(half)) >= kLeastBulgePx) {
                const double cost = price(fit.arc);
                offer(true, false, cost);
                best[j].free = std::min(best[j].free, best[i].free + cost);
            }
        }
    std::vector<Piece> out;
    const auto& end = best.back();
    bool arc = end.cost[1] < end.cost[0];
    if (end.cost[arc] == kNever || end.cost[arc] > end.free + kChainGain) return out;
    for (std::size_t j = nodes.size() - 1; j > 0;) {
        const auto& b = best[j];
        out.push_back({nodes[b.before[arc]], nodes[j], arc});
        const bool next = b.arcBefore[arc];
        j = b.before[arc];
        arc = next;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

struct Line {
    PointMm at, dir;  ///< dir: along the outline
};

/// Total least squares through the middle 80 % of a stretch.
Line fitLine(const Loop& pts, const Piece& piece) {
    const std::size_t skip = (piece.to - piece.from) / 10;
    const auto first = pts.begin() + static_cast<std::ptrdiff_t>(piece.from + skip);
    const auto end = pts.begin() + static_cast<std::ptrdiff_t>(piece.to - skip + 1);
    const double n = static_cast<double>(end - first);
    PointMm mean;
    for (auto p = first; p != end; ++p) {
        mean.x += p->x / n;
        mean.y += p->y / n;
    }
    double xx = 0, yy = 0, xy = 0;
    for (auto p = first; p != end; ++p) {
        const auto d = minus(*p, mean);
        xx += d.x * d.x;
        yy += d.y * d.y;
        xy += d.x * d.y;
    }
    const double angle = 0.5 * std::atan2(2.0 * xy, xx - yy);
    Line line{mean, {std::cos(angle), std::sin(angle)}};
    if (dot(line.dir, minus(pts[piece.to], pts[piece.from])) < 0.0)
        line.dir = {-line.dir.x, -line.dir.y};
    return line;
}

using Vec3 = std::array<double, 3>;  ///< change of (centre x, centre y, radius)

double dot3(const Vec3& a, const Vec3& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
Vec3 cross3(const Vec3& a, const Vec3& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
Vec3 unit3(const Vec3& a) {
    const double l = std::sqrt(dot3(a, a));
    return {a[0] / l, a[1] / l, a[2] / l};
}

struct FittedArc {
    Circle circle;
    double rms = std::numeric_limits<double>::max();
};

/// Least-squares circle through the points that stays tangent to `sides` (none,
/// one or two lines). Tangent means centre distance = radius, one linear
/// equation per side, so the fit only moves in the directions left over and
/// the result is tangent to rounding error. `turn` is +1 when the outline
/// bulges outwards here (centre on the material side), -1 when inwards.
FittedArc fitArc(const Loop& pts, const Piece& piece, Circle start, const std::vector<Line>& sides,
                 double turn) {
    std::vector<Vec3> row;
    std::vector<double> value;
    for (const auto& side : sides) {
        const auto n = left(side.dir);
        row.push_back({n.x, n.y, -turn});
        value.push_back(dot(n, side.at));
    }
    std::vector<Vec3> free;
    if (row.empty()) {
        free = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    } else if (row.size() == 1) {
        const auto a = unit3(cross3(row[0], {0, 0, 1}));
        free = {a, unit3(cross3(row[0], a))};
    } else {
        const auto along = cross3(row[0], row[1]);
        if (dot3(along, along) < 1e-4) return {};  // both sides run the same way
        free = {unit3(along)};
    }

    // Onto the constraints, by the shortest way.
    Vec3 at{start.centre.x, start.centre.y, start.radius};
    if (row.size() == 1) {
        const double k = (value[0] - dot3(row[0], at)) / dot3(row[0], row[0]);
        for (std::size_t i = 0; i < 3; ++i)
            at[i] += k * row[0][i];
    } else if (row.size() == 2) {
        const double aa = dot3(row[0], row[0]), bb = dot3(row[1], row[1]);
        const double ab = dot3(row[0], row[1]), det = aa * bb - ab * ab;
        const double p = value[0] - dot3(row[0], at), q = value[1] - dot3(row[1], at);
        const double k = (p * bb - q * ab) / det, l = (q * aa - p * ab) / det;
        for (std::size_t i = 0; i < 3; ++i)
            at[i] += k * row[0][i] + l * row[1][i];
    }

    FittedArc out;
    const std::size_t f = free.size();
    for (int round = 0; round < 30; ++round) {
        std::array<Vec3, 3> a{};
        Vec3 b{};
        double squares = 0.0;
        for (std::size_t i = piece.from; i <= piece.to; ++i) {
            const double dx = at[0] - pts[i].x, dy = at[1] - pts[i].y;
            const double d = std::max(std::hypot(dx, dy), 1e-9);
            const double miss = d - at[2];
            squares += miss * miss;
            const Vec3 slope{dx / d, dy / d, -1.0};
            Vec3 g{};
            for (std::size_t j = 0; j < f; ++j)
                g[j] = dot3(slope, free[j]);
            for (std::size_t j = 0; j < f; ++j) {
                b[j] -= g[j] * miss;
                for (std::size_t k = 0; k < f; ++k)
                    a[j][k] += g[j] * g[k];
            }
        }
        out.circle = {{at[0], at[1]}, at[2]};
        out.rms = std::sqrt(squares / static_cast<double>(piece.to - piece.from + 1));
        for (std::size_t j = f; j < 3; ++j)
            a[j][j] = 1.0;  // unused directions
        for (std::size_t j = 0; j < f; ++j)
            a[j][j] *= 1.0 + 1e-9;
        const auto bc = cross3(a[1], a[2]), ca = cross3(a[2], a[0]), ab = cross3(a[0], a[1]);
        const double det = dot3(a[0], bc);
        if (!(std::abs(det) > 1e-12)) return {};
        double moved = 0.0;
        for (std::size_t j = 0; j < f; ++j) {
            const double t = (b[0] * bc[j] + b[1] * ca[j] + b[2] * ab[j]) / det;
            moved = std::max(moved, std::abs(t));
            for (std::size_t i = 0; i < 3; ++i)
                at[i] += t * free[j][i];
        }
        if (!std::isfinite(moved)) return {};
        if (moved < 1e-9) break;
    }
    if (!(out.circle.radius > 0.0) || out.circle.radius > kLargestRadiusPx) return {};
    return out;
}

/// An arc with what was decided about its two ends.
struct Arc {
    Circle circle;
    bool outward = true;
    bool tangentBefore = false, tangentAfter = false;
    double freeRms = 0.0;  ///< of the circle that need not touch anything
};

/// A tangent arc up to this far off is not contradicted by the outline.
double goodRms(double freeRms) {
    return std::max(kTangentRmsPx, 1.5 * freeRms);
}

std::optional<Arc> settleArc(const Loop& pts, const Piece& piece, const Line& before,
                             const Line& after) {
    const auto& a = pts[piece.from];
    const auto& b = pts[piece.to];
    const auto& m = pts[(piece.from + piece.to) / 2];
    // Counter-clockwise outline: outwards is a left turn from a over m to b.
    const auto am = minus(m, a), mb = minus(b, m);
    const double turn = am.x * mb.y - am.y * mb.x > 0.0 ? 1.0 : -1.0;

    const auto free = fitArc(pts, piece, Sums(pts).fit(piece.from, piece.to).circle, {}, turn);
    if (free.rms == std::numeric_limits<double>::max()) return std::nullopt;
    const double good = goodRms(free.rms);
    const auto smooth = [&](const Line& line) {
        const auto& c = free.circle;
        const double off = turn * dot(left(line.dir), minus(c.centre, line.at));
        return off >= c.radius * std::cos(kTangentTurn);
    };
    const auto both = fitArc(pts, piece, free.circle, {before, after}, turn);
    if (both.rms <= good || (both.circle.radius > 0.0 && smooth(before) && smooth(after)))
        return Arc{both.circle, turn > 0.0, true, true, free.rms};
    const auto first = fitArc(pts, piece, free.circle, {before}, turn);
    const auto second = fitArc(pts, piece, free.circle, {after}, turn);
    if (first.rms <= good && first.rms <= second.rms)
        return Arc{first.circle, turn > 0.0, true, false, free.rms};
    if (second.rms <= good) return Arc{second.circle, turn > 0.0, false, true, free.rms};
    return Arc{free.circle, turn > 0.0, false, false, free.rms};
}

struct Edge {
    Piece piece;
    Line line;  ///< a side
    Arc arc;    ///< or an arc
    [[nodiscard]] bool isArc() const noexcept { return piece.arc; }
};

/// Solves a x = b for a symmetric positive matrix; empty when it has none.
std::vector<double> solve(std::vector<std::vector<double>> a, std::vector<double> b) {
    const std::size_t n = b.size();
    for (std::size_t i = 0; i < n; ++i) {
        if (!(a[i][i] > 1e-12)) return {};
        for (std::size_t j = i + 1; j < n; ++j) {
            const double k = a[j][i] / a[i][i];
            if (k == 0.0) continue;
            for (std::size_t c = i; c < n; ++c)
                a[j][c] -= k * a[i][c];
            b[j] -= k * b[i];
        }
    }
    for (std::size_t i = n; i-- > 0;) {
        for (std::size_t c = i + 1; c < n; ++c)
            b[i] -= a[i][c] * b[c];
        b[i] /= a[i][i];
    }
    return b;
}

/// Least squares over all sides and arcs at once, with a strong pull towards
/// the tangencies already decided. Three numbers per edge: (turn, shift, -) of
/// a side, (x, y, radius) of an arc. Leaves the edges alone and says false when it fails.
bool fitTogether(const Loop& pts, std::vector<Edge>& edges) {
    auto work = edges;
    const std::size_t n = edges.size();
    constexpr double kPull = 1e4;  ///< a tangency weighs as much as this many points
    for (int round = 0; round < 8; ++round) {
        std::vector<std::vector<double>> a(3 * n, std::vector<double>(3 * n, 0.0));
        std::vector<double> b(3 * n, 0.0);
        const auto add = [&](std::initializer_list<std::pair<std::size_t, double>> slope,
                             double miss, double weight) {
            for (const auto& [i, gi] : slope) {
                b[i] -= weight * gi * miss;
                for (const auto& [j, gj] : slope)
                    a[i][j] += weight * gi * gj;
            }
        };
        for (std::size_t e = 0; e < n; ++e) {
            const auto& edge = work[e];
            const auto& [from, to, isArc] = edge.piece;
            const std::size_t at = 3 * e;
            if (!isArc) {
                const std::size_t skip = (to - from) / 10;
                const auto normal = left(edge.line.dir);
                for (std::size_t i = from + skip; i + skip <= to; ++i) {
                    const auto d = minus(pts[i], edge.line.at);
                    add({{at, -dot(d, edge.line.dir)}, {at + 1, -1.0}}, dot(d, normal), 1.0);
                }
                a[at + 2][at + 2] = 1.0;  // unused
                continue;
            }
            const auto& circle = edge.arc.circle;
            for (std::size_t i = from; i <= to; ++i) {
                const auto d = minus(circle.centre, pts[i]);
                const double l = std::max(length(d), 1e-9);
                add({{at, d.x / l}, {at + 1, d.y / l}, {at + 2, -1.0}}, l - circle.radius, 1.0);
            }
            const double turn = edge.arc.outward ? 1.0 : -1.0;
            const auto touch = [&](std::size_t side) {
                const auto& line = work[side].line;
                const auto normal = left(line.dir);
                const auto d = minus(circle.centre, line.at);
                add({{at, normal.x},
                     {at + 1, normal.y},
                     {at + 2, -turn},
                     {3 * side, -dot(d, line.dir)},
                     {3 * side + 1, -1.0}},
                    dot(d, normal) - turn * circle.radius, kPull);
            };
            if (edge.arc.tangentBefore) touch((e + n - 1) % n);
            if (edge.arc.tangentAfter) touch((e + 1) % n);
        }
        const auto step = solve(std::move(a), std::move(b));
        if (step.empty()) return false;
        double moved = 0.0;
        for (std::size_t e = 0; e < n; ++e) {
            const double* d = &step[3 * e];
            moved = std::max({moved, std::abs(d[0]), std::abs(d[1]), std::abs(d[2])});
            if (work[e].isArc()) {
                auto& c = work[e].arc.circle;
                c = {{c.centre.x + d[0], c.centre.y + d[1]}, c.radius + d[2]};
                if (!(c.radius > 0.0)) return false;
            } else {
                auto& line = work[e].line;
                const auto normal = left(line.dir);
                line.at = {line.at.x + d[1] * normal.x, line.at.y + d[1] * normal.y};
                const PointMm dir{line.dir.x + d[0] * normal.x, line.dir.y + d[0] * normal.y};
                line.dir = {dir.x / length(dir), dir.y / length(dir)};
            }
        }
        if (!std::isfinite(moved)) return false;
        if (moved < 1e-6) break;
    }
    // The pull is strong, not exact; the last fit of each arc is.
    for (std::size_t e = 0; e < n; ++e) {
        if (!work[e].isArc()) continue;
        auto& arc = work[e].arc;
        std::vector<Line> sides;
        if (arc.tangentBefore) sides.push_back(work[(e + n - 1) % n].line);
        if (arc.tangentAfter) sides.push_back(work[(e + 1) % n].line);
        const auto exact = fitArc(pts, work[e].piece, arc.circle, sides, arc.outward ? 1.0 : -1.0);
        if (!(exact.circle.radius > 0.0)) return false;
        arc.circle = exact.circle;
    }
    edges = std::move(work);
    return true;
}

/// Where a side and an arc share a corner: the touching point, or the crossing
/// nearest to where the outline was cut.
std::optional<PointMm> joint(const Line& line, const Arc& arc, bool tangent, const PointMm& near) {
    const auto& c = arc.circle;
    const double along = dot(minus(c.centre, line.at), line.dir);
    const PointMm foot{line.at.x + along * line.dir.x, line.at.y + along * line.dir.y};
    if (tangent) return foot;
    const double off = length(minus(c.centre, foot));
    if (off >= c.radius) return std::nullopt;
    const double half = std::sqrt(c.radius * c.radius - off * off);
    const PointMm p{foot.x + half * line.dir.x, foot.y + half * line.dir.y};
    const PointMm q{foot.x - half * line.dir.x, foot.y - half * line.dir.y};
    return length(minus(p, near)) < length(minus(q, near)) ? p : q;
}

std::optional<PointMm> crossing(const Line& p, const Line& q) {
    const double det = p.dir.x * q.dir.y - p.dir.y * q.dir.x;
    if (std::abs(det) < 0.1) return std::nullopt;  // under 6 degrees: no usable corner
    const auto d = minus(q.at, p.at);
    const double t = (d.x * q.dir.y - d.y * q.dir.x) / det;
    return PointMm{p.at.x + t * p.dir.x, p.at.y + t * p.dir.y};
}

}  // namespace

ProfileLoop fitRounded(const std::vector<PointMm>& outline, double mmPerPx) {
    if (outline.size() < 24) return {};
    // Pixels about the first point: small numbers keep the sums exact.
    const auto origin = outline.front();
    Loop pts;
    for (const auto& p : outline)
        pts.push_back({(p.x - origin.x) / mmPerPx, (p.y - origin.y) / mmPerPx});

    // The first cut starts anywhere, perhaps inside a side. The cut farthest
    // from there is a real one: start the second search at it.
    const auto closed = [&](std::size_t start) {
        std::rotate(pts.begin(), pts.begin() + static_cast<std::ptrdiff_t>(start), pts.end());
        pts.push_back(pts.front());
        auto pieces = cut(pts);
        pts.pop_back();
        return pieces;
    };
    auto pieces = closed(0);
    if (pieces.size() < 2) return {};
    const auto middle = pts.size() / 2;
    std::size_t start = 0;
    for (const auto& piece : pieces) {
        const auto off = [&](std::size_t i) { return i > middle ? i - middle : middle - i; };
        if (off(piece.from) < off(start)) start = piece.from;
    }
    pieces = closed(start);
    pts.push_back(pts.front());  // pieces may end on it
    const std::size_t n = pieces.size();
    if (n < 2 || n > kMostPieces) return {};
    if (std::none_of(pieces.begin(), pieces.end(), [](const Piece& p) { return p.arc; })) return {};
    for (std::size_t i = 0; i < n; ++i)
        if (pieces[i].arc && pieces[(i + 1) % n].arc) return {};

    std::vector<Line> lines(n);
    for (std::size_t i = 0; i < n; ++i)
        if (!pieces[i].arc) lines[i] = fitLine(pts, pieces[i]);

    // One edge per side and per arc; an arc too small to see becomes a corner.
    std::vector<Edge> edges;
    for (std::size_t i = 0; i < n; ++i) {
        if (!pieces[i].arc) {
            edges.push_back({pieces[i], lines[i], {}});
            continue;
        }
        const auto arc = settleArc(pts, pieces[i], lines[(i + n - 1) % n], lines[(i + 1) % n]);
        if (!arc) return {};
        if (arc->circle.radius >= kSmallestRadiusPx) edges.push_back({pieces[i], {}, *arc});
    }
    if (edges.size() < 2) return {};
    // A short side alone can miss its own direction so far that its arcs look
    // as if they met it at an angle. So first try whether everything is
    // tangent when fitted together.
    auto smooth = edges;
    for (auto& edge : smooth)
        edge.arc.tangentBefore = edge.arc.tangentAfter = edge.isArc();
    const bool fitted = fitTogether(pts, smooth);
    const bool allSmooth =
        fitted && std::all_of(smooth.begin(), smooth.end(), [&](const Edge& edge) {
            if (!edge.isArc()) return true;
            double squares = 0.0;
            for (std::size_t i = edge.piece.from; i <= edge.piece.to; ++i) {
                const double miss =
                    length(minus(pts[i], edge.arc.circle.centre)) - edge.arc.circle.radius;
                squares += miss * miss;
            }
            const double points = static_cast<double>(edge.piece.to - edge.piece.from + 1);
            return std::sqrt(squares / points) <= goodRms(edge.arc.freeRms);
        });
    if (allSmooth)
        edges = std::move(smooth);
    else
        fitTogether(pts, edges);

    ProfileLoop out;
    const std::size_t count = edges.size();
    if (count < 2) return {};
    bool anyArc = false;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& before = edges[(i + count - 1) % count];
        const auto& edge = edges[i];
        const auto& near = pts[edge.piece.from];
        const auto corner =
            edge.isArc()     ? joint(before.line, edge.arc, edge.arc.tangentBefore, near)
            : before.isArc() ? joint(edge.line, before.arc, before.arc.tangentAfter, near)
                             : crossing(before.line, edge.line);
        if (!corner) return {};
        out.corners.push_back(*corner);
        ArcMm arc;
        if (edge.isArc()) {
            arc.centre = edge.arc.circle.centre;
            arc.radius = edge.arc.circle.radius;
            arc.outward = edge.arc.outward;
            anyArc = true;
        }
        out.arcs.push_back(arc);
    }
    if (!anyArc) return {};
    // A side must still run the way the outline does.
    for (std::size_t i = 0; i < count; ++i)
        if (!edges[i].isArc() &&
            dot(minus(out.corners[(i + 1) % count], out.corners[i]), edges[i].line.dir) <= 0.0)
            return {};

    const auto back = [&](PointMm& p) { p = {p.x * mmPerPx + origin.x, p.y * mmPerPx + origin.y}; };
    // The points were turned around, not moved, so the origin is still right.
    for (auto& p : out.corners)
        back(p);
    for (auto& arc : out.arcs)
        if (arc.radius > 0.0) {
            back(arc.centre);
            arc.radius *= mmPerPx;
        }
    out.kind = LoopKind::Rounded;
    return out;
}

}  // namespace platypus::exporter
