// Captures saved by the kiosk, read back as camera frames for offline tools.
#pragma once

#include <platypus/hal/ICamera.hpp>

#include <filesystem>
#include <optional>

namespace platypus::capture {

/// A binary PPM (P6, maxval 255) as an RGB888 frame; nullopt if unreadable.
[[nodiscard]] std::optional<hal::Frame> loadPpm(const std::filesystem::path& path);

/// The raw frame a CSI capture kept (raw.json beside raw.raw10), decoded the
/// way the kiosk does (2x2 binning, the white balance recorded with it, gamma).
[[nodiscard]] std::optional<hal::Frame> loadRaw(const std::filesystem::path& metaPath);

/// A webcam frame, sized by the observation.json beside it (else 640x480).
/// nullopt when the file is not exactly that size.
[[nodiscard]] std::optional<hal::Frame> loadYuyv(const std::filesystem::path& path);

/// Any of the above, by extension, or a capture directory.
[[nodiscard]] std::optional<hal::Frame> load(const std::filesystem::path& input);

}  // namespace platypus::capture
