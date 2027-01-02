#include <platypus/shell/Applets.hpp>
#include <platypus/viewer/ViewerApplet.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <utility>

namespace platypus::viewer {

namespace {

using renderer::Color;
using renderer::Rect;
using Renderer = renderer::Renderer;

constexpr Color kBackground{12, 14, 18};
constexpr Color kPanel{28, 32, 40};
constexpr Color kButton{48, 54, 66};
constexpr Color kText{230, 232, 236};
constexpr Color kMuted{140, 146, 158};
constexpr Color kAccent{255, 196, 0};
constexpr Color kWarn{255, 110, 90};

constexpr std::size_t kMaxFiles = 200;
constexpr float kDegPerPixel = 0.5f;
constexpr float kZoomStep = 1.25f, kZoomMin = 0.5f, kZoomMax = 12.0f;
constexpr std::chrono::milliseconds kSharpenAfter{180};

struct Preset {
    const char* name;
    float yaw, pitch;
};
constexpr std::array<Preset, 4> kPresets{
    {{"ISO", 35, 25}, {"FRONT", 0, 0}, {"RIGHT", 90, 0}, {"TOP", 0, 90}}};

bool inside(const Rect& r, std::int32_t x, std::int32_t y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

/// Cuts text to a width; the font is monospaced.
std::string fitted(const std::string& text, std::int32_t w, std::int32_t s) {
    const auto room = static_cast<std::size_t>(std::max(1, w / Renderer::textWidth("X", s)));
    if (text.size() <= room) return text;
    return room <= 2 ? text.substr(0, room) : text.substr(0, room - 2) + "..";
}

std::int32_t wrapped(Renderer& r, std::int32_t x, std::int32_t y, std::int32_t w,
                     std::string_view text, Color c, std::int32_t s) {
    std::string line;
    const auto flush = [&] {
        if (line.empty()) return;
        r.drawText(x, y, fitted(line, w, s), c, s);
        y += Renderer::textHeight(s) + 3 * s;
        line.clear();
    };
    while (!text.empty()) {
        const auto sp = text.find(' ');
        const std::string word(text.substr(0, sp));
        const auto candidate = line.empty() ? word : line + " " + word;
        if (!line.empty() && Renderer::textWidth(candidate, s) > w) {
            flush();
            line = word;
        } else {
            line = candidate;
        }
        text = sp == text.npos ? std::string_view{} : text.substr(sp + 1);
    }
    flush();
    return y;
}

std::string millimetres(float v) {
    char b[32];
    std::snprintf(b, sizeof b, v < 1000 ? "%.2f" : "%.0f", static_cast<double>(v));
    return b;
}

}  // namespace

std::vector<std::filesystem::path> findModels(const std::filesystem::path& dir) {
    namespace fs = std::filesystem;
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entry;
        auto ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".stl" && it->is_regular_file(entry) && !entry) out.push_back(it->path());
    }
    std::sort(out.begin(), out.end());
    if (out.size() > kMaxFiles) out.resize(kMaxFiles);
    return out;
}

geometry::Mesh exampleMesh() {
    // An L-shaped profile in X/Z, 20 deep in Y.
    constexpr float d = 20;
    constexpr std::array<std::array<float, 2>, 6> p{
        {{0, 0}, {40, 0}, {40, 10}, {15, 10}, {15, 25}, {0, 25}}};
    constexpr std::array<std::array<std::uint32_t, 3>, 4> caps{
        {{0, 1, 2}, {0, 2, 3}, {0, 3, 4}, {0, 4, 5}}};
    geometry::Mesh m;
    for (const float y : {0.0f, d})
        for (const auto& q : p)
            m.vertices.push_back({q[0], y, q[1]});
    for (const auto& c : caps) {
        m.triangles.push_back(c);
        m.triangles.push_back({c[0] + 6, c[2] + 6, c[1] + 6});
    }
    for (std::uint32_t i = 0; i < 6; ++i) {
        const std::uint32_t j = (i + 1) % 6;
        m.triangles.push_back({i, i + 6, j});
        m.triangles.push_back({j, i + 6, j + 6});
    }
    return m;
}

ViewerApplet::Layout ViewerApplet::computeLayout(const Rect& area,
                                                 const hal::DisplayInfo& display) {
    Layout l;
    l.scale = std::max(1, std::min<std::int32_t>(display.width, display.height) / 240);
    const std::int32_t gap = 4 * l.scale;
    if (area.w >= area.h) {
        const std::int32_t pw = area.w * 30 / 100;
        l.view = {area.x, area.y, area.w - pw, area.h};
        l.panel = {area.x + area.w - pw, area.y, pw, area.h};
    } else {
        const std::int32_t ph = area.h * 38 / 100;
        l.view = {area.x, area.y, area.w, area.h - ph};
        l.panel = {area.x, area.y + area.h - ph, area.w, ph};
    }
    // Two rows of two at the bottom of the panel.
    const std::int32_t bw = (l.panel.w - 3 * gap) / 2;
    const std::int32_t bh = std::max(24 * l.scale, area.h / 9);
    for (std::size_t i = 0; i < kButtons; ++i) {
        const auto col = static_cast<std::int32_t>(i % 2), row = static_cast<std::int32_t>(i / 2);
        l.buttons[i] = {l.panel.x + gap + col * (bw + gap),
                        l.panel.y + l.panel.h - (2 - row) * (bh + gap), bw, bh};
    }
    return l;
}

ViewerApplet::ViewerApplet(ViewerDeps deps) : deps_(std::move(deps)) {
    for (auto& m : shell::standardManifests())
        if (m.id == shell::ids::kViewer3d) manifest_ = std::move(m);
    manifest_.preview = false;
}

void ViewerApplet::onStart(appfw::AppContext& ctx) {
    const auto info = ctx.renderer.displayInfo();
    const Rect whole{0, 0, info.width, info.height};
    layout_ = computeLayout(ctx.contentArea.w > 0 ? ctx.contentArea : whole, info);
    files_ = findModels(deps_.models);
    show(0);
}

void ViewerApplet::onStop() {
    mesh_ = {};
    picture_ = {};
    dragging_ = false;
}

void ViewerApplet::show(std::size_t index) {
    index_ = index;
    preset_ = 0;
    camera_ = {kPresets[0].yaw, kPresets[0].pitch, 1};
    error_.clear();
    if (files_.empty()) {
        name_ = "EXAMPLE BLOCK";
        mesh_ = exampleMesh();
    } else {
        name_ = files_[index_].filename().string();
        auto loaded = loadStl(files_[index_]);
        mesh_ = std::move(loaded.mesh);
        error_ = std::move(loaded.error);
    }
    bounds_ = boundsOf(mesh_);
    dirty_ = true;
    coarse_ = false;
}

void ViewerApplet::changed() {
    dirty_ = true;
    coarse_ = true;
    rest_ = std::chrono::milliseconds{0};
}

void ViewerApplet::press(Button b) {
    switch (b) {
        case kNext:
            if (files_.size() > 1) show((index_ + 1) % files_.size());
            break;
        case kView:
            preset_ = (preset_ + 1) % kPresets.size();
            camera_.yawDeg = kPresets[preset_].yaw;
            camera_.pitchDeg = kPresets[preset_].pitch;
            dirty_ = true;
            coarse_ = false;
            break;
        case kZoomOut:
        case kZoomIn:
            camera_.zoom = std::clamp(camera_.zoom * (b == kZoomIn ? kZoomStep : 1 / kZoomStep),
                                      kZoomMin, kZoomMax);
            changed();
            break;
        case kButtons:
            break;
    }
}

void ViewerApplet::onTouch(const hal::TouchEvent& e) {
    using T = hal::TouchEvent::Type;
    const std::int32_t x = e.x, y = e.y;
    if (e.type == T::Down) {
        dragging_ = inside(layout_.view, x, y);
        lastX_ = x;
        lastY_ = y;
        for (std::size_t i = 0; i < kButtons; ++i)
            if (inside(layout_.buttons[i], x, y)) press(static_cast<Button>(i));
    } else if (dragging_) {
        const auto dx = static_cast<float>(x - lastX_), dy = static_cast<float>(y - lastY_);
        lastX_ = x;
        lastY_ = y;
        if (dx != 0 || dy != 0) {
            // The near side follows the finger.
            camera_.yawDeg = std::remainder(camera_.yawDeg - dx * kDegPerPixel, 360.0f);
            camera_.pitchDeg = std::clamp(camera_.pitchDeg + dy * kDegPerPixel, -90.0f, 90.0f);
            changed();
        }
        if (e.type == T::Up) dragging_ = false;
    }
}

void ViewerApplet::onButton(const hal::ButtonEvent& e) {
    if (!e.pressed) return;
    if (e.id == deps_.buttonNext)
        press(kNext);
    else if (e.id == deps_.buttonView)
        press(kView);
}

void ViewerApplet::onFrame(appfw::AppContext& ctx, std::chrono::milliseconds dt) {
    // By time, not by the finger lifting: a finger that leaves over the shell
    // bar never reports it here.
    if (coarse_ && !dirty_) {
        rest_ += dt;
        if (rest_ >= kSharpenAfter) {
            coarse_ = false;
            dirty_ = true;
        }
    }
    // The shell keeps the last picture on screen, so an unchanged view costs
    // nothing: no drawing here means no dirty region to send to the panel.
    if (!std::exchange(dirty_, false)) return;

    auto& r = ctx.renderer;
    const auto& l = layout_;
    const std::int32_t s = l.scale, pad = 5 * s;
    const std::int32_t part = coarse_ ? 2 : 1;
    drawMesh(mesh_, bounds_, camera_, l.view.w / part, l.view.h / part, picture_);
    r.drawImage(l.view, picture_.rgb, picture_.width, picture_.height, 3);
    if (!error_.empty()) {
        r.drawText(l.view.x + pad, l.view.y + pad, "CANNOT SHOW THIS FILE", kWarn, s);
        wrapped(r, l.view.x + pad, l.view.y + pad + 14 * s, l.view.w - 2 * pad, error_, kText, s);
    } else {
        r.drawText(l.view.x + pad, l.view.y + l.view.h - pad - Renderer::textHeight(s),
                   "DRAG TO TURN", kMuted, s);
    }

    r.fillRect(l.panel, kPanel);
    const std::int32_t x = l.panel.x + pad, w = l.panel.w - 2 * pad;
    std::int32_t y = l.panel.y + pad;
    const std::int32_t line = Renderer::textHeight(s) + 4 * s;
    r.drawText(x, y, fitted(name_, w, s), kAccent, s);
    y += line;
    if (files_.empty()) {
        y = wrapped(r, x, y, w, "Not a scan. Put STL files in:", kMuted, s);
        r.drawText(x, y, fitted(deps_.models.string(), w, s), kText, s);
    } else {
        r.drawText(x, y,
                   "MODEL " + std::to_string(index_ + 1) + " OF " + std::to_string(files_.size()),
                   kMuted, s);
    }
    y += line + 2 * s;
    if (error_.empty()) {
        const auto size = bounds_.size();
        const std::array<std::pair<const char*, float>, 3> rows{
            {{"X ", size.x}, {"Y ", size.y}, {"Z ", size.z}}};
        for (const auto& [axis, v] : rows) {
            r.drawText(x, y, axis, kMuted, s);
            r.drawText(x + Renderer::textWidth(axis, s), y, millimetres(v), kText, s);
            y += line;
        }
        // STL stores bare numbers; millimetres is only the usual meaning.
        r.drawText(x, y, "MM ASSUMED", kMuted, s);
        y += line;
        r.drawText(x, y, std::to_string(mesh_.triangles.size()) + " TRIANGLES", kMuted, s);
    }
    const std::array<std::string, kButtons> labels{
        "NEXT", kPresets[(preset_ + 1) % kPresets.size()].name, "-", "+"};
    for (std::size_t i = 0; i < kButtons; ++i) {
        const auto& b = l.buttons[i];
        const bool idle = i == kNext && files_.size() < 2;
        r.fillRect(b, idle ? kBackground : kButton);
        r.drawText(b.x + (b.w - Renderer::textWidth(labels[i], s)) / 2,
                   b.y + (b.h - Renderer::textHeight(s)) / 2, labels[i], idle ? kMuted : kText, s);
    }
}

}  // namespace platypus::viewer
