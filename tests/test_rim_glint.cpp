// A glint on a rounded rim must not become a notch in the part, and nothing
// that only looks a little like one (shadow, dust, a neighbour) may move the
// edge. Drawn photos: sizes are exact, light and camera are a simple model.
#include "CaptureToStep.hpp"

#include <platypus/vision/RimGlint.hpp>
#include <platypus/vision/ScoutAnalyzer.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace {

using namespace platypus;
using exporter::LoopKind;

constexpr double kPi = 3.14159265358979;
constexpr int kW = 640, kH = 480;
constexpr double kPxPerMm = 9.0;  // the square is 180 px wide
constexpr double kX = 440.0, kY = 240.0;

enum class Shape { Ring, Plate };

struct Look {
    Shape shape = Shape::Ring;
    double size = 19.0;               ///< mm: outer diameter, or the plate's length
    double inner = 8.5;               ///< mm: bore diameter, or the slot's width
    double boreX = 0.0, boreY = 0.0;  ///< mm: the ring's bore off its middle
    double turn = 0.0;                ///< of the plate
    double rim = 5.0;                 ///< px: width of the rounded edge
    double line = 1.6;                ///< px: dark line outside the glint
    double glint = 1.3;               ///< brightness of the glint, paper = 1; 0: no glint
    double light = 0.0;               ///< direction the lamp stands in
    bool glintInBore = true;
    double lobe = 0.8;    ///< the glint is seen where cos(angle to the lamp) > lobe
    double shadow = 0.0;  ///< depth next to the part, away from the lamp
    double shadowPx = 6.0;
    bool shadowAllRound = false;
    double blur = 0.7;  ///< px, sigma
    double sharpen = 0.3;
    double noise = 0.01;
    unsigned seed = 1;
    /// Anything else on the paper: brightness at a pixel, 1 = paper.
    std::function<double(double, double)> extra = [](double, double) { return 1.0; };
};

/// Signed distance to a rounded rectangle, negative inside.
double roundedRect(double u, double v, double length, double width, double r) {
    const double a = std::abs(u) - length / 2 + r, b = std::abs(v) - width / 2 + r;
    return std::hypot(std::max(a, 0.0), std::max(b, 0.0)) + std::min(std::max(a, b), 0.0) - r;
}

/// Signed distance to the part's metal in px.
double distanceTo(const Look& k, double x, double y) {
    const double dx = x - kX, dy = y - kY;
    if (k.shape == Shape::Ring) {
        const double r = std::hypot(dx, dy);
        const double bore = std::hypot(dx - k.boreX * kPxPerMm, dy - k.boreY * kPxPerMm);
        return std::max(r - k.size / 2 * kPxPerMm, k.inner / 2 * kPxPerMm - bore);
    }
    const double c = std::cos(k.turn), s = std::sin(k.turn);
    const double u = c * dx + s * dy, v = -s * dx + c * dy;
    const double outer = roundedRect(u, v, k.size * kPxPerMm, 14 * kPxPerMm, 3 * kPxPerMm);
    const double slot =
        roundedRect(u, v, 10 * kPxPerMm, k.inner * kPxPerMm, k.inner / 2 * kPxPerMm);
    return std::max(outer, -slot);
}

hal::Frame photo(const Look& k) {
    std::vector<double> light(static_cast<std::size_t>(kW * kH));
    const auto index = [](int x, int y) { return static_cast<std::size_t>(y * kW + x); };
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            double v = k.extra(x, y);
            const bool near = std::abs(x - kX) < 170.0 && std::abs(y - kY) < 170.0;
            const double d = near ? distanceTo(k, x, y) : 1e9;
            if (d < 15.0) {
                const double nx = distanceTo(k, x + 0.5, y) - distanceTo(k, x - 0.5, y);
                const double ny = distanceTo(k, x, y + 0.5) - distanceTo(k, x, y - 0.5);
                const double facing =
                    (nx * std::cos(k.light) + ny * std::sin(k.light)) / std::hypot(nx, ny, 1e-9);
                double metal = 0.45;
                if (d > -k.line)
                    metal = 0.4;
                else if (k.glint > 0.0 && d > -k.rim && facing > k.lobe &&
                         (k.glintInBore ||
                          std::hypot(x - kX, y - kY) > k.size * kPxPerMm / 2 - k.rim))
                    metal +=
                        (k.glint - metal) * std::min(1.0, 3.0 * (facing - k.lobe) / (1.0 - k.lobe));
                const double away = k.shadowAllRound ? 1.0 : std::max(0.0, -facing);
                const double paper =
                    v * (1.0 - k.shadow * away * std::exp(-std::max(d, 0.0) / (k.shadowPx / 2)));
                const double cover = std::clamp(0.5 - d, 0.0, 1.0);
                v = cover * metal + (1.0 - cover) * paper;
            }
            if (x >= 60 && x < 240 && y >= 150 && y < 330) v = 0.14;
            light[index(x, y)] = v;
        }
    // The camera: blur, then its own sharpening, then noise.
    const auto blurred = [&](const std::vector<double>& in, double sigma) {
        std::vector<double> kernel;
        double sum = 0.0;
        for (int i = -4; i <= 4; ++i)
            sum += kernel.emplace_back(std::exp(-i * i / (2 * sigma * sigma)));
        std::vector<double> half(in.size()), out(in.size());
        for (const bool across : {true, false}) {
            const auto& from = across ? in : half;
            auto& to = across ? half : out;
            for (int y = 0; y < kH; ++y)
                for (int x = 0; x < kW; ++x) {
                    double v = 0.0;
                    for (int i = -4; i <= 4; ++i)
                        v += kernel[static_cast<std::size_t>(i + 4)] *
                             from[across ? index(std::clamp(x + i, 0, kW - 1), y)
                                         : index(x, std::clamp(y + i, 0, kH - 1))];
                    to[index(x, y)] = v / sum;
                }
        }
        return out;
    };
    const auto seen = blurred(light, k.blur);
    const auto soft = blurred(seen, 1.0);
    std::mt19937 random(k.seed);
    auto pixels = std::make_shared<std::vector<std::byte>>();
    for (std::size_t i = 0; i < seen.size(); ++i) {
        // Not std::normal_distribution: its numbers differ between compilers.
        double n = -6.0;
        for (int j = 0; j < 12; ++j)
            n += static_cast<double>(random()) / 4294967296.0;
        const double v = seen[i] + k.sharpen * (seen[i] - soft[i]) + k.noise * n;
        pixels->push_back(static_cast<std::byte>(std::clamp(std::lround(150.0 * v), 0L, 255L)));
    }
    return hal::Frame({kW, kH, hal::PixelFormat::Gray8, 30.0f}, pixels,
                      std::chrono::steady_clock::time_point{});
}

struct Errors {
    double outer = 0.0, inner = 0.0;  ///< mm, signed
    double share = 0.0;
};

/// A size that was not found as such, or is more than 9 mm off, is a lost shape.
Errors measure(const Look& k, const hal::Frame& frame, bool recover) {
    capture::Options options;
    options.thicknessMm = 2.0;
    options.recoverRim = recover;
    options.straighten = false;  // these photos have no lens; only the rim is asked
    const auto r = capture::convert(frame, options);
    Errors e{9.0, 9.0, r.rimShare};
    if (!r.ok()) return e;
    for (const auto& d : r.dimensions) {
        if (k.shape == Shape::Ring) {
            if (d.id == "outer") e.outer = d.mm - k.size;
            if (d.id == "hole1") e.inner = d.mm - k.inner;
        } else {
            if (d.id.starts_with("outer.side")) {
                const double off =
                    std::abs(d.mm - k.size) < std::abs(d.mm - 14) ? d.mm - k.size : d.mm - 14;
                if (e.outer == 9.0 || std::abs(off) > std::abs(e.outer)) e.outer = off;
            }
            if (d.id == "hole1.width") e.inner = d.mm - k.inner;
        }
    }
    return e;
}

struct Summary {
    double mean = 0.0, worst = 0.0;
    int lost = 0;
};

Summary summary(const std::vector<double>& errors) {
    Summary s;
    for (const double e : errors) {
        if (std::abs(e) >= 9.0) {
            ++s.lost;
            continue;
        }
        s.mean += std::abs(e);
        s.worst = std::max(s.worst, std::abs(e));
    }
    s.mean /= std::max<double>(1.0, static_cast<double>(errors.size()) - s.lost);
    return s;
}

struct Comparison {
    Summary traced, found;
    bool moved = false;      ///< the edge of at least one part
    bool holeMoved = false;  ///< must never happen
};

/// The same drawn photos, as traced and with the rim looked for. The numbers in
/// README.md come from PLATYPUS_RIM_CASES=40.
Comparison compare(
    const char* name, unsigned seed,
    const std::function<void(Look&, const std::function<double(double, double)>&)>& vary) {
    const char* wanted = std::getenv("PLATYPUS_RIM_CASES");
    const int count = wanted ? std::atoi(wanted) : 8;
    std::mt19937 random(seed);
    const auto between = [&](double a, double b) {
        return a + (b - a) * static_cast<double>(random()) / 4294967296.0;
    };
    std::vector<double> traced, found;
    Comparison c;
    for (int i = 0; i < count; ++i) {
        Look k;
        k.shape = i % 2 ? Shape::Plate : Shape::Ring;
        k.size = between(17, 24);
        k.inner = between(5, 9);
        k.turn = between(0, kPi);
        k.light = between(0, 2 * kPi);
        k.blur = between(0.5, 1.0);
        k.sharpen = between(0.0, 0.5);
        k.seed = static_cast<unsigned>(random());
        vary(k, between);
        const auto frame = photo(k);
        const auto a = measure(k, frame, false), b = measure(k, frame, true);
        traced.push_back(a.outer);
        found.push_back(b.outer);
        c.moved |= b.share > 0.0;
        c.holeMoved |= std::abs(a.inner - b.inner) > 0.01;  // the origin moves, the fit follows
    }
    c.traced = summary(traced);
    c.found = summary(found);
    std::printf(
        "  %-21s outer error mean %.2f -> %.2f, worst %.2f -> %.2f mm, shape lost %d -> %d"
        " of %d\n",
        name, c.traced.mean, c.found.mean, c.traced.worst, c.found.worst, c.traced.lost,
        c.found.lost, count);
    return c;
}

geometry::Vec2 centroid(const std::vector<geometry::Vec2>& loop) {
    double area = 0.0, x = 0.0, y = 0.0;
    const auto& o = loop.front();
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const auto& p = loop[i];
        const auto& q = loop[(i + 1) % loop.size()];
        const double px = p.x - o.x, py = p.y - o.y, qx = q.x - o.x, qy = q.y - o.y;
        const double c = px * qy - py * qx;
        area += c / 2;
        x += c * (px + qx) / 6;
        y += c * (py + qy) / 6;
    }
    return {static_cast<float>(o.x + x / area), static_cast<float>(o.y + y / area)};
}

/// PLATYPUS_RIM_SEED draws other parts than the ones the limits were set on.
unsigned seed(unsigned usual) {
    const char* other = std::getenv("PLATYPUS_RIM_SEED");
    return usual + (other ? static_cast<unsigned>(std::atoi(other)) : 0u);
}

struct Middles {
    double area = 0.0, areaWorst = 0.0;  ///< mm off, by the middle of the area
    double fit = 0.0, fitWorst = 0.0;    ///< by the tool
    double rimArea = 0.0, rimFit = 0.0;  ///< the middle of the outer edge in the photo
    double size = 0.0, sizeWorst = 0.0;  ///< the outer diameter
    int lost = 0;
    int used = 0;  ///< outer edges of which a part was left out
};

/// Rings with a bore at a known place off the middle: how far off the tool puts
/// it, next to what the centroid of the same traced edges gives.
Middles middles(
    const char* name, unsigned seed,
    const std::function<void(Look&, const std::function<double(double, double)>&)>& vary) {
    const char* wanted = std::getenv("PLATYPUS_RIM_CASES");
    const int count = wanted ? std::atoi(wanted) : 8;
    std::mt19937 random(seed);
    const auto between = [&](double a, double b) {
        return a + (b - a) * static_cast<double>(random()) / 4294967296.0;
    };
    Middles m;
    int found = 0;
    for (int i = 0; i < count; ++i) {
        Look k;
        k.glint = 0.0;
        k.glintInBore = false;
        k.size = between(17, 24);
        k.inner = between(5, 9);
        k.boreX = between(-1, 1);
        k.boreY = between(-1, 1);
        k.light = between(0, 2 * kPi);
        k.blur = between(0.5, 1.0);
        k.sharpen = between(0.0, 0.5);
        k.seed = static_cast<unsigned>(random());
        vary(k, between);
        const auto frame = photo(k);
        capture::Options options;
        options.thicknessMm = 2.0;
        options.straighten = false;  // these photos have no lens; only the rim is asked
        const auto r = capture::convert(frame, options);
        if (!r.ok() || r.profile.outer.kind != LoopKind::Circle || r.profile.holes.size() != 1 ||
            r.profile.holes[0].kind != LoopKind::Circle) {
            ++m.lost;
            continue;
        }
        ++found;
        const auto analyzed = vision::analyzeFrame(frame, {});
        const auto& a = *analyzed.analysis;
        const auto traced = vision::recoverRim(frame, a.subjectOutlinePx, 1.0 / a.mmPerPixel);
        const auto outer = centroid(traced.outline.outer), bore = centroid(traced.outline.holes[0]);
        const double byArea = std::hypot((bore.x - outer.x) * a.mmPerPixel - k.boreX,
                                         (bore.y - outer.y) * a.mmPerPixel - k.boreY);
        const auto &o = r.profile.outer.centre, &h = r.profile.holes[0].centre;
        const double byFit = std::hypot(h.x - o.x - k.boreX, o.y - h.y - k.boreY);  // y is up
        const double size = std::abs(r.profile.outer.diameter - k.size);
        // The same for the outer edge alone, in the photo. Shadow moves rim and bore
        // the same way, so the distance between them can look better than it is.
        float minX = std::numeric_limits<float>::max(), maxY = 0.0f;
        for (const auto& p : traced.outline.outer) {
            minX = std::min(minX, p.x);
            maxY = std::max(maxY, p.y);
        }
        m.rimArea += std::hypot(outer.x - kX, outer.y - kY) * a.mmPerPixel;
        m.rimFit += std::hypot((minX - kX) * a.mmPerPixel + o.x, (maxY - kY) * a.mmPerPixel - o.y);
        if (r.profile.outer.leftOut > 0.0) ++m.used;
        m.area += byArea;
        m.fit += byFit;
        m.size += size;
        m.areaWorst = std::max(m.areaWorst, byArea);
        m.fitWorst = std::max(m.fitWorst, byFit);
        m.sizeWorst = std::max(m.sizeWorst, size);
    }
    for (double* sum : {&m.area, &m.fit, &m.rimArea, &m.rimFit, &m.size})
        *sum /= std::max(1, found);
    std::printf(
        "  %-21s bore place mean %.3f -> %.3f, worst %.3f -> %.3f mm; middle of the rim %.3f -> "
        "%.3f mm; size error %.3f, worst %.3f mm; used %d, shape lost %d of %d\n",
        name, m.area, m.fit, m.areaWorst, m.fitWorst, m.rimArea, m.rimFit, m.size, m.sizeWorst,
        m.used, m.lost, count);
    return m;
}

}  // namespace

void test_rim_glint() {
    using Between = std::function<double(double, double)>;
    const auto glint = [](Look& k, const Between& between) {
        k.rim = between(4, 8);
        k.line = between(1.2, 2.5);
        k.glint = between(0.9, 1.5);
        k.lobe = between(0.5, 0.9);
    };
    const auto better = [](const Comparison& c) {
        assert(c.moved && !c.holeMoved);
        assert(c.found.lost <= c.traced.lost);
        // The circle fit leaves a notch out by itself, so a set of drawn parts can
        // be good to 0.03 mm as traced; then there is nothing left to win.
        assert(c.found.lost < c.traced.lost || c.found.mean < c.traced.mean ||
               c.traced.mean < 0.03);
        assert(c.found.mean < 0.11);  // 0.10 before the circle fit
    };
    const auto untouched = [](const Comparison& c) {
        assert(!c.moved && !c.holeMoved);
        assert(c.found.mean == c.traced.mean && c.found.lost == c.traced.lost);
    };
    better(compare("glint", 11, glint));
    better(compare("glint, shadow behind", 12, [&](Look& k, const Between& between) {
        glint(k, between);
        k.shadow = between(0.1, 0.5);
        k.shadowPx = between(4, 10);
    }));
    better(compare("glint in the shadow", 13, [&](Look& k, const Between& between) {
        glint(k, between);
        k.shadow = between(0.1, 0.4);
        k.shadowPx = between(4, 10);
        k.shadowAllRound = true;
    }));
    untouched(compare("shadow, no glint", 14, [](Look& k, const Between& between) {
        k.glint = 0.0;
        k.shadow = between(0.1, 0.5);
        k.shadowPx = between(4, 10);
        k.shadowAllRound = true;
    }));
    untouched(compare("dust beside the part", 15, [](Look& k, const Between& between) {
        k.glint = 0.0;
        const double gap = between(2, 8), at = between(0, 2 * kPi), width = between(1, 3);
        const Look bare = k;
        k.extra = [=](double x, double y) {
            const double d = distanceTo(bare, x, y);
            const double a = std::remainder(std::atan2(y - kY, x - kX) - at, 2 * kPi);
            return d > gap && d < gap + width && std::abs(a) < 0.15 ? 0.5 : 1.0;
        };
    }));

    // Where the middle is. Bores without a glint: with one, the bore is mostly not
    // seen as round at all.
    const auto clean = middles("clean ring", seed(21), [](Look&, const Between&) {});
    assert(clean.used == 0 && clean.lost == 0 && clean.fitWorst < 0.03);
    assert(std::abs(clean.fit - clean.area) < 1e-3);
    const auto bright = middles("glint", seed(22), glint);
    const auto dim = middles("dim glint", seed(23), [&](Look& k, const Between& between) {
        glint(k, between);
        k.glint = between(0.8, 1.0);
    });
    const auto shadow =
        middles("shadow on one side", seed(25), [](Look& k, const Between& between) {
            k.shadow = between(0.3, 0.6);
            k.shadowPx = between(6, 14);
        });
    for (const auto& m : {bright, dim})
        assert(m.used > 0 && m.fit < m.area && m.fitWorst <= m.areaWorst && m.rimFit < m.rimArea);
    assert(shadow.rimFit <= shadow.rimArea);

    // Nothing to look at: the outline comes back as it was.
    const geometry::Outline2 square{{{10, 10}, {40, 10}, {40, 40}, {10, 40}}, {}};
    assert(!vision::recoverRim(hal::Frame(), square, 9.0).changed());
    assert(!vision::recoverRim(photo({}), {}, 9.0).changed());
    assert(!vision::recoverRim(photo({}), square, std::nan("")).changed());
    std::puts("test_rim_glint: OK");
}
