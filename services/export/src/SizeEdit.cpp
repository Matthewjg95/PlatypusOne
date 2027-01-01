// How a size a person measured gets into a fitted loop:
//
// A side is a direction and a place, an arc a centre and a radius. The sizes
// entered and every smooth joint of the loop are conditions; among all shapes
// that meet them the one that moves least is taken (least change, Newton).
//
// What may move is released in steps, because least change alone would turn a
// rectangle into a trapezoid as soon as one side is entered:
//
//   1. sides move, keeping their directions, and arcs keep their radii
//   2. radii change too
//   3. sides turn, arcs keep their radii
//   4. everything
//
// The first step that works without moving something much farther than the
// entered sizes ask for is used. Two opposite sides, both entered, show why
// that matters: the photo has them parallel to 0.1 degrees, and with fixed
// directions only a plate of a very different height could meet both.
#include "RoundedFit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace platypus::exporter {

namespace {

/// Nothing may move farther than this many times the largest change entered.
constexpr double kRunaway = 6.0;
/// An arc that is smooth at both ends has its centre where its sides put it, so
/// its moving hardly counts. Otherwise a new radius would push the sides too.
constexpr double kFollows = 1e6;
constexpr double kSmooth = 1e-6;   ///< sine of a kink that is rounding error
constexpr double kRoundEnd = 2.6;  ///< as in sideLength()
constexpr double kExactMm = 1e-8;  ///< conditions are met to this
constexpr double kGoodMm = 1e-6;   ///< and the finished loop is checked to this
constexpr double kMostTurn = 0.5;  ///< radians a side or an arc's sweep may change

using Row = std::vector<double>;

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

/// The entered sizes as conditions on one loop. Three numbers per edge, all in
/// mm: (shift, turn times half the length, -) of a side, (x, y, radius) of an arc.
class Editor {
   public:
    struct Target {
        std::size_t edge;
        double mm;
    };

    Editor(const ProfileLoop& loop, std::vector<Target> targets)
        : loop_(loop), n_(loop.corners.size()), targets_(std::move(targets)) {
        for (std::size_t i = 0; i < n_; ++i) {
            const auto& a = loop.corners[i];
            const auto& b = loop.corners[next(i)];
            const double l = length(minus(b, a));
            sides_.push_back({{(a.x + b.x) / 2.0, (a.y + b.y) / 2.0},
                              {(b.x - a.x) / l, (b.y - a.y) / l},
                              l / 2.0});
        }
        for (std::size_t i = 0; i < n_; ++i) {
            smoothStart_.push_back(isArc(i) && smooth(i, before(i), loop.corners[i]));
            smoothEnd_.push_back(isArc(i) && smooth(i, next(i), loop.corners[next(i)]));
            roundEnd_.push_back(isArc(i) && turnOf(loop, i) > kRoundEnd);
        }
        for (const auto& t : targets_)
            request_ = std::max(request_, std::abs(t.mm - sizeOf(loop, t.edge)));
    }

    /// The loop with the sizes entered, or nothing when they do not fit together.
    [[nodiscard]] std::optional<ProfileLoop> run() const {
        if (request_ < kExactMm) return loop_;
        for (const auto& [radii, turns] :
             {std::pair{false, false}, {true, false}, {false, true}, {true, true}})
            if (auto out = attempt(radii, turns)) return out;
        return std::nullopt;
    }

   private:
    struct Side {
        PointMm middle, dir;
        double half;
    };

    [[nodiscard]] std::size_t next(std::size_t i) const { return (i + 1) % n_; }
    [[nodiscard]] std::size_t before(std::size_t i) const { return (i + n_ - 1) % n_; }
    [[nodiscard]] bool isArc(std::size_t i) const {
        return !loop_.arcs.empty() && loop_.arcs[i].radius > 0.0;
    }
    [[nodiscard]] bool smooth(std::size_t arc, std::size_t side, const PointMm& at) const {
        const auto& a = loop_.arcs[arc];
        return !isArc(side) &&
               std::abs(dot(minus(at, a.centre), sides_[side].dir)) < kSmooth * a.radius;
    }
    [[nodiscard]] double turnOf(const ProfileLoop& loop, std::size_t i) const {
        return sweep(loop.arcs[i], loop.corners[i], loop.corners[next(i)]);
    }

    /// As sideLength(), but decided once what counts as smooth, so that it does
    /// not jump while the shape is on its way.
    [[nodiscard]] double sizeOf(const ProfileLoop& loop, std::size_t i) const {
        if (isArc(i)) return loop.arcs[i].radius;
        double mm = dot(minus(loop.corners[next(i)], loop.corners[i]), sides_[i].dir);
        mm = std::copysign(length(minus(loop.corners[next(i)], loop.corners[i])), mm);
        const auto extra = [&](std::size_t k, bool touches) {
            return touches && !roundEnd_[k] ? loop.arcs[k].radius * std::tan(turnOf(loop, k) / 2.0)
                                            : 0.0;
        };
        return mm + extra(before(i), smoothEnd_[before(i)]) + extra(next(i), smoothStart_[next(i)]);
    }

    [[nodiscard]] Side sideAt(const Row& x, std::size_t i) const {
        const auto& s = sides_[i];
        const auto normal = left(s.dir);
        const double turn = x[3 * i + 1] / s.half, c = std::cos(turn), d = std::sin(turn);
        return {{s.middle.x + x[3 * i] * normal.x, s.middle.y + x[3 * i] * normal.y},
                {c * s.dir.x + d * normal.x, c * s.dir.y + d * normal.y},
                s.half};
    }

    /// The loop for these numbers; nothing when neighbours no longer meet.
    [[nodiscard]] std::optional<ProfileLoop> build(const Row& x) const {
        ProfileLoop out = loop_;
        for (std::size_t i = 0; i < n_; ++i)
            if (isArc(i)) {
                out.arcs[i].centre.x += x[3 * i];
                out.arcs[i].centre.y += x[3 * i + 1];
                out.arcs[i].radius += x[3 * i + 2];
                if (!(out.arcs[i].radius > 0.0)) return std::nullopt;
            }
        for (std::size_t i = 0; i < n_; ++i) {
            const std::size_t b = before(i);
            if (!isArc(i) && !isArc(b)) {
                const auto p = sideAt(x, b), q = sideAt(x, i);
                const double det = p.dir.x * q.dir.y - p.dir.y * q.dir.x;
                if (std::abs(det) < 0.05) return std::nullopt;
                const auto d = minus(q.middle, p.middle);
                const double t = (d.x * q.dir.y - d.y * q.dir.x) / det;
                out.corners[i] = {p.middle.x + t * p.dir.x, p.middle.y + t * p.dir.y};
                continue;
            }
            const std::size_t arc = isArc(i) ? i : b, side = isArc(i) ? b : i;
            const auto line = sideAt(x, side);
            const auto& c = out.arcs[arc];
            const double along = dot(minus(c.centre, line.middle), line.dir);
            const PointMm foot{line.middle.x + along * line.dir.x,
                               line.middle.y + along * line.dir.y};
            if (arc == i ? smoothStart_[arc] : smoothEnd_[arc]) {
                out.corners[i] = foot;
                continue;
            }
            const double off = length(minus(c.centre, foot));
            if (off >= c.radius) return std::nullopt;
            double half = std::sqrt(c.radius * c.radius - off * off);
            if (dot(minus(loop_.corners[i], foot), line.dir) < 0.0) half = -half;
            out.corners[i] = {foot.x + half * line.dir.x, foot.y + half * line.dir.y};
        }
        return out;
    }

    /// How far each condition is from being met.
    [[nodiscard]] std::optional<Row> misses(const Row& x) const {
        const auto loop = build(x);
        if (!loop) return std::nullopt;
        Row out;
        for (const auto& t : targets_)
            out.push_back(sizeOf(*loop, t.edge) - t.mm);
        for (std::size_t i = 0; i < n_; ++i) {
            if (!isArc(i)) continue;
            const auto touch = [&](std::size_t side) {
                const auto line = sideAt(x, side);
                const auto& arc = loop->arcs[i];
                out.push_back(dot(left(line.dir), minus(arc.centre, line.middle)) -
                              (arc.outward ? arc.radius : -arc.radius));
            };
            if (smoothStart_[i]) touch(before(i));
            if (smoothEnd_[i]) touch(next(i));
        }
        return out;
    }

    [[nodiscard]] std::optional<ProfileLoop> attempt(bool radii, bool turns) const {
        std::vector<std::size_t> moving;
        Row ease;  ///< the inverse of what moving it costs
        for (std::size_t i = 0; i < n_; ++i) {
            moving.push_back(3 * i);
            if (isArc(i) || turns) moving.push_back(3 * i + 1);
            const bool entered = std::any_of(targets_.begin(), targets_.end(),
                                             [&](const Target& t) { return t.edge == i; });
            if (isArc(i) && (radii || entered)) moving.push_back(3 * i + 2);
            ease.resize(moving.size(), 1.0);
            if (smoothStart_[i] && smoothEnd_[i])
                for (std::size_t j = 0; j < moving.size(); ++j)
                    if (moving[j] == 3 * i || moving[j] == 3 * i + 1) ease[j] = kFollows;
        }

        Row x(3 * n_, 0.0);
        for (int round = 0; round < 40; ++round) {
            const auto now = misses(x);
            if (!now) return std::nullopt;
            const std::size_t m = now->size();
            std::vector<Row> slope(m, Row(moving.size()));
            constexpr double kStep = 1e-5;
            for (std::size_t j = 0; j < moving.size(); ++j) {
                Row up = x, down = x;
                up[moving[j]] += kStep;
                down[moving[j]] -= kStep;
                const auto a = misses(up), b = misses(down);
                if (!a || !b) return std::nullopt;
                for (std::size_t k = 0; k < m; ++k)
                    slope[k][j] = ((*a)[k] - (*b)[k]) / (2.0 * kStep);
            }
            // Least change from the photo, not from the last round:
            // x = ease slope' (slope ease slope')^-1 (slope x - misses).
            std::vector<Row> square(m, Row(m, 0.0));
            Row right(m);
            for (std::size_t k = 0; k < m; ++k) {
                right[k] = -(*now)[k];
                for (std::size_t j = 0; j < moving.size(); ++j)
                    right[k] += slope[k][j] * x[moving[j]];
                for (std::size_t l = 0; l < m; ++l)
                    for (std::size_t j = 0; j < moving.size(); ++j)
                        square[k][l] += slope[k][j] * ease[j] * slope[l][j];
            }
            const auto weight = solveSymmetric(std::move(square), std::move(right));
            if (weight.empty()) return std::nullopt;  // the conditions contradict each other
            double moved = 0.0, farthest = 0.0;
            for (std::size_t j = 0; j < moving.size(); ++j) {
                double to = 0.0;
                for (std::size_t k = 0; k < m; ++k)
                    to += ease[j] * slope[k][j] * weight[k];
                moved = std::max(moved, std::abs(to - x[moving[j]]));
                farthest = std::max(farthest, std::abs(to));
                x[moving[j]] = to;
            }
            if (!std::isfinite(moved) || farthest > kRunaway * request_) return std::nullopt;
            if (moved < kExactMm) return finished(x);
        }
        return std::nullopt;
    }

    /// The same kind of shape as before, with the sizes as a reader sees them.
    [[nodiscard]] std::optional<ProfileLoop> finished(const Row& x) const {
        auto out = build(x);
        const auto left = misses(x);
        if (!out || !left || std::any_of(left->begin(), left->end(), [](double v) {
                return std::abs(v) > kExactMm;
            }))
            return std::nullopt;
        for (std::size_t i = 0; i < n_; ++i) {
            if (isArc(i)) {
                if (std::abs(turnOf(*out, i) - turnOf(loop_, i)) > kMostTurn) return std::nullopt;
                continue;
            }
            const auto along = minus(out->corners[next(i)], out->corners[i]);
            if (!(dot(along, sides_[i].dir) > std::cos(kMostTurn) * length(along)))
                return std::nullopt;
        }
        for (const auto& t : targets_) {
            const double mm = isArc(t.edge) ? out->arcs[t.edge].radius : sideLength(*out, t.edge);
            if (!(std::abs(mm - t.mm) < kGoodMm)) return std::nullopt;
        }
        return out;
    }

    /// Solves a x = b for a symmetric positive matrix; empty when a condition
    /// says nothing new.
    static Row solveSymmetric(std::vector<Row> a, Row b) {
        const std::size_t n = b.size();
        for (std::size_t i = 0; i < n; ++i) {
            const double whole = a[i][i];
            for (std::size_t k = 0; k < i; ++k)
                a[i][i] -= a[i][k] * a[i][k];
            if (!(a[i][i] > 1e-12 * std::max(whole, 1e-6))) return {};
            a[i][i] = std::sqrt(a[i][i]);
            for (std::size_t j = i + 1; j < n; ++j) {
                for (std::size_t k = 0; k < i; ++k)
                    a[j][i] -= a[j][k] * a[i][k];
                a[j][i] /= a[i][i];
            }
        }
        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t k = 0; k < i; ++k)
                b[i] -= a[i][k] * b[k];
            b[i] /= a[i][i];
        }
        for (std::size_t i = n; i-- > 0;) {
            for (std::size_t k = i + 1; k < n; ++k)
                b[i] -= a[k][i] * b[k];
            b[i] /= a[i][i];
        }
        return b;
    }

    const ProfileLoop& loop_;
    std::size_t n_;
    std::vector<Target> targets_;
    std::vector<Side> sides_;  ///< for an arc its chord, unused
    std::vector<bool> smoothStart_, smoothEnd_, roundEnd_;
    double request_ = 0.0;
};

/// A slot is rebuilt exactly: equal ends, parallel sides, same middle and axis.
std::optional<ProfileLoop> resizedSlot(const ProfileLoop& loop, const SlotSize& size) {
    if (!(size.length > size.width)) return std::nullopt;
    ProfileLoop out = loop;
    const std::size_t i = loop.arcs[0].radius > 0.0 ? 0 : 1;
    const auto &p = loop.arcs[i].centre, &q = loop.arcs[i + 2].centre;
    const double apart = length(minus(q, p));
    const PointMm axis{(q.x - p.x) / apart, (q.y - p.y) / apart};
    const double radius = size.width / 2.0, half = (size.length - size.width) / 2.0;
    for (const std::size_t k : {i, i + 2}) {
        const double end = k == i ? -1.0 : 1.0;
        const PointMm centre{(p.x + q.x) / 2.0 + end * half * axis.x,
                             (p.y + q.y) / 2.0 + end * half * axis.y};
        out.arcs[k] = {centre, radius, true};
        // Counter-clockwise, so the arc around `end` runs from the right of the
        // outward axis to its left.
        const auto across = left(axis);
        out.corners[k] = {centre.x - end * radius * across.x, centre.y - end * radius * across.y};
        out.corners[(k + 1) % 4] = {centre.x + end * radius * across.x,
                                    centre.y + end * radius * across.y};
    }
    return out;
}

}  // namespace

std::vector<NamedSize> namedSizes(const ProfileLoop& loop) {
    std::vector<NamedSize> out;
    if (loop.kind == LoopKind::Circle) return {{"", loop.diameter}};
    if (loop.kind == LoopKind::Traced) return out;
    if (const auto slot = slotSize(loop)) return {{"width", slot->width}, {"length", slot->length}};
    std::size_t sides = 0, arcs = 0;
    for (std::size_t i = 0; i < loop.corners.size(); ++i) {
        if (!loop.arcs.empty() && loop.arcs[i].radius > 0.0)
            out.push_back({"radius" + std::to_string(++arcs), loop.arcs[i].radius});
        else
            out.push_back({"side" + std::to_string(++sides), sideLength(loop, i)});
    }
    return out;
}

std::string enterSizes(ProfileLoop& loop, const std::map<std::string, double>& sizes) {
    if (sizes.empty()) return {};
    const auto named = namedSizes(loop);
    std::vector<Editor::Target> targets;
    for (const auto& [name, mm] : sizes) {
        const auto at = std::find_if(named.begin(), named.end(),
                                     [&](const NamedSize& s) { return s.name == name; });
        const auto full = name.empty() ? loop.id : loop.id + "." + name;
        if (at == named.end()) return full + " is not a size of this part";
        if (!(mm > 0.0) || !std::isfinite(mm))
            return "the size given for " + full + " is not positive";
        targets.push_back({static_cast<std::size_t>(at - named.begin()), mm});
    }

    std::optional<ProfileLoop> out;
    if (loop.kind == LoopKind::Circle) {
        out = loop;
        out->diameter = targets.front().mm;
    } else if (auto slot = slotSize(loop)) {
        for (const auto& t : targets)
            (t.edge == 0 ? slot->width : slot->length) = t.mm;
        out = resizedSlot(loop, *slot);
        if (!out) return loop.id + " would be wider than long";
    } else {
        out = Editor(loop, std::move(targets)).run();
        if (!out)
            return "the sizes given for " + loop.id +
                   " do not fit together with the rest of its shape";
    }
    // A near slot that became an exact one would change what its sizes are called.
    const auto after = namedSizes(*out);
    if (!std::equal(after.begin(), after.end(), named.begin(), named.end(),
                    [](const NamedSize& a, const NamedSize& b) { return a.name == b.name; }))
        return "the sizes given for " + loop.id + " turn it into another kind of shape";
    out->corrected = true;
    recentre(*out);
    loop = std::move(*out);
    return {};
}

}  // namespace platypus::exporter
