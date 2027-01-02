// capture_to_step: one stored capture to one editable STEP file.
//
//   capture_to_step CAPTURE --thickness MM [--out FILE.step] [options]
//   capture_to_step --example [--out FILE.step]
//
// See README.md in this folder. Exit codes: 0 written, 1 the photo or file is
// not usable, 2 wrong use.
#include "CaptureFile.hpp"
#include "CaptureToStep.hpp"

#include <charconv>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace platypus;

std::optional<double> number(const std::string& text) {
    double value = 0.0;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), value);
    if (r.ec != std::errc{} || r.ptr != text.data() + text.size()) return std::nullopt;
    return value;
}

std::string nowUtc() {
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buffer;
}

bool write(const std::filesystem::path& path, const std::string& contents) {
    std::ofstream out(path, std::ios::binary);
    out << contents;
    out.close();
    return static_cast<bool>(out);
}

int usage(const std::string& why) {
    std::fprintf(stderr,
                 "%s\n"
                 "usage: capture_to_step CAPTURE --thickness MM [--out FILE.step]\n"
                 "                       [--set ID=MM]... [--truth ID=MM]... [--reference-mm MM]\n"
                 "                       [--as-traced] [--as-photographed]\n"
                 "       capture_to_step --example [--out FILE.step]\n",
                 why.c_str());
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    capture::Options options;
    std::filesystem::path input, out = "part.step";
    bool example = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        if (arg == "--example") {
            example = true;
        } else if (arg == "--as-traced") {
            options.recoverRim = false;
        } else if (arg == "--as-photographed") {
            options.straighten = false;
        } else if (arg.starts_with("--")) {
            if (i + 1 == args.size()) return usage("missing value after " + arg);
            const auto& value = args[++i];
            if (arg == "--out") {
                out = value;
            } else if (arg == "--thickness" || arg == "--reference-mm") {
                const auto mm = number(value);
                if (!mm || !(*mm > 0.0)) return usage(arg + " needs a positive number");
                (arg == "--thickness" ? options.thicknessMm : options.referenceMm) = *mm;
            } else if (arg == "--set" || arg == "--truth") {
                const auto eq = value.find('=');
                const auto mm =
                    eq == std::string::npos ? std::nullopt : number(value.substr(eq + 1));
                if (!mm) return usage(arg + " needs ID=MM, such as hole1=4.5");
                (arg == "--set" ? options.set : options.truth)[value.substr(0, eq)] = *mm;
            } else {
                return usage("unknown option " + arg);
            }
        } else if (input.empty()) {
            input = arg;
        } else {
            return usage("one capture at a time");
        }
    }
    if (example != input.empty()) return usage("name one capture, or use --example");
    if (!example && options.thicknessMm == 0.0)
        return usage("--thickness is needed: a photo from above does not show it");

    options.name = out.stem().string();
    options.timestampUtc = nowUtc();
    std::optional<hal::Frame> frame;
    if (example) {
        frame = capture::examplePlate(options);
    } else {
        // Only the capture's own folder and file name: a full path would put
        // the user's folders into a file that is meant to be shared.
        const auto file = std::filesystem::absolute(input).lexically_normal();
        const auto folder = file.parent_path().filename() / file.filename();
        options.source = folder.generic_string();
        frame = capture::load(input);
    }
    if (!frame) {
        std::fprintf(stderr, "error: %s is not a readable capture\n", input.string().c_str());
        return 1;
    }
    const auto result = capture::convert(*frame, options);
    if (!result.ok()) {
        std::fprintf(stderr, "error: %s\n", result.error.c_str());
        return 1;
    }
    if (!write(out, result.step)) {
        std::fprintf(stderr, "error: cannot write %s\n", out.string().c_str());
        return 1;
    }
    std::printf("%swrote %s\n", result.report.c_str(), out.string().c_str());
    return 0;
}
