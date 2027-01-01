#include "platypus/vision/RimGlint.hpp"

#include "platypus/vision/Outline.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace platypus::vision {

namespace {

using Loop = std::vector<geometry::Vec2>;

// Shares of the paper's brightness. The sharpening of the webcam alone leaves
// a dip of at most 5 % outside the edge of the printed square (scan-0053).
constexpr double kDarkLine = 0.12;  ///< the line is at least this much darker than paper
constexpr double kDrop = 0.05;      ///< and than the strip inside it
/// A strip this much brighter than paper cannot be paper. One that is not may
/// be the gap between the part and a hair beside it, so it only counts where it
/// continues a brighter one.
constexpr double kBrighter = 0.10;
constexpr double kOtherPaper = 0.20;     ///< a ray that ends on something else says nothing
constexpr std::size_t kShortestRun = 4;  ///< points 1 px apart that are certain
constexpr double kStep = 0.25;
constexpr int kPasses = 3;
constexpr int kSlitPx = 3;
constexpr double kPaperPx = 5.0;  ///< beyond the reach, where the paper is read

class Luma {
   public:
    explicit Luma(const hal::Frame& frame)
        : pixels_(frame.pixels()), width_(frame.mode().width), height_(frame.mode().height) {
        switch (frame.mode().format) {
            case hal::PixelFormat::Gray8:
                stride_ = 1;
                break;
            case hal::PixelFormat::YUYV:
                stride_ = 2;
                break;
            case hal::PixelFormat::RGB888:
                stride_ = 3;
                break;
            default:
                break;
        }
    }
    [[nodiscard]] bool valid() const {
        return stride_ > 0 && width_ > 1 && height_ > 1 &&
               pixels_.size() == static_cast<std::size_t>(width_) *
                                     static_cast<std::size_t>(height_) *
                                     static_cast<std::size_t>(stride_);
    }
    /// Between pixel centres; nothing outside the frame.
    [[nodiscard]] std::optional<double> at(double x, double y) const {
        if (!(x >= 0.0 && y >= 0.0 && x <= width_ - 1 && y <= height_ - 1)) return std::nullopt;
        const int x0 = std::min(static_cast<int>(x), width_ - 2);
        const int y0 = std::min(static_cast<int>(y), height_ - 2);
        const double a = x - x0, b = y - y0;
        return (1 - b) * ((1 - a) * pixel(x0, y0) + a * pixel(x0 + 1, y0)) +
               b * ((1 - a) * pixel(x0, y0 + 1) + a * pixel(x0 + 1, y0 + 1));
    }

   private:
    [[nodiscard]] double pixel(int x, int y) const {
        const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                               static_cast<std::size_t>(x)) *
                              static_cast<std::size_t>(stride_);
        const auto byte = [&](std::size_t k) {
            return static_cast<double>(std::to_integer<std::uint8_t>(pixels_[i + k]));
        };
        return stride_ == 3 ? 0.30 * byte(0) + 0.59 * byte(1) + 0.11 * byte(2) : byte(0);
    }
    decltype(std::declval<const hal::Frame&>().pixels()) pixels_;
    int width_, height_, stride_ = 0;
};

struct Ray {
    geometry::Vec2 from, out;   ///< out: unit vector away from the metal
    std::vector<double> value;  ///< every kStep, up to the reach
    double paper = 0.0;         ///< 0: the ray left the frame
};

/// Points 1 px apart along the closed loop.
Loop everyPixel(const Loop& loop) {
    Loop out;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const auto& a = loop[i];
        const auto& b = loop[(i + 1) % loop.size()];
        const int n = std::max(1, static_cast<int>(std::lround(std::hypot(b.x - a.x, b.y - a.y))));
        for (int k = 0; k < n; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(n);
            out.push_back({a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)});
        }
    }
    return out;
}

double median(std::vector<double> v) {
    const auto mid = v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2);
    std::nth_element(v.begin(), mid, v.end());
    return *mid;
}

Ray cast(const Luma& luma, const Loop& pts, std::size_t i, double reach) {
    Ray ray;
    ray.from = pts[i];
    // Across a chord long enough to bridge the pixel steps.
    const std::size_t n = pts.size(), half = std::min<std::size_t>(6, n / 8);
    const auto &a = pts[(i + n - half) % n], &b = pts[(i + half) % n];
    const double dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
    if (!(length > 0.0)) return ray;
    // outlineOf() traces the outer loop with the metal on this side.
    const double ox = dy / length, oy = -dx / length;
    ray.out = {static_cast<float>(ox), static_cast<float>(oy)};
    // Three parallel rays together: noise is per pixel, a rim is not.
    const auto sample = [&](double s) -> std::optional<double> {
        double sum = 0.0;
        for (const double t : {-1.0, 0.0, 1.0}) {
            const auto v = luma.at(ray.from.x + s * ox - t * oy, ray.from.y + s * oy + t * ox);
            if (!v) return std::nullopt;
            sum += *v;
        }
        return sum / 3.0;
    };
    for (double s = 0.0; s <= reach; s += kStep) {
        const auto v = sample(s);
        if (!v) return ray;
        ray.value.push_back(*v);
    }
    std::vector<double> beyond;
    for (double s = reach + 0.5; s <= reach + kPaperPx; s += 0.5) {
        const auto v = sample(s);
        if (!v) return ray;
        beyond.push_back(*v);
    }
    ray.paper = median(std::move(beyond));
    return ray;
}

struct Rim {
    double shift = 0.0;    ///< from the traced edge to the true one; 0: no dark line seen
    bool certain = false;  ///< the strip inside the line is brighter than paper
};

Rim rimOf(const Ray& ray) {
    const auto& v = ray.value;
    const double dark = (1.0 - kDarkLine) * ray.paper;
    double peak = v.front();
    Rim rim;
    for (std::size_t i = 1; i + 1 < v.size(); ++i) {
        peak = std::max(peak, v[i]);
        if (v[i] > v[i - 1] || v[i] >= v[i + 1]) continue;  // the bottom of a dip
        if (v[i] > dark || peak - v[i] < kDrop * ray.paper) continue;
        const double level = (v[i] + ray.paper) / 2.0;
        for (std::size_t k = i + 1; k < v.size(); ++k)
            if (v[k] >= level) {
                rim.shift = kStep * (static_cast<double>(k) - (v[k] - level) / (v[k] - v[k - 1]));
                rim.certain = peak >= (1.0 + kBrighter) * ray.paper;
                break;
            }
    }
    return rim;
}

/// The part as a mask, so that a filled glint can never make the outline cross
/// itself. 1 is metal; the frame's size. Holes are left out.
class Mask {
   public:
    Mask(const Loop& loop, int width, int height)
        : labels_(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0),
          width_(width),
          height_(height) {
        for (int y = 0; y < height; ++y) {
            std::vector<float> cuts;
            const auto fy = static_cast<float>(y);
            for (std::size_t i = 0, j = loop.size() - 1; i < loop.size(); j = i++)
                if ((loop[i].y > fy) != (loop[j].y > fy))
                    cuts.push_back(loop[i].x + (fy - loop[i].y) * (loop[j].x - loop[i].x) /
                                                   (loop[j].y - loop[i].y));
            std::sort(cuts.begin(), cuts.end());
            for (std::size_t k = 0; k + 1 < cuts.size(); k += 2)
                for (int x = std::max(0, static_cast<int>(std::ceil(cuts[k])));
                     x < width && static_cast<float>(x) < cuts[k + 1]; ++x)
                    at(x, y) = 1;
        }
    }
    /// Fills the pixels along a ray whose centres are inside the true edge.
    void fill(const Ray& ray, double shift) {
        for (const double t : {-0.5, 0.0, 0.5})
            for (double s = 0.0; s <= shift + 0.5; s += kStep) {
                const auto x =
                    static_cast<int>(std::lround(ray.from.x + s * ray.out.x - t * ray.out.y));
                const auto y =
                    static_cast<int>(std::lround(ray.from.y + s * ray.out.y + t * ray.out.x));
                const double along = (static_cast<double>(x) - ray.from.x) * ray.out.x +
                                     (static_cast<double>(y) - ray.from.y) * ray.out.y;
                if (along > shift || !inside(x, y) || at(x, y)) continue;
                at(x, y) = 1;
                filled_.push_back({x, y});
            }
    }
    /// A glint fades at its ends and leaves a slit between the filled part and
    /// the edge beside it. Pixels near a filled one with metal on two opposite
    /// sides belong to the slit.
    void closeSlits() {
        for (std::size_t i = 0; i < filled_.size(); ++i) {
            const auto [fx, fy] = filled_[i];
            for (int y = fy - 1; y <= fy + 1; ++y)
                for (int x = fx - 1; x <= fx + 1; ++x) {
                    if (!inside(x, y) || at(x, y)) continue;
                    const auto metal = [&](int dx, int dy) {
                        for (int k = 1; k <= kSlitPx; ++k)
                            if (inside(x + k * dx, y + k * dy) && at(x + k * dx, y + k * dy))
                                return true;
                        return false;
                    };
                    if ((metal(1, 0) && metal(-1, 0)) || (metal(0, 1) && metal(0, -1)) ||
                        (metal(1, 1) && metal(-1, -1)) || (metal(1, -1) && metal(-1, 1))) {
                        at(x, y) = 1;
                        filled_.push_back({x, y});
                    }
                }
        }
    }
    /// The outer edge only; what is left of a glint inside is not a hole.
    [[nodiscard]] Loop outer() const {
        return outlineOf(labels_, width_, height_, 1, 0, 0, width_ - 1, height_ - 1,
                         std::numeric_limits<double>::max())
            .outer;
    }

   private:
    [[nodiscard]] bool inside(int x, int y) const {
        return x >= 0 && y >= 0 && x < width_ && y < height_;
    }
    std::int32_t& at(int x, int y) {
        return labels_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                       static_cast<std::size_t>(x)];
    }
    std::vector<std::int32_t> labels_;
    std::vector<std::pair<int, int>> filled_;
    int width_, height_;
};

struct Filled {
    double points = 0.0, moved = 0.0, largest = 0.0;
};

Filled fillGlints(const Luma& luma, const Loop& traced, double reach, Mask& mask) {
    Filled out;
    if (traced.size() < 3) return out;
    const Loop pts = everyPixel(traced);
    const std::size_t n = pts.size();
    out.points = static_cast<double>(n);
    if (n < 4 * kShortestRun) return out;
    std::vector<Ray> rays;
    std::vector<double> papers;
    for (std::size_t i = 0; i < n; ++i) {
        rays.push_back(cast(luma, pts, i, reach));
        if (rays.back().paper > 0.0) papers.push_back(rays.back().paper);
    }
    if (papers.empty()) return out;
    const double paper = median(std::move(papers));
    std::vector<double> shift(n, 0.0);
    std::vector<bool> certain(n, false);
    for (std::size_t i = 0; i < n; ++i)
        if (std::abs(rays[i].paper - paper) <= kOtherPaper * paper) {
            const auto rim = rimOf(rays[i]);
            shift[i] = rim.shift;
            certain[i] = rim.certain;
        }

    // One pixel's opinion is not a rim: the middle of five neighbours counts,
    // and only in a run.
    std::vector<double> smooth(n, 0.0);
    for (std::size_t i = 0; i < n; ++i)
        smooth[i] = median({shift[(i + n - 2) % n], shift[(i + n - 1) % n], shift[i],
                            shift[(i + 1) % n], shift[(i + 2) % n]});
    const auto gap = std::find(smooth.begin(), smooth.end(), 0.0);
    const std::size_t start =
        gap == smooth.end() ? 0 : static_cast<std::size_t>(gap - smooth.begin());
    for (std::size_t k = 0; k < n;) {
        std::size_t run = 0, sure = 0;
        while (k + run < n && smooth[(start + k + run) % n] > 0.0)
            sure += certain[(start + k + run++) % n];
        if (sure >= kShortestRun)
            for (std::size_t j = 0; j < run; ++j) {
                const std::size_t i = (start + k + j) % n;
                out.moved += 1.0;
                out.largest = std::max(out.largest, smooth[i]);
                mask.fill(rays[i], smooth[i]);
            }
        k += run + 1;
    }
    return out;
}

}  // namespace

RimRecovery recoverRim(const hal::Frame& frame, const geometry::Outline2& outlinePx,
                       double reachPx) {
    RimRecovery out{outlinePx};
    const Luma luma(frame);
    if (!luma.valid() || !(reachPx >= 1.0) || outlinePx.empty()) return out;
    Mask mask(outlinePx.outer, frame.mode().width, frame.mode().height);
    // The side walls of a notch point sideways, so a filled one is looked at
    // again with its walls gone.
    for (int pass = 0; pass < kPasses; ++pass) {
        const auto found = fillGlints(luma, out.outline.outer, reachPx, mask);
        if (found.moved == 0.0) break;
        out.share = std::max(out.share, found.moved / found.points);
        out.largestShiftPx = std::max(out.largestShiftPx, found.largest);
        mask.closeSlits();
        out.outline.outer = mask.outer();
    }
    return out;
}

}  // namespace platypus::vision
