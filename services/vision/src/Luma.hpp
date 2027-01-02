// Brightness of a frame between its pixel centres. Private to this library.
#pragma once

#include <platypus/hal/ICamera.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace platypus::vision {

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

}  // namespace platypus::vision
