#include "CaptureFile.hpp"

#include <platypus/hal/Bayer.hpp>
#include <platypus/observation/Json.hpp>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace platypus::capture {

namespace {

/// Number after "key": in a flat JSON object (raw.json is written by the
/// kiosk with a fixed shape); NaN when absent.
double jsonNumber(const std::string& json, const std::string& key, std::size_t index = 0) {
    auto at = json.find("\"" + key + "\":");
    if (at == std::string::npos) return std::nan("");
    at += key.size() + 3;
    if (json[at] == '[') {
        ++at;
        for (std::size_t i = 0; i < index; ++i)
            at = json.find(',', at) + 1;
    }
    return std::strtod(json.c_str() + at, nullptr);
}

std::string readText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), {});
}

/// source.frame_width / frame_height of the record beside a capture; both are
/// strings there. 640x480, the webcam's mode, when there is no record.
std::pair<long, long> recordedSize(const std::filesystem::path& directory) {
    const auto parsed = observation::json::parse(readText(directory / "observation.json"));
    const auto* source = parsed.value ? parsed.value->find("source") : nullptr;
    const auto number = [&](const char* key) -> long {
        const auto* v = source ? source->find(key) : nullptr;
        return v && v->isString() ? std::strtol(v->asString().c_str(), nullptr, 10) : 0;
    };
    const long w = number("frame_width"), h = number("frame_height");
    if (w <= 0 || h <= 0 || w > 65535 || h > 65535) return {640, 480};
    return {w, h};
}

}  // namespace

std::optional<hal::Frame> loadPpm(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string magic;
    in >> magic;
    if (magic != "P6") return std::nullopt;
    const auto token = [&]() -> long {
        while (in >> std::ws && in.peek() == '#')
            in.ignore(1 << 16, '\n');
        long v = -1;
        in >> v;
        return v;
    };
    const long w = token(), h = token(), maxval = token();
    if (w <= 0 || h <= 0 || maxval != 255) return std::nullopt;
    in.get();  // the single whitespace before the pixels
    auto bytes = std::make_shared<std::vector<std::byte>>(static_cast<std::size_t>(w * h * 3));
    if (!in.read(reinterpret_cast<char*>(bytes->data()),
                 static_cast<std::streamsize>(bytes->size())))
        return std::nullopt;
    return hal::Frame({static_cast<std::uint16_t>(w), static_cast<std::uint16_t>(h),
                       hal::PixelFormat::RGB888, 0.0f},
                      bytes, std::chrono::steady_clock::time_point{});
}

std::optional<hal::Frame> loadRaw(const std::filesystem::path& metaPath) {
    std::ifstream metaIn(metaPath);
    const std::string meta((std::istreambuf_iterator<char>(metaIn)), {});
    const auto w = static_cast<std::uint32_t>(jsonNumber(meta, "width"));
    const auto h = static_cast<std::uint32_t>(jsonNumber(meta, "height"));
    const auto bpl = static_cast<std::uint32_t>(jsonNumber(meta, "bytes_per_line"));
    std::ifstream rawIn(metaPath.parent_path() / "raw.raw10", std::ios::binary);
    std::vector<std::byte> packed(static_cast<std::size_t>(bpl) * h);
    if (w == 0 || h == 0 ||
        !rawIn.read(reinterpret_cast<char*>(packed.data()),
                    static_cast<std::streamsize>(packed.size())))
        return std::nullopt;
    const auto raw = hal::bayer::unpackRaw10(packed, {w, h, bpl});
    if (raw.empty()) return std::nullopt;
    hal::bayer::RgbParams p;
    p.blackLevel = static_cast<std::uint16_t>(jsonNumber(meta, "black_level"));
    for (std::size_t c = 0; c < 3; ++c) {
        const double g = jsonNumber(meta, "white_balance_gains", c);
        p.gains[c] = std::isnan(g) ? 1.0f : static_cast<float>(g);
    }
    auto rgb = std::make_shared<std::vector<std::byte>>();
    for (const auto v : hal::bayer::binnedRgb(raw, w, h, p, nullptr))
        rgb->push_back(static_cast<std::byte>(v));
    return hal::Frame({static_cast<std::uint16_t>(w / 2), static_cast<std::uint16_t>(h / 2),
                       hal::PixelFormat::RGB888, 0.0f},
                      rgb, std::chrono::steady_clock::time_point{});
}

std::optional<hal::Frame> loadYuyv(const std::filesystem::path& path) {
    const auto [w, h] = recordedSize(path.parent_path());
    const std::string data = readText(path);
    // The exact size, so that a frame of another mode is refused, not skewed.
    if (data.size() != static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 2)
        return std::nullopt;
    auto bytes = std::make_shared<std::vector<std::byte>>();
    bytes->reserve(data.size());
    for (const char c : data)
        bytes->push_back(static_cast<std::byte>(c));
    return hal::Frame({static_cast<std::uint16_t>(w), static_cast<std::uint16_t>(h),
                       hal::PixelFormat::YUYV, 0.0f},
                      bytes, std::chrono::steady_clock::time_point{});
}

std::optional<hal::Frame> load(const std::filesystem::path& input) {
    namespace fs = std::filesystem;
    fs::path path = input;
    std::error_code ec;
    if (fs::is_directory(path, ec)) {
        for (const char* name : {"raw.json", "source.yuyv", "source.ppm"})
            if (fs::exists(input / name, ec)) {
                path = input / name;
                break;
            }
    }
    const auto extension = path.extension();
    if (extension == ".json") return loadRaw(path);
    if (extension == ".yuyv") return loadYuyv(path);
    if (extension == ".ppm") return loadPpm(path);
    return std::nullopt;
}

}  // namespace platypus::capture
