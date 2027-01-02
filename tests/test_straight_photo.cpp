// A printed square beside the part tells how the lens bends the photo and how
// the camera is tilted. Drawn photos: every pixel's rays are followed from a
// tilted camera through a bent lens to the table, where sizes are exact.
#include "CaptureToStep.hpp"

#include <platypus/vision/ScoutAnalyzer.hpp>
#include <platypus/vision/StraightPhoto.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace {

using namespace platypus;
using exporter::LoopKind;

constexpr double kPi = 3.14159265358979;
constexpr int kW = 640, kH = 480;

struct Scene {
    double lens = 0.0;                 ///< as StraightPhoto::lens
    double second = 0.0;               ///< a further bend with the fourth power
    double lensX = 0.0, lensY = 0.0;   ///< px: middle of the lens off the picture's
    double tilt = 0.0, towards = 0.0;  ///< radians
    double squareX = -20.0, squareY = 0.0, squareTurn = 0.0;  ///< mm on the table
    double partX = 15.0, partY = 0.0, partTurn = 0.0;
    bool plate = false;   ///< 30 x 20 mm with a 10 mm hole, else a 19.12 / 8.71 ring
    double metal = 0.14;  ///< brightness; as black as the square, so that one threshold fits both
    double blur = 0.8;    ///< px
    double noise = 0.01;
    unsigned seed = 1;
};

constexpr double kCameraMm = 130.0;  ///< from lens to table: 0.13 mm per px, as on the bench
constexpr double kFocalPx = 1000.0;

/// Brightness of the table at a place in mm, 1 = paper.
double table(const Scene& s, double x, double y) {
    const auto turned = [](double dx, double dy, double angle) {
        return std::array<double, 2>{std::cos(angle) * dx + std::sin(angle) * dy,
                                     -std::sin(angle) * dx + std::cos(angle) * dy};
    };
    const auto q = turned(x - s.squareX, y - s.squareY, s.squareTurn);
    if (std::max(std::abs(q[0]), std::abs(q[1])) < 10.0) return 0.14;
    const auto p = turned(x - s.partX, y - s.partY, s.partTurn);
    const double r = std::hypot(p[0], p[1]);
    const bool metal = s.plate ? std::abs(p[0]) < 15.0 && std::abs(p[1]) < 10.0 && r > 5.0
                               : r < 19.12 / 2 && r > 8.71 / 2;
    return metal ? s.metal : 1.0;
}

hal::Frame photo(const Scene& s) {
    // The camera looks at the table's origin along `axis`; right and down
    // complete it.
    const double sn = std::sin(s.tilt), cs = std::cos(s.tilt);
    const double ca = std::cos(s.towards), sa = std::sin(s.towards);
    // Rodrigues: turn about the level axis (ca, sa, 0) by `tilt`.
    const auto turn = [&](std::array<double, 3> v) {
        const double dot = (ca * v[0] + sa * v[1]) * (1.0 - cs);
        return std::array<double, 3>{v[0] * cs + sa * v[2] * sn + ca * dot,
                                     v[1] * cs - ca * v[2] * sn + sa * dot,
                                     v[2] * cs + (ca * v[1] - sa * v[0]) * sn};
    };
    const auto right = turn({1, 0, 0}), down = turn({0, 1, 0}), axis = turn({0, 0, 1});
    const double midX = (kW - 1) / 2.0 + s.lensX, midY = (kH - 1) / 2.0 + s.lensY;
    const double corner2 = (kW - 1) * (kW - 1) / 4.0 + (kH - 1) * (kH - 1) / 4.0;
    std::mt19937 random(s.seed);
    const auto uniform = [&] { return static_cast<double>(random()) / 4294967296.0; };
    constexpr int kSub = 4;
    std::vector<double> sharp;
    sharp.reserve(static_cast<std::size_t>(kW * kH));
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const auto at = [&](double u, double v) {
                const double px = x - 0.5 + u - midX, py = y - 0.5 + v - midY;
                const double r2 = (px * px + py * py) / corner2;
                const double f = 1.0 + s.lens * r2 + s.second * r2 * r2;
                std::array<double, 3> ray{};
                for (std::size_t i = 0; i < 3; ++i)
                    ray[i] = px * f * right[i] + py * f * down[i] + kFocalPx * axis[i];
                // From -kCameraMm * axis down to z = 0.
                const double t = kCameraMm * axis[2] / ray[2];
                return table(s, t * ray[0] - kCameraMm * axis[0], t * ray[1] - kCameraMm * axis[1]);
            };
            // Only a pixel with an edge in it needs more than its corners.
            const double first = at(0, 0);
            double sum = first;
            if (at(1, 0) != first || at(0, 1) != first || at(1, 1) != first) {
                sum = 0.0;
                for (int k = 0; k < kSub * kSub; ++k)
                    sum += at((k % kSub + 0.5) / kSub, (k / kSub + 0.5) / kSub);
                sum /= kSub * kSub;
            }
            sharp.push_back(sum);
        }
    std::array<double, 9> kernel{};
    double total = 0.0;
    for (int i = -4; i <= 4; ++i)
        total += kernel[static_cast<std::size_t>(i + 4)] = std::exp(-i * i / (2 * s.blur * s.blur));
    const auto pass = [&](const std::vector<double>& from, bool across) {
        std::vector<double> to(from.size());
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                double v = 0.0;
                for (int i = -4; i <= 4; ++i) {
                    const int u = across ? std::clamp(x + i, 0, kW - 1) : x;
                    const int w = across ? y : std::clamp(y + i, 0, kH - 1);
                    v += kernel[static_cast<std::size_t>(i + 4)] *
                         from[static_cast<std::size_t>(w * kW + u)];
                }
                to[static_cast<std::size_t>(y * kW + x)] = v / total;
            }
        return to;
    };
    auto pixels = std::make_shared<std::vector<std::byte>>();
    for (const double v : pass(pass(sharp, true), false)) {
        double n = -6.0;  // not std::normal_distribution: it differs between compilers
        for (int j = 0; j < 12; ++j)
            n += uniform();
        pixels->push_back(
            static_cast<std::byte>(std::clamp(std::lround(170.0 * (v + s.noise * n)), 0L, 255L)));
    }
    return hal::Frame({kW, kH, hal::PixelFormat::Gray8, 30.0f}, pixels,
                      std::chrono::steady_clock::time_point{});
}

struct Seen {
    bool ok = false, straightened = false;
    double worst = 0.0;  ///< share of the size, signed
    double doubt = 0.0;
    double lens = 0.0, tilt = 0.0;  ///< found
};

Seen measure(const Scene& s, const hal::Frame& frame, bool straighten) {
    capture::Options options;
    options.thicknessMm = 2.0;
    options.straighten = straighten;
    const auto analyzed = vision::analyzeFrame(frame, {});
    if (!analyzed.ok()) return {};
    const auto found = vision::straightenPhoto(frame, analyzed.analysis->reference);
    const auto r = capture::convert(frame, options);
    Seen out{false, r.straightened, 0.0, r.lengthDoubt, found.lens, found.tiltDeg};
    const auto& o = r.profile.outer;
    if (!r.ok() || r.profile.holes.size() != 1 || r.profile.holes[0].kind != LoopKind::Circle ||
        o.kind != (s.plate ? LoopKind::Polygon : LoopKind::Circle) ||
        (s.plate && o.corners.size() != 4))
        return out;
    out.ok = true;
    const auto note = [&](double mm, double truth) {
        if (std::abs(mm / truth - 1.0) > std::abs(out.worst)) out.worst = mm / truth - 1.0;
    };
    for (const auto& d : r.dimensions) {
        if (d.id == "hole1") note(d.mm, s.plate ? 10.0 : 8.71);
        if (d.id == "outer") note(d.mm, 19.12);
        if (d.id.starts_with("outer.side")) note(d.mm, d.mm > 25.0 ? 30.0 : 20.0);
    }
    return out;
}

struct Study {
    double rmsBefore = 0.0, worstBefore = 0.0, rms = 0.0, worst = 0.0;
    int lostBefore = 0, lost = 0, left = 0, covered = 0, count = 0;
};

/// The same photos, as photographed and straightened. The numbers in README.md
/// come from PLATYPUS_LENS_CASES=60.
template <typename Vary>
Study study(const char* name, unsigned seed, Vary vary) {
    const char* wanted = std::getenv("PLATYPUS_LENS_CASES");
    Study out;
    out.count = wanted ? std::atoi(wanted) : 4;
    std::mt19937 random(seed);
    const auto between = [&](double a, double b) {
        return a + (b - a) * static_cast<double>(random()) / 4294967296.0;
    };
    int found = 0, foundBefore = 0;
    for (int i = 0; i < out.count; ++i) {
        Scene s;
        s.plate = i % 2 != 0;
        s.squareX = between(-27, -20);
        s.squareY = between(-12, 12);
        s.squareTurn = between(-0.06, 0.06);
        s.partX = between(10, 18);
        s.partY = between(-10, 10);
        s.partTurn = between(0, kPi);
        s.towards = between(0, 2 * kPi);
        s.blur = between(0.5, 1.1);
        s.seed = static_cast<unsigned>(random());
        vary(s, between);
        const auto frame = photo(s);
        const auto before = measure(s, frame, false), after = measure(s, frame, true);
        if (std::getenv("PLATYPUS_LENS_VERBOSE"))
            std::printf(
                "    %2d lens %+.3f found %+.3f tilt %4.1f found %4.1f: %s%+.2f %% -> %s%+.2f %% "
                "(doubt %.2f %%)\n",
                i, s.lens, after.lens, s.tilt * 180 / kPi, after.tilt, before.ok ? "" : "lost ",
                100 * before.worst, after.ok ? "" : "lost ", 100 * after.worst, 100 * after.doubt);
        if (before.ok) {
            ++foundBefore;
            out.rmsBefore += before.worst * before.worst;
            out.worstBefore = std::max(out.worstBefore, std::abs(before.worst));
        } else {
            ++out.lostBefore;
        }
        if (!after.straightened && after.ok) ++out.left;
        if (after.ok) {
            ++found;
            out.rms += after.worst * after.worst;
            out.worst = std::max(out.worst, std::abs(after.worst));
            if (std::abs(after.worst) <= after.doubt) ++out.covered;
        } else {
            ++out.lost;
        }
    }
    out.rms = std::sqrt(out.rms / std::max(1, found));
    out.rmsBefore = std::sqrt(out.rmsBefore / std::max(1, foundBefore));
    std::printf(
        "  %-22s size error rms %.2f -> %.2f %%, worst %.2f -> %.2f %%, shape lost %d -> %d,"
        " left as photographed %d, within the doubt %d of %d\n",
        name, 100 * out.rmsBefore, 100 * out.rms, 100 * out.worstBefore, 100 * out.worst,
        out.lostBefore, out.lost, out.left, out.covered, out.count);
    return out;
}

}  // namespace

void test_straight_photo() {
    // One scene whose lens and tilt are known.
    Scene known;
    known.lens = 0.11;
    known.tilt = 8 * kPi / 180;
    known.towards = 0.9;
    const auto taken = photo(known);
    const auto seen = vision::analyzeFrame(taken, {});
    assert(seen.ok());
    const auto flat = vision::straightenPhoto(taken, seen.analysis->reference);
    std::printf(
        "  lens %.3f (true 0.110, doubt %.3f), tilt %.1f (true 8.0), sides %.2f -> %.2f px\n",
        flat.lens, flat.lensDoubt, flat.tiltDeg, flat.bowBeforePx, flat.bowAfterPx);
    assert(flat.frame && flat.why.empty());
    assert(std::abs(flat.lens - 0.11) < 0.015 && std::abs(flat.tiltDeg - 8.0) < 2.0);
    assert(flat.bowAfterPx < flat.bowBeforePx);
    const auto again = vision::straightenPhoto(taken, seen.analysis->reference);
    assert(std::equal(flat.frame->pixels().begin(), flat.frame->pixels().end(),
                      again.frame->pixels().begin(), again.frame->pixels().end()));

    // A wrong place for the square, or a photo that is cut off: no correction, and a reason.
    auto elsewhere = seen.analysis->reference;
    elsewhere.minX += 250;
    elsewhere.maxX += 250;
    const auto lost = vision::straightenPhoto(taken, elsewhere);
    assert(!lost.frame && !lost.why.empty());
    assert(!vision::straightenPhoto(hal::Frame{}, seen.analysis->reference).frame);

    // Too noisy to show the lens: the sizes stay as photographed, and the
    // report says so.
    known.noise = 0.12;
    capture::Options options;
    options.thicknessMm = 2.0;
    const auto noisy = capture::convert(photo(known), options);
    std::printf("  noisy photo: %s\n%s", noisy.error.c_str(), noisy.report.c_str());
    assert(noisy.ok() && !noisy.straightened);
    assert(noisy.report.find("WARNING: lens and tilt are still in the sizes") != std::string::npos);

    const auto tilted = [](Scene& s, const auto& between) { s.tilt = between(0, 10) * kPi / 180; };
    const auto both = [&](Scene& s, const auto& between) {
        tilted(s, between);
        s.lens = between(-0.1, 0.15);
    };
    // The limits are for the usual photos; a longer run only reports.
    const bool free = std::getenv("PLATYPUS_LENS_CASES") != nullptr;
    // Nothing to correct: the fit's own noise is the price.
    const auto none = study("no lens, no tilt", 11, [](Scene&, const auto&) {});
    assert(free || (none.lost == 0 && none.worst < 0.01));
    const auto tilt = study("tilt", 12, tilted);
    assert(free || (tilt.lost == 0 && tilt.worst < 0.012 && tilt.rms < tilt.rmsBefore / 3));
    const auto lens =
        study("lens", 13, [](Scene& s, const auto& between) { s.lens = between(-0.1, 0.15); });
    assert(free || (lens.lost == 0 && lens.worst < 0.012 && lens.rms < lens.rmsBefore / 2));
    const auto all = study("lens and tilt", 14, both);
    assert(free || (all.lost == 0 && all.worst < 0.02 && all.rms < all.rmsBefore / 3));
    // What the model does not know. Better than nothing, not exact.
    const auto aside = study("middle of lens 12 px off", 15, [&](Scene& s, const auto& between) {
        both(s, between);
        const double a = between(0, 2 * kPi);
        s.lensX = 12 * std::cos(a);
        s.lensY = 12 * std::sin(a);
    });
    assert(free || (aside.lost == 0 && aside.rms < aside.rmsBefore / 2));
    const auto two = study("lens of two numbers", 16, [&](Scene& s, const auto& between) {
        both(s, between);
        s.lens = std::abs(s.lens);
        s.second = -0.3 * s.lens;
    });
    assert(free || (two.lost == 0 && two.rms < two.rmsBefore / 2));
    // Grey metal beside a black square: one threshold for both cuts its edge
    // elsewhere. Not the lens, and not corrected here.
    const auto grey = study("grey part, lens, tilt", 14, [&](Scene& s, const auto& between) {
        both(s, between);
        s.metal = 0.4;
    });
    assert(free || (grey.lost == 0 && grey.rms < grey.rmsBefore / 2));
    std::puts("test_straight_photo: OK");
}
