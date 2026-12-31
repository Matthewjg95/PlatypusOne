#include <platypus/viewer/Stl.hpp>

#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string_view>
#include <vector>

namespace platypus::viewer {

namespace {

constexpr std::size_t kHeader = 84, kFacet = 50;

StlResult fail(std::string why) {
    StlResult r;
    r.error = std::move(why);
    return r;
}

std::uint32_t u32(std::span<const std::byte> b, std::size_t at) {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i)
        v |= std::to_integer<std::uint32_t>(b[at + i]) << (8 * i);
    return v;
}

/// Beyond this a coordinate is damage, and squaring it would overflow float.
bool usable(float v) {
    return std::isfinite(v) && std::abs(v) <= 1e9f;
}

StlResult parseBinary(std::span<const std::byte> b, std::size_t count) {
    if (count == 0) return fail("The file holds no triangles.");
    if (count > kMaxTriangles) return fail("Too many triangles for this viewer.");
    StlResult r;
    r.mesh.vertices.reserve(count * 3);
    r.mesh.triangles.reserve(count);
    for (std::size_t t = 0; t < count; ++t) {
        const std::size_t at = kHeader + t * kFacet + 12;  // the stored normal is not trusted
        for (std::size_t i = 0; i < 3; ++i) {
            const auto f = [&](std::size_t k) {
                return std::bit_cast<float>(u32(b, at + i * 12 + k * 4));
            };
            const geometry::Vec3 v{f(0), f(1), f(2)};
            if (!usable(v.x) || !usable(v.y) || !usable(v.z))
                return fail("Damaged file: a coordinate is not a number.");
            r.mesh.vertices.push_back(v);
        }
        const auto n = static_cast<std::uint32_t>(t * 3);
        r.mesh.triangles.push_back({n, n + 1, n + 2});
    }
    return r;
}

/// Whitespace-separated words of the ASCII form.
class Words {
   public:
    explicit Words(std::string_view s) : s_(s) {}
    std::string_view next() {
        const auto a = s_.find_first_not_of(" \t\r\n", at_);
        if (a == s_.npos) {
            at_ = s_.size();
            return {};
        }
        const auto e = s_.find_first_of(" \t\r\n", a);
        at_ = e == s_.npos ? s_.size() : e;
        return s_.substr(a, at_ - a);
    }
    void skipLine() {
        const auto e = s_.find('\n', at_);
        at_ = e == s_.npos ? s_.size() : e + 1;
    }

   private:
    std::string_view s_;
    std::size_t at_ = 0;
};

bool number(std::string_view w, float& out) {
    if (!w.empty() && w.front() == '+') w.remove_prefix(1);
    double d = 0;
    const auto [p, ec] = std::from_chars(w.data(), w.data() + w.size(), d);
    if (ec == std::errc::result_out_of_range && p == w.data() + w.size())
        d = 0;  // 1e-400 and the like: some exporters write it for zero
    else if (ec != std::errc{} || p != w.data() + w.size())
        return false;
    out = static_cast<float>(d);
    return usable(out);
}

StlResult parseAscii(std::string_view text) {
    Words words(text);
    words.skipLine();  // "solid <any name>"
    StlResult r;
    std::size_t inFacet = 0;
    bool open = false, ended = false;
    for (auto w = words.next(); !w.empty(); w = words.next()) {
        if (w == "facet") {
            if (open) return fail("Damaged file: a facet is not closed.");
            open = true;
            inFacet = 0;
        } else if (w == "vertex") {
            geometry::Vec3 v;
            if (!open || !number(words.next(), v.x) || !number(words.next(), v.y) ||
                !number(words.next(), v.z))
                return fail("Damaged file: a vertex cannot be read.");
            r.mesh.vertices.push_back(v);
            ++inFacet;
        } else if (w == "endfacet") {
            if (!open || inFacet != 3) return fail("Damaged file: a facet is not a triangle.");
            open = false;
            if (r.mesh.triangles.size() >= kMaxTriangles)
                return fail("Too many triangles for this viewer.");
            const auto n = static_cast<std::uint32_t>(r.mesh.triangles.size() * 3);
            r.mesh.triangles.push_back({n, n + 1, n + 2});
        } else if (w == "endsolid" || w == "solid") {
            // A file may hold several solids; names may contain any word.
            ended = w == "endsolid";
            words.skipLine();
        }
    }
    if (open || !ended) return fail("Damaged file: it ends too early.");
    if (r.mesh.triangles.empty()) return fail("The file holds no triangles.");
    return r;
}

}  // namespace

StlResult parseStl(std::span<const std::byte> b) {
    if (b.size() > kMaxStlBytes) return fail("The file is larger than 64 MB.");
    // Size first: many binary files also start with the word "solid".
    if (b.size() >= kHeader) {
        const std::size_t count = u32(b, 80);
        if (b.size() - kHeader == count * std::uint64_t{kFacet}) return parseBinary(b, count);
    }
    const std::string_view text(reinterpret_cast<const char*>(b.data()), b.size());
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start != text.npos && text.substr(start, 5) == "solid" && text.find("facet") != text.npos)
        return parseAscii(text.substr(start));
    return fail("Not an STL file, or it is cut off.");
}

StlResult loadStl(const std::filesystem::path& file) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) return fail("The file is gone.");
    const auto size = std::filesystem::file_size(file, ec);
    if (ec) return fail("The file cannot be read.");
    if (size > kMaxStlBytes) return fail("The file is larger than 64 MB.");
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    std::ifstream in(file, std::ios::binary);
    if (!in ||
        !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        return fail("The file cannot be read.");
    return parseStl(bytes);
}

}  // namespace platypus::viewer
