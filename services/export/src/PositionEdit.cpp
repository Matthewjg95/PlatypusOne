// How a distance a person measured moves the holes: each hole has a shift, the
// distances are conditions, and among all shifts that meet them the smallest is
// taken (least change, Newton). Sizes and the outer outline are not touched
// here, so a wrong distance can never bend the part.
#include "LeastChange.hpp"

#include <platypus/export/SheetProfile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace platypus::exporter {

namespace {

/// Distances to two opposite sides say the same thing twice: the photo has the
/// sides parallel to 0.1 degrees only, and calipers that disagree by 0.01 mm
/// would push the hole 6 mm along them. So a distance with less than this left
/// of its own (the sine of about 3 degrees) moves nothing; it has to agree.
constexpr double kOwnShare = 0.05;
/// What calipers are usually good for (assumed). Agreeing means this close.
constexpr double kAgreeMm = 0.03;
/// No hole may move farther than this many times the largest change entered, or
/// than a photo's own error: 0.52 mm for the bore of the only photographed part.
constexpr double kRunaway = 6.0;
constexpr double kPhotoErrorMm = 0.6;
constexpr double kExactMm = 1e-8;  ///< conditions are met to this
/// Middles closer than this may be on one point, and the direction between them
/// noise: the worst real size error was 0.72 mm.
constexpr double kNoDirectionMm = 1.0;

using Row = std::vector<double>;

enum class To { Hole, Middle, Side };

struct Distance {
    std::size_t hole = 0;
    To to = To::Hole;
    std::size_t other = 0;  ///< the second hole
    PointMm at;             ///< Middle: the point; Side: a point on its line
    PointMm into;           ///< Side: square to it, towards the hole
    double edges = 0.0;     ///< .wall: what the radii take off
};

struct Target {
    std::string id;
    Distance distance;
    double mm = 0.0;  ///< middle to middle, or middle to side
};

std::string inMm(double mm) {
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%.2f mm", mm);
    return buffer;
}

bool hasMiddle(const ProfileLoop& loop) {
    return loop.kind == LoopKind::Circle || slotSize(loop).has_value();
}

/// Which distance an id means; `why` says what is wrong when there is none.
std::optional<Distance> resolve(const SheetProfile& profile, std::string id, std::string& why) {
    const auto fail = [&](std::string text) {
        why = std::move(text);
        return std::nullopt;
    };
    const std::string full = id;
    constexpr std::string_view kWall = ".wall";
    const bool wall = id.ends_with(kWall);
    if (wall) id.resize(id.size() - kWall.size());
    const auto dash = id.find('-');
    if (dash == std::string::npos) return fail(full + " is not a distance");
    std::string from = id.substr(0, dash), to = id.substr(dash + 1);
    const auto holeAt = [&](const std::string& name) {
        return static_cast<std::size_t>(
            std::find_if(profile.holes.begin(), profile.holes.end(),
                         [&](const ProfileLoop& h) { return h.id == name; }) -
            profile.holes.begin());
    };
    const std::size_t none = profile.holes.size();
    if (holeAt(from) == none) std::swap(from, to);
    Distance d;
    d.hole = holeAt(from);
    if (d.hole == none) return fail(full + ": this part has no such hole");
    if (from == to) return fail(full + " names one hole twice");
    const auto& hole = profile.holes[d.hole];
    const auto& outer = profile.outer;
    const auto noMiddle = [](const ProfileLoop& loop) {
        return loop.id + " has no middle to measure from: only round shapes and slots have";
    };
    const std::string noWall = full + ": a wall can be entered between round holes and sides only";
    if (!hasMiddle(hole)) return fail(noMiddle(hole));
    if (wall && hole.kind != LoopKind::Circle) return fail(noWall);

    if (const auto other = holeAt(to); other != none) {
        if (!hasMiddle(profile.holes[other])) return fail(noMiddle(profile.holes[other]));
        if (wall && profile.holes[other].kind != LoopKind::Circle) return fail(noWall);
        d.other = other;
        if (wall) d.edges = (hole.diameter + profile.holes[other].diameter) / 2.0;
        return d;
    }
    if (to == outer.id) {
        if (!hasMiddle(outer)) return fail(noMiddle(outer));
        if (wall) return fail(noWall);
        d.to = To::Middle;
        d.at = outer.centre;
        return d;
    }
    const auto sizes = namedSizes(outer);
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        // One name per edge, in order; the names of a circle or slot are no sides.
        if (!sizes[i].name.starts_with("side") || to != outer.id + "." + sizes[i].name) continue;
        const auto &a = outer.corners[i], &b = outer.corners[(i + 1) % outer.corners.size()];
        const double l = std::hypot(b.x - a.x, b.y - a.y);
        d.to = To::Side;
        d.at = a;
        d.into = {-(b.y - a.y) / l, (b.x - a.x) / l};
        // Beside an inside corner a hole can lie behind the line of a side.
        if ((hole.centre.x - a.x) * d.into.x + (hole.centre.y - a.y) * d.into.y < 0.0)
            d.into = {-d.into.x, -d.into.y};
        if (wall) d.edges = hole.diameter / 2.0;
        return d;
    }
    return fail(full + ": this part has no " + to);
}

/// From the other end to the hole, with the holes shifted by x.
PointMm between(const SheetProfile& profile, const Distance& d, const Row& x) {
    const auto at = [&](std::size_t h) {
        const auto& c = profile.holes[h].centre;
        return PointMm{c.x + x[2 * h], c.y + x[2 * h + 1]};
    };
    const PointMm p = at(d.hole), q = d.to == To::Hole ? at(d.other) : d.at;
    return {p.x - q.x, p.y - q.y};
}

/// Middle to middle, or middle to side.
double valueOf(const SheetProfile& profile, const Distance& d, const Row& x) {
    const auto v = between(profile, d, x);
    return d.to == To::Side ? v.x * d.into.x + v.y * d.into.y : std::hypot(v.x, v.y);
}

/// The smallest shifts of the holes that meet these distances, if any.
std::optional<Row> place(const SheetProfile& profile, const std::vector<Target>& targets) {
    Row x(2 * profile.holes.size(), 0.0);
    double request = 0.0;
    for (const auto& t : targets)
        request = std::max(request, std::abs(valueOf(profile, t.distance, x) - t.mm));
    if (request < kExactMm) return x;
    for (int round = 0; round < 60; ++round) {
        std::vector<Row> slope;
        Row miss;
        const auto condition = [&](const Distance& d, const PointMm& along, double off) {
            Row row(x.size(), 0.0);
            row[2 * d.hole] = along.x;
            row[2 * d.hole + 1] = along.y;
            if (d.to == To::Hole) {
                row[2 * d.other] = -along.x;
                row[2 * d.other + 1] = -along.y;
            }
            slope.push_back(std::move(row));
            miss.push_back(off);
        };
        for (const auto& t : targets) {
            const auto v = between(profile, t.distance, x);
            const double mm = valueOf(profile, t.distance, x);
            if (t.distance.to == To::Side) {
                condition(t.distance, t.distance.into, mm - t.mm);
            } else if (t.mm == 0.0) {  // on one point: two conditions
                condition(t.distance, {1.0, 0.0}, v.x);
                condition(t.distance, {0.0, 1.0}, v.y);
            } else {
                if (mm < kExactMm) return std::nullopt;
                condition(t.distance, {v.x / mm, v.y / mm}, mm - t.mm);
            }
        }
        // Least change from the photo, not from the last round:
        // x = slope' (slope slope')^-1 (slope x - miss).
        const std::size_t m = miss.size();
        std::vector<Row> square(m, Row(m, 0.0));
        Row right(m);
        for (std::size_t k = 0; k < m; ++k) {
            right[k] = -miss[k];
            for (std::size_t j = 0; j < x.size(); ++j) {
                right[k] += slope[k][j] * x[j];
                for (std::size_t l = 0; l < m; ++l)
                    square[k][l] += slope[k][j] * slope[l][j];
            }
        }
        const auto weight = solveSymmetric(std::move(square), std::move(right),
                                           kOwnShare * kOwnShare);
        if (weight.empty()) return std::nullopt;  // one says nothing new, or contradicts
        double moved = 0.0, farthest = 0.0;
        for (std::size_t j = 0; j < x.size(); ++j) {
            double to = 0.0;
            for (std::size_t k = 0; k < m; ++k)
                to += slope[k][j] * weight[k];
            moved = std::max(moved, std::abs(to - x[j]));
            farthest = std::max(farthest, std::abs(to));
            x[j] = to;
        }
        if (!std::isfinite(moved) ||
            farthest > std::max(kRunaway * request, kPhotoErrorMm))
            return std::nullopt;
        if (moved < kExactMm) {
            for (const auto& t : targets)
                if (!(std::abs(valueOf(profile, t.distance, x) - t.mm) < 10.0 * kExactMm))
                    return std::nullopt;
            return x;
        }
    }
    return std::nullopt;
}

/// As place(), but takes the distances one by one to find the one that does not
/// fit, and lets a distance pass that the others already give.
std::optional<Row> placeOneByOne(const SheetProfile& profile, const std::vector<Target>& targets,
                                 std::string& why) {
    std::vector<Target> used, given;
    Row x(2 * profile.holes.size(), 0.0);
    const auto agrees = [&](const Target& t) {
        const double mm = valueOf(profile, t.distance, x);
        if (std::abs(mm - t.mm) <= kAgreeMm) return true;
        why = t.id + " = " + inMm(t.mm - t.distance.edges) +
              " does not fit the other distances entered: they make it " +
              inMm(mm - t.distance.edges) + ". Leave one out, or enter the size that is off too";
        return false;
    };
    for (const auto& t : targets) {
        used.push_back(t);
        if (auto next = place(profile, used)) {
            x = std::move(*next);
            continue;
        }
        used.pop_back();
        if (!agrees(t)) return std::nullopt;
        given.push_back(t);
    }
    for (const auto& t : given)
        if (!agrees(t)) return std::nullopt;
    return x;
}

void shift(ProfileLoop& loop, double x, double y) {
    const auto move = [&](PointMm& p) {
        p.x += x;
        p.y += y;
    };
    move(loop.centre);
    for (auto& p : loop.corners)
        move(p);
    for (auto& arc : loop.arcs)
        if (arc.radius > 0.0) move(arc.centre);
}

}  // namespace

std::optional<double> distanceOf(const SheetProfile& profile, const std::string& id) {
    std::string why;
    const auto d = resolve(profile, id, why);
    if (!d) return std::nullopt;
    return valueOf(profile, *d, Row(2 * profile.holes.size(), 0.0)) - d->edges;
}

std::vector<NamedSize> namedDistances(const SheetProfile& profile) {
    std::vector<NamedSize> out;
    const auto add = [&](const std::string& id) {
        if (const auto mm = distanceOf(profile, id)) out.push_back({id, *mm});
    };
    const auto sizes = namedSizes(profile.outer);
    for (std::size_t i = 0; i < profile.holes.size(); ++i) {
        const auto& id = profile.holes[i].id;
        add(id + "-" + profile.outer.id);
        for (const auto& s : sizes)
            add(id + "-" + profile.outer.id + "." + s.name);
        for (std::size_t j = i + 1; j < profile.holes.size(); ++j)
            add(id + "-" + profile.holes[j].id);
    }
    return out;
}

std::string enterDistances(SheetProfile& profile, const std::map<std::string, double>& distances) {
    std::vector<Target> targets;
    const Row still(2 * profile.holes.size(), 0.0);
    for (const auto& [id, mm] : distances) {
        std::string why;
        const auto d = resolve(profile, id, why);
        if (!d) return why;
        // Only a middle can be at zero distance: a bore in a round part.
        const bool zero = mm == 0.0 && d->edges == 0.0 && d->to != To::Hole;
        if (!(mm > 0.0 || zero) || !std::isfinite(mm))
            return "the distance given for " + id + " is not positive";
        const Target t{id, *d, mm + d->edges};
        const double photo = valueOf(profile, *d, still);
        if (d->to != To::Side && photo < kNoDirectionMm && t.mm > 2.0 * photo + 0.005)
            return id + ": in the photo the two middles are only " + inMm(photo) +
                   " apart, too close to tell in which direction to move";
        targets.push_back(t);
    }
    if (targets.empty()) return {};
    auto x = place(profile, targets);
    std::string why;
    if (!x) x = placeOneByOne(profile, targets, why);
    if (!x) return why;
    for (std::size_t i = 0; i < profile.holes.size(); ++i)
        shift(profile.holes[i], (*x)[2 * i], (*x)[2 * i + 1]);
    return {};
}

}  // namespace platypus::exporter
