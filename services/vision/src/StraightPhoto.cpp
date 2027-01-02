#include "platypus/vision/StraightPhoto.hpp"

#include "Luma.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <utility>
#include <vector>

namespace platypus::vision {

namespace {

using Matrix = std::array<double, 9>;
using Points = std::vector<PointPx>;

// The same limits as the photo map of mesh2cad, where they were chosen.
constexpr double kMaxLens = 0.2;
constexpr double kMaxLensDoubt = 0.03;  ///< a square that tells less is no help
constexpr double kMinSqueeze = 0.90;    ///< about 26 degrees of tilt
constexpr double kMaxGrowth = 1.5;      ///< of the picture's sides
constexpr double kMinContrast = 30.0;   ///< grey levels across a side of the square
constexpr double kTrim = 0.08;          ///< of a side, at each corner: blurred round
constexpr double kSoft = 0.2;           ///< px; a stray beyond this counts less and less

struct Line {
    PointPx mid;
    double nx = 0.0, ny = 0.0;
    [[nodiscard]] double off(PointPx p) const { return (p.x - mid.x) * nx + (p.y - mid.y) * ny; }
};

/// The line with the least square distance to the points.
Line lineThrough(const Points& points) {
    Line line;
    for (const auto& p : points) {
        line.mid.x += p.x / static_cast<double>(points.size());
        line.mid.y += p.y / static_cast<double>(points.size());
    }
    double xx = 0.0, xy = 0.0, yy = 0.0;
    for (const auto& p : points) {
        const double dx = p.x - line.mid.x, dy = p.y - line.mid.y;
        xx += dx * dx;
        xy += dx * dy;
        yy += dy * dy;
    }
    const double along = 0.5 * std::atan2(2.0 * xy, xx - yy);
    line.nx = -std::sin(along);
    line.ny = std::cos(along);
    return line;
}

std::optional<PointPx> meet(const Line& a, const Line& b) {
    const double det = a.nx * b.ny - a.ny * b.nx;
    if (std::abs(det) < 0.5) return std::nullopt;
    const double p = a.nx * a.mid.x + a.ny * a.mid.y, q = b.nx * b.mid.x + b.ny * b.mid.y;
    return PointPx{(p * b.ny - q * a.ny) / det, (a.nx * q - b.nx * p) / det};
}

struct Centre {
    double x, y;
    [[nodiscard]] double corner2() const { return x * x + y * y; }
    /// Where a lens that does not bend would have put the point.
    [[nodiscard]] PointPx unbend(PointPx p, double lens) const {
        const double dx = p.x - x, dy = p.y - y;
        const double f = 1.0 + lens * (dx * dx + dy * dy) / corner2();
        return {x + dx * f, y + dy * f};
    }
};

/// Edge points of the square's side that is crossed when going from outside
/// in direction (dx, dy).
///
/// Each is found by adding up how much paper the pixels across the edge show,
/// not by where the brightness passes half way: between two pixels that place
/// swings with the edge's position in its pixel, and along a side that runs
/// nearly with the pixel rows this looks like a bow. Paper and ink are read
/// beside the edge itself, so that uneven light does not turn the side.
Points edgePoints(const Luma& luma, const BlobStats& box, int dx, int dy) {
    constexpr int kAcross = 3, kLevels = 4;  // px to each side, and then for the levels
    Points out;
    const bool across = dx != 0;  // the ray runs along x
    const int step = dx + dy;
    const int first = across ? box.minY : box.minX, last = across ? box.maxY : box.maxX;
    const int depth = 2 * (across ? box.maxX - box.minX : box.maxY - box.minY) / 5;
    const int start = across ? (dx > 0 ? box.minX : box.maxX) : (dy > 0 ? box.minY : box.maxY);
    for (int i = first; i <= last; ++i) {
        const auto at = [&](int s) {
            return across ? luma.at(start + s * step, i) : luma.at(i, start + s * step);
        };
        double steepest = 0.0;
        int where = 0;
        bool whole = true;
        for (int s = -3; s <= depth && whole; ++s) {
            const auto a = at(s - 1), b = at(s + 1);
            whole = a && b;
            if (whole && *a - *b > steepest) {
                steepest = *a - *b;
                where = s;
            }
        }
        if (!whole || steepest <= 0.0) continue;
        double paper = 0.0, ink = 0.0, sum = 0.0;
        for (int d = -kAcross - kLevels; d <= kAcross + kLevels && whole; ++d) {
            const auto v = at(where + d);
            whole = v.has_value();
            if (whole) (d < -kAcross ? paper : d > kAcross ? ink : sum) += *v;
        }
        paper /= kLevels;
        ink /= kLevels;
        if (!whole || paper - ink < kMinContrast) continue;
        constexpr int kPixels = 2 * kAcross + 1;
        const double shown = (sum - kPixels * ink) / (paper - ink);  // px of paper
        const double along = start + step * (where - kAcross - 0.5 + shown);
        out.push_back(across ? PointPx{along, static_cast<double>(i)}
                             : PointPx{static_cast<double>(i), along});
    }
    return out;
}

/// The sides go round: top, right, bottom, left (y down).
using Sides = std::array<Points, 4>;
using Corners = std::array<PointPx, 4>;  ///< corner i is where side i begins

std::optional<Corners> cornersOf(const std::array<Line, 4>& lines) {
    Corners out;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto c = meet(lines[(i + 3) % 4], lines[i]);
        if (!c) return std::nullopt;
        out[i] = *c;
    }
    return out;
}

/// Edge points that belong to each side, without the corners.
std::optional<Sides> sidesOf(const Luma& luma, const BlobStats& box) {
    const Sides all{edgePoints(luma, box, 0, 1), edgePoints(luma, box, -1, 0),
                    edgePoints(luma, box, 0, -1), edgePoints(luma, box, 1, 0)};
    Sides used;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto n = static_cast<std::ptrdiff_t>(all[i].size());
        if (n < 16) return std::nullopt;
        used[i].assign(all[i].begin() + n / 4, all[i].end() - n / 4);
    }
    for (int pass = 0; pass < 3; ++pass) {
        std::array<Line, 4> lines;
        for (std::size_t i = 0; i < 4; ++i)
            lines[i] = lineThrough(used[i]);
        const auto corners = cornersOf(lines);
        if (!corners) return std::nullopt;
        for (std::size_t i = 0; i < 4; ++i) {
            const auto &a = (*corners)[i], &b = (*corners)[(i + 1) % 4];
            const double ux = b.x - a.x, uy = b.y - a.y, length = std::hypot(ux, uy);
            used[i].clear();
            for (const auto& p : all[i]) {
                const double s = ((p.x - a.x) * ux + (p.y - a.y) * uy) / (length * length);
                if (s > kTrim && s < 1.0 - kTrim &&
                    std::abs(lines[i].off(p)) < std::max(2.0, 0.03 * length))
                    used[i].push_back(p);
            }
            if (static_cast<double>(used[i].size()) < 0.5 * length) return std::nullopt;
        }
    }
    return used;
}

std::vector<double> strays(const Sides& sides, const Centre& mid, double lens) {
    std::vector<double> out;
    for (const auto& side : sides) {
        Points straight;
        for (const auto& p : side)
            straight.push_back(mid.unbend(p, lens));
        const Line line = lineThrough(straight);
        // The normal's sign is arbitrary; keep it steady from one lens to the next.
        const double sign =
            (std::abs(line.nx) > std::abs(line.ny) ? line.nx : line.ny) < 0 ? -1 : 1;
        for (const auto& p : straight)
            out.push_back(sign * line.off(p));
    }
    return out;
}

/// Where 98 % of them lie: one noisy pixel is no bow.
double largest(std::vector<double> v) {
    for (auto& x : v)
        x = std::abs(x);
    const auto k = v.begin() + static_cast<std::ptrdiff_t>(v.size() * 98 / 100);
    std::nth_element(v.begin(), k, v.end());
    return *k;
}

double deviation(const std::vector<double>& v) {
    double sum = 0.0, squares = 0.0;
    for (const double x : v) {
        sum += x;
        squares += x * x;
    }
    const auto n = static_cast<double>(v.size());
    return std::sqrt(std::max(0.0, squares / n - sum * sum / n / n));
}

/// The lens that makes the four sides straight.
double fitLens(const Sides& sides, const Centre& mid) {
    const auto cost = [&](double lens) {
        double sum = 0.0;
        for (const double r : strays(sides, mid, lens))
            sum += std::sqrt(1.0 + r * r / (kSoft * kSoft)) - 1.0;
        return sum;
    };
    constexpr double kGrid = 0.02;
    double best = 0.0, least = cost(0.0);
    for (int i = -15; i <= 15; ++i)
        if (const double c = cost(i * kGrid); c < least) {
            least = c;
            best = i * kGrid;
        }
    double lo = best - kGrid, hi = best + kGrid;
    for (int i = 0; i < 24; ++i) {
        const double a = lo + 0.382 * (hi - lo), b = hi - 0.382 * (hi - lo);
        (cost(a) < cost(b) ? hi : lo) = cost(a) < cost(b) ? b : a;
    }
    return (lo + hi) / 2.0;
}

PointPx project(const Matrix& m, PointPx p) {
    const double w = m[6] * p.x + m[7] * p.y + m[8];
    return {(m[0] * p.x + m[1] * p.y + m[2]) / w, (m[3] * p.x + m[4] * p.y + m[5]) / w};
}

Matrix times(const Matrix& a, const Matrix& b) {
    Matrix out{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            for (std::size_t k = 0; k < 3; ++k)
                out[3 * r + c] += a[3 * r + k] * b[3 * k + c];
    return out;
}

/// From the corners (-1,-1), (1,-1), (1,1), (-1,1) to four points (Heckbert).
Matrix fromUnitSquare(const Corners& c) {
    const double sx = c[0].x - c[1].x + c[2].x - c[3].x, sy = c[0].y - c[1].y + c[2].y - c[3].y;
    const double ax = c[1].x - c[2].x, ay = c[1].y - c[2].y;
    const double bx = c[3].x - c[2].x, by = c[3].y - c[2].y;
    const double det = ax * by - bx * ay;
    const double g = (sx * by - bx * sy) / det, h = (ax * sy - sx * ay) / det;
    const Matrix fromZeroOne{c[1].x - c[0].x + g * c[1].x,
                             c[3].x - c[0].x + h * c[3].x,
                             c[0].x,
                             c[1].y - c[0].y + g * c[1].y,
                             c[3].y - c[0].y + h * c[3].y,
                             c[0].y,
                             g,
                             h,
                             1.0};
    return times(fromZeroOne, {0.5, 0, 0.5, 0, 0.5, 0.5, 0, 0, 1});
}

Matrix inverse(const Matrix& m) {
    const auto minor = [&](std::size_t a, std::size_t b, std::size_t c, std::size_t d) {
        return m[a] * m[d] - m[b] * m[c];
    };
    const double det =
        m[0] * minor(4, 5, 7, 8) - m[1] * minor(3, 5, 6, 8) + m[2] * minor(3, 4, 6, 7);
    Matrix out{minor(4, 5, 7, 8),  -minor(1, 2, 7, 8), minor(1, 2, 4, 5),
               -minor(3, 5, 6, 8), minor(0, 2, 6, 8),  -minor(0, 2, 3, 5),
               minor(3, 4, 6, 7),  -minor(0, 1, 6, 7), minor(0, 1, 3, 4)};
    for (auto& x : out)
        x /= det;
    return out;
}

/// The true square with the same middle, turn and area as the four corners, so
/// that the new picture looks like the photo.
Corners trueSquare(const Corners& c) {
    PointPx mid;
    double area = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto &a = c[i], &b = c[(i + 1) % 4];
        mid.x += a.x / 4.0;
        mid.y += a.y / 4.0;
        area += (a.x * b.y - b.x * a.y) / 2.0;
    }
    // Turning corner i back by i quarter turns lays all four on one another.
    double x = 0.0, y = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        double dx = c[i].x - mid.x, dy = c[i].y - mid.y;
        for (std::size_t k = 0; k < i; ++k)
            dx = std::exchange(dy, -dx);
        x += dx;
        y += dy;
    }
    const double scale = std::sqrt(std::abs(area) / 2.0) / std::hypot(x, y);
    x *= scale;
    y *= scale;
    Corners out;
    for (auto& p : out) {
        p = {mid.x + x, mid.y + y};
        x = std::exchange(y, x) * -1.0;
    }
    return out;
}

/// Narrowest against widest scale at a point.
double squeezeAt(const Matrix& m, PointPx p) {
    const auto a = project(m, {p.x - 0.5, p.y}), b = project(m, {p.x + 0.5, p.y});
    const auto c = project(m, {p.x, p.y - 0.5}), d = project(m, {p.x, p.y + 0.5});
    const double ux = b.x - a.x, uy = b.y - a.y, vx = d.x - c.x, vy = d.y - c.y;
    const double sum = ux * ux + uy * uy + vx * vx + vy * vy, det = std::abs(ux * vy - uy * vx);
    const double root = std::sqrt(std::max(0.0, sum * sum - 4.0 * det * det));
    return std::sqrt(std::max(0.0, sum - root) / (sum + root));
}

}  // namespace

PointPx StraightPhoto::toPhoto(PointPx p) const noexcept {
    const auto q = project(matrix, p);
    const double dx = q.x - midX, dy = q.y - midY;
    const double want = std::sqrt((dx * dx + dy * dy) / (midX * midX + midY * midY));
    if (!(want > 1e-9)) return q;
    double have = want;
    for (int i = 0; i < 12; ++i)
        have -= (have * (1.0 + lens * have * have) - want) / (1.0 + 3.0 * lens * have * have);
    return {midX + dx * have / want, midY + dy * have / want};
}

double StraightPhoto::lengthDoubt(PointPx p) const noexcept {
    const auto q = toPhoto(p);
    // A length away from the middle changes with d(r + k r^3) / dr.
    return 3.0 * lensDoubt * ((q.x - midX) * (q.x - midX) + (q.y - midY) * (q.y - midY)) /
           (midX * midX + midY * midY);
}

StraightPhoto straightenPhoto(const hal::Frame& photo, const BlobStats& reference) {
    StraightPhoto out;
    const auto refuse = [&](const char* why) {
        out.why = why;
        return out;
    };
    const Luma luma(photo);
    if (!luma.valid()) return refuse("the photo cannot be read");
    const int width = photo.mode().width, height = photo.mode().height;
    const Centre mid{(width - 1) / 2.0, (height - 1) / 2.0};
    out.midX = mid.x;
    out.midY = mid.y;

    const auto sides = sidesOf(luma, reference);
    if (!sides) return refuse("the sides of the square are not clear enough");
    out.lens = fitLens(*sides, mid);
    const auto left = strays(*sides, mid, out.lens);
    out.bowBeforePx = largest(strays(*sides, mid, 0.0));
    out.bowAfterPx = largest(left);
    constexpr double kNudge = 1e-3;
    const auto less = strays(*sides, mid, out.lens - kNudge);
    const auto more = strays(*sides, mid, out.lens + kNudge);
    double grip = 0.0;
    for (std::size_t i = 0; i < left.size(); ++i)
        grip += std::pow((more[i] - less[i]) / (2.0 * kNudge), 2);
    // Neighbouring edge points share their pixels: count every fourth.
    out.lensDoubt = 2.0 * deviation(left) * 2.0 / std::max(std::sqrt(grip), 1e-9);
    if (out.lensDoubt > kMaxLensDoubt)
        return refuse("the square is too small or too blurred to show what the lens does");
    if (std::abs(out.lens) > kMaxLens)
        return refuse("the sides of the square are bent too much: lay it flat");

    std::array<Line, 4> lines;
    for (std::size_t i = 0; i < 4; ++i) {
        Points straight;
        for (const auto& p : (*sides)[i])
            straight.push_back(mid.unbend(p, out.lens));
        lines[i] = lineThrough(straight);
    }
    const auto corners = cornersOf(lines);
    if (!corners) return refuse("the sides of the square are not clear enough");
    const auto target = trueSquare(*corners);
    const Matrix toFlat = times(fromUnitSquare(target), inverse(fromUnitSquare(*corners)));
    // In the middle of the picture the camera looks along its own axis, so
    // only there is the squeeze its tilt.
    const double squeeze = squeezeAt(toFlat, {mid.x, mid.y});
    out.tiltDeg = std::acos(std::min(1.0, squeeze)) * 180.0 / std::numbers::pi;
    if (squeeze < kMinSqueeze) return refuse("the camera is tilted too far");

    // Everything the photo shows stays in the picture.
    double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
    for (int i = 0; i <= 32; ++i) {
        const double u = (width - 1) * i / 32.0, v = (height - 1) * i / 32.0;
        for (const PointPx p : {PointPx{u, 0.0}, PointPx{u, height - 1.0}, PointPx{0.0, v},
                                PointPx{width - 1.0, v}}) {
            const auto ideal = mid.unbend(p, out.lens);
            if (toFlat[6] * ideal.x + toFlat[7] * ideal.y + toFlat[8] <= 0.2)
                return refuse("the camera is tilted too far");
            const auto q = project(toFlat, ideal);
            minX = std::min(minX, q.x);
            maxX = std::max(maxX, q.x);
            minY = std::min(minY, q.y);
            maxY = std::max(maxY, q.y);
        }
    }
    minX = std::floor(minX);
    minY = std::floor(minY);
    const double newWidth = std::ceil(maxX) - minX + 1.0, newHeight = std::ceil(maxY) - minY + 1.0;
    if (newWidth > kMaxGrowth * width || newHeight > kMaxGrowth * height)
        return refuse("the camera is tilted too far");
    out.matrix = times(inverse(toFlat), {1, 0, minX, 0, 1, minY, 0, 0, 1});

    const int w = static_cast<int>(newWidth), h = static_cast<int>(newHeight);
    auto pixels = std::make_shared<std::vector<std::byte>>();
    pixels->reserve(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const auto p = out.toPhoto({static_cast<double>(x), static_cast<double>(y)});
            // Beyond the photo its edge goes on, so that what runs out of the
            // photo also runs out of this picture.
            const auto v =
                luma.at(std::clamp(p.x, 0.0, width - 1.0), std::clamp(p.y, 0.0, height - 1.0));
            pixels->push_back(static_cast<std::byte>(std::lround(v.value_or(0.0))));
        }
    hal::CameraMode mode = photo.mode();
    mode.width = static_cast<std::uint16_t>(w);
    mode.height = static_cast<std::uint16_t>(h);
    mode.format = hal::PixelFormat::Gray8;
    out.frame.emplace(mode, std::move(pixels), std::chrono::steady_clock::time_point{});
    return out;
}

}  // namespace platypus::vision
